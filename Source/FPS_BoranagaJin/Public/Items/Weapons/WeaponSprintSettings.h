#pragma once

#include "CoreMinimal.h"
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

	/** Rotation pivot in hand_r space (roughly the weapon's center of mass). Rotating around the wrist swings the muzzle too much. */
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
	 * How much the weapon follows the camera's sprint bob (the bob is a view-only offset, the arms are attached to the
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
