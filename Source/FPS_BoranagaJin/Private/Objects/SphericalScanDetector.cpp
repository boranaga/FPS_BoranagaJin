#include "Objects/SphericalScanDetector.h"

#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Objects/Room.h"
#include "Objects/SphericalScanSchedulerSubsystem.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

ASphericalScanDetector::ASphericalScanDetector()
{
	ScanOrigin = CreateDefaultSubobject<USceneComponent>(TEXT("ScanOrigin"));
	ScanOrigin->SetupAttachment(IntactMesh);
}

FTransform ASphericalScanDetector::GetScanOriginTransform() const
{
	return FTransform(ScanOrigin->GetComponentQuat(), ScanOrigin->GetComponentLocation());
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
	PreviousScanMotion.Reset();
	RefreshScanState();
}

void ASphericalScanDetector::BuildScanDirections()
{
	const int32 Count = FMath::Clamp(RayCount, 1, 8192);
	const double GoldenAngle = UE_DOUBLE_PI * (3.0 - FMath::Sqrt(5.0));

	ScanDirections.Reset(Count);
	ScanPoints.Reserve(Count);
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
	UWorld* World = GetWorld();
	USphericalScanSchedulerSubsystem* Scheduler = World
		? World->GetSubsystem<USphericalScanSchedulerSubsystem>()
		: nullptr;
	if (!bScanReady || bDestroyed)
	{
		if (Scheduler)
		{
			Scheduler->UnregisterDetector(*this);
		}
		ClearScan();
		return;
	}

	if (bHasScanned && !bContinuousScan)
	{
		ScanUpdated.Broadcast();
		return;
	}

	if (Scheduler)
	{
		Scheduler->RegisterDetector(*this, FMath::Max(0.05f, ScanInterval));
	}
}

void ASphericalScanDetector::Scan()
{
	TRACE_CPUPROFILER_EVENT_SCOPE(SphericalScanDetector_Scan);

	UWorld* World = GetWorld();
	if (!World || !bScanReady || bDestroyed)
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

	ScanFrame = GetScanOriginTransform();
	const FVector Origin = ScanFrame.GetLocation();
	const FQuat Rotation = ScanFrame.GetRotation();
	const float Range = FMath::Max(1.f, ScanRange);
	const double RangeSquared = FMath::Square(static_cast<double>(Range));
	TArray<ARoom*> NearbyRooms;
	for (TActorIterator<ARoom> It(World); It; ++It)
	{
		const UBoxComponent* Bounds = It->GetRoomObjectBounds();
		if (It->HasActorBegunPlay() && Bounds->Bounds.GetBox().ComputeSquaredDistanceToPoint(Origin) <= RangeSquared)
		{
			NearbyRooms.Add(*It);
		}
	}
	NearbyRooms.Sort([](const ARoom& A, const ARoom& B)
	{
		const FVector ExtentA = A.GetRoomObjectBounds()->GetScaledBoxExtent();
		const FVector ExtentB = B.GetRoomObjectBounds()->GetScaledBoxExtent();
		const double VolumeA = ExtentA.X * ExtentA.Y * ExtentA.Z;
		const double VolumeB = ExtentB.X * ExtentB.Y * ExtentB.Z;
		return VolumeA == VolumeB ? A.GetPathName() < B.GetPathName() : VolumeA < VolumeB;
	});

	// Treat blocking hits as touches for this query so it traverses the full ray.
	// Components that ignore the scan channel remain excluded.
	const FCollisionResponseParams ScanResponses(ECR_Overlap);
	const ECollisionChannel Channel = ScanChannel.GetValue();
	FCollisionObjectQueryParams PawnObjects(ECC_Pawn);
	PawnObjects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Project Player object channel.
	TArray<FHitResult> RayHits;
	ScanPoints.Reset();
	CurrentScanMotion.Reset();
	const auto RecordHit = [this, &Origin, &Rotation, &NearbyRooms](const FHitResult& Hit)
	{
		if (!Hit.bStartPenetrating)
		{
			ARoom* const* MatchingRoom = NearbyRooms.FindByPredicate([&Hit](const ARoom* Room)
			{
				return Room->ContainsObjectPoint(Hit.ImpactPoint);
			});
			ScanPoints.Add({Rotation.UnrotateVector(Hit.ImpactPoint - Origin), IsMovingTarget(Hit),
				MatchingRoom ? *MatchingRoom : nullptr});
		}
	};

	for (const FVector& Direction : ScanDirections)
	{
		const FVector End = Origin + Rotation.RotateVector(Direction) * Range;
		// The return value reports blocking hits only. Touch hits are in RayHits.
		World->LineTraceMultiByChannel(RayHits, Origin, End, Channel, Query, ScanResponses);
		for (const FHitResult& Hit : RayHits)
		{
			RecordHit(Hit);
		}

		if (bDetectPawnsIgnoringScanChannel)
		{
			World->LineTraceMultiByObjectType(RayHits, Origin, End, PawnObjects, Query);
			for (const FHitResult& Hit : RayHits)
			{
				const UPrimitiveComponent* Component = Hit.GetComponent();
				if (Component && Component->GetCollisionResponseToChannel(Channel) == ECR_Ignore
					&& Cast<APawn>(Hit.GetActor()))
				{
					RecordHit(Hit);
				}
			}
		}
	}

	Swap(PreviousScanMotion, CurrentScanMotion);
	bHasScanned = true;
	ScanUpdated.Broadcast();
}

bool ASphericalScanDetector::IsMovingTarget(const FHitResult& Hit)
{
	if (Cast<APawn>(Hit.GetActor()))
	{
		return true;
	}

	UPrimitiveComponent* Component = Hit.GetComponent();
	if (!Component || Component->Mobility != EComponentMobility::Movable)
	{
		return false;
	}

	const TWeakObjectPtr<UPrimitiveComponent> Key(Component);
	if (const FComponentMotionSample* Sample = CurrentScanMotion.Find(Key))
	{
		return Sample->bMoving;
	}

	const FTransform& Transform = Component->GetComponentTransform();
	const FComponentMotionSample* Previous = PreviousScanMotion.Find(Key);
	const bool bTransformMoved = Previous
		&& (!Transform.GetLocation().Equals(Previous->Transform.GetLocation(), 0.1)
			|| !Transform.GetRotation().Equals(Previous->Transform.GetRotation(), 0.001));
	const bool bMoving = bTransformMoved || Component->GetComponentVelocity().SizeSquared() > 1.0;
	CurrentScanMotion.Add(Key, {Transform, bMoving});
	return bMoving;
}

void ASphericalScanDetector::ClearScan()
{
	// A destroyed one-shot detector hides its snapshot until restored.
	if (!bScanReady || bContinuousScan)
	{
		ScanPoints.Reset();
		bHasScanned = false;
	}
	PreviousScanMotion.Reset();
	CurrentScanMotion.Reset();
	ScanUpdated.Broadcast();
}
