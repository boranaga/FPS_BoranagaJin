// FPS.EnemyAI.Machine.*: turns generators and temperature regulators off and on with their panels (Docs/EnemyAI_Design.md 12.44).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/EnemyAnimInstance.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleElevator.h"
#include "Objects/PowerGenerator.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Objects/TemperatureRegulator.h"

#define ENEMY_MACHINE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Machine." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace EnemyMachineTests
{
	using namespace ThrowableTests;
	using EState = EPowerSwitchState;

	/** The Enemy of the game at the origin, in the room "Here". The machines hang at X = 900 and face it. The player is far away. */
	struct FPlant
	{
		static constexpr float Step = 0.02f;
		const FScope Scope;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UEnemyDecisionComponent* Decision = nullptr;
		UEnemyMemoryComponent* Memory = nullptr;
		UEnemyTacticalSubsystem* Tactics = nullptr;
		FEnemyMachineSettings* Rules = nullptr;
		APowerGenerator* Generator = nullptr;
		ATemperatureRegulator* Regulator = nullptr;
		ARoom* Rooms[2] = {};

		/** PanelHeight: of the panel of the generator above the floor. */
		explicit FPlant(float PanelHeight = 160.f, bool bGeneratorOn = true) : Scope(FVector(-3000.f, 0.f, 0.f))
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				Rooms[Index] = Scope.Spawn<ARoom>(ARoom::StaticClass(), FTransform(FVector(Index ? 3000.f : 400.f, 0.f, 100.f)));
				TArray<UBoxComponent*> Boxes;
				Rooms[Index]->GetComponents(Boxes);
				for (UBoxComponent* Box : Boxes) { if (Box->GetName() == TEXT("RoomBounds")) { Box->SetBoxExtent(FVector(800.f, 800.f, 250.f)); } }
			}
			Scope.SpawnBox(FVector(950.f, 0.f, 100.f), FVector(20.f, 1400.f, 400.f));

			const FTransform RegulatorPlace(FRotator(0.f, 90.f, 0.f), FVector(890.f, 350.f, FloorZ));
			Regulator = Scope.World->SpawnActorDeferred<ATemperatureRegulator>(LoadClass<ATemperatureRegulator>(nullptr, TEXT("/Game/BORANAGA/Objects/TemperatureRegulator/BP_TemperatureRegulator.BP_TemperatureRegulator_C")), RegulatorPlace);
			List<ARoom>(Regulator, TEXT("ControlledRooms")).Add(Rooms[0]);
			Regulator->FinishSpawning(RegulatorPlace);

			const FTransform GeneratorPlace(FRotator(0.f, 180.f, 0.f), FVector(906.f, -200.f, FloorZ + PanelHeight + 45.f));
			Generator = Scope.World->SpawnActorDeferred<APowerGenerator>(LoadClass<APowerGenerator>(nullptr, TEXT("/Game/BORANAGA/Objects/PowerGenerator/BP_PowerGenerator.BP_PowerGenerator_C")), GeneratorPlace);
			List<ATemperatureRegulator>(Generator, TEXT("PoweredTemperatureRegulators")).Add(Regulator);
			List<ARoom>(Generator, TEXT("PoweredRooms")).Add(Rooms[0]);
			*FindFProperty<FBoolProperty>(Generator->GetClass(), TEXT("bStartsPowered"))->ContainerPtrToValuePtr<bool>(Generator) = bGeneratorOn;
			Generator->FinishSpawning(GeneratorPlace);
			BuildNavigation(Scope);

			Tactics = Scope.World->GetSubsystem<UEnemyTacticalSubsystem>();
			FEnemyTacticalNode Nodes[2];
			for (int32 Index = 0; Index < 2; ++Index)
			{
				Nodes[Index].Id = Index ? "There" : "Here";
				Nodes[Index].Source = Rooms[Index];
				Nodes[Index].Center = Rooms[Index]->GetActorLocation();
				Nodes[Index].Bounds = FBox::BuildAABB(Nodes[Index].Center, FVector(800.f, 800.f, 250.f));
			}
			Tactics->SetGraphForTesting({ Nodes[0], Nodes[1] });

			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 25.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			State = Enemy->GetStateMachineComponent();
			Decision = Enemy->GetDecisionComponent();
			Memory = Enemy->GetMemoryComponent();
			Decision->Settings.bEnableEnvironmentalActions = false;
			Rules = &Decision->Settings.Machines;
			*FindFProperty<FFloatProperty>(State->GetClass(), TEXT("PatrolRoamRadius"))->ContainerPtrToValuePtr<float>(State) = 0.f;
			TickWithNavigation(Scope, 1.5f, [] {});
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
		}

		template <typename T>
		static TArray<TObjectPtr<T>>& List(UObject* Object, const TCHAR* Name)
		{
			return *Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<TArray<TObjectPtr<T>>>(Object);
		}

		static APowerSwitchPanel* Panel(const AActor* Machine)
		{
			TArray<AActor*> Children;
			Machine->GetAllChildActors(Children);
			for (AActor* Child : Children) { if (APowerSwitchPanel* Found = Cast<APowerSwitchPanel>(Child)) { return Found; } }
			return nullptr;
		}

		/** A strong hint that the player is in this room. */
		void Suspect(int32 Room) const
		{
			Memory->ResetBelief();
			Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::SightLost, Rooms[Room]->GetActorLocation() + FVector(Room ? 0.f : -500.f, 300.f, 0.f), 0.9f, 100.f));
		}

		void PlayerPresses(const AActor* Machine, bool bOn) const
		{
			(bOn ? Panel(Machine)->GetOnButton() : Panel(Machine)->GetOffButton())->Press(Scope.Player);
		}

		bool RunUntil(float Seconds, TFunctionRef<bool()> Done) const
		{
			for (float Time = 0.f; Time < Seconds; Time += Step)
			{
				Scope.Tick(Step * 0.9f, Step);
				if (Done()) { return true; }
			}
			return false;
		}
		void Run(float Seconds) const { RunUntil(Seconds, [] { return false; }); }

		bool Offers(bool bTurnOn, const AActor* Machine) const
		{
			FEnemyEnvironmentOffer Offer;
			return Decision->FindMachineOffer(bTurnOn, Offer) && Offer.Target == Panel(Machine);
		}
		bool IsBusy() const { return State->GetCurrentState() == EEnemyStateType::InteractEnvironment; }
	};
}

ENEMY_MACHINE_TEST(FEnemyMachineOffTest, "TurnsOff")
bool FEnemyMachineOffTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMachineTests;
	const FPlant Test;
	TestTrue(TEXT("Without a lead it leaves the machines alone"), !Test.RunUntil(2.5f, [&] { return Test.IsBusy(); }));
	TestNotNull(TEXT("Has seen the panel"), Test.Memory->FindKnownObject(FPlant::Panel(Test.Generator)));

	Test.Suspect(0);
	if (!TestTrue(TEXT("Goes to the generator"), Test.RunUntil(3.f, [&] { return Test.IsBusy(); }))) { return false; }
	TestTrue(TEXT("The generator first"), Test.State->DescribeMachineAction().Contains(Test.Generator->GetName()));
	const UControlPanelButtonComponent* Button = FPlant::Panel(Test.Generator)->GetOffButton();
	float Reached = -1.f, Nearest = BIG_NUMBER;
	const bool bOff = Test.RunUntil(12.f, [&]
	{
		FVector Place;
		bool bRight = false;
		if (Test.State->GetPressHand(Place, bRight))
		{
			if (Reached < 0.f) { Reached = Test.Scope.World->GetTimeSeconds(); }
			Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Place, Test.Enemy->GetMesh()->GetBoneLocation(bRight ? TEXT("hand_r") : TEXT("hand_l")))));
			TestEqual(TEXT("The OFF button"), Place, Button->GetComponentLocation());
		}
		return !Test.Generator->IsGeneratorPowered();
	});
	AddInfo(FString::Printf(TEXT("off after %.2f s in front of the panel, wrist %.0f cm from the button, %.0f cm away"), Test.Scope.World->GetTimeSeconds() - Reached, Nearest, FVector::Dist2D(Test.Enemy->GetActorLocation(), Button->GetComponentLocation())));
	if (!TestTrue(TEXT("Turned off"), bOff)) { return false; }
	TestTrue(TEXT("The wrist is a hand's length from the button"), Nearest < 20.f);
	TestTrue(TEXT("The regulator has no power"), Test.Regulator->GetPowerSwitchState() == EState::NoPower && Test.Regulator->IsSwitchedOn());
	const FEnemyMachineRecord Record = Test.Tactics->GetMachineRecord(Test.Generator);
	TestTrue(TEXT("Noted as its own work"), Record.bOffByEnemy && Record.bLastByEnemy);
	TestTrue(TEXT("The hand comes back"), Test.RunUntil(1.5f, [&] { return CastChecked<UEnemyAnimInstance>(Test.Enemy->GetMesh()->GetAnimInstance())->GetReachPose().Weight <= 0.f; }));
	TestTrue(TEXT("The plan ends"), Test.RunUntil(2.f, [&] { return !Test.IsBusy(); }));

	// It does not take its own work for the player's.
	Test.Run(6.f);
	TestEqual(TEXT("No clue about the player"), Test.Memory->CountKind(EEnemyEvidenceKind::EnvironmentalChange), 0);
	TestFalse(TEXT("Stays off"), Test.Generator->IsGeneratorPowered());
	return true;
}

ENEMY_MACHINE_TEST(FEnemyMachineOnTest, "TurnsOn")
bool FEnemyMachineOnTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMachineTests;
	{
		// Turned off by the player after the Enemy saw it running.
		const FPlant Test;
		Test.Run(1.5f);
		Test.PlayerPresses(Test.Regulator, false);
		TestTrue(TEXT("Turns the regulator on again"), Test.RunUntil(16.f, [&] { return Test.Regulator->IsOperating(); }));
		TestEqual(TEXT("A clue at the panel"), Test.Memory->CountKind(EEnemyEvidenceKind::EnvironmentalChange), 1);
		TestFalse(TEXT("Not noted as the player's"), Test.Tactics->GetMachineRecord(Test.Regulator).PlayerOnAt > 0.0);

		// Its own work, after the time set for it.
		const double Now = Test.Scope.World->GetTimeSeconds();
		Test.Tactics->PressMachineButton(Test.Generator, *FPlant::Panel(Test.Generator)->GetOffButton(), Test.Enemy);
		Test.Rules->TurnOnCooldown = 0.f;
		Test.Rules->DarkHoldTime = 4.f;
		Test.Memory->ResetBelief();
		Test.Run(2.f);
		TestFalse(TEXT("Not while it may still serve an ambush"), Test.Offers(true, Test.Generator));
		Test.Run(2.5f);
		TestTrue(TEXT("Afterwards it covers its tracks"), Test.Offers(true, Test.Generator));
		Test.Suspect(0);
		TestFalse(TEXT("Not with the player in that room"), Test.Offers(true, Test.Generator));
		AddInfo(FString::Printf(TEXT("own work after %.1f s"), Test.Scope.World->GetTimeSeconds() - Now));
	}
	{
		// The level starts with it off: that is how it should be.
		const FPlant Test(160.f, false);
		TestTrue(TEXT("Leaves it off"), !Test.RunUntil(4.f, [&] { return Test.IsBusy() || Test.Generator->IsGeneratorPowered(); }));
		TestNotNull(TEXT("Though it saw it"), Test.Memory->FindKnownObject(FPlant::Panel(Test.Generator)));
	}
	return true;
}

ENEMY_MACHINE_TEST(FEnemyMachineRulesTest, "Rules")
bool FEnemyMachineRulesTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMachineTests;
	const FPlant Test;
	// Only the choice is looked at here.
	const float Cooldown = Test.Rules->EnemyCooldown;
	Test.Rules->bEnable = false;
	Test.Run(1.5f);
	TestFalse(TEXT("No lead"), Test.Offers(false, Test.Generator));
	Test.Suspect(1);
	TestFalse(TEXT("The player is elsewhere"), Test.Offers(false, Test.Generator));
	Test.Suspect(0);
	TestTrue(TEXT("The player is in the room"), Test.Offers(false, Test.Generator));
	TestEqual(TEXT("Each Enemy waits between two machines"), Cooldown, 60.f);

	Test.Generator->Tags.Add(EnemyEnvironment::BlockedTag);
	TestTrue(TEXT("A protected generator is left alone, the regulator is not"), Test.Offers(false, Test.Regulator));
	Test.Generator->Tags.Reset();

	Test.Rules->MaxDistance = 400.f;
	TestFalse(TEXT("Too far"), Test.Offers(false, Test.Generator));
	Test.Rules->MaxDistance = 3000.f;

	// A player in the elevator must not get stuck there.
	ADestructibleElevator* Elevator = Test.Scope.Spawn<ADestructibleElevator>(ADestructibleElevator::StaticClass(), FTransform(FVector(-3000.f, 1500.f, FloorZ)));
	FPlant::List<ADestructibleElevator>(Test.Generator, TEXT("PoweredElevators")).Add(Elevator);
	TestTrue(TEXT("An empty elevator does not matter"), Test.Offers(false, Test.Generator));
	APlayerController* Controller = Test.Scope.World->SpawnActor<APlayerController>();
	Controller->Possess(Test.Scope.Player);
	Test.Scope.Player->SetActorLocation(Elevator->GetCabRoot()->GetComponentLocation() + FVector(0.f, 0.f, 100.f));
	TestTrue(TEXT("In the cab"), Elevator->IsActorInCab(Test.Scope.Player));
	TestFalse(TEXT("Not with the player in the elevator"), Test.Offers(false, Test.Generator));
	TArray<FEnemyEnvironmentOffer> Offers;
	EnemyEnvironment::QueryOffers(FPlant::Panel(Test.Generator), Test.Enemy, Offers);
	TestEqual(TEXT("Checked again before the press"), Offers.Num(), 0);
	Test.Scope.Player->SetActorLocation(FVector(-3000.f, 0.f, 0.f));

	// What the player turned on again stays on for a while, for every Enemy.
	Test.PlayerPresses(Test.Generator, false);
	Test.PlayerPresses(Test.Generator, true);
	TestFalse(TEXT("The player's choice is respected"), Test.Offers(false, Test.Generator));
	Test.Rules->PlayerRestoredProtection = 0.f;
	TestTrue(TEXT("For a limited time"), Test.Offers(false, Test.Generator));
	Test.Tactics->PressMachineButton(Test.Generator, *FPlant::Panel(Test.Generator)->GetOffButton(), Test.Enemy);
	Test.Tactics->PressMachineButton(Test.Generator, *FPlant::Panel(Test.Generator)->GetOnButton(), Test.Enemy);
	TestFalse(TEXT("Not the same machine again and again"), Test.Offers(false, Test.Generator));

	// A panel out of reach.
	const FPlant High(330.f);
	High.Rules->bEnable = false;
	High.Run(1.5f);
	High.Suspect(0);
	TestNotNull(TEXT("It knows the high panel"), High.Memory->FindKnownObject(FPlant::Panel(High.Generator)));
	TestTrue(TEXT("But takes the one it can reach"), High.Offers(false, High.Regulator));
	return true;
}

ENEMY_MACHINE_TEST(FEnemyMachineCancelTest, "Cancel")
bool FEnemyMachineCancelTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMachineTests;
	{
		const FPlant Test;
		Test.Run(1.5f);
		Test.Suspect(0);
		if (!TestTrue(TEXT("On its way"), Test.RunUntil(3.f, [&] { return Test.IsBusy(); }))) { return false; }
		Test.Run(0.5f);
		// The player comes into view.
		Test.Scope.Player->SetActorLocation(FVector(-1200.f, 0.f, 0.f));
		Test.State->SetTarget(Test.Scope.Player);
		Test.State->OnTargetFound();
		TestTrue(TEXT("Gives it up"), Test.RunUntil(0.5f, [&] { return Test.State->DescribeMachineAction().IsEmpty(); }));
		TestTrue(TEXT("Nothing was pressed"), Test.Generator->IsGeneratorPowered());
		TestFalse(TEXT("No machine in a fight"), Test.Decision->TryStartMachineAction());
	}
	{
		// Someone else is faster: it must not press the other button.
		const FPlant Test;
		Test.Run(1.5f);
		Test.Suspect(0);
		if (!TestTrue(TEXT("On its way"), Test.RunUntil(3.f, [&] { return Test.IsBusy(); }))) { return false; }
		Test.PlayerPresses(Test.Generator, false);
		TestTrue(TEXT("Sees that and stops"), Test.RunUntil(3.f, [&] { return !Test.State->DescribeMachineAction().Contains(Test.Generator->GetName()); }));
		TestFalse(TEXT("Still off"), Test.Generator->IsGeneratorPowered());
	}
	return true;
}

ENEMY_MACHINE_TEST(FEnemyMachineDoorTest, "ThroughDoor")
bool FEnemyMachineDoorTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMachineTests;
	const FPlant Test;
	Test.Run(1.5f);
	TestNotNull(TEXT("Has seen the panel"), Test.Memory->FindKnownObject(FPlant::Panel(Test.Generator)));

	// Then a wall with a closed door comes in between.
	ADestructibleDoor* Door = Test.Scope.World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform(FVector(450.f, 0.f, FloorZ)));
	*FindFProperty<FProperty>(Door->GetClass(), TEXT("InteractionType"))->ContainerPtrToValuePtr<EDoorInteractionType>(Door) = EDoorInteractionType::ControlPanel;
	UStaticMeshComponent* Mesh = Door->FindComponentByClass<UStaticMeshComponent>();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 150.f));
	Mesh->SetRelativeScale3D(FVector(0.05f, 2.f, 3.f));
	Door->FinishSpawning(FTransform(FVector(450.f, 0.f, FloorZ)));
	Test.Scope.SpawnBox(FVector(450.f, 850.f, 100.f), FVector(20.f, 1500.f, 400.f));
	Test.Scope.SpawnBox(FVector(450.f, -850.f, 100.f), FVector(20.f, 1500.f, 400.f));
	BuildNavigation(Test.Scope);

	Test.Suspect(0);
	bool bDoorHand = false;
	const bool bOff = Test.RunUntil(25.f, [&]
	{
		FVector Place;
		bool bRight = false;
		bDoorHand |= !Door->IsDoorOpen() && Test.State->GetPressHand(Place, bRight) && FVector::Dist2D(Place, Door->GetActorLocation()) < 200.0;
		return !Test.Generator->IsGeneratorPowered();
	});
	TestTrue(TEXT("The hand goes to the panel of the door"), bDoorHand);
	TestTrue(TEXT("Opens the door"), Door->IsDoorOpen());
	TestTrue(TEXT("Goes on to the generator and turns it off"), bOff);
	return true;
}

#endif
