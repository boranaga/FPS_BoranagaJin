#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "WeaponLightAttachmentItem.generated.h"

class USpotLightComponent;

UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AWeaponLightAttachmentItem : public AWeaponAttachmentItem
{
    GENERATED_BODY()

public:
    AWeaponLightAttachmentItem();

    void ToggleLight();

    UFUNCTION(BlueprintPure, Category = "Weapon Attachment|Light")
    bool IsLightOn() const { return bLightOn; }

    /** Shines from this component while the weapon is put away (both hands on a ladder). nullptr = from the weapon again. */
    void SetCarrier(USceneComponent* NewCarrier);

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnMountPresentationChanged() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon Attachment|Light")
    TObjectPtr<USpotLightComponent> WeaponSpotLight;

private:
    bool bLightOn = false;
    TWeakObjectPtr<USceneComponent> CarrierComponent;
    FTransform LightOnWeapon;
};
