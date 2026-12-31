// Ceilings: ambushes above a tactical point, sneaking inside a room and the chase (Docs/EnemyTraversal_Design.md 5.7, 16, 17). The state pauses, like on a ladder.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "NavigationData.h"
#include "Objects/Fire/FireSubsystem.h"
#include "GameFramework/PlayerController.h"
#include "SoundSystem/EnemyAudioComponent.h"
#include "SoundSystem/FootstepComponent.h"
#include "SoundSystem/SoundID.h"

namespace
{
	/** The player passes below: this close to the line straight down. */
	constexpr float CeilingPassRadius = 260.f;
	/** Right below: does not wait until the player has gone past. */
	constexpr float CeilingBelowRadius = 110.f;
	/** Someone who stays near the place is taken after this time. */
	constexpr float CeilingLingerTime = 1.5f;
	/** Lands this far behind the player. */
	constexpr float CeilingBehindDistance = 150.f;
	/** Between two looks for a way (s). */
	constexpr float CeilingTryInterval = 0.5f;
	/** Climbing up and down adds to the time a point is reserved (s). */
	constexpr float CeilingClimbTime = 30.f;

	/** Chase: comes down between these distances from the player, best at the middle one. */
	constexpr float ChaseLandingNear = 200.f;
	constexpr float ChaseLandingGoal = 300.f;
	constexpr float ChaseLandingFar = 400.f;
	/** A gun has to point at it for this long. The step aside (AimDodge) comes first. */
	constexpr float ChaseAimedTime = 0.7f;
	/** The way on the floor is a detour from this many times the direct distance. */
	constexpr float ChaseDetour = 2.f;
	constexpr float ChaseFireMargin = 60.f;
	/** Beside the player, seen from the player. 0: on the side of the Enemy. */
	constexpr float ChaseTurns[] = { 0.f, 60.f, -60.f, 120.f, -120.f };
	constexpr int32 ChaseSides = UE_ARRAY_COUNT(ChaseTurns);
}

bool UEnemyStateMachineComponent::CanUseCeiling() const
{
	// The player would see it climb.
	return Traversal.bEnableCeiling && CanUseSurface() && !IsOpeningDoor() && !IsPlayerLookingAtEnemy(FMath::Cos(FMath::DegreesToRadians(50.f)));
}

const TCHAR* UEnemyStateMachineComponent::StartCeiling(const FVector& Goal, float HoldTime, bool bInAnyState)
{
	UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	if (!Mover || Enemy->IsDead() || IsTraversing() || (!bInAnyState && !CanUseCeiling())) { return TEXT("not now"); }
	const bool bKnowsPlayer = HasTarget() && (bTargetCurrentlyVisible || bHasLastSeenTargetLocation);
	const FVector Player = bKnowsPlayer ? (bTargetCurrentlyVisible ? TargetActor->GetActorLocation() : LastSeenTargetLocation) : FVector::ZeroVector;
	if (const TCHAR* Problem = Mover->StartCeiling(Goal, HoldTime, bKnowsPlayer ? &Player : nullptr)) { return Problem; }
	BeginSurfaceTraversal();
	CeilingUse = HoldTime > 0.f ? EEnemyCeilingUse::Ambush : EEnemyCeilingUse::Travel;
	CeilingDropAt = -1.f;
	CeilingPlayerNear = 0.f;
	CeilingPlayerDistance = BIG_NUMBER;
	StalkLookedAtSeconds = 0.f;
	return nullptr;
}

bool UEnemyStateMachineComponent::IsCeilingRoomBlocked(const FName& Room) const
{
	const float* Until = CeilingBlockedRooms.Find(Room);
	return Until && GetWorld()->GetTimeSeconds() < *Until;
}

bool UEnemyStateMachineComponent::TryCeilingAmbush()
{
	const float Now = GetWorld()->GetTimeSeconds();
	AEnemyTacticalPoint* Point = ActiveIntent.TacticalPoint.Get();
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	if (!Point || !Tactics || !Point->HasType(EEnemyTacticalPointType::CeilingAmbush) || Now < NextCeilingTryAt || !CanUseCeiling()) { return false; }
	NextCeilingTryAt = Now + CeilingTryInterval;
	const FName Room = Tactics->FindNodeAt(Enemy->GetActorLocation());
	if (IsCeilingRoomBlocked(Room)) { return false; }
	if (StartCeiling(Point->GetActorLocation(), FMath::Max(1.f, StrategyStateDuration - (Now - StrategyStateStartTime)), false))
	{
		BlockCeilingRoom(Room);
		return false;
	}
	Tactics->TryReserve(Point, Enemy, ActiveIntent.PlanId, StrategyStateDuration + CeilingClimbTime);
	return true;
}

bool UEnemyStateMachineComponent::TryCeilingTravel(const FVector& Goal)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextCeilingTryAt || FVector::Dist2D(Goal, Enemy->GetActorLocation()) < Traversal.CeilingTravelMinDistance ||
		FMath::Abs(Goal.Z - Enemy->GetNavAgentLocation().Z) > 120.f || !CanUseCeiling()) { return false; }
	NextCeilingTryAt = Now + CeilingTryInterval;
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	const FName Room = Tactics ? Tactics->FindNodeAt(Enemy->GetActorLocation()) : NAME_None;
	// Doors can only be opened from the floor.
	if (IsCeilingRoomBlocked(Room) || (Tactics && Tactics->FindNodeAt(Goal + FVector::UpVector * 60.0) != Room)) { return false; }
	if (StartCeiling(Goal, 0.f, false))
	{
		BlockCeilingRoom(Room);
		return false;
	}
	return true;
}

void UEnemyStateMachineComponent::BlockCeilingRoom(const FName& Room)
{
	// Until the graph is there the simple way was the only one it could try.
	if (!Enemy->GetTraversalComponent()->IsWaitingForSurfaces()) { CeilingBlockedRooms.Add(Room, GetWorld()->GetTimeSeconds() + Traversal.FailureCooldown); }
}

bool UEnemyStateMachineComponent::GetSightToAvoid(FVector& OutEyes, FVector& OutLook) const
{
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	if (CurrentState == EEnemyStateType::Chase || !bTargetCurrentlyVisible || !IsValid(Player)) { return false; }
	OutEyes = Player->GetPawnViewLocation();
	OutLook = Player->GetViewRotation().Vector();
	return true;
}

ACharacterPlayer* UEnemyStateMachineComponent::FindPlayerBelow(float Radius) const
{
	if (IsFlashBlind() || IsGasBlind()) { return nullptr; }
	const FVector Eyes = Enemy->GetActorLocation();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ACharacterPlayer* Player = It->IsValid() ? Cast<ACharacterPlayer>((*It)->GetPawn()) : nullptr;
		if (!IsValid(Player) || Player->IsDead() || FVector::Dist2D(Player->GetActorLocation(), Eyes) > Radius || Player->GetActorLocation().Z > Eyes.Z) { continue; }
		// It hangs right above and looks down. The sight sense only looks ahead.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCeilingSight), false, Enemy);
		Params.AddIgnoredActor(Player);
		if (!GetWorld()->LineTraceTestByChannel(Eyes, Player->GetActorLocation(), ECC_Visibility, Params)) { return Player; }
	}
	return nullptr;
}

void UEnemyStateMachineComponent::NotePlayerBelow(ACharacterPlayer* Player)
{
	SetTarget(Player);
	LastSeenTargetLocation = Player->GetActorLocation();
	bHasLastSeenTargetLocation = true;
	LastSeenTargetTime = GetWorld()->GetTimeSeconds();
	// The sight sense has not found it: remembers it like one it has just lost.
	if (!bTargetCurrentlyVisible) { OnTargetMissed(); }
}

void UEnemyStateMachineComponent::DropFromCeiling(EEnemyPlanResult Result)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	const FVector Place = Enemy->GetActorLocation();
	FVector Landing = Place;
	float Yaw = Enemy->GetActorRotation().Yaw;
	ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	const bool bKnowsPlace = IsValid(Player) && (bTargetCurrentlyVisible || FindPlayerBelow(CeilingPassRadius * 1.5f) == Player);
	if (bKnowsPlace)
	{
		const FVector Feet = Player->GetNavAgentLocation();
		const FVector Away = Place - Feet;
		if (Away.Size2D() < CeilingPassRadius * 1.5f)
		{
			// Behind the player, or else as close as there is room.
			const FVector Move = Player->GetVelocity().Size2D() > 50.f ? Player->GetVelocity().GetSafeNormal2D() : Player->GetActorForwardVector().GetSafeNormal2D();
			const UEnemyMovementComponent* Movement = Cast<UEnemyMovementComponent>(Enemy->GetCharacterMovement());
			const float Half = Mover->GetStandingHalfHeight();
			// Where the player will be when it lands. Right above the player it falls with the small body, which takes longer.
			const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius();
			const float Below = Away.Size2D() < Radius + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.f ? Radius : Half * 2.f - Radius - 3.f;
			const FVector Next = Feet + FVector(Player->GetVelocity().X, Player->GetVelocity().Y, 0.0) * FMath::Sqrt(2.f * FMath::Max(0.f, static_cast<float>(Place.Z - Below - Feet.Z)) / FMath::Max(1.f, -Movement->GetGravityZ()));
			for (const float Turn : { 0.f, 40.f, -40.f, 90.f, -90.f, 180.f })
			{
				const FVector Aim = Next - Move.RotateAngleAxis(Turn, FVector::UpVector) * CeilingBehindDistance;
				FVector Floor;
				if (!Movement->FindFloorAt(Aim, 60.f, nullptr, Floor)) { continue; }
				const FVector Stand = Floor + FVector::UpVector * (Half + 3.f);
				if (!Movement->IsWayClear(Stand, Stand, nullptr, false, Half)) { continue; }
				Landing = Floor;
				break;
			}
		}
		Yaw = (Feet - Landing).Rotation().Yaw;
		NotePlayerBelow(Player);
	}
	if (Landing.Equals(Place)) { Landing.Z -= 1000.0; }
	CeilingDropAt = -1.f;
	FinishActivePlan(Result);
	Mover->DropTo(Landing, Yaw);
	if (HasTarget() && bHasLastSeenTargetLocation) { RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat); }
}

void UEnemyStateMachineComponent::UpdateCeiling(float DeltaTime)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	if (CeilingUse == EEnemyCeilingUse::None || !Mover->IsOnSurface()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FEnemyStrategySettings& Settings = GetStrategySettings();
	const bool bAmbush = CeilingUse == EEnemyCeilingUse::Ambush;

	if (CeilingUse == EEnemyCeilingUse::Chase)
	{
		UpdateCeilingChase(DeltaTime);
		return;
	}
	if (CeilingDropAt >= 0.f)
	{
		if (Now >= CeilingDropAt) { DropFromCeiling(EEnemyPlanResult::Succeeded); }
		return;
	}
	// Something that cannot wait.
	if (HeldTransition.bValid && HeldTransition.Priority != EEnemyTransitionPriority::Strategy && HeldTransition.Priority != EEnemyTransitionPriority::Invalidation)
	{
		DropFromCeiling(EEnemyPlanResult::Interrupted);
		return;
	}
	// Whoever shoots at it knows where it is.
	if (LastDamageTakenTime > TraversalStartedAt)
	{
		DropFromCeiling(EEnemyPlanResult::Exposed);
		return;
	}
	StalkLookedAtSeconds = IsPlayerLookingAtEnemy(FMath::Cos(FMath::DegreesToRadians(bAmbush ? 15.f : 20.f))) ? StalkLookedAtSeconds + DeltaTime : 0.f;
	if (StalkLookedAtSeconds >= Settings.StalkExposedSeconds * (bAmbush ? 1.5f : 1.f))
	{
		DropFromCeiling(EEnemyPlanResult::Exposed);
		return;
	}
	if (!Mover->IsOnCeiling()) { return; }

	if (ACharacterPlayer* Player = FindPlayerBelow(CeilingPassRadius))
	{
		const float Distance = FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation());
		CeilingPlayerNear += DeltaTime;
		// Past the nearest place: its back is turned.
		if (Distance > CeilingPlayerDistance + 5.f || Distance < CeilingBelowRadius || CeilingPlayerNear > CeilingLingerTime)
		{
			NotePlayerBelow(Player);
			AnnounceDrop();
			return;
		}
		CeilingPlayerDistance = FMath::Min(CeilingPlayerDistance, Distance);
		return;
	}
	CeilingPlayerNear = 0.f;
	CeilingPlayerDistance = BIG_NUMBER;
	if (!bAmbush || !Mover->IsHoldingStill()) { return; }

	const bool bLeadLost = !bTargetCurrentlyVisible && !HasPriorityPlayerPositionMemory() && (!MemoryComponent || !MemoryComponent->HasUsableBelief(Settings.MinimumCueConfidence));
	if ((IsStrategicModeActive() && CurrentState == EEnemyStateType::AmbushWait && bLeadLost) || HeldTransition.bValid) { Mover->EndHold(); }
}

bool UEnemyStateMachineComponent::FinishCeiling()
{
	const EEnemyCeilingUse Use = CeilingUse;
	if (Use == EEnemyCeilingUse::None) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const EEnemyTraversalEnd End = Enemy->GetTraversalComponent()->GetLastEnd();
	CeilingUse = EEnemyCeilingUse::None;
	CeilingDropAt = -1.f;
	StalkLookedAtSeconds = 0.f;
	NextCeilingTryAt = Now + Traversal.CeilingTravelCooldown;
	NextCeilingChaseAt = Now + Traversal.CeilingChaseCooldown;
	CeilingAimedTime = 0.f;
	// The player gets a moment before the first blow.
	LastAttackTime = FMath::Max(LastAttackTime, Now - GetAttackCooldown() + Traversal.CeilingAttackDelay);
	if (UEnemyTacticalSubsystem* Tactics = End == EEnemyTraversalEnd::Blocked ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr)
	{
		CeilingBlockedRooms.Add(Tactics->FindNodeAt(Enemy->GetActorLocation()), Now + Traversal.FailureCooldown);
	}
	// Waited long enough: the plan is over, it does not walk back to the point.
	return Use == EEnemyCeilingUse::Ambush && End == EEnemyTraversalEnd::Arrived;
}

void UEnemyStateMachineComponent::AnnounceDrop()
{
	CeilingDropAt = GetWorld()->GetTimeSeconds() + Traversal.CeilingDropDelay;
	// The player can hear it coming, also when the voice has no sound or is busy.
	if (UFootstepComponent* Footstep = Enemy->GetFootstepComponent()) { Footstep->PlayLadderSound(ESoundID::Enemy_CeilingDrop, Enemy->GetActorLocation(), 1.f, 1.f, 0.f); }
	if (EnemyAudioComponent) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
	Enemy->GetTraversalComponent()->HoldStill(Traversal.CeilingDropDelay + 0.2f);
}

// -----------------------------------------------------------------------------
// Chase. The limits keep the ceiling from being the best answer to every gun.
// -----------------------------------------------------------------------------

const TCHAR* UEnemyStateMachineComponent::FindCeilingChaseReason() const
{
	if (CeilingAimedTime >= ChaseAimedTime) { return TEXT("a gun points at it"); }
	if (bWaitingForFire) { return TEXT("fire"); }
	if (bWaitingForLight) { return TEXT("light"); }
	const FVector Goal = TargetActor->GetActorLocation();
	const FNavPathSharedPtr Path = FindCompletePath(Goal);
	// Without any way there is none after the landing either.
	if (!Path.IsValid()) { return nullptr; }
	if (IsFireOnPath(*Path)) { return TEXT("fire"); }
	if (IsLightOnPath(*Path)) { return TEXT("light"); }
	return Path->GetLength() >= FVector::Dist2D(Goal, Enemy->GetActorLocation()) * ChaseDetour ? TEXT("a long detour") : nullptr;
}

bool UEnemyStateMachineComponent::FindChaseGoal(int32& InOutTry, FVector& OutGoal) const
{
	const APawn* Player = Cast<APawn>(TargetActor);
	const UEnemyMovementComponent* Movement = Cast<UEnemyMovementComponent>(Enemy->GetCharacterMovement());
	if (!Player || !Movement) { return false; }
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	const FName Room = Tactics ? Tactics->FindNodeAt(Enemy->GetActorLocation()) : NAME_None;
	const FVector Feet = Player->GetNavAgentLocation();
	const FVector Side = (Enemy->GetActorLocation() - Feet).GetSafeNormal2D();
	// A free place a few steps from the player.
	while (InOutTry < ChaseSides)
	{
		const FVector Place = Feet + Side.RotateAngleAxis(ChaseTurns[InOutTry++], FVector::UpVector) * ChaseLandingGoal;
		if (Movement->FindFloorAt(Place, 60.f, nullptr, OutGoal) && !(Fires && Fires->FindFireAt(OutGoal, ChaseFireMargin)) &&
			!IsLightAvoidedAt(OutGoal) && (!Tactics || Tactics->FindNodeAt(OutGoal + FVector::UpVector * 60.0) == Room)) { return true; }
	}
	return false;
}

bool UEnemyStateMachineComponent::TryCeilingChase(float DeltaTime)
{
	if (!Traversal.bEnableCeiling || !Traversal.bUseCeilingInChase || CurrentState != EEnemyStateType::Chase || !HasTarget() || !bTargetCurrentlyVisible)
	{
		CeilingAimedTime = 0.f;
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < NextCeilingChaseAt - CeilingTryInterval) { return false; }
	bool bDownSights = false;
	const float AimedBefore = CeilingAimedTime;
	CeilingAimedTime = FMath::Clamp(CeilingAimedTime + (IsAimedAtByPlayer(bDownSights) ? DeltaTime : -DeltaTime), 0.f, ChaseAimedTime);
	// Looks at the way only now and then, but answers a gun at once.
	if (Now < NextCeilingChaseAt && (AimedBefore >= ChaseAimedTime || CeilingAimedTime < ChaseAimedTime)) { return false; }

	const FVector Player = TargetActor->GetActorLocation(), Feet = Enemy->GetNavAgentLocation();
	const float Distance = FVector::Dist2D(Player, Feet);
	if (!CanUseSurface() || IsOpeningDoor() || bAimDodging || bGasPanicking || bHitStaggering || bFlashStunned || bEvadingFire || bEvadingLight || bWaitingAtLadder ||
		Distance < Traversal.CeilingChaseMinDistance || Distance > Traversal.CeilingChaseMaxDistance) { return false; }
	const APawn* TargetPawn = Cast<APawn>(TargetActor);
	if (!TargetPawn) { return false; }
	const FVector PlayerFeet = TargetPawn->GetNavAgentLocation();
	if (FMath::Abs(PlayerFeet.Z - Feet.Z) > 120.f) { return false; }

	NextCeilingChaseAt = Now + CeilingTryInterval;
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	const FName Room = Tactics ? Tactics->FindNodeAt(Enemy->GetActorLocation()) : NAME_None;
	if (IsCeilingRoomBlocked(Room) || (Tactics && Tactics->FindNodeAt(Player) != Room)) { return false; }
	const TCHAR* Reason = FindCeilingChaseReason();
	if (!Reason) { return false; }

	FVector Goal;
	const bool bFloor = FindChaseGoal(CeilingChaseTries, Goal);
	// Asks for a way there and back: drops there instead of coming back.
	if (!bFloor || StartCeiling(Goal, 1.f, true))
	{
		if (CeilingChaseTries >= ChaseSides)
		{
			CeilingChaseTries = 0;
			BlockCeilingRoom(Room);
		}
		return false;
	}
	CeilingUse = EEnemyCeilingUse::Chase;
	CeilingChaseTime = 0.f;
	CeilingChaseFloor = Goal.Z;
	CeilingChaseGoal = Goal;
	NextCeilingRepathAt = 0.f;
	CeilingChaseTries = 0;
	bWaitingForFire = false;
	bWaitingForLight = false;
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Chases over the ceiling: %s"), *GetNameSafe(Enemy), Reason);
	return true;
}

void UEnemyStateMachineComponent::UpdateCeilingChase(float DeltaTime)
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	if (CeilingDropAt >= 0.f)
	{
		if (GetWorld()->GetTimeSeconds() >= CeilingDropAt) { DropInChase(); }
		return;
	}
	// Bullets around it are what it climbed for. Too much damage lets it fall anyway.
	if (HeldTransition.bValid && HeldTransition.State == EEnemyStateType::EvadeImpact) { HeldTransition = FEnemyHeldTransition(); }
	if (HeldTransition.bValid && HeldTransition.Priority <= EEnemyTransitionPriority::Survival)
	{
		DropInChase();
		return;
	}
	if (!Mover->IsOnCeiling()) { return; }

	CeilingChaseTime += DeltaTime;
	const bool bSees = HasTarget() && (bTargetCurrentlyVisible || FindPlayerBelow(ChaseLandingFar) == TargetActor);
	if (bSees)
	{
		LastSeenTargetLocation = TargetActor->GetActorLocation();
		bHasLastSeenTargetLocation = true;
		LastSeenTargetTime = GetWorld()->GetTimeSeconds();
	}
	// Follows a player it sees. Without the graph it keeps to the way it chose.
	if (const float Now = GetWorld()->GetTimeSeconds(); bSees && Now >= NextCeilingRepathAt && Mover->GetPathMode() == EEnemySurfacePathMode::FreeCrawl)
	{
		NextCeilingRepathAt = Now + Traversal.SurfaceRepathInterval;
		int32 Try = 0;
		FVector Goal;
		if (FVector::Dist2D(LastSeenTargetLocation, CeilingChaseGoal) > ChaseLandingGoal + 80.f || FVector::Dist2D(LastSeenTargetLocation, CeilingChaseGoal) < ChaseLandingNear)
		{
			if (FindChaseGoal(Try, Goal) && Mover->RedirectCeiling(Goal, 1.f)) { CeilingChaseGoal = Goal; }
		}
	}
	// Near the player, above the place it saw the player at, or too long up there.
	if (Mover->IsHoldingStill() || CeilingChaseTime + Traversal.CeilingDropDelay >= Traversal.CeilingChaseMaxTime ||
		(bSees && FVector::Dist2D(LastSeenTargetLocation, Enemy->GetActorLocation()) <= ChaseLandingGoal)) { AnnounceDrop(); }
}

void UEnemyStateMachineComponent::DropInChase()
{
	UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
	const UEnemyMovementComponent* Movement = Cast<UEnemyMovementComponent>(Enemy->GetCharacterMovement());
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const float Half = Mover->GetStandingHalfHeight();
	const FVector Place = Enemy->GetActorLocation();
	ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	const bool bSees = IsValid(Player) && (bTargetCurrentlyVisible || FindPlayerBelow(ChaseLandingFar) == Player);
	CeilingDropAt = -1.f;

	const float FloorZ = CeilingChaseFloor;
	const float FallTime = FMath::Sqrt(2.f * FMath::Max(0.f, static_cast<float>(Place.Z - Half - FloorZ)) / FMath::Max(1.f, -Movement->GetGravityZ()));
	const FVector Next = bSees ? Player->GetActorLocation() + Player->GetVelocity() * FallTime : FVector::ZeroVector;
	FVector Landing(Place.X, Place.Y, FloorZ - 1000.0);
	[&]
	{
		// The nearest free place on the floor, with the player in mind if there is one.
		for (const bool bKeepsAway : { true, false })
		{
			for (const float Aside : { 0.f, 60.f, 120.f, 180.f, 230.f })
			{
				for (int32 Index = 0; Index < (Aside > 0.f ? 12 : 1); ++Index)
				{
					FVector Floor;
					const FVector Aim = FVector(Place.X, Place.Y, FloorZ) + FRotator(0.f, Index * 30.f, 0.f).Vector() * Aside;
					if (bKeepsAway && bSees && FVector::Dist2D(Aim, Next) < ChaseLandingNear) { continue; }
					if (!Movement->FindFloorAt(Aim, 60.f, nullptr, Floor) || (Fires && Fires->FindFireAt(Floor, ChaseFireMargin)) || IsLightAvoidedAt(Floor)) { continue; }
					const FVector Stand = Floor + FVector::UpVector * (Half + 3.f);
					if (!Movement->IsWayClear(Stand, Stand, nullptr, false, Half)) { continue; }
					Landing = Floor;
					return;
				}
			}
		}
	}();
	if (bSees)
	{
		LastSeenTargetLocation = Player->GetActorLocation();
		bHasLastSeenTargetLocation = true;
		LastSeenTargetTime = GetWorld()->GetTimeSeconds();
	}
	const FVector ToPlayer = LastSeenTargetLocation - Landing;
	Mover->DropTo(Landing, bHasLastSeenTargetLocation && ToPlayer.Size2D() > 1.f ? ToPlayer.Rotation().Yaw : Enemy->GetActorRotation().Yaw);
}
