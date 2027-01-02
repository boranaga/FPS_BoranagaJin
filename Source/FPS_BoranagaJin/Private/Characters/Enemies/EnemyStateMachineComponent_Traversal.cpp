// Ladders on the way of a state (Docs/EnemyTraversal_Design.md). Not a state: the current one pauses, like while opening a door.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"
#include "Characters/Enemies/Traversal/TraversalLinkComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Objects/DestructibleLadder.h"
#include "TimerManager.h"

namespace
{
	/** The chased player is on a ladder this close: the Enemy deals with the ladder and not only with the floor below. The chase itself stops about 200 cm away. */
	constexpr float PursuitReach = 300.f;
	/** It starts to climb from here. */
	constexpr float FootDistance = 90.f;
	constexpr float FootTolerance = 60.f;
	/** It waits here while the player is on the ladder. Two bodies side by side would touch, and the player could not climb on. */
	constexpr float WaitDistance = 150.f;
	constexpr float WaitTolerance = 20.f;
	/** Stops this far from a ladder that another Enemy uses, so that they do not stand in each other's way. */
	constexpr float QueueDistance = 220.f;
	/** Free height above its head before it climbs behind the player. */
	constexpr float FollowClearance = 25.f;
	constexpr float MaximumFallTime = 5.f;
	/** An old impact is no reason to dodge any more. */
	constexpr float ImpactRelevance = 1.5f;

	float GetFeetHeight(ACharacterPlayer& Player)
	{
		return Player.GetActorLocation().Z - Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	float GetHeadHeight(const AEnemyBase& Enemy)
	{
		return Enemy.GetActorLocation().Z + Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}

	bool IsOn(ACharacterPlayer* Player, const ADestructibleLadder* Ladder)
	{
		const UPlayerMovementComponent* Movement = IsValid(Player) && !Player->IsDead() ? Player->GetPlayerMovementComponent() : nullptr;
		return Movement && Movement->IsOnLadder() && Movement->GetLadder() == Ladder;
	}
}

EEnemyLadderPursuit UEnemyStateMachineComponent::GetLadderPursuit() const
{
	const int32 Forced = EnemyAIConsole::GetLadderPursuitOverride();
	return Forced < 0 ? Traversal.LadderPursuit : Forced == 0 ? EEnemyLadderPursuit::WaitForPlayer : EEnemyLadderPursuit::FollowAndAttack;
}

bool UEnemyStateMachineComponent::CanClimbInState(EEnemyStateType State)
{
	switch (State)
	{
	case EEnemyStateType::Patrol:
	case EEnemyStateType::Investigate:
	case EEnemyStateType::Search:
	case EEnemyStateType::TrackBlood:
	case EEnemyStateType::Chase:
	case EEnemyStateType::Stalk:
	case EEnemyStateType::Relocate:
	case EEnemyStateType::Flee:
	case EEnemyStateType::CabinetSearch:
		return true;
	default:
		return false;
	}
}

bool UEnemyStateMachineComponent::CanTraverseNow(const AActor* Way) const
{
	const UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	return Mover && !Mover->IsHanging() && CanClimbInState(CurrentState) && !IsCreeping() && !Enemy->IsDead() && IsValid(Way) && !Mover->IsWayBlocked(Way);
}

bool UEnemyStateMachineComponent::CanUseLadder(const ADestructibleLadder* Ladder) const
{
	return Traversal.bEnableLadder && CanTraverseNow(Ladder) && Ladder->IsClimbable() && Ladder->HasTopExit();
}

bool UEnemyStateMachineComponent::CanUseLink(const AEnemyTraversalLink* Link) const
{
	return CanTraverseNow(Link) && Link->IsUsable() && (Link->GetLinkType() == EEnemyTraversalLinkType::Jump ? Traversal.bEnableJump : Traversal.bEnableMantle);
}

bool UEnemyStateMachineComponent::IsTraversing() const
{
	const UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	// Until the state goes on, not only until the feet are down.
	return bTraversing || (Mover && Mover->IsHanging());
}

bool UEnemyStateMachineComponent::IsSneaking() const
{
	if (!Traversal.bCrouchToSneak || CurrentState != EEnemyStateType::Stalk || bFlashStunned || bGasPanicking || bHitStaggering || bAimDodging) { return false; }
	// Gets up to threaten, and runs to cover upright.
	return AmbushAlertStartTime < 0.f && !(IsCreeping() && CreepPhase == EEnemyCreepPhase::ToCover);
}

ACharacterPlayer* UEnemyStateMachineComponent::FindPlayerOnLadder(const ADestructibleLadder* Ladder) const
{
	if (ACharacterPlayer* Target = Cast<ACharacterPlayer>(TargetActor); IsOn(Target, Ladder)) { return Target; }
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ACharacterPlayer* Player = It->IsValid() ? Cast<ACharacterPlayer>((*It)->GetPawn()) : nullptr;
		if (IsOn(Player, Ladder)) { return Player; }
	}
	return nullptr;
}

bool UEnemyStateMachineComponent::CanSeeClimber(ACharacterPlayer* Player) const
{
	if (!IsValid(Player) || Player != TargetActor || IsFlashBlind() || IsGasBlind()) { return false; }
	if (bTargetCurrentlyVisible) { return true; }
	// It looks up along the ladder. The sight sense only looks straight ahead.
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyLadderSight), false, Enemy);
	Params.AddIgnoredActor(Player);
	Params.AddIgnoredActor(Player->GetPlayerMovementComponent()->GetLadder());
	const FVector Eyes = Enemy->GetActorLocation() + FVector::UpVector * Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.8f;
	return !GetWorld()->LineTraceTestByChannel(Eyes, Player->GetActorLocation(), ECC_Visibility, Params);
}

ADestructibleLadder* UEnemyStateMachineComponent::FindPursuedLadder(bool& bOutUp) const
{
	if ((CurrentState != EEnemyStateType::Chase && CurrentState != EEnemyStateType::Attack) || !HasTarget() || !Traversal.bEnableLadder) { return nullptr; }
	ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	const UPlayerMovementComponent* Movement = IsValid(Player) ? Player->GetPlayerMovementComponent() : nullptr;
	ADestructibleLadder* Ladder = Movement && Movement->IsOnLadder() ? Movement->GetLadder() : nullptr;
	if (!IsValid(Ladder) || !Ladder->IsClimbable() || !Ladder->HasTopExit() || Enemy->GetTraversalComponent()->IsWayBlocked(Ladder)) { return nullptr; }
	const FVector Feet = Ladder->GetLadderTransform().InverseTransformPosition(Enemy->GetNavAgentLocation());
	const float Top = Ladder->GetGeometry().GetTopHeight();
	if (FMath::Abs(Feet.Z) < 60.f && Feet.X < 0.f && FVector2D(Feet.X, Feet.Y).Size() <= PursuitReach) { bOutUp = true; }
	else if (FMath::Abs(Feet.Z - Top) < 60.f && Feet.X > 0.f && FVector2D(Feet.X, Feet.Y).Size() <= PursuitReach) { bOutUp = false; }
	else { return nullptr; }
	return CanSeeClimber(Player) ? Ladder : nullptr;
}

bool UEnemyStateMachineComponent::TryLadderAttack(ACharacterPlayer* Player)
{
	if (!CanAttack() || Player != TargetActor || (StaminaComponent && !StaminaComponent->CanConsume(AttackStaminaCost))) { return false; }
	if (StaminaComponent) { StaminaComponent->ConsumeStamina(AttackStaminaCost); }
	Enemy->GetTraversalComponent()->NotifyAttack();
	Task_AttackTarget();
	return true;
}

// -----------------------------------------------------------------------------
// In front of the ladder. On the floor, so other states and reactions may cut in as usual.
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::UpdateLadderApproach(float DeltaTime)
{
	UEnemyTraversalComponent* Mover = IsValid(Enemy) ? Enemy->GetTraversalComponent() : nullptr;
	if (!Mover || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead) { return false; }

	bool bUp = true;
	AActor* RequestedWay = Mover->TakeRequest(bUp);
	if (AEnemyTraversalLink* Link = Cast<AEnemyTraversalLink>(RequestedWay); Link && !bWaitingAtLadder) { return StartTraversalLink(Link, bUp); }
	if (AEnemyCrawlPassage* Passage = Cast<AEnemyCrawlPassage>(RequestedWay); Passage && !bWaitingAtLadder) { return StartPassage(Passage, bUp); }
	if (!bWaitingAtLadder && UpdatePassagePursuit(DeltaTime)) { return true; }
	ADestructibleLadder* Requested = Cast<ADestructibleLadder>(RequestedWay);
	if (!bWaitingAtLadder)
	{
		ADestructibleLadder* Ladder = Requested;
		if (Requested && !CanUseLadder(Requested))
		{
			// The state changed after the path was made.
			Task_StopMovement();
			ResumeStateAfterPause(0.f, true);
			return false;
		}
		if (!Ladder) { Ladder = FindOccupiedLadderAhead(bUp); }
		if (!Ladder) { Ladder = FindPursuedLadder(bUp); }
		if (!Ladder) { return false; }

		// Nobody walks while attacking.
		if (CurrentState == EEnemyStateType::Attack && !RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::AttackRangeLost, EEnemyTransitionPriority::ForcedCombat)) { return false; }

		bWaitingAtLadder = true;
		LadderToClimb = Ladder;
		bLadderUp = bUp;
		TraversalStartedAt = GetWorld()->GetTimeSeconds();
		LadderWaited = LadderFreeFor = 0.f;
		bLadderHadPlayer = false;
		LadderPlaceX = 0.f;
		LadderPlayerRung = INDEX_NONE;
		if (IsOpeningDoor()) { CancelDoorOpen(); }
		StopAimDodge();
		Task_StopMovement();
		ApplyStateMovementSpeed(0.f, true);
	}
	HoldTargetMemory(DeltaTime);
	return UpdateLadderWait(DeltaTime);
}

bool UEnemyStateMachineComponent::UpdateLadderWait(float DeltaTime)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	ADestructibleLadder* Ladder = LadderToClimb.Get();
	if (!IsValid(Ladder) || !Ladder->IsClimbable() || !Traversal.bEnableLadder)
	{
		EndLadderWait(false);
		return false;
	}

	ACharacterPlayer* Player = FindPlayerOnLadder(Ladder);
	const bool bOccupied = Ladder->GetClimber() && Ladder->GetClimber() != Enemy;
	const bool bPursues = CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Attack;
	if (Player)
	{
		bLadderHadPlayer = true;
		LadderFreeFor = 0.f;
		const int32 Rung = Player->GetPlayerMovementComponent()->GetLadderRung();
		LadderWaited = Rung == LadderPlayerRung ? LadderWaited + DeltaTime : 0.f;
		LadderPlayerRung = Rung;
		if (bPursues && CanSeeClimber(Player))
		{
			LastSeenTargetLocation = Player->GetActorLocation();
			bHasLastSeenTargetLocation = true;
			if (!IsValid(AIController) || !AIController->IsFollowingAPath()) { RotateToTarget(DeltaTime); }
			const float Gap = GetFeetHeight(*Player) - GetHeadHeight(*Enemy);
			const bool bFollows = bLadderUp && Gap >= FollowClearance && !bOccupied && GetLadderPursuit() == EEnemyLadderPursuit::FollowAndAttack;
			// Close enough to reach the feet from below. Above it leaves room for the player to get off.
			const bool bInPlace = bFollows ? GoToLadderPlace(-FootDistance, FootTolerance) : GoToLadderPlace(bLadderUp ? -WaitDistance : WaitDistance, WaitTolerance);
			const bool bInReach = bLadderUp ? Gap <= Traversal.LadderAttackReach && FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation()) <= Enemy->AttackRange
				: IsTargetInAttackRange();
			if (bFollows && bInPlace) { return StartLadderClimb(true); }
			if (bInReach)
			{
				LadderWaited = 0.f;
				TryLadderAttack(Player);
			}
		}
	}
	else if (bOccupied)
	{
		LadderWaited += DeltaTime;
	}
	else if (!bLadderHadPlayer)
	{
		if (GoToLadderPlace(bLadderUp ? -FootDistance : FootDistance, FootTolerance)) { return StartLadderClimb(false); }
		LadderWaited += DeltaTime;
	}
	else
	{
		// The player has got off. At the other end: after it. On this side: the state knows what to do.
		const FTransform Transform = Ladder->GetLadderTransform();
		const FVector Goal = bTargetCurrentlyVisible && HasTarget() ? TargetActor->GetActorLocation() : LastSeenTargetLocation;
		const bool bGoalUp = Transform.InverseTransformPosition(Goal).Z > Ladder->GetGeometry().GetTopHeight() * 0.6f;
		if (!bPursues || bGoalUp != bLadderUp)
		{
			EndLadderWait(false);
			return false;
		}
		LadderFreeFor += DeltaTime;
		const bool bInPlace = GoToLadderPlace(bLadderUp ? -FootDistance : FootDistance, FootTolerance);
		if (LadderFreeFor >= Traversal.LadderFollowDelay && bInPlace) { return StartLadderClimb(false); }
		LadderWaited += DeltaTime;
	}

	if (LadderWaited > Traversal.LadderWaitTime)
	{
		// Looks for another way. A player who hangs there may come off at any time, so it soon looks at the ladder again.
		if (Player) { Mover->BlockWay(Ladder, Traversal.LadderWaitTime); }
		EndLadderWait(!Player);
		return false;
	}
	return true;
}

bool UEnemyStateMachineComponent::GoToLadderPlace(float X, float Tolerance)
{
	const ADestructibleLadder* Ladder = LadderToClimb.Get();
	const FVector Place = Ladder->GetLadderTransform().TransformPosition(FVector(X, 0.0, X < 0.f ? 0.f : Ladder->GetGeometry().GetTopHeight()));
	if (FVector::Dist2D(Place, Enemy->GetActorLocation()) <= Tolerance)
	{
		LadderPlaceX = X;
		return true;
	}
	// Once for each place. What blocks the way is a matter of LadderWaitTime.
	if (IsValid(AIController) && !FMath::IsNearlyEqual(LadderPlaceX, X))
	{
		LadderPlaceX = X;
		AIController->MoveToExactLocationPoint(Place, 15.f);
	}
	return false;
}

ADestructibleLadder* UEnemyStateMachineComponent::FindOccupiedLadderAhead(bool& bOutUp) const
{
	const UPathFollowingComponent* Follower = IsValid(AIController) ? AIController->GetPathFollowingComponent() : nullptr;
	const FNavPathSharedPtr Path = Follower && Follower->GetStatus() == EPathFollowingStatus::Moving ? Follower->GetPath() : nullptr;
	if (!Path.IsValid() || !Path->ContainsAnyCustomLink() || !Path->GetPathPoints().IsValidIndex(Follower->GetNextPathIndex())) { return nullptr; }
	const FNavPathPoint& Next = Path->GetPathPoints()[Follower->GetNextPathIndex()];
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Next.CustomNavLinkId.IsValid() || !Navigation || FVector::Dist2D(Next.Location, Enemy->GetActorLocation()) > QueueDistance) { return nullptr; }
	const INavLinkCustomInterface* Link = Navigation->GetCustomLink(Next.CustomNavLinkId);
	const UTraversalLinkComponent* LadderLink = Link ? Cast<UTraversalLinkComponent>(Link->GetLinkOwner()) : nullptr;
	ADestructibleLadder* Ladder = LadderLink ? Cast<ADestructibleLadder>(LadderLink->GetOwner()) : nullptr;
	if (!Ladder || !Ladder->GetClimber() || Ladder->GetClimber() == Enemy || !CanUseLadder(Ladder)) { return nullptr; }
	bOutUp = Ladder->GetLadderTransform().InverseTransformPosition(Next.Location).Z < Ladder->GetGeometry().GetTopHeight() * 0.5f;
	return Ladder;
}

void UEnemyStateMachineComponent::CancelLadderWait()
{
	if (!bWaitingAtLadder) { return; }
	bWaitingAtLadder = false;
	LadderToClimb.Reset();
	if (GetWorld()) { GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle); }
}

void UEnemyStateMachineComponent::EndLadderWait(bool bBlock)
{
	if (bBlock) { Enemy->GetTraversalComponent()->BlockWay(LadderToClimb.Get()); }
	CancelLadderWait();
	Task_StopMovement();
	ResumeStateAfterPause(GetWorld()->GetTimeSeconds() - TraversalStartedAt, true);
}

bool UEnemyStateMachineComponent::StartTraversalLink(AEnemyTraversalLink* Link, bool bForward)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	if (IsOpeningDoor()) { CancelDoorOpen(); }
	StopAimDodge();
	Task_StopMovement();
	// The state may have changed after the path was made.
	if (!CanUseLink(Link) || !Mover->StartLink(Link, bForward))
	{
		Mover->BlockWay(Link);
		ResumeStateAfterPause(0.f, true);
		return false;
	}
	TraversalStartedAt = GetWorld()->GetTimeSeconds();
	TraversalFallStartedAt = -1.f;
	bTraversing = true;
	bFollowingClimber = false;
	HeldTransition = FEnemyHeldTransition();
	return true;
}

bool UEnemyStateMachineComponent::CanUseSurface() const
{
	const UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	const bool bState = CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Stalk || CurrentState == EEnemyStateType::Relocate || CurrentState == EEnemyStateType::AmbushWait;
	return Mover && Traversal.bEnableSurface && bState && !IsCreeping() && !IsTraversing() && !Enemy->IsDead();
}

bool UEnemyStateMachineComponent::StartWallClimb(const FVector& Direction, float Height, float HoldTime, bool bInAnyState)
{
	UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	if (!Mover || Enemy->IsDead() || IsTraversing() || (!bInAnyState && !CanUseSurface())) { return false; }
	// Looks for a way before it stops walking.
	if (!Mover->StartWallClimb(Direction, Height, HoldTime)) { return false; }
	BeginSurfaceTraversal();
	return true;
}

void UEnemyStateMachineComponent::BeginSurfaceTraversal()
{
	if (IsOpeningDoor()) { CancelDoorOpen(); }
	StopAimDodge();
	CancelLadderWait();
	Task_StopMovement();
	TraversalStartedAt = GetWorld()->GetTimeSeconds();
	TraversalFallStartedAt = -1.f;
	bTraversing = true;
	bFollowingClimber = false;
	HeldTransition = FEnemyHeldTransition();
}

bool UEnemyStateMachineComponent::StartLadderClimb(bool bFollow)
{
	const bool bFast = CurrentState == EEnemyStateType::Chase || CurrentState == EEnemyStateType::Attack || CurrentState == EEnemyStateType::Flee;
	Task_StopMovement();
	if (!Enemy->GetTraversalComponent()->StartLadder(LadderToClimb.Get(), bLadderUp, bFast ? Traversal.LadderChaseSpeed : Traversal.LadderSpeed))
	{
		EndLadderWait(true);
		return false;
	}
	bWaitingAtLadder = false;
	LadderToClimb.Reset();
	bTraversing = true;
	bFollowingClimber = bFollow;
	TraversalFallStartedAt = -1.f;
	HeldTransition = FEnemyHeldTransition();
	return true;
}

// -----------------------------------------------------------------------------
// On the ladder and falling off it.
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::UpdateTraversal(float DeltaTime)
{
	if (!bTraversing) { return false; }
	UEnemyTraversalComponent* Mover = IsValid(Enemy) ? Enemy->GetTraversalComponent() : nullptr;
	if (!Mover || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead)
	{
		bTraversing = false;
		return false;
	}
	// While it waits on a ceiling it forgets like in every other ambush.
	if (!Mover->IsHoldingStill()) { HoldTargetMemory(DeltaTime); }
	else { GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle); }
	if (Mover->IsMoving())
	{
		UpdateCeiling(DeltaTime);
		if (!Mover->IsMoving()) { return true; }
		UpdateLadderClimb();
		UpdatePassageCrawl();
		return true;
	}
	if (Mover->IsFalling())
	{
		const float Now = GetWorld()->GetTimeSeconds();
		if (TraversalFallStartedAt < 0.f) { TraversalFallStartedAt = Now; }
		if (Enemy->GetCharacterMovement()->IsFalling() && Now - TraversalFallStartedAt < MaximumFallTime) { return true; }
		Mover->NotifyLanded();
	}
	FinishTraversal();
	return false;
}

void UEnemyStateMachineComponent::UpdateLadderClimb()
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	const ADestructibleLadder* Ladder = Mover->GetLadder();
	if (!IsValid(Ladder)) { return; }

	// The player stands at the end of the ladder: blows instead of turning back.
	ACharacterPlayer* Target = Cast<ACharacterPlayer>(TargetActor);
	if (Mover->IsBlocked() && IsValid(Target) && !Target->IsDead() && !IsOn(Target, Ladder) && IsTargetInAttackRange() &&
		FMath::Abs(Target->GetActorLocation().Z - Enemy->GetActorLocation().Z) < 160.f && CanSeeClimber(Target))
	{
		Mover->KeepWaiting();
		TryLadderAttack(Target);
		return;
	}
	if (!bFollowingClimber) { return; }

	if (ACharacterPlayer* Player = FindPlayerOnLadder(Ladder))
	{
		if (!Mover->IsGoingUp() || !CanSeeClimber(Player)) { return; }
		LastSeenTargetLocation = Player->GetActorLocation();
		Mover->KeepWaiting();
		if (GetFeetHeight(*Player) - GetHeadHeight(*Enemy) <= Traversal.LadderAttackReach) { TryLadderAttack(Player); }
		return;
	}

	// The player it followed let go or reached the top.
	bFollowingClimber = false;
	const FTransform Transform = Ladder->GetLadderTransform();
	const float Top = Ladder->GetGeometry().GetTopHeight();
	const FVector Goal = HasTarget() && (bTargetCurrentlyVisible || CanSeeClimber(Cast<ACharacterPlayer>(TargetActor))) ? TargetActor->GetActorLocation() : LastSeenTargetLocation;
	const float Height = Transform.InverseTransformPosition(Enemy->GetNavAgentLocation()).Z;
	if (Transform.InverseTransformPosition(Goal).Z > Top * 0.8f) { return; }
	if (Height <= Traversal.LadderJumpOffHeight) { Mover->Drop(EEnemyTraversalEnd::LetGo); }
	else if (Height < Top * 0.5f) { Mover->Reverse(); }
}

void UEnemyStateMachineComponent::HoldTransition(EEnemyStateType NewState, EEnemyTransitionReason Reason, EEnemyTransitionPriority Priority)
{
	// The most urgent one, the newest among equals.
	if (HeldTransition.bValid && Priority > HeldTransition.Priority) { return; }
	HeldTransition.bValid = true;
	HeldTransition.State = NewState;
	HeldTransition.Reason = Reason;
	HeldTransition.Priority = Priority;
	HeldTransition.Time = GetWorld()->GetTimeSeconds();
}

void UEnemyStateMachineComponent::FinishTraversal()
{
	const float Now = GetWorld()->GetTimeSeconds();
	const float Elapsed = Now - TraversalStartedAt;
	bTraversing = false;
	bFollowingClimber = false;
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	const FEnemyHeldTransition Held = HeldTransition;
	HeldTransition = FEnemyHeldTransition();
	// The way over the ladder does not count against the plan.
	if (ActiveIntent.IsValid() && ActiveIntent.ExpireTime > 0.f) { ActiveIntent.ExpireTime += Elapsed; }

	// Before the state: a hit that makes it flee staggers it first.
	if (Enemy->GetTraversalComponent()->GetLastEnd() == EEnemyTraversalEnd::Damage)
	{
		StartHitStagger(Traversal.FallStaggerTime, HitReaction.StaggerAnimation.LoadSynchronous());
		if (bHitStaggering) { HitStaggerStartedAt = FMath::Min(HitStaggerStartedAt, TraversalStartedAt); }
	}
	if (bFlashStunned) { FlashStunStartedAt = FMath::Min(FlashStunStartedAt, TraversalStartedAt); }

	const bool bWaitIsOver = FinishCeiling();
	const bool bRelevant = Held.bValid && (Held.State != EEnemyStateType::EvadeImpact || Now - Held.Time <= ImpactRelevance);
	const bool bChanged = bRelevant && RequestStateTransition(Held.State, Held.Reason, Held.Priority);
	if (!bChanged && bWaitIsOver && ActiveIntent.IsValid()) { FinishActivePlan(EEnemyPlanResult::Timeout); }
	else if (!bChanged && !bHitStaggering && !bFlashStunned && !bGasPanicking) { ResumeStateAfterPause(Elapsed, true); }
	if (bSightDecisionPending)
	{
		SightDecisionPendingSince = Now;
		if (DecisionComponent) { DecisionComponent->RequestEvaluation(EEnemyTransitionReason::SightAcquired, true); }
	}
	ApplyStateMovementSpeed(0.f, true);
}

void UEnemyStateMachineComponent::StartleOffLadder()
{
	// A jump or a wall is over within about a second: reacts after it.
	if (UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr; Mover && (Mover->GetLadder() || Mover->IsOnSurface())) { Mover->Drop(EEnemyTraversalEnd::Startled); }
	CancelLadderWait();
}

FString UEnemyStateMachineComponent::DescribeTraversal() const
{
	const UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	if (!Mover) { return FString(); }
	if (bWaitingAtLadder) { return FString::Printf(TEXT("waits %s ladder %.1fs"), bLadderUp ? TEXT("below") : TEXT("above"), LadderWaited); }
	FString Text = Mover->Describe();
	if (Text.IsEmpty() && Enemy->bIsCrouched) { return Mover->IsUnderLowCeiling() ? TEXT("crouches, low ceiling") : TEXT("crouches"); }
	if (!Text.IsEmpty() && HeldTransition.bValid) { Text += TEXT("  then ") + EnemyAIText::StateName(HeldTransition.State); }
	return Text;
}
