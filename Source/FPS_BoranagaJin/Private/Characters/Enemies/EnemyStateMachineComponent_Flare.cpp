// Reaction to the light of a flare (Docs/EnemyAI_Design.md 12.22). Leaves the light (EvadeImpact), waits in front of a light
// that blocks the way, and fights when it is cornered. Detours come from the cost of UNavArea_FlareLight.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimInstance.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"
#include "Items/Weapons/ThrowableWeapon/FlareSubsystem.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"

bool UEnemyStateMachineComponent::IsIgnoringLight() const
{
	return !bAvoidFlareLight || !GetWorld() || GetWorld()->GetTimeSeconds() < IgnoreLightUntil;
}

const UFlareSubsystem* UEnemyStateMachineComponent::GetAvoidedFlares() const
{
	const UFlareSubsystem* Flares = IsIgnoringLight() ? nullptr : GetWorld()->GetSubsystem<UFlareSubsystem>();
	return Flares && Flares->HasFlares() ? Flares : nullptr;
}

bool UEnemyStateMachineComponent::IsLightAvoidedAt(const FVector& FloorPoint) const
{
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	return Flares && Flares->IsLitAt(FloorPoint);
}

bool UEnemyStateMachineComponent::IsLightOnPath(const FNavigationPath& Path) const
{
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	return Flares && Flares->IsLightAhead(Path, 1, Enemy->GetNavAgentLocation(), BIG_NUMBER);
}

bool UEnemyStateMachineComponent::IsKnownPlayerInLight() const
{
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	if (!Flares) { return false; }
	FVector Location;
	if (bTargetCurrentlyVisible && HasTarget()) { Location = TargetActor->GetActorLocation(); }
	else if (HasPriorityPlayerPositionMemory() && bHasLastSeenTargetLocation) { Location = LastSeenTargetLocation; }
	else { return false; }
	// Both are the middle of the body.
	const ACharacter* Player = Cast<ACharacter>(TargetActor);
	Location.Z -= Player ? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.f;
	return Flares->IsLitAt(Location);
}

bool UEnemyStateMachineComponent::UpdateFlareLight(float DeltaTime)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead) { return false; }
	if (bEvadingLight && CurrentState != EEnemyStateType::EvadeImpact) { bEvadingLight = false; }
	if (bEvadingFire)
	{
		// Fire is worse. The way out of it may lead through the light.
		bWaitingForLight = false;
		return false;
	}

	KeepThinkingAboutLight();
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	if (!Flares || !Flares->IsLitAt(Enemy->GetNavAgentLocation(), bEvadingLight ? LightLeaveMargin : 0.f))
	{
		LightCorneredSince = -1.f;
		if (bEvadingLight) { FinishLightEvasion(); }
		return UpdateLightWait(DeltaTime);
	}

	bWaitingForLight = false;
	// Flee already looks for a dark place.
	if (CurrentState == EEnemyStateType::Flee) { return false; }
	if (CurrentState == EEnemyStateType::Hide || CurrentState == EEnemyStateType::Recover)
	{
		RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::LightHazard, EEnemyTransitionPriority::Survival);
		return false;
	}
	// An attack that has begun is carried out.
	const UAnimInstance* Anim = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
	if (!bEvadingLight && Anim && Enemy->AttackMontage && Anim->Montage_IsPlaying(Enemy->AttackMontage)) { return false; }

	if (!bEvadingLight) { BeginLightEvasion(); }
	if (!bEvadingLight || bHasImpactEvadeLocation)
	{
		LightCorneredSince = -1.f;
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (LightCorneredSince < 0.f) { LightCorneredSince = Now; }
	if (Now - LightCorneredSince >= LightCorneredTime)
	{
		UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Cornered by a flare"), *GetNameSafe(Enemy));
		LightCorneredSince = -1.f;
		IgnoreLightUntil = Now + LightIgnoreDuration;
		FinishLightEvasion();
	}
	return false;
}

void UEnemyStateMachineComponent::BeginLightEvasion()
{
	bEvadingLight = true;
	if (CurrentState != EEnemyStateType::EvadeImpact)
	{
		StateBeforeImpactEvade = CurrentState;
		if (!RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::LightHazard, EEnemyTransitionPriority::Survival)) { bEvadingLight = false; }
		return;
	}
	// Already running from an impact: only the goal changes.
	bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
	MoveToImpactEvadeLocation();
}

void UEnemyStateMachineComponent::FinishLightEvasion()
{
	bEvadingLight = false;
	if (CurrentState != EEnemyStateType::EvadeImpact) { return; }
	FinishImpactEvasion();
	RethinkInFrontOfLight();
}

void UEnemyStateMachineComponent::RethinkInFrontOfLight()
{
	// A player it still knows about is like one it has just seen: Decision chooses, and Chase is not on the list.
	if (IsStrategicModeActive() && DecisionComponent) { HandleSightAcquired(EEnemyTransitionReason::LightHazard); }
}

void UEnemyStateMachineComponent::KeepThinkingAboutLight()
{
	// Without DirectEngage every strategy can be on cooldown. The Enemy would then stand around with the player in sight,
	// because nothing reports a player that never got out of sight.
	const float Now = GetWorld()->GetTimeSeconds();
	if (!IsStrategicModeActive() || !DecisionComponent || !bTargetCurrentlyVisible || !HasTarget() || Now - LastLightThoughtAt < 1.f) { return; }
	LastLightThoughtAt = Now;
	if (IsKnownPlayerInLight()) { LightThoughtUntil = Now + 3.f; }
	const bool bPassive = CurrentState == EEnemyStateType::Idle || CurrentState == EEnemyStateType::Patrol ||
		CurrentState == EEnemyStateType::Investigate || CurrentState == EEnemyStateType::Search;
	if (bPassive && Now < LightThoughtUntil && !bSightDecisionPending) { HandleSightAcquired(EEnemyTransitionReason::LightHazard); }
}

bool UEnemyStateMachineComponent::FindLightExit(FVector& OutLocation) const
{
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	const FVector Feet = Enemy->GetNavAgentLocation();
	const UFlareBurnComponent* Flare = Flares ? Flares->FindFlareAt(Feet, LightLeaveMargin) : nullptr;
	if (!Flare || !Navigation) { return false; }

	const FVector Source = Flare->GetFlameLocation();
	// Past the player who holds the flare is no way out.
	const float Closest = FMath::Max(0.f, static_cast<float>(FVector::Dist2D(Feet, Source)) - 75.f);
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
				Flares->IsLitAt(Candidate.Location, LightLeaveMargin + 20.f)) { continue; }
			const FNavPathSharedPtr Path = FindCompletePath(Candidate.Location);
			if (!Path.IsValid() || Path->GetLength() >= Best || IsClosedDoorOnPath(*Path, false) || IsFireOnPath(*Path)) { continue; }
			bool bPassesFlare = false;
			const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
			for (int32 Leg = 1; Leg < Points.Num() && !bPassesFlare; ++Leg)
			{
				bPassesFlare = FMath::PointDistToSegment(FVector(Source.X, Source.Y, 0.f), FVector(Points[Leg - 1].Location.X, Points[Leg - 1].Location.Y, 0.f),
					FVector(Points[Leg].Location.X, Points[Leg].Location.Y, 0.f)) < Closest;
			}
			if (bPassesFlare) { continue; }
			Best = Path->GetLength();
			OutLocation = Candidate.Location;
		}
	}
	return Best < BIG_NUMBER;
}

bool UEnemyStateMachineComponent::UpdateLightWait(float DeltaTime)
{
	const UFlareSubsystem* Flares = GetAvoidedFlares();
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bCanHit = bTargetCurrentlyVisible && IsTargetInAttackRange();

	if (bWaitingForLight)
	{
		// Noise, sight and damage may have changed the state, and a new state asks for its own move.
		if (CurrentState != LightWaitState) { bWaitingForLight = false; return false; }
		if (LightWaitGoalActor.IsValid()) { LightWaitGoal = LightWaitGoalActor->GetActorLocation(); }
		bool bFree = bCanHit || !Flares;
		if (!bFree && Now - LastLightCheckAt >= 0.5f)
		{
			LastLightCheckAt = Now;
			const FNavPathSharedPtr Path = FindCompletePath(LightWaitGoal);
			// A little further than the distance it stops at, or it would stop again at once.
			bFree = !Path.IsValid() || !Flares->IsLightAhead(*Path, 1, Enemy->GetNavAgentLocation(), LightStopDistance + 60.f);
		}
		if (bFree)
		{
			bWaitingForLight = false;
			ResumeStateAfterPause(Now - LightWaitStartedAt, true);
			return false;
		}
		if (IsStrategicModeActive() && DecisionComponent && Now - LightWaitStartedAt >= LightWaitLimit)
		{
			// Watches from the dark, or takes another way round.
			bWaitingForLight = false;
			FinishActivePlan(EEnemyPlanResult::Blocked);
			ReturnToPassiveBehavior(EEnemyTransitionReason::LightHazard);
			RethinkInFrontOfLight();
			return false;
		}
		RotateToTargetDirection(DeltaTime, LightWaitGoal);
		return true;
	}

	if (!Flares || bCanHit || IsOpeningDoor() || Now - LastLightCheckAt < 0.1f || !IsValid(AIController) || !AIController->IsFollowingAPath()) { return false; }
	LastLightCheckAt = Now;
	const UPathFollowingComponent* PathFollowing = AIController->GetPathFollowingComponent();
	const FNavPathSharedPtr Path = PathFollowing ? PathFollowing->GetPath() : nullptr;
	if (!Path.IsValid() || Path->GetPathPoints().IsEmpty() ||
		!Flares->IsLightAhead(*Path, FMath::Max(1, static_cast<int32>(PathFollowing->GetNextPathIndex())), Enemy->GetNavAgentLocation(), LightStopDistance)) { return false; }

	if (CurrentState == EEnemyStateType::Flee)
	{
		// Never wait while fleeing: hide somewhere else.
		RejectedHideLocations.Add(HideLocation);
		if (!SelectNextHideLocation()) { EndFleeWithoutCover(TEXT("light on the way")); }
		return false;
	}
	if (CurrentState == EEnemyStateType::EvadeImpact)
	{
		Task_StopMovement();
		bHasImpactEvadeLocation = false; // UpdateEvadeImpact looks for another place.
		LastImpactRepathTime = Now;
		return false;
	}

	bWaitingForLight = true;
	LightWaitState = CurrentState;
	LightWaitStartedAt = Now;
	LightWaitGoalActor = const_cast<AActor*>(Path->GetGoalActor());
	LightWaitGoal = Path->GetPathPoints().Last().Location;
	Task_StopMovement();
	return true;
}
