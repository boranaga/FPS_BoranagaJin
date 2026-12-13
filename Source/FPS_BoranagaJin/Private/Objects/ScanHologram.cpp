#include "Objects/ScanHologram.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Math/IntVector.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Objects/Room.h"
#include "Objects/SphericalScanDetector.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	struct FScanPointCell
	{
		FVector PositionSum = FVector::ZeroVector;
		int32 Count = 0;
		bool bMovingTarget = false;

		void AddPoint(const FVector& Position, bool bMoving)
		{
			// Use only moving hits for the centroid when both types occupy the cell.
			if (bMoving && !bMovingTarget)
			{
				PositionSum = FVector::ZeroVector;
				Count = 0;
				bMovingTarget = true;
			}
			if (bMoving == bMovingTarget)
			{
				PositionSum += Position;
				++Count;
			}
		}
	};

	void ConfigurePointMesh(UStaticMeshComponent& Component)
	{
		Component.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Component.SetGenerateOverlapEvents(false);
		Component.SetCanEverAffectNavigation(false);
		Component.SetCastShadow(false);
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
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;

	PointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PointInstances"));
	PointInstances->SetupAttachment(IntactMesh);
	PointInstances->SetAbsolute(false, false, true);
	ConfigurePointMesh(*PointInstances);

	MovingPointInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MovingPointInstances"));
	MovingPointInstances->SetupAttachment(PointInstances);
	ConfigurePointMesh(*MovingPointInstances);

	PlayerPoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlayerPoint"));
	PlayerPoint->SetupAttachment(PointInstances);
	PlayerPoint->SetVisibility(false);
	ConfigurePointMesh(*PlayerPoint);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere.Succeeded())
	{
		PointInstances->SetStaticMesh(Sphere.Object);
		MovingPointInstances->SetStaticMesh(Sphere.Object);
		PlayerPoint->SetStaticMesh(Sphere.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BluePointMaterial(
		TEXT("/Game/Radar/Materials/MI_LaserRadar_Blue.MI_LaserRadar_Blue"));
	if (BluePointMaterial.Succeeded())
	{
		PointInstances->SetMaterial(0, BluePointMaterial.Object);
		PlayerPoint->SetMaterial(0, BluePointMaterial.Object);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> RedPointMaterial(
		TEXT("/Game/Radar/Materials/MI_LaserRadar_Red.MI_LaserRadar_Red"));
	if (RedPointMaterial.Succeeded())
	{
		MovingPointInstances->SetMaterial(0, RedPointMaterial.Object);
		EmergencyPointMaterial = RedPointMaterial.Object;
	}
}

void AScanHologram::BeginPlay()
{
	Super::BeginPlay();
	if (UMaterialInstanceDynamic* PlayerMaterial = PlayerPoint->CreateDynamicMaterialInstance(0))
	{
		PlayerMaterial->SetVectorParameterValue(TEXT("LaserColor"), FLinearColor::Green);
	}
	if (const UStaticMesh* PlayerMesh = PlayerPoint->GetStaticMesh())
	{
		const FBoxSphereBounds Bounds = PlayerMesh->GetBounds();
		const double Diameter = 2.0 * Bounds.BoxExtent.GetMax();
		const FVector Scale(FMath::Max(0.1f, PlayerPointDiameter) / FMath::Max(Diameter, 0.01));
		PlayerPoint->SetRelativeScale3D(Scale);
		PlayerPointMeshCenter = Bounds.Origin * Scale;
	}
	bProjectionReady = true;
	BindDetectors();
	RefreshProjection();
}

void AScanHologram::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdatePlayerPoint();
}

void AScanHologram::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bProjectionReady = false;
	UnbindDetectors();
	RefreshPlayerTracking();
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
	SetDetectors({NewDetector});
}

void AScanHologram::SetDetectors(const TArray<ASphericalScanDetector*>& NewDetectors)
{
	UnbindDetectors();
	Detector = nullptr;
	Detectors.Reset(NewDetectors.Num());
	for (ASphericalScanDetector* NewDetector : NewDetectors)
	{
		if (IsValid(NewDetector) && NewDetector->GetWorld() == GetWorld())
		{
			Detectors.AddUnique(NewDetector);
		}
	}
	BindDetectors();
	RefreshProjection();
}

void AScanHologram::BindDetectors()
{
	if (!bProjectionReady)
	{
		return;
	}

	const auto Bind = [this](ASphericalScanDetector* Source)
	{
		if (IsValid(Source) && Source->GetWorld() == GetWorld() && !BoundDetectors.Contains(Source))
		{
			if (BoundDetectors.IsEmpty())
			{
				ProjectionReferenceFrame = Source->GetScanOriginTransform();
			}
			BoundDetectors.Add(Source);
			Source->OnScanUpdated().AddUObject(this, &AScanHologram::QueueProjectionRefresh);
		}
	};

	for (ASphericalScanDetector* Source : Detectors)
	{
		Bind(Source);
	}
	if (Detectors.IsEmpty())
	{
		Bind(Detector.Get());
	}
}

void AScanHologram::UnbindDetectors()
{
	for (const TWeakObjectPtr<ASphericalScanDetector>& Source : BoundDetectors)
	{
		if (ASphericalScanDetector* LiveDetector = Source.Get())
		{
			LiveDetector->OnScanUpdated().RemoveAll(this);
		}
	}
	BoundDetectors.Reset();
	if (ProjectionRefreshTimer.IsValid())
	{
		GetWorldTimerManager().ClearTimer(ProjectionRefreshTimer);
	}
}

void AScanHologram::QueueProjectionRefresh()
{
	if (BoundDetectors.Num() == 1)
	{
		RefreshProjection();
		return;
	}

	if (bProjectionReady && !bDestroyed && !ProjectionRefreshTimer.IsValid())
	{
		// Several detectors can publish in the same frame.
		ProjectionRefreshTimer = GetWorldTimerManager().SetTimerForNextTick(
			this, &AScanHologram::RefreshProjection);
	}
}

void AScanHologram::RefreshProjection()
{
	if (ProjectionRefreshTimer.IsValid())
	{
		GetWorldTimerManager().ClearTimer(ProjectionRefreshTimer);
	}
	RefreshPlayerTracking();

	UStaticMesh* PointMesh = PointInstances->GetStaticMesh();
	if (!bProjectionReady || bDestroyed || !PointMesh || BoundDetectors.IsEmpty())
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
	for (auto& Entry : RoomProjections)
	{
		Entry.Value.Transforms.Reset();
	}
	const auto AppendPoint = [&](const FVector& Position, bool bMovingTarget, const TWeakObjectPtr<ARoom>& Room)
	{
		TArray<FTransform>& Transforms = Room.IsValid()
			? RoomProjections.FindOrAdd(Room).Transforms
			: (bMovingTarget ? MovingPointTransforms : PointTransforms);
		Transforms.Emplace(FQuat::Identity, Position * PositionScale - MeshCenterOffset, MeshScale);
	};

	const bool bMultipleDetectors = BoundDetectors.Num() > 1;
	const bool bMergePoints = bMultipleDetectors && PointMergeCellSize > UE_KINDA_SMALL_NUMBER;
	const double CellsPerCentimeter = bMergePoints ? 1.0 / PointMergeCellSize : 0.0;
	TMap<TWeakObjectPtr<ARoom>, TMap<FInt64Vector, FScanPointCell>> PointCellsByRoom;
	for (const TWeakObjectPtr<ASphericalScanDetector>& Source : BoundDetectors)
	{
		const ASphericalScanDetector* LiveDetector = Source.Get();
		if (!LiveDetector)
		{
			continue;
		}

		const FTransform ScanToReference = bMultipleDetectors
			? LiveDetector->GetScanFrame().GetRelativeTransform(ProjectionReferenceFrame)
			: FTransform::Identity;
		for (const FSphericalScanPoint& Point : LiveDetector->GetScanPoints())
		{
			const ARoom* HitRoom = Point.Room.Get();
			const TWeakObjectPtr<ARoom> Room = HitRoom && HitRoom->HasActorBegunPlay()
				? Point.Room : TWeakObjectPtr<ARoom>();
			const FVector Position = ScanToReference.TransformPositionNoScale(Point.Offset);
			if (bMergePoints)
			{
				const FInt64Vector Cell(
					FMath::RoundToInt64(Position.X * CellsPerCentimeter),
					FMath::RoundToInt64(Position.Y * CellsPerCentimeter),
					FMath::RoundToInt64(Position.Z * CellsPerCentimeter));
				PointCellsByRoom.FindOrAdd(Room).FindOrAdd(Cell).AddPoint(Position, Point.bMovingTarget);
			}
			else
			{
				AppendPoint(Position, Point.bMovingTarget, Room);
			}
		}
	}
	for (const auto& RoomCells : PointCellsByRoom)
	{
		for (const auto& Entry : RoomCells.Value)
		{
			const FScanPointCell& Cell = Entry.Value;
			AppendPoint(Cell.PositionSum / Cell.Count, Cell.bMovingTarget, RoomCells.Key);
		}
	}

	UpdatePointInstances(*PointInstances, PointTransforms);
	UpdatePointInstances(*MovingPointInstances, MovingPointTransforms);
	UpdateRoomProjections(PointMesh);
}

void AScanHologram::UpdateRoomProjections(UStaticMesh* PointMesh)
{
	for (auto It = RoomProjections.CreateIterator(); It; ++It)
	{
		ARoom* Room = It.Key().Get();
		FRoomProjection& Projection = It.Value();
		if (!Room || Projection.Transforms.IsEmpty())
		{
			ReleaseRoomProjection(Room, Projection);
			It.RemoveCurrent();
			continue;
		}

		UInstancedStaticMeshComponent* Instances = Projection.Instances.Get();
		if (!Instances)
		{
			Instances = NewObject<UInstancedStaticMeshComponent>(this);
			Instances->SetupAttachment(PointInstances);
			ConfigurePointMesh(*Instances);
			Instances->SetStaticMesh(PointMesh);
			Instances->RegisterComponent();
			Projection.Instances = Instances;
			Room->OnEmergencyPhaseChanged().AddUObject(this, &AScanHologram::UpdateRoomMaterial);
			Room->OnEndPlay.AddUniqueDynamic(this, &AScanHologram::HandleRoomEndPlay);
		}
		else if (Instances->GetStaticMesh() != PointMesh)
		{
			Instances->SetStaticMesh(PointMesh);
		}
		UpdateRoomMaterial(Room);
		UpdatePointInstances(*Instances, Projection.Transforms);
	}
}

void AScanHologram::UpdateRoomMaterial(ARoom* Room)
{
	const FRoomProjection* Projection = RoomProjections.Find(Room);
	UInstancedStaticMeshComponent* Instances = Projection ? Projection->Instances.Get() : nullptr;
	if (Instances)
	{
		UMaterialInterface* Material = PointInstances->GetMaterial(0);
		if (Room->IsInEmergency())
		{
			Material = EmergencyPointMaterial
				? EmergencyPointMaterial.Get() : MovingPointInstances->GetMaterial(0);
		}
		if (Instances->GetMaterial(0) != Material)
		{
			Instances->SetMaterial(0, Material);
		}
	}
}

void AScanHologram::HandleRoomEndPlay(AActor* Actor, EEndPlayReason::Type Reason)
{
	QueueProjectionRefresh();
}

void AScanHologram::ReleaseRoomProjection(ARoom* Room, const FRoomProjection& Projection)
{
	if (Room)
	{
		Room->OnEmergencyPhaseChanged().RemoveAll(this);
		Room->OnEndPlay.RemoveDynamic(this, &AScanHologram::HandleRoomEndPlay);
	}
	if (UInstancedStaticMeshComponent* Instances = Projection.Instances.Get())
	{
		Instances->DestroyComponent();
	}
}

void AScanHologram::RefreshPlayerTracking()
{
	if (BoundDetectors.Num() == 1)
	{
		const ASphericalScanDetector* Source = BoundDetectors[0].Get();
		if (Source && Source->HasScanSnapshot())
		{
			// A single detector's cloud uses its most recent captured frame directly.
			ProjectionReferenceFrame = Source->GetScanFrame();
		}
	}

	const bool bTrackPlayer = bProjectionReady && !bDestroyed && !BoundDetectors.IsEmpty()
		&& PlayerPoint->GetStaticMesh() && GetNetMode() != NM_DedicatedServer;
	SetActorTickEnabled(bTrackPlayer);
	if (bTrackPlayer)
	{
		UpdatePlayerPoint();
	}
	else
	{
		PlayerPoint->SetVisibility(false);
	}
}

void AScanHologram::UpdatePlayerPoint()
{

	UE_LOG(LogTemp, Error, TEXT("void AScanHologram::UpdatePlayerPoint()"));
	const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (IsValid(Player))
	{
		const FVector Position = ProjectionReferenceFrame.InverseTransformPositionNoScale(Player->GetActorLocation());
		const double PositionScale = FMath::Clamp(ProjectionScale, 0.001f, 1.f);
		PlayerPoint->SetRelativeLocation(Position * PositionScale - PlayerPointMeshCenter);
	}
	PlayerPoint->SetVisibility(IsValid(Player));
}

void AScanHologram::ClearProjection()
{
	PointTransforms.Reset();
	MovingPointTransforms.Reset();
	UpdatePointInstances(*PointInstances, PointTransforms);
	UpdatePointInstances(*MovingPointInstances, MovingPointTransforms);
	for (const auto& Entry : RoomProjections)
	{
		ReleaseRoomProjection(Entry.Key.Get(), Entry.Value);
	}
	RoomProjections.Reset();
}
