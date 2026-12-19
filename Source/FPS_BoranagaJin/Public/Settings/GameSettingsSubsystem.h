#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GameSettingsSubsystem.generated.h"

class UEnhancedInputUserSettings;
class ULocalPlayer;
class USoundClass;
class USoundMix;
struct FGameKeyBindingRow;

DECLARE_MULTICAST_DELEGATE(FOnGameSettingsChanged);

using FKeyBindingSnapshot = TMap<FName, FKey>;

/**
 * 플레이어 설정을 적용하는 유일한 곳. 값은 UFPSGameUserSettings, 키는 Enhanced Input User Settings가 저장한다.
 * 카메라·무기처럼 매 프레임 쓰는 쪽은 UFPSGameUserSettings::Get()을 직접 읽고, 위젯처럼 갱신이 필요한 쪽만 알림을 받는다.
 */
UCLASS()
class FPS_BORANAGAJIN_API UGameSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UGameSettingsSubsystem* Get(const UObject* WorldContext);

	/** 즉시 반영되는 항목(감마, 개별 토글, 음량, 색각 보정)을 적용하고 알린다. 저장하지 않는다. */
	void ApplyPreview();
	/** 해상도와 품질까지 모두 적용하고 저장한다. 화면 변경을 플레이어가 확인해야 하면 true. */
	bool ApplyAndSave();
	void ConfirmVideoMode();
	void RevertVideoMode();

	/** 품질 단계만 계산한다. 적용은 ApplyAndSave가 한다. */
	void RunAutoDetect();
	/** 메뉴가 열려 있는 동안 메뉴 프레임 제한을 적용한다. */
	void SetMenuOpen(bool bOpen);

	// ---- 키 설정 ----
	/** 로컬 플레이어가 생긴 뒤 호출한다. 여러 번 불러도 된다. */
	static void RegisterInputContexts(const ULocalPlayer* LocalPlayer);
	static FKey GetKey(const ULocalPlayer* LocalPlayer, FName RowId);
	static FKey GetDefaultKey(const ULocalPlayer* LocalPlayer, FName RowId);
	/** 다른 줄에서 이 키를 이미 쓰고 있으면 그 줄들. 기본값부터 함께 쓰는 키(재장전과 발사 모드)는 제외한다. */
	static TArray<const FGameKeyBindingRow*> FindConflicts(const ULocalPlayer* LocalPlayer, FName RowId, const FKey& Key);
	/** 일시정지처럼 바꿀 수 없는 기능이 쓰는 키인지 */
	static bool IsReservedKey(const ULocalPlayer* LocalPlayer, const FKey& Key);
	/** 겹치는 줄은 이 줄의 이전 키를 받는다. 하나라도 실패하면 모두 되돌리고 false. */
	static bool AssignKey(const ULocalPlayer* LocalPlayer, FName RowId, const FKey& Key);
	static void ResetKeys(const ULocalPlayer* LocalPlayer);
	static FKeyBindingSnapshot CaptureKeys(const ULocalPlayer* LocalPlayer);
	static bool RestoreKeys(const ULocalPlayer* LocalPlayer, const FKeyBindingSnapshot& Keys);
	static void SaveKeys(const ULocalPlayer* LocalPlayer);

	FOnGameSettingsChanged OnSettingsChanged;

private:
	static UEnhancedInputUserSettings* GetInputSettings(const ULocalPlayer* LocalPlayer);

	void ApplyAudio();
	void HandlePostLoadMap(UWorld* World);

	UPROPERTY()
	TObjectPtr<USoundMix> SoundMix;
	/** 순서: Master, SFX, Enemy, Ambience, UI, Music */
	UPROPERTY()
	TArray<TObjectPtr<USoundClass>> SoundClasses;

	float PreviousUnfocusedVolume = 0.f;
};
