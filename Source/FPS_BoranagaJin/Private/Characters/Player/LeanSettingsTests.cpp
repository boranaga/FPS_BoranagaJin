#include "Characters/Player/PlayerMovementData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLeanSettingsValidateTest, "FPS.Lean.SettingsValidate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLeanSettingsValidateTest::RunTest(const FString& Parameters)
{
	// A new DataTable row starts with the values the camera used before they moved to the row.
	const FPlayerMovementRow Row;
	TestEqual(TEXT("Row distance"), Row.Lean.LeanDistance, 45.f);
	TestEqual(TEXT("Row roll"), Row.Lean.LeanRollAngle, 15.f);
	TestEqual(TEXT("Row in time"), Row.Lean.LeanInTime, 0.18f);
	TestTrue(TEXT("Row smooth"), Row.Lean.bSmoothLean);

	FPlayerLeanSettings Valid;
	Valid.LeanDistance = 30.f;
	Valid.LeanInTime = 0.5f;
	Valid.Validate();
	TestEqual(TEXT("Valid values stay"), Valid.LeanDistance, 30.f);
	TestEqual(TEXT("Valid time stays"), Valid.LeanInTime, 0.5f);

	FPlayerLeanSettings Bad;
	Bad.LeanDistance = -5.f;
	Bad.LeanRollAngle = 90.f;
	Bad.LeanInTime = 0.f;
	Bad.LeanOutTime = NAN;
	Bad.LeanCollisionRadius = 0.f;
	Bad.Validate();
	TestEqual(TEXT("Negative distance"), Bad.LeanDistance, 45.f);
	TestEqual(TEXT("Too much roll"), Bad.LeanRollAngle, 15.f);
	TestEqual(TEXT("Zero in time"), Bad.LeanInTime, 0.18f);
	TestEqual(TEXT("NaN out time"), Bad.LeanOutTime, 0.15f);
	TestEqual(TEXT("Zero radius"), Bad.LeanCollisionRadius, 10.f);
	return true;
}

#endif
