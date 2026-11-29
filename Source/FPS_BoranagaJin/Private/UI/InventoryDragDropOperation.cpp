#include "UI/InventoryDragDropOperation.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryUIWidget.h"

void UInventoryDragDropOperation::InitializeSource(UInventorySlotWidget* Source, UInventoryUIWidget* Inventory)
{
    DraggedSlotWidget = Source;
    SourceInventory = Inventory;
    FromIndex = Source ? Source->GetIndex() : INDEX_NONE;
    SourceRevision = Source ? Source->GetDataRevision() : 0;
    SourceInventoryName = Inventory ? Inventory->InventoryName : NAME_None;
    bConsumed = false;
}

UInventoryUIWidget* UInventoryDragDropOperation::GetSourceInventory() const { return SourceInventory.Get(); }

bool UInventoryDragDropOperation::IsSourceValid() const
{
    const UInventoryUIWidget* Inventory = SourceInventory.Get();
    const UInventorySlotWidget* Source = DraggedSlotWidget.Get();
    return !bConsumed && IsValid(Inventory) && IsValid(Source) &&
        !SourceInventoryName.IsNone() && Inventory->InventoryName == SourceInventoryName &&
        Inventory->IsInteractionEnabled() && Inventory->IsCurrentSlot(FromIndex, Source) &&
        Source->HasItem() && Source->GetDataRevision() == SourceRevision;
}

bool UInventoryDragDropOperation::TryConsume()
{
    if (!IsSourceValid()) return false;
    bConsumed = true;
    return true;
}
