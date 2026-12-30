// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Characters/Enemies/EnemyHitReactionTypes.h"
#include "Characters/Enemies/EnemyStateType.h"
#include "EnemyAnimInstance.generated.h"

class AEnemyBase;
class UCharacterMovementComponent;

/** A body part that is knocked back by a bullet and returns. */
struct FEnemyHitFlinch
{
	EEnemyBodyPart Part = EEnemyBodyPart::None;
	/** Bones that turn, from the body outward, and by how much (degrees). */
	FName Bones[2];
	float Angles[2] = { 0.f, 0.f };
	/** Flight of the bullet in the space of the mesh. */
	FVector Direction = FVector::ForwardVector;
	float Age = 0.f;

	static constexpr float Rise = 0.05f;
	static constexpr float Return = 0.3f;
	float GetWeight() const { return Age < Rise ? Age / Rise : FMath::Square(FMath::Clamp(1.f - (Age - Rise) / Return, 0.f, 1.f)); }
};

/** Whole body animation during a stagger. */
struct FEnemyHitStagger
{
	TObjectPtr<UAnimSequence> Animation;
	float Age = 0.f;
	float Duration = 0.f;
	float PlayRate = 1.f;

	static constexpr float BlendIn = 0.08f;
	static constexpr float BlendOut = 0.2f;
	float GetWeight() const { return Animation ? FMath::Min(FMath::Clamp(Age / BlendIn, 0.f, 1.f), FMath::Clamp((Duration + BlendOut - Age) / BlendOut, 0.f, 1.f)) : 0.f; }
};

UCLASS()
class FPS_BORANAGAJIN_API UEnemyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;

	/** The part that was hit is knocked along Direction (world space). Drawn over the animation blueprint. */
	void AddHitFlinch(EEnemyBodyPart Part, FName HitBone, const FVector& Direction, float Scale);
	void PlayHitStagger(UAnimSequence* Animation, float Duration);
	const TArray<FEnemyHitFlinch>& GetHitFlinches() const { return HitFlinches; }
	const FEnemyHitStagger& GetHitStagger() const { return HitStagger; }

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
	TArray<FEnemyHitFlinch> HitFlinches;
	FEnemyHitStagger HitStagger;
	/** Keeps the animation of HitStagger loaded. */
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> StaggerAnimation;

private:
	UPROPERTY()
	TObjectPtr<AEnemyBase> EnemyCharacter;

	UPROPERTY()
	TObjectPtr<UCharacterMovementComponent> MovementComponent;

public:
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Animation")
	float GroundSpeed = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Animation")
	bool bIsFalling = false;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Animation")
	bool bIsDead = false;

	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Animation")
	EEnemyStateType EnemyState = EEnemyStateType::Idle;

public:
	void PlayAttackMontage(UAnimMontage* AttackMontage);
	void PlayHitReactMontage(UAnimMontage* HitReactMontage);
	void PlayDeathMontage(UAnimMontage* DeathMontage);
};
