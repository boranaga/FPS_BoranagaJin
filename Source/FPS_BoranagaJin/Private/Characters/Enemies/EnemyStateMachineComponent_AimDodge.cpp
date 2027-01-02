// Steps out of the line of a gun that is pointed at it (Docs/EnemyAI_Design.md 12.27). Not a state: the current state
// pauses, like after a burst of gas, and goes on afterwards.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Weapons/Weapon.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"

bool UEnemyStateMachineComponent::CanAimDodgeInState() const
{
	switch (CurrentState)
	{
	case EEnemyStateType::Attack:
	case EEnemyStateType::Flee:
	case EEnemyStateType::Hide:
	case EEnemyStateType::Recover:
	case EEnemyStateType::Dead:
	case EEnemyStateType::EvadeImpact:
	case EEnemyStateType::BreachDoor:
		return false;
	case EEnemyStateType::InteractEnvironment:
		return !bEnvironmentCommitted;
	case EEnemyStateType::CabinetSearch:
		return CabinetStep == EEnemyCabinetStep::Approach;
	default:
		return true;
	}
}

bool UEnemyStateMachineComponent::CanStartAimDodge() const
{
	// The Enemy has to see the gun itself. A zigzag already keeps it moving across the line of fire.
	if (!CanAimDodgeInState() || !bTargetCurrentlyVisible || !HasTarget() || IsOpeningDoor() || IsZigzagChaseMovementActive() ||
		IsTargetInAttackRange() || FVector::Dist2D(Enemy->GetActorLocation(), TargetActor->GetActorLocation()) < AimDodgeMinimumDistance) { return false; }
	// On its way behind cover it leaves the line of fire anyway.
	if (IsCreeping() && CreepPhase == EEnemyCreepPhase::ToCover) { return false; }
	const UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	if (!Movement || !Movement->IsMovingOnGround()) { return false; }
	const UAnimInstance* Anim = Enemy->GetMesh() ? Enemy->GetMesh()->GetAnimInstance() : nullptr;
	return !Anim || !Enemy->AttackMontage || !Anim->Montage_IsPlaying(Enemy->AttackMontage);
}

bool UEnemyStateMachineComponent::GetPlayerAimLine(FVector& OutOrigin, FVector& OutDirection, bool& bOutAimingDownSights) const
{
	ACharacterPlayer* Player = Cast<ACharacterPlayer>(TargetActor);
	if (!Player || Player->IsDead() || !Player->GetCameraComponent()) { return false; }
	const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
	const AWeapon* Weapon = Inventory && !Inventory->IsGameplayItemInputBlocked() ? Inventory->GetHeldWeapon() : nullptr;
	if (!Weapon) { return false; }
	switch (Weapon->GetCurrentState())
	{
	case EWeaponStateType::WeaponStateType_None:
	case EWeaponStateType::WeaponStateType_Reloading:
	case EWeaponStateType::WeaponStateType_Unequipped:
	case EWeaponStateType::WeaponStateType_Switching:
		return false;
	default:
		break;
	}
	bOutAimingDownSights = Weapon->IsAiming();
	// The gun is lowered while running.
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	if (!bOutAimingDownSights && Movement && Movement->IsRunning()) { return false; }
	// Shots follow the camera.
	OutOrigin = Player->GetCameraComponent()->GetComponentLocation();
	OutDirection = Player->GetCameraComponent()->GetForwardVector();
	return true;
}

bool UEnemyStateMachineComponent::IsHiddenFromAim(const FVector& Origin, const FVector& Point) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyAimDodge), false, Enemy);
	Params.AddIgnoredActor(TargetActor);
	TArray<AActor*> Held; // The gun and what is mounted on it
	TargetActor->GetAttachedActors(Held, true, true);
	Params.AddIgnoredActors(Held);
	return GetWorld()->LineTraceTestByChannel(Origin, Point, ECC_Visibility, Params);
}

bool UEnemyStateMachineComponent::IsAimedAtByPlayer(bool& bOutAimingDownSights) const
{
	FVector Origin, Direction;
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	if (!Capsule || !GetPlayerAimLine(Origin, Direction, bOutAimingDownSights)) { return false; }
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const FVector Middle = Enemy->GetActorLocation();
	const FVector Core(0.f, 0.f, FMath::Max(0.f, Capsule->GetScaledCapsuleHalfHeight() - Radius));
	FVector OnLine, OnBody;
	FMath::SegmentDistToSegmentSafe(Origin, Origin + Direction * AimDodgeMaximumDistance, Middle - Core, Middle + Core, OnLine, OnBody);
	return FVector::Dist(OnLine, OnBody) <= Radius + AimDodgeLineMargin && !IsHiddenFromAim(Origin, OnBody);
}

bool UEnemyStateMachineComponent::UpdateAimDodge(float DeltaTime)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || !IsValid(AIController) || (!bAimDodging && !bDodgePlayerAim))
	{
		StopAimDodge();
		AimNotice = 0.f;
		return false;
	}
	const float Now = GetWorld()->GetTimeSeconds();

	if (!bAimDodging)
	{
		if (Now < AimDodgeReadyAt || !CanStartAimDodge())
		{
			AimNotice = 0.f;
			return false;
		}
		bool bDownSights = false;
		const bool bAimed = IsAimedAtByPlayer(bDownSights);
		const float NoticeTime = FMath::Max(bAimed && bDownSights ? AimDodgeSightsNoticeTime : AimDodgeHipNoticeTime, KINDA_SMALL_NUMBER);
		// The line only brushing past is soon forgotten.
		AimNotice = FMath::Max(0.f, AimNotice + (bAimed ? DeltaTime : -DeltaTime) / NoticeTime);
		if (AimNotice < 1.f - KINDA_SMALL_NUMBER) { return false; }
		AimNotice = 0.f;
		if (!FindAimDodgeGoal(AimDodgeGoal))
		{
			AimDodgeReadyAt = Now + 0.5f; // Nowhere to go. Looks again later.
			return false;
		}
		bAimDodging = true;
		AimDodgeStartedAt = Now;
		AimDodgeMoveID = 0;
		bAimDodgeLeavesPost = CurrentState == EEnemyStateType::Observe && ActiveIntent.bHasGoal && HasStrategicArrived(ActiveIntent.GoalLocation, 80.f);
		if (AimDodgeMontage) { Enemy->PlayAnimMontage(AimDodgeMontage); }
		ApplyStateMovementSpeed(0.f, true);
		UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Dodges the aim of the player"), *GetNameSafe(Enemy));
	}

	// Something more urgent: the new state has asked for its own move.
	if (!CanAimDodgeInState())
	{
		StopAimDodge();
		return false;
	}

	const float Elapsed = Now - AimDodgeStartedAt;
	if (Elapsed >= AimDodgeMaximumDuration || FVector::Dist2D(Enemy->GetNavAgentLocation(), AimDodgeGoal) <= 40.f)
	{
		StopAimDodge();
		if (CurrentState == EEnemyStateType::Observe && bAimDodgeLeavesPost)
		{
			// Goes on watching from here instead of stepping back into the line.
			ActiveIntent.bHasGoal = false;
			StrategyStateStartTime += Elapsed;
			Task_StopMovement();
		}
		else { ResumeStateAfterPause(Elapsed, true); }
		return false;
	}

	HoldTargetMemory(DeltaTime);
	if (bTargetCurrentlyVisible) { RotateToTarget(DeltaTime); }
	const UPathFollowingComponent* PathFollowing = AIController->GetPathFollowingComponent();
	// Noise and damage may change the state meanwhile, and a new state asks for its move at once.
	if (PathFollowing && (AimDodgeMoveID == 0 || PathFollowing->GetCurrentRequestId().GetID() != AimDodgeMoveID))
	{
		AIController->MoveToExactLocationPoint(AimDodgeGoal, 20.f);
		AimDodgeMoveID = PathFollowing->GetCurrentRequestId().GetID();
	}
	return true;
}

void UEnemyStateMachineComponent::StopAimDodge()
{
	if (!bAimDodging) { return; }
	bAimDodging = false;
	AimNotice = 0.f;
	AimDodgeReadyAt = GetWorld()->GetTimeSeconds() + AimDodgeCooldown;
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	if (IsValid(Enemy) && AimDodgeMontage) { Enemy->StopAnimMontage(AimDodgeMontage); }
}

bool UEnemyStateMachineComponent::FindAimDodgeGoal(FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	FVector Origin, Aim;
	bool bDownSights = false;
	if (!Navigation || !Capsule || !GetPlayerAimLine(Origin, Aim, bDownSights)) { return false; }
	Aim = Aim.GetSafeNormal2D();
	if (Aim.IsNearlyZero()) { return false; }

	const FVector Right(-Aim.Y, Aim.X, 0.f);
	const FVector Feet = Enemy->GetNavAgentLocation();
	const auto SideOfLine = [&](const FVector& Point) { return static_cast<float>(FVector::DotProduct(Point - Origin, Right)); };
	const float StartSide = SideOfLine(Feet);
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	// Out of the line for sure, but never asks for more than the shortest step can give.
	const float Clear = FMath::Min(Capsule->GetScaledCapsuleRadius() + AimDodgeLineMargin, AimDodgeMinimumStep * 0.8f);
	// To the side it is already on, or to a random one when the line goes through its middle.
	const float Preferred = FMath::Abs(StartSide) > 15.f ? FMath::Sign(StartSide) : (FMath::RandBool() ? 1.f : -1.f);
	const float LongStep = FMath::Max(AimDodgeMinimumStep, AimDodgeMaximumStep);
	const float WantedStep = FMath::FRandRange(AimDodgeMinimumStep, LongStep);

	float Best = BIG_NUMBER;
	for (const float Side : { Preferred, -Preferred })
	{
		for (const float Turn : { 0.f, 30.f, -30.f }) // Positive: a little toward the player
		{
			const FVector Direction = (Right * Side * FMath::Cos(FMath::DegreesToRadians(Turn)) - Aim * FMath::Sin(FMath::DegreesToRadians(Turn)));
			for (const float Step : { AimDodgeMinimumStep, (AimDodgeMinimumStep + LongStep) * 0.5f, LongStep })
			{
				FNavLocation Candidate;
				if (!Navigation->ProjectPointToNavigation(Feet + Direction * Step, Candidate, FVector(40.f, 40.f, 150.f)) ||
					SideOfLine(Candidate.Location) * Side < Clear || IsLightAvoidedAt(Candidate.Location)) { continue; }
				const FNavPathSharedPtr Path = FindCompletePath(Candidate.Location);
				if (!Path.IsValid() || Path->GetLength() > Step * 1.3f + 40.f || IsClosedDoorOnPath(*Path, false) ||
					IsFireOnPath(*Path) || IsLightOnPath(*Path)) { continue; }

				const FVector Body = Candidate.Location + FVector(0.f, 0.f, HalfHeight);
				const bool bHidden = IsHiddenFromAim(Origin, Body) && IsHiddenFromAim(Origin, Body + FVector(0.f, 0.f, HalfHeight * 0.8f));
				// A place out of sight wins over everything else.
				const float Score = (bHidden ? Path->GetLength() - 10000.f : FMath::Abs(Path->GetLength() - WantedStep)) +
					(Side == Preferred ? 0.f : 200.f) + (Turn == 0.f ? 0.f : Turn > 0.f ? 40.f : 80.f);
				if (Score >= Best) { continue; }
				Best = Score;
				OutLocation = Candidate.Location;
			}
		}
	}
	return Best < BIG_NUMBER;
}
