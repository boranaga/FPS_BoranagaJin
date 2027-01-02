// 설정 화면의 탭별 항목 정의. 항목을 추가할 때는 이 파일과 UFPSGameUserSettings만 고치면 된다.

#include "UI/SettingsMenuWidget.h"

#include "Kismet/KismetSystemLibrary.h"
#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameKeyBindings.h"
#include "UI/SettingsEntryWidget.h"

#define LOCTEXT_NAMESPACE "SettingsMenu"

namespace
{
	using FSettings = UFPSGameUserSettings;

	FSettingRow Header(const FText& Label)
	{
		FSettingRow Row;
		Row.Label = Label;
		return Row;
	}

	FSettingRow Slider(const FText& Label, float FSettings::* Value, const FFPSSettingRange& Range, float Step, bool bPercent, const FText& Description)
	{
		FSettingRow Row;
		Row.Type = ESettingRowType::Slider;
		Row.Label = Label;
		Row.Description = Description;
		Row.Min = Range.Min;
		Row.Max = Range.Max;
		Row.Step = Step;
		Row.bPercent = bPercent;
		Row.Get = [Value](const FSettings& Settings) { return Settings.*Value; };
		Row.Set = [Value](FSettings& Settings, float NewValue) { Settings.*Value = NewValue; };
		return Row;
	}

	FSettingRow Percent(const FText& Label, float FSettings::* Value, const FText& Description)
	{
		return Slider(Label, Value, FPSSettingRanges::Unit, 0.01f, true, Description);
	}

	FSettingRow Choice(const FText& Label, TArray<FText> Options, const FText& Description,
		TFunction<int32(const FSettings&)> Get, TFunction<void(FSettings&, int32)> Set)
	{
		FSettingRow Row;
		Row.Type = ESettingRowType::Choice;
		Row.Label = Label;
		Row.Description = Description;
		Row.Options = MoveTemp(Options);
		Row.Get = [Get](const FSettings& Settings) { return static_cast<float>(Get(Settings)); };
		Row.Set = [Set](FSettings& Settings, float Value) { Set(Settings, FMath::RoundToInt(Value)); };
		return Row;
	}

	FSettingRow Toggle(const FText& Label, bool FSettings::* Value, const FText& Description)
	{
		return Choice(Label, { LOCTEXT("Off", "끔"), LOCTEXT("On", "켬") }, Description,
			[Value](const FSettings& Settings) { return Settings.*Value ? 1 : 0; },
			[Value](FSettings& Settings, int32 Index) { Settings.*Value = Index != 0; });
	}

	FSettingRow HoldToggle(const FText& Label, EHoldToggleMode FSettings::* Value, const FText& Description)
	{
		return Choice(Label, { LOCTEXT("Hold", "누르고 있기"), LOCTEXT("Toggle", "토글") }, Description,
			[Value](const FSettings& Settings) { return static_cast<int32>(Settings.*Value); },
			[Value](FSettings& Settings, int32 Index) { Settings.*Value = static_cast<EHoldToggleMode>(Index); });
	}

	TArray<FText> QualityLevels()
	{
		return { LOCTEXT("Low", "낮음"), LOCTEXT("Medium", "중간"), LOCTEXT("High", "높음"), LOCTEXT("Epic", "최상") };
	}

	FSettingRow Quality(const FText& Label, int32 (UGameUserSettings::* Get)() const, void (UGameUserSettings::* Set)(int32), const FText& Description)
	{
		return Choice(Label, QualityLevels(), Description,
			[Get](const FSettings& Settings) { return FMath::Min((Settings.*Get)(), 3); },
			[Set](FSettings& Settings, int32 Index) { (Settings.*Set)(Index); });
	}

	FText ResolutionText(const FIntPoint& Size)
	{
		return FText::FromString(FString::Printf(TEXT("%d x %d"), Size.X, Size.Y));
	}

	FSettingRow Resolution()
	{
		TArray<FIntPoint> Sizes;
		UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
		if (const FSettings* Settings = FSettings::Get())
		{
			for (const FIntPoint& Size : { Settings->GetScreenResolution(), Settings->GetDesktopResolution() })
			{
				if (Size.X > 0 && Size.Y > 0) { Sizes.AddUnique(Size); }
			}
		}
		Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });

		TArray<FText> Options;
		for (const FIntPoint& Size : Sizes) { Options.Add(ResolutionText(Size)); }
		FSettingRow Row = Choice(LOCTEXT("Resolution", "해상도"), MoveTemp(Options),
			LOCTEXT("ResolutionDesc", "테두리 없는 창에서는 바탕 화면 해상도를 사용합니다. 성능을 높이려면 그래픽 탭의 렌더 해상도를 낮추세요."),
			[Sizes](const FSettings& Settings)
			{
				const bool bBorderless = Settings.GetFullscreenMode() == EWindowMode::WindowedFullscreen;
				return Sizes.IndexOfByKey(bBorderless ? Settings.GetDesktopResolution() : Settings.GetScreenResolution());
			},
			[Sizes](FSettings& Settings, int32 Index)
			{
				if (Sizes.IsValidIndex(Index)) { Settings.SetScreenSize(Sizes[Index]); }
			});
		Row.IsEnabled = [](const FSettings& Settings) { return Settings.GetFullscreenMode() != EWindowMode::WindowedFullscreen; };
		return Row;
	}

	/** Values에 없는 값은 가장 가까운 선택지로 보여 준다. */
	int32 NearestIndex(TConstArrayView<float> Values, float Value)
	{
		int32 Best = 0;
		for (int32 Index = 1; Index < Values.Num(); ++Index)
		{
			if (FMath::Abs(Values[Index] - Value) < FMath::Abs(Values[Best] - Value)) { Best = Index; }
		}
		return Best;
	}

	FSettingRow RenderScale()
	{
		static const float Scales[] = { 50.f, 58.f, 67.f, 75.f, 85.f, 100.f };
		TArray<FText> Options = { LOCTEXT("Auto", "자동") };
		for (const float Scale : Scales) { Options.Add(FText::FromString(FString::Printf(TEXT("%.0f%%"), Scale))); }
		return Choice(LOCTEXT("RenderScale", "렌더 해상도"), MoveTemp(Options),
			LOCTEXT("RenderScaleDesc", "3D 화면을 그리는 해상도입니다. 낮추면 프레임이 올라가지만 흐려집니다. UI 선명도는 바뀌지 않습니다."),
			[](const FSettings& Settings) { return Settings.GetRenderScale() <= 0.f ? 0 : NearestIndex(Scales, Settings.GetRenderScale()) + 1; },
			[](FSettings& Settings, int32 Index) { Settings.SetRenderScale(Index <= 0 ? 0.f : Scales[Index - 1]); });
	}

	FSettingRow FrameLimit()
	{
		static const float Limits[] = { 30.f, 60.f, 120.f, 144.f, 165.f, 240.f };
		TArray<FText> Options;
		for (const float Limit : Limits) { Options.Add(FText::AsNumber(FMath::RoundToInt(Limit))); }
		Options.Add(LOCTEXT("Unlimited", "무제한"));
		return Choice(LOCTEXT("FrameLimit", "프레임 제한"), MoveTemp(Options), LOCTEXT("FrameLimitDesc", "초당 최대 프레임 수입니다."),
			[](const FSettings& Settings) { return Settings.GetFrameRateLimit() <= 0.f ? static_cast<int32>(UE_ARRAY_COUNT(Limits)) : NearestIndex(Limits, Settings.GetFrameRateLimit()); },
			[](FSettings& Settings, int32 Index) { Settings.SetFrameRateLimit(Index < UE_ARRAY_COUNT(Limits) ? Limits[Index] : 0.f); });
	}

	void AddGamma(TArray<FSettingRow>& Rows)
	{
		Rows.Add(Slider(LOCTEXT("Gamma", "밝기"), &FSettings::DisplayGamma, FPSSettingRanges::Gamma, 0.05f, false,
			LOCTEXT("GammaDesc", "왼쪽 네모는 보이지 않고 가운데 네모는 겨우 보이도록 맞추세요. 적이 빛을 감지하는 능력에는 영향이 없습니다.")));
		FSettingRow Calibration;
		Calibration.Type = ESettingRowType::Calibration;
		Calibration.Description = Rows.Last().Description;
		Rows.Add(Calibration);
	}

	FSettingRow ShakeRow()
	{
		return Percent(LOCTEXT("Shake", "카메라 흔들림"), &FSettings::CameraShakeScale,
			LOCTEXT("ShakeDesc", "발사, 피격, 착지, 이동 때의 화면 흔들림 세기입니다. 무기 반동은 바뀌지 않습니다."));
	}

	FSettingRow FlashRow()
	{
		return Toggle(LOCTEXT("ReduceFlashes", "섬광 완화"), &FSettings::bReduceFlashes,
			LOCTEXT("ReduceFlashesDesc", "섬광탄의 흰 화면을 어두운 회색으로 바꾸고 사이렌 불빛을 느리고 약하게 만듭니다."));
	}
}

TArray<FSettingRow> USettingsMenuWidget::BuildRows(ESettingsTab Tab)
{
	TArray<FSettingRow> Rows;
	switch (Tab)
	{
	case ESettingsTab::Display:
		Rows.Add(Choice(LOCTEXT("WindowMode", "화면 모드"),
			{ LOCTEXT("Fullscreen", "전체 화면"), LOCTEXT("Borderless", "테두리 없는 창"), LOCTEXT("Windowed", "창 모드") },
			LOCTEXT("WindowModeDesc", "적용한 뒤 15초 안에 확인하지 않으면 이전 화면으로 돌아갑니다."),
			[](const FSettings& Settings) { return static_cast<int32>(Settings.GetFullscreenMode()); },
			[](FSettings& Settings, int32 Index)
			{
				const float Scale = Settings.GetRenderScale();
				Settings.SetFullscreenMode(static_cast<EWindowMode::Type>(Index));
				Settings.SetRenderScale(Scale);
			}));
		Rows.Add(Resolution());
		Rows.Add(Choice(LOCTEXT("VSync", "수직 동기화"), { LOCTEXT("Off", "끔"), LOCTEXT("On", "켬") },
			LOCTEXT("VSyncDesc", "화면 찢어짐을 막습니다. 입력 지연이 늘어날 수 있습니다."),
			[](const FSettings& Settings) { return Settings.IsVSyncEnabled() ? 1 : 0; },
			[](FSettings& Settings, int32 Index) { Settings.SetVSyncEnabled(Index != 0); }));
		Rows.Add(FrameLimit());
		Rows.Add(Toggle(LOCTEXT("MenuFrameLimit", "메뉴 프레임 제한"), &FSettings::bLimitMenuFrameRate,
			LOCTEXT("MenuFrameLimitDesc", "메뉴에서는 60프레임으로 제한해 발열과 소음을 줄입니다.")));
		AddGamma(Rows);
		Rows.Add(Slider(LOCTEXT("FOV", "시야각"), &FSettings::FieldOfView, FPSSettingRanges::FieldOfView, 1.f, false,
			LOCTEXT("FOVDesc", "화면에 보이는 범위입니다. 조준할 때의 확대 배율은 바뀌지 않습니다.")));
		break;

	case ESettingsTab::Graphics:
	{
		FSettingRow Overall = Choice(LOCTEXT("Overall", "전체 품질"), QualityLevels(), LOCTEXT("OverallDesc", "아래 품질 항목을 한꺼번에 바꿉니다."),
			[](const FSettings& Settings) { return FMath::Min(Settings.GetOverallScalabilityLevel(), 3); },
			[](FSettings& Settings, int32 Index) { if (Index >= 0) { Settings.SetOverallScalabilityLevel(Index); } });
		Overall.CustomText = LOCTEXT("Custom", "사용자 지정");
		Rows.Add(Overall);
		FSettingRow Detect;
		Detect.Type = ESettingRowType::Button;
		Detect.Label = LOCTEXT("AutoDetect", "자동 감지");
		Detect.Description = LOCTEXT("AutoDetectDesc", "이 컴퓨터의 성능을 측정해 품질 단계를 고릅니다. 잠시 화면이 멈출 수 있습니다.");
		Rows.Add(Detect);
		Rows.Add(RenderScale());

		Rows.Add(Header(LOCTEXT("QualityHeader", "세부 품질")));
		Rows.Add(Quality(LOCTEXT("Shadow", "그림자"), &FSettings::GetShadowQuality, &FSettings::SetShadowQuality, LOCTEXT("ShadowDesc", "그림자의 선명도와 거리입니다. 프레임에 큰 영향을 줍니다.")));
		Rows.Add(Quality(LOCTEXT("GI", "전역 조명"), &FSettings::GetGlobalIlluminationQuality, &FSettings::SetGlobalIlluminationQuality, LOCTEXT("GIDesc", "벽과 바닥에 반사된 빛의 품질입니다. 낮은 단계에서는 어두운 곳의 밝기가 달라질 수 있습니다.")));
		Rows.Add(Quality(LOCTEXT("Reflection", "반사"), &FSettings::GetReflectionQuality, &FSettings::SetReflectionQuality, LOCTEXT("ReflectionDesc", "바닥과 금속에 비치는 반사의 품질입니다.")));
		Rows.Add(Quality(LOCTEXT("Texture", "텍스처"), &FSettings::GetTextureQuality, &FSettings::SetTextureQuality, LOCTEXT("TextureDesc", "표면의 선명도입니다. 그래픽 메모리가 부족하면 낮추세요.")));
		Rows.Add(Quality(LOCTEXT("Effects", "효과"), &FSettings::GetVisualEffectQuality, &FSettings::SetVisualEffectQuality, LOCTEXT("EffectsDesc", "연기, 폭발, 불꽃의 품질입니다.")));
		Rows.Add(Quality(LOCTEXT("PostProcess", "후처리"), &FSettings::GetPostProcessingQuality, &FSettings::SetPostProcessingQuality, LOCTEXT("PostProcessDesc", "블룸, 앰비언트 오클루전 같은 화면 효과의 품질입니다.")));
		Rows.Add(Quality(LOCTEXT("AntiAliasing", "안티앨리어싱"), &FSettings::GetAntiAliasingQuality, &FSettings::SetAntiAliasingQuality, LOCTEXT("AntiAliasingDesc", "계단 현상과 어른거림을 줄입니다.")));
		Rows.Add(Quality(LOCTEXT("ViewDistance", "시야 거리"), &FSettings::GetViewDistanceQuality, &FSettings::SetViewDistanceQuality, LOCTEXT("ViewDistanceDesc", "멀리 있는 물체를 보여 주는 거리입니다.")));
		Rows.Add(Quality(LOCTEXT("Shading", "셰이딩"), &FSettings::GetShadingQuality, &FSettings::SetShadingQuality, LOCTEXT("ShadingDesc", "표면 재질 계산의 품질입니다.")));

		Rows.Add(Header(LOCTEXT("EffectHeader", "화면 효과")));
		Rows.Add(Toggle(LOCTEXT("MotionBlur", "모션 블러"), &FSettings::bMotionBlur, LOCTEXT("MotionBlurDesc", "빠르게 움직일 때 화면을 흐리게 합니다. 멀미가 난다면 끄세요.")));
		Rows.Add(Toggle(LOCTEXT("DOF", "피사계 심도"), &FSettings::bDepthOfField, LOCTEXT("DOFDesc", "초점 밖의 배경을 흐리게 합니다.")));
		Rows.Add(Toggle(LOCTEXT("Fog", "볼류메트릭 안개"), &FSettings::bVolumetricFog, LOCTEXT("FogDesc", "손전등 빛줄기가 보이는 안개입니다. 끄면 빛줄기가 보이지 않지만 적은 여전히 빛을 감지합니다.")));
		break;
	}

	case ESettingsTab::Controls:
		Rows.Add(Header(LOCTEXT("MouseHeader", "마우스")));
		Rows.Add(Slider(LOCTEXT("Sensitivity", "마우스 감도"), &FSettings::MouseSensitivity, FPSSettingRanges::Sensitivity, 0.01f, false, LOCTEXT("SensitivityDesc", "시점이 움직이는 속도입니다. 숫자를 직접 입력할 수도 있습니다.")));
		Rows.Add(Slider(LOCTEXT("YScale", "세로 감도 배율"), &FSettings::MouseYScale, FPSSettingRanges::YScale, 0.01f, false, LOCTEXT("YScaleDesc", "세로 방향 감도만 따로 조절합니다.")));
		Rows.Add(Slider(LOCTEXT("AdsSensitivity", "조준 감도 배율"), &FSettings::AdsSensitivityMultiplier, FPSSettingRanges::AdsSensitivity, 0.01f, false, LOCTEXT("AdsSensitivityDesc", "기계식 조준기나 레드도트 사이트로 조준할 때 감도에 곱하는 값입니다.")));
		Rows.Add(Slider(LOCTEXT("Scope2xSensitivity", "2배율 조준경 감도 배율"), &FSettings::Scope2xSensitivityMultiplier, FPSSettingRanges::AdsSensitivity, 0.01f, false, LOCTEXT("Scope2xSensitivityDesc", "2배율 조준경으로 조준할 때 감도에 곱하는 값입니다.")));
		Rows.Add(Slider(LOCTEXT("Scope4xSensitivity", "4배율 조준경 감도 배율"), &FSettings::Scope4xSensitivityMultiplier, FPSSettingRanges::AdsSensitivity, 0.01f, false, LOCTEXT("Scope4xSensitivityDesc", "4배율 조준경으로 조준할 때 감도에 곱하는 값입니다.")));
		Rows.Add(Slider(LOCTEXT("Scope8xSensitivity", "8배율 조준경 감도 배율"), &FSettings::Scope8xSensitivityMultiplier, FPSSettingRanges::AdsSensitivity, 0.01f, false, LOCTEXT("Scope8xSensitivityDesc", "8배율 조준경으로 조준할 때 감도에 곱하는 값입니다.")));
		Rows.Add(Toggle(LOCTEXT("AdsComp", "조준 감도 시야각 보정"), &FSettings::bAdsFovCompensation, LOCTEXT("AdsCompDesc", "확대한 만큼 감도를 낮춰 화면에서 같은 속도로 느껴지게 합니다. 조준경 배율에도 적용됩니다.")));
		Rows.Add(Slider(LOCTEXT("MonitorSensitivity", "모니터 조작 감도 배율"), &FSettings::MonitorSensitivityMultiplier, FPSSettingRanges::MonitorSensitivity, 0.01f, false, LOCTEXT("MonitorSensitivityDesc", "CCTV 같은 모니터 화면을 보며 조작할 때 마우스 감도에 곱하는 값입니다.")));
		Rows.Add(Toggle(LOCTEXT("InvertY", "Y축 반전"), &FSettings::bInvertY, LOCTEXT("InvertYDesc", "마우스를 위로 움직이면 아래를 봅니다.")));
		Rows.Add(Header(LOCTEXT("HoldHeader", "누르고 있기 / 토글")));
		Rows.Add(HoldToggle(LOCTEXT("AimMode", "조준 방식"), &FSettings::AimMode, LOCTEXT("AimModeDesc", "토글은 한 번 누르면 조준하고 다시 누르면 풉니다.")));
		Rows.Add(HoldToggle(LOCTEXT("CrouchMode", "앉기 방식"), &FSettings::CrouchMode, LOCTEXT("CrouchModeDesc", "토글로 앉은 상태에서 점프나 달리기를 누르면 일어섭니다.")));
		Rows.Add(HoldToggle(LOCTEXT("SprintMode", "달리기 방식"), &FSettings::SprintMode, LOCTEXT("SprintModeDesc", "토글은 이동을 멈추면 풀립니다.")));
		Rows.Add(HoldToggle(LOCTEXT("LeanMode", "기울이기 방식"), &FSettings::LeanMode, LOCTEXT("LeanModeDesc", "토글은 같은 방향을 다시 누르면 풀립니다.")));
		Rows.Add(Header(LOCTEXT("PanelHeader", "조작 패널")));
		Rows.Add(Choice(LOCTEXT("PanelInput", "버튼 누르기"), { LOCTEXT("PanelClick", "마우스 클릭"), LOCTEXT("PanelInteract", "상호작용 키") },
			LOCTEXT("PanelInputDesc", "엘리베이터 같은 조작 패널에서 조준한 버튼을 누르는 방법입니다. 마우스 클릭을 고르면 패널을 보는 동안 왼쪽 버튼으로 사격하지 않습니다."),
			[](const FSettings& Settings) { return static_cast<int32>(Settings.ControlPanelInput); },
			[](FSettings& Settings, int32 Index) { Settings.ControlPanelInput = static_cast<EControlPanelInputMode>(Index); }));
		Rows.Add(Header(LOCTEXT("WheelHeader", "투척 무기 휠")));
		Rows.Add(Choice(LOCTEXT("WheelInput", "무기 선택 방식"), { LOCTEXT("WheelDirection", "마우스 방향"), LOCTEXT("WheelCursor", "커서 위치") },
			LOCTEXT("WheelInputDesc", "마우스 방향은 커서 없이 마우스를 움직인 쪽의 무기를 고릅니다. 커서 위치는 화면에 보이는 커서로 무기를 가리킵니다."),
			[](const FSettings& Settings) { return static_cast<int32>(Settings.ThrowableWheelInput); },
			[](FSettings& Settings, int32 Index) { Settings.ThrowableWheelInput = static_cast<EThrowableWheelInputMode>(Index); }));
		break;

	case ESettingsTab::Keys:
	{
		FString Category;
		for (const FGameKeyBindingRow& Binding : GameKeyBindings::GetRows())
		{
			if (Binding.Category.ToString() != Category)
			{
				Category = Binding.Category.ToString();
				Rows.Add(Header(Binding.Category));
			}
			FSettingRow Row;
			Row.Type = ESettingRowType::Key;
			Row.Label = Binding.Label;
			Row.Description = LOCTEXT("KeyDesc", "키를 누른 뒤 새 키나 마우스 버튼을 입력하세요. Esc를 누르면 취소합니다.");
			Row.KeyId = Binding.Id;
			Rows.Add(Row);
		}
		break;
	}

	case ESettingsTab::Audio:
		Rows.Add(Percent(LOCTEXT("Master", "전체 음량"), &FSettings::MasterVolume, LOCTEXT("MasterDesc", "모든 소리의 크기입니다.")));
		Rows.Add(Percent(LOCTEXT("SFX", "효과음"), &FSettings::SFXVolume, LOCTEXT("SFXDesc", "무기, 폭발, 발소리, 문, 아이템 소리입니다.")));
		Rows.Add(Percent(LOCTEXT("Enemy", "몬스터"), &FSettings::EnemyVolume, LOCTEXT("EnemyDesc", "몬스터 소리는 위치와 상태를 알려 줍니다. 낮추면 불리해질 수 있습니다.")));
		Rows.Add(Percent(LOCTEXT("Ambience", "환경음"), &FSettings::AmbienceVolume, LOCTEXT("AmbienceDesc", "사이렌 같은 주변 소리입니다.")));
		Rows.Add(Percent(LOCTEXT("UIVolume", "UI"), &FSettings::UIVolume, LOCTEXT("UIVolumeDesc", "메뉴와 버튼 소리입니다.")));
		Rows.Add(Percent(LOCTEXT("Music", "음악"), &FSettings::MusicVolume, LOCTEXT("MusicDesc", "배경 음악입니다.")));
		Rows.Add(Toggle(LOCTEXT("MuteUnfocused", "비활성 창에서 음소거"), &FSettings::bMuteWhenUnfocused, LOCTEXT("MuteUnfocusedDesc", "다른 창을 쓰는 동안 게임 소리를 끕니다.")));
		break;

	case ESettingsTab::Gameplay:
		Rows.Add(Toggle(LOCTEXT("Crosshair", "조준점 표시"), &FSettings::bShowCrosshair, LOCTEXT("CrosshairDesc", "화면 가운데의 조준점입니다. 명중 표시는 계속 보입니다.")));
		Rows.Add(Choice(LOCTEXT("CrosshairColor", "조준점 색상"),
			{ LOCTEXT("ColorDefault", "무기 기본"), LOCTEXT("White", "흰색"), LOCTEXT("Green", "초록"), LOCTEXT("Yellow", "노랑"), LOCTEXT("Sky", "하늘"), LOCTEXT("Magenta", "자홍") },
			LOCTEXT("CrosshairColorDesc", "배경과 구분되는 색을 고르세요."),
			[](const FSettings& Settings) { return Settings.CrosshairColor; },
			[](FSettings& Settings, int32 Index) { Settings.CrosshairColor = Index; }));
		// 순서는 ENightVisionViewShape와 같다.
		Rows.Add(Choice(LOCTEXT("NightVisionShape", "야간 투시경 화면 모양"),
			{ LOCTEXT("NVItemDefault", "아이템 기본"), LOCTEXT("NVFullScreen", "전체 화면"), LOCTEXT("NVMonocular", "단안"), LOCTEXT("NVBinocular", "쌍안"),
				LOCTEXT("NVPanoramic", "파노라마 3안"), LOCTEXT("NVQuad", "파노라마 4안"), LOCTEXT("NVGoggles", "고글") },
			LOCTEXT("NightVisionShapeDesc", "야간 투시경을 켰을 때 렌즈로 보이는 범위입니다. 켜 둔 상태에서 바꾸면 바로 적용됩니다."),
			[](const FSettings& Settings) { return static_cast<int32>(Settings.NightVisionViewShape); },
			[](FSettings& Settings, int32 Index) { Settings.NightVisionViewShape = static_cast<ENightVisionViewShape>(Index); }));
		break;

	case ESettingsTab::Accessibility:
	{
		Rows.Add(ShakeRow());
		Rows.Add(Percent(LOCTEXT("Bob", "화면 보빙"), &FSettings::HeadBobScale, LOCTEXT("BobDesc", "걷거나 달릴 때 화면이 위아래로 움직이는 정도입니다.")));
		Rows.Add(FlashRow());
		Rows.Add(Choice(LOCTEXT("GasMaskFog", "방독면 김 서림"), { LOCTEXT("Off", "끔"), LOCTEXT("Weak", "약하게"), LOCTEXT("Normal", "보통") },
			LOCTEXT("GasMaskFogDesc", "방독면을 썼을 때 숨에 맞춰 유리창 가장자리에 서리는 김의 진하기입니다."),
			[](const FSettings& Settings) { return FMath::RoundToInt(Settings.GasMaskFogScale * 2.f); },
			[](FSettings& Settings, int32 Index) { Settings.GasMaskFogScale = Index * 0.5f; }));
		Rows.Add(Choice(LOCTEXT("ColorVision", "색각 보정"),
			{ LOCTEXT("Off", "끔"), LOCTEXT("Deuteranope", "녹색약"), LOCTEXT("Protanope", "적색약"), LOCTEXT("Tritanope", "청색약") },
			LOCTEXT("ColorVisionDesc", "구분하기 어려운 색을 다른 색으로 옮깁니다."),
			[](const FSettings& Settings) { return Settings.ColorVisionMode; },
			[](FSettings& Settings, int32 Index) { Settings.ColorVisionMode = Index; }));
		FSettingRow Severity = Percent(LOCTEXT("ColorSeverity", "색각 보정 강도"), &FSettings::ColorVisionSeverity, LOCTEXT("ColorSeverityDesc", "보정을 적용하는 세기입니다."));
		Severity.IsEnabled = [](const FSettings& Settings) { return Settings.ColorVisionMode != 0; };
		Rows.Add(Severity);
		break;
	}

	case ESettingsTab::InitialSetup:
		AddGamma(Rows);
		Rows.Add(ShakeRow());
		Rows.Add(FlashRow());
		break;
	}
	return Rows;
}

#undef LOCTEXT_NAMESPACE
