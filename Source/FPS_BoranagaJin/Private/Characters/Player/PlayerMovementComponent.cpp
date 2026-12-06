
#include "Characters/Player/PlayerMovementComponent.h"
#include "Objects/Atmosphere/DecompressionSubsystem.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "EngineGlobals.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"

#include "Characters/Player/PlayerMovementData.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/StaminaComponent.h"

#include "Items/InventorySystemComponent.h"

#include "KismetTraceUtils.h"

#include "Components/CapsuleComponent.h"
#include "Curves/CurveVector.h"
#include "GameModes/DefaultGameMode.h" //TODO: GameMode ����

#define WALL_TRACE_CHANNEL ECC_GameTraceChannel7
#define ENEMY_TRACE_CHANNEL ECC_GameTraceChannel6 //TODO: ����

UPlayerMovementComponent::UPlayerMovementComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_DuringPhysics;
}

void UPlayerMovementComponent::BeginPlay()
{
	Super::BeginPlay();

	if (PawnOwner)
	{
		CharacterPlayer = Cast<ACharacterPlayer>(PawnOwner);
		PlayerController = Cast<APlayerController>(PawnOwner->GetController());
		StaminaComponent = CharacterPlayer ? CharacterPlayer->GetStaminaComponent() : nullptr;
	}

	if (IsValid(StaminaComponent)) StaminaComponent->AddTickPrerequisiteComponent(this);

	// Init trigger box related maps
	InitMovementDataTypeMap();
	InitMovementTriggerKeyMap();

	// Read the actual BP instance size before any runtime posture changes.
	if (IsValid(CharacterPlayer) && IsValid(CharacterPlayer->GetCapsuleComponent()))
	{
		const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
		SetDefaultCapsuleValues(Capsule->GetUnscaledCapsuleRadius(), Capsule->GetUnscaledCapsuleHalfHeight());
	}
	// Initialize player movement data values.
	ApplyMovementDataTable();
	ValidateMovementData();
	UpdateDependentMovementData();

	// Start as airborne state
	CurrentMovementState = EMovementState::EMS_Airborne;
	CurrentJumpCount = MaxJumpCount; // No jump until a valid floor or coyote window.
	OnAirborneDelegate.Broadcast();

	// HUD subscribes directly to UStaminaComponent; legacy Pawn relay is kept for compatibility.
	// No PlayerMovement-owned stamina initialization or broadcast.
}

void UPlayerMovementComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (bPrintMovementDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(
			0, 0.f, FColor::Cyan, FString::Printf(TEXT("Current State : %s"),
				*UEnum::GetValueAsString(CurrentMovementState)));
		GEngine->AddOnScreenDebugMessage(
			1, 0.f, FColor::Cyan,
			FString::Printf(TEXT("Velocity : (%f, %f, %f) / Size : %f / Size2D : %f "),
				Velocity.X, Velocity.Y, Velocity.Z, Velocity.Size(), Velocity.Size2D()));
	}

	// Possession can change after BeginPlay; never use the old cached controller.
	PlayerController = IsValid(PawnOwner) ? Cast<APlayerController>(PawnOwner->GetController()) : nullptr;
	if (!IsValid(PawnOwner) || !IsValid(CharacterPlayer) ||
		!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer->GetCapsuleComponent()) ||
		!IsValid(PlayerController) || !GetWorld())
	{
		if (IsValid(StaminaComponent))
		{
			StaminaComponent->SetMovementActivity(false, false);
		}
		ResetInputState();
		SetIsDashing(false);
		bIsRunning = false;
		ResetDecompressionVelocity();
		ClearExternalMovementRequests();
		ResetMovementObservation();
		ReloadSpeedBlend = {};
		FiringSpeedBlend = {};
		WeaponMovementSpeedMultiplier = 1.f;
		return;
	}

	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= SMALL_NUMBER) return;

	bIsStepping = false;
	WallRunStepSeconds = DeltaTime;
	RefreshGroundInfo(true);
	ConsumeRuntimeReset();
	ConsumeDeadRequest();
	const uint32 TickResetRevision = MovementResetRevision;
	bControllerTilting = false;
	WallCameraTargetRoll = 0.f;
	UpdateWeaponMovementSpeedMultiplier(DeltaTime);

	//// If requested reset and remove all movement modifications.
	//if (bMovementModificationResetRequested)
	//{
	//	bMovementModificationResetRequested = false;

	//	bMovementKeyHoldActive = false;
	//	for (auto& Elem : MovementTriggerKeyMap)
	//	{
	//		Elem.Value = false;
	//	}
	//	MovementDataModifiers.Empty();

	//	ApplyMovementDataTable();
	//}

	//ApplyMovementDataModifiers();
	//ApplyKeyHoldModifiers();

	UpdateWallCooldowns();

	UpdateDamageFlags();

	CacheInput();
	if (Input.bJumpJustReleased || !Input.bJumpHeld) bCanExtendJump = false;
	if (CurrentMovementState == EMovementState::EMS_Downed || CurrentMovementState == EMovementState::EMS_Dead)
	{
		bPendingLaunchXY = bPendingLaunchZ = false;
		if (CurrentMovementState == EMovementState::EMS_Dead) PendingMovementImpulse = FVector::ZeroVector;
		ClearJumpBuffer();
		bCanExtendJump = false;
		bIsRunning = false;
	}
	else
	{
		// Shift press attempts one dash; held Shift requests forward sprint independently.
		bIsRunning = Input.bShiftHeld && Input.MovementInput2D.Y > 0.f &&
			!bIsCrouching && !Input.bCrouchHeld && IsValid(StaminaComponent) && StaminaComponent->CanRun();
	}

	// Launch requests take priority over ordinary movement actions, except downing/death.
	if (bDownedDamage && CurrentMovementState != EMovementState::EMS_Dead &&
		CurrentMovementState != EMovementState::EMS_Downed)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
	}
	else if (!ConsumePendingLaunch()) TickState(DeltaTime);
	ConsumePendingImpulse();
	if (CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Airborne)
		SetIsDashing(false);
	if (CurrentMovementState == EMovementState::EMS_Downed || CurrentMovementState == EMovementState::EMS_Dead)
	{
		bPendingLaunchXY = bPendingLaunchZ = false;
		if (CurrentMovementState == EMovementState::EMS_Dead) PendingMovementImpulse = FVector::ZeroVector;
		ClearJumpBuffer();
	}

	if (!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer) || TickResetRevision != MovementResetRevision) return;
	UpdateDecompressionVelocity(DeltaTime);
	UpdateExternalAccelerationVelocity(DeltaTime);

	bool bDashFinished = false;
	const bool bDashFrame = bIsDashing;
	FVector DisplacementCorrection = AdvanceDash(DeltaTime, bDashFinished);
	DisplacementCorrection += AdvanceGroundImpulse(DeltaTime);
	if (CurrentMovementState == EMovementState::EMS_Airborne)
	{
		// Exact constant-acceleration displacement for ordinary free flight.
		DisplacementCorrection.Z += AdvanceAirVertical(DeltaTime);
		JumpBoostWindowRemaining = FMath::Max(0.f, JumpBoostWindowRemaining - DeltaTime);
	}

	if (TickResetRevision != MovementResetRevision || !IsValid(UpdatedComponent)) return;
	const FVector PreMoveVelocity = Velocity;
	const FVector PreMoveTotalVelocity = Velocity + GetContinuousExternalVelocity() + GroundImpulseVelocity;
	const FVector MovementStart = UpdatedComponent->GetComponentLocation();
	const uint32 ObservationRevision = MovementObservationRevision;
	PenetrationCorrection = FVector::ZeroVector;
	bMeasuringMovement = true;
	if (CurrentMovementState == EMovementState::EMS_Mantle)
	{
		MoveMantle(DeltaTime);
	}
	else
	{
		const float LocomotionTime = CurrentMovementState == EMovementState::EMS_WallRun ? WallRunStepSeconds : DeltaTime;
		MoveWithCollisions(PreMoveVelocity * LocomotionTime + (GetContinuousExternalVelocity() + GroundImpulseVelocity) * DeltaTime + DisplacementCorrection,
			CurrentMovementState == EMovementState::EMS_Move && IsGrounded());
	}
	bMeasuringMovement = false;
	if (!IsValid(UpdatedComponent)) return;
	// A hit/overlap callback can load a save or teleport during the sweep.
	// Do not measure that discontinuity or finalize the old floor transition.
	if (ObservationRevision != MovementObservationRevision) return;
	ActualVelocity = (UpdatedComponent->GetComponentLocation() - MovementStart - PenetrationCorrection) / DeltaTime;
	if (ActualVelocity.ContainsNaN()) ActualVelocity = FVector::ZeroVector;

	// Floor snapping is a contact correction, not locomotion displacement.
	RefreshGroundInfo(true);
	if (bDashFrame && bIsDashing) FinishDashFrame(PreMoveVelocity);
	if (CurrentMovementState == EMovementState::EMS_Airborne)
		AirborneCarrySpeed = FMath::Min(AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
	FinishMovement(PreMoveVelocity, PreMoveTotalVelocity);
	if (ObservationRevision != MovementObservationRevision) return;
	if (bDashFrame && bDashFinished && bIsDashing) SetIsDashing(false);
	if (ObservationRevision != MovementObservationRevision) return;
	SyncStaminaActivity(bDashFrame);
	UpdateComponentVelocity();
	if (IsValid(UpdatedComponent)) UpdatedComponent->ComponentVelocity = ActualVelocity;
	if (bPrintMovementDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(2, 0.f, FColor::Cyan,
			FString::Printf(TEXT("Actual speed: %.1f | Floor distance: %.2f | Walkable: %d"),
				ActualVelocity.Size(), GroundInfo.FloorDistance, GroundInfo.bWalkableFloor ? 1 : 0));
	}
}

void UPlayerMovementComponent::UpdateDecompressionVelocity(float DeltaTime)
{
	if (!IsValid(CharacterPlayer) || CharacterPlayer->IsDead() || !PawnOwner->HasAuthority() ||
		!GetWorld() || DeltaTime <= 0.f)
	{
		ResetDecompressionVelocity();
		return;
	}
	FVector Pull = FVector::ZeroVector;
	if (const UDecompressionSubsystem* System = GetWorld()->GetSubsystem<UDecompressionSubsystem>())
		Pull = System->GetPullAcceleration(UpdatedComponent->GetComponentLocation(), PawnOwner);

	if (Pull.ContainsNaN()) Pull = FVector::ZeroVector;
	const FVector InputDirection = Input.WorldInputDir.GetSafeNormal2D();
	const FVector PullDirection = Pull.GetSafeNormal2D();
	const double Opposition = FMath::Clamp(-FVector::DotProduct(InputDirection, PullDirection), 0.0, 1.0);
	Pull *= FMath::Lerp(1.0, static_cast<double>(FMath::Clamp(CounterInputPullScale, 0.f, 1.f)), Opposition);

	DecompressionVelocity = IntegrateDampedVelocity(DecompressionVelocity, Pull, DecompressionDamping, MaxDecompressionSpeed, DeltaTime);
	if (DecompressionVelocity.IsNearlyZero(0.5) && Pull.IsNearlyZero(0.5)) ResetDecompressionVelocity();
}

void UPlayerMovementComponent::TickState(float DeltaTime)
{
	switch (CurrentMovementState)
	{
	case EMovementState::EMS_Move:
		TickMove(DeltaTime);
		break;
	case EMovementState::EMS_Slide:
		TickSlide(DeltaTime);
		break;
	case EMovementState::EMS_Airborne:
		TickAirborne(DeltaTime);
		break;
	case EMovementState::EMS_WallRun:
		TickWallRun(DeltaTime);
		break;
	case EMovementState::EMS_Mantle:
		TickMantle(DeltaTime);
		break;
	case EMovementState::EMS_Downed:
		TickDowned(DeltaTime);
		break;
	case EMovementState::EMS_Dead:
		TickDead(DeltaTime);
		break;
	default:
		// UE_LOG(LogTemp, Error, TEXT("CurrentMovementState not valid"));
		break;
	}
}

void UPlayerMovementComponent::CrouchCapsule(float DeltaTime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Current = Capsule->GetUnscaledCapsuleHalfHeight();
	const float Target = FMath::Max(Capsule->GetUnscaledCapsuleRadius(), CrouchCapsuleHalfHeight);
	bIsCrouching = true;
	if (Current <= Target + 0.01f) return;
	float Next = FMath::FInterpTo(Current, Target, DeltaTime, 7.f);
	if (FMath::Abs(Next - Target) <= 0.1f) Next = Target;
	ResizeCapsuleSafely(Next);
}

void UPlayerMovementComponent::UnCrouchCapsule(float DeltaTime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Current = Capsule->GetUnscaledCapsuleHalfHeight();
	const float Target = FMath::Max(Capsule->GetUnscaledCapsuleRadius(), DefaultCapsuleHalfHeight);
	if (Current < Target - 0.01f)
	{
		float Next = FMath::FInterpTo(Current, Target, DeltaTime, 7.f);
		if (FMath::Abs(Next - Target) <= 0.1f) Next = Target;
		ResizeCapsuleSafely(Next);
	}
	// Remain crouched while expanding or blocked, not just while Ctrl is held.
	bIsCrouching = Capsule->GetUnscaledCapsuleHalfHeight() < Target - 0.01f;
}

float UPlayerMovementComponent::FMovementSpeedBlend::Update(float Target, float SlowdownTime, float RecoveryTime, float DeltaTime)
{
	if (Target != TargetValue)
	{
		Start = Value;
		TargetValue = Target;
		Elapsed = 0.f;
	}
	if (Value == Target) return Value;

	const float BlendTime = Target < Start ? SlowdownTime : RecoveryTime;
	Elapsed += DeltaTime;
	const float Alpha = FMath::IsFinite(BlendTime) && BlendTime > 0.f
		? FMath::Clamp(Elapsed / BlendTime, 0.f, 1.f) : 1.f;
	Value = Alpha >= 1.f ? Target
		: FMath::Lerp(Start, Target, FMath::SmoothStep(0.f, 1.f, Alpha));
	return Value;
}

void UPlayerMovementComponent::UpdateWeaponMovementSpeedMultiplier(float DeltaTime)
{
	const UInventorySystemComponent* Inventory = IsValid(CharacterPlayer) && !CharacterPlayer->IsDead()
		? CharacterPlayer->GetInventorySystemComponent() : nullptr;
	const auto SafeMultiplier = [](float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.05f, 1.f) : 1.f; };
	const float ReloadTarget = SafeMultiplier(IsValid(Inventory) ? Inventory->GetReloadMovementSpeedMultiplier() : 1.f);
	const float FiringTarget = SafeMultiplier(IsValid(Inventory) ? Inventory->GetFiringMovementSpeedMultiplier() : 1.f);
	const float ReloadMultiplier = ReloadSpeedBlend.Update(ReloadTarget, ReloadSlowdownBlendTime, ReloadRecoveryBlendTime, DeltaTime);
	const float FiringMultiplier = FiringSpeedBlend.Update(FiringTarget, FiringSlowdownBlendTime, FiringRecoveryBlendTime, DeltaTime);
	// Use the stronger slowdown when firing and reload transitions overlap.
	WeaponMovementSpeedMultiplier = FMath::Min(ReloadMultiplier, FiringMultiplier);
}

void UPlayerMovementComponent::TickMove(float DeltaTime)
{
	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (!IsGrounded())
	{
		BeginGroundFall();
		TryPrimaryJump();
		return;
	}
	if (Input.bCrouchHeld)
	{
		bIsCrouching = true;
		bIsRunning = false;
		if (!bIsDashing && Velocity.Size() >= RunSpeed - 50.f && Velocity.Size() > CrouchSpeed &&
			GroundHit.ImpactNormal.Z >= MinWalkableFloorZ)
		{
			SlideStartDirection = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal();
			Velocity = SlideStartDirection * (Velocity.Size() + (bHasRecentlySlid ? 0.f : SlideAdditionalSpeed * GetVoluntarySpeedMultiplier()));
			SetMovementState(EMovementState::EMS_Slide);
			TickSlide(DeltaTime);
			return;
		}
		CrouchCapsule(DeltaTime);
	}
	else UnCrouchCapsule(DeltaTime);
	RefreshGroundInfo();
	if (!IsGrounded()) { BeginGroundFall(); TryPrimaryJump(); return; }
	if (bHasRecentlySlid)
	{
		SlideResetTimer += DeltaTime;
		if (SlideResetTimer >= SlideBoostResetDelay)
		{
			bHasRecentlySlid = false;
			SlideResetTimer = 0.f;
		}
	}
	if (bIsDashing && FVector::DotProduct(Input.WorldInputDir, Velocity.GetSafeNormal2D()) < 0.0)
	{
		SetIsDashing(false);
		Velocity = FVector::ZeroVector;
	}
	if (!bIsDashing)
	{
		const float WishSpeed = GetGroundWishSpeed() * Input.MoveMagnitude;
		if (Input.MoveMagnitude <= KINDA_SMALL_NUMBER)
		{
			const double Speed = FMath::Max(0.0, Velocity.Size() - Deceleration * DeltaTime);
			Velocity = Velocity.GetSafeNormal() * Speed;
		}
		else
		{
			Velocity = (Velocity + Input.WorldInputDir * (Acceleration * Input.MoveMagnitude * DeltaTime))
				.GetClampedToMaxSize(WishSpeed);
		}
		Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal() * Velocity.Size();
	}
	if (TryPrimaryJump()) return;
	TryStartDash();
}


void UPlayerMovementComponent::TickSlide(float DeltaTime)
{
	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (!IsGrounded())
	{
		BeginGroundFall();
		TryPrimaryJump();
		return;
	}
	if (TryPrimaryJump()) return;
	if (TryStartDash())
	{
		SetMovementState(EMovementState::EMS_Move);
		return;
	}
	if (!Input.bCrouchHeld)
	{
		UnCrouchCapsule(DeltaTime);
		SetMovementState(EMovementState::EMS_Move);
		return;
	}
	CrouchCapsule(DeltaTime);
	RefreshGroundInfo();
	if (!IsGrounded()) { BeginGroundFall(); return; }
	SlideStateElapsedTime += DeltaTime;
	const FVector Normal = GroundHit.ImpactNormal;
	const FVector CurrentDir = FVector::VectorPlaneProject(Velocity, Normal).GetSafeNormal();
	const FVector Downhill = FVector::VectorPlaneProject(FVector::DownVector, Normal).GetSafeNormal();
	const float Speed = Velocity.Size();
	if (CurrentDir.IsNearlyZero() || Speed <= CrouchSpeed)
	{
		SetMovementState(EMovementState::EMS_Move);
		return;
	}
	const bool bDownhill = bAllowSustainedDownhillSlide && !Downhill.IsNearlyZero() &&
		Normal.Z < FMath::Cos(FMath::DegreesToRadians(SlideDownhillMinAngle)) &&
		FVector::DotProduct(CurrentDir, Downhill) > 0.05;
	FVector Direction = CurrentDir;
	if (SlideStateElapsedTime <= SlideInitialWindow)
		Direction = FVector::VectorPlaneProject(SlideStartDirection, Normal).GetSafeNormal();
	else if (bDownhill)
		Direction = FMath::VInterpNormalRotationTo(CurrentDir, Downhill, DeltaTime, 40.f).GetSafeNormal();
	if (Direction.IsNearlyZero()) Direction = CurrentDir;
	float NewSpeed = Speed;
	if (!bDownhill)
	{
		SlideElapsedTime = FMath::Min(SlideElapsedTime + DeltaTime, SlideMaxDuration);
		NewSpeed = FMath::Max(CrouchSpeed, Speed - SlideDecelerationAmount * DeltaTime);
	}
	Velocity = Direction * NewSpeed;
	if (NewSpeed <= CrouchSpeed + KINDA_SMALL_NUMBER || (!bDownhill && SlideElapsedTime >= SlideMaxDuration))
		SetMovementState(EMovementState::EMS_Move);
}


void UPlayerMovementComponent::TickAirborne(float DeltaTime)
{
	ElapsedTimeFromSurface += DeltaTime;
	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (Input.bCrouchHeld) CrouchCapsule(DeltaTime);
	else UnCrouchCapsule(DeltaTime);
	if (bCoyoteTimeActivated && GetWorld()->GetTimeSeconds() - AirborneStartTime > CoyoteTime)
	{
		bCoyoteTimeActivated = false;
		CurrentJumpCount = MaxJumpCount;
	}
	// A real coyote jump takes precedence over wall/mantle acquisition.
	if (TryPrimaryJump()) return;
	if (IsGrounded() && Velocity.Z + GetContinuousExternalVelocity().Z <= 0.0) return;
	FHitResult PreWallRightHit;
	FHitResult PreWallLeftHit;
	FCollisionQueryParams PreWallParams;
	PreWallParams.AddIgnoredActor(CharacterPlayer);
	FVector TraceStart = CharacterPlayer->GetActorLocation();
	FVector TraceRightEnd = TraceStart + CharacterPlayer->GetActorRightVector() * PreWallRunDetectionRange;
	FVector TraceLeftEnd = TraceStart + CharacterPlayer->GetActorRightVector() * (-PreWallRunDetectionRange);
	bool bPreWallRightHit = GetWorld()->SweepSingleByChannel(PreWallRightHit, TraceStart, TraceRightEnd, CharacterPlayer->GetActorQuat(),
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(40.f), PreWallParams);

	bool bPreWallLeftHit = GetWorld()->SweepSingleByChannel(PreWallLeftHit, TraceStart, TraceLeftEnd, CharacterPlayer->GetActorQuat(),
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(40.f), PreWallParams);

	if (bPreWallRightHit && IsRunnableWall(PreWallRightHit) && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallRightHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallRightHit.ImpactNormal, FVector::DownVector).GetSafeNormal();
		SetWallCameraTarget(WallRunDirection, EWallRunSide::EWRS_Right);
	}
	else if (bPreWallLeftHit && IsRunnableWall(PreWallLeftHit) && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallLeftHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallLeftHit.ImpactNormal, FVector::UpVector).GetSafeNormal();
		SetWallCameraTarget(WallRunDirection, EWallRunSide::EWRS_Left);
	}
	else
	{
		bControllerTilting = false;
	}

	if (GetWorld()->GetTimeSeconds() >= WallRunReentryTime && CanWallRun())
	{
		WallRunEnterMode = Velocity.Z >= 0.0 ? EWallRunEnter::EWRE_Upward :
			(Velocity.Z < -800.0 ? EWallRunEnter::EWRE_Downward : EWallRunEnter::EWRE_Neutral);
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_WallRun);
		TickWallRun(DeltaTime);
		return;
	}
	if (TryStartMantle()) return;
	if (!bIsDashing) UpdateAirControl(DeltaTime);
	ApplyJumpHorizontalBoost();
}


void UPlayerMovementComponent::TickWallRun(float DeltaTime)
{
	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (Input.bCrouchHeld || CurrentWallRunSide == EWallRunSide::EWRS_None ||
		WallRunElapsedTime >= WallRunMaxDuration)
	{
		ExitWallRun(true);
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerWallRunContact), false, PawnOwner);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const float Radius = CharacterPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Normal2D = CurrentWallHit.ImpactNormal.GetSafeNormal2D();
	const float ProbeRadius = 10.f;
	const float Range = FMath::Max(0.f, Radius + WallRunContactGap - ProbeRadius);
	GetWorld()->SweepSingleByChannel(Hit, Start, Start - Normal2D * Range,
		FQuat::Identity, WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(ProbeRadius), Params);
	// Don't adopt a floor, ceiling or a perpendicular forward obstacle as the running wall.
	if (!IsRunnableWall(Hit) || FVector::DotProduct(Hit.ImpactNormal, CurrentWallHit.ImpactNormal) < 0.5)
	{
		ExitWallRun(false);
		return;
	}
	CurrentWallHit = Hit;
	const bool bLeft = CurrentWallRunSide == EWallRunSide::EWRS_Left;
	const FVector Tangent = FVector::CrossProduct(Hit.ImpactNormal, bLeft ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
	const FVector Forward = CharacterPlayer->GetActorForwardVector().GetSafeNormal2D();
	const double ViewAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Tangent, Forward), -1.0, 1.0)));
	const double ViewSide = FVector::CrossProduct(Tangent, Forward).Z;
	if ((bLeft ? Input.MovementInput2D.X > 0.1 : Input.MovementInput2D.X < -0.1) ||
		(ViewAngle > 60.0 && (bLeft ? ViewSide > 0.0 : ViewSide < 0.0)))
	{
		ExitWallRun(true);
		return;
	}
	// Wall jump is a distinct action, not an additional primary jump count.
	if (HasBufferedJump())
	{
		ClearJumpBuffer();
		Velocity = FVector(Velocity.X, Velocity.Y, 0.0) + Hit.ImpactNormal.GetSafeNormal2D() * WallRunJumpNormalForce + FVector::UpVector * WallJumpZVelocity;
		bWallJumpAirBoost = true;
		JumpBoostWindowRemaining = 0.f;
		StartJumpHold();
		CurrentJumpCount = MaxJumpCount;
		SetMovementState(EMovementState::EMS_Airborne);
		OnWallJumpDelegate.Broadcast();
		return;
	}
	const float RemainingTime = FMath::Max(0.f, WallRunMaxDuration - WallRunElapsedTime);
	const float StepTime = FMath::Min(DeltaTime, RemainingTime);
	WallRunStepSeconds = StepTime;
	bControllerTilting = true;
	SetWallCameraTarget(Tangent, CurrentWallRunSide);
	// Gameplay heading assistance (not camera roll/pose); preserve the existing wall steering.
	const double YawDelta = FMath::FindDeltaAngleDegrees(Tangent.Rotation().Yaw, CharacterPlayer->GetControlRotation().Yaw);
	if (bLeft ? YawDelta < 0.0 : YawDelta > 0.0) CharacterPlayer->AddControllerYawInput((bLeft ? 20.f : -20.f) * StepTime);
	if (bIsDeceleratingZ)
	{
		Velocity.Z = FMath::FInterpConstantTo(static_cast<float>(Velocity.Z), 0.f, StepTime, GravityScale);
		bIsDeceleratingZ = !FMath::IsNearlyZero(Velocity.Z);
	}
	const float SignedSpeed = static_cast<float>(FVector::DotProduct(Velocity, Tangent));
	const float Axis = FMath::Clamp(static_cast<float>(Input.MovementInput2D.Y), -1.f, 1.f);
	const float Target = (Axis >= 0.f ? Axis * WallRunMaxSpeed : Axis * WallRunBackwardMaxSpeed) * GetVoluntarySpeedMultiplier();
	const bool bReversing = SignedSpeed * Target < 0.f;
	const float Rate = bReversing || FMath::Abs(Target) < FMath::Abs(SignedSpeed) ? WallRunDeceleration : WallRunAcceleration;
	const float NewSpeed = FMath::FInterpConstantTo(SignedSpeed, Target, StepTime, Rate);
	Velocity.X = Tangent.X * NewSpeed;
	Velocity.Y = Tangent.Y * NewSpeed;
	if (!bIsDeceleratingZ)
		Velocity.Z = FMath::IsNearlyZero(Axis) ? FMath::Max(Velocity.Z - 0.2 * GravityScale * StepTime, -300.0) : 0.0;
	WallRunElapsedTime += StepTime;
	if (FMath::IsNearlyZero(Axis) && FMath::Abs(NewSpeed) <= WallRunExitSpeed) ExitWallRun(true);
	// Timeout is finalized after the actual move (see FinishMovement).
}


void UPlayerMovementComponent::TickMantle(float DeltaTime)
{
	MantleElapsedTime += DeltaTime;
	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (MantleWaypointIndex == INDEX_NONE || MantleElapsedTime >= MantleTimeout || Input.bCrouchHeld ||
		HasPendingLaunch())
	{
		AbortMantle();
	}
}

void UPlayerMovementComponent::TickDowned(float DeltaTime)
{
	const float ElapsedTime = GetWorld()->GetTimeSeconds() - DownedStartTime;

	if (ElapsedTime >= DownedDuration)
	{
		SetMovementState(IsGrounded() ? EMovementState::EMS_Move : EMovementState::EMS_Airborne);
		return;
	}


	if (!IsGrounded())
	{
		const float MaxHorizontalSpeed = DashEndSpeed;

		if (Velocity.Size2D() > MaxHorizontalSpeed)
		{
			const FVector Horizontal = Velocity.GetSafeNormal2D() * MaxHorizontalSpeed;
			Velocity.X = Horizontal.X;
			Velocity.Y = Horizontal.Y;
		}

		Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, -MaxFallVerticalSpeed);
	}
	else
	{
		Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, DeltaTime, 3.f);
	}
}

void UPlayerMovementComponent::TickDead(float DeltaTime)
{
	// Death presentation is owned by UPlayerCameraComponent.
	// Preserve gravity for an airborne death, but never accept locomotion input.
	Velocity.X = 0.f;
	Velocity.Y = 0.f;
	if (!IsGrounded())
	{
		Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, -MaxFallVerticalSpeed);
	}
	else
	{
		Velocity = FVector::ZeroVector;
	}
}

bool UPlayerMovementComponent::CanWallRun()
{
	if (Input.bCrouchHeld || bIsCrouching || !GroundImpulseVelocity.IsNearlyZero(1.0) || Velocity.Size2D() < WallRunMinEntrySpeed ||
		GetWorld()->GetTimeSeconds() < WallRunReentryTime) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerWallRunEntry), false, PawnOwner);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector Right = PawnOwner->GetActorRightVector().GetSafeNormal2D();
	const float ProbeRadius = 10.f;
	const float Range = FMath::Max(0.f, CharacterPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius() + WallRunContactGap - ProbeRadius);
	FHitResult RightHit, LeftHit;
	GetWorld()->SweepSingleByChannel(RightHit, Start, Start + Right * Range, FQuat::Identity,
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(ProbeRadius), Params);
	GetWorld()->SweepSingleByChannel(LeftHit, Start, Start - Right * Range, FQuat::Identity,
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(ProbeRadius), Params);
	const auto CanUse = [&](const FHitResult& Hit, bool bLeft)
		{
			if (!IsRunnableWall(Hit)) return false;
			const FVector Tangent = FVector::CrossProduct(Hit.ImpactNormal, bLeft ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
			// Sideways impact alone is not sufficient to start wall running.
			return FVector::DotProduct(Velocity, Tangent) >= WallRunMinEntrySpeed &&
				FVector::DotProduct(Velocity.GetSafeNormal2D(), Hit.ImpactNormal.GetSafeNormal2D()) <= 0.05 &&
				CheckWallCooldown({ Hit, GetWorld()->GetTimeSeconds() });
		};
	const bool bRight = CanUse(RightHit, false), bLeft = CanUse(LeftHit, true);
	if (!bRight && !bLeft) return false;
	const bool bChooseLeft = bLeft && (!bRight || LeftHit.Distance <= RightHit.Distance);
	CurrentWallRunSide = bChooseLeft ? EWallRunSide::EWRS_Left : EWallRunSide::EWRS_Right;
	CurrentWallHit = bChooseLeft ? LeftHit : RightHit;
	const FVector Tangent = FVector::CrossProduct(CurrentWallHit.ImpactNormal,
		bChooseLeft ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
	WallRunEnterSpeed2D = static_cast<float>(FVector::DotProduct(Velocity, Tangent));
	return true;
}


bool UPlayerMovementComponent::CheckWallCooldown(const FWallInfo& InWallInfo)
{
	const double CurrentTime = GetWorld()->GetTimeSeconds();
	for (const FWallInfo& CooldownWall : CooldownWalls)
	{
		if (CurrentTime - CooldownWall.TimeStamp >= WallCooldown) continue;

		const double Dot = FMath::Clamp(FVector::DotProduct(
			InWallInfo.Hit.ImpactNormal, CooldownWall.Hit.ImpactNormal), -1.0, 1.0);
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(Dot));
		const double XYDistance = FVector::Dist2D(InWallInfo.Hit.ImpactPoint, CooldownWall.Hit.ImpactPoint);

		// One matching active cooldown is sufficient to reject this wall.
		// A different wall must not short-circuit the remaining checks.
		if (Angle <= 15.0 && XYDistance < 2000.0) return false;
	}
	return true;
}

void UPlayerMovementComponent::UpdateWallCooldowns()
{
	CooldownWalls.RemoveAllSwap([this](const FWallInfo& CooldownWall)
		{
			return GetWorld()->GetTimeSeconds() - CooldownWall.TimeStamp >= WallCooldown;
		});
}

void UPlayerMovementComponent::OnMovementStateChanged(EMovementState OldState, EMovementState NewState)
{
	switch (OldState)
	{
	case EMovementState::EMS_Move:
	{
		SlideResetTimer = 0.f;
		break;
	}

	case EMovementState::EMS_Airborne:
		bControllerTilting = false;
		WallCameraTargetRoll = 0.f;
		bWallJumpAirBoost = false;
		bShouldKeepSlideSpeed = false;
		bCoyoteTimeActivated = false;
		bCanExtendJump = false;
		JumpBoostWindowRemaining = 0.f;
		AirborneCarrySpeed = 0.f;
		break;
	case EMovementState::EMS_WallRun:
	{
		OnWallRunEndDelegate.Broadcast();
		WallRunElapsedTime = 0.f;
		bIsDeceleratingZ = false;

		if (!bResettingMovement && CurrentWallHit.IsValidBlockingHit())
			CooldownWalls.Add({ CurrentWallHit, GetWorld()->GetTimeSeconds() });

		WallRunReentryTime = GetWorld()->GetTimeSeconds() + WallJumpBuffer;
		bControllerTilting = false;
		WallCameraTargetRoll = 0.f;
		CurrentWallRunSide = EWallRunSide::EWRS_None;
		CurrentWallHit = FHitResult();
		bCoyoteTimeActivated = false;
		CurrentJumpCount = MaxJumpCount;
		break;
	}

	case EMovementState::EMS_Mantle:
		ResetMantlePath();
		break;
	case EMovementState::EMS_Slide:
	{
		OnSlideEndDelegate.Broadcast();
		// This is for slide direction.
		SlideStateElapsedTime = 0.f;
		SlideElapsedTime = 0.f;
		SlideResetTimer = 0.f;
	}
	break;
	case EMovementState::EMS_Downed:
		break;
	case EMovementState::EMS_Dead:
		break;
	default:
		break;
	}

	switch (NewState)
	{
	case EMovementState::EMS_Move:
	{
		CurrentJumpCount = 0;
		bCoyoteTimeActivated = false;
		bCanExtendJump = false;
		JumpBoostWindowRemaining = 0.f;
		AirborneCarrySpeed = 0.f;
		OnMoveDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Airborne:
	{
		ElapsedTimeFromSurface = 0.f;
		AirborneCarrySpeed = FMath::Max(static_cast<float>(Velocity.Size2D()), bIsDashing ? DashEndSpeed : 0.f);
		if (!bCoyoteTimeActivated) CurrentJumpCount = MaxJumpCount;
		OnAirborneDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_WallRun:
	{
		bHasRecentlySlid = false;
		SlideElapsedTime = 0.f;

		const FVector Tangent = FVector::CrossProduct(CurrentWallHit.ImpactNormal,
			CurrentWallRunSide == EWallRunSide::EWRS_Left ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
		Velocity.X = Tangent.X * WallRunEnterSpeed2D * GetVoluntarySpeedMultiplier();
		Velocity.Y = Tangent.Y * WallRunEnterSpeed2D * GetVoluntarySpeedMultiplier();
		WallRunElapsedTime = 0.f;
		CurrentJumpCount = MaxJumpCount;

		if (WallRunEnterMode == EWallRunEnter::EWRE_Upward)
		{
			bIsDeceleratingZ = true;
			Velocity.Z = 700.f;
		}
		else if (WallRunEnterMode == EWallRunEnter::EWRE_Downward)
		{
			bIsDeceleratingZ = true;
			Velocity.Z = -700.f;
		}
		else if (WallRunEnterMode == EWallRunEnter::EWRE_Neutral)
		{
			bIsDeceleratingZ = false;
			Velocity.Z = 0.f;
		}
		OnWallRunDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Mantle:
	{
		OnMantleDelegate.Broadcast();
		bHasRecentlySlid = false;
		SlideElapsedTime = 0.f;
		break;
	}
	case EMovementState::EMS_Slide:
	{
		bHasRecentlySlid = true;
		CurrentJumpCount = 0;
		bCoyoteTimeActivated = false;
		bCanExtendJump = false;
		JumpBoostWindowRemaining = 0.f;
		AirborneCarrySpeed = 0.f;
		SlideElapsedTime = 0.f;
		SlideStateElapsedTime = 0.f;
		SlideResetTimer = 0.f;
		SlideDecelerationAmount = FMath::Max(0.f, static_cast<float>(Velocity.Size()) - CrouchSpeed) / FMath::Max(SlideMaxDuration, 0.01f);
		OnSlideDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Downed:
	{
		ClearJumpBuffer();
		bCanExtendJump = false;
		bIsRunning = false;
		bPendingLaunchXY = bPendingLaunchZ = false;
		PendingLaunchVelocity = FVector::ZeroVector;
		SetIsDashing(false);
		DownedStartTime = GetWorld()->GetTimeSeconds();
		// if (OldState == EMovementState::EMS_Move)
		// {
		// 	Velocity = FVector::ZeroVector;
		// }

		OnDownedDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Dead:
	{
		ClearDeathMovementState();
		DeathStartTime = GetWorld()->GetTimeSeconds();
		break;
	}
	default:
		break;
	}

	if (!bResettingMovement && OldState == EMovementState::EMS_Airborne && (NewState == EMovementState::EMS_Move || NewState == EMovementState::EMS_Slide))
	{
		OnLandDelegate.Broadcast(LastVelocityBeforeLand.Z);
	}

}

bool UPlayerMovementComponent::IsGrounded()
{
	RefreshGroundInfo();
	return GroundInfo.bWalkableFloor && GroundInfo.FloorDistance >= 0.f &&
		GroundInfo.FloorDistance <= GroundContactTolerance;
}

FPlayerGroundInfo UPlayerMovementComponent::GetGroundInfo()
{
	RefreshGroundInfo();
	return GroundInfo;
}

void UPlayerMovementComponent::NotifyDamageData(const FDamageParams& DamageInfo)
{
	// CharacterPlayer supplies actual applied HP loss, after mitigation and critical damage.
	if (bDeadRequested || CurrentMovementState == EMovementState::EMS_Dead ||
		!IsValid(CharacterPlayer) || CharacterPlayer->IsDead() || !GetWorld() ||
		!FMath::IsFinite(DamageInfo.DamageAmount) || DamageInfo.DamageAmount <= 0.f) return;
	const bool bEnvironmental = IsEnvironmentalDamage(DamageInfo.DamageType);
	if (bEnvironmental && (!FMath::IsFinite(DamageInfo.ImpulseMagnitude) || DamageInfo.ImpulseMagnitude <= 0.f)) return;
	ReceivedDamageType = DamageInfo.DamageType;
	const bool bCharge = DamageInfo.DamageType == EGameDamageType::Charge;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bCharge && CurrentMovementState != EMovementState::EMS_Downed && !bDownedDamage)
	{
		bDownedDamage = true;
		InvincibleUntil = Now + DownedInvincibleDuration;
		bIsInvincible = DownedInvincibleDuration > 0.f;
	}
	else if (!bCharge && !bEnvironmental)
	{
		DamageSlowUntil = Now + DamageSlowDebuffDuration;
		bDamageSlowDebuff = DamageSlowDebuffDuration > 0.f;
	}

	// HitDirection is the travel direction; ImpulseDirection is explicit only when
	// an impulse magnitude is supplied (projectiles otherwise store surface normal).
	const bool bExplicitImpulse = FMath::IsFinite(DamageInfo.ImpulseMagnitude) && DamageInfo.ImpulseMagnitude > 0.f;
	FVector Direction = bExplicitImpulse ? DamageInfo.ImpulseDirection : DamageInfo.HitDirection;
	if (Direction.ContainsNaN() || Direction.IsNearlyZero()) Direction = DamageInfo.HitDirection;
	if (Direction.ContainsNaN() || Direction.IsNearlyZero())
	{
		if (IsValid(DamageInfo.DamageCauser)) Direction = CharacterPlayer->GetActorLocation() - DamageInfo.DamageCauser->GetActorLocation();
	}
	Direction = Direction.ContainsNaN() ? FVector::ZeroVector : Direction.GetSafeNormal();
	const float RequestedSpeed = bExplicitImpulse ? DamageInfo.ImpulseMagnitude : (bCharge ? DefaultChargeKnockbackSpeed : 0.f);
	ReceivedDamageDirection = Direction;
	ReceivedDamageForce = FMath::Clamp(RequestedSpeed, 0.f, FMath::Max(0.f, MaxDamageKnockbackSpeed));
	if (ReceivedDamageForce > 0.f && !Direction.IsNearlyZero()) QueueMovementImpulse(Direction * ReceivedDamageForce);
}


void UPlayerMovementComponent::NotifyGravityLaunchForce(const FVector& Direction, float ForceAmount)
{
	// Preserve the legacy direction * amount convention.
	if (!Direction.ContainsNaN() && FMath::IsFinite(ForceAmount)) QueueLaunchVelocity(Direction * ForceAmount, true, true);
}


void UPlayerMovementComponent::NotifyJumpPadLaunchForce(float ForceAmount)
{
	if (FMath::IsFinite(ForceAmount)) QueueLaunchVelocity(FVector(0.0, 0.0, ForceAmount), false, true);
}


//void UPlayerMovementComponent::NotifyMovementDataModification(const TArray<FPlayerMovementDataModifier>& Modifiers)
//{
//	bMovementDataModificationRequested = true;
//	MovementDataModifiers = Modifiers;
//}
//
//void UPlayerMovementComponent::NotifyMovementKeyHoldModification(const TArray<FPlayerKeyHoldModifier>& Modifiers)
//{
//	bMovementKeyHoldModificationRequested = true;
//	KeyHoldModifiers = Modifiers;
//}

void UPlayerMovementComponent::NotifyResetModification()
{
	bMovementModificationResetRequested = true;
}

void UPlayerMovementComponent::NotifyDeath()
{
	bRespawnRequested = false;
	bDeadRequested = true;
}


void UPlayerMovementComponent::SetMovementInputVector(const FVector2D& InMovementInputVector)
{
	MovementInputVector = InMovementInputVector;
}

void UPlayerMovementComponent::SetMovementState(EMovementState NewState)
{
	if (CurrentMovementState == NewState) return;
	// Only a pending explicit recovery may leave the terminal death state.
	if (CurrentMovementState == EMovementState::EMS_Dead &&
		(!bRespawnRequested || !IsValid(CharacterPlayer) || CharacterPlayer->IsDead())) return;
	PreviousMovementState = CurrentMovementState;
	CurrentMovementState = NewState;

	OnMovementStateChanged(PreviousMovementState, NewState);
}

void UPlayerMovementComponent::SetJumpPressed(bool bPressed)
{
	if (bJumpPressed == bPressed) return;
	bJumpPressed = bPressed;
	if (bPressed) bJumpPressPending = true;
	else bJumpReleasePending = true;
}


void UPlayerMovementComponent::SetShiftPressed(bool bPressed)
{
	if (bShiftPressed == bPressed) return;
	bShiftPressed = bPressed;
	if (bPressed) bShiftPressPending = true;
	else bShiftReleasePending = true;
}



void UPlayerMovementComponent::SetCrouchPressed(bool bPressed)
{
	if (bCrouchPressed == bPressed) return;
	bCrouchPressed = bPressed;
	if (bPressed) bCrouchPressPending = true;
	else bCrouchReleasePending = true;
}


bool UPlayerMovementComponent::FindGroundPoint(FVector& OutPoint)
{
	if (!IsValid(PawnOwner) || !GetWorld()) return false;
	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(PawnOwner);
	FVector TraceStart = PawnOwner->GetActorLocation();
	FVector TraceEnd = TraceStart + FVector(0, 0, -GroundPointDetectionLength);
	bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECollisionChannel::ECC_WorldStatic, Params);

	if (bHit)
	{
		OutPoint = Hit.ImpactPoint;
		// DrawDebugSphere(GetWorld(), Hit.ImpactPoint, 5.f, 10, FColor::Green, false);
	}

	return bHit;
}

float UPlayerMovementComponent::GetDashGauge() const
{
	// Compatibility only: an old 0..2 gauge read from the current unified pool.
	// If you need exact dash availability, call UStaminaComponent::CanDash().
	if (!StaminaComponent) return 0.f;
	const float Cost = StaminaComponent->GetDashStaminaCost();
	return Cost <= KINDA_SMALL_NUMBER ? 2.f :
		FMath::Clamp(StaminaComponent->GetCurrentStamina() / Cost, 0.f, 2.f);
}

void UPlayerMovementComponent::SyncStaminaActivity(bool bDashFrame)
{
	if (!IsValid(StaminaComponent)) return;
	const bool bActive = CurrentMovementState != EMovementState::EMS_Dead &&
		CurrentMovementState != EMovementState::EMS_Downed && !CharacterPlayer->IsDead();
	if (!bIsDashing && bIsRunning && !StaminaComponent->CanRun()) bIsRunning = false;
	const bool bDashActive = bDashFrame || bIsDashing;
	const bool bDrain = bActive && CurrentMovementState == EMovementState::EMS_Move &&
		bIsRunning && !bDashActive && Input.MovementInput2D.Y > 0.f &&
		FVector::DotProduct(ActualVelocity, Input.WorldInputDir) > 1.0 && Velocity.Size2D() > 1.0;
	// Recovery and running drain are mutually exclusive. No recovery during dash, downed or dead.
	StaminaComponent->SetMovementActivity(bDrain, bActive && !bDashActive && !bDrain);
}


void UPlayerMovementComponent::CacheInput()
{
	const bool bPreviousJump = Input.bJumpPressed;
	const bool bPreviousShift = Input.bShiftPressed;
	const bool bPreviousCrouch = Input.bCrouchHeld;
	FVector Raw = ConsumeInputVector();
	if (Raw.ContainsNaN()) Raw = FVector::ZeroVector;
	Input.WorldInputDir = Raw.GetSafeNormal2D();
	Input.MoveMagnitude = FMath::Clamp(static_cast<float>(Raw.Size2D()), 0.f, 1.f);
	Input.MovementInput2D = MovementInputVector;
	Input.bJumpPressed = bJumpPressed;
	Input.bShiftPressed = bShiftPressed;
	Input.bCrouchHeld = bCrouchPressed;


	if (bMovementKeyHoldActive)
	{
		float InputAxisX = (MovementTriggerKeyMap[EMovementTriggerKey::A] ? -1.f : 0.f) +
			(MovementTriggerKeyMap[EMovementTriggerKey::D] ? 1.f : 0.f);

		float InputAxisY = (MovementTriggerKeyMap[EMovementTriggerKey::S] ? -1.f : 0.f) +
			(MovementTriggerKeyMap[EMovementTriggerKey::W] ? 1.f : 0.f);

		Input.MovementInput2D.X += !FMath::IsNearlyZero(InputAxisX) ? InputAxisX : 0.f;
		Input.MovementInput2D.X = FMath::Clamp(Input.MovementInput2D.X, -1.f, 1.f);

		Input.MovementInput2D.Y += !FMath::IsNearlyZero(InputAxisY) ? InputAxisY : 0.f;
		Input.MovementInput2D.Y = FMath::Clamp(Input.MovementInput2D.Y, -1.f, 1.f);


		const FRotator YawRot(0.f, PlayerController->GetControlRotation().Yaw, 0.f);
		const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
		const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

		FVector WorldDir = Forward * Input.MovementInput2D.Y + Right * Input.MovementInput2D.X;
		Input.WorldInputDir = WorldDir.GetSafeNormal2D();
		Input.MoveMagnitude = FMath::Clamp(static_cast<float>(WorldDir.Size2D()), 0.f, 1.f);

		Input.bJumpPressed = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Space) || Input.bJumpPressed;
		Input.bShiftPressed = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Shift) || Input.bShiftPressed;
		Input.bCrouchHeld = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Ctrl) || Input.bCrouchHeld;
	}
	Input.bJumpHeld = Input.bJumpPressed;
	Input.bShiftHeld = Input.bShiftPressed;
	Input.bJumpJustPressed = bJumpPressPending || (!bPreviousJump && Input.bJumpPressed);
	Input.bJumpJustReleased = bJumpReleasePending || (bPreviousJump && !Input.bJumpPressed);
	Input.bShiftJustPressed = bShiftPressPending || (!bPreviousShift && Input.bShiftPressed);
	Input.bShiftJustReleased = bShiftReleasePending || (bPreviousShift && !Input.bShiftPressed);
	Input.bCrouchJustPressed = bCrouchPressPending || (!bPreviousCrouch && Input.bCrouchHeld);
	Input.bCrouchJustReleased = bCrouchReleasePending || (bPreviousCrouch && !Input.bCrouchHeld);
	bJumpPressPending = bJumpReleasePending = bShiftPressPending = bShiftReleasePending = false;
	bCrouchPressPending = bCrouchReleasePending = false;
	if (Input.bJumpJustPressed)
	{
		bJumpBuffered = true;
		JumpBufferExpiresAt = GetWorld()->GetTimeSeconds() + JumpBuffer;
	}
	else if (bJumpBuffered && GetWorld()->GetTimeSeconds() > JumpBufferExpiresAt) ClearJumpBuffer();
}

void UPlayerMovementComponent::UpdateDamageFlags()
{
	const double Now = GetWorld()->GetTimeSeconds();
	bDamageSlowDebuff = Now < DamageSlowUntil;
	bIsInvincible = Now < InvincibleUntil;
}


void UPlayerMovementComponent::UpdateDependentMovementData()
{
	MinWalkableFloorZ = FMath::Cos(FMath::DegreesToRadians(MaxWalkableFloorAngle));
	GravityAcceleration = FVector::DownVector * GravityScale;
	PrimaryJumpZVelocity = FMath::Sqrt(2 * GravityScale * PrimaryJumpHeight);
	ExtraJumpZVel = FMath::Sqrt(2 * GravityScale * ExtraJumpHeight);
	//DoubleJumpZVelocity = FMath::Sqrt(2 * GravityScale * DoubleJumpHeight);
	WallJumpZVelocity = FMath::Sqrt(2 * GravityScale * WallJumpHeight);
}

// Phase 2 collision helpers are implemented below; the old multi-frame
// wall-climbing Step state is intentionally no longer used.

void UPlayerMovementComponent::SetWallCameraTarget(const FVector& WallRunDirection, EWallRunSide WallRunSide)
{
	const FVector Forward = CharacterPlayer->GetActorForwardVector().GetSafeNormal2D();
	const double Dot = FMath::Clamp(FVector::DotProduct(Forward, WallRunDirection.GetSafeNormal2D()), -1.0, 1.0);
	const double Angle = FMath::RadiansToDegrees(FMath::Acos(Dot));
	const float Sign = WallRunSide == EWallRunSide::EWRS_Left ? 1.f : -1.f;
	bControllerTilting = WallRunSide != EWallRunSide::EWRS_None;
	WallCameraTargetRoll = bControllerTilting ? Sign * WallRunCameraTiltAngle * static_cast<float>(1.0 - FMath::Clamp(Angle / 90.0, 0.0, 1.0)) : 0.f;
}


void UPlayerMovementComponent::ApplyMovementDataModifiers()
{
	//if (bMovementDataModificationRequested)
	//{
	//	bMovementDataModificationRequested = false;
	//	if (MovementDataModifiers.IsEmpty()) return;

	//	for (auto Modifier : MovementDataModifiers)
	//	{
	//		*MovementDataTypeMap.FindRef(Modifier.DataType) = Modifier.ModifiedValue;
	//	}

	//	UpdateDependentMovementData();
	//}
}

void UPlayerMovementComponent::ApplyKeyHoldModifiers()
{
	//if (bMovementKeyHoldModificationRequested)
	//{
	//	bMovementKeyHoldModificationRequested = false;
	//	if (KeyHoldModifiers.IsEmpty()) return;

	//	for (auto Modifier : KeyHoldModifiers)
	//	{
	//		MovementTriggerKeyMap[Modifier.Key] = true;
	//	}
	//	bMovementKeyHoldActive = true;
	//}
}

void UPlayerMovementComponent::SetIsDashing(bool bNewIsDashing)
{
	if (bIsDashing == bNewIsDashing) return;
	bIsDashing = bNewIsDashing;
	OnIsDashingChanged(bNewIsDashing);
}

void UPlayerMovementComponent::OnIsDashingChanged(bool bNewIsDashing)
{
	ElapsedTimeFromDash = 0.f;
	DashElapsedSeconds = 0.0;
	DashCollisionScale = 1.f;
	if (bNewIsDashing)
	{
		OnDashDelegate.Broadcast(MovementInputVector);
	}
	else
	{
		OnDashEndDelegate.Broadcast();
	}
}


void UPlayerMovementComponent::ApplyMovementDataTable()
{
	if (!IsValid(MovementDataTable))
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement: MovementDataTable missing; using component defaults."));
		return;
	}
	const FPlayerMovementRow* Row = MovementDataTable->FindRow<FPlayerMovementRow>("Player", "");
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement: Player row missing; using component defaults."));
		return;
	}
	GravityScale = Row->GravityScale;
	WalkSpeed = Row->WalkSpeed;
	DashStartSpeed = Row->DashStartSpeed;
	DashEndSpeed = Row->DashEndSpeed;
	DashDecelerationTime = Row->DashDecelerationTime;
	// FPlayerMovementRow::DashCooldown is legacy gauge data. Dash recovery is now
	// fully owned by the character's UStaminaComponent DataTable settings.
	RunSpeed = Row->RunSpeed;
	CrouchSpeed = Row->CrouchSpeed;
	ReloadSlowdownBlendTime = Row->ReloadSlowdownBlendTime;
	ReloadRecoveryBlendTime = Row->ReloadRecoveryBlendTime;
	FiringSlowdownBlendTime = Row->FiringSlowdownBlendTime;
	FiringRecoveryBlendTime = Row->FiringRecoveryBlendTime;
	CrouchHeightScale = Row->CrouchHeightScale;
	PrimaryJumpHeight = Row->PrimaryJumpHeight;
	ExtraJumpHeight = Row->ExtraJumpHeight;
	WallJumpHeight = Row->WallJumpHeight;
	JumpHorizontalBoost = Row->JumpHorizontalBoost;
	JumpBoostInputWindow = Row->JumpBoostInputWindow;
	MaxJumpHoldTime = Row->MaxJumpHoldTime;
	Acceleration = Row->Acceleration;
	Deceleration = Row->Deceleration;
	AirDirectionInterpSpeed = Row->AirDirectionInterpSpeed;
	AirAcceleration = Row->AirAcceleration;
	AirDeceleration = Row->AirDeceleration;
	MaxFallVerticalSpeed = Row->MaxFallVerticalSpeed;
	MaxWalkableFloorAngle = Row->MaxWalkableFloorAngle;
	MaxStepHeight = Row->MaxStepHeight;
	WallRunMaxDuration = Row->WallRunMaxDuration;
	WallRunAcceleration = Row->WallRunAcceleration;
	WallRunDeceleration = Row->WallRunDeceleration;
	WallRunMaxSpeed = Row->WallRunMaxSpeed;
	WallRunBackwardMaxSpeed = Row->WallRunBackwardMaxSpeed;
	WallRunJumpAirSpeed2D = Row->WallRunJumpAirSpeed2D;
	WallRunJumpNormalForce = Row->WallRunJumpNormalForce;
	WallRunCameraTiltAngle = Row->WallRunCameraTiltAngle;
	PreWallRunDetectionRange = Row->PreWallRunDetectionRange;
	WallRunCameraTiltInterpSpeed = Row->WallRunCameraTiltInterpSpeed;
	WallRunTiltRecoverCurve = Row->WallRunTiltRecoverCurve;
	SlideInitialWindow = Row->SlideInitialWindow;
	SlideMaxDuration = Row->SlideMaxDuration;
	SlideAdditionalSpeed = Row->SlideAdditionalSpeed;
	GroundPointDetectionLength = Row->GroundPointDetectionLength;
	CoyoteTime = Row->CoyoteTime;
	DamageSlowDebuffMultiplier = Row->DamageSlowDebuffMultiplier;
	DamageSlowDebuffDuration = Row->DamageSlowDebuffDuration;
	DownedDuration = Row->DownedDuration;
	DownedInvincibleDuration = Row->DownedInvincibleDuration;
	MaxDecompressionSpeed = FMath::Max(0.f, Row->MaxDecompressionSpeed);
	DecompressionDamping = FMath::Max(0.1f, Row->DecompressionDamping);
	CounterInputPullScale = FMath::Clamp(Row->CounterInputPullScale, 0.f, 1.f);

}

void UPlayerMovementComponent::ValidateMovementData()
{
	// Keep valid Blueprint/DataTable tuning; replace only invalid values.
	auto Validate = [](float& Value, float Fallback, float Min, float Max)
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
			{
				Value = Fallback;
			}
		};
	Validate(GravityScale, 1500.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(DashDecelerationTime, 0.4f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(WallRunMaxDuration, 2.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(SlideMaxDuration, 1.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(WalkSpeed, 600.f, 0.f, TNumericLimits<float>::Max());
	Validate(RunSpeed, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(CrouchSpeed, 400.f, 0.f, TNumericLimits<float>::Max());
	Validate(DashStartSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(DashEndSpeed, 1500.f, 0.f, TNumericLimits<float>::Max());
	Validate(PrimaryJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(ExtraJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpHorizontalBoost, 20000.f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpBoostInputWindow, 0.1f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxJumpHoldTime, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(Acceleration, 8000.f, 0.f, TNumericLimits<float>::Max());
	Validate(Deceleration, 8000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirAcceleration, 5000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirDeceleration, 2000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirDirectionInterpSpeed, 10.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxFallVerticalSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxStepHeight, 30.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundContactTolerance, 2.5f, 0.1f, 20.f);
	Validate(GroundSnapDistance, 8.f, GroundContactTolerance, 100.f);
	GroundSnapDistance = FMath::Max(GroundSnapDistance, GroundContactTolerance);
	Validate(MantleMinHeight, 25.f, 0.f, 1000.f);
	Validate(MantleMaxHeight, 200.f, MantleMinHeight, 1000.f);
	MantleMaxHeight = FMath::Max(MantleMaxHeight, MantleMinHeight);
	Validate(MantleMoveSpeed, 800.f, 1.f, 10000.f);
	Validate(MantleTimeout, 1.f, 0.1f, 30.f);
	Validate(WallRunAcceleration, 4000.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunDeceleration, 2000.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunMaxSpeed, 1200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunBackwardMaxSpeed, 100.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunJumpAirSpeed2D, 1400.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunJumpNormalForce, 1800.f, 0.f, TNumericLimits<float>::Max());
	Validate(PreWallRunDetectionRange, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunCameraTiltInterpSpeed, 5.f, 0.f, TNumericLimits<float>::Max());
	Validate(SlideInitialWindow, 0.65f, 0.f, TNumericLimits<float>::Max());
	Validate(SlideAdditionalSpeed, 700.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundPointDetectionLength, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(CoyoteTime, 0.2f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpBuffer, 0.1f, 0.f, 2.f);
	Validate(JumpBoostReferenceTime, 1.f / 60.f, 0.f, 1.f);
	Validate(WallJumpBuffer, 0.5f, 0.f, 10.f);
	Validate(WallRunMinEntrySpeed, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunExitSpeed, 10.f, 0.f, TNumericLimits<float>::Max());
	WallRunExitSpeed = FMath::Min(WallRunExitSpeed, WallRunMinEntrySpeed);
	Validate(WallRunMaxNormalZ, 0.35f, 0.f, 0.9f);
	Validate(WallRunContactGap, 20.f, 0.f, 200.f);
	Validate(SlideDownhillMinAngle, 3.f, 0.f, 89.f);
	Validate(DefaultChargeKnockbackSpeed, 600.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxDamageKnockbackSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundImpulseDamping, 8.f, 0.1f, TNumericLimits<float>::Max());
	Validate(ExternalAccelerationDamping, 4.f, 0.1f, TNumericLimits<float>::Max());
	Validate(MaxExternalAccelerationSpeed, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(DamageSlowDebuffDuration, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(DownedDuration, 2.f, 0.f, TNumericLimits<float>::Max());
	Validate(DownedInvincibleDuration, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(ReloadSlowdownBlendTime, 0.20f, 0.f, TNumericLimits<float>::Max());
	Validate(ReloadRecoveryBlendTime, 0.30f, 0.f, TNumericLimits<float>::Max());
	Validate(FiringSlowdownBlendTime, 0.12f, 0.f, TNumericLimits<float>::Max());
	Validate(FiringRecoveryBlendTime, 0.20f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxDecompressionSpeed, 500.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxWalkableFloorAngle, 50.f, 0.f, 89.9f);
	Validate(DamageSlowDebuffMultiplier, 0.3f, 0.f, 1.f);
	Validate(CounterInputPullScale, 0.65f, 0.f, 1.f);
	Validate(DecompressionDamping, 4.f, 0.1f, TNumericLimits<float>::Max());
	Validate(CrouchHeightScale, 0.5f, KINDA_SMALL_NUMBER, 1.f);
	Validate(WallRunCameraTiltAngle, 15.f, 0.f, TNumericLimits<float>::Max());
	const UCapsuleComponent* Capsule = IsValid(CharacterPlayer) ? CharacterPlayer->GetCapsuleComponent() : nullptr;
	const float FallbackRadius = IsValid(Capsule) ? Capsule->GetUnscaledCapsuleRadius() : 40.f;
	const float FallbackHalfHeight = IsValid(Capsule) ? Capsule->GetUnscaledCapsuleHalfHeight() : 90.f;
	Validate(DefaultCapsuleRadius, FallbackRadius, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(DefaultCapsuleHalfHeight, FallbackHalfHeight, DefaultCapsuleRadius, TNumericLimits<float>::Max());
	DefaultCapsuleHalfHeight = FMath::Max(DefaultCapsuleHalfHeight, DefaultCapsuleRadius);
	Validate(CrouchCapsuleHalfHeight, FMath::Clamp(40.f, DefaultCapsuleRadius, DefaultCapsuleHalfHeight),
		DefaultCapsuleRadius, DefaultCapsuleHalfHeight);
}

void UPlayerMovementComponent::ConsumeDeadRequest()
{
	if (!bDeadRequested && !CharacterPlayer->IsDead()) return;
	bDeadRequested = false;
	bRespawnRequested = false;
	SetMovementState(EMovementState::EMS_Dead);
}

void UPlayerMovementComponent::ClearDeathMovementState()
{
	Velocity = FVector::ZeroVector;
	ResetDecompressionVelocity();
	bIsRunning = false;
	bIsStepping = false;
	StepWallHit = FHitResult();
	StepFloorHit = FHitResult();
	LastVelocityBeforeStep = FVector::ZeroVector;
	ClearExternalMovementRequests();
	bDownedDamage = false;
	bDamageSlowDebuff = false;
	bIsInvincible = false;
	DamageSlowUntil = InvincibleUntil = 0.0;
	ReceivedDamageType = EGameDamageType::None;
	ReceivedDamageDirection = FVector::ZeroVector;
	ReceivedDamageForce = 0.f;
	bControllerTilting = false;
	WallCameraTargetRoll = 0.f;
	bIsDeceleratingZ = false;
	CurrentWallRunSide = EWallRunSide::EWRS_None;
	CurrentWallHit = FHitResult();
	WallRunElapsedTime = 0.f;
	CooldownWalls.Reset();
	bWallJumpAirBoost = false;
	bShouldKeepSlideSpeed = false;
	bHasRecentlySlid = false;
	SlideStateElapsedTime = 0.f;
	SlideElapsedTime = 0.f;
	SlideResetTimer = 0.f;
	LastSlideSpeedBeforeAirborne = FVector::ZeroVector;
	ResetMantlePath();
	ResetMovementObservation();
	CurrentJumpCount = MaxJumpCount;
	AirborneCarrySpeed = 0.f;
	WallRunReentryTime = 0.0;
	ElapsedTimeFromSurface = 0.f;
	bCoyoteTimeActivated = false;
	bCanExtendJump = false;
	CurrJumpHoldTime = 0.f;
	JumpBoostWindowRemaining = 0.f;
	MovementInputVector = FVector2D::ZeroVector;
	Input = FCachedInput();
	bMovementKeyHoldActive = false;
	bMovementKeyHoldModificationRequested = false;
	for (auto& Pair : MovementTriggerKeyMap) Pair.Value = false;
	ResetInputState();
	ReloadSpeedBlend = {};
	FiringSpeedBlend = {};
	WeaponMovementSpeedMultiplier = 1.f;
	SetIsDashing(false);
	ElapsedTimeFromDash = 0.f;
	DashElapsedSeconds = 0.0;
	DashCollisionScale = 1.f;
	// Keep the actual capsule size: standing up under a ceiling is unsafe.
	if (IsValid(CharacterPlayer) && IsValid(CharacterPlayer->GetCapsuleComponent()))
	{
		bIsCrouching = CharacterPlayer->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
			< DefaultCapsuleHalfHeight - KINDA_SMALL_NUMBER;
	}
	if (IsValid(StaminaComponent))
	{
		StaminaComponent->SetMovementActivity(false, false);
	}
	UpdateComponentVelocity();
}

void UPlayerMovementComponent::NotifyRespawned()
{
	if (IsValid(CharacterPlayer) && CharacterPlayer->IsDead()) return;
	ResetMovementRuntime();
}


void UPlayerMovementComponent::ConsumeRuntimeReset()
{
	if (!bRuntimeResetRequested) return;
	bRuntimeResetRequested = false;
	bResettingMovement = true;
	ClearDeathMovementState();
	bDeadRequested = false;
	const bool bDead = CharacterPlayer->IsDead();
	bRespawnRequested = !bDead;
	RefreshGroundInfo(true);
	SetMovementState(bDead ? EMovementState::EMS_Dead :
		(IsGrounded() ? EMovementState::EMS_Move : EMovementState::EMS_Airborne));
	if (bDead) DeathStartTime = GetWorld()->GetTimeSeconds();
	bRespawnRequested = false;
	bResettingMovement = false;
	CooldownWalls.Reset();
	WallRunReentryTime = 0.0;
	if (CurrentMovementState == EMovementState::EMS_Move) CurrentJumpCount = 0;
}



void UPlayerMovementComponent::InitMovementDataTypeMap()
{
	MovementDataTypeMap.Add(EMovementDataType::GravityScale, &GravityScale);
	MovementDataTypeMap.Add(EMovementDataType::WalkSpeed, &WalkSpeed);
	MovementDataTypeMap.Add(EMovementDataType::DashStartSpeed, &DashStartSpeed);
	MovementDataTypeMap.Add(EMovementDataType::DashEndSpeed, &DashEndSpeed);
	MovementDataTypeMap.Add(EMovementDataType::DashDecelerationTime, &DashDecelerationTime);
	// DashCooldown no longer owns an independent gauge/recharge state.
	MovementDataTypeMap.Add(EMovementDataType::RunSpeed, &RunSpeed);
	MovementDataTypeMap.Add(EMovementDataType::CrouchSpeed, &CrouchSpeed);
	MovementDataTypeMap.Add(EMovementDataType::CrouchHeightScale, &CrouchHeightScale);
	MovementDataTypeMap.Add(EMovementDataType::PrimaryJumpHeight, &PrimaryJumpHeight);
	MovementDataTypeMap.Add(EMovementDataType::ExtraJumpHeight, &ExtraJumpHeight);
	MovementDataTypeMap.Add(EMovementDataType::WallJumpHeight, &WallJumpHeight);
	MovementDataTypeMap.Add(EMovementDataType::Acceleration, &Acceleration);
	MovementDataTypeMap.Add(EMovementDataType::Deceleration, &Deceleration);
	MovementDataTypeMap.Add(EMovementDataType::JumpHorizontalBoost, &JumpHorizontalBoost);
	MovementDataTypeMap.Add(EMovementDataType::AirDirectionInterpSpeed, &AirDirectionInterpSpeed);
	MovementDataTypeMap.Add(EMovementDataType::AirAcceleration, &AirAcceleration);
	MovementDataTypeMap.Add(EMovementDataType::AirDeceleration, &AirDeceleration);
	MovementDataTypeMap.Add(EMovementDataType::MaxFallVerticalSpeed, &MaxFallVerticalSpeed);
	MovementDataTypeMap.Add(EMovementDataType::MaxWalkableFloorAngle, &MaxWalkableFloorAngle);
	MovementDataTypeMap.Add(EMovementDataType::MaxStepHeight, &MaxStepHeight);
	MovementDataTypeMap.Add(EMovementDataType::MaxJumpHoldTime, &MaxJumpHoldTime);
	MovementDataTypeMap.Add(EMovementDataType::WallRunMaxDuration, &WallRunMaxDuration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunAcceleration, &WallRunAcceleration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunDeceleration, &WallRunDeceleration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunMaxDuration, &WallRunMaxDuration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunAcceleration, &WallRunAcceleration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunDeceleration, &WallRunDeceleration);
	MovementDataTypeMap.Add(EMovementDataType::WallRunMaxSpeed, &WallRunMaxSpeed);
	MovementDataTypeMap.Add(EMovementDataType::WallRunBackwardMaxSpeed, &WallRunBackwardMaxSpeed);
	MovementDataTypeMap.Add(EMovementDataType::WallRunJumpAirSpeed2D, &WallRunJumpAirSpeed2D);
	MovementDataTypeMap.Add(EMovementDataType::WallRunJumpNormalForce, &WallRunJumpNormalForce);
	MovementDataTypeMap.Add(EMovementDataType::WallRunCameraTiltAngle, &WallRunCameraTiltAngle);
	MovementDataTypeMap.Add(EMovementDataType::PreWallRunDetectionRange, &PreWallRunDetectionRange);
	MovementDataTypeMap.Add(EMovementDataType::WallRunCameraTiltInterpSpeed, &WallRunCameraTiltInterpSpeed);
	MovementDataTypeMap.Add(EMovementDataType::SlideInitialWindow, &SlideInitialWindow);
	MovementDataTypeMap.Add(EMovementDataType::SlideMaxDuration, &SlideMaxDuration);
	MovementDataTypeMap.Add(EMovementDataType::SlideAdditionalSpeed, &SlideAdditionalSpeed);
	MovementDataTypeMap.Add(EMovementDataType::GroundPointDetectionLength, &GroundPointDetectionLength);
	MovementDataTypeMap.Add(EMovementDataType::CoyoteTime, &CoyoteTime);
	MovementDataTypeMap.Add(EMovementDataType::DamageSlowDebuffMultiplier, &DamageSlowDebuffMultiplier);
	MovementDataTypeMap.Add(EMovementDataType::DamageSlowDebuffDuration, &DamageSlowDebuffDuration);
	MovementDataTypeMap.Add(EMovementDataType::DownedDuration, &DownedDuration);
	MovementDataTypeMap.Add(EMovementDataType::DownedInvincibleDuration, &DownedInvincibleDuration);
}

void UPlayerMovementComponent::InitMovementTriggerKeyMap()
{
	MovementTriggerKeyMap.Add(EMovementTriggerKey::Ctrl, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::Shift, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::Space, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::W, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::A, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::S, false);
	MovementTriggerKeyMap.Add(EMovementTriggerKey::D, false);
}


// -----------------------------------------------------------------------------
// Phase 2: capsule support, collision response and bounded parkour movement.
// All movement queries below use the UpdatedComponent's physical collision
// responses. WALL_TRACE_CHANNEL is used only to identify eligible mantle walls.
// -----------------------------------------------------------------------------

bool UPlayerMovementComponent::IsWalkableFloorHit(const FHitResult& Hit) const
{
	return Hit.IsValidBlockingHit() && Hit.ImpactNormal.Z >= MinWalkableFloorZ &&
		Hit.Normal.Z > KINDA_SMALL_NUMBER;
}

FPlayerGroundInfo UPlayerMovementComponent::QueryGround(const FVector& Location, float SearchDistance) const
{
	FPlayerGroundInfo Result;
	const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld() || !Capsule->IsQueryCollisionEnabled()) return Result;

	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	// Shrink only the outer shell; preserves the lower hemisphere center.
	// Avoid treating a side wall which is merely touching the capsule as a floor.
	const float Skin = FMath::Min(0.5f, Radius * 0.05f);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius - Skin, HalfHeight - Skin);
	const FVector Start = Location + FVector::UpVector * Skin;
	const FVector End = Location - FVector::UpVector * (SearchDistance + Skin * 2.f / FMath::Max(MinWalkableFloorZ, 0.1f));
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerGround), false, PawnOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	Params.AddIgnoredActor(PawnOwner);
	GetWorld()->SweepSingleByChannel(Result.Hit, Start, End, Capsule->GetComponentQuat(),
		Capsule->GetCollisionObjectType(), Shape, Params, Responses);
	Result.bBlockingHit = Result.Hit.bBlockingHit;
	Result.bWalkableFloor = IsWalkableFloorHit(Result.Hit);
	if (Result.Hit.IsValidBlockingHit())
	{
		// Shell shrink along the contact normal is converted into vertical distance.
		const double VerticalSkin = Skin / FMath::Max(Result.Hit.Normal.Z, 0.1);
		Result.FloorDistance = static_cast<float>(FMath::Max(0.0, Location.Z - Result.Hit.Location.Z - VerticalSkin));
		if (Result.FloorDistance > SearchDistance + KINDA_SMALL_NUMBER) Result.bWalkableFloor = false;
	}
	return Result;
}

void UPlayerMovementComponent::RefreshGroundInfo(bool bForce)
{
	const UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld())
	{
		bGroundCacheValid = false;
		GroundInfo = FPlayerGroundInfo();
		GroundHit = FHitResult();
		return;
	}
	const FVector Location = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Height = Capsule->GetScaledCapsuleHalfHeight();
	if (!bForce && bGroundCacheValid && GroundCacheFrame == GFrameCounter &&
		GroundCacheLocation.Equals(Location, 0.001) && GroundCacheRotation.Equals(Rotation, 0.0001) &&
		FMath::IsNearlyEqual(GroundCacheRadius, Radius) && FMath::IsNearlyEqual(GroundCacheHalfHeight, Height)) return;

	GroundInfo = QueryGround(Location, FMath::Max(GroundSnapDistance, GroundContactTolerance));
	GroundHit = GroundInfo.Hit;
	GroundCacheFrame = GFrameCounter;
	GroundCacheLocation = Location;
	GroundCacheRotation = Rotation;
	GroundCacheRadius = Radius;
	GroundCacheHalfHeight = Height;
	bGroundCacheValid = true;
}

void UPlayerMovementComponent::SnapToGround()
{
	if (!IsValid(UpdatedComponent) || !GroundInfo.bWalkableFloor ||
		GroundInfo.FloorDistance <= 0.5f || GroundInfo.FloorDistance > GroundSnapDistance) return;
	// Never pull a jumping or suction-lifted pawn back to the floor. Callers
	// only request this for supported states or a confirmed descending landing.
	if (GetContinuousExternalVelocity().Z > 1.f) return;
	FHitResult Hit;
	MoveUpdatedComponent(FVector::DownVector * (GroundInfo.FloorDistance - 0.5f),
		UpdatedComponent->GetComponentQuat(), true, &Hit);
	RefreshGroundInfo(true);
}

void UPlayerMovementComponent::ResetMovementObservation()
{
	++MovementObservationRevision;
	ActualVelocity = FVector::ZeroVector;
	LastVelocityBeforeLand = FVector::ZeroVector;
	PenetrationCorrection = FVector::ZeroVector;
	bMeasuringMovement = false;
	bGroundCacheValid = false;
	GroundInfo = FPlayerGroundInfo();
	GroundHit = FHitResult();
	// A world-space mantle route cannot survive a direct teleport.
	if (CurrentMovementState == EMovementState::EMS_Mantle)
	{
		// This method may be called during death cleanup or before BeginPlay.
		ResetMantlePath();
		if (!bResettingMovement && IsValid(CharacterPlayer) && IsValid(PlayerController) && IsValid(UpdatedComponent) && GetWorld()) AbortMantle();
	}
	if (IsValid(UpdatedComponent)) UpdatedComponent->ComponentVelocity = FVector::ZeroVector;
}

bool UPlayerMovementComponent::ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit,
	const FQuat& NewRotation)
{
	const FVector Before = IsValid(UpdatedComponent) ? UpdatedComponent->GetComponentLocation() : FVector::ZeroVector;
	const bool bResolved = Super::ResolvePenetrationImpl(Adjustment, Hit, NewRotation);
	if (bMeasuringMovement && IsValid(UpdatedComponent))
	{
		PenetrationCorrection += UpdatedComponent->GetComponentLocation() - Before;
	}
	bGroundCacheValid = false;
	return bResolved;
}

bool UPlayerMovementComponent::ResizeCapsuleSafely(float NewUnscaledHalfHeight)
{
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld() || !FMath::IsFinite(NewUnscaledHalfHeight)) return false;
	const float Radius = Capsule->GetUnscaledCapsuleRadius();
	const float OldHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const float NewHeight = FMath::Max(NewUnscaledHalfHeight, Radius);
	if (FMath::IsNearlyEqual(OldHeight, NewHeight)) return true;
	const float Scale = Capsule->GetShapeScale();
	if (Scale <= SMALL_NUMBER) return false;
	const FVector Start = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	// The capsule axis is used so the lower pole remains at the same position.
	FVector Delta = Rotation.GetUpVector() * ((NewHeight - OldHeight) * Scale);
	FVector Target = Start + Delta;
	const bool bExpanding = NewHeight > OldHeight;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerCapsuleResize), false, PawnOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	Params.AddIgnoredActor(PawnOwner);
	const FCollisionShape TargetShape = FCollisionShape::MakeCapsule(Radius * Scale, NewHeight * Scale);
	// Shrinking with a fixed lower pole stays inside the previous capsule.
	// For expansion test the final full shape, not an upward line/sphere.
	if (bExpanding && Capsule->IsQueryCollisionEnabled())
	{
		const auto IsBlocked = [&](const FVector& At)
			{
				return GetWorld()->OverlapBlockingTestByChannel(At, Rotation,
					Capsule->GetCollisionObjectType(), TargetShape, Params, Responses);
			};
		if (IsBlocked(Target))
		{
			// Permit a tiny floor-contact tolerance; still test the full shape.
			// This avoids an exact floor tangency preventing all uncrouching.
			Delta += Rotation.GetUpVector() * 0.5;
			Target = Start + Delta;
			if (IsBlocked(Target)) return false;
		}
	}

	bool bSuccess = false;
	{
		FScopedMovementUpdate Scope(Capsule, EScopedUpdate::DeferredUpdates);
		// Shrink before lowering the center; raise before expanding. Do not
		// request depenetration: a blocked posture change must be rolled back.
		if (!bExpanding) Capsule->SetCapsuleHalfHeight(NewHeight, false);
		FHitResult Hit;
		MoveUpdatedComponent(Delta, Rotation, true, &Hit);
		const bool bReached = !Hit.bBlockingHit && Capsule->GetComponentLocation().Equals(Target, 0.01);
		// Swept movement backs away slightly from a blocking floor. Accept a
		// small, nonpenetrating walkable contact only when reducing the shape.
		const bool bShrinkFloorContact = !bExpanding && IsWalkableFloorHit(Hit) &&
			Capsule->GetComponentLocation().Equals(Target, GroundContactTolerance);
		if (!bReached && !bShrinkFloorContact)
		{
			Scope.RevertMove();
			if (!bExpanding) Capsule->SetCapsuleHalfHeight(OldHeight, false);
		}
		else
		{
			if (bExpanding) Capsule->SetCapsuleHalfHeight(NewHeight, false);
			bSuccess = true;
		}
	}
	Capsule->UpdateOverlaps();
	bGroundCacheValid = false;
	return bSuccess;
}

namespace
{
	// A second corner hit must not reintroduce velocity into the first wall.
	// Project against the active planes, then stop if a valid result could not
	// be obtained. Magnitude can only decrease, never grow through clipping.
	void ClipPlayerVelocity(FVector& Value, const TArray<FVector, TInlineAllocator<3>>& Planes)
	{
		for (int32 Pass = 0; Pass < 4; ++Pass)
		{
			bool bChanged = false;
			for (const FVector& Normal : Planes)
			{
				const double Into = FVector::DotProduct(Value, Normal);
				if (Into < -KINDA_SMALL_NUMBER)
				{
					Value -= Normal * Into;
					bChanged = true;
				}
			}
			if (!bChanged) return;
		}
		for (const FVector& Normal : Planes)
		{
			if (FVector::DotProduct(Value, Normal) < -KINDA_SMALL_NUMBER)
			{
				Value = FVector::ZeroVector;
				return;
			}
		}
	}
}

void UPlayerMovementComponent::MoveWithCollisions(const FVector& Delta, bool bAllowStep)
{
	if (!IsValid(UpdatedComponent) || Delta.ContainsNaN()) return;
	FVector Remaining = Delta;
	const uint32 ObservationRevision = MovementObservationRevision;
	TArray<FVector, TInlineAllocator<3>> Planes;
	for (int32 Iteration = 0; Iteration < 3 && !Remaining.IsNearlyZero(0.001); ++Iteration)
	{
		FHitResult Hit;
		SafeMoveUpdatedComponent(Remaining, UpdatedComponent->GetComponentQuat(), true, Hit);
		if (!IsValid(UpdatedComponent) || ObservationRevision != MovementObservationRevision) return;
		if (!Hit.bBlockingHit) break;
		if (Hit.bStartPenetrating)
		{
			// SafeMove attempted recovery but could not establish a valid move.
			Velocity = FVector::ZeroVector;
			DecompressionVelocity = ExternalAccelerationVelocity = FVector::ZeroVector;
			GroundImpulseVelocity = FVector::ZeroVector;
			break;
		}
		Remaining *= FMath::Clamp(1.f - Hit.Time, 0.f, 1.f);
		if (Iteration == 0 && bAllowStep && !IsWalkableFloorHit(Hit) &&
			TryStepUp(Hit, Remaining)) return;

		FVector Normal = Hit.Normal.GetSafeNormal();
		if (Normal.IsNearlyZero()) break;
		const bool bGroundMotion = CurrentMovementState == EMovementState::EMS_Move ||
			CurrentMovementState == EMovementState::EMS_Slide;
		// Do not turn a horizontal ground move into upward travel on a steep wall.
		// Real upward airflow is still free to lift the player.
		if (bGroundMotion && !IsWalkableFloorHit(Hit) && Hit.ImpactNormal.Z >= 0.f &&
			!Normal.GetSafeNormal2D().IsNearlyZero())
		{
			Normal = Normal.GetSafeNormal2D();
			if (Velocity.Z > 0.f) Velocity.Z = 0.f;
			if (GetContinuousExternalVelocity().Z <= 1.f && Remaining.Z > 0.f) Remaining.Z = 0.f;
		}
		Planes.Add(Normal);
		ClipPlayerVelocity(Velocity, Planes);
		ClipPlayerVelocity(DecompressionVelocity, Planes);
		ClipPlayerVelocity(ExternalAccelerationVelocity, Planes);
		ClipPlayerVelocity(GroundImpulseVelocity, Planes);
		GroundImpulseVelocity.Z = 0.0;
		ClipPlayerVelocity(Remaining, Planes);
	}
	bGroundCacheValid = false;
}

bool UPlayerMovementComponent::TryStepUp(const FHitResult& BarrierHit, const FVector& RemainingDelta)
{
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || MaxStepHeight <= 0.f || !GroundInfo.bWalkableFloor ||
		GroundInfo.FloorDistance > GroundContactTolerance || GetContinuousExternalVelocity().Z > 1.f ||
		BarrierHit.ImpactNormal.Z < -0.01f ||
		Input.WorldInputDir.IsNearlyZero() || !IsValid(BarrierHit.GetComponent()) ||
		!BarrierHit.GetComponent()->CanCharacterStepUp(PawnOwner)) return false;
	const FVector Forward(RemainingDelta.X, RemainingDelta.Y, 0.0);
	if (Forward.IsNearlyZero(0.01) || FVector::DotProduct(Forward, BarrierHit.ImpactNormal) >= 0.0) return false;

	const FVector Start = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	const FVector BasePoint = GroundInfo.Hit.ImpactPoint;
	const FVector BaseNormal = GroundInfo.Hit.ImpactNormal;
	const float Lift = MaxStepHeight + GroundContactTolerance + 0.5f;
	FScopedMovementUpdate StepScope(Capsule, EScopedUpdate::DeferredUpdates);
	FHitResult UpHit;
	MoveUpdatedComponent(FVector::UpVector * Lift, Rotation, true, &UpHit);
	if (UpHit.bBlockingHit || !Capsule->GetComponentLocation().Equals(Start + FVector::UpVector * Lift, 0.01))
	{
		StepScope.RevertMove();
		return false;
	}
	FHitResult ForwardHit;
	MoveUpdatedComponent(Forward, Rotation, true, &ForwardHit);
	if (ForwardHit.bBlockingHit || !Capsule->GetComponentLocation().Equals(Start + FVector::UpVector * Lift + Forward, 0.01))
	{
		StepScope.RevertMove();
		return false;
	}
	FHitResult DownHit;
	MoveUpdatedComponent(FVector::DownVector * (Lift + GroundSnapDistance), Rotation, true, &DownHit);
	const FVector End = Capsule->GetComponentLocation();
	if (!IsWalkableFloorHit(DownHit) || !IsValid(DownHit.GetComponent()) ||
		!DownHit.GetComponent()->CanCharacterStepUp(PawnOwner) || BaseNormal.Z <= KINDA_SMALL_NUMBER)
	{
		StepScope.RevertMove();
		return false;
	}
	// Relative to the original floor plane, not the world's Z origin.
	const FVector Offset = DownHit.ImpactPoint - BasePoint;
	const double Height = FVector::DotProduct(Offset, BaseNormal) / BaseNormal.Z;
	if (Height <= 0.1 || Height > MaxStepHeight + 0.1 || End.Z - Start.Z > MaxStepHeight + GroundContactTolerance)
	{
		StepScope.RevertMove();
		return false;
	}
	const FPlayerGroundInfo NewGround = QueryGround(End, GroundContactTolerance);
	if (!NewGround.bWalkableFloor || NewGround.FloorDistance > GroundContactTolerance)
	{
		StepScope.RevertMove();
		return false;
	}
	bIsStepping = true; // diagnostic: step committed this tick, never a persistent mode
	StepWallHit = BarrierHit;
	StepFloorHit = DownHit;
	LastVelocityBeforeStep = Velocity;
	bGroundCacheValid = false;
	return true;
}

void UPlayerMovementComponent::FinishLanding(const FVector& PreMoveVelocity, const FVector& PreMoveTotalVelocity)
{
	if (!IsGrounded()) return;
	// Capture impact BEFORE floor collision removes downward velocity.
	LastVelocityBeforeLand = PreMoveTotalVelocity;
	LastVelocityBeforeLand.Z = FMath::Min(0.0, LastVelocityBeforeLand.Z);
	// Falling speed must not turn into extra horizontal slide/ground speed.
	FVector Horizontal(Velocity.X, Velocity.Y, 0.0);
	Horizontal = Horizontal.GetClampedToMaxSize(PreMoveVelocity.Size2D());
	const FVector FloorDirection = FVector::VectorPlaneProject(Horizontal, GroundHit.ImpactNormal).GetSafeNormal();
	const double Speed = Horizontal.Size();
	if (Input.bCrouchHeld && Speed >= RunSpeed && Speed > CrouchSpeed && !HasBufferedJump())
	{
		SlideStartDirection = FloorDirection;
		Velocity = FloorDirection * (Speed + (bHasRecentlySlid ? 0.f : SlideAdditionalSpeed * GetVoluntarySpeedMultiplier()));
		SetIsDashing(false);
		SlideResetTimer = 0.f;
		CrouchCapsule(0.f); // set the stance flag; interpolation starts next tick
		SetMovementState(EMovementState::EMS_Slide);
		return;
	}
	Velocity = FloorDirection * Speed;
	SetMovementState(EMovementState::EMS_Move);
	// Buffered press is consumed on the landing frame, after OnLand has fired.
	TryPrimaryJump();
}

void UPlayerMovementComponent::FinishMovement(const FVector& PreMoveVelocity, const FVector& PreMoveTotalVelocity)
{
	const EMovementState State = CurrentMovementState;
	if (State == EMovementState::EMS_Mantle)
	{
		if (!bMantleReachedTarget) return;
		SnapToGround();
		if (IsGrounded())
		{
			Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal);
			SetMovementState(EMovementState::EMS_Move);
		}
		else AbortMantle();
		return;
	}
	if (State == EMovementState::EMS_Move || State == EMovementState::EMS_Slide)
	{
		SnapToGround();
		if (!IsGrounded())
		{
			BeginGroundFall();
		}
		if (CurrentMovementState == EMovementState::EMS_Slide && Velocity.Size() <= CrouchSpeed + KINDA_SMALL_NUMBER)
			SetMovementState(EMovementState::EMS_Move);
		return;
	}
	if (State == EMovementState::EMS_WallRun && (!IsGrounded() || PreMoveTotalVelocity.Z > 0.0) &&
		(WallRunElapsedTime >= WallRunMaxDuration ||
			(PreMoveVelocity.Size2D() > WallRunExitSpeed && Velocity.Size2D() <= WallRunExitSpeed)))
	{
		ExitWallRun(true);
		return;
	}
	// Descending contact only. A floor probe alone must never cancel a jump.
	if (PreMoveTotalVelocity.Z > 0.0 || GetContinuousExternalVelocity().Z > 1.f ||
		!IsGrounded() || HasPendingLaunch()) return;
	SnapToGround();
	if (State == EMovementState::EMS_Airborne) FinishLanding(PreMoveVelocity, PreMoveTotalVelocity);
	else if (State == EMovementState::EMS_WallRun && IsGrounded())
	{
		Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal);
		SetMovementState(EMovementState::EMS_Move);
		TryPrimaryJump();
	}
	else if ((State == EMovementState::EMS_Downed || State == EMovementState::EMS_Dead) && IsGrounded())
	{
		if (Velocity.Z < 0.0) Velocity.Z = 0.0;
	}
}

bool UPlayerMovementComponent::TryStartMantle()
{
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld() || Input.MovementInput2D.Y <= 0.f ||
		Input.bCrouchHeld || bIsCrouching || HasPendingLaunch() || !GroundImpulseVelocity.IsNearlyZero(1.0) ||
		MantleMaxHeight <= 0.f) return false;
	const FVector Start = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	const FVector Forward = CharacterPlayer->GetActorForwardVector().GetSafeNormal2D();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const FCollisionShape Shape = Capsule->GetCollisionShape();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerMantleWall), false, PawnOwner);
	FHitResult Wall;
	GetWorld()->SweepSingleByChannel(Wall, Start, Start + Forward * Radius, Rotation,
		WALL_TRACE_CHANNEL, Shape, Params);
	if (!Wall.IsValidBlockingHit() || FMath::Abs(Wall.ImpactNormal.Z) >= MinWalkableFloorZ ||
		FVector::DotProduct(Forward, Wall.ImpactNormal) >= -0.1) return false;

	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	Params.AddIgnoredActor(PawnOwner);
	const double Ahead = FMath::Max(static_cast<double>(Radius),
		FVector::DotProduct(Wall.ImpactPoint - Start, Forward) + Radius + 3.0);
	const FVector AheadCenter = Start + Forward * Ahead;
	const FVector TopSearchStart = AheadCenter + FVector::UpVector * (MantleMaxHeight + 3.f);
	const FVector TopSearchEnd = AheadCenter + FVector::UpVector * FMath::Max(0.f, MantleMinHeight - 2.f);
	FHitResult Top;
	GetWorld()->SweepSingleByChannel(Top, TopSearchStart, TopSearchEnd, Rotation,
		Capsule->GetCollisionObjectType(), Shape, Params, Responses);
	if (!IsWalkableFloorHit(Top) || !IsValid(Top.GetComponent()) ||
		!Top.GetComponent()->CanCharacterStepUp(PawnOwner)) return false;
	const double Rise = Top.Location.Z - Start.Z;
	if (Rise < MantleMinHeight || Rise > MantleMaxHeight) return false;
	const FVector Target = Top.Location + FVector::UpVector * 0.5;
	const FVector Lift = FVector(Start.X, Start.Y, Target.Z + 2.0);
	const FVector Across = FVector(Target.X, Target.Y, Lift.Z);
	if (GetWorld()->OverlapBlockingTestByChannel(Target, Rotation, Capsule->GetCollisionObjectType(), Shape, Params, Responses)) return false;

	// Preflight the whole capsule path, not just a trace of the center point.
	const auto IsClear = [&](const FVector& From, const FVector& To)
		{
			FHitResult Hit;
			return !GetWorld()->SweepSingleByChannel(Hit, From, To, Rotation,
				Capsule->GetCollisionObjectType(), Shape, Params, Responses);
		};
	if (!IsClear(Start, Lift) || !IsClear(Lift, Across) || !IsClear(Across, Target)) return false;
	ResetMantlePath();
	MantleWaypointIndex = 0;
	MantleWallHit = Wall;
	MantleFloorHit = Top;
	MantleWaypoints[0] = Lift;
	MantleWaypoints[1] = Across;
	MantleWaypoints[2] = Target;
	Velocity = (Lift - Start).GetSafeNormal() * MantleMoveSpeed;
	SetIsDashing(false);
	SetMovementState(EMovementState::EMS_Mantle);
	return true;
}

void UPlayerMovementComponent::MoveMantle(float DeltaTime)
{
	if (!IsValid(UpdatedComponent)) return;
	if (MantleWaypointIndex < 0 || MantleWaypointIndex >= 3)
	{
		AbortMantle();
		return;
	}
	// Airflow is still independent of locomotion. Apply it with collision
	// handling before following the remaining path; changed geometry aborts.
	const uint32 ObservationRevision = MovementObservationRevision;
	if (!GetContinuousExternalVelocity().IsNearlyZero()) MoveWithCollisions(GetContinuousExternalVelocity() * DeltaTime, false);
	if (!IsValid(UpdatedComponent) || CurrentMovementState != EMovementState::EMS_Mantle ||
		ObservationRevision != MovementObservationRevision) return;
	double Budget = MantleMoveSpeed * DeltaTime;
	for (int32 Segment = 0; Segment < 3 && Budget > SMALL_NUMBER; ++Segment)
	{
		const FVector Start = UpdatedComponent->GetComponentLocation();
		const FVector ToTarget = MantleWaypoints[MantleWaypointIndex] - Start;
		const double Distance = ToTarget.Size();
		if (Distance <= 0.1)
		{
			if (++MantleWaypointIndex == 3) { bMantleReachedTarget = true; break; }
			continue;
		}
		const double Travel = FMath::Min(Distance, Budget);
		const FVector Direction = ToTarget / Distance;
		Velocity = Direction * MantleMoveSpeed;
		FHitResult Hit;
		// No depenetration/teleport through a newly closed door or obstruction.
		MoveUpdatedComponent(Direction * Travel, UpdatedComponent->GetComponentQuat(), true, &Hit);
		if (!IsValid(UpdatedComponent) || ObservationRevision != MovementObservationRevision) return;
		if (Hit.bBlockingHit)
		{
			if (MantleWaypointIndex == 2 && IsWalkableFloorHit(Hit) &&
				UpdatedComponent->GetComponentLocation().Equals(MantleWaypoints[2], GroundContactTolerance))
			{
				bMantleReachedTarget = true;
				MantleWaypointIndex = 3;
				break;
			}
			AbortMantle();
			return;
		}
		if (!UpdatedComponent->GetComponentLocation().Equals(Start + Direction * Travel, 0.01))
		{
			AbortMantle();
			return;
		}
		Budget -= Travel;
		if (Travel >= Distance - 0.01)
		{
			if (++MantleWaypointIndex == 3) { bMantleReachedTarget = true; break; }
		}
	}
	if (bMantleReachedTarget) Velocity = FVector::ZeroVector;
	bGroundCacheValid = false;
}

void UPlayerMovementComponent::AbortMantle()
{
	// No climb velocity may survive an aborted path.
	Velocity = FVector::ZeroVector;
	SetMovementState(EMovementState::EMS_Airborne);
}

void UPlayerMovementComponent::ResetMantlePath()
{
	MantleWallHit = FHitResult();
	MantleFloorHit = FHitResult();
	for (FVector& Point : MantleWaypoints) Point = FVector::ZeroVector;
	MantleWaypointIndex = INDEX_NONE;
	MantleElapsedTime = 0.f;
	bMantleReachedTarget = false;
}

// Phase 3: input edges, jump timing and frame-integrated movement actions.
void UPlayerMovementComponent::ClearMovementInput()
{
	MovementInputVector = FVector2D::ZeroVector;
	ConsumeInputVector();
	Input.MovementInput2D = FVector2D::ZeroVector;
	Input.WorldInputDir = FVector::ZeroVector;
	Input.MoveMagnitude = 0.f;
}

void UPlayerMovementComponent::ResetInputState()
{
	ClearMovementInput();
	Input = FCachedInput();
	bMovementKeyHoldActive = false;
	for (auto& Pair : MovementTriggerKeyMap) Pair.Value = false;
	bJumpPressed = bShiftPressed = bCrouchPressed = false;
	bJumpPressPending = bJumpReleasePending = bShiftPressPending = bShiftReleasePending = false;
	bCrouchPressPending = bCrouchReleasePending = false;
	ClearJumpBuffer();
	bCanExtendJump = false;
	CurrJumpHoldTime = 0.f;
	JumpBoostWindowRemaining = 0.f;
}

bool UPlayerMovementComponent::HasBufferedJump() const
{
	return bJumpBuffered && GetWorld() && GetWorld()->GetTimeSeconds() <= JumpBufferExpiresAt;
}

void UPlayerMovementComponent::ClearJumpBuffer()
{
	bJumpBuffered = false;
	JumpBufferExpiresAt = 0.0;
}

float UPlayerMovementComponent::GetGroundWishSpeed() const
{
	const float Gait = bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed);
	return Gait * GetVoluntarySpeedMultiplier();
}

float UPlayerMovementComponent::GetAirControlSpeed() const
{
	const float Gait = bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed);
	const float ControlSpeed = bWallJumpAirBoost ? FMath::Max(Gait, WallRunJumpAirSpeed2D) : Gait;
	return ControlSpeed * GetVoluntarySpeedMultiplier();
}

void UPlayerMovementComponent::BeginGroundFall()
{
	if (CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Slide) return;
	if (CurrentMovementState == EMovementState::EMS_Slide)
	{
		bShouldKeepSlideSpeed = true;
		LastSlideSpeedBeforeAirborne = Velocity;
	}
	// Coyote time is available only after losing actual ground support, not after a jump or wall exit.
	AirborneStartTime = GetWorld()->GetTimeSeconds();
	bCoyoteTimeActivated = CoyoteTime > 0.f && CurrentJumpCount == 0;
	bCanExtendJump = false;
	JumpBoostWindowRemaining = 0.f;
	SetMovementState(EMovementState::EMS_Airborne);
}

bool UPlayerMovementComponent::TryPrimaryJump()
{
	if (!HasBufferedJump() || CurrentJumpCount >= MaxJumpCount || bDownedDamage) return false;
	const bool bSlide = CurrentMovementState == EMovementState::EMS_Slide;
	const bool bGround = (CurrentMovementState == EMovementState::EMS_Move || bSlide) && IsGrounded();
	const bool bCoyote = CurrentMovementState == EMovementState::EMS_Airborne && bCoyoteTimeActivated &&
		GetWorld()->GetTimeSeconds() - AirborneStartTime <= CoyoteTime;
	if (!bGround && !bCoyote) return false;
	ClearJumpBuffer();
	CurrentJumpCount = MaxJumpCount;
	bCoyoteTimeActivated = false;
	if (bSlide)
	{
		bShouldKeepSlideSpeed = true;
		LastSlideSpeedBeforeAirborne = Velocity;
	}
	StartJumpHold();
	Velocity.Z = PrimaryJumpZVelocity;
	JumpBoostWindowRemaining = JumpBoostInputWindow;
	// Immediate directional jump boost also works if the late-input window is zero.
	if (!Input.WorldInputDir.IsNearlyZero())
	{
		if (!bSlide && !bIsDashing)
		{
			const FVector XY(Velocity.X, Velocity.Y, 0.0);
			const double Cap = FMath::Max(XY.Size(), static_cast<double>(GetGroundWishSpeed()));
			const FVector Boosted = (XY + Input.WorldInputDir * (JumpHorizontalBoost * JumpBoostReferenceTime * Input.MoveMagnitude)).GetClampedToMaxSize(Cap);
			Velocity.X = Boosted.X;
			Velocity.Y = Boosted.Y;
		}
		JumpBoostWindowRemaining = 0.f;
	}
	SetMovementState(EMovementState::EMS_Airborne);
	OnPrimaryJumpDelegate.Broadcast();
	return true;
}

void UPlayerMovementComponent::StartJumpHold()
{
	CurrJumpHoldTime = 0.f;
	bCanExtendJump = Input.bJumpHeld && MaxJumpHoldTime > 0.f;
}

void UPlayerMovementComponent::ApplyJumpHorizontalBoost()
{
	if (JumpBoostWindowRemaining <= 0.f || Input.WorldInputDir.IsNearlyZero()) return;
	JumpBoostWindowRemaining = 0.f;
	if (bIsDashing || bShouldKeepSlideSpeed) return;
	const FVector XY(Velocity.X, Velocity.Y, 0.0);
	const double Cap = FMath::Max(XY.Size(), static_cast<double>(FMath::Max(GetAirControlSpeed(), AirborneCarrySpeed)));
	const FVector Boosted = (XY + Input.WorldInputDir * (JumpHorizontalBoost * JumpBoostReferenceTime * Input.MoveMagnitude)).GetClampedToMaxSize(Cap);
	Velocity.X = Boosted.X;
	Velocity.Y = Boosted.Y;
}

void UPlayerMovementComponent::UpdateAirControl(float DeltaTime)
{
	FVector XY(Velocity.X, Velocity.Y, 0.0);
	const double Speed = XY.Size();
	if (Input.MoveMagnitude <= KINDA_SMALL_NUMBER)
	{
		if (bAirBrakeWithoutInput)
			XY = XY.GetSafeNormal() * FMath::Max(0.0, Speed - AirDeceleration * DeltaTime);
	}
	else
	{
		const double BaseCap = GetAirControlSpeed() * Input.MoveMagnitude;
		const double Cap = FMath::Max(BaseCap, static_cast<double>(AirborneCarrySpeed));
		const double Dot = FVector::DotProduct(XY.GetSafeNormal(), Input.WorldInputDir);
		const double Rate = Dot < 0.0 ? AirDeceleration : AirAcceleration;
		// Steer high momentum without an instantaneous normalization or direction flip.
		if (Speed > BaseCap && Dot >= 0.0 && AirDirectionInterpSpeed > 0.f)
		{
			const double Alpha = 1.0 - FMath::Exp(-static_cast<double>(AirDirectionInterpSpeed) * DeltaTime);
			const FVector Desired = Input.WorldInputDir * Speed;
			XY = FMath::Lerp(XY, Desired, Alpha);
		}
		XY += Input.WorldInputDir * (Rate * Input.MoveMagnitude * DeltaTime);
		// Never instantly discard inherited excess speed. Input can brake it down.
		XY = XY.GetClampedToMaxSize(FMath::Max(Cap, Speed));
	}
	Velocity.X = XY.X;
	Velocity.Y = XY.Y;
}

double UPlayerMovementComponent::AdvanceAirVertical(float DeltaTime)
{
	if (IsGrounded() && Velocity.Z <= 0.0 && GetContinuousExternalVelocity().Z <= 0.0) return 0.0;
	double Remaining = DeltaTime;
	double Z = Velocity.Z;
	double Distance = 0.0;
	const auto Integrate = [&](double Time, double AccelerationZ)
		{
			Distance += Z * Time + 0.5 * AccelerationZ * Time * Time;
			Z += AccelerationZ * Time;
		};
	if (bCanExtendJump && Input.bJumpHeld && Z > 0.0)
	{
		const double NetAcceleration = static_cast<double>(ExtraJumpZVel) - GravityScale;
		double Hold = FMath::Min(Remaining, static_cast<double>(FMath::Max(0.f, MaxJumpHoldTime - CurrJumpHoldTime)));
		if (NetAcceleration < 0.0) Hold = FMath::Min(Hold, Z / -NetAcceleration);
		Integrate(Hold, NetAcceleration);
		Remaining -= Hold;
		CurrJumpHoldTime += static_cast<float>(Hold);
		if (CurrJumpHoldTime >= MaxJumpHoldTime - KINDA_SMALL_NUMBER || Z <= KINDA_SMALL_NUMBER) bCanExtendJump = false;
	}
	else bCanExtendJump = false;
	// Integrate the acceleration interval and the terminal-speed tail separately.
	const double Terminal = -static_cast<double>(MaxFallVerticalSpeed);
	Z = FMath::Max(Z, Terminal);
	const double GravityTime = FMath::Min(Remaining, FMath::Max(0.0, (Z - Terminal) / GravityScale));
	Integrate(GravityTime, -static_cast<double>(GravityScale));
	Remaining -= GravityTime;
	Z = FMath::Max(Z, Terminal);
	Distance += Z * Remaining;
	Velocity.Z = Z;
	return Distance - Z * DeltaTime;
}

bool UPlayerMovementComponent::TryStartDash()
{
	if (!Input.bShiftJustPressed || bIsDashing || bDownedDamage ||
		(CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Slide) ||
		(CurrentMovementState == EMovementState::EMS_Move && bIsCrouching) || !IsGrounded() ||
		!IsValid(StaminaComponent) || DashStartSpeed * GetVoluntarySpeedMultiplier() <= KINDA_SMALL_NUMBER) return false;
	FVector Direction = Input.WorldInputDir.IsNearlyZero() ? PawnOwner->GetActorForwardVector().GetSafeNormal2D() : Input.WorldInputDir;
	Direction = FVector::VectorPlaneProject(Direction, GroundHit.ImpactNormal).GetSafeNormal();
	if (Direction.IsNearlyZero() || !StaminaComponent->TryConsumeDashStamina()) return false;
	Velocity = Direction * (DashStartSpeed * GetVoluntarySpeedMultiplier());
	SetIsDashing(true);
	return true;
}

FVector UPlayerMovementComponent::AdvanceDash(float DeltaTime, bool& bFinished)
{
	bFinished = false;
	if (!bIsDashing) return FVector::ZeroVector;
	const bool bAir = CurrentMovementState == EMovementState::EMS_Airborne;
	FVector Direction = bAir ? Velocity.GetSafeNormal2D() : Velocity.GetSafeNormal();
	if (!bAir && IsGrounded()) Direction = FVector::VectorPlaneProject(Direction, GroundHit.ImpactNormal).GetSafeNormal();
	if (Direction.IsNearlyZero()) { SetIsDashing(false); return FVector::ZeroVector; }
	const double Duration = DashDecelerationTime;
	const double T0 = FMath::Clamp(DashElapsedSeconds, 0.0, Duration);
	double T1 = FMath::Min(T0 + DeltaTime, Duration);
	// Float frame deltas can leave a sub-microsecond remainder at an exact endpoint.
	if (Duration - T1 <= 1.e-6) T1 = Duration;
	const double A = DashStartSpeed;
	const double B = DashEndSpeed - A;
	// Integral of A + B*(t/T)^2; the remainder uses end speed.
	const double Distance = A * (T1 - T0) + B * (T1 * T1 * T1 - T0 * T0 * T0) / (3.0 * Duration * Duration)
		+ DashEndSpeed * FMath::Max(0.0, DeltaTime - (T1 - T0));
	const double EndSpeed = A + B * (T1 / Duration) * (T1 / Duration);
	const double Scale = GetVoluntarySpeedMultiplier() * DashCollisionScale;
	const double Z = Velocity.Z;
	Velocity = Direction * (EndSpeed * Scale);
	if (bAir) Velocity.Z = Z;
	DashElapsedSeconds = T1;
	ElapsedTimeFromDash = static_cast<float>(T1);
	bFinished = T1 >= Duration;
	return Direction * ((Distance - EndSpeed * DeltaTime) * Scale);
}

void UPlayerMovementComponent::FinishDashFrame(const FVector& PreMoveVelocity)
{
	if (!bIsDashing) return;
	const bool bAir = CurrentMovementState == EMovementState::EMS_Airborne;
	const double Before = bAir ? PreMoveVelocity.Size2D() : PreMoveVelocity.Size();
	const double After = bAir ? Velocity.Size2D() : Velocity.Size();
	if (Before > KINDA_SMALL_NUMBER)
		DashCollisionScale *= static_cast<float>(FMath::Clamp(After / Before, 0.0, 1.0));
	if (bAir) AirborneCarrySpeed = FMath::Max(AirborneCarrySpeed, static_cast<float>(After));
	if (After <= KINDA_SMALL_NUMBER) SetIsDashing(false);
}

bool UPlayerMovementComponent::ConsumePendingLaunch()
{
	if (!HasPendingLaunch() || bDownedDamage || CurrentMovementState == EMovementState::EMS_Downed ||
		CurrentMovementState == EMovementState::EMS_Dead) return false;
	if (bPendingLaunchXY) { Velocity.X = PendingLaunchVelocity.X; Velocity.Y = PendingLaunchVelocity.Y; GroundImpulseVelocity = FVector::ZeroVector; }
	else { Velocity += GroundImpulseVelocity; GroundImpulseVelocity = FVector::ZeroVector; }
	if (bPendingLaunchZ) Velocity.Z = PendingLaunchVelocity.Z;
	bPendingLaunchXY = bPendingLaunchZ = false;
	PendingLaunchVelocity = FVector::ZeroVector;
	bCoyoteTimeActivated = false;
	bCanExtendJump = false;
	JumpBoostWindowRemaining = 0.f;
	CurrentJumpCount = MaxJumpCount;
	ClearJumpBuffer();
	SetIsDashing(false);
	SetMovementState(EMovementState::EMS_Airborne);
	AirborneCarrySpeed = static_cast<float>(Velocity.Size2D());
	return true;
}


bool UPlayerMovementComponent::IsRunnableWall(const FHitResult& Hit) const
{
	return Hit.IsValidBlockingHit() && IsValid(Hit.GetComponent()) &&
		FMath::Abs(Hit.ImpactNormal.Z) <= WallRunMaxNormalZ && !Hit.ImpactNormal.GetSafeNormal2D().IsNearlyZero();
}

void UPlayerMovementComponent::ExitWallRun(bool bPushAway)
{
	if (CurrentMovementState != EMovementState::EMS_WallRun) return;
	if (bPushAway) Velocity += CurrentWallHit.ImpactNormal.GetSafeNormal2D() * 100.f;
	bCanExtendJump = false;
	bWallJumpAirBoost = false;
	bCoyoteTimeActivated = false;
	CurrentJumpCount = MaxJumpCount;
	SetMovementState(EMovementState::EMS_Airborne);
}


bool UPlayerMovementComponent::IsEnvironmentalDamage(EGameDamageType Type)
{
	return Type == EGameDamageType::Gas || Type == EGameDamageType::Suffocation ||
		Type == EGameDamageType::Fire || Type == EGameDamageType::Poison;
}

bool UPlayerMovementComponent::GetIsInvincible() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < InvincibleUntil;
}

bool UPlayerMovementComponent::CanReceiveDamage(const FDamageParams& DamageInfo) const
{
	// Downed grace protects combat hits, not environmental hazards or force-damage requests.
	return DamageInfo.bCanForceDamage || IsEnvironmentalDamage(DamageInfo.DamageType) || !GetIsInvincible();
}

float UPlayerMovementComponent::GetVoluntarySpeedMultiplier() const
{
	// Strongest weapon effect, multiplied by independent injury penalty.
	const bool bSlow = GetWorld() && GetWorld()->GetTimeSeconds() < DamageSlowUntil;
	return WeaponMovementSpeedMultiplier * (bSlow ? DamageSlowDebuffMultiplier : 1.f);
}

bool UPlayerMovementComponent::CanQueueExternalMovement() const
{
	return !bRuntimeResetRequested && !bDeadRequested && CurrentMovementState != EMovementState::EMS_Dead &&
		IsValid(CharacterPlayer) && !CharacterPlayer->IsDead();
}

bool UPlayerMovementComponent::QueueMovementImpulse(FVector DeltaVelocity)
{
	if (!CanQueueExternalMovement() || DeltaVelocity.ContainsNaN() || DeltaVelocity.IsNearlyZero()) return false;
	const FVector Combined = PendingMovementImpulse + DeltaVelocity;
	if (Combined.ContainsNaN()) return false;
	PendingMovementImpulse = Combined;
	return true;
}

bool UPlayerMovementComponent::QueueLaunchVelocity(FVector LaunchVelocity, bool bOverrideXY, bool bOverrideZ)
{
	if (!CanQueueExternalMovement() || bDownedDamage || CurrentMovementState == EMovementState::EMS_Downed ||
		LaunchVelocity.ContainsNaN() || (!bOverrideXY && !bOverrideZ)) return false;
	if (bOverrideXY) { PendingLaunchVelocity.X = LaunchVelocity.X; PendingLaunchVelocity.Y = LaunchVelocity.Y; bPendingLaunchXY = true; }
	if (bOverrideZ) { PendingLaunchVelocity.Z = LaunchVelocity.Z; bPendingLaunchZ = true; }
	return true;
}

void UPlayerMovementComponent::ClearExternalMovementRequests()
{
	PendingLaunchVelocity = PendingMovementImpulse = GroundImpulseVelocity = FVector::ZeroVector;
	ExternalAccelerationSources.Reset();
	ExternalAccelerationVelocity = FVector::ZeroVector;
	bPendingLaunchXY = bPendingLaunchZ = false;
}

void UPlayerMovementComponent::ConsumePendingImpulse()
{
	const FVector Delta = PendingMovementImpulse;
	PendingMovementImpulse = FVector::ZeroVector;
	if (Delta.IsNearlyZero() || CurrentMovementState == EMovementState::EMS_Dead) return;
	SetIsDashing(false);
	const bool bGroundedMotion = (CurrentMovementState == EMovementState::EMS_Move || CurrentMovementState == EMovementState::EMS_Slide) && IsGrounded();
	// A horizontal kick on ground must not be discarded by next frame's wish-speed cap.
	if (bGroundedMotion && Delta.Z <= 0.0)
	{
		const FVector Combined = GroundImpulseVelocity + FVector(Delta.X, Delta.Y, 0.0);
		if (!Combined.ContainsNaN()) GroundImpulseVelocity = Combined;
		return;
	}
	const FVector Combined = Velocity + Delta + GroundImpulseVelocity;
	if (Combined.ContainsNaN()) return;
	GroundImpulseVelocity = FVector::ZeroVector;
	Velocity = Combined;
	if (CurrentMovementState != EMovementState::EMS_Downed &&
		(CurrentMovementState == EMovementState::EMS_Mantle || CurrentMovementState == EMovementState::EMS_WallRun || Delta.Z > 0.0))
	{
		bCoyoteTimeActivated = false;
		bCanExtendJump = false;
		ClearJumpBuffer();
		SetMovementState(EMovementState::EMS_Airborne);
	}
	if (CurrentMovementState == EMovementState::EMS_Airborne)
		AirborneCarrySpeed = FMath::Max(AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
}


void UPlayerMovementComponent::ResetMovementRuntime()
{
	if (bResettingMovement) return;
	bRuntimeResetRequested = true;
	++MovementResetRevision;
	// Invalidate the sweep immediately, including a teleport from a hit callback.
	bResettingMovement = true;
	if (HasBegunPlay()) ClearDeathMovementState();
	else ResetMovementObservation();
	bResettingMovement = false;
}

FPlayerMovementCameraPresentation UPlayerMovementComponent::GetCameraPresentation() const
{
	FPlayerMovementCameraPresentation Data;
	Data.bWallTiltActive = bControllerTilting;
	Data.WallTargetRoll = WallCameraTargetRoll;
	Data.WallTiltInterpSpeed = WallRunCameraTiltInterpSpeed;
	Data.WallRecoveryCurve = WallRunTiltRecoverCurve.Get();
	if (CurrentMovementState == EMovementState::EMS_WallRun)
	{
		const float RecoveryDuration = FMath::Min(1.f, WallRunMaxDuration);
		if (RecoveryDuration > SMALL_NUMBER && WallRunElapsedTime >= WallRunMaxDuration - RecoveryDuration)
			Data.WallRecoveryAlpha = FMath::Clamp(1.f - (WallRunMaxDuration - WallRunElapsedTime) / RecoveryDuration, 0.f, 1.f);
	}
	else if (CurrentMovementState == EMovementState::EMS_Downed)
	{
		Data.StateElapsed = GetWorld() ? FMath::Max(0.f, static_cast<float>(GetWorld()->GetTimeSeconds() - DownedStartTime)) : 0.f;
		Data.PositionCurve = DownedPositionCurve.Get();
		Data.RotationCurve = DownedRotationCurve.Get();
	}
	else if (CurrentMovementState == EMovementState::EMS_Dead)
	{
		Data.StateElapsed = GetWorld() ? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - DeathStartTime), 0.f, DeathCameraAnimDuration + 0.7f) : 0.f;
		Data.PositionCurve = DeathCameraLocationCurve.Get();
		Data.RotationCurve = DeathCameraRotationCurve.Get();
	}
	return Data;
}


FVector UPlayerMovementComponent::AdvanceGroundImpulse(float DeltaTime)
{
	if (GroundImpulseVelocity.IsNearlyZero(0.01)) { GroundImpulseVelocity = FVector::ZeroVector; return FVector::ZeroVector; }
	if (CurrentMovementState == EMovementState::EMS_Airborne || CurrentMovementState == EMovementState::EMS_Downed)
	{
		SetIsDashing(false);
		Velocity += GroundImpulseVelocity;
		GroundImpulseVelocity = FVector::ZeroVector;
		if (CurrentMovementState == EMovementState::EMS_Airborne)
			AirborneCarrySpeed = FMath::Max(AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
		return FVector::ZeroVector;
	}
	if (CurrentMovementState == EMovementState::EMS_Dead || CurrentMovementState == EMovementState::EMS_Mantle || CurrentMovementState == EMovementState::EMS_WallRun)
	{
		GroundImpulseVelocity = FVector::ZeroVector;
		return FVector::ZeroVector;
	}
	const double K = FMath::Max(0.1, static_cast<double>(GroundImpulseDamping));
	const double Decay = FMath::Exp(-K * DeltaTime);
	const FVector Distance = GroundImpulseVelocity * ((1.0 - Decay) / K);
	GroundImpulseVelocity *= Decay;
	return Distance - GroundImpulseVelocity * DeltaTime;
}

bool UPlayerMovementComponent::IsGameplayActionBlocked() const
{
	return bDeadRequested || bDownedDamage || CurrentMovementState == EMovementState::EMS_Dead ||
		CurrentMovementState == EMovementState::EMS_Downed || (IsValid(CharacterPlayer) && CharacterPlayer->IsDead());
}


bool UPlayerMovementComponent::SetExternalAcceleration(FName Source, FVector WorldAcceleration)
{
	if (Source.IsNone() || WorldAcceleration.ContainsNaN() || !CanQueueExternalMovement()) return false;
	if (WorldAcceleration.IsNearlyZero()) ExternalAccelerationSources.Remove(Source);
	else ExternalAccelerationSources.Add(Source, WorldAcceleration);
	return true;
}

void UPlayerMovementComponent::ClearExternalAcceleration(FName Source)
{
	ExternalAccelerationSources.Remove(Source);
}

FVector UPlayerMovementComponent::IntegrateDampedVelocity(const FVector& InitialVelocity, const FVector& Acceleration,
	float Damping, float MaxSpeed, float DeltaTime)
{
	if (InitialVelocity.ContainsNaN() || Acceleration.ContainsNaN() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f)
		return FVector::ZeroVector;
	const double K = FMath::Max(0.1, static_cast<double>(Damping));
	const double Decay = FMath::Exp(-K * DeltaTime);
	const FVector Result = InitialVelocity * Decay + Acceleration * ((1.0 - Decay) / K);
	return Result.ContainsNaN() ? FVector::ZeroVector : Result.GetClampedToMaxSize(FMath::Max(0.f, MaxSpeed));
}

void UPlayerMovementComponent::UpdateExternalAccelerationVelocity(float DeltaTime)
{
	if (CurrentMovementState == EMovementState::EMS_Dead || CharacterPlayer->IsDead())
	{
		ExternalAccelerationSources.Reset();
		ExternalAccelerationVelocity = FVector::ZeroVector;
		return;
	}
	FVector acceleration = FVector::ZeroVector;
	for (const TPair<FName, FVector>& Pair : ExternalAccelerationSources)
	{
		const FVector Sum = acceleration + Pair.Value;
		if (!Sum.ContainsNaN()) acceleration = Sum;
	}
	ExternalAccelerationVelocity = IntegrateDampedVelocity(ExternalAccelerationVelocity, acceleration,
		ExternalAccelerationDamping, MaxExternalAccelerationSpeed, DeltaTime);
	if (acceleration.IsNearlyZero() && ExternalAccelerationVelocity.IsNearlyZero(0.5))
		ExternalAccelerationVelocity = FVector::ZeroVector;
}
