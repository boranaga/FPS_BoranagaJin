#include "Characters/Player/PlayerBreathingComponent.h"

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerThermalComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Items/GasMaskItem.h"
#include "Items/InventorySystemComponent.h"
#include "Objects/Atmosphere/DecompressionSubsystem.h"
#include "Objects/Atmosphere/OxygenVolume.h"
#include "Objects/DestructibleCabinet.h"
#include "Perception/AISense_Hearing.h"
#include "SoundSystem/GameAudioSubsystem.h"

DEFINE_LOG_CATEGORY(LogPlayerBreathing);

static TAutoConsoleVariable<int32> CVarBreathingDebug(TEXT("fps.Breathing.Debug"), 0,
	TEXT("1: shows the breathing load of the player on the screen."), ECVF_Cheat);

UPlayerBreathingComponent::UPlayerBreathingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the movement and, by the prerequisite of BeginPlay, after the stamina of this frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UPlayerBreathingComponent::BeginPlay()
{
	Super::BeginPlay();

	Settings.Sanitize();
	Player = Cast<ACharacterPlayer>(GetOwner());
	if (!Player)
	{
		UE_LOG(LogPlayerBreathing, Error, TEXT("The owner %s is not an ACharacterPlayer."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}

	if (UStaminaComponent* Stamina = Player->GetStaminaComponent()) { AddTickPrerequisiteComponent(Stamina); }
	if (UHealthComponent* Health = Player->GetHealthComponent()) { Health->OnDeath.AddUObject(this, &UPlayerBreathingComponent::HandleDeath); }
	if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent())
	{
		Movement->OnPrimaryJumpDelegate.AddDynamic(this, &UPlayerBreathingComponent::HandleJump);
		Movement->OnWallJumpDelegate.AddDynamic(this, &UPlayerBreathingComponent::HandleWallJump);
		Movement->OnMantleDelegate.AddDynamic(this, &UPlayerBreathingComponent::HandleMantle);
		Movement->OnLadderEvent.AddUObject(this, &UPlayerBreathingComponent::HandleLadderEvent);
		Movement->OnDashDelegate.AddDynamic(this, &UPlayerBreathingComponent::HandleDash);
		Movement->OnLandDelegate.AddDynamic(this, &UPlayerBreathingComponent::HandleLand);
		MovementResetRevision = Movement->GetMovementResetRevision();
	}
}

void UPlayerBreathingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopVoice();
	if (Player)
	{
		if (UHealthComponent* Health = Player->GetHealthComponent()) { Health->OnDeath.RemoveAll(this); }
		if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent())
		{
			Movement->OnPrimaryJumpDelegate.RemoveAll(this);
			Movement->OnWallJumpDelegate.RemoveAll(this);
			Movement->OnMantleDelegate.RemoveAll(this);
			Movement->OnLadderEvent.RemoveAll(this);
			Movement->OnDashDelegate.RemoveAll(this);
			Movement->OnLandDelegate.RemoveAll(this);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void UPlayerBreathingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Player) { return; }

	const UHealthComponent* Health = Player->GetHealthComponent();
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	if (!Player->IsLocallyControlled() || !IsValid(Health) || !IsValid(Movement))
	{
		StopVoice();
		bBreathStarted = false;
		return;
	}
	if (Health->IsDead())
	{
		// HandleDeath already replaced the breath. Its own sound may still be running.
		if (!IsVoiceActive(Voice_Cough)) { StopVoice(); }
		bBreathStarted = false;
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const uint32 Revision = Movement->GetMovementResetRevision();
	const bool bReset = Revision != MovementResetRevision;
	if (bReset)
	{
		MovementResetRevision = Revision;
		OxygenQueryTime = 0.f;
		HoldUntil = 0.0;
		bGaspArmed = false;
		bBreathStarted = false;
		StopVoice();
	}

	GatherInputs(DeltaTime);
	if (bReset) { State.Reset(Settings, Inputs); }
	else { State.UpdateLoad(Settings, Inputs, DeltaTime); }

	const bool bDowned = IsDowned();
	if (bDowned && !bWasDowned)
	{
		// The breath is knocked out of the player.
		HoldUntil = Now + Settings.DownedHoldTime;
		bBreathStarted = false;
		if (!IsVoiceActive(Voice_Breath)) { StopVoice(); }
	}
	bWasDowned = bDowned;

	if (State.Hypoxia >= Settings.GaspHypoxia.X) { bGaspArmed = true; }
	else if (bGaspArmed && State.Hypoxia <= Settings.GaspHypoxia.Y)
	{
		bGaspArmed = false;
		PlayVoice(ESoundID::Player_Gasp, Voice_Cough);
	}

	const bool bOtherVoice = IsVoiceActive(Voice_Breath);
	if (bOtherVoice) { bBreathStarted = false; }
	if (!Movement->IsOnLadder()) { BreathRate = 1.f; }
	const EPlayerBreathStep Step = State.AdvancePhase(Settings, DeltaTime, bOtherVoice || Now < HoldUntil, BreathRate);
	// Only the inhale is stretched, chosen once for each breath, so the rate never wobbles.
	if (Step == EPlayerBreathStep::Inhale) { BreathRate = GetLadderBreathRate(); }
	else if (Step == EPlayerBreathStep::Exhale) { BreathRate = 1.f; }
	if (Step != EPlayerBreathStep::None) { HandleBreathStep(Step == EPlayerBreathStep::Inhale); }

	DrawDebug();
}

#pragma region Inputs
void UPlayerBreathingComponent::GatherInputs(float DeltaTime)
{
	if (const UStaminaComponent* Stamina = Player->GetStaminaComponent())
	{
		Inputs.StaminaPercent = Stamina->GetStaminaPercent();
		Inputs.MinRunStaminaPercent = Stamina->GetMinimumRunStamina() / FMath::Max(Stamina->GetMaxStamina(), 1.f);
	}
	const UHealthComponent* Health = Player->GetHealthComponent();
	Inputs.HealthPercent = Health->GetHealthPercent();
	Inputs.bBleeding = Health->IsBleeding();
	Inputs.Activity = GetActivity();

	OxygenQueryTime -= DeltaTime;
	if (OxygenQueryTime <= 0.f)
	{
		OxygenQueryTime = 0.25f;
		const UDecompressionSubsystem* Atmosphere = GetWorld()->GetSubsystem<UDecompressionSubsystem>();
		const UCameraComponent* Camera = Player->GetCameraComponent();
		const AOxygenVolume* Volume = Atmosphere ? Atmosphere->FindVolumeAt(IsValid(Camera) ? Camera->GetComponentLocation() : Player->GetActorLocation()) : nullptr;
		Inputs.Oxygen = Volume ? Volume->GetOxygenConcentration() : 1.f;
		if (Volume) { Inputs.SuffocationThreshold = Volume->GetSuffocationThreshold(); }
	}
}

float UPlayerBreathingComponent::GetActivity() const
{
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	const FPlayerBreathActivitySettings& Activity = Settings.Activity;
	switch (Movement->GetMovementState())
	{
	case EMovementState::EMS_Slide: return Activity.Slide;
	case EMovementState::EMS_Airborne: return Activity.Airborne;
	case EMovementState::EMS_WallRun:
	case EMovementState::EMS_Mantle: return Activity.Climb;
	case EMovementState::EMS_Ladder:
	{
		const FPlayerLadderPose Ladder = Movement->GetLadderPose();
		if (Ladder.Phase != ELadderPhase::Climb) { return Activity.LadderUp; }
		if (Movement->IsLadderSprinting()) { return Activity.Run; }
		return Ladder.Climb.Direction > 0 ? Activity.LadderUp : (Ladder.Climb.Direction < 0 ? Activity.LadderDown : Activity.LadderHang);
	}
	case EMovementState::EMS_Downed: return Activity.Downed;
	case EMovementState::EMS_Dead: return 0.f;
	default: break;
	}

	// IsCrouching is also true while prone, so prone comes first.
	float Load = Activity.Walk;
	float GaitSpeed = Movement->GetWalkSpeed();
	if (Movement->IsProne()) { Load = Activity.Crawl; GaitSpeed = Movement->GetProneSpeed(); }
	else if (Movement->IsCrouching()) { Load = Activity.CrouchWalk; GaitSpeed = Movement->GetCrouchSpeed(); }
	else if (Movement->IsRunning()) { Load = Activity.Run; GaitSpeed = Movement->GetRunSpeed(); }
	return Load * FMath::Clamp(static_cast<float>(Movement->GetActualVelocity().Size2D()) / FMath::Max(GaitSpeed, 1.f), 0.f, 1.f);
}

float UPlayerBreathingComponent::GetStealthScale() const
{
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	const float Stance = Movement->IsProne() ? Settings.ProneVolume : (Movement->IsCrouching() ? Settings.CrouchVolume : 1.f);
	const USkeletalMeshComponent* Arms = Player->GetArmMesh();
	const UPlayerCharacterAnimInstance* Anim = IsValid(Arms) ? Cast<UPlayerCharacterAnimInstance>(Arms->GetAnimInstance()) : nullptr;
	return Stance * FMath::Lerp(1.f, Settings.AdsVolume, Anim ? Anim->GetAdsAlpha() : 0.f);
}

bool UPlayerBreathingComponent::IsDowned() const
{
	return Player->GetPlayerMovementComponent()->GetMovementState() == EMovementState::EMS_Downed;
}

void UPlayerBreathingComponent::HandleJump() { State.AddBurst(Settings, Settings.Burst.Jump); }
void UPlayerBreathingComponent::HandleWallJump() { State.AddBurst(Settings, Settings.Burst.WallJump); }
void UPlayerBreathingComponent::HandleMantle() { State.AddBurst(Settings, Settings.Burst.Mantle); }
void UPlayerBreathingComponent::HandleLadderEvent(ELadderEvent Event, const FVector& Location)
{
	if (Event == ELadderEvent::Grab) { State.AddBurst(Settings, Settings.Burst.LadderGrab); }
	else if (Event == ELadderEvent::TopReached) { State.AddBurst(Settings, Settings.Burst.LadderTop); }
}

float UPlayerBreathingComponent::GetLadderBreathRate() const
{
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	const FPlayerLadderPose Ladder = Movement->GetLadderPose();
	if (Ladder.Phase != ELadderPhase::Climb || Ladder.Climb.Direction <= 0) { return 1.f; }
	// The pull is strongest at this share of a step.
	constexpr float Pull = 0.25f;
	const float Period = Movement->GetLadderSettings().StepUpTime / FMath::Max(Ladder.StepRate, 1.f);
	const float NextPull = FMath::Fmod(Pull - Ladder.Climb.Progress + 1.f, 1.f) * Period;
	const float TimeToExhale = State.InhaleRatio * 60.f / FMath::Max(State.GetBreathsPerMinute(Settings), 1.f);
	return FPlayerBreathState::GetAlignRate(TimeToExhale, NextPull, Period, Settings.Activity.LadderAlign);
}

void UPlayerBreathingComponent::HandleDash(FVector2D InputVector) { State.AddBurst(Settings, Settings.Burst.Dash); }
void UPlayerBreathingComponent::HandleLand(float ZSpeed) { State.AddBurst(Settings, Settings.Burst.GetLanding(FMath::Abs(ZSpeed))); }
#pragma endregion

#pragma region Playback
void UPlayerBreathingComponent::HandleBreathStep(bool bInhale)
{
	if (bInhale)
	{
		// The whole breath keeps this sound, also when the load changes in the middle of it.
		BreathTier = State.Tier;
		bBreathInjured = BreathTier != EPlayerBreathTier::Heavy && (IsDowned() || State.Injury >= Settings.InjuredTimbreThreshold);
		const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
		bBreathMask = IsValid(Inventory) && Inventory->IsHeadgearActuallyEquipped() && Cast<AGasMaskItem>(Inventory->GetEquippedHeadgear());
		const UPlayerThermalComponent* Thermal = Player->GetThermalComponent();
		// Panting drowns the shivering.
		BreathShiver = !bBreathMask && BreathTier != EPlayerBreathTier::Heavy && IsValid(Thermal) ? Thermal->GetShiver01() : 0.f;
		bBreathStarted = true;
	}
	else if (!bBreathStarted) { return; }

	FPlayerBreathEvent Event;
	Event.bInhale = bInhale;
	Event.Tier = BreathTier;
	Event.SoundID = GetBreathSound(bInhale);
	Event.Load = State.Load;
	const float Stealth = GetStealthScale();
	float Volume = State.GetVolume(Settings, Stealth);
	// Teeth chatter at rest too, where the breath is silent otherwise.
	if (BreathShiver > 0.f) { Volume = FMath::Max(Volume, Settings.ColdVolume * FMath::Lerp(0.4f, 1.f, BreathShiver) * Stealth); }
	Event.Volume = Volume * (bInhale ? Settings.InhaleVolume : Settings.ExhaleVolume);
	if (Settings.bEnableSound && Event.Volume > 0.01f)
	{
		const float Pitch = bBreathMask ? FMath::Lerp(Settings.MaskPitch.X, Settings.MaskPitch.Y, State.Load) : 1.f;
		Event.bPlayed = PlayVoice(Event.SoundID, Voice_Breath, Event.Volume, Pitch);
	}
	if (!bInhale && Settings.CabinetNoiseRange > 0.f && Event.Volume > 0.01f && (BreathTier == EPlayerBreathTier::Heavy || bBreathInjured) &&
		ADestructibleCabinet::FindAt(GetWorld(), Player->GetActorLocation(), 0.f))
	{
		UAISense_Hearing::ReportNoiseEvent(this, Player->GetActorLocation(), 1.f, Player, Settings.CabinetNoiseRange, TEXT("Breath"));
	}
	UE_LOG(LogPlayerBreathing, Verbose, TEXT("%s %s load=%.2f volume=%.2f played=%d"), bInhale ? TEXT("In ") : TEXT("Out"),
		*UEnum::GetValueAsString(Event.SoundID), Event.Load, Event.Volume, Event.bPlayed);
	OnBreath.Broadcast(Event);
}

ESoundID UPlayerBreathingComponent::GetBreathSound(bool bInhale) const
{
	if (bBreathMask) { return bInhale ? ESoundID::Player_Breath_Mask_In : ESoundID::Player_Breath_Mask_Out; }
	if (BreathShiver > 0.f) { return bInhale ? ESoundID::Player_Breath_Cold_In : ESoundID::Player_Breath_Cold_Out; }
	if (bBreathInjured) { return bInhale ? ESoundID::Player_Breath_Injured_In : ESoundID::Player_Breath_Injured_Out; }
	switch (BreathTier)
	{
	case EPlayerBreathTier::Heavy: return bInhale ? ESoundID::Player_Breath_Heavy_In : ESoundID::Player_Breath_Heavy_Out;
	case EPlayerBreathTier::Medium: return bInhale ? ESoundID::Player_Breath_Medium_In : ESoundID::Player_Breath_Medium_Out;
	default: return bInhale ? ESoundID::Player_Breath_Light_In : ESoundID::Player_Breath_Light_Out;
	}
}

bool UPlayerBreathingComponent::PlayVoice(ESoundID SoundID, int32 Priority, float Volume, float Pitch)
{
	if (IsVoiceActive(Priority)) { return false; }
	const UGameInstance* GameInstance = Player ? Player->GetGameInstance() : nullptr;
	UGameAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr;
	if (!Audio || !Player->IsLocallyControlled()) { return false; }

	// A sound that is not registered must not cut off the breath.
	UAudioComponent* NewVoice = Audio->PlaySoundAttached(SoundID, Player->GetCameraComponent(), Volume, Pitch);
	if (!NewVoice) { return false; }
	StopVoice();
	VoiceComponent = NewVoice;
	VoicePriority = Priority;
	VoiceSoundID = SoundID;
	return true;
}

void UPlayerBreathingComponent::StopVoice()
{
	// The sound destroys its component when it ends.
	if (IsValid(VoiceComponent) && VoiceComponent->IsPlaying()) { VoiceComponent->FadeOut(Settings.FadeOutTime, 0.f); }
	VoiceComponent = nullptr;
	VoicePriority = 0;
}

bool UPlayerBreathingComponent::IsVoiceActive(int32 AbovePriority) const
{
	return VoicePriority > AbovePriority && IsValid(VoiceComponent) && VoiceComponent->IsPlaying();
}

void UPlayerBreathingComponent::NotifyGasJet()
{
	if (!Player || Player->IsDead() || !GetWorld()) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextHurtTime && PlayVoice(ESoundID::Player_Hurt, Voice_Hurt)) { NextHurtTime = Now + Settings.HurtInterval; }
	NextCoughTime = FMath::Max(NextCoughTime, Now + Settings.CoughAfterGasJet);
}

void UPlayerBreathingComponent::NotifyDamage(const FDamageParams& AppliedDamage)
{
	if (!Player || Player->IsDead() || !GetWorld() || AppliedDamage.DamageAmount <= 0.f) { return; }
	const double Now = GetWorld()->GetTimeSeconds();
	switch (AppliedDamage.DamageType)
	{
	case EGameDamageType::Gas:
		// A working gas mask stops the damage, so it also stops the cough.
		if (Now >= NextCoughTime && PlayVoice(ESoundID::Player_Cough, Voice_Cough))
		{
			NextCoughTime = Now + FMath::FRandRange(Settings.CoughInterval.X, Settings.CoughInterval.Y);
		}
		break;
	case EGameDamageType::Bullet:
	case EGameDamageType::Melee:
	case EGameDamageType::Explosion:
	case EGameDamageType::Charge:
	case EGameDamageType::Electric:
		if (Now >= NextHurtTime && PlayVoice(ESoundID::Player_Hurt, Voice_Hurt)) { NextHurtTime = Now + Settings.HurtInterval; }
		break;
	default:
		break;
	}
}

void UPlayerBreathingComponent::HandleDeath()
{
	if (!PlayVoice(ESoundID::Player_Death, Voice_Death)) { StopVoice(); }
}
#pragma endregion

void UPlayerBreathingComponent::DrawDebug() const
{
#if !UE_BUILD_SHIPPING
	if (CVarBreathingDebug.GetValueOnGameThread() == 0 || !GEngine) { return; }
	GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.f, FColor::Cyan, FString::Printf(
		TEXT("Breath  load %.2f  %s  %.0f/min  phase %.2f\nexertion %.2f  burst %.2f  injury %.2f  hypoxia %.2f\nstamina %.0f%%  activity %.2f  voice %s"),
		State.Load, *UEnum::GetDisplayValueAsText(State.Tier).ToString(), State.GetBreathsPerMinute(Settings), State.Phase,
		State.Exertion, State.Burst, State.Injury, State.Hypoxia, Inputs.StaminaPercent * 100.f, Inputs.Activity,
		*UEnum::GetDisplayValueAsText(GetCurrentVoice()).ToString()));
#endif
}
