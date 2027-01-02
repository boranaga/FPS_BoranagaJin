#include "UI/InventorySlotWidget.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "UI/ThrowableWeaponInventoryWidget.h"
#include "UI/ItemToolWidget.h"
#include "UI/InventoryDragDropOperation.h"
#include "Items/InventorySlot.h"
#include "Items/InventorySystemComponent.h"
#include "Items/QuickSlot.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Data/ItemData.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/DataTable.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

void UInventorySlotWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    if (!IsDesignTime()) RefreshSlotVisuals();
}

void UInventorySlotWidget::NativeConstruct()
{
    Super::NativeConstruct();
    DefaultSlotColor = GetColorAndOpacity();
    if (!SlotBackground && ButtonInventorySlot)
    {
        SlotBackground = Cast<UBorder>(ButtonInventorySlot->GetContent());
        if (SlotBackground)
        {
            NormalBrush = SlotBackground->Background;
            NormalColor = SlotBackground->GetBrushColor();
        }
    }
    RefreshSlotVisuals();
}

void UInventorySlotWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    RefreshSlotLook();
}

bool UInventorySlotWidget::IsInSelectedQuickSlot() const
{
    const AItem* Item = CurrentItem.Get();
    const ACharacterPlayer* Player = Item ? Cast<ACharacterPlayer>(GetOwningPlayerPawn()) : nullptr;
    const UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
    if (!Inventory) return false;
    const TArray<FQuickSlot>& QuickSlots = Inventory->GetQuickSlotInventory();
    const int32 Selected = Inventory->GetCurrentQuickSlotIndex();
    return QuickSlots.IsValidIndex(Selected) && QuickSlots[Selected].GetItem() == Item;
}

void UInventorySlotWidget::RefreshSlotLook()
{
    if (!SlotBackground || bIsThrowableWeaponSlot) return;
    const bool bHighlighted = CanInteract() && !UWidgetBlueprintLibrary::IsDragDropping() &&
        (bMouseHoveredOnSlotWidget || (IsValid(ItemToolWidget) && ItemToolWidget->IsInViewport()));
    const bool bEquipped = HasItem() && IsInSelectedQuickSlot();
    if (bHighlighted == bShownHighlighted && bEquipped == bShownEquipped) return;
    bShownHighlighted = bHighlighted;
    bShownEquipped = bEquipped;

    FSlateBrush Brush = NormalBrush;
    if (bEquipped)
    {
        Brush.OutlineSettings.Color = EquippedColor;
        Brush.OutlineSettings.Width = EquippedOutlineWidth;
    }
    SlotBackground->SetBrush(Brush);
    SlotBackground->SetBrushColor(bHighlighted ? HighlightColor : NormalColor);
}

void UInventorySlotWidget::NativeDestruct()
{
    ResetInteractionState();
    DestroyItemTool();
    Super::NativeDestruct();
}

void UInventorySlotWidget::SetIndex(int32 InIndex)
{
    if (Index == InIndex) return;
    ResetInteractionState();
    Index = InIndex;
}

void UInventorySlotWidget::SetOwnerInventoryWidget(UInventoryUIWidget* InOwner)
{
    if (OwnerInventoryWidget == InOwner && !bIsThrowableWeaponSlot) return;
    ResetInteractionState();
    OwnerInventoryWidget = InOwner;
    OwnerThrowableWeaponInventoryWidget = nullptr;
    bIsThrowableWeaponSlot = false;
}

void UInventorySlotWidget::ConfigureAsThrowableWeaponSlot(UThrowableWeaponInventoryWidget* InOwner)
{
    ResetInteractionState();
    DestroyItemTool();
    OwnerInventoryWidget = nullptr;
    OwnerThrowableWeaponInventoryWidget = InOwner;
    bIsThrowableWeaponSlot = true;
}

bool UInventorySlotWidget::HasItem() const
{
    if (!bHasItem) return false;
    if (!bHasRuntimeItem) return true; // legacy row-only API
    const AItem* Item = CurrentItem.Get();
    return IsValid(Item) && Item->GetInstanceID() == CurrentInstanceID && Item->GetStackItemNum() > 0;
}

bool UInventorySlotWidget::CanInteract() const
{
    if (!IsVisible() || Index < 0) return false;
    if (bIsThrowableWeaponSlot)
        return IsValid(OwnerThrowableWeaponInventoryWidget) && OwnerThrowableWeaponInventoryWidget->IsVisible();
    return IsValid(OwnerInventoryWidget) && OwnerInventoryWidget->IsInteractionEnabled() &&
        OwnerInventoryWidget->IsCurrentSlot(Index, this);
}

FReply UInventorySlotWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        bDragArmed = false;
        if (!CanInteract() || !HasItem()) return FReply::Handled();
        if (bIsThrowableWeaponSlot)
        {
            PlayUISound(ESoundID::UI_Click);
            OwnerThrowableWeaponInventoryWidget->RequestEquipSlot(Index);
            return FReply::Handled();
        }
        if (UWidgetBlueprintLibrary::IsDragDropping()) return FReply::Handled();
        bDragArmed = true;
        ArmedRevision = DataRevision;
        return UWidgetBlueprintLibrary::DetectDragIfPressed(Event, this, EKeys::LeftMouseButton).NativeReply;
    }
    return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}

void UInventorySlotWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& OutOperation)
{
    OutOperation = nullptr;
    const bool bReady = bDragArmed && ArmedRevision == DataRevision;
    bDragArmed = false;
    if (!bReady || bIsThrowableWeaponSlot || !CanInteract() || !HasItem() ||
        !Event.IsMouseButtonDown(EKeys::LeftMouseButton)) return;

    auto* Operation = NewObject<UInventoryDragDropOperation>();
    Operation->InitializeSource(this, OwnerInventoryWidget);
    // Never reuse the live slot's Slate widget as a drag decorator.
    UImage* Visual = NewObject<UImage>(Operation);
    if (ItemIcon) Visual->SetBrush(ItemIcon->GetBrush());
    else Visual->SetBrushFromTexture(CurrentIcon.Get());
    Visual->SetDesiredSizeOverride(FVector2D(64.f, 64.f));
    Visual->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.85f));
    Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
    Operation->DefaultDragVisual = Visual;
    Operation->Pivot = EDragPivot::CenterCenter;
    OwnerInventoryWidget->CloseActiveItemTool();
    HideItemTool();
    OutOperation = Operation;
    PlayUISound(ESoundID::UI_DragStart);
}

void UInventorySlotWidget::NativeOnDragCancelled(const FDragDropEvent& Event, UDragDropOperation* InOperation)
{
    if (auto* Operation = Cast<UInventoryDragDropOperation>(InOperation))
    {
        Operation->Invalidate();
        ResetInteractionState();
        return; // ESC, capture loss and unhandled drop never destroy inventory items.
    }
    Super::NativeOnDragCancelled(Event, InOperation);
}

bool UInventorySlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* InOperation)
{
    auto* Operation = Cast<UInventoryDragDropOperation>(InOperation);
    if (!Operation) return Super::NativeOnDrop(Geometry, Event, InOperation);
    if (!bIsThrowableWeaponSlot && CanInteract() &&
        Event.GetEffectingButton() == EKeys::LeftMouseButton && Operation->TryConsume())
    {
        UInventoryUIWidget* Source = Operation->GetSourceInventory();
        if (Operation->IsAttachmentDrag())
        {
            if (UPlayerDisplayWidget* Display = OwnerInventoryWidget->GetOwnerDisplay(); Display && IsValid(Source))
            {
                Display->RequestWeaponAttachmentTransfer(*Source, Operation->FromIndex,
                    Operation->GetSourceAttachmentSlot(), *OwnerInventoryWidget, Index, false);
            }
        }
        else if (Source == OwnerInventoryWidget)
        {
            OwnerInventoryWidget->RequestSwapInventorySlots(Operation->FromIndex, Index);
        }
        else if (UPlayerDisplayWidget* Display = OwnerInventoryWidget->GetOwnerDisplay();
            IsValid(Source) && Display && Source->GetOwnerDisplay() == Display)
        {
            Display->RequestInventorySlotTransfer(*Source, Operation->FromIndex, *OwnerInventoryWidget, Index);
        }
    }
    // Consume rejected slot drops too, so they cannot become world drops.
    Operation->Invalidate();
    return true;
}

void UInventorySlotWidget::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
    Super::NativeOnMouseEnter(Geometry, Event);
    bMouseHoveredOnSlotWidget = true;
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HideToolWidgetTimerHandle);
    if (!CanInteract() || !HasItem() || UWidgetBlueprintLibrary::IsDragDropping()) return;
    if (bIsThrowableWeaponSlot) SetColorAndOpacity(DefaultSlotColor * ThrowableWeaponHoveredColor);
    else
    {
        InitializeItemToolWidget();
        if (IsValid(ItemToolWidget))
        {
            DisplayItemTool();
            SetItemToolPosition(Geometry);
        }
    }
    PlayUISound(ESoundID::UI_Hover);
}

void UInventorySlotWidget::NativeOnMouseLeave(const FPointerEvent& Event)
{
    Super::NativeOnMouseLeave(Event);
    bMouseHoveredOnSlotWidget = false;
    if (bIsThrowableWeaponSlot) SetColorAndOpacity(DefaultSlotColor);
    else ScheduleHideTool();
}

void UInventorySlotWidget::ResetInteractionState()
{
    ++DataRevision;
    bDragArmed = false;
    bMouseHoveredOnSlotWidget = false;
    if (bIsThrowableWeaponSlot) SetColorAndOpacity(DefaultSlotColor);
    HideItemTool();
}

void UInventorySlotWidget::LoadItemDataTable()
{
    if (!IsValid(LoadedItemTable) && !ItemDataTable.IsNull()) LoadedItemTable = ItemDataTable.LoadSynchronous();
}

void UInventorySlotWidget::ClearItemSlotData()
{
    ApplySnapshot(NAME_None, EItemName::ItemName_None, 0, nullptr, nullptr, false);
}

void UInventorySlotWidget::SetItemSlotSnapshot(const FInventorySlot& slot)
{
    AItem* Item = slot.GetItem();
    if (slot.IsEmpty() || !IsValid(Item)) { ClearItemSlotData(); return; }
    ApplySnapshot(slot.ItemID, slot.ItemName, slot.Num(), Item, ResolveItemIcon(*Item), true);
    // The battery can run low, or the last spare one can be used up, while the tool is open.
    if (ToolRevision != 0 && ToolRevision == DataRevision && IsValid(ItemToolWidget))
    {
        RefreshToolActions();
        ItemToolWidget->ForceLayoutPrepass();
        SetItemToolPosition(GetCachedGeometry());
    }
}

UTexture2D* UInventorySlotWidget::ResolveItemIcon(const AItem& Item)
{
    UTexture2D* Icon = Item.GetInventoryImage();
    if (!Icon && !Item.GetItemID().IsNone())
    {
        LoadItemDataTable();
        const FItemData* Row = LoadedItemTable
            ? LoadedItemTable->FindRow<FItemData>(Item.GetItemID(), TEXT("InventorySlotUI"), false)
            : nullptr;
        if (Row)
        {
            if (Item.IsDepleted()) Icon = Row->DepletedItemImage.Get();
            else if (Item.IsRunningLow()) Icon = Row->LowItemImage.Get();
            if (!Icon) Icon = Item.ItemImage ? Item.ItemImage : Row->ItemImage;
        }
    }
    return Icon ? Icon : Item.ItemImage;
}

void UInventorySlotWidget::SetItemSlotData(FName RowName, int32 Quantity)
{
    // Legacy throwable widget API: zero ammunition does not mean an empty launcher slot.
    if (RowName.IsNone() || (!bIsThrowableWeaponSlot && Quantity <= 0)) { ClearItemSlotData(); return; }
    LoadItemDataTable();
    const FItemData* Row = LoadedItemTable ? LoadedItemTable->FindRow<FItemData>(RowName, TEXT("InventorySlotUI"), false) : nullptr;
    if (!Row) { ClearItemSlotData(); return; }
    ApplySnapshot(RowName, EItemName::ItemName_None, Quantity, nullptr, Row->ItemImage, true);
}

void UInventorySlotWidget::ApplySnapshot(FName RowName, EItemName Name, int32 Quantity, AItem* Item, UTexture2D* Icon, bool bOccupied)
{
    Quantity = FMath::Max(0, Quantity);
    const FGuid ID = IsValid(Item) ? Item->GetInstanceID() : FGuid();
    if (bHasItem == bOccupied && CurrentItemID == RowName && ItemName == Name && ItemNum == Quantity &&
        CurrentItem == TWeakObjectPtr<AItem>(Item) && CurrentInstanceID == ID)
    {
        if (CurrentIcon.Get() != Icon)
        {
            CurrentIcon = Icon;
            RefreshSlotVisuals();
        }
        return;
    }
    ResetInteractionState();
    bHasItem = bOccupied;
    bHasRuntimeItem = IsValid(Item);
    CurrentItemID = RowName;
    CurrentInstanceID = ID;
    CurrentItem = Item;
    CurrentIcon = Icon;
    ItemName = Name;
    ItemNum = Quantity;
    RefreshSlotVisuals();
}

void UInventorySlotWidget::RefreshSlotVisuals()
{
    // Items that never stack (weapons, lights, headgear, attachments) show no quantity.
    const bool bShowQuantity = bHasItem && (!bHasRuntimeItem || FInventorySlot::CanRepresentStack(CurrentItem.Get()));
    if (TextItemQuantity) TextItemQuantity->SetText(bShowQuantity ? FText::AsNumber(ItemNum) : FText::GetEmpty());
    if (ItemIcon) ItemIcon->SetBrushFromTexture(bHasItem ? CurrentIcon.Get() : nullptr);
    // Keep layout and slot hit area stable even when content is empty.
    // The overlay may also contain the slot button/background in existing WBP assets.
    if (OverlayInventorySlot) OverlayInventorySlot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    if (ItemIcon) ItemIcon->SetVisibility(bHasItem ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    if (TextItemQuantity) TextItemQuantity->SetVisibility(bShowQuantity ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
}

void UInventorySlotWidget::SetItemData() { RefreshSlotVisuals(); }

void UInventorySlotWidget::InitializeItemToolWidget()
{
    if (bIsThrowableWeaponSlot || IsValid(ItemToolWidget) || !ItemToolWidgetClass || !GetOwningPlayer()) return;
    ItemToolWidget = CreateWidget<UItemToolWidget>(GetOwningPlayer(), ItemToolWidgetClass);
    if (!IsValid(ItemToolWidget)) return;
    ItemToolWidget->OnToolWidgetEnter.AddUObject(this, &ThisClass::OnMouseEnterToToolWidget);
    ItemToolWidget->OnToolWidgetLeave.AddUObject(this, &ThisClass::OnMouseLeaveFromToolWidget);
    ItemToolWidget->OnUseItemRequested.AddUObject(this, &ThisClass::OnUseItemRequested);
    ItemToolWidget->OnDropItemRequested.AddUObject(this, &ThisClass::OnDropItemRequested);
    ItemToolWidget->OnReplaceBatteryRequested.AddUObject(this, &ThisClass::OnReplaceBatteryRequested);
}

void UInventorySlotWidget::DisplayItemTool()
{
    if (!CanInteract() || !HasItem() || !IsValid(ItemToolWidget) || bIsThrowableWeaponSlot || UWidgetBlueprintLibrary::IsDragDropping()) return;
    const AItem* Item = GetToolItem();
    if (IsToolForBatteryOnly() && (!IsValid(Item) || !Item->NeedsBatteryReplacement())) return;
    OwnerInventoryWidget->ClaimItemTool(this);
    ToolRevision = DataRevision;
    if (!ItemToolWidget->IsInViewport()) ItemToolWidget->ResetHoverState();
    ItemToolWidget->SetVisibility(ESlateVisibility::Visible);
    if (!ItemToolWidget->IsInViewport() && !ItemToolWidget->AddToPlayerScreen(4)) { HideItemTool(); return; }
    ItemToolWidget->SetItemName(IsValid(Item) ? Item->GetItemDisplayName() : FText::GetEmpty());
    RefreshToolActions();
    ItemToolWidget->ForceLayoutPrepass();
}

void UInventorySlotWidget::RefreshToolActions()
{
    const AItem* Item = GetToolItem();
    const bool bNeedsBattery = IsValid(Item) && Item->NeedsBatteryReplacement();
    if (IsToolForBatteryOnly()) ItemToolWidget->KeepOnlyReplaceBattery();
    ItemToolWidget->SetReplaceBatteryAction(bNeedsBattery, bNeedsBattery && Item->HasSpareBattery());
}

void UInventorySlotWidget::SetItemToolPosition(const FGeometry& Geometry)
{
    if (!IsValid(ItemToolWidget) || !ItemToolWidget->IsInViewport() || !GetOwningPlayer()) return;
    const FGeometry Screen = UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(GetOwningPlayer());
    const FVector2D ScreenSize = Screen.GetLocalSize();
    if (ScreenSize.X <= 0.f || ScreenSize.Y <= 0.f) return;
    FVector2D Position = Screen.AbsoluteToLocal(Geometry.LocalToAbsolute(Geometry.GetLocalSize())) + ItemToolOffset;
    const FVector2D Size = ItemToolWidget->GetToolDesiredSize();
    if (Size.X > 0.f && Size.Y > 0.f) ItemToolWidget->SetDesiredSizeInViewport(Size);
    Position.X = FMath::Clamp(Position.X, 0.0, FMath::Max(0.0, ScreenSize.X - Size.X));
    Position.Y = FMath::Clamp(Position.Y, 0.0, FMath::Max(0.0, ScreenSize.Y - Size.Y));
    ItemToolWidget->SetAlignmentInViewport(FVector2D::ZeroVector);
    ItemToolWidget->SetPositionInViewport(Position, false);
}

void UInventorySlotWidget::HideItemTool()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HideToolWidgetTimerHandle);
    ToolRevision = 0;
    if (IsValid(OwnerInventoryWidget)) OwnerInventoryWidget->ReleaseItemTool(this);
    if (IsValid(ItemToolWidget))
    {
        ItemToolWidget->ResetHoverState();
        ItemToolWidget->SetVisibility(ESlateVisibility::Collapsed);
        if (ItemToolWidget->IsInViewport()) ItemToolWidget->RemoveFromParent();
    }
}

void UInventorySlotWidget::DestroyItemTool()
{
    HideItemTool();
    if (!IsValid(ItemToolWidget)) return;
    ItemToolWidget->OnToolWidgetEnter.RemoveAll(this);
    ItemToolWidget->OnToolWidgetLeave.RemoveAll(this);
    ItemToolWidget->OnUseItemRequested.RemoveAll(this);
    ItemToolWidget->OnDropItemRequested.RemoveAll(this);
    ItemToolWidget->OnReplaceBatteryRequested.RemoveAll(this);
    ItemToolWidget = nullptr;
}

void UInventorySlotWidget::ScheduleHideTool()
{
    if (!IsValid(ItemToolWidget) || !ItemToolWidget->IsInViewport() || ToolRevision == 0) return;
    if (UWorld* World = GetWorld()) World->GetTimerManager().SetTimer(HideToolWidgetTimerHandle, this, &ThisClass::CheckHideToolWidget, FMath::Max(0.01f, ToolHideDelay), false);
    else HideItemTool();
}

void UInventorySlotWidget::CheckHideToolWidget()
{
    if (!CanInteract() || !HasItem() || ToolRevision != DataRevision || UWidgetBlueprintLibrary::IsDragDropping() ||
        (!bMouseHoveredOnSlotWidget && (!IsValid(ItemToolWidget) || !ItemToolWidget->IsHoveredToolWidget()))) HideItemTool();
}

void UInventorySlotWidget::OnMouseEnterToToolWidget()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(HideToolWidgetTimerHandle);
}

void UInventorySlotWidget::OnMouseLeaveFromToolWidget() { ScheduleHideTool(); }

void UInventorySlotWidget::OnUseItemRequested()
{
    const bool bValid = CanInteract() && HasItem() && ToolRevision == DataRevision && !UWidgetBlueprintLibrary::IsDragDropping();
    HideItemTool();
    if (bValid) OwnerInventoryWidget->RequestUseInventorySlot(Index);
}

void UInventorySlotWidget::OnDropItemRequested()
{
    const bool bValid = CanInteract() && HasItem() && ToolRevision == DataRevision && !UWidgetBlueprintLibrary::IsDragDropping();
    HideItemTool();
    if (bValid) OwnerInventoryWidget->RequestDropInventorySlot(Index);
}

void UInventorySlotWidget::OnReplaceBatteryRequested()
{
    const bool bValid = CanInteract() && HasItem() && ToolRevision == DataRevision && !UWidgetBlueprintLibrary::IsDragDropping();
    HideItemTool();
    if (bValid) OwnerInventoryWidget->RequestReplaceBattery(Index);
}
