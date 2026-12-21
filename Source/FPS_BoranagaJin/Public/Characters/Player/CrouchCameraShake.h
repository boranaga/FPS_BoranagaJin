// Short one-shot camera shakes for the crouch and stand-up transitions. See Docs/Crouch_System.md.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraShakeBase.h"
#include "Shakes/SimpleCameraShakePattern.h"
#include "CrouchCameraShake.generated.h"

/**
 * One damped swing: Amplitude * sin(2 pi Frequency t) * exp(-Damping t), faded to zero at the end of Duration.
 * The first swing goes in the direction of the amplitude, then it settles with a smaller swing back.
 * Location is in camera space (X forward, Y right, Z up, cm). Rotation is in degrees.
 */
UCLASS()
class FPS_BORANAGAJIN_API UCrouchCameraShakePattern : public USimpleCameraShakePattern
{
	GENERATED_BODY()

public:
	UCrouchCameraShakePattern(const FObjectInitializer& ObjInit);

	UPROPERTY(EditAnywhere, Category = "Crouch Shake", meta = (Units = "cm"))
	FVector LocationAmplitude = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Crouch Shake")
	FRotator RotationAmplitude = FRotator::ZeroRotator;

	UPROPERTY(EditAnywhere, Category = "Crouch Shake")
	float FOVAmplitude = 0.f;

	/** Swings per second. */
	UPROPERTY(EditAnywhere, Category = "Crouch Shake", meta = (ClampMin = "0.1"))
	float Frequency = 2.f;

	/** How fast the swing dies out (1/s). Higher = only the first swing is visible. */
	UPROPERTY(EditAnywhere, Category = "Crouch Shake", meta = (ClampMin = "0"))
	float Damping = 6.f;

	/** Weight of the shape at time T (s), before blending. */
	float Evaluate(float T) const;

protected:
	virtual void UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult) override;
	virtual void ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params, FCameraShakePatternUpdateResult& OutResult) override;

private:
	void Apply(float T, float BlendWeight, FCameraShakePatternUpdateResult& OutResult) const;
};

/** Base of the four crouch shakes. Make a Blueprint child to tune one in the editor. */
UCLASS(Abstract)
class FPS_BORANAGAJIN_API UCrouchCameraShakeBase : public UCameraShakeBase
{
	GENERATED_BODY()

public:
	UCrouchCameraShakeBase(const FObjectInitializer& ObjInit);

	UCrouchCameraShakePattern* GetCrouchPattern() const { return Pattern; }

protected:
	UPROPERTY(EditAnywhere, Instanced, Category = "Crouch Shake")
	TObjectPtr<UCrouchCameraShakePattern> Pattern;
};

/** Going down: the head nods forward a little. */
UCLASS()
class FPS_BORANAGAJIN_API UCrouchStartCameraShake : public UCrouchCameraShakeBase
{
	GENERATED_BODY()
public:
	UCrouchStartCameraShake(const FObjectInitializer& ObjInit);
};

/** Reached the crouch: the knees take the weight, a short dip and settle. */
UCLASS()
class FPS_BORANAGAJIN_API UCrouchEndCameraShake : public UCrouchCameraShakeBase
{
	GENERATED_BODY()
public:
	UCrouchEndCameraShake(const FObjectInitializer& ObjInit);
};

/** Pushing up: a small push down before rising. */
UCLASS()
class FPS_BORANAGAJIN_API UStandStartCameraShake : public UCrouchCameraShakeBase
{
	GENERATED_BODY()
public:
	UStandStartCameraShake(const FObjectInitializer& ObjInit);
};

/** Reached full height: the head carries on a little and settles. */
UCLASS()
class FPS_BORANAGAJIN_API UStandEndCameraShake : public UCrouchCameraShakeBase
{
	GENERATED_BODY()
public:
	UStandEndCameraShake(const FObjectInitializer& ObjInit);
};
