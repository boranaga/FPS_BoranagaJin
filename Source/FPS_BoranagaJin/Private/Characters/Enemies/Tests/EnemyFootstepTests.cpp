// FPS.EnemyAI.Footstep.*: Enemy footsteps (Docs/EnemyFootstep_System.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animation/AnimSequence.h"
#include "Characters/Enemies/EnemyBase.h"
#include "SoundSystem/AnimNotify_Footstep.h"
#include "SoundSystem/FootstepComponent.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "SoundSystem/SoundData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyFootstepSettingsTest, "FPS.EnemyAI.Footstep.Settings",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyFootstepSettingsTest::RunTest(const FString& Parameters)
{
	const UFootstepComponent* Footstep = GetDefault<AEnemyBase>()->GetFootstepComponent();
	if (!TestNotNull(TEXT("Footstep component"), Footstep)) { return false; }
	TestEqual(TEXT("Enemies have their own sound set"), Footstep->GetFootstepProfile(), FName(TEXT("Enemy")));

	const FAnimFootstepSettings Settings;
	TestEqual(TEXT("Quiet when slow"), Settings.GetVolumeAndPitch(0.f).X, Settings.QuietVolume);
	TestEqual(TEXT("Loud when fast"), Settings.GetVolumeAndPitch(2000.f).X, Settings.LoudVolume);
	const float Middle = Settings.GetVolumeAndPitch((Settings.QuietSpeed + Settings.LoudSpeed) * 0.5f).X;
	TestTrue(TEXT("In between"), Middle > Settings.QuietVolume && Middle < Settings.LoudVolume);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyFootstepAssetsTest, "FPS.EnemyAI.Footstep.Assets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyFootstepAssetsTest::RunTest(const FString& Parameters)
{
	const UGameSoundDataAsset* Sounds = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
	if (!TestNotNull(TEXT("Sound data asset"), Sounds)) { return false; }
	const FGameSoundData* Data = Sounds->FindSoundData(Sounds->FindFootstepSoundID(TEXT("Enemy"), SurfaceType_Default));
	if (TestNotNull(TEXT("Footstep sound of the Enemy profile"), Data))
	{
		TestNotNull(TEXT("Sound"), Data->Sound.Get());
		TestNotNull(TEXT("Attenuation, or the steps are heard everywhere"), Data->Attenuation.Get());
	}

	// The animations of ABP_EnemyAnimInstance that move the feet.
	for (const TCHAR* Path : { TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_Walk_.Anim_Monster_10_Walk_"),
		TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_Run.Anim_Monster_10_Run") })
	{
		const UAnimSequence* Sequence = LoadObject<UAnimSequence>(nullptr, Path);
		if (!TestNotNull(Path, Sequence)) { continue; }
		int32 Steps = 0;
		for (const FAnimNotifyEvent& Event : Sequence->Notifies) { Steps += Cast<UAnimNotify_Footstep>(Event.Notify) ? 1 : 0; }
		TestEqual(FString::Printf(TEXT("One step of each foot in %s"), *Sequence->GetName()), Steps, 2);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
