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
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/AmmoCounterWidget.h"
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
		for (int32 Index = 0; Index < UQuickSlotWidget::SlotCount; ++Index)
		{
			TestTrue(FString::Printf(TEXT("%d번 칸: 겹칠 수 없는 아이템은 개수가 없다"), Index + 1), QuickSlot()->GetCountText(Index).IsEmpty());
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

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FQuickSlotScrollTest, FQuickSlotTestBase, "FPS.QuickSlotRuntime.Scroll",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FQuickSlotScrollTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay() && QuickSlot() != nullptr; },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this]
	{
		for (const TCHAR* Path : {
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
	}, 3.f);
	Step([] { Inventory()->SelectQuickSlot(1); }, 3.f);
	// FSceneViewport가 휠 한 칸에 보내는 세 이벤트를 그대로 넣어 입력 매핑까지 함께 확인한다.
	const auto Scroll = [this](const FKey& Key, int32 Expected, const TCHAR* What)
	{
		Step([Key]
		{
			Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
			Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
			Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseWheelAxis, IE_Axis, Key == EKeys::MouseScrollUp ? 1.f : -1.f, 1));
		}, 3.f);
		Step([this, Expected, What] { TestEqual(What, Inventory()->GetCurrentQuickSlotIndex(), Expected); }, 0.1f);
	};
	Step([this] { TestEqual(TEXT("2번 칸에서 시작"), Inventory()->GetCurrentQuickSlotIndex(), 1); }, 0.1f);
	Scroll(EKeys::MouseScrollUp, 0, TEXT("위로 굴리면 이전 칸"));
	Scroll(EKeys::MouseScrollDown, 1, TEXT("아래로 굴리면 다음 칸"));
	Scroll(EKeys::MouseScrollDown, 2, TEXT("한 번 더 굴리면 그다음 칸"));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FQuickSlotAmmoTest, FQuickSlotTestBase, "FPS.QuickSlotRuntime.Ammo",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FQuickSlotAmmoTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay() && QuickSlot() != nullptr; },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	const auto Gun = [] { return Cast<AWeapon>(Inventory()->GetQuickSlotInventory()[0].GetItem()); };
	Step([this]
	{
		TestTrue(TEXT("기본값은 숫자 + 막대다"), QuickSlot()->GetActiveAmmoStyle() == EQuickSlotAmmoStyle::NumberAndBar);
		for (const TCHAR* Path : {
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C"),
			TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
		Inventory()->SelectQuickSlot(0);
		QuickSlot()->IdleDelay = 0.9f;
		QuickSlot()->IdleFadeTime = 0.1f;
	}, 3.f);
	Step([this, Gun]
	{
		if (!TestNotNull(TEXT("소총"), Gun())) { return; }
		Gun()->SetAmmo(Gun()->GetTotalAmmo(), Gun()->GetMaxAmmoPerMag() * 2 / 3);
	}, 0.2f);
	Step([this, Gun]
	{
		const FQuickSlotAmmo& Ammo = QuickSlot()->GetAmmo(0);
		TestTrue(TEXT("탄창, 예비, 최대"), Gun() && Ammo.Current == Gun()->GetMaxAmmoPerMag() * 2 / 3 && Ammo.Reserve == Gun()->GetTotalAmmo() && Ammo.Max == Gun()->GetMaxAmmoPerMag());
		const AThrowableWeapon* Grenade = Cast<AThrowableWeapon>(Inventory()->GetQuickSlotInventory()[3].GetItem());
		const FQuickSlotAmmo& Thrown = QuickSlot()->GetAmmo(3);
		TestTrue(TEXT("투척 무기는 남은 수만 있다"), Grenade && Thrown.IsThrowable() && Thrown.Current == Grenade->GetTotalAmmo() && Thrown.Max == Grenade->GetMaxAmmo());
		TestFalse(TEXT("손전등은 탄약이 없다"), QuickSlot()->GetAmmo(4).IsValid());
		UE_LOG(LogTemp, Display, TEXT("LOOK grenade %d of %d"), Thrown.Current, Thrown.Max);

		UAmmoCounterWidget* Old = Gun() ? Gun()->GetAmmoCounterWidget() : nullptr;
		if (!TestNotNull(TEXT("이전 탄약 표시"), Old)) { return; }
		TestTrue(TEXT("이전 표시는 화면에 있지만 내용을 숨긴다"), Old->IsInViewport() && !Old->GetRootWidget()->IsVisible());
		QuickSlot()->bShowOldAmmoCounter = true;
	}, 0.3f);
	Step([this, Gun]
	{
		TestTrue(TEXT("옵션을 켜면 이전 표시가 나온다"), Gun() && Gun()->GetAmmoCounterWidget()->GetRootWidget()->IsVisible());
		Shot(TEXT("old_on.png"));
	}, 0.3f);
	Step([] { QuickSlot()->bShowOldAmmoCounter = false; }, 0.2f);
	for (int32 Index = 0; Index < static_cast<int32>(EQuickSlotStyle::Count); ++Index)
	{
		for (int32 Ammo = 0; Ammo < static_cast<int32>(EQuickSlotAmmoStyle::Count); ++Ammo)
		{
			const FString Name = FString::Printf(TEXT("%c%d"), TEXT('A') + Index, Ammo + 1);
			Step([Index, Ammo]
			{
				QuickSlot()->SetStyle(static_cast<EQuickSlotStyle>(Index));
				QuickSlot()->SetAmmoStyle(static_cast<EQuickSlotAmmoStyle>(Ammo));
			}, 0.3f);
			Step([Name] { Shot(Name + TEXT(".png")); }, 0.2f);
			if (Ammo != 1) { continue; }
			Step([] {}, 0.8f);
			Step([this, Name]
			{
				TestEqual(Name + TEXT(": 쉬는 상태"), QuickSlot()->GetAwakeAlpha(), 0.f);
				Shot(Name + TEXT("_idle.png"));
			}, 0.2f);
		}
	}
	Step([Gun] { QuickSlot()->SetStyle(EQuickSlotStyle::WeaponList); QuickSlot()->SetAmmoStyle(EQuickSlotAmmoStyle::NumberAndBar); if (Gun()) { Gun()->SetAmmo(160, 7); } }, 0.3f);
	Step([] { Shot(TEXT("low.png")); }, 0.2f);
	Step([Gun] { QuickSlot()->WakeUp(); if (Gun()) { Gun()->SetAmmo(160, 0); } }, 0.2f);
	Step([this] { TestEqual(TEXT("빈 탄창"), QuickSlot()->GetAmmo(0).Current, 0); Shot(TEXT("empty.png")); }, 0.2f);
	Step([] { Inventory()->SelectQuickSlot(3); }, 0.6f);
	Step([] { Shot(TEXT("grenade.png")); }, 0.2f);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FQuickSlotLongAmmoTest, FQuickSlotTestBase, "FPS.QuickSlotRuntime.LongAmmo",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FQuickSlotLongAmmoTest::RunTest(const FString& Parameters)
{
	// 이름이 길거나 탄창이 큰 무기를 화면으로 확인한다.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay() && QuickSlot() != nullptr; },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this]
	{
		for (const TCHAR* Path : {
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Flamethrower.BP_PickUp_Flamethrower_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_RocketLauncher.BP_PickUp_RocketLauncher_C"),
			TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Crowbar.BP_PickUp_Crowbar_C") })
		{
			AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			TestTrue(Path, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
		}
		QuickSlot()->SetAmmoStyle(EQuickSlotAmmoStyle::NumberAndRounds);
	}, 3.f);
	for (const int32 SlotIndex : { 0, 1, UInventorySystemComponent::MeleeQuickSlotIndex })
	{
		Step([SlotIndex] { Inventory()->SelectQuickSlot(SlotIndex); }, 1.2f);
		Step([this, SlotIndex]
		{
			const FQuickSlotAmmo& Ammo = QuickSlot()->GetAmmo(SlotIndex);
			TestEqual(TEXT("근접 무기만 탄약이 없다"), Ammo.IsValid(), SlotIndex != UInventorySystemComponent::MeleeQuickSlotIndex);
			UE_LOG(LogTemp, Display, TEXT("LOOK slot %d ammo %d / %d max %d"), SlotIndex + 1, Ammo.Current, Ammo.Reserve, Ammo.Max);
		}, 0.1f);
		for (int32 Index = 0; Index < static_cast<int32>(EQuickSlotStyle::Count); ++Index)
		{
			Step([Index] { QuickSlot()->SetStyle(static_cast<EQuickSlotStyle>(Index)); }, 0.2f);
			Step([SlotIndex, Index] { Shot(FString::Printf(TEXT("%c_slot%d.png"), TEXT('A') + Index, SlotIndex + 1)); }, 0.2f);
		}
	}
	return true;
}

// 탄약이 없는 무기의 발사 버튼을 실제 입력으로 누른다. 오래 걸리므로 나눠서 동시에 실행할 수 있게 했다.
#define EMPTY_TEST(ClassName, Name, ...) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, FQuickSlotEmptyTestBase, "FPS.QuickSlotRuntime." Name, \
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter) \
	bool ClassName::RunTest(const FString& Parameters) { return RunEmpty(__VA_ARGS__); }

class FQuickSlotEmptyTestBase : public FQuickSlotTestBase
{
public:
	using FQuickSlotTestBase::FQuickSlotTestBase;

protected:
	bool RunEmpty(const TArray<TPair<const TCHAR*, int32>>& Guns, bool bGrenade, bool bLook);
};

bool FQuickSlotEmptyTestBase::RunEmpty(const TArray<TPair<const TCHAR*, int32>>& Guns, bool bGrenade, bool bLook)
{
	static int32 Count = 0;
	Count = 0;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay() && QuickSlot() != nullptr; },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this] { Player()->OnFireWithoutAmmo.AddLambda([] { ++Count; }); }, 0.1f);

	const auto Key = [](const FKey& Button, bool bDown) { Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(Button, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
	const auto Press = [Key](const FKey& Button, float Seconds)
	{
		Step([Key, Button] { Count = 0; Key(Button, true); }, Seconds);
		Step([Key, Button] { Key(Button, false); }, 0.2f);
	};
	const auto Give = [this](const TCHAR* Name, int32 SlotIndex)
	{
		const FString Path = FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), Name, Name);
		AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, *Path), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
		TestTrue(Path, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
		Inventory()->SelectQuickSlot(SlotIndex);
	};
	const auto Held = [] { return Inventory()->GetQuickSlotInventory()[FMath::Max(Inventory()->GetCurrentQuickSlotIndex(), 0)].GetItem(); };
	const auto SoundOf = [](AItem* Item, const TCHAR* Property)
	{
		const FObjectPropertyBase* Found = Item ? FindFProperty<FObjectPropertyBase>(Item->GetClass(), Property) : nullptr;
		return Found ? Found->GetObjectPropertyValue_InContainer(Item) : nullptr;
	};

	for (const TPair<const TCHAR*, int32>& Entry : Guns)
	{
		const FString Name = Entry.Key;
		Step([Give, Entry] { Give(Entry.Key, Entry.Value); }, 3.f);
		Step([this, Held, SoundOf, Name]
		{
			AWeapon* Gun = Cast<AWeapon>(Held());
			if (!TestNotNull(Name, Gun)) { return; }
			TestNotNull(Name + TEXT(": 방아쇠 소리"), SoundOf(Gun, TEXT("DryFireSound")));
			Gun->SetAmmo(0, 0);
		}, 0.2f);
		Press(EKeys::LeftMouseButton, 1.f);
		Step([this, Name]
		{
			TestEqual(Name + TEXT(": 오래 눌러도 한 번"), Count, 1);
			TestEqual(Name + TEXT(": 효과가 끝났다"), QuickSlot()->GetEmptyEffectAlpha(), 0.f);
		}, 0.1f);
		Press(EKeys::LeftMouseButton, 0.05f);
		Press(EKeys::LeftMouseButton, 0.05f);
		Step([this, Name] { TestEqual(Name + TEXT(": 다시 누르면 다시"), Count, 1); }, 0.1f);
		Step([Held] { if (AWeapon* Gun = Cast<AWeapon>(Held())) { Gun->SetAmmo(0, 2); } }, 0.1f);
		Press(EKeys::LeftMouseButton, 0.05f);
		Step([this, Held, Name]
		{
			const AWeapon* Gun = Cast<AWeapon>(Held());
			TestTrue(Name + TEXT(": 탄약이 있으면 쏜다"), Gun && Gun->GetLeftAmmoInCurrentMag() < 2);
			TestEqual(Name + TEXT(": 탄약이 있으면 효과가 없다"), Count, 0);
		}, 1.5f);
		Step([Held] { if (AWeapon* Gun = Cast<AWeapon>(Held())) { Gun->SetAmmo(20, 0); } }, 0.1f);
		Press(EKeys::LeftMouseButton, 0.05f);
		Step([] {}, 5.f);
		Step([this, Held, Name]
		{
			const AWeapon* Gun = Cast<AWeapon>(Held());
			TestTrue(Name + TEXT(": 예비 탄약이 있으면 재장전한다"), Gun && Gun->GetLeftAmmoInCurrentMag() > 0);
			TestEqual(Name + TEXT(": 재장전할 때는 효과가 없다"), Count, 0);
		}, 0.1f);
	}

	if (bGrenade)
	{
		// 누른 채로 마지막 탄을 쏘면 한 번 나온다.
		Step([] { Inventory()->SelectQuickSlot(0); }, 3.f);
		Step([Held] { if (AWeapon* Gun = Cast<AWeapon>(Held())) { Gun->SetAmmo(0, 3); } }, 0.1f);
		Press(EKeys::LeftMouseButton, 2.f);
		Step([this, Held]
		{
			const AWeapon* Gun = Cast<AWeapon>(Held());
			TestTrue(TEXT("소총: 남은 탄을 모두 쐈다"), Gun && Gun->GetLeftAmmoInCurrentMag() == 0);
			TestEqual(TEXT("소총: 누른 채로 비면 한 번"), Count, 1);
		}, 0.1f);

		Step([Give] { Give(TEXT("Grenade"), 3); }, 3.f);
		Step([this, Held, SoundOf]
		{
			AThrowableWeapon* Grenade = Cast<AThrowableWeapon>(Held());
			if (!TestNotNull(TEXT("수류탄"), Grenade)) { return; }
			TestNotNull(TEXT("수류탄: 빈손 소리"), SoundOf(Grenade, TEXT("EmptyThrowSound")));
		}, 0.1f);
		Press(EKeys::RightMouseButton, 0.05f);
		Step([this] { TestEqual(TEXT("수류탄: 남아 있으면 조준한다"), Count, 0); }, 0.1f);
		Press(EKeys::RightMouseButton, 0.05f);
		Step([this, Held] { TestTrue(TEXT("수류탄: 0개로 만든다"), Cast<AThrowableWeapon>(Held()) && Cast<AThrowableWeapon>(Held())->SetAmmoForPickup(0)); }, 0.3f);
		for (const FKey& Button : { EKeys::LeftMouseButton, EKeys::RightMouseButton })
		{
			Press(Button, 1.f);
			Step([this, Button] { TestEqual(TEXT("수류탄: 던지기와 조준 모두 한 번 ") + Button.ToString(), Count, 1); }, 0.1f);
		}

	}
	if (!bLook) { return true; }

	// 화면: 총과 투척 무기에서 시작 직후와 흔들리는 중.
	Step([Give] { Give(TEXT("Rifle"), 0); Give(TEXT("Grenade"), 3); }, 3.f);
	Step([]
	{
		if (AWeapon* Gun = Cast<AWeapon>(Inventory()->GetQuickSlotInventory()[0].GetItem())) { Gun->SetAmmo(0, 0); }
		if (AThrowableWeapon* Grenade = Cast<AThrowableWeapon>(Inventory()->GetQuickSlotInventory()[3].GetItem())) { Grenade->SetAmmoForPickup(0); }
	}, 0.1f);
	for (const int32 SlotIndex : { 0, 3 })
	{
		Step([SlotIndex] { Inventory()->SelectQuickSlot(SlotIndex); }, 3.f);
		for (int32 Index = 0; Index < static_cast<int32>(EQuickSlotStyle::Count); ++Index)
		{
			const FString Name = FString::Printf(TEXT("%c_slot%d"), TEXT('A') + Index, SlotIndex + 1);
			Step([Index] { QuickSlot()->EmptyEffectTime = 2.f; QuickSlot()->SetStyle(static_cast<EQuickSlotStyle>(Index)); QuickSlot()->SetAmmoStyle(EQuickSlotAmmoStyle::NumberAndBar); }, 0.3f);
			Step([Name] { Shot(Name + TEXT("_0.png")); }, 0.2f);
			Step([Key] { Key(EKeys::LeftMouseButton, true); }, 0.05f);
			Step([Key, Name] { Key(EKeys::LeftMouseButton, false); Shot(Name + TEXT("_1.png")); }, 0.5f);
			Step([this, Name] { TestTrue(Name + TEXT(": 재생 중"), QuickSlot()->GetEmptyEffectAlpha() > 0.f); Shot(Name + TEXT("_2.png")); }, 1.7f);
		}
	}
	return true;
}

using FEmptyGuns = TArray<TPair<const TCHAR*, int32>>;
EMPTY_TEST(FQuickSlotEmptyGunsTest, "EmptyGuns", FEmptyGuns{ { TEXT("Rifle"), 0 }, { TEXT("ShotGun"), 1 }, { TEXT("Pistol"), 2 } }, true, false)
EMPTY_TEST(FQuickSlotEmptyHeavyTest, "EmptyHeavy", FEmptyGuns{ { TEXT("Flamethrower"), 0 }, { TEXT("RocketLauncher"), 1 }, { TEXT("Flaregun"), 2 } }, false, false)
EMPTY_TEST(FQuickSlotEmptySniperTest, "EmptySniper", FEmptyGuns{ { TEXT("SniperRifle"), 0 } }, false, false)
EMPTY_TEST(FQuickSlotEmptyLookTest, "EmptyLook", FEmptyGuns(), false, true)

#endif
