#include "Characters/Player/CharacterPlayer.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/AutomationTest.h"
#include "ObjectPoolSubsystem.h"
#include "SaveSystem/SaveDataTypes.h"
#include "UI/PickupNoticeWidget.h"
#include "Blueprint/WidgetTree.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace InventorySystemTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	const TCHAR* Player = TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C");
	const TCHAR* Flashlight = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C");
	const TCHAR* Pistol = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C");
	const TCHAR* Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
	const TCHAR* Shotgun = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
	const TCHAR* RocketLauncher = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_RocketLauncher.BP_PickUp_RocketLauncher_C");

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

#undef INVENTORY_TEST
#endif
