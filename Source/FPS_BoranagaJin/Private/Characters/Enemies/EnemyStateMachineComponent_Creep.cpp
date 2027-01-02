// Creeps up behind a player who saw the Enemy and turned away (Docs/EnemyAI_Design.md 12.29).
// A plan of its own that runs in the Stalk state: doors, silence and the interruptions of that state stay the same.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Camera/CameraComponent.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "SoundSystem/EnemyAudioComponent.h"

bool UEnemyStateMachineComponent::IsCreeping() const
{
	return CurrentState == EEnemyStateType::Stalk && ActiveIntent.IsValid() && ActiveIntent.Strategy == EEnemyStrategy::Creep;
}

void UEnemyStateMachineComponent::UpdateGaze(float DeltaTime)
{
	if (!IsStrategicModeActive() || !GetWorld() || !Enemy) { return; }
	const ACharacterPlayer* Player = bTargetCurrentlyVisible ? Cast<ACharacterPlayer>(TargetActor) : nullptr;
	const UCameraComponent* Camera = Player && !Player->IsDead() ? Player->GetCameraComponent() : nullptr;
	if (!Camera)
	{
		Gaze.Lose();
		return;
	}
	// From above only: looking at the floor is not turning away.
	const float ToEnemy = (Enemy->GetActorLocation() - Camera->GetComponentLocation()).Rotation().Yaw;
	Gaze.Update(FMath::Abs(FMath::FindDeltaAngleDegrees(static_cast<float>(Camera->GetComponentRotation().Yaw), ToEnemy)), DeltaTime, GetWorld()->GetTimeSeconds(), GetStrategySettings());
}

bool UEnemyStateMachineComponent::TryStartCreep()
{
	if (!DecisionComponent || !bTargetCurrentlyVisible || !HasTarget() || IsOpeningDoor() || IsCreeping()) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (!Gaze.HasTurnedAway(Now, GetStrategySettings()) || Now - LastDamageTakenTime <= ForcedEngageAfterDamageWindow || !DecisionComponent->StartCreep()) { return false; }
	Gaze.ForgetContact();
	return true;
}

void UEnemyStateMachineComponent::SetCreepPhase(EEnemyCreepPhase Phase)
{
	CreepPhase = Phase;
	CreepPhaseStartTime = GetWorld()->GetTimeSeconds();
	bCreepReacted = false;
	bHasStalkGoal = false;
	bStrategicMoveFailed = false;
	if (Phase == EEnemyCreepPhase::Freeze || Phase == EEnemyCreepPhase::Hide) { Task_StopMovement(); }
}

void UEnemyStateMachineComponent::UpdateCreep(float DeltaTime)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bVisible = bTargetCurrentlyVisible && HasTarget();
	const float Distance = bVisible ? FVector::Dist2D(Enemy->GetActorLocation(), TargetActor->GetActorLocation()) : 0.f;
	if (bVisible)
	{
		StrategyLastSeenTime = Now;
		LastSeenTargetLocation = TargetActor->GetActorLocation();
		bHasLastSeenTargetLocation = true;
	}

	if (Now - LastDamageTakenTime <= ForcedEngageAfterDamageWindow)
	{
		if (!CheckStrategyForcedEngage()) { FinishActivePlan(EEnemyPlanResult::Interrupted); }
		return;
	}

	const auto Warn = [&]
	{
		AmbushAlertStartTime = Now;
		if (EnemyAudioComponent) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
	};
	// Close enough: a short readable warning, then the real attack path.
	if (AmbushAlertStartTime < 0.f && bVisible && IsTargetInAttackRange()) { Warn(); }
	if (AmbushAlertStartTime >= 0.f && !bVisible) { AmbushAlertStartTime = -1.f; }
	if (AmbushAlertStartTime >= 0.f)
	{
		RotateToTarget(DeltaTime);
		if (Now - AmbushAlertStartTime < Settings.AmbushAlertDelay) { return; }
		FinishActivePlan(EEnemyPlanResult::Succeeded);
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	// The time behind cover does not count.
	if (CreepPhase == EEnemyCreepPhase::ToCover || CreepPhase == EEnemyCreepPhase::Hide) { StrategyStateStartTime += DeltaTime; }
	if (Now - StrategyStateStartTime >= StrategyStateDuration || Distance > Settings.CreepMaxDistance)
	{
		FinishActivePlan(EEnemyPlanResult::Timeout);
		return;
	}

	const auto TryHide = [&]
	{
		FVector Cover;
		if (CreepHideCount >= Settings.CreepMaxHides || !FindCreepCover(Cover)) { return false; }
		SetCreepPhase(EEnemyCreepPhase::ToCover);
		// The usual strategic move stops half a metre short, with a shoulder still in view.
		CancelDoorOpen();
		StrategicMoveRequestID = FAIRequestID::InvalidRequest;
		LastStrategicGoal = Cover;
		LastStrategicAcceptance = 20.f;
		if (!IsValid(AIController) || !AIController->MoveToExactLocationPoint(Cover, 10.f))
		{
			SetCreepPhase(EEnemyCreepPhase::Freeze);
			bCreepReacted = true;
			return false;
		}
		++CreepHideCount;
		return true;
	};

	const float PhaseTime = Now - CreepPhaseStartTime;
	switch (CreepPhase)
	{
	case EEnemyCreepPhase::Approach:
		if (bVisible && Gaze.bWatched)
		{
			SetCreepPhase(EEnemyCreepPhase::Freeze);
			RotateToTarget(DeltaTime);
			return;
		}
		UpdateCreepMove(bVisible, Now);
		return;

	case EEnemyCreepPhase::Freeze:
		if (!bVisible || !Gaze.bWatched)
		{
			SetCreepPhase(EEnemyCreepPhase::Approach);
			return;
		}
		// A dodge of the aim starts the last move again.
		if (IsValid(AIController) && AIController->IsFollowingAPath()) { Task_StopMovement(); }
		RotateToTarget(DeltaTime);
		if (Gaze.StaredSeconds >= Settings.CreepCaughtSeconds)
		{
			if (Distance <= DirectChaseOverrideDistance && !IsKnownPlayerInLight()) { Warn(); }
			else if (!TryHide()) { FinishActivePlan(EEnemyPlanResult::Exposed); }
			return;
		}
		if (!bCreepReacted && Gaze.WatchedSeconds >= Settings.CreepReactSeconds)
		{
			bCreepReacted = true;
			if (WantsCreepCover(Distance)) { TryHide(); }
		}
		return;

	case EEnemyCreepPhase::ToCover:
		if (FVector::Dist2D(Enemy->GetActorLocation(), LastStrategicGoal) <= 25.f ||
			(IsValid(AIController) && !AIController->IsFollowingAPath() && HasStrategicArrived(LastStrategicGoal, 20.f)))
		{
			SetCreepPhase(EEnemyCreepPhase::Hide);
			CreepHideDuration = FMath::FRandRange(Settings.CreepHideMinSeconds, Settings.CreepHideMaxSeconds);
		}
		else if (bStrategicMoveFailed || PhaseTime >= 5.f) { SetCreepPhase(EEnemyCreepPhase::Approach); }
		return;

	case EEnemyCreepPhase::Hide:
		RotateToTargetDirection(DeltaTime, LastSeenTargetLocation);
		// Found behind the cover. Sight needs a moment to notice that it is blocked.
		if (bVisible && PhaseTime >= 0.5f)
		{
			if (Distance <= DirectChaseOverrideDistance && !IsKnownPlayerInLight()) { Warn(); }
			else { SetCreepPhase(EEnemyCreepPhase::Approach); }
		}
		else if (PhaseTime >= CreepHideDuration) { SetCreepPhase(EEnemyCreepPhase::Approach); }
		return;
	}
}

void UEnemyStateMachineComponent::UpdateCreepMove(bool bVisible, float Now)
{
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const FVector Goal = bVisible ? GetCreepGoal() : LastSeenTargetLocation;
	const bool bArrived = bHasStalkGoal && HasStrategicArrived(StalkGoal, 20.f);
	if (!bVisible && bArrived)
	{
		// Nobody here any more: Decision goes on from the memory.
		FinishActivePlan(EEnemyPlanResult::Succeeded);
		return;
	}
	if (bStrategicMoveFailed)
	{
		FinishActivePlan(EEnemyPlanResult::Unreachable);
		return;
	}
	if (!bHasStalkGoal || (Now - LastStrategicMoveTime >= Settings.CreepRepathInterval && FVector::Dist2D(Goal, StalkGoal) > 50.f))
	{
		StalkGoal = Goal;
		bHasStalkGoal = IssueStrategicMove(Goal, 20.f);
	}
}

FVector UEnemyStateMachineComponent::GetCreepGoal() const
{
	const FVector Location = TargetActor->GetActorLocation();
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	const UCameraComponent* Camera = Player ? Player->GetCameraComponent() : nullptr;
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation Feet;
	if (!Camera || !Navigation || !Navigation->ProjectPointToNavigation(Location, Feet, FVector(60.f, 60.f, 300.f))) { return Location; }

	// Right behind the player, but not through a wall at the back.
	const FVector Back = Feet.Location - FRotator(0.f, Camera->GetComponentRotation().Yaw, 0.f).Vector() * 100.f;
	FVector Hit;
	return UNavigationSystemV1::NavigationRaycast(GetWorld(), Feet.Location, Back, Hit) ? Feet.Location : Back;
}

bool UEnemyStateMachineComponent::WantsCreepCover(float Distance) const
{
	// Close to the player it stands its ground.
	if (Distance <= DirectChaseOverrideDistance) { return false; }
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	bool bDownSights = false;
	return Distance >= Settings.CreepHideDistance || IsAimedAtByPlayer(bDownSights) ||
		(HealthComponent && HealthComponent->GetCurrentHealth() <= HealthComponent->GetMaxHealth() * Settings.CreepHideHealth);
}

bool UEnemyStateMachineComponent::FindCreepCover(FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	if (!Navigation || !Capsule || !Player || !Player->GetCameraComponent()) { return false; }

	const FVector Eyes = Player->GetCameraComponent()->GetComponentLocation();
	const FVector Feet = Enemy->GetNavAgentLocation();
	const float MaxPath = GetStrategySettings().CreepHideMaxPath;
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();

	TArray<FVector> Covers;
	for (const float Share : { 0.25f, 0.5f, 0.75f, 1.f })
	{
		for (int32 Index = 0; Index < 16; ++Index)
		{
			FNavLocation Candidate;
			const FVector Wanted = Feet + FRotator(0.f, 22.5f * Index, 0.f).Vector() * MaxPath * Share;
			if (!Navigation->ProjectPointToNavigation(Wanted, Candidate, FVector(40.f, 40.f, 150.f)) ||
				FVector::Dist2D(Candidate.Location, Eyes) <= DirectChaseOverrideDistance || IsLightAvoidedAt(Candidate.Location)) { continue; }
			// The whole body: middle, head and both sides.
			const FVector Body = Candidate.Location + FVector(0.f, 0.f, HalfHeight);
			const FVector ToSide = FVector::CrossProduct(FVector::UpVector, (Body - Eyes).GetSafeNormal2D()) * Radius;
			if (IsHiddenFromAim(Eyes, Body) && IsHiddenFromAim(Eyes, Body + FVector(0.f, 0.f, HalfHeight * 0.8f)) &&
				IsHiddenFromAim(Eyes, Body + ToSide) && IsHiddenFromAim(Eyes, Body - ToSide)) { Covers.Add(Candidate.Location); }
		}
	}
	Covers.Sort([&Feet](const FVector& A, const FVector& B) { return FVector::DistSquared(A, Feet) < FVector::DistSquared(B, Feet); });
	for (int32 Index = 0; Index < FMath::Min(Covers.Num(), 8); ++Index)
	{
		const FNavPathSharedPtr Path = FindCompletePath(Covers[Index]);
		if (!Path.IsValid() || Path->GetLength() > MaxPath || IsClosedDoorOnPath(*Path, false) || IsFireOnPath(*Path) || IsLightOnPath(*Path)) { continue; }
		OutLocation = Covers[Index];
		return true;
	}
	return false;
}

FString UEnemyStateMachineComponent::DescribeCreep() const
{
	const TCHAR* const Names[] = { TEXT("approach"), TEXT("freeze"), TEXT("to cover"), TEXT("behind cover") };
	return IsCreeping() ? FString(Names[static_cast<int32>(CreepPhase)]) : FString();
}
