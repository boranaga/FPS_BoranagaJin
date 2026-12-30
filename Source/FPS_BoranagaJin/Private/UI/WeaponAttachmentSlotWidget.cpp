#include "UI/WeaponAttachmentSlotWidget.h"
#include "UI/WeaponInventorySlotWidget.h"
#include "UI/InventoryDragDropOperation.h"
#include "UI/InventoryUIWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Engine/LocalPlayer.h"
#include "PlayerUISubsystem.h"

void UWeaponAttachmentSlotWidget::RefreshFromWeapon(UWeaponInventorySlotWidget* WeaponSlot)
{
    AWeapon* Weapon = WeaponSlot ? WeaponSlot->GetDisplayedWeapon() : nullptr;
    const bool bEnabled = IsValid(Weapon) && Weapon->IsAttachmentSlotEnabled(SlotType);
    AWeaponAttachmentItem* Item = bEnabled ? Weapon->GetMountedAttachment(SlotType) : nullptr;
    const FGuid InstanceID = Item ? Item->GetInstanceID() : FGuid();
    if (OwnerWeaponSlot.Get() != WeaponSlot || DisplayedAttachment.Get() != Item || DisplayedInstanceID != InstanceID)
    {
        ++Revision;
        ArmedRevision = 0;
    }
    OwnerWeaponSlot = WeaponSlot;
    DisplayedAttachment = Item;
    DisplayedInstanceID = InstanceID;
    SetVisibility(bEnabled ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (AttachmentIcon)
    {
        UTexture2D* Icon = Item ? WeaponSlot->ResolveItemIcon(*Item) : nullptr;
        AttachmentIcon->SetBrushFromTexture(Icon);
        AttachmentIcon->SetVisibility(Icon ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
    }
}

bool UWeaponAttachmentSlotWidget::CanInteract() const
{
    const UWeaponInventorySlotWidget* WeaponSlot = OwnerWeaponSlot.Get();
    const AWeapon* Weapon = WeaponSlot ? WeaponSlot->GetDisplayedWeapon() : nullptr;
    return IsVisible() && Weapon && WeaponSlot->IsSlotInteractive() && Weapon->IsAttachmentSlotEnabled(SlotType);
}

bool UWeaponAttachmentSlotWidget::HasCurrentAttachment() const
{
    if (!CanInteract()) return false;
    const AWeaponAttachmentItem* Item = DisplayedAttachment.Get();
    return IsValid(Item) && Item->GetInstanceID() == DisplayedInstanceID &&
        OwnerWeaponSlot->GetDisplayedWeapon()->GetMountedAttachment(SlotType) == Item;
}

FReply UWeaponAttachmentSlotWidget::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
        return Super::NativeOnPreviewMouseButtonDown(Geometry, Event);
    ArmedRevision = 0;
    if (!HasCurrentAttachment() || UWidgetBlueprintLibrary::IsDragDropping()) return FReply::Handled();
    ArmedRevision = Revision;
    return UWidgetBlueprintLibrary::DetectDragIfPressed(Event, this, EKeys::LeftMouseButton).NativeReply;
}

void UWeaponAttachmentSlotWidget::NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event,
    UDragDropOperation*& OutOperation)
{
    OutOperation = nullptr;
    const bool bArmed = ArmedRevision == Revision;
    ArmedRevision = 0;
    if (!bArmed || !HasCurrentAttachment() || !Event.IsMouseButtonDown(EKeys::LeftMouseButton)) return;

    UInventoryUIWidget* Inventory = OwnerWeaponSlot->GetOwnerInventoryWidget();
    auto* Operation = NewObject<UInventoryDragDropOperation>();
    Operation->InitializeAttachmentSource(this, OwnerWeaponSlot.Get(), Inventory);
    UImage* Visual = NewObject<UImage>(Operation);
    if (AttachmentIcon) Visual->SetBrush(AttachmentIcon->GetBrush());
    Visual->SetDesiredSizeOverride(FVector2D(64.f, 64.f));
    Visual->SetVisibility(ESlateVisibility::HitTestInvisible);
    Operation->DefaultDragVisual = Visual;
    Operation->Pivot = EDragPivot::CenterCenter;
    Inventory->CloseActiveItemTool();
    OutOperation = Operation;
    if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
    {
        if (UPlayerUISubsystem* UI = LocalPlayer->GetSubsystem<UPlayerUISubsystem>()) UI->PlayUISound(ESoundID::UI_DragStart);
    }
}

void UWeaponAttachmentSlotWidget::NativeOnDragCancelled(const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    if (auto* InventoryDrag = Cast<UInventoryDragDropOperation>(Operation)) InventoryDrag->Invalidate();
    Super::NativeOnDragCancelled(Event, Operation);
}

bool UWeaponAttachmentSlotWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation)
{
    auto* InventoryDrag = Cast<UInventoryDragDropOperation>(Operation);
    if (!InventoryDrag) return Super::NativeOnDrop(Geometry, Event, Operation);
    // Back on the slot it came from: nothing to do.
    if (!InventoryDrag->IsFromAttachmentSlot(this) && CanInteract() &&
        Event.GetEffectingButton() == EKeys::LeftMouseButton && InventoryDrag->TryConsume())
    {
        UInventoryUIWidget* WeaponInventory = OwnerWeaponSlot->GetOwnerInventoryWidget();
        if (UPlayerDisplayWidget* Display = WeaponInventory->GetOwnerDisplay())
        {
            if (UInventoryUIWidget* Source = InventoryDrag->GetSourceInventory())
            {
                if (InventoryDrag->IsAttachmentDrag())
                {
                    Display->RequestWeaponAttachmentMove(*Source, InventoryDrag->FromIndex, InventoryDrag->GetSourceAttachmentSlot(),
                        *WeaponInventory, OwnerWeaponSlot->GetIndex(), SlotType);
                }
                else
                {
                    Display->RequestWeaponAttachmentTransfer(*WeaponInventory, OwnerWeaponSlot->GetIndex(),
                        SlotType, *Source, InventoryDrag->FromIndex, true);
                }
            }
        }
    }
    InventoryDrag->Invalidate();
    return true;
}
