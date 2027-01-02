#pragma once

#include "CoreMinimal.h"
#include "Objects/Monitor.h"
#include "CCTVMonitor.generated.h"

class ACCTVCamera;
enum class ECCTVViewMode : uint8;
class UControlPanelButtonComponent;
class UControlPanelComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTextRenderComponent;
class UTextureRenderTarget2D;

/**
 * Shows the picture of an ACCTVCamera. While the player's view is focused on the screen, four arrow buttons on the
 * picture turn that camera for as long as they are held, and three buttons below them choose its view mode.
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

	/**
	 * Shows the picture in the night vision modes, in place of the Screen's own material. Parameters: SlateUI (the
	 * picture), Brightness, and Mono (0 is green, 1 is black and white).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CCTV")
	TObjectPtr<UMaterialInterface> NightVisionMaterial;

	/** Show the buttons that turn the camera and choose its view mode while focused. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Control")
	bool bShowCameraControls = true;

	/** Center of the four arrow buttons on the picture. (0, 0) is the upper left corner, (1, 1) the lower right, which the quick slots cover when bHideHUD is off. */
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

	/** Button of the current view mode. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ModeActiveColor = FLinearColor(0.f, 0.012f, 0.003f);
	/** Buttons of the other view modes. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ModeInactiveColor = FLinearColor(0.0015f, 0.0015f, 0.0015f);
	/** View mode button under the aim. Darker than the arrows', so its text stays readable. */
	UPROPERTY(EditAnywhere, Category = "CCTV|Control")
	FLinearColor ModeAimedColor = FLinearColor(0.015f, 0.0015f, 0.f);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TObjectPtr<UControlPanelComponent> ControlPanel;
	/** Left, right, up, down. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UControlPanelButtonComponent>> ControlButtons;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UStaticMeshComponent>> ControlArrows;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TObjectPtr<UStaticMeshComponent> ControlPlate;
	/** Normal, green night vision, black and white night vision. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UControlPanelButtonComponent>> ModeButtons;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UStaticMeshComponent>> ModePlates;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|Control")
	TArray<TObjectPtr<UTextRenderComponent>> ModeLabels;

private:
	friend class UCCTVMonitorSchedulerSubsystem;

	bool HasSignal() const;
	float GetDisplayBrightness() const;
	bool NeedsRefresh() const;
	void RefreshScreen();
	/** Puts the material of this mode on the Screen. */
	void ShowViewMode(ECCTVViewMode Mode);
	UFUNCTION()
	void HandleModePressed(UControlPanelButtonComponent* Button, AActor* Presser);
	void SetControlsVisible(bool bVisible);
	void UpdateControlColors();
	static UMaterialInstanceDynamic* MakePlainMaterial(UStaticMeshComponent& Mesh);
	bool IsBeingWatched() const;
	FIntPoint GetScreenResolution() const;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Video;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> DisplayMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> NightVisionDisplay;

	float AppliedBrightness = -1.f;
	float BaseBrightness = 1.f;
	bool bUseBrightnessScalar = false;
	FLinearColor BaseTint = FLinearColor::White;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ControlMaterials;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> ModeMaterials;
	bool bControlsVisible = false;
};
