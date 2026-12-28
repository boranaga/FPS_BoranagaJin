#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "Items/Weapons/ThrowableWeapon/FlashAfterimageSettings.h"
#include "FlashAfterimageCameraModifier.generated.h"

class FFlashAfterimageViewExtension;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;

/**
 * Keeps the frame in which a flashbang went off on the screen while the white screen clears (Docs/ThrowableWeapon_Analysis.md 6.2).
 * It belongs to the player's camera, so scene captures (CCTV) do not show it.
 */
UCLASS()
class FPS_BORANAGAJIN_API UFlashAfterimageCameraModifier : public UCameraModifier
{
	GENERATED_BODY()

public:
	/** Takes the picture in the next rendered frame. Replaces a picture that is still visible. */
	void Start(const FFlashAfterimageSettings& NewSettings, const FVector& FlashLocation, float Intensity, float InDuration);
	bool IsShowing() const { return !bDisabled; }
	float GetDuration() const { return Duration; }
	/** Share of the picture that is left, 1 until FadeStart. */
	static float GetFade(float Elapsed, float Duration, float FadeStart);

	virtual void DisableModifier(bool bImmediate = false) override;
	virtual void ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings) override;

private:
	UPROPERTY(Transient)
	FFlashAfterimageSettings Settings;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;
	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Picture;

	TSharedPtr<FFlashAfterimageViewExtension, ESPMode::ThreadSafe> ViewExtension;
	float Opacity = 0.f;
	float Duration = 0.f;
	double StartTime = 0.0;
};
