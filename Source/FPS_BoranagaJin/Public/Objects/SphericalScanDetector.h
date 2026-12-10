#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "SphericalScanDetector.generated.h"

/** Samples the first blocking surface in directions distributed over a sphere. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ASphericalScanDetector : public ADestructibleObject
{
	GENERATED_BODY()

public:
	ASphericalScanDetector();

	/** The offsets are in ScanOrigin's local axes, in world centimeters. */
	const TArray<FVector>& GetHitOffsets() const { return HitOffsets; }

	DECLARE_EVENT(ASphericalScanDetector, FOnScanUpdated);
	FOnScanUpdated& OnScanUpdated() { return ScanUpdated; }

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

private:
	UPROPERTY(VisibleAnywhere, Category = "Scan")
	TObjectPtr<USceneComponent> ScanOrigin;

	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "1", ClampMax = "8192"))
	int32 RayCount = 1024;

	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "1.0", Units = "cm"))
	float ScanRange = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "0.05", Units = "s"))
	float ScanInterval = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Scan")
	TEnumAsByte<ECollisionChannel> ScanChannel = ECC_Visibility;

	UPROPERTY(EditAnywhere, Category = "Scan")
	bool bTraceComplex = false;

	UPROPERTY(EditInstanceOnly, Category = "Scan")
	TArray<TObjectPtr<AActor>> IgnoredActors;

	void BuildScanDirections();
	void RefreshScanState();
	void Scan();
	void ClearScan();

	FTimerHandle ScanTimerHandle;
	FOnScanUpdated ScanUpdated;
	TArray<FVector> ScanDirections;
	TArray<FVector> HitOffsets;
	bool bScanReady = false;
};
