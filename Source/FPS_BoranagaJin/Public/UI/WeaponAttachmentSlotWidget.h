#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Items/Weapons/WeaponAttachmentSlot.h"
#include "WeaponAttachmentSlotWidget.generated.h"

class AWeaponAttachmentItem;
class UImage;
class UWeaponInventorySlotWidget;

UCLASS(Abstract)
class FPS_BORANAGAJIN_API UWeaponAttachmentSlotWidget : public UUserWidget
{
    GENERATED_BODY()

public:
    void RefreshFromWeapon(UWeaponInventorySlotWidget* WeaponSlot);
    EWeaponAttachmentSlot GetSlotType() const { return SlotType; }
    uint64 GetRevision() const { return Revision; }
    bool HasCurrentAttachment() const;

protected:
    virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void NativeOnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event, UDragDropOperation*& OutOperation) override;
    virtual void NativeOnDragCancelled(const FDragDropEvent& Event, UDragDropOperation* Operation) override;
    virtual bool NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* Operation) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon Attachment")
    EWeaponAttachmentSlot SlotType = EWeaponAttachmentSlot::None;

    UPROPERTY(meta = (BindWidget))
    TObjectPtr<UImage> AttachmentIcon;

private:
    bool CanInteract() const;
    TWeakObjectPtr<UWeaponInventorySlotWidget> OwnerWeaponSlot;
    TWeakObjectPtr<AWeaponAttachmentItem> DisplayedAttachment;
    FGuid DisplayedInstanceID;
    uint64 Revision = 1;
    uint64 ArmedRevision = 0;
};
