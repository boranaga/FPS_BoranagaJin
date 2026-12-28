#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "WeaponSuppressorAttachmentItem.generated.h"

/** Only holds values. AWeapon reads them when it fires, so nothing has to be undone on removal. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AWeaponSuppressorAttachmentItem : public AWeaponAttachmentItem
{
    GENERATED_BODY()

public:
    AWeaponSuppressorAttachmentItem();

    /** World location of the front end, where the muzzle flash appears. */
    FVector GetMuzzleTipLocation() const;

    /** Multiplies the loudness enemies hear. Their hearing range shrinks by the same factor. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Suppressor", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float NoiseLoudnessMultiplier = 0.25f;

    /** Volume of the weapon's own fire sound for the player. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Suppressor", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float FireSoundVolumeMultiplier = 0.45f;

    /** Frequencies above this are cut from the fire sound. 0 = no filter. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Suppressor", meta = (ClampMin = "0.0", ClampMax = "20000.0", Units = "Hz"))
    float FireSoundLowPassFrequency = 1800.f;

    /** 0 = no flash. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Suppressor", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float MuzzleFlashScale = 0.3f;

protected:
    /** Front end of the mesh, in mesh space. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Suppressor")
    FVector MuzzleTipOffset = FVector(16.0, 0.0, 0.0);
};
