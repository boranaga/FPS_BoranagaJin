#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "SoundSystem/UIAudioPolicy.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "Settings/GameSettingsConfig.h"
#include "Settings/FPSGameUserSettings.h"
#include "Sound/SoundClass.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUIAudioPolicyTest, "FPS.Audio.UI.Policy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUIAudioPolicyTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("First hover"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Hover, false, 1.0, -1.0));
    TestFalse(TEXT("Hover spam"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Hover, false, 1.04, 1.0));
    TestTrue(TEXT("Hover interval elapsed"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Hover, false, 1.09, 1.0));
    TestTrue(TEXT("Click independent of hover"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Click, false, 1.0, 1.0));
    TestTrue(TEXT("Open independent of hover"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Open, false, 1.0, 1.0));
    TestFalse(TEXT("Silent cleanup"), FUIAudioPolicy::CanSubmit(ESoundID::UI_Close, true, 1.0, -1.0));
    TestFalse(TEXT("None"), FUIAudioPolicy::CanSubmit(ESoundID::None, false, 1.0, -1.0));
    TestFalse(TEXT("World sound excluded"), FUIAudioPolicy::CanSubmit(ESoundID::Enemy_Alert, false, 1.0, -1.0));
    TestFalse(TEXT("Music excluded"), FUIAudioPolicy::CanSubmit(ESoundID::BGM_MainMenu, false, 1.0, -1.0));
    TestEqual(TEXT("Master and UI gain"), UFPSGameUserSettings::VolumeToGain(0.5f) *
        UFPSGameUserSettings::VolumeToGain(0.5f), 0.0625f);
    return true;
}

// This test intentionally fails until the editor assets have been registered.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUIAudioAssetsTest, "FPS.Audio.UI.Assets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FUIAudioAssetsTest::RunTest(const FString& Parameters)
{
    const UGameSoundDataAsset* Data = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
    const USoundClass* UIClass = GetDefault<UGameSettingsConfig>()->UIClass.LoadSynchronous();
    if (!TestNotNull(TEXT("Sound registry"), Data) || !TestNotNull(TEXT("UI sound class"), UIClass)) return false;
    const ESoundID IDs[] = { ESoundID::UI_Hover, ESoundID::UI_Click, ESoundID::UI_Open,
        ESoundID::UI_Close, ESoundID::UI_Confirm, ESoundID::UI_Error, ESoundID::UI_DragStart,
        ESoundID::UI_DropSuccess, ESoundID::UI_TabChange };
    for (ESoundID ID : IDs)
    {
        const FString Name = UEnum::GetValueAsString(ID);
        const FGameSoundData* Entry = Data->FindSoundData(ID);
        if (!TestNotNull(*Name, Entry)) continue;
        if (!TestNotNull(*(Name + TEXT(" sound")), Entry->Sound.Get())) continue;
        TestTrue(*(Name + TEXT(" SC_UI")), Entry->Sound->SoundClassObject == UIClass);
        TestNotNull(*(Name + TEXT(" concurrency")), Entry->Concurrency.Get());
    }
    return true;
}
#endif
