#include "Characters/Player/CrouchCameraShake.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCrouchCameraShakeShapeTest, "FPS.Camera.CrouchShakeShape",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCrouchCameraShakeShapeTest::RunTest(const FString& Parameters)
{
	for (UClass* Class : { UCrouchStartCameraShake::StaticClass(), UCrouchEndCameraShake::StaticClass(),
		UStandStartCameraShake::StaticClass(), UStandEndCameraShake::StaticClass() })
	{
		const UCrouchCameraShakePattern* Pattern = Class->GetDefaultObject<UCrouchCameraShakeBase>()->GetCrouchPattern();
		if (!TestNotNull(*Class->GetName(), Pattern)) continue;
		TestTrue(TEXT("Has a finite duration"), Pattern->Duration > 0.f && Pattern->Duration < 1.f);
		TestTrue(TEXT("Moves the camera"), !Pattern->LocationAmplitude.IsNearlyZero() || !Pattern->RotationAmplitude.IsNearlyZero());

		// Starts and ends at rest, so the shake never pops the view.
		TestNearlyEqual(TEXT("Starts at rest"), Pattern->Evaluate(0.f), 0.f, 1e-4f);
		TestTrue(TEXT("Ends at rest"), FMath::Abs(Pattern->Evaluate(Pattern->Duration - 0.005f)) < 0.01f);
		TestNearlyEqual(TEXT("Zero after the end"), Pattern->Evaluate(Pattern->Duration + 0.1f), 0.f, 1e-4f);

		// The first swing goes the way of the amplitude, the swing back is smaller.
		float Peak = 0.f, Back = 0.f;
		for (float T = 0.f; T < Pattern->Duration; T += 0.005f)
		{
			const float V = Pattern->Evaluate(T);
			Peak = FMath::Max(Peak, V);
			Back = FMath::Min(Back, V);
		}
		TestTrue(TEXT("First swing is positive"), Peak > 0.4f && Peak <= 1.f);
		TestTrue(TEXT("Swing back is smaller"), -Back < Peak * 0.5f);
	}

	// The camera plays the C++ shakes unless a Blueprint replaces them.
	const UPlayerCameraComponent* Camera = GetDefault<UPlayerCameraComponent>();
	TestNotNull(TEXT("Camera defaults"), Camera);
	return true;
}

#endif
