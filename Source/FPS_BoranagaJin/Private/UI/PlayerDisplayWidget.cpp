#include "UI/PlayerDisplayWidget.h"
#include "UI/InventoryUIWidget.h"

#include "Items/InventorySlot.h"

#include "GameFramework/PlayerController.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryDragDropOperation.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/NavigationConfig.h"
#include "Blueprint/WidgetTree.h"
#include "Components/BackgroundBlur.h"
#include "Components/BackgroundBlurSlot.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"

bool UPlayerDisplayWidget::Initialize()
{
    if (!Super::Initialize()) return false;
    UCanvasPanel* Root = WidgetTree ? Cast<UCanvasPanel>(WidgetTree->RootWidget) : nullptr;
    if (IsDesignTime() || !Root) return true;

    BackgroundBlur = WidgetTree->ConstructWidget<UBackgroundBlur>();
    BackgroundShade = WidgetTree->ConstructWidget<UBorder>();
    // Drops on the background still have to reach this widget.
    BackgroundBlur->SetVisibility(ESlateVisibility::HitTestInvisible);
    UBackgroundBlurSlot* ShadeSlot = Cast<UBackgroundBlurSlot>(BackgroundBlur->AddChild(BackgroundShade));
    ShadeSlot->SetPadding(FMargin(0.f));
    ShadeSlot->SetHorizontalAlignment(HAlign_Fill);
    ShadeSlot->SetVerticalAlignment(VAlign_Fill);
    UCanvasPanelSlot* BlurSlot = Root->AddChildToCanvas(BackgroundBlur);
    BlurSlot->SetAnchors(FAnchors(0.f, 0.f, 1.f, 1.f));
    BlurSlot->SetOffsets(FMargin(0.f));
    BlurSlot->SetZOrder(-1);
    UpdateBackground();
    return true;
}

void UPlayerDisplayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    if (OpenTime >= BackgroundFadeTime) return;
    OpenTime += InDeltaTime;
    UpdateBackground();
}

void UPlayerDisplayWidget::UpdateBackground()
{
    const float Alpha = BackgroundFadeTime > 0.f ? FMath::Clamp(OpenTime / BackgroundFadeTime, 0.f, 1.f) : 1.f;
    if (BackgroundBlur) BackgroundBlur->SetBlurStrength(BackgroundBlurStrength * Alpha);
    if (BackgroundShade) BackgroundShade->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, BackgroundDarkness * Alpha));
}

void UPlayerDisplayWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    SetUIType(EUIType::Inventory);
}

void UPlayerDisplayWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ConfigureInventories();
    SetInventoryInteractionEnabled(bInventoryOpen);
    if (bInventoryOpen) DisableInventoryTabNavigation();
}

void UPlayerDisplayWidget::NativeDestruct()
{
    ResetInventoryInteraction();
    Super::NativeDestruct();
}

void UPlayerDisplayWidget::BeginDestroy()
{
    // Final fallback if the widget is destroyed without a normal close.
    // Do not access other UObjects or change the controller's input mode here.
    RestoreInventoryTabNavigation();
    Super::BeginDestroy();
}

void UPlayerDisplayWidget::DisableInventoryTabNavigation()
{
    if (IsDesignTime() || !GetWorld() || !GetOwningPlayer() ||
        !FSlateApplication::IsInitialized()) return;

    const TSharedPtr<FNavigationConfig> Config = FSlateApplication::Get().GetNavigationConfig();
    if (bOwnsTabNavigationOverride)
    {
        if (InventoryNavigationConfig.Pin() == Config)
        {
            Config->bTabNavigation = false;
            return; // Do not overwrite the original value on repeated open.
        }
        RestoreInventoryTabNavigation();
    }

    InventoryNavigationConfig = Config;
    bPreviousTabNavigation = Config->bTabNavigation;
    bOwnsTabNavigationOverride = true;
    Config->bTabNavigation = false;
}

void UPlayerDisplayWidget::RestoreInventoryTabNavigation()
{
    if (!bOwnsTabNavigationOverride) return;
    bOwnsTabNavigationOverride = false;

    if (FSlateApplication::IsInitialized())
    {
        // Restore only the configuration we actually modified.
        // A replacement configuration must retain its own settings.
        if (const TSharedPtr<FNavigationConfig> Config = InventoryNavigationConfig.Pin())
        {
            Config->bTabNavigation = bPreviousTabNavigation;
        }
    }
    InventoryNavigationConfig.Reset();
}

void UPlayerDisplayWidget::ConfigureInventories()
{
    const auto Configure = [this](UInventoryUIWidget* Widget, FName Name)
        {
            if (!IsValid(Widget)) return;
            Widget->InventoryName = Name;
            Widget->SetOwnerDisplay(this);
        };
    Configure(ItemInventoryUIWidget, TEXT("ItemInventory"));
    Configure(PrimaryWeaponInventoryUIWidget, TEXT("PrimaryWeaponInventory"));
    Configure(SecondaryWeaponInventoryUIWidget, TEXT("SecondaryWeaponInventory"));
    Configure(HeadgearInventoryUIWidget, TEXT("HeadgearInventory"));
    Configure(MeleeWeaponInventoryUIWidget, TEXT("MeleeWeaponInventory"));
}

void UPlayerDisplayWidget::SetInventoryInteractionEnabled(bool bEnabled)
{
    for (UInventoryUIWidget* Inventory : { ItemInventoryUIWidget, PrimaryWeaponInventoryUIWidget, SecondaryWeaponInventoryUIWidget, HeadgearInventoryUIWidget.Get(), MeleeWeaponInventoryUIWidget.Get() })
        if (IsValid(Inventory)) Inventory->SetInteractionEnabled(bEnabled);
}

void UPlayerDisplayWidget::ResetInventoryInteraction()
{
    bInventoryOpen = false;
    RestoreInventoryTabNavigation();
    SetInventoryInteractionEnabled(false);
    CloseActiveItemTool();
    if (IsDesignTime() || !GetWorld()) return;
    if (auto* Operation = Cast<UInventoryDragDropOperation>(UWidgetBlueprintLibrary::GetDragDroppingContent()))
    {
        UInventoryUIWidget* Source = Operation->GetSourceInventory();
        if (IsValid(Source) && Source->GetOwnerDisplay() == this)
        {
            Operation->Invalidate();
            UWidgetBlueprintLibrary::CancelDragDrop();
        }
    }
}

void UPlayerDisplayWidget::OpenInventory()
{
    ConfigureInventories();
    bInventoryOpen = true;
    OpenTime = 0.f;
    UpdateBackground();
    DisableInventoryTabNavigation();
    SetInventoryInteractionEnabled(true);
    ShowMouseCursor();
}

void UPlayerDisplayWidget::CloseInventory()
{
    ResetInventoryInteraction();
    HideMouseCursor();
}

void UPlayerDisplayWidget::ShowMouseCursor()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(true);
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);
    }
}

void UPlayerDisplayWidget::HideMouseCursor()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UPlayerDisplayWidget::DisplayInventory() {}

void UPlayerDisplayWidget::ClaimItemTool(UInventorySlotWidget* slot)
{
    if (ActiveToolSlot.Get() == slot) return;
    CloseActiveItemTool();
    ActiveToolSlot = slot;
}

void UPlayerDisplayWidget::ReleaseItemTool(UInventorySlotWidget* slot)
{
    if (ActiveToolSlot.Get() == slot) ActiveToolSlot.Reset();
}

void UPlayerDisplayWidget::CloseActiveItemTool()
{
    UInventorySlotWidget* Previous = ActiveToolSlot.Get();
    ActiveToolSlot.Reset();
    if (IsValid(Previous)) Previous->CloseItemTool();
}

bool UPlayerDisplayWidget::IsInventoryPanelPosition(const FVector2D& ScreenPosition) const
{
    for (const UInventoryUIWidget* Inventory : { ItemInventoryUIWidget, PrimaryWeaponInventoryUIWidget, SecondaryWeaponInventoryUIWidget, HeadgearInventoryUIWidget.Get(), MeleeWeaponInventoryUIWidget.Get() })
        if (IsValid(Inventory) && Inventory->IsScreenPositionInsideInventory(ScreenPosition)) return true;
    return false;
}

// The game viewport captures the mouse for a button it receives, and the captured mouse turns the camera and uses the held item.
// Other buttons still reach the game, because a player can bind the inventory key to them.
static bool IsBackgroundClick(const FPointerEvent& Event)
{
    const FKey Button = Event.GetEffectingButton();
    return Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton || Button == EKeys::MiddleMouseButton;
}

FReply UPlayerDisplayWidget::NativeOnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    return IsInventoryOpen() && IsBackgroundClick(Event) ? FReply::Handled() : Super::NativeOnMouseButtonDown(Geometry, Event);
}

FReply UPlayerDisplayWidget::NativeOnMouseButtonDoubleClick(const FGeometry& Geometry, const FPointerEvent& Event)
{
    return IsInventoryOpen() && IsBackgroundClick(Event) ? FReply::Handled() : Super::NativeOnMouseButtonDoubleClick(Geometry, Event);
}

bool UPlayerDisplayWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* InOperation)
{
    auto* Operation = Cast<UInventoryDragDropOperation>(InOperation);
    if (!Operation) return Super::NativeOnDrop(Geometry, Event, InOperation);
    UInventoryUIWidget* Source = Operation->GetSourceInventory();
    if (IsInventoryOpen() && bAllowDropOnInventoryBackground &&
        IsValid(Source) && Source->GetOwnerDisplay() == this &&
        Event.GetEffectingButton() == EKeys::LeftMouseButton &&
        !IsInventoryPanelPosition(Event.GetScreenSpacePosition()) && Operation->TryConsume())
    {
        if (Operation->IsAttachmentDrag())
        {
            OnWeaponAttachmentDropRequested.Broadcast(Source->InventoryName, Operation->FromIndex, Operation->GetSourceAttachmentSlot());
        }
        else
        {
            Source->RequestDropInventorySlot(Operation->FromIndex);
        }
    }
    Operation->Invalidate();
    return true;
}

void UPlayerDisplayWidget::RequestWeaponAttachmentTransfer(const UInventoryUIWidget& WeaponInventory, int32 WeaponIndex,
    EWeaponAttachmentSlot SlotType, const UInventoryUIWidget& Bag, int32 ItemIndex, bool bAttach)
{
    if (IsInventoryOpen() && &Bag == ItemInventoryUIWidget &&
        (&WeaponInventory == PrimaryWeaponInventoryUIWidget || &WeaponInventory == SecondaryWeaponInventoryUIWidget))
    {
        OnWeaponAttachmentTransferRequested.Broadcast(WeaponInventory.InventoryName, WeaponIndex, SlotType, ItemIndex, bAttach);
    }
}

void UPlayerDisplayWidget::RequestWeaponAttachmentMove(const UInventoryUIWidget& From, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
    const UInventoryUIWidget& To, int32 ToIndex, EWeaponAttachmentSlot ToSlot)
{
    const auto IsWeaponInventory = [this](const UInventoryUIWidget& Inventory)
    {
        return &Inventory == PrimaryWeaponInventoryUIWidget || &Inventory == SecondaryWeaponInventoryUIWidget;
    };
    if (IsInventoryOpen() && IsWeaponInventory(From) && IsWeaponInventory(To))
    {
        OnWeaponAttachmentMoveRequested.Broadcast(From.InventoryName, FromIndex, FromSlot, To.InventoryName, ToIndex, ToSlot);
    }
}

void UPlayerDisplayWidget::RequestInventorySlotTransfer(const UInventoryUIWidget& Source, int32 FromIndex,
    const UInventoryUIWidget& Destination, int32 ToIndex)
{
    if (!IsInventoryOpen() || FromIndex < 0 || ToIndex < 0) return;

    if (&Source == ItemInventoryUIWidget && &Destination == HeadgearInventoryUIWidget.Get() && ToIndex == 0)
    {
        OnHeadgearSlotTransferRequested.Broadcast(FromIndex, true);
    }
    else if (&Source == HeadgearInventoryUIWidget.Get() && &Destination == ItemInventoryUIWidget && FromIndex == 0)
    {
        OnHeadgearSlotTransferRequested.Broadcast(ToIndex, false);
    }
}

void UPlayerDisplayWidget::CreateItemInventorySlots(int32 InventorySlotCount)
{
    if (ItemInventoryUIWidget)
    {
        ItemInventoryUIWidget->InventoryName = FName("ItemInventory");
        ItemInventoryUIWidget->SetOwnerDisplay(this);
        ItemInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdateItemInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (ItemInventoryUIWidget)
    {
        ItemInventoryUIWidget->InventoryName = TEXT("ItemInventory");
        ItemInventoryUIWidget->SetOwnerDisplay(this);
        ItemInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::CreatePrimaryWeaponInventorySlots(int32 InventorySlotCount)
{
    if (PrimaryWeaponInventoryUIWidget)
    {
        PrimaryWeaponInventoryUIWidget->InventoryName = FName("PrimaryWeaponInventory");
        PrimaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        PrimaryWeaponInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdatePrimaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (PrimaryWeaponInventoryUIWidget)
    {
        PrimaryWeaponInventoryUIWidget->InventoryName = TEXT("PrimaryWeaponInventory");
        PrimaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        PrimaryWeaponInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::CreateSecondaryWeaponInventorySlots(int32 InventorySlotCount)
{
    if (SecondaryWeaponInventoryUIWidget)
    {
        SecondaryWeaponInventoryUIWidget->InventoryName = FName("SecondaryWeaponInventory");
        SecondaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        SecondaryWeaponInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdateSecondaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (SecondaryWeaponInventoryUIWidget)
    {
        SecondaryWeaponInventoryUIWidget->InventoryName = TEXT("SecondaryWeaponInventory");
        SecondaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        SecondaryWeaponInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::UpdateMeleeWeaponInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (IsValid(MeleeWeaponInventoryUIWidget))
    {
        MeleeWeaponInventoryUIWidget->InventoryName = TEXT("MeleeWeaponInventory");
        MeleeWeaponInventoryUIWidget->SetOwnerDisplay(this);
        MeleeWeaponInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::UpdateHeadgearInventorySlot(const FInventorySlot& HeadgearSlot)
{
    if (IsValid(HeadgearInventoryUIWidget))
    {
        HeadgearInventoryUIWidget->InventoryName = TEXT("HeadgearInventory");
        HeadgearInventoryUIWidget->SetOwnerDisplay(this);
        HeadgearInventoryUIWidget->UpdateInventorySlots(TArray<FInventorySlot>{HeadgearSlot});
    }
}
