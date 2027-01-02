// 퀵슬롯 HUD 테스트. 실제 화면이 필요하므로 -game으로 실행한다. -QuickSlotShots=<폴더>를 주면 화면을 저장한다.
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<folder> -ExecCmds="Automation RunTests FPS.QuickSlotRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/Player/CharacterPlayer.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/QuickSlot.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/QuickSlotWidget.h"

namespace QuickSlotWidgetTests
{
	// 게임 코드가 정상 흐름에서도 Error 로그를 남긴다.
	class FQuickSlotTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	UInventorySystemComponent* Inventory() { return Player()->GetInventorySystemComponent(); }
	UQuickSlotWidget* QuickSlot() { return Cast<UQuickSlotWidget>(LocalPlayer()->GetSubsystem<UPlayerUISubsystem>()->GetUIWidget(EUIType::QuickSlot)); }

	void Step(TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("QuickSlotShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}
}
using namespace QuickSlotWidgetTests;

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FQuickSlotStylesTest, FQuickSlotTestBase, "FPS.QuickSlotRuntime.Styles",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FQuickSlotStylesTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay() && QuickSlot() != nullptr; },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this]
	{
		TestTrue(TEXT("모든 퀵슬롯 아이템의 아이콘이 있다"), QuickSlot()->ItemIcons.Num() >= 16);
		TestNotNull(TEXT("실루엣 머티리얼"), QuickSlot()->SilhouetteMaterial.Get());
		for (const TCHAR* Path : {
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
		QuickSlot()->IdleDelay = 1.2f;
		QuickSlot()->IdleFadeTime = 0.2f;
		if (AFlashlightItem* Light = Cast<AFlashlightItem>(Inventory()->GetQuickSlotInventory()[4].GetItem())) { Light->ReplaceBatteryByCharge(Light->GetMaxBatteryCharge() * 0.1f); }
		else { AddError(TEXT("손전등이 5번 칸에 없다.")); }
	}, 2.f);
	for (int32 Index = 0; Index < static_cast<int32>(EQuickSlotStyle::Count); ++Index)
	{
		const EQuickSlotStyle Style = static_cast<EQuickSlotStyle>(Index);
		const FString Name = FString::Chr(TEXT('A') + Index);
		Step([Style]
		{
			QuickSlot()->SetStyle(Style);
			Inventory()->SelectQuickSlot(0);
			QuickSlot()->WakeUp();
		}, 0.7f);
		Step([this, Style, Name]
		{
			TestTrue(Name + TEXT(": 디자인"), QuickSlot()->GetActiveStyle() == Style);
			TestEqual(Name + TEXT(": 또렷하다"), QuickSlot()->GetAwakeAlpha(), 1.f);
			Shot(Name + TEXT("_1_rifle.png"));
		}, 1.3f);
		Step([this, Name]
		{
			TestEqual(Name + TEXT(": 쉬면 흐려진다"), QuickSlot()->GetAwakeAlpha(), 0.f);
			Shot(Name + TEXT("_2_idle.png"));
		}, 0.2f);
		Step([this, Name]
		{
			// 내용이 같은 갱신은 흐려진 상태를 유지하고, 다른 칸을 고르면 다시 켜진다.
			QuickSlot()->UpdateQuickSlots(Inventory()->GetQuickSlotInventory(), Inventory()->GetCurrentQuickSlotIndex());
			TestEqual(Name + TEXT(": 같은 내용은 켜지 않는다"), QuickSlot()->GetAwakeAlpha(), 0.f);
			TestTrue(Name + TEXT(": 수류탄 선택"), Inventory()->SelectQuickSlot(3));
			TestEqual(Name + TEXT(": 선택하면 켜진다"), QuickSlot()->GetAwakeAlpha(), 1.f);
		}, 0.7f);
		Step([Name] { Shot(Name + TEXT("_3_grenade.png")); }, 0.2f);
	}
	Step([this]
	{
		IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("fps.QuickSlotStyle"));
		if (!TestNotNull(TEXT("콘솔 변수"), Variable)) { return; }
		const int32 Before = Variable->GetInt();
		QuickSlot()->SetStyle(EQuickSlotStyle::WheelBar);
		Variable->Set(2);
		TestTrue(TEXT("콘솔 변수가 우선한다"), QuickSlot()->GetActiveStyle() == EQuickSlotStyle::Minimal);
		Variable->Set(-1);
		TestTrue(TEXT("-1이면 Style을 따른다"), QuickSlot()->GetActiveStyle() == EQuickSlotStyle::WheelBar);
		Variable->Set(Before);
		QuickSlot()->bFadeWhenIdle = false;
	}, 1.6f);
	Step([this] { TestEqual(TEXT("끄면 항상 또렷하다"), QuickSlot()->GetAwakeAlpha(), 1.f); }, 0.1f);
	return true;
}

#endif
