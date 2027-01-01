#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/ThrowMotionSettings.h"
#include "MeleeMotionSettings.generated.h"

/** Times of one swing (s). */
struct FMeleeSwingTiming
{
	float WindUp = 0.16f;
	float Hit = 0.1f;
	float Recovery = 0.34f;

	float GetHitEnd() const { return WindUp + Hit; }
	float GetTotal() const { return WindUp + Hit + Recovery; }
};

/**
 * Code-driven arm motion of melee weapons (Docs/MeleeWeapon_Design.md chapter 10). Poses are in camera axes (X forward,
 * Y right, Z up, cm) and made for the right hand. The left hand uses the mirrored pose. Key times are not used:
 * they come from the times of the weapon, so what is seen and what is hit agree.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FMeleeMotionSettings
{
	GENERATED_BODY()

	FMeleeMotionSettings();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee")
	FThrowPoseKey Ready;
	/** Out of view: before the weapon is taken out and after it is put away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee")
	FThrowPoseKey Lowered;

	/** Swing from right to left. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey WindUpRight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey ImpactRight;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey FollowRight;

	/** And back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey WindUpLeft;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey ImpactLeft;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Swing")
	FThrowPoseKey FollowLeft;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Guard")
	FThrowPoseKey Guard;
	/** Pushed back by a blocked blow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Guard")
	FThrowPoseKey GuardHit;
	/** Off a wall or an Enemy that does not feel it, and after the guard broke. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Guard")
	FThrowPoseKey Bounce;

	/** How long the guard takes to come back after a blocked blow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Motion", meta = (ClampMin = "0.05", Units = "s"))
	float GuardHitTime = 0.35f;

	/** Quick melee: where the gun goes, camera axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Quick")
	FVector GunLowerLocation = FVector(-4.f, 5.f, -13.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Quick")
	FRotator GunLowerRotation = FRotator(-18.f, 12.f, 8.f);
	/** Half life (s) of the left arm and the gun going there and back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee|Quick", meta = (ClampMin = "0.01"))
	float QuickHalfLife = 0.035f;

	FThrowArmPose EvaluateSwing(bool bFromRight, const FMeleeSwingTiming& Timing, float Age) const;
	/** From the bounce back to Ready. */
	FThrowArmPose EvaluateBounce(float Age, float Duration) const;
	/** @param TimeSinceBlock negative: nothing was blocked. */
	FThrowArmPose EvaluateGuard(float TimeSinceBlock) const;
	FThrowArmPose EvaluateSwitch(bool bEquip, float Age, float Duration) const;
	static FThrowArmPose ToPose(const FThrowPoseKey& Key);
	/** Right arm <-> left arm. The bones of the left arm point the other way. */
	static FThrowArmPose Mirror(const FThrowArmPose& Pose);

	void Sanitize();
};
