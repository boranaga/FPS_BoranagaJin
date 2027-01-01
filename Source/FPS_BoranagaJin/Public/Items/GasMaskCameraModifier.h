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
	UGasMaskCameraModifier();

	/** Called every frame while the mask is worn. The modifier notices by itself when it is taken off. */
	void PutOn(AGasMaskItem* NewMask);
	bool IsOn() const { return !bDisabled && !bPendingDisable; }
	/** The shape drawn in the last frame. */
	EGasMaskFrameShape GetCurrentShape() const { return CurrentShape; }
	/** The fog drawn in the last frame. */
	const FGasMaskFog& GetFog() const { return Fog; }
	/** Where the mask was drawn in the last frame. */
	const FGasMaskMotion& GetMotion() const { return Motion; }

	/** Runs after the camera shakes, so this is the view that is drawn. It only reads it. */
	virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	bool IsWorn() const;
	void UpdateFog(float DeltaTime);
	void UpdateMotion(float DeltaTime, const FMinimalViewInfo& POV);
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

	FGasMaskMotion Motion;
	/** Usual place of the eyes above the feet, in the yaw of the view. It follows slowly, so that a crouch moves the mask only for a moment. */
	FVector UsualEye = FVector::ZeroVector;
	/** Yaw and pitch that the view has turned away and the mask has not caught up with yet. */
	FVector2f LookLead = FVector2f::ZeroVector;
	FVector2f LookMove = FVector2f::ZeroVector;
	FRotator LastLook = FRotator::ZeroRotator;
	/** 0 while something else holds the view (a monitor, a repair). */
	float MotionWeight = 0.f;
	bool bResetMotion = true;
	EGasMaskFrameShape CurrentShape = EGasMaskFrameShape::NoFrame;
};
