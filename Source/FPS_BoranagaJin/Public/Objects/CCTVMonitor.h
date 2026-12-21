#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "CCTVMonitor.generated.h"

class ACCTVCamera;
class UMaterialInstanceDynamic;
class UTextureRenderTarget2D;

UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ACCTVMonitor : public ADestructibleObject
{
	GENERATED_BODY()

public:
	ACCTVMonitor();

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "CCTV")
	TObjectPtr<ACCTVCamera> TargetCamera;

	/** Local display gain multiplied by the target camera's brightness. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float MonitorBrightness = 1.f;

	/** Local X and Y span the visible screen. Its scale is set from ScreenSize. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV")
	TObjectPtr<UStaticMeshComponent> Screen;

	/** Visible width and height in cm, before the actor scale is applied. */
	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "1.0", Units = "cm"))
	FVector2D ScreenSize = FVector2D(80.0, 45.0);

	/** Resize IntactMesh to surround the screen. Turn off for a custom body model. */
	UPROPERTY(EditAnywhere, Category = "CCTV")
	bool bFitBodyToScreen = true;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bFitBodyToScreen"))
	float BezelWidth = 2.f;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "0.1"))
	float PixelsPerCentimeter = 10.f;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "64", ClampMax = "4096"))
	int32 MaxResolution = 1920;

	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "1", ClampMax = "60"))
	int32 FramesPerSecond = 15;

	/** The last image is kept when no local player is within this distance. Zero means no limit. */
	UPROPERTY(EditAnywhere, Category = "CCTV", meta = (ClampMin = "0.0", Units = "cm"))
	float MaxViewDistance = 3000.f;

private:
	friend class UCCTVMonitorSchedulerSubsystem;

	bool HasSignal() const;
	float GetDisplayBrightness() const;
	bool NeedsRefresh() const;
	void RefreshScreen();
	void UpdateScreenLayout();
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
};
