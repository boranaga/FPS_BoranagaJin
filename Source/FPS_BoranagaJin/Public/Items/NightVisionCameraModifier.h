#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Items/NightVisionViewSettings.h"
#include "NightVisionCameraModifier.generated.h"

class FNightVisionViewExtension;
class UMaterialInstanceDynamic;

/**
 * The picture of the night vision goggles: exposure, green material and lens shape.
 * It belongs to the player's camera, so scene captures (CCTV) keep their normal picture.
 */
UCLASS()
class FPS_BORANAGAJIN_API UNightVisionCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	/** View channel of the infrared light. Only the player's view sees it, scene captures stay on channel 0. */
	static constexpr uint8 InfraredViewChannelMask = 1 << 1;

	/** Fades the picture in, or keeps it if it is already on. */
	void TurnOn(const FNightVisionViewSettings& NewSettings);
	void SetLowBattery(bool bLow) { bLowBattery = bLow; }
	bool IsOn() const { return !bDisabled && !bPendingDisable; }
	/** The shape drawn in the last frame. */
	ENightVisionViewShape GetCurrentShape() const { return CurrentShape; }
	/** 1 = normal, less while the battery is low. */
	float GetSignal() const { return Signal; }

	virtual void DisableModifier(bool bImmediate = false) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	void UpdateSignal(float DeltaTime, bool bReduceFlashes);
	void ApplyShape(ENightVisionViewShape Shape);

	UPROPERTY(Transient)
	FNightVisionViewSettings Settings;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ViewMaterial;

	TSharedPtr<FNightVisionViewExtension, ESPMode::ThreadSafe> ViewExtension;
	ENightVisionViewShape CurrentShape = ENightVisionViewShape::ItemDefault;
	bool bLowBattery = false;
	bool bInDip = false;
	float DipTimeLeft = 0.f;
	float Signal = 1.f;
};
