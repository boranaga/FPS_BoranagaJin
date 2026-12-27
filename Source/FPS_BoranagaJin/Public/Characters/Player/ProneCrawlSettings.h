#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/ThrowMotionSettings.h"
#include "ProneCrawlSettings.generated.h"

/**
 * Code-driven arm crawl while prone (see Docs/Prone_System.md).
 *
 * Positions are in the crawl frame: origin at the camera, X forward and Y right along the ground, Z up, cm. The frame turns
 * with the view yaw and with ViewPitchFollow of the view pitch. The values are those of the right arm, the left arm is the
 * mirror image (Y, yaw and roll change sign).
 *
 * One cycle of the shared stride phase is one pull of each arm: the right hand is set down at phase 0, the left one at 0.5,
 * the same moments as the footsteps. While a hand is down it moves back exactly as far as the body moves forward, so it
 * stays on the same spot of the ground.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FProneCrawlSettings
{
	GENERATED_BODY()

	FProneCrawlSettings();

	/** false: the arms keep the pose of the held item while prone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone")
	bool bEnable = true;

	/** Half life (s) of the layer when lying down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Blend", meta = (ClampMin = "0.01"))
	float EnterHalfLife = 0.12f;

	/** Half life (s) when getting up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Blend", meta = (ClampMin = "0.01"))
	float ExitHalfLife = 0.1f;

	/** Half life (s) of letting go of the crawl with a held item, e.g. to fire, aim or reload, and of taking it up again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Blend", meta = (ClampMin = "0.01"))
	float BusyHalfLife = 0.07f;

	/** Share of the view pitch the crawl frame follows. 0 = the hands stay on the ground, 1 = they turn with the view like a weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Frame", meta = (ClampMin = "0", ClampMax = "1"))
	float ViewPitchFollow = 0.3f;

	/** Share of the view bob the arms follow. Low, so a planted hand does not swim on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Frame", meta = (ClampMin = "0", ClampMax = "1"))
	float CameraBobFollow = 0.2f;

	/** Farthest distance between shoulder and wrist. The arm is 63 cm long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Frame", meta = (ClampMin = "10", ClampMax = "62"))
	float MaxReach = 58.f;

	/** Share of the cycle a hand is on the ground, pulling. The rest is the reach forward. Above 0.5 both hands are down for a moment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl", meta = (ClampMin = "0.2", ClampMax = "0.8"))
	float PlantShare = 0.55f;

	/** Right hand where it is set down, crawl frame. Z is the height of the hand on the ground below the eye. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl")
	FVector Plant = FVector(66.f, 21.f, -29.f);

	/** Highest point of the reach above the straight line from the back to the front. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl", meta = (ClampMin = "0"))
	float LiftHeight = 11.f;

	/** The reaching hand passes this much closer to the middle, past the head. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl")
	float ReachInward = 5.f;

	/** The hand goes this far past the plant point and is set down while coming back, like a real reach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl", meta = (ClampMin = "0"))
	float ReachOvershoot = 4.f;

	/** Joint target of the right elbow, crawl frame. It moves back and forth with half the hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl")
	FVector Elbow = FVector(20.f, 70.f, -45.f);

	/**
	 * Turn of the right hand on the ground (Pitch = fingers up, Yaw = fingers sideways, Roll = around the fingers), applied to
	 * the palm-down hand whose fingers point forward.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl")
	FRotator PlantRotation = FRotator(-4.f, -14.f, 6.f);

	/** Turn of the right hand at the top of the reach, same axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Crawl")
	FRotator ReachRotation = FRotator(18.f, -6.f, 28.f);

	/** Bare hands at rest, when not crawling: both lie flat in front, crawl frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Rest")
	FVector Rest = FVector(56.f, 17.f, -28.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Rest")
	FRotator RestRotation = FRotator(-2.f, -22.f, 10.f);

	/**
	 * Item in the right hand (weapon, flashlight, throwable) while crawling: the left hand crawls, the right one carries the
	 * item low and turned on its side. Camera axes, around the pivot of the item, like the sprint pose.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Item")
	FVector CarryLocation = FVector(-6.f, 3.f, -9.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Item")
	FRotator CarryRotation = FRotator(-8.f, 6.f, 38.f);

	/** The carried item follows this share of the right hand crawl motion (forward / back and up). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Item", meta = (ClampMin = "0", ClampMax = "1"))
	float CarryCycleScale = 0.22f;

	/** Roll (deg) of the carried item, towards the side of the pulling hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Item")
	float CarryRoll = 5.f;

	/**
	 * One arm, crawl frame.
	 * @param Side			+1 right, -1 left
	 * @param Phase			shared stride phase [0, 1)
	 * @param StrideLength	distance of one cycle (cm), from the camera crawl bob
	 * @param CrawlWeight	0 = rest pose, 1 = crawl cycle
	 */
	FThrowArmPose Evaluate(float Side, float Phase, float StrideLength, float CrawlWeight) const;

	/** Hand bone rotation, crawl frame, for a turn given as for the right hand. */
	static FQuat MakeHandRotation(float Side, const FRotator& Turn);

	/** Offset of the carried item in camera axes (location) and its turn. */
	void EvaluateCarry(float Phase, float StrideLength, float Weight, FVector& OutLocation, FRotator& OutRotation) const;

	/** Editor limits do not cover CSV / JSON imports or old rows. */
	void Sanitize();
};
