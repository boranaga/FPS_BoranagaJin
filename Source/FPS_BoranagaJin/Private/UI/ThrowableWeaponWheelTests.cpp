// 투척 무기 휠 테스트 (Docs/ThrowableWeaponWheel.md)
// FPS.ThrowableWheel: 에디터에서 실행한다.
// FPS.ThrowableWheelRuntime: 실제 키 입력과 화면이 필요하므로 -game으로 실행한다. -WheelShots=<폴더>를 주면 화면을 저장한다.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/UserWidget.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "GenericPlatform/GenericWindow.h"
#include "InputKeyEventArgs.h"
#include "Items/InventorySlot.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Tests/AutomationCommon.h"
#include "UI/ThrowableWeaponInventoryWidget.h"
#include "UnrealClient.h"
#include "Widgets/SWindow.h"

// 유니티 빌드에서 다른 테스트의 using과 이름이 겹치지 않도록 모두 이 안에 둔다.
namespace ThrowableWheelTests
{
	constexpr EAutomationTestFlags EditorFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr EAutomationTestFlags RuntimeFlags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	// 게임 코드가 정상 흐름에서도 Error 로그를 남긴다.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	bool PickUp(UWorld* World, UInventorySystemComponent* Inventory, const FString& Name)
	{
		UClass* Class = LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), *Name, *Name));
		AItemPickUp* PickUp = Class ? World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(Class, FVector::ZeroVector, FRotator::ZeroRotator, true) : nullptr;
		return PickUp && Inventory->TryStorePickup(PickUp) == EPickupResult::Stored;
	}

	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Character = nullptr;
		UInventorySystemComponent* Inventory = nullptr;
		UThrowableWeaponInventoryWidget* Wheel = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Character = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
			Inventory = Character ? Character->GetInventorySystemComponent() : nullptr;
			UClass* WheelClass = LoadClass<UThrowableWeaponInventoryWidget>(nullptr,
				TEXT("/Game/BORANAGA/UI/WBP_ThrowableWeaponInventory.WBP_ThrowableWeaponInventory_C"));
			Wheel = WheelClass ? CreateWidget<UThrowableWeaponInventoryWidget>(World, WheelClass) : nullptr;
			if (!Character || !Wheel) { return; }
			Character->OnThrowableWeaponInventoryUpdatedDelegate.AddUObject(Wheel, &UThrowableWeaponInventoryWidget::UpdateInventorySlots);
			Wheel->OnThrowableWeaponEquipRequested.AddLambda([this](int32 Slot) { Character->OnThrowableWeaponEquipRequestedDelegate.Broadcast(Slot); });
			Character->OnThrowableWeaponInventoryUpdateRequestedDelegate.Broadcast();
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		bool IsReady() const { return Inventory && Wheel; }

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.05f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		}

		AItem* SelectedItem() const
		{
			const int32 Index = Inventory->GetCurrentQuickSlotIndex();
			return Inventory->GetQuickSlotInventory().IsValidIndex(Index) ? Inventory->GetQuickSlotInventory()[Index].GetItem() : nullptr;
		}

		FString HeldID() const { return Inventory->GetCurrentItem() ? Inventory->GetCurrentItem()->GetItemID().ToString() : FString(); }

		/** 칸의 방향으로 끝까지 움직인다. */
		void Point(int32 Sector) const
		{
			const double Angle = UE_DOUBLE_TWO_PI * Sector / Wheel->GetSectorCount();
			Wheel->CancelSelection();
			Wheel->AddPointerInput(FVector2D(FMath::Sin(Angle), FMath::Cos(Angle)) * 200.0);
		}
	};

#define WHEEL_TEST(Class, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(Class, FTestBase, "FPS.ThrowableWheel." Name, EditorFlags)

WHEEL_TEST(FThrowableWheelDirectionTest, "Direction")
bool FThrowableWheelDirectionTest::RunTest(const FString& Parameters)
{
	using UWheel = UThrowableWeaponInventoryWidget;
	TestEqual(TEXT("위"), UWheel::DirectionToSector(FVector2D(0, 1), 6), 0);
	TestEqual(TEXT("오른쪽 위"), UWheel::DirectionToSector(FVector2D(0.87, 0.5), 6), 1);
	TestEqual(TEXT("오른쪽 아래"), UWheel::DirectionToSector(FVector2D(0.87, -0.5), 6), 2);
	TestEqual(TEXT("아래"), UWheel::DirectionToSector(FVector2D(0, -1), 6), 3);
	TestEqual(TEXT("왼쪽 위"), UWheel::DirectionToSector(FVector2D(-0.87, 0.5), 6), 5);
	TestEqual(TEXT("위에서 조금 왼쪽도 0번"), UWheel::DirectionToSector(FVector2D(-0.3, 1), 6), 0);
	TestEqual(TEXT("8칸의 왼쪽"), UWheel::DirectionToSector(FVector2D(-1, 0), 8), 6);
	TestEqual(TEXT("방향 없음"), UWheel::DirectionToSector(FVector2D::ZeroVector, 6), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("칸 없음"), UWheel::DirectionToSector(FVector2D(0, 1), 0), static_cast<int32>(INDEX_NONE));
	return true;
}

WHEEL_TEST(FThrowableWheelEquipTest, "SelectAndEquip")
bool FThrowableWheelEquipTest::RunTest(const FString& Parameters)
{
	FScope Scope;
	if (!TestTrue(TEXT("준비"), Scope.IsReady())) { return false; }
	UThrowableWeaponInventoryWidget* Wheel = Scope.Wheel;
	TestEqual(TEXT("기본 6칸"), Wheel->GetSectorCount(), 6);
	// 주운 순서가 달라도 칸은 고정이다.
	for (const TCHAR* Name : { TEXT("Molotov"), TEXT("Grenade"), TEXT("ChemLight") }) { TestTrue(Name, PickUp(Scope.World, Scope.Inventory, Name)); }
	Scope.Tick(3.f);
	Scope.Character->OnThrowableWeaponInventoryUpdateRequestedDelegate.Broadcast();
	int32 Requests = 0;
	Wheel->OnThrowableWeaponEquipRequested.AddLambda([&Requests](int32) { ++Requests; });

	Wheel->BeginSelection(nullptr);
	TestEqual(TEXT("처음에는 선택이 없다"), Wheel->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));
	Wheel->ConfirmSelection();
	TestEqual(TEXT("선택 없이 닫으면 장착하지 않는다"), Requests, 0);
	Wheel->AddPointerInput(FVector2D(0, 10));
	TestEqual(TEXT("조금 움직이면 선택하지 않는다"), Wheel->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));

	Scope.Point(0);
	TestEqual(TEXT("위는 수류탄"), Wheel->GetHighlightedItemID(), FName("Grenade"));
	Wheel->ConfirmSelection();
	Scope.Tick(3.f);
	TestEqual(TEXT("수류탄을 든다"), Scope.HeldID(), FString(TEXT("Grenade")));

	Wheel->BeginSelection(Scope.SelectedItem());
	TestEqual(TEXT("들고 있는 무기에서 시작한다"), Wheel->GetHighlightedItemID(), FName("Grenade"));
	const int32 Before = Requests;
	Wheel->ConfirmSelection();
	TestEqual(TEXT("들고 있는 무기는 다시 장착하지 않는다"), Requests, Before);

	Scope.Point(1);
	TestEqual(TEXT("없는 무기 칸"), Wheel->GetHighlightedItemID(), FName("Flashbang"));
	Wheel->ConfirmSelection();
	TestEqual(TEXT("없는 무기는 장착하지 않는다"), Requests, Before);

	Scope.Point(3);
	Wheel->CancelSelection();
	Wheel->ConfirmSelection();
	TestEqual(TEXT("취소하면 장착하지 않는다"), Requests, Before);

	Scope.Point(3);
	Wheel->ConfirmSelection();
	Scope.Tick(3.f);
	TestEqual(TEXT("투척 무기끼리 바꾼다"), Scope.HeldID(), FString(TEXT("Molotov")));
	return true;
}

WHEEL_TEST(FThrowableWheelCycleTest, "CycleInSector")
bool FThrowableWheelCycleTest::RunTest(const FString& Parameters)
{
	FScope Scope;
	if (!TestTrue(TEXT("준비"), Scope.IsReady())) { return false; }
	UThrowableWeaponInventoryWidget* Wheel = Scope.Wheel;
	// 신호탄, 섬광탄, 켐라이트를 한 칸에 넣고 나머지는 배치에서 뺀다.
	Wheel->SectorLayout.SetNum(2);
	Wheel->SectorLayout[1].Weapons.SetNum(3);
	Wheel->SectorLayout[1].Weapons[0].ItemID = TEXT("Flare");
	Wheel->SectorLayout[1].Weapons[1].ItemID = TEXT("Flashbang");
	Wheel->SectorLayout[1].Weapons[2].ItemID = TEXT("ChemLight");
	for (const TCHAR* Name : { TEXT("Flare"), TEXT("ChemLight"), TEXT("SmokeGrenade") }) { TestTrue(Name, PickUp(Scope.World, Scope.Inventory, Name)); }
	auto Refresh = [&] { Scope.Character->OnThrowableWeaponInventoryUpdateRequestedDelegate.Broadcast(); };
	Refresh();
	TestEqual(TEXT("배치에 없는 연막탄은 칸이 추가된다"), Wheel->GetSectorCount(), 3);

	Wheel->BeginSelection(nullptr);
	Scope.Point(1);
	TestEqual(TEXT("첫 무기"), Wheel->GetHighlightedItemID(), FName("Flare"));
	Wheel->CycleWeapon(1);
	TestEqual(TEXT("없는 섬광탄은 건너뛴다"), Wheel->GetHighlightedItemID(), FName("ChemLight"));
	Wheel->CycleWeapon(1);
	TestEqual(TEXT("끝에서 처음으로"), Wheel->GetHighlightedItemID(), FName("Flare"));
	Wheel->CycleWeapon(-1);
	TestEqual(TEXT("반대 방향"), Wheel->GetHighlightedItemID(), FName("ChemLight"));

	Refresh();
	Wheel->BeginSelection(nullptr);
	Scope.Point(1);
	TestEqual(TEXT("마지막으로 본 무기를 기억한다"), Wheel->GetHighlightedItemID(), FName("ChemLight"));
	Scope.Point(2);
	TestEqual(TEXT("추가된 칸"), Wheel->GetHighlightedItemID(), FName("SmokeGrenade"));
	Wheel->CycleWeapon(1);
	TestEqual(TEXT("하나뿐이면 그대로"), Wheel->GetHighlightedItemID(), FName("SmokeGrenade"));
	return true;
}

WHEEL_TEST(FThrowableWheelCursorTest, "Cursor")
bool FThrowableWheelCursorTest::RunTest(const FString& Parameters)
{
	FScope Scope;
	if (!TestTrue(TEXT("준비"), Scope.IsReady())) { return false; }
	UThrowableWeaponInventoryWidget* Wheel = Scope.Wheel;
	const double Middle = (Wheel->InnerRadius + Wheel->OuterRadius) * 0.5;
	Wheel->BeginSelection(nullptr, true);
	Wheel->SetCursorOffset(FVector2D(0, Wheel->InnerRadius * 0.5));
	TestEqual(TEXT("가운데 빈 곳은 선택하지 않는다"), Wheel->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));
	Wheel->SetCursorOffset(FVector2D(0, Middle));
	TestEqual(TEXT("위 칸"), Wheel->GetHighlightedSector(), 0);
	Wheel->SetCursorOffset(FVector2D(0, 10));
	TestEqual(TEXT("가운데로 돌아와도 유지한다"), Wheel->GetHighlightedSector(), 0);
	Wheel->SetCursorOffset(FVector2D(0, -Middle));
	TestEqual(TEXT("아래 칸"), Wheel->GetHighlightedSector(), 3);
	Wheel->SetCursorOffset(FVector2D(-Wheel->OuterRadius * 2.0, 100));
	TestEqual(TEXT("휠 바깥도 방향으로 고른다"), Wheel->GetHighlightedSector(), 5);
	Wheel->CancelSelection();
	TestEqual(TEXT("취소"), Wheel->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));
	return true;
}

	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	UPlayerUISubsystem* PlayerUI() { return LocalPlayer()->GetSubsystem<UPlayerUISubsystem>(); }
	UThrowableWeaponInventoryWidget* RuntimeWheel() { return Cast<UThrowableWeaponInventoryWidget>(PlayerUI()->GetUIWidget(EUIType::ThrowableWeaponInventory)); }

	void Step(TFunction<void()> Action, float Wait = 0.2f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void Key(const FKey& InKey, bool bDown)
	{
		const FKeyEvent Event(InKey, FModifierKeysState(), 0, false, 0, 0);
		if (bDown) { FSlateApplication::Get().ProcessKeyDownEvent(Event); }
		else { FSlateApplication::Get().ProcessKeyUpEvent(Event); }
	}

	void MoveMouse(float X, float Y)
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, X, 1));
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, Y, 1));
	}

	/** 휠 중심에서 화면 픽셀만큼 떨어진 곳으로 커서를 옮긴다. 아래쪽이 양수다. */
	void MoveCursor(int32 X, int32 Y)
	{
		int32 Width = 0, Height = 0;
		Controller()->GetViewportSize(Width, Height);
		Controller()->SetMouseLocation(Width / 2 + X, Height / 2 + Y);
	}

	void Shot(const TCHAR* Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("WheelShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FThrowableWheelRuntimeTest, FTestBase, "FPS.ThrowableWheelRuntime.KeysAndScreen", RuntimeFlags)
bool FThrowableWheelRuntimeTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));

	const TSharedRef<FRotator> View = MakeShared<FRotator>();
	const auto HeldID = [] { const AItem* Item = Player()->GetInventorySystemComponent()->GetCurrentItem(); return Item ? Item->GetItemID() : FName(); };
	Step([this]
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
		for (const TCHAR* Name : { TEXT("Grenade"), TEXT("SmokeGrenade"), TEXT("Molotov"), TEXT("Flare"), TEXT("ChemLight") })
		{
			TestTrue(Name, PickUp(Controller()->GetWorld(), Player()->GetInventorySystemComponent(), Name));
		}
	}, 3.f);
	Step([View] { *View = Controller()->GetControlRotation(); Key(EKeys::V, true); }, 0.5f);
	Step([this]
	{
		TestTrue(TEXT("V를 누르면 열린다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
		TestFalse(TEXT("커서는 보이지 않는다"), Controller()->ShouldShowMouseCursor());
		TestTrue(TEXT("아이템 입력이 막힌다"), PlayerUI()->IsWorldInteractionInputBlocked());
		MoveMouse(0.f, 200.f);
	}, 0.6f);
	Step([this] { TestEqual(TEXT("위로 움직이면 수류탄"), RuntimeWheel()->GetHighlightedItemID(), FName("Grenade")); Shot(TEXT("wheel_grenade.png")); }, 0.5f);
	Step([] { Key(EKeys::V, false); }, 3.f);
	Step([this, View, HeldID]
	{
		TestFalse(TEXT("V를 떼면 닫힌다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
		TestEqual(TEXT("수류탄을 든다"), HeldID(), FName("Grenade"));
		TestTrue(TEXT("시점은 그대로다"), Controller()->GetControlRotation().Equals(*View, 0.01));
		Shot(TEXT("wheel_closed.png"));
	}, 0.5f);

	// 인벤토리에서 바로 열어도 키가 떼어지지 않는다.
	Step([] { PlayerUI()->OpenInventory(); }, 0.5f);
	Step([] { Key(EKeys::V, true); }, 0.6f);
	Step([this]
	{
		TestTrue(TEXT("인벤토리에서 열면 유지된다"), PlayerUI()->IsThrowableWeaponInventoryOpen() && !PlayerUI()->IsInventoryOpen());
		TestEqual(TEXT("들고 있는 무기에서 시작한다"), RuntimeWheel()->GetHighlightedItemID(), FName("Grenade"));
		MoveMouse(0.f, -200.f);
	}, 0.6f);
	Step([this] { TestEqual(TEXT("아래는 화염병"), RuntimeWheel()->GetHighlightedItemID(), FName("Molotov")); Shot(TEXT("wheel_molotov.png")); }, 0.5f);
	Step([] { MoveMouse(200.f, 260.f); }, 0.6f);
	Step([this] { TestEqual(TEXT("오른쪽 위는 섬광탄"), RuntimeWheel()->GetHighlightedItemID(), FName("Flashbang")); Shot(TEXT("wheel_not_owned.png")); }, 0.5f);
	Step([] { MoveMouse(0.f, -400.f); }, 0.3f);
	Step([] { Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Pressed, 1.f)); }, 0.3f);
	Step([this]
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Released, 0.f));
		TestEqual(TEXT("오른쪽 클릭은 선택을 지운다"), RuntimeWheel()->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));
		Key(EKeys::V, false);
	}, 2.f);
	Step([this, HeldID] { TestEqual(TEXT("취소하면 그대로 든다"), HeldID(), FName("Grenade")); });

	// 일시정지로 닫히면 장착하지 않는다.
	Step([] { Key(EKeys::V, true); }, 0.4f);
	Step([] { MoveMouse(0.f, -200.f); }, 0.3f);
	Step([this]
	{
		TestEqual(TEXT("고른 상태"), RuntimeWheel()->GetHighlightedItemID(), FName("Molotov"));
		PlayerUI()->OpenPauseMenu();
		TestFalse(TEXT("일시정지가 휠을 닫는다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
	}, 0.4f);
	Step([] { PlayerUI()->ClosePauseMenu(); Key(EKeys::V, false); }, 2.f);
	Step([this, HeldID] { TestEqual(TEXT("일시정지로 닫히면 장착하지 않는다"), HeldID(), FName("Grenade")); });
	Step([View] { *View = Controller()->GetControlRotation(); MoveMouse(100.f, 0.f); }, 0.3f);
	Step([this, View] { TestFalse(TEXT("닫은 뒤에는 시점이 움직인다"), Controller()->GetControlRotation().Equals(*View, 0.01)); });

	// 설정을 커서 위치로 바꾼다.
	Step([] { UFPSGameUserSettings::Get()->ThrowableWheelInput = EThrowableWheelInputMode::Cursor; Key(EKeys::V, true); }, 0.6f);
	Step([this, View]
	{
		TestTrue(TEXT("커서 방식으로 열린다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
		TestTrue(TEXT("커서가 보인다"), Controller()->ShouldShowMouseCursor());
		TestEqual(TEXT("커서 방식도 들고 있는 무기에서 시작한다"), RuntimeWheel()->GetHighlightedItemID(), FName("Grenade"));
		*View = Controller()->GetControlRotation();
		MoveMouse(0.f, -200.f);
	}, 0.3f);
	Step([this, View]
	{
		TestEqual(TEXT("이동량으로는 바뀌지 않는다"), RuntimeWheel()->GetHighlightedItemID(), FName("Grenade"));
		TestTrue(TEXT("커서 방식에서도 시점은 그대로다"), Controller()->GetControlRotation().Equals(*View, 0.01));
		MoveCursor(-210, 120);
	}, 0.5f);
	Step([this] { TestEqual(TEXT("왼쪽 아래의 신호탄"), RuntimeWheel()->GetHighlightedItemID(), FName("Flare")); Shot(TEXT("wheel_cursor.png")); }, 0.5f);
	Step([] { Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Pressed, 1.f)); }, 0.4f);
	Step([this]
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::RightMouseButton, IE_Released, 0.f));
		TestEqual(TEXT("오른쪽 클릭으로 지운 뒤 다시 선택되지 않는다"), RuntimeWheel()->GetHighlightedSector(), static_cast<int32>(INDEX_NONE));
		MoveCursor(0, 240);
	}, 0.4f);
	Step([] { Key(EKeys::V, false); }, 3.f);
	Step([this, HeldID]
	{
		TestEqual(TEXT("커서로 고른 화염병을 든다"), HeldID(), FName("Molotov"));
		TestFalse(TEXT("닫으면 커서가 사라진다"), Controller()->ShouldShowMouseCursor());
	});
	// 인벤토리에서 커서 방식으로 바로 연다.
	Step([] { PlayerUI()->OpenInventory(); }, 0.5f);
	Step([] { Key(EKeys::V, true); }, 0.6f);
	Step([this]
	{
		TestTrue(TEXT("인벤토리에서 커서 방식으로 열어도 유지된다"), PlayerUI()->IsThrowableWeaponInventoryOpen() && Controller()->ShouldShowMouseCursor());
		Key(EKeys::V, false);
	}, 0.5f);
	Step([this]
	{
		TestFalse(TEXT("커서 방식도 V를 떼면 닫힌다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
		UFPSGameUserSettings::Get()->ThrowableWheelInput = EThrowableWheelInputMode::MouseDirection;
	});

	// 한 칸에 무기를 두 개 넣으면 마우스 휠로 넘긴다.
	Step([]
	{
		TArray<FThrowableWheelSector>& Layout = RuntimeWheel()->SectorLayout;
		const FThrowableWheelWeapon ChemLight = Layout[5].Weapons[0];
		Layout[4].Weapons.Add(ChemLight);
		Layout.RemoveAt(5);
		Key(EKeys::V, true);
	}, 0.4f);
	Step([] { MoveMouse(-200.f, 60.f); }, 0.3f);
	Step([this]
	{
		TestEqual(TEXT("5칸의 왼쪽 위는 신호탄"), RuntimeWheel()->GetHighlightedItemID(), FName("Flare"));
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseScrollDown, IE_Pressed, 1.f));
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseScrollDown, IE_Released, 0.f));
	}, 0.5f);
	Step([this] { TestEqual(TEXT("마우스 휠로 켐라이트"), RuntimeWheel()->GetHighlightedItemID(), FName("ChemLight")); Shot(TEXT("wheel_cycle.png")); }, 0.5f);
	Step([] { Key(EKeys::V, false); }, 3.f);
	Step([this, HeldID] { TestEqual(TEXT("켐라이트를 든다"), HeldID(), FName("ChemLight")); });
	return true;
}

	void MouseButton(const FKey& Button, bool bDown)
	{
		FSlateApplication& Slate = FSlateApplication::Get();
		const FVector2D Position = Slate.GetCursorPos();
		TSet<FKey> Pressed;
		if (bDown) { Pressed.Add(Button); }
		const FPointerEvent Event(0, Position, Position, Pressed, Button, 0.f, FModifierKeysState());
		if (bDown) { Slate.ProcessMouseButtonDownEvent(GEngine->GameViewport->GetWindow()->GetNativeWindow(), Event); }
		else { Slate.ProcessMouseButtonUpEvent(Event); }
	}

	/** 앞으로 가는 키와 달리기 키가 Duration 동안 한 프레임도 끊기지 않는지 본다. */
	void ExpectMoving(FAutomationTestBase* Test, const FString& What, float Duration)
	{
		const TSharedRef<double> End = MakeShared<double>(0.0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Test, What, Duration, End]
		{
			if (*End == 0.0) { *End = FPlatformTime::Seconds() + Duration; }
			const UPlayerMovementComponent* Movement = Player()->GetPlayerMovementComponent();
			if (Movement->GetMovementInputVector().Y <= 0.0 || !Movement->IsShiftPressed())
			{
				Test->AddError(What + TEXT(": 이동 입력이 끊어졌다"));
				return true;
			}
			return FPlatformTime::Seconds() >= *End;
		}));
	}

// 이동 키를 누른 채 휠로 무기를 바꿔도 이동이 이어진다.
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FThrowableWheelKeepsMovingTest, FTestBase, "FPS.ThrowableWheelRuntime.KeepsMoving", RuntimeFlags)
bool FThrowableWheelKeepsMovingTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));

	const auto Held = [] { return Cast<AThrowableWeapon>(Player()->GetInventorySystemComponent()->GetCurrentItem()); };
	const auto HeldID = [Held] { const AItem* Item = Held(); return Item ? Item->GetItemID() : FName(); };
	Step([]
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
		for (const TCHAR* Name : { TEXT("Grenade"), TEXT("Molotov") }) { PickUp(Controller()->GetWorld(), Player()->GetInventorySystemComponent(), Name); }
	}, 3.f);

	for (const bool bCursor : { false, true })
	{
		const FString Mode = bCursor ? TEXT("커서") : TEXT("마우스 방향");
		const FName Target = bCursor ? FName("Molotov") : FName("Grenade");
		// 고를 무기와 다른 무기를 들고 시작한다.
		Step([bCursor]
		{
			UFPSGameUserSettings::Get()->ThrowableWheelInput = EThrowableWheelInputMode::MouseDirection;
			Key(EKeys::V, true);
			MoveMouse(0.f, bCursor ? 200.f : -200.f);
		}, 0.4f);
		Step([bCursor] { MoveMouse(0.f, bCursor ? 200.f : -200.f); }, 0.4f);
		Step([] { Key(EKeys::V, false); }, 3.f);
		Step([this, Mode, HeldID, Target, bCursor]
		{
			TestNotEqual(Mode + TEXT(": 다른 무기로 시작한다"), HeldID(), Target);
			UFPSGameUserSettings::Get()->ThrowableWheelInput = bCursor ? EThrowableWheelInputMode::Cursor : EThrowableWheelInputMode::MouseDirection;
			Key(EKeys::W, true);
			Key(EKeys::LeftShift, true);
		}, 0.3f);
		ExpectMoving(this, Mode + TEXT(" 열기 전"), 0.2f);
		Step([] { Key(EKeys::V, true); }, 0.f);
		ExpectMoving(this, Mode + TEXT(" 여는 중"), 0.4f);
		Step([bCursor] { if (bCursor) { MoveCursor(0, 240); } else { MoveMouse(0.f, 200.f); } }, 0.f);
		ExpectMoving(this, Mode + TEXT(" 고르는 중"), 0.4f);
		Step([] { MouseButton(EKeys::LeftMouseButton, true); }, 0.2f);
		Step([this, Mode, Target]
		{
			TestEqual(Mode + TEXT(": 고른 무기"), RuntimeWheel()->GetHighlightedItemID(), Target);
			Key(EKeys::V, false);
		}, 0.f);
		ExpectMoving(this, Mode + TEXT(" 닫은 뒤"), 1.f);
		Step([this, Mode]
		{
			TestFalse(Mode + TEXT(": 닫힌다"), PlayerUI()->IsThrowableWeaponInventoryOpen());
			TestTrue(Mode + TEXT(": 마우스 버튼을 누르고 있으면 아이템 입력이 막혀 있다"), Player()->GetInventorySystemComponent()->IsGameplayItemInputBlocked());
			MouseButton(EKeys::LeftMouseButton, false);
		}, 0.f);
		ExpectMoving(this, Mode + TEXT(" 마우스 버튼을 뗀 뒤"), 2.5f);
		Step([this, Mode, Held, HeldID, Target]
		{
			TestEqual(Mode + TEXT(": 고른 무기를 든다"), HeldID(), Target);
			TestFalse(Mode + TEXT(": 아이템 입력이 풀린다"), Player()->GetInventorySystemComponent()->IsGameplayItemInputBlocked());
			TestTrue(Mode + TEXT(": 조준하거나 던지지 않는다"), Held() && Held()->GetCurrentState() == EThrowableWeaponStateType::Idle);
			Key(EKeys::W, false);
			Key(EKeys::LeftShift, false);
		}, 0.3f);
		Step([this, Mode] { TestTrue(Mode + TEXT(": 키를 떼면 멈춘다"), Player()->GetPlayerMovementComponent()->GetMovementInputVector().IsNearlyZero()); });
	}
	Step([] { UFPSGameUserSettings::Get()->ThrowableWheelInput = EThrowableWheelInputMode::MouseDirection; });
	return true;
}
}

#endif
