#include "Items/Weapons/WeaponSprintSettings.h"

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
