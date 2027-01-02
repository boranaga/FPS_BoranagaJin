#include "UI/ItemToolWidget.h"
#include "UI/ItemActionWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/PanelWidget.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"

bool UItemToolWidget::Initialize()
{
    if (!Super::Initialize()) return false;
    if (IsDesignTime()) return true;
    if (!ItemAction_ReplaceBattery && ItemAction_Use && WidgetTree)
    {
        if (UPanelWidget* Panel = ItemAction_Use->GetParent())
        {
            ItemAction_ReplaceBattery = WidgetTree->ConstructWidget<UItemActionWidget>(ItemAction_Use->GetClass(), TEXT("ItemAction_ReplaceBattery"));
            if (ItemAction_ReplaceBattery)
                Panel->InsertChildAt(Panel->GetChildIndex(ItemAction_Use) + 1, ItemAction_ReplaceBattery, ItemAction_Use->Slot);
        }
    }
    if (ItemAction_ReplaceBattery)
        ItemAction_ReplaceBattery->SetActionText(NSLOCTEXT("ItemTool", "ReplaceBattery", "Swap Battery"));
    SetReplaceBatteryAction(false, false);
    return true;
}

void UItemToolWidget::SetItemName(const FText& NewName)
{
    if (TxtItemName) TxtItemName->SetText(NewName);
}

void UItemToolWidget::SetReplaceBatteryAction(bool bShow, bool bHasBattery)
{
    if (!ItemAction_ReplaceBattery) return;
    ItemAction_ReplaceBattery->SetVisibility(bShow ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
    ItemAction_ReplaceBattery->SetIsEnabled(bHasBattery);
}

void UItemToolWidget::KeepOnlyReplaceBattery()
{
    if (!WidgetTree) return;
    WidgetTree->ForEachWidget([this](UWidget* Widget)
    {
        if (Widget != ItemAction_ReplaceBattery && Widget->IsA<UItemActionWidget>()) Widget->SetVisibility(ESlateVisibility::Collapsed);
    });
}

void UItemToolWidget::NativePreConstruct() { Super::NativePreConstruct(); }

void UItemToolWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ResetHoverState();
    if (ItemAction_Use)
    {
        ItemAction_Use->OnItemActionClicked.RemoveAll(this);
        ItemAction_Use->OnItemActionClicked.AddUObject(this, &ThisClass::OnUseClicked);
    }
    if (ItemAction_Drop)
    {
        ItemAction_Drop->OnItemActionClicked.RemoveAll(this);
        ItemAction_Drop->OnItemActionClicked.AddUObject(this, &ThisClass::OnDropClicked);
    }
    if (ItemAction_ReplaceBattery)
    {
        ItemAction_ReplaceBattery->OnItemActionClicked.RemoveAll(this);
        ItemAction_ReplaceBattery->OnItemActionClicked.AddUObject(this, &ThisClass::OnReplaceBatteryClicked);
    }
}

void UItemToolWidget::NativeDestruct()
{
    ResetHoverState();
    if (ItemAction_Use) ItemAction_Use->OnItemActionClicked.RemoveAll(this);
    if (ItemAction_Drop) ItemAction_Drop->OnItemActionClicked.RemoveAll(this);
    if (ItemAction_ReplaceBattery) ItemAction_ReplaceBattery->OnItemActionClicked.RemoveAll(this);
    Super::NativeDestruct();
}

void UItemToolWidget::NativeOnMouseEnter(const FGeometry& Geometry, const FPointerEvent& Event)
{
    Super::NativeOnMouseEnter(Geometry, Event);
    if (bMouseHovered) return;
    bMouseHovered = true;
    OnToolWidgetEnter.Broadcast();
}

void UItemToolWidget::NativeOnMouseLeave(const FPointerEvent& Event)
{
    Super::NativeOnMouseLeave(Event);
    if (!bMouseHovered) return;
    bMouseHovered = false;
    OnToolWidgetLeave.Broadcast();
}

void UItemToolWidget::OnUseClicked() { if (IsVisible()) OnUseItemRequested.Broadcast(); }
void UItemToolWidget::OnDropClicked() { if (IsVisible()) OnDropItemRequested.Broadcast(); }
void UItemToolWidget::OnReplaceBatteryClicked() { if (IsVisible()) OnReplaceBatteryRequested.Broadcast(); }

FVector2D UItemToolWidget::GetToolDesiredSize() const
{
    const FVector2D Size = GetDesiredSize();
    return Size.X > 0.f && Size.Y > 0.f ? Size : (Border_ItemTool ? Border_ItemTool->GetDesiredSize() : FVector2D::ZeroVector);
}

void UItemToolWidget::SetItemToolPosition()
{
    // Legacy API; the slot normally positions the top-level popup in player-screen units.
    if (GetWorld() && Border_ItemTool)
        if (UCanvasPanelSlot* slot = UWidgetLayoutLibrary::SlotAsCanvasSlot(Border_ItemTool))
            slot->SetPosition(UWidgetLayoutLibrary::GetMousePositionOnViewport(GetWorld()));
}
