#include "Objects/ScanHologram.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Objects/SphericalScanDetector.h"
#include "UObject/ConstructorHelpers.h"

AScanHologram::AScanHologram()
{
	PointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PointInstances"));
	PointInstances->SetupAttachment(IntactMesh);
	PointInstances->SetAbsolute(false, false, true);
	PointInstances->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PointInstances->SetGenerateOverlapEvents(false);
	PointInstances->SetCanEverAffectNavigation(false);
	PointInstances->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded())
	{
		PointInstances->SetStaticMesh(Sphere.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BluePointMaterial(
		TEXT("/Game/Radar/Materials/MI_LaserRadar_Blue.MI_LaserRadar_Blue"));
	if (BluePointMaterial.Succeeded())
	{
		PointInstances->SetMaterial(0, BluePointMaterial.Object);
	}
}

void AScanHologram::BeginPlay()
{
	Super::BeginPlay();
	bProjectionReady = true;
	BindDetector();
	RefreshProjection();
}

void AScanHologram::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bProjectionReady = false;
	UnbindDetector();
	ClearProjection();
	Super::EndPlay(EndPlayReason);
}

void AScanHologram::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	RefreshProjection();
}

void AScanHologram::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	RefreshProjection();
}

void AScanHologram::OnAfterLoad()
{
	Super::OnAfterLoad();
	RefreshProjection();
}

void AScanHologram::SetDetector(ASphericalScanDetector* NewDetector)
{
	if (Detector == NewDetector)
	{
		return;
	}

	UnbindDetector();
	Detector = NewDetector;
	BindDetector();
	RefreshProjection();
}

void AScanHologram::BindDetector()
{
	if (bProjectionReady && IsValid(Detector) && Detector->GetWorld() == GetWorld())
	{
		Detector->OnScanUpdated().AddUObject(this, &AScanHologram::RefreshProjection);
	}
}

void AScanHologram::UnbindDetector()
{
	if (IsValid(Detector))
	{
		Detector->OnScanUpdated().RemoveAll(this);
	}
}

void AScanHologram::RefreshProjection()
{
	const UStaticMesh* PointMesh = PointInstances->GetStaticMesh();
	if (!bProjectionReady || bDestroyed || !PointMesh || !IsValid(Detector)
		|| Detector->GetWorld() != GetWorld() || Detector->GetHitOffsets().IsEmpty())
	{
		ClearProjection();
		return;
	}

	const TArray<FVector>& HitOffsets = Detector->GetHitOffsets();
	const double PositionScale = FMath::Clamp(ProjectionScale, 0.001f, 1.f);
	const double MeshDiameter = 2.0 * PointMesh->GetBounds().BoxExtent.GetMax();
	const FVector MeshScale(FMath::Max(0.1f, PointDiameter) / FMath::Max(MeshDiameter, 0.01));
	const FVector MeshCenterOffset = PointMesh->GetBounds().Origin * MeshScale;

	PointTransforms.Reset(HitOffsets.Num());
	for (const FVector& HitOffset : HitOffsets)
	{
		PointTransforms.Emplace(FQuat::Identity, HitOffset * PositionScale - MeshCenterOffset, MeshScale);
	}

	if (PointInstances->GetInstanceCount() == PointTransforms.Num())
	{
		PointInstances->BatchUpdateInstancesTransforms(0, PointTransforms, false, true, true);
	}
	else
	{
		PointInstances->ClearInstances();
		PointInstances->AddInstances(PointTransforms, false, false, false);
	}
}

void AScanHologram::ClearProjection()
{
	if (PointInstances->GetInstanceCount() > 0)
	{
		PointInstances->ClearInstances();
	}
	PointTransforms.Reset();
}
