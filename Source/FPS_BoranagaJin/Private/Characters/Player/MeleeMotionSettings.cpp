#include "Characters/Player/MeleeMotionSettings.h"

namespace
{
	/** Angle between the weapon and the line across the palm. A hand does not hold a stick at a right angle to the forearm. */
	constexpr double GripTilt = 35.0;

	/** The hand for a weapon that points along Weapon and a forearm that comes from behind along Forearm (camera axes). */
	FThrowPoseKey MakeKey(const FVector& Hand, const FVector& Weapon, const FVector& Forearm, const FVector& Elbow)
	{
		const FVector Along = Weapon.GetSafeNormal();
		const FVector Side = (Forearm - Along * (Forearm | Along)).GetSafeNormal();
		const double Sin = FMath::Sin(FMath::DegreesToRadians(GripTilt)), Cos = FMath::Cos(FMath::DegreesToRadians(GripTilt));
		const FVector Fingers = Along * Sin + Side * Cos;
		const FVector Thumb = Along * Cos - Side * Sin;
		// hand_r: the fingers point along -X, the thumb is at +Z and the palm faces +Y.
		return FThrowPoseKey(0.f, Hand, FRotationMatrix::MakeFromXZ(-Fingers, Thumb).Rotator(), Elbow);
	}

	FThrowPoseKey At(const FThrowPoseKey& Key, float Time)
	{
		FThrowPoseKey Result = Key;
		Result.Time = Time;
		return Result;
	}
}

FMeleeMotionSettings::FMeleeMotionSettings()
{
	Ready = MakeKey(FVector(32, 18, -20), FVector(0.35, -0.3, 0.9), FVector(0.85, -0.2, 0.45), FVector(0, 50, -70));
	Lowered = MakeKey(FVector(22, 14, -50), FVector(0.7, -0.3, 0.6), FVector(0.95, -0.1, 0.1), FVector(0, 50, -70));

	WindUpRight = MakeKey(FVector(14, 34, 2), FVector(-0.35, 0.45, 0.8), FVector(0.6, 0.1, 0.8), FVector(-10, 80, -40));
	ImpactRight = MakeKey(FVector(46, 6, -4), FVector(0.93, -0.1, 0.25), FVector(0.95, -0.25, 0.1), FVector(10, 60, -50));
	FollowRight = MakeKey(FVector(36, -14, -20), FVector(0.45, -0.85, 0.05), FVector(0.65, -0.7, -0.25), FVector(10, 40, -70));

	WindUpLeft = MakeKey(FVector(30, -14, -6), FVector(0.1, -0.75, 0.65), FVector(0.75, -0.6, 0.35), FVector(10, 40, -70));
	ImpactLeft = MakeKey(FVector(46, 4, -6), FVector(0.93, 0.0, 0.3), FVector(0.95, 0.05, 0.05), FVector(10, 55, -60));
	FollowLeft = MakeKey(FVector(34, 30, -16), FVector(0.55, 0.8, 0.2), FVector(0.85, 0.4, 0.05), FVector(0, 60, -60));

	Guard = MakeKey(FVector(34, 10, -10), FVector(0.25, -0.85, 0.5), FVector(0.8, -0.2, 0.5), FVector(0, 60, -60));
	GuardHit = MakeKey(FVector(25, 11, -13), FVector(0.05, -0.85, 0.55), FVector(0.75, -0.2, 0.6), FVector(0, 60, -60));
	Bounce = MakeKey(FVector(27, 21, -5), FVector(0.05, 0.3, 0.95), FVector(0.7, 0.05, 0.6), FVector(0, 65, -55));
}

FThrowArmPose FMeleeMotionSettings::ToPose(const FThrowPoseKey& Key)
{
	FThrowArmPose Pose;
	Pose.Hand = Key.Hand;
	Pose.Rotation = Key.Rotation.Quaternion();
	Pose.Elbow = Key.Elbow;
	return Pose;
}

FThrowArmPose FMeleeMotionSettings::EvaluateSwing(bool bFromRight, const FMeleeSwingTiming& Timing, float Age) const
{
	const FThrowPoseKey Keys[] = {
		At(Ready, 0.f),
		At(bFromRight ? WindUpRight : WindUpLeft, Timing.WindUp * 0.6f),
		At(bFromRight ? ImpactRight : ImpactLeft, Timing.WindUp + Timing.Hit * 0.5f),
		At(bFromRight ? FollowRight : FollowLeft, Timing.GetHitEnd() + FMath::Min(0.05f, Timing.Recovery * 0.25f)),
		At(Ready, Timing.GetTotal()) };
	return ThrowMotion::EvaluateKeys(Keys, Age);
}

FThrowArmPose FMeleeMotionSettings::EvaluateBounce(float Age, float Duration) const
{
	const FThrowPoseKey Keys[] = { At(Bounce, 0.f), At(Bounce, Duration * 0.3f), At(Ready, Duration) };
	return ThrowMotion::EvaluateKeys(Keys, Age);
}

FThrowArmPose FMeleeMotionSettings::EvaluateGuard(float TimeSinceBlock) const
{
	if (TimeSinceBlock < 0.f || TimeSinceBlock >= GuardHitTime) { return ToPose(Guard); }
	const FThrowPoseKey Keys[] = { At(Guard, 0.f), At(GuardHit, GuardHitTime * 0.2f), At(Guard, GuardHitTime) };
	return ThrowMotion::EvaluateKeys(Keys, TimeSinceBlock);
}

FThrowArmPose FMeleeMotionSettings::EvaluateSwitch(bool bEquip, float Age, float Duration) const
{
	const FThrowPoseKey Keys[] = { At(bEquip ? Lowered : Ready, 0.f), At(bEquip ? Ready : Lowered, Duration) };
	return ThrowMotion::EvaluateKeys(Keys, Age);
}

FThrowArmPose FMeleeMotionSettings::Mirror(const FThrowArmPose& Pose)
{
	FThrowArmPose Result;
	Result.Hand = FVector(Pose.Hand.X, -Pose.Hand.Y, Pose.Hand.Z);
	Result.Elbow = FVector(Pose.Elbow.X, -Pose.Elbow.Y, Pose.Elbow.Z);
	// The bones of the left arm point the other way: mirrored at the XZ plane, and every axis turned around.
	Result.Rotation = FQuat(FVector::YAxisVector, UE_PI) * Pose.Rotation;
	return Result;
}

void FMeleeMotionSettings::Sanitize()
{
	GuardHitTime = FMath::Max(GuardHitTime, 0.05f);
	QuickHalfLife = FMath::Max(QuickHalfLife, 0.01f);
}
