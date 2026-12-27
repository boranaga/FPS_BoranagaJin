#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/BareHandSwingSettings.h"
#include "WeaponSprintSettings.generated.h"

class UCurveFloat;

/**
 * Per-weapon procedural sprint pose (see Docs/SprintWeaponPose_Design.md).
 *
 * UPlayerCharacterAnimInstance::UpdateSprintPose runs after ConvertRecoilValueFrame and before UpdateAdsAim.
 * It offsets the final right hand transform (ConvertedCurrentRecoil_Rot/Vec, the FABRIK effector) around a pivot
 * near the weapon's center, in camera axes (X forward, Y right, Z up; Pitch up, Yaw right, Roll clockwise):
 *   - a static low-ready pose, weighted by SprintAlpha (spring, can overshoot slightly)
 *   - a figure-8 cycle driven by distance travelled, so it stays in step with the footsteps
 * Firing / reloading / switching / ADS drop the pose quickly (ExitHalfLife). Sprint speed is not changed.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FWeaponSprintSettings
{
	GENERATED_BODY()

	// ---------------------------------------------------------------------
	// Pose
	// ---------------------------------------------------------------------

	/** Master switch. False = the hand stays in the hip pose while sprinting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Pose")
	bool bEnableSprintPose = true;

	/** Rotation pivot in hand_r space (roughly the weapon's center of mass). Used by sprint, walk and crouch motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Pose", meta = (EditCondition = "bEnableSprintPose"))
	FVector PivotOffset = FVector(15.f, 0.f, 5.f);

	/** Sprint pose location offset in camera axes (cm). X forward, Y right, Z up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Pose", meta = (EditCondition = "bEnableSprintPose"))
	FVector PoseLocation = FVector(-4.f, -6.f, -8.f);

	/** Sprint pose rotation offset in camera axes (deg). Default: muzzle down (Pitch -) and left (Yaw -), canted (Roll). Keep it moderate: FABRIK has no elbow pole and may flip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Pose", meta = (EditCondition = "bEnableSprintPose"))
	FRotator PoseRotation = FRotator(-20.f, -25.f, -30.f);

	// ---------------------------------------------------------------------
	// Blend (SprintAlpha spring)
	// ---------------------------------------------------------------------

	/** Half life (s) of the blend into the sprint pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0.01"))
	float EnterHalfLife = 0.18f;

	/** Half life (s) of the blend back to the hip pose. Short, so firing out of a sprint feels immediate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0.01"))
	float ExitHalfLife = 0.06f;

	/** < 1 overshoots a little on enter/exit (weight). 1 = no overshoot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0.1", ClampMax = "2.0"))
	float AlphaDampingRatio = 0.7f;

	/** Horizontal speed (cm/s) below which the sprint pose is released even if sprint is held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0"))
	float SprintMinSpeed = 300.f;

	/** Keeps the pose this long (s) after leaving the ground from a sprint, so a sprint jump does not drop it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0"))
	float AirborneHoldTime = 0.35f;

	/** After the weapon leaves Idle (fire, reload, switch), the pose stays released this long (s) so it does not pop back between shots. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Blend", meta = (ClampMin = "0"))
	float FireRecoverDelay = 0.35f;

	// ---------------------------------------------------------------------
	// Cycle (figure-8 bob, in step with the footsteps)
	// ---------------------------------------------------------------------

	// The stride phase (and stride length) is owned by UPlayerCameraComponent (Camera|Sprint Bob), so the weapon and
	// the camera bob always use the same phase in a given frame.

	/**
	 * How far (fraction of a stride) the weapon cycle trails the camera bob. A small lag reads as the weapon's inertia.
	 * 0 = exactly in phase with the camera.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle", meta = (ClampMin = "0", ClampMax = "0.25"))
	float HandPhaseLag = 0.04f;

	/**
	 * How much the weapon follows the camera's locomotion bob (walk / crouch / sprint) (the bob is a view-only offset, the arms are attached to the
	 * camera component and would otherwise appear to move against it). 1 = weapon locked to the bobbing view
	 * (keeps the ADS sight centered), 0 = weapon ignores it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle", meta = (ClampMin = "0", ClampMax = "1"))
	float CameraBobFollow = 1.f;

	/** Weapon's own bob on top of the camera bob (on-screen motion). Amplitude (cm) in camera axes. X = forward push (per step), Y = lateral (per stride), Z = vertical (per step). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle")
	FVector BobLocation = FVector(0.5f, 1.5f, 1.2f);

	/** Bob amplitude (deg). Pitch per step, Yaw / Roll per stride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle")
	FRotator BobRotation = FRotator(2.f, 2.5f, 4.f);

	/**
	 * Optional waveforms over one STEP (time 0..1, value -1..1) and one STRIDE (time 0..1, value -1..1).
	 * Empty = cosine (step) / sine (stride).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle")
	TObjectPtr<UCurveFloat> StepCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sprint|Cycle")
	TObjectPtr<UCurveFloat> StrideCurve = nullptr;
};

/**
 * Sprinting with a one-handed weapon and nothing in the left hand (see Docs/OneHandedWeapon_OffHand_Design.md).
 * The left hand lets go of the weapon and swings like the bare hand sprint (FBareHandSwingSettings), the right hand
 * swings the weapon a little in opposite phase. Everything else (walk, crouch, fire, reload, ADS) keeps both hands on it.
 * When and how long the weapon is released follows FWeaponSprintSettings (SprintMinSpeed, AirborneHoldTime, FireRecoverDelay).
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FOneHandedSprintSettings
{
	GENERATED_BODY()

	/** Let go with the left hand while sprinting. Ignored by two-handed weapons. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint")
	bool bEnable = true;

	/** Middle angle (deg) of the right arm. 0 = hanging down, 90 = straight ahead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable"))
	float CarryAngle = 80.f;

	/** How far (deg) the right arm swings to each side of CarryAngle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable", ClampMin = "0"))
	float SwingAngle = 18.f;

	/** Distance (cm) from the shoulder anchor to the wrist. The anchor is in front of the real shoulder, so ~27 already straightens the arm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable", ClampMin = "5"))
	float Reach = 24.f;

	/** Sideways position (cm) of the hand from the shoulder anchor. + = away from the body. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable"))
	float CarryLateral = 0.f;

	/** How far (cm) the hand moves toward the body at the front end, and away from it at the back end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable"))
	float SwingInward = 2.f;

	/** Weapon rotation (deg, camera axes) added to the hip hand rotation of the weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable"))
	FRotator CarryRotation = FRotator(-8.f, -12.f, -8.f);

	/** Muzzle up at the front end, down at the back end (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Right Arm", meta = (EditCondition = "bEnable"))
	float SwingPitch = 6.f;

	/** Half life (s) of letting go of the weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Blend", meta = (EditCondition = "bEnable", ClampMin = "0.01"))
	float ReleaseHalfLife = 0.12f;

	/** Half life (s) of grabbing it again (fire, ADS, reload, end of the sprint). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "One Handed Sprint|Blend", meta = (EditCondition = "bEnable", ClampMin = "0.01"))
	float RegripHalfLife = 0.06f;

	/**
	 * Right arm in camera axes. Shoulder anchor, elbow, phase lag and arm order are shared with the bare hands.
	 * @param SprintWeight	0 = the hand stays in the middle of the swing
	 * @return Wrist is the weapon rotation in camera axes, not a wrist bend
	 */
	FBareHandArmPose EvaluateRightArm(const FBareHandSwingSettings& Arms, float Phase, float SprintWeight) const;
};

/**
 * Per-weapon procedural motion of the right hand while walking or crouch walking.
 * Same pipeline as the sprint cycle: applied around FWeaponSprintSettings::PivotOffset in camera axes, phase shared with
 * the camera gait bob (UPlayerCameraComponent), weight = the camera's gait weight x speed ratio.
 * The crouch hand socket (RightHandSocketTransform_Crouch) is still the base pose; PoseLocation/Rotation add to it.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FWeaponGaitMotionSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait")
	bool bEnable = true;

	/** Extra pose offset while moving in this gait (camera axes, cm / deg). Usually zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable"))
	FVector PoseLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable"))
	FRotator PoseRotation = FRotator::ZeroRotator;

	/** Fraction of a stride the weapon trails the camera bob (inertia). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable", ClampMin = "0", ClampMax = "0.25"))
	float HandPhaseLag = 0.04f;

	/** Weapon's own bob on top of the camera bob (cm). X = forward push (per step), Y = lateral (per stride), Z = vertical (per step). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable"))
	FVector BobLocation = FVector(0.2f, 0.6f, 0.5f);

	/** Weapon's own bob (deg). Pitch per step, Yaw / Roll per stride. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable"))
	FRotator BobRotation = FRotator(0.8f, 1.0f, 1.5f);

	/** Motion scale while the weapon is busy (firing, reloading, switching). 1 = no change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait", meta = (EditCondition = "bEnable", ClampMin = "0", ClampMax = "1"))
	float FiringMotionScale = 0.4f;

	/** Optional waveforms (time 0..1, value -1..1). Empty = cosine (step) / sine (stride). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait")
	TObjectPtr<UCurveFloat> StepCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait")
	TObjectPtr<UCurveFloat> StrideCurve = nullptr;

	/**
	 * Adds one footstep cycle of a held item to an offset in camera axes. Shared by the sprint, walk and crouch motion.
	 * @param Phase		stride phase in [0, 1) of UPlayerCameraComponent
	 */
	static void AddCycle(FVector& OutLocation, FRotator& OutRotation, const FVector& InBobLocation, const FRotator& InBobRotation,
		const UCurveFloat* InStepCurve, const UCurveFloat* InStrideCurve, float Phase, float PhaseLag, float Weight);

	/** Adds the pose and the cycle of this gait. */
	void AddMotion(FVector& OutLocation, FRotator& OutRotation, float Phase, float Weight) const;

	static FWeaponGaitMotionSettings MakeCrouchDefault()
	{
		FWeaponGaitMotionSettings S;
		S.BobLocation = FVector(0.15f, 0.5f, 0.35f);
		S.BobRotation = FRotator(0.6f, 0.8f, 1.2f);
		return S;
	}
};
