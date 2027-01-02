#include "Characters/Player/PlayerHeartbeatComponent.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/MeshComponent.h"
#include "Components/ShapeComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Objects/DestructibleCabinet.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "SoundSystem/GameAudioSubsystem.h"

DEFINE_LOG_CATEGORY(LogPlayerHeartbeat);

static TAutoConsoleVariable<int32> CVarHeartbeatDebug(TEXT("fps.Heartbeat.Debug"), 0,
	TEXT("1: shows the heartbeat of the player on the screen."), ECVF_Cheat);

namespace
{
	/** The ECC_Visibility channel also has invisible interaction boxes, glass and the solid collision of a door with vents. */
	bool IsSeenThrough(const FHitResult& Hit, const FVector& Eye, const FVector& Point)
	{
		const UPrimitiveComponent* Component = Hit.GetComponent();
		if (!Component || Component->IsA<UShapeComponent>()) { return true; }
		if (Hit.GetActor() && Hit.GetActor()->IsA<ADestructibleWindow>()) { return true; }
		if (const ADestructibleCabinet* Cabinet = Cast<ADestructibleCabinet>(Hit.GetActor())) { return Cabinet->IsLineThroughVent(Eye, Point); }

		const int32 Num = Component->IsA<UMeshComponent>() ? Component->GetNumMaterials() : 0;
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const UMaterialInterface* Material = Component->GetMaterial(Index);
			if (!Material || !IsTranslucentBlendMode(Material->GetBlendMode())) { return false; }
		}
		return Num > 0;
	}

	bool HasClearView(const UWorld* World, const FVector& Eye, const FVector& Point, FCollisionQueryParams Params)
	{
		// Every step removes one obstacle that can be seen through.
		for (int32 Step = 0; Step < 8; ++Step)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params)) { return true; }
			if (!Hit.GetComponent() || !IsSeenThrough(Hit, Eye, Point)) { return false; }
			Params.AddIgnoredComponent(Hit.GetComponent());
		}
		return false;
	}
}

UPlayerHeartbeatComponent::UPlayerHeartbeatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// By the prerequisite of BeginPlay after the breathing of this frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UPlayerHeartbeatComponent::BeginPlay()
{
	Super::BeginPlay();

	Settings.Sanitize();
	Player = Cast<ACharacterPlayer>(GetOwner());
	if (!Player)
	{
		UE_LOG(LogPlayerHeartbeat, Error, TEXT("The owner %s is not an ACharacterPlayer."), *GetNameSafe(GetOwner()));
		SetComponentTickEnabled(false);
		return;
	}
	if (UPlayerBreathingComponent* Breathing = Player->GetBreathingComponent()) { AddTickPrerequisiteComponent(Breathing); }
	if (const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent()) { MovementResetRevision = Movement->GetMovementResetRevision(); }
}

void UPlayerHeartbeatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSound();
	Super::EndPlay(EndPlayReason);
}

void UPlayerHeartbeatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Player) { return; }

	const UPlayerBreathingComponent* Breathing = Player->GetBreathingComponent();
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	bBeating = Player->IsLocallyControlled() && !Player->IsDead() && IsValid(Breathing) && IsValid(Movement);
	if (!bBeating)
	{
		StopSound();
		return;
	}

	const uint32 Revision = Movement->GetMovementResetRevision();
	const bool bReset = Revision != MovementResetRevision;
	if (bReset)
	{
		MovementResetRevision = Revision;
		SeenEnemies.Reset();
		SightTime = 0.f;
	}

	const FPlayerBreathState& Breath = Breathing->GetBreathState();
	Inputs.Exertion = Breath.Exertion;
	Inputs.Injury = Breath.Injury;
	Inputs.Hypoxia = Breath.Hypoxia;
	SightTime -= DeltaTime;
	if (SightTime <= 0.f)
	{
		SightTime = Settings.SightInterval;
		Inputs.Fear = FindFear();
	}

	if (bReset) { State.Reset(Settings, Inputs); }
	else { State.Update(Settings, Inputs, DeltaTime); }
	if (State.AdvancePhase(Settings, DeltaTime)) { Beat(); }
	DrawDebug();
}

#pragma region Fear
float UPlayerHeartbeatComponent::FindFear()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Location = Player->GetActorLocation();
	float Fear = 0.f;
	for (TActorIterator<AEnemyBase> It(GetWorld()); It; ++It)
	{
		const AEnemyBase* Enemy = *It;
		const float Distance = static_cast<float>(FVector::Dist(Location, Enemy->GetActorLocation()));
		if (Enemy->IsDead() || Distance >= Settings.FearDistance.Y) { continue; }
		if (CanSeeEnemy(Enemy)) { SeenEnemies.Add(Enemy, Now + Settings.SightMemory); }
		const double* SeenUntil = SeenEnemies.Find(Enemy);
		if (SeenUntil && Now <= *SeenUntil) { Fear = FMath::Max(Fear, FPlayerHeartState::GetFear(Settings, Distance, IsHunting(Enemy))); }
	}
	for (auto It = SeenEnemies.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid() || Now > It.Value()) { It.RemoveCurrent(); }
	}
	return Fear;
}

bool UPlayerHeartbeatComponent::IsHunting(const AEnemyBase* Enemy) const
{
	const UEnemyStateMachineComponent* StateMachine = Enemy->GetStateMachineComponent();
	if (!IsValid(StateMachine) || StateMachine->GetTrackedTarget() != Player) { return false; }
	const EEnemyStateType EnemyState = StateMachine->GetCurrentState();
	return EnemyState == EEnemyStateType::Chase || EnemyState == EEnemyStateType::Attack || EnemyState == EEnemyStateType::BreachDoor || EnemyState == EEnemyStateType::CabinetSearch;
}

bool UPlayerHeartbeatComponent::CanSeeEnemy(const AEnemyBase* Enemy) const
{
	const APlayerController* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	if (!Controller || !Controller->PlayerCameraManager || !IsValid(Enemy) || !IsValid(Enemy->GetCapsuleComponent())) { return false; }

	const FMinimalViewInfo& View = Controller->PlayerCameraManager->GetCameraCacheView();
	int32 Width = 0, Height = 0;
	Controller->GetViewportSize(Width, Height);
	const double Side = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(View.FOV, 5.f, 170.f) * 0.5));
	const double Top = Side * (Width > 0 && Height > 0 ? static_cast<double>(Height) / Width : 9.0 / 16.0);
	const FTransform Camera(View.Rotation, View.Location);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerHeartbeatSight), false, Player);
	Params.AddIgnoredActor(Enemy);
	for (const AActor* Actor : { static_cast<const AActor*>(Player), static_cast<const AActor*>(Enemy) })
	{
		TArray<AActor*> Attached;
		Actor->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
	}

	const double HalfHeight = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	for (const double Part : { 0.0, 0.8, -0.7 })
	{
		const FVector Point = Enemy->GetActorLocation() + Enemy->GetActorUpVector() * (HalfHeight * Part);
		const FVector Local = Camera.InverseTransformPosition(Point);
		if (Local.X <= 0.0 || FMath::Abs(Local.Y) > Local.X * Side || FMath::Abs(Local.Z) > Local.X * Top) { continue; }
		if (HasClearView(GetWorld(), View.Location, Point, Params) &&
			!UGasSystemSubsystem::BlocksSight(GetWorld(), View.Location, Point, Settings.GasSightOpticalDepth)) { return true; }
	}
	return false;
}

void UPlayerHeartbeatComponent::NotifyShock(float DamageAmount)
{
	if (Player) { State.AddHit(Settings, DamageAmount / FMath::Max(Player->GetMaxHealth(), 1.f)); }
}

void UPlayerHeartbeatComponent::NotifyDamage(const FDamageParams& AppliedDamage)
{
	if (!Player || Player->IsDead() || !GetWorld() || !FMath::IsFinite(AppliedDamage.DamageAmount) || AppliedDamage.DamageAmount <= 0.f) { return; }
	// Gas and thin air hurt a little in every tick. That is no shock, and the injury already counts it.
	if (!UPlayerMovementComponent::IsEnvironmentalDamage(AppliedDamage.DamageType))
	{
		NotifyShock(AppliedDamage.DamageAmount);
	}
	const AEnemyBase* Attacker = Cast<AEnemyBase>(AppliedDamage.InstigatorController ? AppliedDamage.InstigatorController->GetPawn() : AppliedDamage.DamageCauser);
	if (Attacker) { SeenEnemies.Add(Attacker, GetWorld()->GetTimeSeconds() + Settings.SightMemory); }
}
#pragma endregion

#pragma region Playback
void UPlayerHeartbeatComponent::Beat()
{
	FPlayerHeartbeatEvent Event;
	Event.SoundID = State.Pace == EPlayerHeartPace::Fast ? ESoundID::Player_Heartbeat_Fast
		: (State.Pace == EPlayerHeartPace::Medium ? ESoundID::Player_Heartbeat_Medium : ESoundID::Player_Heartbeat_Slow);
	Event.BeatsPerMinute = State.GetBeatsPerMinute(Settings);
	Event.Volume = State.GetVolume(Settings);
	Event.Danger = State.Danger;
	if (Settings.bEnableSound && Event.Volume > Settings.MinVolume)
	{
		const UGameInstance* GameInstance = Player->GetGameInstance();
		UGameAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr;
		// Attached to the camera without attenuation. The end of the beat before may still be heard.
		BeatComponent = Audio ? Audio->PlaySoundAttached(Event.SoundID, Player->GetCameraComponent(), Event.Volume) : nullptr;
		Event.bPlayed = BeatComponent != nullptr;
	}
	UE_LOG(LogPlayerHeartbeat, Verbose, TEXT("%s rate=%.0f danger=%.2f volume=%.2f played=%d"), *UEnum::GetValueAsString(Event.SoundID),
		Event.BeatsPerMinute, Event.Danger, Event.Volume, Event.bPlayed);
	OnHeartbeat.Broadcast(Event);
}

void UPlayerHeartbeatComponent::StopSound()
{
	// The sound destroys its component when it ends.
	if (IsValid(BeatComponent) && BeatComponent->IsPlaying()) { BeatComponent->FadeOut(Settings.FadeOutTime, 0.f); }
	BeatComponent = nullptr;
}
#pragma endregion

void UPlayerHeartbeatComponent::DrawDebug() const
{
#if !UE_BUILD_SHIPPING
	if (CVarHeartbeatDebug.GetValueOnGameThread() == 0 || !GEngine) { return; }
	GEngine->AddOnScreenDebugMessage(reinterpret_cast<uint64>(this), 0.f, FColor::Red, FString::Printf(
		TEXT("Heart  %.0f/min  %s  danger %.2f (usual %.2f)  volume %.2f\nexertion %.2f  fear %.2f (target %.2f, %d seen)  injury %.2f  hypoxia %.2f  shock %.2f"),
		State.GetBeatsPerMinute(Settings), *UEnum::GetDisplayValueAsText(State.Pace).ToString(), State.Danger, State.UsualDanger, State.GetVolume(Settings),
		State.Exertion, State.Fear, Inputs.Fear, SeenEnemies.Num(), State.Injury, State.Hypoxia, State.Shock));
#endif
}
