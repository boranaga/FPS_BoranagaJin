// 인벤토리 모양 테스트. 실제 화면이 필요하므로 -game으로 실행한다. -InventoryShots=<폴더>를 주면 화면을 저장한다.
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<folder> -ExecCmds="Automation RunTests FPS.InventoryLookRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/Player/CharacterPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "Components/WrapBox.h"

namespace InventoryLookTests
{
	// 게임 코드가 정상 흐름에서도 Error 로그를 남긴다.
	class FLookTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	UPlayerUISubsystem* PlayerUI() { return LocalPlayer()->GetSubsystem<UPlayerUISubsystem>(); }
	UPlayerDisplayWidget* Display() { return Cast<UPlayerDisplayWidget>(PlayerUI()->GetUIWidget(EUIType::Inventory)); }
	UInventorySlotWidget* SlotAt(UInventoryUIWidget* Panel, int32 Index) { return Cast<UInventorySlotWidget>(Panel->WrapBoxInventory->GetChildAt(Index)); }

	void Step(TFunction<void()> Action, float Wait = 0.5f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void MoveTo(const FVector2D& Position)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D Last = Slate.GetCursorPos();
		Slate.SetCursorPos(Position);
		Slate.ProcessMouseMoveEvent(FPointerEvent(0, FSlateApplication::CursorPointerIndex, Position, Last, TSet<FKey>(), EKeys::Invalid, 0.f, FModifierKeysState()));
	}

	void Hover(UInventorySlotWidget* Slot, const FVector2D& At = FVector2D(0.5))
	{
		MoveTo(Slot->GetCachedGeometry().GetAbsolutePositionAtCoordinates(At));
	}

	void Shot(const TCHAR* Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("InventoryShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FInventoryLookTest, FLookTestBase, "FPS.InventoryLookRuntime.Slots",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FInventoryLookTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this]
	{
		for (const TCHAR* Path : {
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_WeaponLight.BP_PickUp_WeaponLight_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Suppressor.BP_PickUp_Suppressor_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Player()->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
	}, 3.f);
	Step([] { PlayerUI()->OpenInventory(); MoveTo(FVector2D(5, 5)); }, 1.f);
	Step([this]
	{
		TestTrue(TEXT("열림"), Display()->IsInventoryOpen());
		TestFalse(TEXT("마우스가 없으면 강조하지 않는다"), SlotAt(Display()->GetItemInventoryUIWidget(), 0)->IsHighlighted());
		int32 Equipped = 0;
		for (UInventoryUIWidget* Panel : { Display()->GetPrimaryWeaponInventoryUIWidget(), Display()->GetSecondaryWeaponInventoryUIWidget() })
		{
			for (int32 Index = 0; Index < Panel->WrapBoxInventory->GetChildrenCount(); ++Index) { Equipped += SlotAt(Panel, Index)->IsShownEquipped(); }
		}
		TestEqual(TEXT("선택된 무기 하나만 표시한다"), Equipped, Player()->GetInventorySystemComponent()->GetCurrentQuickSlotIndex() == INDEX_NONE ? 0 : 1);
		Shot(TEXT("1_open.png"));
	});
	Step([] { Hover(SlotAt(Display()->GetItemInventoryUIWidget(), 0)); }, 1.f);
	Step([this]
	{
		TestTrue(TEXT("마우스를 올린 슬롯을 강조한다"), SlotAt(Display()->GetItemInventoryUIWidget(), 0)->IsHighlighted());
		TestFalse(TEXT("옆 슬롯은 그대로다"), SlotAt(Display()->GetItemInventoryUIWidget(), 1)->IsHighlighted());
		Shot(TEXT("2_item_tool.png"));
	});
	Step([] { Hover(SlotAt(Display()->GetPrimaryWeaponInventoryUIWidget(), 1), FVector2D(0.5, 0.8)); }, 1.f);
	Step([this]
	{
		TestTrue(TEXT("무기 슬롯도 강조한다"), SlotAt(Display()->GetPrimaryWeaponInventoryUIWidget(), 1)->IsHighlighted());
		TestFalse(TEXT("이전 슬롯은 풀린다"), SlotAt(Display()->GetItemInventoryUIWidget(), 0)->IsHighlighted());
		Shot(TEXT("3_weapon.png"));
	});
	Step([] { PlayerUI()->CloseInventory(); });
	Step([this] { TestFalse(TEXT("닫힘"), PlayerUI()->IsInventoryOpen()); });
	return true;
}
}

#endif
