#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Items/GasMaskViewSettings.h"
#include "GasMaskCameraModifier.generated.h"

class AGasMaskItem;
class UMaterialInstanceDynamic;

/**
 * The view through the gas mask: frame, glass, and fog that follows the breath of UPlayerBreathingComponent.
 * It belongs to the player's camera, so scene captures (CCTV) keep their normal picture.
 */
UCLASS()
class FPS_BORANAGAJIN_API UGasMaskCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	/** Called every frame while the mask is worn. The modifier notices by itself when it is taken off. */
	void PutOn(AGasMaskItem* NewMask);
	bool IsOn() const { return !bDisabled && !bPendingDisable; }
	/** The shape drawn in the last frame. */
	EGasMaskFrameShape GetCurrentShape() const { return CurrentShape; }
	/** The fog drawn in the last frame. */
	const FGasMaskFog& GetFog() const { return Fog; }

	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	bool IsWorn() const;
	void UpdateFog(float DeltaTime);
	void ApplyShape(EGasMaskFrameShape Shape);

	TWeakObjectPtr<AGasMaskItem> Mask;
	UPROPERTY(Transient)
	FGasMaskViewSettings Settings;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ViewMaterial;

	FGasMaskFog Fog;
	/** Load of the last exhale. An inhale keeps it, so that the fog can only shrink. */
	float FogLoad = 0.f;
	bool bJustPutOn = false;
	EGasMaskFrameShape CurrentShape = EGasMaskFrameShape::NoFrame;
};
