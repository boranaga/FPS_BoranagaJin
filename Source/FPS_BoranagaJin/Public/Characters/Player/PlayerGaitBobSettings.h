#pragma once

#include "CoreMinimal.h"
#include "PlayerGaitBobSettings.generated.h"

class UCurveFloat;

/**
 * Procedural camera bob for one gait (walk / crouch walk). See Docs/SprintWeaponPose_Design.md.
 *
 * All gaits share one distance-driven stride phase owned by UPlayerCameraComponent, so switching gait never
 * jumps and the weapon cycle in UPlayerCharacterAnimInstance stays in step with the camera.
 * Camera-local axes: X forward, Y right, Z up. Step = once per footstep, Stride = once per two footsteps.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerGaitBobSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob")
	bool bEnable = true;

	/** Distance (cm) of one full stride = two footsteps. Steps per second = 2 x speed / StrideLength. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob", meta = (ClampMin = "10.0"))
	float StrideLength = 480.f;

	/** Horizontal speed (cm/s) below which this gait's bob fades out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob", meta = (ClampMin = "0.0"))
	float MinSpeed = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob", meta = (ClampMin = "0.1"))
	float BlendInSpeed = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob", meta = (ClampMin = "0.1"))
	float BlendOutSpeed = 6.f;

	/** Amplitude (cm). X = forward push (per step), Y = lateral sway (per stride), Z = vertical dip (per step). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob")
	FVector BobLocation = FVector(0.15f, 0.4f, 0.5f);

	/** Amplitude (deg). Pitch nod per step, Yaw / Roll per stride (roll toward the planted foot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob")
	FRotator BobRotation = FRotator(0.3f, 0.15f, 0.4f);

	/** Optional waveforms (time 0..1, value -1..1). Empty = cosine (step) / sine (stride). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob")
	TObjectPtr<UCurveFloat> StepCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gait Bob")
	TObjectPtr<UCurveFloat> StrideCurve = nullptr;

	static FPlayerGaitBobSettings MakeCrouchDefault()
	{
		FPlayerGaitBobSettings S;
		S.StrideLength = 360.f;
		S.MinSpeed = 40.f;
		S.BobLocation = FVector(0.1f, 0.5f, 0.35f);
		S.BobRotation = FRotator(0.2f, 0.2f, 0.5f);
		return S;
	}

	/** Crawl: slow, wide shoulder roll and sway, a small push on each arm pull. */
	static FPlayerGaitBobSettings MakeProneDefault()
	{
		FPlayerGaitBobSettings S;
		S.StrideLength = 75.f;
		S.MinSpeed = 10.f;
		S.BlendInSpeed = 4.f;
		S.BlendOutSpeed = 5.f;
		S.BobLocation = FVector(0.6f, 1.2f, 0.7f);
		S.BobRotation = FRotator(0.5f, 0.8f, 1.6f);
		return S;
	}
};
