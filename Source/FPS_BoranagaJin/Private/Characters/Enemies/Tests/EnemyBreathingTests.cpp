// FPS.EnemyAI.Breathing.*: breath of the Enemies (Docs/EnemyBreathing_System.md).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundCue.h"
#include "SoundSystem/EnemyBreathingComponent.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"

#define BREATHING_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Breathing." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace EnemyBreathingTests
{
	using namespace ThrowableTests;

	const TCHAR* const Names[] = { TEXT("Light_In"), TEXT("Light_Out"), TEXT("Medium_In"), TEXT("Medium_Out"), TEXT("Heavy_In"), TEXT("Heavy_Out"), TEXT("Injured_In"), TEXT("Injured_Out") };

	/** Counts the breaths. The state is put back every frame, because the AI would leave it. */
	struct FListener
	{
		const FScope& Scope;
		AEnemyBase* Enemy;
		TArray<FEnemyBreathEvent> Events;

		FListener(const FScope& InScope, AEnemyBase* InEnemy) : Scope(InScope), Enemy(InEnemy)
		{
			Enemy->GetBreathingComponent()->OnBreath.AddLambda([this](const FEnemyBreathEvent& Event) { Events.Add(Event); });
		}
		~FListener() { Enemy->GetBreathingComponent()->OnBreath.Clear(); }

		void Hold(EEnemyStateType State, float Seconds)
		{
			EEnemyStateType& Current = *FindFProperty<FEnumProperty>(UEnemyStateMachineComponent::StaticClass(), TEXT("CurrentState"))
				->ContainerPtrToValuePtr<EEnemyStateType>(Enemy->GetStateMachineComponent());
			Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
			for (float Time = 0.f; Time < Seconds; Time += 0.05f)
			{
				Current = State;
				Scope.Tick(0.05f);
			}
			Events.Reset();
			for (float Time = 0.f; Time < 12.f; Time += 0.05f)
			{
				Current = State;
				Scope.Tick(0.05f);
			}
		}
	};
}

BREATHING_TEST(FEnemyBreathingSettingsTest, "Settings")
bool FEnemyBreathingSettingsTest::RunTest(const FString& Parameters)
{
	const FEnemyBreathingSettings Settings;
	const FPlayerBreathingSettings Model = Settings.MakeModel();
	FPlayerBreathState State;
	State.UpdateLoad(Model, FPlayerBreathInputs(), 0.05f);
	TestTrue(TEXT("The Enemy has no silent tier"), State.Tier == EPlayerBreathTier::Light);
	TestEqual(TEXT("Quiet at rest"), Settings.GetVolume(0.f, EEnemyStateType::Idle), Settings.RestVolume);
	TestEqual(TEXT("Loud out of breath"), Settings.GetVolume(1.f, EEnemyStateType::Chase), 1.f);
	for (const EEnemyStateType Sneaking : { EEnemyStateType::Stalk, EEnemyStateType::AmbushWait })
	{
		TestEqual(TEXT("Silent while sneaking"), Settings.GetVolume(1.f, Sneaking), 0.f);
	}

	const UEnum* States = StaticEnum<EEnemyStateType>();
	for (int32 Index = 0; Index < States->NumEnums() - 1; ++Index)
	{
		const float Load = Settings.StateLoads.Get(static_cast<EEnemyStateType>(States->GetValueByIndex(Index)));
		TestTrue(States->GetNameStringByIndex(Index), Load >= 0.f && Load <= 1.f);
	}

	FEnemyBreathingSettings Broken;
	Broken.BreathsPerMinute = FVector2f(0.f, NAN);
	Broken.HalfLife = FVector2f(-1.f, 0.f);
	Broken.Volume = NAN;
	FPlayerBreathState BrokenState;
	BrokenState.UpdateLoad(Broken.MakeModel(), FPlayerBreathInputs(), 0.05f);
	TestTrue(TEXT("Broken data stays finite"), FMath::IsFinite(BrokenState.Load) && BrokenState.GetBreathsPerMinute(Broken.MakeModel()) >= 1.f && Broken.GetVolume(1.f, EEnemyStateType::Idle) == 0.f);
	return true;
}

BREATHING_TEST(FEnemyBreathingStatesTest, "States")
bool FEnemyBreathingStatesTest::RunTest(const FString& Parameters)
{
	using namespace EnemyBreathingTests;
	const FScope Scope(FVector(4000.f, 0.f, 0.f), 0.f);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector::ZeroVector, 0.f);
	UEnemyBreathingComponent* Breathing = Enemy->GetBreathingComponent();
	if (!TestNotNull(TEXT("Breathing component"), Breathing)) { return false; }
	FListener Listener(Scope, Enemy);

	const auto Report = [&](const TCHAR* Name)
	{
		const TArray<FEnemyBreathEvent>& Events = Listener.Events;
		AddInfo(FString::Printf(TEXT("%s: load %.2f, %d sounds in 12 s, volume %.2f, %s"), Name, Breathing->GetBreathLoad(), Events.Num(),
			Events.Num() ? Events.Last().Volume : 0.f, Events.Num() ? *UEnum::GetValueAsString(Events.Last().SoundID) : TEXT("-")));
		bool bAlternates = true;
		for (int32 Index = 1; Index < Events.Num(); ++Index) { bAlternates &= Events[Index].bInhale != Events[Index - 1].bInhale; }
		TestTrue(FString::Printf(TEXT("%s: in and out take turns"), Name), bAlternates);
	};

	Listener.Hold(EEnemyStateType::Idle, 1.f);
	Report(TEXT("Idle"));
	const int32 IdleCount = Listener.Events.Num();
	if (!TestTrue(TEXT("Breathes at rest"), IdleCount >= 3)) { return false; }
	const float IdleVolume = Listener.Events.Last().Volume;
	TestTrue(TEXT("Light at rest"), Listener.Events.Last().SoundID <= ESoundID::Enemy_Breath_Light_Out);

	Listener.Hold(EEnemyStateType::Attack, 6.f);
	Report(TEXT("Attack"));
	TestTrue(TEXT("Faster in a fight"), Listener.Events.Num() > IdleCount * 2);
	TestTrue(TEXT("Louder in a fight"), Listener.Events.Last().Volume > IdleVolume * 1.8f);
	TestTrue(TEXT("Heavy in a fight"), Listener.Events.Last().SoundID == ESoundID::Enemy_Breath_Heavy_In || Listener.Events.Last().SoundID == ESoundID::Enemy_Breath_Heavy_Out);

	for (const EEnemyStateType Sneaking : { EEnemyStateType::Stalk, EEnemyStateType::AmbushWait })
	{
		Listener.Hold(Sneaking, 0.1f);
		Report(TEXT("Sneaking"));
		TestEqual(TEXT("Holds its breath"), Listener.Events.Num(), 0);
	}

	Listener.Hold(EEnemyStateType::Hide, 20.f);
	Report(TEXT("Hide, after 20 s"));
	TestTrue(TEXT("Calms down"), Breathing->GetBreathLoad() < 0.25f);
	const float Rested = Breathing->GetBreathLoad();

	Enemy->GetStaminaComponent()->SetRecoveryEnabled(false);
	Enemy->GetStaminaComponent()->ConsumeStamina(Enemy->GetStaminaComponent()->GetCurrentStamina());
	Listener.Hold(EEnemyStateType::Hide, 6.f);
	Report(TEXT("Hide, no stamina"));
	TestTrue(TEXT("Tired"), Breathing->GetBreathLoad() > Rested + 0.4f);
	Enemy->GetStaminaComponent()->ResetStamina();
	Enemy->GetStaminaComponent()->SetRecoveryEnabled(true);

	FDamageParams Hit;
	Hit.DamageAmount = Enemy->GetMaxHealth() * 0.8f;
	Hit.DamageType = EGameDamageType::Bullet;
	Enemy->ReceiveDamage(Hit);
	Listener.Hold(EEnemyStateType::Hide, 25.f);
	Report(TEXT("Hide, wounded"));
	TestTrue(TEXT("Sounds wounded"), Listener.Events.Num() && Listener.Events.Last().SoundID >= ESoundID::Enemy_Breath_Injured_In);

	Hit.DamageAmount = Enemy->GetMaxHealth() * 2.f;
	Enemy->ReceiveDamage(Hit);
	Listener.Events.Reset();
	Scope.Tick(4.f);
	TestTrue(TEXT("Dead"), Enemy->IsDead());
	TestEqual(TEXT("The dead do not breathe"), Listener.Events.Num(), 0);
	return true;
}

BREATHING_TEST(FEnemyBreathingAssetsTest, "Assets")
bool FEnemyBreathingAssetsTest::RunTest(const FString& Parameters)
{
	const UGameSoundDataAsset* Sounds = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
	if (!TestNotNull(TEXT("Sound data asset"), Sounds)) { return false; }
	for (int32 Index = 0; Index < 8; ++Index)
	{
		const TCHAR* Name = EnemyBreathingTests::Names[Index];
		const FGameSoundData* Data = Sounds->FindSoundData(static_cast<ESoundID>(static_cast<int32>(ESoundID::Enemy_Breath_Light_In) + Index));
		if (!TestNotNull(Name, Data) || !TestNotNull(Name, Data->Sound.Get())) { continue; }
		TestNotNull(FString::Printf(TEXT("%s: attenuation, or it is heard everywhere"), Name), Data->Attenuation.Get());
		TestNotNull(FString::Printf(TEXT("%s: concurrency"), Name), Data->Concurrency.Get());
		TestTrue(FString::Printf(TEXT("%s: the right cue"), Name), Data->Sound->GetName().Contains(Name));
		TestEqual(FString::Printf(TEXT("%s: Enemy volume of the settings"), Name), GetNameSafe(static_cast<const UObject*>(Data->Sound->GetSoundClass())), FString(TEXT("SC_Enemy")));
		TestTrue(FString::Printf(TEXT("%s: short"), Name), Data->Sound->GetDuration() > 0.2f && Data->Sound->GetDuration() < 2.f);
	}
	const UClass* Class = LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C"));
	const AEnemyBase* Enemy = Class ? GetDefault<AEnemyBase>(Class) : nullptr;
	if (TestNotNull(TEXT("Enemy of the game"), Enemy))
	{
		TestNotNull(TEXT("It breathes"), Enemy->GetBreathingComponent());
		TestTrue(TEXT("It has a head"), Enemy->GetMesh()->DoesSocketExist(TEXT("head")));
	}
	return true;
}

#endif
