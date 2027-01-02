// Strategy-layer states of UEnemyStateMachineComponent (EnemyAI_Design.md 2.5.5).
// Same class as EnemyStateMachineComponent.cpp; split only to keep the legacy FSM file readable.

#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "SoundSystem/EnemyAudioComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"

#include "Engine/World.h"
#include "NavigationSystem.h"

UEnemyTacticalSubsystem* UEnemyStateMachineComponent::GetTacticalSubsystem() const
{
	return GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
}

// -----------------------------------------------------------------------------
// Search (Step 2-7): visit the most likely rooms of the belief one point at a
// time, look around, and record each empty look as ClearSearch evidence.
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::CanStartSearch() const
{
	if (!IsStrategicModeActive() || !GetWorld() || !IsValid(MemoryComponent)) { return false; }
	if (GetWorld()->GetTimeSeconds() < SearchCooldownUntil) { return false; }
	if (!GetTacticalSubsystem()) { return false; }
	return MemoryComponent->HasUsableBelief(SearchMinimumBeliefConfidence);
}

void UEnemyStateMachineComponent::EnterSearch()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	SearchStartTime = Now;
	SearchPointIndex = INDEX_NONE;
	bSearchLooking = false;
	bSearchMoveFailed = false;
	bSearchEndPending = false;
	SearchMoveRequestID = FAIRequestID::InvalidRequest;

	EnsureMoveDelegateBound();

	if (!BuildSearchPoints())
	{
		// No transition from inside EnterState: UpdateSearch ends it next tick.
		bSearchEndPending = true;
		return;
	}
	BeginSearchPoint(0);
}

void UEnemyStateMachineComponent::ExitSearch()
{
	if (UEnemyTacticalSubsystem* Tactics = GetTacticalSubsystem())
	{
		for (const FSearchPoint& Point : SearchPoints)
		{
			if (Point.TacticalPoint.IsValid()) { Tactics->Release(Point.TacticalPoint.Get(), Enemy); }
		}
	}
	SearchPoints.Reset();
	SearchPointIndex = INDEX_NONE;
	bSearchLooking = false;
	SearchMoveRequestID = FAIRequestID::InvalidRequest;
}

bool UEnemyStateMachineComponent::BuildSearchPoints()
{
	SearchPoints.Reset();

	UEnemyTacticalSubsystem* Tactics = GetTacticalSubsystem();
	if (!Tactics || !IsValid(MemoryComponent) || !Enemy || !GetWorld()) { return false; }

	const float Now = GetWorld()->GetTimeSeconds();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());

	TArray<FSearchPoint> Candidates;
	for (const TPair<FName, float>& Pair : MemoryComponent->GetRoomBelief())
	{
		if (Pair.Value <= 0.01f) { continue; }
		if (const float* FailedUntil = FailedSearchNodeUntil.Find(Pair.Key); FailedUntil && Now < *FailedUntil) { continue; }

		const FEnemyTacticalNode* Node = Tactics->GetNode(Pair.Key);
		if (!Node) { continue; }

		FSearchPoint Point;
		Point.NodeId = Pair.Key;

		// Designer Search points first; otherwise the room center on the NavMesh.
		TArray<AEnemyTacticalPoint*> Placed;
		Tactics->FindTacticalPoints(Pair.Key, EEnemyTacticalPointType::Search, Placed);
		Placed.Sort([&EnemyLocation](const AEnemyTacticalPoint& A, const AEnemyTacticalPoint& B)
			{
				return FVector::DistSquared(A.GetActorLocation(), EnemyLocation) <
					FVector::DistSquared(B.GetActorLocation(), EnemyLocation);
			});
		for (AEnemyTacticalPoint* Candidate : Placed)
		{
			if (Tactics->TryReserve(Candidate, Enemy, INDEX_NONE, SearchBudgetSeconds))
			{
				Point.TacticalPoint = Candidate;
				Point.Location = Candidate->GetActorLocation();
				break;
			}
		}
		if (!Point.TacticalPoint.IsValid())
		{
			FNavLocation Projected;
			if (!Nav || !Nav->ProjectPointToNavigation(Node->Center, Projected, FVector(300.f, 300.f, 500.f)))
			{
				continue;
			}
			Point.Location = Projected.Location;
		}

		// Probability, less for rooms just searched, minus a small travel cost.
		const float* SearchedAt = SearchedNodeTimes.Find(Pair.Key);
		const float RecentPenalty = SearchedAt && Now - *SearchedAt < 30.f ? 0.3f : 1.f;
		const float TravelCost = FVector::Dist(EnemyLocation, Point.Location) / 10000.f;
		// Remembered gas or alarms (5-6) lower a room's priority; strong ones skip it.
		const float Hazard = DecisionComponent ? DecisionComponent->GetEffectiveHazard01(Pair.Key) : 0.f;
		if (DecisionComponent && Hazard >= DecisionComponent->GetSettings().HazardAvoidThreshold) { continue; }
		Point.Score = Pair.Value * RecentPenalty - TravelCost - 0.25f * Hazard;
		Candidates.Add(Point);
	}

	Candidates.Sort([](const FSearchPoint& A, const FSearchPoint& B) { return A.Score > B.Score; });

	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		if (SearchPoints.Num() < SearchMaxPoints)
		{
			SearchPoints.Add(Candidates[Index]);
		}
		else if (Candidates[Index].TacticalPoint.IsValid())
		{
			Tactics->Release(Candidates[Index].TacticalPoint.Get(), Enemy);
		}
	}
	return !SearchPoints.IsEmpty();
}

void UEnemyStateMachineComponent::BeginSearchPoint(int32 Index)
{
	SearchPointIndex = Index;
	bSearchLooking = false;
	bSearchMoveFailed = false;
	SearchPointStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	IssueSearchMove();
}

void UEnemyStateMachineComponent::IssueSearchMove()
{
	if (!SearchPoints.IsValidIndex(SearchPointIndex)) { return; }
	CancelDoorOpen(); // A new goal decides again whether a door is in the way.
	if (!IsValid(AIController) && Enemy)
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
	}
	if (!IsValid(AIController)) { return; }

	EnsureMoveDelegateBound();
	SearchMoveRequestID = AIController->MoveToLocationPoint_Upgrade(
		SearchPoints[SearchPointIndex].Location, SearchAcceptanceRadius * 0.6f);
	LastSearchMoveTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	bSearchMoveFailed = !SearchMoveRequestID.IsValid();
}

void UEnemyStateMachineComponent::AdvanceSearchPoint(bool bReached)
{
	if (!SearchPoints.IsValidIndex(SearchPointIndex)) { return; }

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const FSearchPoint& Point = SearchPoints[SearchPointIndex];

	if (bReached)
	{
		// Looked and saw nothing: lowers that room's belief (EnemyAI_Design.md 3.3 step 4).
		RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::ClearSearch,
			Point.Location, 0.6f, SearchClearRadius));
		SearchedNodeTimes.Add(Point.NodeId, Now);
		// The state may change, which empties the list of points.
		const FVector Place = Point.Location;
		if (TrySearchCabinetNear(Place, Cabinet.SearchRadius, EEnemyCabinetClue::Search, -BIG_NUMBER)) { return; }
	}
	else
	{
		FailedSearchNodeUntil.Add(Point.NodeId, Now + SearchFailedPointCooldown);
	}

	if (UEnemyTacticalSubsystem* Tactics = GetTacticalSubsystem())
	{
		if (Point.TacticalPoint.IsValid()) { Tactics->Release(Point.TacticalPoint.Get(), Enemy); }
	}

	const int32 Next = SearchPointIndex + 1;
	if (SearchPoints.IsValidIndex(Next))
	{
		BeginSearchPoint(Next);
	}
	else
	{
		bSearchEndPending = true;
	}
}

void UEnemyStateMachineComponent::EndSearch()
{
	if (ActiveIntent.IsValid() && ActiveIntent.ExecState == EEnemyStateType::Search)
	{
		// The planned search ran out without finding the player.
		FinishActivePlan(EEnemyPlanResult::Timeout);
	}
	SearchCooldownUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f) + FMath::Max(1.f, SearchRepeatCooldown);
	// The cooldown keeps ReturnToPassiveBehavior from picking Search again right away.
	ReturnToPassiveBehavior(EEnemyTransitionReason::SearchFinished);
}

void UEnemyStateMachineComponent::UpdateSearch(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired,
			EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanSearchForBlood())
	{
		LastBloodSearchTime = GetWorld()->GetTimeSeconds();
		if (TryAcquireBloodTrail()) { return; }
	}

	const float Now = GetWorld()->GetTimeSeconds();
	const bool bOutOfBudget = Now - SearchStartTime > SearchBudgetSeconds;
	const bool bLeadLost = !IsValid(MemoryComponent) ||
		!MemoryComponent->HasUsableBelief(SearchMinimumBeliefConfidence);
	if (bSearchEndPending || bOutOfBudget || bLeadLost || !SearchPoints.IsValidIndex(SearchPointIndex))
	{
		EndSearch();
		return;
	}

	const FSearchPoint& Point = SearchPoints[SearchPointIndex];

	if (bSearchLooking)
	{
		// Sweep left then right around the arrival heading.
		const float Elapsed = Now - SearchLookStartTime;
		const float HalfTime = FMath::Max(0.1f, SearchLookAroundSeconds * 0.5f);
		const float YawRate = 120.f * (Elapsed < HalfTime ? SearchLookYawSign : -SearchLookYawSign);
		FRotator Rotation = Enemy->GetActorRotation();
		Rotation.Yaw += YawRate * DeltaTime;
		Enemy->SetActorRotation(Rotation);

		if (Elapsed >= SearchLookAroundSeconds)
		{
			AdvanceSearchPoint(true);
		}
		return;
	}

	// Same rule as HasStrategicArrived: IssueSearchMove may stop slightly outside SearchAcceptanceRadius.
	const float ArrivalRadius = FMath::Max(SearchAcceptanceRadius, GetMoveStopDistance(SearchAcceptanceRadius * 0.6f));
	const bool bArrived = FVector::DistSquared2D(Enemy->GetActorLocation(), Point.Location) <=
		FMath::Square(ArrivalRadius);
	if (bArrived)
	{
		Task_StopMovement();
		bSearchLooking = true;
		SearchLookStartTime = Now;
		SearchLookYawSign = FMath::RandBool() ? 1.f : -1.f;
		if (Point.TacticalPoint.IsValid())
		{
			// Face the way the designer pointed this spot.
			Enemy->SetActorRotation(Point.TacticalPoint->GetFacingDirection().Rotation());
		}
		return;
	}

	if (bSearchMoveFailed && Now - LastSearchMoveTime >= 1.f)
	{
		// One retry, then give the point up.
		if (Now - SearchPointStartTime > 1.5f)
		{
			AdvanceSearchPoint(false);
			return;
		}
		IssueSearchMove();
		return;
	}

	if (Now - SearchPointStartTime > SearchPointTimeout)
	{
		AdvanceSearchPoint(false);
		return;
	}

	if (IsValid(AIController) && !AIController->IsFollowingAPath() && Now - LastSearchMoveTime >= 1.f)
	{
		IssueSearchMove();
	}

	RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());
}

void UEnemyStateMachineComponent::EnsureMoveDelegateBound()
{
	if (!IsValid(AIController) || MoveDelegateController.Get() == AIController) { return; }

	if (AEnemyBaseAIController* Previous = MoveDelegateController.Get())
	{
		Previous->OnLocationMoveFinished.RemoveAll(this);
	}
	AIController->OnLocationMoveFinished.AddUObject(this, &UEnemyStateMachineComponent::HandleLocationMoveFinished);
	MoveDelegateController = AIController;
}

void UEnemyStateMachineComponent::HandleLocationMoveFinished(FAIRequestID RequestID, EPathFollowingResult::Type Result)
{
	if (CurrentState == EEnemyStateType::Search && RequestID == SearchMoveRequestID &&
		Result != EPathFollowingResult::Success)
	{
		// A blocked or aborted path: retry once from UpdateSearch, then skip the point.
		bSearchMoveFailed = true;
	}
	else if (IsStrategyOwnedState(CurrentState) && RequestID == StrategicMoveRequestID &&
		Result != EPathFollowingResult::Success)
	{
		bStrategicMoveFailed = true;
	}
}

// -----------------------------------------------------------------------------
// Strategy plans (Step 3-4): SubmitIntent, plan results, sight hand-off
// -----------------------------------------------------------------------------

const FEnemyStrategySettings& UEnemyStateMachineComponent::GetStrategySettings() const
{
	static const FEnemyStrategySettings Defaults;
	return DecisionComponent ? DecisionComponent->GetSettings() : Defaults;
}

bool UEnemyStateMachineComponent::IsStrategyOwnedState(EEnemyStateType State)
{
	return State == EEnemyStateType::Observe || State == EEnemyStateType::Stalk ||
		State == EEnemyStateType::Relocate || State == EEnemyStateType::AmbushWait ||
		State == EEnemyStateType::Deceive || State == EEnemyStateType::InteractEnvironment;
}

bool UEnemyStateMachineComponent::SubmitIntent(const FEnemyActionIntent& Intent)
{
	if (!IsStrategicModeActive() || CurrentState == EEnemyStateType::Dead || !Intent.IsValid() || IsTraversing()) { return false; }
	// Plan ids only grow: an older or repeated id is a stale request (S03).
	if (Intent.PlanId <= HighestPlanId) { return false; }

	EEnemyStateType Target = Intent.ExecState;
	if (Target == EEnemyStateType::Patrol && PatrolPoints.Num() == 0) { Target = EEnemyStateType::Idle; }
	if (Target == EEnemyStateType::Dead) { return false; }

	HighestPlanId = Intent.PlanId;
	const FEnemyActionIntent Previous = ActiveIntent;
	// The Decision replaced its own plan; the old one needs no report.
	ActiveIntent = Intent;
	ActiveIntent.ExecState = Target;
	ActiveIntent.StartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	bSightDecisionPending = false;

	if (Target == CurrentState)
	{
		// Same state, new plan: run its Enter again with the new goal.
		if (IsStrategyOwnedState(Target))
		{
			ExitStrategyState(Target);
			EnterStrategyState(Target);
		}
		else if (Target == EEnemyStateType::Search)
		{
			ExitSearch();
			EnterSearch();
		}
		return true;
	}

	if (!RequestStateTransition(Target, EEnemyTransitionReason::PlanIntent, EEnemyTransitionPriority::Strategy, Intent.PlanId))
	{
		ActiveIntent = Previous;
		return false;
	}
	return true;
}

void UEnemyStateMachineComponent::FinishActivePlan(EEnemyPlanResult Result)
{
	if (!ActiveIntent.IsValid()) { return; }

	const int32 PlanId = ActiveIntent.PlanId;
	const EEnemyStrategy Strategy = ActiveIntent.Strategy;
	ActiveIntent = FEnemyActionIntent();

	if (EnemyAIConsole::ShouldLogDecisions())
	{
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] plan %d (%s) ended: %s"), *GetNameSafe(GetOwner()), PlanId,
			*EnemyStrategyText::Name(Strategy), *EnemyStrategyText::ResultName(Result));
	}
	OnPlanFinished.Broadcast(PlanId, Result);
}

void UEnemyStateMachineComponent::RequestStrategyEvaluation(EEnemyTransitionReason Reason)
{
	if (!DecisionComponent || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStrategyEvaluationRequest < 0.25f) { return; }
	LastStrategyEvaluationRequest = Now;
	DecisionComponent->RequestEvaluation(Reason, true);
}

bool UEnemyStateMachineComponent::IsStrategyChaseAllowed() const
{
	if (IsForcedEngageCondition() || GetStrategySettings().bAlwaysEngageOnSight) { return true; }
	if (ActiveIntent.IsValid() && ActiveIntent.Strategy == EEnemyStrategy::DirectEngage) { return true; }
	return CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Attack ||
		CurrentState == EEnemyStateType::BreachDoor;
}

bool UEnemyStateMachineComponent::HandleSightAcquired(EEnemyTransitionReason Reason)
{
	if (CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Attack) { return false; }

	if (IsStrategyOwnedState(CurrentState))
	{
		// Keep the current plan; Decision updates it on its next pass.
		RequestStrategyEvaluation(Reason);
		return false;
	}
	if (!HasPriorityPlayerPositionMemory()) { return false; }

	// Forced engagement (P4): close, in attack range, just hurt, or a Hunter debug flag.
	if (IsForcedEngageCondition() || GetStrategySettings().bAlwaysEngageOnSight)
	{
		if (bChaseExhausted && !IsForcedEngageCondition()) { return false; }
		return RequestStateTransition(EEnemyStateType::Chase, Reason, EEnemyTransitionPriority::ForcedCombat);
	}

	if (!bSightDecisionPending)
	{
		bSightDecisionPending = true;
		SightDecisionPendingSince = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		Task_StopMovement();
	}
	if (DecisionComponent)
	{
		DecisionComponent->RequestEvaluation(Reason, true);
	}
	return false;
}

bool UEnemyStateMachineComponent::UpdateSightDecisionPending(float DeltaTime)
{
	if (!bSightDecisionPending) { return false; }

	const bool bStillValid = IsStrategicModeActive() && !IsDefensiveState() &&
		!IsStrategyOwnedState(CurrentState) && HasPriorityPlayerPositionMemory() &&
		CurrentState != EEnemyStateType::Chase && CurrentState != EEnemyStateType::Attack &&
		CurrentState != EEnemyStateType::BreachDoor && CurrentState != EEnemyStateType::EvadeImpact &&
		CurrentState != EEnemyStateType::Dead;
	if (!bStillValid)
	{
		bSightDecisionPending = false;
		return false;
	}

	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Now - SightDecisionPendingSince >= GetStrategySettings().SightDecisionTimeout || IsForcedEngageCondition())
	{
		// Safety net: no plan in time (or the player came close) means the old behavior, Chase.
		bSightDecisionPending = false;
		if (!bChaseExhausted || IsForcedEngageCondition())
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired,
				EEnemyTransitionPriority::ForcedCombat);
			return true;
		}
		return false;
	}

	if (HasTarget() && bTargetCurrentlyVisible)
	{
		RotateToTarget(DeltaTime);
	}
	else if (bHasLastSeenTargetLocation)
	{
		RotateToTargetDirection(DeltaTime, LastSeenTargetLocation);
	}
	return true;
}

bool UEnemyStateMachineComponent::CheckStrategyForcedEngage()
{
	if (!bTargetCurrentlyVisible || !HasTarget() || !IsForcedEngageCondition()) { return false; }

	// The plan did its job if it led to a close encounter; the fight belongs to Chase.
	FinishActivePlan(EEnemyPlanResult::Interrupted);
	return RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired,
		EEnemyTransitionPriority::ForcedCombat);
}

bool UEnemyStateMachineComponent::IsPlayerLookingAtEnemy(float CosineThreshold) const
{
	// Only while the Enemy itself sees the player (information fairness).
	const APawn* Player = Cast<APawn>(TargetActor);
	if (!bTargetCurrentlyVisible || !Player || !Enemy) { return false; }

	const FVector Eyes = Player->GetPawnViewLocation();
	const FVector ToEnemy = (Enemy->GetActorLocation() - Eyes).GetSafeNormal();
	return FVector::DotProduct(Player->GetBaseAimRotation().Vector(), ToEnemy) >= CosineThreshold;
}

bool UEnemyStateMachineComponent::IssueStrategicMove(const FVector& Goal, float AcceptanceRadius)
{
	CancelDoorOpen(); // A new goal decides again whether a door is in the way.
	LastStrategicGoal = Goal;
	LastStrategicAcceptance = AcceptanceRadius;
	if (!IsValid(AIController) && Enemy)
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
	}
	LastStrategicMoveTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (!IsValid(AIController))
	{
		bStrategicMoveFailed = true;
		return false;
	}

	EnsureMoveDelegateBound();
	StrategicMoveRequestID = AIController->MoveToLocationPoint_Upgrade(Goal, AcceptanceRadius, IsMachineAction());
	bStrategicMoveFailed = !StrategicMoveRequestID.IsValid();
	return !bStrategicMoveFailed;
}

bool UEnemyStateMachineComponent::HasStrategicArrived(const FVector& Goal, float AcceptanceRadius) const
{
	if (!Enemy) { return false; }

	// A smaller radius than the move's own stop distance would leave the Enemy waiting just outside it.
	const float ArrivalRadius = Goal.Equals(LastStrategicGoal, 1.f)
		? FMath::Max(AcceptanceRadius, GetMoveStopDistance(LastStrategicAcceptance)) : AcceptanceRadius;
	return FVector::DistSquared2D(Enemy->GetActorLocation(), Goal) <= FMath::Square(ArrivalRadius);
}

float UEnemyStateMachineComponent::GetMoveStopDistance(float MoveAcceptanceRadius) const
{
	return Enemy ? CalculateMoveStopDistance(MoveAcceptanceRadius, Enemy->GetSimpleCollisionRadius()) : MoveAcceptanceRadius;
}

float UEnemyStateMachineComponent::CalculateMoveStopDistance(float MoveAcceptanceRadius, float CapsuleRadius)
{
	// Path following ends a move at acceptance + 1.1 x capsule radius (MinAgentRadiusPct).
	constexpr float AgentRadiusScale = 1.1f;
	constexpr float Tolerance = 5.f;
	return MoveAcceptanceRadius + CapsuleRadius * AgentRadiusScale + Tolerance;
}

// -----------------------------------------------------------------------------
// Observe / Stalk / Relocate / AmbushWait (Steps 3-5 .. 3-7)
// -----------------------------------------------------------------------------

void UEnemyStateMachineComponent::EnterStrategyState(EEnemyStateType State)
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const FEnemyStrategySettings& Settings = GetStrategySettings();

	StrategyStateStartTime = Now;
	StrategyLastSeenTime = Now;
	bStrategicMoveFailed = false;
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
	bHasStalkGoal = false;
	StalkLookedAtSeconds = 0.f;
	AmbushAlertStartTime = -1.f;
	EnsureMoveDelegateBound();

	switch (State)
	{
	case EEnemyStateType::Observe:
		StrategyStateDuration = FMath::Lerp(Settings.ObserveMinSeconds, Settings.ObserveMaxSeconds, Settings.Patience);
		if (ActiveIntent.bHasGoal) { IssueStrategicMove(ActiveIntent.GoalLocation, 60.f); }
		else { Task_StopMovement(); }
		break;

	case EEnemyStateType::Stalk:
		StrategyStateDuration = IsCreeping() ? Settings.CreepMaxSeconds : Settings.StalkMaxSeconds;
		Task_StopMovement();
		CreepHideCount = 0;
		SetCreepPhase(EEnemyCreepPhase::Approach);
		break;

	case EEnemyStateType::Relocate:
		StrategyStateDuration = Settings.RelocateTimeout;
		if (!ActiveIntent.bHasGoal || !IssueStrategicMove(ActiveIntent.GoalLocation, 60.f))
		{
			bStrategicMoveFailed = true;
		}
		break;

	case EEnemyStateType::AmbushWait:
		StrategyStateDuration = FMath::Lerp(Settings.AmbushMinWait, Settings.AmbushMaxWait, Settings.Patience);
		Task_StopMovement();
		if (Enemy && !ActiveIntent.FacingDirection.IsNearlyZero())
		{
			Enemy->SetActorRotation(ActiveIntent.FacingDirection.GetSafeNormal2D().Rotation());
		}
		break;

	default:
		break;
	}
}

void UEnemyStateMachineComponent::ExitStrategyState(EEnemyStateType State)
{
	// Reservations belong to the plan (Decision releases them); only local state here.
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
	bStrategicMoveFailed = false;
	bHasStalkGoal = false;
	AmbushAlertStartTime = -1.f;
}

void UEnemyStateMachineComponent::UpdateObserve(float DeltaTime)
{
	if (!Enemy || !GetWorld() || CheckStrategyForcedEngage() || TryStartCreep()) { return; }

	const float Now = GetWorld()->GetTimeSeconds();
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bVisible = bTargetCurrentlyVisible && HasTarget();

	if (ActiveIntent.IsValid() && ActiveIntent.bHasGoal && !HasStrategicArrived(ActiveIntent.GoalLocation, 80.f))
	{
		// Short repositioning to the observe point; give it up if the path fails.
		if (bStrategicMoveFailed)
		{
			ActiveIntent.bHasGoal = false;
			Task_StopMovement();
		}
	}
	else if (bVisible)
	{
		RotateToTarget(DeltaTime);
	}
	else if (!ActiveIntent.FacingDirection.IsNearlyZero())
	{
		RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + ActiveIntent.FacingDirection * 100.f);
	}

	if (!ActiveIntent.IsValid()) { return; } // Waiting for the next plan.

	if (bVisible)
	{
		StrategyLastSeenTime = Now;
		const FVector ToEnemy = Enemy->GetActorLocation() - TargetActor->GetActorLocation();
		const bool bApproaching = FVector::DotProduct(TargetActor->GetVelocity(), ToEnemy.GetSafeNormal2D()) > 50.f;
		if (bApproaching && ToEnemy.Size2D() < Settings.ObserveApproachDistance)
		{
			RequestStrategyEvaluation(EEnemyTransitionReason::SightAcquired);
		}
	}
	else if (Now - StrategyLastSeenTime > 1.f)
	{
		// Lost sight: the Decision picks Stalk or Search from the memory now.
		FinishActivePlan(EEnemyPlanResult::InvalidGoal);
		return;
	}

	if (Now - StrategyStateStartTime >= StrategyStateDuration)
	{
		FinishActivePlan(EEnemyPlanResult::Succeeded);
	}
}

bool UEnemyStateMachineComponent::ChooseStalkGoal(FVector& OutGoal) const
{
	if (!Enemy || !HasTarget() || !GetWorld()) { return false; }

	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const FVector PlayerLocation = TargetActor->GetActorLocation();
	const FVector Velocity = TargetActor->GetVelocity();
	const FVector Forward = Velocity.Size2D() > 50.f
		? Velocity.GetSafeNormal2D() : (PlayerLocation - Enemy->GetActorLocation()).GetSafeNormal2D();
	const float Distance = (Settings.StalkMinDistance + Settings.StalkMaxDistance) * 0.5f;

	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	bool bFound = false;
	float BestDistSq = TNumericLimits<float>::Max();
	// Behind and to the side of where the player is heading.
	for (const float Yaw : { 35.f, -35.f, 0.f })
	{
		const FVector Candidate = PlayerLocation - Forward.RotateAngleAxis(Yaw, FVector::UpVector) * Distance;
		FVector Point = Candidate;
		if (Nav)
		{
			FNavLocation Projected;
			if (!Nav->ProjectPointToNavigation(Candidate, Projected, FVector(200.f, 200.f, 300.f))) { continue; }
			Point = Projected.Location;
		}
		const float DistSq = FVector::DistSquared2D(Point, Enemy->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			OutGoal = Point;
			bFound = true;
		}
	}
	return bFound;
}

void UEnemyStateMachineComponent::UpdateStalk(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }
	// Close behind the player is where a creeping Enemy wants to be, no reason to charge.
	if (IsCreeping()) { UpdateCreep(DeltaTime); return; }
	if (CheckStrategyForcedEngage() || TryStartCreep()) { return; }
	if (!ActiveIntent.IsValid()) { Task_StopMovement(); return; }

	const float Now = GetWorld()->GetTimeSeconds();
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bVisible = bTargetCurrentlyVisible && HasTarget();

	if (bVisible)
	{
		StrategyLastSeenTime = Now;
		StalkLookedAtSeconds = IsPlayerLookingAtEnemy(FMath::Cos(FMath::DegreesToRadians(20.f)))
			? StalkLookedAtSeconds + DeltaTime : 0.f;
		if (StalkLookedAtSeconds >= Settings.StalkExposedSeconds)
		{
			FinishActivePlan(EEnemyPlanResult::Exposed);
			return;
		}

		const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), TargetActor->GetActorLocation());
		if (Distance < Settings.StalkMinDistance)
		{
			// Too close: hold still in the dark rather than walk into the light.
			if (bHasStalkGoal) { Task_StopMovement(); bHasStalkGoal = false; }
			RotateToTarget(DeltaTime);
		}
		else if (Now - LastStrategicMoveTime >= Settings.StalkRepathInterval)
		{
			FVector Goal;
			if (ChooseStalkGoal(Goal) &&
				(!bHasStalkGoal || FVector::Dist2D(Goal, StalkGoal) > Settings.StalkGoalChangeThreshold))
			{
				StalkGoal = Goal;
				bHasStalkGoal = IssueStrategicMove(Goal, 80.f);
			}
		}
		if (bHasStalkGoal && TryCeilingTravel(StalkGoal)) { return; }
	}
	else
	{
		// Out of sight: only the remembered sighting, never the live position (M01).
		StalkLookedAtSeconds = 0.f;
		if (!bHasLastSeenTargetLocation)
		{
			FinishActivePlan(EEnemyPlanResult::InvalidGoal);
			return;
		}
		if (!bHasStalkGoal || FVector::Dist2D(StalkGoal, LastSeenTargetLocation) > 50.f)
		{
			StalkGoal = LastSeenTargetLocation;
			bHasStalkGoal = IssueStrategicMove(StalkGoal, 80.f);
		}
		if (bHasStalkGoal && TryCeilingTravel(StalkGoal)) { return; }
		if (HasStrategicArrived(StalkGoal, 150.f))
		{
			FinishActivePlan(EEnemyPlanResult::Succeeded);
			return;
		}
		if (bStrategicMoveFailed)
		{
			FinishActivePlan(EEnemyPlanResult::Unreachable);
			return;
		}
	}

	if (Now - StrategyStateStartTime >= StrategyStateDuration)
	{
		FinishActivePlan(EEnemyPlanResult::Timeout);
	}
}

void UEnemyStateMachineComponent::UpdateRelocate(float DeltaTime)
{
	if (!Enemy || !GetWorld() || CheckStrategyForcedEngage()) { return; }
	if (!ActiveIntent.IsValid() || !ActiveIntent.bHasGoal) { Task_StopMovement(); return; }

	const float Now = GetWorld()->GetTimeSeconds();
	if (ActiveIntent.TacticalPoint.IsStale())
	{
		FinishActivePlan(EEnemyPlanResult::InvalidGoal);
		return;
	}
	if (bStrategicMoveFailed)
	{
		FinishActivePlan(EEnemyPlanResult::Unreachable);
		return;
	}

	if (TryCeilingTravel(ActiveIntent.GoalLocation)) { return; }

	if (HasStrategicArrived(ActiveIntent.GoalLocation, 100.f))
	{
		Task_StopMovement();
		if (ActiveIntent.Strategy == EEnemyStrategy::Ambush)
		{
			// Check again on arrival: a spot the player can see is no ambush.
			if (IsLocationExposedToThreat(ActiveIntent.GoalLocation + FVector(0.f, 0.f, 60.f)))
			{
				FinishActivePlan(EEnemyPlanResult::Exposed);
				return;
			}
			RequestStateTransition(EEnemyStateType::AmbushWait, EEnemyTransitionReason::PlanIntent,
				EEnemyTransitionPriority::Strategy, ActiveIntent.PlanId);
		}
		else
		{
			FinishActivePlan(EEnemyPlanResult::Succeeded);
		}
		return;
	}

	if (IsValid(AIController) && !AIController->IsFollowingAPath() && Now - LastStrategicMoveTime > 1.f)
	{
		IssueStrategicMove(ActiveIntent.GoalLocation, 60.f);
	}
	if (Now - StrategyStateStartTime >= StrategyStateDuration)
	{
		FinishActivePlan(EEnemyPlanResult::Timeout);
	}
}

void UEnemyStateMachineComponent::UpdateAmbushWait(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }
	if (!ActiveIntent.IsValid()) { return; } // Waiting for the next plan, still and silent.

	const float Now = GetWorld()->GetTimeSeconds();
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bVisible = bTargetCurrentlyVisible && HasTarget();

	// Just hurt: no waiting for the alert.
	if (bVisible && GetWorld()->GetTimeSeconds() - LastDamageTakenTime <= ForcedEngageAfterDamageWindow)
	{
		CheckStrategyForcedEngage();
		return;
	}
	if (AmbushAlertStartTime < 0.f && TryCeilingAmbush()) { return; }

	if (bVisible)
	{
		const bool bStrike = IsTargetInAttackRange() || ShouldPrioritizeDirectChase();
		if (bStrike)
		{
			// A short readable warning, then the real attack path (P4).
			if (AmbushAlertStartTime < 0.f)
			{
				AmbushAlertStartTime = Now;
				if (EnemyAudioComponent) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
			}
			else if (Now - AmbushAlertStartTime >= Settings.AmbushAlertDelay)
			{
				FinishActivePlan(EEnemyPlanResult::Succeeded);
				RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired,
					EEnemyTransitionPriority::ForcedCombat);
				return;
			}
			RotateToTarget(DeltaTime);
			return;
		}

		StalkLookedAtSeconds = IsPlayerLookingAtEnemy(FMath::Cos(FMath::DegreesToRadians(15.f)))
			? StalkLookedAtSeconds + DeltaTime : 0.f;
		if (StalkLookedAtSeconds >= Settings.StalkExposedSeconds * 1.5f)
		{
			FinishActivePlan(EEnemyPlanResult::Exposed);
			return;
		}
	}
	else
	{
		AmbushAlertStartTime = -1.f;
		StalkLookedAtSeconds = 0.f;
		const bool bLeadLost = !HasPriorityPlayerPositionMemory() &&
			(!MemoryComponent || !MemoryComponent->HasUsableBelief(Settings.MinimumCueConfidence));
		if (bLeadLost)
		{
			FinishActivePlan(EEnemyPlanResult::InvalidGoal);
			return;
		}
	}

	if (Now - StrategyStateStartTime >= StrategyStateDuration)
	{
		FinishActivePlan(EEnemyPlanResult::Timeout);
	}
}

// -----------------------------------------------------------------------------
// Deceive (Phase 4): FeintApproach, FakeRetreat, IntentionalExposure.
// Deceptions never deal damage and never heal; real danger (P0~P4) always wins.
// -----------------------------------------------------------------------------

namespace EnemyDeceivePhase
{
	// FeintApproach
	constexpr uint8 Approach = 0;
	constexpr uint8 Telegraph = 1;
	constexpr uint8 Withdraw = 2;
	// FakeRetreat
	constexpr uint8 Retreat = 0;
	constexpr uint8 Hold = 1;
	// IntentionalExposure
	constexpr uint8 MoveToReveal = 0;
	constexpr uint8 Pause = 1;
	constexpr uint8 Leave = 2;
}

EEnemyDeceiveAction UEnemyStateMachineComponent::GetDeceiveAction() const
{
	return static_cast<EEnemyDeceiveAction>(FMath::Min<uint8>(ActiveIntent.SubAction,
		static_cast<uint8>(EEnemyDeceiveAction::IntentionalExposure)));
}

bool UEnemyStateMachineComponent::GetPlayerGuess(FVector& OutLocation) const
{
	if (bTargetCurrentlyVisible && HasTarget())
	{
		OutLocation = TargetActor->GetActorLocation();
		return true;
	}
	if (bHasLastSeenTargetLocation)
	{
		OutLocation = LastSeenTargetLocation;
		return true;
	}
	return false;
}

void UEnemyStateMachineComponent::SetDeceivePhase(uint8 Phase, float Duration)
{
	DeceivePhase = Phase;
	DeceivePhaseStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	DeceivePhaseDuration = Duration;
	bStrategicMoveFailed = false;
}

void UEnemyStateMachineComponent::EnterDeceive()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const FEnemyStrategySettings& Settings = GetStrategySettings();

	StrategyStateStartTime = Now;
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
	bHasDeceiveGoal = ActiveIntent.bHasGoal;
	DeceiveGoal = ActiveIntent.GoalLocation;
	LastDeceiveMoveTime = -BIG_NUMBER;
	EnsureMoveDelegateBound();

	DeceiveEpisode = FEnemyEncounterEpisode();
	DeceiveEpisode.StartTime = Now;
	DeceiveEpisode.Action = ActiveIntent.Strategy;
	bDeceiveEpisodeOpen = ActiveIntent.IsValid();
	DeceiveClosingSpeedSum = 0.f;
	DeceiveReactionSamples = 0;
	DeceiveLastVisibleTime = -BIG_NUMBER;
	bDeceiveSawShot = false;

	switch (GetDeceiveAction())
	{
	case EEnemyDeceiveAction::FeintApproach:
		SetDeceivePhase(EnemyDeceivePhase::Approach,
			FMath::FRandRange(Settings.FeintApproachMinSeconds, Settings.FeintApproachMaxSeconds));
		if (HasTarget()) { IssueStrategicMove(TargetActor->GetActorLocation(), 50.f); }
		break;

	case EEnemyDeceiveAction::FakeRetreat:
		SetDeceivePhase(EnemyDeceivePhase::Retreat, Settings.FakeRetreatMaxSeconds);
		if (bHasDeceiveGoal) { IssueStrategicMove(DeceiveGoal, 80.f); }
		else { bStrategicMoveFailed = true; }
		break;

	default:
		SetDeceivePhase(EnemyDeceivePhase::MoveToReveal, Settings.RevealMaxSeconds);
		if (bHasDeceiveGoal) { IssueStrategicMove(DeceiveGoal, 60.f); }
		else { bStrategicMoveFailed = true; }
		break;
	}
}

void UEnemyStateMachineComponent::ExitDeceive()
{
	// An interrupted deception still reports what was seen (S01: damage counts as Fired).
	CloseDeceiveEpisode();
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
	bHasDeceiveGoal = false;
	DeceivePhase = 0;
}

void UEnemyStateMachineComponent::SampleDeceiveReaction(float DeltaTime)
{
	if (!bDeceiveEpisodeOpen || !Enemy || !GetWorld()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();

	// Only what this Enemy observes: the player's movement while seen, shots heard while seen, hits taken.
	if (bTargetCurrentlyVisible && HasTarget())
	{
		DeceiveLastVisibleTime = Now;
		const FVector ToEnemy = (Enemy->GetActorLocation() - TargetActor->GetActorLocation()).GetSafeNormal2D();
		DeceiveClosingSpeedSum += FVector::DotProduct(TargetActor->GetVelocity(), ToEnemy);
		++DeceiveReactionSamples;

		if (GetDeceiveAction() == EEnemyDeceiveAction::IntentionalExposure &&
			DeceivePhase == EnemyDeceivePhase::Pause &&
			IsPlayerLookingAtEnemy(FMath::Cos(FMath::DegreesToRadians(25.f))))
		{
			DeceiveEpisode.bPlayerLookedAtEnemy = true;
		}
	}

	const bool bHeardShotWhileSeen = LastGunshotTime >= DeceiveEpisode.StartTime &&
		FMath::Abs(LastGunshotTime - DeceiveLastVisibleTime) <= 0.5f;
	const bool bWasHit = LastDamageTakenTime >= DeceiveEpisode.StartTime;
	bDeceiveSawShot |= bHeardShotWhileSeen || bWasHit;
}

void UEnemyStateMachineComponent::CloseDeceiveEpisode()
{
	if (!bDeceiveEpisodeOpen) { return; }
	bDeceiveEpisodeOpen = false;
	DeceiveEpisode.EndTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// A hit can arrive between two updates, right before the transition that ends Deceive.
	bDeceiveSawShot |= LastDamageTakenTime >= DeceiveEpisode.StartTime;

	if (bDeceiveSawShot)
	{
		DeceiveEpisode.Reaction = EEnemyObservedReaction::Fired;
	}
	else if (DeceiveReactionSamples == 0)
	{
		// Never saw the answer: not a success, not a failure (M06).
		DeceiveEpisode.Reaction = EEnemyObservedReaction::NoObservation;
	}
	else
	{
		// Average speed toward the Enemy; the Enemy's own motion does not count.
		const float Closing = DeceiveClosingSpeedSum / DeceiveReactionSamples;
		DeceiveEpisode.Reaction = Closing > 100.f ? EEnemyObservedReaction::Approached
			: Closing < -100.f ? EEnemyObservedReaction::Retreated : EEnemyObservedReaction::Held;
	}

	if (DecisionComponent)
	{
		DecisionComponent->RecordEpisode(DeceiveEpisode);
	}
}

bool UEnemyStateMachineComponent::FindDeceiveExitPoint(const FVector& From, float Distance, FVector& OutPoint) const
{
	if (!Enemy || !GetWorld()) { return false; }
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) { return false; }

	FVector Away = (Enemy->GetActorLocation() - From).GetSafeNormal2D();
	if (Away.IsNearlyZero()) { Away = -Enemy->GetActorForwardVector().GetSafeNormal2D(); }

	bool bFound = false;
	for (const float Yaw : { 0.f, 30.f, -30.f, 60.f, -60.f })
	{
		FNavLocation Projected;
		const FVector Candidate = Enemy->GetActorLocation() + Away.RotateAngleAxis(Yaw, FVector::UpVector) * Distance;
		if (!Nav->ProjectPointToNavigation(Candidate, Projected, FVector(300.f, 300.f, 400.f)) || IsLightAvoidedAt(Projected.Location)) { continue; }

		// Out of the player's view is best; any reachable point is the fallback.
		if (IsLocationHiddenFromPoint(Projected.Location + FVector(0.f, 0.f, 60.f), From + FVector(0.f, 0.f, 60.f), TargetActor.Get()))
		{
			OutPoint = Projected.Location;
			return true;
		}
		if (!bFound)
		{
			OutPoint = Projected.Location;
			bFound = true;
		}
	}
	return bFound;
}

bool UEnemyStateMachineComponent::FindFeintWithdrawPoint(FVector& OutPoint) const
{
	FVector Player;
	if (!Enemy || !GetWorld() || !GetPlayerGuess(Player)) { return false; }

	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	const FVector ToEnemy = (Enemy->GetActorLocation() - Player).GetSafeNormal2D();
	bool bFound = false;
	float BestDistSq = TNumericLimits<float>::Max();
	if (Nav && !ToEnemy.IsNearlyZero())
	{
		// Break off to the side, not straight back: it reads as a feint, not a retreat.
		for (const float Yaw : { 70.f, -70.f })
		{
			FNavLocation Projected;
			const FVector Candidate = Player + ToEnemy.RotateAngleAxis(Yaw, FVector::UpVector) * 800.f;
			if (!Nav->ProjectPointToNavigation(Candidate, Projected, FVector(300.f, 300.f, 400.f))) { continue; }
			const float DistSq = FVector::DistSquared2D(Projected.Location, Enemy->GetActorLocation());
			if (DistSq < BestDistSq)
			{
				BestDistSq = DistSq;
				OutPoint = Projected.Location;
				bFound = true;
			}
		}
	}
	return bFound || FindDeceiveExitPoint(Player, 700.f, OutPoint);
}

void UEnemyStateMachineComponent::UpdateDeceive(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }
	SampleDeceiveReaction(DeltaTime);

	if (!ActiveIntent.IsValid())
	{
		// The plan is over; hold still until the Decision picks the next one.
		Task_StopMovement();
		return;
	}

	// The feint is meant to come close, so only a player inside attack range ends it;
	// the other deceptions give way to any forced-engage condition (and hits always do).
	const bool bFeint = GetDeceiveAction() == EEnemyDeceiveAction::FeintApproach;
	if (bFeint ? (bTargetCurrentlyVisible && IsTargetInAttackRange() && CheckStrategyForcedEngage())
		: CheckStrategyForcedEngage())
	{
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	switch (GetDeceiveAction())
	{
	case EEnemyDeceiveAction::FeintApproach: UpdateFeint(DeltaTime, Now); break;
	case EEnemyDeceiveAction::FakeRetreat:   UpdateFakeRetreat(DeltaTime, Now); break;
	default:                                 UpdateReveal(DeltaTime, Now); break;
	}

	// The performance is over: report what was seen now, not when the next State starts.
	if (!ActiveIntent.IsValid())
	{
		CloseDeceiveEpisode();
	}
}

void UEnemyStateMachineComponent::UpdateFeint(float DeltaTime, float Now)
{
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bVisible = bTargetCurrentlyVisible && HasTarget();
	const float Elapsed = Now - DeceivePhaseStartTime;

	switch (DeceivePhase)
	{
	case EnemyDeceivePhase::Approach:
	{
		// The charge never reaches attack range: it stops well outside it.
		const float StopDistance = FMath::Max(Settings.FeintStopDistance, Enemy->AttackRange + 100.f);
		const float Distance = bVisible ? FVector::Dist2D(Enemy->GetActorLocation(), TargetActor->GetActorLocation()) : 0.f;
		if (!bVisible || Distance <= StopDistance || Elapsed >= DeceivePhaseDuration || bStrategicMoveFailed)
		{
			Task_StopMovement();
			SetDeceivePhase(EnemyDeceivePhase::Telegraph, Settings.FeintTelegraphSeconds);
			// The attack tell (animation is editor work); no damage call follows a feint.
			if (EnemyAudioComponent) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
			return;
		}
		if (Now - LastStrategicMoveTime >= 0.4f)
		{
			IssueStrategicMove(TargetActor->GetActorLocation(), 50.f);
		}
		break;
	}

	case EnemyDeceivePhase::Telegraph:
		if (bVisible) { RotateToTarget(DeltaTime); }
		if (Elapsed >= DeceivePhaseDuration)
		{
			// Break off before anything could commit.
			SetDeceivePhase(EnemyDeceivePhase::Withdraw, Settings.FeintWithdrawSeconds);
			bHasDeceiveGoal = FindFeintWithdrawPoint(DeceiveGoal);
			if (bHasDeceiveGoal) { IssueStrategicMove(DeceiveGoal, 80.f); }
		}
		break;

	default: // Withdraw
		if (!bHasDeceiveGoal || bStrategicMoveFailed || Elapsed >= DeceivePhaseDuration ||
			HasStrategicArrived(DeceiveGoal, 120.f))
		{
			FinishActivePlan(EEnemyPlanResult::Succeeded);
		}
		break;
	}
}

void UEnemyStateMachineComponent::UpdateFakeRetreat(float DeltaTime, float Now)
{
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const float Elapsed = Now - DeceivePhaseStartTime;

	if (DeceivePhase == EnemyDeceivePhase::Retreat)
	{
		// No healing here: a fake retreat is not Flee -> Hide -> Recover.
		if (bStrategicMoveFailed)
		{
			FinishActivePlan(EEnemyPlanResult::Unreachable);
			return;
		}
		if (HasStrategicArrived(DeceiveGoal, 150.f))
		{
			Task_StopMovement();
			SetDeceivePhase(EnemyDeceivePhase::Hold, Settings.FakeRetreatHoldSeconds);
			return;
		}
		if (IsValid(AIController) && !AIController->IsFollowingAPath() && Now - LastStrategicMoveTime > 1.f)
		{
			IssueStrategicMove(DeceiveGoal, 80.f);
		}
		if (Elapsed >= DeceivePhaseDuration)
		{
			FinishActivePlan(EEnemyPlanResult::Timeout);
		}
		return;
	}

	// Hold: watch the way back; a pursuit counts only if it is actually seen.
	FVector Player;
	if (bTargetCurrentlyVisible && HasTarget()) { RotateToTarget(DeltaTime); }
	else if (GetPlayerGuess(Player)) { RotateToTargetDirection(DeltaTime, Player); }
	if (Elapsed >= DeceivePhaseDuration)
	{
		FinishActivePlan(EEnemyPlanResult::Succeeded);
	}
}

void UEnemyStateMachineComponent::UpdateReveal(float DeltaTime, float Now)
{
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const float Elapsed = Now - DeceivePhaseStartTime;
	FVector Player;
	const bool bHasPlayer = GetPlayerGuess(Player);

	switch (DeceivePhase)
	{
	case EnemyDeceivePhase::MoveToReveal:
		if (bStrategicMoveFailed)
		{
			FinishActivePlan(EEnemyPlanResult::Unreachable);
			return;
		}
		if (HasStrategicArrived(DeceiveGoal, 100.f))
		{
			// The Enemy really stands there: the exposure is honest.
			Task_StopMovement();
			SetDeceivePhase(EnemyDeceivePhase::Pause,
				FMath::FRandRange(Settings.RevealPauseMinSeconds, Settings.RevealPauseMaxSeconds));
			return;
		}
		if (Elapsed >= DeceivePhaseDuration)
		{
			FinishActivePlan(EEnemyPlanResult::Timeout);
		}
		break;

	case EnemyDeceivePhase::Pause:
		if (bHasPlayer) { RotateToTargetDirection(DeltaTime, Player); }
		if (Elapsed >= DeceivePhaseDuration)
		{
			SetDeceivePhase(EnemyDeceivePhase::Leave, 5.f);
			bHasDeceiveGoal = bHasPlayer && FindDeceiveExitPoint(Player, 700.f, DeceiveGoal);
			if (bHasDeceiveGoal) { IssueStrategicMove(DeceiveGoal, 80.f); }
		}
		break;

	default: // Leave toward the dark
		if (!bHasDeceiveGoal || bStrategicMoveFailed || Elapsed >= DeceivePhaseDuration ||
			HasStrategicArrived(DeceiveGoal, 120.f))
		{
			FinishActivePlan(EEnemyPlanResult::Succeeded);
		}
		break;
	}
}

// -----------------------------------------------------------------------------
// InteractEnvironment (Phase 5): approach -> warning -> act -> confirm -> re-evaluate.
// The object is only changed through its own gameplay API (EnemyEnvironmentAdapter).
// -----------------------------------------------------------------------------

namespace EnemyEnvironmentPhase
{
	constexpr uint8 Approach = 0;
	constexpr uint8 Telegraph = 1;
	constexpr uint8 Confirm = 2;
}

EEnemyEnvironmentAction UEnemyStateMachineComponent::GetEnvironmentAction() const
{
	return static_cast<EEnemyEnvironmentAction>(FMath::Min<uint8>(ActiveIntent.SubAction,
		static_cast<uint8>(EEnemyEnvironmentAction::TurnOnMachine)));
}

bool UEnemyStateMachineComponent::IsEnvironmentTargetStillValid() const
{
	const AActor* Target = ActiveIntent.InteractTarget.Get();
	if (!IsValid(Target) || EnemyEnvironment::IsBlocked(Target)) { return false; }
	if (FVector::Dist(Target->GetActorLocation(), EnvironmentTargetStart) > GetStrategySettings().EnvironmentTargetMoveTolerance)
	{
		return false;
	}
	// On the way it goes by the state it remembers; the scan corrects that as soon as the panel is in view.
	const FEnemyKnownObject* Known = EnvironmentPhase == EnemyEnvironmentPhase::Approach && IsMachineAction() && MemoryComponent ? MemoryComponent->FindKnownObject(Target) : nullptr;
	if (Known)
	{
		return Known->MachineState == (GetEnvironmentAction() == EEnemyEnvironmentAction::TurnOnMachine ? EPowerSwitchState::Off : EPowerSwitchState::On);
	}
	TArray<FEnemyEnvironmentOffer> Offers;
	EnemyEnvironment::QueryOffers(const_cast<AActor*>(Target), Enemy, Offers);
	const EEnemyEnvironmentAction Action = GetEnvironmentAction();
	return Offers.ContainsByPredicate([Action](const FEnemyEnvironmentOffer& Offer) { return Offer.Action == Action; });
}

void UEnemyStateMachineComponent::EnterInteractEnvironment()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	StrategyStateStartTime = Now;
	EnvironmentPhase = EnemyEnvironmentPhase::Approach;
	EnvironmentPhaseStartTime = Now;
	MachinePressedAt = -1.f;
	bEnvironmentCommitted = false;
	bStrategicMoveFailed = false;
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
	EnsureMoveDelegateBound();

	if (const AActor* Target = ActiveIntent.InteractTarget.Get())
	{
		EnvironmentTargetStart = Target->GetActorLocation();
	}
	if (ActiveIntent.bHasGoal && (IsMachineAction() ? !IsAtMachinePanel() : !HasStrategicArrived(ActiveIntent.GoalLocation, 120.f)))
	{
		IssueStrategicMove(ActiveIntent.GoalLocation, IsMachineAction() ? 10.f : 60.f);
	}
}

void UEnemyStateMachineComponent::ExitInteractEnvironment()
{
	bEnvironmentCommitted = false;
	EnvironmentPhase = EnemyEnvironmentPhase::Approach;
	StrategicMoveRequestID = FAIRequestID::InvalidRequest;
}

void UEnemyStateMachineComponent::UpdateInteractEnvironment(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }
	if (!ActiveIntent.IsValid())
	{
		bEnvironmentCommitted = false;
		Task_StopMovement();
		return;
	}

	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const float Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = Now - EnvironmentPhaseStartTime;
	AActor* Target = ActiveIntent.InteractTarget.Get();
	const bool bMachine = IsMachineAction();

	auto Finish = [this](EEnemyPlanResult Result)
	{
		bEnvironmentCommitted = false;
		Task_StopMovement();
		FinishActivePlan(Result);
	};

	switch (EnvironmentPhase)
	{
	case EnemyEnvironmentPhase::Approach:
		// Before the commit a close player still wins (forced engage).
		if (CheckStrategyForcedEngage()) { return; }
		// Not with the player in view.
		if (bMachine && bTargetCurrentlyVisible && HasTarget())
		{
			Finish(EEnemyPlanResult::Interrupted);
			return;
		}
		if (!IsEnvironmentTargetStillValid())
		{
			Finish(EEnemyPlanResult::InvalidGoal);
			return;
		}
		if (bMachine ? IsAtMachinePanel() : HasStrategicArrived(ActiveIntent.GoalLocation, 120.f))
		{
			Task_StopMovement();
			EnvironmentPhase = EnemyEnvironmentPhase::Telegraph;
			EnvironmentPhaseStartTime = Now;
			bEnvironmentCommitted = true;
			// The warning is a real sound at the Enemy (animation is editor work).
			// A machine is switched in secret: its button and its motor are heard instead.
			if (EnemyAudioComponent && !bMachine) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
			return;
		}
		if (bStrategicMoveFailed)
		{
			Finish(EEnemyPlanResult::Unreachable);
			return;
		}
		if (Elapsed >= (bMachine ? Settings.Machines.ApproachTimeout : Settings.EnvironmentApproachTimeout))
		{
			Finish(EEnemyPlanResult::Timeout);
			return;
		}
		if (IsValid(AIController) && !AIController->IsFollowingAPath() && Now - LastStrategicMoveTime > 1.f)
		{
			IssueStrategicMove(ActiveIntent.GoalLocation, bMachine ? 10.f : 60.f);
		}
		break;

	case EnemyEnvironmentPhase::Telegraph:
		if (Target) { RotateToTargetDirection(DeltaTime, Target->GetActorLocation()); }
		if (Elapsed < Settings.EnvironmentTelegraphSeconds) { return; }
		if (bMachine && !IsFacingPanel(Target) && Elapsed < Settings.EnvironmentTelegraphSeconds + 1.5f) { return; }
		// The object may have changed during the warning: cancel instead of forcing it (E01).
		if (!IsEnvironmentTargetStillValid() ||
			!EnemyEnvironment::TryExecute(Target, Enemy, ActiveIntent.PlanId, GetEnvironmentAction()))
		{
			Finish(EEnemyPlanResult::Blocked);
			return;
		}
		if (MemoryComponent)
		{
			// Its own change is no clue about the player.
			MemoryComponent->NoteObjectChangedBySelf(Target, Now + 5.f);
			if (bMachine) { MemoryComponent->NoteObjectSeen(Target, GetTacticalSubsystem() ? GetTacticalSubsystem()->FindNodeAt(Target->GetActorLocation()) : NAME_None, Now); }
		}
		MachinePressedAt = Now;
		EnvironmentPhase = EnemyEnvironmentPhase::Confirm;
		EnvironmentPhaseStartTime = Now;
		break;

	default: // Confirm: the real result decides, nothing is rolled back.
		if (Elapsed < Settings.EnvironmentConfirmSeconds) { return; }
		Finish(EnemyEnvironment::IsActionDone(Target, GetEnvironmentAction())
			? EEnemyPlanResult::Succeeded : EEnemyPlanResult::Blocked);
		break;
	}
}
