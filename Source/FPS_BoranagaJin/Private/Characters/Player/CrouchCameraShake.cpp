
#include "Characters/Player/CrouchCameraShake.h"

UCrouchCameraShakePattern::UCrouchCameraShakePattern(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	// The shape starts and ends at zero by itself, a blend would only flatten the first swing.
	Duration = 0.5f;
	BlendInTime = 0.f;
	BlendOutTime = 0.f;
}

float UCrouchCameraShakePattern::Evaluate(float T) const
{
	if (T <= 0.f || (Duration > 0.f && T >= Duration)) return 0.f;
	const float Swing = FMath::Sin(UE_TWO_PI * Frequency * T) * FMath::Exp(-Damping * T);
	// Fade the tail over the last quarter so the shake never ends on a jump.
	const float Tail = Duration > 0.f ? FMath::SmoothStep(0.f, 1.f, (Duration - T) / (0.25f * Duration)) : 1.f;
	return Swing * Tail;
}

void UCrouchCameraShakePattern::Apply(float T, float BlendWeight, FCameraShakePatternUpdateResult& OutResult) const
{
	const float W = Evaluate(T) * BlendWeight;
	OutResult.Location = LocationAmplitude * W;
	OutResult.Rotation = RotationAmplitude * W;
	OutResult.FOV = FOVAmplitude * W;
}

void UCrouchCameraShakePattern::UpdateShakePatternImpl(const FCameraShakePatternUpdateParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	const float BlendWeight = State.Update(Params.DeltaTime);
	Apply(State.GetElapsedTime(), BlendWeight, OutResult);
}

void UCrouchCameraShakePattern::ScrubShakePatternImpl(const FCameraShakePatternScrubParams& Params, FCameraShakePatternUpdateResult& OutResult)
{
	const float BlendWeight = State.Scrub(Params.AbsoluteTime);
	Apply(Params.AbsoluteTime, BlendWeight, OutResult);
}

UCrouchCameraShakeBase::UCrouchCameraShakeBase(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	// A new transition restarts the shake instead of stacking a second one.
	bSingleInstance = true;
	Pattern = CreateDefaultSubobject<UCrouchCameraShakePattern>(TEXT("CrouchPattern"));
	SetRootShakePattern(Pattern);
}

UCrouchStartCameraShake::UCrouchStartCameraShake(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	Pattern->Duration = 0.55f;
	Pattern->Frequency = 1.6f;
	Pattern->Damping = 4.f;
	Pattern->LocationAmplitude = FVector(0.6f, 0.f, 0.f);
	Pattern->RotationAmplitude = FRotator(-0.9f, 0.f, 0.5f);
}

UCrouchEndCameraShake::UCrouchEndCameraShake(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	Pattern->Duration = 0.45f;
	Pattern->Frequency = 3.f;
	Pattern->Damping = 7.f;
	Pattern->LocationAmplitude = FVector(0.f, 0.f, -1.2f);
	Pattern->RotationAmplitude = FRotator(-0.6f, 0.f, -0.3f);
}

UStandStartCameraShake::UStandStartCameraShake(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	Pattern->Duration = 0.4f;
	Pattern->Frequency = 2.5f;
	Pattern->Damping = 6.f;
	Pattern->LocationAmplitude = FVector(0.f, 0.f, -0.6f);
	Pattern->RotationAmplitude = FRotator(-0.4f, 0.f, -0.3f);
}

UStandEndCameraShake::UStandEndCameraShake(const FObjectInitializer& ObjInit)
	: Super(ObjInit)
{
	Pattern->Duration = 0.5f;
	Pattern->Frequency = 2.6f;
	Pattern->Damping = 6.f;
	Pattern->LocationAmplitude = FVector(0.f, 0.f, 0.9f);
	Pattern->RotationAmplitude = FRotator(0.5f, 0.f, 0.2f);
}
