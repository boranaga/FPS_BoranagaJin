// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Characters/Enemies/EnemyAttackSettings.h"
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

/** Where hands and feet hold a ladder, in the space of the mesh. */
struct FEnemyClimbPose
{
	struct FLimb
	{
		/** Bones of the limb: upper, lower, end. */
		FName Bones[3];
		FVector Target = FVector::ZeroVector;
		/** The elbow or the knee points there. */
		FVector Pole = FVector::ForwardVector;
		float Weight = 0.f;
	};
	FLimb Limbs[4];
	float Weight = 0.f;
	/** The hips go down this far (cm), the feet stay. */
	float Squat = 0.f;
	/** Crouched walk: 0..1. Low hips, the back almost level. */
	float Crouch = 0.f;

	static constexpr float BlendTime = 0.15f;
	static constexpr float CrouchTime = 0.25f;
};

/** On hands and feet along a surface, in the space of the mesh: ahead is +Y, the surface is Z = 0. */
struct FEnemyCrawlPose
{
	struct FLimb
	{
		/** Where the hand or foot is (world space). It stays there until its next step. */
		FVector Planted = FVector::ZeroVector;
		FVector Normal = FVector::UpVector;
		FVector From = FVector::ZeroVector;
		FVector FromNormal = FVector::UpVector;
		/** Its place beside the body now, and how fast that moves. */
		FVector Home = FVector::ZeroVector;
		FVector HomeVelocity = FVector::ZeroVector;
		/** 1: planted. */
		float Step = 1.f;

		/** For the pose: wrist or ankle, and out of the surface. */
		FVector Target = FVector::ZeroVector;
		FVector TargetNormal = FVector::UpVector;
	};
	/** Left hand, right hand, left foot, right foot. */
	FLimb Limbs[4];
	float Weight = 0.f;
	/** The back bends sideways towards the hand that reaches ahead (degrees). */
	float Sway = 0.f;
	/** Lies on its belly, dead: 0..1. */
	float Limp = 0.f;
	/** Keeps its limbs close to the body, in a vent: 0..1. */
	float Narrow = 0.f;

	static constexpr float LeaveTime = 0.25f;
};

/** One moment of a blow, in the space of the mesh: ahead is +Y, the left side is +X. */
struct FEnemyAttackPose
{
	struct FArm
	{
		/** From the shoulder, in lengths of the arm: X out to its own side, Y to the target, Z up. */
		FVector Hand = FVector::YAxisVector;
		FVector Elbow = FVector::YAxisVector;
		/** 1: no farther than the target. */
		float Reach = 0.f;
	};
	/** Left, right. */
	FArm Arms[2];
	FVector Aim = FVector::ZeroVector;
	float Weight = 0.f;
	/** The chest turns to the right, bends forward (degrees). */
	float Twist = 0.f;
	float Lean = 0.f;
	/** The hips go down this far, the feet stay. */
	float Squat = 0.f;
	/** The step: how far the left and the right foot are away from where the clip has them. */
	FVector Feet[2] = { FVector::ZeroVector, FVector::ZeroVector };

	/** A cancelled blow. */
	static constexpr float CancelTime = 0.15f;
};

/** The head turns to the player, in the space of the mesh: ahead is +Y, the left side is +X. */
struct FEnemyHeadLook
{
	/** Away from ahead (degrees): to the left, and up. Follows the player with a delay. */
	float Yaw = 0.f;
	float Pitch = 0.f;
	/** 0: the head as the animation has it. */
	float Weight = 0.f;
	bool bLooks = false;

	FVector GetDirection() const
	{
		const float Side = FMath::DegreesToRadians(Yaw), Up = FMath::DegreesToRadians(Pitch);
		return FVector(FMath::Sin(Side) * FMath::Cos(Up), FMath::Cos(Side) * FMath::Cos(Up), FMath::Sin(Up));
	}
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
	const FEnemyClimbPose& GetClimbPose() const { return ClimbPose; }
	/** Hands on the door of a cabinet or on the player in it. */
	const FEnemyClimbPose& GetReachPose() const { return ReachPose; }
	const FEnemyCrawlPose& GetCrawlPose() const { return CrawlPose; }
	const FEnemyAttackPose& GetAttackPose() const { return AttackPose; }
	float GetJumpWeight() const { return JumpWeight; }
	const FEnemyHeadLook& GetHeadLook() const { return HeadLook; }

protected:
	/** The head turns to the face of the player while the Enemy sees the player and its body faces that way. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look")
	bool bLookAtPlayer = true;
	/** The body faces the player while the player is within this angle of ahead. It looks away 15 degrees later. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look", meta = (ClampMin = "0.0", ClampMax = "160.0", Units = "deg"))
	float LookFacingAngle = 90.f;
	/** The head turns no farther than this from ahead. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look", meta = (ClampMin = "0.0", ClampMax = "80.0", Units = "deg"))
	float LookMaxYaw = 65.f;
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look", meta = (ClampMin = "0.0", ClampMax = "60.0", Units = "deg"))
	float LookMaxPitch = 45.f;
	/** How fast the head follows the player. Higher is faster. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look", meta = (ClampMin = "0.1"))
	float LookFollowSpeed = 8.f;
	/** Time to turn to the player, and back. */
	UPROPERTY(EditDefaultsOnly, Category = "Enemy|Head Look", meta = (ClampMin = "0.01", Units = "s"))
	float LookBlendTime = 0.35f;

	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

private:
	TArray<FEnemyHitFlinch> HitFlinches;
	FEnemyHitStagger HitStagger;
	void UpdateClimbPose(float DeltaSeconds);
	FEnemyClimbPose ClimbPose;
	void UpdateReachPose(float DeltaSeconds);
	FEnemyClimbPose ReachPose;
	/** How far it goes down to press a low button. */
	float PressSquat = 0.f;
	void UpdateCrawlPose(float DeltaSeconds);
	/** The next place on the surface for a limb whose own place is Home. */
	void FindCrawlHold(const FVector& Home, FVector& OutPlace, FVector& OutNormal) const;
	FEnemyCrawlPose CrawlPose;
	/** The arms and the back of a blow, computed from the motion the state machine chose. */
	void UpdateAttackPose(float DeltaSeconds);
	FEnemyAttackPose AttackPose;
	void UpdateHeadLook(float DeltaSeconds);
	FEnemyHeadLook HeadLook;
	/** Over the pose of the blueprint while it jumps. */
	void UpdateJumpPose(float DeltaSeconds, bool bInAir);
	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> JumpAnimation;
	float JumpAge = 0.f;
	float JumpWeight = 0.f;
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

	/** Chooses the clip in the blueprint. Idle while it stands still in a fight. */
	UPROPERTY(BlueprintReadOnly, Category = "Enemy|Animation")
	EEnemyStateType EnemyState = EEnemyStateType::Idle;

public:
	void PlayAttackMontage(UAnimMontage* AttackMontage);
	void PlayHitReactMontage(UAnimMontage* HitReactMontage);
	void PlayDeathMontage(UAnimMontage* DeathMontage);
};
