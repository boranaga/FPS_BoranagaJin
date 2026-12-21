#include "Items/Weapons/WeaponSprintSettings.h"
#include "Curves/CurveFloat.h"

void FWeaponGaitMotionSettings::AddCycle(FVector& OutLocation, FRotator& OutRotation, const FVector& InBobLocation, const FRotator& InBobRotation,
	const UCurveFloat* InStepCurve, const UCurveFloat* InStrideCurve, float Phase, float PhaseLag, float Weight)
{
	if (Weight <= 0.f) { return; }
	// Waveforms. Step = once per footstep (1 at each foot plant), Stride = once per two footsteps.
	// The weapon trails the camera bob by PhaseLag (inertia). On a foot plant the weapon dips, is pulled back
	// and its muzzle drops.
	const float HandPhase = FMath::Fmod(Phase - FMath::Clamp(PhaseLag, 0.f, 0.25f) + 1.f, 1.f);
	const float StepTime = FMath::Fmod(HandPhase * 2.f, 1.f);
	const float Step = InStepCurve ? InStepCurve->GetFloatValue(StepTime) : FMath::Cos(UE_TWO_PI * StepTime);
	const float Stride = InStrideCurve ? InStrideCurve->GetFloatValue(HandPhase) : FMath::Sin(UE_TWO_PI * HandPhase);
	OutLocation += FVector(-InBobLocation.X * Step, InBobLocation.Y * Stride, -InBobLocation.Z * Step) * Weight;
	OutRotation += FRotator(-InBobRotation.Pitch * Step, InBobRotation.Yaw * Stride, InBobRotation.Roll * Stride) * Weight;
}

void FWeaponGaitMotionSettings::AddMotion(FVector& OutLocation, FRotator& OutRotation, float Phase, float Weight) const
{
	if (!bEnable || Weight <= 0.f) { return; }
	OutLocation += PoseLocation * Weight;
	OutRotation += PoseRotation * Weight;
	AddCycle(OutLocation, OutRotation, BobLocation, BobRotation, StepCurve, StrideCurve, Phase, HandPhaseLag, Weight);
}

FBareHandArmPose FOneHandedSprintSettings::EvaluateRightArm(const FBareHandSwingSettings& Arms, float Phase, float SprintWeight) const
{
	// Same wave as FBareHandSwingSettings::EvaluateArm, so this arm is always opposite to the left one. 1 = front end, -1 = back end.
	const float Stride = FMath::Cos(UE_TWO_PI * (Phase - FMath::Clamp(Arms.PhaseLag, 0.f, 0.25f)));
	const float Swing = (Arms.bSwapArms ? Stride : -Stride) * FMath::Clamp(SprintWeight, 0.f, 1.f);

	float Sin = 0.f, Cos = 1.f;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(CarryAngle + SwingAngle * Swing));

	const FVector Arm = FVector(Reach * Sin, CarryLateral - SwingInward * Swing, -Reach * Cos).GetClampedToMaxSize(FMath::Max(Arms.MaxReach, 5.f));

	FBareHandArmPose Pose;
	Pose.Hand = Arms.ShoulderAnchor + Arm;
	Pose.ElbowTarget = Arms.ShoulderAnchor + FVector(-Cos, Arms.ElbowOut, -Sin) * 50.0;
	Pose.Wrist = CarryRotation + FRotator(SwingPitch * Swing, 0.f, 0.f);
	return Pose;
}
