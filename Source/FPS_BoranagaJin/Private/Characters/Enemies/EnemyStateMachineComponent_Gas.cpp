// Reaction to a sudden burst of gas from a pipe (Docs/EnemyAI_Design.md 12.21). Not a state: the current state pauses,
// like after a flashbang. The Enemy flinches, staggers out of the jet and sees nothing for a while.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimMontage.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "Objects/Fire/FireSubsystem.h"
#include "TimerManager.h"

bool UEnemyStateMachineComponent::CanBeSurprisedByGas(float LeakAge) const
{
	return bReactToGasBurst && GetWorld() && LeakAge <= GasSurpriseWindow && GetWorld()->GetTimeSeconds() >= GasPanicReadyAt &&
		!bGasPanicking && !bFlashStunned && !bEvadingFire && IsValid(Enemy) && !Enemy->IsDead() && CurrentState != EEnemyStateType::Dead;
}

void UEnemyStateMachineComponent::ApplyGasBurst(const FGasJet& Jet, float LeakAge)
{
	if (!CanBeSurprisedByGas(LeakAge)) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	GasPanicReadyAt = Now + GasPanicCooldown;
	GasBlindUntil = FMath::Max(GasBlindUntil, Now + GasBlindDuration);
	// Remembers where the player was last seen. The controller gives the sight back when the blindness ends.
	if (GasBlindDuration > 0.f && bTargetCurrentlyVisible) { OnTargetMissed(); }
	if (GasPanicDuration <= 0.f) { return; }

	StartleOffLadder();
	StopAimDodge();
	StopHitStagger();
	bGasPanicking = true;
	GasPanicStartedAt = Now;
	GasPanicJet = Jet;
	GasPanicMoveID = 0;
	bHasGasPanicExit = false;
	bWaitingForFire = false;
	if (IsOpeningDoor()) { CancelDoorOpen(); }
	if (Enemy->AttackMontage) { Enemy->StopAnimMontage(Enemy->AttackMontage); }
	CancelAttackAction();
	if (GasPanicMontage) { Enemy->PlayAnimMontage(GasPanicMontage); }
	if (GasPanicSound) { UGameplayStatics::SpawnSoundAttached(GasPanicSound, Enemy->GetRootComponent()); }
	Task_StopMovement();
	ApplyStateMovementSpeed(0.f, true);
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Surprised by gas"), *GetNameSafe(Enemy));
}

bool UEnemyStateMachineComponent::IsGasBlind() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < GasBlindUntil;
}

bool UEnemyStateMachineComponent::UpdateGasPanic(float DeltaTime)
{
	if (!bGasPanicking) { return false; }
	if (!IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead || bEvadingFire)
	{
		// Out of a fire first: that move has already started.
		StopGasPanic();
		return false;
	}

	const float Elapsed = GetWorld()->GetTimeSeconds() - GasPanicStartedAt;
	if (Elapsed >= GasPanicDuration)
	{
		StopGasPanic();
		ResumeStateAfterPause(Elapsed, true);
		return false;
	}

	HoldTargetMemory(DeltaTime);
	if (Elapsed < GasFlinchDuration)
	{
		// Noise and damage may still change the state meanwhile, and a new state asks for its move at once.
		Task_StopMovement();
		return true;
	}

	if (!bHasGasPanicExit)
	{
		bHasGasPanicExit = true;
		if (!FindGasExit(GasPanicExit)) { GasPanicExit = Enemy->GetNavAgentLocation(); }
	}
	const UPathFollowingComponent* PathFollowing = IsValid(AIController) ? AIController->GetPathFollowingComponent() : nullptr;
	if (!PathFollowing) { return true; }
	if (FVector::Dist2D(Enemy->GetNavAgentLocation(), GasPanicExit) <= 25.f)
	{
		Task_StopMovement();
	}
	else if (GasPanicMoveID == 0 || PathFollowing->GetCurrentRequestId().GetID() != GasPanicMoveID)
	{
		AIController->MoveToExactLocationPoint(GasPanicExit, 10.f);
		GasPanicMoveID = PathFollowing->GetCurrentRequestId().GetID();
	}
	return true;
}

void UEnemyStateMachineComponent::StopGasPanic()
{
	bGasPanicking = false;
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	if (IsValid(Enemy) && GasPanicMontage) { Enemy->StopAnimMontage(GasPanicMontage); }
}

float UEnemyStateMachineComponent::GetGasPanicSpeed() const
{
	const float Moving = GetWorld()->GetTimeSeconds() - GasPanicStartedAt - GasFlinchDuration;
	// Uneven steps instead of an even walk.
	return Moving < 0.f ? 0.f : GasPanicMovementSpeed * (0.4f + 0.6f * FMath::Abs(FMath::Cos(UE_PI * Moving / 0.45f)));
}

bool UEnemyStateMachineComponent::FindGasExit(FVector& OutLocation) const
{
	const UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	if (!Navigation || !Capsule) { return false; }

	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();
	const FVector Feet = Enemy->GetNavAgentLocation();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius() + 15.f;
	const float DistanceToLeak = FVector::Dist2D(Feet, GasPanicJet.Origin);
	float Best = BIG_NUMBER;
	for (float Distance = 100.f; Distance <= 400.f; Distance += 50.f)
	{
		// A way out that is this close cannot be beaten by the next ring.
		if (Best <= Distance) { break; }
		for (int32 Index = 0; Index < 12; ++Index)
		{
			FNavLocation Candidate;
			const FVector Point = Feet + FVector(FVector2D(1.0, 0.0).GetRotated(30.0 * Index) * Distance, 0.f);
			if (!Navigation->ProjectPointToNavigation(Point, Candidate, FVector(30.f, 30.f, 150.f)) ||
				GasPanicJet.Touches(Candidate.Location + FVector(0.f, 0.f, HalfHeight), HalfHeight, Radius) ||
				(Fires && Fires->FindFireAt(Candidate.Location, 60.f))) { continue; }
			const FNavPathSharedPtr Path = FindCompletePath(Candidate.Location);
			if (!Path.IsValid() || IsClosedDoorOnPath(*Path, false)) { continue; }
			// Rather away from the leak than past it.
			const float Score = Path->GetLength() + FMath::Max(0.f, DistanceToLeak - static_cast<float>(FVector::Dist2D(Candidate.Location, GasPanicJet.Origin)));
			if (Score >= Best) { continue; }
			Best = Score;
			OutLocation = Candidate.Location;
		}
	}
	return Best < BIG_NUMBER;
}
