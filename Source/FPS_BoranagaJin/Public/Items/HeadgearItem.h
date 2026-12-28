#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "HeadgearItem.generated.h"

class USceneComponent;
class UStaticMeshComponent;

/** Base item for equipment worn on the head or face. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AHeadgearItem : public AItem
{
    GENERATED_BODY()

public:
    AHeadgearItem();

    virtual void InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr) override;
    virtual void InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr) override;

    virtual void Equip(ACharacterPlayer* TargetCharacter) override;
    virtual void Unequip(ACharacterPlayer* TargetCharacter) override;

    UFUNCTION(BlueprintPure, Category = "Headgear|Equipment")
    bool IsEquipped() const;

    /** Consume protection for this exposure and return the time protected in seconds. */
    virtual float ConsumeGasProtection(float ExposureSeconds) { return 0.f; }

    /** Multiplies how long a flashbang blinds the wearer. */
    virtual float GetFlashBlindDurationScale() const { return 1.f; }

    UFUNCTION(BlueprintPure, Category = "Headgear|Mesh")
    UStaticMeshComponent* GetHeadgearMesh() const { return HeadgearMesh.Get(); }

    virtual void OnActivateFromPool() override;
    virtual void OnDeactivateToPool() override;
    virtual void OnItemStateRestored() override;

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Headgear|Mesh")
    TObjectPtr<USceneComponent> SceneRoot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Headgear|Mesh")
    TObjectPtr<UStaticMeshComponent> HeadgearMesh;

    // None uses the player camera for direct attachment, or ArmMesh for a named socket.
    // Otherwise, use the exact object name of a scene component on the character.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Headgear|Attachment")
    FName AttachmentComponentName = NAME_None;

    // None attaches directly to the selected component, without a socket.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Headgear|Attachment")
    FName AttachmentSocketName = TEXT("HeadSocket");

    // Local transform relative to the selected attachment component or socket.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Headgear|Attachment")
    FTransform AttachmentRelativeTransform = FTransform::Identity;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Headgear|Equipment")
    bool bIsEquipped = false;

    virtual bool AttachItemToPlayer(ACharacterPlayer* TargetCharacter) override;
    virtual USceneComponent* ResolveAttachmentComponent(ACharacterPlayer* TargetCharacter) const;

private:
    void ResetEquipmentState();
    void ApplyItemRestrictions();
};
