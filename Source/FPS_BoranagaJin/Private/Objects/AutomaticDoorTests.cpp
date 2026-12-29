// FPS.Door.Automatic.*: a door that opens for whoever comes near (Docs/AutomaticDoor.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Objects/AutomaticDoor.h"
#include "Objects/DoorNavLinkComponent.h"
#include "Objects/Fire/BlastLibrary.h"

namespace AutomaticDoorTests
{
	class FAutoDoorTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	const FVector AwayFromDoor(2000.f, 0.f, 100.f);
	const FVector NearDoor(200.f, 0.f, 100.f);

	/** A closed automatic door at the origin, 5 cm thick along X, 100 cm wide. It closes 1 s after the last one has left. */
	struct FAutoDoorScope
	{
		UWorld* World = nullptr;
		AAutomaticDoor* Door = nullptr;
		TArray<EDoorSoundEvent> Events;

		explicit FAutoDoorScope(bool bStartsOpen = false, const FVector& Scale = FVector::OneVector)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->CreateAISystem();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			const FTransform Transform(FRotator::ZeroRotator, FVector::ZeroVector, Scale);
			Door = World->SpawnActorDeferred<AAutomaticDoor>(AAutomaticDoor::StaticClass(), Transform);
			Door->OnDoorSoundEvent.AddLambda([this](EDoorSoundEvent Event) { Events.Add(Event); });
			CastFieldChecked<FBoolProperty>(Door->GetClass()->FindPropertyByName(TEXT("bStartsOpen")))->SetPropertyValue_InContainer(Door, bStartsOpen);
			SetFloat(TEXT("AutoCloseDelay"), 1.f);
			UStaticMeshComponent* Mesh = Door->FindComponentByClass<UStaticMeshComponent>();
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetRelativeLocation(FVector(0, 0, 105));
			Mesh->SetRelativeScale3D(FVector(0.05, 1.0, 2.1));
			Door->FinishSpawning(Transform);

			// For the player, who falls without one.
			AStaticMeshActor* Floor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity);
			Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector(0, 0, -50), FVector(100, 100, 1)));
		}

		~FAutoDoorScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void SetFloat(const TCHAR* Name, float Value) const
		{
			*Door->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<float>(Door) = Value;
		}

		/** The native class cannot play without the assets of the Blueprint. */
		ACharacterPlayer* SpawnPlayer(const FVector& Location) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform(Location), Params);
		}

		template <typename T>
		T* Spawn(const FVector& Location) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			T* Actor = World->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
			if (ACharacter* Character = Cast<ACharacter>(Actor)) { Character->GetCharacterMovement()->GravityScale = 0.f; } // There is no floor.
			return Actor;
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		bool IsClosed() const { return !Door->IsDoorOpen() && !Door->IsDoorMoving(); }
	};
}

using namespace AutomaticDoorTests;
#define AUTO_DOOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, AutomaticDoorTests::FAutoDoorTestBase, "FPS.Door.Automatic." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

AUTO_DOOR_TEST(FAutoDoorOpensTest, "OpensAndCloses")
bool FAutoDoorOpensTest::RunTest(const FString& Parameters)
{
	for (const bool bPlayer : { true, false })
	{
		const FString Who = bPlayer ? TEXT("Player: ") : TEXT("Enemy: ");
		const FAutoDoorScope Scope;
		APawn* Pawn = bPlayer ? static_cast<APawn*>(Scope.SpawnPlayer(AwayFromDoor)) : Scope.Spawn<AEnemyBase>(AwayFromDoor);
		Scope.Tick(0.5f);
		TestTrue(Who + TEXT("closed while nobody is near"), Scope.IsClosed());

		// From both sides.
		for (const double Side : { 1.0, -1.0 })
		{
			Pawn->SetActorLocation(FVector(NearDoor.X * Side, 0, NearDoor.Z));
			TestTrue(Who + TEXT("opens at once"), Scope.Door->IsDoorOpen());
			Scope.Tick(4.f);
			TestTrue(Who + TEXT("stays open while someone is there"), Scope.Door->IsDoorOpen() && !Scope.Door->IsDoorMoving());
			Pawn->SetActorLocation(AwayFromDoor);
			Scope.Tick(0.7f);
			TestTrue(Who + TEXT("waits before it closes"), Scope.Door->IsDoorOpen());
			Scope.Tick(4.f);
			TestTrue(Who + TEXT("closes by itself"), Scope.IsClosed());
		}
		using E = EDoorSoundEvent;
		TestTrue(Who + TEXT("one sound for each movement"), Scope.Events == TArray<E>{ E::OpenStart, E::OpenStop, E::CloseStart, E::CloseStop,
			E::OpenStart, E::OpenStop, E::CloseStart, E::CloseStop });
	}
	return true;
}

AUTO_DOOR_TEST(FAutoDoorReopensTest, "Reopens")
bool FAutoDoorReopensTest::RunTest(const FString& Parameters)
{
	const FAutoDoorScope Scope;
	AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(NearDoor);
	Scope.Tick(3.f);
	Enemy->SetActorLocation(AwayFromDoor);
	for (int32 Step = 0; Step < 200 && Scope.Door->IsDoorOpen(); ++Step) { Scope.Tick(0.02f); }
	TestTrue(TEXT("Closing"), !Scope.Door->IsDoorOpen() && Scope.Door->IsDoorMoving());
	Enemy->SetActorLocation(NearDoor);
	TestTrue(TEXT("Turns around for someone who comes back"), Scope.Door->IsDoorOpen() && Scope.Door->IsDoorMoving());
	Scope.Tick(3.f);
	TestTrue(TEXT("Open again"), Scope.Door->IsDoorOpen() && !Scope.Door->IsDoorMoving());

	// Two of them: only the last one counts. A dead one does not.
	AEnemyBase* Other = Scope.Spawn<AEnemyBase>(-NearDoor + FVector(0, 0, 200));
	Enemy->SetActorLocation(AwayFromDoor);
	Scope.Tick(3.f);
	TestTrue(TEXT("Open for the second one"), Scope.Door->IsDoorOpen());
	Other->SetActorLocation(AwayFromDoor);
	Scope.Tick(4.f);
	TestTrue(TEXT("Closed after both"), Scope.IsClosed());
	FDamageParams Damage;
	Damage.DamageAmount = 100000.f;
	Enemy->ReceiveDamage(Damage);
	TestTrue(TEXT("Dead"), Enemy->IsDead());
	TestFalse(TEXT("Not for the dead"), Scope.Door->OpensByItselfFor(Enemy));
	return true;
}

AUTO_DOOR_TEST(FAutoDoorStartTest, "StartAndLoad")
bool FAutoDoorStartTest::RunTest(const FString& Parameters)
{
	{
		const FAutoDoorScope Scope(true);
		TestTrue(TEXT("Starts open"), Scope.Door->IsDoorOpen());
		Scope.Tick(4.f);
		TestTrue(TEXT("and closes"), Scope.IsClosed());
		Scope.Door->OpenDoor();
		Scope.Tick(0.7f);
		TestTrue(TEXT("Opened by something else"), Scope.Door->IsDoorOpen());
		Scope.Door->OnBeforeSave();
		Scope.Tick(4.f);
		TestTrue(TEXT("closes too"), Scope.IsClosed());
		Scope.Door->OnAfterLoad();
		TestTrue(TEXT("Loaded open"), Scope.Door->IsDoorOpen());
		Scope.Tick(4.f);
		TestTrue(TEXT("closes after loading"), Scope.IsClosed());
	}
	{
		const FAutoDoorScope Scope;
		Scope.Spawn<AEnemyBase>(AwayFromDoor);
		Scope.Door->SetSensorEnabled(false);
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(NearDoor);
		Scope.Tick(1.f);
		TestTrue(TEXT("Sensor off"), Scope.IsClosed());
		Scope.Door->SetSensorEnabled(true);
		Scope.Tick(1.f);
		TestTrue(TEXT("Switched on with someone there"), Scope.Door->IsDoorOpen());
		Scope.Door->SetSensorEnabled(false);
		Enemy->SetActorLocation(AwayFromDoor);
		Scope.Tick(4.f);
		TestTrue(TEXT("Switched off, it stays open"), Scope.Door->IsDoorOpen());
	}
	return true;
}

AUTO_DOOR_TEST(FAutoDoorEmergencyTest, "Emergency")
bool FAutoDoorEmergencyTest::RunTest(const FString& Parameters)
{
	{
		FAutoDoorScope Scope;
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(NearDoor);
		Scope.Tick(3.f);
		Scope.Events.Reset();
		// What ARoom does in every update until its doors are closed.
		for (int32 Step = 0; Step < 50; ++Step) { Scope.Door->RequestEmergencyClosure(false); Scope.Tick(0.05f); }
		TestTrue(TEXT("Does not close on someone"), Scope.Door->IsDoorOpen());
		TestEqual(TEXT("and does not flap"), Scope.Events.Num(), 0);
		Enemy->SetActorLocation(AwayFromDoor);
		Scope.Door->RequestEmergencyClosure(false);
		TestFalse(TEXT("Closes at once when they are gone"), Scope.Door->IsDoorOpen());
	}
	{
		const FAutoDoorScope Scope;
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(NearDoor);
		Scope.Tick(3.f);
		TestTrue(TEXT("The Enemy may walk through"), Scope.Door->OpensByItselfFor(Enemy));
		Scope.Door->RequestEmergencyClosure(true);
		Scope.Tick(4.f);
		TestTrue(TEXT("The lock closes the door and keeps it closed"), Scope.IsClosed());
		TestFalse(TEXT("No way for the Enemy now"), Scope.Door->OpensByItselfFor(Enemy));
	}
	return true;
}

AUTO_DOOR_TEST(FAutoDoorEnemyTest, "EnemyPath")
bool FAutoDoorEnemyTest::RunTest(const FString& Parameters)
{
	const FAutoDoorScope Scope;
	AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(AwayFromDoor);
	const UDoorNavLinkComponent* Link = Scope.Door->FindComponentByClass<UDoorNavLinkComponent>();
	if (!TestNotNull(TEXT("NavMesh link"), Link)) { return false; }
	FVector Start, End;
	ENavLinkDirection::Type Direction;
	Link->GetLinkData(Start, End, Direction);
	TestTrue(TEXT("Both ways"), Direction == ENavLinkDirection::BothWays && Start.X * End.X < 0.0);
	TestTrue(TEXT("Closed"), Scope.IsClosed());
	TestTrue(TEXT("Paths lead through the closed door"), Link->IsLinkPathfindingAllowed(Enemy));
	Scope.Door->SetSensorEnabled(false);
	TestFalse(TEXT("but not with the sensor off"), Link->IsLinkPathfindingAllowed(Enemy));
	Scope.Door->SetSensorEnabled(true);
	TestTrue(TEXT("Not a tool of the Enemy"), EnemyEnvironment::IsBlocked(Scope.Door));
	TestFalse(TEXT("No prompt"), Scope.Door->CanInteract_Implementation(Enemy));
	TestTrue(TEXT("The interaction box does not cover the doorway"), Scope.Door->GetInteractionVolume()->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	return true;
}

AUTO_DOOR_TEST(FAutoDoorSensorTest, "Sensor")
bool FAutoDoorSensorTest::RunTest(const FString& Parameters)
{
	{
		// A scaled door keeps the reach of its sensor in centimetres.
		const FAutoDoorScope Scope(true, FVector(2.0, 1.5, 1.2));
		const FVector Extent = Scope.Door->GetSensor()->GetScaledBoxExtent();
		TestTrue(FString::Printf(TEXT("Fitted to the closed door: %s"), *Extent.ToString()), Extent.Equals(FVector(255.0, 105.0, 126.0), 1.0));
	}

	const FAutoDoorScope Scope;
	TestTrue(TEXT("The sensor is not a part of the door's size"), Scope.Door->GetComponentsBoundingBox(false).GetSize().X < 20.0);
	TArray<AActor*> Found;
	Blast::FindActors(Scope.World, FVector(150, 0, 100), 60.f, {}, Found);
	TestFalse(TEXT("A blast in the sensor area does not hit the door"), Found.Contains(Scope.Door));
	FHitResult Hit;
	TestFalse(TEXT("Nothing stops at the sensor"), Scope.World->LineTraceSingleByChannel(Hit, FVector(500, 0, 100), FVector(100, 0, 100), ECC_Visibility));

	FDamageParams Damage;
	Damage.DamageAmount = 100000.f;
	Scope.Door->ReceiveDamage(Damage);
	TestTrue(TEXT("Broken"), Scope.Door->IsDead());
	Scope.Spawn<AEnemyBase>(NearDoor);
	Scope.Tick(1.f);
	TestFalse(TEXT("A broken door does not move"), Scope.Door->IsDoorMoving());
	return true;
}

AUTO_DOOR_TEST(FAutoDoorAssetsTest, "Assets")
bool FAutoDoorAssetsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Name : { TEXT("BP_AutomaticDoor_Slide"), TEXT("BP_AutomaticDoor_Upside") })
	{
		UClass* Class = LoadClass<AAutomaticDoor>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Objects/Door/%s.%s_C"), Name, Name));
		if (!TestNotNull(Name, Class)) { continue; }
		const FAutoDoorScope Scope;
		Scope.Door->Destroy();
		const AAutomaticDoor* Door = Scope.World->SpawnActor<AAutomaticDoor>(Class, FTransform(FVector(0, 0, 150)));
		const FVector Extent = Door->GetSensor()->GetScaledBoxExtent();
		AddInfo(FString::Printf(TEXT("%s: sensor %s"), Name, *Extent.ToString()));
		TestTrue(FString(Name) + TEXT(": the sensor reaches 2.5 m"), FMath::Min(Extent.X, Extent.Y) > 50.0 && FMath::Max(Extent.X, Extent.Y) > 250.0);
		APawn* Player = Scope.SpawnPlayer(Door->GetSensor()->GetComponentLocation());
		Scope.Tick(3.f);
		TestTrue(FString(Name) + TEXT(": opens"), Door->IsDoorOpen() && !Door->IsDoorMoving());
		Player->SetActorLocation(FVector(3000, 3000, 100));
		Scope.Tick(6.f);
		TestTrue(FString(Name) + TEXT(": closes"), !Door->IsDoorOpen() && !Door->IsDoorMoving());
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
