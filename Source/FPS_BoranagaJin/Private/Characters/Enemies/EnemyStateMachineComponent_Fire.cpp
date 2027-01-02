// Reaction to fire (Docs/EnemyAI_Design.md 12.19). Leaves a fire at once (EvadeImpact), flees while its body burns,
// and waits in front of a fire that blocks the way. Detours come from the cost of UNavArea_Fire.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/BurnStatusComponent.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/FireAreaComponent.h"

namespace
{
	/** The body counts as in the fire a little before it burns. Less than the NavMesh keeps clear of the flames. */
	constexpr float FireMargin = 20.f;
}

void UEnemyStateMachineComponent::NotifyCaughtFire(AActor* Fire)
{
	bFleeFromFire = true;
	StartleOffLadder();
}

bool UEnemyStateMachineComponent::IsFireOnPath(const FNavigationPath& Path) const
{
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	return Fires && Fires->HasFires() && Fires->IsFireAhead(Path, 1, Enemy->GetNavAgentLocation(), BIG_NUMBER, FireMargin);
}

bool UEnemyStateMachineComponent::UpdateFireHazard(float DeltaTime)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead) { return false; }
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const bool bInFire = Fires && Fires->FindFireAt(Enemy->GetNavAgentLocation(), FireMargin);
	if (bEvadingFire && CurrentState != EEnemyStateType::EvadeImpact) { bEvadingFire = false; }
	if (bInFire)
	{
		bWaitingForFire = false;
		if (!bEvadingFire) { BeginFireEvasion(); }
		return false;
	}
	if (bEvadingFire || bFleeFromFire) { FinishFireEvasion(); }
	return !bGasPanicking && UpdateFireWait(DeltaTime);
}

void UEnemyStateMachineComponent::BeginFireEvasion()
{
	bEvadingFire = true;
	if (CurrentState != EEnemyStateType::EvadeImpact)
	{
		StateBeforeImpactEvade = CurrentState;
		if (!RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::FireHazard, EEnemyTransitionPriority::Emergency)) { bEvadingFire = false; }
		return;
	}
	// Already running from an impact: only the goal changes.
	bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
	MoveToImpactEvadeLocation();
}

void UEnemyStateMachineComponent::FinishFireEvasion()
{
	bEvadingFire = false;
	const bool bFlee = bFleeFromFire;
	bFleeFromFire = false;
	const UBurnStatusComponent* Burn = Enemy->GetBurnStatusComponent();
	if (bFlee && Burn && Burn->IsBurning())
	{
		// Refused for a while after a flight that found no cover: then it goes on outside the fire.
		AActor* Fire = Burn->GetFire();
		BeginFlee(Fire);
		if (CurrentState == EEnemyStateType::Flee && StateBeforeFlee == EEnemyStateType::EvadeImpact) { StateBeforeFlee = StateBeforeImpactEvade; }
	}
	if (CurrentState == EEnemyStateType::EvadeImpact) { FinishImpactEvasion(); }
}

bool UEnemyStateMachineComponent::FindFireExit(FVector& OutLocation) const
{
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Fires || !Navigation) { return false; }

	const FVector Feet = Enemy->GetNavAgentLocation();
	float Best = BIG_NUMBER;
	for (float Distance = 100.f; Distance <= 900.f; Distance += 100.f)
	{
		// A way out that is this close cannot be beaten by the next ring.
		if (Best <= Distance) { break; }
		for (int32 Index = 0; Index < 12; ++Index)
		{
			FNavLocation Candidate;
			const FVector Point = Feet + FVector(FVector2D(1.0, 0.0).GetRotated(30.0 * Index) * Distance, 0.f);
			if (!Navigation->ProjectPointToNavigation(Point, Candidate, FVector(40.f, 40.f, 150.f)) ||
				Fires->FindFireAt(Candidate.Location, FireMargin + 40.f)) { continue; }
			const FNavPathSharedPtr Path = FindCompletePath(Candidate.Location);
			if (!Path.IsValid() || IsClosedDoorOnPath(*Path, false) || Path->GetLength() >= Best) { continue; }
			Best = Path->GetLength();
			OutLocation = Candidate.Location;
		}
	}
	return Best < BIG_NUMBER;
}

bool UEnemyStateMachineComponent::UpdateFireWait(float DeltaTime)
{
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bCanHit = bTargetCurrentlyVisible && IsTargetInAttackRange();

	if (bWaitingForFire)
	{
		// Noise, sight and damage may have changed the state, and a new state asks for its own move.
		if (CurrentState != FireWaitState) { bWaitingForFire = false; return false; }
		if (FireWaitGoalActor.IsValid()) { FireWaitGoal = FireWaitGoalActor->GetActorLocation(); }
		bool bFree = bCanHit || !Fires || !Fires->HasFires();
		if (!bFree && Now - LastFireCheckAt >= 0.5f)
		{
			LastFireCheckAt = Now;
			const FNavPathSharedPtr Path = FindCompletePath(FireWaitGoal);
			// A little further than the distance it stops at, or it would stop again at once.
			bFree = !Path.IsValid() || !Fires->IsFireAhead(*Path, 1, Enemy->GetNavAgentLocation(), FireStopDistance + 60.f, FireMargin);
		}
		if (bFree)
		{
			bWaitingForFire = false;
			ResumeStateAfterPause(Now - FireWaitStartedAt, true);
			return false;
		}
		RotateToTargetDirection(DeltaTime, FireWaitGoal);
		return true;
	}

	if (!Fires || !Fires->HasFires() || bCanHit || IsOpeningDoor() || Now - LastFireCheckAt < 0.1f || !IsValid(AIController) || !AIController->IsFollowingAPath()) { return false; }
	LastFireCheckAt = Now;
	const UPathFollowingComponent* PathFollowing = AIController->GetPathFollowingComponent();
	const FNavPathSharedPtr Path = PathFollowing ? PathFollowing->GetPath() : nullptr;
	if (!Path.IsValid() || Path->GetPathPoints().IsEmpty() ||
		!Fires->IsFireAhead(*Path, FMath::Max(1, static_cast<int32>(PathFollowing->GetNextPathIndex())), Enemy->GetNavAgentLocation(), FireStopDistance, FireMargin)) { return false; }

	if (CurrentState == EEnemyStateType::Flee)
	{
		// Never wait while fleeing: hide somewhere else.
		RejectedHideLocations.Add(HideLocation);
		if (!SelectNextHideLocation()) { EndFleeWithoutCover(TEXT("fire on the way")); }
		return false;
	}
	if (CurrentState == EEnemyStateType::EvadeImpact)
	{
		Task_StopMovement();
		bHasImpactEvadeLocation = false; // UpdateEvadeImpact looks for another place.
		LastImpactRepathTime = Now;
		return false;
	}

	bWaitingForFire = true;
	FireWaitState = CurrentState;
	FireWaitStartedAt = Now;
	FireWaitGoalActor = const_cast<AActor*>(Path->GetGoalActor());
	FireWaitGoal = Path->GetPathPoints().Last().Location;
	Task_StopMovement();
	return true;
}
