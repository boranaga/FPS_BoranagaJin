// FPS.RepairRuntime.*: needs a real viewport and a map with a player and doors. Run like FPS.MonitorRuntime, with [-RepairShots=<folder>].
// FPS.Repair.*: repairing destructible objects with repair kits (Docs/DestructibleRepair_Design.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/DamageParams.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerRepairComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "GeometryCollection/GeometryCollectionObject.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Misc/CommandLine.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Spawn/ItemSpawnConfig.h"
#include "ObjectPoolSubsystem.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Hearing.h"
#include "Objects/CCTVCamera.h"
#include "Objects/DestructibleCabinet.h"
#include "Objects/DestructibleContainer.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleElevator.h"
#include "Objects/DestructibleLadder.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/EmergencyLight.h"
#include "Objects/ExitDoor.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Monitor.h"
#include "Objects/PowerGenerator.h"
#include "Objects/Siren.h"
#include "Objects/TemperatureRegulator.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace RepairTests
{
	class FRepairTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	UStaticMeshComponent* Body(const ADestructibleObject* Object)
	{
		return Cast<UStaticMeshComponent>(CastFieldChecked<FObjectPropertyBase>(Object->GetClass()->FindPropertyByName(TEXT("IntactMesh")))->GetObjectPropertyValue_InContainer(Object));
	}

	/** A player at the origin who looks at +X, with no kits. */
	struct FRepairScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		UPlayerRepairComponent* Repair = nullptr;

		FRepairScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->CreateAISystem();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			SpawnCube(FVector(0, 0, -50), FVector(40, 40, 1));
			Player = Spawn<ACharacterPlayer>(TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C"), FTransform(FVector(0, 0, 95)));
			Controller = World->SpawnActor<APlayerController>();
			Controller->Possess(Player);
			Repair = Player->GetRepairComponent();
			Tick(0.6f);
		}

		~FRepairScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AStaticMeshActor* SpawnCube(const FVector& Location, const FVector& Scale) const
		{
			AStaticMeshActor* Cube = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity);
			Cube->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Cube->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Cube->FinishSpawning(FTransform(FRotator::ZeroRotator, Location, Scale));
			return Cube;
		}

		template <typename T>
		T* Spawn(const TCHAR* Class, const FTransform& Transform) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(Class ? LoadClass<T>(nullptr, Class) : T::StaticClass(), Transform, Params);
		}

		/** A closed sliding door across the view, 170 cm away. */
		ADestructibleDoor* SpawnDoor() const
		{
			ADestructibleDoor* Door = World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform::Identity);
			UStaticMeshComponent* Leaf = Body(Door);
			Leaf->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Leaf->SetRelativeLocation(FVector(0, 0, 110));
			Leaf->SetRelativeScale3D(FVector(0.1, 1.2, 2.2));
			Door->FinishSpawning(FTransform(FVector(170, 0, 0)));
			return Door;
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		/** The camera only follows a local player, so it is put in place here. */
		FMinimalViewInfo LookAt(const FVector& Target) const
		{
			FMinimalViewInfo View;
			View.Location = Player->GetActorLocation() + FVector(0, 0, 65);
			View.Rotation = (Target - View.Location).Rotation();
			FCameraCacheEntry* Cache = FindFProperty<FStructProperty>(APlayerCameraManager::StaticClass(), TEXT("CameraCachePrivate"))
				->ContainerPtrToValuePtr<FCameraCacheEntry>(Controller->PlayerCameraManager);
			Cache->POV = View;
			Cache->TimeStamp = 1.f; // 0 counts as never updated.
			return View;
		}

		void GiveKits(int32 Count) const
		{
			for (int32 Kit = 0; Kit < Count; ++Kit)
			{
				AItemPickUp* PickUp = World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(LoadClass<AItemPickUp>(nullptr,
					TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_RepairKit.BP_PickUp_RepairKit_C")), FVector(-300, 0, 20), FRotator::ZeroRotator, true);
				if (Player->GetInventorySystemComponent()->TryStorePickup(PickUp, 0.f) == EPickupResult::Stored) { PickUp->DeactivateItemPickUp(); }
			}
		}

		int32 Kits() const { return Player->GetInventorySystemComponent()->GetItemNumByID(TEXT("RepairKit")); }

		static void Hurt(ADestructibleObject* Object, float Amount)
		{
			FDamageParams Damage;
			Damage.DamageAmount = Amount;
			Damage.HitDirection = FVector(1, 0, 0);
			Damage.ImpactPoint = Body(Object)->Bounds.Origin;
			Object->ReceiveDamage(Damage);
		}
	};

	template <typename T>
	const T& Value(const UObject* Object, const TCHAR* Name) { return *Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object); }
	template <typename T>
	void SetValue(UObject* Object, const TCHAR* Name, const T& New) { *Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object) = New; }
}

#define REPAIR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, RepairTests::FRepairTestBase, "FPS.Repair." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

REPAIR_TEST(FRepairDefaultsTest, "Defaults")
bool FRepairDefaultsTest::RunTest(const FString& Parameters)
{
	const auto Check = [&](const UClass* Class, bool bRepairable)
	{
		TestEqual(Class->GetName(), GetDefault<ADestructibleObject>(const_cast<UClass*>(Class))->IsRepairable(), bRepairable);
		const FProperty* Option = Class->FindPropertyByName(TEXT("bRepairable"));
		TestTrue(Class->GetName() + TEXT(" has the option in its details"), Option && Option->HasAnyPropertyFlags(CPF_Edit) && !Option->HasAnyPropertyFlags(CPF_DisableEditOnTemplate | CPF_DisableEditOnInstance));
	};
	for (const UClass* Class : { ADestructibleDoor::StaticClass(), ADestructibleLight::StaticClass(), AEmergencyLight::StaticClass(), APowerGenerator::StaticClass(),
		AGasPipe::StaticClass(), ADestructibleWindow::StaticClass(), ADestructibleElevator::StaticClass(), ATemperatureRegulator::StaticClass(),
		ACCTVCamera::StaticClass(), AMonitor::StaticClass(), ASiren::StaticClass(), ADestructibleLadder::StaticClass() }) { Check(Class, true); }
	for (const UClass* Class : { ADestructibleObject::StaticClass(), ADestructibleCabinet::StaticClass(), ADestructibleContainer::StaticClass(), AItemPickUp::StaticClass(), AExitDoor::StaticClass() }) { Check(Class, false); }
	// Blueprints saved before the option existed have to follow their class.
	for (const TCHAR* Path : { TEXT("/Game/BORANAGA/Objects/Door/BP_DestructibleDoor_Slide.BP_DestructibleDoor_Slide_C"), TEXT("/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_1.BP_ExitDoor_1_C") })
	{
		const UClass* Class = LoadClass<ADestructibleObject>(nullptr, Path);
		if (TestNotNull(Path, Class)) { TestEqual(Path, GetDefault<ADestructibleObject>(const_cast<UClass*>(Class))->IsRepairable(), !Class->IsChildOf(AExitDoor::StaticClass())); }
	}
	return true;
}

REPAIR_TEST(FRepairItemTest, "Item")
bool FRepairItemTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	Scope.GiveKits(3);
	TestEqual(TEXT("Three kits in the inventory"), Scope.Kits(), 3);
	const UItemSpawnConfig* Config = LoadObject<UItemSpawnConfig>(nullptr, TEXT("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default.DA_ItemSpawnConfig_Default"));
	TestTrue(TEXT("Random item spawns know it"), Config && Config->ItemPool.ContainsByPredicate([](const auto& Entry) { return Entry.ItemClass.ToString().Contains(TEXT("BP_RepairKitItem")); }));
	return true;
}

REPAIR_TEST(FRepairDamagedDoorTest, "DamagedDoor")
bool FRepairDamagedDoorTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	ADestructibleDoor* Door = Scope.SpawnDoor();
	UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
	const FMinimalViewInfo Eye = Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.GiveKits(1);
	Scope.Tick(0.2f);
	TestNull(TEXT("Nothing to repair on a new door"), Scope.Repair->GetRepairTarget());
	Scope.Hurt(Door, Door->GetMaximumDurability() * 0.5f);
	Scope.Tick(0.2f);
	if (!TestTrue(TEXT("The damaged door is found"), Scope.Repair->GetRepairTarget() == Door)) { return false; }
	TestTrue(TEXT("Prompt"), !Scope.Repair->GetPromptTitle().IsEmpty() && !Scope.Repair->GetPromptDetail().IsEmpty());

	// Tap: the normal interaction, on the release of the key.
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(0.1f);
	TestFalse(TEXT("Waits for what the press becomes"), Door->IsDoorMoving());
	Scope.Repair->HandleInteractReleased();
	TestTrue(TEXT("A tap opens the door"), Door->IsDoorMoving() || Door->IsDoorOpen());
	Scope.Tick(3.f);
	Door->CloseDoor();
	Scope.Tick(3.f);

	// Hold: focus and progress.
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(1.3f);
	TestTrue(TEXT("Holding repairs"), Scope.Repair->IsRepairing() && !Door->IsDoorMoving() && !Door->IsDoorOpen());
	TestTrue(TEXT("Stands still"), Movement->IsScriptedMovementDriver(Door) && Movement->IsGameplayActionBlocked());
	TestTrue(TEXT("Arms hidden"), Scope.Controller->HiddenActors.Contains(Scope.Player));
	FMinimalViewInfo View = Eye;
	Scope.Repair->ApplyFocusView(View);
	const FVector Point = Door->GetRepairPoint(Eye.Location);
	TestTrue(TEXT("The view goes to the door"), FVector::Dist(View.Location, Point) < FVector::Dist(Eye.Location, Point) - 20.0 && FMath::IsNearlyEqual(View.FOV, 60.f, 0.1f));
	TestTrue(TEXT("and looks at it"), FVector::DotProduct(View.Rotation.Vector(), (Point - View.Location).GetSafeNormal()) > 0.999);

	// Stop in the middle.
	Scope.Repair->HandleInteractReleased();
	const float Progress = Door->GetRepairProgress();
	TestTrue(FString::Printf(TEXT("Some progress (%.2f)"), Progress), Progress > 0.25f && Progress < 0.45f);
	TestFalse(TEXT("Free at once"), Movement->IsScriptedMovementActive());
	Scope.Tick(1.f);
	View = Eye;
	Scope.Repair->ApplyFocusView(View);
	TestTrue(TEXT("Own view again"), View.Location.Equals(Eye.Location) && !Scope.Controller->HiddenActors.Contains(Scope.Player));
	TestEqual(TEXT("The progress stays"), Door->GetRepairProgress(), Progress);
	TestEqual(TEXT("No kit used yet"), Scope.Kits(), 1);

	// A blow ends the work, cold does not.
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(0.4f);
	FDamageParams Damage;
	Damage.DamageAmount = 1.f;
	Damage.DamageType = EGameDamageType::Cold;
	Scope.Player->ReceiveDamage(Damage);
	TestTrue(TEXT("Cold does not stop it"), Scope.Repair->IsRepairing());
	// Who mends a leak stands in the gas.
	const FVector Place = Scope.Player->GetActorLocation();
	Damage.DamageType = EGameDamageType::Gas;
	Damage.ImpulseDirection = FVector::RightVector;
	Scope.Player->ReceiveDamage(Damage);
	Scope.Tick(0.1f);
	TestTrue(TEXT("A jet of gas neither stops nor pushes"), Scope.Repair->IsRepairing() && Scope.Player->GetActorLocation().Equals(Place, 0.1));
	Damage.ImpulseDirection = FVector::ZeroVector;
	Damage.DamageType = EGameDamageType::Melee;
	Scope.Player->ReceiveDamage(Damage);
	TestFalse(TEXT("A blow does"), Scope.Repair->IsRepairing());
	Scope.Repair->HandleInteractReleased();
	Scope.Tick(1.f);
	TestFalse(TEXT("That release is no tap"), Door->IsDoorMoving() || Door->IsDoorOpen());

	Scope.Repair->HandleInteractPressed();
	Scope.Tick(3.f);
	TestEqual(TEXT("Full health"), Door->GetRemainingDurability(), Door->GetMaximumDurability());
	TestEqual(TEXT("Kit used"), Scope.Kits(), 0);
	TestTrue(TEXT("Done"), !Scope.Repair->IsRepairing() && Door->GetRepairState() == EDestructibleRepairState::None && Door->GetRepairProgress() == 0.f);
	return true;
}

REPAIR_TEST(FRepairDestroyedDoorTest, "DestroyedDoor")
bool FRepairDestroyedDoorTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	ADestructibleDoor* Door = Scope.SpawnDoor();
	Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.Tick(0.2f);
	const FTransform Closed = RepairTests::Body(Door)->GetComponentTransform();
	Door->OpenDoor();
	Scope.Tick(0.1f);
	TestTrue(TEXT("Moving"), Door->IsDoorMoving());
	Door->SetRepairProgress(0.5f);
	Scope.Hurt(Door, 100000.f); // breaks on its way
	TestEqual(TEXT("Breaking resets the progress"), Door->GetRepairProgress(), 0.f);
	Scope.Tick(11.f);
	TestNotNull(TEXT("The mesh is gone"), Door->GetMissingRepairMesh());
	Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.GiveKits(1);
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(0.4f);
	TestFalse(TEXT("One kit is not enough"), Scope.Repair->IsRepairing());
	TestTrue(TEXT("Still offered"), Scope.Repair->GetRepairTarget() == Door);
	Scope.Repair->HandleInteractReleased();
	Scope.GiveKits(2);

	// Nobody may stand in the way.
	const FVector Home = Scope.Player->GetActorLocation();
	const FVector Way = Door->GetMissingRepairMesh()->Bounds.Origin;
	Scope.Player->SetActorLocation(FVector(Way.X, Way.Y, Home.Z));
	TestTrue(TEXT("The player is in the way"), Door->IsRepairSpaceOccupied());
	Scope.Player->SetActorLocation(Home);
	TestFalse(TEXT("and out of it"), Door->IsRepairSpaceOccupied());

	Scope.Tick(0.5f);
	Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(9.f);
	TestFalse(TEXT("Repaired"), Door->IsDead());
	TestEqual(TEXT("Full health"), Door->GetRemainingDurability(), Door->GetMaximumDurability());
	TestEqual(TEXT("Two kits used"), Scope.Kits(), 1);
	TestTrue(TEXT("Mesh and collision are back"), !Door->GetMissingRepairMesh() && RepairTests::Body(Door)->IsVisible() && RepairTests::Body(Door)->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);
	Door->CloseDoor();
	Scope.Tick(4.f);
	TestTrue(TEXT("The door works"), !Door->IsDoorOpen() && !Door->IsDoorMoving() && RepairTests::Body(Door)->GetComponentTransform().Equals(Closed, 0.5));

	// The pieces are whole again for the next time.
	const UGeometryCollectionComponent* Pieces = Door->FindComponentByClass<UGeometryCollectionComponent>();
	const bool bPieces = Pieces && Pieces->GetRestCollection();
	AddInfo(FString::Printf(TEXT("Breaks into a geometry collection: %d"), bPieces));
	TestFalse(TEXT("No pieces left"), bPieces && (Pieces->IsRootBroken() || Pieces->IsVisible()));
	Scope.Hurt(Door, 100000.f);
	Scope.Tick(1.f);
	TestTrue(TEXT("Breaks again"), Door->IsDead() && (!bPieces || (Pieces->IsVisible() && Pieces->IsRootBroken())));
	return true;
}

REPAIR_TEST(FRepairDebrisTest, "Debris")
bool FRepairDebrisTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	// One that flies off, one that breaks into pieces.
	ASiren* Siren = Scope.Spawn<ASiren>(TEXT("/Game/BORANAGA/Objects/Siren/BP_Siren.BP_Siren_C"), FTransform(FVector(0, 500, 200)));
	ADestructibleDoor* Door = Scope.SpawnDoor();
	UGeometryCollectionComponent* Pieces = Door->FindComponentByClass<UGeometryCollectionComponent>();
	Pieces->SetRestCollection(LoadObject<UGeometryCollection>(nullptr, TEXT("/Game/BORANAGA/Objects/GC_BP_DestructibleDoor_Rotate_Exit.GC_BP_DestructibleDoor_Rotate_Exit")));
	RepairTests::SetValue(Door, TEXT("DestructionMeshType"), EDestructionMeshType::GeometryCollection);
	const UStaticMeshComponent* Broken = Siren ? RepairTests::Value<TObjectPtr<UStaticMeshComponent>>(Siren, TEXT("BrokenMesh")).Get() : nullptr;
	if (!TestTrue(TEXT("Assets"), Broken && Pieces->GetRestCollection())) { return false; }

	const FTransform Home = Broken->GetComponentTransform();
	for (int32 Round = 0; Round < 2; ++Round)
	{
		const FString Name = FString::Printf(TEXT("Round %d: "), Round + 1);
		TestTrue(Name + TEXT("the debris starts at the object"), Broken->GetComponentTransform().Equals(Home, 0.1) && Broken->GetAttachParent());
		TestFalse(Name + TEXT("the pieces are whole"), Pieces->IsRootBroken());
		Scope.Hurt(Siren, 100000.f);
		Scope.Hurt(Door, 100000.f);
		Scope.Tick(0.1f);
		Pieces->CrumbleActiveClusters(); // This asset may be too strong for the default strain.
		Scope.Tick(1.5f);
		TestTrue(Name + FString::Printf(TEXT("the pieces come apart (visible %d, simulating %d, physics state %d, pieces %d)"), Pieces->IsVisible(), Pieces->IsSimulatingPhysics(),
			Pieces->IsPhysicsStateCreated(), Pieces->GetComponentSpaceTransforms3f().Num()), Pieces->IsVisible() && Pieces->IsRootBroken());
		TestTrue(Name + TEXT("repaired"), Siren->CompleteRepair() && Door->CompleteRepair());
		TestFalse(Name + TEXT("no debris left"), Broken->IsVisible() || Pieces->IsVisible());
		Scope.Tick(0.1f);
	}
	return true;
}

REPAIR_TEST(FRepairOptionsTest, "Options")
bool FRepairOptionsTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	ADestructibleDoor* Door = Scope.SpawnDoor();
	Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.Hurt(Door, Door->GetMaximumDurability() * 0.5f);
	Scope.Tick(0.2f);
	TestTrue(TEXT("Offered"), Scope.Repair->GetRepairTarget() == Door);
	Door->SetRepairable(false);
	Scope.Tick(0.2f);
	TestNull(TEXT("Not with the option off"), Scope.Repair->GetRepairTarget());
	TestEqual(TEXT("No state either"), Door->GetRepairState(), EDestructibleRepairState::None);

	// A class that is off by default can be turned on.
	ADestructibleContainer* Box = Scope.Spawn<ADestructibleContainer>(TEXT("/Game/BORANAGA/Objects/Container/BP_DestructibleContainer.BP_DestructibleContainer_C"), FTransform(FVector(100, 60, 0)));
	Scope.Hurt(Box, 100000.f);
	TestEqual(TEXT("Off for the container"), Box->GetRepairState(), EDestructibleRepairState::None);
	Box->SetRepairable(true);
	TestEqual(TEXT("On"), Box->GetRepairState(), EDestructibleRepairState::Destroyed);
	TestTrue(TEXT("Repaired"), Box->CompleteRepair() && !Box->IsDead());

	// Behind a wall.
	Door->SetRepairable(true);
	Scope.Tick(0.2f);
	TestTrue(TEXT("Offered again"), Scope.Repair->GetRepairTarget() == Door);
	Scope.SpawnCube(FVector(80, 0, 150), FVector(0.1, 5, 3));
	Scope.Tick(0.2f);
	TestNull(TEXT("Not through a wall"), Scope.Repair->GetRepairTarget());
	return true;
}

REPAIR_TEST(FRepairLeaksTest, "Leaks")
bool FRepairLeaksTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	AGasPipe* Pipe = Scope.Spawn<AGasPipe>(nullptr, FTransform(FVector(150, 0, 150)));
	RepairTests::SetValue(Pipe, TEXT("Holes"), TArray<FGasPipeHole>{ FGasPipeHole() });
	TestEqual(TEXT("A hole is damage, also at full health"), Pipe->GetRepairState(), EDestructibleRepairState::Damaged);
	FText Reason;
	TestTrue(TEXT("The gas may stay on"), Pipe->CanRepairNow(Reason));
	RepairTests::SetValue(Pipe, TEXT("bRepairNeedsSupplyOff"), true);
	TestTrue(TEXT("unless the option asks for it"), !Pipe->CanRepairNow(Reason) && !Reason.IsEmpty());
	Pipe->SetGasSupplyEnabled(false);
	TestTrue(TEXT("Valve closed"), Pipe->CanRepairNow(Reason));
	TestTrue(TEXT("Sealed"), Pipe->CompleteRepair() && Pipe->GetHoleCount() == 0 && Pipe->GetRepairState() == EDestructibleRepairState::None);
	TestFalse(TEXT("The valve stays closed"), Pipe->IsGasSupplyEnabled());

	ADestructibleWindow* Window = Scope.Spawn<ADestructibleWindow>(nullptr, FTransform(FVector(150, 300, 150)));
	RepairTests::SetValue(Window, TEXT("Holes"), TArray<FWindowHole>{ FWindowHole() });
	TestEqual(TEXT("Window with a hole"), Window->GetRepairState(), EDestructibleRepairState::Damaged);
	TestTrue(TEXT("Leaks"), Window->GetLeakConductance() > 0.f);
	TestTrue(TEXT("Closed"), Window->CompleteRepair() && Window->GetHoleCount() == 0 && Window->GetLeakConductance() == 0.f);
	Scope.Hurt(Window, 100000.f);
	TestTrue(TEXT("A broken window cannot be repaired"), Window->IsWindowBroken() && Window->GetRepairState() == EDestructibleRepairState::None);
	return true;
}

REPAIR_TEST(FRepairMachinesTest, "Machines")
bool FRepairMachinesTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	APowerGenerator* Generator = Scope.Spawn<APowerGenerator>(nullptr, FTransform(FVector(0, 400, 100)));
	Generator->SetGeneratorPowered(false);
	Scope.Hurt(Generator, Generator->GetMaximumDurability() * 0.5f);
	Generator->CompleteRepair();
	TestTrue(TEXT("Patching up does not switch the generator on"), !Generator->IsGeneratorPowered() && Generator->GetRepairState() == EDestructibleRepairState::None);
	Scope.Hurt(Generator, 100000.f);
	TestTrue(TEXT("A repaired wreck runs"), Generator->CompleteRepair() && Generator->IsGeneratorPowered());

	ADestructibleLight* Light = Scope.Spawn<ADestructibleLight>(nullptr, FTransform(FVector(0, 600, 250)));
	Scope.Hurt(Light, Light->GetMaximumDurability() * 0.6f);
	const bool bFlickers = RepairTests::Value<bool>(Light, TEXT("bIsMalfunctioning"));
	Light->CompleteRepair();
	TestFalse(FString::Printf(TEXT("The light no longer flickers (before: %d)"), bFlickers), RepairTests::Value<bool>(Light, TEXT("bIsMalfunctioning")));

	ADestructibleLadder* Ladder = Scope.Spawn<ADestructibleLadder>(nullptr, FTransform(FRotator(0, 180, 0), FVector(120, 0, 0)));
	Scope.Hurt(Ladder, Ladder->GetMaximumDurability() * 0.5f);
	TestEqual(TEXT("A damaged ladder still holds"), Ladder->GetRepairState(), EDestructibleRepairState::None);
	Scope.Hurt(Ladder, 100000.f);
	Scope.Tick(0.5f);
	Scope.LookAt(FVector(120, 0, 130));
	Scope.GiveKits(2);
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(7.f);
	TestTrue(TEXT("Broken ladder repaired by hand"), !Ladder->IsDead() && Ladder->IsClimbable() && Scope.Kits() == 0);
	return true;
}

REPAIR_TEST(FRepairNoiseTest, "Noise")
bool FRepairNoiseTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	const auto SpawnListener = [&](const FVector& Location)
	{
		APawn* Pawn = Scope.World->SpawnActor<ADefaultPawn>(Location, FRotator::ZeroRotator);
		AAIController* Controller = Scope.World->SpawnActor<AAIController>();
		UAIPerceptionComponent* Ears = NewObject<UAIPerceptionComponent>(Controller);
		UAISenseConfig_Hearing* Hearing = NewObject<UAISenseConfig_Hearing>(Ears);
		Hearing->HearingRange = 10000.f;
		Hearing->DetectionByAffiliation.bDetectEnemies = Hearing->DetectionByAffiliation.bDetectNeutrals = Hearing->DetectionByAffiliation.bDetectFriendlies = true;
		Ears->ConfigureSense(*Hearing);
		Controller->SetPerceptionComponent(*Ears);
		Controller->Possess(Pawn);
		Ears->RegisterComponent();
		return Ears;
	};
	const UAIPerceptionComponent* Near = SpawnListener(FVector(-1000, 0, 100));
	const UAIPerceptionComponent* Far = SpawnListener(FVector(-1500, 0, 100));
	const auto Hears = [&](const UAIPerceptionComponent* Ears)
	{
		const FActorPerceptionInfo* Info = Ears->GetActorInfo(*Scope.Player);
		return Info && Info->LastSensedStimuli.ContainsByPredicate([](const FAIStimulus& Stimulus) { return Stimulus.Tag == TEXT("Repair") && Stimulus.WasSuccessfullySensed(); });
	};

	ADestructibleDoor* Door = Scope.SpawnDoor();
	Scope.LookAt(RepairTests::Body(Door)->Bounds.Origin);
	Scope.GiveKits(1);
	Scope.Hurt(Door, Door->GetMaximumDurability() * 0.5f);
	Scope.Tick(0.5f);
	TestFalse(TEXT("Silent before"), Hears(Near));
	Scope.Repair->HandleInteractPressed();
	Scope.Tick(1.5f);
	TestTrue(TEXT("Heard at 10 m"), Hears(Near));
	TestFalse(TEXT("Not at 15 m"), Hears(Far));
	return true;
}

REPAIR_TEST(FRepairSaveTest, "Save")
bool FRepairSaveTest::RunTest(const FString& Parameters)
{
	const RepairTests::FRepairScope Scope;
	ADestructibleDoor* Door = Scope.SpawnDoor();
	Scope.Hurt(Door, Door->GetMaximumDurability() * 0.5f);
	Door->SetRepairProgress(0.4f);
	TArray<uint8> Data;
	{
		FMemoryWriter Writer(Data, true);
		FSaveGameArchive Archive(Writer);
		Door->OnBeforeSave();
		Door->Serialize(Archive);
	}
	Scope.Hurt(Door, 100000.f);
	{
		FMemoryReader Reader(Data, true);
		FSaveGameArchive Archive(Reader);
		Door->Serialize(Archive);
		Door->OnAfterLoad();
	}
	TestTrue(TEXT("Damaged as before"), !Door->IsDead() && Door->GetRepairState() == EDestructibleRepairState::Damaged);
	TestEqual(TEXT("With the work done so far"), Door->GetRepairProgress(), 0.4f);
	return true;
}

namespace RepairTests
{
	ACharacterPlayer* LivePlayer()
	{
		ULocalPlayer* Local = GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr;
		const APlayerController* Controller = Local ? Local->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	}

	void TakeShot(const TCHAR* Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("RepairShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	void Do(TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	/** Injected input lasts for one frame, so a held key is injected in each one. */
	void HoldInteract(float Seconds)
	{
		const TSharedRef<double> End = MakeShared<double>(0.0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Seconds, End]
		{
			const double Now = LivePlayer()->GetWorld()->GetTimeSeconds();
			if (*End == 0.0) { *End = Now + Seconds; }
			Cast<APlayerController>(LivePlayer()->GetController())->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->InjectInputForAction(
				LoadObject<UInputAction>(nullptr, TEXT("/Game/BORANAGA/Input/IA_PlayerInteract.IA_PlayerInteract")), FInputActionValue(true), {}, {});
			return Now >= *End;
		}));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRepairRuntimeTest, RepairTests::FRepairTestBase, "FPS.RepairRuntime.Door", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FRepairRuntimeTest::RunTest(const FString& Parameters)
{
	using namespace RepairTests;
	const TSharedRef<TWeakObjectPtr<ADestructibleDoor>> Door = MakeShared<TWeakObjectPtr<ADestructibleDoor>>();
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LivePlayer() && LivePlayer()->HasActorBegunPlay(); }, [this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(1.f));
	Do([this, Door]
	{
		ACharacterPlayer* Player = LivePlayer();
		for (int32 Kit = 0; Kit < 3; ++Kit)
		{
			AItemPickUp* PickUp = Player->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(LoadClass<AItemPickUp>(nullptr,
				TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_RepairKit.BP_PickUp_RepairKit_C")), Player->GetActorLocation(), FRotator::ZeroRotator, true);
			if (TestTrue(TEXT("Kit stored"), PickUp && Player->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored)) { PickUp->DeactivateItemPickUp(); }
		}
		for (TActorIterator<ADestructibleDoor> It(Player->GetWorld()); It; ++It)
		{
			if (!It->IsRepairable() || It->IsHidden() || !Body(*It)->GetStaticMesh()) { continue; }
			const FBox Box = Body(*It)->Bounds.GetBox();
			const FVector Side = Box.GetSize().X < Box.GetSize().Y ? FVector(1, 0, 0) : FVector(0, 1, 0);
			for (const double Sign : { 1.0, -1.0 })
			{
				// Needs room in front of the door and a floor to stand on.
				const FVector Front = Box.GetCenter() + Side * Sign * 190.0;
				FHitResult Hit;
				if (Door->IsValid() || Player->GetWorld()->SweepSingleByChannel(Hit, Box.GetCenter() + Side * Sign * 70.0, Front, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(40.f)) ||
					!Player->GetWorld()->LineTraceSingleByChannel(Hit, Front, Front - FVector(0, 0, 400), ECC_Visibility)) { continue; }
				*Door = *It;
				Player->SetActorLocation(Hit.ImpactPoint + FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0), false, nullptr, ETeleportType::TeleportPhysics);
				Player->ResetPlayerMovementAfterTeleport();
				Player->GetController()->SetControlRotation((Box.GetCenter() - Player->GetPawnViewLocation()).Rotation());
			}
		}
		if (!TestTrue(TEXT("A door"), Door->IsValid())) { return; }
		SetValue(Door->Get(), TEXT("BrokenMeshLifeTime"), 1.f);
		FRepairScope::Hurt(Door->Get(), (*Door)->GetMaximumDurability() * 0.5f);
	}, 1.5f);
	Do([this, Door]
	{
		TestTrue(TEXT("The damaged door is the target"), Door->IsValid() && LivePlayer()->GetRepairComponent()->GetRepairTarget() == Door->Get());
		TakeShot(TEXT("1_prompt.png"));
	}, 0.3f);
	HoldInteract(1.5f);
	Do([this] { TestTrue(TEXT("Repairs while the key is held"), LivePlayer()->GetRepairComponent()->IsRepairing()); TakeShot(TEXT("2_damaged.png")); }, 0.f);
	HoldInteract(2.5f);
	Do([this, Door]
	{
		TestTrue(TEXT("Repaired"), Door->IsValid() && (*Door)->GetRepairState() == EDestructibleRepairState::None);
		TestEqual(TEXT("One kit used"), LivePlayer()->GetInventorySystemComponent()->GetItemNumByID(TEXT("RepairKit")), 2);
		if (Door->IsValid()) { FRepairScope::Hurt(Door->Get(), 100000.f); }
	}, 2.5f);
	Do([] { TakeShot(TEXT("3_destroyed.png")); }, 0.3f);
	HoldInteract(3.f);
	Do([] { TakeShot(TEXT("4_ghost.png")); }, 0.f);
	HoldInteract(6.f);
	Do([] {}, 1.f);
	Do([this, Door]
	{
		TestTrue(TEXT("The destroyed door is back"), Door->IsValid() && !(*Door)->IsDead());
		TestEqual(TEXT("All kits used"), LivePlayer()->GetInventorySystemComponent()->GetItemNumByID(TEXT("RepairKit")), 0);
		TakeShot(TEXT("5_done.png"));
	}, 0.5f);
	return true;
}

#undef REPAIR_TEST
#endif
