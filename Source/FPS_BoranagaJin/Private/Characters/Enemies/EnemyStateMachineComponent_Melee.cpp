// Melee weapons of the player (Docs/EnemyAI_Design.md 12.43, Docs/MeleeWeapon_Design.md chapter 6). They make an Enemy stagger
// and push it away for a moment, but never make it flee.

#include "Characters/Enemies/EnemyStateMachineComponent.h"

#include "Animation/AnimSequence.h"
#include "Animations/EnemyAnimInstance.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/Cognition/EnemyEvidence.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Curves/CurveFloat.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

void UEnemyStateMachineComponent::NotifyMeleeHit(const FDamageParams& Damage)
{
	if (!GetWorld() || !IsValid(Enemy) || Enemy->IsDead() || CurrentState == EEnemyStateType::Dead) { return; }
	if (IsImmuneToMelee())
	{
		// No damage, so nothing else tells it. Only the direction, as for other hits.
		if (IsValid(Damage.DamageCauser))
		{
			RememberEvidence(FEnemyEvidence::Toward(EEnemyEvidenceKind::Damage, (Damage.DamageCauser->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D(), 1.f));
		}
		return;
	}

	const FName Bone = Enemy->FindHitBone(Damage.ImpactPoint, Damage.HitDirection, Damage.HitBoneName);
	EEnemyBodyPart Part = Enemy->GetBodyPart(Bone);
	if (Part == EEnemyBodyPart::None) { Part = EEnemyBodyPart::Torso; }
	UEnemyAnimInstance* Anim = Enemy->GetMesh() ? Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance()) : nullptr;
	if (Anim) { Anim->AddHitFlinch(Part, Bone, Damage.HitDirection, HitReaction.FlinchScale); }

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < MeleeStaggerReadyAt || !CanHitStagger()) { return; }
	RecentMeleeHits.RemoveAll([this, Now](const FVector2f& Hit) { return Now - Hit.X > Melee.StaggerMemory; });
	RecentMeleeHits.Emplace(Now, Damage.MeleeStaggerPower);
	float Power = 0.f;
	for (const FVector2f& Hit : RecentMeleeHits) { Power += Hit.Y; }
	if (Power < Melee.StaggerThreshold - UE_KINDA_SMALL_NUMBER) { return; }

	RecentMeleeHits.Reset();
	MeleeStaggerReadyAt = Now + Melee.StaggerCooldown;
	if (Enemy->AttackMontage) { Enemy->StopAnimMontage(Enemy->AttackMontage); }
	StartHitStagger(Melee.StaggerDuration, HitReaction.StaggerAnimation.LoadSynchronous());
	// The blow it was about to strike is lost: the wait before the next one starts again.
	LastAttackTime = Now;
	StartMeleePush(Damage.ImpulseDirection.GetSafeNormal2D(), Damage.ImpulseMagnitude * Melee.PushScale);
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] staggers from a melee hit"), *GetNameSafe(Enemy));
}

void UEnemyStateMachineComponent::StartMeleePush(const FVector& Direction, float Speed)
{
	StopMeleePush();
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	// The speed fades evenly, so the way is half of speed times time.
	const float Way = Speed * FEnemyMeleeSettings::PushTime * 0.5f;
	if (Way <= 1.f || Direction.IsNearlyZero() || !Movement || !Movement->IsMovingOnGround()) { return; }
	const float Room = GetRoomAhead(Direction, Way);
	if (Room <= 1.f) { return; }

	// Not a velocity: the brakes of a standing body would eat it up, and input would turn the body around.
	UCurveFloat* Fade = NewObject<UCurveFloat>(this);
	Fade->FloatCurve.AddKey(0.f, 1.f);
	Fade->FloatCurve.AddKey(1.f, 0.f);
	const TSharedPtr<FRootMotionSource_ConstantForce> Push = MakeShared<FRootMotionSource_ConstantForce>();
	Push->InstanceName = TEXT("MeleePush");
	Push->AccumulateMode = ERootMotionAccumulateMode::Override;
	Push->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Push->Priority = 5;
	Push->Force = Direction * (Speed * Room / Way);
	Push->Duration = FEnemyMeleeSettings::PushTime;
	Push->StrengthOverTime = Fade;
	Push->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Push->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	MeleePushId = Movement->ApplyRootMotionSource(Push);
}

void UEnemyStateMachineComponent::StopMeleePush()
{
	if (MeleePushId == 0) { return; }
	if (UCharacterMovementComponent* Movement = Enemy ? Enemy->GetCharacterMovement() : nullptr) { Movement->RemoveRootMotionSourceByID(MeleePushId); }
	MeleePushId = 0;
}

void UEnemyStateMachineComponent::NotifyAttackBlocked()
{
	// The wait counts from the block instead of the start of the blow. That leaves time to strike back or to get away.
	if (GetWorld()) { LastAttackTime = GetWorld()->GetTimeSeconds(); }
}
