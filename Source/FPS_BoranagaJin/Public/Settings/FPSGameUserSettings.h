#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameUserSettings.h"
#include "Items/NightVisionViewSettings.h"
#include "FPSGameUserSettings.generated.h"

UENUM(BlueprintType)
enum class EHoldToggleMode : uint8
{
	Hold,
	Toggle
};

/** 조작 패널(UControlPanelComponent)에서 조준한 버튼을 누르는 방법 */
UENUM(BlueprintType)
enum class EControlPanelInputMode : uint8
{
	MouseClick,
	InteractKey
};

/** 투척 무기 휠에서 칸을 고르는 방법 */
UENUM(BlueprintType)
enum class EThrowableWheelInputMode : uint8
{
	/** 커서 없이 마우스를 움직인 방향 */
	MouseDirection,
	/** 화면에 보이는 커서의 위치 */
	Cursor
};

struct FFPSSettingRange
{
	float Min;
	float Max;
	float Clamp(float Value, float Default) const { return FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Default; }
};

// 설정 화면의 슬라이더와 ValidateSettings가 함께 쓰는 범위
namespace FPSSettingRanges
{
	inline constexpr FFPSSettingRange Gamma{ 1.8f, 2.8f };
	inline constexpr FFPSSettingRange FieldOfView{ 75.f, 110.f };
	inline constexpr FFPSSettingRange Sensitivity{ 0.1f, 5.f };
	inline constexpr FFPSSettingRange AdsSensitivity{ 0.1f, 2.f };
	inline constexpr FFPSSettingRange MonitorSensitivity{ 0.05f, 2.f };
	inline constexpr FFPSSettingRange YScale{ 0.5f, 2.f };
	inline constexpr FFPSSettingRange Unit{ 0.f, 1.f };
}

/**
 * 플레이어 설정 값. 저장·범위 검사만 맡고, 적용은 UGameSettingsSubsystem이 한다.
 * 진행 세이브와 분리되어 GameUserSettings.ini에 저장된다. (Docs/GameSettingsSystem_Design.md)
 */
UCLASS(Config = GameUserSettings, ConfigDoNotCheckDefaults)
class FPS_BORANAGAJIN_API UFPSGameUserSettings : public UGameUserSettings
{
	GENERATED_BODY()

public:
	UFPSGameUserSettings();

	/** 실행 중인 설정 객체. 엔진 초기화 전이면 nullptr. */
	static UFPSGameUserSettings* Get();

	virtual void SetToDefaults() override;
	virtual void ValidateSettings() override;
	virtual void ApplyNonResolutionSettings() override;
	virtual float GetEffectiveFrameRateLimit() override;
	/** 렌더 해상도는 유지하고 품질 단계만 바꾼다. */
	virtual void SetOverallScalabilityLevel(int32 Value) override;
	/** 엔진 함수는 렌더 해상도까지 비교하므로 품질 단계만 비교한다. 섞여 있으면 -1. */
	virtual int32 GetOverallScalabilityLevel() const override;
	virtual void RunHardwareBenchmark(int32 WorkScale = 10, float CPUMultiplier = 1.f, float GPUMultiplier = 1.f) override;

	/** 감마와 개별 그래픽 토글만 적용한다. 슬라이더 미리보기에 쓴다. */
	void ApplyDisplayEffects() const;
	/** ApplyDisplayEffects가 바꾼 엔진 값을 되돌린다. PIE 종료 시 에디터에 남지 않게 한다. */
	static void ClearDisplayEffects();

	void CopyValuesFrom(const UFPSGameUserSettings& Other);
	bool HasSameValues(const UFPSGameUserSettings& Other) const;

	// 렌더 해상도(%). 0 = 자동(프로젝트 기본 비율)
	float GetRenderScale() const { return ScalabilityQuality.ResolutionQuality; }
	void SetRenderScale(float Percent) { ScalabilityQuality.ResolutionQuality = Percent; }

	/** 엔진의 SetScreenResolution은 렌더 해상도 '자동'을 최솟값으로 바꾸므로 이 함수를 쓴다. */
	void SetScreenSize(FIntPoint Size);

	// ---- 계산식 (월드 없이 테스트할 수 있다) ----
	static float VolumeToGain(float Volume) { return FMath::Square(FMath::Clamp(Volume, 0.f, 1.f)); }
	/** 확대된 화면에서 같은 마우스 이동이 같은 화면 거리로 보이게 하는 비율. 확대가 없으면 1. */
	static float GetZoomRatio(float BaseFOV, float ViewFOV);
	/** 감도 1.0 대비 시점 입력 배율. 반전이 켜져 있으면 Y가 음수다. ScopeMagnification은 조준경 렌즈의 배율(1 = 렌즈 확대 없음). */
	FVector2D GetLookScale(float ZoomRatio, float AimAlpha, float ScopeMagnification = 1.f) const;
	/** 조준 중 곱하는 감도. 배율에 가장 가까운 조준경 설정을 쓴다. */
	float GetAimSensitivity(float ScopeMagnification) const;
	static TConstArrayView<FLinearColor> GetCrosshairColors();

	/** 감도 1.0의 실제 배율. 설정 시스템 도입 전 기본값과 같다. */
	static constexpr float BaseLookRate = 0.7f;
	/** 포커싱 중에는 시야각이 좁아 같은 각도도 화면에서 더 크게 움직이므로 1보다 낮다. */
	static constexpr float DefaultMonitorSensitivity = 0.5f;
	static constexpr float MenuFrameRateLimit = 60.f;

	// ---- 상태 ----
	UPROPERTY(Config) int32 FPSSettingsVersion = 0;
	UPROPERTY(Config) bool bHardwareDetected = false;
	UPROPERTY(Config) bool bInitialSetupDone = false;
	/** 해상도 확인 창이 떠 있는 동안 종료되면 다음 실행에서 이전 화면으로 되돌린다. */
	UPROPERTY(Config) bool bVideoConfirmPending = false;

	// ---- 화면 ----
	UPROPERTY(Config) float DisplayGamma;
	UPROPERTY(Config) float FieldOfView;
	UPROPERTY(Config) bool bLimitMenuFrameRate;

	// ---- 그래픽 ----
	UPROPERTY(Config) bool bMotionBlur;
	UPROPERTY(Config) bool bDepthOfField;
	UPROPERTY(Config) bool bVolumetricFog;

	// ---- 조작 ----
	UPROPERTY(Config) float MouseSensitivity;
	UPROPERTY(Config) float MouseYScale;
	/** 기계식 조준기와 레드도트 사이트 */
	UPROPERTY(Config) float AdsSensitivityMultiplier;
	UPROPERTY(Config) float Scope2xSensitivityMultiplier;
	UPROPERTY(Config) float Scope4xSensitivityMultiplier;
	UPROPERTY(Config) float Scope8xSensitivityMultiplier;
	UPROPERTY(Config) bool bAdsFovCompensation;
	/** 모니터(AMonitor)에 포커싱한 동안 마우스 감도에 곱하는 값 */
	UPROPERTY(Config) float MonitorSensitivityMultiplier;
	UPROPERTY(Config) bool bInvertY;
	UPROPERTY(Config) EHoldToggleMode AimMode;
	UPROPERTY(Config) EHoldToggleMode CrouchMode;
	UPROPERTY(Config) EHoldToggleMode SprintMode;
	UPROPERTY(Config) EHoldToggleMode LeanMode;
	UPROPERTY(Config) EControlPanelInputMode ControlPanelInput;
	UPROPERTY(Config) EThrowableWheelInputMode ThrowableWheelInput;

	// ---- 오디오 ----
	UPROPERTY(Config) float MasterVolume;
	UPROPERTY(Config) float SFXVolume;
	UPROPERTY(Config) float EnemyVolume;
	UPROPERTY(Config) float AmbienceVolume;
	UPROPERTY(Config) float UIVolume;
	UPROPERTY(Config) float MusicVolume;
	UPROPERTY(Config) bool bMuteWhenUnfocused;

	// ---- HUD ----
	UPROPERTY(Config) bool bShowCrosshair;
	/** 0 = 위젯 원래 색. 나머지는 GetCrosshairColors 순서 + 1. */
	UPROPERTY(Config) int32 CrosshairColor;
	/** 야간 투시경의 렌즈 모양. Custom은 아이템 Blueprint에서만 고를 수 있다. */
	UPROPERTY(Config) ENightVisionViewShape NightVisionViewShape;

	// ---- 접근성 ----
	UPROPERTY(Config) float CameraShakeScale;
	UPROPERTY(Config) float HeadBobScale;
	UPROPERTY(Config) bool bReduceFlashes;
	/** 방독면 유리창에 서리는 김의 진하기. 0 = 끔 */
	UPROPERTY(Config) float GasMaskFogScale;
	/** EColorVisionDeficiency 값. 0 = 끔 */
	UPROPERTY(Config) int32 ColorVisionMode;
	UPROPERTY(Config) float ColorVisionSeverity;

	/** 저장하지 않는 상태: 메뉴가 열려 있어 메뉴 프레임 제한을 적용 중인지 */
	bool bMenuOpen = false;

private:
	static constexpr int32 CurrentVersion = 1;
	void ResetFPSValues();
	void SanitizeFPSValues();
};
