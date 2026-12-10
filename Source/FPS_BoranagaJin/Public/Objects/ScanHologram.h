#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "ScanHologram.generated.h"

class ASphericalScanDetector;
class UInstancedStaticMeshComponent;

/** Displays a scaled point cloud from a placed spherical scan detector. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AScanHologram : public ADestructibleObject
{
	GENERATED_BODY()

public:
	AScanHologram();

	UFUNCTION(BlueprintCallable, Category = "Hologram")
	void SetDetector(ASphericalScanDetector* NewDetector);

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

private:
	/** Move or rotate this component to align the point cloud with the projector. */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<UInstancedStaticMeshComponent> PointInstances;

	/** Uses the same projection origin and point mesh with its own material. */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<UInstancedStaticMeshComponent> MovingPointInstances;

	UPROPERTY(EditInstanceOnly, Category = "Hologram")
	TObjectPtr<ASphericalScanDetector> Detector;

	/** Multiplier applied to every scanned position relative to the scan origin. */
	UPROPERTY(EditAnywhere, Category = "Hologram", meta = (ClampMin = "0.001", ClampMax = "1.0"))
	float ProjectionScale = 0.05f;

	/** Display diameter, independent of ProjectionScale and based on the mesh's largest dimension. */
	UPROPERTY(EditAnywhere, Category = "Hologram", meta = (ClampMin = "0.1", Units = "cm"))
	float PointDiameter = 1.5f;

	void BindDetector();
	void UnbindDetector();
	void RefreshProjection();
	void ClearProjection();

	TArray<FTransform> PointTransforms;
	TArray<FTransform> MovingPointTransforms;
	bool bProjectionReady = false;
};
