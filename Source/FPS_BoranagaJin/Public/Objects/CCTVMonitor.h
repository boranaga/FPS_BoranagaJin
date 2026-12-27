#pragma once

#include "CoreMinimal.h"
#include "Objects/Monitor.h"
#include "CCTVMonitor.generated.h"

class ACCTVCamera;
class UControlPanelButtonComponent;
class UControlPanelComponent;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;

/**
 * Shows the picture of an ACCTVCamera. While the player's view is focused on the screen, four arrow buttons on the
 * picture turn that camera for as long as they are held.
 */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ACCTVMonitor : public AMonitor
{
	GENERATED_BODY()

public:
	ACCTVMonitor();
	virtual void Tick(float DeltaTime) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void UpdateScreenLayout() override;
	virtual void UpdateScreenVisibility() override;
	virtual void OnScreenFocusChanged(bool bFocused) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "CCTV")
	TObjectPtr<ACCTVCamera> TargetCamera;

	/** Local display gain multiplied by the target camera's brightness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float MonitorBrightness = 1.f;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "0.1"))
	float PixelsPerCentimeter = 10.f;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "64", ClampMax = "4096"))
	int32 MaxResolution = 1920;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "1", ClampMax = "60"))
	int32 FramesPerSecond = 15;

	/** The last image is kept when no local player is within this distance. Zero means no limit. */
	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxViewDistance = 3000.f;

	/** Show the buttons that turn the camera while focused. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Control")
	bool bShowCameraControls = true;

	/** Center of the four buttons on the picture. (0, 0) is the upper left corner, (1, 1) the lower right, which the quick slots cover when bHideHUD is off. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	FVector2D ControlAnchor = FVector2D(0.89, 0.22);

	/** Height of one button as a part of the screen height. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control", meta = (ClampMin = "0.02", ClampMax = "0.3"))
	float ControlButtonSize = 0.09f;

	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	/** These are emissive, so the automatic exposure of a dark room makes them much brighter. */
	FLinearColor ControlColor = FLinearColor(0.15f, 0.15f, 0.15f);
	/** While the aim is on the button. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ControlAimedColor = FLinearColor(0.12f, 0.012f, 0.f);
	/** When the camera is at its limit in that direction. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ControlLimitColor = FLinearColor(0.002f, 0.002f, 0.002f);
	/** Behind the buttons, so they stand out from a bright picture. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ControlPlateColor = FLinearColor(0.f, 0.f, 0.f);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TObjectPtr<UControlPanelComponent> ControlPanel;
	/** Left, right, up, down. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UControlPanelButtonComponent>> ControlButtons;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UStaticMeshComponent>> ControlArrows;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TObjectPtr<UStaticMeshComponent> ControlPlate;

private:
	friend class UCCTVMonitorSchedulerSubsystem;

	bool HasSignal() const;
	float GetDisplayBrightness() const;
	bool NeedsRefresh() const;
	void RefreshScreen();
	void SetControlsVisible(bool bVisible);
	void UpdateControlColors();
	static UMaterialInstanceDynamic* MakePlainMaterial(UStaticMeshComponent& Mesh);
	bool IsBeingWatched() const;
	FIntPoint GetScreenResolution() const;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Video;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DisplayMaterial;

	float AppliedBrightness = -1.f;
	float BaseBrightness = 1.f;
	bool bUseBrightnessScalar = false;
	FLinearColor BaseTint = FLinearColor::White;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ControlMaterials;
	bool bControlsVisible = false;
};
