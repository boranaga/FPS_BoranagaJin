#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "Items/Weapons/WeaponAttachmentSlot.h"
#include "WeaponAttachmentItem.generated.h"

class AWeapon;
class UStaticMeshComponent;

UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AWeaponAttachmentItem : public AItem
{
    GENERATED_BODY()

public:
    AWeaponAttachmentItem();

    UFUNCTION(BlueprintPure, Category = "Weapon Attachment")
    EWeaponAttachmentSlot GetAttachmentSlotType() const { return SlotType; }

    UFUNCTION(BlueprintPure, Category = "Weapon Attachment")
    AWeapon* GetMountedWeapon() const;

    /** All attachments share one EItemName, so the name comes from the ItemID, such as RedDotSight. */
    virtual FText GetItemDisplayName() const override;

    virtual void OnActivateFromPool() override;
    virtual void OnDeactivateToPool() override;

protected:
    virtual void OnMountPresentationChanged() {}

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon Attachment")
    TObjectPtr<UStaticMeshComponent> AttachmentMesh;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment")
    EWeaponAttachmentSlot SlotType = EWeaponAttachmentSlot::None;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment")
    FTransform MountTransform = FTransform::Identity;

private:
    friend class AWeapon;
    bool MountToWeapon(AWeapon* Weapon, FName SocketName);
    void DetachFromWeapon();

    UPROPERTY(Transient)
    TWeakObjectPtr<AWeapon> MountedWeapon;
};
