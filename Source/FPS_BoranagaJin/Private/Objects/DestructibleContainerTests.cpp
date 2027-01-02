// FPS.Container.*: a box with a lid that holds pickups (Docs/DestructibleContainer.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/ItemCarryBodyComponent.h"
#include "Items/ItemPickUp.h"
#include "ObjectPoolSubsystem.h"
#include "Objects/DestructibleContainer.h"
#include "Objects/SteelLocker.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace DestructibleContainerTests
{
	class FContainerTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** The search itself is protected. */
	struct FInteractionAccess : UInteractionComponent
	{
		static TArray<AItemPickUp*> Find(const UInteractionComponent& Component) { return (Component.*&FInteractionAccess::FindPickupsInRange)(); }
	};

	/** The Blueprint at the origin on a floor, front +X, with a battery 30 cm above the floor in it. */
	struct FContainerScope
	{
		UWorld* World = nullptr;
		ADestructibleContainer* Box = nullptr;
		AItemPickUp* Item = nullptr;

		explicit FContainerScope(const TCHAR* Class = TEXT("/Game/BORANAGA/Objects/Container/BP_DestructibleContainer.BP_DestructibleContainer_C"))
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->CreateAISystem();
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			AStaticMeshActor* Floor = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform::Identity);
			Floor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector(0, 0, -50), FVector(100, 100, 1)));

			Box = Spawn<ADestructibleContainer>(Class, FVector::ZeroVector);
			Item = SpawnItem(FVector(0, 0, 30));
		}

		~FContainerScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Spawn(const TCHAR* Class, const FVector& Location) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(LoadClass<T>(nullptr, Class), FTransform(Location), Params);
		}

		/** Like AItemSpawnPoint does it. */
		AItemPickUp* SpawnItem(const FVector& Location) const
		{
			return World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(LoadClass<AItemPickUp>(nullptr,
				TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Battery.BP_PickUp_Battery_C")), Location, FRotator::ZeroRotator, true);
		}

		UStaticMeshComponent* Mesh(const TCHAR* Name) const
		{
			return Cast<UStaticMeshComponent>(CastFieldChecked<FObjectPropertyBase>(Box->GetClass()->FindPropertyByName(Name))->GetObjectPropertyValue_InContainer(Box));
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		void Break() const
		{
			FDamageParams Damage;
			Damage.DamageAmount = 100000.f;
			Damage.HitDirection = FVector(-1, 0, 0);
			Box->ReceiveDamage(Damage);
		}
	};
}

using namespace DestructibleContainerTests;
#define CONTAINER_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, DestructibleContainerTests::FContainerTestBase, "FPS.Container." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

CONTAINER_TEST(FContainerLidTest, "Lid")
bool FContainerLidTest::RunTest(const FString& Parameters)
{
	const FContainerScope Scope;
	const UStaticMeshComponent* Lid = Scope.Mesh(TEXT("LidMesh"));
	if (!TestTrue(TEXT("Meshes"), Lid->GetStaticMesh() && Scope.Mesh(TEXT("IntactMesh"))->GetStaticMesh() && Scope.Mesh(TEXT("BrokenMesh"))->GetStaticMesh())) { return false; }
	const FTransform Closed = Lid->GetComponentTransform();
	const double BodyTop = Scope.Mesh(TEXT("IntactMesh"))->Bounds.GetBox().Max.Z;
	TestTrue(TEXT("The closed lid lies on the body"), FMath::Abs(Lid->Bounds.GetBox().Min.Z - BodyTop) < 2.0);

	Scope.Box->SetLidOpen(true);
	TestTrue(TEXT("Open at once for the pickups"), Scope.Box->IsLidOpen() && Scope.Box->IsLidMoving());
	Scope.Tick(1.f);
	TestTrue(TEXT("Stops"), !Scope.Box->IsLidMoving() && !Scope.Box->IsActorTickEnabled());
	const FBox Open = Lid->Bounds.GetBox();
	TestTrue(TEXT("Stands up behind the box"), Open.Max.Z > BodyTop + 40.0 && Open.GetCenter().X < -20.0);
	Scope.Box->SetLidOpen(false);
	Scope.Tick(1.f);
	TestTrue(TEXT("Back in place"), Lid->GetComponentTransform().Equals(Closed, 0.01));

	TArray<FEnemyEnvironmentOffer> Offers;
	EnemyEnvironment::QueryOffers(Scope.Box, nullptr, Offers);
	TestTrue(TEXT("No door for Enemies"), !EnemyEnvironment::IsCandidate(Scope.Box) && Offers.IsEmpty());
	return true;
}

CONTAINER_TEST(FContainerContentsTest, "Contents")
bool FContainerContentsTest::RunTest(const FString& Parameters)
{
	const FContainerScope Scope;
	AItemPickUp* Outside = Scope.SpawnItem(FVector(60, 0, 10));
	TestTrue(TEXT("Finds what lies in it"), Scope.Box->GetContents() == TArray<AItemPickUp*>{ Scope.Item });
	TestTrue(TEXT("Closed"), ADestructibleContainer::IsSealed(*Scope.Item) && !ADestructibleContainer::IsSealed(*Outside));

	// The real search of the player, who stands in front of it.
	ACharacterPlayer* Player = Scope.Spawn<ACharacterPlayer>(TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C"), FVector(90, 0, 100));
	UInteractionComponent* Interaction = Player->FindComponentByClass<UInteractionComponent>();
	Outside->DeactivateItemPickUp();
	const int32 Closed = FInteractionAccess::Find(*Interaction).Num();
	Scope.Box->SetLidOpen(true);
	const TArray<AItemPickUp*> Open = FInteractionAccess::Find(*Interaction);
	TestEqual(TEXT("Not through the closed lid"), Closed, 0);
	TestTrue(TEXT("From the open box"), Open == TArray<AItemPickUp*>{ Scope.Item });

	// Interaction: a closed box always, an open one only by its lid.
	Scope.Tick(1.f);
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->Possess(Player);
	const auto LookAt = [&](const FVector& Target)
	{
		// The camera only follows a local player, so it is put in place here.
		FMinimalViewInfo View;
		View.Location = FVector(90, 0, 160);
		View.Rotation = (Target - View.Location).Rotation();
		FCameraCacheEntry* Cache = FindFProperty<FStructProperty>(APlayerCameraManager::StaticClass(), TEXT("CameraCachePrivate"))
			->ContainerPtrToValuePtr<FCameraCacheEntry>(Controller->PlayerCameraManager);
		Cache->POV = View;
		Cache->TimeStamp = 1.f; // 0 counts as never updated.
		return IInteractableInterface::Execute_CanInteract(Scope.Box, Player);
	};
	TestFalse(TEXT("Looking into the open box leaves the pickups alone"), LookAt(FVector(0, 0, 10)));
	TestTrue(TEXT("Looking at the lid closes it"), LookAt(Scope.Mesh(TEXT("LidMesh"))->Bounds.Origin));
	IInteractableInterface::Execute_Interact(Scope.Box, Player);
	TestFalse(TEXT("Closed by the player"), Scope.Box->IsLidOpen());
	TestFalse(TEXT("Not while it moves"), IInteractableInterface::Execute_CanInteract(Scope.Box, Player));
	Scope.Tick(1.f);
	TestTrue(TEXT("Closed box: from anywhere"), IInteractableInterface::Execute_CanInteract(Scope.Box, Player));

	// Taken out of the pool: not in the box any more.
	Scope.Item->DeactivateItemPickUp();
	TestEqual(TEXT("Taken"), Scope.Box->GetContents().Num(), 0);
	return true;
}

CONTAINER_TEST(FContainerBreakTest, "Break")
bool FContainerBreakTest::RunTest(const FString& Parameters)
{
	const FContainerScope Scope;
	Scope.Break();
	TestTrue(TEXT("Broken"), Scope.Box->IsDead());
	TestTrue(TEXT("Body and lid are gone"), !Scope.Mesh(TEXT("IntactMesh"))->IsVisible() && !Scope.Mesh(TEXT("LidMesh"))->IsVisible() &&
		Scope.Mesh(TEXT("LidMesh"))->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Debris"), Scope.Mesh(TEXT("BrokenMesh"))->IsVisible() && !Scope.Mesh(TEXT("BrokenMesh"))->IsSimulatingPhysics());
	TestTrue(TEXT("The pickup is free and falls"), Scope.Item->GetCarryBody() && !ADestructibleContainer::IsSealed(*Scope.Item));
	Scope.Tick(4.f);
	const double Bottom = Scope.Item->GetItemBox().TransformBy(Scope.Item->GetActorTransform()).Min.Z;
	TestTrue(FString::Printf(TEXT("Lies on the floor (%.1f)"), Bottom), !Scope.Item->GetCarryBody() && FMath::Abs(Bottom) < 3.0);
	TestTrue(TEXT("Not lost"), Scope.Item->IsActiveInPool() && !Scope.Item->IsDead());
	Scope.Box->SetLidOpen(true);
	TestFalse(TEXT("No lid to open"), Scope.Box->IsLidOpen() || IInteractableInterface::Execute_CanInteract(Scope.Box, Scope.Item));

	Scope.Box->RestoreDestructibleObject();
	TestTrue(TEXT("Restored with its lid"), Scope.Mesh(TEXT("LidMesh"))->IsVisible() && !Scope.Box->IsDead());
	return true;
}

CONTAINER_TEST(FContainerSaveTest, "Save")
bool FContainerSaveTest::RunTest(const FString& Parameters)
{
	const auto Save = [](ADestructibleContainer* Box)
	{
		TArray<uint8> Data;
		FMemoryWriter Writer(Data, true);
		FSaveGameArchive Archive(Writer);
		Box->OnBeforeSave();
		Box->Serialize(Archive);
		return Data;
	};
	const auto Load = [](ADestructibleContainer* Box, const TArray<uint8>& Data)
	{
		FMemoryReader Reader(Data, true);
		FSaveGameArchive Archive(Reader);
		Box->Serialize(Archive);
		Box->OnAfterLoad();
	};

	const FContainerScope Source;
	const TArray<uint8> Closed = Save(Source.Box);
	Source.Box->SetLidOpen(true);
	Source.Tick(0.3f);
	const TArray<uint8> Moving = Save(Source.Box);
	Source.Tick(1.f);
	const FTransform OpenPose = Source.Mesh(TEXT("LidMesh"))->GetComponentTransform();
	const TArray<uint8> Open = Save(Source.Box);
	Source.Break();
	const TArray<uint8> Broken = Save(Source.Box);

	const FContainerScope Target;
	const FTransform ClosedPose = Target.Mesh(TEXT("LidMesh"))->GetComponentTransform();
	Load(Target.Box, Open);
	TestTrue(TEXT("Open"), Target.Box->IsLidOpen() && !Target.Box->IsLidMoving() && Target.Mesh(TEXT("LidMesh"))->GetComponentTransform().Equals(OpenPose, 0.01));
	Load(Target.Box, Moving);
	TestTrue(TEXT("Goes on opening"), Target.Box->IsLidMoving());
	Target.Tick(1.f);
	TestTrue(TEXT("and arrives"), !Target.Box->IsLidMoving() && Target.Mesh(TEXT("LidMesh"))->GetComponentTransform().Equals(OpenPose, 0.01));
	Load(Target.Box, Broken);
	TestTrue(TEXT("Broken without a lid"), Target.Box->IsDead() && !Target.Mesh(TEXT("LidMesh"))->IsVisible() && !ADestructibleContainer::IsSealed(*Target.Item));
	Load(Target.Box, Closed);
	TestTrue(TEXT("Whole and closed again"), !Target.Box->IsDead() && Target.Mesh(TEXT("LidMesh"))->IsVisible() &&
		Target.Mesh(TEXT("LidMesh"))->GetComponentTransform().Equals(ClosedPose, 0.01) && ADestructibleContainer::IsSealed(*Target.Item));
	return true;
}

// ASteelLocker: the container with two doors. Front +Y.
CONTAINER_TEST(FContainerLockerTest, "SteelLocker")
bool FContainerLockerTest::RunTest(const FString& Parameters)
{
	const TCHAR* Class = TEXT("/Game/Fab/Furniture/BP_SteelLocker.BP_SteelLocker_C");
	const FContainerScope Scope(Class);
	if (!TestTrue(TEXT("Is a locker"), Cast<ASteelLocker>(Scope.Box) != nullptr)) { return false; }
	const UStaticMeshComponent* Left = Scope.Mesh(TEXT("LidMesh"));
	const UStaticMeshComponent* Right = Scope.Mesh(TEXT("RightDoor"));
	const FTransform LeftClosed = Left->GetComponentTransform(), RightClosed = Right->GetComponentTransform();
	const auto Value = [&](const TCHAR* Name) { return CastFieldChecked<FObjectPropertyBase>(Scope.Box->GetClass()->FindPropertyByName(Name))->GetObjectPropertyValue_InContainer(Scope.Box); };
	const float MoveTime = CastFieldChecked<FFloatProperty>(Scope.Box->GetClass()->FindPropertyByName(TEXT("LidMoveTime")))->GetPropertyValue_InContainer(Scope.Box);
	TestEqual(TEXT("The Blueprint keeps its OpenDuration"), MoveTime, 0.7f);
	TestTrue(TEXT("and its sounds"), Value(TEXT("OpenSound")) && Value(TEXT("CloseSound")));
	TestTrue(TEXT("Body and doors"), Scope.Mesh(TEXT("IntactMesh"))->GetStaticMesh() && Left->GetStaticMesh() && Right->GetStaticMesh() && Scope.Mesh(TEXT("BrokenMesh"))->GetStaticMesh());

	TestTrue(TEXT("Closed doors seal the pickup"), Scope.Box->GetContents() == TArray<AItemPickUp*>{ Scope.Item } && ADestructibleContainer::IsSealed(*Scope.Item));
	Scope.Box->SetLidOpen(true);
	TestFalse(TEXT("Open doors do not"), ADestructibleContainer::IsSealed(*Scope.Item));
	Scope.Tick(1.f);
	TestTrue(TEXT("Both doors are open"), Left->GetRelativeRotation().IsNearlyZero() && FMath::IsNearlyEqual(Left->GetComponentRotation().Yaw, 105.0, 0.1) &&
		FMath::IsNearlyEqual(Right->GetComponentRotation().Yaw, -100.0, 0.1) && Left->Bounds.Origin.Y > 30.0 && Right->Bounds.Origin.Y > 30.0);
	TestTrue(TEXT("and stop"), !Scope.Box->IsActorTickEnabled());

	// An open locker reacts to both doors, not to what is in it.
	ACharacterPlayer* Player = Scope.Spawn<ACharacterPlayer>(TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C"), FVector(0, 150, 100));
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->Possess(Player);
	const auto LookAt = [&](const FVector& Target)
	{
		FMinimalViewInfo View;
		View.Location = FVector(0, 150, 160);
		View.Rotation = (Target - View.Location).Rotation();
		FCameraCacheEntry* Cache = FindFProperty<FStructProperty>(APlayerCameraManager::StaticClass(), TEXT("CameraCachePrivate"))
			->ContainerPtrToValuePtr<FCameraCacheEntry>(Controller->PlayerCameraManager);
		Cache->POV = View;
		Cache->TimeStamp = 1.f;
		return IInteractableInterface::Execute_CanInteract(Scope.Box, Player);
	};
	TestTrue(TEXT("Left door"), LookAt(Left->Bounds.Origin));
	TestTrue(TEXT("Right door"), LookAt(Right->Bounds.Origin));
	TestFalse(TEXT("Inside"), LookAt(FVector(20, 0, 60)));
	Scope.Box->SetLidOpen(false);
	Scope.Tick(1.f);
	TestTrue(TEXT("Back in place"), Left->GetComponentTransform().Equals(LeftClosed, 0.01) && Right->GetComponentTransform().Equals(RightClosed, 0.01));

	Scope.Break();
	TestTrue(TEXT("Broken with both doors"), Scope.Box->IsDead() && !Scope.Mesh(TEXT("IntactMesh"))->IsVisible() && !Left->IsVisible() && !Right->IsVisible() &&
		Right->GetCollisionEnabled() == ECollisionEnabled::NoCollision && Scope.Mesh(TEXT("BrokenMesh"))->IsVisible());
	TestTrue(TEXT("The pickup is free"), Scope.Item->GetCarryBody() && !ADestructibleContainer::IsSealed(*Scope.Item));
	Scope.Tick(4.f);
	const double Bottom = Scope.Item->GetItemBox().TransformBy(Scope.Item->GetActorTransform()).Min.Z;
	TestTrue(FString::Printf(TEXT("Lies on the floor (%.1f)"), Bottom), FMath::Abs(Bottom) < 3.0);
	Scope.Box->RestoreDestructibleObject();
	TestTrue(TEXT("Restored with both doors"), Left->IsVisible() && Right->IsVisible() && Right->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics);

	const ADestructibleContainer* Other = Scope.Spawn<ADestructibleContainer>(Class, FVector(500, 0, 0));
	TestTrue(TEXT("Each has its own ID for the save game"), Other->GetInstanceID().IsValid() && Other->GetInstanceID() != Scope.Box->GetInstanceID());
	return true;
}

#undef CONTAINER_TEST
#endif
