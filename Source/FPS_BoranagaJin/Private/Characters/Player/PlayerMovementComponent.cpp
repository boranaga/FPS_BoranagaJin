#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "PlayerMovementSimulation.h"
#include "Characters/StaminaComponent.h"
#include "Engine/Engine.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveVector.h"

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
	LastFrameWorldTime = GetWorld() ? GetWorld()->GetTimeSeconds() : -1.0;
	CurrentMovementState = EMovementState::EMS_Airborne;
	UpdateIndependentStates(CurrentMovementState);
	CurrentJumpCount = MaxJumpCount; // No jump until a valid floor or coyote window.
	OnAirborneDelegate.Broadcast();

	// HUD subscribes directly to UStaminaComponent; legacy Pawn relay is kept for compatibility.
	// No PlayerMovement-owned stamina initialization or broadcast.
}

void UPlayerMovementComponent::TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_Tick);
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

	LastSimulationStepCount = 0;
	const double FrameEnd = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const double FrameStart = LastFrameWorldTime >= 0.0 ? FMath::Min(LastFrameWorldTime, FrameEnd) : FMath::Max(0.0, FrameEnd - DeltaTime);
	LastFrameWorldTime = FrameEnd;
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

	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= SMALL_NUMBER || ShouldSkipUpdate(DeltaTime)) return;
	if (IsScriptedMovementActive())
	{
		TickScriptedMovement(DeltaTime);
		return;
	}
	bIsStepping = false;
	RefreshGroundInfo(true);
	ConsumeRuntimeReset();
	ConsumeDeadRequest();
	ConsumeLadderRestore();
	UpdateIgnoredLadder();
	if (!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return;
	const uint32 FrameRevision = ResetRuntime.MovementResetRevision;
	const uint32 FrameObservation = ObservationRuntime.MovementObservationRevision;
	// Bounded equal-sized substeps cover all frame time. On a severe hitch, step size may exceed the target.
	const int32 Steps = PlayerMovementSimulation::GetStepCount(DeltaTime, MaxSimulationStep, MaxSimulationIterations, bEnableMovementSubstepping);
	const float StepDelta = DeltaTime / Steps;
	FVector TotalDisplacement = FVector::ZeroVector;
	bool bDashFrame = false;
	bool bCompleted = true;
	bInsideSimulation = true;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		SimulationTime = PlayerMovementSimulation::GetStepEndTime(FrameStart, FrameEnd, Index, Steps);
		if (Index == 0) CacheInput();
		else ClearInputEdges();
		if (ResetRuntime.bDeadRequested || CharacterPlayer->IsDead())
		{
			ConsumeDeadRequest();
			if (FrameObservation != ObservationRuntime.MovementObservationRevision) { bCompleted = false; break; }
		}
		FVector StepDisplacement = FVector::ZeroVector;
		if (!SimulateMovementStep(StepDelta, StepDisplacement, bDashFrame)) { bCompleted = false; break; }
		TotalDisplacement += StepDisplacement;
		++LastSimulationStepCount;
		if (!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer) || FrameRevision != ResetRuntime.MovementResetRevision ||
			FrameObservation != ObservationRuntime.MovementObservationRevision) { bCompleted = false; break; }
	}
	bInsideSimulation = false;
	ClearInputEdges();
	if (!bCompleted || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer))
	{
		if (IsValid(StaminaComponent)) StaminaComponent->SetMovementActivity(false, false);
		return;
	}
	ActualVelocity = TotalDisplacement / DeltaTime;
	if (ActualVelocity.ContainsNaN()) ActualVelocity = FVector::ZeroVector;
	SyncStaminaActivity(bDashFrame);
	UpdateComponentVelocity();
	if (IsValid(UpdatedComponent)) UpdatedComponent->ComponentVelocity = ActualVelocity;
	if (bPrintMovementDebug && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(2, 0.f, FColor::Cyan,
			FString::Printf(TEXT("Actual speed: %.1f | Floor: %.2f | Walkable: %d | Steps: %d | Mode: %s | Action: %s"),
				ActualVelocity.Size(), GroundInfo.FloorDistance, GroundInfo.bWalkableFloor ? 1 : 0,
				LastSimulationStepCount, *UEnum::GetValueAsString(LocomotionMode), *UEnum::GetValueAsString(ActionState)));
	}
}

bool UPlayerMovementComponent::SimulateMovementStep(float DeltaTime, FVector& OutDisplacement, bool& bOutDashFrame)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_SimulationStep);
	const uint32 TickResetRevision = ResetRuntime.MovementResetRevision;
	const uint32 StepObservationRevision = ObservationRuntime.MovementObservationRevision;
	WallRuntime.WallRunStepSeconds = DeltaTime;
	RefreshGroundInfo();
	bControllerTilting = false;
	WallRuntime.WallCameraTargetRoll = 0.f;
	UpdateWeaponMovementSpeedMultiplier(DeltaTime);


	UpdateWallCooldowns();
	if (JumpRuntime.bJumpBuffered && !HasBufferedJump()) ClearJumpBuffer();


	if (Input.bJumpJustReleased || !Input.bJumpHeld) JumpRuntime.bCanExtendJump = false;
	if (ActionState != EPlayerActionState::Normal)
	{
		ExternalRuntime.bPendingLaunchXY = ExternalRuntime.bPendingLaunchZ = false;
		if (ActionState == EPlayerActionState::Dead) ExternalRuntime.PendingMovementImpulse = FVector::ZeroVector;
		ClearJumpBuffer();
		JumpRuntime.bCanExtendJump = false;
		bIsRunning = false;
	}
	else
	{
		// Shift press attempts one dash; held Shift requests forward sprint independently.
		bIsRunning = Input.bShiftHeld && Input.MovementInput2D.Y > 0.f &&
			!bIsCrouching && !Input.bCrouchHeld && IsValid(StaminaComponent) && StaminaComponent->CanRun() &&
			!(CharacterPlayer->GetMeleeComponent() && CharacterPlayer->GetMeleeComponent()->IsGuarding());
	}

	// Launch requests take priority over ordinary movement actions, except downing/death.
	if (DamageRuntime.bDownedDamage && ActionState == EPlayerActionState::Normal)
	{
		DamageRuntime.bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
	}
	else if (!ConsumePendingLaunch()) TickState(DeltaTime);
	if (StepObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return false;
	ConsumePendingImpulse();
	if (CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Airborne)
		SetIsDashing(false);
	if (ActionState != EPlayerActionState::Normal)
	{
		ExternalRuntime.bPendingLaunchXY = ExternalRuntime.bPendingLaunchZ = false;
		if (ActionState == EPlayerActionState::Dead) ExternalRuntime.PendingMovementImpulse = FVector::ZeroVector;
		ClearJumpBuffer();
	}

	if (!IsValid(UpdatedComponent) || !IsValid(CharacterPlayer) || StepObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision) return false;
	UpdateDecompressionVelocity(DeltaTime);
	UpdateExternalAccelerationVelocity(DeltaTime);

	bool bDashFinished = false;
	const bool bDashFrame = bIsDashing;
	bOutDashFrame |= bDashFrame;
	FVector DisplacementCorrection = AdvanceDash(DeltaTime, bDashFinished);
	DisplacementCorrection += AdvanceGroundImpulse(DeltaTime);
	if (CurrentMovementState == EMovementState::EMS_Airborne)
	{
		// Exact constant-acceleration displacement for ordinary free flight.
		DisplacementCorrection.Z += AdvanceAirVertical(DeltaTime);
		JumpRuntime.JumpBoostWindowRemaining = FMath::Max(0.f, JumpRuntime.JumpBoostWindowRemaining - DeltaTime);
	}

	if (StepObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent)) return false;
	const FVector PreMoveVelocity = Velocity;
	const FVector PreMoveTotalVelocity = Velocity + GetContinuousExternalVelocity() + ExternalRuntime.GroundImpulseVelocity;
	const FVector MovementStart = UpdatedComponent->GetComponentLocation();
	const uint32 ObservationRevision = ObservationRuntime.MovementObservationRevision;
	ObservationRuntime.PenetrationCorrection = FVector::ZeroVector;
	ObservationRuntime.bMeasuringMovement = true;
	if (CurrentMovementState == EMovementState::EMS_Mantle)
	{
		MoveMantle(DeltaTime);
	}
	else if (CurrentMovementState == EMovementState::EMS_Ladder)
	{
		MoveLadder(DeltaTime);
	}
	else
	{
		const float LocomotionTime = CurrentMovementState == EMovementState::EMS_WallRun ? WallRuntime.WallRunStepSeconds : DeltaTime;
		MoveWithCollisions(PreMoveVelocity * LocomotionTime + (GetContinuousExternalVelocity() + ExternalRuntime.GroundImpulseVelocity) * DeltaTime + DisplacementCorrection,
			CurrentMovementState == EMovementState::EMS_Move && IsGrounded());
	}
	ObservationRuntime.bMeasuringMovement = false;
	if (!IsValid(UpdatedComponent)) return false;
	// A hit/overlap callback can load a save or teleport during the sweep.
	// Do not measure that discontinuity or finalize the old floor transition.
	if (ObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return false;
	OutDisplacement = UpdatedComponent->GetComponentLocation() - MovementStart - ObservationRuntime.PenetrationCorrection;
	if (OutDisplacement.ContainsNaN()) OutDisplacement = FVector::ZeroVector;
	ActualVelocity = OutDisplacement / DeltaTime;

	// Floor snapping is a contact correction, not locomotion displacement.
	RefreshGroundInfo();
	if (bDashFrame && bIsDashing) FinishDashFrame(PreMoveVelocity);
	if (ObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return false;
	if (CurrentMovementState == EMovementState::EMS_Airborne)
		JumpRuntime.AirborneCarrySpeed = FMath::Min(JumpRuntime.AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
	FinishMovement(PreMoveVelocity, PreMoveTotalVelocity);
	if (ObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return false;
	if (bDashFrame && bDashFinished && bIsDashing) SetIsDashing(false);
	if (ObservationRevision != ObservationRuntime.MovementObservationRevision || TickResetRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent) || !IsValid(CharacterPlayer)) return false;
	RefreshIncapacitatedLocomotionMode();
	return ObservationRevision == ObservationRuntime.MovementObservationRevision && TickResetRevision == ResetRuntime.MovementResetRevision;
}

double UPlayerMovementComponent::GetMovementTime() const
{
	return bInsideSimulation ? SimulationTime : (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0);
}

void UPlayerMovementComponent::ClearInputEdges()
{
	Input.bJumpJustPressed = Input.bJumpJustReleased = false;
	Input.bShiftJustPressed = Input.bShiftJustReleased = false;
	Input.bCrouchJustPressed = Input.bCrouchJustReleased = false;
}

void UPlayerMovementComponent::SetMovementState(EMovementState NewState)
{
	if (CurrentMovementState == NewState) return;
	// Only a pending explicit recovery may leave the terminal death state.
	if (ActionState == EPlayerActionState::Dead &&
		(!ResetRuntime.bRespawnRequested || !IsValid(CharacterPlayer) || CharacterPlayer->IsDead())) return;
	PreviousMovementState = CurrentMovementState;
	CurrentMovementState = NewState;
	UpdateIndependentStates(NewState);

	OnMovementStateChanged(PreviousMovementState, NewState);
}

void UPlayerMovementComponent::OnMovementStateChanged(EMovementState OldState, EMovementState NewState)
{
	const uint32 StateRevision = ResetRuntime.MovementResetRevision;
	// Prone lives in EMS_Move. Downed, death, a slide or a wall run end the wish; the capsule gets up once back in EMS_Move.
	if (bProneWanted && NewState != EMovementState::EMS_Move)
	{
		bProneWanted = false;
		bProneTransition = true;
	}
	switch (OldState)
	{
	case EMovementState::EMS_Move:
	{
		SlideResetTimer = 0.f;
		break;
	}

	case EMovementState::EMS_Airborne:
		bControllerTilting = false;
		WallRuntime.WallCameraTargetRoll = 0.f;
		JumpRuntime.bWallJumpAirBoost = false;
		JumpRuntime.bShouldKeepSlideSpeed = false;
		bCoyoteTimeActivated = false;
		JumpRuntime.bCanExtendJump = false;
		JumpRuntime.JumpBoostWindowRemaining = 0.f;
		JumpRuntime.AirborneCarrySpeed = 0.f;
		break;
	case EMovementState::EMS_WallRun:
	{
		OnWallRunEndDelegate.Broadcast();
		if (StateRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent)) return;
		WallRunElapsedTime = 0.f;
		WallRuntime.bIsDeceleratingZ = false;

		if (!ResetRuntime.bResettingMovement && WallRuntime.CurrentWallHit.IsValidBlockingHit())
			WallRuntime.CooldownWalls.Add({ WallRuntime.CurrentWallHit, GetMovementTime() });

		WallRuntime.WallRunReentryTime = GetMovementTime() + WallJumpBuffer;
		bControllerTilting = false;
		WallRuntime.WallCameraTargetRoll = 0.f;
		WallRuntime.CurrentWallRunSide = EWallRunSide::EWRS_None;
		WallRuntime.CurrentWallHit = FHitResult();
		bCoyoteTimeActivated = false;
		CurrentJumpCount = MaxJumpCount;
		break;
	}

	case EMovementState::EMS_Mantle:
		ResetMantlePath();
		break;
	case EMovementState::EMS_Ladder:
		ResetLadder();
		break;
	case EMovementState::EMS_Slide:
	{
		OnSlideEndDelegate.Broadcast();
		if (StateRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent)) return;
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

	if (StateRevision != ResetRuntime.MovementResetRevision || !IsValid(UpdatedComponent)) return;
	switch (NewState)
	{
	case EMovementState::EMS_Move:
	{
		CurrentJumpCount = 0;
		bCoyoteTimeActivated = false;
		JumpRuntime.bCanExtendJump = false;
		JumpRuntime.JumpBoostWindowRemaining = 0.f;
		JumpRuntime.AirborneCarrySpeed = 0.f;
		OnMoveDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_Airborne:
	{
		ElapsedTimeFromSurface = 0.f;
		JumpRuntime.AirborneCarrySpeed = FMath::Max(static_cast<float>(Velocity.Size2D()), bIsDashing ? DashEndSpeed : 0.f);
		if (!bCoyoteTimeActivated) CurrentJumpCount = MaxJumpCount;
		OnAirborneDelegate.Broadcast();
		break;
	}
	case EMovementState::EMS_WallRun:
	{
		bHasRecentlySlid = false;
		SlideElapsedTime = 0.f;

		const FVector Tangent = FVector::CrossProduct(WallRuntime.CurrentWallHit.ImpactNormal,
			WallRuntime.CurrentWallRunSide == EWallRunSide::EWRS_Left ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
		Velocity.X = Tangent.X * WallRuntime.WallRunEnterSpeed2D * GetVoluntarySpeedMultiplier();
		Velocity.Y = Tangent.Y * WallRuntime.WallRunEnterSpeed2D * GetVoluntarySpeedMultiplier();
		WallRunElapsedTime = 0.f;
		CurrentJumpCount = MaxJumpCount;

		if (WallRuntime.WallRunEnterMode == EWallRunEnter::EWRE_Upward)
		{
			WallRuntime.bIsDeceleratingZ = true;
			Velocity.Z = 700.f;
		}
		else if (WallRuntime.WallRunEnterMode == EWallRunEnter::EWRE_Downward)
		{
			WallRuntime.bIsDeceleratingZ = true;
			Velocity.Z = -700.f;
		}
		else if (WallRuntime.WallRunEnterMode == EWallRunEnter::EWRE_Neutral)
		{
			WallRuntime.bIsDeceleratingZ = false;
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
	case EMovementState::EMS_Ladder:
	{
		bHasRecentlySlid = false;
		SlideElapsedTime = 0.f;
		CurrentJumpCount = MaxJumpCount;
		bCoyoteTimeActivated = false;
		JumpRuntime.bCanExtendJump = false;
		bIsRunning = false;
		break;
	}
	case EMovementState::EMS_Slide:
	{
		bHasRecentlySlid = true;
		CurrentJumpCount = 0;
		bCoyoteTimeActivated = false;
		JumpRuntime.bCanExtendJump = false;
		JumpRuntime.JumpBoostWindowRemaining = 0.f;
		JumpRuntime.AirborneCarrySpeed = 0.f;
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
		JumpRuntime.bCanExtendJump = false;
		bIsRunning = false;
		ExternalRuntime.bPendingLaunchXY = ExternalRuntime.bPendingLaunchZ = false;
		ExternalRuntime.PendingLaunchVelocity = FVector::ZeroVector;
		SetIsDashing(false);
		DamageRuntime.DownedStartTime = GetMovementTime();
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
		DamageRuntime.DeathStartTime = GetMovementTime();
		break;
	}
	default:
		break;
	}

	if (StateRevision == ResetRuntime.MovementResetRevision && !ResetRuntime.bResettingMovement && OldState == EMovementState::EMS_Airborne && (NewState == EMovementState::EMS_Move || NewState == EMovementState::EMS_Slide))
	{
		OnLandDelegate.Broadcast(ObservationRuntime.LastVelocityBeforeLand.Z);
	}

}

void UPlayerMovementComponent::UpdateIndependentStates(EMovementState State)
{
	ActionState = EPlayerActionState::Normal;
	switch (State)
	{
	case EMovementState::EMS_Move: LocomotionMode = EPlayerLocomotionMode::Grounded; break;
	case EMovementState::EMS_Airborne: LocomotionMode = EPlayerLocomotionMode::Airborne; break;
	case EMovementState::EMS_Slide: LocomotionMode = EPlayerLocomotionMode::Slide; break;
	case EMovementState::EMS_WallRun: LocomotionMode = EPlayerLocomotionMode::WallRun; break;
	case EMovementState::EMS_Mantle: LocomotionMode = EPlayerLocomotionMode::Mantle; break;
	case EMovementState::EMS_Ladder: LocomotionMode = EPlayerLocomotionMode::Ladder; break;
	case EMovementState::EMS_Downed: ActionState = EPlayerActionState::Downed; RefreshIncapacitatedLocomotionMode(); break;
	case EMovementState::EMS_Dead: ActionState = EPlayerActionState::Dead; RefreshIncapacitatedLocomotionMode(); break;
	}
}

void UPlayerMovementComponent::RefreshIncapacitatedLocomotionMode()
{
	if (ActionState != EPlayerActionState::Normal)
		LocomotionMode = IsGrounded() && Velocity.Z + GetContinuousExternalVelocity().Z <= 0.0
			? EPlayerLocomotionMode::Grounded : EPlayerLocomotionMode::Airborne;
}

void UPlayerMovementComponent::TickState(float DeltaTime)
{
	if (ActionState == EPlayerActionState::Dead) { TickDead(DeltaTime); return; }
	if (ActionState == EPlayerActionState::Downed) { TickDowned(DeltaTime); return; }
	switch (LocomotionMode)
	{
	case EPlayerLocomotionMode::Grounded: TickMove(DeltaTime); break;
	case EPlayerLocomotionMode::Slide: TickSlide(DeltaTime); break;
	case EPlayerLocomotionMode::Airborne: TickAirborne(DeltaTime); break;
	case EPlayerLocomotionMode::WallRun: TickWallRun(DeltaTime); break;
	case EPlayerLocomotionMode::Mantle: TickMantle(DeltaTime); break;
	case EPlayerLocomotionMode::Ladder: TickLadder(DeltaTime); break;
	}
}

void UPlayerMovementComponent::NotifyDeath()
{
	ResetRuntime.bRespawnRequested = false;
	ResetRuntime.bDeadRequested = true;
}

void UPlayerMovementComponent::NotifyRespawned()
{
	if (IsValid(CharacterPlayer) && CharacterPlayer->IsDead()) return;
	ResetMovementRuntime();
}

void UPlayerMovementComponent::ConsumeDeadRequest()
{
	if (!ResetRuntime.bDeadRequested && !CharacterPlayer->IsDead()) return;
	ResetRuntime.bDeadRequested = false;
	ResetRuntime.bRespawnRequested = false;
	SetMovementState(EMovementState::EMS_Dead);
}

void UPlayerMovementComponent::ClearDeathMovementState()
{
	Velocity = FVector::ZeroVector;
	ResetDecompressionVelocity();
	bIsRunning = false;
	bIsStepping = false;

	ClearExternalMovementRequests();
	DamageRuntime.bDownedDamage = false;

	DamageRuntime.DamageSlowUntil = DamageRuntime.GasSlowUntil = DamageRuntime.InvincibleUntil = 0.0;
	ReceivedDamageType = EGameDamageType::None;
	ReceivedDamageDirection = FVector::ZeroVector;
	ReceivedDamageForce = 0.f;
	bControllerTilting = false;
	WallRuntime.WallCameraTargetRoll = 0.f;
	WallRuntime.bIsDeceleratingZ = false;
	WallRuntime.CurrentWallRunSide = EWallRunSide::EWRS_None;
	WallRuntime.CurrentWallHit = FHitResult();
	WallRunElapsedTime = 0.f;
	WallRuntime = {};
	SlideRuntime = {};
	JumpRuntime = {};
	bHasRecentlySlid = false;
	SlideStateElapsedTime = 0.f;
	SlideElapsedTime = 0.f;
	SlideResetTimer = 0.f;

	ResetMantlePath();
	ResetLadder();
	ResetMovementObservation();
	CurrentJumpCount = MaxJumpCount;
	JumpRuntime.AirborneCarrySpeed = 0.f;
	WallRuntime.WallRunReentryTime = 0.0;
	ElapsedTimeFromSurface = 0.f;
	bCoyoteTimeActivated = false;
	JumpRuntime.bCanExtendJump = false;
	JumpRuntime.CurrJumpHoldTime = 0.f;
	JumpRuntime.JumpBoostWindowRemaining = 0.f;
	MovementInputVector = FVector2D::ZeroVector;
	Input = FCachedInput();



	ResetInputState();
	ReloadSpeedBlend = {};
	FiringSpeedBlend = {};
	WeaponMovementSpeedMultiplier = 1.f;
	SetIsDashing(false);
	ElapsedTimeFromDash = 0.f;
	DashRuntime.DashElapsedSeconds = 0.0;
	DashRuntime.DashCollisionScale = 1.f;
	// Keep the actual capsule size: standing up under a ceiling is unsafe.
	if (IsValid(CharacterPlayer) && IsValid(CharacterPlayer->GetCapsuleComponent()))
	{
		const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
		bIsCrouching = Capsule->GetUnscaledCapsuleHalfHeight()
			< DefaultCapsuleHalfHeight - KINDA_SMALL_NUMBER;
		// A prone capsule gets up by itself where there is room (also back to the standing radius).
		bProneWanted = false;
		bIsProne = Capsule->GetUnscaledCapsuleHalfHeight() < CrouchCapsuleHalfHeight - 0.01f;
		bProneTransition = bIsProne || Capsule->GetUnscaledCapsuleRadius() < DefaultCapsuleRadius - 0.01f;
	}
	if (IsValid(StaminaComponent))
	{
		StaminaComponent->SetMovementActivity(false, false);
	}
	UpdateComponentVelocity();
}

void UPlayerMovementComponent::ConsumeRuntimeReset()
{
	if (!ResetRuntime.bRuntimeResetRequested) return;
	ResetRuntime.bRuntimeResetRequested = false;
	ResetRuntime.bResettingMovement = true;
	ClearDeathMovementState();
	ResetRuntime.bDeadRequested = false;
	const bool bDead = CharacterPlayer->IsDead();
	ResetRuntime.bRespawnRequested = !bDead;
	RefreshGroundInfo(true);
	SetMovementState(bDead ? EMovementState::EMS_Dead :
		(IsGrounded() ? EMovementState::EMS_Move : EMovementState::EMS_Airborne));
	if (bDead) DamageRuntime.DeathStartTime = GetMovementTime();
	ResetRuntime.bRespawnRequested = false;
	ResetRuntime.bResettingMovement = false;
	WallRuntime.CooldownWalls.Reset();
	WallRuntime.WallRunReentryTime = 0.0;
	if (CurrentMovementState == EMovementState::EMS_Move) CurrentJumpCount = 0;
}

void UPlayerMovementComponent::ResetMovementRuntime()
{
	if (ResetRuntime.bResettingMovement) return;
	ScriptedRuntime = {};
	ResetRuntime.bRuntimeResetRequested = true;
	++ResetRuntime.MovementResetRevision;
	// Invalidate the sweep immediately, including a teleport from a hit callback.
	ResetRuntime.bResettingMovement = true;
	if (HasBegunPlay()) ClearDeathMovementState();
	else ResetMovementObservation();
	ResetRuntime.bResettingMovement = false;
}

FPlayerMovementCameraPresentation UPlayerMovementComponent::GetCameraPresentation() const
{
	FPlayerMovementCameraPresentation Data;
	Data.bWallTiltActive = bControllerTilting;
	Data.WallTargetRoll = WallRuntime.WallCameraTargetRoll;
	Data.WallTiltInterpSpeed = WallRunCameraTiltInterpSpeed;
	Data.WallRecoveryCurve = WallRunTiltRecoverCurve.Get();
	if (ActionState == EPlayerActionState::Normal && LocomotionMode == EPlayerLocomotionMode::WallRun)
	{
		const float RecoveryDuration = FMath::Min(1.f, WallRunMaxDuration);
		if (RecoveryDuration > SMALL_NUMBER && WallRunElapsedTime >= WallRunMaxDuration - RecoveryDuration)
			Data.WallRecoveryAlpha = FMath::Clamp(1.f - (WallRunMaxDuration - WallRunElapsedTime) / RecoveryDuration, 0.f, 1.f);
	}
	else if (ActionState == EPlayerActionState::Downed)
	{
		Data.StateElapsed = GetWorld() ? FMath::Max(0.f, static_cast<float>(GetWorld()->GetTimeSeconds() - DamageRuntime.DownedStartTime)) : 0.f;
		Data.PositionCurve = DownedPositionCurve.Get();
		Data.RotationCurve = DownedRotationCurve.Get();
	}
	else if (ActionState == EPlayerActionState::Dead)
	{
		Data.StateElapsed = GetWorld() ? FMath::Clamp(static_cast<float>(GetWorld()->GetTimeSeconds() - DamageRuntime.DeathStartTime), 0.f, DeathCameraAnimDuration + 0.7f) : 0.f;
		Data.PositionCurve = DeathCameraLocationCurve.Get();
		Data.RotationCurve = DeathCameraRotationCurve.Get();
	}
	return Data;
}

void UPlayerMovementComponent::SetWallCameraTarget(const FVector& WallRunDirection, EWallRunSide WallRunSide)
{
	const FVector Forward = CharacterPlayer->GetActorForwardVector().GetSafeNormal2D();
	const double Dot = FMath::Clamp(FVector::DotProduct(Forward, WallRunDirection.GetSafeNormal2D()), -1.0, 1.0);
	const double Angle = FMath::RadiansToDegrees(FMath::Acos(Dot));
	const float Sign = WallRunSide == EWallRunSide::EWRS_Left ? 1.f : -1.f;
	bControllerTilting = WallRunSide != EWallRunSide::EWRS_None;
	WallRuntime.WallCameraTargetRoll = bControllerTilting ? Sign * WallRunCameraTiltAngle * static_cast<float>(1.0 - FMath::Clamp(Angle / 90.0, 0.0, 1.0)) : 0.f;
}

bool UPlayerMovementComponent::IsGameplayActionBlocked() const
{
	return IsScriptedMovementActive() || IsIncapacitated();
}

bool UPlayerMovementComponent::IsIncapacitated() const
{
	return ResetRuntime.bDeadRequested || DamageRuntime.bDownedDamage || ActionState != EPlayerActionState::Normal || (IsValid(CharacterPlayer) && CharacterPlayer->IsDead());
}

void UPlayerMovementComponent::NotifyResetModification()
{
	// Compatibility no-op: legacy trigger-based movement modifiers were never active.
}
