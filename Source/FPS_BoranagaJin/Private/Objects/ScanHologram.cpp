#include "Objects/ScanHologram.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Objects/SphericalScanDetector.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	void ConfigurePointInstances(UInstancedStaticMeshComponent& Instances)
	{
		Instances.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Instances.SetGenerateOverlapEvents(false);
		Instances.SetCanEverAffectNavigation(false);
		Instances.SetCastShadow(false);
	}

	void UpdatePointInstances(UInstancedStaticMeshComponent& Instances, const TArray<FTransform>& Transforms)
	{
		if (Instances.GetInstanceCount() != Transforms.Num())
		{
			Instances.ClearInstances();
			if (!Transforms.IsEmpty())
			{
				Instances.AddInstances(Transforms, false, false, false);
			}
		}
		else if (!Transforms.IsEmpty())
		{
			Instances.BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
		}
	}
}

AScanHologram::AScanHologram()
{
	PointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PointInstances"));
	PointInstances->SetupAttachment(IntactMesh);
	PointInstances->SetAbsolute(false, false, true);
	ConfigurePointInstances(*PointInstances);

	MovingPointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MovingPointInstances"));
	MovingPointInstances->SetupAttachment(PointInstances);
	ConfigurePointInstances(*MovingPointInstances);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded())
	{
		PointInstances->SetStaticMesh(Sphere.Object);
		MovingPointInstances->SetStaticMesh(Sphere.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BluePointMaterial(
		TEXT("/Game/Radar/Materials/MI_LaserRadar_Blue.MI_LaserRadar_Blue"));
	if (BluePointMaterial.Succeeded())
	{
		PointInstances->SetMaterial(0, BluePointMaterial.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedPointMaterial(
		TEXT("/Game/Radar/Materials/MI_LaserRadar_Red.MI_LaserRadar_Red"));
	if (RedPointMaterial.Succeeded())
	{
		MovingPointInstances->SetMaterial(0, RedPointMaterial.Object);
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
	UStaticMesh* PointMesh = PointInstances->GetStaticMesh();
	if (!bProjectionReady || bDestroyed || !PointMesh || !IsValid(Detector)
		|| Detector->GetWorld() != GetWorld() || Detector->GetScanPoints().IsEmpty())
	{
		ClearProjection();
		return;
	}

	if (MovingPointInstances->GetStaticMesh() != PointMesh)
	{
		MovingPointInstances->SetStaticMesh(PointMesh);
	}

	const double PositionScale = FMath::Clamp(ProjectionScale, 0.001f, 1.f);
	const double MeshDiameter = 2.0 * PointMesh->GetBounds().BoxExtent.GetMax();
	const FVector MeshScale(FMath::Max(0.1f, PointDiameter) / FMath::Max(MeshDiameter, 0.01));
	const FVector MeshCenterOffset = PointMesh->GetBounds().Origin * MeshScale;

	PointTransforms.Reset();
	MovingPointTransforms.Reset();
	for (const FSphericalScanPoint& Point : Detector->GetScanPoints())
	{
		TArray<FTransform>& Transforms = Point.bMovingTarget ? MovingPointTransforms : PointTransforms;
		Transforms.Emplace(FQuat::Identity, Point.Offset * PositionScale - MeshCenterOffset, MeshScale);
	}

	UpdatePointInstances(*PointInstances, PointTransforms);
	UpdatePointInstances(*MovingPointInstances, MovingPointTransforms);
}

void AScanHologram::ClearProjection()
{
	PointTransforms.Reset();
	MovingPointTransforms.Reset();
	UpdatePointInstances(*PointInstances, PointTransforms);
	UpdatePointInstances(*MovingPointInstances, MovingPointTransforms);
}
