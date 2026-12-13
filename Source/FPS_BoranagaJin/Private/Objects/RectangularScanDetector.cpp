#include "Objects/RectangularScanDetector.h"

#if WITH_EDITOR
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#endif

ARectangularScanDetector::ARectangularScanDetector(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.DoNotCreateDefaultSubobject(TEXT("ScanSpherePreview")))
{
#if WITH_EDITOR
	ScanBoxPreview = CreateEditorOnlyDefaultSubobject<UBoxComponent>(TEXT("ScanBoxPreview"));
	if (ScanBoxPreview)
	{
		ConfigureScanPreviewShape(*ScanBoxPreview);
	}

	ScanDirectionPreview = CreateEditorOnlyDefaultSubobject<UArrowComponent>(TEXT("ScanDirectionPreview"));
	if (ScanDirectionPreview)
	{
		ScanDirectionPreview->SetupAttachment(ScanPreviewOrigin);
		ScanDirectionPreview->SetIsVisualizationComponent(true);
		ScanDirectionPreview->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ScanDirectionPreview->SetGenerateOverlapEvents(false);
		ScanDirectionPreview->SetCanEverAffectNavigation(false);
		ScanDirectionPreview->SetHiddenInGame(true);
		ScanDirectionPreview->SetUseInEditorScaling(false);
		ScanDirectionPreview->SetArrowColor(FLinearColor(1.f, 0.55f, 0.05f));
	}
	RefreshScanPreview();
#endif
}

#if WITH_EDITOR
void ARectangularScanDetector::RefreshScanPreview()
{
	const float Range = GetScanRange();
	if (ScanBoxPreview)
	{
		const FVector2D GridSize = GetGridSize();
		const FVector HalfExtent = FVector(Range, GridSize.X, GridSize.Y) * 0.5;
		ScanBoxPreview->SetBoxExtent(HalfExtent, false);
		ScanBoxPreview->SetRelativeLocation(FVector(HalfExtent.X, 0.0, 0.0));
	}
	if (ScanDirectionPreview)
	{
		const float ArrowLength = FMath::Clamp(Range, 80.f, 250.f);
		ScanDirectionPreview->SetArrowLength(ArrowLength);
		ScanDirectionPreview->SetArrowSize(FMath::Min(1.f, Range / ArrowLength));
	}
}
#endif

void ARectangularScanDetector::BuildScanRays(TArray<FScanRay>& OutRays) const
{
	const int32 Columns = FMath::Clamp(GridColumns, 1, 90);
	const int32 Rows = FMath::Clamp(GridRows, 1, 90);
	const FVector2D GridSize = GetGridSize();
	const double Width = GridSize.X;
	const double Height = GridSize.Y;
	const double CellWidth = Width / Columns;
	const double CellHeight = Height / Rows;

	OutRays.Reserve(Columns * Rows);
	for (int32 Row = 0; Row < Rows; ++Row)
	{
		const double Z = (Row + 0.5) * CellHeight - Height * 0.5;
		for (int32 Column = 0; Column < Columns; ++Column)
		{
			const double Y = (Column + 0.5) * CellWidth - Width * 0.5;
			OutRays.Add({FVector(0.0, Y, Z), FVector::ForwardVector});
		}
	}
}
