// FPS.PowerPanel.*: the ON / OFF panel of the generator and the temperature regulator (Docs/PowerSwitchPanel.md).
// FPS.PowerPanelRuntime.Look: needs a real viewport:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5_2F -game -ExecCmds="Automation RunTests FPS.PowerPanelRuntime; Quit" [-PowerPanelShots=<folder>]

#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Characters/InteractionComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Objects/PowerGenerator.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Objects/TemperatureRegulator.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace PowerPanelTests
{
	using State = EPowerSwitchState;
	const TCHAR* const GeneratorPath = TEXT("/Game/BORANAGA/Objects/PowerGenerator/BP_PowerGenerator.BP_PowerGenerator_C");
	const TCHAR* const RegulatorPath = TEXT("/Game/BORANAGA/Objects/TemperatureRegulator/BP_TemperatureRegulator.BP_TemperatureRegulator_C");

	APowerSwitchPanel* GetPanel(const AActor* Machine)
	{
		TArray<AActor*> Children;
		Machine->GetAllChildActors(Children);
		for (AActor* Child : Children) { if (APowerSwitchPanel* Panel = Cast<APowerSwitchPanel>(Child)) { return Panel; } }
		return nullptr;
	}

	/** The real Blueprints in front of the real player, who looks along -X. */
	struct FPanelScope : ThrowableTests::FScope
	{
		APlayerController* Controller = nullptr;
		APowerGenerator* Generator = nullptr;
		ATemperatureRegulator* Regulator = nullptr;
		ARoom* Room = nullptr;

		FPanelScope() : FScope(FVector::ZeroVector, 180.f)
		{
			Controller = World->SpawnActor<APlayerController>();
			Controller->Possess(Player);
			Room = Spawn<ARoom>(ARoom::StaticClass(), FTransform(FVector(0, 0, 2000)));

			const FTransform RegulatorPlace(FRotator(0.f, -90.f, 0.f), FVector(-170, 120, -100));
			Regulator = World->SpawnActorDeferred<ATemperatureRegulator>(LoadClass<ATemperatureRegulator>(nullptr, RegulatorPath), RegulatorPlace);
			List<ARoom>(Regulator, TEXT("ControlledRooms")).Add(Room);
			Regulator->FinishSpawning(RegulatorPlace);

			const FTransform GeneratorPlace(FVector(-170, -60, 122));
			Generator = World->SpawnActorDeferred<APowerGenerator>(LoadClass<APowerGenerator>(nullptr, GeneratorPath), GeneratorPlace);
			List<ATemperatureRegulator>(Generator, TEXT("PoweredTemperatureRegulators")).Add(Regulator);
			Generator->FinishSpawning(GeneratorPlace);
			Tick(0.2f);
		}

		template <typename T>
		static TArray<TObjectPtr<T>>& List(UObject* Object, const TCHAR* Name)
		{
			return *Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<TArray<TObjectPtr<T>>>(Object);
		}

		/** The camera only follows a local player, so it is put in place here. */
		UInteractionComponent* LookAt(const USceneComponent* Target) const
		{
			FMinimalViewInfo View;
			View.Location = Player->GetActorLocation() + FVector(0, 0, 65);
			View.Rotation = (Target->GetComponentLocation() - View.Location).Rotation();
			FCameraCacheEntry* Cache = FindFProperty<FStructProperty>(APlayerCameraManager::StaticClass(), TEXT("CameraCachePrivate"))
				->ContainerPtrToValuePtr<FCameraCacheEntry>(Controller->PlayerCameraManager);
			Cache->POV = View;
			Cache->TimeStamp = 1.f; // 0 counts as never updated.
			Player->GetInteractionComponent()->UpdateInteractionTarget();
			return Player->GetInteractionComponent();
		}

		bool Aims(const UControlPanelButtonComponent* Button) const { return LookAt(Button)->GetAimedPanelButton() == Button; }

		/** False when the button cannot be aimed at. */
		bool Press(UControlPanelButtonComponent* Button) const
		{
			if (!Aims(Button)) { return false; }
			Button->Press(Player);
			return true;
		}
	};

	void Break(ADestructibleObject* Object)
	{
		FDamageParams Damage;
		Damage.DamageAmount = 100000.f;
		Object->ReceiveDamage(Damage);
	}

	TArray<uint8> Save(AActor* Actor)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FSaveGameArchive Archive(Writer);
		Actor->Serialize(Archive);
		return Bytes;
	}

	template <typename T>
	void Load(T* Actor, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes, true);
		FSaveGameArchive Archive(Reader);
		Actor->Serialize(Archive);
		Actor->OnAfterLoad();
	}
}

#define POWER_PANEL_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.PowerPanel." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

POWER_PANEL_TEST(FPowerPanelSwitchTest, "SwitchesBothMachines")
bool FPowerPanelSwitchTest::RunTest(const FString& Parameters)
{
	const PowerPanelTests::FPanelScope Scope;
	for (ADestructibleObject* Machine : { static_cast<ADestructibleObject*>(Scope.Generator), static_cast<ADestructibleObject*>(Scope.Regulator) })
	{
		const APowerSwitchPanel* Panel = PowerPanelTests::GetPanel(Machine);
		const IPowerSwitchInterface* Switch = CastChecked<IPowerSwitchInterface>(Machine);
		if (!TestNotNull(Machine->GetName() + TEXT(" has a panel"), Panel)) { continue; }
		TestTrue(TEXT("Starts on"), Switch->GetPowerSwitchState() == EPowerSwitchState::On);
		TestFalse(TEXT("ON does nothing while on"), Scope.Aims(Panel->GetOnButton()));
		TestTrue(TEXT("The dot shows there"), Scope.Player->GetInteractionComponent()->GetCurrentControlPanel() == Panel->GetPanel());
		TestTrue(TEXT("OFF"), Scope.Press(Panel->GetOffButton()) && Switch->GetPowerSwitchState() == EPowerSwitchState::Off);
		TestFalse(TEXT("OFF does nothing while off"), Scope.Aims(Panel->GetOffButton()));
		TestTrue(TEXT("ON"), Scope.Press(Panel->GetOnButton()) && Switch->GetPowerSwitchState() == EPowerSwitchState::On);
	}
	return true;
}

POWER_PANEL_TEST(FPowerPanelOutageTest, "SwitchAndOutage")
bool FPowerPanelOutageTest::RunTest(const FString& Parameters)
{
	using namespace PowerPanelTests;
	const FPanelScope Scope;
	const APowerSwitchPanel* Main = GetPanel(Scope.Generator);
	const APowerSwitchPanel* Panel = GetPanel(Scope.Regulator);
	if (!TestTrue(TEXT("Panels"), Main && Panel)) { return false; }

	TestTrue(TEXT("The regulator keeps the room"), Scope.Room->IsTemperatureControlled());
	TestTrue(TEXT("Generator off"), Scope.Press(Main->GetOffButton()));
	TestTrue(TEXT("The regulator stops"), Scope.Regulator->GetPowerSwitchState() == State::NoPower && !Scope.Room->IsTemperatureControlled());
	TestFalse(TEXT("No button works without power"), Scope.Aims(Panel->GetOnButton()) || Scope.Aims(Panel->GetOffButton()));
	TestTrue(TEXT("Generator on"), Scope.Press(Main->GetOnButton()));
	TestTrue(TEXT("The regulator starts by itself"), Scope.Regulator->IsOperating() && Scope.Room->IsTemperatureControlled());

	TestTrue(TEXT("Regulator off"), Scope.Press(Panel->GetOffButton()) && !Scope.Room->IsTemperatureControlled());
	TestTrue(TEXT("The generator runs on"), Scope.Generator->IsGeneratorPowered());
	Scope.Generator->SetGeneratorPowered(false);
	Scope.Generator->SetGeneratorPowered(true);
	TestTrue(TEXT("Turned off by hand, it stays off when the power returns"), Scope.Regulator->GetPowerSwitchState() == State::Off);
	return true;
}

POWER_PANEL_TEST(FPowerPanelBreakTest, "BreakAndRepair")
bool FPowerPanelBreakTest::RunTest(const FString& Parameters)
{
	using namespace PowerPanelTests;
	const FPanelScope Scope;
	for (ADestructibleObject* Machine : { static_cast<ADestructibleObject*>(Scope.Regulator), static_cast<ADestructibleObject*>(Scope.Generator) })
	{
		const APowerSwitchPanel* Panel = GetPanel(Machine);
		IPowerSwitchInterface* Switch = CastChecked<IPowerSwitchInterface>(Machine);
		if (!TestNotNull(Machine->GetName(), Panel)) { continue; }
		Switch->SetSwitchedOn(false);
		Break(Machine);
		TestTrue(TEXT("Broken"), Switch->GetPowerSwitchState() == State::Broken);
		TestTrue(TEXT("The panel is out of the way"), !Scope.LookAt(Panel->GetOnButton())->GetCurrentControlPanel() && !Scope.Aims(Panel->GetOnButton()));
		Switch->SetSwitchedOn(true);
		TestTrue(TEXT("Cannot be switched on"), Switch->GetPowerSwitchState() == State::Broken);
		TestTrue(TEXT("Repaired, it runs"), Machine->CompleteRepair() && Switch->GetPowerSwitchState() == State::On);
		TestTrue(TEXT("The panel works again"), Scope.Press(Panel->GetOffButton()) && Switch->GetPowerSwitchState() == State::Off);
		Switch->SetSwitchedOn(true);
	}
	return true;
}

POWER_PANEL_TEST(FPowerPanelSaveTest, "Save")
bool FPowerPanelSaveTest::RunTest(const FString& Parameters)
{
	using namespace PowerPanelTests;
	const FPanelScope Scope;
	Scope.Regulator->SetSwitchedOn(false);
	const TArray<uint8> RegulatorOff = Save(Scope.Regulator);
	Scope.Generator->SetGeneratorPowered(false);
	const TArray<uint8> GeneratorOff = Save(Scope.Generator);
	Scope.Generator->SetGeneratorPowered(true);
	Scope.Regulator->SetSwitchedOn(true);

	Load(Scope.Regulator, RegulatorOff);
	TestTrue(TEXT("Regulator off after loading"), Scope.Regulator->GetPowerSwitchState() == State::Off && !Scope.Room->IsTemperatureControlled());
	TestTrue(TEXT("Its panel knows"), Scope.Aims(GetPanel(Scope.Regulator)->GetOnButton()));
	Load(Scope.Generator, GeneratorOff);
	TestTrue(TEXT("Generator off after loading"), Scope.Generator->GetPowerSwitchState() == State::Off);
	TestTrue(TEXT("The regulator has no power"), Scope.Regulator->GetPowerSwitchState() == State::NoPower);
	return true;
}

POWER_PANEL_TEST(FPowerPanelByHandTest, "PlacedByHand")
bool FPowerPanelByHandTest::RunTest(const FString& Parameters)
{
	using namespace PowerPanelTests;
	const FPanelScope Scope;
	const FTransform Place(FVector(-170, -150, 20));
	APowerSwitchPanel* Panel = Scope.World->SpawnActorDeferred<APowerSwitchPanel>(APowerSwitchPanel::StaticClass(), Place);
	*Panel->GetClass()->FindPropertyByName(TEXT("Machine"))->ContainerPtrToValuePtr<TObjectPtr<AActor>>(Panel) = Scope.Generator;
	Panel->FinishSpawning(Place);
	TestTrue(TEXT("Works from elsewhere"), Scope.Press(Panel->GetOffButton()) && !Scope.Generator->IsGeneratorPowered());
	TestTrue(TEXT("Both panels agree"), Scope.Aims(GetPanel(Scope.Generator)->GetOnButton()));
	// The machine may go first.
	Scope.Generator->Destroy();
	TestFalse(TEXT("Nothing to switch"), Panel->GetOnButton()->CanPress(Scope.Player));
	Panel->Destroy();
	return true;
}

#pragma region Runtime
namespace PowerPanelTests
{
	ACharacterPlayer* LookPlayer()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType != EWorldType::Game || !Context.GameViewport || !Context.World()) { continue; }
			const APlayerController* Controller = Context.World()->GetFirstPlayerController();
			return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
		}
		return nullptr;
	}

	void LookStep(TFunction<void()> Action, float Wait = 0.5f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void LookShot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("PowerPanelShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	template <typename T>
	T* FindMachine(const TCHAR* Name)
	{
		for (TActorIterator<T> It(LookPlayer()->GetWorld()); It; ++It) { if (It->GetActorNameOrLabel() == Name) { return *It; } }
		return nullptr;
	}

	void Aim(const USceneComponent* Target)
	{
		ACharacterPlayer* Player = LookPlayer();
		Player->GetController()->SetControlRotation((Target->GetComponentLocation() - Player->GetPawnViewLocation()).Rotation());
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPowerPanelLookTest, ThrowableTests::FTestBase, "FPS.PowerPanelRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPowerPanelLookTest::RunTest(const FString& Parameters)
{
	using namespace PowerPanelTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LookPlayer() != nullptr && LookPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	LookStep([this]
	{
		int32 Missing = 0;
		for (TActorIterator<ADestructibleObject> It(LookPlayer()->GetWorld()); It; ++It) { Missing += Cast<IPowerSwitchInterface>(*It) && !GetPanel(*It); }
		TestEqual(TEXT("Machines without a panel"), Missing, 0);
	}, 0.f);
	for (const bool bGenerator : { false, true })
	{
		const FString Prefix = bGenerator ? TEXT("generator") : TEXT("regulator");
		const auto Find = [bGenerator]() -> AActor*
		{
			if (bGenerator) { return FindMachine<APowerGenerator>(TEXT("BP_PowerGenerator_Room5")); }
			return FindMachine<ATemperatureRegulator>(TEXT("BP_TemperatureRegulator_Room5"));
		};
		LookStep([this, Find]
		{
			const AActor* Machine = Find();
			const APowerSwitchPanel* Panel = Machine ? GetPanel(Machine) : nullptr;
			if (!TestNotNull(TEXT("Panel"), Panel)) { return; }
			FVector Spot = Panel->GetActorLocation() + Panel->GetActorForwardVector() * 130.f;
			AFireZone::FindFloor(Panel->GetWorld(), Spot, 600.f, Spot);
			LookPlayer()->SetActorLocation(Spot + FVector(0, 0, 100), false, nullptr, ETeleportType::TeleportPhysics);
			Aim(Panel->GetPanel());
		}, 2.f);
		LookStep([Find, Prefix] { if (const AActor* M = Find()) { Aim(GetPanel(M)->GetOffButton()); } }, 0.5f);
		LookStep([Prefix] { LookShot(Prefix + TEXT("_1_on.png")); });
		LookStep([this, Find]
		{
			UInteractionComponent* Interaction = LookPlayer()->GetInteractionComponent();
			const AActor* Machine = Find();
			TestTrue(TEXT("OFF under the aim"), Machine && Interaction->GetAimedPanelButton() == GetPanel(Machine)->GetOffButton());
			if (UControlPanelButtonComponent* Button = Interaction->GetAimedPanelButton()) { Button->Press(LookPlayer()); }
		}, 1.f);
		LookStep([Prefix] { LookShot(Prefix + TEXT("_2_off.png")); });
		LookStep([Find]
		{
			const APowerSwitchPanel* Panel = GetPanel(Find());
			FVector Spot = Panel->GetActorLocation() + Panel->GetActorForwardVector() * 260.f;
			AFireZone::FindFloor(Panel->GetWorld(), Spot, 600.f, Spot);
			LookPlayer()->SetActorLocation(Spot + FVector(0, 0, 100), false, nullptr, ETeleportType::TeleportPhysics);
			Aim(Panel->GetPanel());
			// From here on the room is lit again.
			CastChecked<IPowerSwitchInterface>(Find())->SetSwitchedOn(true);
		}, 1.5f);
		LookStep([Prefix] { LookShot(Prefix + TEXT("_3_far.png")); });
		LookStep([Find] { Break(CastChecked<ADestructibleObject>(Find())); }, 2.f);
		LookStep([Prefix] { LookShot(Prefix + TEXT("_4_broken.png")); });
	}
	return true;
}
#pragma endregion

#endif
