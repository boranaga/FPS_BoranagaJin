// FPS.EnemyAI.Door.*: opening a door that is in the way with its control panel (EnemyAI_Design.md 12.14).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DoorControlPanel.h"
#include "Objects/DoorNavLinkComponent.h"

namespace EnemyDoorTests
{
	class FDoorTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** An Enemy in front (+X) of a door at the origin. There is no NavMesh, so only the rules are tested here. */
	struct FDoorScope
	{
		UWorld* World = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;

		FDoorScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Enemy = World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FVector(200.f, 0.f, 100.f)), Params);
			StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
			if (StateMachine) { Request(EEnemyStateType::Patrol); }
		}

		~FDoorScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Request(EEnemyStateType State) const
		{
			StateMachine->RequestStateTransition(State, EEnemyTransitionReason::HearingClue, EEnemyTransitionPriority::Survival);
		}

		template <typename T>
		static void Set(UObject* Object, const TCHAR* Name, T NewValue)
		{
			*Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object) = NewValue;
		}

		ADestructibleDoor* SpawnDoor(EDoorInteractionType Type, bool bBackPanel = true) const
		{
			ADestructibleDoor* Door = World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform::Identity);
			Set(Door, TEXT("InteractionType"), Type);
			CastFieldChecked<FBoolProperty>(Door->GetClass()->FindPropertyByName(TEXT("bCreateBackPanel")))
				->SetPropertyValue_InContainer(Door, bBackPanel);
			UStaticMeshComponent* Mesh = Door->FindComponentByClass<UStaticMeshComponent>();
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetRelativeLocation(FVector(0, 0, 105));
			Mesh->SetRelativeScale3D(FVector(0.05, 1.0, 2.1));
			Door->FinishSpawning(FTransform::Identity);
			return Door;
		}
	};

	const FVector FrontSide(200.f, 0.f, 100.f);
	const FVector BackSide(-200.f, 0.f, 100.f);
}

using namespace EnemyDoorTests;
#define ENEMY_DOOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, EnemyDoorTests::FDoorTestBase, "FPS.EnemyAI.Door." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

ENEMY_DOOR_TEST(FEnemyDoorPanelTest, "PanelOpensDoor")
bool FEnemyDoorPanelTest::RunTest(const FString& Parameters)
{
	const FDoorScope Scope;
	if (!TestNotNull(TEXT("State machine"), Scope.StateMachine)) { return false; }
	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);
	UDoorNavLinkComponent* Link = Door->FindComponentByClass<UDoorNavLinkComponent>();
	if (!TestNotNull(TEXT("NavMesh link"), Link)) { return false; }

	TestTrue(TEXT("The link joins the two sides"), Link->GetStartPoint().X * Link->GetEndPoint().X < 0.0);
	TestTrue(TEXT("Patrol may plan through the closed door"), Link->IsLinkPathfindingAllowed(Scope.Enemy));
	TestFalse(TEXT("Nobody else may"), Link->IsLinkPathfindingAllowed(nullptr));

	ADoorControlPanel* Front = Door->FindOpenPanel(FrontSide, Scope.Enemy);
	TestTrue(TEXT("The panel of the own side"), Front && Front == Door->GetFrontControlPanel());
	TestTrue(TEXT("The panel of the other side"), Door->FindOpenPanel(BackSide, Scope.Enemy) == Door->GetBackControlPanel());
	if (!Front) { return false; }

	Front->GetOpenButton()->Press(Scope.Enemy);
	TestTrue(TEXT("The Enemy's press opens the door"), Door->IsDoorOpen());
	TestTrue(TEXT("The open door is free for everybody"), Link->IsLinkPathfindingAllowed(nullptr));
	TestNull(TEXT("Nothing to open any more"), Door->FindOpenPanel(FrontSide, Scope.Enemy));
	return true;
}

ENEMY_DOOR_TEST(FEnemyDoorOneSideTest, "PanelOnOneSide")
bool FEnemyDoorOneSideTest::RunTest(const FString& Parameters)
{
	const FDoorScope Scope;
	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::ControlPanel, false);
	UDoorNavLinkComponent* Link = Door->FindComponentByClass<UDoorNavLinkComponent>();
	if (!TestNotNull(TEXT("NavMesh link"), Link)) { return false; }
	TestNotNull(TEXT("The front can be opened"), Door->FindOpenPanel(FrontSide, Scope.Enemy));
	TestNull(TEXT("The back cannot"), Door->FindOpenPanel(BackSide, Scope.Enemy));

	FVector Start, End;
	ENavLinkDirection::Type Direction;
	Link->GetLinkData(Start, End, Direction);
	TestTrue(TEXT("Only from the front to the back"),
		Direction == (Start.X > End.X ? ENavLinkDirection::LeftToRight : ENavLinkDirection::RightToLeft));
	return true;
}

ENEMY_DOOR_TEST(FEnemyDoorUnusableTest, "UnusablePanel")
bool FEnemyDoorUnusableTest::RunTest(const FString& Parameters)
{
	const FDoorScope Scope;
	if (!TestNotNull(TEXT("State machine"), Scope.StateMachine)) { return false; }

	ADestructibleDoor* Prompt = Scope.SpawnDoor(EDoorInteractionType::Prompt);
	TestNull(TEXT("A Prompt door has no link"), Prompt->FindComponentByClass<UDoorNavLinkComponent>());
	TestNull(TEXT("A Prompt door has no panel"), Prompt->FindOpenPanel(FrontSide, Scope.Enemy));

	ADestructibleDoor* Tagged = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);
	Tagged->Tags.Add(EnemyEnvironment::BlockedTag);
	TestFalse(TEXT("A tagged door is left alone"), Scope.StateMachine->CanPlanPathThroughDoor(Tagged));

	ADestructibleDoor* Locked = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);
	TestTrue(TEXT("Usable before the lock"), Scope.StateMachine->CanPlanPathThroughDoor(Locked));
	Locked->RequestEmergencyClosure(true);
	TestFalse(TEXT("A locked door is not"), Scope.StateMachine->CanPlanPathThroughDoor(Locked));
	TestNull(TEXT("Its panel cannot be used"), Locked->FindOpenPanel(FrontSide, Scope.Enemy));
	return true;
}

ENEMY_DOOR_TEST(FEnemyDoorStatesTest, "States")
bool FEnemyDoorStatesTest::RunTest(const FString& Parameters)
{
	const FDoorScope Scope;
	if (!TestNotNull(TEXT("State machine"), Scope.StateMachine)) { return false; }
	const ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);

	TestTrue(TEXT("Patrol"), Scope.StateMachine->CanPlanPathThroughDoor(Door));
	FDoorScope::Set(Scope.StateMachine, TEXT("bEnableDoorOpen"), false);
	TestFalse(TEXT("Switched off in the settings"), Scope.StateMachine->CanPlanPathThroughDoor(Door));
	FDoorScope::Set(Scope.StateMachine, TEXT("bEnableDoorOpen"), true);

	Scope.Request(EEnemyStateType::Flee);
	if (TestTrue(TEXT("In Flee"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Flee))
	{
		TestTrue(TEXT("Flee may open a door"), Scope.StateMachine->CanPlanPathThroughDoor(Door));
	}
	Scope.Request(EEnemyStateType::Hide);
	if (TestTrue(TEXT("In Hide"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Hide))
	{
		TestFalse(TEXT("Hide stays where it is"), Scope.StateMachine->CanPlanPathThroughDoor(Door));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
