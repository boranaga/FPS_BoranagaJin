// FPS.WeaponAttachment.Move* and .Drop*: temporary world.
// FPS.WeaponAttachmentRuntime.*: real mouse drags in the inventory. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<folder> -ExecCmds="Automation RunTests FPS.WeaponAttachmentRuntime; Quit" [-AttachmentShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponLightAttachmentItem.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "Tests/AutomationCommon.h"
#include "UI/WeaponAttachmentSlotWidget.h"
#include "UI/WeaponInventorySlotWidget.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace AttachmentMoveTests
{
	// Test files share unity blobs, so these names must be unique in the module.
	using EMountSlot = EWeaponAttachmentSlot;

	const TCHAR* MoveRiflePath = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
	const TCHAR* MovePistolPath = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C");
	const TCHAR* MoveShotgunPath = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
	const TCHAR* MoveLightPath = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_WeaponLight.BP_PickUp_WeaponLight_C");
	const TCHAR* MoveSuppressorPath = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Suppressor.BP_PickUp_Suppressor_C");
	const FName PrimaryName = TEXT("PrimaryWeaponInventory");
	const FName SecondaryName = TEXT("SecondaryWeaponInventory");

	// Game code logs errors in its normal flow, so only the checks decide.
	class FMoveTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	bool StorePickup(ACharacterPlayer* Player, const TCHAR* Path)
	{
		AItemPickUp* PickUp = Player->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, Path), Player->GetActorLocation(), FRotator::ZeroRotator, true);
		return PickUp && Player->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored;
	}

	template <typename T>
	const T& ReadProperty(const UInventorySystemComponent* Inventory, const TCHAR* Name)
	{
		return *FindFProperty<FProperty>(UInventorySystemComponent::StaticClass(), Name)->ContainerPtrToValuePtr<T>(Inventory);
	}

	/** Bag index of the first attachment for the slot. None = first empty index. */
	int32 FindBagIndex(const UInventorySystemComponent* Inventory, EMountSlot Slot)
	{
		return ReadProperty<TArray<FInventorySlot>>(Inventory, TEXT("ItemInventory")).IndexOfByPredicate([Slot](const FInventorySlot& Entry)
		{
			if (Slot == EMountSlot::None) return Entry.IsEmpty();
			const AWeaponAttachmentItem* Item = Cast<AWeaponAttachmentItem>(Entry.GetItem());
			return Item && Item->GetAttachmentSlotType() == Slot;
		});
	}

	bool AttachFromBag(UInventorySystemComponent* Inventory, FName WeaponInventory, int32 Index, EMountSlot Slot)
	{
		return Inventory->TryTransferWeaponAttachment(WeaponInventory, Index, Slot, FindBagIndex(Inventory, Slot), true);
	}

	/** The pickup dropped with the saved state of an attachment for the slot. */
	AItemPickUp* FindDroppedPickup(UWorld* World, EMountSlot Slot)
	{
		for (TActorIterator<AItemPickUp> It(World); It; ++It)
		{
			const UClass* ItemClass = It->GetItemClass();
			const AWeaponAttachmentItem* Item = ItemClass ? Cast<AWeaponAttachmentItem>(ItemClass->GetDefaultObject()) : nullptr;
			if (Item && Item->GetAttachmentSlotType() == Slot && It->HasDroppedItemState() && !It->IsHidden()) return *It;
		}
		return nullptr;
	}

	/** A possessed player with a rifle (primary 0), a shotgun (primary 1) and a pistol (secondary 0). */
	struct FMoveTestScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		UInventorySystemComponent* Inventory = nullptr;
		AWeapon* Rifle = nullptr;
		AWeapon* Shotgun = nullptr;
		AWeapon* Pistol = nullptr;

		FMoveTestScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
			APlayerController* Controller = World->SpawnActor<APlayerController>();
			if (!Player || !Controller) return;
			Controller->SetAsLocalPlayerController();
			Controller->Possess(Player);
			Inventory = Player->GetInventorySystemComponent();
			for (const TCHAR* Path : { MoveRiflePath, MoveShotgunPath, MovePistolPath }) StorePickup(Player, Path);
			Rifle = GetGun(TEXT("PrimaryWeaponInventory"), 0);
			Shotgun = GetGun(TEXT("PrimaryWeaponInventory"), 1);
			Pistol = GetGun(TEXT("SecondaryWeaponInventory"), 0);
			for (int32 Frame = 0; Frame < 20; ++Frame)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		}

		~FMoveTestScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		AWeapon* GetGun(const TCHAR* Property, int32 Index) const
		{
			const TArray<FInventorySlot>& Slots = ReadProperty<TArray<FInventorySlot>>(Inventory, Property);
			return Slots.IsValidIndex(Index) ? Cast<AWeapon>(Slots[Index].GetItem()) : nullptr;
		}

		bool IsReady() const { return Inventory && Rifle && Shotgun && Pistol; }
	};
}

#define ATTACHMENT_MOVE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, AttachmentMoveTests::FMoveTestBase, "FPS.WeaponAttachment." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

ATTACHMENT_MOVE_TEST(FAttachmentMoveTest, "MoveToEmptySlot")
bool FAttachmentMoveTest::RunTest(const FString& Parameters)
{
	using namespace AttachmentMoveTests;
	FMoveTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	for (const TCHAR* Path : { MoveLightPath, MoveSuppressorPath }) TestTrue(TEXT("Stored"), StorePickup(Scope.Player, Path));
	TestTrue(TEXT("Light on the rifle"), AttachFromBag(Scope.Inventory, PrimaryName, 0, EMountSlot::Light));
	TestTrue(TEXT("Suppressor on the rifle"), AttachFromBag(Scope.Inventory, PrimaryName, 0, EMountSlot::Muzzle));
	AWeaponAttachmentItem* Suppressor = Scope.Rifle->GetMountedAttachment(EMountSlot::Muzzle);
	AWeaponLightAttachmentItem* Light = Cast<AWeaponLightAttachmentItem>(Scope.Rifle->GetMountedAttachment(EMountSlot::Light));
	if (!TestTrue(TEXT("Mounted"), Suppressor && Light)) return false;

	// Refused moves change nothing, not even the light.
	Light->ToggleLight();
	const bool bLit = Light->IsLightOn();
	TestTrue(TEXT("Lit"), bLit);
	UInventorySystemComponent* Inventory = Scope.Inventory;
	TestFalse(TEXT("Shotgun has no muzzle slot"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, PrimaryName, 1, EMountSlot::Muzzle));
	TestFalse(TEXT("Pistol has no light slot"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Light, SecondaryName, 0, EMountSlot::Light));
	TestFalse(TEXT("Different slots"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, PrimaryName, 1, EMountSlot::Light));
	TestFalse(TEXT("Same gun"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Light, PrimaryName, 0, EMountSlot::Light));
	TestFalse(TEXT("Nothing mounted"), Inventory->TryMoveWeaponAttachment(SecondaryName, 0, EMountSlot::Muzzle, PrimaryName, 0, EMountSlot::Muzzle));
	TestFalse(TEXT("No such gun"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, SecondaryName, 5, EMountSlot::Muzzle));
	TestFalse(TEXT("The bag is not a gun"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, TEXT("ItemInventory"), 0, EMountSlot::Muzzle));
	TestTrue(TEXT("Both still on the rifle"), Scope.Rifle->GetMountedAttachment(EMountSlot::Muzzle) == Suppressor &&
		Scope.Rifle->GetMountedAttachment(EMountSlot::Light) == Light && Light->IsLightOn());

	// A full bag does not matter.
	while (FindBagIndex(Inventory, EMountSlot::None) != INDEX_NONE)
		if (!StorePickup(Scope.Player, MoveSuppressorPath)) break;
	TestEqual(TEXT("Bag is full"), FindBagIndex(Inventory, EMountSlot::None), static_cast<int32>(INDEX_NONE));
	TestTrue(TEXT("Suppressor to the pistol"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, SecondaryName, 0, EMountSlot::Muzzle));
	TestTrue(TEXT("Light to the shotgun"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Light, PrimaryName, 1, EMountSlot::Light));
	TestNull(TEXT("Rifle muzzle is empty"), Scope.Rifle->GetMountedAttachment(EMountSlot::Muzzle));
	TestNull(TEXT("Rifle light is empty"), Scope.Rifle->GetMountedAttachment(EMountSlot::Light));
	TestTrue(TEXT("On the pistol"), Scope.Pistol->GetMountedAttachment(EMountSlot::Muzzle) == Suppressor && Suppressor->GetMountedWeapon() == Scope.Pistol);
	TestTrue(TEXT("On the shotgun"), Scope.Shotgun->GetMountedAttachment(EMountSlot::Light) == Light && Light->GetMountedWeapon() == Scope.Shotgun);
	TestTrue(TEXT("Attached to the shotgun mesh"), Light->GetAttachParentActor() == Scope.Shotgun);
	TestFalse(TEXT("The light went out"), Light->IsLightOn());
	return true;
}

ATTACHMENT_MOVE_TEST(FAttachmentSwapTest, "MoveSwaps")
bool FAttachmentSwapTest::RunTest(const FString& Parameters)
{
	using namespace AttachmentMoveTests;
	FMoveTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	for (const auto& [WeaponInventory, Index] : { TPair<FName, int32>(PrimaryName, 0), TPair<FName, int32>(PrimaryName, 1) })
	{
		TestTrue(TEXT("Stored"), StorePickup(Scope.Player, MoveLightPath));
		TestTrue(TEXT("Attached"), AttachFromBag(Scope.Inventory, WeaponInventory, Index, EMountSlot::Light));
	}
	AWeaponAttachmentItem* First = Scope.Rifle->GetMountedAttachment(EMountSlot::Light);
	AWeaponAttachmentItem* Second = Scope.Shotgun->GetMountedAttachment(EMountSlot::Light);
	if (!TestTrue(TEXT("Two lights"), First && Second && First != Second)) return false;

	TestTrue(TEXT("Swapped"), Scope.Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Light, PrimaryName, 1, EMountSlot::Light));
	TestTrue(TEXT("First on the shotgun"), Scope.Shotgun->GetMountedAttachment(EMountSlot::Light) == First && First->GetMountedWeapon() == Scope.Shotgun);
	TestTrue(TEXT("Second on the rifle"), Scope.Rifle->GetMountedAttachment(EMountSlot::Light) == Second && Second->GetMountedWeapon() == Scope.Rifle);
	TestEqual(TEXT("None in the bag"), FindBagIndex(Scope.Inventory, EMountSlot::Light), static_cast<int32>(INDEX_NONE));
	return true;
}

ATTACHMENT_MOVE_TEST(FAttachmentCarriedLightTest, "MoveTurnsCarriedLightOff")
bool FAttachmentCarriedLightTest::RunTest(const FString& Parameters)
{
	using namespace AttachmentMoveTests;
	FMoveTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	TestTrue(TEXT("Stored"), StorePickup(Scope.Player, MoveLightPath));
	TestTrue(TEXT("Attached"), AttachFromBag(Scope.Inventory, PrimaryName, 0, EMountSlot::Light));
	AWeaponLightAttachmentItem* Light = Cast<AWeaponLightAttachmentItem>(Scope.Rifle->GetMountedAttachment(EMountSlot::Light));
	if (!TestNotNull(TEXT("Light"), Light)) return false;
	Light->SetCarrier(Scope.Player->GetCameraComponent()); // As on a ladder.
	if (!Light->IsLightOn()) Light->ToggleLight();
	TestTrue(TEXT("Shines from the camera"), Light->IsLightOn());
	TestTrue(TEXT("Moved"), Scope.Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Light, PrimaryName, 1, EMountSlot::Light));
	TestFalse(TEXT("Out"), Light->IsLightOn());
	Light->SetCarrier(nullptr);
	TestFalse(TEXT("Still out after the ladder"), Light->IsLightOn());
	return true;
}

ATTACHMENT_MOVE_TEST(FAttachmentDropTest, "DropFromWeapon")
bool FAttachmentDropTest::RunTest(const FString& Parameters)
{
	using namespace AttachmentMoveTests;
	FMoveTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	for (const TCHAR* Path : { MoveLightPath, MoveSuppressorPath }) TestTrue(TEXT("Stored"), StorePickup(Scope.Player, Path));
	TestTrue(TEXT("Light on the rifle"), AttachFromBag(Scope.Inventory, PrimaryName, 0, EMountSlot::Light));
	TestTrue(TEXT("Suppressor on the rifle"), AttachFromBag(Scope.Inventory, PrimaryName, 0, EMountSlot::Muzzle));
	AWeaponLightAttachmentItem* Light = Cast<AWeaponLightAttachmentItem>(Scope.Rifle->GetMountedAttachment(EMountSlot::Light));
	if (!TestNotNull(TEXT("Light"), Light)) return false;
	Light->ToggleLight();
	const FGuid LightID = Light->GetInstanceID();

	// Refused drops change nothing, not even the light.
	UInventorySystemComponent* Inventory = Scope.Inventory;
	TestFalse(TEXT("Nothing on the pistol"), Inventory->TryDropWeaponAttachment(SecondaryName, 0, EMountSlot::Muzzle));
	TestFalse(TEXT("No such gun"), Inventory->TryDropWeaponAttachment(PrimaryName, 9, EMountSlot::Light));
	TestFalse(TEXT("The bag is not a gun"), Inventory->TryDropWeaponAttachment(TEXT("ItemInventory"), 0, EMountSlot::Light));
	// Without an ID it cannot be saved into a pickup.
	FName& ItemID = *FindFProperty<FNameProperty>(AItem::StaticClass(), TEXT("ItemID"))->ContainerPtrToValuePtr<FName>(Light);
	const FName OriginalID = ItemID;
	ItemID = NAME_None;
	TestFalse(TEXT("No pickup can be made"), Inventory->TryDropWeaponAttachment(PrimaryName, 0, EMountSlot::Light));
	ItemID = OriginalID;
	TestTrue(TEXT("Still mounted and lit"), Scope.Rifle->GetMountedAttachment(EMountSlot::Light) == Light && Light->IsLightOn());
	TestNull(TEXT("Nothing on the floor"), FindDroppedPickup(Scope.World, EMountSlot::Light));

	// A full bag does not matter.
	while (FindBagIndex(Inventory, EMountSlot::None) != INDEX_NONE)
		if (!StorePickup(Scope.Player, MoveSuppressorPath)) break;
	TestEqual(TEXT("Bag is full"), FindBagIndex(Inventory, EMountSlot::None), static_cast<int32>(INDEX_NONE));
	const TWeakObjectPtr<AWeaponLightAttachmentItem> Dropped = Light;
	TestTrue(TEXT("Light dropped"), Inventory->TryDropWeaponAttachment(PrimaryName, 0, EMountSlot::Light));
	TestTrue(TEXT("Its light is out"), !Dropped.IsValid() || !Dropped->IsLightOn());
	TestNull(TEXT("Off the rifle"), Scope.Rifle->GetMountedAttachment(EMountSlot::Light));
	TestNotNull(TEXT("The suppressor stays"), Scope.Rifle->GetMountedAttachment(EMountSlot::Muzzle));
	TestFalse(TEXT("Only once"), Inventory->TryDropWeaponAttachment(PrimaryName, 0, EMountSlot::Light));

	AItemPickUp* Pickup = FindDroppedPickup(Scope.World, EMountSlot::Light);
	if (!TestNotNull(TEXT("Pickup on the floor"), Pickup)) return false;
	TestTrue(TEXT("Near the player"), FVector::Dist2D(Pickup->GetActorLocation(), Scope.Player->GetActorLocation()) < 150.0);

	// Picked up again it is the same item and goes back on.
	TestTrue(TEXT("Room in the bag"), Inventory->TryMoveWeaponAttachment(PrimaryName, 0, EMountSlot::Muzzle, SecondaryName, 0, EMountSlot::Muzzle));
	Inventory->DropItemInventorySlot(TEXT("ItemInventory"), FindBagIndex(Inventory, EMountSlot::Muzzle));
	TestTrue(TEXT("Picked up"), Inventory->TryStorePickup(Pickup) == EPickupResult::Stored);
	TestTrue(TEXT("Attached again"), AttachFromBag(Inventory, PrimaryName, 0, EMountSlot::Light));
	const AWeaponAttachmentItem* Again = Scope.Rifle->GetMountedAttachment(EMountSlot::Light);
	TestTrue(TEXT("Same item"), Again && Again->GetInstanceID() == LightID);
	return true;
}

#undef ATTACHMENT_MOVE_TEST

namespace AttachmentMoveTests
{
	ULocalPlayer* GetLocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }

	ACharacterPlayer* GetGamePlayer()
	{
		APlayerController* Controller = GetLocalPlayer() ? GetLocalPlayer()->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	}

	UPlayerUISubsystem* GetPlayerUI() { return GetLocalPlayer()->GetSubsystem<UPlayerUISubsystem>(); }

	AWeapon* GetPlayerGun(const TCHAR* Property, int32 Index)
	{
		return Cast<AWeapon>(ReadProperty<TArray<FInventorySlot>>(GetGamePlayer()->GetInventorySystemComponent(), Property)[Index].GetItem());
	}
	AWeapon* GetRifle() { return GetPlayerGun(TEXT("PrimaryWeaponInventory"), 0); }
	AWeapon* GetShotgun() { return GetPlayerGun(TEXT("PrimaryWeaponInventory"), 1); }
	AWeapon* GetPistol() { return GetPlayerGun(TEXT("SecondaryWeaponInventory"), 0); }

	/** The box on screen for this slot of this gun. */
	UWeaponAttachmentSlotWidget* FindBox(const AWeapon* Gun, EMountSlot Slot)
	{
		for (TObjectIterator<UWeaponAttachmentSlotWidget> It; It; ++It)
		{
			const UWeaponInventorySlotWidget* WeaponSlot = It->GetTypedOuter<UWeaponInventorySlotWidget>();
			if (It->GetSlotType() == Slot && It->IsVisible() && WeaponSlot && WeaponSlot->GetDisplayedWeapon() == Gun &&
				It->GetCachedGeometry().GetLocalSize().X > 1.0) return *It;
		}
		return nullptr;
	}

	/** Screen position inside a widget, 0..1 from its top left corner. */
	FVector2D GetPointOn(const UWidget* Widget, const FVector2D& Fraction = FVector2D(0.5))
	{
		const FGeometry& Geometry = Widget->GetCachedGeometry();
		return FVector2D(Geometry.LocalToAbsolute(FVector2D(Geometry.GetLocalSize()) * Fraction));
	}

	/** Press, move and release, through Slate like a real mouse. */
	bool DragBoxTo(const AWeapon* FromGun, EMountSlot FromSlot, const FVector2D& End)
	{
		const UWeaponAttachmentSlotWidget* From = FindBox(FromGun, FromSlot);
		if (!From) return false;
		const FVector2D Start = GetPointOn(From);
		FSlateApplication& Slate = FSlateApplication::Get();
		const TSet<FKey> Pressed = { EKeys::LeftMouseButton };
		const auto MakeEvent = [&](const FVector2D& Position, const FVector2D& Last, const TSet<FKey>& Buttons, const FKey& Button)
		{
			return FPointerEvent(FSlateApplication::CursorPointerIndex, Position, Last, Buttons, Button, 0.f, FModifierKeysState());
		};
		Slate.ProcessMouseMoveEvent(MakeEvent(Start, Start, {}, EKeys::Invalid));
		Slate.ProcessMouseButtonDownEvent(nullptr, MakeEvent(Start, Start, Pressed, EKeys::LeftMouseButton));
		FVector2D Last = Start;
		for (int32 Index = 1; Index <= 10; ++Index)
		{
			const FVector2D Position = FMath::Lerp(Start, End, Index / 10.0);
			Slate.ProcessMouseMoveEvent(MakeEvent(Position, Last, Pressed, EKeys::Invalid));
			Last = Position;
		}
		const bool bDragging = Slate.IsDragDropping();
		Slate.ProcessMouseButtonUpEvent(MakeEvent(End, End, {}, EKeys::LeftMouseButton));
		return bDragging;
	}

	bool DragBox(const AWeapon* FromGun, EMountSlot FromSlot, const AWeapon* ToGun, EMountSlot ToSlot)
	{
		const UWeaponAttachmentSlotWidget* To = FindBox(ToGun, ToSlot);
		return To && DragBoxTo(FromGun, FromSlot, GetPointOn(To));
	}

	void MoveShot(const TCHAR* Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("AttachmentShots="), Folder)) FScreenshotRequest::RequestScreenshot(Folder / Name, true, false);
	}

	void MoveStep(TFunction<void()> Action, float Wait = 0.5f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FAttachmentDragTest, AttachmentMoveTests::FMoveTestBase, "FPS.WeaponAttachmentRuntime.Drag",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FAttachmentDragTest::RunTest(const FString& Parameters)
{
	using namespace AttachmentMoveTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetGamePlayer() != nullptr && GetGamePlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	MoveStep([this]
	{
		for (const TCHAR* Path : { MoveRiflePath, MoveShotgunPath, MovePistolPath, MoveLightPath, MoveSuppressorPath })
			TestTrue(FString::Printf(TEXT("Stored %s"), Path), StorePickup(GetGamePlayer(), Path));
		UInventorySystemComponent* Inventory = GetGamePlayer()->GetInventorySystemComponent();
		TestTrue(TEXT("Light"), AttachFromBag(Inventory, PrimaryName, 0, EMountSlot::Light));
		TestTrue(TEXT("Suppressor"), AttachFromBag(Inventory, PrimaryName, 0, EMountSlot::Muzzle));
	}, 3.f);
	MoveStep([this] { GetPlayerUI()->OpenInventory(); TestTrue(TEXT("Open"), GetPlayerUI()->IsInventoryOpen()); }, 1.f);
	MoveStep([] { MoveShot(TEXT("1_before.png")); });
	MoveStep([this]
	{
		TestTrue(TEXT("Dragged to the wrong slot"), DragBox(GetRifle(), EMountSlot::Muzzle, GetShotgun(), EMountSlot::Light));
		TestNotNull(TEXT("Stays on the rifle"), GetRifle()->GetMountedAttachment(EMountSlot::Muzzle));
		TestNull(TEXT("Not on the shotgun"), GetShotgun()->GetMountedAttachment(EMountSlot::Light));
	});
	MoveStep([this]
	{
		TestTrue(TEXT("Suppressor dragged"), DragBox(GetRifle(), EMountSlot::Muzzle, GetPistol(), EMountSlot::Muzzle));
		TestNotNull(TEXT("On the pistol"), GetPistol()->GetMountedAttachment(EMountSlot::Muzzle));
		TestNull(TEXT("Off the rifle"), GetRifle()->GetMountedAttachment(EMountSlot::Muzzle));
	});
	MoveStep([this]
	{
		TestTrue(TEXT("Light dragged"), DragBox(GetRifle(), EMountSlot::Light, GetShotgun(), EMountSlot::Light));
		TestNotNull(TEXT("On the shotgun"), GetShotgun()->GetMountedAttachment(EMountSlot::Light));
	});
	MoveStep([] { MoveShot(TEXT("2_after.png")); });
	MoveStep([this]
	{
		TestTrue(TEXT("Dragged back"), DragBox(GetPistol(), EMountSlot::Muzzle, GetRifle(), EMountSlot::Muzzle));
		TestNotNull(TEXT("On the rifle again"), GetRifle()->GetMountedAttachment(EMountSlot::Muzzle));
	});
	// Both muzzles filled: the two suppressors change places.
	const TSharedRef<TArray<TWeakObjectPtr<AWeaponAttachmentItem>>> Pair = MakeShared<TArray<TWeakObjectPtr<AWeaponAttachmentItem>>>();
	MoveStep([this, Pair]
	{
		TestTrue(TEXT("Second suppressor"), StorePickup(GetGamePlayer(), MoveSuppressorPath));
		TestTrue(TEXT("On the pistol"), AttachFromBag(GetGamePlayer()->GetInventorySystemComponent(), SecondaryName, 0, EMountSlot::Muzzle));
		*Pair = { GetRifle()->GetMountedAttachment(EMountSlot::Muzzle), GetPistol()->GetMountedAttachment(EMountSlot::Muzzle) };
	});
	MoveStep([this, Pair]
	{
		TestTrue(TEXT("Dragged onto a filled slot"), DragBox(GetRifle(), EMountSlot::Muzzle, GetPistol(), EMountSlot::Muzzle));
		TestTrue(TEXT("Changed places"), (*Pair)[0].IsValid() && (*Pair)[1].IsValid() &&
			GetPistol()->GetMountedAttachment(EMountSlot::Muzzle) == (*Pair)[0].Get() && GetRifle()->GetMountedAttachment(EMountSlot::Muzzle) == (*Pair)[1].Get());
	});
	MoveStep([this]
	{
		UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetPlayerUI()->GetUIWidget(EUIType::Inventory));
		TestTrue(TEXT("Dragged to an empty part of the panel"), DragBoxTo(GetShotgun(), EMountSlot::Light, GetPointOn(Display->GetPrimaryWeaponInventoryUIWidget(), FVector2D(0.5, 0.9))));
		TestNotNull(TEXT("Stays on the shotgun"), GetShotgun()->GetMountedAttachment(EMountSlot::Light));
		TestNull(TEXT("Nothing dropped"), FindDroppedPickup(GetGamePlayer()->GetWorld(), EMountSlot::Light));
	});
	MoveStep([this]
	{
		const UWidget* Display = GetPlayerUI()->GetUIWidget(EUIType::Inventory);
		TestTrue(TEXT("Dragged out"), DragBoxTo(GetShotgun(), EMountSlot::Light, GetPointOn(Display, FVector2D(0.92, 0.2))));
		TestNull(TEXT("Off the shotgun"), GetShotgun()->GetMountedAttachment(EMountSlot::Light));
		TestNotNull(TEXT("Light on the floor"), FindDroppedPickup(GetGamePlayer()->GetWorld(), EMountSlot::Light));
		TestTrue(TEXT("Suppressor dragged out"), DragBoxTo(GetPistol(), EMountSlot::Muzzle, GetPointOn(Display, FVector2D(0.92, 0.2))));
		TestNull(TEXT("Off the pistol"), GetPistol()->GetMountedAttachment(EMountSlot::Muzzle));
		TestNotNull(TEXT("Suppressor on the floor"), FindDroppedPickup(GetGamePlayer()->GetWorld(), EMountSlot::Muzzle));
	});
	MoveStep([] { MoveShot(TEXT("3_dropped.png")); });
	MoveStep([]
	{
		GetPlayerUI()->CloseInventory();
		APlayerController* Controller = GetLocalPlayer()->GetPlayerController(nullptr);
		Controller->SetControlRotation(FRotator(-50.0, Controller->GetControlRotation().Yaw, 0.0));
	}, 1.f);
	MoveStep([] { MoveShot(TEXT("4_floor.png")); });
	return true;
}

#endif
