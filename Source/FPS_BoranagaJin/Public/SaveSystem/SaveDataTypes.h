#pragma once

#include "CoreMinimal.h"
#include "SaveSystem/InventorySaveData.h"
#include "SaveSystem/QuickSlotSaveData.h"
#include "SaveDataTypes.generated.h"

/** Runtime state only. DataTable and Blueprint configuration remain authoritative. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FBloodTrailComponentSaveData
{
    GENERATED_BODY()

    UPROPERTY(SaveGame)
    bool bHasData = false;

    UPROPERTY(SaveGame)
    bool bIsBleeding = false;

    // -1: indefinite bleeding; 0: stopped; positive: remaining game seconds.
    UPROPERTY(SaveGame)
    float RemainingBleedingTime = 0.f;

    // -1: no successful drop yet; otherwise elapsed game seconds since last drop.
    UPROPERTY(SaveGame)
    float LastBloodDropAge = -1.f;

    UPROPERTY(SaveGame)
    FVector LastBloodDropLocation = FVector::ZeroVector;

    UPROPERTY(SaveGame)
    int32 NextSequenceIndex = 0;
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerSaveData
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame)
    FTransform PlayerTransform = FTransform::Identity;

    UPROPERTY(SaveGame)
    float CurrentHealth = 100.f; // Existing field: do not duplicate player HP.

    UPROPERTY(SaveGame)
    FBloodTrailComponentSaveData BloodTrailData;

    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> ItemInventorySlots;

    //UPROPERTY(SaveGame)
    //TArray<FInventorySlotSaveData> WeaponInventorySlots;

    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> PrimaryWeaponInventorySlots;

    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> SecondaryWeaponInventorySlots;

    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> ThrowableWeaponInventorySlots;

    // Empty array in saves before v6.
    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> MeleeWeaponInventorySlots;

    // One owning equipment slot. Empty array is the legacy (pre-v5) representation.
    UPROPERTY(SaveGame)
    TArray<FInventorySlotSaveData> HeadgearInventorySlots;

    // Selected quick slot. When bHasQuickSlotData is false (older saves) this is a flattened weapon index.
    UPROPERTY(SaveGame)
    int32 EquippedQuickSlotIndex = INDEX_NONE;

    UPROPERTY(SaveGame)
    bool bHasQuickSlotData = false;

    UPROPERTY(SaveGame)
    TArray<FQuickSlotSaveData> QuickSlots;

    // The ladder the player hangs on, invalid = none.
    UPROPERTY(SaveGame)
    FGuid LadderID;

    UPROPERTY(SaveGame)
    int32 LadderRung = 0;

    // Cold (-1) and heat (1) of the body. 0 in older saves.
    UPROPERTY(SaveGame)
    float ThermalLoad = 0.f;

    //UPROPERTY(SaveGame, BlueprintReadOnly)
    //FName EquippedWeaponID = NAME_None; //TODO: ����?

    void Reset()
    {
        PlayerTransform = FTransform::Identity;
        CurrentHealth = 0.0f;
        BloodTrailData = FBloodTrailComponentSaveData();
        ItemInventorySlots.Reset();
        PrimaryWeaponInventorySlots.Reset();
        SecondaryWeaponInventorySlots.Reset();
        ThrowableWeaponInventorySlots.Reset();
        MeleeWeaponInventorySlots.Reset();
        HeadgearInventorySlots.Reset();
        EquippedQuickSlotIndex = INDEX_NONE;
        bHasQuickSlotData = false;
        QuickSlots.Reset();
        LadderID.Invalidate();
        LadderRung = 0;
        ThermalLoad = 0.f;
        //EquippedWeaponID = NAME_None;
    }
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FWorldActorSaveData
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FGuid InstanceID;

    UPROPERTY(SaveGame)
    TSoftClassPtr<AActor> ActorClass;

    UPROPERTY(SaveGame, BlueprintReadOnly)
    FTransform ActorTransform = FTransform::Identity;

    /**
     * UPROPERTY(SaveGame) �������� ����ȭ ����Դϴ�.
     */
    UPROPERTY(SaveGame, BlueprintReadOnly)
    TArray<uint8> ActorData;

    // Components are not automatically serialized by Actor->Serialize().
    // False means an older save or an actor without a health component.
    UPROPERTY(SaveGame)
    bool bHasHealthComponentData = false;

    UPROPERTY(SaveGame)
    float HealthComponentCurrentHealth = 100.f;

    UPROPERTY(SaveGame)
    FBloodTrailComponentSaveData BloodTrailData;

    //--------------------------------------------------

    UPROPERTY(SaveGame)
    FName ActorSaveID = NAME_None;

    UPROPERTY(SaveGame)
    bool bRuntimeSpawned = false;

    UPROPERTY(SaveGame)
    bool bDestroyed = false;

    bool IsValid() const
    {
        return InstanceID.IsValid();
    }
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FCheckpointSaveData
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FName CheckpointID = NAME_None;
    UPROPERTY(SaveGame, BlueprintReadOnly)
    FTransform RespawnTransform = FTransform::Identity;
public:
    bool IsValid() const
    {
        return !CheckpointID.IsNone();
    }

    void Reset()
    {
        CheckpointID = NAME_None;
        RespawnTransform = FTransform::Identity;
    }
};
