#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/WeaponSprintSettings.h"
#include "ThrowMotionSettings.generated.h"

/**
 * Code-driven throw motion (see Docs/ProceduralThrow_Design.md).
 *
 * A throw is a few key poses per arm joined by Hermite curves. Poses are in camera axes (X forward, Y right, Z up, cm).
 * The time is read from the timers of AThrowableWeapon, so the hand opens in the frame the projectile is launched.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowPoseKey
{
	GENERATED_BODY()

	/** Key time, 0 = click, 1 = end of the throw. Not used by the hold poses. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw", meta = (ClampMin = "0", ClampMax = "1"))
	float Time = 0.f;

	/** Wrist position. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FVector Hand = FVector::ZeroVector;

	/** Rotation of the hand bone in camera axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FRotator Rotation = FRotator::ZeroRotator;

	/** Point the elbow is turned to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FVector Elbow = FVector::ZeroVector;

	FThrowPoseKey() = default;
	FThrowPoseKey(float InTime, const FVector& InHand, const FRotator& InRotation, const FVector& InElbow)
		: Time(InTime), Hand(InHand), Rotation(InRotation), Elbow(InElbow) {}
};

/** One arm from the click to the moment it is out of view. The hold pose follows at time 1. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowArmTrack
{
	GENERATED_BODY()

	/** Also the pose while aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowPoseKey Aim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowPoseKey WindUp;

	/** The projectile is launched here, whatever ThrowReleaseDelay is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowPoseKey Release;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowPoseKey Follow;

	/** Out of view. The next grenade appears in the hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowPoseKey Lower;

	void Sanitize();
};

/** Evaluated pose of one arm, camera axes. */
struct FThrowArmPose
{
	FVector Hand = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	FVector Elbow = FVector::ZeroVector;
};

namespace ThrowMotion
{
	/**
	 * Hermite curve through the keys, which are in the order of their times. Stays at the first and the last key outside of them.
	 * @param VelocityKey the curve goes through this key with Velocity. Otherwise it does not run past its keys.
	 */
	FPS_BORANAGAJIN_API FThrowArmPose EvaluateKeys(TConstArrayView<FThrowPoseKey> Keys, float KeyTime, int32 VelocityKey = INDEX_NONE, const FVector& Velocity = FVector::ZeroVector);
}

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowMotionSettings
{
	GENERATED_BODY()

	FThrowMotionSettings();

	/** false: the throw montages of the weapon are played instead, and the launch works as before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	bool bEnable = true;

	/** Right hand while the throwable is just held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FThrowPoseKey RightHold;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FThrowPoseKey LeftHold;

	/** Right hand, fire mode Upward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FThrowArmTrack Overhand;

	/** Right hand, fire mode Downward. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FThrowArmTrack Underhand;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FThrowArmTrack LeftHand;

	/** Moves the left shoulder (cm, camera axes). The base pose has it in front of the right one, in view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Pose")
	FVector LeftShoulderOffset = FVector(-12.f, 0.f, -4.f);

	/** Speed (cm/s) of the hand at the release, along the throw direction, when a throw takes 1 s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion", meta = (ClampMin = "0"))
	float ReleaseHandSpeed = 430.f;

	/** Half life (s) of what is left of the old pose after aiming, throwing or a cancel changed the target pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion", meta = (ClampMin = "0.01"))
	float TransitionHalfLife = 0.06f;

	/** Half life (s) of the whole layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion", meta = (ClampMin = "0.01"))
	float EnterHalfLife = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion", meta = (ClampMin = "0.01"))
	float ExitHalfLife = 0.06f;

	/** Time (s) the fingers take to open after the release. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion", meta = (ClampMin = "0.01"))
	float GripOpenTime = 0.05f;

	/**
	 * Throwable in the hand, hand_r space. The location is also where the projectile starts at the release. Rotation and scale
	 * place the projectile mesh in the hand, which is shown until the throwable has a HandMesh of its own.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Motion")
	FTransform GrenadeInHand = FTransform(FRotator::ZeroRotator, FVector(-10.5f, 5.5f, 1.5f), FVector(0.75f, 0.75f, 0.95f));

	/** Footstep motion of the right hand. FiringMotionScale applies while throwing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Locomotion")
	FWeaponGaitMotionSettings WalkMotion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Locomotion")
	FWeaponGaitMotionSettings CrouchMotion = FWeaponGaitMotionSettings::MakeCrouchDefault();

	/** Sprinting with the throwable held: the left arm swings like a bare one, the right arm like with a one-handed weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw|Locomotion")
	FOneHandedSprintSettings SprintMotion;

	const FThrowArmTrack& GetRightTrack(bool bOverhand) const { return bOverhand ? Overhand : Underhand; }

	/** Seconds since the click -> key time. ReleaseDelay always maps to the Release key, so the pose and the launch agree. */
	float GetKeyTime(bool bOverhand, float Elapsed, float ReleaseDelay, float Duration) const;

	/** @param ThrowDirection	camera axes. The hand moves along it at the release. */
	FThrowArmPose EvaluateRight(bool bOverhand, float KeyTime, const FVector& ThrowDirection) const;
	FThrowArmPose EvaluateLeft(float KeyTime) const;

	/** Center of the throwable at the release, camera axes. */
	FVector GetReleasePoint(bool bOverhand) const;

	void Sanitize();
};
