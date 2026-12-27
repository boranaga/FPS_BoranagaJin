// FPS.Door.Sound.* and FPS.EnemyAI.Hearing.Door*: when a door can be heard, and by whom (Docs/DestructibleDoor_Sound_Design.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DoorControlPanel.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

namespace DoorSoundTests
{
	class FSoundTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** A door at the origin that writes down what can be heard. */
	struct FSoundScope
	{
		UWorld* World = nullptr;
		ADestructibleDoor* Door = nullptr;
		TArray<EDoorSoundEvent> Events;
		TArray<bool> MovingAtEvent;

		explicit FSoundScope(EDoorOpenType Type = EDoorOpenType::Slide, bool bStartsOpen = false)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->CreateAISystem(); // Hearing. A test world has none by default.
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			Door = World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform::Identity);
			Door->OnDoorSoundEvent.AddLambda([this](EDoorSoundEvent Event)
			{
				Events.Add(Event);
				MovingAtEvent.Add(Door->IsDoorMoving());
			});
			Set(Door, TEXT("DoorOpenType"), Type);
			Set(Door, TEXT("InteractionType"), EDoorInteractionType::ControlPanel);
			SetBool(TEXT("bStartsOpen"), bStartsOpen);
			UStaticMeshComponent* Mesh = Door->FindComponentByClass<UStaticMeshComponent>();
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetRelativeLocation(FVector(0, 0, 105));
			Mesh->SetRelativeScale3D(FVector(0.05, 1.0, 2.1));
			Door->FinishSpawning(FTransform::Identity);
		}

		~FSoundScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		static void Set(UObject* Object, const TCHAR* Name, T NewValue)
		{
			*Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object) = NewValue;
		}
		void SetBool(const TCHAR* Name, bool bValue) const
		{
			CastFieldChecked<FBoolProperty>(Door->GetClass()->FindPropertyByName(Name))->SetPropertyValue_InContainer(Door, bValue);
		}

		void Tick(float Seconds, float Step = 0.02f) const
		{
			for (float Time = 0.f; Time < Seconds; Time += Step)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, Step);
			}
		}
	};

	/** An Enemy 5 m in front of the door. There is no NavMesh, so it decides but does not walk. */
	struct FHearingScope : FSoundScope
	{
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;
		/** Far away, so only the noise can give it away. */
		ACharacter* Opener = nullptr;

		explicit FHearingScope(double Distance = 500.0)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Enemy = World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FVector(Distance, 0, 100)), Params);
			Enemy->GetCharacterMovement()->GravityScale = 0.f; // There is no floor.
			Opener = World->SpawnActor<ACharacter>(ACharacter::StaticClass(), FTransform(FVector(0, 50000, 0)), Params);
			AEnemyBaseAIController* Controller = World->SpawnActor<AEnemyBaseAIController>();
			Controller->Possess(Enemy);
			StateMachine = Enemy->GetStateMachineComponent();
			Request(EEnemyStateType::Patrol);
			Tick(0.3f);
		}

		void Request(EEnemyStateType State) const
		{
			StateMachine->RequestStateTransition(State, EEnemyTransitionReason::HearingClue, EEnemyTransitionPriority::Survival);
		}
		bool Investigates() const { return StateMachine->GetCurrentState() == EEnemyStateType::Investigate; }
	};
}

using namespace DoorSoundTests;
#define DOOR_SOUND_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, DoorSoundTests::FSoundTestBase, Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

DOOR_SOUND_TEST(FDoorSoundEventsTest, "FPS.Door.Sound.Events")
bool FDoorSoundEventsTest::RunTest(const FString& Parameters)
{
	using E = EDoorSoundEvent;
	for (const EDoorOpenType Type : { EDoorOpenType::Slide, EDoorOpenType::Rotate })
	{
		// The second step is so long that the door arrives in one frame.
		for (const float Step : { 0.02f, 1.f })
		{
			FSoundScope Scope(Type);
			const FString Case = FString::Printf(TEXT("%s, step %.2f"), Type == EDoorOpenType::Slide ? TEXT("Slide") : TEXT("Rotate"), Step);
			Scope.Door->SetDoorOpen(true);
			TestTrue(Case + TEXT(": starts at once"), Scope.Events == TArray<E>{ E::OpenStart });
			Scope.Door->SetDoorOpen(true);
			Scope.Door->SetDoorOpen(false); // Ignored while moving.
			Scope.Tick(3.f, Step);
			TestTrue(Case + TEXT(": one start and one stop"), Scope.Events == TArray<E>{ E::OpenStart, E::OpenStop });
			if (Step < 0.1f) { TestTrue(Case + TEXT(": the stop comes before the door has arrived"), Scope.MovingAtEvent.Last()); }
			Scope.Door->SetDoorOpen(true);
			TestEqual(Case + TEXT(": nothing when already open"), Scope.Events.Num(), 2);

			Scope.Door->SetDoorOpen(false);
			Scope.Tick(3.f, Step);
			TestTrue(Case + TEXT(": the same for closing"), Scope.Events == TArray<E>{ E::OpenStart, E::OpenStop, E::CloseStart, E::CloseStop });
			TestFalse(Case + TEXT(": closed"), Scope.Door->IsDoorOpen() || Scope.Door->IsDoorMoving());
		}
	}
	return true;
}

DOOR_SOUND_TEST(FDoorSoundSilentTest, "FPS.Door.Sound.Silent")
bool FDoorSoundSilentTest::RunTest(const FString& Parameters)
{
	{
		const FSoundScope Scope(EDoorOpenType::Slide, true);
		Scope.Tick(1.f);
		Scope.Door->OnBeforeSave();
		Scope.Door->OnAfterLoad();
		Scope.Tick(1.f);
		TestTrue(TEXT("Starts open"), Scope.Door->IsDoorOpen());
		TestEqual(TEXT("Start pose and load are silent"), Scope.Events.Num(), 0);
	}
	{
		const FSoundScope Scope;
		Scope.Door->RequestEmergencyClosure(true);
		Scope.Tick(1.f);
		TestEqual(TEXT("Locking a closed door is silent"), Scope.Events.Num(), 0);
	}
	{
		const FSoundScope Scope;
		Scope.Door->SetDoorOpen(true);
		Scope.Tick(0.2f);
		Scope.Door->OnBeforeSave();
		Scope.Door->OnAfterLoad();
		TestTrue(TEXT("The loaded door keeps moving"), Scope.Door->IsDoorMoving());
		Scope.Tick(3.f);
		TestFalse(TEXT("and arrives"), Scope.Door->IsDoorMoving());
		TestEqual(TEXT("without a stop sound"), Scope.Events.Num(), 1);
	}
	{
		const FSoundScope Scope;
		Scope.Door->SetDoorOpen(true);
		Scope.Tick(0.2f);
		FDamageParams Damage;
		Damage.DamageAmount = 100000.f;
		Scope.Door->ReceiveDamage(Damage);
		TestTrue(TEXT("Broken"), Scope.Door->IsDead());
		Scope.Tick(3.f);
		TestEqual(TEXT("A door that breaks on its way has no stop sound"), Scope.Events.Num(), 1);
	}
	return true;
}

DOOR_SOUND_TEST(FDoorSoundAssetsTest, "FPS.Door.Sound.Assets")
bool FDoorSoundAssetsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Path : { TEXT("Door/BP_DestructibleDoor_Slide"), TEXT("Door/BP_DestructibleDoor_Upside"), TEXT("Door/BP_DestructibleDoor_Rotate"),
		TEXT("Door/BP_DestructibleDoor_Rotate_Exit"), TEXT("ExitDoor/BP_ExitDoor_1"), TEXT("ExitDoor/BP_ExitDoor_2"),
		TEXT("ExitDoor/BP_ExitDoor_3"), TEXT("ExitDoor/BP_ExitDoor_4") })
	{
		const UClass* Class = LoadClass<ADestructibleDoor>(nullptr,
			*FString::Printf(TEXT("/Game/BORANAGA/Objects/%s.%s_C"), Path, *FPaths::GetBaseFilename(Path)));
		if (!TestNotNull(Path, Class)) { continue; }
		for (const TCHAR* Name : { TEXT("OpenSound"), TEXT("CloseSound"), TEXT("OpenStopSound"), TEXT("CloseStopSound"), TEXT("BreakSound") })
		{
			const FObjectProperty* Property = CastFieldChecked<FObjectProperty>(Class->FindPropertyByName(Name));
			const USoundBase* Sound = Cast<USoundBase>(Property->GetObjectPropertyValue_InContainer(Class->GetDefaultObject()));
			const FString What = FString::Printf(TEXT("%s of %s"), Name, Path);
			if (TestNotNull(What, Sound)) { TestNotNull(What + TEXT(" has a distance falloff"), Sound->AttenuationSettings.Get()); }
		}
	}
	return true;
}

DOOR_SOUND_TEST(FDoorHearingTest, "FPS.EnemyAI.Hearing.DoorNoise")
bool FDoorHearingTest::RunTest(const FString& Parameters)
{
	{
		const FHearingScope Scope;
		TestFalse(TEXT("Patrols first"), Scope.Investigates());
		Scope.Door->GetFrontControlPanel()->GetOpenButton()->Press(Scope.Opener);
		TestTrue(TEXT("The button opens the door"), Scope.Door->IsDoorOpen());
		Scope.Tick(0.3f);
		TestTrue(TEXT("The Enemy investigates a door opened by someone, even without sound assets"), Scope.Investigates());
	}
	{
		const FHearingScope Scope;
		Scope.Door->SetDoorOpen(true);
		Scope.Tick(0.3f);
		TestFalse(TEXT("A door that opened by itself is no clue"), Scope.Investigates());
	}
	{
		const FHearingScope Scope;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AEnemyBase* Other = Scope.World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FVector(0, 50000, 0)), Params);
		Scope.Door->SetDoorOpenBy(true, Other);
		Scope.Tick(0.3f);
		TestFalse(TEXT("Nor is a door opened by another Enemy"), Scope.Investigates());
	}
	{
		const FHearingScope Scope;
		Scope.SetBool(TEXT("bReportDoorNoise"), false);
		Scope.Door->SetDoorOpenBy(true, Scope.Opener);
		Scope.Tick(0.3f);
		TestFalse(TEXT("Switched off"), Scope.Investigates());
	}
	{
		// Closing carries farther (14.4 m) than opening (12 m).
		const FHearingScope Scope(1300.0);
		Scope.Door->SetDoorOpenBy(true, Scope.Opener);
		Scope.Tick(3.f);
		TestFalse(TEXT("Opening is not heard at 13 m"), Scope.Investigates());
		Scope.Door->SetDoorOpenBy(false, Scope.Opener);
		Scope.Tick(0.3f);
		TestTrue(TEXT("Closing is"), Scope.Investigates());
	}
	{
		const FHearingScope Scope;
		Scope.Request(EEnemyStateType::Hide);
		Scope.Door->SetDoorOpenBy(true, Scope.Opener);
		Scope.Tick(0.1f);
		TestTrue(TEXT("Not while hiding"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Hide);
	}
	return true;
}

DOOR_SOUND_TEST(FDoorHearingWaitTest, "FPS.EnemyAI.Hearing.DoorDuringWait")
bool FDoorHearingWaitTest::RunTest(const FString& Parameters)
{
	// Something was heard right here, so the Enemy stands and waits. Then the door opens.
	for (const bool bDoor : { false, true })
	{
		const FHearingScope Scope;
		Scope.StateMachine->SetLastHeardLocation(Scope.Enemy->GetNavAgentLocation());
		Scope.Request(EEnemyStateType::Investigate);
		Scope.Tick(0.5f);
		if (!TestTrue(TEXT("Waits"), Scope.Investigates())) { return false; }
		if (bDoor) { Scope.Door->SetDoorOpenBy(true, Scope.Opener); }
		Scope.Tick(2.f);
		TestEqual(bDoor ? TEXT("Goes on to the door") : TEXT("Gives up after the wait"), Scope.Investigates(), bDoor);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
