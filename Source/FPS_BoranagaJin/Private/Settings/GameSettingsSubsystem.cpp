#include "Settings/GameSettingsSubsystem.h"

#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameKeyBindings.h"
#include "Settings/GameSettingsConfig.h"

#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "UserSettings/EnhancedInputUserSettings.h"

void UGameSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const UGameSettingsConfig* Config = GetDefault<UGameSettingsConfig>();
	SoundMix = Config->UserSoundMix.LoadSynchronous();
	for (const TSoftObjectPtr<USoundClass>& Class : { Config->MasterClass, Config->SFXClass, Config->EnemyClass,
		Config->AmbienceClass, Config->UIClass, Config->MusicClass })
	{
		SoundClasses.Add(Class.LoadSynchronous());
	}
	if (!SoundMix || SoundClasses.Contains(nullptr))
	{
		UE_LOG(LogTemp, Warning, TEXT("Settings: sound mix or sound classes are not assigned (Project Settings > Player Settings System)."));
	}

	PreviousUnfocusedVolume = FApp::GetUnfocusedVolumeMultiplier();
	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::HandlePostLoadMap);

	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings)
	{
		UE_LOG(LogTemp, Error, TEXT("Settings: GameUserSettingsClassName must be FPSGameUserSettings (DefaultEngine.ini)."));
		return;
	}
	Settings->ValidateSettings();

	if (!GIsEditor)
	{
		if (Settings->bVideoConfirmPending) { RevertVideoMode(); }
		if (!Settings->bHardwareDetected)
		{
			RunAutoDetect();
			Settings->bHardwareDetected = true;
			Settings->ApplyNonResolutionSettings();
			Settings->SaveSettings();
		}
	}
	ApplyPreview();
}

void UGameSettingsSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (GIsEditor)
	{
		UFPSGameUserSettings::ClearDisplayEffects();
		FApp::SetUnfocusedVolumeMultiplier(PreviousUnfocusedVolume);
		UWidgetBlueprintLibrary::SetColorVisionDeficiencyType(EColorVisionDeficiency::NormalVision, 0.f, false, false);
	}
	Super::Deinitialize();
}

UGameSettingsSubsystem* UGameSettingsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UGameSettingsSubsystem>() : nullptr;
}

void UGameSettingsSubsystem::ApplyPreview()
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }

	Settings->ApplyDisplayEffects();
	ApplyAudio();
	const bool bCorrectColors = Settings->ColorVisionMode != 0;
	UWidgetBlueprintLibrary::SetColorVisionDeficiencyType(static_cast<EColorVisionDeficiency>(Settings->ColorVisionMode),
		bCorrectColors ? Settings->ColorVisionSeverity : 0.f, bCorrectColors, false);

	OnSettingsChanged.Broadcast();
}

bool UGameSettingsSubsystem::ApplyAndSave()
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return false; }

	Settings->ValidateSettings();
	bool bNeedsConfirm = false;
	// PIE에서 해상도와 품질을 적용하면 에디터 자체의 화면 설정이 바뀌므로 저장만 한다.
	if (!GIsEditor)
	{
		const bool bModeChanged = Settings->GetFullscreenMode() != Settings->GetLastConfirmedFullscreenMode();
		const bool bResolutionChanged = Settings->GetFullscreenMode() != EWindowMode::WindowedFullscreen &&
			Settings->GetScreenResolution() != Settings->GetLastConfirmedScreenResolution();
		bNeedsConfirm = bModeChanged || bResolutionChanged;
		Settings->bVideoConfirmPending = bNeedsConfirm;
		if (bNeedsConfirm) { Settings->ApplyResolutionSettings(false); }
		Settings->ApplyNonResolutionSettings();
	}
	Settings->SaveSettings();
	ApplyPreview();
	return bNeedsConfirm;
}

void UGameSettingsSubsystem::ConfirmVideoMode()
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }
	Settings->ConfirmVideoMode();
	Settings->bVideoConfirmPending = false;
	Settings->SaveSettings();
}

void UGameSettingsSubsystem::RevertVideoMode()
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }
	Settings->RevertVideoMode();
	Settings->bVideoConfirmPending = false;
	if (!GIsEditor) { Settings->ApplyResolutionSettings(false); }
	Settings->SaveSettings();
}

void UGameSettingsSubsystem::RunAutoDetect()
{
	if (UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get()) { Settings->RunHardwareBenchmark(); }
}

void UGameSettingsSubsystem::SetMenuOpen(bool bOpen)
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }
	Settings->bMenuOpen = bOpen;
	if (!GIsEditor && GEngine) { GEngine->SetMaxFPS(Settings->GetEffectiveFrameRateLimit()); }
}

#pragma region Audio
void UGameSettingsSubsystem::ApplyAudio()
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }

	FApp::SetUnfocusedVolumeMultiplier(Settings->bMuteWhenUnfocused ? 0.f : 1.f);

	if (!SoundMix || !GetWorld()) { return; }
	const float Master = UFPSGameUserSettings::VolumeToGain(Settings->MasterVolume);
	const float Volumes[] = { 1.f, Settings->SFXVolume, Settings->EnemyVolume, Settings->AmbienceVolume, Settings->UIVolume, Settings->MusicVolume };
	for (int32 Index = 0; Index < SoundClasses.Num(); ++Index)
	{
		// 전체 음량을 분류별 값에 곱해 넣으므로 자식 클래스로 다시 전파하지 않는다.
		UGameplayStatics::SetSoundMixClassOverride(this, SoundMix, SoundClasses[Index],
			Master * UFPSGameUserSettings::VolumeToGain(Volumes[Index]), 1.f, 0.f, false);
	}
	UGameplayStatics::PushSoundMixModifier(this, SoundMix);
}

void UGameSettingsSubsystem::HandlePostLoadMap(UWorld* World)
{
	// 맵 이동으로 오디오 장치 상태가 초기화되어도 음량을 유지한다.
	if (World && World == GetWorld()) { ApplyAudio(); }
}
#pragma endregion

#pragma region Keys
namespace
{
	const FPlayerKeyMapping* FindMapping(const UEnhancedInputUserSettings* Input, FName MappingName)
	{
		return Input ? Input->FindCurrentMappingForSlot(MappingName, EPlayerMappableKeySlot::First) : nullptr;
	}

	bool SetMapping(UEnhancedInputUserSettings& Input, FName MappingName, const FKey& Key)
	{
		FMapPlayerKeyArgs Args;
		Args.MappingName = MappingName;
		Args.Slot = EPlayerMappableKeySlot::First;
		Args.NewKey = Key;
		FGameplayTagContainer Failure;
		Input.MapPlayerKey(Args, Failure);
		if (Failure.IsEmpty()) { return true; }
		UE_LOG(LogTemp, Warning, TEXT("Settings: failed to map %s to %s (%s)."),
			*MappingName.ToString(), *Key.ToString(), *Failure.ToStringSimple());
		return false;
	}
}

UEnhancedInputUserSettings* UGameSettingsSubsystem::GetInputSettings(const ULocalPlayer* LocalPlayer)
{
	const UEnhancedInputLocalPlayerSubsystem* Input = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	return Input ? Input->GetUserSettings() : nullptr;
}

void UGameSettingsSubsystem::RegisterInputContexts(const ULocalPlayer* LocalPlayer)
{
	UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer);
	if (!Input)
	{
		UE_LOG(LogTemp, Warning, TEXT("Settings: Enhanced Input user settings are unavailable. Keys cannot be changed."));
		return;
	}
	for (const TSoftObjectPtr<UInputMappingContext>& Context : GetDefault<UGameSettingsConfig>()->RemappableContexts)
	{
		const UInputMappingContext* Loaded = Context.LoadSynchronous();
		if (Loaded && !Input->IsMappingContextRegistered(Loaded)) { Input->RegisterInputMappingContext(Loaded); }
	}
}

FKey UGameSettingsSubsystem::GetKey(const ULocalPlayer* LocalPlayer, FName RowId)
{
	const FGameKeyBindingRow* Row = GameKeyBindings::FindRow(RowId);
	const FPlayerKeyMapping* Mapping = Row ? FindMapping(GetInputSettings(LocalPlayer), Row->MappingNames[0]) : nullptr;
	return Mapping ? Mapping->GetCurrentKey() : EKeys::Invalid;
}

FKey UGameSettingsSubsystem::GetDefaultKey(const ULocalPlayer* LocalPlayer, FName RowId)
{
	const FGameKeyBindingRow* Row = GameKeyBindings::FindRow(RowId);
	const FPlayerKeyMapping* Mapping = Row ? FindMapping(GetInputSettings(LocalPlayer), Row->MappingNames[0]) : nullptr;
	return Mapping ? Mapping->GetDefaultKey() : EKeys::Invalid;
}

TArray<const FGameKeyBindingRow*> UGameSettingsSubsystem::FindConflicts(const ULocalPlayer* LocalPlayer, FName RowId, const FKey& Key)
{
	TArray<const FGameKeyBindingRow*> Conflicts;
	const bool bIsOwnDefault = GetDefaultKey(LocalPlayer, RowId) == Key;
	for (const FGameKeyBindingRow& Row : GameKeyBindings::GetRows())
	{
		if (Row.Id == RowId || GetKey(LocalPlayer, Row.Id) != Key) { continue; }
		if (bIsOwnDefault && GetDefaultKey(LocalPlayer, Row.Id) == Key) { continue; }
		Conflicts.Add(&Row);
	}
	return Conflicts;
}

bool UGameSettingsSubsystem::IsReservedKey(const ULocalPlayer* LocalPlayer, const FKey& Key)
{
	const UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer);
	if (!Input) { return false; }
	for (const UInputMappingContext* Context : Input->GetRegisteredInputMappingContexts())
	{
		if (!Context) { continue; }
		for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
		{
			if (Mapping.Key == Key && !Mapping.IsPlayerMappable()) { return true; }
		}
	}
	return false;
}

FKeyBindingSnapshot UGameSettingsSubsystem::CaptureKeys(const ULocalPlayer* LocalPlayer)
{
	FKeyBindingSnapshot Keys;
	const UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer);
	for (const FGameKeyBindingRow& Row : GameKeyBindings::GetRows())
	{
		for (const FName Name : Row.MappingNames)
		{
			if (const FPlayerKeyMapping* Mapping = FindMapping(Input, Name)) { Keys.Add(Name, Mapping->GetCurrentKey()); }
		}
	}
	return Keys;
}

bool UGameSettingsSubsystem::RestoreKeys(const ULocalPlayer* LocalPlayer, const FKeyBindingSnapshot& Keys)
{
	UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer);
	if (!Input) { return false; }
	bool bSucceeded = true;
	for (const TPair<FName, FKey>& Pair : Keys) { bSucceeded &= SetMapping(*Input, Pair.Key, Pair.Value); }
	return bSucceeded;
}

bool UGameSettingsSubsystem::AssignKey(const ULocalPlayer* LocalPlayer, FName RowId, const FKey& Key)
{
	const FGameKeyBindingRow* Row = GameKeyBindings::FindRow(RowId);
	if (!Row || !GetInputSettings(LocalPlayer) || !GameKeyBindings::IsBindableKey(Key) || IsReservedKey(LocalPlayer, Key)) { return false; }

	const FKey OldKey = GetKey(LocalPlayer, RowId);
	if (OldKey == Key) { return true; }

	const FKeyBindingSnapshot Before = CaptureKeys(LocalPlayer);
	FKeyBindingSnapshot Changes;
	for (const FGameKeyBindingRow* Conflict : FindConflicts(LocalPlayer, RowId, Key))
	{
		for (const FName Name : Conflict->MappingNames) { Changes.Add(Name, OldKey); }
	}
	for (const FName Name : Row->MappingNames) { Changes.Add(Name, Key); }

	if (RestoreKeys(LocalPlayer, Changes)) { return true; }
	RestoreKeys(LocalPlayer, Before);
	return false;
}

void UGameSettingsSubsystem::ResetKeys(const ULocalPlayer* LocalPlayer)
{
	UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer);
	for (const TPair<FName, FKey>& Pair : CaptureKeys(LocalPlayer))
	{
		const FKey Default = FindMapping(Input, Pair.Key)->GetDefaultKey();
		SetMapping(*Input, Pair.Key, Default);
	}
}

void UGameSettingsSubsystem::SaveKeys(const ULocalPlayer* LocalPlayer)
{
	if (UEnhancedInputUserSettings* Input = GetInputSettings(LocalPlayer))
	{
		Input->ApplySettings();
		Input->SaveSettings();
	}
}
#pragma endregion
