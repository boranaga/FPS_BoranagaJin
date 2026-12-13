#pragma once

#include "Objects/SphericalScanDetector.h"
#include "RectangularScanDetector.generated.h"

class UArrowComponent;
class UBoxComponent;

/** Scans a rectangular volume with parallel +X rays from a local YZ grid. */
UCLASS(Blueprintable, HideCategories = ("Scan|Sphere"))
class FPS_BORANAGAJIN_API ARectangularScanDetector : public ASphericalScanDetector
{
	GENERATED_BODY()

public:
	ARectangularScanDetector(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

protected:
	virtual void BuildScanRays(TArray<FScanRay>& OutRays) const override;

#if WITH_EDITOR
	virtual void RefreshScanPreview() override;
#endif

private:
	FVector2D GetGridSize() const { return FVector2D(FMath::Max(1.f, GridWidth), FMath::Max(1.f, GridHeight)); }

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBoxComponent> ScanBoxPreview;

	UPROPERTY()
	TObjectPtr<UArrowComponent> ScanDirectionPreview;
#endif

	UPROPERTY(EditAnywhere, Category = "Scan|Grid", meta = (ClampMin = "1", ClampMax = "90"))
	int32 GridColumns = 32;

	UPROPERTY(EditAnywhere, Category = "Scan|Grid", meta = (ClampMin = "1", ClampMax = "90"))
	int32 GridRows = 32;

	/** Full width along the ScanOrigin's local Y axis. */
	UPROPERTY(EditAnywhere, Category = "Scan|Grid", meta = (ClampMin = "1.0", Units = "cm"))
	float GridWidth = 800.f;

	/** Full height along the ScanOrigin's local Z axis. */
	UPROPERTY(EditAnywhere, Category = "Scan|Grid", meta = (ClampMin = "1.0", Units = "cm"))
	float GridHeight = 600.f;
};
