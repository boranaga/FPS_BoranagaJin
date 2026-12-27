#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/ScopedMovementUpdate.h"
#include "EngineGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlayerStepUp, Log, All);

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

bool UPlayerMovementComponent::IsWalkableFloorHit(const FHitResult& Hit) const
{
	return Hit.IsValidBlockingHit() && Hit.ImpactNormal.Z >= MinWalkableFloorZ &&
		Hit.Normal.Z > KINDA_SMALL_NUMBER;
}

FPlayerGroundInfo UPlayerMovementComponent::QueryGround(const FVector& Location, float SearchDistance) const
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_QueryGround);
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
		GroundRuntime.bGroundCacheValid = false;
		GroundInfo = FPlayerGroundInfo();
		GroundHit = FHitResult();
		return;
	}
	const FVector Location = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float Height = Capsule->GetScaledCapsuleHalfHeight();
	if (!bForce && GroundRuntime.bGroundCacheValid && GroundRuntime.GroundCacheFrame == GFrameCounter &&
		GroundRuntime.GroundCacheLocation.Equals(Location, 0.001) && GroundRuntime.GroundCacheRotation.Equals(Rotation, 0.0001) &&
		FMath::IsNearlyEqual(GroundRuntime.GroundCacheRadius, Radius) && FMath::IsNearlyEqual(GroundRuntime.GroundCacheHalfHeight, Height)) return;

	GroundInfo = QueryGround(Location, FMath::Max(GroundSnapDistance, GroundContactTolerance));
	GroundHit = GroundInfo.Hit;
	GroundRuntime.GroundCacheFrame = GFrameCounter;
	GroundRuntime.GroundCacheLocation = Location;
	GroundRuntime.GroundCacheRotation = Rotation;
	GroundRuntime.GroundCacheRadius = Radius;
	GroundRuntime.GroundCacheHalfHeight = Height;
	GroundRuntime.bGroundCacheValid = true;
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
	++ObservationRuntime.MovementObservationRevision;
	ActualVelocity = FVector::ZeroVector;
	ObservationRuntime.LastVelocityBeforeLand = FVector::ZeroVector;
	ObservationRuntime.PenetrationCorrection = FVector::ZeroVector;
	ObservationRuntime.bMeasuringMovement = false;
	GroundRuntime.bGroundCacheValid = false;
	GroundInfo = FPlayerGroundInfo();
	GroundHit = FHitResult();
	// A world-space mantle route cannot survive a direct teleport.
	if (CurrentMovementState == EMovementState::EMS_Mantle)
	{
		// This method may be called during death cleanup or before BeginPlay.
		ResetMantlePath();
		if (!ResetRuntime.bResettingMovement && IsValid(CharacterPlayer) && IsValid(PlayerController) && IsValid(UpdatedComponent) && GetWorld()) AbortMantle();
	}
	// Neither can the hold on a ladder.
	else if (CurrentMovementState == EMovementState::EMS_Ladder && LadderRuntime.Phase != ELadderPhase::None)
	{
		ResetLadder();
		if (!ResetRuntime.bResettingMovement && IsValid(CharacterPlayer) && IsValid(PlayerController) && IsValid(UpdatedComponent) && GetWorld())
			SetMovementState(EMovementState::EMS_Airborne);
	}
	if (IsValid(UpdatedComponent)) UpdatedComponent->ComponentVelocity = FVector::ZeroVector;
}

bool UPlayerMovementComponent::ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit,
	const FQuat& NewRotation)
{
	const FVector Before = IsValid(UpdatedComponent) ? UpdatedComponent->GetComponentLocation() : FVector::ZeroVector;
	const bool bResolved = Super::ResolvePenetrationImpl(Adjustment, Hit, NewRotation);
	if (ObservationRuntime.bMeasuringMovement && IsValid(UpdatedComponent))
	{
		ObservationRuntime.PenetrationCorrection += UpdatedComponent->GetComponentLocation() - Before;
	}
	GroundRuntime.bGroundCacheValid = false;
	return bResolved;
}

bool UPlayerMovementComponent::ResizeCapsuleSafely(float NewUnscaledHalfHeight, float NewUnscaledRadius)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_ResizeCapsuleSafely);
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(UpdatedComponent);
	if (!IsValid(Capsule) || !GetWorld() || !FMath::IsFinite(NewUnscaledHalfHeight) || !FMath::IsFinite(NewUnscaledRadius)) return false;
	const float OldRadius = Capsule->GetUnscaledCapsuleRadius();
	const float Radius = NewUnscaledRadius > KINDA_SMALL_NUMBER ? NewUnscaledRadius : OldRadius;
	const float OldHeight = Capsule->GetUnscaledCapsuleHalfHeight();
	const float NewHeight = FMath::Max(NewUnscaledHalfHeight, Radius);
	if (FMath::IsNearlyEqual(OldHeight, NewHeight) && FMath::IsNearlyEqual(OldRadius, Radius)) return true;
	const float Scale = Capsule->GetShapeScale();
	if (Scale <= SMALL_NUMBER) return false;
	const FVector Start = Capsule->GetComponentLocation();
	const FQuat Rotation = Capsule->GetComponentQuat();
	// The capsule axis is used so the lower pole remains at the same position.
	FVector Delta = Rotation.GetUpVector() * ((NewHeight - OldHeight) * Scale);
	FVector Target = Start + Delta;
	// Growing in either direction can hit something. Shrinking both with a fixed lower pole stays inside the old shape.
	const bool bExpanding = NewHeight > OldHeight || Radius > OldRadius + KINDA_SMALL_NUMBER;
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
		if (!bExpanding) Capsule->SetCapsuleSize(Radius, NewHeight, false);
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
			if (!bExpanding) Capsule->SetCapsuleSize(OldRadius, OldHeight, false);
		}
		else
		{
			if (bExpanding) Capsule->SetCapsuleSize(Radius, NewHeight, false);
			bSuccess = true;
		}
	}
	Capsule->UpdateOverlaps();
	GroundRuntime.bGroundCacheValid = false;
	return bSuccess;
}

void UPlayerMovementComponent::MoveWithCollisions(const FVector& Delta, bool bAllowStep)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_MoveWithCollisions);
	if (!IsValid(UpdatedComponent) || Delta.ContainsNaN() || Delta.IsNearlyZero(0.001)) return;
	FVector Remaining = Delta;
	const uint32 ObservationRevision = ObservationRuntime.MovementObservationRevision;
	TArray<FVector, TInlineAllocator<3>> Planes;
	for (int32 Iteration = 0; Iteration < 3 && !Remaining.IsNearlyZero(0.001); ++Iteration)
	{
		FHitResult Hit;
		SafeMoveUpdatedComponent(Remaining, UpdatedComponent->GetComponentQuat(), true, Hit);
		if (!IsValid(UpdatedComponent) || ObservationRevision != ObservationRuntime.MovementObservationRevision) return;
		if (!Hit.bBlockingHit) break;
		if (Hit.bStartPenetrating)
		{
			// SafeMove attempted recovery but could not establish a valid move.
			Velocity = FVector::ZeroVector;
			DecompressionVelocity = ExternalRuntime.ExternalAccelerationVelocity = FVector::ZeroVector;
			ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
			break;
		}
		Remaining *= FMath::Clamp(1.f - Hit.Time, 0.f, 1.f);
		if (Iteration == 0 && bAllowStep && !IsWalkableFloorHit(Hit))
		{
			const bool bStepped = TryStepUp(Hit, Remaining);
			if (bStepped || !IsValid(UpdatedComponent) || ObservationRevision != ObservationRuntime.MovementObservationRevision) return;
		}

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
		ClipPlayerVelocity(ExternalRuntime.ExternalAccelerationVelocity, Planes);
		ClipPlayerVelocity(ExternalRuntime.GroundImpulseVelocity, Planes);
		ExternalRuntime.GroundImpulseVelocity.Z = 0.0;
		ClipPlayerVelocity(Remaining, Planes);
	}
	GroundRuntime.bGroundCacheValid = false;
}

bool UPlayerMovementComponent::TryStepUp(const FHitResult& BarrierHit, const FVector& RemainingDelta)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_TryStepUp);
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
	// The ground sweep can report the barrier's own edge as the floor when the capsule's lower
	// hemisphere touches it, which makes the measured step height ~0. Measure the step from the
	// floor directly under the capsule axis instead. Only accept that floor when it is within
	// snap range of the capsule bottom, so a genuine perch on a ledge keeps the sweep result.
	FVector BasePoint = GroundInfo.Hit.ImpactPoint;
	FVector BaseNormal = GroundInfo.Hit.ImpactNormal;
	bool bBaseFromTrace = false;
	{
		const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const double BottomZ = Start.Z - HalfHeight;
		FCollisionQueryParams BaseParams(SCENE_QUERY_STAT(PlayerStepBase), false, PawnOwner);
		FCollisionResponseParams BaseResponses;
		InitCollisionParams(BaseParams, BaseResponses);
		BaseParams.AddIgnoredActor(PawnOwner);
		FHitResult BaseHit;
		const FVector TraceEnd = Start - FVector::UpVector * (HalfHeight + GroundSnapDistance + 1.f);
		if (GetWorld()->LineTraceSingleByChannel(BaseHit, Start, TraceEnd, Capsule->GetCollisionObjectType(), BaseParams, BaseResponses) &&
			!BaseHit.bStartPenetrating && IsWalkableFloorHit(BaseHit) && BottomZ - BaseHit.ImpactPoint.Z <= GroundSnapDistance)
		{
			BasePoint = BaseHit.ImpactPoint;
			BaseNormal = BaseHit.ImpactNormal;
			bBaseFromTrace = true;
		}
	}
	const float Lift = MaxStepHeight + GroundContactTolerance + 0.5f;
	FScopedMovementUpdate StepScope(Capsule, EScopedUpdate::DeferredUpdates);
	FHitResult UpHit;
	MoveUpdatedComponent(FVector::UpVector * Lift, Rotation, true, &UpHit);
	if (UpHit.bBlockingHit || !Capsule->GetComponentLocation().Equals(Start + FVector::UpVector * Lift, 0.01))
	{
		//UE_LOG(LogPlayerStepUp, Warning, TEXT("[StepUp] Revert #1 UpMove blocked: Lift=%.2f Reached=%.2f StartPenetrating=%d HitActor=%s HitComp=%s ImpactPoint=%s"),
		//	Lift, Capsule->GetComponentLocation().Z - Start.Z, UpHit.bStartPenetrating ? 1 : 0,
		//	*GetNameSafe(UpHit.GetActor()), *GetNameSafe(UpHit.GetComponent()), *UpHit.ImpactPoint.ToString());
		StepScope.RevertMove();
		return false;
	}
	// A failed step clips velocity to zero, so the next frames' remaining delta is only
	// Acceleration*dt^2 (1~2 cm): too short to carry the capsule axis past the barrier edge.
	// Advance at least a fraction of the radius. The extended part may stop early on a hit,
	// but the original delta must still be fully covered.
	const double MinStepForward = Capsule->GetScaledCapsuleRadius() * 0.1;
	const FVector StepForward = Forward.Size() < MinStepForward ? Forward.GetSafeNormal() * MinStepForward : Forward;
	const FVector Lifted = Start + FVector::UpVector * Lift;
	FHitResult ForwardHit;
	MoveUpdatedComponent(StepForward, Rotation, true, &ForwardHit);
	const double ForwardTravel = FVector::DotProduct(Capsule->GetComponentLocation() - Lifted, StepForward.GetSafeNormal());
	if (ForwardHit.bStartPenetrating || !FMath::IsNearlyEqual(Capsule->GetComponentLocation().Z, Lifted.Z, 0.01) ||
		ForwardTravel < Forward.Size() - 0.01)
	{
		//UE_LOG(LogPlayerStepUp, Warning, TEXT("[StepUp] Revert #2 ForwardMove blocked: Forward=%.2f StepForward=%.2f Travel=%.2f Time=%.3f StartPenetrating=%d HitActor=%s HitComp=%s ImpactNormal=%s"),
		//	Forward.Size(), StepForward.Size(), ForwardTravel, ForwardHit.Time, ForwardHit.bStartPenetrating ? 1 : 0,
		//	*GetNameSafe(ForwardHit.GetActor()), *GetNameSafe(ForwardHit.GetComponent()), *ForwardHit.ImpactNormal.ToString());
		StepScope.RevertMove();
		return false;
	}
	FHitResult DownHit;
	MoveUpdatedComponent(FVector::DownVector * (Lift + GroundSnapDistance), Rotation, true, &DownHit);
	const FVector End = Capsule->GetComponentLocation();
	if (!IsWalkableFloorHit(DownHit) || !IsValid(DownHit.GetComponent()) ||
		!DownHit.GetComponent()->CanCharacterStepUp(PawnOwner) || BaseNormal.Z <= KINDA_SMALL_NUMBER)
	{
		//UE_LOG(LogPlayerStepUp, Warning, TEXT("[StepUp] Revert #3 DownHit not walkable: BlockingHit=%d Walkable=%d CanStepUp=%d Normal.Z=%.3f ImpactNormal.Z=%.3f MinWalkableZ=%.3f BaseNormal.Z=%.3f HitActor=%s HitComp=%s"),
		//	DownHit.bBlockingHit ? 1 : 0, IsWalkableFloorHit(DownHit) ? 1 : 0,
		//	(IsValid(DownHit.GetComponent()) && DownHit.GetComponent()->CanCharacterStepUp(PawnOwner)) ? 1 : 0,
		//	DownHit.Normal.Z, DownHit.ImpactNormal.Z, MinWalkableFloorZ, BaseNormal.Z,
		//	*GetNameSafe(DownHit.GetActor()), *GetNameSafe(DownHit.GetComponent()));
		StepScope.RevertMove();
		return false;
	}
	// Relative to the original floor plane, not the world's Z origin.
	const FVector Offset = DownHit.ImpactPoint - BasePoint;
	const double Height = FVector::DotProduct(Offset, BaseNormal) / BaseNormal.Z;
	// The base floor may already be the barrier's edge (the ground sweep can touch it first),
	// so a near-zero Height alone is not a rejection when the capsule actually rose.
	if ((Height <= 0.1 && End.Z - Start.Z <= 0.1) || Height > MaxStepHeight + 0.1 || End.Z - Start.Z > MaxStepHeight + GroundContactTolerance)
	{
		//UE_LOG(LogPlayerStepUp, Warning, TEXT("[StepUp] Revert #4 Height out of range: StepHeight=%.2f CapsuleRise=%.2f MaxStepHeight=%.2f GroundContactTolerance=%.2f BaseFromTrace=%d HitActor=%s"),
		//	Height, End.Z - Start.Z, MaxStepHeight, GroundContactTolerance, bBaseFromTrace ? 1 : 0, *GetNameSafe(DownHit.GetActor()));
		StepScope.RevertMove();
		return false;
	}
	const FPlayerGroundInfo NewGround = QueryGround(End, GroundContactTolerance);
	if (!NewGround.bWalkableFloor || NewGround.FloorDistance > GroundContactTolerance)
	{
		//UE_LOG(LogPlayerStepUp, Warning, TEXT("[StepUp] Revert #5 New ground invalid: Walkable=%d FloorDistance=%.2f GroundContactTolerance=%.2f Normal.Z=%.3f ImpactNormal.Z=%.3f HitActor=%s"),
		//	NewGround.bWalkableFloor ? 1 : 0, NewGround.FloorDistance, GroundContactTolerance,
		//	NewGround.Hit.Normal.Z, NewGround.Hit.ImpactNormal.Z, *GetNameSafe(NewGround.Hit.GetActor()));
		StepScope.RevertMove();
		return false;
	}
	//UE_LOG(LogPlayerStepUp, Log, TEXT("[StepUp] Committed: StepHeight=%.2f CapsuleRise=%.2f Forward=%.2f StepForward=%.2f BaseFromTrace=%d HitActor=%s"),
	//	Height, End.Z - Start.Z, Forward.Size(), StepForward.Size(), bBaseFromTrace ? 1 : 0, *GetNameSafe(DownHit.GetActor()));
	bIsStepping = true; // diagnostic: step committed this tick, never a persistent mode

	GroundRuntime.bGroundCacheValid = false;
	return true;
}

void UPlayerMovementComponent::FinishLanding(const FVector& PreMoveVelocity, const FVector& PreMoveTotalVelocity)
{
	if (!IsGrounded()) return;
	// Capture impact BEFORE floor collision removes downward velocity.
	ObservationRuntime.LastVelocityBeforeLand = PreMoveTotalVelocity;
	ObservationRuntime.LastVelocityBeforeLand.Z = FMath::Min(0.0, ObservationRuntime.LastVelocityBeforeLand.Z);
	// Falling speed must not turn into extra horizontal slide/ground speed.
	FVector Horizontal(Velocity.X, Velocity.Y, 0.0);
	Horizontal = Horizontal.GetClampedToMaxSize(PreMoveVelocity.Size2D());
	const FVector FloorDirection = FVector::VectorPlaneProject(Horizontal, GroundHit.ImpactNormal).GetSafeNormal();
	const double Speed = Horizontal.Size();
	if (Input.bCrouchHeld && Speed >= RunSpeed && Speed > CrouchSpeed && !HasBufferedJump())
	{
		SlideRuntime.SlideStartDirection = FloorDirection;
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
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_FinishMovement);
	const EMovementState State = CurrentMovementState;
	if (State == EMovementState::EMS_Mantle)
	{
		if (!MantleRuntime.bMantleReachedTarget) return;
		SnapToGround();
		if (IsGrounded())
		{
			Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal);
			SetMovementState(EMovementState::EMS_Move);
		}
		else AbortMantle();
		return;
	}
	// The rungs carry the climber, not a floor below.
	if (State == EMovementState::EMS_Ladder) return;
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
