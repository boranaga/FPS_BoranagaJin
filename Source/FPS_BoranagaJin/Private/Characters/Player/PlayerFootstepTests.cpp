#include "Characters/Player/PlayerFootstepSettings.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerFootstepPlantTest, "FPS.Footstep.PlantCrossing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerFootstepPlantTest::RunTest(const FString& Parameters)
{
	FPlayerFootstepSettings S;
	bool bRight = false;

	// Phase 0 = right foot plant, 0.5 = left foot plant (the camera dips and the arm swing turns there).
	TestEqual(TEXT("crossing 0.5"), S.CountFootPlants(0.45f, 0.1f, bRight), 1);
	TestFalse(TEXT("0.5 is the left foot"), bRight);
	TestEqual(TEXT("crossing 1.0"), S.CountFootPlants(0.95f, 0.1f, bRight), 1);
	TestTrue(TEXT("0 is the right foot"), bRight);
	TestEqual(TEXT("no crossing"), S.CountFootPlants(0.1f, 0.2f, bRight), 0);
	TestEqual(TEXT("landing exactly on the plant counts once"), S.CountFootPlants(0.25f, 0.25f, bRight), 1);
	TestEqual(TEXT("leaving the plant does not count again"), S.CountFootPlants(0.5f, 0.1f, bRight), 0);
	TestEqual(TEXT("phase above 1 (sprint offset) wraps"), S.CountFootPlants(1.45f, 0.1f, bRight), 1);
	TestFalse(TEXT("wrapped 1.5 is the left foot"), bRight);
	TestEqual(TEXT("one long frame crosses two plants"), S.CountFootPlants(0.4f, 0.7f, bRight), 2);
	TestTrue(TEXT("the last one is the right foot"), bRight);
	TestEqual(TEXT("standing still"), S.CountFootPlants(0.49f, 0.f, bRight), 0);
	TestEqual(TEXT("NaN advance"), S.CountFootPlants(0.49f, NAN, bRight), 0);

	// The offset moves the sound later along the stride.
	S.PhaseOffset = 0.05f;
	TestEqual(TEXT("offset: not yet at 0.52"), S.CountFootPlants(0.45f, 0.07f, bRight), 0);
	TestEqual(TEXT("offset: at 0.55"), S.CountFootPlants(0.52f, 0.04f, bRight), 1);
	S.PhaseOffset = -0.05f;
	TestEqual(TEXT("negative offset: at 0.45"), S.CountFootPlants(0.42f, 0.04f, bRight), 1);
	TestFalse(TEXT("negative offset keeps the foot"), bRight);
	S.PhaseOffset = 0.f;

	// A landing moves the stride onto the nearest plant, never more than a quarter stride.
	TestEqual(TEXT("align 0.1 back to 0"), S.GetPlantAlignment(0.1f), -0.1f, 1e-4f);
	TestEqual(TEXT("align 0.4 on to 0.5"), S.GetPlantAlignment(0.4f), 0.1f, 1e-4f);
	TestEqual(TEXT("align 0.9 on to 1"), S.GetPlantAlignment(0.9f), 0.1f, 1e-4f);
	TestEqual(TEXT("align 0.6 back to 0.5"), S.GetPlantAlignment(0.6f), -0.1f, 1e-4f);
	TestEqual(TEXT("on a plant"), S.GetPlantAlignment(0.5f), 0.f, 1e-4f);
	TestTrue(TEXT("quarter at most"), FMath::Abs(S.GetPlantAlignment(0.25f)) <= 0.25f + 1e-4f);
	S.PhaseOffset = 0.05f;
	TestEqual(TEXT("offset plant 0.55"), S.GetPlantAlignment(0.5f), 0.05f, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerFootstepAssetTest, "FPS.Footstep.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerFootstepAssetTest::RunTest(const FString& Parameters)
{
	const UGameAudioSettings* Settings = GetDefault<UGameAudioSettings>();
	const UGameSoundDataAsset* Data = Settings ? Settings->SoundDataAsset.LoadSynchronous() : nullptr;
	if (!TestNotNull(TEXT("sound data asset"), Data)) return false;
	// UFootstepComponent falls back to Player_Footstep while the "Player" profile has no surface set.
	const FGameSoundData* Step = Data->FindSoundData(ESoundID::Player_Footstep);
	TestTrue(TEXT("Player_Footstep has a sound"), Step && Step->Sound);
	// The landing sound of the footstep system (it falls back to the footstep without one).
	const FGameSoundData* Land = Data->FindSoundData(ESoundID::Player_Land);
	TestTrue(TEXT("Player_Land has a sound"), Land && Land->Sound);
	return true;
}

#endif
