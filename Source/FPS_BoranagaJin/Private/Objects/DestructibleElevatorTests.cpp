#include "Objects/DestructibleElevator.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/DamageParams.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/ElevatorDisplayComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Objects/ElevatorLandingDoor.h"
#include "Objects/PowerGenerator.h"
#include "UI/ElevatorDisplayWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DestructibleElevatorTests
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// Game code logs errors in its normal flow, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
	};

	/** Floors at 0, 400 and 800 with halls at +X, a generator, and the real player Blueprint. */
	struct FScope
	{
		static constexpr double FloorHeight = 400.0;

		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		ADestructibleElevator* Elevator = nullptr;
		APowerGenerator* Generator = nullptr;
		TArray<AElevatorLandingDoor*> Doors;
		bool bWalkForward = false;

		void WalkForward(bool bWalk)
		{
			bWalkForward = bWalk;
			Player->GetPlayerMovementComponent()->SetMovementInputVector(FVector2D(0.0, bWalk ? 1.0 : 0.0));
		}

		explicit FScope(const FVector& PlayerLocation, TFunction<void(FScope&)> Configure = nullptr, int32 FloorCount = 3)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			for (int32 Floor = 0; Floor < FloorCount; ++Floor)
			{
				const double Z = Floor * FloorHeight;
				SpawnBox(FVector(418, 0, Z - 10), FVector(600, 600, 20));
				if (Floor > 0) SpawnBox(FVector(123, 0, Z - 92.5), FVector(10, 230, 165)); // shaft wall, flush with the sill
				Doors.Add(World->SpawnActor<AElevatorLandingDoor>(FVector(125, 0, Z), FRotator::ZeroRotator));
			}
			Generator = World->SpawnActorDeferred<APowerGenerator>(APowerGenerator::StaticClass(), FTransform(FVector(0, 3000, 0)));
			Elevator = World->SpawnActorDeferred<ADestructibleElevator>(ADestructibleElevator::StaticClass(), FTransform::Identity);
			TArray<FElevatorFloor>& Floors = *Value<TArray<FElevatorFloor>>(Elevator, TEXT("Floors"));
			for (AElevatorLandingDoor* Door : Doors) Floors.AddDefaulted_GetRef().LandingDoor = Door;
			Value<TArray<TObjectPtr<ADestructibleElevator>>>(Generator, TEXT("PoweredElevators"))->Add(Elevator);
			if (Configure) Configure(*this);
			Elevator->FinishSpawning(FTransform::Identity);
			Generator->FinishSpawning(FTransform(FVector(0, 3000, 0)));

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform(PlayerLocation), Params);
			Controller = World->SpawnActor<APlayerController>();
			if (Player) Controller->Possess(Player);
			Tick(0.5f);
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		static T* Value(UObject* Object, const TCHAR* Name)
		{
			return Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object);
		}

		void SpawnBox(const FVector& Center, const FVector& Size) const
		{
			const FTransform Transform(FRotator::ZeroRotator, Center);
			AStaticMeshActor* Box = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
			Box->SetMobility(EComponentMobility::Movable);
			Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Box->FinishSpawning(Transform);
			Box->SetActorScale3D(Size / 100.f);
		}

		void Step() const
		{
			++GFrameCounter;
			// Without a viewport the camera does not follow the controller.
			if (Player) Player->GetCameraComponent()->SetWorldRotation(Controller->GetControlRotation());
			if (bWalkForward) Player->AddMovementInput(FRotator(0, Controller->GetControlRotation().Yaw, 0).Vector());
			World->Tick(LEVELTICK_All, 0.02f);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f) Step();
		}

		bool TickUntil(TFunctionRef<bool()> Done, float MaxSeconds = 20.f) const
		{
			for (float Time = 0.f; Time < MaxSeconds; Time += 0.02f)
			{
				if (Done()) return true;
				Step();
			}
			return Done();
		}

		bool WaitFor(EElevatorState State, float MaxSeconds = 20.f) const
		{
			return TickUntil([&] { return Elevator->GetElevatorState() == State; }, MaxSeconds);
		}
		bool WaitForOpenAt(int32 Floor, float MaxSeconds = 30.f) const
		{
			return TickUntil([&] { return Elevator->GetElevatorState() == EElevatorState::Open && Elevator->GetCurrentFloor() == Floor; }, MaxSeconds);
		}

		void Press(EElevatorButtonType Type, int32 Floor = INDEX_NONE) const { Elevator->PressButton(Type, Floor, Player); }
		double CabZ() const { return Elevator->GetCabRoot()->GetComponentLocation().Z; }
		double FeetZ() const { return Player->GetActorLocation().Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }

		void MovePlayer(const FVector& Location) const
		{
			Player->SetActorLocation(Location);
			Player->GetPlayerMovementComponent()->ResetMovementRuntime();
			Tick(0.4f);
		}

		AElevatorButton* FindButton(EElevatorButtonType Type, int32 Floor) const
		{
			for (TActorIterator<AElevatorButton> It(World); It; ++It)
			{
				if (It->GetButtonType() == Type && It->GetFloorIndex() == Floor) return *It;
			}
			return nullptr;
		}

		/** What the real interaction trace finds when the player looks at a point. */
		AActor* LookAt(const FVector& Point) const
		{
			Controller->SetControlRotation((Point - Player->GetCameraComponent()->GetComponentLocation()).Rotation());
			Tick(0.1f);
			// Only a real viewport updates the camera manager.
			Controller->SetViewTarget(Player);
			Controller->PlayerCameraManager->bUseClientSideCameraUpdates = false;
			Controller->PlayerCameraManager->UpdateCamera(0.02f);
			Player->GetInteractionComponent()->UpdateInteractionTarget();
			if (const UControlPanelButtonComponent* Button = Player->GetInteractionComponent()->GetAimedPanelButton()) return Button->GetOwner();
			return Player->GetInteractionComponent()->GetCurrentInteractionTarget();
		}

		void Interact() const
		{
			if (UControlPanelComponent* Panel = Player->GetInteractionComponent()->GetCurrentControlPanel()) Panel->InputMode = EControlPanelInputOverride::InteractKey;
			Player->GetInteractionComponent()->TryInteract();
		}

		void BreakGenerator() const
		{
			FDamageParams Damage;
			Damage.DamageAmount = 100000.f;
			Generator->ReceiveDamage(Damage);
		}
	};

	const FVector InHall(260.0, 0.0, 95.0);
	const FVector InCab(20.0, 0.0, 95.0);
}

using namespace DestructibleElevatorTests;

#define ELEVATOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, DestructibleElevatorTests::FTestBase, "FPS.Elevator." Name, DestructibleElevatorTests::TestFlags)

ELEVATOR_TEST(FElevatorCallTest, "CallOpensLandingDoorFirst")
bool FElevatorCallTest::RunTest(const FString& Parameters)
{
	FScope Scope(InHall, [](FScope& S) { *FScope::Value<int32>(S.Elevator, TEXT("StartFloor")) = 2; });
	if (!TestNotNull(TEXT("Player"), Scope.Player)) return false;
	TestEqual(TEXT("Starts at the third floor"), Scope.CabZ(), 800.0, 0.1);

	AElevatorButton* Button = Scope.FindButton(EElevatorButtonType::HallUp, 0);
	if (!TestNotNull(TEXT("Hall button"), Button)) return false;
	TestNull(TEXT("No down button at the bottom"), Scope.FindButton(EElevatorButtonType::HallDown, 0));
	TestNull(TEXT("No up button at the top"), Scope.FindButton(EElevatorButtonType::HallUp, 2));
	TestTrue(TEXT("The landing door cannot be used from the hall"), Scope.LookAt(FVector(125, 0, 120)) != Scope.Doors[0]);
	if (!TestTrue(TEXT("The trace finds the hall button"), Scope.LookAt(Button->GetActorLocation()) == Button)) return false;
	TestNull(TEXT("No prompt target"), Scope.Player->GetInteractionComponent()->GetCurrentInteractionTarget());
	Scope.Interact();
	TestTrue(TEXT("Button lit"), Button->IsLit());

	if (!TestTrue(TEXT("Arrives"), Scope.WaitFor(EElevatorState::Opening))) return false;
	TestEqual(TEXT("At the hall floor"), Scope.CabZ(), 0.0, 0.1);
	TestFalse(TEXT("Button off"), Button->IsLit());
	Scope.Tick(0.3f);
	TestTrue(TEXT("Landing door first"), Scope.Doors[0]->IsDoorOpen());
	TestEqual(TEXT("Cab door waits"), Scope.Elevator->GetCabDoorOpenAlpha(), 0.f);
	TestTrue(TEXT("Opens"), Scope.WaitForOpenAt(0));
	Scope.Tick(15.f);
	TestTrue(TEXT("Stays open"), Scope.Elevator->GetElevatorState() == EElevatorState::Open && Scope.Doors[0]->IsDoorOpen());
	TestFalse(TEXT("Other floors stay closed"), Scope.Doors[1]->IsDoorOpen() || Scope.Doors[2]->IsDoorOpen());
	return true;
}

ELEVATOR_TEST(FElevatorRideTest, "RideCarriesPlayer")
bool FElevatorRideTest::RunTest(const FString& Parameters)
{
	FScope Scope(InCab);
	if (!TestNotNull(TEXT("Player"), Scope.Player)) return false;
	AElevatorButton* Button = Scope.FindButton(EElevatorButtonType::Floor, 2);
	if (!TestNotNull(TEXT("Floor button"), Button)) return false;
	if (!TestTrue(TEXT("The trace finds the floor button"), Scope.LookAt(Button->GetActorLocation()) == Button)) return false;
	// Enemies are ACharacters.
	ACharacter* Enemy = Scope.World->SpawnActor<ACharacter>(FVector(-55, 55, 95), FRotator::ZeroRotator);
	Enemy->GetCharacterMovement()->bRunPhysicsWithNoController = true;
	Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	const auto GetEnemyGap = [&] { return FMath::Abs(Enemy->GetActorLocation().Z - Enemy->GetSimpleCollisionHalfHeight() - Scope.CabZ()); };
	Scope.Interact();
	if (!TestTrue(TEXT("Departs"), Scope.WaitFor(EElevatorState::Moving))) return false;

	double WorstGap = 0.0;
	double WorstEnemyGap = 0.0;
	bool bAlwaysGrounded = true;
	const bool bArrived = Scope.TickUntil([&]
	{
		WorstGap = FMath::Max(WorstGap, FMath::Abs(Scope.FeetZ() - Scope.CabZ()));
		WorstEnemyGap = FMath::Max(WorstEnemyGap, GetEnemyGap());
		bAlwaysGrounded &= Scope.Player->GetPlayerMovementComponent()->GetMovementState() == EMovementState::EMS_Move;
		return Scope.Elevator->GetElevatorState() == EElevatorState::Opening;
	});
	if (!TestTrue(TEXT("Arrives"), bArrived)) return false;
	TestTrue(FString::Printf(TEXT("Feet stay on the cab floor (worst gap %.2f)"), WorstGap), WorstGap < 3.0);
	TestTrue(TEXT("Never falls"), bAlwaysGrounded);
	TestTrue(FString::Printf(TEXT("An enemy travels along (worst gap %.2f)"), WorstEnemyGap), WorstEnemyGap < 5.0);
	TestEqual(TEXT("At the top"), Scope.CabZ(), 800.0, 0.1);
	Scope.Tick(0.3f);
	TestTrue(TEXT("Cab door first"), Scope.Elevator->GetCabDoorOpenAlpha() > 0.f);
	TestFalse(TEXT("Landing door waits"), Scope.Doors[2]->IsDoorOpen());
	TestTrue(TEXT("Opens"), Scope.WaitForOpenAt(2));
	TestTrue(TEXT("Both open"), Scope.Doors[2]->IsDoorOpen() && Scope.Elevator->GetCabDoorOpenAlpha() == 1.f);

	// And down again.
	Scope.Press(EElevatorButtonType::Floor, 0);
	WorstGap = 0.0;
	TestTrue(TEXT("Returns"), Scope.TickUntil([&]
	{
		WorstGap = FMath::Max(WorstGap, FMath::Abs(Scope.FeetZ() - Scope.CabZ()));
		return Scope.Elevator->GetElevatorState() == EElevatorState::Opening && Scope.Elevator->GetCurrentFloor() == 0;
	}, 30.f));
	TestTrue(FString::Printf(TEXT("Feet stay on the way down (worst gap %.2f)"), WorstGap), WorstGap < 3.0);
	return true;
}

ELEVATOR_TEST(FElevatorPanelTest, "EveryButtonCanBeAimedAt")
bool FElevatorPanelTest::RunTest(const FString& Parameters)
{
	FScope Scope(InCab, nullptr, 6);
	for (int32 Floor = 0; Floor < 6; ++Floor)
	{
		AElevatorButton* Button = Scope.FindButton(EElevatorButtonType::Floor, Floor);
		TestTrue(FString::Printf(TEXT("Floor %d"), Floor), Button && Scope.LookAt(Button->GetActorLocation()) == Button);
	}
	const UControlPanelComponent* CabPanel = Scope.Player->GetInteractionComponent()->GetCurrentControlPanel();
	AElevatorButton* Open = Scope.FindButton(EElevatorButtonType::DoorOpen, INDEX_NONE);
	TestTrue(TEXT("Door open"), Open && Scope.LookAt(Open->GetActorLocation()) == Open);
	TestTrue(TEXT("One panel for the whole cab"), CabPanel && CabPanel == Scope.Player->GetInteractionComponent()->GetCurrentControlPanel());
	Scope.LookAt(Open->GetActorLocation() - FVector(0, 0, 9));
	TestTrue(TEXT("The margin still shows the dot"), Scope.Player->GetInteractionComponent()->GetCurrentControlPanel() == CabPanel);

	// A button placed by hand, without any panel around it.
	AElevatorButton* Single = Scope.World->SpawnActorDeferred<AElevatorButton>(AElevatorButton::StaticClass(), FTransform::Identity);
	*FScope::Value<TObjectPtr<ADestructibleElevator>>(Single, TEXT("Elevator")) = Scope.Elevator;
	const FTransform Place(FRotator(0, 180, 0), Scope.Player->GetCameraComponent()->GetComponentLocation() + FVector(60, -20, 0));
	Single->FinishSpawning(Place);
	TestTrue(TEXT("A single button is its own panel"), Scope.LookAt(Place.GetLocation()) == Single);
	return true;
}

ELEVATOR_TEST(FElevatorDisplayTest, "DisplayFollowsCab")
bool FElevatorDisplayTest::RunTest(const FString& Parameters)
{
	FScope Scope(InCab, [](FScope& S)
	{
		(*FScope::Value<TArray<FElevatorFloor>>(S.Elevator, TEXT("Floors")))[0].DisplayName = FText::FromString(TEXT("B1"));
	});
	const UElevatorDisplayComponent* Component = Scope.Elevator->FindComponentByClass<UElevatorDisplayComponent>();
	const UElevatorDisplayWidget* Display = Component ? Cast<UElevatorDisplayWidget>(Component->GetUserWidgetObject()) : nullptr;
	if (!TestNotNull(TEXT("Display"), Display)) return false;
	const auto Check = [&](const TCHAR* What, const TCHAR* Floor, int32 Direction, EElevatorDisplayStatus Status)
	{
		TestEqual(FString(What) + TEXT(": floor"), Display->GetFloor().ToString(), Floor);
		TestEqual(FString(What) + TEXT(": direction"), Display->GetDirection(), Direction);
		TestTrue(FString(What) + TEXT(": status"), Display->GetStatus() == Status);
	};
	Check(TEXT("Waiting"), TEXT("B1"), 0, EElevatorDisplayStatus::None);

	Scope.Press(EElevatorButtonType::Floor, 2);
	if (!TestTrue(TEXT("Departs"), Scope.WaitFor(EElevatorState::Moving))) return false;
	Scope.Tick(0.1f);
	Check(TEXT("Going up"), TEXT("B1"), 1, EElevatorDisplayStatus::GoingUp);
	TestTrue(TEXT("Passes the second floor"), Scope.TickUntil([&] { return Scope.CabZ() > 300.0; }));
	Check(TEXT("Passing"), TEXT("2"), 1, EElevatorDisplayStatus::GoingUp);
	Scope.WaitFor(EElevatorState::Opening);
	Scope.Tick(0.1f);
	Check(TEXT("Arrived"), TEXT("3"), 0, EElevatorDisplayStatus::DoorOpening);
	Scope.WaitForOpenAt(2);
	Scope.Tick(0.1f);
	Check(TEXT("Open"), TEXT("3"), 0, EElevatorDisplayStatus::None);

	Scope.Press(EElevatorButtonType::Floor, 0);
	Scope.WaitFor(EElevatorState::Closing);
	Scope.Tick(0.1f);
	TestTrue(TEXT("Closing"), Display->GetStatus() == EElevatorDisplayStatus::DoorClosing);
	Scope.WaitFor(EElevatorState::Moving);
	TestTrue(TEXT("On the way down"), Scope.TickUntil([&] { return Scope.CabZ() < 500.0; }));
	Check(TEXT("Going down"), TEXT("2"), -1, EElevatorDisplayStatus::GoingDown);

	Scope.BreakGenerator();
	Scope.Tick(0.1f);
	Check(TEXT("Power failure"), TEXT("2"), 0, EElevatorDisplayStatus::OutOfService);
	Scope.Elevator->SetExternalPowerAvailable(true);
	Scope.Tick(0.1f);
	Check(TEXT("Power restored"), TEXT("2"), 0, EElevatorDisplayStatus::None);

	// The display must not cover the buttons of a tall building.
	FScope Tall(InCab, nullptr, 14);
	const UElevatorDisplayComponent* High = Tall.Elevator->FindComponentByClass<UElevatorDisplayComponent>();
	const AElevatorButton* Top = Tall.FindButton(EElevatorButtonType::Floor, 13);
	TestTrue(TEXT("Above the top button"), Top && High->Bounds.GetBox().Min.Z > Top->GetActorLocation().Z + 4.0);
	return true;
}

ELEVATOR_TEST(FElevatorOrderTest, "CollectiveOrder")
bool FElevatorOrderTest::RunTest(const FString& Parameters)
{
	FScope Scope(FVector(400, 0, 95), nullptr, 4);
	// Up to the top with an up call on the way; the down call at floor 1 waits for the way back.
	Scope.Press(EElevatorButtonType::Floor, 3);
	if (!TestTrue(TEXT("Departs"), Scope.WaitFor(EElevatorState::Moving))) return false;
	Scope.Press(EElevatorButtonType::HallDown, 1);
	Scope.Press(EElevatorButtonType::HallUp, 2);

	TArray<int32> Stops;
	Scope.TickUntil([&]
	{
		const int32 Floor = Scope.Elevator->GetCurrentFloor();
		if (Scope.Elevator->GetElevatorState() == EElevatorState::Open && (Stops.IsEmpty() || Stops.Last() != Floor)) Stops.Add(Floor);
		return Stops.Num() == 3;
	}, 90.f);
	TestTrue(TEXT("Three stops"), Stops.Num() == 3);
	if (Stops.Num() == 3) TestTrue(FString::Printf(TEXT("Order 2,3,1 (was %d,%d,%d)"), Stops[0], Stops[1], Stops[2]), Stops[0] == 2 && Stops[1] == 3 && Stops[2] == 1);
	return true;
}

ELEVATOR_TEST(FElevatorDoorOptionsTest, "DoorOptions")
bool FElevatorDoorOptionsTest::RunTest(const FString& Parameters)
{
	FScope Scope(InHall, [](FScope& S)
	{
		*FScope::Value<EElevatorDoorOrder>(S.Elevator, TEXT("CalledDoorOrder")) = EElevatorDoorOrder::CabDoorFirst;
		*FScope::Value<EElevatorDoorCloseOrder>(S.Elevator, TEXT("DoorCloseOrder")) = EElevatorDoorCloseOrder::CabDoorFirst;
		CastFieldChecked<FBoolProperty>(S.Elevator->GetClass()->FindPropertyByName(TEXT("bAutoCloseDoors")))->SetPropertyValue_InContainer(S.Elevator, true);
		*FScope::Value<float>(S.Elevator, TEXT("AutoCloseDelay")) = 4.f;
	});
	Scope.Press(EElevatorButtonType::HallUp, 0);
	Scope.Tick(0.3f);
	TestTrue(TEXT("Cab door first"), Scope.Elevator->GetCabDoorOpenAlpha() > 0.f && !Scope.Doors[0]->IsDoorOpen());
	if (!TestTrue(TEXT("Opens"), Scope.WaitForOpenAt(0))) return false;
	if (!TestTrue(TEXT("Closes by itself"), Scope.WaitFor(EElevatorState::Closing, 6.f))) return false;
	Scope.Tick(0.3f);
	TestTrue(TEXT("Cab door closes first"), Scope.Elevator->GetCabDoorOpenAlpha() < 1.f && Scope.Doors[0]->IsDoorOpen());

	// Somebody steps between the closing doors.
	Scope.MovePlayer(FVector(115, 0, 95));
	TestTrue(TEXT("Reopens"), Scope.WaitForOpenAt(0, 6.f));
	Scope.Tick(8.f);
	TestTrue(TEXT("Held open"), Scope.Elevator->GetElevatorState() == EElevatorState::Open);
	Scope.MovePlayer(InHall);
	TestTrue(TEXT("Closes when clear"), Scope.WaitFor(EElevatorState::Idle, 12.f));
	return true;
}

ELEVATOR_TEST(FElevatorEscapeTest, "PowerFailureEscape")
bool FElevatorEscapeTest::RunTest(const FString& Parameters)
{
	FScope Scope(InCab);
	if (!TestNotNull(TEXT("Player"), Scope.Player)) return false;
	AElevatorButton* Hatch = Scope.FindButton(EElevatorButtonType::Hatch, INDEX_NONE);
	if (!TestNotNull(TEXT("Hatch"), Hatch)) return false;
	TestTrue(TEXT("Hatch locked with power"), Scope.LookAt(Hatch->GetActorLocation()) != Hatch);

	Scope.Press(EElevatorButtonType::Floor, 2);
	if (!TestTrue(TEXT("Between floors"), Scope.TickUntil([&] { return Scope.CabZ() > 150.0; }))) return false;
	const double StopZ = Scope.CabZ();
	Scope.BreakGenerator();
	TestTrue(TEXT("Stopped"), Scope.Elevator->GetElevatorState() == EElevatorState::Stopped);
	Scope.Tick(2.f);
	TestEqual(TEXT("Exactly where it was"), Scope.CabZ(), StopZ, 0.001);
	TestFalse(TEXT("Buttons are dead"), Scope.Elevator->CanPressButton(EElevatorButtonType::Floor, 2, Scope.Player));
	TestFalse(TEXT("Cab doors stay shut while the roof is a way out"), Scope.Elevator->CanPressButton(EElevatorButtonType::DoorOpen, INDEX_NONE, Scope.Player));

	Scope.MovePlayer(FVector(20, 0, StopZ + 95));
	if (!TestTrue(TEXT("The trace finds the hatch"), Scope.LookAt(Hatch->GetActorLocation()) == Hatch)) return false;
	Scope.Interact();
	Scope.Tick(1.5f);
	TestTrue(TEXT("Hatch open"), Scope.Elevator->IsHatchOpen());
	if (!TestTrue(TEXT("The trace finds the open hatch"), Scope.LookAt(Hatch->GetActorLocation()) == Hatch)) return false;
	Scope.Interact();
	if (!TestTrue(TEXT("Climbing"), Scope.Elevator->IsClimbing())) return false;
	TestTrue(TEXT("Climb ends"), Scope.TickUntil([&] { return !Scope.Elevator->IsClimbing(); }, 6.f));
	Scope.Tick(0.5f);
	TestTrue(TEXT("On the roof"), Scope.Elevator->IsActorOnRoof(Scope.Player));
	TestEqual(TEXT("Standing on the roof"), Scope.FeetZ(), StopZ + 246.0, 3.0);

	// Force the landing door above.
	AElevatorLandingDoor* Door = Scope.Doors[1];
	if (!TestTrue(TEXT("The trace finds the landing door"), Scope.LookAt(FVector(122, 0, 500)) == Door)) return false;
	Scope.Interact();
	Scope.Tick(3.f);
	if (!TestTrue(TEXT("Landing door forced"), Door->IsDoorOpen() && !Door->IsDoorMoving())) return false;

	// Power returns while the player is still on the roof.
	Scope.Elevator->SetExternalPowerAvailable(true);
	Scope.Press(EElevatorButtonType::HallUp, 0);
	Scope.Tick(5.f);
	TestEqual(TEXT("Does not move under a player on the roof"), Scope.CabZ(), StopZ, 0.001);
	TestTrue(TEXT("The forced door stays open"), Door->IsDoorOpen());

	// The player leaves: hatch and door close, then the call is served.
	Scope.MovePlayer(FVector(260, 0, 495));
	TestTrue(TEXT("Serves the call"), Scope.WaitForOpenAt(0));
	TestFalse(TEXT("Hatch closed"), Scope.Elevator->IsHatchOpen());
	TestFalse(TEXT("Forced door closed"), Door->IsDoorOpen());
	return true;
}

ELEVATOR_TEST(FElevatorEveryStopTest, "EscapeFromAnyHeight")
bool FElevatorEveryStopTest::RunTest(const FString& Parameters)
{
	// Wherever the power fails, either the roof or the cab doors must be a way out.
	for (int32 Height = 20; Height < 800; Height += 30)
	{
		FScope Scope(InCab);
		Scope.Press(EElevatorButtonType::Floor, 2);
		Scope.TickUntil([&] { return Scope.CabZ() >= Height; });
		Scope.Elevator->SetExternalPowerAvailable(false);
		const bool bCabDoors = Scope.Elevator->CanPressButton(EElevatorButtonType::DoorOpen, INDEX_NONE, Scope.Player);
		Scope.Press(EElevatorButtonType::Hatch);
		Scope.Tick(1.2f);
		Scope.Press(EElevatorButtonType::Hatch);
		const bool bClimbs = Scope.Elevator->IsClimbing();
		TestTrue(FString::Printf(TEXT("Hatch works at %d"), Height), bClimbs);
		bool bRoofRoute = false;
		for (int32 Floor = 0; Floor < 3; ++Floor)
		{
			const double Sill = Floor * 400.0;
			const double Roof = Scope.CabZ() + 246.0;
			bRoofRoute |= Sill - Roof <= 120.0 && Sill + 215.0 - FMath::Max(Sill, Roof) >= 90.0;
		}
		// The cab doors are the way out exactly where the roof is not.
		TestEqual(FString::Printf(TEXT("Cab doors can be forced at %d"), Height), bCabDoors, !bRoofRoute);
	}
	return true;
}

ELEVATOR_TEST(FElevatorWalkOutTest, "WalkOutWithRealInput")
bool FElevatorWalkOutTest::RunTest(const FString& Parameters)
{
	// 150: roof level with floor 1. 270: crouch under the top of its door. 290: cab doors to floor 1.
	// 454: jump and climb to floor 2, a meter above the roof. 690: cab doors to floor 2.
	for (const double Height : { 150.0, 270.0, 290.0, 454.0, 690.0 })
	{
		FScope Scope(InCab);
		UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
		Scope.Press(EElevatorButtonType::Floor, 2);
		Scope.TickUntil([&] { return Scope.CabZ() >= Height; });
		Scope.BreakGenerator();
		Scope.Tick(0.2f);
		const FString Name = FString::Printf(TEXT(" at %.0f"), Height);
		const int32 ExitFloor = Height > 400.0 ? 2 : 1;
		if (Height == 290.0 || Height == 690.0)
		{
			Scope.Press(EElevatorButtonType::DoorOpen);
			if (!TestTrue(TEXT("Doors forced") + Name, Scope.WaitFor(EElevatorState::Open, 8.f))) continue;
			Scope.Press(EElevatorButtonType::DoorOpen);
			TestTrue(TEXT("Crawls") + Name, Scope.Elevator->IsClimbing());
			Scope.Tick(3.f);
		}
		else
		{
			Scope.Press(EElevatorButtonType::Hatch);
			Scope.Tick(1.2f);
			Scope.Press(EElevatorButtonType::Hatch);
			Scope.TickUntil([&] { return !Scope.Elevator->IsClimbing(); }, 6.f);
			Scope.Tick(0.3f);
			AElevatorLandingDoor* Door = Scope.Doors[ExitFloor];
			const double DoorZ = FMath::Max(Scope.CabZ() + 246.0 + 60.0, ExitFloor * 400.0 + 40.0);
			if (!TestTrue(TEXT("Door found") + Name, Scope.LookAt(FVector(122, 0, DoorZ)) == Door)) continue;
			Scope.Interact();
			Scope.Tick(3.f);
			Scope.Controller->SetControlRotation(FRotator::ZeroRotator);
			Movement->SetCrouchPressed(Height == 270.0);
			Scope.Tick(1.f);
			Scope.WalkForward(true);
			Movement->SetJumpPressed(Height == 454.0);
			Scope.Tick(1.5f);
			Scope.WalkForward(false);
			Movement->SetJumpPressed(false);
			Scope.Tick(0.8f);
		}
		const FVector Location = Scope.Player->GetActorLocation();
		TestTrue(FString::Printf(TEXT("Out in the hall%s (x %.0f, feet %.0f)"), *Name, Location.X, Scope.FeetZ()),
			Location.X > 160.0 && FMath::Abs(Scope.FeetZ() - ExitFloor * 400.0) < 3.0);
	}
	return true;
}

ELEVATOR_TEST(FElevatorBreakTest, "BrokenCabStays")
bool FElevatorBreakTest::RunTest(const FString& Parameters)
{
	FScope Scope(InCab);
	Scope.Press(EElevatorButtonType::Floor, 2);
	Scope.TickUntil([&] { return Scope.CabZ() > 100.0; });
	FDamageParams Damage;
	Damage.DamageAmount = 100000.f;
	Scope.Elevator->ReceiveDamage(Damage);
	const double StopZ = Scope.CabZ();
	Scope.Tick(3.f);
	TestTrue(TEXT("Dead"), Scope.Elevator->IsDead() && Scope.Elevator->IsOutOfService());
	TestEqual(TEXT("Cab stays"), Scope.CabZ(), StopZ, 0.001);
	TestEqual(TEXT("Player stands in it"), Scope.FeetZ(), StopZ, 3.0);
	TestTrue(TEXT("Hatch usable"), Scope.Elevator->CanPressButton(EElevatorButtonType::Hatch, INDEX_NONE, Scope.Player));
	Scope.Elevator->SetExternalPowerAvailable(true);
	TestFalse(TEXT("Power does not repair it"), Scope.Elevator->CanPressButton(EElevatorButtonType::Floor, 2, Scope.Player));
	return true;
}

ELEVATOR_TEST(FElevatorSaveTest, "SaveRestoresRide")
bool FElevatorSaveTest::RunTest(const FString& Parameters)
{
	FScope Scope(FVector(400, 0, 95));
	Scope.Press(EElevatorButtonType::Floor, 2);
	Scope.TickUntil([&] { return Scope.CabZ() > 200.0; });
	const double SavedZ = Scope.CabZ();
	Scope.Elevator->OnBeforeSave();
	if (!TestTrue(TEXT("Finishes the ride"), Scope.WaitForOpenAt(2))) return false;

	Scope.Elevator->OnAfterLoad();
	TestEqual(TEXT("Back where it was saved"), Scope.CabZ(), SavedZ, 0.01);
	TestTrue(TEXT("Moving again"), Scope.Elevator->GetElevatorState() == EElevatorState::Moving);
	TestEqual(TEXT("Cab doors closed"), Scope.Elevator->GetCabDoorOpenAlpha(), 0.f);
	TestTrue(TEXT("Continues to the call"), Scope.WaitForOpenAt(2));
	return true;
}

#endif
