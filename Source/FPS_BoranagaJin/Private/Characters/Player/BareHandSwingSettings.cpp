#include "Characters/Player/BareHandSwingSettings.h"

FBareHandArmPose FBareHandSwingSettings::EvaluateArm(float Side, float Phase, FVector Weights, float InwardScale) const
{
	// One stride = two footsteps = one full arm cycle, so the arms are simply in opposite phase.
	// Phase 0 is taken as the right foot plant: the left arm is at the front there.
	const float Stride = FMath::Cos(UE_TWO_PI * (Phase - FMath::Clamp(PhaseLag, 0.f, 0.25f)));
	const float Lead = (Side < 0.f) != bSwapArms ? 1.f : -1.f;
	const float Front = 0.5f * (1.f + Lead * Stride); // 1 = front end, 0 = back end

	Weights = Weights.ComponentMax(FVector::ZeroVector);
	const double Sum = Weights.X + Weights.Y + Weights.Z;
	if (Sum > 1.0) { Weights /= Sum; }
	const float RestWeight = static_cast<float>(FMath::Max(0.0, 1.0 - Sum));

	// Blend angle and reach, not positions, so the arm does not fold up between two gaits.
	float Angle = RestAngle * RestWeight;
	float Reach = RestReach * RestWeight;
	float Lateral = 0.f; // + = away from the body
	FRotator Wrist = FRotator::ZeroRotator;
	auto AddGait = [&](const FBareHandGaitSwing& Gait, double InWeight)
	{
		const float Weight = static_cast<float>(InWeight);
		if (Weight <= 0.f) { return; }
		Angle += FMath::Lerp(Gait.BackAngle, Gait.FrontAngle, Front) * Weight;
		Reach += FMath::Lerp(Gait.BackReach, Gait.FrontReach, Front) * Weight;
		Lateral += FMath::Lerp(Gait.BackOutward, -Gait.FrontInward * InwardScale, Front) * Weight;
		Wrist += Gait.WristSwing * ((2.f * Front - 1.f) * Weight);
	};
	AddGait(Walk, Weights.X);
	AddGait(Crouch, Weights.Y);
	AddGait(Sprint, Weights.Z);

	float Sin = 0.f, Cos = 1.f;
	FMath::SinCos(&Sin, &Cos, FMath::DegreesToRadians(Angle));

	const FVector Shoulder(ShoulderAnchor.X, Side * ShoulderAnchor.Y, ShoulderAnchor.Z);
	const FVector ArmOffset = FVector(Reach * Sin, Side * Lateral, -Reach * Cos).GetClampedToMaxSize(FMath::Max(MaxReach, 5.f));

	FBareHandArmPose Pose;
	Pose.Hand = Shoulder + ArmOffset;
	// Perpendicular to the arm: behind it when it hangs, below it when it points forward, behind and above at the back.
	Pose.ElbowTarget = Shoulder + FVector(-Cos, Side * ElbowOut, -Sin) * 50.0;
	Pose.Wrist = Wrist;
	return Pose;
}
