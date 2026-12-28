#include "Characters/Player/LadderClimbState.h"
#include "Characters/Player/LadderPoseSettings.h"
#include "Characters/Player/PlayerBreathingModel.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerMovementData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderStepTest, "FPS.Ladder.Step", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderStepTest::RunTest(const FString& Parameters)
{
	const FPlayerLadderSettings S;
	FLadderClimbState State;
	TestFalse(TEXT("nothing below the first rung"), State.Start(-1, 5));
	TestTrue(TEXT("up"), State.Start(1, 5));
	TestFalse(TEXT("no second step while one runs"), State.Start(1, 5));
	const float Half = S.StepUpTime * 0.5f;
	TestEqual(TEXT("time used up"), State.Advance(Half, S), 0.f);
	TestEqual(TEXT("time left over after the step"), State.Advance(Half + 0.1f, S), 0.1f, 1e-4f);
	TestEqual(TEXT("one rung"), State.Rung, 1);
	TestEqual(TEXT("at rest"), State.Direction, 0);
	State.Rung = 5;
	TestFalse(TEXT("not above the highest rung"), State.Start(1, 5));

	// The body never runs back, and stands still at both ends of a step: single rungs, not a lift.
	for (const int32 Direction : { 1, -1 })
	{
		float Last = 0.f, Fastest = 0.f;
		for (int32 Index = 1; Index <= 100; ++Index)
		{
			const float Alpha = FLadderClimbState::GetBodyAlpha(Direction, Index * 0.01f, S);
			TestTrue(TEXT("body goes one way"), Alpha >= Last - 1e-5f);
			Fastest = FMath::Max(Fastest, Alpha - Last);
			if (Index == 1 || Index == 100) TestTrue(TEXT("still at the ends"), Alpha - Last < 0.006f);
			Last = Alpha;
		}
		TestEqual(TEXT("whole rung"), Last, 1.f, 1e-4f);
		TestTrue(TEXT("clearly faster in the middle"), Fastest > 0.018f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderFrameRateTest, "FPS.Ladder.FrameRate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderFrameRateTest::RunTest(const FString& Parameters)
{
	const FPlayerLadderSettings S;
	for (const float Fps : { 10.f, 30.f, 60.f, 144.f })
	{
		// Holds the key: the time left after a step goes into the next one, so the frame rate does not change the speed.
		FLadderClimbState State;
		const int32 Frames = FMath::RoundToInt32(Fps * S.StepUpTime * 6.5f);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			float Left = 1.f / Fps;
			while (Left > 0.f)
			{
				State.Start(1, 100);
				Left = State.Advance(Left, S);
			}
		}
		TestEqual(FString::Printf(TEXT("rung at %.0f fps"), Fps), State.Rung, 6);
		TestEqual(FString::Printf(TEXT("progress at %.0f fps"), Fps), State.Progress, 0.5f, 0.08f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderHandsTest, "FPS.Ladder.Hands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderHandsTest::RunTest(const FString& Parameters)
{
	const FPlayerLadderSettings S;
	const FLadderGeometry Geometry;
	const int32 Offset = Geometry.GetHandOffset(S);
	FLadderClimbState State;
	State.Rung = 2;
	for (const int32 Direction : { 1, 1, 1, -1, -1 })
	{
		const FLadderHandState RightBefore = State.GetHand(true, Offset, S), LeftBefore = State.GetHand(false, Offset, S);
		TestEqual(TEXT("hands one rung apart"), FMath::Abs(RightBefore.FromRung - LeftBefore.FromRung), 1);
		State.Start(Direction, 100);
		const bool bRightMoves = State.IsRightHandMoving();
		TestEqual(TEXT("the moving hand travels two rungs"), State.GetHand(bRightMoves, Offset, S).ToRung - State.GetHand(bRightMoves, Offset, S).FromRung, 2 * Direction);
		TestEqual(TEXT("the other one holds"), State.GetHand(!bRightMoves, Offset, S).ToRung, State.GetHand(!bRightMoves, Offset, S).FromRung);
		const int32 Right = State.GetHand(true, Offset, S).ToRung, Left = State.GetHand(false, Offset, S).ToRung;
		State.Advance(10.f, S);
		TestEqual(TEXT("right hand stays where it arrived"), State.GetHand(true, Offset, S).FromRung, Right);
		TestEqual(TEXT("left hand stays where it arrived"), State.GetHand(false, Offset, S).FromRung, Left);
		if (Direction > 0 && State.Start(1, 100))
		{
			TestTrue(TEXT("hands alternate"), State.IsRightHandMoving() != bRightMoves);
			State.Direction = 0;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderReachTest, "FPS.Ladder.Reach", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderReachTest::RunTest(const FString& Parameters)
{
	const FPlayerLadderSettings S;
	const FLadderPoseSettings Hands;
	FPlayerLadderPose Pose;
	Pose.Phase = ELadderPhase::Climb;
	const int32 Highest = Pose.Geometry.GetHighestBodyRung(S);
	TestTrue(TEXT("the highest rung leaves less than a big step to the upper floor"),
		Pose.Geometry.GetTopHeight() - Pose.Geometry.GetRungHeight(Highest) < 110.f);
	// Standing eye height above the feet, shoulders below and behind the camera (first-person arms).
	constexpr double Eye = 168.0;
	double Farthest = 0.0;
	for (int32 Rung = 0; Rung < Highest; ++Rung)
	{
		Pose.Climb.Rung = Rung;
		Pose.Climb.Direction = 1;
		for (int32 Index = 0; Index <= 20; ++Index)
		{
			Pose.Climb.Progress = Index * 0.05f;
			const double Feet = Pose.Geometry.FirstRungHeight + Pose.Climb.GetBodyRung(S) * Pose.Geometry.RungSpacing;
			for (const bool bRight : { true, false })
			{
				const FLadderHandPose Hand = Hands.Evaluate(bRight, Pose, S);
				const FVector Shoulder = FVector(-S.StandOffDistance, 0.0, Feet + Eye) + (bRight ? FVector(6.4, 16.7, -21.0) : FVector(20.1, -17.1, -21.2));
				Farthest = FMath::Max(Farthest, FVector::Dist(Shoulder, Hand.Arm.Hand));
				TestEqual(TEXT("full weight"), Hand.Weight, 1.f);
				if (Pose.Climb.GetHand(bRight, Pose.Geometry.GetHandOffset(S), S).Alpha == 0.f) TestEqual(TEXT("a holding hand is closed"), Hand.Grip, 1.f, 1e-4f);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("farthest wrist %.1f cm from the shoulder"), Farthest));
	TestTrue(FString::Printf(TEXT("arms long enough (%.1f cm)"), Farthest), Farthest <= Hands.MaxReach);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderSettingsTest, "FPS.Ladder.SettingsValidate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderSettingsTest::RunTest(const FString& Parameters)
{
	FPlayerLadderSettings S;
	S.StepUpTime = NAN;
	S.StepDownTime = -1.f;
	S.MountTime = 0.f;
	S.SprintRate = 0.f;
	S.SprintBlendTime = NAN;
	S.Validate();
	TestTrue(TEXT("times usable"), FMath::IsFinite(S.StepUpTime) && S.StepUpTime > 0.f && S.StepDownTime > 0.f && S.MountTime > 0.f);
	TestTrue(TEXT("sprint never slower"), S.SprintRate >= 1.f && FMath::IsFinite(S.SprintBlendTime));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLadderBreathTest, "FPS.Ladder.BreathAlign", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLadderBreathTest::RunTest(const FString& Parameters)
{
	for (int32 Index = 0; Index < 50; ++Index)
	{
		const float Next = 0.74f * Index / 50.f;
		const float Rate = FPlayerBreathState::GetAlignRate(1.1f, Next, 0.74f, 0.15f);
		TestTrue(TEXT("never more than the limit"), Rate >= 0.85f - 1e-4f && Rate <= 1.15f + 1e-4f);
	}
	TestEqual(TEXT("already together"), FPlayerBreathState::GetAlignRate(1.f, 0.3f, 0.7f, 0.15f), 1.f, 1e-4f);
	TestEqual(TEXT("a little late: faster"), FPlayerBreathState::GetAlignRate(1.1f, 0.3f, 0.7f, 0.15f), 1.1f, 1e-3f);
	TestEqual(TEXT("off"), FPlayerBreathState::GetAlignRate(1.1f, 0.3f, 0.7f, 0.f), 1.f);
	return true;
}

#endif
