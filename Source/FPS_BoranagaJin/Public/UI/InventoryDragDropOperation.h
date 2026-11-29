#pragma once

#include "CoreMinimal.h"
#include "Blueprint/DragDropOperation.h"
#include "InventoryDragDropOperation.generated.h"

class UInventorySlotWidget;
class UInventoryUIWidget;

UCLASS()
class FPS_BORANAGAJIN_API UInventoryDragDropOperation : public UDragDropOperation
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient)
    TObjectPtr<UInventorySlotWidget> DraggedSlotWidget = nullptr;
    UPROPERTY(Transient)
    int32 FromIndex = INDEX_NONE;

    void InitializeSource(UInventorySlotWidget* Source, UInventoryUIWidget* Inventory);
    UInventoryUIWidget* GetSourceInventory() const;
    bool IsSourceValid() const;
    bool TryConsume();
    void Invalidate() { bConsumed = true; }
private:
    UPROPERTY(Transient)
    TWeakObjectPtr<UInventoryUIWidget> SourceInventory;
    FName SourceInventoryName = NAME_None;
    uint64 SourceRevision = 0;
    bool bConsumed = false;
};
