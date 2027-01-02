#include "PlayerUISubsystem.h"
#include "GameFlowSubsystem.h"

#include "UI/MainMenuWidget.h"
#include "UI/MapSelectMenuWidget.h"
#include "UI/SaveFileSlotMenuWidget.h"
#include "UI/PauseMenuWidget.h"
#include "UI/GameOverWidget.h"
#include "UI/HealthWidget.h"
#include "UI/StaminaWidget.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "Items/InventorySystemComponent.h"
#include "Items/InventorySlot.h"
#include "UI/ThrowableWeaponInventoryWidget.h"
#include "UI/InteractionWidget.h"
#include "UI/PickupNoticeWidget.h"
#include "UI/ControlPanelAimWidget.h"
#include "UI/QuickSlotWidget.h"
#include "UI/ExitDoorWidget.h"
#include "UI/SettingsMenuWidget.h"
#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameSettingsSubsystem.h"
#include "Objects/ExitDoor.h"

#include "Instance/DefaultGameInstance.h"
#include "Characters/Player/FPSPlayerController.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/InteractionComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "SaveSystem/SaveGameSubsystem.h"
//#include "SaveSystem/SaveGameCustom.h"

#include "SoundSystem/GameAudioSubsystem.h"
#include "SoundSystem/UIAudioPolicy.h"
#include "HAL/PlatformTime.h"

#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "SceneView.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "UObject/UObjectIterator.h"

void UPlayerUISubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::Initialize(FSubsystemCollectionBase& Collection)"));
}

void UPlayerUISubsystem::Deinitialize()
{
    bSuppressUISounds = true;
    UnbindCharacterDelegates();
    ReleaseCharacterWidgets(true);

    // Door actors may be ending play concurrently with the local-player subsystem.
    CloseExitDoorUI();
    ReleaseExitDoorCursor();
    ActiveExitDoor.Reset();
    NearbyExitDoors.Reset();
    ReleaseExitDoorWidget();

    for (TPair<EUIType, FUIWidgetArray>& Pair : UIWidgets)
    {
        for (UBaseUIWidget* Widget : Pair.Value.Widgets)
        {
            if (IsValid(Widget))
            {
                Widget->OnVisibilityChanged.RemoveDynamic(this, &ThisClass::HandleModalVisibilityChanged);
                Widget->RemoveFromParent();
            }
        }
        Pair.Value.Widgets.Reset();
    }

    UIWidgets.Reset();
    RefreshGameplayItemInputBlock();
    CharacterPlayer = nullptr;

    Super::Deinitialize();
}

void UPlayerUISubsystem::RegisterUIWidget(UBaseUIWidget* NewWidget)
{
    if (!IsValid(NewWidget)) { return; }

    const EUIType UIType = NewWidget->GetUIType();
    const int32 Layer = GetUIZOrder(UIType);

    if (!Layer)
    {
        UE_LOG(LogTemp, Error, TEXT("UI layer is missing: %s"), *UEnum::GetValueAsString(UIType));
        return;
    }

    FUIWidgetArray& WidgetArray = UIWidgets.FindOrAdd(UIType);

    WidgetArray.Widgets.AddUnique(NewWidget);
    if (IsModalWidgetType(UIType))
        NewWidget->OnVisibilityChanged.AddUniqueDynamic(this, &ThisClass::HandleModalVisibilityChanged);
    if (IsPassiveHUDType(UIType) && NewWidget->IsVisible())
        NewWidget->SetVisibility(ESlateVisibility::HitTestInvisible);

    if (!NewWidget->IsInViewport() && !NewWidget->AddToPlayerScreen(Layer))
    {
        UE_LOG(LogTemp, Warning, TEXT("Failed to add UI to player screen: %s"), *GetNameSafe(NewWidget));
        UnregisterUIWidget(NewWidget);
    }
    if (IsModalWidgetType(UIType)) RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::UnregisterUIWidget(UBaseUIWidget* Widget)
{
    if (!IsValid(Widget)) { return; }
    const bool bModal = IsModalWidgetType(Widget->GetUIType());
    Widget->OnVisibilityChanged.RemoveDynamic(this, &ThisClass::HandleModalVisibilityChanged);

    for (auto It = UIWidgets.CreateIterator(); It; ++It)
    {
        It.Value().Widgets.Remove(Widget);
        if (It.Value().Widgets.IsEmpty())
        {
            It.RemoveCurrent();
        }
    }
    if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(Widget)) Display->ResetInventoryInteraction();
    Widget->RemoveFromParent();
    if (bModal) RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::RegisterNearbyExitDoor(AExitDoor* Door)
{
    if (!IsValid(Door)) { return; }

    NearbyExitDoors.RemoveAll([Door](const TWeakObjectPtr<AExitDoor>& Entry)
        {
            return !Entry.IsValid() || Entry.Get() == Door;
        });
    NearbyExitDoors.Add(Door);

    // Do NOT show the puzzle panel just because the player entered the volume.
}

void UPlayerUISubsystem::UnregisterNearbyExitDoor(AExitDoor* Door)
{
    if (ActiveExitDoor.Get() == Door)
    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        CloseExitDoorUI();
    }
    NearbyExitDoors.RemoveAll([Door](const TWeakObjectPtr<AExitDoor>& Entry)
        {
            return !Entry.IsValid() || Entry.Get() == Door;
        });
}

bool UPlayerUISubsystem::IsActiveExitDoor(const AExitDoor* Door) const
{
    return bExitDoorPanelOpen && IsValid(Door) && ActiveExitDoor.Get() == Door;
}

bool UPlayerUISubsystem::OpenExitDoorUI(AExitDoor* Door, ACharacterPlayer* InteractingPlayer)
{
    if (!IsValid(Door) || !IsValid(InteractingPlayer) ||
        !Door->IsPlayerInExitRange(InteractingPlayer) ||
        InteractingPlayer->GetController() != GetCustomPlayerController() ||
        IsOtherModalUIVisible())
    {
        return false;
    }

    // Verify that the interaction key was pressed while actually targeting this door.
    const UInteractionComponent* Interaction = InteractingPlayer->GetInteractionComponent();
    if (!IsValid(Interaction) || Interaction->GetCurrentInteractionTarget() != Door)
    {
        return false;
    }

    if (!NearbyExitDoors.ContainsByPredicate([Door](const TWeakObjectPtr<AExitDoor>& Entry)
        { return Entry.Get() == Door; }))
    {
        return false;
    }

    if (!EnsureExitDoorWidget(Door->WidgetClass)) { return false; }

    const bool bWasOpen = bExitDoorPanelOpen && ActiveExitDoor.Get() == Door;
    // A different door can be opened only by explicitly interacting with it.
    if (bExitDoorPanelOpen && ActiveExitDoor.Get() != Door)
    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        CloseExitDoorUI();
    }

    ActiveExitDoor = Door;
    bExitDoorPanelOpen = true;
    UpdateInteractionUI(false, FVector::ZeroVector);
    ShowUI(EUIType::ExitDoor);
    if (UExitDoorWidget* Widget = Cast<UExitDoorWidget>(GetUIWidget(EUIType::ExitDoor)))
    {
        Widget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    }

    Door->RefreshWidget();
    SetExitDoorCursorWanted(Door, true);
    if (!bWasOpen) PlayUISound(ESoundID::UI_Open);
    return true;
}

void UPlayerUISubsystem::CloseExitDoorUI()
{
    if (!bExitDoorPanelOpen) { return; }

    AExitDoor* PreviouslyOpenDoor = ActiveExitDoor.Get();
    bExitDoorPanelOpen = false;
    ActiveExitDoor.Reset();
    LastExitDoorClosedFrame = GFrameCounter;

    HideUI(EUIType::ExitDoor);
    PlayUISound(ESoundID::UI_Close);
    ReleaseExitDoorCursor();

    // If the player is still looking at the exit, show its interaction prompt again.
    if (IsValid(PreviouslyOpenDoor) && IsValid(PreviouslyOpenDoor->NearbyPlayer))
    {
        PreviouslyOpenDoor->RefreshInteractionPrompt(PreviouslyOpenDoor->NearbyPlayer);
    }
}

bool UPlayerUISubsystem::EnsureExitDoorWidget(TSubclassOf<UExitDoorWidget> WidgetClass)
{
    if (!WidgetClass) { WidgetClass = UExitDoorWidget::StaticClass(); }

    // Like the other UIs, the widget lives only in the UIWidgets registry.
    UExitDoorWidget* Widget = Cast<UExitDoorWidget>(GetUIWidget(EUIType::ExitDoor));

    // Different exits may use different WBP subclasses. Replace the registered widget.
    if (IsValid(Widget) && Widget->GetClass() != WidgetClass.Get())
    {
        ReleaseExitDoorWidget();
        Widget = nullptr;
    }

    if (!IsValid(Widget))
    {
        APlayerController* PlayerController = GetCustomPlayerController();
        if (!IsValid(PlayerController)) { return false; }

        Widget = CreateWidget<UExitDoorWidget>(PlayerController, WidgetClass);
        if (!IsValid(Widget))
        {
            UE_LOG(LogTemp, Warning, TEXT("PlayerUISubsystem: failed to create ExitDoorWidget."));
            return false;
        }

        // RegisterUIWidget stores it in UIWidgets[EUIType::ExitDoor] and adds it to the screen.
        Widget->SetVisibility(ESlateVisibility::Collapsed);
        RegisterUIWidget(Widget);
        if (GetUIWidget(EUIType::ExitDoor) != Widget)
        {
            UE_LOG(LogTemp, Error, TEXT("PlayerUISubsystem: failed to register ExitDoorWidget."));
            Widget->RemoveFromParent();
            return false;
        }

        Widget->OnSlotClicked.AddUObject(this, &UPlayerUISubsystem::HandleExitDoorSlotClicked);
        HideUI(EUIType::ExitDoor);
    }

    return true;
}

void UPlayerUISubsystem::ReleaseExitDoorWidget()
{
    UExitDoorWidget* Widget = Cast<UExitDoorWidget>(GetUIWidget(EUIType::ExitDoor));
    if (!IsValid(Widget)) { return; }

    Widget->OnSlotClicked.RemoveAll(this);
    UnregisterUIWidget(Widget);
}

void UPlayerUISubsystem::HandleExitDoorSlotClicked(int32 SlotIndex)
{
    AExitDoor* Door = ActiveExitDoor.Get();
    if (!IsValid(Door) || !IsValid(Door->NearbyPlayer)) { return; }
    PlayUISound(ESoundID::UI_Click);
    Door->HandleSlotClicked(SlotIndex);
}

bool UPlayerUISubsystem::IsWorldInteractionInputBlocked() const
{
    return IsExitDoorUIOpen() || IsOtherModalUIVisible();
}

bool UPlayerUISubsystem::IsOtherModalUIVisible() const
{
    for (const TPair<EUIType, FUIWidgetArray>& Pair : UIWidgets)
    {
        if (!IsModalWidgetType(Pair.Key) || Pair.Key == EUIType::ExitDoor) continue;
        for (const UBaseUIWidget* Widget : Pair.Value.Widgets)
        {
            if (IsValid(Widget) && Widget->IsInViewport() && Widget->IsVisible()) return true;
        }
    }
    return false;
}

void UPlayerUISubsystem::ReleaseExitDoorCursor()
{
    if (!bExitDoorOwnsCursor) { return; }
    bExitDoorOwnsCursor = false;

    APlayerController* PlayerController = ExitDoorCursorController.Get();
    ExitDoorCursorController.Reset();
    if (!IsValid(PlayerController) || IsOtherModalUIVisible()) { return; }

    PlayerController->SetInputMode(FInputModeGameOnly());
    PlayerController->SetShowMouseCursor(false);
}

void UPlayerUISubsystem::SetExitDoorCursorWanted(const AExitDoor* Door, bool bWantCursor)
{
    if (!bExitDoorPanelOpen || !IsValid(Door) || ActiveExitDoor.Get() != Door) { return; }
    if (!bWantCursor)
    {
        ReleaseExitDoorCursor();
        return;
    }

    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }

    // Another menu may have restored GameOnly input after we originally owned it.
    if (bExitDoorOwnsCursor && !PlayerController->bShowMouseCursor)
    {
        bExitDoorOwnsCursor = false;
        ExitDoorCursorController.Reset();
    }

    // Never take over a modal UI or a cursor already owned by another widget.
    if (IsOtherModalUIVisible()) { return; }
    if (!bExitDoorOwnsCursor && !PlayerController->bShowMouseCursor)
    {
        FInputModeGameAndUI InputMode;
        InputMode.SetHideCursorDuringCapture(false);
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        if (UExitDoorWidget* Widget = Cast<UExitDoorWidget>(GetUIWidget(EUIType::ExitDoor)))
        {
            InputMode.SetWidgetToFocus(Widget->TakeWidget());
        }
        PlayerController->SetInputMode(InputMode);
        PlayerController->SetShowMouseCursor(true);
        ExitDoorCursorController = PlayerController;
        bExitDoorOwnsCursor = true;
    }
    else if (UExitDoorWidget* Widget = Cast<UExitDoorWidget>(GetUIWidget(EUIType::ExitDoor)))
    {
        Widget->SetUserFocus(PlayerController);
    }
}

void UPlayerUISubsystem::ShowUI(EUIType UIType)
{
    FUIWidgetArray* WidgetArray = UIWidgets.Find(UIType);

    if (!WidgetArray) { return; }

    for (UBaseUIWidget* Widget : WidgetArray->Widgets)
    {
        if (IsValid(Widget))
        {
            Widget->SetVisibility(IsPassiveHUDType(UIType)
                ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
        }
    }
    RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::HideUI(EUIType UIType)
{
    FUIWidgetArray* WidgetArray = UIWidgets.Find(UIType);

    if (!WidgetArray) { return; }

    for (UBaseUIWidget* Widget : WidgetArray->Widgets)
    {
        if (IsValid(Widget))
        {
            if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(Widget)) Display->ResetInventoryInteraction();
            Widget->SetVisibility(ESlateVisibility::Collapsed);
        }
    }
    RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::ShowUI(UBaseUIWidget* UIPtr)
{
    if (IsValid(UIPtr))
    {
        const EUIType Type = UIPtr->GetUIType();
        UIPtr->SetVisibility(IsPassiveHUDType(Type)
            ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Visible);
    }
    RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::HideUI(UBaseUIWidget* UIPtr)
{
    if (IsValid(UIPtr))
    {
        if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(UIPtr)) Display->ResetInventoryInteraction();
        UIPtr->SetVisibility(ESlateVisibility::Collapsed);
    }
    RefreshGameplayItemInputBlock();
}

UBaseUIWidget* UPlayerUISubsystem::GetUIWidget(EUIType UIType) const
{
    const FUIWidgetArray* WidgetArray = UIWidgets.Find(UIType);

    if (!WidgetArray) { return nullptr; }

    for (UBaseUIWidget* Widget : WidgetArray->Widgets)
    {
        if (IsValid(Widget))
        {
            return Widget;
        }
    }

    return nullptr;
}

void UPlayerUISubsystem::SetControlledCharacter(ACharacterPlayer* NewCharacter)
{
    if (CharacterPlayer.Get() == NewCharacter)
    {
        if (IsValid(NewCharacter)) { BindCharacterDelegates(); }
        RefreshGameplayItemInputBlock();
        return;
    }

    UnbindCharacterDelegates();
    if (CharacterPlayer || !IsValid(NewCharacter))
    {
        ReleaseCharacterWidgets(!IsValid(NewCharacter));
    }
    if (IsValid(CharacterPlayer))
        if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
            Inventory->SetGameplayItemInputBlockedByUI(false);
    CharacterPlayer = IsValid(NewCharacter) ? NewCharacter : nullptr;
    BindCharacterDelegates();
    RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::ClearControlledCharacter(const ACharacterPlayer* ExpectedCharacter)
{
    // An old Pawn/controller must not clear a newly possessed Pawn's HUD.
    if (ExpectedCharacter && CharacterPlayer.Get() == ExpectedCharacter)
    {
        SetControlledCharacter(nullptr);
    }
}

AFPSPlayerController* UPlayerUISubsystem::GetFPSPlayerController() const
{
    const ULocalPlayer* LocalPlayer = GetLocalPlayer();

    if (!LocalPlayer)
    {
        return nullptr;
    }

    return Cast<AFPSPlayerController>(LocalPlayer->GetPlayerController(GetWorld()));
}

APlayerController* UPlayerUISubsystem::GetCustomPlayerController() const
{
    const ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!LocalPlayer) { return nullptr; }
    return Cast<APlayerController>(LocalPlayer->GetPlayerController(GetWorld()));
}

UGameAudioSubsystem* UPlayerUISubsystem::GetAudioSubsystem() const
{
    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return nullptr; }

    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();

    if (!IsValid(GameInstance))
    {
        return nullptr;
    }

    return GameInstance->GetSubsystem<UGameAudioSubsystem>();
}

void UPlayerUISubsystem::PlayUISound(ESoundID SoundID)
{
    const double Now = FPlatformTime::Seconds();
    if (!FUIAudioPolicy::CanSubmit(SoundID, bSuppressUISounds, Now, LastUIHoverRequestTime)) return;
    UGameAudioSubsystem* AudioSubsystem = GetAudioSubsystem();
    if (!IsValid(AudioSubsystem)) { return; }
    if (AudioSubsystem->TryPlaySound2D(SoundID) && SoundID == ESoundID::UI_Hover)
    {
        LastUIHoverRequestTime = Now;
    }
}

void UPlayerUISubsystem::BindCharacterDelegates()
{
    if (!IsValid(CharacterPlayer)) { return; }

    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        if (!Inventory->OnInventoryOperationResolved.IsBoundToObject(this))
        {
            Inventory->OnInventoryOperationResolved.AddUObject(this, &ThisClass::HandleInventoryUIOperationResolved);
        }
        if (!Inventory->OnHeadgearSlotChanged.IsBoundToObject(this))
        {
            Inventory->OnHeadgearSlotChanged.AddUObject(this, &ThisClass::HandleHeadgearSlotChanged);
        }
        if (!Inventory->OnMeleeWeaponInventoryChanged.IsBoundToObject(this))
        {
            Inventory->OnMeleeWeaponInventoryChanged.AddUObject(this, &ThisClass::HandleMeleeWeaponInventoryChanged);
        }
        if (!Inventory->OnItemDepletionChanged.IsBoundToObject(this))
        {
            Inventory->OnItemDepletionChanged.AddUObject(this, &ThisClass::HandleItemDepletionChanged);
        }
    }

    UHealthComponent* Health = CharacterPlayer->GetHealthComponent();
    UStaminaComponent* Stamina = CharacterPlayer->GetStaminaComponent();

    if (BoundHealthComponent.Get() != Health || !HealthChangedHandle.IsValid())
    {
        if (UHealthComponent* Old = BoundHealthComponent.Get())
        {
            Old->OnHealthChanged.Remove(HealthChangedHandle);
        }
        HealthChangedHandle.Reset();
        BoundHealthComponent.Reset();
        if (IsValid(Health))
        {
            BoundHealthComponent = Health;
            HealthChangedHandle = Health->OnHealthChanged.AddUObject(this, &ThisClass::HandleHealthChanged);
        }
    }
    if (BoundStaminaComponent.Get() != Stamina || !StaminaChangedHandle.IsValid())
    {
        if (UStaminaComponent* Old = BoundStaminaComponent.Get())
        {
            Old->OnStaminaChanged.Remove(StaminaChangedHandle);
        }
        StaminaChangedHandle.Reset();
        BoundStaminaComponent.Reset();
        if (IsValid(Stamina))
        {
            BoundStaminaComponent = Stamina;
            StaminaChangedHandle = Stamina->OnStaminaChanged.AddUObject(this, &ThisClass::HandleStaminaChanged);
        }
    }
    // Multicast delegates do not replay previous broadcasts.
    RefreshHealthUI();
    RefreshStaminaUI();
}

void UPlayerUISubsystem::UnbindCharacterDelegates()
{
    if (UHealthComponent* Health = BoundHealthComponent.Get())
    {
        Health->OnHealthChanged.Remove(HealthChangedHandle);
    }
    if (UStaminaComponent* Stamina = BoundStaminaComponent.Get())
    {
        Stamina->OnStaminaChanged.Remove(StaminaChangedHandle);
    }
    HealthChangedHandle.Reset();
    StaminaChangedHandle.Reset();
    BoundHealthComponent.Reset();
    BoundStaminaComponent.Reset();

    // These pre-existing gameplay widgets still subscribe directly to the Pawn.
    // Detach them before releasing the old Pawn's widgets on a possession change.
    if (!IsValid(CharacterPlayer)) { return; }
    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        Inventory->OnHeadgearSlotChanged.RemoveAll(this);
        Inventory->OnItemDepletionChanged.RemoveAll(this);
        Inventory->OnMeleeWeaponInventoryChanged.RemoveAll(this);
        Inventory->OnInventoryOperationResolved.RemoveAll(this);
    }
    CharacterPlayer->OnInteractionUIPopUpDelegate.RemoveAll(this);
    CharacterPlayer->OnInteractionUIUpdatedDelegate.RemoveAll(this);
    if (const FUIWidgetArray* Array = UIWidgets.Find(EUIType::Inventory))
    {
        for (UBaseUIWidget* Widget : Array->Widgets)
        {
            if (!IsValid(Widget)) { continue; }
            CharacterPlayer->OnInventoryCreatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnInventoryUpdatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnPrimaryWeaponInventoryCreatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnPrimaryWeaponInventoryUpdated.RemoveAll(Widget);
            CharacterPlayer->OnSecondaryWeaponInventoryCreatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnSecondaryWeaponInventoryUpdated.RemoveAll(Widget);
        }
    }
    if (const FUIWidgetArray* Array = UIWidgets.Find(EUIType::ThrowableWeaponInventory))
    {
        for (UBaseUIWidget* Widget : Array->Widgets)
        {
            if (!IsValid(Widget)) { continue; }
            CharacterPlayer->OnThrowableWeaponInventoryCreatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnThrowableWeaponInventoryUpdatedDelegate.RemoveAll(Widget);
        }
    }
    if (const FUIWidgetArray* Array = UIWidgets.Find(EUIType::QuickSlot))
    {
        for (UBaseUIWidget* Widget : Array->Widgets)
        {
            if (!IsValid(Widget)) { continue; }
            CharacterPlayer->OnQuickSlotUpdatedDelegate.RemoveAll(Widget);
            CharacterPlayer->OnQuickSlotSelectionChanged.RemoveAll(Widget);
            CharacterPlayer->OnFireWithoutAmmo.RemoveAll(Widget);
        }
    }
}

void UPlayerUISubsystem::ReleaseWidgetsOfType(EUIType UIType)
{
    FUIWidgetArray* Array = UIWidgets.Find(UIType);
    if (!Array) { return; }
    // Remove the registry entry first; RemoveFromParent can run widget callbacks.
    FUIWidgetArray OldWidgets = MoveTemp(*Array);
    UIWidgets.Remove(UIType);
    for (UBaseUIWidget* Widget : OldWidgets.Widgets)
    {
        if (!IsValid(Widget)) { continue; }
        if (UThrowableWeaponInventoryWidget* Throwable = Cast<UThrowableWeaponInventoryWidget>(Widget))
        {
            Throwable->OnThrowableWeaponEquipRequested.RemoveAll(this);
        }
        if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(Widget))
        {
            Display->ResetInventoryInteraction();
            Display->OnHeadgearSlotTransferRequested.RemoveAll(this);
            Display->OnWeaponAttachmentTransferRequested.RemoveAll(this);
            Display->OnWeaponAttachmentMoveRequested.RemoveAll(this);
            Display->OnWeaponAttachmentDropRequested.RemoveAll(this);
            auto UnbindInventory = [this](auto Inventory)
                {
                    if (!Inventory) { return; }
                    Inventory->OnDropInventorySlotRequestedDelegate.RemoveAll(this);
                    Inventory->OnSwapInventorySlotsRequestedDelegate.RemoveAll(this);
                    Inventory->OnUseInventorySlotRequestedDelegate.RemoveAll(this);
                    Inventory->OnReplaceBatteryRequestedDelegate.RemoveAll(this);
                };
            UnbindInventory(Display->GetItemInventoryUIWidget());
            UnbindInventory(Display->GetPrimaryWeaponInventoryUIWidget());
            UnbindInventory(Display->GetSecondaryWeaponInventoryUIWidget());
            UnbindInventory(Display->GetHeadgearInventoryUIWidget());
            UnbindInventory(Display->GetMeleeWeaponInventoryUIWidget());
        }
        Widget->OnVisibilityChanged.RemoveDynamic(this, &ThisClass::HandleModalVisibilityChanged);
        Widget->RemoveFromParent();
    }
    if (IsModalWidgetType(UIType)) RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::ReleaseCharacterWidgets(bool bIncludeVitals)
{
    ReleaseWidgetsOfType(EUIType::Interaction);
    ReleasePickupNotice();
    ReleaseControlPanelAim();
    ReleaseWidgetsOfType(EUIType::Inventory);
    ReleaseWidgetsOfType(EUIType::ThrowableWeaponInventory);
    ReleaseWidgetsOfType(EUIType::QuickSlot);
    if (bIncludeVitals)
    {
        ReleaseWidgetsOfType(EUIType::Health);
        ReleaseWidgetsOfType(EUIType::Stamina);
    }
}

void UPlayerUISubsystem::SetUIOnlyInput(UBaseUIWidget* FocusWidget)
{
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    PlayerController->SetShowMouseCursor(true);
    FInputModeUIOnly InputMode;
    if (IsValid(FocusWidget))
    {
        InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
    }
    PlayerController->SetInputMode(InputMode);
}

void UPlayerUISubsystem::SetGameOnlyInput()
{
    APlayerController* PlayerController = GetCustomPlayerController();

    if (!IsValid(PlayerController)) { return; }

    PlayerController->SetShowMouseCursor(false);

    FInputModeGameOnly InputMode;
    PlayerController->SetInputMode(InputMode);
}

void UPlayerUISubsystem::Init_BeginPlay()
{

}

void UPlayerUISubsystem::InitMainMenuUI(TSubclassOf<UMainMenuWidget> WidgetClass)
{
    if (!WidgetClass) { return; }

    APlayerController* PlayerController = GetCustomPlayerController();

    if (!PlayerController) { return; }

    UMainMenuWidget* MainMenuWidget = CreateWidget<UMainMenuWidget>(PlayerController, WidgetClass);

    if (!MainMenuWidget) { return; }

    RegisterUIWidget(MainMenuWidget);

    MainMenuWidget->OnPlayNewGameRequested.AddUObject(this, &UPlayerUISubsystem::HandlePlayRequested);
    MainMenuWidget->OnContinueRequested.AddUObject(this, &UPlayerUISubsystem::HandleContinueRequested);
    MainMenuWidget->OnOptionRequested.AddUObject(this, &UPlayerUISubsystem::HandleOptionRequested);
    MainMenuWidget->OnExitRequested.AddUObject(this, &UPlayerUISubsystem::HandleExitRequested);

    ShowUI(EUIType::MainMenu);
    SetUIOnlyInput(MainMenuWidget);

    if (UGameSettingsSubsystem* SettingsSubsystem = UGameSettingsSubsystem::Get(PlayerController)) { SettingsSubsystem->SetMenuOpen(true); }
    const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
    if (Settings && !Settings->bInitialSetupDone) { OpenSettings(true); }
}

void UPlayerUISubsystem::InitMapSelectUI(TSubclassOf<UMapSelectMenuWidget> WidgetClass)
{
    if (!WidgetClass) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UMapSelectMenuWidget* MapSelectMenuWidget = CreateWidget<UMapSelectMenuWidget>(PlayerController, WidgetClass);
    if (!IsValid(MapSelectMenuWidget)) { return; }
    MapSelectMenuWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(MapSelectMenuWidget);
    MapSelectMenuWidget->OnPlayableMapSelected.AddUObject(this, &UPlayerUISubsystem::HandlePlayableMapSelected);
    MapSelectMenuWidget->OnBackRequested.AddUObject(this, &UPlayerUISubsystem::HandleMapSelectBackRequested);
    HideUI(EUIType::MapSelectMenu);
}

void UPlayerUISubsystem::InitSaveFileSlotUI(TSubclassOf<USaveFileSlotMenuWidget> WidgetClass)
{
    if (!WidgetClass) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    USaveFileSlotMenuWidget* SaveFileSlotMenuWidget = CreateWidget<USaveFileSlotMenuWidget>(PlayerController, WidgetClass);
    if (!IsValid(SaveFileSlotMenuWidget)) { return; }
    SaveFileSlotMenuWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(SaveFileSlotMenuWidget);
    SaveFileSlotMenuWidget->OnSaveFileSlotSelected.AddUObject(this, &UPlayerUISubsystem::HandleSaveFileSlotSelected);
    SaveFileSlotMenuWidget->OnBackRequested.AddUObject(this, &UPlayerUISubsystem::HandleSaveFileSlotBackRequested);
    HideUI(EUIType::SaveFileSlotMenu);
}

//void UPlayerUISubsystem::InitGameplayUI()
//{
//    SetGameOnlyInput();
//
//    HideUI(EUIType::MainMenu);
//    HideUI(EUIType::SaveFileSlotMenu);
//
//    // Health, Stamina, AmmoCounter ���� Gameplay UI �ʱ�ȭ
//}

void UPlayerUISubsystem::InitPauseMenuUI(TSubclassOf<UPauseMenuWidget> WidgetClass)
{
    if (!WidgetClass) { return; }

    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }

    UPauseMenuWidget* PauseMenuWidget = CreateWidget<UPauseMenuWidget>(PlayerController, WidgetClass);
    if (!IsValid(PauseMenuWidget)) { return; }

    PauseMenuWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(PauseMenuWidget);

    PauseMenuWidget->OnPlayRequested.AddUObject(this, &UPlayerUISubsystem::HandlePauseMenuPlayRequested);
    PauseMenuWidget->OnOptionRequested.AddUObject(this, &UPlayerUISubsystem::HandlePauseMenuOptionRequested);
    PauseMenuWidget->OnSaveAndExitRequested.AddUObject(this, &UPlayerUISubsystem::HandlePauseMenuSaveAndExitRequested);

    HideUI(EUIType::PauseMenu);

    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::InitPauseMenuUI(TSubclassOf<UPauseMenuWidget> WidgetClass)"));
}

void UPlayerUISubsystem::InitGameOverUI(TSubclassOf<UGameOverWidget> WidgetClass)
{
    if (!WidgetClass) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UGameOverWidget* GameOverWidget = CreateWidget<UGameOverWidget>(PlayerController, WidgetClass);
    if (!IsValid(GameOverWidget)) { return; }
    GameOverWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(GameOverWidget);

    GameOverWidget->OnMainMenuRequested.AddUObject(this, &UPlayerUISubsystem::HandleBackToMainMenuRequested);
    //TODO: ���� ���� slot�� ���� ó���� �Ϸ��ϰ� ������ �����ؾ���.
    GameOverWidget->OnExitRequested.AddUObject(this, &UPlayerUISubsystem::HandleExitRequested);

    HideUI(EUIType::GameOver);
}

bool UPlayerUISubsystem::IsPauseMenuOpened() const
{
    const UBaseUIWidget* PauseMenuWidget = GetUIWidget(EUIType::PauseMenu);

    if (!IsValid(PauseMenuWidget))
    {
        return false;
        UE_LOG(LogTemp, Error, TEXT("UPlayerUISubsystem::IsPauseMenuOpened(): PauseMenuWidget is invalid"));
    }

    return PauseMenuWidget->IsVisible();
}

template<typename TWidget>
TWidget* UPlayerUISubsystem::EnsureVitalWidget(TSubclassOf<TWidget> WidgetClass, EUIType UIType)
{
    if (!WidgetClass)
    {
        ReleaseWidgetsOfType(UIType);
        UE_LOG(LogTemp, Warning, TEXT("Vital widget class is not assigned: %s"), *UEnum::GetValueAsString(UIType));
        return nullptr;
    }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return nullptr; }

    TWidget* Widget = Cast<TWidget>(GetUIWidget(UIType));
    const FUIWidgetArray* Array = UIWidgets.Find(UIType);
    if (IsValid(Widget) && Array && Array->Widgets.Num() == 1 &&
        Widget->GetClass() == WidgetClass.Get() && Widget->GetOwningPlayer() == PlayerController)
    {
        if (!Widget->IsInViewport()) { RegisterUIWidget(Widget); }
        return Widget->IsInViewport() ? Widget : nullptr;
    }

    ReleaseWidgetsOfType(UIType);
    Widget = CreateWidget<TWidget>(PlayerController, WidgetClass);
    if (!IsValid(Widget)) { return nullptr; }
    if (Widget->GetUIType() != UIType)
    {
        UE_LOG(LogTemp, Error, TEXT("Unexpected UI type for %s"), *GetNameSafe(Widget));
        return nullptr;
    }
    // Avoid displaying the WBP's default percentage before its first snapshot.
    Widget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(Widget);
    return Widget->IsInViewport() && GetUIWidget(UIType) == Widget ? Widget : nullptr;
}

void UPlayerUISubsystem::InitHealthBarUI(TSubclassOf<UHealthWidget> WidgetClass)
{
    if (EnsureVitalWidget(WidgetClass, EUIType::Health)) { RefreshHealthUI(); }
}

void UPlayerUISubsystem::InitStaminaUI(TSubclassOf<UStaminaWidget> WidgetClass)
{
    if (EnsureVitalWidget(WidgetClass, EUIType::Stamina)) { RefreshStaminaUI(); }
}

void UPlayerUISubsystem::ToggleVitalBars()
{
    bShowVitalBars = !bShowVitalBars;
    RefreshHealthUI();
    RefreshStaminaUI();
}

void UPlayerUISubsystem::RefreshHealthUI()
{
    UHealthWidget* Widget = Cast<UHealthWidget>(GetUIWidget(EUIType::Health));
    if (!IsValid(Widget)) { return; }
    if (UHealthComponent* Health = BoundHealthComponent.Get())
    {
        Widget->SetVisibility(bShowVitalBars ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        HandleHealthChanged(Health->GetMaxHealth(), Health->GetCurrentHealth());
    }
    else { Widget->SetVisibility(ESlateVisibility::Collapsed); }
}

void UPlayerUISubsystem::RefreshStaminaUI()
{
    UStaminaWidget* Widget = Cast<UStaminaWidget>(GetUIWidget(EUIType::Stamina));
    if (!IsValid(Widget)) { return; }
    if (UStaminaComponent* Stamina = BoundStaminaComponent.Get())
    {
        Widget->SetVisibility(bShowVitalBars ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
        HandleStaminaChanged(Stamina->GetCurrentStamina(), Stamina->GetMaxStamina());
    }
    else { Widget->SetVisibility(ESlateVisibility::Collapsed); }
}

void UPlayerUISubsystem::HandleHealthChanged(float MaxHealth, float CurrentHealth)
{
    if (UHealthWidget* Widget = Cast<UHealthWidget>(GetUIWidget(EUIType::Health)))
    {
        if (!IsValid(Widget)) { return; }
        const float SafeMax = FMath::IsFinite(MaxHealth) ? FMath::Max(1.f, MaxHealth) : 1.f;
        const float SafeCurrent = FMath::IsFinite(CurrentHealth) ? FMath::Clamp(CurrentHealth, 0.f, SafeMax) : 0.f;
        Widget->SetHealthBarPercent(SafeMax, SafeCurrent);
    }
}

void UPlayerUISubsystem::HandleStaminaChanged(float CurrentStamina, float MaxStamina)
{
    // Native component (Current, Max) -> existing widget (Max, Current).
    UpdateStaminaBar(MaxStamina, CurrentStamina);
}

void UPlayerUISubsystem::InitInteractionWidget(TSubclassOf<UInteractionWidget> WidgetClass)
{
    if (!WidgetClass || !IsValid(CharacterPlayer) || GetUIWidget(EUIType::Interaction)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UInteractionWidget* InteractionWidget = CreateWidget<UInteractionWidget>(PlayerController, WidgetClass);
    if (!IsValid(InteractionWidget)) { return; }
    RegisterUIWidget(InteractionWidget);
    if (GetUIWidget(EUIType::Interaction) != InteractionWidget) { return; }

    InteractionWidget->SetVisibility(ESlateVisibility::Hidden);

    CharacterPlayer->OnInteractionUIPopUpDelegate.AddUObject(this, &UPlayerUISubsystem::PlayPopUpInteractionWidgetAnim);
    CharacterPlayer->OnInteractionUIUpdatedDelegate.AddUObject(this, &UPlayerUISubsystem::UpdateInteractionUI);
}

namespace
{
    void RefreshInventoryDisplay(ACharacterPlayer* Player, UPlayerDisplayWidget* Display)
    {
        if (!IsValid(Player) || !IsValid(Display)) return;
        const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
        if (!IsValid(Inventory)) return;
        if (const auto* Slots = Inventory->GetInventoryConst(EInventoryName::Item)) Display->UpdateItemInventorySlots(*Slots);
        if (const auto* Slots = Inventory->GetInventoryConst(EInventoryName::PrimaryWeapon)) Display->UpdatePrimaryWeaponInventorySlots(*Slots);
        if (const auto* Slots = Inventory->GetInventoryConst(EInventoryName::SecondaryWeapon)) Display->UpdateSecondaryWeaponInventorySlots(*Slots);
        Display->UpdateHeadgearInventorySlot(Inventory->GetHeadgearSlot());
        if (const auto* Slots = Inventory->GetInventoryConst(EInventoryName::MeleeWeapon)) Display->UpdateMeleeWeaponInventorySlots(*Slots);
    }
}

void UPlayerUISubsystem::HandleHeadgearSlotChanged(const FInventorySlot& HeadgearSlot)
{
    if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory)))
    {
        Display->UpdateHeadgearInventorySlot(HeadgearSlot);
    }
}

void UPlayerUISubsystem::HandleMeleeWeaponInventoryChanged(const TArray<FInventorySlot>& Slots)
{
    if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory)))
    {
        Display->UpdateMeleeWeaponInventorySlots(Slots);
    }
}

void UPlayerUISubsystem::HandleItemDepletionChanged(const TArray<FInventorySlot>& ItemSlots)
{
    if (UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory)))
    {
        Display->UpdateItemInventorySlots(ItemSlots);
    }
}

void UPlayerUISubsystem::InitInventoryUI(TSubclassOf<UPlayerDisplayWidget> WidgetClass)
{
    if (!WidgetClass || !IsValid(CharacterPlayer) || GetUIWidget(EUIType::Inventory)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UPlayerDisplayWidget* InventoryWidget = CreateWidget<UPlayerDisplayWidget>(PlayerController, WidgetClass);
    if (!IsValid(InventoryWidget)) { return; }
    InventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(InventoryWidget);
    if (GetUIWidget(EUIType::Inventory) != InventoryWidget) { return; }
    HideUI(InventoryWidget);

    //TODO: nullptr ��� �ڵ�
    if (InventoryWidget->GetItemInventoryUIWidget())
    {
        InventoryWidget->GetItemInventoryUIWidget()->OnDropInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestDropInventorySlot);
        InventoryWidget->GetItemInventoryUIWidget()->OnSwapInventorySlotsRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestSwapInventorySlots);
        InventoryWidget->GetItemInventoryUIWidget()->OnUseInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestUseInventorySlot);
        InventoryWidget->GetItemInventoryUIWidget()->OnReplaceBatteryRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestReplaceBattery);
    }
    if (InventoryWidget->GetPrimaryWeaponInventoryUIWidget())
    {
        InventoryWidget->GetPrimaryWeaponInventoryUIWidget()->OnDropInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestDropInventorySlot);
        InventoryWidget->GetPrimaryWeaponInventoryUIWidget()->OnSwapInventorySlotsRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestSwapInventorySlots);
        InventoryWidget->GetPrimaryWeaponInventoryUIWidget()->OnUseInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestUseInventorySlot);
        InventoryWidget->GetPrimaryWeaponInventoryUIWidget()->OnReplaceBatteryRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestReplaceBattery);
    }
    if (InventoryWidget->GetSecondaryWeaponInventoryUIWidget())
    {
        InventoryWidget->GetSecondaryWeaponInventoryUIWidget()->OnDropInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestDropInventorySlot);
        InventoryWidget->GetSecondaryWeaponInventoryUIWidget()->OnSwapInventorySlotsRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestSwapInventorySlots);
        InventoryWidget->GetSecondaryWeaponInventoryUIWidget()->OnUseInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestUseInventorySlot);
        InventoryWidget->GetSecondaryWeaponInventoryUIWidget()->OnReplaceBatteryRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestReplaceBattery);
    }
    if (UInventoryUIWidget* HeadgearInventory = InventoryWidget->GetHeadgearInventoryUIWidget())
    {
        HeadgearInventory->OnDropInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestDropInventorySlot);
        HeadgearInventory->OnUseInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestUseInventorySlot);
        HeadgearInventory->OnReplaceBatteryRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestReplaceBattery);
    }
    if (UInventoryUIWidget* MeleeInventory = InventoryWidget->GetMeleeWeaponInventoryUIWidget())
    {
        MeleeInventory->OnDropInventorySlotRequestedDelegate.AddUObject(this, &UPlayerUISubsystem::RequestDropInventorySlot);
    }
    InventoryWidget->OnHeadgearSlotTransferRequested.AddUObject(this, &UPlayerUISubsystem::RequestHeadgearSlotTransfer);
    InventoryWidget->OnWeaponAttachmentTransferRequested.AddUObject(this, &UPlayerUISubsystem::RequestWeaponAttachmentTransfer);
    InventoryWidget->OnWeaponAttachmentMoveRequested.AddUObject(this, &UPlayerUISubsystem::RequestWeaponAttachmentMove);
    InventoryWidget->OnWeaponAttachmentDropRequested.AddUObject(this, &UPlayerUISubsystem::RequestWeaponAttachmentDrop);

    CharacterPlayer->OnInventoryCreatedDelegate.AddUObject(InventoryWidget, &UPlayerDisplayWidget::CreateItemInventorySlots);
    CharacterPlayer->OnInventoryUpdatedDelegate.AddUObject(InventoryWidget, &UPlayerDisplayWidget::UpdateItemInventorySlots);

    CharacterPlayer->OnPrimaryWeaponInventoryCreatedDelegate.AddUObject(InventoryWidget, &UPlayerDisplayWidget::CreatePrimaryWeaponInventorySlots);
    CharacterPlayer->OnPrimaryWeaponInventoryUpdated.AddUObject(InventoryWidget, &UPlayerDisplayWidget::UpdatePrimaryWeaponInventorySlots);

    CharacterPlayer->OnSecondaryWeaponInventoryCreatedDelegate.AddUObject(InventoryWidget, &UPlayerDisplayWidget::CreateSecondaryWeaponInventorySlots);
    CharacterPlayer->OnSecondaryWeaponInventoryUpdated.AddUObject(InventoryWidget, &UPlayerDisplayWidget::UpdateSecondaryWeaponInventorySlots);
    // Delegates do not replay updates emitted before widget creation.
    RefreshInventoryDisplay(CharacterPlayer, InventoryWidget);
}

void UPlayerUISubsystem::InitThrowableWeaponInventoryUI(TSubclassOf<UThrowableWeaponInventoryWidget> WidgetClass)
{
    if (!WidgetClass || !IsValid(CharacterPlayer) || GetUIWidget(EUIType::ThrowableWeaponInventory)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UThrowableWeaponInventoryWidget* ThrowableWeaponInventoryWidget = CreateWidget<UThrowableWeaponInventoryWidget>(PlayerController, WidgetClass);
    if (!IsValid(ThrowableWeaponInventoryWidget)) { return; }
    ThrowableWeaponInventoryWidget->SetVisibility(ESlateVisibility::Collapsed);
    RegisterUIWidget(ThrowableWeaponInventoryWidget);
    if (GetUIWidget(EUIType::ThrowableWeaponInventory) != ThrowableWeaponInventoryWidget) { return; }
    HideUI(EUIType::ThrowableWeaponInventory);

    ThrowableWeaponInventoryWidget->OnThrowableWeaponEquipRequested.AddUObject(this, &UPlayerUISubsystem::HandleThrowableWeaponEquipRequested);

    CharacterPlayer->OnThrowableWeaponInventoryCreatedDelegate.AddUObject(ThrowableWeaponInventoryWidget, &UThrowableWeaponInventoryWidget::CreateInventorySlots);
    CharacterPlayer->OnThrowableWeaponInventoryUpdatedDelegate.AddUObject(ThrowableWeaponInventoryWidget, &UThrowableWeaponInventoryWidget::UpdateInventorySlots);

}

void UPlayerUISubsystem::InitQuickSlotUI(TSubclassOf<UQuickSlotWidget> WidgetClass)
{
    if (!WidgetClass || !IsValid(CharacterPlayer) || GetUIWidget(EUIType::QuickSlot)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UQuickSlotWidget* QuickSlotWidget = CreateWidget<UQuickSlotWidget>(PlayerController, WidgetClass);
    if (!IsValid(QuickSlotWidget)) { return; }
    RegisterUIWidget(QuickSlotWidget);
    if (GetUIWidget(EUIType::QuickSlot) != QuickSlotWidget) { return; }
    ShowUI(EUIType::QuickSlot);

    CharacterPlayer->OnQuickSlotUpdatedDelegate.AddUObject(QuickSlotWidget, &UQuickSlotWidget::UpdateQuickSlots);

    CharacterPlayer->OnQuickSlotSelectionChanged.AddUObject(QuickSlotWidget, &UQuickSlotWidget::HandleQuickSlotSelectionChanged); //TODO: �ʿ��Ѱ�?
    CharacterPlayer->OnFireWithoutAmmo.AddUObject(QuickSlotWidget, &UQuickSlotWidget::PlayEmptyEffect);
}

//void UPlayerUISubsystem::InitGameplayUI(TSubclassOf<UBaseUIWidget> WidgetClass)
//{
//
//}

void UPlayerUISubsystem::OpenGameOverUI(EGameEndReason EndReason)
{
    // 메뉴가 열려 있어도 게임은 계속되므로, 결과 화면이 메뉴에 가려지지 않게 먼저 닫는다.
    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        if (GetUIWidget(EUIType::SettingsMenu)) { CloseSettings(); }
        if (IsPauseMenuOpened()) { ClosePauseMenu(); }
        if (IsExitDoorUIOpen()) { CloseExitDoorUI(); }
    }
    UGameOverWidget* GameOverWidget = Cast<UGameOverWidget>(GetUIWidget(EUIType::GameOver));
    if (!IsValid(GameOverWidget)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }

    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        CloseInventory();
        CloseThrowableWeaponInventory();
    }
    const bool bWasOpen = GameOverWidget->IsVisible();
    ShowUI(EUIType::GameOver);
    if (!bWasOpen && GameOverWidget->IsVisible()) PlayUISound(ESoundID::UI_Open);

    PlayerController->SetShowMouseCursor(true);

    //FInputModeGameAndUI InputMode;
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(GameOverWidget->TakeWidget());
    //InputMode.SetHideCursorDuringCapture(false);

    PlayerController->SetInputMode(InputMode);


    //FInputModeUIOnly InputMode;
    //if (IsValid(FocusWidget))
    //{
    //    InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
    //}
    //PlayerController->SetInputMode(InputMode);
}

void UPlayerUISubsystem::CloseGameOverUI()
{
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    const bool bWasOpen = IsGameOverUIOpened();
    HideUI(EUIType::GameOver);
    if (bWasOpen) PlayUISound(ESoundID::UI_Close);

    PlayerController->SetShowMouseCursor(false);

    FInputModeGameOnly InputMode;
    PlayerController->SetInputMode(InputMode);
    // Restore the proximity UI cursor if the exit is still active.
    if (AExitDoor* Door = ActiveExitDoor.Get())
    {
        Door->RefreshWidget();
    }
}

bool UPlayerUISubsystem::IsGameOverUIOpened() const
{
    const UBaseUIWidget* GameOverWidget = GetUIWidget(EUIType::GameOver);
    if (!IsValid(GameOverWidget))
    {
        return false;
    }
    return GameOverWidget->IsVisible();
}

void UPlayerUISubsystem::TogglePauseMenu()
{
    if (IsExitDoorUIOpen())
    {
        CloseExitDoorUI();
        return;
    }
    if (LastExitDoorClosedFrame == GFrameCounter) { return; }
    if (USettingsMenuWidget* SettingsMenu = Cast<USettingsMenuWidget>(GetUIWidget(EUIType::SettingsMenu)))
    {
        SettingsMenu->HandleBack();
        return;
    }

    if (IsPauseMenuOpened())
    {
        ClosePauseMenu();
    }
    else
    {
        OpenPauseMenu();
    }
}

void UPlayerUISubsystem::OpenPauseMenu()
{
    if (IsExitDoorUIOpen()) { CloseExitDoorUI(); return; }
    if (LastExitDoorClosedFrame == GFrameCounter) { return; }

    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::OpenPauseMenu()"));

    UPauseMenuWidget* PauseMenuWidget = Cast<UPauseMenuWidget>(GetUIWidget(EUIType::PauseMenu));

    if (!IsValid(PauseMenuWidget)) { return; }

    APlayerController* PlayerController = GetCustomPlayerController();

    if (!IsValid(PlayerController)) { return; }

    //TODO: GamePause�� ���ϴ� ����� ���� ����
    //UGameplayStatics::SetGamePaused(this, true);
    SetMenuFrameLimit(true);

    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        CloseInventory();
        CloseThrowableWeaponInventory();
    }
    const bool bWasOpen = PauseMenuWidget->IsVisible();
    ShowUI(EUIType::PauseMenu);
    if (!bWasOpen && PauseMenuWidget->IsVisible()) PlayUISound(ESoundID::UI_Open);

    PlayerController->SetShowMouseCursor(true);

    FInputModeGameAndUI InputMode;
    //FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(PauseMenuWidget->TakeWidget());
    InputMode.SetHideCursorDuringCapture(false);

    PlayerController->SetInputMode(InputMode);


    //FInputModeUIOnly InputMode;
    //if (IsValid(FocusWidget))
    //{
    //    InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
    //}
    //PlayerController->SetInputMode(InputMode);
}

void UPlayerUISubsystem::ClosePauseMenu()
{
    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::ClosePauseMenu()"));

    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    const bool bWasOpen = IsPauseMenuOpened();
    HideUI(EUIType::PauseMenu);
    if (bWasOpen) PlayUISound(ESoundID::UI_Close);

    //TODO: �Ͻ������� ���� ���� �ʿ�
    //UGameplayStatics::SetGamePaused(this, false);
    SetMenuFrameLimit(false);

    PlayerController->SetShowMouseCursor(false);

    //TODO: �ٵ� Inventory�� Ų ���¿��� esc�� ������ ��� ���۵Ǿ�� �ϴ��� ���ǰ� �ʿ���
    FInputModeGameOnly InputMode;
    PlayerController->SetInputMode(InputMode);
    // Restore the proximity UI cursor if the exit is still active.
    if (AExitDoor* Door = ActiveExitDoor.Get())
    {
        Door->RefreshWidget();
    }
}

void UPlayerUISubsystem::HandlePauseMenuPlayRequested()
{
    ClosePauseMenu();
}

void UPlayerUISubsystem::HandlePauseMenuOptionRequested()
{
    OpenSettings();
}

void UPlayerUISubsystem::SetMenuFrameLimit(bool bMenuOpen)
{
    if (UGameSettingsSubsystem* SettingsSubsystem = UGameSettingsSubsystem::Get(GetCustomPlayerController())) { SettingsSubsystem->SetMenuOpen(bMenuOpen); }
}

void UPlayerUISubsystem::OpenSettings(bool bInitialSetup)
{
    if (UBaseUIWidget* Existing = GetUIWidget(EUIType::SettingsMenu); IsValid(Existing) && Existing->IsVisible()) return;
    ReleaseWidgetsOfType(EUIType::SettingsMenu);
    USettingsMenuWidget* SettingsMenu = CreateAndRegisterWidget<USettingsMenuWidget>(USettingsMenuWidget::StaticClass());
    if (!SettingsMenu) { return; }
    SettingsMenu->OnCloseRequested.BindUObject(this, &UPlayerUISubsystem::CloseSettings);
    ShowUI(EUIType::SettingsMenu);
    SettingsMenu->OpenMenu(bInitialSetup);
    if (!bInitialSetup && SettingsMenu->IsVisible()) PlayUISound(ESoundID::UI_Open);
}

void UPlayerUISubsystem::CloseSettings()
{
    const UBaseUIWidget* Settings = GetUIWidget(EUIType::SettingsMenu);
    const bool bWasOpen = IsValid(Settings) && Settings->IsVisible();
    ReleaseWidgetsOfType(EUIType::SettingsMenu);
    if (bWasOpen) PlayUISound(ESoundID::UI_Close);
    RefreshGameplayItemInputBlock();
    if (IsValid(CharacterPlayer)) { CharacterPlayer->ReleaseHeldMovementInputs(); }
    for (const EUIType Type : { EUIType::PauseMenu, EUIType::MainMenu })
    {
        UBaseUIWidget* Menu = GetUIWidget(Type);
        if (IsValid(Menu) && Menu->IsVisible()) { Menu->SetFocus(); }
    }
}

void UPlayerUISubsystem::HandlePauseMenuSaveAndExitRequested()
{
    ULocalPlayer* LocalPlayer = GetLocalPlayer();

    if (!IsValid(LocalPlayer)) { return; }

    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();

    if (!IsValid(GameInstance)) { return; }

    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();

    if (!IsValid(GameFlowSubsystem)) { return; }

    PlayUISound(ESoundID::UI_Click);
    GameFlowSubsystem->SaveAndQuitGame();

    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::HandlePauseMenuSaveAndExitRequested()"));
}

void UPlayerUISubsystem::HandlePlayRequested()
{
    //// <Old Version>
    //ULocalPlayer* LocalPlayer = GetLocalPlayer();
    //if (!IsValid(LocalPlayer)) { return; }
    //UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    //if (!IsValid(GameInstance)) { return; }
    //UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
    //if (!IsValid(GameFlowSubsystem)) { return; }
    //GameFlowSubsystem->StartNewGame();

    //-----------------------------------------------------------------------
    // <New Version>
    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }
    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }
    const UCustomGameInstance* CustomGameInstance = Cast<UCustomGameInstance>(GameInstance);
    if (!CustomGameInstance) { return; }

    UMapSelectMenuWidget* MapSelectMenuWidget = Cast<UMapSelectMenuWidget>(GetUIWidget(EUIType::MapSelectMenu));
    if (!IsValid(MapSelectMenuWidget)) { return; }

    MapSelectMenuWidget->RefreshPlayableMaps(CustomGameInstance->GetPlayableMaps());
    HideUI(EUIType::MainMenu);
    ShowUI(EUIType::MapSelectMenu);
    PlayUISound(ESoundID::UI_Open);
    SetUIOnlyInput(MapSelectMenuWidget);
}

void UPlayerUISubsystem::HandlePlayableMapSelected(FPlayableMapInfo MapInfo)
{
    if (!MapInfo.IsValid()) { return; }

    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }
    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }

    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();

    if (!IsValid(GameFlowSubsystem)) { return; }

    PlayUISound(ESoundID::UI_Click);

    GameFlowSubsystem->StartNewGame(MapInfo.LevelAsset);
}

void UPlayerUISubsystem::HandleMapSelectBackRequested()
{
    UBaseUIWidget* MainMenuWidget = GetUIWidget(EUIType::MainMenu);

    if (!IsValid(MainMenuWidget)) { return; }

    HideUI(EUIType::MapSelectMenu);
    ShowUI(EUIType::MainMenu);

    PlayUISound(ESoundID::UI_Close);

    SetUIOnlyInput(MainMenuWidget);
}

void UPlayerUISubsystem::HandleContinueRequested()
{
    //// <Old Version>

    //ULocalPlayer* LocalPlayer = GetLocalPlayer();
    //if (!IsValid(LocalPlayer)) { return; }
    //UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    //if (!IsValid(GameInstance)) { return; }

    //UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
    ////USaveGameSubsystem* SaveSubsystem = GameInstance->GetSubsystem<USaveGameSubsystem>();

    //if (!GameFlowSubsystem) { return; }

    ////SaveSubsystem->StartNewGame(true);
    //GameFlowSubsystem->RestartFromCheckPoint();

    //--------------------------------------------------------
    // <New Version>
    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }

    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }

    USaveGameSubsystem* SaveSubsystem = GameInstance->GetSubsystem<USaveGameSubsystem>();
    if (!IsValid(SaveSubsystem)) { return; }

    USaveFileSlotMenuWidget* SaveFileSlotMenuWidget = Cast<USaveFileSlotMenuWidget>(GetUIWidget(EUIType::SaveFileSlotMenu));
    if (!IsValid(SaveFileSlotMenuWidget)) { return; }

    SaveFileSlotMenuWidget->RefreshSaveSlots(SaveSubsystem->GetSaveSlots());

    HideUI(EUIType::MainMenu);
    ShowUI(EUIType::SaveFileSlotMenu);
    PlayUISound(ESoundID::UI_Open);

    SetUIOnlyInput(SaveFileSlotMenuWidget);
}

void UPlayerUISubsystem::HandleOptionRequested()
{
    OpenSettings();
}

void UPlayerUISubsystem::HandleExitRequested()
{
    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }
    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }
    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
    if (!IsValid(GameFlowSubsystem)) { return; }
    PlayUISound(ESoundID::UI_Click);
    GameFlowSubsystem->QuitGame();
}

//void UPlayerUISubsystem::HandleSaveFileSlotSelected(int32 SlotIndex)
//{
//    ULocalPlayer* LocalPlayer = GetLocalPlayer();
//    if (!IsValid(LocalPlayer)) { return; }
//    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
//    if (!IsValid(GameInstance)) { return; }
//    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
//    if (!IsValid(GameFlowSubsystem)) { return; }
//
//    GameFlowSubsystem->LoadGameFromSlot(SlotIndex);
//}

void UPlayerUISubsystem::HandleSaveFileSlotSelected(FString SlotName)
{
    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }
    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }
    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
    if (!IsValid(GameFlowSubsystem)) { return; }

    PlayUISound(ESoundID::UI_Click);

    GameFlowSubsystem->LoadGameFromSlot(SlotName);
}

void UPlayerUISubsystem::HandleSaveFileSlotBackRequested()
{
    UBaseUIWidget* MainMenuWidget = GetUIWidget(EUIType::MainMenu);
    if (!IsValid(MainMenuWidget))
    {
        UE_LOG(LogTemp, Warning, TEXT("MainMenuWidget is not initialized."));
        return;
    }
    HideUI(EUIType::SaveFileSlotMenu);
    ShowUI(EUIType::MainMenu);
    SetUIOnlyInput(MainMenuWidget);

    PlayUISound(ESoundID::UI_Close);
}

void UPlayerUISubsystem::HandleBackToMainMenuRequested()
{
    //UBaseUIWidget* MainMenuWidget = GetUIWidget(EUIType::MainMenu);

    //if (!IsValid(MainMenuWidget)) { return; }

    //HideUI(EUIType::MapSelectMenu);
    //ShowUI(EUIType::MainMenu);

    //PlayUISound(ESoundID::UI_Click);

    //SetUIOnlyInput(MainMenuWidget);

    //---------------------
    //TODO: Open MainMenu Level


    ULocalPlayer* LocalPlayer = GetLocalPlayer();
    if (!IsValid(LocalPlayer)) { return; }
    UGameInstance* GameInstance = LocalPlayer->GetGameInstance();
    if (!IsValid(GameInstance)) { return; }
    UGameFlowSubsystem* GameFlowSubsystem = GameInstance->GetSubsystem<UGameFlowSubsystem>();
    if (!IsValid(GameFlowSubsystem)) { return; }

    PlayUISound(ESoundID::UI_Click);

    GameFlowSubsystem->ReturnToMainMenu();
}

void UPlayerUISubsystem::UpdateStaminaBar(float maxstamina, float currstamina)
{
    UStaminaWidget* StaminaWidget = Cast<UStaminaWidget>(GetUIWidget(EUIType::Stamina));
    if (!IsValid(StaminaWidget)) { return; }
    const float SafeMax = FMath::IsFinite(maxstamina) ? FMath::Max(1.f, maxstamina) : 1.f;
    const float SafeCurrent = FMath::IsFinite(currstamina) ? FMath::Clamp(currstamina, 0.f, SafeMax) : 0.f;
    StaminaWidget->UpdateStaminaBar(SafeMax, SafeCurrent);
}

void UPlayerUISubsystem::OpenInventory()
{
    if (IsPauseMenuOpened() || IsGameOverUIOpened()) return;
    UPlayerDisplayWidget* InventoryWidget = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(InventoryWidget) || !IsValid(CharacterPlayer) || InventoryWidget->IsInventoryOpen()) return;
    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        if (IsExitDoorUIOpen()) CloseExitDoorUI();
        CloseThrowableWeaponInventory();
    }
    RefreshInventoryDisplay(CharacterPlayer, InventoryWidget);
    ShowUI(InventoryWidget);
    InventoryWidget->OpenInventory();
    if (InventoryWidget->IsInventoryOpen()) PlayUISound(ESoundID::UI_Open);
}
void UPlayerUISubsystem::CloseInventory()
{
    UPlayerDisplayWidget* InventoryWidget = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(InventoryWidget)) { return; }

    if (!InventoryWidget->IsVisible())
    {
        InventoryWidget->ResetInventoryInteraction();
        return;
    }
    InventoryWidget->CloseInventory();
    HideUI(InventoryWidget);
    PlayUISound(ESoundID::UI_Close);
    // Restore the proximity UI cursor if the exit is still active.
    if (AExitDoor* Door = ActiveExitDoor.Get())
    {
        Door->RefreshWidget();
    }
}

bool UPlayerUISubsystem::IsInventoryOpen() const
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    return IsValid(Display) && Display->IsInventoryOpen();
}

void UPlayerUISubsystem::HandleInventoryUIOperationResolved(bool bSucceeded)
{
    if (!bAwaitingInventoryUIResult) return;
    bAwaitingInventoryUIResult = false;
    PlayUISound(bSucceeded ? InventoryUISuccessSound : ESoundID::UI_Error);
}

void UPlayerUISubsystem::RequestDropInventorySlot(FName InventoryName, int32 SlotIndex)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (IsValid(CharacterPlayer) && IsValid(Display) && Display->IsInventoryOpen() && !InventoryName.IsNone())
    {
        TGuardValue<bool> AwaitResult(bAwaitingInventoryUIResult, true);
        TGuardValue<ESoundID> SuccessSound(InventoryUISuccessSound, ESoundID::UI_DropSuccess);
        CharacterPlayer->OnInventorySlotDropRequestedDelegate.Broadcast(InventoryName, SlotIndex);
    }
}

void UPlayerUISubsystem::RequestUseInventorySlot(FName InventoryName, int32 SlotIndex)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (IsValid(CharacterPlayer) && IsValid(Display) && Display->IsInventoryOpen() && !InventoryName.IsNone())
    {
        TGuardValue<bool> AwaitResult(bAwaitingInventoryUIResult, true);
        TGuardValue<ESoundID> SuccessSound(InventoryUISuccessSound, ESoundID::UI_Confirm);
        CharacterPlayer->OnInventorySlotUseRequestedDelegate.Broadcast(InventoryName, SlotIndex);
    }
}

void UPlayerUISubsystem::RequestReplaceBattery(FName InventoryName, int32 SlotIndex)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (IsValid(CharacterPlayer) && IsValid(Display) && Display->IsInventoryOpen() && !InventoryName.IsNone())
    {
        TGuardValue<bool> AwaitResult(bAwaitingInventoryUIResult, true);
        TGuardValue<ESoundID> SuccessSound(InventoryUISuccessSound, ESoundID::UI_Confirm);
        CharacterPlayer->OnInventoryBatteryReplaceRequestedDelegate.Broadcast(InventoryName, SlotIndex);
    }
}

void UPlayerUISubsystem::RequestSwapInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (IsValid(CharacterPlayer) && IsValid(Display) && Display->IsInventoryOpen() && !InventoryName.IsNone())
    {
        TGuardValue<bool> AwaitResult(bAwaitingInventoryUIResult, true);
        TGuardValue<ESoundID> SuccessSound(InventoryUISuccessSound, ESoundID::UI_DropSuccess);
        CharacterPlayer->OnInventorySwapRequestedDelegate.Broadcast(InventoryName, FromIndex, ToIndex);
    }
}

void UPlayerUISubsystem::RequestWeaponAttachmentTransfer(FName WeaponInventoryName, int32 WeaponIndex,
    EWeaponAttachmentSlot SlotType, int32 ItemIndex, bool bAttach)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(CharacterPlayer) || !IsValid(Display) || !Display->IsInventoryOpen()) return;
    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        const bool bSucceeded = Inventory->TryTransferWeaponAttachment(WeaponInventoryName, WeaponIndex, SlotType, ItemIndex, bAttach);
        PlayUISound(bSucceeded ? ESoundID::UI_DropSuccess : ESoundID::UI_Error);
    }
}

void UPlayerUISubsystem::RequestWeaponAttachmentMove(FName FromInventoryName, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
    FName ToInventoryName, int32 ToIndex, EWeaponAttachmentSlot ToSlot)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(CharacterPlayer) || !IsValid(Display) || !Display->IsInventoryOpen()) return;
    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        const bool bSucceeded = Inventory->TryMoveWeaponAttachment(FromInventoryName, FromIndex, FromSlot, ToInventoryName, ToIndex, ToSlot);
        PlayUISound(bSucceeded ? ESoundID::UI_DropSuccess : ESoundID::UI_Error);
    }
}

void UPlayerUISubsystem::RequestWeaponAttachmentDrop(FName WeaponInventoryName, int32 WeaponIndex, EWeaponAttachmentSlot SlotType)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(CharacterPlayer) || !IsValid(Display) || !Display->IsInventoryOpen()) return;
    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        const bool bSucceeded = Inventory->TryDropWeaponAttachment(WeaponInventoryName, WeaponIndex, SlotType);
        PlayUISound(bSucceeded ? ESoundID::UI_DropSuccess : ESoundID::UI_Error);
    }
}

void UPlayerUISubsystem::RequestHeadgearSlotTransfer(int32 ItemSlotIndex, bool bEquip)
{
    const UPlayerDisplayWidget* Display = Cast<UPlayerDisplayWidget>(GetUIWidget(EUIType::Inventory));
    if (!IsValid(CharacterPlayer) || !IsValid(Display) || !Display->IsInventoryOpen() || ItemSlotIndex < 0) return;

    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        if (bEquip)
        {
            const bool bSucceeded = Inventory->TryEquipHeadgearFromItemInventory(ItemSlotIndex);
            PlayUISound(bSucceeded ? ESoundID::UI_DropSuccess : ESoundID::UI_Error);
        }
        else
        {
            const bool bSucceeded = Inventory->TryUnequipHeadgearToItemInventory(ItemSlotIndex);
            PlayUISound(bSucceeded ? ESoundID::UI_DropSuccess : ESoundID::UI_Error);
        }
    }
}

void UPlayerUISubsystem::HandleThrowableWeaponEquipRequested(int32 SlotIndex)
{
    const UBaseUIWidget* Panel = GetUIWidget(EUIType::ThrowableWeaponInventory);
    if (!IsValid(Panel) || !Panel->IsInViewport() || !Panel->IsVisible()) return;
    if (!IsValid(CharacterPlayer)) { return; }
    if (SlotIndex == INDEX_NONE) { return; }

    CharacterPlayer->OnThrowableWeaponEquipRequestedDelegate.Broadcast(SlotIndex);
}

void UPlayerUISubsystem::OpenThrowableWeaponInventory()
{
    if (IsPauseMenuOpened() || IsGameOverUIOpened()) return;
    UThrowableWeaponInventoryWidget* ThrowableWeaponInventoryWidget = Cast<UThrowableWeaponInventoryWidget>(GetUIWidget(EUIType::ThrowableWeaponInventory));
    if (!IsValid(ThrowableWeaponInventoryWidget)) { return; }
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }

    if (!IsValid(CharacterPlayer)) { return; }
    {
        TGuardValue<bool> Silent(bSuppressUISounds, true);
        if (IsExitDoorUIOpen()) CloseExitDoorUI();
        CloseInventory();
    }
    CharacterPlayer->OnThrowableWeaponInventoryUpdateRequestedDelegate.Broadcast();

    const UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent();
    const int32 QuickSlotIndex = IsValid(Inventory) ? Inventory->GetCurrentQuickSlotIndex() : INDEX_NONE;
    const bool bHasSelection = QuickSlotIndex != INDEX_NONE && Inventory->GetQuickSlotInventory().IsValidIndex(QuickSlotIndex);
    const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
    const bool bUseCursor = Settings && Settings->ThrowableWheelInput == EThrowableWheelInputMode::Cursor;
    ThrowableWeaponInventoryWidget->BeginSelection(bHasSelection ? Inventory->GetQuickSlotInventory()[QuickSlotIndex].GetItem() : nullptr, bUseCursor);

    const bool bWasOpen = ThrowableWeaponInventoryWidget->IsVisible();
    ShowUI(EUIType::ThrowableWeaponInventory);
    // 커서로 고를 때도 클릭은 받지 않는다. 휠이 커서 위치나 마우스 이동량을 직접 읽는다.
    ThrowableWeaponInventoryWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
    if (!bWasOpen) PlayUISound(ESoundID::UI_Open);

    PlayerController->SetShowMouseCursor(bUseCursor);
    if (bUseCursor)
    {
        FInputModeGameAndUI InputMode;
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
        InputMode.SetHideCursorDuringCapture(false);
        PlayerController->SetInputMode(InputMode);
        return;
    }
    // 인벤토리를 닫고 열 때 게임 화면이 포커스를 얻으면서 누르고 있는 키가 떼어지지 않게 한다. 키가 떼어지면 휠이 바로 닫힌다.
    struct FInputModeWheel : public FInputModeGameOnly
    {
        virtual bool ShouldFlushInputOnViewportFocus() const override { return false; }
    };
    PlayerController->SetInputMode(FInputModeWheel());
}

bool UPlayerUISubsystem::IsThrowableWeaponInventoryOpen() const
{
    const UBaseUIWidget* Widget = GetUIWidget(EUIType::ThrowableWeaponInventory);
    return IsValid(Widget) && Widget->IsInViewport() && Widget->IsVisible();
}

void UPlayerUISubsystem::CloseThrowableWeaponInventory(bool bEquipSelection)
{
    APlayerController* PlayerController = GetCustomPlayerController();
    if (!IsValid(PlayerController)) { return; }
    UThrowableWeaponInventoryWidget* Widget = Cast<UThrowableWeaponInventoryWidget>(GetUIWidget(EUIType::ThrowableWeaponInventory));
    if (!IsValid(Widget) || !Widget->IsVisible()) return;
    if (bEquipSelection) Widget->ConfirmSelection();
    HideUI(EUIType::ThrowableWeaponInventory);
    // 휠은 키 입력을 가져가지 않으므로 누르고 있는 이동 키를 떼지 않는다.
    if (UInventorySystemComponent* Inventory = IsValid(CharacterPlayer) ? CharacterPlayer->GetInventorySystemComponent() : nullptr)
    {
        Inventory->KeepPressedKeysAfterUI();
    }
    PlayUISound(ESoundID::UI_Close);

    PlayerController->SetShowMouseCursor(false);

    FInputModeGameOnly InputMode;
    PlayerController->SetInputMode(InputMode);

    // Restore the proximity UI cursor if the exit is still active.
    if (AExitDoor* Door = ActiveExitDoor.Get())
    {
        Door->RefreshWidget();
    }
}

void UPlayerUISubsystem::PlayPopUpInteractionWidgetAnim()
{
    UInteractionWidget* InteractionWidget = Cast<UInteractionWidget>(GetUIWidget(EUIType::Interaction));
    if (!IsValid(InteractionWidget)) { return; }
    if (InteractionWidget) InteractionWidget->PlayPopUpAnim();

    UE_LOG(LogTemp, Error, TEXT("void UPlayerUISubsystem::PlayPopUpInteractionWidgetAnim()"));
}


void UPlayerUISubsystem::ConfigurePickupNotice(EPickupNoticeStyle Style, TSubclassOf<UPickupNoticeWidget> WidgetClass, float Duration)
{
    ReleasePickupNotice();
    PickupNoticeStyle = Style;
    PickupNoticeWidgetClass = WidgetClass;
    PickupNoticeDuration = Duration;
}

void UPlayerUISubsystem::ReleasePickupNotice()
{
    if (IsValid(PickupNoticeWidget)) { PickupNoticeWidget->RemoveFromParent(); }
    PickupNoticeWidget = nullptr;
}

void UPlayerUISubsystem::ShowPickupNotice(const FText& Message)
{
    if (Message.IsEmpty()) { return; }
    if (PickupNoticeStyle == EPickupNoticeStyle::InteractionWidget)
    {
        UInteractionWidget* InteractionWidget = Cast<UInteractionWidget>(GetUIWidget(EUIType::Interaction));
        if (IsValid(InteractionWidget) && InteractionWidget->ShowNotice(Message, PickupNoticeDuration)) { return; }
        UE_LOG(LogTemp, Warning, TEXT("Interaction widget has no NoticeText TextBlock. The screen notice is used instead."));
    }

    if (!IsValid(PickupNoticeWidget))
    {
        APlayerController* PlayerController = GetCustomPlayerController();
        if (!IsValid(PlayerController)) { return; }
        const TSubclassOf<UPickupNoticeWidget> WidgetClass = PickupNoticeWidgetClass
            ? PickupNoticeWidgetClass : TSubclassOf<UPickupNoticeWidget>(UPickupNoticeWidget::StaticClass());
        PickupNoticeWidget = CreateWidget<UPickupNoticeWidget>(PlayerController, WidgetClass);
        if (!IsValid(PickupNoticeWidget)) { return; }
        PickupNoticeWidget->AddToPlayerScreen(GetUIZOrder(EUIType::Interaction));
    }
    PickupNoticeWidget->ShowNotice(Message, PickupNoticeDuration);
}

void UPlayerUISubsystem::ConfigureControlPanelAim(TSubclassOf<UControlPanelAimWidget> WidgetClass)
{
    ReleaseControlPanelAim();
    ControlPanelAimWidgetClass = WidgetClass;
}

void UPlayerUISubsystem::ReleaseControlPanelAim()
{
    if (IsValid(ControlPanelAimWidget)) { ControlPanelAimWidget->RemoveFromParent(); }
    ControlPanelAimWidget = nullptr;
}

void UPlayerUISubsystem::UpdateControlPanelAim(bool bVisible, bool bOnButton, const FVector2D& ViewOffset)
{
    if (!bVisible)
    {
        if (IsValid(ControlPanelAimWidget)) { ControlPanelAimWidget->HideAim(); }
        return;
    }
    if (!IsValid(ControlPanelAimWidget))
    {
        APlayerController* PlayerController = GetCustomPlayerController();
        if (!IsValid(PlayerController)) { return; }
        const TSubclassOf<UControlPanelAimWidget> WidgetClass = ControlPanelAimWidgetClass
            ? ControlPanelAimWidgetClass : TSubclassOf<UControlPanelAimWidget>(UControlPanelAimWidget::StaticClass());
        ControlPanelAimWidget = CreateWidget<UControlPanelAimWidget>(PlayerController, WidgetClass);
        if (!IsValid(ControlPanelAimWidget)) { return; }
        ControlPanelAimWidget->AddToPlayerScreen(GetUIZOrder(EUIType::WeaponAim));
    }
    ControlPanelAimWidget->ShowAim(bOnButton);

    FVector2D Position = FVector2D::ZeroVector;
    const ULocalPlayer* LocalPlayer = GetLocalPlayer();
    FSceneViewProjectionData Projection;
    if (!ViewOffset.IsZero() && LocalPlayer && LocalPlayer->ViewportClient &&
        LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection))
    {
        const FIntPoint ViewSize = Projection.GetConstrainedViewRect().Size();
        const float DPIScale = FMath::Max(UWidgetLayoutLibrary::GetViewportScale(LocalPlayer->ViewportClient.Get()), UE_KINDA_SMALL_NUMBER);
        Position = FVector2D(ViewOffset.X * Projection.ProjectionMatrix.M[0][0] * ViewSize.X,
            -ViewOffset.Y * Projection.ProjectionMatrix.M[1][1] * ViewSize.Y) * 0.5 / DPIScale;
    }
    ControlPanelAimWidget->SetAimPosition(Position);
}

void UPlayerUISubsystem::UpdateInteractionUI(bool bFlag, FVector NewLocation)
{
    UInteractionWidget* InteractionWidget = Cast<UInteractionWidget>(GetUIWidget(EUIType::Interaction));
    if (!IsValid(InteractionWidget)) { return; }

    // The interaction button and the item panel should never overlap.
    if (!bFlag || IsExitDoorUIOpen() || IsOtherModalUIVisible())
    {
        InteractionWidget->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    const TTuple<FVector2D, bool> Projected = GetScreenPositionOfWorldLocation(NewLocation);
    if (!Projected.Get<1>() || !IsInViewport(Projected.Get<0>(), 1.f, 1.f))
    {
        InteractionWidget->SetVisibility(ESlateVisibility::Hidden);
        return;
    }

    // Bottom-center of the widget sits exactly on the selected world point;
    // the body of the widget is drawn above it, irrespective of widget size.
    InteractionWidget->SetAlignmentInViewport(FVector2D(0.5f, 1.f));
    InteractionWidget->SetPositionInViewport(Projected.Get<0>());
    InteractionWidget->SetVisibility(ESlateVisibility::Visible);
}


TTuple<FVector2D, bool> UPlayerUISubsystem::GetScreenPositionOfWorldLocation(const FVector& SearchLocation) const
{
    FVector2D ScreenLocation = FVector2D::ZeroVector;
    bool bResult = UGameplayStatics::ProjectWorldToScreen(GetCustomPlayerController(), SearchLocation, ScreenLocation);

    return MakeTuple(ScreenLocation, bResult);
}

bool UPlayerUISubsystem::IsInViewport(FVector2D ActorScreenPosition, float ScreenRatio_Width, float ScreenRatio_Height) const
{
    if (!GEngine || !GEngine->GameViewport || !GEngine->GameViewport->Viewport) { return false; }
    FVector2D ViewportSize = GEngine->GameViewport->Viewport->GetSizeXY();

    bool bIsInWidth = true;
    bool bIsInHeight = true;

    // Check Width
    if (ScreenRatio_Width == 0.0f || UKismetMathLibrary::Abs(ScreenRatio_Width) > 1.0f || (ScreenRatio_Width == (1.0f - ScreenRatio_Width)))
    {
        if (ActorScreenPosition.X >= 0.0f && ActorScreenPosition.X <= ViewportSize.X)
        {
            bIsInWidth = true;
        }
        else
        {
            bIsInWidth = false;
        }
    }
    else
    {
        float LargeScreenRatio_Width;
        float SmallScreenRatio_Width;

        if (ScreenRatio_Width < (1.0f - ScreenRatio_Width))
        {
            LargeScreenRatio_Width = 1.0f - ScreenRatio_Width;
            SmallScreenRatio_Width = ScreenRatio_Width;
        }
        else
        {
            LargeScreenRatio_Width = ScreenRatio_Width;
            SmallScreenRatio_Width = 1.0f - ScreenRatio_Width;
        }

        if (ActorScreenPosition.X >= ViewportSize.X * SmallScreenRatio_Width && ActorScreenPosition.X <= ViewportSize.X * LargeScreenRatio_Width)
        {
            bIsInWidth = true;
        }
        else
        {
            bIsInWidth = false;
        }
    }

    // Check Height
    if (ScreenRatio_Height == 0.0f || UKismetMathLibrary::Abs(ScreenRatio_Height) > 1.0f || (ScreenRatio_Height == (1.0f - ScreenRatio_Height)))
    {
        if (ActorScreenPosition.Y >= 0.0f && ActorScreenPosition.Y <= ViewportSize.Y)
        {
            bIsInHeight = true;
        }
        else
        {
            bIsInHeight = false;
        }
    }
    else
    {
        float LargeScreenRatio_Height;
        float SmallScreenRatio_Height;

        if (ScreenRatio_Height < (1.0f - ScreenRatio_Height))
        {
            LargeScreenRatio_Height = 1.0f - ScreenRatio_Height;
            SmallScreenRatio_Height = ScreenRatio_Height;
        }
        else
        {
            LargeScreenRatio_Height = ScreenRatio_Height;
            SmallScreenRatio_Height = 1.0f - ScreenRatio_Height;
        }

        if (ActorScreenPosition.Y >= ViewportSize.Y * SmallScreenRatio_Height && ActorScreenPosition.Y <= ViewportSize.Y * LargeScreenRatio_Height)
        {
            bIsInHeight = true;
        }
        else
        {
            bIsInHeight = false;
        }
    }

    // Return
    if (bIsInWidth && bIsInHeight)
    {
        return true;
    }
    else
    {
        return false;
    }
}


bool UPlayerUISubsystem::IsModalWidgetType(EUIType Type)
{
    switch (Type)
    {
    case EUIType::Inventory:
    case EUIType::ThrowableWeaponInventory:
    case EUIType::PauseMenu:
    case EUIType::GameOver:
    case EUIType::ExitDoor:
    case EUIType::MainMenu:
    case EUIType::MapSelectMenu:
    case EUIType::SaveFileSlotMenu:
    case EUIType::SettingsMenu:
        return true;
    default: return false;
    }
}

bool UPlayerUISubsystem::IsPassiveHUDType(EUIType Type)
{
    return Type == EUIType::Health || Type == EUIType::Stamina ||
        Type == EUIType::WeaponAim || Type == EUIType::AmmoCounter;
}

bool UPlayerUISubsystem::IsHUDType(EUIType Type)
{
    return Type == EUIType::Health || Type == EUIType::Stamina ||
        Type == EUIType::AmmoCounter || Type == EUIType::QuickSlot;
}

void UPlayerUISubsystem::SetHUDOpacity(float Opacity)
{
    Opacity = FMath::Clamp(Opacity, 0.f, 1.f);
    if (HUDOpacity == Opacity) { return; }
    HUDOpacity = Opacity;

    // Weapons own their ammo counters, so not every HUD widget is in UIWidgets.
    // Widgets that are added later take the value in UBaseUIWidget::NativeConstruct.
    for (TObjectIterator<UBaseUIWidget> It; It; ++It)
    {
        if (IsHUDType(It->GetUIType()) && It->GetOwningLocalPlayer() == GetLocalPlayer())
        {
            It->SetRenderOpacity(HUDOpacity);
        }
    }
}

void UPlayerUISubsystem::HandleModalVisibilityChanged(ESlateVisibility NewVisibility)
{
    RefreshGameplayItemInputBlock();
}

void UPlayerUISubsystem::RefreshGameplayItemInputBlock()
{
    if (!IsValid(CharacterPlayer)) return;
    if (UInventorySystemComponent* Inventory = CharacterPlayer->GetInventorySystemComponent())
    {
        Inventory->SetGameplayItemInputBlockedByUI(IsWorldInteractionInputBlocked());
    }
}
