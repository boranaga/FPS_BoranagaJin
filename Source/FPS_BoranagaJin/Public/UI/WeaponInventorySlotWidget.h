#pragma once

#include "CoreMinimal.h"
#include "UI/InventorySlotWidget.h"
#include "WeaponInventorySlotWidget.generated.h"

class AWeapon;

UCLASS(Abstract)
class FPS_BORANAGAJIN_API UWeaponInventorySlotWidget : public UInventorySlotWidget
{
    GENERATED_BODY()

public:
    virtual void SetItemSlotSnapshot(const FInventorySlot& InventorySlot) override;
    virtual void ClearItemSlotData() override;
    virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
    AWeapon* GetDisplayedWeapon() const;
    bool IsSlotInteractive() const { return CanInteract(); }

protected:
    virtual void NativeConstruct() override;
    /** The light on the weapon. Weapons have no menu of their own. */
    virtual const AItem* GetToolItem() const override;
    virtual bool IsToolForBatteryOnly() const override { return true; }

private:
    void RefreshAttachmentSlots();
};
