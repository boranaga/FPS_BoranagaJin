// FPS.ItemCarry.*: moving a pickup by hand (Docs/ItemPickUp_Carry.md).
// FPS.ItemCarryRuntime.*: the mouse and the UI in the real game. Run it with -game:
// UnrealEditor-Cmd <project> <map> -game -userdir=<temp folder> -ExecCmds="Automation RunTests FPS.ItemCarryRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Weapons/ThrowableWeapon/ThrowableTestScope.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Camera/CameraComponent.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/ItemCarryBodyComponent.h"
#include "Items/Weapons/Weapon.h"
#include "PlayerUISubsystem.h"
#include "Settings/GameSettingsSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/ControlPanelAimWidget.h"
#include "UI/WeaponAimUIWidget.h"
#include "UObject/UObjectIterator.h"

namespace ItemCarryTests
{
	using ThrowableTests::FloorZ;

	const TCHAR* const Bandage = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Bandage.BP_PickUp_Bandage_C");
	const TCHAR* const Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");

	struct FCarryScope : ThrowableTests::FScope
	{
		APlayerController* Controller = nullptr;
		UInteractionComponent* Interaction = nullptr;

		FCarryScope()
		{
			World->GetWorldSettings()->KillZ = -1000000.f;
			Controller = World->SpawnActor<APlayerController>();
			Controller->Possess(Player);
			Controller->SetViewTarget(Player);
			// Only a real viewport updates the camera manager.
			Controller->PlayerCameraManager->bUseClientSideCameraUpdates = false;
			Interaction = Player->GetInteractionComponent();
			Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false);
			Tick(0.1f);
		}

		FVector Eye() const { return Player->GetCameraComponent()->GetComponentLocation(); }

		AItemPickUp* SpawnItem(const FVector& Location, const TCHAR* Path = Bandage, const FRotator& Rotation = FRotator::ZeroRotator) const
		{
			return World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(LoadClass<AItemPickUp>(nullptr, Path), Location, Rotation, true);
		}

		void Look(const FVector& Direction, float Seconds = 0.f) const
		{
			const auto Apply = [&]
			{
				Controller->SetControlRotation(Direction.Rotation());
				Player->GetCameraComponent()->SetWorldRotation(Direction.Rotation());
				Controller->PlayerCameraManager->UpdateCamera(0.02f);
				Interaction->UpdateInteractionTarget();
			};
			Apply();
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				Tick(0.02f, 0.02f);
				Apply();
			}
		}

		static FVector Middle(const AItemPickUp* Item) { return Item->GetActorLocation() + Item->GetActorQuat().RotateVector(Item->GetItemBox().GetCenter()); }

		bool Grab(const AItemPickUp* Item) const
		{
			Look(Middle(Item) - Eye());
			return Interaction->GetAimedPickup() == Item && Interaction->StartCarrying();
		}

		/** Lowest point of the item. */
		static double Bottom(const AItemPickUp* Item) { return Item->GetItemBox().TransformBy(FTransform(Item->GetActorQuat(), Item->GetActorLocation())).Min.Z; }
	};
}

#define CARRY_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.ItemCarry." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

CARRY_TEST(FItemCarryMoveTest, "GrabMoveRelease")
bool FItemCarryMoveTest::RunTest(const FString& Parameters)
{
	const ItemCarryTests::FCarryScope Scope;
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, ItemCarryTests::FloorZ));
	if (!TestNotNull(TEXT("Item"), Item)) { return false; }
	const FVector Start = Item->GetActorLocation();

	Scope.Look(FVector::ForwardVector);
	TestFalse(TEXT("Looking elsewhere: the weapon stays usable"), Scope.Interaction->IsAimingAtPickup());
	Scope.Look(Scope.Middle(Item) - Scope.Eye());
	TestTrue(TEXT("Aimed at"), Scope.Interaction->GetAimedPickup() == Item);
	TestTrue(TEXT("The interact key means the same item"), Scope.Interaction->GetCurrentInteractionTarget() == Item);
	Inventory->ZoomIn(true);
	Scope.Look(Scope.Middle(Item) - Scope.Eye());
	TestFalse(TEXT("Not while aiming down the sights"), Scope.Interaction->IsAimingAtPickup());
	Inventory->ZoomIn(false);

	TestTrue(TEXT("Grabbed"), Scope.Grab(Item));
	TestTrue(TEXT("Items are blocked"), Inventory->IsGameplayItemInputBlocked());
	Scope.Look(FVector(1, 0, -0.2), 0.6f);
	Scope.Look(FVector(0, 1, 0), 1.f);
	const FVector Held = Scope.Middle(Item) - Scope.Eye();
	TestTrue(FString::Printf(TEXT("Follows the view: %s"), *Held.ToString()), FMath::Abs(Held.X) < 5.0 && FMath::Abs(Held.Z) < 5.0 && Held.Y > 60.0 && Held.Y < 140.0);
	TestTrue(TEXT("Turns with the view"), FMath::Abs(FRotator::NormalizeAxis(Item->GetActorRotation().Yaw - 90.0)) < 5.0);

	Scope.Interaction->StopCarrying();
	TestFalse(TEXT("Items work again at once"), Inventory->IsGameplayItemInputBlocked());
	const FVector Before = Item->GetActorLocation();
	Scope.Look(FVector::ForwardVector, 3.f);
	TestNull(TEXT("At rest: no physics body is left"), Item->GetCarryBody());
	TestTrue(FString::Printf(TEXT("On the floor: %f"), Scope.Bottom(Item)), FMath::Abs(Scope.Bottom(Item) - ItemCarryTests::FloorZ) < 2.0);
	TestTrue(TEXT("Moved to the new place"), FVector::Dist2D(Before, Item->GetActorLocation()) < 40.0 && FVector::Dist2D(Start, Item->GetActorLocation()) > 60.0);
	return true;
}

CARRY_TEST(FItemCarryThrowTest, "SwingDoesNotThrow")
bool FItemCarryThrowTest::RunTest(const FString& Parameters)
{
	const ItemCarryTests::FCarryScope Scope;
	AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, -40));
	if (!TestTrue(TEXT("Grabbed"), Item && Scope.Grab(Item))) { return false; }
	Scope.Look(FVector(1, 0, 0), 0.5f);
	Scope.Look(FVector(1, 1, 0), 0.06f);
	const FVector Before = Item->GetActorLocation();
	Scope.Interaction->StopCarrying();
	Scope.Look(FVector(1, 1, 0), 3.f);
	TestTrue(FString::Printf(TEXT("Lands close to where it was let go: %f"), FVector::Dist2D(Before, Item->GetActorLocation())), FVector::Dist2D(Before, Item->GetActorLocation()) < 60.0);
	return true;
}

CARRY_TEST(FItemCarryWallTest, "Walls")
bool FItemCarryWallTest::RunTest(const FString& Parameters)
{
	{
		const ItemCarryTests::FCarryScope Scope;
		AItemPickUp* Item = Scope.SpawnItem(FVector(100, 0, 0));
		Scope.SpawnBox(FVector(60, 0, 0), FVector(4, 200, 200));
		Scope.Look(Scope.Middle(Item) - Scope.Eye());
		TestFalse(TEXT("Not through a wall"), Scope.Interaction->IsAimingAtPickup());
	}
	const ItemCarryTests::FCarryScope Scope;
	Scope.SpawnBox(FVector(0, 80, 0), FVector(400, 4, 400));
	AItemPickUp* Item = Scope.SpawnItem(FVector(120, 0, 0));
	if (!TestTrue(TEXT("Grabbed"), Item && Scope.Grab(Item))) { return false; }
	Scope.Look(FVector(1, 0, 0), 0.5f);
	double Farthest = 0.0;
	for (float Angle = 0.f; Angle <= 90.f; Angle += 5.f)
	{
		Scope.Look(FRotator(0, Angle, 0).Vector(), 0.04f);
		Farthest = FMath::Max(Farthest, Scope.Middle(Item).Y);
	}
	TestTrue(FString::Printf(TEXT("Stays in front of the wall: %f"), Farthest), Farthest < 80.0);
	TestTrue(TEXT("Still held"), Scope.Interaction->GetCarriedPickup() == Item);
	Scope.Look(FVector(0, -1, 0));
	Scope.Player->SetActorLocation(FVector(0, 300, 0)); // Now the wall is between the player and the item.
	Scope.Look(FVector(0, 1, 0), 1.f);
	TestNull(TEXT("Lets go of an item that is held back"), Scope.Interaction->GetCarriedPickup());
	return true;
}

CARRY_TEST(FItemCarryShelfTest, "Shelf")
bool FItemCarryShelfTest::RunTest(const FString& Parameters)
{
	const ItemCarryTests::FCarryScope Scope;
	Scope.SpawnBox(FVector(0, 100, -10), FVector(100, 60, 4)); // Top at -8
	AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, ItemCarryTests::FloorZ));
	if (!TestTrue(TEXT("Grabbed"), Item && Scope.Grab(Item))) { return false; }
	Scope.Look(FVector(1, 0, 0.1), 0.6f);
	Scope.Look(FVector(0, 1, 0.1), 0.8f);
	Scope.Look(FVector(0, 100, 10) - Scope.Eye(), 0.5f);
	Scope.Interaction->StopCarrying();
	Scope.Look(FVector::ForwardVector, 2.5f);
	TestTrue(FString::Printf(TEXT("Lies on the shelf: %f"), Scope.Bottom(Item)), FMath::Abs(Scope.Bottom(Item) + 8.0) < 2.0 && !Item->GetCarryBody());
	return true;
}

CARRY_TEST(FItemCarryStoreTest, "StoreWhileCarrying")
bool FItemCarryStoreTest::RunTest(const FString& Parameters)
{
	const ItemCarryTests::FCarryScope Scope;
	AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, -40));
	if (!TestTrue(TEXT("Grabbed"), Item && Scope.Grab(Item))) { return false; }
	Scope.Look(FVector(1, 0, 0.8), 0.6f); // Above the usual reach.
	const TWeakObjectPtr<AItemPickUp> Weak = Item;
	Scope.Interaction->TryInteract();
	TestTrue(TEXT("Stored"), !Weak.IsValid() || !Weak->IsActiveInPool());
	TestNull(TEXT("Nothing is carried"), Scope.Interaction->GetCarriedPickup());
	TestFalse(TEXT("Items work"), Scope.Player->GetInventorySystemComponent()->IsGameplayItemInputBlocked());
	return true;
}

CARRY_TEST(FItemCarrySaveTest, "SavedInTheAir")
bool FItemCarrySaveTest::RunTest(const FString& Parameters)
{
	const ItemCarryTests::FCarryScope Scope;
	AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, -40));
	if (!TestTrue(TEXT("Grabbed"), Item && Scope.Grab(Item))) { return false; }
	Scope.Look(FVector(1, 0, 0), 0.6f);
	Item->OnBeforeSave();
	const FTransform Saved = Item->GetActorTransform();
	Scope.Look(FVector(0, 1, 0), 0.6f);

	// The order of the save system: the transform, then OnAfterLoad.
	Item->SetActorTransform(Saved, false, nullptr, ETeleportType::TeleportPhysics);
	Item->OnAfterLoad();
	Scope.Look(FVector(0, 1, 0), 3.f);
	TestNull(TEXT("Nothing is carried after loading"), Scope.Interaction->GetCarriedPickup());
	TestTrue(TEXT("Fell from the saved place"), FVector::Dist2D(Saved.GetLocation(), Item->GetActorLocation()) < 30.0);
	TestTrue(FString::Printf(TEXT("On the floor: %f"), Scope.Bottom(Item)), FMath::Abs(Scope.Bottom(Item) - ItemCarryTests::FloorZ) < 2.0);

	Item->OnBeforeSave();
	const FVector Rest = Item->GetActorLocation();
	Item->OnAfterLoad();
	Scope.Tick(1.f);
	TestTrue(TEXT("An item at rest stays where it is"), Rest.Equals(Item->GetActorLocation(), 0.01) && !Item->GetCarryBody());
	return true;
}

CARRY_TEST(FItemCarryNoiseTest, "Noise")
bool FItemCarryNoiseTest::RunTest(const FString& Parameters)
{
	struct FCase { const TCHAR* Name; double Height; double Distance; bool bHeard; };
	const FCase Cases[] = { { TEXT("Dropped from the hand, 5 m away"), 120.0, 500.0, true }, { TEXT("Put down gently"), 25.0, 500.0, false }, { TEXT("Dropped, 13 m away"), 120.0, 1300.0, false } };
	for (const FCase& Case : Cases)
	{
		const ItemCarryTests::FCarryScope Scope;
		Scope.World->CreateAISystem();
		Scope.Player->SetActorLocation(FVector(0, 0, 5000)); // Neither seen nor heard itself.
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(Case.Distance, 0, 0), 0.f);
		Enemy->GetCharacterMovement()->GravityScale = 0.f;
		AEnemyBaseAIController* Brain = Scope.World->SpawnActor<AEnemyBaseAIController>();
		Brain->Possess(Enemy);
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::HearingClue, EEnemyTransitionPriority::Survival);
		Scope.Tick(0.3f);
		AItemPickUp* Item = Scope.SpawnItem(FVector(0, 0, ItemCarryTests::FloorZ + Case.Height));
		UItemCarryBodyComponent* Body = UItemCarryBodyComponent::Start(*Item, FItemCarrySettings(), Scope.Player);
		if (!TestNotNull(TEXT("Body"), Body)) { return false; }
		Body->Release();
		Scope.Tick(1.5f, 0.02f);
		TestEqual(Case.Name, State->GetCurrentState() == EEnemyStateType::Investigate, Case.bHeard);
	}
	return true;
}

CARRY_TEST(FItemCarryAllTest, "EveryPickup")
bool FItemCarryAllTest::RunTest(const FString& Parameters)
{
	TArray<FAssetData> Assets;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.GetAssetsByPath(TEXT("/Game/BORANAGA/Items/ItemPickUp"), Assets);
	Registry.GetAssetsByPath(TEXT("/Game/BORANAGA/Weapons/PickUp"), Assets);
	int32 Count = 0;
	for (const FAssetData& Asset : Assets)
	{
		const FString Path = Asset.GetObjectPathString() + TEXT("_C");
		if (!LoadClass<AItemPickUp>(nullptr, *Path)) { continue; }
		++Count;
		const ItemCarryTests::FCarryScope Scope;
		AItemPickUp* Item = Scope.SpawnItem(FVector(90, 0, ItemCarryTests::FloorZ), *Path);
		const FString Name = Asset.AssetName.ToString();
		if (!TestNotNull(Name, Item)) { continue; }
		Scope.Tick(0.3f);
		if (!TestTrue(Name + TEXT(": grabbed"), Scope.Grab(Item))) { continue; }
		Scope.Look(FVector(1, 0, 0), 0.8f);
		TestTrue(Name + TEXT(": lifted"), Scope.Interaction->GetCarriedPickup() == Item && (Scope.Middle(Item) - Scope.Eye()).Size2D() > 50.0 && FMath::Abs(Scope.Middle(Item).Z - Scope.Eye().Z) < 10.0);
		Scope.Interaction->StopCarrying();
		Scope.Look(FVector(-1, 0, 0), 4.f);
		TestTrue(FString::Printf(TEXT("%s: rests on the floor: %f"), *Name, Scope.Bottom(Item) - ItemCarryTests::FloorZ),
			!Item->GetCarryBody() && Scope.Bottom(Item) > ItemCarryTests::FloorZ - 3.0 && Scope.Bottom(Item) < ItemCarryTests::FloorZ + 3.0);
	}
	TestTrue(FString::Printf(TEXT("Pickups checked: %d"), Count), Count >= 20);
	return true;
}

namespace ItemCarryTests
{
	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	AWeapon* Weapon() { return Cast<AWeapon>(Player()->GetInventorySystemComponent()->GetCurrentItem()); }
	int32 Ammo() { return Weapon() ? Weapon()->GetLeftAmmoInCurrentMag() : -1; }
	void Key(const FKey& Which, bool bDown) { Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); }

	template <typename T>
	T* FindWidget()
	{
		for (TObjectIterator<T> It; It; ++It) { if (It->IsInViewport() && It->GetWorld() == Controller()->GetWorld()) { return *It; } }
		return nullptr;
	}
	bool IsDotVisible() { const UControlPanelAimWidget* Dot = FindWidget<UControlPanelAimWidget>(); return Dot && Dot->IsVisible(); }
	bool IsCrosshairShown() { const UWeaponAimUIWidget* Aim = FindWidget<UWeaponAimUIWidget>(); return Aim && Aim->IsVisible() && Aim->GetRenderOpacity() > 0.f; }

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	AItemPickUp* SpawnInView(const TCHAR* Path)
	{
		FVector Location;
		FRotator Rotation;
		Controller()->GetPlayerViewPoint(Location, Rotation);
		AItemPickUp* Item = Controller()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(LoadClass<AItemPickUp>(nullptr, Path), Location, FRotator::ZeroRotator, true);
		if (Item) { Item->AddActorWorldOffset(Location + Rotation.Vector() * 90.0 - FCarryScope::Middle(Item)); }
		return Item;
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FItemCarryClickTest, ThrowableTests::FTestBase, "FPS.ItemCarryRuntime.DragDoesNotFire",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FItemCarryClickTest::RunTest(const FString& Parameters)
{
	using namespace ItemCarryTests;
	const TSharedRef<TWeakObjectPtr<AItemPickUp>> Item = MakeShared<TWeakObjectPtr<AItemPickUp>>();
	const TSharedRef<int32> Before = MakeShared<int32>(0);

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("No player")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(1.f));
	Step([this]
	{
		AItemPickUp* PickUp = SpawnInView(Rifle);
		TestTrue(TEXT("Rifle stored"), PickUp && Player()->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored);
		if (PickUp) { PickUp->DeactivateItemPickUp(); }
	}, 4.f);

	Step([this, Before] { TestNotNull(TEXT("Rifle in hand"), Weapon()); TestTrue(TEXT("Crosshair"), IsCrosshairShown()); *Before = Ammo(); Key(EKeys::LeftMouseButton, true); });
	Step([] { Key(EKeys::LeftMouseButton, false); }, 0.6f);
	Step([this, Before] { TestTrue(TEXT("Fires without an item"), Ammo() < *Before); });

	Step([Item] { *Item = SpawnInView(Bandage); }, 0.5f);
	Step([this, Item, Before]
	{
		TestTrue(TEXT("Aimed at"), Item->IsValid() && Player()->GetInteractionComponent()->GetAimedPickup() == Item->Get());
		TestTrue(TEXT("Dot shown"), IsDotVisible());
		TestFalse(TEXT("Crosshair hidden"), IsCrosshairShown());
		*Before = Ammo();
		Key(EKeys::LeftMouseButton, true);
	});
	Step([this, Item]
	{
		TestTrue(TEXT("Dragged with the mouse"), Player()->GetInteractionComponent()->GetCarriedPickup() == Item->Get());
		TestTrue(TEXT("Dot shown while dragging"), IsDotVisible());
		TestFalse(TEXT("Crosshair hidden while dragging"), IsCrosshairShown());
		Player()->AddControllerYawInput(8.f);
	}, 0.6f);
	Step([this, Before]
	{
		TestEqual(TEXT("Did not fire"), Ammo(), *Before);
		Key(EKeys::LeftMouseButton, false);
	}, 0.1f);
	Step([this] { TestNull(TEXT("Let go with the button"), Player()->GetInteractionComponent()->GetCarriedPickup()); }, 2.5f);
	Step([this, Item, Before]
	{
		TestTrue(TEXT("At rest"), Item->IsValid() && !(*Item)->GetCarryBody());
		if (Item->IsValid()) { (*Item)->DeactivateItemPickUp(); }
		TestEqual(TEXT("Still did not fire"), Ammo(), *Before);
	}, 0.5f);
	Step([this] { TestFalse(TEXT("Dot hidden"), IsDotVisible()); TestTrue(TEXT("Crosshair back"), IsCrosshairShown()); Key(EKeys::LeftMouseButton, true); });
	Step([] { Key(EKeys::LeftMouseButton, false); }, 0.6f);
	Step([this, Before] { TestTrue(TEXT("Fires again"), Ammo() < *Before); });

	// Another fire key does not fire on an item either. No sprint while dragging.
	Step([this] { TestTrue(TEXT("Fire key changed"), UGameSettingsSubsystem::AssignKey(LocalPlayer(), TEXT("Fire"), EKeys::ThumbMouseButton)); });
	Step([Before] { *Before = Ammo(); Key(EKeys::ThumbMouseButton, true); });
	Step([] { Key(EKeys::ThumbMouseButton, false); }, 0.6f);
	Step([this, Item, Before] { TestTrue(TEXT("The new key fires"), Ammo() < *Before); *Item = SpawnInView(Bandage); }, 0.5f);
	Step([Before] { *Before = Ammo(); Key(EKeys::ThumbMouseButton, true); });
	Step([] { Key(EKeys::ThumbMouseButton, false); }, 0.6f);
	Step([this, Before] { TestEqual(TEXT("Not on an item"), Ammo(), *Before); Key(EKeys::LeftMouseButton, true); });
	Step([] { Key(EKeys::LeftShift, true); });
	Step([this, Item]
	{
		TestTrue(TEXT("Dragged"), Player()->GetInteractionComponent()->GetCarriedPickup() == Item->Get());
		TestFalse(TEXT("No sprint while dragging"), Player()->GetPlayerMovementComponent()->IsShiftPressed());
		Key(EKeys::LeftShift, false);
		Key(EKeys::LeftMouseButton, false);
	});
	Step([] { UGameSettingsSubsystem::ResetKeys(LocalPlayer()); });
	return true;
}

#endif
