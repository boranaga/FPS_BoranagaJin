#include "Settings/FPSGameUserSettings.h"

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"

namespace
{
	constexpr float DefaultGamma = 2.2f;

	struct FGraphicsToggle
	{
		const TCHAR* Name;
		bool UFPSGameUserSettings::* Value;
	};
	const FGraphicsToggle GraphicsToggles[] = {
		{ TEXT("r.MotionBlurQuality"), &UFPSGameUserSettings::bMotionBlur },
		{ TEXT("r.DepthOfFieldQuality"), &UFPSGameUserSettings::bDepthOfField },
		{ TEXT("r.VolumetricFog"), &UFPSGameUserSettings::bVolumetricFog },
	};
}

UFPSGameUserSettings::UFPSGameUserSettings()
{
	SetToDefaults();
}

UFPSGameUserSettings* UFPSGameUserSettings::Get()
{
	return GEngine ? Cast<UFPSGameUserSettings>(GEngine->GetGameUserSettings()) : nullptr;
}

void UFPSGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();
	FullscreenMode = EWindowMode::WindowedFullscreen;
	FrameRateLimit = 120.f;
	bUseVSync = false;
	SetRenderScale(0.f);
	const FIntPoint Desktop = GetDesktopResolution();
	if (Desktop.X > 0 && Desktop.Y > 0) { SetScreenSize(Desktop); }
	ConfirmVideoMode();
	ResetFPSValues();
}

void UFPSGameUserSettings::ResetFPSValues()
{
	DisplayGamma = DefaultGamma;
	FieldOfView = 90.f;
	bLimitMenuFrameRate = true;

	bMotionBlur = false;
	bDepthOfField = true;
	bVolumetricFog = true;

	MouseSensitivity = 1.f;
	MouseYScale = 1.f;
	AdsSensitivityMultiplier = 1.f;
	Scope2xSensitivityMultiplier = Scope4xSensitivityMultiplier = Scope8xSensitivityMultiplier = 1.f;
	bAdsFovCompensation = true;
	MonitorSensitivityMultiplier = DefaultMonitorSensitivity;
	bInvertY = false;
	AimMode = CrouchMode = SprintMode = LeanMode = EHoldToggleMode::Hold;
	ControlPanelInput = EControlPanelInputMode::MouseClick;
	ThrowableWheelInput = EThrowableWheelInputMode::MouseDirection;

	MasterVolume = SFXVolume = EnemyVolume = AmbienceVolume = UIVolume = 1.f;
	MusicVolume = 0.8f;
	bMuteWhenUnfocused = true;

	bShowCrosshair = true;
	CrosshairColor = 0;
	NightVisionViewShape = ENightVisionViewShape::ItemDefault;

	CameraShakeScale = 1.f;
	HeadBobScale = 1.f;
	bReduceFlashes = false;
	GasMaskFogScale = 1.f;
	ColorVisionMode = 0;
	ColorVisionSeverity = 1.f;
}

void UFPSGameUserSettings::ValidateSettings()
{
	Super::ValidateSettings();
	SanitizeFPSValues();

	if (FullscreenMode == EWindowMode::Fullscreen)
	{
		const FIntPoint Desktop = GetDesktopResolution();
		if (Desktop.X > 0 && Desktop.Y > 0 && (GetScreenResolution().X > Desktop.X || GetScreenResolution().Y > Desktop.Y))
		{
			UE_LOG(LogTemp, Warning, TEXT("Settings: %s is larger than the desktop. Using %s."),
				*GetScreenResolution().ToString(), *Desktop.ToString());
			SetScreenSize(Desktop);
		}
	}
}

void UFPSGameUserSettings::SanitizeFPSValues()
{
	DisplayGamma = FPSSettingRanges::Gamma.Clamp(DisplayGamma, DefaultGamma);
	FieldOfView = FPSSettingRanges::FieldOfView.Clamp(FieldOfView, 90.f);
	MouseSensitivity = FPSSettingRanges::Sensitivity.Clamp(MouseSensitivity, 1.f);
	MouseYScale = FPSSettingRanges::YScale.Clamp(MouseYScale, 1.f);
	for (float* Value : { &AdsSensitivityMultiplier, &Scope2xSensitivityMultiplier, &Scope4xSensitivityMultiplier, &Scope8xSensitivityMultiplier })
	{
		*Value = FPSSettingRanges::AdsSensitivity.Clamp(*Value, 1.f);
	}
	MonitorSensitivityMultiplier = FPSSettingRanges::MonitorSensitivity.Clamp(MonitorSensitivityMultiplier, DefaultMonitorSensitivity);
	MusicVolume = FPSSettingRanges::Unit.Clamp(MusicVolume, 0.8f);
	for (float* Value : { &MasterVolume, &SFXVolume, &EnemyVolume, &AmbienceVolume, &UIVolume,
		&CameraShakeScale, &HeadBobScale, &GasMaskFogScale, &ColorVisionSeverity })
	{
		*Value = FPSSettingRanges::Unit.Clamp(*Value, 1.f);
	}
	if (!FMath::IsFinite(FrameRateLimit) || FrameRateLimit < 0.f) { FrameRateLimit = 120.f; }

	CrosshairColor = FMath::Clamp(CrosshairColor, 0, GetCrosshairColors().Num());
	if (NightVisionViewShape >= ENightVisionViewShape::Custom) { NightVisionViewShape = ENightVisionViewShape::ItemDefault; }
	ColorVisionMode = FMath::Clamp(ColorVisionMode, 0, 3);
	for (EHoldToggleMode* Mode : { &AimMode, &CrouchMode, &SprintMode, &LeanMode })
	{
		if (*Mode != EHoldToggleMode::Toggle) { *Mode = EHoldToggleMode::Hold; }
	}
	if (ControlPanelInput != EControlPanelInputMode::InteractKey) { ControlPanelInput = EControlPanelInputMode::MouseClick; }
	if (ThrowableWheelInput != EThrowableWheelInputMode::Cursor) { ThrowableWheelInput = EThrowableWheelInputMode::MouseDirection; }
	// 항목의 의미가 바뀌면 여기서 버전별로 이전한다. 전체 초기화는 하지 않는다.
	FPSSettingsVersion = CurrentVersion;
}

void UFPSGameUserSettings::ApplyNonResolutionSettings()
{
	// 렌더 해상도 '자동'(0)은 엔진이 무시하므로 이전에 고른 값을 직접 해제한다.
	IConsoleVariable* ScreenPercentage = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
	if (GetRenderScale() == 0.f && ScreenPercentage) { ScreenPercentage->Unset(ECVF_SetByScalability); }
	Super::ApplyNonResolutionSettings();
	ApplyDisplayEffects();
}

float UFPSGameUserSettings::GetEffectiveFrameRateLimit()
{
	const float Limit = Super::GetEffectiveFrameRateLimit();
	if (!bMenuOpen || !bLimitMenuFrameRate) { return Limit; }
	return Limit > 0.f ? FMath::Min(Limit, MenuFrameRateLimit) : MenuFrameRateLimit;
}

void UFPSGameUserSettings::ApplyDisplayEffects() const
{
	if (GEngine) { GEngine->DisplayGamma = DisplayGamma; }

	// 끔일 때만 GameSetting으로 덮고, 켬이면 해제해 현재 품질 단계의 값으로 돌아가게 한다.
	for (const FGraphicsToggle& Toggle : GraphicsToggles)
	{
		IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Toggle.Name);
		if (!CVar) { continue; }
		if (this->*Toggle.Value) { CVar->Unset(ECVF_SetByGameSetting); }
		else { CVar->Set(0, ECVF_SetByGameSetting); }
	}
}

void UFPSGameUserSettings::ClearDisplayEffects()
{
	if (GEngine) { GEngine->DisplayGamma = DefaultGamma; }
	for (const FGraphicsToggle& Toggle : GraphicsToggles)
	{
		if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Toggle.Name)) { CVar->Unset(ECVF_SetByGameSetting); }
	}
}

void UFPSGameUserSettings::CopyValuesFrom(const UFPSGameUserSettings& Other)
{
	for (TFieldIterator<FProperty> It(StaticClass()); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_Config)) { It->CopyCompleteValue_InContainer(this, &Other); }
	}
	ScalabilityQuality = Other.ScalabilityQuality;
}

bool UFPSGameUserSettings::HasSameValues(const UFPSGameUserSettings& Other) const
{
	if (!(ScalabilityQuality == Other.ScalabilityQuality)) { return false; }
	if (GetScreenResolution() != Other.GetScreenResolution() || GetFullscreenMode() != Other.GetFullscreenMode() ||
		bUseVSync != Other.bUseVSync || FrameRateLimit != Other.FrameRateLimit)
	{
		return false;
	}
	// 부모의 창 위치, 벤치마크 결과처럼 화면에 나오지 않는 값은 비교하지 않는다.
	for (TFieldIterator<FProperty> It(StaticClass(), EFieldIteratorFlags::ExcludeSuper); It; ++It)
	{
		if (It->HasAnyPropertyFlags(CPF_Config) && !It->Identical_InContainer(this, &Other)) { return false; }
	}
	return true;
}

void UFPSGameUserSettings::SetScreenSize(FIntPoint Size)
{
	const float RenderScale = GetRenderScale();
	SetScreenResolution(Size);
	SetRenderScale(RenderScale);
}

void UFPSGameUserSettings::SetOverallScalabilityLevel(int32 Value)
{
	const float RenderScale = GetRenderScale();
	Super::SetOverallScalabilityLevel(Value);
	SetRenderScale(RenderScale);
}

int32 UFPSGameUserSettings::GetOverallScalabilityLevel() const
{
	for (int32 Level = 0; Level <= 4; ++Level)
	{
		Scalability::FQualityLevels Preset = ScalabilityQuality;
		Preset.SetFromSingleQualityLevel(Level);
		Preset.ResolutionQuality = ScalabilityQuality.ResolutionQuality;
		if (Preset == ScalabilityQuality) { return Level; }
	}
	return -1;
}

void UFPSGameUserSettings::RunHardwareBenchmark(int32 WorkScale, float CPUMultiplier, float GPUMultiplier)
{
	const float RenderScale = GetRenderScale();
	Super::RunHardwareBenchmark(WorkScale, CPUMultiplier, GPUMultiplier);
	SetRenderScale(RenderScale);
}

float UFPSGameUserSettings::GetZoomRatio(float BaseFOV, float ViewFOV)
{
	if (!FMath::IsFinite(BaseFOV) || !FMath::IsFinite(ViewFOV)) { return 1.f; }
	const float Base = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(BaseFOV, 5.f, 170.f) * 0.5f));
	const float View = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(ViewFOV, 5.f, 170.f) * 0.5f));
	return View / Base;
}

float UFPSGameUserSettings::GetAimSensitivity(float ScopeMagnification) const
{
	if (ScopeMagnification < 1.5f) { return AdsSensitivityMultiplier; }
	if (ScopeMagnification < 3.f) { return Scope2xSensitivityMultiplier; }
	return ScopeMagnification < 6.f ? Scope4xSensitivityMultiplier : Scope8xSensitivityMultiplier;
}

FVector2D UFPSGameUserSettings::GetLookScale(float ZoomRatio, float AimAlpha, float ScopeMagnification) const
{
	const float Alpha = FMath::Clamp(AimAlpha, 0.f, 1.f);
	float Scale = MouseSensitivity * FMath::Lerp(1.f, GetAimSensitivity(ScopeMagnification), Alpha);
	if (bAdsFovCompensation) { Scale *= ZoomRatio * FMath::Lerp(1.f, 1.f / FMath::Max(ScopeMagnification, 1.f), Alpha); }
	return FVector2D(Scale, Scale * MouseYScale * (bInvertY ? -1.f : 1.f));
}

TConstArrayView<FLinearColor> UFPSGameUserSettings::GetCrosshairColors()
{
	static const FLinearColor Colors[] = {
		FLinearColor::White, FLinearColor(0.f, 1.f, 0.1f), FLinearColor(1.f, 0.9f, 0.f), FLinearColor(0.f, 0.8f, 1.f), FLinearColor(1.f, 0.f, 0.8f) };
	return Colors;
}
