#include "Characters/Player/CharacterPlayer.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "Animation/AnimInstance.h"
#include "Components/SpotLightComponent.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Misc/AutomationTest.h"
#include "ObjectPoolSubsystem.h"
#include "Objects/ExitDoor.h"
#include "SaveSystem/SaveDataTypes.h"
#include "UI/InventorySlotWidget.h"
#include "UI/ItemActionWidget.h"
#include "UI/ItemToolWidget.h"
#include "UI/PickupNoticeWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace InventorySystemTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const TCHAR* Player = TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C");
	const TCHAR* Flashlight = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C");
	const TCHAR* Battery = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Battery.BP_PickUp_Battery_C");
	const TCHAR* ExitBattery = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_ExitDoorBattery.BP_PickUp_ExitDoorBattery_C");
	const TCHAR* Pistol = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C");
	const TCHAR* Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
	const TCHAR* Shotgun = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
	const TCHAR* RocketLauncher = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_RocketLauncher.BP_PickUp_RocketLauncher_C");
	const TCHAR* Grenade = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C");
	const TCHAR* SmokeGrenade = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_SmokeGrenade.BP_PickUp_SmokeGrenade_C");
	const TCHAR* Chip = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Chip.BP_PickUp_Chip_C");

	// 게임 코드가 정상 흐름에서도 Error 로그를 남기므로 로그 대신 검사 결과로만 판정한다.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
	};

	// 컨트롤러 없이 실제 Blueprint 캐릭터와 픽업을 쓰는 임시 게임 월드
	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Character = nullptr;
		UInventorySystemComponent* Inventory = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			// 게임 모드가 없으므로 액터의 BeginPlay를 직접 시작한다.
			World->GetWorldSettings()->NotifyBeginPlay();
			Character = SpawnPlayer();
			Inventory = Character ? Character->GetInventorySystemComponent() : nullptr;
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		ACharacterPlayer* SpawnPlayer() const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr, Player), FTransform::Identity, Params);
		}

		AItemPickUp* SpawnPickUp(const TCHAR* Path) const
		{
			UClass* Class = LoadClass<AItemPickUp>(nullptr, Path);
			return Class ? World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(Class, FVector::ZeroVector, FRotator::ZeroRotator, true) : nullptr;
		}

		bool PickUp(const TCHAR* Path) const
		{
			AItemPickUp* PickUp = SpawnPickUp(Path);
			return PickUp && Inventory->TryStorePickup(PickUp) == EPickupResult::Stored;
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.05f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		}

		void Drop(const TCHAR* InventoryName, int32 Index) const
		{
			Character->OnInventorySlotDropRequestedDelegate.Broadcast(InventoryName, Index);
		}

		AItemPickUp* FindDroppedPickUp() const
		{
			for (TActorIterator<AItemPickUp> It(World); It; ++It)
				if (It->IsActiveInPool() && It->HasDroppedItemState()) return *It;
			return nullptr;
		}

		void SpawnBox(const FVector& Center, const FVector& Size) const
		{
			AStaticMeshActor* Box = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), FTransform(FRotator::ZeroRotator, Center, Size / 100.f));
			Box->SetMobility(EComponentMobility::Movable); // Static components refuse a mesh change at runtime.
			Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Box->FinishSpawning(FTransform(FRotator::ZeroRotator, Center, Size / 100.f));
		}

		AFlashlightItem* GetFlashlight() const { return Inventory->GetCurrFlashLightItem(); }

		int32 CountWeapons() const
		{
			int32 Count = 0;
			for (TActorIterator<AWeapon> It(World); It; ++It) ++Count;
			return Count;
		}
	};
}

#define INVENTORY_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, InventorySystemTests::FTestBase, "FPS.Inventory." Name, InventorySystemTests::Flags)

INVENTORY_TEST(FInventoryFlashlightUseTest, "FlashlightUseKeepsItem")
bool FInventoryFlashlightUseTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestTrue(TEXT("Equipped"), Light && Light->IsEquipped())) return false;
	Scope.Character->OnInventorySlotUseRequestedDelegate.Broadcast(TEXT("ItemInventory"), 0);
	TestTrue(TEXT("Turned on"), Light->IsFlashlightOn());
	TestTrue(TEXT("Still owned"), Scope.Inventory->OwnsInventoryItem(Light));
	return true;
}

INVENTORY_TEST(FInventoryFlashlightSaveTest, "FlashlightStateSurvivesSave")
bool FInventoryFlashlightSaveTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	Scope.GetFlashlight()->ReplaceBatteryByCharge(40.f);
	Scope.GetFlashlight()->BreakFlashlight();

	FPlayerSaveData Data;
	Scope.Character->WritePlayerSaveData(Data);
	TestEqual(TEXT("Selected slot saved"), Data.EquippedQuickSlotIndex, 4);

	ACharacterPlayer* Loaded = Scope.SpawnPlayer();
	Loaded->LoadPlayerSaveData(Data);
	const AFlashlightItem* Light = Loaded->GetInventorySystemComponent()->GetCurrFlashLightItem();
	if (!TestNotNull(TEXT("Restored flashlight"), Light)) return false;
	TestEqual(TEXT("Battery"), Light->GetCurrentBatteryCharge(), 40.f);
	TestTrue(TEXT("Broken"), Light->IsBroken());
	TestTrue(TEXT("Held"), Loaded->GetInventorySystemComponent()->GetCurrentItem() == Light);
	return true;
}

INVENTORY_TEST(FInventoryFlashlightDepletionTest, "FlashlightDepletionUpdatesIcon")
bool FInventoryFlashlightDepletionTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestTrue(TEXT("Equipped"), Light && Light->IsEquipped())) return false;

	int32 Notifications = 0;
	Scope.Inventory->OnItemDepletionChanged.AddLambda([&Notifications](const TArray<FInventorySlot>&) { ++Notifications; });
	// The real slot widget: the flashlight has no ItemDataTable of its own, so the slot looks its icon up in DT_Item.
	UClass* SlotClass = LoadClass<UInventorySlotWidget>(nullptr, TEXT("/Game/BORANAGA/UI/WBP_InventorySlot.WBP_InventorySlot_C"));
	UInventorySlotWidget* SlotWidget = SlotClass ? CreateWidget<UInventorySlotWidget>(Scope.World, SlotClass) : nullptr;
	if (!TestNotNull(TEXT("Slot widget"), SlotWidget)) return false;
	UTexture2D* NormalIcon = SlotWidget->ResolveItemIcon(*Light);
	TestNotNull(TEXT("Normal icon"), NormalIcon);

	Light->ReplaceBatteryByCharge(50.f);
	TestEqual(TEXT("Swap between charged batteries is silent"), Notifications, 0);
	Light->ReplaceBatteryByCharge(21.f);
	Light->TurnOnFlashlight();
	Scope.Tick(1.5f);
	TestTrue(TEXT("Low"), Light->IsRunningLow() && !Light->IsDepleted() && Light->IsFlashlightOn());
	TestEqual(TEXT("Notified once on low battery"), Notifications, 1);
	UTexture2D* LowIcon = SlotWidget->ResolveItemIcon(*Light);
	TestTrue(TEXT("Low icon"), LowIcon && LowIcon != NormalIcon);

	Light->ReplaceBatteryByCharge(1.f);
	TestEqual(TEXT("Still low is silent"), Notifications, 1);
	Scope.Tick(5.f);
	TestTrue(TEXT("Depleted"), Light->IsDepleted() && !Light->IsRunningLow());
	TestFalse(TEXT("Turned off"), Light->IsFlashlightOn());
	TestEqual(TEXT("Notified once on depletion"), Notifications, 2);
	UTexture2D* DepletedIcon = SlotWidget->ResolveItemIcon(*Light);
	TestTrue(TEXT("Depleted icon"), DepletedIcon && DepletedIcon != NormalIcon && DepletedIcon != LowIcon);

	Light->ReplaceBatteryByCharge(50.f);
	TestFalse(TEXT("Usable again"), Light->IsDepleted());
	TestEqual(TEXT("Notified on battery replacement"), Notifications, 3);
	TestTrue(TEXT("Normal icon again"), SlotWidget->ResolveItemIcon(*Light) == NormalIcon);
	return true;
}

INVENTORY_TEST(FInventoryQuickSlotRestoreTest, "QuickSlotSurvivesSave")
bool FInventoryQuickSlotRestoreTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle))) return false;
	if (!TestTrue(TEXT("Shotgun"), Scope.PickUp(InventorySystemTests::Shotgun))) return false;
	Scope.Tick(3.f);
	Scope.Character->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("PrimaryWeaponInventory"), 0);
	TestTrue(TEXT("Selected"), Scope.Inventory->SelectQuickSlot(1));
	Scope.Tick(3.f);
	const AItem* Held = Scope.Inventory->GetCurrentItem();
	if (!TestNotNull(TEXT("Held"), Held)) return false;

	FPlayerSaveData Data;
	Scope.Character->WritePlayerSaveData(Data);
	ACharacterPlayer* Loaded = Scope.SpawnPlayer();
	Loaded->LoadPlayerSaveData(Data);
	UInventorySystemComponent* Inventory = Loaded->GetInventorySystemComponent();
	TestEqual(TEXT("Selected slot"), Inventory->GetCurrentQuickSlotIndex(), 1);
	if (TestNotNull(TEXT("Restored held item"), Inventory->GetCurrentItem()))
		TestEqual(TEXT("Same weapon"), Inventory->GetCurrentItem()->GetItemName(), Held->GetItemName());

	// 퀵슬롯 정보가 없는 이전 세이브는 자동 등록 결과로 읽는다.
	Data.bHasQuickSlotData = false;
	Data.QuickSlots.Reset();
	Data.EquippedQuickSlotIndex = 0;
	ACharacterPlayer* Legacy = Scope.SpawnPlayer();
	Legacy->LoadPlayerSaveData(Data);
	TestEqual(TEXT("Legacy slot"), Legacy->GetInventorySystemComponent()->GetCurrentQuickSlotIndex(), 0);
	TestNotNull(TEXT("Legacy held item"), Legacy->GetInventorySystemComponent()->GetCurrentItem());
	return true;
}

INVENTORY_TEST(FInventoryBatteryReplaceTest, "FlashlightBatteryReplacement")
bool FInventoryBatteryReplaceTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestNotNull(TEXT("Flashlight"), Light)) return false;
	TestFalse(TEXT("No spare battery"), Light->HasSpareBattery());
	for (int32 Count = 0; Count < 2; ++Count) TestTrue(TEXT("Battery"), Scope.PickUp(InventorySystemTests::Battery));

	const auto CountBatteries = [&]()
	{
		int32 Count = 0;
		for (const FInventorySlot& Slot : *Scope.Inventory->GetInventoryConst(EInventoryName::Item))
			if (Slot.ItemName == EItemName::ItemName_Battery) Count += Slot.GetStackItemNum();
		return Count;
	};
	bool bSucceeded = false;
	Scope.Inventory->OnInventoryOperationResolved.AddLambda([&bSucceeded](bool bResult) { bSucceeded = bResult; });
	const auto Replace = [&](int32 SlotIndex)
	{
		bSucceeded = false;
		Scope.Character->OnInventoryBatteryReplaceRequestedDelegate.Broadcast(TEXT("ItemInventory"), SlotIndex);
		return bSucceeded;
	};

	TestTrue(TEXT("Two in one stack"), CountBatteries() == 2 && Light->HasSpareBattery());
	TestFalse(TEXT("Full flashlight takes none"), Replace(0));
	TestFalse(TEXT("The battery slot is no flashlight"), Replace(1));
	TestEqual(TEXT("None used"), CountBatteries(), 2);

	Light->ReplaceBatteryByCharge(10.f);
	TestTrue(TEXT("Low battery replaced"), Replace(0));
	TestEqual(TEXT("Full again"), Light->GetBatteryPercent(), 1.f);
	TestEqual(TEXT("One used, one left"), CountBatteries(), 1);
	TestTrue(TEXT("The rest of the stack is still usable"), Light->HasSpareBattery());

	Light->ReplaceBatteryByCharge(1.f);
	Scope.Tick(3.f);
	Light->TurnOnFlashlight();
	Scope.Tick(3.f);
	TestTrue(TEXT("Depleted"), Light->IsDepleted());
	TestTrue(TEXT("Empty battery replaced"), Replace(0));
	TestTrue(TEXT("Last one used"), Light->GetBatteryPercent() == 1.f && CountBatteries() == 0 && !Light->HasSpareBattery());

	Light->ReplaceBatteryByCharge(10.f);
	TestFalse(TEXT("Nothing left to use"), Replace(0));
	TestEqual(TEXT("Charge unchanged"), Light->GetCurrentBatteryCharge(), 10.f);
	return true;
}

// The flashlight battery and the battery an exit needs are different items.
INVENTORY_TEST(FInventoryExitBatteryTest, "ExitBatteryIsSeparate")
bool FInventoryExitBatteryTest::RunTest(const FString& Parameters)
{
	const FName ExitID(TEXT("ExitDoor_Battery"));
	const FName LightID(TEXT("Battery"));

	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestNotNull(TEXT("Flashlight"), Light)) return false;
	Light->ReplaceBatteryByCharge(10.f);
	const auto Replace = [&]()
	{
		Scope.Character->OnInventoryBatteryReplaceRequestedDelegate.Broadcast(TEXT("ItemInventory"), 0);
		return Light->GetBatteryPercent() == 1.f;
	};

	TestTrue(TEXT("Exit battery"), Scope.PickUp(InventorySystemTests::ExitBattery));
	TestTrue(TEXT("Only counts for the exit"), Scope.Inventory->GetItemNumByID(ExitID) == 1 && Scope.Inventory->GetItemNumByID(LightID) == 0);
	TestFalse(TEXT("The flashlight cannot use it"), Light->HasSpareBattery() || Replace());

	TestTrue(TEXT("Flashlight battery"), Scope.PickUp(InventorySystemTests::Battery));
	TestTrue(TEXT("Separate stacks"), Scope.Inventory->GetItemNumByID(ExitID) == 1 && Scope.Inventory->GetItemNumByID(LightID) == 1);
	TestTrue(TEXT("The flashlight uses its own"), Light->HasSpareBattery() && Replace());
	TestTrue(TEXT("Exit battery kept"), Scope.Inventory->GetItemNumByID(ExitID) == 1 && Scope.Inventory->GetItemNumByID(LightID) == 0);

	// Every item an exit asks for must exist, or the exit can never open.
	TSet<FName> ItemIDs;
	for (const TCHAR* Name : { TEXT("BP_KeyCardItem"), TEXT("BP_ExitDoorBatteryItem"), TEXT("BP_FuseItem"), TEXT("BP_ChipItem") })
	{
		const UClass* Class = LoadClass<AItem>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Items/%s.%s_C"), Name, Name));
		if (TestNotNull(Name, Class)) ItemIDs.Add(Class->GetDefaultObject<AItem>()->GetItemID());
	}
	for (int32 Number = 1; Number <= 4; ++Number)
	{
		const FString Name = FString::Printf(TEXT("BP_ExitDoor_%d"), Number);
		const UClass* Class = LoadClass<AExitDoor>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Objects/ExitDoor/%s.%s_C"), *Name, *Name));
		if (!TestNotNull(*Name, Class)) continue;
		const FArrayProperty* SlotsProperty = FindFProperty<FArrayProperty>(Class, TEXT("RequiredSlots"));
		const FMapProperty* IconsProperty = FindFProperty<FMapProperty>(Class, TEXT("ItemIcons"));
		if (!TestTrue(TEXT("Properties"), SlotsProperty && IconsProperty)) continue;
		const auto& Slots = *SlotsProperty->ContainerPtrToValuePtr<TArray<FExitRequirementSlot>>(Class->GetDefaultObject());
		const auto& Icons = *IconsProperty->ContainerPtrToValuePtr<TMap<FName, TObjectPtr<UTexture2D>>>(Class->GetDefaultObject());
		TestEqual(*Name, Slots.Num(), 3);
		for (const FExitRequirementSlot& Slot : Slots)
		{
			const FString What = Name + TEXT(" ") + Slot.ItemID.ToString();
			TestTrue(*What, ItemIDs.Contains(Slot.ItemID));
			TestTrue(*(What + TEXT(" icon")), Icons.FindRef(Slot.ItemID) != nullptr);
		}
	}
	return true;
}

INVENTORY_TEST(FInventoryBatteryDrainTest, "FlashlightBatteryDrain")
bool FInventoryBatteryDrainTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestTrue(TEXT("Equipped"), Light && Light->IsEquipped())) return false;

	const float Before = Light->GetCurrentBatteryCharge();
	for (int32 Count = 0; Count < 10; ++Count)
	{
		Light->TurnOnFlashlight();
		Scope.Tick(0.5f);
		Light->TurnOffFlashlight();
		Scope.Tick(0.5f);
	}
	const float Used = Before - Light->GetCurrentBatteryCharge();
	TestTrue(FString::Printf(TEXT("5 s of light in short bursts: used %.0f"), Used), FMath::Abs(Used - 5.f) <= 1.f);

	// A larger battery set in the Blueprint starts full.
	FFloatProperty* Max = FindFProperty<FFloatProperty>(AFlashlightItem::StaticClass(), TEXT("MaxBatteryCharge"));
	AFlashlightItem* Large = Scope.World->SpawnActorDeferred<AFlashlightItem>(Light->GetClass(), FTransform::Identity);
	if (!TestNotNull(TEXT("Large"), Large)) return false;
	Max->SetPropertyValue_InContainer(Large, 200.f);
	Large->FinishSpawning(FTransform::Identity);
	TestTrue(TEXT("Starts full"), Large->GetCurrentBatteryCharge() == 200.f);
	return true;
}

INVENTORY_TEST(FInventoryLowBatteryFlickerTest, "FlashlightLowBatteryFlicker")
bool FInventoryLowBatteryFlickerTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	if (!TestTrue(TEXT("Picked up"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestTrue(TEXT("Equipped"), Light && Light->IsEquipped())) return false;
	const USpotLightComponent* Spot = Light->FindComponentByClass<USpotLightComponent>();

	int32 Flickers = 0;
	const auto CountDarkFrames = [&](float Seconds)
	{
		int32 Dark = 0;
		int32 LitInARow = 100;
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			Scope.Tick(0.05f);
			if (Spot->IsVisible()) { ++LitInARow; continue; }
			++Dark;
			if (LitInARow > 20) ++Flickers; // More than 1 s of steady light before it.
			LitInARow = 0;
		}
		return Dark;
	};

	Light->TurnOnFlashlight();
	TestEqual(TEXT("Steady with a full battery"), CountDarkFrames(20.f), 0);
	Light->ReplaceBatteryByCharge(20.f);
	const int32 Dark = CountDarkFrames(18.f);
	TestTrue(FString::Printf(TEXT("Short flickers with long pauses: %d in 18 s, %d of 360 frames dark"), Flickers, Dark), Flickers >= 1 && Flickers <= 5 && Dark < 72);
	TestTrue(TEXT("Still switched on"), Light->IsFlashlightOn() && !Light->IsBroken());

	Light->ReplaceBatteryByCharge(100.f);
	TestTrue(TEXT("Lit at once"), Spot->IsVisible());
	TestEqual(TEXT("Steady with a new battery"), CountDarkFrames(20.f), 0);

	Light->ReplaceBatteryByCharge(20.f);
	Light->TurnOffFlashlight();
	Scope.Tick(10.f);
	TestFalse(TEXT("No flicker while switched off"), Spot->IsVisible());
	return true;
}

INVENTORY_TEST(FInventoryBatteryButtonTest, "FlashlightBatteryButton")
bool FInventoryBatteryButtonTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UClass* ToolClass = LoadClass<UItemToolWidget>(nullptr, TEXT("/Game/BORANAGA/UI/WBP_ItemTool.WBP_ItemTool_C"));
	UItemToolWidget* Tool = ToolClass ? CreateWidget<UItemToolWidget>(Scope.World, ToolClass) : nullptr;
	if (!TestTrue(TEXT("Tool with a battery button"), Tool && Tool->ItemAction_ReplaceBattery)) return false;
	const TSharedRef<SWidget> Slate = Tool->TakeWidget();
	int32 Requests = 0;
	Tool->OnReplaceBatteryRequested.AddLambda([&Requests]() { ++Requests; });

	TestFalse(TEXT("Hidden by default"), Tool->ItemAction_ReplaceBattery->IsVisible());
	Tool->ForceLayoutPrepass();
	const double Height = Tool->GetToolDesiredSize().Y;
	Tool->SetReplaceBatteryAction(true, false);
	TestTrue(TEXT("Shown but disabled without a battery"), Tool->ItemAction_ReplaceBattery->IsVisible() && !Tool->ItemAction_ReplaceBattery->GetIsEnabled());
	Tool->ForceLayoutPrepass();
	TestTrue(TEXT("The tool grows"), Tool->GetToolDesiredSize().Y > Height);
	Tool->SetReplaceBatteryAction(true, true);
	TestTrue(TEXT("Enabled"), Tool->ItemAction_ReplaceBattery->GetIsEnabled());
	Tool->ItemAction_ReplaceBattery->OnItemActionClicked.Broadcast();
	TestEqual(TEXT("One request per click"), Requests, 1);
	return true;
}

INVENTORY_TEST(FInventoryItemToolNameTest, "ItemToolShowsItemName")
bool FInventoryItemToolNameTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UClass* ToolClass = LoadClass<UItemToolWidget>(nullptr, TEXT("/Game/BORANAGA/UI/WBP_ItemTool.WBP_ItemTool_C"));
	UItemToolWidget* Tool = ToolClass ? CreateWidget<UItemToolWidget>(Scope.World, ToolClass) : nullptr;
	if (!TestTrue(TEXT("Tool with a name text"), Tool && Tool->TxtItemName)) return false;
	const TSharedRef<SWidget> Slate = Tool->TakeWidget();

	const TPair<const TCHAR*, const TCHAR*> Expected[] =
	{
		{ TEXT("BP_GasMaskItem"), TEXT("Gas Mask") },
		{ TEXT("BP_FlashlightItem"), TEXT("FlashLight") },
		{ TEXT("BP_RedDotSightItem"), TEXT("Red Dot Sight") },
		{ TEXT("BP_WeaponSuppressorAttachmentItem"), TEXT("Suppressor") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Entry : Expected)
	{
		const UClass* ItemClass = LoadClass<AItem>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Items/%s.%s_C"), Entry.Key, Entry.Key));
		if (!TestNotNull(Entry.Key, ItemClass)) continue;
		Tool->SetItemName(ItemClass->GetDefaultObject<AItem>()->GetItemDisplayName());
		TestEqual(Entry.Key, Tool->TxtItemName->GetText().ToString(), FString(Entry.Value));
		Tool->ForceLayoutPrepass();
		TestTrue(TEXT("Name fits in the tool"), Tool->TxtItemName->GetDesiredSize().X > 0.f && Tool->TxtItemName->GetDesiredSize().X <= Tool->GetToolDesiredSize().X);
		AddInfo(FString::Printf(TEXT("%s: text %s, tool %s"), Entry.Value, *Tool->TxtItemName->GetDesiredSize().ToString(), *Tool->GetToolDesiredSize().ToString()));
	}
	return true;
}

INVENTORY_TEST(FInventoryOffHandTest, "OffHandFlashlight")
bool FInventoryOffHandTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	if (!TestTrue(TEXT("Pistol"), Scope.PickUp(InventorySystemTests::Pistol))) return false;
	if (!TestTrue(TEXT("Flashlight"), Scope.PickUp(InventorySystemTests::Flashlight))) return false;
	Scope.Tick(3.f);
	AFlashlightItem* Light = Scope.GetFlashlight();

	if (!TestTrue(TEXT("Off-hand enabled"), Inventory->SelectQuickSlot(4) && Inventory->IsOffHandFlashlightActive())) return false;
	TestTrue(TEXT("Equipping"), Light->IsEquipping());
	Inventory->SelectQuickSlot(4);
	Scope.Tick(3.f);
	TestFalse(TEXT("Cancelled equip stays cancelled"), Light->IsEquipped());

	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Inventory->SelectNextQuickSlot();
	TestFalse(TEXT("Wheel does not toggle the off-hand light"), Inventory->IsOffHandFlashlightActive());
	TestEqual(TEXT("Wheel reaches the primary weapon"), Inventory->GetCurrentQuickSlotIndex(), 0);

	// 장착 도중 버린 손전등은 풀에서 장착이 완료되면 안 된다.
	Scope.Tick(3.f);
	Inventory->SelectQuickSlot(2);
	Scope.Tick(3.f);
	Inventory->SelectQuickSlot(4);
	TestTrue(TEXT("Equipping again"), Light->IsEquipping());
	Scope.Character->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("ItemInventory"), 0);
	Scope.Tick(3.f);
	TestFalse(TEXT("Dropped light is not equipped"), Light->IsEquipped() || Light->IsEquipping());
	return true;
}

INVENTORY_TEST(FInventoryOffHandWeaponTest, "OffHandFlashlightKeepsWeapon")
bool FInventoryOffHandWeaponTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Controller);
	Controller->InputComponent = Input;
	Controller->Possess(Scope.Character);

	TestTrue(TEXT("Pistol"), Scope.PickUp(InventorySystemTests::Pistol));
	TestTrue(TEXT("Flashlight"), Scope.PickUp(InventorySystemTests::Flashlight));
	USkeletalMeshComponent* Arms = Scope.Character->GetArmMesh();
	Arms->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Scope.Tick(3.f);
	AWeapon* Weapon = Inventory->GetHeldWeapon();
	AFlashlightItem* Light = Scope.GetFlashlight();
	if (!TestTrue(TEXT("Pistol in hand"), Weapon && Light)) return false;
	const int32 WeaponBindings = Input->GetActionEventBindings().Num();
	const double HandHeight = Arms->GetSocketLocation(TEXT("hand_r")).Z - Arms->GetComponentLocation().Z;

	const auto HandMoved = [&]() { return FMath::Abs(Arms->GetSocketLocation(TEXT("hand_r")).Z - Arms->GetComponentLocation().Z - HandHeight); };
	const auto HasMontage = [&]() { return Arms->GetAnimInstance()->IsAnyMontagePlaying() || Arms->GetAnimInstance()->GetCurrentActiveMontage() != nullptr; };

	TestTrue(TEXT("Enabled"), Inventory->SelectQuickSlot(4));
	TestEqual(TEXT("Left hand from the start"), Light->GetAttachParentSocketName(), FName(TEXT("hand_l")));
	TestFalse(TEXT("Dark while it is brought out"), Light->IsFlashlightOn());
	TestFalse(TEXT("No arm montage"), HasMontage());
	Scope.Tick(1.f);
	TestTrue(TEXT("Turns on by itself"), Light->IsEquipped() && Light->IsFlashlightOn());
	TestTrue(TEXT("One-handed grip"), Weapon->GetGripMode() == EWeaponGripMode::OneHanded);
	TestFalse(TEXT("The weapon stays the main hand item"), Inventory->IsUsingFlashLight());
	TestEqual(TEXT("The mouse belongs to the weapon"), Input->GetActionEventBindings().Num(), WeaponBindings);
	TestTrue(TEXT("Smaller than in the right hand"), Light->GetActorScale3D().Equals(FVector(0.06), 0.001));
	TestTrue(TEXT("The weapon hand only moves by the Harries offset"), HandMoved() < 5.0);

	const USpotLightComponent* Spot = Light->FindComponentByClass<USpotLightComponent>();
	const FVector Barrel = Weapon->GetWeaponMesh()->GetSocketQuaternion(TEXT("Aim")).GetForwardVector();
	TestTrue(TEXT("The beam follows the weapon"), (Spot->GetForwardVector() | Barrel) > 0.99);

	Controller->UnPossess();
	Controller->Possess(Scope.Character);
	TestEqual(TEXT("Possessing again does not bind the light"), Input->GetActionEventBindings().Num(), WeaponBindings);

	Inventory->ZoomIn(true);
	Scope.Tick(2.f);
	const FTransform Camera = Scope.Character->GetCameraComponent()->GetComponentTransform();
	const FVector Sight = Camera.InverseTransformPosition(Weapon->GetWeaponMesh()->GetSocketLocation(TEXT("Aim")));
	TestTrue(TEXT("ADS aligns the sight"), FMath::Abs(Sight.Y) < 1.0 && FMath::Abs(Sight.Z) < 1.0);
	Inventory->ZoomIn(false);
	Scope.Tick(2.f);

	Light->TurnOffFlashlight();
	Light->ReplaceBatteryByCharge(40.f);
	TestTrue(TEXT("A new battery turns it on"), Light->IsFlashlightOn());

	Inventory->SelectQuickSlot(4);
	TestFalse(TEXT("Off"), Light->IsFlashlightOn());
	Scope.Tick(2.f);
	TestFalse(TEXT("No held unequip montage"), HasMontage());
	TestTrue(TEXT("The weapon hand did not drop"), HandMoved() < 2.0);
	TestNull(TEXT("Detached"), Light->GetAttachParentActor());
	TestFalse(TEXT("Two-handed grip again"), Weapon->GetGripMode() == EWeaponGripMode::OneHanded);

	// 총을 버리면 손전등은 주 손에 들리고 마우스 입력을 다시 쓴다.
	Scope.Drop(TEXT("SecondaryWeaponInventory"), 0);
	Scope.Tick(3.f);
	const int32 EmptyHandBindings = Input->GetActionEventBindings().Num();
	Inventory->SelectQuickSlot(4);
	Scope.Tick(3.f);
	TestTrue(TEXT("Main hand flashlight"), Inventory->IsUsingFlashLight() && Light->IsEquipped());
	TestTrue(TEXT("Full size again"), Light->GetActorScale3D().Equals(FVector(0.1), 0.001));
	TestFalse(TEXT("Main hand light starts dark"), Light->IsFlashlightOn());
	TestTrue(TEXT("Mouse input bound"), Input->GetActionEventBindings().Num() > EmptyHandBindings);
	return true;
}

INVENTORY_TEST(FInventoryFullWeaponSlotTest, "FullWeaponSlotsSpawnNothing")
bool FInventoryFullWeaponSlotTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Shotgun"), Scope.PickUp(InventorySystemTests::Shotgun));
	AItemPickUp* Third = Scope.SpawnPickUp(InventorySystemTests::RocketLauncher);
	const int32 Before = Scope.CountWeapons();
	TestTrue(TEXT("Rejected with a reason"), Scope.Inventory->TryStorePickup(Third) == EPickupResult::WeaponSlotsFull);
	TestEqual(TEXT("No extra weapon actor"), Scope.CountWeapons(), Before);
	return true;
}

INVENTORY_TEST(FInventoryLastInputTest, "LastSwitchInputWins")
bool FInventoryLastInputTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Shotgun"), Scope.PickUp(InventorySystemTests::Shotgun));
	TestTrue(TEXT("Pistol"), Scope.PickUp(InventorySystemTests::Pistol));
	Scope.Tick(3.f);

	const auto Verify = [&](const TCHAR* What, int32 ExpectedSlot)
	{
		Scope.Tick(5.f);
		TestEqual(What, Inventory->GetCurrentQuickSlotIndex(), ExpectedSlot);
		TestTrue(What, Inventory->GetCurrentItem() == Inventory->GetQuickSlotInventory()[ExpectedSlot].GetItem());
		TestTrue(What, Inventory->GetCurrWeaponStateType() == EWeaponStateType::WeaponStateType_Idle);
	};

	// 내리는 도중 원래 무기를 다시 선택
	Inventory->SelectQuickSlot(1);
	Scope.Tick(0.2f);
	Inventory->SelectQuickSlot(0);
	Verify(TEXT("Back to the original weapon"), 0);

	// 내리는 도중 세 번째 무기를 선택
	Inventory->SelectQuickSlot(1);
	Scope.Tick(0.2f);
	Inventory->SelectQuickSlot(2);
	Verify(TEXT("Redirected to the third weapon"), 2);

	// 새 무기를 드는 도중 다른 무기를 선택
	Inventory->SelectQuickSlot(0);
	for (int32 Step = 0; Step < 200 && Inventory->GetCurrentItem() != Inventory->GetQuickSlotInventory()[0].GetItem(); ++Step) Scope.Tick(0.05f);
	TestTrue(TEXT("Still equipping"), Inventory->GetCurrWeaponStateType() == EWeaponStateType::WeaponStateType_Switching);
	TestTrue(TEXT("Accepted while equipping"), Inventory->SelectQuickSlot(1));
	Verify(TEXT("Interrupted equip"), 1);
	return true;
}

INVENTORY_TEST(FInventorySpawnQuantityTest, "SpawnQuantityBecomesReserveAmmo")
bool FInventorySpawnQuantityTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;

	// 배치된 총은 무기 기본 탄약을 유지한다.
	TestTrue(TEXT("Placed"), Scope.PickUp(InventorySystemTests::Rifle));
	const AWeapon* Placed = Cast<AWeapon>(Scope.Inventory->GetCurrentItem());
	if (!TestNotNull(TEXT("Placed rifle"), Placed)) return false;
	TestNotEqual(TEXT("Placed gun keeps its default ammo"), Placed->GetTotalAmmo(), 37);

	InventorySystemTests::FScope Spawned;
	AItemPickUp* PickUp = Spawned.SpawnPickUp(InventorySystemTests::Rifle);
	PickUp->ApplySpawnQuantity(37);
	TestTrue(TEXT("Spawned"), Spawned.Inventory->TryStorePickup(PickUp) == EPickupResult::Stored);
	const AWeapon* Weapon = Cast<AWeapon>(Spawned.Inventory->GetCurrentItem());
	if (!TestNotNull(TEXT("Spawned rifle"), Weapon)) return false;
	TestEqual(TEXT("Reserve ammo"), Weapon->GetTotalAmmo(), 37);
	TestEqual(TEXT("Magazine is unchanged"), Weapon->GetLeftAmmoInCurrentMag(), Placed->GetLeftAmmoInCurrentMag());
	return true;
}

INVENTORY_TEST(FInventoryAmmoRecoveryTest, "DroppedGunAmmoRecovery")
bool FInventoryAmmoRecoveryTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	const auto DropRifle = [&]() -> AItemPickUp*
	{
		Scope.Character->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("PrimaryWeaponInventory"), 0);
		for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It)
			if (It->IsActiveInPool() && It->HasDroppedItemState()) return *It;
		return nullptr;
	};

	TestTrue(TEXT("First rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Scope.Tick(3.f);
	AWeapon* First = Cast<AWeapon>(Inventory->GetCurrentItem());
	if (!TestNotNull(TEXT("First weapon"), First)) return false;
	First->SetAmmo(30, 5);
	AItemPickUp* Dropped = DropRifle();
	if (!TestNotNull(TEXT("Dropped rifle"), Dropped)) return false;
	TestEqual(TEXT("Recoverable ammo"), Dropped->GetRecoverableAmmo(), 35);

	TestTrue(TEXT("Second rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Scope.Tick(3.f);
	AWeapon* Second = Cast<AWeapon>(Inventory->GetCurrentItem());
	if (!TestNotNull(TEXT("Second weapon"), Second)) return false;

	// 최대치까지 20발만 들어가고 나머지는 바닥의 총에 남는다.
	Second->SetAmmo(Second->GetMaxTotalAmmo() - 20, 1);
	TestTrue(TEXT("Recovered"), Inventory->TryStorePickup(Dropped) == EPickupResult::AmmoRecovered);
	TestEqual(TEXT("Filled to the maximum"), Second->GetTotalAmmo(), Second->GetMaxTotalAmmo());
	TestEqual(TEXT("Remaining ammo"), Dropped->GetRecoverableAmmo(), 15);
	TestTrue(TEXT("Gun stays in the world"), Dropped->IsActiveInPool());
	TestTrue(TEXT("Full"), Inventory->TryStorePickup(Dropped) == EPickupResult::AmmoFull);

	Second->SetAmmo(0, 1);
	TestTrue(TEXT("Recovered the rest"), Inventory->TryStorePickup(Dropped) == EPickupResult::AmmoRecovered);
	TestEqual(TEXT("Rest added"), Second->GetTotalAmmo(), 15);
	TestTrue(TEXT("Nothing left"), Inventory->TryStorePickup(Dropped) == EPickupResult::AlreadyOwnedWeapon);

	// 같은 총이 없으면 탄약을 뺀 상태 그대로 주울 수 있다.
	AItemPickUp* Empty = Dropped;
	Scope.Character->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("PrimaryWeaponInventory"), 0);
	TestTrue(TEXT("Empty gun picked up"), Inventory->TryStorePickup(Empty) == EPickupResult::Stored);
	const AWeapon* Emptied = Cast<AWeapon>(Inventory->GetQuickSlotInventory()[0].GetItem());
	if (!TestNotNull(TEXT("Emptied weapon"), Emptied)) return false;
	TestEqual(TEXT("No duplicated reserve"), Emptied->GetTotalAmmo(), 0);
	TestEqual(TEXT("No duplicated magazine"), Emptied->GetLeftAmmoInCurrentMag(), 0);
	return true;
}

INVENTORY_TEST(FInventoryPickupNoticeTest, "PickupNoticeWidget")
bool FInventoryPickupNoticeTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UPickupNoticeWidget* Widget = CreateWidget<UPickupNoticeWidget>(Scope.World, UPickupNoticeWidget::StaticClass());
	if (!TestNotNull(TEXT("Widget"), Widget)) return false;
	TestTrue(TEXT("Layout built in C++"), Widget->WidgetTree && Widget->WidgetTree->RootWidget);
	Widget->ShowNotice(FText::FromString(TEXT("테스트")), 1.f);
	TestTrue(TEXT("Visible"), Widget->GetVisibility() == ESlateVisibility::HitTestInvisible);
	Scope.Tick(1.5f);
	TestTrue(TEXT("Hidden after the duration"), Widget->GetVisibility() == ESlateVisibility::Collapsed);
	return true;
}

INVENTORY_TEST(FInventoryMissingIDTest, "PickupWithoutItemIDIsRejected")
bool FInventoryMissingIDTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	AItemPickUp* PickUp = Scope.SpawnPickUp(InventorySystemTests::Rifle);
	if (!TestNotNull(TEXT("Pickup"), PickUp)) return false;

	// ItemID를 지정하지 않은 아이템을 흉내 낸 뒤 원래 값으로 되돌린다.
	AItem* Defaults = PickUp->GetItemClass().GetDefaultObject();
	const FNameProperty* Property = FindFProperty<FNameProperty>(AItem::StaticClass(), TEXT("ItemID"));
	if (!TestNotNull(TEXT("ItemID property"), Property)) return false;
	const FName Original = Property->GetPropertyValue_InContainer(Defaults);
	Property->SetPropertyValue_InContainer(Defaults, NAME_None);
	const EPickupResult Result = Scope.Inventory->TryStorePickup(PickUp);
	Property->SetPropertyValue_InContainer(Defaults, Original);

	TestTrue(TEXT("Rejected"), Result == EPickupResult::Failed);
	TestEqual(TEXT("No weapon actor"), Scope.CountWeapons(), 0);
	TestTrue(TEXT("Accepted with an ID"), Scope.Inventory->TryStorePickup(PickUp) == EPickupResult::Stored);
	return true;
}

INVENTORY_TEST(FInventoryDropNextItemTest, "DroppingNextItemReequipsOriginal")
bool FInventoryDropNextItemTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Grenade"), Scope.PickUp(InventorySystemTests::Grenade));
	Scope.Tick(3.f);
	Inventory->SelectQuickSlot(0);
	Scope.Tick(5.f);
	const AWeapon* Rifle = Inventory->GetHeldWeapon();
	if (!TestNotNull(TEXT("Rifle held"), Rifle)) return false;

	TestTrue(TEXT("Switching to the grenade"), Inventory->SelectQuickSlot(3));
	Scope.Tick(0.2f);
	Scope.Drop(TEXT("ThrowableWeaponInventory"), 0);
	TestNull(TEXT("Grenade dropped"), Inventory->GetQuickSlotInventory()[3].GetItem());
	Scope.Tick(5.f);
	TestTrue(TEXT("Rifle held again"), Inventory->GetHeldWeapon() == Rifle);
	TestEqual(TEXT("Rifle slot selected"), Inventory->GetCurrentQuickSlotIndex(), 0);
	TestTrue(TEXT("Rifle ready"), Inventory->GetCurrWeaponStateType() == EWeaponStateType::WeaponStateType_Idle);
	return true;
}

INVENTORY_TEST(FInventoryThrowBlockTest, "ThrowBlocksSwitching")
bool FInventoryThrowBlockTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Grenade"), Scope.PickUp(InventorySystemTests::Grenade));
	Scope.Tick(3.f);
	Inventory->SelectQuickSlot(3);
	Scope.Tick(5.f);
	AThrowableWeapon* Grenade = Cast<AThrowableWeapon>(Inventory->GetCurrentItem());
	if (!TestNotNull(TEXT("Grenade held"), Grenade)) return false;
	TestNull(TEXT("No held gun"), Inventory->GetHeldWeapon());
	TestTrue(TEXT("The last gun is not reported as held"), Inventory->GetCurrWeaponStateType() == EWeaponStateType::WeaponStateType_None);

	Grenade->SetState(EThrowableWeaponStateType::Firing);
	TestTrue(TEXT("Busy"), Grenade->IsBusy());
	TestFalse(TEXT("Switch refused"), Inventory->SelectQuickSlot(0));
	Scope.Drop(TEXT("ThrowableWeaponInventory"), 0);
	TestTrue(TEXT("Not dropped"), Inventory->OwnsInventoryItem(Grenade));

	Grenade->SetState(EThrowableWeaponStateType::Idle);
	TestTrue(TEXT("Switch accepted"), Inventory->SelectQuickSlot(0));
	Scope.Tick(5.f);
	TestNotNull(TEXT("Gun held"), Inventory->GetHeldWeapon());
	return true;
}

INVENTORY_TEST(FInventoryRuntimeCleanupTest, "RuntimeItemsDoNotAccumulate")
bool FInventoryRuntimeCleanupTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	AItemPickUp* PickUp = Scope.SpawnPickUp(InventorySystemTests::Rifle);
	for (int32 Count = 0; Count < 3; ++Count)
	{
		if (!TestTrue(TEXT("Picked up"), PickUp && Scope.Inventory->TryStorePickup(PickUp) == EPickupResult::Stored)) return false;
		PickUp->DeactivateItemPickUp();
		TestFalse(TEXT("Taken pickup removed"), IsValid(PickUp));
		Scope.Tick(3.f);
		TestEqual(TEXT("One weapon"), Scope.CountWeapons(), 1);
		Scope.Drop(TEXT("PrimaryWeaponInventory"), 0);
		TestEqual(TEXT("Dropped weapon removed"), Scope.CountWeapons(), 0);
		PickUp = Scope.FindDroppedPickUp();
	}

	// 레벨에 배치된 픽업은 저장해야 하므로 남아 있어야 한다.
	AItemPickUp* Placed = Scope.SpawnPickUp(InventorySystemTests::Pistol);
	Placed->SetRuntimeSpawned(false);
	Placed->DeactivateItemPickUp();
	TestTrue(TEXT("Placed pickup stays in the pool"), IsValid(Placed) && !Placed->IsActiveInPool());
	return true;
}

INVENTORY_TEST(FInventoryStackSettingTest, "StackingFollowsItemSetting")
bool FInventoryStackSettingTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	TestTrue(TEXT("First chip"), Scope.PickUp(InventorySystemTests::Chip));
	TestTrue(TEXT("Second chip"), Scope.PickUp(InventorySystemTests::Chip));
	const TArray<FInventorySlot>& Slots = *Scope.Inventory->GetInventoryConst(EInventoryName::Item);
	TestEqual(TEXT("Stacked"), Slots[0].GetStackItemNum(), 2);
	TestTrue(TEXT("One slot"), Slots[1].IsEmpty());
	return true;
}

INVENTORY_TEST(FInventoryDropLocationTest, "DropStaysInFrontOfWall")
bool FInventoryDropLocationTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Scope.Tick(3.f);

	// 60cm 앞에 얇은 벽, 200cm 아래에 바닥
	const FVector Origin = Scope.Character->GetActorLocation();
	const FVector Forward = Scope.Character->GetActorForwardVector();
	Scope.SpawnBox(Origin + Forward * 65.f, FVector(10.f, 1000.f, 1000.f));
	Scope.SpawnBox(Origin - FVector(0.f, 0.f, 205.f), FVector(1000.f, 1000.f, 10.f));
	Scope.Drop(TEXT("PrimaryWeaponInventory"), 0);
	const AItemPickUp* Dropped = Scope.FindDroppedPickUp();
	if (!TestNotNull(TEXT("Dropped"), Dropped)) return false;
	const FVector Offset = Dropped->GetActorLocation() - Origin;
	TestTrue(TEXT("In front of the wall"), FVector::DotProduct(Offset, Forward) < 60.f);
	TestEqual(TEXT("On the floor"), Offset.Z, -200., 1.);
	return true;
}

INVENTORY_TEST(FInventoryDropOverlapTest, "DroppedItemsDoNotOverlap")
bool FInventoryDropOverlapTest::RunTest(const FString& Parameters)
{
	// 0: 넓은 바닥, 1: 돌아서며 버리기, 2: 양쪽 벽 사이가 140cm인 복도
	for (int32 Case = 0; Case < 3; ++Case)
	{
		InventorySystemTests::FScope Scope;
		if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
		const FVector Origin = Scope.Character->GetActorLocation();
		Scope.SpawnBox(Origin - FVector(0.f, 0.f, 105.f), FVector(2000.f, 2000.f, 10.f));
		if (Case == 2)
		{
			Scope.SpawnBox(Origin + FVector(0.f, 75.f, 0.f), FVector(1000.f, 10.f, 200.f));
			Scope.SpawnBox(Origin - FVector(0.f, 75.f, 0.f), FVector(1000.f, 10.f, 200.f));
		}

		TArray<AItemPickUp*> Dropped;
		const auto DropNew = [&](const TCHAR* Path, const TCHAR* Bag)
		{
			if (Case == 1) Scope.Character->SetActorRotation(FRotator(0.f, Dropped.Num() * 25.f, 0.f));
			TestTrue(TEXT("Picked up"), Scope.PickUp(Path));
			Scope.Tick(3.f);
			Scope.Drop(Bag, 0);
			int32 Count = 0;
			for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It)
			{
				if (!It->IsActiveInPool() || !It->HasDroppedItemState()) continue;
				++Count;
				Dropped.AddUnique(*It);
			}
			TestEqual(TEXT("One more on the floor"), Count, Dropped.Num());
		};
		for (int32 Round = 0; Round < 2; ++Round)
		{
			DropNew(InventorySystemTests::Rifle, TEXT("PrimaryWeaponInventory"));
			DropNew(InventorySystemTests::Pistol, TEXT("SecondaryWeaponInventory"));
			DropNew(InventorySystemTests::Chip, TEXT("ItemInventory"));
			DropNew(InventorySystemTests::Battery, TEXT("ItemInventory"));
		}
		TestEqual(TEXT("Everything dropped"), Dropped.Num(), 8);

		for (int32 A = 0; A < Dropped.Num(); ++A)
		{
			const FVector Location = Dropped[A]->GetActorLocation();
			const FString Name = FString::Printf(TEXT("Case %d, item %d %s at %s"), Case, A, *Dropped[A]->GetName(), *(Location - Origin).ToString());
			AddInfo(Name);
			TestTrue(Name + TEXT(": close to the player"), FVector::Dist2D(Location, Origin) < 151.0);
			TestEqual(Name + TEXT(": on the floor"), Location.Z - Origin.Z, -100.0, 1.0);
			const FBox Box = Dropped[A]->GetItemBox().TransformBy(FTransform(Dropped[A]->GetActorQuat(), Location));
			if (Case == 2) TestTrue(Name + TEXT(": between the walls"), Box.Min.Y > Origin.Y - 70.5 && Box.Max.Y < Origin.Y + 70.5);
			for (int32 B = A + 1; B < Dropped.Num(); ++B)
			{
				TestFalse(Name + TEXT(" overlaps ") + Dropped[B]->GetName(), Dropped[A]->WouldOverlapPickup(Location, *Dropped[B]));
				// 돌아서지 않았으면 모두 축에 나란하므로 따로 계산한 상자로도 확인한다.
				const FBox Other = Dropped[B]->GetItemBox().TransformBy(FTransform(Dropped[B]->GetActorQuat(), Dropped[B]->GetActorLocation()));
				if (Case != 1) TestFalse(Name + TEXT(" box overlaps ") + Dropped[B]->GetName(), Box.IntersectXY(Other));
			}
		}
	}
	return true;
}

INVENTORY_TEST(FInventoryRemainingThrowableTest, "RemainingThrowableIsRegistered")
bool FInventoryRemainingThrowableTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Scope.Tick(3.f);
	TestTrue(TEXT("Grenade"), Scope.PickUp(InventorySystemTests::Grenade));
	TestTrue(TEXT("Smoke grenade"), Scope.PickUp(InventorySystemTests::SmokeGrenade));
	Scope.Tick(5.f);
	const AItem* Held = Inventory->GetCurrentItem();

	const TArray<FInventorySlot>& Slots = *Inventory->GetInventoryConst(EInventoryName::ThrowableWeapon);
	const AItem* Registered = Inventory->GetQuickSlotInventory()[3].GetItem();
	const int32 RegisteredIndex = Slots.IndexOfByPredicate([Registered](const FInventorySlot& Slot) { return Slot.GetItem() == Registered; });
	if (!TestTrue(TEXT("One is registered"), Registered && RegisteredIndex != INDEX_NONE)) return false;
	Scope.Drop(TEXT("ThrowableWeaponInventory"), RegisteredIndex);

	const AItem* Remaining = Inventory->GetQuickSlotInventory()[3].GetItem();
	TestTrue(TEXT("The other one is registered"), Remaining && Remaining != Registered && Inventory->OwnsInventoryItem(Remaining));
	TestTrue(TEXT("Held item is unchanged"), Held == Registered || Inventory->GetCurrentItem() == Held);
	return true;
}

INVENTORY_TEST(FInventoryRestoreCheckTest, "InvalidSaveIsRefusedBeforeRestore")
bool FInventoryRestoreCheckTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Chip"), Scope.PickUp(InventorySystemTests::Chip));
	Scope.Tick(3.f);
	FPlayerSaveData Data;
	Scope.Character->WritePlayerSaveData(Data);

	TestTrue(TEXT("Valid items"), Inventory->CanRestoreInventory(Data.ItemInventorySlots, EInventoryName::Item));
	TestTrue(TEXT("Valid guns"), Inventory->CanRestoreInventory(Data.PrimaryWeaponInventorySlots, EInventoryName::PrimaryWeapon));
	TestFalse(TEXT("Primary gun in the secondary inventory"), Inventory->CanRestoreInventory(Data.PrimaryWeaponInventorySlots, EInventoryName::SecondaryWeapon));
	TestFalse(TEXT("Gun in the item inventory"), Inventory->CanRestoreInventory(Data.PrimaryWeaponInventorySlots, EInventoryName::Item));

	const AItem* Rifle = Inventory->GetCurrentItem();
	TestFalse(TEXT("Restore refused"), Inventory->RestoreInventoryFromSaveData(Data.ItemInventorySlots, EInventoryName::PrimaryWeapon));
	TestTrue(TEXT("Current inventory kept"), Rifle && Inventory->OwnsInventoryItem(Rifle));

	// 예전 최대치로 저장된 슬롯도 현재 최대치를 쓴다.
	Data.ItemInventorySlots[0].MaxStackCount = 1;
	ACharacterPlayer* Loaded = Scope.SpawnPlayer();
	Loaded->LoadPlayerSaveData(Data);
	const TArray<FInventorySlot>& Slots = *Loaded->GetInventorySystemComponent()->GetInventoryConst(EInventoryName::Item);
	TestEqual(TEXT("Current stack limit"), Slots[0].MaxStackCount, FInventorySlot().MaxStackCount);
	return true;
}

INVENTORY_TEST(FInventoryStoredTickTest, "StoredWeaponsDoNotTick")
bool FInventoryStoredTickTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	if (!TestNotNull(TEXT("Inventory"), Inventory)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	TestTrue(TEXT("Shotgun"), Scope.PickUp(InventorySystemTests::Shotgun));
	Scope.Tick(3.f);
	for (const int32 Held : { 0, 1, 0 })
	{
		Inventory->SelectQuickSlot(Held);
		Scope.Tick(5.f);
		const AItem* HeldItem = Inventory->GetQuickSlotInventory()[Held].GetItem();
		const AItem* StoredItem = Inventory->GetQuickSlotInventory()[1 - Held].GetItem();
		if (!TestTrue(TEXT("Both owned"), HeldItem && StoredItem)) return false;
		TestTrue(TEXT("Held weapon ticks"), HeldItem->IsActorTickEnabled());
		TestFalse(TEXT("Stored weapon does not tick"), StoredItem->IsActorTickEnabled());
	}
	return true;
}

INVENTORY_TEST(FInventoryInputBindingTest, "RepossessKeepsSingleBinding")
bool FInventoryInputBindingTest::RunTest(const FString& Parameters)
{
	InventorySystemTests::FScope Scope;
	if (!TestNotNull(TEXT("Inventory"), Scope.Inventory)) return false;
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	UEnhancedInputComponent* Input = NewObject<UEnhancedInputComponent>(Controller);
	Controller->InputComponent = Input;

	Controller->Possess(Scope.Character);
	const int32 Bound = Input->GetActionEventBindings().Num();
	TestTrue(TEXT("Bound after a late possession"), Bound > 0);
	Scope.Inventory->BindPlayerInput(Controller);
	TestEqual(TEXT("Binding twice changes nothing"), Input->GetActionEventBindings().Num(), Bound);

	Controller->UnPossess();
	TestEqual(TEXT("Removed"), Input->GetActionEventBindings().Num(), 0);
	Controller->Possess(Scope.Character);
	TestEqual(TEXT("Bound once again"), Input->GetActionEventBindings().Num(), Bound);

	// 들고 있는 무기의 입력도 함께 해제되고 다시 연결된다.
	TestTrue(TEXT("Rifle"), Scope.PickUp(InventorySystemTests::Rifle));
	Scope.Tick(5.f);
	const int32 WithWeapon = Input->GetActionEventBindings().Num();
	TestTrue(TEXT("Weapon input bound"), WithWeapon > Bound);
	Controller->UnPossess();
	TestEqual(TEXT("Weapon input removed"), Input->GetActionEventBindings().Num(), 0);
	Controller->Possess(Scope.Character);
	TestEqual(TEXT("Weapon input restored"), Input->GetActionEventBindings().Num(), WithWeapon);
	return true;
}

#undef INVENTORY_TEST
#endif
