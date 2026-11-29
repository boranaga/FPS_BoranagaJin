#include "UI/ItemToolWidget.h"
#include "UI/ItemActionWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Border.h"
#include "Components/CanvasPanelSlot.h"
#include "Engine/World.h"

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
}

void UItemToolWidget::NativeDestruct()
{
    ResetHoverState();
    if (ItemAction_Use) ItemAction_Use->OnItemActionClicked.RemoveAll(this);
    if (ItemAction_Drop) ItemAction_Drop->OnItemActionClicked.RemoveAll(this);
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

void UItemToolWidget::DisplayItemData() {}
