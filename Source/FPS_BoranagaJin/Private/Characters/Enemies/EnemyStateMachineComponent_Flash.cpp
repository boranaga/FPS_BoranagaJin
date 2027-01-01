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
	StartleOffLadder();
	StopAimDodge();
	StopHitStagger();
	CancelAttackAction();
	if (!bFlashStunned)
	{
		bFlashStunned = true;
		// The flash takes over from a gas panic and resumes the state after both.
		FlashStunStartedAt = bGasPanicking ? GasPanicStartedAt : Now;
		if (bGasPanicking) { StopGasPanic(); }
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

void UEnemyStateMachineComponent::HoldTargetMemory(float DeltaTime)
{
	if (bTargetCurrentlyVisible || !bHasLastSeenTargetLocation) { return; }
	LastSeenTargetTime = FMath::Min(GetWorld()->GetTimeSeconds(), LastSeenTargetTime + DeltaTime);
	GetWorld()->GetTimerManager().PauseTimer(TargetDurationTimerHandle);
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
		HoldTargetMemory(DeltaTime);
		return true;
	}

	bFlashStunned = false;
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
	if (!bDead) { ResumeStateAfterPause(Now - FlashStunStartedAt, true); }
	return false;
}
