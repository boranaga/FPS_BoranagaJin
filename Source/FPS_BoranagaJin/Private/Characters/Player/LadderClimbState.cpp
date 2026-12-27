#include "Characters/Player/LadderClimbState.h"
#include "Characters/Player/PlayerMovementData.h"

namespace
{
	/** Hands on a rung stay this far inside the rails. */
	constexpr float GripInset = 6.5f;
	/** Hands on the rails stay this far below their upper end. */
	constexpr float RailTopMargin = 5.f;

	float Remap01(float Value, float Start, float End)
	{
		return End > Start ? FMath::Clamp((Value - Start) / (End - Start), 0.f, 1.f) : (Value >= End ? 1.f : 0.f);
	}
}

int32 FLadderGeometry::GetHandOffset(const FPlayerLadderSettings& Settings) const
{
	return FMath::Max(1, FMath::RoundToInt32(Settings.UpperHandHeight / FMath::Max(RungSpacing, 1.f)) - 1);
}

int32 FLadderGeometry::GetHighestBodyRung(const FPlayerLadderSettings& Settings) const
{
	const float Highest = GetRailTop() - RailTopMargin;
	const int32 HighestGrip = FMath::FloorToInt32((Highest - FirstRungHeight) / FMath::Max(RungSpacing, 1.f));
	return FMath::Clamp(HighestGrip - GetHandOffset(Settings) - 1, 0, FMath::Max(0, RungCount - 1));
}

FVector FLadderGeometry::GetGrip(int32 Rung, bool bRight) const
{
	const float Side = bRight ? 1.f : -1.f;
	const float Y = IsRailGrip(Rung) ? Width * 0.5f : FMath::Max(Width * 0.5f - GripInset, 5.f);
	return FVector(0.0, Side * Y, FMath::Min(GetRungHeight(Rung), GetRailTop() - RailTopMargin));
}

bool FLadderClimbState::Start(int32 InDirection, int32 HighestRung)
{
	if (Direction != 0 || InDirection == 0) return false;
	const int32 Step = InDirection > 0 ? 1 : -1;
	if (Rung + Step < 0 || Rung + Step > HighestRung) return false;
	Direction = Step;
	Progress = 0.f;
	return true;
}

float FLadderClimbState::Advance(float DeltaTime, const FPlayerLadderSettings& Settings)
{
	if (Direction == 0) return DeltaTime;
	const float Duration = FMath::Max(Direction > 0 ? Settings.StepUpTime : Settings.StepDownTime, 0.01f);
	const float Left = (1.f - Progress) * Duration;
	if (DeltaTime < Left)
	{
		Progress += DeltaTime / Duration;
		return 0.f;
	}
	Rung += Direction;
	Direction = 0;
	Progress = 0.f;
	return DeltaTime - Left;
}

float FLadderClimbState::GetBodyAlpha(int32 InDirection, float InProgress, const FPlayerLadderSettings& Settings)
{
	if (InDirection > 0)
	{
		// The exponent below 1 moves the fastest moment forward: a quick pull, then a soft arrival.
		return FMath::SmoothStep(0.f, 1.f, FMath::Pow(Remap01(InProgress, 0.f, Settings.UpBodyEnd), 0.8f));
	}
	if (InDirection < 0) return FMath::SmoothStep(0.f, 1.f, Remap01(InProgress, Settings.DownBodyStart, Settings.DownBodyEnd));
	return 0.f;
}

float FLadderClimbState::GetBodyRung(const FPlayerLadderSettings& Settings) const
{
	return Rung + Direction * GetBodyAlpha(Direction, Progress, Settings);
}

FLadderHandState FLadderClimbState::GetHand(bool bRight, int32 HandOffset, const FPlayerLadderSettings& Settings) const
{
	FLadderHandState Hand;
	Hand.FromRung = Rung + HandOffset + (bRight == IsRightHandUpper(Rung) ? 1 : 0);
	Hand.ToRung = Hand.FromRung;
	if (Direction == 0 || bRight != IsRightHandMoving()) return Hand;
	Hand.ToRung = Hand.FromRung + 2 * Direction;
	Hand.Alpha = Direction > 0 ? Remap01(Progress, Settings.UpHandStart, Settings.UpHandEnd) : Remap01(Progress, 0.f, Settings.DownHandEnd);
	return Hand;
}

float FLadderClimbState::GetHandPlantProgress(int32 InDirection, const FPlayerLadderSettings& Settings)
{
	return InDirection > 0 ? Settings.UpHandEnd : Settings.DownHandEnd;
}

float FLadderClimbState::GetFootStepProgress(int32 InDirection, const FPlayerLadderSettings& Settings)
{
	// A little before the end of the movement: the foot is on the rung while the weight still settles.
	return 0.95f * (InDirection > 0 ? Settings.UpBodyEnd : Settings.DownBodyEnd);
}
