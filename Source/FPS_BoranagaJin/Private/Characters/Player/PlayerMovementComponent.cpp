
#include "Characters/Player/PlayerMovementComponent.h"
#include "Objects/Atmosphere/DecompressionSubsystem.h"
#include "Engine/World.h"
#include "Engine/ScopedMovementUpdate.h"
#include "EngineGlobals.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"

#include "Characters/Player/PlayerMovementData.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/StaminaComponent.h"

#include "Items/InventorySystemComponent.h"
#include "UI/WeaponAimUIWidget.h"

#include "EngineCamerasSubsystem.h"
#include "KismetTraceUtils.h"
#include "Animations/CameraAnimationCameraModifier.h"
#include "Camera/CameraComponent.h"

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
			StaminaComponent->SetRunningDrainEnabled(false);
			StaminaComponent->SetRecoveryEnabled(false);
		}
		ResetDecompressionVelocity();
		ResetMovementObservation();
		ReloadSpeedBlend = {};
		FiringSpeedBlend = {};
		WeaponMovementSpeedMultiplier = 1.f;
		return;
	}

	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= SMALL_NUMBER) return;

	bIsStepping = false;
	RefreshGroundInfo(true);
	ConsumeDeadRequest();
	ConsumeRespawnRequest();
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

	if (!bControllerTilting && CurrentMovementState != EMovementState::EMS_Dead &&
		CurrentMovementState != EMovementState::EMS_Downed)
	{
		if (PlayerController->GetControlRotation().Roll != 0.f)
		{
			FRotator CurrentControlRotation = CharacterPlayer->GetControlRotation();
			FRotator NewRotation = FMath::RInterpTo(CurrentControlRotation, FRotator(CurrentControlRotation.Pitch, CurrentControlRotation.Yaw, 0.f), DeltaTime, 7.f);
			PlayerController->SetControlRotation(NewRotation);
		}
	}

	UpdateDamageFlags();

	CacheInput();

	// Posture adjustments occur before the measurement origin is captured.
	TickState(DeltaTime);
	if (!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return;
	UpdateDecompressionVelocity(DeltaTime);

	const FVector PreMoveVelocity = Velocity;
	const FVector PreMoveTotalVelocity = Velocity + DecompressionVelocity;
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
		MoveWithCollisions(PreMoveTotalVelocity * DeltaTime,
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
	FinishMovement(PreMoveVelocity, PreMoveTotalVelocity);
	SyncStaminaActivity();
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

	const FVector InputDirection = Input.WorldInputDir.GetSafeNormal2D();
	const FVector PullDirection = Pull.GetSafeNormal2D();
	const double Opposition = FMath::Clamp(-FVector::DotProduct(InputDirection, PullDirection), 0.0, 1.0);
	Pull *= FMath::Lerp(1.0, static_cast<double>(FMath::Clamp(CounterInputPullScale, 0.f, 1.f)), Opposition);

	const double Damping = FMath::Max(0.1f, DecompressionDamping);
	const double Decay = FMath::Exp(-Damping * DeltaTime);
	DecompressionVelocity = (DecompressionVelocity * Decay + Pull * ((1.0 - Decay) / Damping))
		.GetClampedToMaxSize(FMath::Max(0.f, MaxDecompressionSpeed));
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
	const float ReloadTarget = IsValid(Inventory) ? Inventory->GetReloadMovementSpeedMultiplier() : 1.f;
	const float FiringTarget = IsValid(Inventory) ? Inventory->GetFiringMovementSpeedMultiplier() : 1.f;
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
		AirborneStartTime = GetWorld()->GetTimeSeconds();
		bCoyoteTimeActivated = true;
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bCrouchHeld)
	{
		bIsCrouching = true;

		if (Velocity.Size() >= RunSpeed - 50.f && GroundHit.ImpactNormal.Z >= MinWalkableFloorZ && !bIsDashing)
		{
			SlideStartDirection = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal();
			Velocity = bHasRecentlySlid ? SlideStartDirection * Velocity.Size() : SlideStartDirection * (Velocity.Size() + SlideAdditionalSpeed);
			SetIsDashing(false);
			SlideResetTimer = 0.f;
			SetMovementState(EMovementState::EMS_Slide);
			return;
		}

		CrouchCapsule(DeltaTime);
	}
	else
	{
		UnCrouchCapsule(DeltaTime);
	}

	RefreshGroundInfo();
	if (bHasRecentlySlid)
	{
		SlideResetTimer += DeltaTime;
		if (SlideResetTimer >= SlideBoostResetDelay)
		{
			bHasRecentlySlid = false;
			SlideElapsedTime = 0.f;
			SlideResetTimer = 0.;
		}
	}

	if (bIsDashing)
	{
		if (ElapsedTimeFromDash < DashDecelerationTime)
		{
			ElapsedTimeFromDash += DeltaTime;
			float T = ElapsedTimeFromDash / DashDecelerationTime;
			FVector CalculatedVelocity = Velocity.GetSafeNormal() * FMath::InterpEaseIn(DashStartSpeed, DashEndSpeed, T, 2.f) * WeaponMovementSpeedMultiplier;
			Velocity = CalculatedVelocity;

			if (FVector::DotProduct(Input.WorldInputDir, Velocity.GetSafeNormal2D()) < 0.f)
			{
				SetIsDashing(false);
				ElapsedTimeFromDash = 0.f;
				Velocity = FVector::ZeroVector;
			}
		}
		else
		{
			SetIsDashing(false);
			ElapsedTimeFromDash = 0.f;
			Velocity = Velocity.GetSafeNormal() * (DashEndSpeed * WeaponMovementSpeedMultiplier);
		}
	}
	else
	{
		if (Input.MovementInput2D.IsNearlyZero())
		{
			if (Velocity.Size() > 0.f)
			{
				FVector DeltaVelocity = -Velocity.GetSafeNormal() * Deceleration * DeltaTime;
				if (DeltaVelocity.Size() > Velocity.Size())
				{
					Velocity = FVector::ZeroVector;
				}
				else
				{
					Velocity += DeltaVelocity;
				}
			}
		}
		else
		{
			if (bIsRunning)
			{
				if (Input.MovementInput2D.Y <= 0)
				{
					bIsRunning = false;
					bShiftPressed = false;
				}
				if (!StaminaComponent || !StaminaComponent->CanRun())
				{
					bIsRunning = false;
					bShiftPressed = false;
				}
			}

			float WishSpeed = (bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed)) * WeaponMovementSpeedMultiplier;
			WishSpeed = bDamageSlowDebuff ? WishSpeed * DamageSlowDebuffMultiplier : WishSpeed;

			FVector AcceleratedVelocity = Velocity + Input.WorldInputDir * Acceleration * DeltaTime;
			Velocity = AcceleratedVelocity.Size() > WishSpeed ? AcceleratedVelocity.GetSafeNormal() * WishSpeed : AcceleratedVelocity;
		}

		if (GroundHit.ImpactNormal.Z >= MinWalkableFloorZ)
		{
			Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal() * Velocity.Size();
		}
	}

	// Sprint drain/recovery is handled only by UStaminaComponent::TickComponent.



	if (bGravityLaunchForceRequested)
	{
		bGravityLaunchForceRequested = false;

		Velocity.X = GravityLaunchForceDir.X * GravityLaunchForceAmount;
		Velocity.Y = GravityLaunchForceDir.Y * GravityLaunchForceAmount;
		Velocity.Z = GravityLaunchForceDir.Z * GravityLaunchForceAmount;
		CurrentJumpCount++;
		JumpPadInitialVelocityXY = FVector(Velocity.X, Velocity.Y, 0.f);
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (bJumpPadForceRequested)
	{
		bJumpPadForceRequested = false;
		Velocity.Z = JumpPadForceAmount;
		CurrentJumpCount++;
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bJumpPressed && CurrentJumpCount < MaxJumpCount)
	{
		//-----------------
		float WishSpeed = (bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed)) * WeaponMovementSpeedMultiplier;
		WishSpeed = bDamageSlowDebuff ? WishSpeed * DamageSlowDebuffMultiplier : WishSpeed;

		FVector AcceleratedVelocity = Velocity + Input.WorldInputDir * JumpHorizontalBoost * DeltaTime;
		Velocity = AcceleratedVelocity.Size() > WishSpeed ? AcceleratedVelocity.GetSafeNormal() * WishSpeed : AcceleratedVelocity;

		if (GroundHit.ImpactNormal.Z >= MinWalkableFloorZ)
		{
			Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal() * Velocity.Size();
		}

		if (!Input.MovementInput2D.IsNearlyZero())
		{
			JumpBoostWindowRemaining = 0.f;
		}
		//-----------------
		CurrentJumpCount++;
		Velocity.Z = PrimaryJumpZVelocity;

		OnPrimaryJumpDelegate.Broadcast();
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bShiftPressed)
	{
		if (!bIsDashing && !bIsRunning && !bIsCrouching &&
			StaminaComponent && StaminaComponent->TryConsumeDashStamina())
		{
			bIsRunning = true;

			const FVector DashDirection = Input.WorldInputDir.IsNearlyZero() ? PawnOwner->GetActorForwardVector() : Input.WorldInputDir;
			Velocity = DashDirection * (DashStartSpeed * WeaponMovementSpeedMultiplier);
			SetIsDashing(true);
		}
		//else
		//{
		//	if (!bIsDashing)
		//	{
		//		bIsRunning = !bIsRunning;
		//	}
		//}
	}
	else
	{
		bIsRunning = false;
	}
}

void UPlayerMovementComponent::TickSlide(float DeltaTime)
{
	if (!IsGrounded() || GroundHit.ImpactNormal.Z < MinWalkableFloorZ)
	{
		AirborneStartTime = GetWorld()->GetTimeSeconds();
		bCoyoteTimeActivated = true;

		bShouldKeepSlideSpeed = true;
		LastSlideSpeedBeforeAirborne = Velocity;
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (!Input.bCrouchHeld)
	{
		UnCrouchCapsule(DeltaTime);
		SetMovementState(EMovementState::EMS_Move);
		return;
	}

	SlideStateElapsedTime += DeltaTime;

	CrouchCapsule(DeltaTime);
	RefreshGroundInfo();

	bool bIsSlidingDown = false;
	FVector DownwardDirection = FVector::VectorPlaneProject(FVector::DownVector, GroundHit.ImpactNormal).GetSafeNormal();
	if (DownwardDirection.IsZero())
	{
		DownwardDirection = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal();
		bIsSlidingDown = false;
	}
	else
	{
		FVector ProjectedVelocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal();
		if (FVector::DotProduct(ProjectedVelocity, DownwardDirection) >= 0.f)
		{
			bIsSlidingDown = true;
		}
		else
		{
			bIsSlidingDown = false;
		}
	}

	FVector InterpDirection = FMath::VInterpNormalRotationTo(Velocity.GetSafeNormal(), DownwardDirection, DeltaTime, 40.f);
	FVector ProjectedSlideStartDirection = FVector::VectorPlaneProject(SlideStartDirection, GroundHit.ImpactNormal).GetSafeNormal();
	FVector SlideDirection = SlideStateElapsedTime > SlideInitialWindow ? InterpDirection : ProjectedSlideStartDirection;


	if (bIsSlidingDown)
	{
		Velocity = Velocity.Size() * SlideDirection;
	}
	else
	{
		if (SlideElapsedTime + DeltaTime < SlideMaxDuration)
		{
			SlideElapsedTime += DeltaTime;
		}
		else
		{
			bHasRecentlySlid = false;
			SlideElapsedTime = 0.f;
		}

		float DecelerationAmount = SlideDecelerationAmount * DeltaTime;
		float NewSpeed = Velocity.Size() - DecelerationAmount;
		if (NewSpeed <= CrouchSpeed)
		{
			Velocity = CrouchSpeed * SlideDirection;
			bHasRecentlySlid = false;
			SlideElapsedTime = 0.f;
			SetMovementState(EMovementState::EMS_Move);
			return;
		}

		Velocity = NewSpeed * SlideDirection;
	}

	if (bGravityLaunchForceRequested)
	{
		bGravityLaunchForceRequested = false;

		Velocity.X = GravityLaunchForceDir.X * GravityLaunchForceAmount;
		Velocity.Y = GravityLaunchForceDir.Y * GravityLaunchForceAmount;
		Velocity.Z = GravityLaunchForceDir.Z * GravityLaunchForceAmount;
		CurrentJumpCount++;
		JumpPadInitialVelocityXY = FVector(Velocity.X, Velocity.Y, 0.f);
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (bJumpPadForceRequested)
	{
		bJumpPadForceRequested = false;
		Velocity.Z = JumpPadForceAmount;
		CurrentJumpCount++;
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bJumpPressed && CurrentJumpCount < MaxJumpCount)
	{
		CurrentJumpCount++;
		Velocity.Z = PrimaryJumpZVelocity; //TODO: make this as function
		bShouldKeepSlideSpeed = SlideStateElapsedTime >= 0.1f; // TODO : Make this as a variable

		LastSlideSpeedBeforeAirborne = Velocity;
		OnPrimaryJumpDelegate.Broadcast();
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bShiftPressed && !bIsDashing &&
		StaminaComponent && StaminaComponent->TryConsumeDashStamina())
	{
		bIsRunning = true; // Continue running after sliding dash.
		const FVector DashDirection = Input.WorldInputDir.IsNearlyZero() ?
			PawnOwner->GetActorForwardVector() : Input.WorldInputDir;
		Velocity = DashDirection * (DashStartSpeed * WeaponMovementSpeedMultiplier);
		SetIsDashing(true);
		SetMovementState(EMovementState::EMS_Move);
		return;
	}
}

void UPlayerMovementComponent::TickAirborne(float DeltaTime)
{
	if (PreviousMovementState == EMovementState::EMS_Move ||
		PreviousMovementState == EMovementState::EMS_WallRun ||
		PreviousMovementState == EMovementState::EMS_Slide)
	{
		ElapsedTimeFromSurface += DeltaTime;
	}

	if (bDownedDamage)
	{
		bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}

	if (Input.bCrouchHeld)
	{
		bIsCrouching = true;
		CrouchCapsule(DeltaTime);
	}
	else
	{
		UnCrouchCapsule(DeltaTime);
	}

	// Already-supported spawn/teleport: let the post-move landing path own the event.
	if (IsGrounded() && Velocity.Z + DecompressionVelocity.Z <= 0.f &&
		!bGravityLaunchForceRequested && !bJumpPadForceRequested)
	{
		return;
	}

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

	if (bPreWallRightHit && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallRightHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallRightHit.ImpactNormal, FVector::DownVector).GetSafeNormal();
		AddControllerRoll(DeltaTime, WallRunDirection, EWallRunSide::EWRS_Right);
	}
	else if (bPreWallLeftHit && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallLeftHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallLeftHit.ImpactNormal, FVector::UpVector).GetSafeNormal();
		AddControllerRoll(DeltaTime, WallRunDirection, EWallRunSide::EWRS_Left);
	}
	else
	{
		bControllerTilting = false;
	}


	if (CanWallRun())
	{
		if (Velocity.Z >= 0.f)
		{
			WallRunEnterMode = EWallRunEnter::EWRE_Upward;
		}
		else if (Velocity.Z < -800.f)
		{
			WallRunEnterMode = EWallRunEnter::EWRE_Downward;
		}
		else
		{
			WallRunEnterMode = EWallRunEnter::EWRE_Neutral;
		}

		if (PreviousMovementState != EMovementState::EMS_WallRun)
		{
			SetIsDashing(false);
			ElapsedTimeFromDash = 0.f;
			SetMovementState(EMovementState::EMS_WallRun);
			return;
		}
		else
		{
			if (ElapsedTimeFromSurface > WallJumpBuffer)
			{
				SetIsDashing(false);
				ElapsedTimeFromDash = 0.f;
				SetMovementState(EMovementState::EMS_WallRun);
				return;
			}
		}
	}

	if (TryStartMantle()) return;

	if (bIsDashing) //TODO: ����
	{
		if (ElapsedTimeFromDash < DashDecelerationTime)
		{
			ElapsedTimeFromDash += DeltaTime;
			float T = ElapsedTimeFromDash / DashDecelerationTime;
			FVector HorizontalVelocity = Velocity.GetSafeNormal2D() * FMath::Lerp(DashStartSpeed, DashEndSpeed, T * T) * WeaponMovementSpeedMultiplier;
			Velocity = FVector(HorizontalVelocity.X, HorizontalVelocity.Y, Velocity.Z);
		}
		else
		{
			SetIsDashing(false);
			ElapsedTimeFromDash = 0.f;
			FVector HorizontalVelocity = Velocity.GetSafeNormal2D() * (DashEndSpeed * WeaponMovementSpeedMultiplier);
			Velocity = FVector(HorizontalVelocity.X, HorizontalVelocity.Y, Velocity.Z);
		}
	}
	else
	{
		float MaxHorizontalSpeed = bIsRunning ? RunSpeed : WalkSpeed;
		if (bWallJumpAirBoost)
		{
			MaxHorizontalSpeed = WallRunJumpAirSpeed2D;
		}
		else
		{
			if (bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = FMath::Max(DashEndSpeed, LastSlideSpeedBeforeAirborne.Size2D());
			}
			else if (!bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = DashEndSpeed;
			}
			else if (bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = LastSlideSpeedBeforeAirborne.Size2D();
			}
		}

		if (bAirborneFromGravityLauncher)
		{
			MaxHorizontalSpeed = FMath::Max(MaxHorizontalSpeed, JumpPadInitialVelocityXY.Size2D());
		}

		if (Velocity.Size2D() > MaxHorizontalSpeed)
		{
			if (!Input.MovementInput2D.IsNearlyZero())
			{
				FVector CurrentDir2D = FVector(Velocity.X, Velocity.Y, 0.f).GetSafeNormal();
				FVector TargetDir2D = Input.WorldInputDir;

				// Interpolate current direction towards target input direction
				FVector NewDirection = FMath::VInterpTo(CurrentDir2D, TargetDir2D, DeltaTime, AirDirectionInterpSpeed);

				Velocity.X = NewDirection.X * MaxHorizontalSpeed;
				Velocity.Y = NewDirection.Y * MaxHorizontalSpeed;
			}
			else //TODO: ���⿡�� ���߿��� �̵� �Է� �Ұ��� �ϵ��� �����ϱ�
			{
				Velocity.X = Velocity.GetSafeNormal2D().X * MaxHorizontalSpeed;
				Velocity.Y = Velocity.GetSafeNormal2D().Y * MaxHorizontalSpeed;
			}
		}
		else
		{
			FVector VelocityXY = FVector(Velocity.X, Velocity.Y, 0.f);
			FVector NewVelocityXY = VelocityXY + Input.WorldInputDir * AirAcceleration * DeltaTime;

			if (!Input.WorldInputDir.IsNearlyZero())
			{
				if (JumpBoostWindowRemaining > 0.f)
				{
					NewVelocityXY += Input.WorldInputDir * JumpHorizontalBoost * DeltaTime;
					JumpBoostWindowRemaining = 0.f;
				}
			}

			if (NewVelocityXY.Size() > MaxHorizontalSpeed)
			{
				NewVelocityXY = NewVelocityXY.GetSafeNormal() * MaxHorizontalSpeed;
			}

			Velocity.X = NewVelocityXY.X;
			Velocity.Y = NewVelocityXY.Y;
		}
	}

	Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, -MaxFallVerticalSpeed);

	if (bCoyoteTimeActivated)
	{
		if (GetWorld()->GetTimeSeconds() - AirborneStartTime > CoyoteTime)
		{
			bCoyoteTimeActivated = false;
			CurrentJumpCount++; // Prevent performing two jumps in air when player fell off
		}
	}

	if (bGravityLaunchForceRequested)
	{
		bGravityLaunchForceRequested = false;

		Velocity.X = GravityLaunchForceDir.X * GravityLaunchForceAmount;
		Velocity.Y = GravityLaunchForceDir.Y * GravityLaunchForceAmount;
		Velocity.Z = GravityLaunchForceDir.Z * GravityLaunchForceAmount;

		JumpPadInitialVelocityXY = FVector(Velocity.X, Velocity.Y, 0.f);
		SetIsDashing(false);
	}

	if (bJumpPadForceRequested)
	{
		bJumpPadForceRequested = false;
		Velocity.Z = JumpPadForceAmount;
		SetIsDashing(false);
	}

	if (bCanExtendJump)
	{
		if (Input.bJumpPressed)
		{
			CurrJumpHoldTime += DeltaTime;

			if (CurrJumpHoldTime < MaxJumpHoldTime)
			{
				Velocity.Z += ExtraJumpZVel * DeltaTime;
			}
			else
			{
				bCanExtendJump = false;
			}
		}
		else
		{
			bCanExtendJump = false;
		}
	}
	else
	{
		if (Input.bJumpPressed && CurrentJumpCount < MaxJumpCount)
		{
			CurrentJumpCount++;

			if (bCoyoteTimeActivated)
			{
				bCoyoteTimeActivated = false;
				Velocity.Z = PrimaryJumpZVelocity;

				OnPrimaryJumpDelegate.Broadcast();
			}
		}
	}

	JumpBoostWindowRemaining -= DeltaTime;
}

void UPlayerMovementComponent::TickWallRun(float DeltaTime)
{
	FVector WallRunDir;
	if (CurrentWallRunSide == EWallRunSide::EWRS_Left)
	{
		WallRunDir = FVector::CrossProduct(CurrentWallHit.ImpactNormal, FVector::UpVector).GetSafeNormal();
	}
	else if (CurrentWallRunSide == EWallRunSide::EWRS_Right)
	{
		WallRunDir = FVector::CrossProduct(CurrentWallHit.ImpactNormal, FVector::DownVector).GetSafeNormal();
	}

	bControllerTilting = true;

	if (WallRunElapsedTime < (WallRunMaxDuration - 1.f))
	{
		AddControllerRoll(DeltaTime, WallRunDir, CurrentWallRunSide);
	}
	else
	{
		if (!bTiltRecovering)
		{
			bTiltRecovering = true;
			RecoverStartRoll = FMath::UnwindDegrees(CharacterPlayer->GetControlRotation().Roll);
		}

		float RecoverElapsedTime = WallRunElapsedTime - (WallRunMaxDuration - 1.f);
		float Alpha = FMath::Clamp(RecoverElapsedTime / 1.f, 0.f, 1.f);
		float NewRoll = 0.f;

		if (WallRunTiltRecoverCurve)
		{
			float CurveMultiplier = WallRunTiltRecoverCurve->GetFloatValue(Alpha);
			NewRoll = CurveMultiplier * RecoverStartRoll;
		}

		FRotator CurrentControlRotation = CharacterPlayer->GetControlRotation();
		CurrentControlRotation.Roll = NewRoll;
		PlayerController->SetControlRotation(CurrentControlRotation);
	}

	if (WallRunEnterMode == EWallRunEnter::EWRE_Upward && bIsDeceleratingZ)
	{
		Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, 0.f);
		if (Velocity.Z == 0.f)
		{
			bIsDeceleratingZ = false;
		}
	}
	else if (WallRunEnterMode == EWallRunEnter::EWRE_Downward && bIsDeceleratingZ)
	{
		Velocity.Z = FMath::Min(Velocity.Z + GravityScale * DeltaTime, 0.f);
		if (Velocity.Z == 0.f)
		{
			bIsDeceleratingZ = false;
		}
	}

	if (WallRunElapsedTime < WallRunMaxDuration)
	{
		WallRunElapsedTime += DeltaTime;
	}
	else
	{
		WallRunElapsedTime = 0.f;
		Velocity += CurrentWallHit.ImpactNormal * 100.f;
		CurrentJumpCount++;
		SetMovementState(EMovementState::EMS_Airborne);

		return;
	}


	FHitResult HitResult;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(CharacterPlayer);
	FVector TraceStart = CharacterPlayer->GetActorLocation();
	FVector TraceEnd = TraceStart - CurrentWallHit.ImpactNormal * 200.f;

	bool bHit = GetWorld()->SweepSingleByChannel(HitResult, TraceStart, TraceEnd, PawnOwner->GetActorQuat(),
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(30.f), Params);

	if (!bHit || !HitResult.IsValidBlockingHit())
	{
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	// Wall was hit - continue with wall run logic
	CurrentWallHit = HitResult;

	FHitResult ForwardHitResult;
	FCollisionQueryParams ForwardParams;
	ForwardParams.AddIgnoredActor(CharacterPlayer);
	FVector ForwardTraceStart = CharacterPlayer->GetActorLocation();
	FVector ForwardTraceEnd = ForwardTraceStart + Velocity.GetSafeNormal() * 75.f;
	bool bForwardHit = GetWorld()->SweepSingleByChannel(ForwardHitResult, ForwardTraceStart, ForwardTraceEnd,
		PawnOwner->GetActorQuat(), WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(20.f), ForwardParams);

	if (bForwardHit && ForwardHitResult.bBlockingHit)
	{
		CurrentWallHit = ForwardHitResult;
	}

	FVector VelocityDir;

	// Determine velocity direction based on which side we're running on
	if (CurrentWallRunSide == EWallRunSide::EWRS_Left)
	{
		VelocityDir = FVector::CrossProduct(CurrentWallHit.ImpactNormal, FVector::UpVector).GetSafeNormal();

		// Check if player wants to exit wall to the right
		if (Input.MovementInput2D.X > 0.f)
		{
			Velocity += CurrentWallHit.ImpactNormal * 100.f;
			CurrentJumpCount++;
			SetMovementState(EMovementState::EMS_Airborne);
			return;
		}

		float WallRunViewAngle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(VelocityDir, CharacterPlayer->GetActorForwardVector())));
		bool bIsRight = FVector::CrossProduct(VelocityDir, CharacterPlayer->GetActorForwardVector()).GetSafeNormal().Z > 0;

		if (WallRunViewAngle > 60.f && bIsRight)
		{
			Velocity += CurrentWallHit.ImpactNormal * 100.f;
			CurrentJumpCount++;
			SetMovementState(EMovementState::EMS_Airborne);
			return;
		}

		if (FMath::FindDeltaAngleDegrees(VelocityDir.Rotation().Yaw, CharacterPlayer->GetControlRotation().Yaw) < 0)
		{
			CharacterPlayer->AddControllerYawInput(20.f * DeltaTime);
		}
	}
	else // EWRS_Right
	{
		VelocityDir = FVector::CrossProduct(CurrentWallHit.ImpactNormal, FVector::DownVector).GetSafeNormal();

		// Check if player wants to exit wall to the left
		if (Input.MovementInput2D.X < 0.f)
		{
			Velocity += CurrentWallHit.ImpactNormal * 100.f;
			SetMovementState(EMovementState::EMS_Airborne);
			return;
		}

		float WallRunViewAngle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(VelocityDir, CharacterPlayer->GetActorForwardVector())));
		bool bIsLeft = FVector::CrossProduct(VelocityDir, CharacterPlayer->GetActorForwardVector()).GetSafeNormal().Z < 0;

		if (WallRunViewAngle > 60.f && bIsLeft)
		{
			Velocity += CurrentWallHit.ImpactNormal * 100.f;
			CurrentJumpCount++;
			SetMovementState(EMovementState::EMS_Airborne);
			return;
		}

		if (FMath::FindDeltaAngleDegrees(VelocityDir.Rotation().Yaw, CharacterPlayer->GetControlRotation().Yaw) > 0)
		{
			CharacterPlayer->AddControllerYawInput(-20.f * DeltaTime);
		}
	}

	// Input W key (Forward)
	if (Input.MovementInput2D.Y > 0.f)
	{
		// Always accelerate in the forward wall run direction when pressing W
		float CurrentSpeed = Velocity.Size2D();
		float NewSpeed;
		if (CurrentSpeed > WallRunMaxSpeed)
		{
			NewSpeed = FMath::Max(CurrentSpeed - WallRunDeceleration * DeltaTime, WallRunMaxSpeed);
		}
		else
		{
			NewSpeed = FMath::Min(CurrentSpeed + WallRunAcceleration * DeltaTime, WallRunMaxSpeed);
		}

		// Always set velocity in forward wall run direction when pressing W
		Velocity.X = NewSpeed * VelocityDir.X;
		Velocity.Y = NewSpeed * VelocityDir.Y;

	}
	// Input S Key (Backward)
	else if (Input.MovementInput2D.Y < 0.f)
	{
		// // Always accelerate in the backward wall run direction when pressing S
		// float CurrentSpeed = Velocity.Size2D();
		// float NewSpeed;
		// if (CurrentSpeed > WallRunBackwardMaxSpeed)
		// {
		// 	NewSpeed = FMath::Max(CurrentSpeed - WallRunDeceleration * DeltaTime, WallRunBackwardMaxSpeed);
		// }
		// else
		// {
		// 	NewSpeed = FMath::Min(CurrentSpeed + WallRunAcceleration * DeltaTime, WallRunBackwardMaxSpeed);
		// }

		// // Always set velocity in backward wall run direction when pressing S
		// Velocity.X = NewSpeed * -VelocityDir.X;
		// Velocity.Y = NewSpeed * -VelocityDir.Y;

		// Calculate if we're already moving backward along the wall
		bool bIsMovingBackward = (FVector2D::DotProduct(FVector2D(Velocity), FVector2D(VelocityDir)) < 0);
		float CurrentSpeed = Velocity.Size2D();
		float NewSpeed;

		// If already moving backward and above max speed
		if (bIsMovingBackward && CurrentSpeed > WallRunBackwardMaxSpeed)
		{
			// Allow a more gradual deceleration when entering with high backward speed
			// Apply a smaller deceleration rate initially to preserve momentum
			float InitialDecelRate = WallRunDeceleration * 0.5f;
			NewSpeed = FMath::Max(CurrentSpeed - InitialDecelRate * DeltaTime, WallRunBackwardMaxSpeed);
		}
		// Standard backward acceleration/deceleration
		else if (bIsMovingBackward)
		{
			NewSpeed = FMath::Min(CurrentSpeed + WallRunAcceleration * DeltaTime, WallRunBackwardMaxSpeed);
		}
		// Moving forward but pressing S, decelerate and then reverse
		else
		{
			// First decelerate to zero
			NewSpeed = FMath::Max(CurrentSpeed - WallRunDeceleration * 1.5f * DeltaTime, 0.f);

			// If completely decelerated, start moving backward
			if (NewSpeed <= 0.1f)
			{
				NewSpeed = FMath::Min(WallRunAcceleration * 0.5f * DeltaTime, WallRunBackwardMaxSpeed);
				bIsMovingBackward = true;
			}
		}

		// Apply velocity in the correct direction
		if (bIsMovingBackward)
		{
			Velocity.X = NewSpeed * -VelocityDir.X;
			Velocity.Y = NewSpeed * -VelocityDir.Y;
		}
		else
		{
			Velocity.X = NewSpeed * VelocityDir.X;
			Velocity.Y = NewSpeed * VelocityDir.Y;
		}
	}
	else
	{
		float NewSpeed = FMath::Max(Velocity.Size2D() - WallRunDeceleration * DeltaTime, 0.f);
		Velocity.X = VelocityDir.X * NewSpeed;
		Velocity.Y = VelocityDir.Y * NewSpeed;
		if (!bIsDeceleratingZ)
		{
			Velocity.Z = FMath::Max(Velocity.Z - 0.2f * GravityScale * DeltaTime, -300.f);
		}
	}

	if (!bIsDeceleratingZ && Input.MovementInput2D.Y != 0.f)
	{
		Velocity.Z = 0.f;
	}

	if (bGravityLaunchForceRequested)
	{
		bGravityLaunchForceRequested = false;

		Velocity.X = GravityLaunchForceDir.X * GravityLaunchForceAmount;
		Velocity.Y = GravityLaunchForceDir.Y * GravityLaunchForceAmount;
		Velocity.Z = GravityLaunchForceDir.Z * GravityLaunchForceAmount;
		CurrentJumpCount++;
		JumpPadInitialVelocityXY = FVector(Velocity.X, Velocity.Y, 0.f);
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (bJumpPadForceRequested)
	{
		bJumpPadForceRequested = false;
		Velocity.Z = JumpPadForceAmount;
		CurrentJumpCount++;
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bJumpPressed && CurrentJumpCount < MaxJumpCount)
	{
		CurrentJumpCount++;
		FVector WallNormal2D = CurrentWallHit.ImpactNormal.GetSafeNormal2D();
		Velocity = FVector(Velocity.X, Velocity.Y, 0.f) + WallNormal2D * WallRunJumpNormalForce + FVector::UpVector * WallJumpZVelocity;
		OnWallJumpDelegate.Broadcast();
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

	if (Input.bCrouchHeld)
	{
		Velocity += CurrentWallHit.ImpactNormal * 100.f;
		SetMovementState(EMovementState::EMS_Airborne);
		return;
	}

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
		bGravityLaunchForceRequested || bJumpPadForceRequested)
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

	if (IsValid(DownedPositionCurve) && IsValid(CharacterPlayer->GetCameraComponent()))
	{
		const FVector TargetCameraLocation = CharacterPlayer->GetDefaultCameraRelativeLocation()
			+ DownedPositionCurve->GetVectorValue(ElapsedTime);
		CharacterPlayer->GetCameraComponent()->SetRelativeLocation(TargetCameraLocation);
	}
	if (IsValid(DownedRotationCurve) && IsValid(PlayerController))
	{
		const FVector Rotation = DownedRotationCurve->GetVectorValue(ElapsedTime);
		PlayerController->SetControlRotation(DownedStartControlRotation + FRotator(Rotation.Y, Rotation.Z, Rotation.X));
	}

	if (!IsGrounded())
	{
		float MaxHorizontalSpeed = bIsRunning ? RunSpeed : WalkSpeed;
		if (bWallJumpAirBoost)
		{
			MaxHorizontalSpeed = WallRunJumpAirSpeed2D;
		}
		else
		{
			if (bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = FMath::Max(DashEndSpeed, LastSlideSpeedBeforeAirborne.Size2D());
			}
			else if (!bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = DashEndSpeed;
			}
			else if (bShouldKeepSlideSpeed)
			{
				MaxHorizontalSpeed = LastSlideSpeedBeforeAirborne.Size2D();
			}

		}

		if (Velocity.Size2D() > MaxHorizontalSpeed)
		{
			Velocity.X = Velocity.GetSafeNormal2D().X * MaxHorizontalSpeed;
			Velocity.Y = Velocity.GetSafeNormal2D().Y * MaxHorizontalSpeed;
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
	// Death is terminal until an explicit respawn/load restores health.
	// Hold the final curve pose rather than returning to normal locomotion.
	const float ElapsedTime = FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - DeathStartTime),
		0.f, DeathCameraAnimDuration + 0.7f);
	if (IsValid(DeathCameraLocationCurve) && IsValid(CharacterPlayer->GetCameraComponent()))
	{
		const FVector Target = CharacterPlayer->GetDefaultCameraRelativeLocation()
			+ DeathCameraLocationCurve->GetVectorValue(ElapsedTime);
		CharacterPlayer->GetCameraComponent()->SetRelativeLocation(Target);
	}
	if (IsValid(DeathCameraRotationCurve) && IsValid(PlayerController))
	{
		const FVector Rotation = DeathCameraRotationCurve->GetVectorValue(ElapsedTime);
		FRotator Target = DeathStartControlRotation + FRotator(Rotation.Y, Rotation.Z, Rotation.X);
		Target.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Target.Pitch), -90.f, 90.f);
		PlayerController->SetControlRotation(Target);
	}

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
	if (Input.bCrouchHeld) return false;

	FCollisionQueryParams WallQueryParams;
	WallQueryParams.AddIgnoredActor(CharacterPlayer);

	FVector WallTraceStart = PawnOwner->GetActorLocation();
	FVector WallTraceRightEnd = WallTraceStart + PawnOwner->GetActorRightVector() * 70.f;
	FVector WallTraceLeftEnd = WallTraceStart - PawnOwner->GetActorRightVector() * 70.f;


	FHitResult WallRightHit;
	bool bWallRightHit = GetWorld()->SweepSingleByChannel(WallRightHit, WallTraceStart, WallTraceRightEnd, FQuat::Identity,
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(10.f), WallQueryParams);

	bool bRightWallRunnable = false;

	if (bWallRightHit && WallRightHit.bBlockingHit && WallRightHit.ImpactNormal.Z < MinWalkableFloorZ &&
		FVector::DotProduct(Velocity.GetSafeNormal2D(), WallRightHit.ImpactNormal.GetSafeNormal2D()) < 0.f)
	{

		bRightWallRunnable = CheckWallCooldown({ WallRightHit, GetWorld()->GetTimeSeconds() });
	}

	FHitResult WallLeftHit;
	bool bWallLeftHit = GetWorld()->SweepSingleByChannel(WallLeftHit, WallTraceStart, WallTraceLeftEnd, FQuat::Identity,
		WALL_TRACE_CHANNEL, FCollisionShape::MakeSphere(10.f), WallQueryParams);

	bool bLeftWallRunnable = false;

	if (bWallLeftHit&& WallLeftHit.bBlockingHit&& WallLeftHit.ImpactNormal.Z < MinWalkableFloorZ&&
		FVector::DotProduct(Velocity.GetSafeNormal2D(), WallLeftHit.ImpactNormal.GetSafeNormal2D()) < 0.f)
	{
		bLeftWallRunnable = CheckWallCooldown({ WallLeftHit, GetWorld()->GetTimeSeconds() });
	}

	if (bRightWallRunnable && bLeftWallRunnable)
	{
		WallRunEnterSpeed2D = Velocity.Size2D();
		CurrentWallRunSide = WallLeftHit.Distance > WallRightHit.Distance ? EWallRunSide::EWRS_Right : EWallRunSide::EWRS_Left;
		CurrentWallHit = WallLeftHit.Distance > WallRightHit.Distance ? WallRightHit : WallLeftHit;
		return true;
	}
	else if (bLeftWallRunnable)
	{
		WallRunEnterSpeed2D = Velocity.Size2D();
		CurrentWallRunSide = EWallRunSide::EWRS_Left;
		CurrentWallHit = WallLeftHit;
		return true;
	}
	else if (bRightWallRunnable)
	{
		WallRunEnterSpeed2D = Velocity.Size2D();
		CurrentWallRunSide = EWallRunSide::EWRS_Right;
		CurrentWallHit = WallRightHit;
		return true;
	}
	else
	{
		CurrentWallRunSide = EWallRunSide::EWRS_None;
	}
	return false;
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
	{
		bWallJumpAirBoost = false;
		bShouldKeepSlideSpeed = false;
		bAirborneFromGravityLauncher = false;
		ElapsedTimeFromSurface = 0.f;
		CurrentJumpCount = 0;

		CurrJumpHoldTime = 0;
		bCanExtendJump = true;

		JumpBoostWindowRemaining = JumpBoostInputWindow;

		bCoyoteTimeActivated = false;
		break;
	}
	case EMovementState::EMS_WallRun:
	{
		OnWallRunEndDelegate.Broadcast();
		WallRunElapsedTime = 0.f;
		bIsDeceleratingZ = false;
		bTiltRecovering = false;

		CooldownWalls.Add({ CurrentWallHit, GetWorld()->GetTimeSeconds() });

		if (NewState == EMovementState::EMS_Airborne)
		{
			bWallJumpAirBoost = true;
		}
		else
		{
			bControllerTilting = false;
		}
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
		OnMoveDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Airborne:
	{
		OnAirborneDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_WallRun:
	{
		bHasRecentlySlid = false;
		SlideElapsedTime = 0.f;

		Velocity.X = Velocity.GetSafeNormal2D().X * WallRunEnterSpeed2D;
		Velocity.Y = Velocity.GetSafeNormal2D().Y * WallRunEnterSpeed2D;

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
		SlideDecelerationAmount = (Velocity.Size() - CrouchSpeed) / FMath::Max(
			SlideMaxDuration - SlideElapsedTime, 0.1f);
		OnSlideDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Downed:
	{
		DownedStartControlRotation = CharacterPlayer->GetControlRotation();
		DownedStartTime = GetWorld()->GetTimeSeconds();
		// if (OldState == EMovementState::EMS_Move)
		// {
		// 	Velocity = FVector::ZeroVector;
		// }

		Velocity += ReceivedDamageDirection * ReceivedDamageForce;
		OnDownedDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Dead:
	{
		ClearDeathMovementState();
		DeathStartControlRotation = CharacterPlayer->GetControlRotation();
		DeathStartTime = GetWorld()->GetTimeSeconds();
		break;
	}
	default:
		break;
	}

	if (OldState == EMovementState::EMS_Airborne && (NewState == EMovementState::EMS_Move || NewState == EMovementState::EMS_Slide))
	{
		OnLandDelegate.Broadcast(LastVelocityBeforeLand.Z);
	}

	if (OldState == EMovementState::EMS_Dead && NewState != EMovementState::EMS_Dead &&
		IsValid(PlayerController) && IsValid(PlayerController->PlayerCameraManager))
	{
		PlayerController->PlayerCameraManager->StopCameraFade();
		PlayerController->PlayerCameraManager->StartCameraFade(1.f, 0.f, 1.f, FLinearColor::Black, true);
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
	if (bDeadRequested || CurrentMovementState == EMovementState::EMS_Dead ||
		!IsValid(CharacterPlayer) || CharacterPlayer->IsDead() || !GetWorld()) return;
	ReceivedDamageType = DamageInfo.DamageType;
	LastDamagedWorldTime = GetWorld()->GetTimeSeconds();
	ReceivedDamageDirection = DamageInfo.HitDirection;
	ReceivedDamageForce = DamageInfo.DamageAmount; //TODO: ���� �ʿ�

	switch (ReceivedDamageType)
	{
	case EGameDamageType::Melee:
		bDamageSlowDebuff = true;
		break;
	case EGameDamageType::Charge:
		if (CurrentMovementState == EMovementState::EMS_Move ||
			CurrentMovementState == EMovementState::EMS_Airborne)
		{
			bIsInvincible = true;
			bDownedDamage = true;
		}
		break;
	default:
		bDamageSlowDebuff = true;
		break;
	}
}

void UPlayerMovementComponent::NotifyGravityLaunchForce(const FVector& Direction, float ForceAmount)
{
	if (CurrentMovementState == EMovementState::EMS_Airborne ||
		CurrentMovementState == EMovementState::EMS_Move ||
		CurrentMovementState == EMovementState::EMS_Slide ||
		CurrentMovementState == EMovementState::EMS_WallRun ||
		CurrentMovementState == EMovementState::EMS_Mantle)
	{
		bGravityLaunchForceRequested = true;
		bAirborneFromGravityLauncher = true;
		GravityLaunchForceDir = Direction;
		GravityLaunchForceAmount = ForceAmount;
	}
}

void UPlayerMovementComponent::NotifyJumpPadLaunchForce(float ForceAmount)
{
	if (CurrentMovementState == EMovementState::EMS_Airborne ||
		CurrentMovementState == EMovementState::EMS_Move ||
		CurrentMovementState == EMovementState::EMS_Slide ||
		CurrentMovementState == EMovementState::EMS_WallRun ||
		CurrentMovementState == EMovementState::EMS_Mantle)
	{
		bJumpPadForceRequested = true;
		JumpPadForceAmount = ForceAmount;
	}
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
	bJumpPressed = bPressed;
}

void UPlayerMovementComponent::SetShiftPressed(bool bPressed)
{
	bShiftPressed = bPressed;
}


void UPlayerMovementComponent::SetCrouchPressed(bool bPressed)
{
	bCrouchPressed = bPressed;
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

void UPlayerMovementComponent::SyncStaminaActivity()
{
	if (!StaminaComponent) return;
	const bool bGameplayActive = CurrentMovementState != EMovementState::EMS_Dead &&
		CurrentMovementState != EMovementState::EMS_Downed;
	StaminaComponent->SetRecoveryEnabled(bGameplayActive);
	// Finish a dash even if it spends the last points; don't keep sprinting afterward.
	if (!bIsDashing && bIsRunning && !StaminaComponent->CanRun())
	{
		bIsRunning = false;
	}
	// Only actual forward running drains stamina, not standing still or dashing in place.
	StaminaComponent->SetRunningDrainEnabled(
		bGameplayActive && CurrentMovementState == EMovementState::EMS_Move &&
		bIsRunning && Input.MovementInput2D.Y > 0.f && !Input.WorldInputDir.IsNearlyZero());
}

void UPlayerMovementComponent::CacheInput()
{
	Input.WorldInputDir = ConsumeInputVector().GetSafeNormal();
	Input.MovementInput2D = MovementInputVector;
	Input.bJumpPressed = bJumpPressed;
	Input.bShiftPressed = bShiftPressed;
	Input.bCrouchHeld = bCrouchPressed;

	//bJumpPressed = false;
	//bShiftPressed = false;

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
		Input.WorldInputDir = WorldDir.GetSafeNormal();

		Input.bJumpPressed = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Space) || Input.bJumpPressed;
		Input.bShiftPressed = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Shift) || Input.bShiftPressed;
		Input.bCrouchHeld = MovementTriggerKeyMap.FindRef(EMovementTriggerKey::Ctrl) || Input.bCrouchHeld;
	}
}

void UPlayerMovementComponent::UpdateDamageFlags()
{
	const float ElapsedTimeFromLastDamage = GetWorld()->GetTimeSeconds() - LastDamagedWorldTime;

	if (bDamageSlowDebuff)
	{
		if (ElapsedTimeFromLastDamage > DamageSlowDebuffDuration)
		{
			bDamageSlowDebuff = false;
		}
	}

	if (bIsInvincible)
	{
		if (ElapsedTimeFromLastDamage > DownedInvincibleDuration)
		{
			bIsInvincible = false;
		}
	}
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

void UPlayerMovementComponent::AddControllerRoll(float DeltaTime, const FVector& WallRunDirection, EWallRunSide WallRunSide)
{
	FVector PlayerForward = CharacterPlayer->GetActorForwardVector();

	float Angle = FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(PlayerForward, WallRunDirection)));
	float DirectionSign = FMath::Sign(FVector::CrossProduct(WallRunDirection, PlayerForward).Z);
	float SignedAngle = Angle * DirectionSign;
	float TargetRoll = 0.f;

	if (WallRunSide == EWallRunSide::EWRS_Left)
	{
		TargetRoll = FMath::GetMappedRangeValueClamped(
			FVector2D(0.f, 90.f),
			FVector2D(WallRunCameraTiltAngle, 0.f),
			FMath::Abs(SignedAngle));

	}
	else if (WallRunSide == EWallRunSide::EWRS_Right)
	{
		TargetRoll = FMath::GetMappedRangeValueClamped(
			FVector2D(0.f, 90.f),
			FVector2D(-WallRunCameraTiltAngle, 0.f),
			FMath::Abs(SignedAngle));
	}

	FRotator CurrentControlRotation = CharacterPlayer->GetControlRotation();
	float CurrentRoll = FMath::UnwindDegrees(CurrentControlRotation.Roll);
	float NewRoll = FMath::FInterpTo(CurrentRoll, TargetRoll, DeltaTime, WallRunCameraTiltInterpSpeed);
	FRotator NewControlRotation = CurrentControlRotation;
	NewControlRotation.Roll = NewRoll;
	PlayerController->SetControlRotation(NewControlRotation);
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
	bGravityLaunchForceRequested = false;
	bJumpPadForceRequested = false;
	bAirborneFromGravityLauncher = false;
	GravityLaunchForceDir = FVector::ZeroVector;
	GravityLaunchForceAmount = 0.f;
	JumpPadForceAmount = 0.f;
	JumpPadInitialVelocityXY = FVector::ZeroVector;
	bDownedDamage = false;
	bDamageSlowDebuff = false;
	bIsInvincible = false;
	ReceivedDamageDirection = FVector::ZeroVector;
	ReceivedDamageForce = 0.f;
	bControllerTilting = false;
	bTiltRecovering = false;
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
	CurrentJumpCount = 0;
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
	bJumpPressed = false;
	bShiftPressed = false;
	bCrouchPressed = false;
	ConsumeInputVector();
	ReloadSpeedBlend = {};
	FiringSpeedBlend = {};
	WeaponMovementSpeedMultiplier = 1.f;
	SetIsDashing(false);
	ElapsedTimeFromDash = 0.f;
	// Keep the actual capsule size: standing up under a ceiling is unsafe.
	if (IsValid(CharacterPlayer) && IsValid(CharacterPlayer->GetCapsuleComponent()))
	{
		bIsCrouching = CharacterPlayer->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()
			< DefaultCapsuleHalfHeight - KINDA_SMALL_NUMBER;
	}
	if (IsValid(StaminaComponent))
	{
		StaminaComponent->SetRunningDrainEnabled(false);
		StaminaComponent->SetRecoveryEnabled(false);
	}
	UpdateComponentVelocity();
}

void UPlayerMovementComponent::NotifyRespawned()
{
	// This API is for an explicit recovery, not ordinary live-player teleports.
	if (bDeadRequested || CurrentMovementState == EMovementState::EMS_Dead)
	{
		bDeadRequested = false;
		bRespawnRequested = true;
	}
}

void UPlayerMovementComponent::ConsumeRespawnRequest()
{
	if (!bRespawnRequested || CharacterPlayer->IsDead()) return;
	ClearDeathMovementState();
	bCanExtendJump = true;
	JumpBoostWindowRemaining = JumpBoostInputWindow;
	if (IsValid(CharacterPlayer->GetCameraComponent()))
	{
		CharacterPlayer->GetCameraComponent()->SetRelativeLocation(CharacterPlayer->GetDefaultCameraRelativeLocation());
	}
	PlayerController->SetControlRotation(CharacterPlayer->GetActorRotation());
	const bool bGrounded = IsGrounded();
	SetMovementState(bGrounded ? EMovementState::EMS_Move : EMovementState::EMS_Airborne);
	bRespawnRequested = false;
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
	if (DecompressionVelocity.Z > 1.f) return;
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
		if (IsValid(CharacterPlayer) && IsValid(PlayerController) && IsValid(UpdatedComponent) && GetWorld()) AbortMantle();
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
			DecompressionVelocity = FVector::ZeroVector;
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
			if (DecompressionVelocity.Z <= 1.f && Remaining.Z > 0.f) Remaining.Z = 0.f;
		}
		Planes.Add(Normal);
		ClipPlayerVelocity(Velocity, Planes);
		ClipPlayerVelocity(DecompressionVelocity, Planes);
		ClipPlayerVelocity(Remaining, Planes);
	}
	bGroundCacheValid = false;
}

bool UPlayerMovementComponent::TryStepUp(const FHitResult& BarrierHit, const FVector& RemainingDelta)
{
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || MaxStepHeight <= 0.f || !GroundInfo.bWalkableFloor ||
		GroundInfo.FloorDistance > GroundContactTolerance || DecompressionVelocity.Z > 1.f ||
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
	if (Input.bCrouchHeld && Speed >= RunSpeed)
	{
		SlideStartDirection = FloorDirection;
		Velocity = FloorDirection * (Speed + (bHasRecentlySlid ? 0.f : SlideAdditionalSpeed));
		SetIsDashing(false);
		SlideResetTimer = 0.f;
		CrouchCapsule(0.f); // set the stance flag; interpolation starts next tick
		SetMovementState(EMovementState::EMS_Slide);
		return;
	}
	if (bIsDashing || Input.bCrouchHeld || !Input.MovementInput2D.IsZero())
	{
		float WishSpeed = (bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed)) * WeaponMovementSpeedMultiplier;
		if (bDamageSlowDebuff) WishSpeed *= DamageSlowDebuffMultiplier;
		Velocity = FloorDirection * FMath::Min(Speed, static_cast<double>(WishSpeed));
	}
	else Velocity = FVector::ZeroVector;
	SetMovementState(EMovementState::EMS_Move);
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
			AirborneStartTime = GetWorld()->GetTimeSeconds();
			bCoyoteTimeActivated = true;
			if (State == EMovementState::EMS_Slide)
			{
				bShouldKeepSlideSpeed = true;
				LastSlideSpeedBeforeAirborne = Velocity;
			}
			SetMovementState(EMovementState::EMS_Airborne);
		}
		return;
	}
	// Descending contact only. A floor probe alone must never cancel a jump.
	if (PreMoveTotalVelocity.Z > 0.0 || DecompressionVelocity.Z > 1.f ||
		!IsGrounded() || bGravityLaunchForceRequested || bJumpPadForceRequested) return;
	SnapToGround();
	if (State == EMovementState::EMS_Airborne) FinishLanding(PreMoveVelocity, PreMoveTotalVelocity);
	else if (State == EMovementState::EMS_WallRun && IsGrounded())
	{
		Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal);
		SetMovementState(EMovementState::EMS_Move);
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
		Input.bCrouchHeld || bIsCrouching || bGravityLaunchForceRequested || bJumpPadForceRequested ||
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
	if (!DecompressionVelocity.IsNearlyZero()) MoveWithCollisions(DecompressionVelocity * DeltaTime, false);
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
