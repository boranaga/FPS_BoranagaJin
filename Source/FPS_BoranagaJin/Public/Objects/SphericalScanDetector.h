#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "SphericalScanDetector.generated.h"

class UPrimitiveComponent;
class UShapeComponent;
class USphereComponent;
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
	ASphericalScanDetector(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	TConstArrayView<FSphericalScanPoint> GetScanPoints() const
	{
		return bScanReady && !bDestroyed ? MakeArrayView(ScanPoints) : TConstArrayView<FSphericalScanPoint>();
	}
	/** World location and rotation used to capture the current scan points. */
	const FTransform& GetScanFrame() const { return ScanFrame; }
	bool HasScanSnapshot() const { return bHasScanned; }
	FTransform GetScanOriginTransform() const;

	DECLARE_EVENT(ASphericalScanDetector, FOnScanUpdated);
	FOnScanUpdated& OnScanUpdated() { return ScanUpdated; }

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

protected:
	struct FScanRay
	{
		FVector LocalStart;
		FVector LocalDirection;
	};

	/** Generate rays in ScanOrigin space. Derived detectors can supply another pattern. */
	virtual void BuildScanRays(TArray<FScanRay>& OutRays) const;
	float GetScanRange() const { return FMath::Max(1.f, ScanRange); }

#if WITH_EDITOR
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;
	virtual void RefreshScanPreview();
	void ConfigureScanPreviewShape(UShapeComponent& Shape) const;
#endif

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<USceneComponent> ScanPreviewOrigin;
#endif

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

private:
	friend class USphericalScanSchedulerSubsystem;

	UPROPERTY(VisibleAnywhere, Category = "Scan")
	TObjectPtr<USceneComponent> ScanOrigin;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<USphereComponent> ScanSpherePreview;
#endif

	UPROPERTY(EditAnywhere, Category = "Scan|Sphere", meta = (ClampMin = "1", ClampMax = "8192"))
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
	TArray<FScanRay> ScanRays;
	double MaxRayStartDistance = 0.0;
	TArray<FSphericalScanPoint> ScanPoints;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FComponentMotionSample> PreviousScanMotion;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FComponentMotionSample> CurrentScanMotion;
	bool bScanReady = false;
	bool bHasScanned = false;
};
