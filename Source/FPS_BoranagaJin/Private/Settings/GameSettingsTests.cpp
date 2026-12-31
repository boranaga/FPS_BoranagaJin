#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameKeyBindings.h"
#include "Settings/GameSettingsConfig.h"
#include "UI/SettingsEntryWidget.h"
#include "UI/SettingsMenuWidget.h"

#include "InputCoreTypes.h"
#include "InputMappingContext.h"

namespace
{
	constexpr EAutomationTestFlags TestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	UFPSGameUserSettings* MakeDefaults()
	{
		UFPSGameUserSettings* Settings = NewObject<UFPSGameUserSettings>();
		Settings->SetToDefaults();
		return Settings;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSettingsValuesTest, "FPS.Settings.Values", TestFlags)
bool FGameSettingsValuesTest::RunTest(const FString& Parameters)
{
	UFPSGameUserSettings* Settings = MakeDefaults();
	TestTrue(TEXT("실행 중인 설정 클래스 등록"), UFPSGameUserSettings::Get() != nullptr);

	// 잘못된 ini 값
	Settings->FieldOfView = 500.f;
	Settings->MouseSensitivity = std::numeric_limits<float>::quiet_NaN();
	Settings->MonitorSensitivityMultiplier = 0.f;
	Settings->MasterVolume = -3.f;
	Settings->CrosshairColor = 99;
	Settings->ColorVisionMode = -1;
	Settings->AimMode = static_cast<EHoldToggleMode>(7);
	Settings->ThrowableWheelInput = static_cast<EThrowableWheelInputMode>(7);
	Settings->ValidateSettings();
	TestEqual(TEXT("FOV 최댓값"), Settings->FieldOfView, 110.f);
	TestEqual(TEXT("NaN 감도는 기본값"), Settings->MouseSensitivity, 1.f);
	TestEqual(TEXT("모니터 감도 최솟값"), Settings->MonitorSensitivityMultiplier, FPSSettingRanges::MonitorSensitivity.Min);
	TestEqual(TEXT("음량 최솟값"), Settings->MasterVolume, 0.f);
	TestEqual(TEXT("조준점 색상 범위"), Settings->CrosshairColor, UFPSGameUserSettings::GetCrosshairColors().Num());
	TestEqual(TEXT("색각 보정 범위"), Settings->ColorVisionMode, 0);
	TestTrue(TEXT("알 수 없는 조준 방식은 누르고 있기"), Settings->AimMode == EHoldToggleMode::Hold);
	TestTrue(TEXT("알 수 없는 휠 선택 방식은 마우스 방향"), Settings->ThrowableWheelInput == EThrowableWheelInputMode::MouseDirection);

	// 감도
	Settings->SetToDefaults();
	TestTrue(TEXT("기본 감도는 기존 속도"), Settings->GetLookScale(1.f, 0.f).Equals(FVector2D(1.f, 1.f)));
	TestNearlyEqual(TEXT("90 -> 60 확대 비율"), UFPSGameUserSettings::GetZoomRatio(90.f, 60.f), 0.57735f, 0.001f);
	TestEqual(TEXT("확대가 없으면 1"), UFPSGameUserSettings::GetZoomRatio(90.f, 90.f), 1.f);
	Settings->AdsSensitivityMultiplier = 0.5f;
	Settings->bInvertY = true;
	Settings->MouseYScale = 2.f;
	TestTrue(TEXT("조준 배율, 확대 비율, 반전"), Settings->GetLookScale(0.5f, 1.f).Equals(FVector2D(0.25f, -0.5f)));
	TestTrue(TEXT("조준 배율은 조준할 때만"), Settings->GetLookScale(1.f, 0.f).Equals(FVector2D(1.f, -2.f)));
	Settings->Scope2xSensitivityMultiplier = 0.8f;
	Settings->Scope4xSensitivityMultiplier = 1.f;
	Settings->Scope8xSensitivityMultiplier = 2.f;
	TestTrue(TEXT("레드도트는 일반 조준 배율"), Settings->GetLookScale(1.f, 1.f, 1.f).Equals(FVector2D(0.5f, -1.f)));
	TestTrue(TEXT("2배율"), Settings->GetLookScale(1.f, 1.f, 2.f).Equals(FVector2D(0.4f, -0.8f)));
	TestTrue(TEXT("4배율"), Settings->GetLookScale(1.f, 1.f, 4.f).Equals(FVector2D(0.25f, -0.5f)));
	TestTrue(TEXT("8배율"), Settings->GetLookScale(1.f, 1.f, 8.f).Equals(FVector2D(0.25f, -0.5f)));
	TestTrue(TEXT("조준경 배율도 조준할 때만"), Settings->GetLookScale(1.f, 0.f, 8.f).Equals(FVector2D(1.f, -2.f)));
	Settings->bAdsFovCompensation = false;
	TestTrue(TEXT("보정을 꺼도 조준경 배율은 적용"), Settings->GetLookScale(1.f, 1.f, 8.f).Equals(FVector2D(2.f, -4.f)));
	TestTrue(TEXT("보정 끔"), Settings->GetLookScale(0.5f, 0.f).Equals(FVector2D(1.f, -2.f)));

	TestEqual(TEXT("음량 0"), UFPSGameUserSettings::VolumeToGain(0.f), 0.f);
	TestEqual(TEXT("음량 1"), UFPSGameUserSettings::VolumeToGain(1.f), 1.f);
	TestEqual(TEXT("음량 곡선"), UFPSGameUserSettings::VolumeToGain(0.5f), 0.25f);

	// 되돌리기에 쓰는 복사와 비교
	UFPSGameUserSettings* Copy = MakeDefaults();
	TestFalse(TEXT("다른 값"), Copy->HasSameValues(*Settings));
	Copy->CopyValuesFrom(*Settings);
	TestTrue(TEXT("복사하면 같다"), Copy->HasSameValues(*Settings));
	Copy->SetShadowQuality(0);
	TestFalse(TEXT("품질 변경도 감지"), Copy->HasSameValues(*Settings));

	// 렌더 해상도 '자동'은 다른 화면 설정을 바꿔도 유지된다.
	Settings->SetToDefaults();
	TestEqual(TEXT("기본 렌더 해상도는 자동"), Settings->GetRenderScale(), 0.f);
	Settings->SetOverallScalabilityLevel(1);
	Settings->SetScreenSize(FIntPoint(1280, 720));
	TestEqual(TEXT("자동 유지"), Settings->GetRenderScale(), 0.f);

	Settings->SetFrameRateLimit(0.f);
	Settings->bMenuOpen = true;
	TestEqual(TEXT("메뉴 프레임 제한"), Settings->GetEffectiveFrameRateLimit(), UFPSGameUserSettings::MenuFrameRateLimit);
	Settings->SetFrameRateLimit(30.f);
	TestEqual(TEXT("더 낮은 제한은 유지"), Settings->GetEffectiveFrameRateLimit(), 30.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSettingsRowsTest, "FPS.Settings.Rows", TestFlags)
bool FGameSettingsRowsTest::RunTest(const FString& Parameters)
{
	const UFPSGameUserSettings* Defaults = MakeDefaults();
	for (int32 Index = 0; Index <= static_cast<int32>(ESettingsTab::InitialSetup); ++Index)
	{
		const TArray<FSettingRow> Rows = USettingsMenuWidget::BuildRows(static_cast<ESettingsTab>(Index));
		TestTrue(TEXT("빈 탭이 없다"), Rows.Num() > 0);
		for (const FSettingRow& Row : Rows)
		{
			if (!Row.Get) { continue; }
			const FString Name = Row.Label.ToString();
			UFPSGameUserSettings* Settings = MakeDefaults();
			if (Row.Type == ESettingRowType::Choice)
			{
				TestTrue(Name + TEXT(": 기본값이 선택지에 있다"), Row.Options.IsValidIndex(FMath::RoundToInt(Row.Get(*Defaults))));
				// 해상도는 테두리 없는 창에서 바탕 화면 값을 보여 준다.
				if (Row.IsEnabled && !Row.IsEnabled(*Settings)) { Settings->SetFullscreenMode(EWindowMode::Windowed); }
				for (int32 Option = 0; Option < Row.Options.Num(); ++Option)
				{
					Row.Set(*Settings, Option);
					TestEqual(Name + TEXT(": 선택한 값이 유지된다"), FMath::RoundToInt(Row.Get(*Settings)), Option);
				}
			}
			else if (Row.Type == ESettingRowType::Slider)
			{
				for (const float Value : { Row.Min, Row.Max })
				{
					Row.Set(*Settings, Value);
					Settings->ValidateSettings();
					TestEqual(Name + TEXT(": 슬라이더 양 끝이 유효하다"), Row.Get(*Settings), Value);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSettingsKeyBindingAssetTest, "FPS.Settings.KeyBindingAssets", TestFlags)
bool FGameSettingsKeyBindingAssetTest::RunTest(const FString& Parameters)
{
	TMap<FName, FKey> Mapped;
	for (const TSoftObjectPtr<UInputMappingContext>& Context : GetDefault<UGameSettingsConfig>()->RemappableContexts)
	{
		const UInputMappingContext* Loaded = Context.LoadSynchronous();
		if (!TestNotNull(*Context.ToString(), Loaded)) { continue; }
		for (const FEnhancedActionKeyMapping& Mapping : Loaded->GetMappings())
		{
			if (!Mapping.IsPlayerMappable()) { continue; }
			const FName Name = Mapping.GetMappingName();
			const FKey* Existing = Mapped.Find(Name);
			TestTrue(Name.ToString() + TEXT(": 같은 이름은 같은 키"), !Existing || *Existing == Mapping.Key);
			Mapped.Add(Name, Mapping.Key);
		}
	}
	TSet<FName> Used;
	for (const FGameKeyBindingRow& Row : GameKeyBindings::GetRows())
	{
		for (const FName Name : Row.MappingNames)
		{
			const FKey* Key = Mapped.Find(Name);
			if (TestNotNull(*(Name.ToString() + TEXT(": IMC에 매핑이 있다")), Key))
			{
				TestTrue(Name.ToString() + TEXT(": 같은 줄은 같은 기본 키"), *Key == Mapped[Row.MappingNames[0]]);
			}
			Used.Add(Name);
		}
	}
	for (const TPair<FName, FKey>& Pair : Mapped) { TestTrue(Pair.Key.ToString() + TEXT(": 설정 화면에 나온다"), Used.Contains(Pair.Key)); }

	TestTrue(TEXT("마우스 옆 버튼 허용"), GameKeyBindings::IsBindableKey(EKeys::ThumbMouseButton));
	for (const FKey& Key : { EKeys::Escape, EKeys::MouseScrollUp, EKeys::MouseX, EKeys::Gamepad_FaceButton_Bottom, EKeys::Invalid })
	{
		TestFalse(Key.ToString() + TEXT(" 금지"), GameKeyBindings::IsBindableKey(Key));
	}
	return true;
}

#endif
