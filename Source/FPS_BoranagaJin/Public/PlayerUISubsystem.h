#pragma once

#include "CoreMinimal.h"
#include "Components/SlateWrapperTypes.h"
//#include "Subsystems/GameInstanceSubsystem.h"
#include "Subsystems/LocalPlayerSubsystem.h"
#include "UI/UIType.h"
#include "SoundSystem/SoundID.h"
#include "GameEndReason.h"
#include "PlayerUISubsystem.generated.h"

class UBaseUIWidget;
class UMainMenuWidget;
class UMapSelectMenuWidget;
class USaveFileSlotMenuWidget;
class UPauseMenuWidget;
class UGameOverWidget;
class UHealthWidget;
class UStaminaWidget;
class UPlayerDisplayWidget; //Inventory Widget
class UThrowableWeaponInventoryWidget;
class UQuickSlotWidget;
class UInteractionWidget;
class UPickupNoticeWidget;
class UControlPanelAimWidget;
enum class EPickupNoticeStyle : uint8;
class UExitDoorWidget;
class AExitDoor;
class APlayerController;
class AFPSPlayerController;
class ACharacterPlayer;
class UHealthComponent;
class UStaminaComponent;
class UGameAudioSubsystem;

struct FPlayableMapInfo;
struct FInventorySlot;
enum class EWeaponAttachmentSlot : uint8;

USTRUCT()
struct FUIWidgetArray
{
    GENERATED_BODY()
    UPROPERTY()
    TArray<TObjectPtr<UBaseUIWidget>> Widgets;
};

UCLASS()
class FPS_BORANAGAJIN_API UPlayerUISubsystem : public ULocalPlayerSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    /** Local UI feedback only; never emits gameplay hearing stimuli. */
    void PlayUISound(ESoundID SoundID);

    template<typename TWidget>
    TWidget* CreateAndRegisterWidget(TSubclassOf<TWidget> WidgetClass);

public:
    void RegisterUIWidget(UBaseUIWidget* NewWidget);
    void UnregisterUIWidget(UBaseUIWidget* Widget);

    void ShowUI(EUIType UIType);
    void HideUI(EUIType UIType);
    void ShowUI(UBaseUIWidget* UIPtr);
    void HideUI(UBaseUIWidget* UIPtr);

    UBaseUIWidget* GetUIWidget(EUIType UIType) const;

    void SetControlledCharacter(ACharacterPlayer* NewCharacter);
    void ClearControlledCharacter(const ACharacterPlayer* ExpectedCharacter);

    /** True whenever a modal UI must suppress world interaction and pickup prompts. */
    bool IsWorldInteractionInputBlocked() const;

    // Exit-door UI is shared per local player, not instantiated by each door.
    void RegisterNearbyExitDoor(AExitDoor* Door);
    void UnregisterNearbyExitDoor(AExitDoor* Door);
    /** The interaction key is the only way to show the puzzle panel. */
    bool OpenExitDoorUI(AExitDoor* Door, ACharacterPlayer* InteractingPlayer);
    void CloseExitDoorUI();
    bool IsExitDoorUIOpen() const { return bExitDoorPanelOpen; }
    /** 체력, 스태미나, 탄약, 퀵슬롯의 불투명도. 각 위젯의 Visibility와 별개라서 1로 되돌리면 원래 상태가 된다. */
    void SetHUDOpacity(float Opacity);
    float GetHUDOpacity() const { return HUDOpacity; }
    /** 체력 바와 스태미나 바를 함께 켜고 끈다. 게임을 끌 때까지 맵이나 캐릭터가 바뀌어도 유지된다. */
    void ToggleVitalBars();
    bool AreVitalBarsShown() const { return bShowVitalBars; }
    /** 크로스헤어(WeaponAim)는 자기 불투명도를 직접 관리하므로 제외한다. */
    static bool IsHUDType(EUIType Type);
    // The active exit may update the shared widget returned by GetUIWidget(EUIType::ExitDoor).
    bool IsActiveExitDoor(const AExitDoor* Door) const;
    void SetExitDoorCursorWanted(const AExitDoor* Door, bool bWantCursor);

private:
    AFPSPlayerController* GetFPSPlayerController() const;
    APlayerController* GetCustomPlayerController() const;
    UGameAudioSubsystem* GetAudioSubsystem() const;

public:
    // All player-screen layers, including weapon-owned HUDs, share this policy.
    static FORCEINLINE int32 GetUIZOrder(EUIType Type)
    {
        switch (Type)
        {
        case EUIType::Stamina: return 1;
        case EUIType::Health: return 1;
        case EUIType::Interaction: return 1;
        case EUIType::WeaponAim: return 2;
        case EUIType::AmmoCounter: return 2;
        case EUIType::MainMenu: return 3;
        case EUIType::MapSelectMenu: return 3;
        case EUIType::SaveFileSlotMenu: return 3;
        case EUIType::PauseMenu: return 10;
        case EUIType::SettingsMenu: return 11;
        case EUIType::GameOver: return 9;
        case EUIType::Inventory: return 3;
        case EUIType::ThrowableWeaponInventory: return 3;
        case EUIType::QuickSlot: return 2;
        case EUIType::ExitDoor: return 5;
        case EUIType::Base: return 0;
        default: return 0;
        }
    }

private:
    static bool IsModalWidgetType(EUIType Type);
    static bool IsPassiveHUDType(EUIType Type);
    void RefreshGameplayItemInputBlock();
    UFUNCTION()
    void HandleModalVisibilityChanged(ESlateVisibility NewVisibility);

    float HUDOpacity = 1.f;
    bool bShowVitalBars = false;
    double LastUIHoverRequestTime = -1.0;
    bool bSuppressUISounds = false;
    bool bAwaitingInventoryUIResult = false;
    ESoundID InventoryUISuccessSound = ESoundID::UI_Confirm;
    void HandleInventoryUIOperationResolved(bool bSucceeded);

    void BindCharacterDelegates();
    void UnbindCharacterDelegates();
    void ReleaseCharacterWidgets(bool bIncludeVitals);
    void ReleaseWidgetsOfType(EUIType UIType);

    template<typename TWidget>
    TWidget* EnsureVitalWidget(TSubclassOf<TWidget> WidgetClass, EUIType UIType);

    void RefreshHealthUI();
    void RefreshStaminaUI();
    void HandleHealthChanged(float MaxHealth, float CurrentHealth);
    void HandleStaminaChanged(float CurrentStamina, float MaxStamina);
    void HandleHeadgearSlotChanged(const FInventorySlot& HeadgearSlot);
    void HandleItemDepletionChanged(const TArray<FInventorySlot>& ItemSlots);
    void HandleMeleeWeaponInventoryChanged(const TArray<FInventorySlot>& Slots);
    void RequestHeadgearSlotTransfer(int32 ItemSlotIndex, bool bEquip);
    void RequestWeaponAttachmentTransfer(FName WeaponInventoryName, int32 WeaponIndex, EWeaponAttachmentSlot SlotType,
        int32 ItemIndex, bool bAttach);
    void RequestWeaponAttachmentMove(FName FromInventoryName, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
        FName ToInventoryName, int32 ToIndex, EWeaponAttachmentSlot ToSlot);
    void RequestWeaponAttachmentDrop(FName WeaponInventoryName, int32 WeaponIndex, EWeaponAttachmentSlot SlotType);

    TWeakObjectPtr<UHealthComponent> BoundHealthComponent;
    TWeakObjectPtr<UStaminaComponent> BoundStaminaComponent;
    FDelegateHandle HealthChangedHandle;
    FDelegateHandle StaminaChangedHandle;

    void SetUIOnlyInput(UBaseUIWidget* FocusWidget);
    void SetGameOnlyInput();
public:
    void Init_BeginPlay();
    void InitMainMenuUI(TSubclassOf<UMainMenuWidget> WidgetClass);
    void InitMapSelectUI(TSubclassOf<UMapSelectMenuWidget> WidgetClass);
    void InitSaveFileSlotUI(TSubclassOf<USaveFileSlotMenuWidget> WidgetClass);
    void InitPauseMenuUI(TSubclassOf<UPauseMenuWidget> WidgetClass);
    void InitGameOverUI(TSubclassOf<UGameOverWidget> WidgetClass);
    void InitHealthBarUI(TSubclassOf<UHealthWidget> WidgetClass);
    void InitStaminaUI(TSubclassOf<UStaminaWidget> WidgetClass);

    void InitInteractionWidget(TSubclassOf<UInteractionWidget> WidgetClass);
    void InitInventoryUI(TSubclassOf<UPlayerDisplayWidget> WidgetClass);
    void InitThrowableWeaponInventoryUI(TSubclassOf<UThrowableWeaponInventoryWidget> WidgetClass);
    void InitQuickSlotUI(TSubclassOf<UQuickSlotWidget> WidgetClass);

    //void InitGameplayUI(TSubclassOf<UBaseUIWidget> WidgetClass); //TODO: ����

    // <PauseMenu>
public:
    void TogglePauseMenu();
    void OpenPauseMenu();
    void ClosePauseMenu();
    bool IsPauseMenuOpened() const;

    // <Settings>
    /** 메인 메뉴와 일시정지 메뉴 위에 연다. 닫으면 열기 전 메뉴로 돌아간다. */
    void OpenSettings(bool bInitialSetup = false);
    void CloseSettings();
private:
    /** 메뉴는 게임을 멈추지 않는다. 메뉴 프레임 제한만 켜고 끈다. */
    void SetMenuFrameLimit(bool bMenuOpen);
    void HandlePauseMenuPlayRequested();
    void HandlePauseMenuOptionRequested();
    void HandlePauseMenuSaveAndExitRequested();
    // <GameOver>
public:
    void OpenGameOverUI(EGameEndReason EndReason);
    void CloseGameOverUI();
    bool IsGameOverUIOpened() const;
private:
    // <MainMenu>
    void HandlePlayRequested();
    void HandleContinueRequested();
    void HandleOptionRequested();
    void HandleExitRequested();
    // <MapSelect>
private:
    void HandlePlayableMapSelected(FPlayableMapInfo MapInfo);
    void HandleMapSelectBackRequested();
    // <SaveSlotMenu>
    //void HandleSaveFileSlotSelected(int32 SlotIndex);
    void HandleSaveFileSlotSelected(FString SlotName);
    void HandleSaveFileSlotBackRequested();
    // <GameEnded>
private:
    void HandleBackToMainMenuRequested();
    //void HandleGameEnded(EGameEndReason EndReason);


    // <HealthBar>


    // <StaminaBar>
public:
    void UpdateStaminaBar(float maxstamina, float currstamina);

    // <Inventory>
public:
    void OpenInventory();
    void CloseInventory();
    bool IsInventoryOpen() const;
    void RequestSwapInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex);
    void RequestDropInventorySlot(FName InventoryName, int32 SlotIndex);
    void RequestUseInventorySlot(FName InventoryName, int32 SlotIndex);
    void RequestReplaceBattery(FName InventoryName, int32 SlotIndex);

    // <ThrowableWeaponInventory>
private:
    void HandleThrowableWeaponEquipRequested(int32 SlotIndex);
public:
    void OpenThrowableWeaponInventory();
    /** bEquipSelection: 휠에서 고른 무기를 장착하고 닫는다. 다른 UI 때문에 닫힐 때는 장착하지 않는다. */
    void CloseThrowableWeaponInventory(bool bEquipSelection = false);
    /** 휠이 마우스 이동을 쓰는 동안에는 시점을 돌리지 않는다. */
    bool IsThrowableWeaponInventoryOpen() const;

    // <Interaction>
public:
    void PlayPopUpInteractionWidgetAnim();
    void ConfigurePickupNotice(EPickupNoticeStyle Style, TSubclassOf<UPickupNoticeWidget> WidgetClass, float Duration);
    void ShowPickupNotice(const FText& Message);
    void ConfigureControlPanelAim(TSubclassOf<UControlPanelAimWidget> WidgetClass);
    /** ViewOffset: 화면 중앙에서 점까지의 각도의 탄젠트. X는 오른쪽, Y는 위쪽이다. */
    void UpdateControlPanelAim(bool bVisible, bool bOnButton, const FVector2D& ViewOffset = FVector2D::ZeroVector);
    void UpdateInteractionUI(bool bFlag = false, FVector NewLocation = FVector::ZeroVector);


protected:
    TTuple<FVector2D, bool> GetScreenPositionOfWorldLocation(const FVector& SearchLocation) const;
    bool IsInViewport(FVector2D ActorScreenPosition, float ScreenRatio_Width = 0.0f, float ScreenRatio_Height = 0.0f) const;


private:
    bool EnsureExitDoorWidget(TSubclassOf<UExitDoorWidget> WidgetClass);
    void ReleaseExitDoorWidget();
    void ReleaseExitDoorCursor();
    bool IsOtherModalUIVisible() const;
    void HandleExitDoorSlotClicked(int32 SlotIndex);

    // Weak actor references: level actors must not be kept alive by a local-player subsystem.
    TArray<TWeakObjectPtr<AExitDoor>> NearbyExitDoors;
    TWeakObjectPtr<AExitDoor> ActiveExitDoor;
    TWeakObjectPtr<APlayerController> ExitDoorCursorController;
    bool bExitDoorOwnsCursor = false;
    bool bExitDoorPanelOpen = false;
    // Prevent Escape from closing the panel and opening PauseMenu in the same frame.
    uint64 LastExitDoorClosedFrame = MAX_uint64;

    UPROPERTY()
    TMap<EUIType, FUIWidgetArray> UIWidgets;

    UPROPERTY()
    TObjectPtr<ACharacterPlayer> CharacterPlayer;

    void ReleasePickupNotice();

    UPROPERTY()
    TObjectPtr<UPickupNoticeWidget> PickupNoticeWidget;
    UPROPERTY()
    TSubclassOf<UPickupNoticeWidget> PickupNoticeWidgetClass;
    EPickupNoticeStyle PickupNoticeStyle{};
    float PickupNoticeDuration = 2.f;

    void ReleaseControlPanelAim();

    UPROPERTY()
    TObjectPtr<UControlPanelAimWidget> ControlPanelAimWidget;
    UPROPERTY()
    TSubclassOf<UControlPanelAimWidget> ControlPanelAimWidgetClass;
};


template<typename TWidget>
TWidget* UPlayerUISubsystem::CreateAndRegisterWidget(TSubclassOf<TWidget> WidgetClass)
{
    static_assert(TIsDerivedFrom<TWidget, UBaseUIWidget>::Value, "TWidget must inherit from UBaseUIWidget.");

    if (!WidgetClass)
    {
        UE_LOG(LogTemp, Warning, TEXT("InitGameplayUI: WidgetClass is invalid."));
        return nullptr;
    }

    ULocalPlayer* LocalPlayer = GetLocalPlayer();

    if (!IsValid(LocalPlayer))
    {
        UE_LOG(LogTemp, Warning, TEXT("InitGameplayUI: LocalPlayer is invalid."));
        return nullptr;
    }

    APlayerController* PlayerController = LocalPlayer->GetPlayerController(GetWorld());
    if (!IsValid(PlayerController))
    {
        UE_LOG(LogTemp, Warning, TEXT("InitGameplayUI: PlayerController is invalid."));
        return nullptr;
    }

    TWidget* NewWidget = CreateWidget<TWidget>(PlayerController, WidgetClass);

    if (!IsValid(NewWidget))
    {
        UE_LOG(LogTemp, Warning, TEXT("InitGameplayUI: Failed to create widget. Class: %s"), *GetNameSafe(WidgetClass));
        return nullptr;
    }

    RegisterUIWidget(NewWidget);

    UE_LOG(LogTemp, Verbose, TEXT("PlayerUISubsystem: registered widget %s"), *GetNameSafe(NewWidget));

    return NewWidget;
}
