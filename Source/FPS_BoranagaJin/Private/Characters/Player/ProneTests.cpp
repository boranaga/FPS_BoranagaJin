#include "Characters/Player/ProneCrawlSettings.h"
#include "Characters/Player/PlayerMovementData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProneCrawlPlantTest, "FPS.Prone.CrawlPlant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProneCrawlPlantTest::RunTest(const FString& Parameters)
{
	const FProneCrawlSettings S;
	const float Stride = 75.f;

	// Phase 0 sets the right hand down on the plant point, 0.5 the left one (mirrored).
	const FThrowArmPose Right = S.Evaluate(1.f, 0.f, Stride, 1.f);
	const FThrowArmPose Left = S.Evaluate(-1.f, 0.5f, Stride, 1.f);
	TestTrue(TEXT("right hand on the plant point"), Right.Hand.Equals(S.Plant, 0.01));
	TestTrue(TEXT("left hand mirrored"), Left.Hand.Equals(FVector(S.Plant.X, -S.Plant.Y, S.Plant.Z), 0.01));

	// While down, the hand moves back exactly as far as the body moves forward: it stays on the ground spot.
	const float Dt = 0.1f;
	const FThrowArmPose Later = S.Evaluate(1.f, Dt, Stride, 1.f);
	TestEqual(TEXT("planted hand moves back with the body"), Right.Hand.X - Later.Hand.X, static_cast<double>(Stride * Dt), 0.01);
	TestEqual(TEXT("planted hand keeps its height"), Later.Hand.Z, Right.Hand.Z, 0.01);

	// The reach lifts the hand, and the cycle closes without a jump.
	const FThrowArmPose Mid = S.Evaluate(1.f, (S.PlantShare + 1.f) * 0.5f, Stride, 1.f);
	TestTrue(TEXT("reach lifts the hand"), Mid.Hand.Z > S.Plant.Z + 1.f);
	const FThrowArmPose End = S.Evaluate(1.f, 0.9999f, Stride, 1.f);
	TestTrue(TEXT("cycle closes"), End.Hand.Equals(S.Plant, 0.1));

	// No crawl weight = the rest pose.
	TestTrue(TEXT("rest pose"), S.Evaluate(1.f, 0.3f, Stride, 0.f).Hand.Equals(S.Rest, 0.01));

	// Palm down: the hand bones point their palm (hand_r +Y, hand_l -Y) to the ground.
	const FQuat PalmR = FProneCrawlSettings::MakeHandRotation(1.f, FRotator::ZeroRotator);
	const FQuat PalmL = FProneCrawlSettings::MakeHandRotation(-1.f, FRotator::ZeroRotator);
	TestTrue(TEXT("right palm down"), PalmR.RotateVector(FVector::RightVector).Equals(FVector::DownVector, 1e-4));
	TestTrue(TEXT("left palm down"), PalmL.RotateVector(-FVector::RightVector).Equals(FVector::DownVector, 1e-4));
	TestTrue(TEXT("right fingers forward"), PalmR.RotateVector(-FVector::ForwardVector).Equals(FVector::ForwardVector, 1e-4));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProneSettingsValidateTest, "FPS.Prone.SettingsValidate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProneSettingsValidateTest::RunTest(const FString& Parameters)
{
	FPlayerProneSettings S;
	S.ProneSpeed = -5.f;
	S.ProneCapsuleHalfHeight = 20.f;
	S.ProneCapsuleRadius = 35.f;
	S.GetUpSpeed = NAN;
	S.Validate();
	TestEqual(TEXT("speed reset"), S.ProneSpeed, 90.f);
	TestEqual(TEXT("radius never above the half height"), S.ProneCapsuleRadius, 20.f);
	TestEqual(TEXT("NaN reset"), S.GetUpSpeed, 90.f);
	return true;
}

#endif
