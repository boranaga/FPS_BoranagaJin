// 실제 게임 화면이 필요한 테스트. -game으로 실행하고, 플레이어 설정이 바뀌므로 -userdir로 저장 위치를 분리한다.
// UnrealEditor-Cmd <프로젝트> <맵> -game -userdir=<임시 폴더> -ExecCmds="Automation RunTests FPS.SettingsRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AudioDevice.h"
#include "AudioThread.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Framework/Application/SlateApplication.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "PlayerUISubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameSettingsConfig.h"
#include "Settings/GameSettingsSubsystem.h"
#include "Sound/AudioSettings.h"
#include "Sound/SoundClass.h"
#include "Tests/AutomationCommon.h"
#include "UI/SettingsEntryWidget.h"
#include "UI/SettingsMenuWidget.h"
#include "UnrealClient.h"

namespace GameSettingsRuntimeTests
{
	constexpr EAutomationTestFlags RuntimeTestFlags = EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	class FTestBase : public FAutomationTestBase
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
	USettingsMenuWidget* Menu() { return Cast<USettingsMenuWidget>(PlayerUI()->GetUIWidget(EUIType::SettingsMenu)); }

	bool Click(const FString& Label)
	{
		USettingsTextButton* Found = nullptr;
		if (USettingsMenuWidget* Widget = Menu())
		{
			Widget->WidgetTree->ForEachWidget([&](UWidget* Child)
			{
				USettingsTextButton* Button = Cast<USettingsTextButton>(Child);
				const UTextBlock* Text = Button ? Cast<UTextBlock>(Button->GetChildAt(0)) : nullptr;
				// ClearChildren으로 떼어낸 버튼은 부모가 없다.
				if (Text && Button->GetParent() && Text->GetText().ToString() == Label) { Found = Button; }
			});
		}
		if (Found) { Found->OnClicked.Broadcast(); }
		return Found != nullptr;
	}

	void PressKey(const FKey& Key)
	{
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
		FSlateApplication::Get().ProcessKeyDownEvent(Event);
		FSlateApplication::Get().ProcessKeyUpEvent(Event);
	}

	void Inject(const TCHAR* Action)
	{
		const UInputAction* Asset = LoadObject<UInputAction>(nullptr, Action);
		LocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->InjectInputForAction(Asset, FInputActionValue(true), {}, {});
	}

	bool HasKey(const TCHAR* Action, const FKey& Key)
	{
		const UInputAction* Asset = LoadObject<UInputAction>(nullptr, Action);
		return LocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->QueryKeysMappedToAction(Asset).Contains(Key);
	}

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("SettingsShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	void Step(TFunction<void()> Action, float Wait = 0.2f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	const TCHAR* JumpAction = TEXT("/Game/BORANAGA/Input/IA_PlayerJump.IA_PlayerJump");
	const TCHAR* CrouchAction = TEXT("/Game/BORANAGA/Input/IA_PlayerCrouch.IA_PlayerCrouch");
	const TCHAR* LeanLeftAction = TEXT("/Game/BORANAGA/Input/IA_LeanLeft.IA_LeanLeft");
}
using namespace GameSettingsRuntimeTests;

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FVitalBarsToggleTest, FTestBase, "FPS.SettingsRuntime.VitalBars", RuntimeTestFlags)
bool FVitalBarsToggleTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));

	auto Check = [this](const TCHAR* What, bool bShown)
	{
		for (const EUIType Type : { EUIType::Health, EUIType::Stamina })
		{
			const UBaseUIWidget* Widget = PlayerUI()->GetUIWidget(Type);
			if (TestNotNull(What, Widget)) { TestEqual(What, Widget->IsVisible(), bShown); }
		}
		const UBaseUIWidget* QuickSlot = PlayerUI()->GetUIWidget(EUIType::QuickSlot);
		TestTrue(TEXT("퀵슬롯은 그대로"), QuickSlot && QuickSlot->IsVisible());
	};
	// 실제 키 입력과 같이 게임 화면에 포커스를 두고, 여러 프레임 동안 눌렀다 뗀다.
	auto PressL = []
	{
		const FKeyEvent Event(EKeys::L, FModifierKeysState(), 0, false, 0, 0);
		Step([Event]
		{
			FSlateApplication::Get().SetAllUserFocusToGameViewport();
			FSlateApplication::Get().ProcessKeyDownEvent(Event);
		});
		Step([Event] { FSlateApplication::Get().ProcessKeyUpEvent(Event); });
	};
	Step([this, Check]
	{
		TestTrue(TEXT("기본 키는 L"), UGameSettingsSubsystem::GetKey(LocalPlayer(), "VitalBars") == EKeys::L);
		Check(TEXT("처음에는 숨겨져 있다"), false);
		Shot(TEXT("VitalBars_Off.png"));
	}, 0.5f);
	PressL();
	Step([Check] { Check(TEXT("L로 켠다"), true); Shot(TEXT("VitalBars_On.png")); }, 0.5f);
	Step([Check]
	{
		// 캐릭터를 다시 조종해도 켜진 상태를 유지한다.
		ACharacterPlayer* Character = Player();
		APlayerController* PC = Controller();
		PC->UnPossess();
		PC->Possess(Character);
		Check(TEXT("다시 조종해도 켜져 있다"), true);
	});
	PressL();
	Step([Check] { Check(TEXT("L로 다시 끈다"), false); });
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGameSettingsInGameTest, FTestBase, "FPS.SettingsRuntime.InGame", RuntimeTestFlags)
bool FGameSettingsInGameTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));

	// ---- 키 설정
	Step([this]
	{
		const ULocalPlayer* LP = LocalPlayer();
		TestTrue(TEXT("기본 점프 키"), UGameSettingsSubsystem::GetKey(LP, "Jump") == EKeys::SpaceBar);
		TestTrue(TEXT("점프를 K로"), UGameSettingsSubsystem::AssignKey(LP, "Jump", EKeys::K));
		TestEqual(TEXT("사격 버튼은 사격과 겹친다"), UGameSettingsSubsystem::FindConflicts(LP, "Interact", EKeys::LeftMouseButton).Num(), 1);
		TestTrue(TEXT("상호작용을 왼쪽 버튼으로"), UGameSettingsSubsystem::AssignKey(LP, "Interact", EKeys::LeftMouseButton));
		TestFalse(TEXT("일시정지 키는 쓸 수 없다"), UGameSettingsSubsystem::AssignKey(LP, "Jump", EKeys::Slash));
		TestEqual(TEXT("재장전과 발사 모드는 처음부터 같은 키"), UGameSettingsSubsystem::FindConflicts(LP, "Reload", EKeys::R).Num(), 0);
	});
	Step([this]
	{
		const ULocalPlayer* LP = LocalPlayer();
		TestTrue(TEXT("입력에 K 적용"), HasKey(JumpAction, EKeys::K) && !HasKey(JumpAction, EKeys::SpaceBar));
		TestTrue(TEXT("사격은 상호작용의 이전 키를 받는다"), UGameSettingsSubsystem::GetKey(LP, "Fire") == EKeys::X);
		for (const TPair<FName, FKey>& Pair : UGameSettingsSubsystem::CaptureKeys(LP))
		{
			if (Pair.Key.ToString().StartsWith(TEXT("Left"))) { TestTrue(Pair.Key.ToString() + TEXT(" 함께 변경"), Pair.Value == EKeys::X); }
		}
		UGameSettingsSubsystem::ResetKeys(LP);
	});
	Step([this] { TestTrue(TEXT("기본값 복원"), HasKey(JumpAction, EKeys::SpaceBar) && UGameSettingsSubsystem::GetKey(LocalPlayer(), "Fire") == EKeys::LeftMouseButton); });

	// ---- 누르고 있기 / 토글
	Step([] { Inject(CrouchAction); });
	Step([this]
	{
		TestFalse(TEXT("누르고 있기: 떼면 일어선다"), Player()->GetPlayerMovementComponent()->IsCrouchPressed());
		UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		Settings->CrouchMode = Settings->LeanMode = EHoldToggleMode::Toggle;
		Inject(CrouchAction);
	});
	Step([this] { TestTrue(TEXT("토글: 떼도 앉아 있다"), Player()->GetPlayerMovementComponent()->IsCrouchPressed()); Inject(JumpAction); });
	Step([this] { TestFalse(TEXT("토글: 점프하면 풀린다"), Player()->GetPlayerMovementComponent()->IsCrouchPressed()); }, 1.5f);
	Step([] { Inject(LeanLeftAction); });
	Step([this] { TestTrue(TEXT("기울이기 토글"), Player()->GetPlayerMovementComponent()->IsLeanLeftHeld()); Inject(LeanLeftAction); });
	Step([this]
	{
		TestFalse(TEXT("기울이기 토글 해제"), Player()->GetPlayerMovementComponent()->IsLeanLeftHeld());
		UFPSGameUserSettings::Get()->FieldOfView = 110.f;
	}, 3.f);
	Step([this]
	{
		const UCameraComponent* Camera = Player()->FindComponentByClass<UCameraComponent>();
		TestNearlyEqual(TEXT("정지 상태의 시야각"), Camera->FieldOfView, 110.f, 1.f);
		UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		Settings->SetToDefaults();
		Settings->bInitialSetupDone = true;
	}, 1.f);

	// ---- 음량
	Step([]
	{
		UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		Settings->MasterVolume = 0.5f;
		Settings->EnemyVolume = 0.5f;
		UGameSettingsSubsystem::Get(Controller())->ApplyPreview();
	}, 1.f);
	Step([this]
	{
		FAudioDeviceHandle Device = Controller()->GetWorld()->GetAudioDevice();
		if (!Device) { AddInfo(TEXT("오디오 장치가 없어 음량은 확인하지 않았다.")); return; }
		const UGameSettingsConfig* Config = GetDefault<UGameSettingsConfig>();
		USoundClass* EnemyClass = Config->EnemyClass.LoadSynchronous();
		USoundClass* SFXClass = Config->SFXClass.LoadSynchronous();
		const TSharedRef<FVector2f, ESPMode::ThreadSafe> Volumes = MakeShared<FVector2f, ESPMode::ThreadSafe>(-1.f, -1.f);
		FAudioDevice* RawDevice = Device.GetAudioDevice();
		FAudioThread::RunCommandOnAudioThread([RawDevice, EnemyClass, SFXClass, Volumes]
		{
			const FSoundClassProperties* Enemy = RawDevice->GetSoundClassCurrentProperties(EnemyClass);
			const FSoundClassProperties* SFX = RawDevice->GetSoundClassCurrentProperties(SFXClass);
			*Volumes = FVector2f(Enemy ? Enemy->Volume : -1.f, SFX ? SFX->Volume : -1.f);
		});
		FAudioCommandFence Fence;
		Fence.BeginFence();
		Fence.Wait();
		TestNearlyEqual(TEXT("몬스터 음량 = 전체 x 몬스터"), Volumes->X, 0.0625f, 0.001f);
		TestNearlyEqual(TEXT("효과음 음량 = 전체"), Volumes->Y, 0.25f, 0.001f);
		TestTrue(TEXT("분류가 없는 소리는 효과음"), GetDefault<UAudioSettings>()->GetDefaultSoundClass() == Config->SFXClass.Get());
		UFPSGameUserSettings::Get()->MasterVolume = 1.f;
		UFPSGameUserSettings::Get()->EnemyVolume = 1.f;
		UGameSettingsSubsystem::Get(Controller())->ApplyPreview();
	});

	// ---- 일시정지와 설정 화면
	Step([this]
	{
		PlayerUI()->OpenPauseMenu();
		TestTrue(TEXT("메뉴가 열려도 게임은 계속된다"), !Controller()->GetWorld()->IsPaused() && PlayerUI()->IsPauseMenuOpened());
		PlayerUI()->OpenSettings();
		TestNotNull(TEXT("설정 화면"), Menu());
	}, 0.5f);
	for (int32 Index = 0; Index < static_cast<int32>(ESettingsTab::Count); ++Index)
	{
		Step([Index] { Menu()->SelectTab(static_cast<ESettingsTab>(Index)); }, 0.5f);
		Step([Index] { Shot(FString::Printf(TEXT("tab%d.png"), Index)); }, 0.5f);
	}
	// 설정 중에 누른 이동 키는 게임에 전달되지 않는다.
	Step([] { FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::W, FModifierKeysState(), 0, false, 0, 0)); });
	Step([this]
	{
		TestFalse(TEXT("설정 중 이동 키"), Controller()->IsInputKeyDown(EKeys::W));
		FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::W, FModifierKeysState(), 0, false, 0, 0));
	});
	// 변경 후 Esc: 확인 창 -> 버리기
	Step([this]
	{
		UFPSGameUserSettings::Get()->MouseSensitivity = 3.f;
		PressKey(EKeys::Escape);
		TestNotNull(TEXT("저장하지 않은 변경이 있으면 닫히지 않는다"), Menu());
	}, 0.5f);
	Step([] { Shot(TEXT("dialog.png")); }, 0.5f);
	Step([this]
	{
		TestTrue(TEXT("버리기"), Click(TEXT("버리기")));
		TestNull(TEXT("설정 화면이 닫힌다"), Menu());
		TestEqual(TEXT("값이 돌아온다"), UFPSGameUserSettings::Get()->MouseSensitivity, 1.f);
		TestTrue(TEXT("일시정지 메뉴로 돌아간다"), PlayerUI()->IsPauseMenuOpened());
	});
	// 화면에서 키 바꾸기 -> 적용
	Step([] { PlayerUI()->OpenSettings(); Menu()->SelectTab(ESettingsTab::Keys); });
	Step([this]
	{
		// 첫 번째 줄(앞으로 이동)의 키 버튼
		USettingsMenuWidget* Widget = Menu();
		TArray<UUserWidget*> Entries;
		UWidgetTree::ForWidgetAndChildren(Widget->WidgetTree->RootWidget, [&](UWidget* Child)
		{
			if (USettingsEntryWidget* Entry = Cast<USettingsEntryWidget>(Child)) { Entries.Add(Entry); }
		});
		USettingsTextButton* KeyButton = nullptr;
		for (UUserWidget* Entry : Entries)
		{
			Entry->WidgetTree->ForEachWidget([&](UWidget* Child) { if (!KeyButton) { KeyButton = Cast<USettingsTextButton>(Child); } });
		}
		if (TestNotNull(TEXT("키 버튼"), KeyButton)) { KeyButton->OnClicked.Broadcast(); }
	});
	Step([this]
	{
		PressKey(EKeys::Escape);
		TestNotNull(TEXT("키 입력 대기 중 Esc는 화면을 닫지 않는다"), Menu());
		TestTrue(TEXT("키는 그대로"), UGameSettingsSubsystem::GetKey(LocalPlayer(), "MoveForward") == EKeys::W);
	});
	Step([this] { TestTrue(TEXT("변경이 없으면 바로 닫힌다"), Click(TEXT("뒤로")) && !Menu()); });
	Step([this]
	{
		PlayerUI()->TogglePauseMenu();
		TestFalse(TEXT("일시정지 메뉴가 닫힌다"), PlayerUI()->IsPauseMenuOpened());
	});

	// ---- 화면 변경 확인
	Step([this]
	{
		PlayerUI()->OpenPauseMenu();
		PlayerUI()->OpenSettings();
		UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		Settings->ConfirmVideoMode();
		Settings->SetFullscreenMode(Settings->GetFullscreenMode() == EWindowMode::Windowed ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		TestTrue(TEXT("적용"), Click(TEXT("적용")));
		TestTrue(TEXT("확인 대기"), Settings->bVideoConfirmPending);
	}, 1.f);
	Step([] { Shot(TEXT("video_confirm.png")); }, 15.f);
	Step([this]
	{
		const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		TestFalse(TEXT("15초 뒤 확인 대기가 끝난다"), Settings->bVideoConfirmPending);
		TestTrue(TEXT("이전 화면 모드로 돌아간다"), Settings->GetFullscreenMode() == Settings->GetLastConfirmedFullscreenMode());
		PlayerUI()->TogglePauseMenu();
		TestNull(TEXT("일시정지 키는 설정 화면부터 닫는다"), Menu());
		TestTrue(TEXT("일시정지 메뉴는 남는다"), PlayerUI()->IsPauseMenuOpened());
		PlayerUI()->ClosePauseMenu();
	});

	// ---- 메뉴를 연 사이 게임이 끝나면 결과 화면만 남는다.
	Step([this]
	{
		PlayerUI()->OpenPauseMenu();
		PlayerUI()->OpenSettings();
		PlayerUI()->OpenGameOverUI(EGameEndReason::Escaped);
		TestTrue(TEXT("결과 화면"), PlayerUI()->IsGameOverUIOpened());
		TestTrue(TEXT("다른 메뉴는 닫힌다"), !Menu() && !PlayerUI()->IsPauseMenuOpened());
	});
	return true;
}

// Save와 Load를 따로 실행해 게임을 다시 켜도 값과 키가 유지되는지 확인한다.
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGameSettingsSaveTest, FTestBase, "FPS.SettingsRestart.Save", RuntimeTestFlags)
bool FGameSettingsSaveTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(5.f));
	Step([this]
	{
		UFPSGameUserSettings::Get()->MouseSensitivity = 2.f;
		UFPSGameUserSettings::Get()->SetRenderScale(75.f);
		UGameSettingsSubsystem::Get(Controller())->ApplyAndSave();
		TestTrue(TEXT("키 변경"), UGameSettingsSubsystem::AssignKey(LocalPlayer(), "Jump", EKeys::K));
		UGameSettingsSubsystem::SaveKeys(LocalPlayer());
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGameSettingsLoadTest, FTestBase, "FPS.SettingsRestart.Load", RuntimeTestFlags)
bool FGameSettingsLoadTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(5.f));
	Step([this]
	{
		TestEqual(TEXT("감도 유지"), UFPSGameUserSettings::Get()->MouseSensitivity, 2.f);
		TestEqual(TEXT("렌더 해상도 유지"), UFPSGameUserSettings::Get()->GetRenderScale(), 75.f);
		TestTrue(TEXT("키가 입력에 적용된다"), HasKey(JumpAction, EKeys::K) && !HasKey(JumpAction, EKeys::SpaceBar));
	});
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGameSettingsMainMenuTest, FTestBase, "FPS.SettingsRuntime.MainMenu", RuntimeTestFlags)
bool FGameSettingsMainMenuTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalPlayer() && PlayerUI()->GetUIWidget(EUIType::MainMenu) != nullptr; },
		[this] { AddError(TEXT("메인 메뉴 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	Step([this] { TestNotNull(TEXT("첫 실행 설정"), Menu()); Shot(TEXT("initial_setup.png")); }, 0.5f);
	Step([this]
	{
		TestTrue(TEXT("완료"), Click(TEXT("완료")));
		TestNull(TEXT("닫힌다"), Menu());
		TestTrue(TEXT("다시 나오지 않는다"), UFPSGameUserSettings::Get()->bInitialSetupDone);
	});
	Step([] { PlayerUI()->OpenSettings(); }, 0.5f);
	Step([] { Shot(TEXT("mainmenu_settings.png")); }, 0.5f);
	Step([this] { PressKey(EKeys::Escape); TestNull(TEXT("Esc로 닫는다"), Menu()); });
	return true;
}

#endif
