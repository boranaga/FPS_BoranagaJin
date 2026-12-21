#include "Characters/Player/PickupMotionSettings.h"

namespace
{
	/** Turns the view direction towards Aim, at most 60 degrees: the wrist has to stay believable. */
	FQuat TurnTowards(const FVector& Aim)
	{
		const double Angle = FMath::Acos(FMath::Clamp(Aim.X, -1.0, 1.0));
		const double MaxAngle = FMath::DegreesToRadians(60.0);
		const FQuat Turn = FQuat::FindBetweenNormals(FVector::ForwardVector, Aim);
		return Angle > MaxAngle ? FQuat::Slerp(FQuat::Identity, Turn, MaxAngle / Angle) : Turn;
	}
}

FPickupMotionSettings::FPickupMotionSettings()
{
	LeftArm.ReachOffset = FVector(0, 0, -3);
	LeftArm.ReachRotation = FRotator(15.8f, -3.3f, -78.2f);
	LeftArm.Grab = FVector(34, -14, -24);
	LeftArm.GrabRotation = FRotator(10.2f, 12.8f, -80.3f);
	LeftArm.Stow = FVector(20, -20, -46);
	LeftArm.StowRotation = FRotator(-15.1f, 14.7f, -84.5f);
	LeftArm.Elbow = FVector(5, -60, -70);
	LeftArm.ItemInHand = FVector(10.5, -5.5, -1.5);
	LeftArm.HandleRotation = FRotator(0.f, 0.f, 0.f);

	// Mirror image of the left arm. The bones of the right one point the other way, hence the rotations.
	RightArm.ReachOffset = FVector(0, 0, -3);
	RightArm.ReachRotation = FRotator(-15.8f, -176.7f, 101.8f);
	RightArm.Grab = FVector(34, 14, -24);
	RightArm.GrabRotation = FRotator(-10.2f, 167.2f, 99.7f);
	RightArm.Stow = FVector(20, 20, -46);
	RightArm.StowRotation = FRotator(15.1f, 165.3f, 95.5f);
	RightArm.Elbow = FVector(5, 60, -70);
	RightArm.ItemInHand = FVector(-10.5, 5.5, 1.5);
	RightArm.HandleRotation = FRotator(0.f, 180.f, 180.f);
}

float FPickupMotionSettings::GetAlpha(float Time) const
{
	return Time < StowTime ? FMath::SmoothStep(0.f, ReachTime, Time) : 1.f - FMath::SmoothStep(StowTime, TotalTime, Time);
}

float FPickupMotionSettings::GetGrip(float Time) const
{
	return FMath::SmoothStep(ReachTime, GrabTime, Time);
}

float FPickupMotionSettings::GetPull(float Time) const
{
	// Slow start, full speed into the hand.
	return FMath::Square(FMath::Clamp((Time - PullDelay) / (GrabTime - PullDelay), 0.f, 1.f));
}

FThrowArmPose FPickupMotionSettings::Evaluate(bool bRight, float Time, const FVector& Shoulder, const FVector& Item) const
{
	const FPickupArmSettings& Arm = GetArm(bRight);

	const FVector ToItem = Item - Shoulder;
	FVector Reach = Shoulder + ToItem.GetSafeNormal() * FMath::Clamp(ToItem.Size() - PalmLength, 0.0, static_cast<double>(MaxReach)) + Arm.ReachOffset;
	Reach.X = FMath::Max(Reach.X, static_cast<double>(MinForward));
	Reach = Shoulder + (Reach - Shoulder).GetClampedToMaxSize(MaxReach);

	// The fingers point at the item.
	const FQuat Turn = TurnTowards((Item - Reach).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector));

	const FVector Hands[3] = { Reach, (Reach + Arm.Grab) * 0.5, Arm.Stow };
	const FQuat Turns[3] = { Turn * Arm.ReachRotation.Quaternion(), Arm.GrabRotation.Quaternion(), Arm.StowRotation.Quaternion() };
	const double Lengths[2] = { GrabTime - ReachTime, StowTime - GrabTime };

	// The hand passes the grab point without a stop: harmonic mean of both slopes, 0 at a turning point.
	FVector GrabVelocity;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		const double A = (Hands[1][Axis] - Hands[0][Axis]) / Lengths[0];
		const double B = (Hands[2][Axis] - Hands[1][Axis]) / Lengths[1];
		GrabVelocity[Axis] = A * B > 0.0 ? 2.0 * A * B / (A + B) : 0.0;
	}

	const int32 First = Time < GrabTime ? 0 : 1;
	const double U = FMath::Clamp((Time - (First == 0 ? ReachTime : GrabTime)) / Lengths[First], 0.0, 1.0);
	const FVector Tangent = GrabVelocity * Lengths[First];

	FThrowArmPose Pose;
	Pose.Hand = FMath::CubicInterp(Hands[First], First == 0 ? FVector::ZeroVector : Tangent, Hands[First + 1], First == 0 ? Tangent : FVector::ZeroVector, U);
	Pose.Rotation = FQuat::Slerp(Turns[First], Turns[First + 1], FMath::SmoothStep(0.0, 1.0, U));
	Pose.Elbow = Arm.Elbow;
	return Pose;
}

FThrowArmPose FPickupMotionSettings::EvaluateHandle(bool bRight, const FVector& Shoulder, const FVector& Handle, bool bOccupied) const
{
	const FPickupArmSettings& Arm = GetArm(bRight);
	const FVector Aim = (Handle - Shoulder).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);

	FThrowArmPose Pose;
	Pose.Rotation = TurnTowards(Aim) * Arm.HandleRotation.Quaternion();
	const FVector Hand = Handle - (bOccupied ? Aim * PalmLength : Pose.Rotation.RotateVector(Arm.ItemInHand));
	Pose.Hand = Shoulder + (Hand - Shoulder).GetClampedToMaxSize(HandleMaxReach);
	Pose.Elbow = Arm.Elbow;
	return Pose;
}

void FPickupMotionSettings::Sanitize()
{
	// The curves divide by the time between two steps.
	constexpr float MinStep = 0.01f;
	PullDelay = FMath::Max(PullDelay, 0.f);
	ReachTime = FMath::Max(ReachTime, MinStep);
	GrabTime = FMath::Max3(GrabTime, ReachTime + MinStep, PullDelay + MinStep);
	StowTime = FMath::Max(StowTime, GrabTime + MinStep);
	TotalTime = FMath::Max(TotalTime, StowTime + MinStep);
	CancelHalfLife = FMath::Max(CancelHalfLife, 0.01f);
	HandleReachTime = FMath::Max(HandleReachTime, MinStep);
	HandleGripTime = FMath::Max(HandleGripTime, MinStep);
	HandleReleaseHalfLife = FMath::Max(HandleReleaseHalfLife, 0.01f);
	HandleMaxReach = FMath::Clamp(HandleMaxReach, 10.f, 62.f);
	MaxReach = FMath::Clamp(MaxReach, 10.f, 62.f);
	PalmLength = FMath::Max(PalmLength, 0.f);
	MaxHeldSize = FMath::Max(MaxHeldSize, 1.f);
}
