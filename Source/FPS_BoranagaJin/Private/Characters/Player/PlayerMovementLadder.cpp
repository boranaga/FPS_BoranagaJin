#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/StaminaComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Item.h"
#include "Objects/DestructibleLadder.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

// Ladder climbing (Docs/Ladder_Design.md). The runtime holds the only progress of the climb. The body follows it exactly, the
// hands, the camera and the breath read it through GetLadderPose().

namespace
{
	constexpr float LadderInputThreshold = 0.3f;
	/** The feet stay this far above a floor they slide over. */
	constexpr double FloorClearance = 2.0;
	/** Ticks to wait for the ladder of a save to appear. */
	constexpr int32 RestoreAttempts = 30;

	float Ease01(float Alpha)
	{
		return FMath::Lerp(Alpha, FMath::SmoothStep(0.f, 1.f, Alpha), 0.75f);
	}

	/** Along the path in proportion to its length, slower at every corner. */
	FVector FollowPath(TConstArrayView<FVector> Path, float Alpha)
	{
		double Total = 0.0;
		for (int32 Index = 1; Index < Path.Num(); ++Index) Total += FVector::Dist(Path[Index - 1], Path[Index]);
		if (Total < 0.01) return Path.Last();
		double Distance = Total * FMath::Clamp(Alpha, 0.f, 1.f);
		for (int32 Index = 1; Index < Path.Num(); ++Index)
		{
			const double Length = FVector::Dist(Path[Index - 1], Path[Index]);
			if (Distance <= Length && Length > 0.01) return FMath::Lerp(Path[Index - 1], Path[Index], Ease01(Distance / Length));
			Distance -= Length;
		}
		return Path.Last();
	}
}

ADestructibleLadder* UPlayerMovementComponent::GetLadder() const
{
	return LadderRuntime.Ladder.Get();
}

FVector UPlayerMovementComponent::GetFeetLocation() const
{
	const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	return Capsule->GetComponentLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
}

FVector UPlayerMovementComponent::GetLadderFeet(const FPlayerLadderRuntime& Runtime, const FLadderGeometry& Geometry) const
{
	if (Runtime.Phase != ELadderPhase::Climb && Runtime.Path.Num() > 0)
	{
		return FollowPath(Runtime.Path, Runtime.PhaseDuration > 0.f ? Runtime.PhaseTime / Runtime.PhaseDuration : 1.f);
	}
	return FVector(-LadderSettings.StandOffDistance, 0.0,
		Geometry.FirstRungHeight + Runtime.Climb.GetBodyRung(LadderSettings) * Geometry.RungSpacing);
}

bool UPlayerMovementComponent::IsLadderPathClear(const ADestructibleLadder& Ladder, TConstArrayView<FVector> Feet) const
{
	const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Scale = Capsule->GetShapeScale();
	// Slightly smaller, so touching a wall beside the way is not a block.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(DefaultCapsuleRadius * Scale - 1.f, DefaultCapsuleHalfHeight * Scale - 1.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLadderPath), false, PawnOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	Params.AddIgnoredActor(PawnOwner);
	Params.AddIgnoredActor(&Ladder);
	const FTransform Transform = Ladder.GetLadderTransform();
	const auto GetCenter = [&](const FVector& Point) { return Transform.TransformPosition(Point) + FVector::UpVector * (DefaultCapsuleHalfHeight * Scale); };
	for (int32 Index = 1; Index < Feet.Num(); ++Index)
	{
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, GetCenter(Feet[Index - 1]), GetCenter(Feet[Index]), FQuat::Identity,
			Capsule->GetCollisionObjectType(), Shape, Params, Responses)) return false;
	}
	return true;
}

bool UPlayerMovementComponent::MakeLadderEntry(const ADestructibleLadder& Ladder, FPlayerLadderRuntime& OutRuntime) const
{
	const FVector FeetWorld = GetFeetLocation();
	const FRotator View = CharacterPlayer->GetControlRotation();
	FLadderGrabSpot Spot;
	if (!Ladder.FindGrabSpot(FeetWorld, FRotator(0.0, View.Yaw, 0.0).Vector(), LadderSettings, Spot)) return false;

	const FVector Start = Ladder.GetLadderTransform().InverseTransformPosition(FeetWorld);
	const FVector End(-LadderSettings.StandOffDistance, 0.0, Ladder.GetGeometry().GetRungHeight(Spot.Rung));
	OutRuntime = FPlayerLadderRuntime();
	OutRuntime.Climb.Rung = Spot.Rung;
	OutRuntime.Path.Add(Start);
	if (Spot.bFromTop)
	{
		// Over the edge first, then down.
		OutRuntime.Phase = ELadderPhase::TopEntry;
		OutRuntime.PhaseDuration = LadderSettings.TopEntryTime;
		OutRuntime.Path.Add(FVector(End.X, End.Y, FMath::Max(Start.Z, End.Z) + FloorClearance));
	}
	else
	{
		OutRuntime.Phase = ELadderPhase::Mount;
		OutRuntime.PhaseDuration = LadderSettings.MountTime;
	}
	OutRuntime.Path.Add(End);
	OutRuntime.LadderYaw = Ladder.GetActorRotation().Yaw;
	OutRuntime.StartYaw = FRotator::NormalizeAxis(View.Yaw - OutRuntime.LadderYaw);

	TArray<FVector, TInlineAllocator<4>> Swept = OutRuntime.Path;
	Swept[0].Z += FloorClearance;
	return IsLadderPathClear(Ladder, Swept);
}

bool UPlayerMovementComponent::CanGrabLadder(const ADestructibleLadder* Ladder) const
{
	if (!IsValid(Ladder) || !IsValid(CharacterPlayer) || !IsValid(UpdatedComponent) || !GetWorld() ||
		CurrentMovementState != EMovementState::EMS_Move || ActionState != EPlayerActionState::Normal || IsGameplayActionBlocked() ||
		bIsDashing || ResetRuntime.bRuntimeResetRequested || GetMovementTime() < LadderReentryTime) return false;
	const UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent();
	const AItem* HeldItem = IsValid(Inventory) ? Inventory->GetCurrentItem() : nullptr;
	// Both hands are needed: a shot, reload, throw or item switch has to end first.
	if (IsValid(HeldItem) && HeldItem->IsBusy()) return false;
	FPlayerLadderRuntime Runtime;
	return MakeLadderEntry(*Ladder, Runtime);
}

bool UPlayerMovementComponent::TryGrabLadder(ADestructibleLadder* Ladder)
{
	FPlayerLadderRuntime Runtime;
	if (bInsideSimulation || !CanGrabLadder(Ladder) || !MakeLadderEntry(*Ladder, Runtime)) return false;
	StartLadder(Ladder, Runtime);
	return true;
}

void UPlayerMovementComponent::StartLadder(ADestructibleLadder* Ladder, const FPlayerLadderRuntime& Runtime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	// Another ladder may still be let through from the last climb.
	if (ADestructibleLadder* Previous = IgnoredLadder.Get(); Previous && Previous != Ladder) Capsule->IgnoreActorWhenMoving(Previous, false);
	IgnoredLadder = Ladder;
	Capsule->IgnoreActorWhenMoving(Ladder, true);

	SetIsDashing(false);
	SetCrouchPressed(false);
	ResetLeanInput();
	ClearJumpBuffer();
	Velocity = FVector::ZeroVector;
	ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
	LadderRuntime = Runtime;
	LadderRuntime.Ladder = Ladder;
	LadderRuntime.bNeedNewBackPress = true;
	SetMovementState(EMovementState::EMS_Ladder);
}

UPlayerMovementComponent::ELadderRequest UPlayerMovementComponent::AdvanceLadder(FPlayerLadderRuntime& Runtime, const FLadderGeometry& Geometry,
	float DeltaTime, TFunctionRef<bool(int32)> CanStep, TArray<ELadderEvent, TInlineAllocator<4>>* OutEvents) const
{
	const auto Passed = [OutEvents](float Before, float After, float Moment, ELadderEvent Event)
	{
		if (OutEvents && Before < Moment && After >= Moment) OutEvents->Add(Event);
	};

	float Left = DeltaTime;
	Runtime.bSprinting = false;
	if (Runtime.Phase != ELadderPhase::Climb)
	{
		const float Duration = FMath::Max(Runtime.PhaseDuration, 0.01f);
		const float Before = Runtime.PhaseTime / Duration;
		Runtime.PhaseTime += DeltaTime;
		const float After = Runtime.PhaseTime / Duration;
		switch (Runtime.Phase)
		{
		case ELadderPhase::Mount: Passed(Before, After, 0.45f, ELadderEvent::Grab); break;
		case ELadderPhase::TopEntry: Passed(Before, After, 0.65f, ELadderEvent::Grab); break;
		case ELadderPhase::TopExit: Passed(Before, After, 0.2f, ELadderEvent::HandPlant); break;
		default: break;
		}
		if (After < 1.f) return ELadderRequest::None;
		// The end of the exit is up to MoveLadder: it needs the floor.
		if (Runtime.Phase == ELadderPhase::TopExit)
		{
			Runtime.PhaseTime = Duration;
			return ELadderRequest::None;
		}
		Left = Runtime.PhaseTime - Duration;
		Runtime.Phase = ELadderPhase::Climb;
		Runtime.PhaseTime = 0.f;
		Runtime.Path.Reset();
		if (OutEvents) OutEvents->Add(ELadderEvent::FootStep);
	}

	// Only the forward / back part of the key counts, not where the player looks.
	const float Forward = Input.MovementInput2D.Y;
	const int32 Wanted = Forward > LadderInputThreshold ? 1 : (Forward < -LadderInputThreshold ? -1 : 0);
	if (Wanted >= 0) Runtime.bNeedNewBackPress = false;
	const int32 Highest = Geometry.GetHighestBodyRung(LadderSettings);

	// Sprint: the same steps, only faster. No dash, and the same stamina limit as running on the ground.
	const bool bSprint = Input.bShiftHeld && (Wanted != 0 || Runtime.Climb.Direction != 0) && LadderSettings.SprintRate > 1.f &&
		IsValid(StaminaComponent) && StaminaComponent->CanRun();
	const float TargetRate = bSprint ? LadderSettings.SprintRate : 1.f;
	Runtime.StepRate = LadderSettings.SprintBlendTime > 0.f
		? FMath::FInterpConstantTo(Runtime.StepRate, TargetRate, Left, (LadderSettings.SprintRate - 1.f) / LadderSettings.SprintBlendTime) : TargetRate;
	Left *= Runtime.StepRate;
	for (int32 Guard = 0; Guard < 8 && Left > 0.f; ++Guard)
	{
		FLadderClimbState& Climb = Runtime.Climb;
		if (Climb.Direction == 0)
		{
			if (Wanted == 0) break;
			if (Wanted > 0 && Climb.Rung >= Highest) return ELadderRequest::TopExit;
			if (Wanted < 0 && Climb.Rung <= 0) return Runtime.bNeedNewBackPress ? ELadderRequest::None : ELadderRequest::LetGo;
			if (!CanStep(Wanted) || !Climb.Start(Wanted, Highest)) break;
		}
		// A started step always runs to its end, whatever the keys do.
		const int32 Direction = Climb.Direction;
		const float Before = Climb.Progress;
		Left = Climb.Advance(Left, LadderSettings);
		const float After = Climb.Direction != 0 ? Climb.Progress : 1.f;
		Passed(Before, After, FLadderClimbState::GetHandPlantProgress(Direction, LadderSettings), ELadderEvent::HandPlant);
		Passed(Before, After, FLadderClimbState::GetFootStepProgress(Direction, LadderSettings), ELadderEvent::FootStep);
		// A back key that has moved the climber also takes them off the ladder at the bottom, without a new press.
		Runtime.bNeedNewBackPress = false;
	}
	Runtime.bSprinting = bSprint && Runtime.Climb.Direction != 0;
	return ELadderRequest::None;
}

void UPlayerMovementComponent::TickLadder(float DeltaTime)
{
	// The capsule stands up on the ladder. It grows from the feet, which MoveLadder keeps on the path.
	Input.bCrouchHeld = false;
	bIsRunning = false;
	if (bProneTransition) TickProneCapsule(DeltaTime);
	else UnCrouchCapsule(DeltaTime);

	const bool bJump = Input.bJumpJustPressed;
	ClearJumpBuffer();
	if (!bJump || LadderRuntime.Phase != ELadderPhase::Climb) return;
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	if (!Ladder) return;
	// Away from the ladder, to the side the player looks to. The view never leaves the front half of the ladder.
	const double Yaw = FMath::DegreesToRadians(FRotator::NormalizeAxis(CharacterPlayer->GetControlRotation().Yaw - Ladder->GetActorRotation().Yaw));
	const FVector Away = Ladder->GetLadderTransform().TransformVectorNoScale(FVector(-FMath::Abs(FMath::Cos(Yaw)), FMath::Sin(Yaw), 0.0));
	LeaveLadder(Away * LadderSettings.JumpSpeed + FVector::UpVector * LadderSettings.JumpUpSpeed);
}

void UPlayerMovementComponent::MoveLadder(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_MoveLadder);
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	if (!IsValid(Ladder) || !Ladder->IsClimbable() || LadderRuntime.Phase == ELadderPhase::None)
	{
		LeaveLadder(FVector::ZeroVector);
		return;
	}
	const FLadderGeometry Geometry = Ladder->GetGeometry();
	const FTransform Transform = Ladder->GetLadderTransform();
	const float YawNow = Ladder->GetActorRotation().Yaw;
	const float YawTurn = FRotator::NormalizeAxis(YawNow - LadderRuntime.LadderYaw);
	LadderRuntime.LadderYaw = YawNow;

	const FPlayerLadderRuntime Before = LadderRuntime;
	TArray<ELadderEvent, TInlineAllocator<4>> Events;
	const auto CanStep = [&](int32 Direction)
	{
		// Look one rung ahead, so the climber does not start into an obstacle.
		const FVector From = GetLadderFeet(LadderRuntime, Geometry);
		return IsLadderPathClear(*Ladder, { From, From + FVector::UpVector * (Direction * Geometry.RungSpacing) });
	};
	switch (AdvanceLadder(LadderRuntime, Geometry, DeltaTime, CanStep, &Events))
	{
	case ELadderRequest::LetGo:
		LeaveLadder(FVector::ZeroVector);
		return;
	case ELadderRequest::TopExit:
		TryStartLadderExit();
		break;
	default:
		break;
	}

	// The view turns to the ladder while getting on.
	if (Before.Phase == ELadderPhase::Mount || Before.Phase == ELadderPhase::TopEntry)
	{
		const float Alpha = LadderRuntime.Phase == ELadderPhase::Climb ? 1.f : LadderRuntime.PhaseTime / LadderRuntime.PhaseDuration;
		// From the upper floor the turn is over when the feet go down.
		const float TurnEnd = Before.Phase == ELadderPhase::Mount ? 0.7f : 0.8f;
		SetLadderView(LadderRuntime.StartYaw * (1.f - FMath::SmoothStep(0.f, 1.f, Alpha / TurnEnd)));
	}
	else if (!FMath::IsNearlyZero(YawTurn))
	{
		SetLadderView(FRotator::NormalizeAxis(CharacterPlayer->GetControlRotation().Yaw - YawNow + YawTurn));
	}

	const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const FVector Start = Capsule->GetComponentLocation();
	const FVector Target = Transform.TransformPosition(GetLadderFeet(LadderRuntime, Geometry)) + FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight();
	const uint32 ObservationRevision = ObservationRuntime.MovementObservationRevision;
	FHitResult Hit;
	MoveUpdatedComponent(Target - Start, UpdatedComponent->GetComponentQuat(), true, &Hit);
	if (!IsValid(UpdatedComponent) || ObservationRevision != ObservationRuntime.MovementObservationRevision ||
		CurrentMovementState != EMovementState::EMS_Ladder) return;
	GroundRuntime.bGroundCacheValid = false;
	Velocity = (UpdatedComponent->GetComponentLocation() - Start) / DeltaTime;

	const bool bReached = UpdatedComponent->GetComponentLocation().Equals(Target, 0.5);
	const bool bExitEnd = LadderRuntime.Phase == ELadderPhase::TopExit && LadderRuntime.PhaseTime >= LadderRuntime.PhaseDuration - KINDA_SMALL_NUMBER;
	if (!bReached && !bExitEnd)
	{
		// Something came into the way. A climber waits in place, a path cannot be followed any more.
		if (LadderRuntime.Phase != ELadderPhase::Climb || Before.Phase != ELadderPhase::Climb) LeaveLadder(FVector::ZeroVector);
		else
		{
			LadderRuntime.Climb = Before.Climb;
			LadderRuntime.bSprinting = false;
		}
		return;
	}
	for (const ELadderEvent Event : Events)
	{
		BroadcastLadderEvent(Event);
		if (CurrentMovementState != EMovementState::EMS_Ladder || !IsValid(UpdatedComponent)) return;
	}
	if (bExitEnd)
	{
		Velocity = FVector::ZeroVector;
		BroadcastLadderEvent(ELadderEvent::TopReached);
		RefreshGroundInfo(true);
		SetMovementState(GroundInfo.bWalkableFloor ? EMovementState::EMS_Move : EMovementState::EMS_Airborne);
	}
}

bool UPlayerMovementComponent::TryStartLadderExit()
{
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	if (!Ladder || !Ladder->HasTopExit()) return false;
	const FLadderGeometry Geometry = Ladder->GetGeometry();
	const FTransform Transform = Ladder->GetLadderTransform();
	const FVector Start = GetLadderFeet(LadderRuntime, Geometry);

	// The real floor behind the ladder, which may be a little higher or lower than the last rung.
	const UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLadderExit), false, PawnOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	Params.AddIgnoredActor(PawnOwner);
	Params.AddIgnoredActor(Ladder);
	const FVector Floor = Transform.TransformPosition(FVector(Ladder->GetTopExitDistance(), 0.0, Geometry.GetTopHeight()));
	const float Radius = Capsule->GetScaledCapsuleRadius() - 1.f;
	const FVector Up = FVector::UpVector;
	FHitResult Hit;
	if (!GetWorld()->SweepSingleByChannel(Hit, Floor + Up * (Radius + 45.0), Floor + Up * (Radius - 45.0), FQuat::Identity,
		Capsule->GetCollisionObjectType(), FCollisionShape::MakeSphere(Radius), Params, Responses) || !IsWalkableFloorHit(Hit)) return false;

	const FVector End = Transform.InverseTransformPosition(Hit.Location - Up * (Radius - 0.5));
	const double Over = End.Z + FloorClearance;
	FPlayerLadderRuntime Exit = LadderRuntime;
	Exit.Phase = ELadderPhase::TopExit;
	Exit.PhaseTime = 0.f;
	Exit.PhaseDuration = LadderSettings.TopExitTime;
	Exit.Path = { Start, FVector(Start.X, Start.Y, FMath::Max(Over, Start.Z)), FVector(End.X, End.Y, Over) };
	if (!IsLadderPathClear(*Ladder, Exit.Path)) return false;
	LadderRuntime = Exit;
	return true;
}

bool UPlayerMovementComponent::LetGoOfLadder()
{
	if (!IsOnLadder() || LadderRuntime.Phase != ELadderPhase::Climb || bInsideSimulation) return false;
	LeaveLadder(FVector::ZeroVector);
	return true;
}

void UPlayerMovementComponent::LeaveLadder(const FVector& NewVelocity)
{
	if (CurrentMovementState != EMovementState::EMS_Ladder) return;
	BroadcastLadderEvent(ELadderEvent::Release);
	if (CurrentMovementState != EMovementState::EMS_Ladder) return;
	Velocity = NewVelocity;
	bCoyoteTimeActivated = false;
	JumpRuntime.bCanExtendJump = false;
	ClearJumpBuffer();
	SetMovementState(EMovementState::EMS_Airborne);
}

void UPlayerMovementComponent::ResetLadder()
{
	if (LadderRuntime.Phase == ELadderPhase::None) return;
	LadderRuntime = {};
	// No new grab, wall run or mantle right after letting go.
	LadderReentryTime = GetMovementTime() + LadderSettings.RegrabDelay;
	WallRuntime.WallRunReentryTime = FMath::Max(WallRuntime.WallRunReentryTime, LadderReentryTime);
}

void UPlayerMovementComponent::UpdateIgnoredLadder()
{
	if (IsOnLadder() || IgnoredLadder.IsExplicitlyNull()) return;
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	ADestructibleLadder* Ladder = IgnoredLadder.Get();
	if (Ladder && Ladder->IsClimbable())
	{
		// Solid again once the capsule is clear of the plane of the rungs.
		const FLadderGeometry Geometry = Ladder->GetGeometry();
		const FVector Feet = Ladder->GetLadderTransform().InverseTransformPosition(GetFeetLocation());
		const double Reach = Capsule->GetScaledCapsuleRadius() + 4.0;
		if (FMath::Abs(Feet.X) < Reach && FMath::Abs(Feet.Y) < Geometry.Width * 0.5 + Reach && Feet.Z < Geometry.GetRailTop()) return;
	}
	if (Ladder) Capsule->IgnoreActorWhenMoving(Ladder, false);
	IgnoredLadder.Reset();
}

void UPlayerMovementComponent::SetLadderView(float YawFromFront)
{
	if (!IsValid(PlayerController)) return;
	FRotator View = PlayerController->GetControlRotation();
	View.Yaw = LadderRuntime.LadderYaw + YawFromFront;
	PlayerController->SetControlRotation(View);
}

float UPlayerMovementComponent::LimitLadderYawInput(float YawDegrees) const
{
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	if (!IsOnLadder() || !Ladder || !IsValid(CharacterPlayer)) return YawDegrees;
	// The way onto the ladder turns the view by itself.
	if (LadderRuntime.Phase == ELadderPhase::Mount || LadderRuntime.Phase == ELadderPhase::TopEntry) return 0.f;
	const float Limit = LadderSettings.LookYawLimit;
	const float Now = FRotator::NormalizeAxis(CharacterPlayer->GetControlRotation().Yaw - Ladder->GetActorRotation().Yaw);
	if (Now * YawDegrees > 0.f && LadderSettings.LookYawSoftZone > 0.f)
	{
		YawDegrees *= FMath::Clamp((Limit - FMath::Abs(Now)) / LadderSettings.LookYawSoftZone, 0.f, 1.f);
	}
	return FMath::Clamp(Now + YawDegrees, FMath::Min(-Limit, Now), FMath::Max(Limit, Now)) - Now;
}

FPlayerLadderPose UPlayerMovementComponent::GetLadderPose(float DeltaTime) const
{
	FPlayerLadderPose Pose;
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	if (!IsOnLadder() || !IsValid(Ladder) || LadderRuntime.Phase == ELadderPhase::None) return Pose;
	Pose.Geometry = Ladder->GetGeometry();
	Pose.Ladder = Ladder->GetLadderTransform();
	FPlayerLadderRuntime Runtime = LadderRuntime;
	if (DeltaTime > 0.f)
	{
		const FVector Now = GetLadderFeet(Runtime, Pose.Geometry);
		AdvanceLadder(Runtime, Pose.Geometry, DeltaTime, [](int32) { return true; }, nullptr);
		Pose.BodyShift = Pose.Ladder.TransformVectorNoScale(GetLadderFeet(Runtime, Pose.Geometry) - Now);
	}
	Pose.Phase = Runtime.Phase;
	Pose.PhaseAlpha = Runtime.PhaseDuration > 0.f && Runtime.Phase != ELadderPhase::Climb ? FMath::Clamp(Runtime.PhaseTime / Runtime.PhaseDuration, 0.f, 1.f) : 0.f;
	Pose.Climb = Runtime.Climb;
	Pose.StepRate = Runtime.StepRate;
	return Pose;
}

void UPlayerMovementComponent::BroadcastLadderEvent(ELadderEvent Event)
{
	const ADestructibleLadder* Ladder = LadderRuntime.Ladder.Get();
	FVector Location = GetFeetLocation();
	if (Ladder && (Event == ELadderEvent::Grab || Event == ELadderEvent::HandPlant))
	{
		const FTransform Transform = Ladder->GetLadderTransform();
		const double Height = Transform.InverseTransformPosition(Location).Z + LadderSettings.UpperHandHeight;
		Location = Transform.TransformPosition(FVector(0.0, 0.0, Height));
	}
	OnLadderEvent.Broadcast(Event, Location);
}

void UPlayerMovementComponent::RequestLadderRestore(const FGuid& LadderID, int32 Rung)
{
	PendingLadderID = LadderID;
	PendingLadderRung = Rung;
	LadderRestoreAttempts = RestoreAttempts;
}

void UPlayerMovementComponent::ConsumeLadderRestore()
{
	if (!PendingLadderID.IsValid() || ResetRuntime.bRuntimeResetRequested) return;
	ADestructibleLadder* Ladder = nullptr;
	for (TActorIterator<ADestructibleLadder> It(GetWorld()); It && !Ladder; ++It)
	{
		if (It->GetInstanceID() == PendingLadderID) Ladder = *It;
	}
	// The ladder may be spawned a little later than the player is loaded.
	if (!Ladder && --LadderRestoreAttempts > 0) return;
	PendingLadderID.Invalidate();
	if (!Ladder || !Ladder->IsClimbable() || ActionState != EPlayerActionState::Normal || IsScriptedMovementActive()) return;

	const FLadderGeometry Geometry = Ladder->GetGeometry();
	FPlayerLadderRuntime Runtime;
	Runtime.Phase = ELadderPhase::Climb;
	Runtime.Climb.Rung = FMath::Clamp(PendingLadderRung, 0, Geometry.GetHighestBodyRung(LadderSettings));
	Runtime.LadderYaw = Ladder->GetActorRotation().Yaw;
	const FVector Feet = Ladder->GetLadderTransform().TransformPosition(GetLadderFeet(Runtime, Geometry));
	const FVector Center = Feet + FVector::UpVector * CharacterPlayer->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	UpdatedComponent->SetWorldLocation(Center, false, nullptr, ETeleportType::TeleportPhysics);
	GroundRuntime.bGroundCacheValid = false;
	StartLadder(Ladder, Runtime);
	const float View = FRotator::NormalizeAxis(CharacterPlayer->GetControlRotation().Yaw - Runtime.LadderYaw);
	SetLadderView(FMath::Clamp(View, -LadderSettings.LookYawLimit, LadderSettings.LookYawLimit));
}
