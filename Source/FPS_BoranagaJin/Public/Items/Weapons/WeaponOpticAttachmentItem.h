#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "WeaponOpticAttachmentItem.generated.h"

class ACharacterPlayer;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

/**
 * Red dot sight or magnified scope. The weapon aims through GetSightTransform instead of its iron sight.
 * With a magnification only the lens shows a magnified picture; the view around it keeps its field of view.
 */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AWeaponOpticAttachmentItem : public AWeaponAttachmentItem
{
    GENERATED_BODY()

public:
    AWeaponOpticAttachmentItem();

    virtual void Tick(float DeltaTime) override;

    bool IsMagnified() const { return Magnification > 1.f + KINDA_SMALL_NUMBER; }

    /** Centre of the rear lens. X points forward. This point is placed on the centre of the screen while aiming. */
    FTransform GetSightTransform() const;

    /** Field of view (degrees) of the picture on a lens, so that things look Magnification times larger than beside the lens. */
    static float GetImageFOV(float LensRadius, float EyeDistance, float Magnification);

    bool IsShowingImage() const { return bShowingImage; }
    const USceneCaptureComponent2D* GetImageCapture() const { return ImageCapture; }

    /** 1 = no magnification: the weapon keeps the normal zoom of its iron sight. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic", meta = (ClampMin = "1.0", ClampMax = "16.0"))
    float Magnification = 1.f;

    /** Distance between the camera and the rear lens while aiming. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic", meta = (ClampMin = "1.0", ClampMax = "50.0", Units = "cm"))
    float EyeDistance = 10.f;

    /** Multiplies the speed of raising the weapon to the eye. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic", meta = (ClampMin = "0.1", ClampMax = "2.0"))
    float AimSpeedMultiplier = 1.f;

protected:
    virtual void OnMountPresentationChanged() override;

    /** Centre of the rear lens, in mesh space. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic")
    FVector SightOffset = FVector::ZeroVector;

    /** Radius of the rear lens, in mesh space. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic", meta = (ClampMin = "0.1", Units = "cm"))
    float LensRadius = 1.6f;

    /** Needs the parameters ScopeImage (texture), ImageAmount (0 = dark glass, 1 = picture) and ReticleLight (0 = black reticle). */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic")
    TObjectPtr<UMaterialInterface> LensMaterial;

    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic")
    int32 LensMaterialIndex = 0;

    /** The picture has the resolution of the lens on the screen, up to this many pixels. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic", meta = (ClampMin = "128", ClampMax = "2048"))
    int32 MaxImageSize = 1024;

    /** Indirect light in the picture. Without it, rooms lit by reflected light look darker in the lens. Costs GPU time. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Optic")
    bool bIndirectLightInImage = true;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon Attachment|Optic")
    TObjectPtr<USceneCaptureComponent2D> ImageCapture;

private:
    /** 0 at the hip, 1 while fully aimed, and 0 for a weapon that is not in the hands. */
    float GetAimAlpha(ACharacterPlayer*& OutPlayer) const;
    void StartImage(const ACharacterPlayer& Player);
    void StopImage();
    int32 GetImageSize(const ACharacterPlayer& Player) const;

    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> ImageTarget;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LensInstance;
    bool bShowingImage = false;
};
