#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "SphericalScanDetector.generated.h"

class UPrimitiveComponent;
class ARoom;
class USphericalScanSchedulerSubsystem;

struct FSphericalScanPoint
{
	/** Relative to ScanOrigin, in its local axes and in world centimeters. */
	FVector Offset;
	bool bMovingTarget;
	TWeakObjectPtr<ARoom> Room;
};

/** Samples all reported collision hits along rays distributed over a sphere. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ASphericalScanDetector : public ADestructibleObject
{
	GENERATED_BODY()

public:
	ASphericalScanDetector();

	TConstArrayView<FSphericalScanPoint> GetScanPoints() const
	{
		return bScanReady && !bDestroyed ? MakeArrayView(ScanPoints) : TConstArrayView<FSphericalScanPoint>();
	}
	/** World location and rotation used to capture the current scan points. */
	const FTransform& GetScanFrame() const { return ScanFrame; }
	FTransform GetScanOriginTransform() const;

	DECLARE_EVENT(ASphericalScanDetector, FOnScanUpdated);
	FOnScanUpdated& OnScanUpdated() { return ScanUpdated; }

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

private:
	friend class USphericalScanSchedulerSubsystem;

	UPROPERTY(VisibleAnywhere, Category = "Scan")
	TObjectPtr<USceneComponent> ScanOrigin;

	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "1", ClampMax = "8192"))
	int32 RayCount = 1024;

	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "1.0", Units = "cm"))
	float ScanRange = 2000.f;

	/** Repeat scheduled scans. By default the first result is cached for this play session. */
	UPROPERTY(EditAnywhere, Category = "Scan")
	bool bContinuousScan = false;

	/** Distributes initial scans and sets the target interval for continuous scans. */
	UPROPERTY(EditAnywhere, Category = "Scan", meta = (ClampMin = "0.05", Units = "s"))
	float ScanInterval = 0.25f;

	/** Components that Block or Overlap this channel contribute points without stopping the ray. */
	UPROPERTY(EditAnywhere, Category = "Scan")
	TEnumAsByte<ECollisionChannel> ScanChannel = ECC_Visibility;

	/** Include player and AI pawns whose collision components ignore Scan Channel. */
	UPROPERTY(EditAnywhere, Category = "Scan")
	bool bDetectPawnsIgnoringScanChannel = true;

	UPROPERTY(EditAnywhere, Category = "Scan")
	bool bTraceComplex = false;

	UPROPERTY(EditInstanceOnly, Category = "Scan")
	TArray<TObjectPtr<AActor>> IgnoredActors;

	void BuildScanDirections();
	void RefreshScanState();
	void Scan();
	void ClearScan();
	bool IsMovingTarget(const FHitResult& Hit);

	struct FComponentMotionSample
	{
		FTransform Transform;
		bool bMoving;
	};

	FOnScanUpdated ScanUpdated;
	FTransform ScanFrame = FTransform::Identity;
	TArray<FVector> ScanDirections;
	TArray<FSphericalScanPoint> ScanPoints;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FComponentMotionSample> PreviousScanMotion;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FComponentMotionSample> CurrentScanMotion;
	bool bScanReady = false;
	bool bHasScanned = false;
};
