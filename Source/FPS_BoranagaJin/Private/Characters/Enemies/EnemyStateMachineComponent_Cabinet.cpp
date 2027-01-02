// Cabinets the player may hide in (Docs/EnemyAI_Design.md 12.40): suspicion, opening the door, attacking or pulling the player out.
// The Enemy never knows who is inside before the door is open. Only noises and circumstances lead it there.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Camera/CameraComponent.h"
#include "Characters/BloodStainActor.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "NavigationSystem.h"
#include "Objects/DestructibleCabinet.h"
#include "SoundSystem/EnemyAudioComponent.h"

namespace
{
	/** Enemy to the front of the cabinet: beside the swinging door, close enough for its hand. */
	constexpr float CabinetStandOut = 52.f;
	constexpr float CabinetStandBeside = 42.f;
	/** In front of the open door, where it reaches the player. */
	constexpr float CabinetInFront = 85.f;
	/** Where the player is let go, and how far away the Enemy is then. */
	constexpr float CabinetPlayerOut = 95.f;
	constexpr float CabinetHoldDistance = 125.f;
	constexpr float CabinetApproachTimeout = 15.f;
	constexpr float CabinetStepInTimeout = 1.2f;
	constexpr float CabinetPullTimeout = 1.5f;
	constexpr float CabinetGripTime = 0.35f;
	constexpr float CabinetEmptyLookTime = 0.8f;
	constexpr float CabinetHandReach = 130.f;

	const TCHAR* const CabinetClueNames[] = { TEXT("noise"), TEXT("seen entering"), TEXT("door sound"), TEXT("blood"), TEXT("lost sight"), TEXT("search") };
	const TCHAR* const CabinetStepNames[] = { TEXT(""), TEXT("approach"), TEXT("listen"), TEXT("grip"), TEXT("open"), TEXT("step in"), TEXT("grab"), TEXT("pull"), TEXT("release"), TEXT("empty") };
}

void FEnemyCabinetSettings::Validate()
{
	const FEnemyCabinetSettings Defaults;
	const auto Fix = [](float& Value, float Fallback, float Min, float Max) { if (!FMath::IsFinite(Value) || Value < Min || Value > Max) { Value = Fallback; } };
	Fix(DoorSoundChance, Defaults.DoorSoundChance, 0.f, 1.f);
	Fix(BloodChance, Defaults.BloodChance, 0.f, 1.f);
	Fix(BloodRadius, Defaults.BloodRadius, 0.f, 1000.f);
	Fix(LostSightChance, Defaults.LostSightChance, 0.f, 1.f);
	Fix(LostSightRadius, Defaults.LostSightRadius, 0.f, 2000.f);
	Fix(SearchChance, Defaults.SearchChance, 0.f, 1.f);
	Fix(SearchRadius, Defaults.SearchRadius, 0.f, 3000.f);
	Fix(GunshotDistance, Defaults.GunshotDistance, 0.f, 10000.f);
	Fix(RecheckTime, Defaults.RecheckTime, 0.f, 600.f);
	Fix(SkipTime, Defaults.SkipTime, 0.f, 600.f);
	Fix(ApproachSpeed, Defaults.ApproachSpeed, 30.f, 600.f);
	Fix(SlowDistance, Defaults.SlowDistance, 0.f, 2000.f);
	Fix(ListenTime, Defaults.ListenTime, 0.f, 10.f);
	Fix(PullChance, Defaults.PullChance, 0.f, 1.f);
	Fix(GrabTime, Defaults.GrabTime, 0.05f, 2.f);
	Fix(PullSpeed, Defaults.PullSpeed, 50.f, 600.f);
	Fix(PullAttackDelay, Defaults.PullAttackDelay, 0.f, 5.f);
}

void UEnemyStateMachineComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ExitCabinetSearch();
	Super::EndPlay(EndPlayReason);
}

#pragma region Suspicion

bool UEnemyStateMachineComponent::CanSuspectCabinet() const
{
	if (!Cabinet.bEnable || !GetWorld() || !IsValid(Enemy) || Enemy->IsDead() || bTargetCurrentlyVisible || IsTraversing()) { return false; }
	switch (CurrentState)
	{
	case EEnemyStateType::Flee:
	case EEnemyStateType::Hide:
	case EEnemyStateType::Recover:
	case EEnemyStateType::Dead:
	case EEnemyStateType::EvadeImpact:
	case EEnemyStateType::BreachDoor:
	case EEnemyStateType::CabinetSearch:
		return false;
	case EEnemyStateType::InteractEnvironment:
		return !bEnvironmentCommitted;
	default:
		return true;
	}
}

bool UEnemyStateMachineComponent::FindCabinetStand(const ADestructibleCabinet& Target, FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Navigation) { return false; }
	const FVector Door = Target.GetActorLocation(), Out = Target.GetOutwardDirection(), Handle = Target.GetClosedHandleLocation();
	const FVector Free = Target.GetFreeSideDirection();
	const double Beside = FMath::Max(0.0, (Handle - Door) | Free);
	// Beside the handle, so that the door swings past. Otherwise right in front of it.
	for (const FVector2D& Place : { FVector2D(CabinetStandOut, Beside + CabinetStandBeside), FVector2D(CabinetStandOut + 68.f, Beside), FVector2D(CabinetStandOut + 93.f, 0.0) })
	{
		FNavLocation Ground;
		if (Navigation->ProjectPointToNavigation(Door + Out * Place.X + Free * Place.Y, Ground, FVector(30.f, 30.f, 120.f)) &&
			!IsLightAvoidedAt(Ground.Location) && IsReachableByCompletePath(Ground.Location, true))
		{
			OutLocation = Ground.Location;
			return true;
		}
	}
	return false;
}

bool UEnemyStateMachineComponent::TrySearchCabinet(ADestructibleCabinet* Target, EEnemyCabinetClue Clue, float ClueTime)
{
	if (!CanSuspectCabinet() || !IsValid(Target) || Target->IsDead()) { return false; }
	const bool bCertain = Clue == EEnemyCabinetClue::Noise || Clue == EEnemyCabinetClue::SeenEntering;
	// An open cabinet hides nobody. Its door may still be moving behind the player.
	if (!bCertain && Clue != EEnemyCabinetClue::DoorSound && Target->IsDoorOpen()) { return false; }

	const float Now = GetWorld()->GetTimeSeconds();
	if (const float* CheckedAt = CabinetCheckedAt.Find(Target); CheckedAt && ClueTime <= *CheckedAt && Now - *CheckedAt < Cabinet.RecheckTime) { return false; }
	if (!bCertain)
	{
		if (const float* Until = CabinetSkippedUntil.Find(Target); Until && Now < *Until) { return false; }
		const float Chance = Clue == EEnemyCabinetClue::DoorSound ? Cabinet.DoorSoundChance : Clue == EEnemyCabinetClue::Blood ? Cabinet.BloodChance :
			Clue == EEnemyCabinetClue::LostSight ? Cabinet.LostSightChance : Cabinet.SearchChance;
		if (FMath::FRand() >= Chance)
		{
			CabinetSkippedUntil.Add(Target, Now + Cabinet.SkipTime);
			return false;
		}
	}
	FVector Stand;
	if (!FindCabinetStand(*Target, Stand))
	{
		CabinetSkippedUntil.Add(Target, Now + Cabinet.SkipTime);
		return false;
	}
	if (!Target->ReserveForEnemy(Enemy)) { return false; } // Another one is already there.

	CabinetToSearch = Target;
	CabinetStand = Stand;
	CabinetClue = Clue;
	if (!RequestStateTransition(EEnemyStateType::CabinetSearch, EEnemyTransitionReason::CabinetSuspected,
		bCertain ? EEnemyTransitionPriority::ForcedCombat : EEnemyTransitionPriority::Strategy))
	{
		Target->ReleaseEnemy(Enemy);
		CabinetToSearch.Reset();
		return false;
	}
	UE_LOG(LogEnemyAI, Log, TEXT("[%s] suspects %s (%s)"), *GetNameSafe(Enemy), *GetNameSafe(Target), CabinetClueNames[static_cast<int32>(Clue)]);
	return true;
}

bool UEnemyStateMachineComponent::TrySearchCabinetNear(const FVector& Location, float Radius, EEnemyCabinetClue Clue, float ClueTime)
{
	if (!CanSuspectCabinet()) { return false; }
	TArray<TPair<double, ADestructibleCabinet*>> Near;
	for (TActorIterator<ADestructibleCabinet> It(GetWorld()); It; ++It)
	{
		ADestructibleCabinet* Candidate = *It;
		const double Distance = Candidate->ContainsPoint(Location) ? 0.0 : FVector::Dist2D(Location, Candidate->GetActorLocation());
		if (Distance > Radius || FMath::Abs(Location.Z - Candidate->GetActorLocation().Z) > 220.0) { continue; }
		// Not one behind a wall.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCabinetClue), false, Enemy);
		Params.AddIgnoredActor(Candidate);
		const FVector Front = Candidate->GetActorLocation() + Candidate->GetOutwardDirection() * 40.0 + FVector(0.0, 0.0, 120.0);
		if (Distance > 0.0 && GetWorld()->LineTraceTestByObjectType(FVector(Location.X, Location.Y, Front.Z), Front, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) { continue; }
		Near.Emplace(Distance, Candidate);
	}
	Near.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	// A search looks at all of them, every other clue points to the nearest one.
	const int32 Count = Clue == EEnemyCabinetClue::Search ? Near.Num() : FMath::Min(Near.Num(), 1);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		if (TrySearchCabinet(Near[Index].Value, Clue, ClueTime)) { return true; }
	}
	return false;
}

bool UEnemyStateMachineComponent::NotifyCabinetNoise(const FVector& Location, bool bDoor)
{
	if (!Cabinet.bEnable || !GetWorld()) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	ADestructibleCabinet* Source = ADestructibleCabinet::FindAt(GetWorld(), Location, bDoor ? 50.f : 5.f);
	if (!Source) { return false; }
	// It is already on its way to this one.
	if (CurrentState == EEnemyStateType::CabinetSearch && CabinetToSearch == Source)
	{
		if (!bDoor) { CabinetClue = EEnemyCabinetClue::Noise; }
		return true;
	}
	return TrySearchCabinet(Source, bDoor ? EEnemyCabinetClue::DoorSound : EEnemyCabinetClue::Noise, Now);
}

bool UEnemyStateMachineComponent::UpdateCabinetSighting()
{
	if (!bCabinetSightLost) { return false; }
	if (bTargetCurrentlyVisible || !bHasLastSeenTargetLocation)
	{
		bCabinetSightLost = false;
		return false;
	}
	if (bCabinetSightJudged || !CanSuspectCabinet()) { return false; }
	bCabinetSightJudged = true;
	// Disappeared in the doorway: it saw where the player went.
	ADestructibleCabinet* Target = ADestructibleCabinet::FindAt(GetWorld(), LastSeenTargetLocation, 30.f);
	if (!Target || !TrySearchCabinet(Target, EEnemyCabinetClue::SeenEntering, LastSeenTargetTime)) { return false; }
	bCabinetSightLost = false;
	return true;
}

bool UEnemyStateMachineComponent::TrySearchCabinetAfterChase()
{
	if (!bCabinetSightLost || !bHasLastSeenTargetLocation || !CanSuspectCabinet()) { return false; }
	bCabinetSightLost = false;
	return TrySearchCabinetNear(LastSeenTargetLocation, Cabinet.LostSightRadius, EEnemyCabinetClue::LostSight, LastSeenTargetTime);
}

bool UEnemyStateMachineComponent::IsInClosedCabinet(const FVector& Location) const
{
	const ADestructibleCabinet* Inside = ADestructibleCabinet::FindAt(GetWorld(), Location, 0.f);
	return Inside && !Inside->IsDoorOpen() && !Inside->IsDead();
}

#pragma endregion

#pragma region State

bool UEnemyStateMachineComponent::HoldsCabinetTransition(EEnemyTransitionReason Reason, EEnemyTransitionPriority Priority) const
{
	if (CurrentState != EEnemyStateType::CabinetSearch || CabinetStep == EEnemyCabinetStep::None || Priority <= EEnemyTransitionPriority::Survival) { return false; }
	if (CabinetStep != EEnemyCabinetStep::Approach) { return true; }
	// On the way there a player in sight comes first, and a new sound before a mere suspicion.
	const bool bNewSound = Reason == EEnemyTransitionReason::HearingClue || Reason == EEnemyTransitionReason::CombatNoiseClue;
	const bool bCertain = CabinetClue == EEnemyCabinetClue::Noise || CabinetClue == EEnemyCabinetClue::SeenEntering;
	return !bTargetCurrentlyVisible && !(bNewSound && !bCertain);
}

bool UEnemyStateMachineComponent::IsOccupiedWithCabinet() const
{
	return CurrentState == EEnemyStateType::CabinetSearch && CabinetStep >= EEnemyCabinetStep::Open;
}

float UEnemyStateMachineComponent::GetCabinetMovementSpeed() const
{
	switch (CabinetStep)
	{
	case EEnemyCabinetStep::Approach:
		if (!Enemy || FVector::Dist2D(Enemy->GetActorLocation(), CabinetStand) <= Cabinet.SlowDistance) { return Cabinet.ApproachSpeed; }
		return CabinetClue == EEnemyCabinetClue::SeenEntering ? ChaseMovementSpeed : InvestigateMovementSpeed;
	case EEnemyCabinetStep::StepIn: return 200.f;
	case EEnemyCabinetStep::Pull: return Cabinet.PullSpeed;
	default: return 0.f;
	}
}

void UEnemyStateMachineComponent::SetCabinetStep(EEnemyCabinetStep Step)
{
	CabinetStep = Step;
	CabinetStepTime = 0.f;
	ApplyStateMovementSpeed(0.f, true);
}

void UEnemyStateMachineComponent::EnterCabinetSearch()
{
	ClearBloodTrail();
	LastCabinetMoveTime = -BIG_NUMBER;
	SetCabinetStep(EEnemyCabinetStep::Approach);
}

void UEnemyStateMachineComponent::ExitCabinetSearch()
{
	ReleasePulledPlayer();
	CabinetStep = EEnemyCabinetStep::None;
	if (ADestructibleCabinet* Target = CabinetToSearch.Get()) { Target->ReleaseEnemy(Enemy); }
	CabinetToSearch.Reset();
}

void UEnemyStateMachineComponent::FinishCabinetSearch(bool bFoundPlayer, bool bLookedInside)
{
	ACharacterPlayer* Player = CabinetPlayer.Get();
	const FVector Place = CabinetToSearch.IsValid() ? CabinetToSearch->GetActorLocation() : CabinetStand;
	const float Now = GetWorld()->GetTimeSeconds();
	if (CabinetToSearch.IsValid())
	{
		if (bLookedInside) { CabinetCheckedAt.Add(CabinetToSearch, Now); }
		else { CabinetSkippedUntil.Add(CabinetToSearch, Now + Cabinet.SkipTime); }
	}
	ReleasePulledPlayer();
	CabinetStep = EEnemyCabinetStep::None; // Nothing holds the next state back any more.
	if (bFoundPlayer && IsValid(Player) && !Player->IsDead())
	{
		// The door is open and the player right in front of it.
		SetTarget(Player);
		OnTargetFound();
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}
	if (bLookedInside) { RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::ClearSearch, Place, 0.6f, 200.f)); }
	// The sound that led here is settled.
	if (bHasHeardLocation && FVector::Dist2D(LastHeardLocation, Place) <= 250.f) { bHasHeardLocation = false; }
	ReturnToPassiveBehavior(EEnemyTransitionReason::SearchFinished);
}

ACharacterPlayer* UEnemyStateMachineComponent::FindPlayerInCabinet() const
{
	const ADestructibleCabinet* Target = CabinetToSearch.Get();
	if (!Target) { return nullptr; }
	for (TActorIterator<ACharacterPlayer> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && Target->IsActorInside(*It)) { return *It; }
	}
	return nullptr;
}

bool UEnemyStateMachineComponent::WalkStraightTo(const FVector& Goal, float Tolerance)
{
	const FVector Way(Goal.X - Enemy->GetActorLocation().X, Goal.Y - Enemy->GetActorLocation().Y, 0.0);
	if (Way.Size() <= Tolerance) { return true; }
	Enemy->AddMovementInput(Way.GetSafeNormal(), FMath::Clamp(static_cast<float>(Way.Size()) / 30.f, 0.3f, 1.f));
	return false;
}

void UEnemyStateMachineComponent::UpdateCabinetSearch(float DeltaTime)
{
	ADestructibleCabinet* Target = CabinetToSearch.Get();
	if (!Target || CabinetStep == EEnemyCabinetStep::None)
	{
		FinishCabinetSearch(false, false);
		return;
	}
	CabinetStepTime += DeltaTime;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Door = Target->GetActorLocation(), Out = Target->GetOutwardDirection();
	const FVector Inside = Target->GetInsideLocation();
	const bool bOpen = Target->IsDead() || (Target->IsDoorOpen() && !Target->IsDoorMoving());
	const bool bPlayerMovesDoor = Target->GetCurrentSequence() != ECabinetSequence::None;

	switch (CabinetStep)
	{
	case EEnemyCabinetStep::Approach:
		if (FVector::Dist2D(Enemy->GetActorLocation(), CabinetStand) <= 15.f || (CabinetStepTime >= 1.f && FVector::Dist2D(Enemy->GetActorLocation(), CabinetStand) <= 40.f && Enemy->GetVelocity().Size2D() < 5.f))
		{
			Task_StopMovement();
			SetCabinetStep(EEnemyCabinetStep::Listen);
			return;
		}
		if (CabinetStepTime >= CabinetApproachTimeout)
		{
			FinishCabinetSearch(false, false);
			return;
		}
		if (IsValid(AIController) && !AIController->IsFollowingAPath() && Now - LastCabinetMoveTime >= 0.5f)
		{
			LastCabinetMoveTime = Now;
			if (!AIController->MoveToExactLocationPoint(CabinetStand, 5.f) && CabinetStepTime >= 1.5f)
			{
				FinishCabinetSearch(false, false);
				return;
			}
		}
		RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());
		return;

	case EEnemyCabinetStep::Listen:
		RotateToTargetDirection(DeltaTime, Inside);
		// The player is just going in or coming out: waits until the door is done.
		if (bPlayerMovesDoor && !Target->IsDead() && CabinetStepTime < 6.f) { return; }
		if (CabinetStepTime < Cabinet.ListenTime) { return; }
		SetCabinetStep(bOpen ? EEnemyCabinetStep::StepIn : EEnemyCabinetStep::Grip);
		return;

	case EEnemyCabinetStep::Grip:
		RotateToTargetDirection(DeltaTime, Inside);
		if (CabinetStepTime < CabinetGripTime) { return; }
		if (!bOpen && !Target->IsDoorMoving()) { Target->SetDoorOpenBy(true, Enemy); }
		SetCabinetStep(EEnemyCabinetStep::Open);
		return;

	case EEnemyCabinetStep::Open:
		RotateToTargetDirection(DeltaTime, Inside);
		if (bOpen) { SetCabinetStep(EEnemyCabinetStep::StepIn); }
		else if (CabinetStepTime >= 5.f) { FinishCabinetSearch(false, false); }
		return;

	case EEnemyCabinetStep::StepIn:
	{
		RotateToTargetDirection(DeltaTime, Inside);
		// Only now it sees who is inside. Players that got out are left to the sight.
		ACharacterPlayer* Player = FindPlayerInCabinet();
		if (!Player)
		{
			SetCabinetStep(EEnemyCabinetStep::Empty);
			return;
		}
		if (!CabinetPlayer.IsValid())
		{
			CabinetPlayer = Player;
			SetTarget(Player);
			if (EnemyAudioComponent) { EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::Alert); }
		}
		if (!WalkStraightTo(Door + Out * CabinetInFront, 10.f) && CabinetStepTime < CabinetStepInTimeout) { return; }
		if (FMath::FRand() < Cabinet.PullChance && StartCabinetPull(Player)) { return; }
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] attacks %s in %s"), *GetNameSafe(Enemy), *GetNameSafe(Player), *GetNameSafe(Target));
		FinishCabinetSearch(true, true);
		return;
	}

	case EEnemyCabinetStep::Grab:
	case EEnemyCabinetStep::Pull:
		UpdateCabinetPull(DeltaTime);
		return;

	case EEnemyCabinetStep::Release:
		if (CabinetPlayer.IsValid()) { RotateToTargetDirection(DeltaTime, CabinetPlayer->GetActorLocation()); }
		if (CabinetStepTime >= Cabinet.PullAttackDelay) { FinishCabinetSearch(true, true); }
		return;

	case EEnemyCabinetStep::Empty:
		RotateToTargetDirection(DeltaTime, Inside);
		if (CabinetStepTime >= CabinetEmptyLookTime) { FinishCabinetSearch(false, true); }
		return;

	default:
		return;
	}
}

#pragma endregion

#pragma region Pull

bool UEnemyStateMachineComponent::IsPullingPlayer() const
{
	return CabinetStep == EEnemyCabinetStep::Grab || CabinetStep == EEnemyCabinetStep::Pull;
}

bool UEnemyStateMachineComponent::StartCabinetPull(ACharacterPlayer* Player)
{
	ADestructibleCabinet* Target = CabinetToSearch.Get();
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	FVector Goal;
	if (!Target || !Navigation || !IsValid(Movement) || !Target->FindPullOutLocation(Player, CabinetPlayerOut, Enemy, Goal)) { return false; }

	// Room behind the Enemy, straight back or to a side.
	FNavLocation Feet;
	if (!Navigation->ProjectPointToNavigation(Enemy->GetNavAgentLocation(), Feet, FVector(60.f, 60.f, 120.f))) { return false; }
	bool bRoom = false;
	for (const float Turn : { 0.f, 25.f, -25.f, 50.f, -50.f })
	{
		const FVector Back = Goal + Target->GetOutwardDirection().RotateAngleAxis(Turn, FVector::UpVector) * CabinetHoldDistance;
		FVector Hit;
		if (UNavigationSystemV1::NavigationRaycast(GetWorld(), Feet.Location, FVector(Back.X, Back.Y, Feet.Location.Z), Hit)) { continue; }
		PullEnemyGoal = Back;
		bRoom = true;
		break;
	}
	// Down, in the air or held by something else.
	if (!bRoom || !Movement->BeginScriptedMovement(Enemy)) { return false; }

	PullPlayerStart = Player->GetActorLocation();
	PullPlayerGoal = Goal;
	PullEnemyStart = Enemy->GetActorLocation();
	PullController = Player->GetController();
	if (AController* Controller = PullController.Get()) { Controller->SetIgnoreLookInput(true); }
	bPulledPlayerHeld = true;
	OnTargetFound();
	UE_LOG(LogEnemyAI, Log, TEXT("[%s] pulls %s out of %s"), *GetNameSafe(Enemy), *GetNameSafe(Player), *GetNameSafe(Target));
	SetCabinetStep(EEnemyCabinetStep::Grab);
	return true;
}

void UEnemyStateMachineComponent::UpdateCabinetPull(float DeltaTime)
{
	ACharacterPlayer* Player = CabinetPlayer.Get();
	UPlayerMovementComponent* Movement = IsValid(Player) ? Player->GetPlayerMovementComponent() : nullptr;
	// Died, was moved by a load or a teleport, or fell down.
	if (!IsValid(Movement) || Player->IsDead() || !Movement->IsScriptedMovementDriver(Enemy) || Movement->IsIncapacitated())
	{
		FinishCabinetSearch(true, true);
		return;
	}
	RotateToTargetDirection(DeltaTime, Player->GetActorLocation());

	// The player has to look at its face.
	if (AController* Controller = PullController.Get(); Controller && Controller == Player->GetController())
	{
		const FVector Eyes = Player->GetCameraComponent() ? Player->GetCameraComponent()->GetComponentLocation() : Player->GetPawnViewLocation();
		const FVector Face = Enemy->GetMesh()->DoesSocketExist(TEXT("head")) ? Enemy->GetMesh()->GetSocketLocation(TEXT("head")) : Enemy->GetPawnViewLocation();
		FRotator View = (Face - Eyes).Rotation();
		View.Pitch = FMath::Clamp(View.Pitch, -50.0, 50.0);
		View.Roll = 0.0;
		Controller->SetControlRotation(FMath::RInterpTo(Controller->GetControlRotation().GetNormalized(), View, DeltaTime, 9.f));
	}

	if (CabinetStep == EEnemyCabinetStep::Grab)
	{
		if (CabinetStepTime >= Cabinet.GrabTime) { SetCabinetStep(EEnemyCabinetStep::Pull); }
		return;
	}

	const bool bArrived = WalkStraightTo(PullEnemyGoal, 12.f);
	// The player comes along as far as the Enemy has gone, and never into its body.
	const double Whole = FMath::Max(1.0, FVector::Dist2D(PullEnemyStart, PullEnemyGoal));
	const double Left = FVector::Dist2D(Enemy->GetActorLocation(), PullEnemyGoal);
	const double Wanted = bArrived ? 1.0 : FMath::Clamp(1.0 - Left / Whole, 0.0, 1.0);
	const double Closest = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() + Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 5.0;
	const FVector Next = FMath::VInterpTo(Player->GetActorLocation(), FMath::Lerp(PullPlayerStart, PullPlayerGoal, Wanted), DeltaTime, 18.f);
	if (FVector::Dist2D(Next, Enemy->GetActorLocation()) >= FMath::Min(Closest, FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation()))) { Player->SetActorLocation(Next); }

	if ((bArrived && FVector::Dist2D(Player->GetActorLocation(), PullPlayerGoal) <= 5.0) || CabinetStepTime >= CabinetPullTimeout)
	{
		ReleasePulledPlayer();
		SetCabinetStep(EEnemyCabinetStep::Release);
	}
}

void UEnemyStateMachineComponent::ReleasePulledPlayer()
{
	if (!bPulledPlayerHeld) { return; }
	bPulledPlayerHeld = false;
	if (AController* Controller = PullController.Get()) { Controller->SetIgnoreLookInput(false); }
	PullController.Reset();
	if (ACharacterPlayer* Player = CabinetPlayer.Get())
	{
		if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent()) { Movement->EndScriptedMovement(Enemy); }
	}
}

#pragma endregion

bool UEnemyStateMachineComponent::GetCabinetHands(FVector& OutLeft, FVector& OutRight, bool& bOutLeft, bool& bOutRight) const
{
	bOutLeft = bOutRight = false;
	const ADestructibleCabinet* Target = CabinetToSearch.Get();
	if (!Target || !Enemy) { return false; }
	if (CabinetStep == EEnemyCabinetStep::Grip || CabinetStep == EEnemyCabinetStep::Open)
	{
		// The hand on the side of the handle, as long as it reaches.
		const FVector Handle = Target->GetOutsideHandleLocation();
		if (Target->IsDead() || FVector::Dist2D(Handle, Enemy->GetActorLocation()) > CabinetHandReach) { return false; }
		const bool bRight = ((Target->GetClosedHandleLocation() - Enemy->GetActorLocation()) | Enemy->GetActorRightVector()) >= 0.0;
		(bRight ? OutRight : OutLeft) = Handle;
		(bRight ? bOutRight : bOutLeft) = true;
		return true;
	}
	if (!IsPullingPlayer() || !CabinetPlayer.IsValid()) { return false; }
	// Both shoulders of the player.
	const FVector Body = CabinetPlayer->GetActorLocation();
	const FVector ToEnemy = (Enemy->GetActorLocation() - Body).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, -ToEnemy) * 20.0; // To the right of the Enemy
	const FVector Shoulders = Body + ToEnemy * 14.0 + FVector(0.0, 0.0, CabinetPlayer->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.5);
	OutLeft = Shoulders - Side;
	OutRight = Shoulders + Side;
	bOutLeft = bOutRight = true;
	return true;
}

FString UEnemyStateMachineComponent::DescribeCabinetSearch() const
{
	if (CurrentState != EEnemyStateType::CabinetSearch) { return FString(); }
	return FString::Printf(TEXT("%s  (%s)"), CabinetStepNames[static_cast<int32>(CabinetStep)], CabinetClueNames[static_cast<int32>(CabinetClue)]);
}
