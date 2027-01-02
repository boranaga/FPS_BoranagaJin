#include "SoundSystem/EnemyBreathingComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "SoundSystem/EnemyAudioComponent.h"
#include "SoundSystem/GameAudioSubsystem.h"

DEFINE_LOG_CATEGORY(LogEnemyBreathing);

#pragma region Settings
float FEnemyBreathStateLoads::Get(EEnemyStateType State) const
{
	switch (State)
	{
	case EEnemyStateType::Patrol:
	case EEnemyStateType::Hide:
	case EEnemyStateType::Recover:
	case EEnemyStateType::InteractEnvironment: return Calm;
	case EEnemyStateType::Investigate:
	case EEnemyStateType::Search:
	case EEnemyStateType::TrackBlood:
	case EEnemyStateType::Relocate:
	case EEnemyStateType::CabinetSearch:
	case EEnemyStateType::Deceive: return Alert;
	case EEnemyStateType::Chase:
	case EEnemyStateType::EvadeImpact:
	case EEnemyStateType::BreachDoor: return Hunt;
	case EEnemyStateType::Attack:
	case EEnemyStateType::Flee: return Fight;
	default: return Rest;
	}
}

FPlayerBreathingSettings FEnemyBreathingSettings::MakeModel() const
{
	FPlayerBreathingSettings Model;
	Model.RiseHalfLife = HalfLife.X;
	Model.FallHalfLife = HalfLife.Y;
	Model.BreathsPerMinute = BreathsPerMinute;
	// The Enemy has no silent tier: Light starts at load 0.
	Model.TierEnter = FVector3f(0.f, TierEnter.X, TierEnter.Y);
	Model.TierExit = FVector3f(0.f, TierExit.X, TierExit.Y);
	Model.InjuryWeight = bUseInjury ? Model.InjuryWeight : 0.f;
	Model.Sanitize();
	return Model;
}

float FEnemyBreathingSettings::GetVolume(float Load, EEnemyStateType State) const
{
	const float Share = IsSneaking(State) ? SneakVolume : FMath::Lerp(RestVolume, 1.f, FMath::SmoothStep(0.05f, 0.85f, Load));
	const float Result = Share * Volume;
	return FMath::IsFinite(Result) ? FMath::Max(Result, 0.f) : 0.f;
}
#pragma endregion

UEnemyBreathingComponent::UEnemyBreathingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// Fine enough for a breath, which lasts 1.5 s or more.
	PrimaryComponentTick.TickInterval = 0.05f;
}

void UEnemyBreathingComponent::BeginPlay()
{
	Super::BeginPlay();

	Enemy = Cast<AEnemyBase>(GetOwner());
	if (!Enemy || !Enemy->GetStateMachineComponent() || !Enemy->GetHealthComponent())
	{
		UE_LOG(LogEnemyBreathing, Error, TEXT("The owner %s is not a complete AEnemyBase."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	Model = Settings.MakeModel();
	LastHealth = Enemy->GetCurrentHealth();
	// Enemies that spawn together must not breathe together.
	State.Phase = FMath::FRand();
}

void UEnemyBreathingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopBreath();
	Super::EndPlay(EndPlayReason);
}

void UEnemyBreathingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Enemy) { return; }

	const EEnemyStateType EnemyState = Enemy->GetStateMachineComponent()->GetCurrentState();
	if (Enemy->IsDead() || EnemyState == EEnemyStateType::Dead)
	{
		StopBreath();
		SetComponentTickEnabled(false);
		return;
	}

	const float Health = Enemy->GetCurrentHealth();
	if (Health < LastHealth) { State.AddBurst(Model, Settings.HurtBurst); }
	LastHealth = Health;
	State.UpdateLoad(Model, GatherInputs(EnemyState), DeltaTime);

	// One mouth: a growl or a scream replaces the breath, and a sneaking Enemy cuts its breath off.
	const UEnemyAudioComponent* Audio = Enemy->GetAudioComponent();
	const bool bVocal = Audio && Audio->IsVocalPlaying();
	const bool bMuted = !Settings.bEnable || bVocal || Settings.GetVolume(State.Load, EnemyState) <= 0.01f;
	if (bMuted) { StopBreath(); }

	const EPlayerBreathStep Step = State.AdvancePhase(Model, DeltaTime, bVocal);
	if (Step != EPlayerBreathStep::None && !bMuted) { HandleBreathStep(Step == EPlayerBreathStep::Inhale, EnemyState); }
}

FPlayerBreathInputs UEnemyBreathingComponent::GatherInputs(EEnemyStateType EnemyState) const
{
	FPlayerBreathInputs Inputs;
	// A chase only ends with an empty stamina, unlike the run of the player.
	Inputs.MinRunStaminaPercent = 0.f;
	const UStaminaComponent* Stamina = Enemy->GetStaminaComponent();
	if (Settings.bUseStamina && Stamina) { Inputs.StaminaPercent = Stamina->GetStaminaPercent(); }
	const UHealthComponent* Health = Enemy->GetHealthComponent();
	Inputs.HealthPercent = Health->GetHealthPercent();
	Inputs.bBleeding = Health->IsBleeding();
	const float Speed = static_cast<float>(Enemy->GetVelocity().Size2D()) / FMath::Max(Settings.RunSpeed, 1.f);
	// Squared: walking is easy.
	Inputs.Activity = FMath::Max(Settings.StateLoads.Get(EnemyState), Settings.RunLoad * FMath::Square(FMath::Min(Speed, 1.f)));
	return Inputs;
}

void UEnemyBreathingComponent::HandleBreathStep(bool bInhale, EEnemyStateType EnemyState)
{
	if (bInhale)
	{
		// The whole breath keeps this sound, also when the load changes in the middle of it.
		BreathTier = State.Tier;
		bBreathInjured = Settings.bUseInjury && BreathTier != EPlayerBreathTier::Heavy && State.Injury >= Model.InjuredTimbreThreshold;
		bBreathStarted = true;
	}
	else if (!bBreathStarted) { return; }

	FEnemyBreathEvent Event;
	Event.bInhale = bInhale;
	Event.Volume = Settings.GetVolume(State.Load, EnemyState) * (bInhale ? Settings.InhaleVolume : 1.f);
	if (bBreathInjured) { Event.SoundID = bInhale ? ESoundID::Enemy_Breath_Injured_In : ESoundID::Enemy_Breath_Injured_Out; }
	else if (BreathTier == EPlayerBreathTier::Heavy) { Event.SoundID = bInhale ? ESoundID::Enemy_Breath_Heavy_In : ESoundID::Enemy_Breath_Heavy_Out; }
	else if (BreathTier == EPlayerBreathTier::Medium) { Event.SoundID = bInhale ? ESoundID::Enemy_Breath_Medium_In : ESoundID::Enemy_Breath_Medium_Out; }
	else { Event.SoundID = bInhale ? ESoundID::Enemy_Breath_Light_In : ESoundID::Enemy_Breath_Light_Out; }

	const UGameInstance* GameInstance = Enemy->GetGameInstance();
	if (UGameAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr)
	{
		static const FName HeadBone(TEXT("head"));
		USkeletalMeshComponent* Mesh = Enemy->GetMesh();
		const bool bHead = Mesh && Mesh->DoesSocketExist(HeadBone);
		UAudioComponent* NewSound = Audio->PlaySoundAttached(Event.SoundID, bHead ? Mesh : Enemy->GetRootComponent(),
			Event.Volume, Settings.Pitch, bHead ? HeadBone : NAME_None);
		if (NewSound)
		{
			if (IsValid(BreathSound) && BreathSound->IsPlaying()) { BreathSound->FadeOut(Settings.FadeOutTime, 0.f); }
			BreathSound = NewSound;
			Event.bPlayed = true;
		}
	}
	UE_LOG(LogEnemyBreathing, Verbose, TEXT("%s %s load=%.2f volume=%.2f played=%d"), *Enemy->GetName(),
		*UEnum::GetValueAsString(Event.SoundID), State.Load, Event.Volume, Event.bPlayed);
	OnBreath.Broadcast(Event);
}

void UEnemyBreathingComponent::StopBreath()
{
	// The sound destroys its component when it ends.
	if (IsValid(BreathSound) && BreathSound->IsPlaying()) { BreathSound->FadeOut(Settings.FadeOutTime, 0.f); }
	BreathSound = nullptr;
	bBreathStarted = false;
}

FString UEnemyBreathingComponent::DescribeBreath() const
{
	return FString::Printf(TEXT("%.2f %s  %.0f/min%s"), State.Load, *UEnum::GetDisplayValueAsText(State.Tier).ToString(),
		State.GetBreathsPerMinute(Model), bBreathStarted ? TEXT("") : TEXT("  (silent)"));
}
