// Body part reactions to bullets (Docs/EnemyAI_Design.md 12.28). Every hit makes the part flinch. Several hits on the same
// part within a few seconds cause a big reaction. The stagger is not a state: the current state pauses, like after a burst of gas.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimSequence.h"
#include "Animations/EnemyAnimInstance.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	/** Pellets of one shot arrive within this time. */
	constexpr float SameShotTime = 0.05f;
}

void UEnemyStateMachineComponent::NotifyBodyPartHit(FName Bone, const FVector& Direction)
{
	const UWorld* World = GetWorld();
	if (!HitReaction.bEnabled || !World || !IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead) { return; }
	const EEnemyBodyPart Part = Enemy->GetBodyPart(Bone);
	if (Part == EEnemyBodyPart::None) { return; }

	const float Now = World->GetTimeSeconds();
	UEnemyAnimInstance* Anim = Enemy->GetMesh() ? Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance()) : nullptr;
	if (Anim) { Anim->AddHitFlinch(Part, Bone, Direction, HitReaction.FlinchScale); }

	const bool bLeg = Part == EEnemyBodyPart::LegLeft || Part == EEnemyBodyPart::LegRight;
	if (bLeg) { LegSlowUntil = Now + HitReaction.LegSlowDuration; }

	const int32 Index = static_cast<int32>(Part);
	if (Now < BigHitReactionReadyAt[Index]) { return; }
	TArray<float>& Hits = RecentPartHits[Index];
	Hits.RemoveAll([this, Now](float Time) { return Now - Time > HitReaction.HitMemory; });
	int32 SameShot = 0;
	for (const float Time : Hits) { SameShot += Now - Time <= SameShotTime ? 1 : 0; }
	if (SameShot >= HitReaction.MaximumHitsPerShot) { return; }
	Hits.Add(Now);

	const bool bArm = Part == EEnemyBodyPart::ArmLeft || Part == EEnemyBodyPart::ArmRight;
	const int32 Needed = Part == EEnemyBodyPart::Head ? HitReaction.HeadHits : bArm ? HitReaction.ArmHits : bLeg ? HitReaction.LegHits : HitReaction.TorsoHits;
	if (Needed <= 0 || Hits.Num() < Needed) { return; }
	Hits.Reset();
	BigHitReactionReadyAt[Index] = Now + HitReaction.BigReactionCooldown;
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Big hit reaction: %s"), *GetNameSafe(Enemy), *StaticEnum<EEnemyBodyPart>()->GetNameStringByValue(Index));

	if (bLeg)
	{
		LimpUntil = Now + HitReaction.LegStaggerDuration + HitReaction.LimpDuration;
		StartHitStagger(HitReaction.LegStaggerDuration, HitReaction.LegStaggerAnimation.LoadSynchronous());
		return;
	}
	if (Part != EEnemyBodyPart::Torso)
	{
		// The blow it was about to strike is lost: the wait before the next one starts again.
		if (Enemy->AttackMontage) { Enemy->StopAnimMontage(Enemy->AttackMontage); }
		CancelAttackAction();
		LastAttackTime = Now;
	}
	if (bArm)
	{
		ArmWeakUntil = Now + HitReaction.ArmWeakDuration;
		return;
	}
	StartHitStagger(Part == EEnemyBodyPart::Head ? HitReaction.HeadStaggerDuration : HitReaction.TorsoStaggerDuration, HitReaction.StaggerAnimation.LoadSynchronous());
}

bool UEnemyStateMachineComponent::CanHitStagger() const
{
	return !IsDefensiveState() && CurrentState != EEnemyStateType::Dead && !IsTraversing() && !bFlashStunned && !bGasPanicking && !bEvadingFire && !bEvadingLight && !IsPullingPlayer() &&
		!(CurrentState == EEnemyStateType::InteractEnvironment && bEnvironmentCommitted);
}

void UEnemyStateMachineComponent::StartHitStagger(float Duration, UAnimSequence* Animation)
{
	if (Duration <= 0.f || !CanHitStagger()) { return; }
	const float Now = GetWorld()->GetTimeSeconds();
	StopAimDodge();
	CancelAttackAction();
	if (!bHitStaggering) { HitStaggerStartedAt = Now; }
	bHitStaggering = true;
	HitStaggerUntil = FMath::Max(HitStaggerUntil, Now + Duration);
	bWaitingForFire = false;
	if (IsOpeningDoor()) { CancelDoorOpen(); }
	if (UEnemyAnimInstance* Anim = Enemy->GetMesh() ? Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance()) : nullptr) { Anim->PlayHitStagger(Animation, Duration); }
	Task_StopMovement();
	ApplyStateMovementSpeed(0.f, true);
}

bool UEnemyStateMachineComponent::UpdateHitStagger(float DeltaTime)
{
	if (!bHitStaggering) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (!IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead || bEvadingFire || bEvadingLight)
	{
		StopHitStagger();
		return false;
	}
	if (Now < HitStaggerUntil)
	{
		// The same hit may have made it flee. It runs after the stagger.
		Task_StopMovement();
		HoldTargetMemory(DeltaTime);
		return true;
	}
	StopHitStagger();
	bForceCombatDodgeRepath = true; // The path of a zigzag was dropped.
	ResumeStateAfterPause(Now - HitStaggerStartedAt, true);
	return false;
}

void UEnemyStateMachineComponent::StopHitStagger()
{
	if (!bHitStaggering) { return; }
	bHitStaggering = false;
	HitStaggerUntil = -BIG_NUMBER;
	StopMeleePush();
	GetWorld()->GetTimerManager().UnPauseTimer(TargetDurationTimerHandle);
}

float UEnemyStateMachineComponent::GetLegHitSpeedScale() const
{
	if (!GetWorld()) { return 1.f; }
	const float Now = GetWorld()->GetTimeSeconds();
	return FMath::Min(Now < LimpUntil ? HitReaction.LimpSpeedScale : 1.f, Now < LegSlowUntil ? HitReaction.LegSlowSpeedScale : 1.f);
}

float UEnemyStateMachineComponent::GetAttackCooldown() const
{
	return Enemy->AttackCooldown * (GetWorld() && GetWorld()->GetTimeSeconds() < ArmWeakUntil ? HitReaction.ArmAttackCooldownScale : 1.f);
}

FString UEnemyStateMachineComponent::DescribeHitReaction() const
{
	if (!GetWorld()) { return FString(); }
	const float Now = GetWorld()->GetTimeSeconds();
	TArray<FString> Words;
	if (bHitStaggering) { Words.Add(TEXT("stagger")); }
	if (Now < LimpUntil) { Words.Add(TEXT("limp")); }
	else if (Now < LegSlowUntil) { Words.Add(TEXT("leg slow")); }
	if (Now < ArmWeakUntil) { Words.Add(TEXT("arm weak")); }
	return FString::Join(Words, TEXT(", "));
}
