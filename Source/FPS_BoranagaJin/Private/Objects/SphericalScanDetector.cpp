#include "Objects/SphericalScanDetector.h"

#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

ASphericalScanDetector::ASphericalScanDetector()
{
	ScanOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("ScanOrigin"));
	ScanOrigin->SetupAttachment(IntactMesh);
}

void ASphericalScanDetector::BeginPlay()
{
	Super::BeginPlay();
	BuildScanDirections();
	bScanReady = true;
	RefreshScanState();
}

void ASphericalScanDetector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bScanReady = false;
	RefreshScanState();
	Super::EndPlay(EndPlayReason);
}

void ASphericalScanDetector::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	RefreshScanState();
}

void ASphericalScanDetector::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	RefreshScanState();
}

void ASphericalScanDetector::OnAfterLoad()
{
	Super::OnAfterLoad();
	RefreshScanState();
}

void ASphericalScanDetector::BuildScanDirections()
{
	const int32 Count = FMath::Clamp(RayCount, 1, 8192);
	const double GoldenAngle = UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));

	ScanDirections.Reset(Count);
	HitOffsets.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		// Sample the midpoint of each equal-height band for near-uniform coverage.
		const double Z = 1.0 - 2.0 * (Index + 0.5) / Count;
		const double Radius = FMath::Sqrt(1.0 - Z * Z);
		const double Azimuth = Index * GoldenAngle;
		ScanDirections.Emplace(Radius * FMath::Cos(Azimuth), Radius * FMath::Sin(Azimuth), Z);
	}
}

void ASphericalScanDetector::RefreshScanState()
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(ScanTimerHandle);

	if (!bScanReady || bDestroyed)
	{
		ClearScan();
		return;
	}

	FTimerManagerTimerParameters TimerParameters;
	TimerParameters.bLoop = true;
	TimerParameters.bMaxOncePerFrame = true;
	Timers.SetTimer(ScanTimerHandle, this, &ASphericalScanDetector::Scan,
		FMath::Max(0.05f, ScanInterval), TimerParameters);
	Scan();
}

void ASphericalScanDetector::Scan()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FCollisionQueryParams Query(SCENE_QUERY_STAT(SphericalScanDetector), bTraceComplex, this);
	for (AActor* IgnoredActor : IgnoredActors)
	{
		if (IsValid(IgnoredActor))
		{
			Query.AddIgnoredActor(IgnoredActor);
		}
	}

	const FVector Origin = ScanOrigin->GetComponentLocation();
	const FQuat Rotation = ScanOrigin->GetComponentQuat();
	const float Range = FMath::Max(1.f, ScanRange);

	HitOffsets.Reset();
	for (const FVector& Direction : ScanDirections)
	{
		const FVector End = Origin + Rotation.RotateVector(Direction) * Range;
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Origin, End, ScanChannel.GetValue(), Query)
			&& !Hit.bStartPenetrating)
		{
			HitOffsets.Add(Rotation.UnrotateVector(Hit.ImpactPoint - Origin));
		}
	}

	ScanUpdated.Broadcast();
}

void ASphericalScanDetector::ClearScan()
{
	HitOffsets.Reset();
	ScanUpdated.Broadcast();
}
