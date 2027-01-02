// Opening a door that is in the way with its control panel (EnemyAI_Design.md 12.14).
// This is not a state of its own: the current state, its goal and its plan stay as they are and are only paused, so
// the Enemy goes on with exactly what it was doing. BreachDoor remains for doors whose panel cannot be used.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Components/CapsuleComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Engine/World.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DoorControlPanel.h"

bool UEnemyStateMachineComponent::CanOpenDoorsInState(EEnemyStateType State)
{
	switch (State)
	{
	case EEnemyStateType::Patrol:
	case EEnemyStateType::Chase:
	case EEnemyStateType::Attack:
	case EEnemyStateType::Investigate:
	case EEnemyStateType::TrackBlood:
	case EEnemyStateType::Search:
	case EEnemyStateType::Observe:
	case EEnemyStateType::Stalk:
	case EEnemyStateType::Relocate:
	case EEnemyStateType::Deceive:
	case EEnemyStateType::InteractEnvironment:
	case EEnemyStateType::CabinetSearch:
	case EEnemyStateType::Flee: // Only when no cover has a free way, see FindHideRoute.
		return true;
	default:
		// Hide and Recover stay where they are, EvadeImpact must not stop at a panel.
		return false;
	}
}

bool UEnemyStateMachineComponent::MayUseDoorPanel(const ADestructibleDoor* Door) const
{
	if (!bEnableDoorOpen || !Enemy || !GetWorld() || !IsValid(Door) || Door->IsDead() ||
		EnemyEnvironment::IsBlocked(Door)) { return false; }
	const float* BlockedUntil = DoorOpenBlockedUntil.Find(Door);
	return !BlockedUntil || GetWorld()->GetTimeSeconds() >= *BlockedUntil;
}

bool UEnemyStateMachineComponent::CanPlanPathThroughDoor(const ADestructibleDoor* Door) const
{
	return CanOpenDoorsInState(CurrentState) && MayUseDoorPanel(Door) && Door->CanUseControlPanel(true);
}

bool UEnemyStateMachineComponent::CanOpenDoorFrom(const ADestructibleDoor* Door, const FVector& From) const
{
	return CanOpenDoorsInState(CurrentState) && MayUseDoorPanel(Door) && Door->FindOpenPanel(From, Enemy) != nullptr;
}

ADestructibleDoor* UEnemyStateMachineComponent::FindClosedDoorOnSegment(const FVector& Start, const FVector& End, FVector* OutHit) const
{
	// The NavMesh can lead through a closed door (its mesh does not always cut it).
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyPathDoorTrace), false, Enemy);
	const FVector TraceHeight(0.f, 0.f, 80.f);
	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, Start + TraceHeight, End + TraceHeight,
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects), Params);
	for (const FHitResult& Hit : Hits)
	{
		// Only parts that stop a pawn: not the interaction box or the button panels. An automatic door is no obstacle.
		ADestructibleDoor* Door = Cast<ADestructibleDoor>(Hit.GetActor());
		if (Door && !Door->IsDoorOpen() && !Door->IsDead() && !Door->OpensByItselfFor(Enemy) && Hit.GetComponent() &&
			Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
		{
			if (OutHit) { *OutHit = Hit.ImpactPoint; }
			return Door;
		}
	}
	return nullptr;
}

bool UEnemyStateMachineComponent::IsClosedDoorOnPath(const FNavigationPath& Path, bool bMayOpenDoors) const
{
	const TArray<FNavPathPoint>& Points = Path.GetPathPoints();
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		const ADestructibleDoor* Door = FindClosedDoorOnSegment(Points[Index - 1].Location, Points[Index].Location);
		if (Door && !(bMayOpenDoors && CanOpenDoorFrom(Door, Points[Index - 1].Location))) { return true; }
	}
	return false;
}

UEnemyStateMachineComponent::EEnemyHideRoute UEnemyStateMachineComponent::FindHideRoute(
	const FVector& Location, const FVector& ThreatLocation) const
{
	const FNavPathSharedPtr Path = FindCompletePath(Location);
	if (!Path.IsValid() || IsFireOnPath(*Path) || IsLightAvoidedAt(Location) || IsLightOnPath(*Path)) { return EEnemyHideRoute::None; }

	EEnemyHideRoute Route = EEnemyHideRoute::Free;
	const FVector Feet = Enemy->GetNavAgentLocation();
	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	for (int32 Index = 1; Index < Points.Num(); ++Index)
	{
		FVector Hit;
		const ADestructibleDoor* Door = FindClosedDoorOnSegment(Points[Index - 1].Location, Points[Index].Location, &Hit);
		if (!Door) { continue; }
		// Never wait for a door that the threat is closer to.
		if (!CanOpenDoorFrom(Door, Points[Index - 1].Location) ||
			FVector::DistSquared2D(ThreatLocation, Hit) <= FVector::DistSquared2D(Feet, Hit)) { return EEnemyHideRoute::None; }
		Route = EEnemyHideRoute::ThroughDoor;
	}
	return Route;
}

ADestructibleDoor* UEnemyStateMachineComponent::FindDoorAhead() const
{
	const UPathFollowingComponent* PathFollowing = IsValid(AIController) ? AIController->GetPathFollowingComponent() : nullptr;
	const FNavPathSharedPtr Path = PathFollowing ? PathFollowing->GetPath() : nullptr;
	if (!Path.IsValid() || !AIController->IsFollowingAPath()) { return nullptr; }

	float Remaining = DoorOpenTriggerDistance;
	FVector From = Enemy->GetNavAgentLocation();
	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	for (int32 Index = FMath::Max(1, static_cast<int32>(PathFollowing->GetNextPathIndex()));
		Index < Points.Num() && Remaining > 0.f; ++Index)
	{
		const FVector To = Points[Index].Location;
		FVector Hit;
		if (ADestructibleDoor* Door = FindClosedDoorOnSegment(From, To, &Hit))
		{
			return FVector::Dist2D(From, Hit) <= Remaining ? Door : nullptr;
		}
		Remaining -= FVector::Dist2D(From, To);
		From = To;
	}
	return nullptr;
}

bool UEnemyStateMachineComponent::FindPanelStandLocation(const ADoorControlPanel& Panel, FVector& OutLocation) const
{
	const UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) { return false; }

	const FVector Outward = Panel.GetActorForwardVector().GetSafeNormal2D();
	const FVector Base(Panel.GetActorLocation().X, Panel.GetActorLocation().Y, Enemy->GetNavAgentLocation().Z);
	const float Body = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f;
	for (const float Distance : { FMath::Max(Body, DoorOpenReach * 0.6f), DoorOpenReach * 0.9f })
	{
		FNavLocation Projected;
		if (Nav->ProjectPointToNavigation(Base + Outward * Distance, Projected, FVector(60.f, 60.f, 150.f)) &&
			FVector::DotProduct(Projected.Location - Base, Outward) > 0.f &&
			FVector::Dist2D(Projected.Location, Base) <= DoorOpenReach &&
			IsReachableByCompletePath(Projected.Location))
		{
			OutLocation = Projected.Location;
			return true;
		}
	}
	return false;
}

bool UEnemyStateMachineComponent::TryBeginDoorOpen(ADestructibleDoor* Door)
{
	if (DoorOpenStep != EEnemyDoorOpenStep::None || !Enemy || !CanOpenDoorFrom(Door, Enemy->GetActorLocation())) { return false; }
	if (!IsValid(AIController)) { AIController = Cast<AEnemyBaseAIController>(Enemy->GetController()); }

	ADoorControlPanel* Panel = Door->FindOpenPanel(Enemy->GetActorLocation(), Enemy);
	const float Now = GetWorld()->GetTimeSeconds();
	if (!IsValid(AIController) || !FindPanelStandLocation(*Panel, DoorOpenStandLocation))
	{
		// Without this the Enemy would try again on every check instead of falling back to BreachDoor.
		DoorOpenBlockedUntil.Add(Door, Now + DoorOpenFailureCooldown);
		if (CurrentState == EEnemyStateType::Flee) { bHasValidHideLocation = false; } // UpdateFlee takes another one.
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] cannot reach the panel of %s"), *GetNameSafe(Enemy), *GetNameSafe(Door));
		return false;
	}
	// Attack stands still; Chase continues toward the same target once the door is open.
	if (CurrentState == EEnemyStateType::Attack)
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::DoorBlocked, EEnemyTransitionPriority::ForcedCombat);
	}

	DoorToOpen = Door;
	DoorOpenPanel = Panel;
	DoorOpenStep = EEnemyDoorOpenStep::Approach;
	DoorOpenStartedAt = Now;
	LastDoorOpenMoveAt = -BIG_NUMBER;
	Task_StopMovement();
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] goes to the panel of %s"), *GetNameSafe(Enemy), *GetNameSafe(Door));
	return true;
}

bool UEnemyStateMachineComponent::UpdateDoorOpen(float DeltaTime)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (DoorOpenStep == EEnemyDoorOpenStep::None)
	{
		if (!bEnableDoorOpen || !CanOpenDoorsInState(CurrentState) || Now - LastDoorAheadCheckAt < 0.15f) { return false; }
		LastDoorAheadCheckAt = Now;
		ADestructibleDoor* Door = FindDoorAhead();
		if (!Door || !TryBeginDoorOpen(Door)) { return false; }
	}

	ADestructibleDoor* Door = DoorToOpen.Get();
	if (!Door || Door->IsDead())
	{
		FinishDoorOpen(true);
		return false;
	}

	// The player is already within reach on this side: the fight comes first.
	if (CurrentState == EEnemyStateType::Chase && bTargetCurrentlyVisible && HasTarget() && IsTargetInAttackRange() &&
		!IsDoorBlockingLineTo(Door, TargetActor->GetActorLocation()))
	{
		CancelDoorOpen();
		ResetPlayerMemoryMove();
		return false;
	}

	// Opening takes about as long as TargetMemoryDuration: the memory of the player waits meanwhile,
	// or the Chase would end the moment the door is open. A retreat lets it run out as before.
	if (CurrentState != EEnemyStateType::Flee && !bTargetCurrentlyVisible && bHasLastSeenTargetLocation)
	{
		LastSeenTargetTime = FMath::Min(Now, LastSeenTargetTime + DeltaTime);
		GetWorld()->GetTimerManager().PauseTimer(TargetDurationTimerHandle);
	}

	const FVector PanelLocation = DoorOpenPanel.IsValid() ? DoorOpenPanel->GetActorLocation() : Door->GetActorLocation();
	if (Door->IsDoorOpen() && !Door->IsDoorMoving())
	{
		FinishDoorOpen(true);
		return false;
	}
	if (Now - DoorOpenStartedAt >= DoorOpenMaximumDuration)
	{
		FinishDoorOpen(false);
		return false;
	}
	if (Door->IsDoorMoving())
	{
		// Pressed by this Enemy or by someone else: wait until the way is free (or the door is closed again).
		DoorOpenStep = EEnemyDoorOpenStep::Wait;
		if (AIController->IsFollowingAPath()) { Task_StopMovement(); }
		RotateToTargetDirection(DeltaTime, Door->GetEnemyBreachSurfacePoint(Enemy->GetActorLocation()));
		return true;
	}

	UControlPanelButtonComponent* Button = DoorOpenPanel.IsValid() ? DoorOpenPanel->GetOpenButton() : nullptr;
	if (!Button || !Button->CanPress(Enemy) || EnemyEnvironment::IsBlocked(Door))
	{
		FinishDoorOpen(false); // Locked or switched off in the meantime.
		return false;
	}

	const FVector ToEnemy = Enemy->GetActorLocation() - PanelLocation;
	const bool bAtPanel = ToEnemy.Size2D() <= DoorOpenReach &&
		FVector::DotProduct(ToEnemy, DoorOpenPanel->GetActorForwardVector()) > 0.f;
	if (!bAtPanel)
	{
		DoorOpenStep = EEnemyDoorOpenStep::Approach;
		if (!AIController->IsFollowingAPath() && Now - LastDoorOpenMoveAt >= 0.5f)
		{
			LastDoorOpenMoveAt = Now;
			if (!AIController->MoveToDoorBreachPosition(DoorOpenStandLocation, 20.f))
			{
				FinishDoorOpen(false);
				return false;
			}
		}
		RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());
		return true;
	}

	if (DoorOpenStep != EEnemyDoorOpenStep::Press)
	{
		DoorOpenStep = EEnemyDoorOpenStep::Press;
		DoorOpenPressAt = Now + DoorOpenPressDelay;
		Task_StopMovement();
	}
	RotateToTargetDirection(DeltaTime, PanelLocation);
	const bool bFacing = FVector::DotProduct(Enemy->GetActorForwardVector(), -ToEnemy.GetSafeNormal2D()) >= 0.8f;
	if (bFacing && Now >= DoorOpenPressAt)
	{
		Button->Press(Enemy); // The same button, rules and lamps as for the player.
		DoorPressedAt = Now;
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] opens %s with its panel (%s)"), *GetNameSafe(Enemy), *GetNameSafe(Door),
			*EnemyAIText::StateName(CurrentState));
		if (!Door->IsDoorOpen())
		{
			FinishDoorOpen(false);
			return false;
		}
	}
	return true;
}

void UEnemyStateMachineComponent::CancelDoorOpen()
{
	DoorOpenStep = EEnemyDoorOpenStep::None;
	DoorToOpen.Reset();
	DoorOpenPanel.Reset();
	if (GetWorld()) { GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle); }
}

void UEnemyStateMachineComponent::FinishDoorOpen(bool bOpened)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = Now - DoorOpenStartedAt;
	if (!bOpened && DoorToOpen.IsValid())
	{
		// Paths no longer lead through this door for a while, so BreachDoor or another route takes over.
		DoorOpenBlockedUntil.Add(DoorToOpen, Now + DoorOpenFailureCooldown);
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] could not open %s (%.1fs)"), *GetNameSafe(Enemy), *GetNameSafe(DoorToOpen.Get()), Elapsed);
	}
	CancelDoorOpen();
	Task_StopMovement();
	ResumeStateAfterPause(Elapsed, bOpened);
}

void UEnemyStateMachineComponent::ResumeStateAfterPause(float Elapsed, bool bKeepHideLocation)
{
	const float Now = GetWorld()->GetTimeSeconds();
	// The stop does not count against the time limits of the state, and its move starts again.
	switch (CurrentState)
	{
	case EEnemyStateType::Patrol:
		if (!bIsWaitingAtPatrolPoint) { MoveToCurrentPatrolPoint(); }
		break;
	case EEnemyStateType::Investigate:
		InvestigateStartTime += Elapsed;
		if (!bIsWaitingAtInvestigateLocation) { MoveToLastHeardLocation(); }
		break;
	case EEnemyStateType::Chase:
		ResetPlayerMemoryMove();
		ResetDoorBreachProgress();
		break;
	case EEnemyStateType::Flee:
		FleeProgressTime = Now;
		FleeProgressLocation = Enemy->GetActorLocation();
		if (bKeepHideLocation) { Task_MoveToHideLocation(); }
		else { bHasValidHideLocation = false; } // UpdateFlee takes another location at once.
		break;
	case EEnemyStateType::CabinetSearch:
		LastCabinetMoveTime = -BIG_NUMBER;
		break;
	case EEnemyStateType::Search:
		SearchStartTime += Elapsed;
		SearchPointStartTime += Elapsed;
		if (!bSearchLooking) { IssueSearchMove(); }
		break;
	default:
		if (IsStrategyOwnedState(CurrentState))
		{
			StrategyStateStartTime += Elapsed;
			EnvironmentPhaseStartTime += Elapsed;
			IssueStrategicMove(LastStrategicGoal, LastStrategicAcceptance);
		}
		break; // TrackBlood requests its move every Tick.
	}
}

FString UEnemyStateMachineComponent::DescribeDoorOpen() const
{
	switch (DoorOpenStep)
	{
	case EEnemyDoorOpenStep::Approach: return FString::Printf(TEXT("to panel of %s"), *GetNameSafe(DoorToOpen.Get()));
	case EEnemyDoorOpenStep::Press: return FString::Printf(TEXT("pressing %s"), *GetNameSafe(DoorToOpen.Get()));
	case EEnemyDoorOpenStep::Wait: return FString::Printf(TEXT("waiting for %s"), *GetNameSafe(DoorToOpen.Get()));
	default: return FString();
	}
}
