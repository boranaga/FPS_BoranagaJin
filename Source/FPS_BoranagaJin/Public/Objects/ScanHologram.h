#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "ScanHologram.generated.h"

class ASphericalScanDetector;
class ARoom;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/** Displays a scaled point cloud from one or more placed spherical scan detectors. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AScanHologram : public ADestructibleObject
{
	GENERATED_BODY()

public:
	AScanHologram();

	UFUNCTION(BlueprintCallable, Category = "Hologram")
	void SetDetector(ASphericalScanDetector* NewDetector);

	/** Replace the entire mapping. The first valid detector defines the shared coordinates. */
	UFUNCTION(BlueprintCallable, Category = "Hologram")
	void SetDetectors(const TArray<ASphericalScanDetector*>& NewDetectors);

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

private:
	/** Move or rotate this component to align the point cloud with the projector. */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<UInstancedStaticMeshComponent> PointInstances;

	/** Uses the same projection origin and point mesh with its own material. */
	UPROPERTY(VisibleAnywhere, Category = "Hologram")
	TObjectPtr<UInstancedStaticMeshComponent> MovingPointInstances;

	UPROPERTY(VisibleAnywhere, Category = "Hologram|Player")
	TObjectPtr<UStaticMeshComponent> PlayerPoint;

	UPROPERTY(EditAnywhere, Category = "Hologram|Player", meta = (ClampMin = "0.1", Units = "cm"))
	float PlayerPointDiameter = 4.f;

	/** Legacy single-detector mapping, used when Detectors is empty. */
	UPROPERTY(EditInstanceOnly, Category = "Hologram", meta = (DisplayName = "Detector (Legacy)"))
	TObjectPtr<ASphericalScanDetector> Detector;

	/** The first valid detector sets the shared origin and orientation when the mapping is bound. */
	UPROPERTY(EditInstanceOnly, Category = "Hologram")
	TArray<TObjectPtr<ASphericalScanDetector>> Detectors;

	/** Merge points in the same grid cell when multiple detectors are mapped. Zero disables merging. */
	UPROPERTY(EditAnywhere, Category = "Hologram", meta = (ClampMin = "0.0", Units = "cm"))
	float PointMergeCellSize = 20.f;

	/** Multiplier applied to every point in the shared scan coordinates. */
	UPROPERTY(EditAnywhere, Category = "Hologram", meta = (ClampMin = "0.001", ClampMax = "1.0"))
	float ProjectionScale = 0.05f;

	/** Display diameter, independent of ProjectionScale and based on the mesh's largest dimension. */
	UPROPERTY(EditAnywhere, Category = "Hologram", meta = (ClampMin = "0.1", Units = "cm"))
	float PointDiameter = 1.5f;

	/** Material for every point belonging to a room whose emergency phase is active. */
	UPROPERTY(EditAnywhere, Category = "Hologram|Room")
	TObjectPtr<UMaterialInterface> EmergencyPointMaterial;

	struct FRoomProjection
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Instances;
		TArray<FTransform> Transforms;
	};

	void BindDetectors();
	void UnbindDetectors();
	void QueueProjectionRefresh();
	void RefreshProjection();
	void ClearProjection();
	void RefreshPlayerTracking();
	void UpdatePlayerPoint();
	void UpdateRoomProjections(UStaticMesh* PointMesh);
	void UpdateRoomMaterial(ARoom* Room);
	void ReleaseRoomProjection(ARoom* Room, const FRoomProjection& Projection);

	UFUNCTION()
	void HandleRoomEndPlay(AActor* Actor, EEndPlayReason::Type Reason);

	TArray<TWeakObjectPtr<ASphericalScanDetector>> BoundDetectors;
	TMap<TWeakObjectPtr<ARoom>, FRoomProjection> RoomProjections;
	FTransform ProjectionReferenceFrame = FTransform::Identity;
	FVector PlayerPointMeshCenter = FVector::ZeroVector;
	FTimerHandle ProjectionRefreshTimer;
	TArray<FTransform> PointTransforms;
	TArray<FTransform> MovingPointTransforms;
	bool bProjectionReady = false;
};
