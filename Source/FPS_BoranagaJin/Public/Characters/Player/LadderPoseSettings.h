#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/ThrowMotionSettings.h"
#include "LadderPoseSettings.generated.h"

struct FLadderGeometry;
struct FPlayerLadderPose;
struct FPlayerLadderSettings;

/** One hand on or on its way to the ladder. */
struct FLadderHandPose
{
	/** Hand bone in ladder space. The elbow is not filled in: it depends on the shoulder. */
	FThrowArmPose Arm;
	/** 0 = the arm belongs to the other poses. */
	float Weight = 0.f;
	/** 0 = open hand, 1 = fingers closed around the rung or rail. */
	float Grip = 0.f;
};

/**
 * Code-driven hands on a ladder (see Docs/Ladder_Design.md). The hands hold real rungs: their places come from the ladder and
 * from the climb progress of the movement component, not from the view. Ladder space: X towards the wall, Y right, Z up, cm.
 * The values are those of the right hand, the left one is the mirror image.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FLadderPoseSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder")
	bool bEnable = true;

	/** Wrist relative to the rung it holds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Hold")
	FVector RungWrist = FVector(-7.f, 0.f, -6.f);

	/** Turn of the hand on a rung, from palm down with the fingers forward. Pitch = fingers up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Hold")
	FRotator RungRotation = FRotator(55.f, -6.f, 0.f);

	/** Wrist relative to the rail, above the last rung. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Hold")
	FVector RailWrist = FVector(-8.f, 4.f, -2.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Hold")
	FRotator RailRotation = FRotator(22.f, -8.f, 72.f);

	/** On its way the hand swings this far away from the ladder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Reach", meta = (ClampMin = "0"))
	float ReachArc = 8.f;

	/** Added turn in the middle of the way: the open palm faces the ladder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Reach")
	FRotator ReachRotation = FRotator(18.f, 0.f, 0.f);

	/** Share of the way in which the fingers open at the start and close at the end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Reach", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float FingerShare = 0.16f;

	/** Elbow target from the shoulder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Arm")
	FVector Elbow = FVector(2.f, 24.f, -40.f);

	/** Farthest distance between shoulder and wrist. The arm is 63 cm long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Arm", meta = (ClampMin = "10", ClampMax = "62"))
	float MaxReach = 58.f;

	/** On the upper floor the hands push off this high above it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Exit", meta = (ClampMin = "0"))
	float ExitRailHeight = 90.f;

	/** Half life (s) of the arms going back to the other poses after letting go. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder|Arm", meta = (ClampMin = "0.01"))
	float ReleaseHalfLife = 0.07f;

	FLadderHandPose Evaluate(bool bRight, const FPlayerLadderPose& Pose, const FPlayerLadderSettings& Ladder) const;

	/** Editor limits do not cover CSV / JSON imports or old rows. */
	void Sanitize();

private:
	FThrowArmPose GetHold(bool bRight, const FVector& Grip, bool bRail) const;
	/** From one hold to the other through the air. */
	FThrowArmPose Move(bool bRight, const FThrowArmPose& From, const FThrowArmPose& To, float Alpha) const;
	/** Fingers for a way in progress: closed at both ends. */
	float GetFingers(float Alpha) const;
};
