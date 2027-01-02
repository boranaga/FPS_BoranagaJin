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
#include "Items/Item.h"
#include "Items/QuickSlot.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/WrapBox.h"
#include "Widgets/SViewport.h"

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
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Bandage.BP_PickUp_Bandage_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Bandage.BP_PickUp_Bandage_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Player()->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
	}, 3.f);
	Step([] { PlayerUI()->OpenInventory(); MoveTo(FVector2D(5, 5)); }, 1.f);
	Step([this]
	{
		// 겹칠 수 있는 아이템(붕대 2개)만 수량을 보여준다.
		int32 Quantities = 0;
		for (UInventoryUIWidget* Panel : { Display()->GetItemInventoryUIWidget(), Display()->GetPrimaryWeaponInventoryUIWidget(), Display()->GetSecondaryWeaponInventoryUIWidget(),
			Display()->GetHeadgearInventoryUIWidget(), Display()->GetMeleeWeaponInventoryUIWidget() })
		{
			for (int32 Index = 0; Index < Panel->WrapBoxInventory->GetChildrenCount(); ++Index)
			{
				const UTextBlock* Text = SlotAt(Panel, Index)->TextItemQuantity;
				if (!Text->IsVisible() || Text->GetText().IsEmpty()) { continue; }
				++Quantities;
				TestEqual(TEXT("붕대 수량"), Text->GetText().ToString(), FString(TEXT("2")));
			}
		}
		TestEqual(TEXT("수량이 보이는 칸은 붕대 하나"), Quantities, 1);
		const AItem* Light = Player()->GetInventorySystemComponent()->GetQuickSlotInventory()[4].GetItem();
		TestTrue(TEXT("손전등은 겹칠 수 없는 아이템이다"), Light && !Light->IsStackable());
	});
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
		for (UInventoryUIWidget* Panel : { Display()->GetItemInventoryUIWidget(), Display()->GetPrimaryWeaponInventoryUIWidget(), Display()->GetSecondaryWeaponInventoryUIWidget(),
			Display()->GetHeadgearInventoryUIWidget(), Display()->GetMeleeWeaponInventoryUIWidget() })
		{
			const UScrollBox* Scroll = Panel ? Cast<UScrollBox>(Panel->WrapBoxInventory->GetParent()) : nullptr;
			if (!TestNotNull(TEXT("스크롤 상자"), Scroll)) { continue; }
			const FSlateRect Area = Scroll->GetCachedGeometry().GetLayoutBoundingRect().ExtendBy(FMargin(1.f));
			const int32 Count = Panel->WrapBoxInventory->GetChildrenCount();
			TestTrue(Panel->GetName() + TEXT(": 슬롯이 있다"), Count > 0);
			int32 Shown = 0;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				Shown += FSlateRect::IsRectangleContained(Area, SlotAt(Panel, Index)->GetCachedGeometry().GetLayoutBoundingRect());
			}
			TestEqual(Panel->GetName() + TEXT(": 스크롤 없이 모든 슬롯이 보인다"), Shown, Count);
			UE_LOG(LogTemp, Display, TEXT("LOOK %s slots %d shown %d area %.0f content %.0f"), *Panel->GetName(), Count, Shown,
				Scroll->GetCachedGeometry().GetLocalSize().Y, Panel->WrapBoxInventory->GetDesiredSize().Y);
		}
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

	void PressButton(const FKey& Button, bool bDown, const FVector2D& Position, bool bDouble = false)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FPointerEvent Event(0, FSlateApplication::CursorPointerIndex, Position, Position, bDown ? TSet<FKey>{ Button } : TSet<FKey>(), Button, 0.f, FModifierKeysState());
		const TSharedPtr<FGenericWindow> Window = GEngine->GameViewport->GetWindow()->GetNativeWindow();
		if (!bDown) { Slate.ProcessMouseButtonUpEvent(Event); }
		else if (bDouble) { Slate.ProcessMouseButtonDoubleClickEvent(Window, Event); }
		else { Slate.ProcessMouseButtonDownEvent(Window, Event); }
	}

	void DragMouse(const FVector2D& From, const FVector2D& Delta, const TSet<FKey>& Pressed)
	{
		FSlateApplication::Get().ProcessMouseMoveEvent(FPointerEvent(0, FSlateApplication::CursorPointerIndex, From + Delta, From, Pressed, EKeys::Invalid, 0.f, FModifierKeysState()));
	}

	bool ViewportHasCapture() { return GEngine->GameViewport->GetGameViewportWidget()->HasMouseCapture(); }

// 인벤토리의 빈 곳을 누르고 끌어도 시점이 돌지 않는다.
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FInventoryBackgroundDragTest, FLookTestBase, "FPS.InventoryLookRuntime.BackgroundDrag",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FInventoryBackgroundDragTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));

	const TSharedRef<FRotator> View = MakeShared<FRotator>();
	const TSharedRef<FVector2D> At = MakeShared<FVector2D>();
	const auto Turned = [View] { return !Controller()->GetControlRotation().Equals(*View, 0.05); };
	// 인벤토리가 닫혀 있으면 같은 마우스 이동으로 시점이 돈다.
	const auto ExpectTurnsWhenClosed = [this, View, Turned](const TCHAR* What)
	{
		Step([View]
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
			*View = Controller()->GetControlRotation();
			DragMouse(FVector2D(600, 400), FVector2D(120, 0), {});
		}, 0.3f);
		Step([this, Turned, What] { TestTrue(What, Turned()); }, 0.f);
	};

	ExpectTurnsWhenClosed(TEXT("열기 전에는 시점이 돈다"));
	Step([] { PlayerUI()->OpenInventory(); }, 1.f);
	for (const FKey& Button : { EKeys::LeftMouseButton, EKeys::RightMouseButton, EKeys::MiddleMouseButton, EKeys::ThumbMouseButton })
	{
		for (const bool bPanel : { false, true })
		{
			for (const bool bDouble : { false, true })
			{
				const FString What = FString::Printf(TEXT("%s %s%s"), *Button.ToString(), bPanel ? TEXT("칸 사이") : TEXT("배경"), bDouble ? TEXT(" 두 번 클릭") : TEXT(""));
				Step([=]
				{
					const UWidget* Target = bPanel ? static_cast<UWidget*>(Display()->GetPrimaryWeaponInventoryUIWidget()) : Display();
					*At = Target->GetCachedGeometry().GetAbsolutePositionAtCoordinates(bPanel ? FVector2D(0.5, 0.9) : FVector2D(0.92, 0.2));
					*View = Controller()->GetControlRotation();
					PressButton(Button, true, *At, bDouble);
				}, 0.1f);
				Step([=, this]
				{
					if (Button != EKeys::ThumbMouseButton)
					{
						TestFalse(What + TEXT(": 게임 화면이 마우스를 잡지 않는다"), ViewportHasCapture());
						TestFalse(What + TEXT(": 게임에 클릭이 가지 않는다"), Controller()->IsInputKeyDown(Button));
					}
					DragMouse(*At, FVector2D(-120, 60), { Button });
				}, 0.2f);
				Step([=, this]
				{
					TestFalse(What + TEXT(": 시점이 돌지 않는다"), Turned());
					PressButton(Button, false, *At);
				}, 0.1f);
			}
		}
	}
	Step([this] { TestTrue(TEXT("열린 채로 있다"), Display()->IsInventoryOpen()); PlayerUI()->CloseInventory(); });
	ExpectTurnsWhenClosed(TEXT("닫으면 다시 시점이 돈다"));
	return true;
}
}

#endif
