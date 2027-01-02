#include "Characters/Player/ThrowMotionSettings.h"

namespace ThrowMotion
{
	constexpr int32 NumChannels = 10; // hand 3, elbow 3, quaternion 4

	FThrowArmPose EvaluateKeys(TConstArrayView<FThrowPoseKey> Keys, float KeyTime, int32 VelocityKey, const FVector& Velocity)
	{
		const int32 NumKeys = Keys.Num();
		if (NumKeys == 0) { return FThrowArmPose(); }
		TArray<double, TInlineAllocator<8>> Times;
		TArray<TStaticArray<double, NumChannels>, TInlineAllocator<8>> Values;
		Times.SetNumUninitialized(NumKeys);
		Values.SetNumUninitialized(NumKeys);
		for (int32 Key = 0; Key < NumKeys; ++Key)
		{
			Times[Key] = Keys[Key].Time;
			const FQuat Q = Keys[Key].Rotation.Quaternion();
			TStaticArray<double, NumChannels>& V = Values[Key];
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				V[Axis] = Keys[Key].Hand[Axis];
				V[3 + Axis] = Keys[Key].Elbow[Axis];
			}
			V[6] = Q.X; V[7] = Q.Y; V[8] = Q.Z; V[9] = Q.W;
			if (Key > 0)
			{
				// q and -q are the same rotation. Keep neighbours on the same side, so the curve takes the short way.
				const TStaticArray<double, NumChannels>& P = Values[Key - 1];
				if (P[6] * V[6] + P[7] * V[7] + P[8] * V[8] + P[9] * V[9] < 0.0)
				{
					for (int32 Channel = 6; Channel < NumChannels; ++Channel) { V[Channel] = -V[Channel]; }
				}
			}
		}

		if (NumKeys == 1)
		{
			FThrowArmPose Only;
			Only.Hand = Keys[0].Hand;
			Only.Elbow = Keys[0].Elbow;
			Only.Rotation = Keys[0].Rotation.Quaternion();
			return Only;
		}
		const double Time = FMath::Clamp(static_cast<double>(KeyTime), Times[0], Times[NumKeys - 1]);
		int32 First = 0;
		while (First < NumKeys - 2 && Time >= Times[First + 1]) { ++First; }
		const double Length = FMath::Max(Times[First + 1] - Times[First], 1e-4);
		const double U = FMath::Clamp((Time - Times[First]) / Length, 0.0, 1.0);
		const double U2 = U * U, U3 = U2 * U;

		const auto GetTangent = [&](int32 Key, int32 Channel) -> double
		{
			if (Key == 0 || Key == NumKeys - 1) { return 0.0; }
			if (Key == VelocityKey && Channel < 3) { return Velocity[Channel]; }
			// Harmonic mean of both slopes, 0 at a turning point: the curve does not run past its keys.
			const double A = (Values[Key][Channel] - Values[Key - 1][Channel]) / FMath::Max(Times[Key] - Times[Key - 1], 1e-4);
			const double B = (Values[Key + 1][Channel] - Values[Key][Channel]) / FMath::Max(Times[Key + 1] - Times[Key], 1e-4);
			return A * B > 0.0 ? 2.0 * A * B / (A + B) : 0.0;
		};

		double Out[NumChannels];
		for (int32 Channel = 0; Channel < NumChannels; ++Channel)
		{
			Out[Channel] = (2.0 * U3 - 3.0 * U2 + 1.0) * Values[First][Channel] + (U3 - 2.0 * U2 + U) * Length * GetTangent(First, Channel)
				+ (-2.0 * U3 + 3.0 * U2) * Values[First + 1][Channel] + (U3 - U2) * Length * GetTangent(First + 1, Channel);
		}

		FThrowArmPose Pose;
		Pose.Hand = FVector(Out[0], Out[1], Out[2]);
		Pose.Elbow = FVector(Out[3], Out[4], Out[5]);
		Pose.Rotation = FQuat(Out[6], Out[7], Out[8], Out[9]).GetNormalized();
		return Pose;
	}

	static FThrowArmPose EvaluateTrack(const FThrowArmTrack& Track, const FThrowPoseKey& Hold, float KeyTime, const FVector* ReleaseVelocity)
	{
		FThrowPoseKey Keys[] = { Track.Aim, Track.WindUp, Track.Release, Track.Follow, Track.Lower, Hold };
		Keys[UE_ARRAY_COUNT(Keys) - 1].Time = 1.f;
		return EvaluateKeys(Keys, KeyTime, ReleaseVelocity ? 2 : INDEX_NONE, ReleaseVelocity ? *ReleaseVelocity : FVector::ZeroVector);
	}
}

void FThrowArmTrack::Sanitize()
{
	// The curve divides by the time between two keys.
	constexpr float MinStep = 0.01f;
	Aim.Time = 0.f;
	WindUp.Time = FMath::Clamp(WindUp.Time, MinStep, 1.f - 4.f * MinStep);
	Release.Time = FMath::Clamp(Release.Time, WindUp.Time + MinStep, 1.f - 3.f * MinStep);
	Follow.Time = FMath::Clamp(Follow.Time, Release.Time + MinStep, 1.f - 2.f * MinStep);
	Lower.Time = FMath::Clamp(Lower.Time, Follow.Time + MinStep, 1.f - MinStep);
}

FThrowMotionSettings::FThrowMotionSettings()
{
	RightHold = { 1.f, FVector(32, 15, -21), FRotator(-33.6f, 155.0f, 2.9f), FVector(0, 50, -70) };
	LeftHold = { 1.f, FVector(14, -19, -52), FRotator(-43.5f, 18.4f, 162.9f), FVector(-5, -50, -70) };

	Overhand.Aim = { 0.f, FVector(27, 23, -7), FRotator(-81.5f, 0.0f, -107.5f), FVector(5, 70, -50) };
	Overhand.WindUp = { 0.14f, FVector(4, 33, 1), FRotator(-55.1f, -10.3f, -87.4f), FVector(-10, 90, -20) };
	Overhand.Release = { 0.34f, FVector(45, 13, 5), FRotator(-57.0f, 174.8f, 94.5f), FVector(25, 60, -40) };
	Overhand.Follow = { 0.48f, FVector(47, -6, -24), FRotator(26.1f, 150.6f, 71.7f), FVector(25, 60, -40) };
	Overhand.Lower = { 0.68f, FVector(24, 8, -48), FRotator(30.3f, 159.4f, 0.2f), FVector(0, 50, -70) };

	Underhand.Aim = { 0.f, FVector(30, 20, -27), FRotator(-23.0f, 171.9f, -66.2f), FVector(0, 50, -70) };
	Underhand.WindUp = { 0.16f, FVector(-8, 29, -44), FRotator(82.0f, -135.0f, -39.6f), FVector(-40, 50, -10) };
	Underhand.Release = { 0.34f, FVector(44, 12, -33), FRotator(17.5f, 177.0f, -79.5f), FVector(0, 50, -70) };
	Underhand.Follow = { 0.48f, FVector(49, 4, -20), FRotator(-27.3f, 166.8f, -69.7f), FVector(5, 50, -70) };
	Underhand.Lower = { 0.68f, FVector(24, 8, -48), FRotator(19.3f, 159.4f, 2.3f), FVector(0, 50, -70) };

	LeftHand.Aim = { 0.f, FVector(60, -15, -21), FRotator(21.0f, 9.5f, -105.6f), FVector(20, -60, -75) };
	LeftHand.WindUp = { 0.14f, FVector(64, -15, -17), FRotator(26.4f, 6.3f, -98.1f), FVector(20, -60, -75) };
	LeftHand.Release = { 0.34f, FVector(38, -20, -40), FRotator(-15.4f, 15.9f, -151.8f), FVector(-10, -50, -60) };
	LeftHand.Follow = { 0.48f, FVector(10, -22, -50), FRotator(-43.5f, 18.4f, 162.9f), FVector(-10, -50, -60) };
	LeftHand.Lower = { 0.68f, FVector(14, -19, -52), FRotator(-43.5f, 18.4f, 162.9f), FVector(-5, -50, -70) };
}

float FThrowMotionSettings::GetKeyTime(bool bOverhand, float Elapsed, float ReleaseDelay, float Duration) const
{
	const float ReleaseTime = GetRightTrack(bOverhand).Release.Time;
	const float Delay = FMath::Clamp(ReleaseDelay, 0.f, FMath::Max(Duration, 0.f));
	if (Elapsed < Delay) { return FMath::Max(Elapsed, 0.f) / Delay * ReleaseTime; }
	const float Rest = Duration - Delay;
	return Rest > UE_KINDA_SMALL_NUMBER ? FMath::Min(1.f, FMath::Lerp(ReleaseTime, 1.f, (Elapsed - Delay) / Rest)) : 1.f;
}

FThrowArmPose FThrowMotionSettings::EvaluateRight(bool bOverhand, float KeyTime, const FVector& ThrowDirection) const
{
	const FVector ReleaseVelocity = ThrowDirection.GetSafeNormal() * ReleaseHandSpeed;
	return ThrowMotion::EvaluateTrack(GetRightTrack(bOverhand), RightHold, KeyTime, &ReleaseVelocity);
}

FThrowArmPose FThrowMotionSettings::EvaluateLeft(float KeyTime) const
{
	return ThrowMotion::EvaluateTrack(LeftHand, LeftHold, KeyTime, nullptr);
}

FVector FThrowMotionSettings::GetReleasePoint(bool bOverhand) const
{
	const FThrowPoseKey& Release = GetRightTrack(bOverhand).Release;
	return Release.Hand + Release.Rotation.RotateVector(GrenadeInHand.GetLocation());
}

void FThrowMotionSettings::Sanitize()
{
	Overhand.Sanitize();
	Underhand.Sanitize();
	LeftHand.Sanitize();
	ReleaseHandSpeed = FMath::Max(ReleaseHandSpeed, 0.f);
	TransitionHalfLife = FMath::Max(TransitionHalfLife, 0.01f);
	GripOpenTime = FMath::Max(GripOpenTime, 0.01f);
}
