#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/ThrowMotionSettings.h"
#include "PickupMotionSettings.generated.h"

/** One arm of the pick-up motion. Positions and rotations are in camera axes (X forward, Y right, Z up, cm). */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPickupArmSettings
{
	GENERATED_BODY()

	/** Added to the point the hand reaches for. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FVector ReachOffset = FVector::ZeroVector;

	/** Rotation of the hand bone for an item straight ahead. It is turned towards the real item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FRotator ReachRotation = FRotator::ZeroRotator;

	/** The hand closes halfway between the reached point and this one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FVector Grab = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FRotator GrabRotation = FRotator::ZeroRotator;

	/** Out of view. The item disappears here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FVector Stow = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FRotator StowRotation = FRotator::ZeroRotator;

	/** Point the elbow is turned to. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FVector Elbow = FVector::ZeroVector;

	/** Center of the item in the closed hand, hand bone space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FVector ItemInHand = FVector::ZeroVector;

	/** Rotation of the hand bone around a door handle straight ahead. It is turned towards the real handle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FRotator HandleRotation = FRotator::ZeroRotator;
};

/**
 * Code-driven pick-up motion (see Docs/ItemPickupMotion_Design.md).
 *
 * One hand reaches towards the item, the item is pulled into it, and both leave the view. The item itself is already stored
 * when the motion starts. Times are seconds since the key press and are read from UPickupMotionComponent.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPickupMotionSettings
{
	GENERATED_BODY()

	FPickupMotionSettings();

	/** false: the item disappears at once and is equipped at once, without any motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	bool bEnable = true;

	/** The hand is at its farthest point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0.02"))
	float ReachTime = 0.16f;

	/** The item is in the hand. With bare hands a picked up weapon is equipped from here on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0.03"))
	float GrabTime = 0.22f;

	/** The hand is out of view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0.04"))
	float StowTime = 0.42f;

	/** The arm is back in the pose of the held item. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0.05"))
	float TotalTime = 0.6f;

	/** The item starts to move. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0"))
	float PullDelay = 0.06f;

	/** Half life (s) of the layer after the motion was interrupted, e.g. by firing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Time", meta = (ClampMin = "0.01"))
	float CancelHalfLife = 0.05f;

	/** Farthest distance between shoulder and wrist. The arm is 63 cm long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Reach", meta = (ClampMin = "10", ClampMax = "62"))
	float MaxReach = 54.f;

	/** Wrist to palm: the hand stops this far in front of an item within reach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Reach", meta = (ClampMin = "0"))
	float PalmLength = 9.f;

	/** The hand never reaches for a point closer in front of the camera than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Reach", meta = (ClampMin = "0", ClampMax = "50"))
	float MinForward = 25.f;

	/** The longest side of the item in the hand. Larger ones shrink on the way. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Item", meta = (ClampMin = "1"))
	float MaxHeldSize = 35.f;

	/** Door handles: the hand has reached the handle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Handle", meta = (ClampMin = "0.02"))
	float HandleReachTime = 0.3f;

	/** The fingers close around the handle. The door starts to move afterwards. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Handle", meta = (ClampMin = "0.01"))
	float HandleGripTime = 0.1f;

	/** Half life (s) of the layer after letting go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Handle", meta = (ClampMin = "0.01"))
	float HandleReleaseHalfLife = 0.1f;

	/** Farthest distance between shoulder and wrist while holding a handle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Handle", meta = (ClampMin = "10", ClampMax = "62"))
	float HandleMaxReach = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Pose")
	FPickupArmSettings LeftArm;

	/** Used with bare hands. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup|Pose")
	FPickupArmSettings RightArm;

	const FPickupArmSettings& GetArm(bool bRight) const { return bRight ? RightArm : LeftArm; }

	/** Share of the arm the motion controls. 0 at both ends, so the arm starts and ends in the pose of the other layers. */
	float GetAlpha(float Time) const;

	/** 0 = open hand, 1 = closed around the item. */
	float GetGrip(float Time) const;

	/** How far the item is on its way from the world (0) into the hand (1). */
	float GetPull(float Time) const;

	/**
	 * @param Shoulder	upper arm bone, camera axes. It differs by up to 20 cm between the held items.
	 * @param Item		center of the item, camera axes
	 */
	FThrowArmPose Evaluate(bool bRight, float Time, const FVector& Shoulder, const FVector& Item) const;

	/**
	 * The hand around a door handle, not farther away than HandleMaxReach.
	 * @param bOccupied		the hand holds the flashlight and only touches the handle
	 */
	FThrowArmPose EvaluateHandle(bool bRight, const FVector& Shoulder, const FVector& Handle, bool bOccupied) const;

	void Sanitize();
};
