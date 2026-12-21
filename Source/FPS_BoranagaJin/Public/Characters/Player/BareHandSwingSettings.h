#pragma once

#include "CoreMinimal.h"
#include "BareHandSwingSettings.generated.h"

/**
 * Procedural arm swing while nothing is held (see Docs/BareHandArmSwing_Design.md).
 *
 * Each hand is a pendulum around its shoulder: an angle (0 = straight down, 90 = straight ahead) and a reach
 * (shoulder to wrist). Interpolating angle and reach instead of two points keeps the elbow bend during the swing.
 * All positions are in camera axes (X forward, Y right, Z up), cm. The arms are attached to the camera component.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FBareHandGaitSwing
{
	GENERATED_BODY()

	/** Arm angle (deg) at the front end of the swing. Raise it to show more of the hand on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing")
	float FrontAngle = 92.f;

	/** Arm angle (deg) at the back end of the swing. Negative = behind the body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing")
	float BackAngle = -28.f;

	/** Shoulder to wrist distance (cm) at the front end. Shorter = more bent elbow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing", meta = (ClampMin = "5"))
	float FrontReach = 39.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing", meta = (ClampMin = "5"))
	float BackReach = 40.f;

	/** How far (cm) the hand moves toward the center of the body at the front end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing")
	float FrontInward = 7.f;

	/** How far (cm) the hand moves away from the body at the back end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing")
	float BackOutward = 3.f;

	/** Extra wrist rotation (deg, hand bone space) at the front end, reversed at the back end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Swing")
	FRotator WristSwing = FRotator::ZeroRotator;

	static FBareHandGaitSwing Make(float InFrontAngle, float InBackAngle, float InFrontReach, float InBackReach, float InFrontInward, float InBackOutward)
	{
		FBareHandGaitSwing S;
		S.FrontAngle = InFrontAngle;
		S.BackAngle = InBackAngle;
		S.FrontReach = InFrontReach;
		S.BackReach = InBackReach;
		S.FrontInward = InFrontInward;
		S.BackOutward = InBackOutward;
		return S;
	}
};

/** Result for one arm, in camera axes. */
struct FBareHandArmPose
{
	FVector Hand = FVector::ZeroVector;
	FVector ElbowTarget = FVector::ZeroVector;
	FRotator Wrist = FRotator::ZeroRotator;
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FBareHandSwingSettings
{
	GENERATED_BODY()

	/** Master switch. False = BareHandAlpha stays 0 and the ABP layer does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand")
	bool bEnable = true;

	/** Swaps which arm leads, if the arms look out of step with the camera sway. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand")
	bool bSwapArms = false;

	/** Right shoulder in camera axes (cm). The left one is mirrored. Match it to the base pose used in the ABP layer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Pose")
	FVector ShoulderAnchor = FVector(11.f, 18.5f, -27.f);

	/** Arm angle (deg) and reach (cm) while standing, in the air, sliding, etc. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Pose")
	float RestAngle = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Pose", meta = (ClampMin = "5"))
	float RestReach = 45.f;

	/** Upper limit of the shoulder to wrist distance (cm). The arm is about 55 cm long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Pose", meta = (ClampMin = "5"))
	float MaxReach = 50.f;

	/** How far the elbow points away from the body. 0 = elbow stays in the swing plane. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Pose")
	float ElbowOut = 0.35f;

	/** Fraction of a stride the arms trail the camera bob. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Swing", meta = (ClampMin = "0", ClampMax = "0.25"))
	float PhaseLag = 0.03f;

	/** How much the hands follow the view-only camera bob. 1 = the bob itself does not move the hands on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Swing", meta = (ClampMin = "0", ClampMax = "1"))
	float CameraBobFollow = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Swing")
	FBareHandGaitSwing Walk = FBareHandGaitSwing::Make(92.f, -28.f, 39.f, 40.f, 7.f, 3.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Swing")
	FBareHandGaitSwing Crouch = FBareHandGaitSwing::Make(90.f, -10.f, 37.f, 37.f, 6.f, 2.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Swing")
	FBareHandGaitSwing Sprint = FBareHandGaitSwing::Make(98.f, -42.f, 39.f, 36.f, 11.f, 5.f);

	/** Half life (s) of the blend into / out of the bare hand pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Blend", meta = (ClampMin = "0.01"))
	float EnterHalfLife = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bare Hand|Blend", meta = (ClampMin = "0.01"))
	float ExitHalfLife = 0.06f;

	/**
	 * Pose of one arm in camera axes.
	 * @param Side		-1 = left, +1 = right
	 * @param Phase		shared stride phase in [0, 1). 0 / 0.5 = the two foot plants
	 * @param Weights	X = walk, Y = crouch, Z = sprint. The remainder up to 1 is the rest pose
	 * @param InwardScale	multiplies FrontInward. 0 = swings straight, < 0 = away from the body at the front end
	 */
	FBareHandArmPose EvaluateArm(float Side, float Phase, FVector Weights, float InwardScale = 1.f) const;
};
