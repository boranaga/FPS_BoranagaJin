#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/Enemies/Tactics/EnemySearchZone.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/PowerGenerator.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"

#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Engine/World.h"

namespace
{
	// Same rule as the gas room links: boxes overlap on two axes and are within Distance on the third.
	bool AreBoxesAdjacent(const FBox& A, const FBox& B, double Distance)
	{
		int32 OverlappingAxes = 0;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const double Overlap = FMath::Min(A.Max[Axis], B.Max[Axis]) - FMath::Max(A.Min[Axis], B.Min[Axis]);
			if (Overlap < -Distance) { return false; }
			if (Overlap > 0.0) { ++OverlappingAxes; }
		}
		return OverlappingAxes >= 2;
	}

	/** Point in the middle of where two boxes meet, used as an open portal. */
	FVector SharedFaceCenter(const FBox& A, const FBox& B)
	{
		const FBox Expanded = A.ExpandBy(50.0);
		const FBox Overlap = Expanded.Overlap(B.ExpandBy(50.0));
		return Overlap.IsValid ? Overlap.GetCenter() : (A.GetCenter() + B.GetCenter()) * 0.5;
	}
}

bool UEnemyTacticalSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UEnemyTacticalSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEnemyTacticalSubsystem, STATGROUP_Tickables);
}

double UEnemyTacticalSubsystem::GetNow() const
{
	return GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
}

void UEnemyTacticalSubsystem::Tick(float DeltaTime)
{
#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawRoomGraph() || EnemyAIConsole::ShouldDrawTacticalPoints())
	{
		DrawDebugGraph();
	}
#endif
}

TPair<FName, FName> UEnemyTacticalSubsystem::MakePair(FName A, FName B)
{
	return A.LexicalLess(B) ? TPair<FName, FName>(A, B) : TPair<FName, FName>(B, A);
}

void UEnemyTacticalSubsystem::AddLink(FName A, FName B, const FEnemyTacticalPortal& Portal)
{
	if (A == B || !Nodes.Contains(A) || !Nodes.Contains(B)) { return; }

	const TPair<FName, FName> Key = MakePair(A, B);
	if (FEnemyTacticalPortal* Existing = Portals.Find(Key))
	{
		// A door is a better portal than the box contact point.
		if (!Existing->HasDoor() && Portal.HasDoor()) { *Existing = Portal; }
		return;
	}

	Portals.Add(Key, Portal);
	Nodes[A].Neighbors.AddUnique(B);
	Nodes[B].Neighbors.AddUnique(A);
}

void UEnemyTacticalSubsystem::RebuildGraph()
{
	bGraphDirty = false;
	Nodes.Reset();
	Portals.Reset();

	UWorld* World = GetWorld();
	if (!World) { return; }

	TArray<ARoom*> Rooms;
	for (TActorIterator<ARoom> It(World); It; ++It)
	{
		ARoom* Room = *It;
		if (!IsValid(Room)) { continue; }
		Rooms.Add(Room);

		FEnemyTacticalNode Node;
		Node.Id = Room->GetFName();
		Node.Source = Room;
		Node.Bounds = Room->GetRoomBox();
		Node.Center = Node.Bounds.GetCenter();
		Nodes.Add(Node.Id, Node);
	}

	TArray<AEnemySearchZone*> Zones;
	for (TActorIterator<AEnemySearchZone> It(World); It; ++It)
	{
		AEnemySearchZone* Zone = *It;
		if (!IsValid(Zone)) { continue; }
		Zones.Add(Zone);

		FEnemyTacticalNode Node;
		Node.Id = Zone->GetFName();
		Node.Source = Zone;
		Node.Bounds = Zone->GetZoneBox();
		Node.Center = Node.Bounds.GetCenter();
		Nodes.Add(Node.Id, Node);
	}

	// Rooms: shared doors, manual lists, then touching boxes (same rules as the gas links).
	for (int32 IndexA = 0; IndexA < Rooms.Num(); ++IndexA)
	{
		ARoom* A = Rooms[IndexA];
		for (ARoom* Neighbor : A->GetManualNeighbors())
		{
			if (IsValid(Neighbor) && (!Neighbor->UsesManualNeighbors() || Neighbor->GetManualNeighbors().Contains(A)))
			{
				FEnemyTacticalPortal Portal;
				Portal.Location = SharedFaceCenter(A->GetRoomBox(), Neighbor->GetRoomBox());
				AddLink(A->GetFName(), Neighbor->GetFName(), Portal);
			}
		}

		for (int32 IndexB = IndexA + 1; IndexB < Rooms.Num(); ++IndexB)
		{
			ARoom* B = Rooms[IndexB];
			for (ADestructibleDoor* Door : A->GetDoors())
			{
				if (IsValid(Door) && B->GetDoors().Contains(Door))
				{
					FEnemyTacticalPortal Portal;
					Portal.Location = Door->GetActorLocation();
					Portal.Door = Door;
					AddLink(A->GetFName(), B->GetFName(), Portal);
				}
			}

			if (A->UsesManualNeighbors() || B->UsesManualNeighbors()) { continue; }
			const double Distance = FMath::Max(0.f, FMath::Min(A->GetAutomaticNeighborDistance(), B->GetAutomaticNeighborDistance()));
			if (AreBoxesAdjacent(A->GetRoomBox(), B->GetRoomBox(), Distance))
			{
				FEnemyTacticalPortal Portal;
				Portal.Location = SharedFaceCenter(A->GetRoomBox(), B->GetRoomBox());
				AddLink(A->GetFName(), B->GetFName(), Portal);
			}
		}
	}

	// Zones: manual lists, then anything their box touches.
	for (AEnemySearchZone* Zone : Zones)
	{
		const FBox ZoneBox = Zone->GetZoneBox();
		for (AActor* Neighbor : Zone->GetManualNeighbors())
		{
			if (IsValid(Neighbor) && Nodes.Contains(Neighbor->GetFName()))
			{
				FEnemyTacticalPortal Portal;
				Portal.Location = SharedFaceCenter(ZoneBox, Nodes[Neighbor->GetFName()].Bounds);
				AddLink(Zone->GetFName(), Neighbor->GetFName(), Portal);
			}
		}

		if (!Zone->ShouldAutoConnect()) { continue; }
		for (const TPair<FName, FEnemyTacticalNode>& Pair : Nodes)
		{
			if (Pair.Key == Zone->GetFName()) { continue; }
			if (AreBoxesAdjacent(ZoneBox, Pair.Value.Bounds, Zone->GetAutoConnectDistance()))
			{
				FEnemyTacticalPortal Portal;
				Portal.Location = SharedFaceCenter(ZoneBox, Pair.Value.Bounds);
				// A door between a zone and a room still counts as that link's portal.
				if (const ARoom* Room = Cast<ARoom>(Pair.Value.Source.Get()))
				{
					for (ADestructibleDoor* Door : Room->GetDoors())
					{
						if (IsValid(Door) && ZoneBox.ExpandBy(Zone->GetAutoConnectDistance() + 50.0).IsInside(Door->GetActorLocation()))
						{
							Portal.Location = Door->GetActorLocation();
							Portal.Door = Door;
							break;
						}
					}
				}
				AddLink(Zone->GetFName(), Pair.Key, Portal);
			}
		}
	}

	for (const TWeakObjectPtr<AEnemyTacticalPoint>& Point : TacticalPoints)
	{
		if (Point.IsValid()) { Point->SetNodeId(FindNodeAt(Point->GetActorLocation())); }
	}

	UE_LOG(LogEnemyAI, Log, TEXT("Enemy room graph: %d nodes, %d links"), Nodes.Num(), Portals.Num());
}

void UEnemyTacticalSubsystem::SetGraphForTesting(const TArray<FEnemyTacticalNode>& InNodes)
{
	bGraphDirty = false;
	Nodes.Reset();
	Portals.Reset();
	for (FEnemyTacticalNode Node : InNodes)
	{
		Node.Neighbors.Reset();
		Nodes.Add(Node.Id, Node);
	}
	for (const FEnemyTacticalNode& Node : InNodes)
	{
		for (const FName& Other : Node.Neighbors)
		{
			FEnemyTacticalPortal Portal;
			if (const FEnemyTacticalNode* OtherNode = Nodes.Find(Other))
			{
				Portal.Location = (Node.Center + OtherNode->Center) * 0.5;
			}
			AddLink(Node.Id, Other, Portal);
		}
	}
}

FName UEnemyTacticalSubsystem::FindNodeAt(const FVector& Location)
{
	EnsureGraph();

	FName Best = NAME_None;
	double BestVolume = TNumericLimits<double>::Max();
	bool bBestIsRoom = false;

	for (const TPair<FName, FEnemyTacticalNode>& Pair : Nodes)
	{
		const AActor* Source = Pair.Value.Source.Get();
		bool bInside = false;
		bool bIsRoom = false;
		if (const ARoom* Room = Cast<ARoom>(Source))
		{
			bInside = Room->ContainsPoint(Location);
			bIsRoom = true;
		}
		else if (const AEnemySearchZone* Zone = Cast<AEnemySearchZone>(Source))
		{
			bInside = Zone->ContainsPoint(Location);
		}
		else
		{
			bInside = Pair.Value.Bounds.IsInsideOrOn(Location);
		}
		if (!bInside) { continue; }

		// Rooms win over zones; among equals the smallest box wins.
		const double Volume = Pair.Value.Bounds.GetVolume();
		if ((bIsRoom && !bBestIsRoom) || (bIsRoom == bBestIsRoom && Volume < BestVolume))
		{
			Best = Pair.Key;
			BestVolume = Volume;
			bBestIsRoom = bIsRoom;
		}
	}
	return Best;
}

const FEnemyTacticalNode* UEnemyTacticalSubsystem::GetNode(FName NodeId)
{
	EnsureGraph();
	return Nodes.Find(NodeId);
}

const TArray<FName>* UEnemyTacticalSubsystem::GetNeighbors(FName NodeId)
{
	const FEnemyTacticalNode* Node = GetNode(NodeId);
	return Node ? &Node->Neighbors : nullptr;
}

bool UEnemyTacticalSubsystem::GetPortal(FName From, FName To, FEnemyTacticalPortal& OutPortal)
{
	EnsureGraph();
	if (const FEnemyTacticalPortal* Portal = Portals.Find(MakePair(From, To)))
	{
		OutPortal = *Portal;
		return true;
	}
	return false;
}

void UEnemyTacticalSubsystem::GetAdjacency(TMap<FName, TArray<FName>>& OutAdjacency)
{
	EnsureGraph();
	OutAdjacency.Reset();
	for (const TPair<FName, FEnemyTacticalNode>& Pair : Nodes)
	{
		OutAdjacency.Add(Pair.Key, Pair.Value.Neighbors);
	}
}

float UEnemyTacticalSubsystem::GetDistanceToNode(FName NodeId, const FVector& Location)
{
	const FEnemyTacticalNode* Node = GetNode(NodeId);
	if (!Node) { return TNumericLimits<float>::Max(); }
	return FMath::Sqrt(static_cast<float>(Node->Bounds.ComputeSquaredDistanceToPoint(Location)));
}

int32 UEnemyTacticalSubsystem::GetEdgeCount()
{
	EnsureGraph();
	return Portals.Num();
}

// -----------------------------------------------------------------------------
// Tactical points
// -----------------------------------------------------------------------------

void UEnemyTacticalSubsystem::RegisterTacticalPoint(AEnemyTacticalPoint* Point)
{
	if (!IsValid(Point)) { return; }
	TacticalPoints.AddUnique(Point);
	Point->SetNodeId(FindNodeAt(Point->GetActorLocation()));
}

void UEnemyTacticalSubsystem::UnregisterTacticalPoint(AEnemyTacticalPoint* Point)
{
	TacticalPoints.Remove(Point);
	Reservations.Remove(Point);
}

void UEnemyTacticalSubsystem::FindTacticalPoints(FName NodeId, EEnemyTacticalPointType Type,
	TArray<AEnemyTacticalPoint*>& OutPoints) const
{
	for (const TWeakObjectPtr<AEnemyTacticalPoint>& Weak : TacticalPoints)
	{
		AEnemyTacticalPoint* Point = Weak.Get();
		if (Point && Point->IsAllowedForStrategies() && Point->HasType(Type) &&
			(NodeId.IsNone() || Point->GetNodeId() == NodeId))
		{
			OutPoints.Add(Point);
		}
	}
}

bool UEnemyTacticalSubsystem::IsReservedByOther(const AEnemyTacticalPoint* Point, const AActor* Owner) const
{
	const FReservation* Reservation = Reservations.Find(const_cast<AEnemyTacticalPoint*>(Point));
	if (!Reservation) { return false; }

	const bool bLive = Reservation->Owner.IsValid() && GetNow() < Reservation->ExpiresAt;
	return bLive && Reservation->Owner.Get() != Owner;
}

bool UEnemyTacticalSubsystem::TryReserve(AEnemyTacticalPoint* Point, AActor* Owner, int32 PlanId, float TimeToLiveSeconds)
{
	if (!IsValid(Point) || !IsValid(Owner) || IsReservedByOther(Point, Owner)) { return false; }

	FReservation& Reservation = Reservations.FindOrAdd(Point);
	Reservation.Owner = Owner;
	Reservation.PlanId = PlanId;
	Reservation.ExpiresAt = GetNow() + FMath::Max(0.1f, TimeToLiveSeconds);
	return true;
}

void UEnemyTacticalSubsystem::Release(AEnemyTacticalPoint* Point, const AActor* Owner)
{
	const FReservation* Reservation = Reservations.Find(Point);
	if (Reservation && (Reservation->Owner.Get() == Owner || !Reservation->Owner.IsValid()))
	{
		Reservations.Remove(Point);
	}
}

void UEnemyTacticalSubsystem::ReleaseAll(const AActor* Owner)
{
	for (auto It = Reservations.CreateIterator(); It; ++It)
	{
		if (!It.Value().Owner.IsValid() || It.Value().Owner.Get() == Owner)
		{
			It.RemoveCurrent();
		}
	}
}

void UEnemyTacticalSubsystem::GetDoorNodes(const ADestructibleDoor* Door, TArray<FName>& OutNodes)
{
	EnsureGraph();
	for (const TPair<TPair<FName, FName>, FEnemyTacticalPortal>& Pair : Portals)
	{
		if (Door && Pair.Value.Door.Get() == Door)
		{
			OutNodes.AddUnique(Pair.Key.Key);
			OutNodes.AddUnique(Pair.Key.Value);
		}
	}
}

const TArray<TWeakObjectPtr<AActor>>& UEnemyTacticalSubsystem::GetInteractables()
{
	const double Now = GetNow();
	if (bInteractablesDirty || Now - InteractablesScanTime > 5.0)
	{
		bInteractablesDirty = false;
		InteractablesScanTime = Now;
		Interactables.Reset();
		if (UWorld* World = GetWorld())
		{
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!EnemyEnvironment::IsCandidate(*It)) { continue; }
				Interactables.Add(*It);
				if (const APowerSwitchPanel* Panel = Cast<APowerSwitchPanel>(*It)) { TrackMachine(Panel->GetMachine()); }
			}
		}
	}
	return Interactables;
}

void UEnemyTacticalSubsystem::TrackMachine(AActor* Machine)
{
	IPowerSwitchInterface* Switch = Cast<IPowerSwitchInterface>(Machine);
	if (!Switch || Machines.Contains(Machine)) { return; }
	Machines.Add(Machine).bOn = Switch->GetPowerSwitchState() == EPowerSwitchState::On;
	Switch->OnPowerSwitchStateChanged().AddWeakLambda(this, [this, Weak = TWeakObjectPtr<const AActor>(Machine)] { HandleMachineChanged(Weak.Get()); });
}

void UEnemyTacticalSubsystem::HandleMachineChanged(const AActor* Machine)
{
	const IPowerSwitchInterface* Switch = Cast<IPowerSwitchInterface>(Machine);
	FEnemyMachineRecord* Record = Switch ? Machines.Find(Machine) : nullptr;
	// An outage does not move the switch of a regulator.
	if (!Record || Switch->GetPowerSwitchState() == EPowerSwitchState::NoPower) { return; }
	const bool bOn = Switch->GetPowerSwitchState() == EPowerSwitchState::On;
	if (Record->bOn == bOn) { return; }

	Record->bOn = bOn;
	Record->bLastByEnemy = PressedByEnemy == Machine;
	Record->bOffByEnemy = !bOn && Record->bLastByEnemy;
	if (bOn) { (Record->bLastByEnemy ? Record->EnemyOnAt : Record->PlayerOnAt) = GetNow(); }
	else if (Record->bLastByEnemy) { Record->EnemyOffAt = GetNow(); }
}

void UEnemyTacticalSubsystem::PressMachineButton(const AActor* Machine, UControlPanelButtonComponent& Button, AActor* Enemy)
{
	TrackMachine(const_cast<AActor*>(Machine));
	TGuardValue<const AActor*> Guard(PressedByEnemy, Machine);
	Button.Press(Enemy);
}

bool UEnemyTacticalSubsystem::IsRoomPowerFromEnemy(FName NodeId)
{
	const FEnemyTacticalNode* Node = GetNode(NodeId);
	const ARoom* Room = Node ? Cast<ARoom>(Node->Source.Get()) : nullptr;
	if (!Room) { return false; }
	for (const TPair<TWeakObjectPtr<const AActor>, FEnemyMachineRecord>& Pair : Machines)
	{
		const APowerGenerator* Generator = Cast<APowerGenerator>(Pair.Key.Get());
		if (Generator && Pair.Value.bLastByEnemy && Generator->GetPoweredRooms().Contains(Room)) { return true; }
	}
	return false;
}

void UEnemyTacticalSubsystem::DrawDebugGraph()
{
#if ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World) { return; }
	EnsureGraph();

	if (EnemyAIConsole::ShouldDrawRoomGraph())
	{
		for (const TPair<FName, FEnemyTacticalNode>& Pair : Nodes)
		{
			DrawDebugBox(World, Pair.Value.Center, Pair.Value.Bounds.GetExtent(), FColor(80, 200, 255), false, 0.f, 0, 1.f);
			DrawDebugString(World, Pair.Value.Center + FVector(0.f, 0.f, 80.f), Pair.Key.ToString(), nullptr, FColor::White, 0.f, true);
		}
		for (const TPair<TPair<FName, FName>, FEnemyTacticalPortal>& Pair : Portals)
		{
			const FEnemyTacticalNode* A = Nodes.Find(Pair.Key.Key);
			const FEnemyTacticalNode* B = Nodes.Find(Pair.Key.Value);
			if (!A || !B) { continue; }
			const FColor Color = Pair.Value.HasDoor() ? FColor::Orange : FColor::Green;
			DrawDebugLine(World, A->Center, Pair.Value.Location, Color, false, 0.f, 0, 3.f);
			DrawDebugLine(World, Pair.Value.Location, B->Center, Color, false, 0.f, 0, 3.f);
			DrawDebugSphere(World, Pair.Value.Location, 25.f, 8, Color, false, 0.f);
		}
	}

	if (EnemyAIConsole::ShouldDrawTacticalPoints())
	{
		for (const TWeakObjectPtr<AEnemyTacticalPoint>& Weak : TacticalPoints)
		{
			const AEnemyTacticalPoint* Point = Weak.Get();
			if (!Point) { continue; }
			const bool bReserved = Reservations.Contains(Weak);
			const FVector Location = Point->GetActorLocation();
			const FColor Color = bReserved ? FColor::Red : FColor::Yellow;
			DrawDebugSphere(World, Location, 30.f, 8, Color, false, 0.f);
			DrawDebugDirectionalArrow(World, Location, Location + Point->GetFacingDirection() * 120.f, 30.f, Color, false, 0.f, 0, 2.f);
			DrawDebugString(World, Location + FVector(0.f, 0.f, 50.f),
				FString::Printf(TEXT("%s [%s]"), *Point->GetName(), *Point->GetNodeId().ToString()), nullptr, Color, 0.f, true);
		}
	}
#endif
}
