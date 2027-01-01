// FPS.Breathing.*: breathing of the player (Docs/PlayerBreathing_Design.md).
// FPS.BreathingRuntime.* needs a map with a player:
// UnrealEditor-Cmd <project> <map> -game -RenderOffscreen -muteaudio -userdir=<temp> -ExecCmds="Automation RunTests FPS.BreathingRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Characters/DamageParams.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerBreathingModel.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Objects/Atmosphere/OxygenVolume.h"
#include "Settings/GameSettingsConfig.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "Tests/AutomationCommon.h"

namespace PlayerBreathingTests
{
	constexpr EAutomationTestFlags ModelFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** Stamina of UStaminaComponent (1000, 50/s, delay 1 s, minimum 50) and the breath on top of it. */
	struct FSimulation
	{
		FPlayerBreathingSettings Settings;
		FPlayerBreathInputs Inputs;
		FPlayerBreathState State;
		float Stamina = 1000.f;
		float LastRun = -999.f;
		float Time = 0.f;
		int32 RunStarts = 0;
		int32 TierChanges = 0;
		int32 Inhales = 0;
		int32 Exhales = 0;
		bool bWasRunning = false;

		void Run(float Seconds, float DeltaTime, bool bShift, float Activity = 0.f)
		{
			const int32 Frames = FMath::RoundToInt(Seconds / DeltaTime);
			for (int32 Frame = 0; Frame < Frames; ++Frame, Time += DeltaTime)
			{
				const bool bRunning = bShift && Stamina >= 50.f;
				RunStarts += bRunning && !bWasRunning ? 1 : 0;
				bWasRunning = bRunning;
				if (bRunning) { Stamina -= 50.f * DeltaTime; LastRun = Time; }
				else if (Time - LastRun >= 1.f) { Stamina = FMath::Min(Stamina + 50.f * DeltaTime, 1000.f); }

				Inputs.StaminaPercent = Stamina / 1000.f;
				Inputs.Activity = bRunning ? Settings.Activity.Run : Activity;
				const EPlayerBreathTier OldTier = State.Tier;
				State.UpdateLoad(Settings, Inputs, DeltaTime);
				TierChanges += State.Tier != OldTier ? 1 : 0;
				const EPlayerBreathStep Step = State.AdvancePhase(Settings, DeltaTime);
				Inhales += Step == EPlayerBreathStep::Inhale ? 1 : 0;
				Exhales += Step == EPlayerBreathStep::Exhale ? 1 : 0;
			}
		}
	};

	ACharacterPlayer* GetPlayer()
	{
		const ULocalPlayer* Local = GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr;
		const APlayerController* Controller = Local ? Local->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	}

	void Damage(EGameDamageType Type, float Amount)
	{
		FDamageParams Params;
		Params.DamageType = Type;
		Params.DamageAmount = Amount;
		GetPlayer()->ReceiveDamage(Params);
	}

	class FRuntimeTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		// The game itself logs at Error level.
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBreathingSprintTest, "FPS.Breathing.Sprint", PlayerBreathingTests::ModelFlags)
bool FPlayerBreathingSprintTest::RunTest(const FString& Parameters)
{
	// The table of chapter 5.1: 19 s sprint, then standing still.
	for (const float Rate : { 30.f, 60.f, 144.f })
	{
		const FString Name = FString::Printf(TEXT("%.0f fps, "), Rate);
		PlayerBreathingTests::FSimulation Sim;
		const auto Check = [&](float Until, bool bShift, float Load, EPlayerBreathTier Tier)
		{
			Sim.Run(Until - Sim.Time, 1.f / Rate, bShift);
			TestEqual(Name + FString::Printf(TEXT("load at %.0f s"), Until), Sim.State.Load, Load, 0.02f);
			TestTrue(Name + FString::Printf(TEXT("tier at %.0f s"), Until), Sim.State.Tier == Tier);
		};
		Check(3.f, true, 0.37f, EPlayerBreathTier::Light);
		Check(15.f, true, 0.66f, EPlayerBreathTier::Medium);
		Check(19.f, true, 0.89f, EPlayerBreathTier::Heavy);
		Check(22.f, false, 0.94f, EPlayerBreathTier::Heavy);
		Check(35.f, false, 0.43f, EPlayerBreathTier::Medium);
		Check(45.f, false, 0.09f, EPlayerBreathTier::Calm);
		TestEqual(Name + TEXT("each tier is passed once up and once down"), Sim.TierChanges, 6);
		TestTrue(Name + TEXT("inhales and exhales alternate"), FMath::Abs(Sim.Inhales - Sim.Exhales) <= 1 && Sim.Inhales > 15);
	}

	// Holding the sprint key at the floor of the stamina starts a run about once a second.
	PlayerBreathingTests::FSimulation Held;
	Held.Run(40.f, 1.f / 60.f, true, 0.1f);
	TestTrue(TEXT("the run flickers"), Held.RunStarts > 10);
	TestTrue(TEXT("the breath stays heavy"), Held.State.Tier == EPlayerBreathTier::Heavy);
	TestEqual(TEXT("the tier does not flicker"), Held.TierChanges, 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBreathingLoadTest, "FPS.Breathing.Load", PlayerBreathingTests::ModelFlags)
bool FPlayerBreathingLoadTest::RunTest(const FString& Parameters)
{
	const FPlayerBreathingSettings Settings;
	FPlayerBreathInputs Inputs;
	FPlayerBreathState State;
	State.Reset(Settings, Inputs);
	TestEqual(TEXT("healthy and rested"), State.Load, 0.f);
	TestEqual(TEXT("silent at rest"), State.GetVolume(Settings, 1.f), 0.f);
	TestEqual(TEXT("breaths per minute at rest"), State.GetBreathsPerMinute(Settings), 14.f, 0.01f);

	Inputs.StaminaPercent = 0.049f;
	TestEqual(TEXT("running stops at 49 stamina: fully exhausted"), FPlayerBreathState::GetFatigue(Settings, Inputs), 1.f);
	State.Reset(Settings, Inputs);
	TestTrue(TEXT("exhausted is heavy"), State.Tier == EPlayerBreathTier::Heavy);
	TestEqual(TEXT("sneaking cannot hide it"), State.GetVolume(Settings, 0.3f), 1.f, 0.01f);

	Inputs = FPlayerBreathInputs();
	const TPair<float, float> Injuries[] = { { 0.5f, 0.f }, { 0.4f, 0.14f }, { 0.3f, 0.29f }, { 0.15f, 0.5f }, { 0.01f, 0.5f } };
	for (const TPair<float, float>& Pair : Injuries)
	{
		Inputs.HealthPercent = Pair.Key;
		State.Reset(Settings, Inputs);
		TestEqual(FString::Printf(TEXT("load at health %.2f"), Pair.Key), State.Load, Pair.Value, 0.01f);
	}

	Inputs = FPlayerBreathInputs();
	Inputs.Oxygen = 0.3f;
	State.Reset(Settings, Inputs);
	TestEqual(TEXT("at the suffocation threshold"), State.Load, 0.8f, 0.01f);
	Inputs.Oxygen = 0.6f;
	TestEqual(TEXT("enough oxygen"), FPlayerBreathState::GetHypoxia(Settings, Inputs), 0.f, 0.001f);

	State = FPlayerBreathState();
	for (int32 Index = 0; Index < 20; ++Index) { State.AddBurst(Settings, Settings.Burst.Dash); }
	TestEqual(TEXT("bursts are limited"), State.Burst, Settings.Burst.Max);
	TestEqual(TEXT("soft landing"), Settings.Burst.GetLanding(100.f), 0.f);
	TestEqual(TEXT("hard landing"), Settings.Burst.GetLanding(5000.f), Settings.Burst.Land.Y);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBreathingPhaseTest, "FPS.Breathing.Phase", PlayerBreathingTests::ModelFlags)
bool FPlayerBreathingPhaseTest::RunTest(const FString& Parameters)
{
	FPlayerBreathingSettings Settings;
	FPlayerBreathState State;
	TestEqual(TEXT("empty lungs at the start"), State.GetWave(), -1.f, 0.001f);

	// 14 per minute: 4.29 s per breath, the exhale starts after 40%.
	TestTrue(TEXT("still inhaling"), State.AdvancePhase(Settings, 1.6f) == EPlayerBreathStep::None);
	TestTrue(TEXT("exhale"), State.AdvancePhase(Settings, 0.2f) == EPlayerBreathStep::Exhale);
	TestTrue(TEXT("full lungs"), State.GetWave() > 0.98f);

	// The breath waits for the end of a cough, then starts with an inhale.
	TestTrue(TEXT("held"), State.AdvancePhase(Settings, 5.f, true) == EPlayerBreathStep::None);
	TestEqual(TEXT("lungs stay empty"), State.GetWave(), -1.f, 0.001f);
	TestTrue(TEXT("still held"), State.AdvancePhase(Settings, 5.f, true) == EPlayerBreathStep::None);
	TestTrue(TEXT("inhale after the hold"), State.AdvancePhase(Settings, 0.016f) == EPlayerBreathStep::Inhale);

	// A hitch crosses several breaths, but only one sound is reported and the phase stays valid.
	State.Load = 1.f;
	State.AdvancePhase(Settings, 100.f);
	TestTrue(TEXT("phase after a hitch"), State.Phase >= 0.f && State.Phase < 1.f);
	TestTrue(TEXT("NaN frame"), State.AdvancePhase(Settings, NAN) == EPlayerBreathStep::None);

	// The sway has no jump anywhere in the cycle.
	float Previous = State.GetWave();
	float Largest = 0.f;
	for (int32 Frame = 0; Frame < 1000; ++Frame)
	{
		State.AdvancePhase(Settings, 1.f / 60.f);
		Largest = FMath::Max(Largest, FMath::Abs(State.GetWave() - Previous));
		Previous = State.GetWave();
	}
	TestTrue(TEXT("smooth sway"), Largest < 0.1f);

	Settings.RiseHalfLife = 0.f;
	Settings.InhaleRatio = FVector2f(0.f, 5.f);
	Settings.BreathsPerMinute = FVector2f(NAN, -1.f);
	Settings.TierExit = FVector3f(1.f, 1.f, 1.f);
	Settings.Sanitize();
	TestTrue(TEXT("bad settings are repaired"), Settings.RiseHalfLife > 0.f && Settings.InhaleRatio.X > 0.f && Settings.InhaleRatio.Y < 1.f
		&& Settings.BreathsPerMinute.X > 0.f && Settings.BreathsPerMinute.Y > 0.f && Settings.TierExit.X <= Settings.TierEnter.X);

	const FPlayerBreathSwaySettings Sway;
	TestEqual(TEXT("calm, aiming"), Sway.GetPitch(0.f, 1.f, 1.f), 0.1f, 0.001f);
	TestEqual(TEXT("out of breath, aiming"), Sway.GetPitch(1.f, -1.f, 1.f), -0.5f, 0.001f);
	TestEqual(TEXT("out of breath, hip"), Sway.GetPitch(1.f, 1.f, 0.f), 0.2f, 0.001f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBreathingAssetsTest, "FPS.Breathing.Assets", PlayerBreathingTests::ModelFlags)
bool FPlayerBreathingAssetsTest::RunTest(const FString& Parameters)
{
	const UGameSoundDataAsset* Sounds = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
	const USoundClass* SFXClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/BORANAGA/Sound/Settings/SC_SFX.SC_SFX"));
	if (!TestNotNull(TEXT("Sound data asset"), Sounds) || !TestNotNull(TEXT("SC_SFX"), SFXClass)) { return false; }
	// Player_Death has no audio in the project yet.
	for (const ESoundID ID : { ESoundID::Player_Breath_Light_In, ESoundID::Player_Breath_Light_Out, ESoundID::Player_Breath_Medium_In,
		ESoundID::Player_Breath_Medium_Out, ESoundID::Player_Breath_Heavy_In, ESoundID::Player_Breath_Heavy_Out,
		ESoundID::Player_Breath_Injured_In, ESoundID::Player_Breath_Injured_Out, ESoundID::Player_Breath_Mask_In,
		ESoundID::Player_Breath_Mask_Out, ESoundID::Player_Gasp, ESoundID::Player_Hurt, ESoundID::Player_Cough })
	{
		const FString Name = UEnum::GetValueAsString(ID);
		const FGameSoundData* Data = Sounds->FindSoundData(ID);
		if (!TestTrue(Name, Data && Data->Sound)) { continue; }
		TestTrue(Name + TEXT(" uses SC_SFX"), Data->Sound->SoundClassObject == SFXClass);
		TestTrue(Name + TEXT(" is not a loop"), Data->Sound->GetDuration() > 0.1f && Data->Sound->GetDuration() < 2.f);
		TestNull(Name + TEXT(" has no attenuation"), Data->Attenuation.Get());
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPlayerBreathingRuntimeTest, PlayerBreathingTests::FRuntimeTestBase, "FPS.BreathingRuntime.Player",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPlayerBreathingRuntimeTest::RunTest(const FString& Parameters)
{
	using namespace PlayerBreathingTests;
	const TSharedRef<TArray<FPlayerBreathEvent>> Events = MakeShared<TArray<FPlayerBreathEvent>>();
	const auto Step = [](TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	};
	const auto Breath = [] { return GetPlayer()->GetBreathingComponent(); };
	const auto Report = [this, Events](const TCHAR* Name)
	{
		int32 Played = 0;
		FString Last;
		for (const FPlayerBreathEvent& Event : *Events)
		{
			Played += Event.bPlayed ? 1 : 0;
			Last += FString::Printf(TEXT(" %s(%.2f%s)"), *UEnum::GetDisplayValueAsText(Event.SoundID).ToString(), Event.Volume, Event.bPlayed ? TEXT("") : TEXT(", silent"));
		}
		AddInfo(FString::Printf(TEXT("%s: %d events, %d played:%s"), Name, Events->Num(), Played, *Last));
		return Played;
	};

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetPlayer() && GetPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Needs a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));

	Step([this, Breath, Events]
	{
		if (!TestNotNull(TEXT("Breathing component"), Breath())) { return; }
		GetPlayer()->GetStaminaComponent()->ResetStamina();
		Breath()->OnBreath.AddLambda([Events](const FPlayerBreathEvent& Event) { Events->Add(Event); });
	}, 5.f);
	Step([this, Breath, Events, Report]
	{
		TestEqual(TEXT("silent at rest"), Report(TEXT("rest")), 0);
		TestTrue(TEXT("the breath still runs"), Events->Num() > 0);
		UStaminaComponent* Stamina = GetPlayer()->GetStaminaComponent();
		Stamina->ConsumeStamina(Stamina->GetCurrentStamina() - 40.f);
		Events->Reset();
	}, 6.f);
	Step([this, Breath, Events, Report]
	{
		TestTrue(TEXT("heavy without stamina"), Breath()->GetBreathTier() == EPlayerBreathTier::Heavy);
		TestTrue(TEXT("breaths are heard"), Report(TEXT("exhausted")) >= 5);
		Events->Reset();
		Damage(EGameDamageType::Melee, 5.f);
	}, 2.5f);
	Step([this, Breath, Events, Report]
	{
		TestTrue(TEXT("breath goes on after a hit"), Report(TEXT("hit")) >= 1);
		TestTrue(TEXT("with an inhale"), Events->Num() > 0 && (*Events)[0].bInhale);
		GetPlayer()->GetStaminaComponent()->ResetStamina();
		GetPlayer()->GetHealthComponent()->SetCurrHealth(GetPlayer()->GetHealthComponent()->GetMaxHealth() * 0.15f);
	}, 14.f);
	Step([Events] { Events->Reset(); }, 5.f);
	Step([this, Breath, Events, Report]
	{
		TestTrue(TEXT("low health is heard"), Report(TEXT("low health")) >= 1);
		TestTrue(TEXT("shaky breath"), Events->Num() > 0 && (Events->Last().SoundID == ESoundID::Player_Breath_Injured_In
			|| Events->Last().SoundID == ESoundID::Player_Breath_Injured_Out));
		Damage(EGameDamageType::Melee, 100000.f);
		TestTrue(TEXT("dead"), GetPlayer()->IsDead());
		Events->Reset();
	}, 4.f);
	Step([this, Events] { TestEqual(TEXT("no breath after death"), Events->Num(), 0); }, 0.1f);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPlayerBreathingVoicesTest, PlayerBreathingTests::FRuntimeTestBase, "FPS.BreathingRuntime.Voices",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPlayerBreathingVoicesTest::RunTest(const FString& Parameters)
{
	using namespace PlayerBreathingTests;
	/** One sample of every frame. */
	struct FRecord
	{
		TArray<ESoundID> Voices;
		TArray<float> Wave;
		TArray<float> HandPitch;
		TWeakObjectPtr<AOxygenVolume> Room;
	};
	const TSharedRef<FRecord> Record = MakeShared<FRecord>();
	const auto Step = [Record](TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		const TSharedRef<double> End = MakeShared<double>(0.0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Record, End, Wait]
		{
			const double Now = FPlatformTime::Seconds();
			if (*End == 0.0) { *End = Now + Wait; }
			const UPlayerBreathingComponent* Breath = GetPlayer()->GetBreathingComponent();
			Record->Voices.AddUnique(Breath->GetCurrentVoice());
			const UAnimInstance* Anim = GetPlayer()->GetArmMesh()->GetAnimInstance();
			const FStructProperty* Hand = Anim ? FindFProperty<FStructProperty>(Anim->GetClass(), TEXT("ConvertedCurrentRecoil_Rot")) : nullptr;
			if (Hand)
			{
				const FRotator Rotation = *Hand->ContainerPtrToValuePtr<FRotator>(Anim);
				// The arm mesh looks along +Y: the pitch on the screen turns around its X axis.
				Record->HandPitch.Add(static_cast<float>(Rotation.Quaternion().GetForwardVector().Z));
				Record->Wave.Add(Breath->GetBreathWave());
			}
			return Now >= *End;
		}));
	};
	const auto PickUp = [this](const TCHAR* Path)
	{
		UClass* Class = LoadClass<AItemPickUp>(nullptr, Path);
		AItemPickUp* Item = Class ? GetPlayer()->GetWorld()->SpawnActor<AItemPickUp>(Class, GetPlayer()->GetActorTransform()) : nullptr;
		if (TestNotNull(Path, Item)) { GetPlayer()->GetInventorySystemComponent()->TryStorePickup(Item); }
	};

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetPlayer() && GetPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Needs a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));

	Step([Record]
	{
		UWorld* World = GetPlayer()->GetWorld();
		Record->Room = World->SpawnActor<AOxygenVolume>(GetPlayer()->GetActorLocation(), FRotator::ZeroRotator);
		Record->Room->SetOxygenConcentration(0.32f);
	}, 6.f);
	Step([this, Record]
	{
		TestTrue(TEXT("thin air speeds up the breath"), GetPlayer()->GetBreathingComponent()->GetBreathLoad() > 0.6f);
		TestTrue(TEXT("a real breath"), Record->Voices.Contains(ESoundID::Player_Breath_Heavy_Out) || Record->Voices.Contains(ESoundID::Player_Breath_Medium_Out));
		Record->Voices.Reset();
		Record->Room->SetOxygenConcentration(1.f);
	}, 5.f);
	Step([this, Record, PickUp]
	{
		TestTrue(TEXT("gasp when the air is back"), Record->Voices.Contains(ESoundID::Player_Gasp));
		Record->Voices.Reset();
		Damage(EGameDamageType::Charge, 5.f);
	}, 2.f);
	Step([this, Record, PickUp]
	{
		TestTrue(TEXT("cry of pain"), Record->Voices.Contains(ESoundID::Player_Hurt));
		TestTrue(TEXT("shaky breath while knocked down"), Record->Voices.Contains(ESoundID::Player_Breath_Injured_In));
		Record->Voices.Reset();
		FDamageParams Jet;
		Jet.DamageAmount = 1.f;
		Jet.DamageType = EGameDamageType::Gas;
		Jet.ImpulseDirection = FVector::ForwardVector;
		GetPlayer()->ReceiveDamage(Jet);
	}, 0.6f);
	Step([this, Record]
	{
		TestTrue(TEXT("cry at the first touch of a gas jet"), Record->Voices.Contains(ESoundID::Player_Hurt));
		TestFalse(TEXT("not cut off by a cough"), Record->Voices.Contains(ESoundID::Player_Cough));
	}, 0.5f);
	Step([] { Damage(EGameDamageType::Gas, 1.f); }, 0.5f);
	Step([this, Record, PickUp]
	{
		TestTrue(TEXT("coughs in gas"), Record->Voices.Contains(ESoundID::Player_Cough));
		PickUp(TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C"));
	}, 3.f);
	Step([this, Record]
	{
		TestTrue(TEXT("gas mask is on"), GetPlayer()->GetInventorySystemComponent()->IsHeadgearActuallyEquipped());
		UStaminaComponent* Stamina = GetPlayer()->GetStaminaComponent();
		Stamina->ConsumeStamina(Stamina->GetCurrentStamina() - 40.f);
	}, 3.f);
	Step([Record] { Record->Voices.Reset(); }, 3.f);
	Step([this, Record, PickUp]
	{
		TestTrue(TEXT("breath in the mask"), Record->Voices.Contains(ESoundID::Player_Breath_Mask_In) && Record->Voices.Contains(ESoundID::Player_Breath_Mask_Out));
		TestFalse(TEXT("no other breath with the mask"), Record->Voices.Contains(ESoundID::Player_Breath_Heavy_Out));
		PickUp(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"));
	}, 3.f);
	Step([Record]
	{
		GetPlayer()->GetStaminaComponent()->ConsumeStamina(GetPlayer()->GetStaminaComponent()->GetCurrentStamina() - 40.f);
		Record->Wave.Reset();
		Record->HandPitch.Reset();
	}, 6.f);
	Step([this, Record]
	{
		// The weapon follows the lungs. The animation reads the breath of the frame before.
		TestTrue(TEXT("a weapon is held"), GetPlayer()->HasWeapon());
		const int32 Num = Record->Wave.Num();
		double MeanWave = 0.0, MeanHand = 0.0, Cross = 0.0, WaveSquare = 0.0, HandSquare = 0.0;
		for (int32 Index = 0; Index < Num; ++Index) { MeanWave += Record->Wave[Index] / Num; MeanHand += Record->HandPitch[Index] / Num; }
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const double Wave = Record->Wave[Index] - MeanWave;
			const double Hand = Record->HandPitch[Index] - MeanHand;
			Cross += Wave * Hand; WaveSquare += Wave * Wave; HandSquare += Hand * Hand;
		}
		const double Correlation = Cross / FMath::Sqrt(FMath::Max(WaveSquare * HandSquare, UE_DOUBLE_SMALL_NUMBER));
		const float Range = Num > 0 ? FMath::Max(Record->HandPitch) - FMath::Min(Record->HandPitch) : 0.f;
		AddInfo(FString::Printf(TEXT("sway: %d samples, correlation %.3f, range %.3f deg"), Num, Correlation, FMath::RadiansToDegrees(Range)));
		TestTrue(TEXT("the weapon moves with the breath"), FMath::Abs(Correlation) > 0.9 && Range > 0.f);
		Record->Voices.Reset();
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
	}, 0.1f);
	Step([this] { TestTrue(TEXT("a reset keeps the load of the stamina"), GetPlayer()->GetBreathingComponent()->GetBreathLoad() > 0.6f); }, 0.05f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
