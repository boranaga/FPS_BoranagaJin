#include "Characters/Player/BareHandSwingSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBareHandSwingPoseTest, "FPS.BareHand.ArmPose",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBareHandSwingPoseTest::RunTest(const FString& Parameters)
{
	FBareHandSwingSettings Settings;
	Settings.PhaseLag = 0.f;
	const FVector Gaits[] = { FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1), FVector(0.5, 0, 0.5), FVector(0.3, 0, 0), FVector(0.8, 0.1, 0.8) };

	for (const FVector& Weights : Gaits)
	{
		// Opposite arms: left leads at phase 0, right leads half a stride later.
		const FBareHandArmPose Left0 = Settings.EvaluateArm(-1.f, 0.f, Weights);
		const FBareHandArmPose Right0 = Settings.EvaluateArm(1.f, 0.f, Weights);
		TestTrue(TEXT("Left arm leads at phase 0"), Left0.Hand.X > Right0.Hand.X + 5.0);

		FVector Previous = Settings.EvaluateArm(1.f, 0.f, Weights).Hand;
		for (int32 Step = 0; Step <= 200; ++Step)
		{
			const float Phase = Step / 200.f;
			const FBareHandArmPose Right = Settings.EvaluateArm(1.f, Phase, Weights);
			const FBareHandArmPose Left = Settings.EvaluateArm(-1.f, Phase + 0.5f, Weights);
			TestTrue(TEXT("Arms mirror each other half a stride apart"),
				Left.Hand.Equals(Right.Hand * FVector(1, -1, 1), 0.01) && Left.ElbowTarget.Equals(Right.ElbowTarget * FVector(1, -1, 1), 0.01));

			const double Reach = FVector::Dist(Right.Hand, Settings.ShoulderAnchor);
			TestTrue(TEXT("Elbow stays bent, never folded or straight"), Reach > 30.0 && Reach <= Settings.MaxReach + 0.01);
			TestTrue(TEXT("Hand stays on its own side"), Right.Hand.Y > 0.0);
			TestTrue(TEXT("No jump, including the phase wrap"), FVector::Dist(Right.Hand, Previous) < 2.5);
			Previous = Right.Hand;
		}
	}

	// No gait weight: both hands rest, whatever the phase is.
	TestTrue(TEXT("Rest pose ignores the phase"), Settings.EvaluateArm(1.f, 0.1f, FVector::ZeroVector).Hand.Equals(Settings.EvaluateArm(1.f, 0.6f, FVector::ZeroVector).Hand, 0.001));

	Settings.bSwapArms = true;
	TestTrue(TEXT("bSwapArms makes the right arm lead"), Settings.EvaluateArm(1.f, 0.f, Gaits[0]).Hand.X > Settings.EvaluateArm(-1.f, 0.f, Gaits[0]).Hand.X);
	return true;
}

#endif
