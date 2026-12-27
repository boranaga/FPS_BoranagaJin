#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/ScopedMovementUpdate.h"

void UPlayerMovementComponent::TickSlide(float DeltaTime)
{
	if (DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = false;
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
		Direction = FVector::VectorPlaneProject(SlideRuntime.SlideStartDirection, Normal).GetSafeNormal();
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

void UPlayerMovementComponent::TickWallRun(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_TickWallRun);
	if (DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (Input.bCrouchHeld || WallRuntime.CurrentWallRunSide == EWallRunSide::EWRS_None ||
		WallRunElapsedTime >= WallRunMaxDuration)
	{
		ExitWallRun(true);
		return;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerWallRunContact), false, PawnOwner);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const float Radius = CharacterPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const FVector Normal2D = WallRuntime.CurrentWallHit.ImpactNormal.GetSafeNormal2D();
	const float ProbeRadius = 10.f;
	const float Range = FMath::Max(0.f, Radius + WallRunContactGap - ProbeRadius);
	GetWorld()->SweepSingleByChannel(Hit, Start, Start - Normal2D * Range,
		FQuat::Identity, ECC_GameTraceChannel7, FCollisionShape::MakeSphere(ProbeRadius), Params);
	// Don't adopt a floor, ceiling or a perpendicular forward obstacle as the running wall.
	if (!IsRunnableWall(Hit) || FVector::DotProduct(Hit.ImpactNormal, WallRuntime.CurrentWallHit.ImpactNormal) < 0.5)
	{
		ExitWallRun(false);
		return;
	}
	WallRuntime.CurrentWallHit = Hit;
	const bool bLeft = WallRuntime.CurrentWallRunSide == EWallRunSide::EWRS_Left;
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
		JumpRuntime.bWallJumpAirBoost = true;
		JumpRuntime.JumpBoostWindowRemaining = 0.f;
		StartJumpHold();
		CurrentJumpCount = MaxJumpCount;
		SetMovementState(EMovementState::EMS_Airborne);
		OnWallJumpDelegate.Broadcast();
		return;
	}
	const float RemainingTime = FMath::Max(0.f, WallRunMaxDuration - WallRunElapsedTime);
	const float StepTime = FMath::Min(DeltaTime, RemainingTime);
	WallRuntime.WallRunStepSeconds = StepTime;
	bControllerTilting = true;
	SetWallCameraTarget(Tangent, WallRuntime.CurrentWallRunSide);
	// Gameplay heading assistance (not camera roll/pose); preserve the existing wall steering.
	const double YawDelta = FMath::FindDeltaAngleDegrees(Tangent.Rotation().Yaw, CharacterPlayer->GetControlRotation().Yaw);
	if (bLeft ? YawDelta < 0.0 : YawDelta > 0.0) CharacterPlayer->AddControllerYawInput((bLeft ? 20.f : -20.f) * StepTime);
	if (WallRuntime.bIsDeceleratingZ)
	{
		Velocity.Z = FMath::FInterpConstantTo(static_cast<float>(Velocity.Z), 0.f, StepTime, GravityScale);
		WallRuntime.bIsDeceleratingZ = !FMath::IsNearlyZero(Velocity.Z);
	}
	const float SignedSpeed = static_cast<float>(FVector::DotProduct(Velocity, Tangent));
	const float Axis = FMath::Clamp(static_cast<float>(Input.MovementInput2D.Y), -1.f, 1.f);
	const float Target = (Axis >= 0.f ? Axis * WallRunMaxSpeed : Axis * WallRunBackwardMaxSpeed) * GetVoluntarySpeedMultiplier();
	const bool bReversing = SignedSpeed * Target < 0.f;
	const float Rate = bReversing || FMath::Abs(Target) < FMath::Abs(SignedSpeed) ? WallRunDeceleration : WallRunAcceleration;
	const float NewSpeed = FMath::FInterpConstantTo(SignedSpeed, Target, StepTime, Rate);
	Velocity.X = Tangent.X * NewSpeed;
	Velocity.Y = Tangent.Y * NewSpeed;
	if (!WallRuntime.bIsDeceleratingZ)
		Velocity.Z = FMath::IsNearlyZero(Axis) ? FMath::Max(Velocity.Z - 0.2 * GravityScale * StepTime, -300.0) : 0.0;
	WallRunElapsedTime += StepTime;
	if (FMath::IsNearlyZero(Axis) && FMath::Abs(NewSpeed) <= WallRunExitSpeed) ExitWallRun(true);
	// Timeout is finalized after the actual move (see FinishMovement).
}

void UPlayerMovementComponent::TickMantle(float DeltaTime)
{
	MantleRuntime.MantleElapsedTime += DeltaTime;
	if (DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (MantleRuntime.MantleWaypointIndex == INDEX_NONE || MantleRuntime.MantleElapsedTime >= MantleTimeout || Input.bCrouchHeld ||
		HasPendingLaunch())
	{
		AbortMantle();
	}
}

bool UPlayerMovementComponent::CanWallRun()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_CanWallRun);
	if (Input.bCrouchHeld || bIsCrouching || !ExternalRuntime.GroundImpulseVelocity.IsNearlyZero(1.0) || Velocity.Size2D() < WallRunMinEntrySpeed ||
		GetMovementTime() < WallRuntime.WallRunReentryTime) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerWallRunEntry), false, PawnOwner);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	const FVector Right = PawnOwner->GetActorRightVector().GetSafeNormal2D();
	const float ProbeRadius = 10.f;
	const float Range = FMath::Max(0.f, CharacterPlayer->GetCapsuleComponent()->GetScaledCapsuleRadius() + WallRunContactGap - ProbeRadius);
	FHitResult RightHit, LeftHit;
	GetWorld()->SweepSingleByChannel(RightHit, Start, Start + Right * Range, FQuat::Identity,
		ECC_GameTraceChannel7, FCollisionShape::MakeSphere(ProbeRadius), Params);
	GetWorld()->SweepSingleByChannel(LeftHit, Start, Start - Right * Range, FQuat::Identity,
		ECC_GameTraceChannel7, FCollisionShape::MakeSphere(ProbeRadius), Params);
	const auto CanUse = [&](const FHitResult& Hit, bool bLeft)
		{
			if (!IsRunnableWall(Hit)) return false;
			const FVector Tangent = FVector::CrossProduct(Hit.ImpactNormal, bLeft ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
			// Sideways impact alone is not sufficient to start wall running.
			return FVector::DotProduct(Velocity, Tangent) >= WallRunMinEntrySpeed &&
				FVector::DotProduct(Velocity.GetSafeNormal2D(), Hit.ImpactNormal.GetSafeNormal2D()) <= 0.05 &&
				CheckWallCooldown({ Hit, GetMovementTime() });
		};
	const bool bRight = CanUse(RightHit, false), bLeft = CanUse(LeftHit, true);
	if (!bRight && !bLeft) return false;
	const bool bChooseLeft = bLeft && (!bRight || LeftHit.Distance <= RightHit.Distance);
	WallRuntime.CurrentWallRunSide = bChooseLeft ? EWallRunSide::EWRS_Left : EWallRunSide::EWRS_Right;
	WallRuntime.CurrentWallHit = bChooseLeft ? LeftHit : RightHit;
	const FVector Tangent = FVector::CrossProduct(WallRuntime.CurrentWallHit.ImpactNormal,
		bChooseLeft ? FVector::UpVector : FVector::DownVector).GetSafeNormal2D();
	WallRuntime.WallRunEnterSpeed2D = static_cast<float>(FVector::DotProduct(Velocity, Tangent));
	return true;
}

bool UPlayerMovementComponent::CheckWallCooldown(const FWallInfo& InWallInfo)
{
	const double CurrentTime = GetMovementTime();
	for (const FWallInfo& CooldownWall : WallRuntime.CooldownWalls)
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
	WallRuntime.CooldownWalls.RemoveAllSwap([this](const FWallInfo& CooldownWall)
		{
			return GetMovementTime() - CooldownWall.TimeStamp >= WallCooldown;
		});
}

bool UPlayerMovementComponent::TryStartMantle()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_TryStartMantle);
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld() || Input.MovementInput2D.Y <= 0.f ||
		Input.bCrouchHeld || bIsCrouching || HasPendingLaunch() || !ExternalRuntime.GroundImpulseVelocity.IsNearlyZero(1.0) ||
		MantleMaxHeight <= 0.f || GetMovementTime() < LadderReentryTime) return false;
	const FVector Start = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	const FVector Forward = CharacterPlayer->GetActorForwardVector().GetSafeNormal2D();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const FCollisionShape Shape = Capsule->GetCollisionShape();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerMantleWall), false, PawnOwner);
	FHitResult Wall;
	GetWorld()->SweepSingleByChannel(Wall, Start, Start + Forward * Radius, Rotation,
		ECC_GameTraceChannel7, Shape, Params);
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
	MantleRuntime.MantleWaypointIndex = 0;

	MantleRuntime.MantleWaypoints[0] = Lift;
	MantleRuntime.MantleWaypoints[1] = Across;
	MantleRuntime.MantleWaypoints[2] = Target;
	Velocity = (Lift - Start).GetSafeNormal() * MantleMoveSpeed;
	SetIsDashing(false);
	SetMovementState(EMovementState::EMS_Mantle);
	return true;
}

void UPlayerMovementComponent::MoveMantle(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_MoveMantle);
	if (!IsValid(UpdatedComponent)) return;
	if (MantleRuntime.MantleWaypointIndex < 0 || MantleRuntime.MantleWaypointIndex >= 3)
	{
		AbortMantle();
		return;
	}
	// Airflow is still independent of locomotion. Apply it with collision
	// handling before following the remaining path; changed geometry aborts.
	const uint32 ObservationRevision = ObservationRuntime.MovementObservationRevision;
	if (!GetContinuousExternalVelocity().IsNearlyZero()) MoveWithCollisions(GetContinuousExternalVelocity() * DeltaTime, false);
	if (!IsValid(UpdatedComponent) || CurrentMovementState != EMovementState::EMS_Mantle ||
		ObservationRevision != ObservationRuntime.MovementObservationRevision) return;
	double Budget = MantleMoveSpeed * DeltaTime;
	for (int32 Segment = 0; Segment < 3 && Budget > SMALL_NUMBER; ++Segment)
	{
		const FVector Start = UpdatedComponent->GetComponentLocation();
		const FVector ToTarget = MantleRuntime.MantleWaypoints[MantleRuntime.MantleWaypointIndex] - Start;
		const double Distance = ToTarget.Size();
		if (Distance <= 0.1)
		{
			if (++MantleRuntime.MantleWaypointIndex == 3) { MantleRuntime.bMantleReachedTarget = true; break; }
			continue;
		}
		const double Travel = FMath::Min(Distance, Budget);
		const FVector Direction = ToTarget / Distance;
		Velocity = Direction * MantleMoveSpeed;
		FHitResult Hit;
		// No depenetration/teleport through a newly closed door or obstruction.
		MoveUpdatedComponent(Direction * Travel, UpdatedComponent->GetComponentQuat(), true, &Hit);
		if (!IsValid(UpdatedComponent) || ObservationRevision != ObservationRuntime.MovementObservationRevision) return;
		if (Hit.bBlockingHit)
		{
			if (MantleRuntime.MantleWaypointIndex == 2 && IsWalkableFloorHit(Hit) &&
				UpdatedComponent->GetComponentLocation().Equals(MantleRuntime.MantleWaypoints[2], GroundContactTolerance))
			{
				MantleRuntime.bMantleReachedTarget = true;
				MantleRuntime.MantleWaypointIndex = 3;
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
			if (++MantleRuntime.MantleWaypointIndex == 3) { MantleRuntime.bMantleReachedTarget = true; break; }
		}
	}
	if (MantleRuntime.bMantleReachedTarget) Velocity = FVector::ZeroVector;
	GroundRuntime.bGroundCacheValid = false;
}

void UPlayerMovementComponent::AbortMantle()
{
	// No climb velocity may survive an aborted path.
	Velocity = FVector::ZeroVector;
	SetMovementState(EMovementState::EMS_Airborne);
}

void UPlayerMovementComponent::ResetMantlePath()
{

	for (FVector& Point : MantleRuntime.MantleWaypoints) Point = FVector::ZeroVector;
	MantleRuntime.MantleWaypointIndex = INDEX_NONE;
	MantleRuntime.MantleElapsedTime = 0.f;
	MantleRuntime.bMantleReachedTarget = false;
}

bool UPlayerMovementComponent::IsRunnableWall(const FHitResult& Hit) const
{
	return Hit.IsValidBlockingHit() && IsValid(Hit.GetComponent()) &&
		FMath::Abs(Hit.ImpactNormal.Z) <= WallRunMaxNormalZ && !Hit.ImpactNormal.GetSafeNormal2D().IsNearlyZero();
}

void UPlayerMovementComponent::ExitWallRun(bool bPushAway)
{
	if (CurrentMovementState != EMovementState::EMS_WallRun) return;
	if (bPushAway) Velocity += WallRuntime.CurrentWallHit.ImpactNormal.GetSafeNormal2D() * 100.f;
	JumpRuntime.bCanExtendJump = false;
	JumpRuntime.bWallJumpAirBoost = false;
	bCoyoteTimeActivated = false;
	CurrentJumpCount = MaxJumpCount;
	SetMovementState(EMovementState::EMS_Airborne);
}
