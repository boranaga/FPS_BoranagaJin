
#pragma once

#include "CoreMinimal.h"
#include "Items/InventoryName.h"
#include "QuickSlotSaveData.generated.h"

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FQuickSlotSaveData
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    int32 QuickSlotIndex = INDEX_NONE;

    UPROPERTY(SaveGame)
    EInventoryName SourceInventory = EInventoryName::Item;

    // Restored inventories keep their slot order, so the source slot identifies the item.
    UPROPERTY(SaveGame)
    int32 SourceSlotIndex = INDEX_NONE;
};
