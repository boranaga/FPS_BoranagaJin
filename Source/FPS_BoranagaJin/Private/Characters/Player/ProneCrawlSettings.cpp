#include "Characters/Player/ProneCrawlSettings.h"

FProneCrawlSettings::FProneCrawlSettings()
{
}

FQuat FProneCrawlSettings::MakeHandRotation(float Side, const FRotator& Turn)
{
	// Palm down, fingers forward. hand_l: fingers +X, palm -Y. hand_r: fingers -X, palm +Y (mirrored bones).
	const bool bRight = Side > 0.f;
	const FVector BoneX = bRight ? FVector(-1.0, 0.0, 0.0) : FVector(1.0, 0.0, 0.0);
	const FVector BoneY = bRight ? FVector(0.0, 0.0, -1.0) : FVector(0.0, 0.0, 1.0);
	const FQuat PalmDown = FRotationMatrix::MakeFromXY(BoneX, BoneY).ToQuat();
	// The left arm is the mirror image: yaw and roll change sign.
	const FRotator Mirrored = bRight ? Turn : FRotator(Turn.Pitch, -Turn.Yaw, -Turn.Roll);
	return Mirrored.Quaternion() * PalmDown;
}

FThrowArmPose FProneCrawlSettings::Evaluate(float Side, float Phase, float StrideLength, float CrawlWeight) const
{
	const double S = Side > 0.f ? 1.0 : -1.0;
	const auto Mirror = [S](const FVector& V) { return FVector(V.X, V.Y * S, V.Z); };

	FThrowArmPose RestPose;
	RestPose.Hand = Mirror(Rest);
	RestPose.Rotation = MakeHandRotation(Side, RestRotation);
	RestPose.Elbow = Mirror(Elbow);
	const float Weight = FMath::Clamp(CrawlWeight, 0.f, 1.f);
	if (Weight <= 0.f) return RestPose;

	// The left hand is half a cycle later: phase 0 sets the right hand down, 0.5 the left one.
	const float Share = FMath::Clamp(PlantShare, 0.2f, 0.8f);
	const float U = FMath::Fmod(Phase + (Side > 0.f ? 0.f : 0.5f) + 2.f, 1.f);
	const double Pull = FMath::Max(StrideLength, 1.f) * Share;
	const FVector Front = Mirror(Plant);
	const FVector Back = Front - FVector(Pull, 0.0, 0.0);

	FThrowArmPose Cycle;
	if (U < Share)
	{
		// On the ground: the body slides past the hand.
		const double T = U / Share;
		Cycle.Hand = Front - FVector(Pull * T, 0.0, 0.0);
		Cycle.Rotation = MakeHandRotation(Side, PlantRotation);
	}
	else
	{
		// Reach: lift off behind, swing past the head, overshoot a little and come down on the plant point.
		const double T = (U - Share) / (1.0 - Share);
		const double Ease = FMath::SmoothStep(0.0, 1.0, T);
		const double Arc = FMath::Sin(UE_DOUBLE_PI * T);
		const double Over = ReachOvershoot * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((T - 0.45) / 0.55, 0.0, 1.0));
		Cycle.Hand = FMath::Lerp(Back, Front, Ease) + FVector(Over, -ReachInward * S * Arc, LiftHeight * Arc);
		Cycle.Rotation = FQuat::Slerp(MakeHandRotation(Side, PlantRotation), MakeHandRotation(Side, ReachRotation), static_cast<float>(Arc));
	}
	// The elbow follows the hand half way, so the upper arm swings forward with the reach.
	Cycle.Elbow = Mirror(Elbow) + FVector((Cycle.Hand.X - Front.X) * 0.5, 0.0, 0.0);

	FThrowArmPose Out;
	Out.Hand = FMath::Lerp(RestPose.Hand, Cycle.Hand, static_cast<double>(Weight));
	Out.Rotation = FQuat::Slerp(RestPose.Rotation, Cycle.Rotation, Weight);
	Out.Elbow = FMath::Lerp(RestPose.Elbow, Cycle.Elbow, static_cast<double>(Weight));
	return Out;
}

void FProneCrawlSettings::EvaluateCarry(float Phase, float StrideLength, float Weight, FVector& OutLocation, FRotator& OutRotation) const
{
	const float W = FMath::Clamp(Weight, 0.f, 1.f);
	// The right hand motion around its mean, scaled down: the carried item moves forward and up with the right reach.
	const FThrowArmPose Hand = Evaluate(1.f, Phase, StrideLength, 1.f);
	const float Share = FMath::Clamp(PlantShare, 0.2f, 0.8f);
	const double Pull = FMath::Max(StrideLength, 1.f) * Share;
	const FVector Mean(Plant.X - Pull * 0.5, Plant.Y, Plant.Z);
	const FVector Motion = (Hand.Hand - Mean) * CarryCycleScale;
	// Roll towards the side of the hand that pulls: right while the right hand is down.
	const float RollWave = FMath::Sin(UE_TWO_PI * Phase);
	OutLocation = (CarryLocation + FVector(Motion.X, 0.0, Motion.Z)) * W;
	OutRotation = (CarryRotation + FRotator(0.f, 0.f, CarryRoll * RollWave)) * W;
}

void FProneCrawlSettings::Sanitize()
{
	EnterHalfLife = FMath::Max(EnterHalfLife, 0.01f);
	ExitHalfLife = FMath::Max(ExitHalfLife, 0.01f);
	BusyHalfLife = FMath::Max(BusyHalfLife, 0.01f);
	ViewPitchFollow = FMath::Clamp(ViewPitchFollow, 0.f, 1.f);
	CameraBobFollow = FMath::Clamp(CameraBobFollow, 0.f, 1.f);
	MaxReach = FMath::Clamp(MaxReach, 10.f, 62.f);
	PlantShare = FMath::Clamp(PlantShare, 0.2f, 0.8f);
	LiftHeight = FMath::Max(LiftHeight, 0.f);
	ReachOvershoot = FMath::Max(ReachOvershoot, 0.f);
	CarryCycleScale = FMath::Clamp(CarryCycleScale, 0.f, 1.f);
}
