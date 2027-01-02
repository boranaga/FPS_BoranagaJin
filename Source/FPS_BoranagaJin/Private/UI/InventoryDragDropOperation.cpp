#include "UI/InventoryDragDropOperation.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryUIWidget.h"
#include "UI/WeaponAttachmentSlotWidget.h"

void UInventoryDragDropOperation::InitializeSource(UInventorySlotWidget* Source, UInventoryUIWidget* Inventory)
{
    DraggedSlotWidget = Source;
    SourceInventory = Inventory;
    FromIndex = Source ? Source->GetIndex() : INDEX_NONE;
    SourceRevision = Source ? Source->GetDataRevision() : 0;
    SourceInventoryName = Inventory ? Inventory->InventoryName : NAME_None;
    SourceAttachment.Reset();
    SourceAttachmentRevision = 0;
    bAttachmentDrag = false;
    bConsumed = false;
}

void UInventoryDragDropOperation::InitializeAttachmentSource(UWeaponAttachmentSlotWidget* Attachment,
    UInventorySlotWidget* WeaponSlot, UInventoryUIWidget* Inventory)
{
    InitializeSource(WeaponSlot, Inventory);
    SourceAttachment = Attachment;
    SourceAttachmentRevision = Attachment->GetRevision();
    bAttachmentDrag = true;
}

EWeaponAttachmentSlot UInventoryDragDropOperation::GetSourceAttachmentSlot() const
{
    const UWeaponAttachmentSlotWidget* Attachment = SourceAttachment.Get();
    return Attachment ? Attachment->GetSlotType() : EWeaponAttachmentSlot::None;
}

bool UInventoryDragDropOperation::IsFromAttachmentSlot(const UWeaponAttachmentSlotWidget* Attachment) const
{
    return bAttachmentDrag && SourceAttachment.Get() == Attachment;
}

UInventoryUIWidget* UInventoryDragDropOperation::GetSourceInventory() const { return SourceInventory.Get(); }

bool UInventoryDragDropOperation::IsSourceValid() const
{
    const UInventoryUIWidget* Inventory = SourceInventory.Get();
    const UInventorySlotWidget* Source = DraggedSlotWidget.Get();
    const UWeaponAttachmentSlotWidget* Attachment = SourceAttachment.Get();
    return !bConsumed && IsValid(Inventory) && IsValid(Source) &&
        !SourceInventoryName.IsNone() && Inventory->InventoryName == SourceInventoryName &&
        Inventory->IsInteractionEnabled() && Inventory->IsCurrentSlot(FromIndex, Source) &&
        Source->HasItem() && Source->GetDataRevision() == SourceRevision &&
        (!bAttachmentDrag || (Attachment && Attachment->GetRevision() == SourceAttachmentRevision &&
            Attachment->HasCurrentAttachment()));
}

bool UInventoryDragDropOperation::TryConsume()
{
    if (!IsSourceValid()) return false;
    bConsumed = true;
    return true;
}
