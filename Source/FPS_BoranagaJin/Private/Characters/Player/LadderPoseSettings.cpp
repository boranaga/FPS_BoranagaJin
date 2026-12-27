#include "Characters/Player/LadderPoseSettings.h"

#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/ProneCrawlSettings.h"

FThrowArmPose FLadderPoseSettings::GetHold(bool bRight, const FVector& Grip, bool bRail) const
{
	const float Side = bRight ? 1.f : -1.f;
	const FVector& Wrist = bRail ? RailWrist : RungWrist;
	FThrowArmPose Hold;
	Hold.Hand = Grip + FVector(Wrist.X, Wrist.Y * Side, Wrist.Z);
	Hold.Rotation = FProneCrawlSettings::MakeHandRotation(Side, bRail ? RailRotation : RungRotation);
	return Hold;
}

FThrowArmPose FLadderPoseSettings::Move(bool bRight, const FThrowArmPose& From, const FThrowArmPose& To, float Alpha) const
{
	const float Way = FMath::SmoothStep(0.f, 1.f, Alpha);
	const float Arc = FMath::Sin(UE_PI * Way);
	FThrowArmPose Result;
	Result.Hand = FMath::Lerp(From.Hand, To.Hand, static_cast<double>(Way)) - FVector(ReachArc * Arc, 0.0, 0.0);
	const FRotator Turn(ReachRotation.Pitch * Arc, (bRight ? 1.f : -1.f) * ReachRotation.Yaw * Arc, (bRight ? 1.f : -1.f) * ReachRotation.Roll * Arc);
	Result.Rotation = Turn.Quaternion() * FQuat::Slerp(From.Rotation, To.Rotation, Way);
	return Result;
}

float FLadderPoseSettings::GetFingers(float Alpha) const
{
	return FMath::Max(1.f - FMath::SmoothStep(0.f, FingerShare, Alpha), FMath::SmoothStep(1.f - FingerShare, 1.f, Alpha));
}

FLadderHandPose FLadderPoseSettings::Evaluate(bool bRight, const FPlayerLadderPose& Pose, const FPlayerLadderSettings& Ladder) const
{
	FLadderHandPose Result;
	if (!bEnable || !Pose.IsActive()) { return Result; }

	const FLadderGeometry& Geometry = Pose.Geometry;
	const FLadderHandState Hand = Pose.Climb.GetHand(bRight, Geometry.GetHandOffset(Ladder), Ladder);
	const FThrowArmPose From = GetHold(bRight, Geometry.GetGrip(Hand.FromRung, bRight), Geometry.IsRailGrip(Hand.FromRung));
	const float Time = Pose.PhaseAlpha;
	switch (Pose.Phase)
	{
	case ELadderPhase::Climb:
		Result.Arm = Hand.ToRung == Hand.FromRung ? From
			: Move(bRight, From, GetHold(bRight, Geometry.GetGrip(Hand.ToRung, bRight), Geometry.IsRailGrip(Hand.ToRung)), Hand.Alpha);
		Result.Weight = 1.f;
		Result.Grip = GetFingers(Hand.Alpha);
		break;
	case ELadderPhase::Mount:
	case ELadderPhase::TopEntry:
	{
		// One hand after the other, the left one first.
		const float Start = Pose.Phase == ELadderPhase::Mount ? (bRight ? 0.35f : 0.12f) : (bRight ? 0.6f : 0.45f);
		const float End = Pose.Phase == ELadderPhase::Mount ? (bRight ? 0.75f : 0.5f) : (bRight ? 0.9f : 0.75f);
		const float Reach = FMath::Clamp((Time - Start) / (End - Start), 0.f, 1.f);
		Result.Arm = From;
		Result.Arm.Hand.X -= ReachArc * (1.f - FMath::SmoothStep(0.5f, 1.f, Reach));
		Result.Weight = FMath::SmoothStep(0.f, 1.f, Reach);
		Result.Grip = FMath::SmoothStep(1.f - FingerShare, 1.f, Reach);
		break;
	}
	case ELadderPhase::TopExit:
	{
		// Both hands go to the rails, push and let go while the body passes between them.
		const float Start = bRight ? 0.08f : 0.f;
		const float Way = FMath::Clamp((Time - Start) / 0.22f, 0.f, 1.f);
		const float Height = FMath::Min(Geometry.GetTopHeight() + ExitRailHeight, Geometry.GetRailTop() - 5.f);
		Result.Arm = Move(bRight, From, GetHold(bRight, FVector(0.0, (bRight ? 0.5 : -0.5) * Geometry.Width, Height), true), Way);
		const float Off = bRight ? 0.62f : 0.56f;
		Result.Weight = 1.f - FMath::SmoothStep(Off, Off + 0.22f, Time);
		Result.Grip = GetFingers(Way) * (1.f - FMath::SmoothStep(Off, Off + 0.08f, Time));
		break;
	}
	default:
		break;
	}
	return Result;
}

void FLadderPoseSettings::Sanitize()
{
	ReachArc = FMath::Max(ReachArc, 0.f);
	FingerShare = FMath::Clamp(FingerShare, 0.01f, 0.5f);
	MaxReach = FMath::Clamp(MaxReach, 10.f, 62.f);
	ExitRailHeight = FMath::Max(ExitRailHeight, 0.f);
	ReleaseHalfLife = FMath::Max(ReleaseHalfLife, 0.01f);
}
