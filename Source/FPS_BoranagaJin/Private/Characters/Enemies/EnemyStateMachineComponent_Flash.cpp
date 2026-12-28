// Reaction to a flashbang (Docs/ThrowableWeapon_Analysis.md). Not a state: the current state pauses, like while opening a door.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimMontage.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UEnemyStateMachineComponent::ApplyFlashBlind(float Duration, bool bStun)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || !GetWorld() || !FMath::IsFinite(Duration) || Duration <= 0.f) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	FlashBlindUntil = FMath::Max(FlashBlindUntil, Now + Duration);
	// Remembers where the player was last seen. The controller gives the sight back when the blindness ends.
	if (bTargetCurrentlyVisible) { OnTargetMissed(); }
	if (!bStun) { return; }

	FlashStunUntil = FMath::Max(FlashStunUntil, Now + Duration);
	if (!bFlashStunned)
	{
		bFlashStunned = true;
		FlashStunStartedAt = Now;
		if (IsOpeningDoor()) { CancelDoorOpen(); }
		if (Enemy->AttackMontage) { Enemy->StopAnimMontage(Enemy->AttackMontage); }
	}
	Task_StopMovement();
	ApplyStateMovementSpeed(0.f, true);
}

bool UEnemyStateMachineComponent::IsFlashBlind() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < FlashBlindUntil;
}

bool UEnemyStateMachineComponent::UpdateFlashStun(float DeltaTime)
{
	if (!bFlashStunned) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bDead = !IsValid(Enemy) || Enemy->IsDead();
	if (!bDead && Now < FlashStunUntil)
	{
		// Noise and damage may still change the state meanwhile, and a new state asks for its move at once.
		Task_StopMovement();
		if (!bTargetCurrentlyVisible && bHasLastSeenTargetLocation)
		{
			LastSeenTargetTime = FMath::Min(Now, LastSeenTargetTime + DeltaTime);
			GetWorld()->GetTimerManager().PauseTimer(TargetDurationTimerHandle);
		}
		return true;
	}

	bFlashStunned = false;
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	if (!bDead) { ResumeStateAfterPause(Now - FlashStunStartedAt, true); }
	return false;
}
