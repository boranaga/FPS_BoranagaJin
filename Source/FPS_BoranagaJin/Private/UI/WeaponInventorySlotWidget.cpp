#include "UI/WeaponInventorySlotWidget.h"
#include "UI/WeaponAttachmentSlotWidget.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Blueprint/WidgetTree.h"

void UWeaponInventorySlotWidget::NativeConstruct()
{
    Super::NativeConstruct();
    RefreshAttachmentSlots();
}

void UWeaponInventorySlotWidget::SetItemSlotSnapshot(const FInventorySlot& InventorySlot)
{
    Super::SetItemSlotSnapshot(InventorySlot);
    RefreshAttachmentSlots();

    const AItem* Light = GetToolItem();
    const bool bNeedsBattery = Light && Light->NeedsBatteryReplacement();
    if (ToolRevision != 0 && !bNeedsBattery) HideItemTool(); // For example the light was taken off.
    else if (ToolRevision == 0 && bNeedsBattery && bMouseHoveredOnSlotWidget)
    {
        InitializeItemToolWidget();
        DisplayItemTool();
        SetItemToolPosition(GetCachedGeometry());
    }
}

const AItem* UWeaponInventorySlotWidget::GetToolItem() const
{
    const AWeapon* Weapon = GetDisplayedWeapon();
    return Weapon ? Weapon->GetMountedAttachment(EWeaponAttachmentSlot::Light) : nullptr;
}

void UWeaponInventorySlotWidget::ClearItemSlotData()
{
    Super::ClearItemSlotData();
    RefreshAttachmentSlots();
}

AWeapon* UWeaponInventorySlotWidget::GetDisplayedWeapon() const
{
    return HasItem() ? Cast<AWeapon>(CurrentItem.Get()) : nullptr;
}

void UWeaponInventorySlotWidget::RefreshAttachmentSlots()
{
    if (!WidgetTree) return;
    WidgetTree->ForEachWidget([this](UWidget* Widget)
    {
        if (UWeaponAttachmentSlotWidget* AttachmentSlot = Cast<UWeaponAttachmentSlotWidget>(Widget))
        {
            AttachmentSlot->RefreshFromWeapon(this);
        }
    });
}

FReply UWeaponInventorySlotWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    bool bOnAttachmentSlot = false;
    if (WidgetTree && Event.GetEffectingButton() == EKeys::LeftMouseButton)
    {
        WidgetTree->ForEachWidget([&](UWidget* Widget)
        {
            const UWeaponAttachmentSlotWidget* AttachmentSlot = Cast<UWeaponAttachmentSlotWidget>(Widget);
            bOnAttachmentSlot |= AttachmentSlot && AttachmentSlot->IsVisible() &&
                AttachmentSlot->GetCachedGeometry().IsUnderLocation(Event.GetScreenSpacePosition());
        });
    }
    // Preview events reach the weapon slot first. Let the nested slot start its own drag.
    return bOnAttachmentSlot ? FReply::Unhandled() : Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
}
