#pragma once

#include "CoreMinimal.h"
#include "SaveSystem/InventorySaveData.h"
#include "WeaponAttachmentSlot.generated.h"

UENUM(BlueprintType)
enum class EWeaponAttachmentSlot : uint8
{
    None UMETA(Hidden),
    Light,
    Optic,
    Underbarrel,
    Muzzle // Saved by value: add new slots at the end.
};

USTRUCT()
struct FWeaponAttachmentSaveEntry
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    EWeaponAttachmentSlot SlotType = EWeaponAttachmentSlot::None;

    UPROPERTY(SaveGame)
    FItemInstanceSaveData Item;
};
