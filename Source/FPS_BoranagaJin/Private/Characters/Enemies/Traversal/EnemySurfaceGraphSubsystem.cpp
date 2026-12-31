#include "Characters/Enemies/Traversal/EnemySurfaceGraphSubsystem.h"

#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemySurfaceTools.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"

namespace
{
	constexpr int32 GraphWallWays = 8;
	/** The middle of the body where it takes hold, above its place on the floor. The same as in AddMount. */
	constexpr float GraphHoldRise = 25.f;
	constexpr float GraphLevelStep = 90.f;
	/** Two places closer than this are the same one. */
	constexpr float GraphSamePlace = 45.f;
	/** Neighbours: this many times the distance of the points, so diagonals count. */
	constexpr float GraphLinkReach = 1.55f;
	/** The ceiling may step up or down this much between two neighbours. */
	constexpr float GraphCeilingRise = 40.f;
	constexpr float GraphWallRise = 26.f;
	constexpr float GraphWidestCut = 100.f;
	/** Broken pieces first have to fall and lose their collision. */
	constexpr float GraphRepairDelay = 0.5f;
}

bool UEnemySurfaceGraphSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UEnemySurfaceGraphSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEnemySurfaceGraphSubsystem, STATGROUP_Tickables);
}

FEnemySurfaceGraph* UEnemySurfaceGraphSubsystem::RequestGraph(UEnemyTraversalComponent& Mover)
{
	const AEnemyBase* Enemy = Mover.Enemy;
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	if (!Enemy || !Tactics) { return nullptr; }
	const FName Room = Tactics->FindNodeAt(Enemy->GetActorLocation());
	const FEnemyTacticalNode* Node = Room.IsNone() ? nullptr : Tactics->GetNode(Room);
	if (!Node) { return nullptr; }
	const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = Mover.GetStandingHalfHeight();
	for (const TUniquePtr<FEnemySurfaceGraph>& Graph : Graphs)
	{
		if (Graph->Room != Room || !FMath::IsNearlyEqual(Graph->Radius, Radius, 1.f) || !FMath::IsNearlyEqual(Graph->HalfHeight, Half, 1.f)) { continue; }
		if (!Graph->Prober.IsValid()) { Graph->Prober = &Mover; }
		return Graph.Get();
	}
	// The height of the floor comes from its feet.
	if (Mover.IsHanging()) { return nullptr; }
	FEnemySurfaceGraph& Graph = *Graphs.Add_GetRef(MakeUnique<FEnemySurfaceGraph>());
	Graph.Room = Room;
	Graph.Bounds = Node->Bounds;
	Graph.Radius = Radius;
	Graph.HalfHeight = Half;
	Graph.FloorZ = Enemy->GetNavAgentLocation().Z;
	Graph.Spacing = Mover.GetSettings().SurfaceNodeSpacing;
	Graph.MaxHeight = Mover.GetSettings().CeilingMaxHeight;
	Graph.Prober = &Mover;
	AddPoints(Graph, Graph.Bounds);
	return &Graph;
}

void UEnemySurfaceGraphSubsystem::AddPoints(FEnemySurfaceGraph& Graph, const FBox& Box) const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>();
	const FVector Size = Graph.Bounds.GetSize();
	const int32 CountX = FMath::Max(1, FMath::CeilToInt(Size.X / Graph.Spacing)), CountY = FMath::Max(1, FMath::CeilToInt(Size.Y / Graph.Spacing));
	for (int32 X = 0; X < CountX; ++X)
	{
		for (int32 Y = 0; Y < CountY; ++Y)
		{
			const FVector2D Point(Graph.Bounds.Min.X + Size.X * (X + 0.5) / CountX, Graph.Bounds.Min.Y + Size.Y * (Y + 0.5) / CountY);
			if (Point.X < Box.Min.X || Point.X > Box.Max.X || Point.Y < Box.Min.Y || Point.Y > Box.Max.Y || Graph.Points.Contains(Point)) { continue; }
			if (Tactics->FindNodeAt(FVector(Point, Graph.FloorZ + 120.0)) == Graph.Room) { Graph.Points.Add(Point); }
		}
	}
}

void UEnemySurfaceGraphSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = Changes.Num() - 1; Index >= 0; --Index)
	{
		if (Now < Changes[Index].Value) { continue; }
		Repair(Changes[Index].Key);
		Changes.RemoveAt(Index);
	}

	const double Begin = FPlatformTime::Seconds();
	for (const TUniquePtr<FEnemySurfaceGraph>& Graph : Graphs)
	{
		if (Graph->Points.IsEmpty()) { continue; }
		++Graph->Frames;
		while (FPlatformTime::Seconds() - Begin < TimePerFrame && Step(*Graph)) {}
		if (FPlatformTime::Seconds() - Begin >= TimePerFrame) { break; }
	}
	if (EnemyAIConsole::ShouldDrawTraversal()) { DrawDebug(); }
}

void UEnemySurfaceGraphSubsystem::FinishAll()
{
	for (const TUniquePtr<FEnemySurfaceGraph>& Graph : Graphs) { while (Step(*Graph)) {} }
}

bool UEnemySurfaceGraphSubsystem::IsWorking() const
{
	return !Changes.IsEmpty() || Graphs.ContainsByPredicate([](const TUniquePtr<FEnemySurfaceGraph>& Graph) { return !Graph->Points.IsEmpty(); });
}

void UEnemySurfaceGraphSubsystem::NotifyChanged(const FBox& Box)
{
	if (!Box.IsValid || !Graphs.ContainsByPredicate([&](const TUniquePtr<FEnemySurfaceGraph>& Graph) { return Graph->Bounds.ExpandBy(100.0).Intersect(Box); })) { return; }
	Changes.Emplace(Box, GetWorld()->GetTimeSeconds() + GraphRepairDelay);
}

void UEnemySurfaceGraphSubsystem::Repair(const FBox& Box)
{
	for (const TUniquePtr<FEnemySurfaceGraph>& Graph : Graphs)
	{
		// Everything whose body, hands or links could have touched it.
		const FBox Near = Box.ExpandBy(Graph->Spacing * GraphLinkReach);
		if (!Graph->Bounds.Intersect(Near)) { continue; }
		for (FEnemySurfaceNode& Node : Graph->Nodes)
		{
			if (Node.bUsed && Near.IsInsideOrOn(Node.Place)) { Node.bUsed = false; Node.Links.Empty(); }
		}
		for (FEnemySurfaceNode& Node : Graph->Nodes) { Node.Links.RemoveAll([&](const FEnemySurfaceLink& Link) { return !Graph->Nodes[Link.To].bUsed; }); }
		// The point it is working on begins again.
		Graph->NextPart = 0;
		AddPoints(*Graph, Near.ExpandBy(Graph->Spacing + Graph->Radius));
	}
}

bool UEnemySurfaceGraphSubsystem::Step(FEnemySurfaceGraph& Graph)
{
	const UEnemyTraversalComponent* Mover = Graph.Prober.Get();
	if (Graph.Points.IsEmpty() || !Mover || !Mover->Enemy || !Mover->GetMovement()) { return false; }
	const double Begin = FPlatformTime::Seconds();
	const FVector2D Point = Graph.Points.Last();
	const float Lowest = Graph.FloorZ + Graph.HalfHeight + EnemySurface::FeetClearance + GraphHoldRise;
	const int32 Levels = 1 + FMath::Max(0, FMath::FloorToInt((Graph.FloorZ + Graph.MaxHeight - EnemySurface::ReachAhead - Lowest) / GraphLevelStep));
	if (Graph.NextPart == 0) { ProbeCeiling(Graph, Point, *Mover); }
	else
	{
		const int32 Part = Graph.NextPart - 1;
		ProbeWall(Graph, Point, FRotator(0.f, 360.f / GraphWallWays * (Part % GraphWallWays), 0.f).Vector(), Lowest + GraphLevelStep * (Part / GraphWallWays), *Mover);
	}
	if (++Graph.NextPart > GraphWallWays * Levels)
	{
		Graph.NextPart = 0;
		Graph.Points.Pop();
		if (Graph.Points.IsEmpty())
		{
			Graph.bReady = true;
			UE_LOG(LogEnemyAI, Verbose, TEXT("Surfaces of %s: %d places, %.1f ms in %d frames"), *Graph.Room.ToString(), Graph.Nodes.Num(), Graph.WorkTime * 1000.0, Graph.Frames);
		}
	}
	const double Time = FPlatformTime::Seconds() - Begin;
	Graph.WorkTime += Time;
	Graph.LongestStep = FMath::Max(Graph.LongestStep, Time);
	return true;
}

void UEnemySurfaceGraphSubsystem::ProbeCeiling(FEnemySurfaceGraph& Graph, const FVector2D& Point, const UEnemyTraversalComponent& Mover) const
{
	using namespace EnemySurface;
	FHitResult Hit;
	// Above the furniture.
	const FVector Top(Point, Graph.FloorZ + Graph.MaxHeight + 3.f);
	if (!Mover.TraceSurface(Hit, FVector(Point, Graph.FloorZ + 250.f), Top) && !(Hit.bStartPenetrating && Mover.TraceSurface(Hit, FVector(Point, Graph.FloorZ + 320.f), Top))) { return; }
	if (Hit.ImpactNormal.Z > -0.98f || !IsGoodCeiling(Hit.GetComponent())) { return; }
	for (const float Lower : CeilingDrops)
	{
		const FVector Place(Point, Hit.ImpactPoint.Z - Graph.Radius - SurfaceGap - Lower);
		if (!Mover.GetMovement()->IsWayClear(Place, Place, nullptr, true, Graph.Radius, 1.f)) { continue; }
		if (Graph.Nodes.ContainsByPredicate([&](const FEnemySurfaceNode& Other) { return Other.bUsed && Other.bCeiling && FVector::Dist(Other.Place, Place) < GraphSamePlace; })) { return; }
		FEnemySurfaceNode Node;
		Node.Place = Place;
		Node.Normal = FVector::DownVector;
		Node.bCeiling = true;
		Node.CeilingZ = Hit.ImpactPoint.Z;
		Node.Surface = Hit.GetComponent();
		AddNode(Graph, MoveTemp(Node), Mover);
		return;
	}
}

void UEnemySurfaceGraphSubsystem::ProbeWall(FEnemySurfaceGraph& Graph, const FVector2D& Point, const FVector& Way, float Height, const UEnemyTraversalComponent& Mover) const
{
	using namespace EnemySurface;
	const float Distance = Graph.Radius + SurfaceGap;
	const UEnemyMovementComponent& Movement = *Mover.GetMovement();
	FHitResult Hit;
	const FVector From(Point, Height);
	if (!Mover.TraceSurface(Hit, From, From + Way * (Graph.Spacing + Distance)) || FMath::Abs(Hit.ImpactNormal.Z) > 0.05f || !IsGoodSurface(Hit.GetComponent())) { return; }
	const FVector Out = Hit.ImpactNormal.GetSafeNormal2D();
	for (const float Aside : { 0.f, 12.f, 24.f })
	{
		const FVector Place = FVector(Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Height) + Out * (Distance + Aside);
		if (Graph.Nodes.ContainsByPredicate([&](const FEnemySurfaceNode& Other) { return Other.bUsed && !Other.bCeiling && FVector::DotProduct(Other.Normal, Out) > 0.9 && FVector::Dist(Other.Place, Place) < GraphSamePlace; })) { return; }
		if (!Mover.IsWallWayClear(Place, Place, Out)) { continue; }

		FEnemySurfaceNode Node;
		Node.Place = Place;
		Node.Normal = Out;
		Node.Surface = Hit.GetComponent();
		// Low enough to take hold from the floor.
		FVector Floor;
		if (Height < Graph.FloorZ + Graph.HalfHeight + FeetClearance + GraphHoldRise + 1.f && Movement.FindFloorAt(FVector(Place.X, Place.Y, Graph.FloorZ), 30.f, nullptr, Floor))
		{
			Node.FloorZ = Floor.Z;
			Node.Foot = FVector(Place.X, Place.Y, Floor.Z + Graph.HalfHeight + FeetClearance);
			Node.bMount = Movement.IsWayClear(Node.Foot, Node.Foot, nullptr, true, Graph.HalfHeight) && Movement.IsWayClear(Node.Foot, Place, nullptr, true, Graph.Radius, 1.f);
			FEnemyTraversalPlan Down;
			Node.bDismount = !Mover.AddDismount(UEnemyTraversalComponent::MakeSpot(Node), Place, Down);
			for (const FEnemyTraversalSegment& Segment : Down.Segments) { Node.bDismount = Node.bDismount && Mover.IsSegmentClear(Segment, true); }
		}
		ProbeCorner(Graph, AddNode(Graph, MoveTemp(Node), Mover), Mover);
		return;
	}
}

void UEnemySurfaceGraphSubsystem::ProbeCorner(FEnemySurfaceGraph& Graph, int32 WallNode, const UEnemyTraversalComponent& Mover) const
{
	using namespace EnemySurface;
	const FEnemySurfaceNode& Wall = Graph.Nodes[WallNode];
	const FVector From = Wall.Place, Out = Wall.Normal;
	const TWeakObjectPtr<UPrimitiveComponent> Surface = Wall.Surface;
	const float Distance = Graph.Radius + SurfaceGap;
	FHitResult Hit;
	if (!Mover.TraceSurface(Hit, From, From + FVector::UpVector * (GraphLevelStep + ReachAhead + 60.f)) || Hit.ImpactNormal.Z > -0.98f || !IsGoodCeiling(Hit.GetComponent())) { return; }
	const float Ceiling = Hit.ImpactPoint.Z;
	for (const float Lower : CeilingDrops)
	{
		for (float Cut = 0.f; Cut <= GraphWidestCut; Cut += 20.f)
		{
			const float Height = Ceiling - Distance - Lower;
			const FVector AtWall(From.X, From.Y, Height + Distance - ReachAhead - Cut);
			if (AtWall.Z < Graph.FloorZ + Graph.HalfHeight + 40.f) { break; }
			const FVector AtCeiling = FVector(From.X, From.Y, Height) + Out * (ReachAhead - Distance + Cut);
			if (Graph.Nodes.ContainsByPredicate([&](const FEnemySurfaceNode& Other) { return Other.bUsed && !Other.bCeiling && FVector::Dist(Other.Place, AtWall) < GraphSamePlace && Other.Links.ContainsByPredicate([](const FEnemySurfaceLink& Link) { return Link.bCorner; }); })) { return; }
			if (!Mover.IsWallWayClear(AtWall, AtWall, Out) || !Mover.GetMovement()->IsWayClear(AtWall, AtCeiling, nullptr, true, Graph.Radius, 1.f) || !Mover.HasCeilingAt(AtCeiling, Out)) { continue; }

			FEnemySurfaceNode Upper;
			Upper.Place = AtWall;
			Upper.Normal = Out;
			Upper.Surface = Surface;
			const int32 UpperIndex = AddNode(Graph, MoveTemp(Upper), Mover);
			FEnemySurfaceNode Over;
			Over.Place = AtCeiling;
			Over.Normal = FVector::DownVector;
			Over.bCeiling = true;
			Over.CeilingZ = Ceiling;
			Over.Surface = Hit.GetComponent();
			const int32 OverIndex = AddNode(Graph, MoveTemp(Over), Mover);
			Graph.Nodes[UpperIndex].Links.Add({ OverIndex, true });
			Graph.Nodes[OverIndex].Links.Add({ UpperIndex, true });
			return;
		}
	}
}

int32 UEnemySurfaceGraphSubsystem::AddNode(FEnemySurfaceGraph& Graph, FEnemySurfaceNode&& NewNode, const UEnemyTraversalComponent& Mover) const
{
	const int32 Index = Graph.Nodes.Add(MoveTemp(NewNode));
	FEnemySurfaceNode& Node = Graph.Nodes[Index];
	const float Reach = Graph.Spacing * GraphLinkReach;
	for (int32 OtherIndex = 0; OtherIndex < Index; ++OtherIndex)
	{
		FEnemySurfaceNode& Other = Graph.Nodes[OtherIndex];
		if (!Other.bUsed || Other.bCeiling != Node.bCeiling || FVector::DistSquared(Other.Place, Node.Place) > Reach * Reach) { continue; }
		const FVector Delta = Other.Place - Node.Place;
		const bool bClear = Node.bCeiling ? FMath::Abs(Delta.Z) <= GraphCeilingRise && Mover.IsCeilingWayClear(Node.Place, Other.Place) :
			FVector::DotProduct(Other.Normal, Node.Normal) > 0.98 && FMath::Abs(FVector::DotProduct(Delta, Node.Normal)) <= GraphWallRise && Mover.IsWallWayClear(Node.Place, Other.Place, Node.Normal);
		if (!bClear) { continue; }
		Node.Links.Add({ OtherIndex, false });
		Other.Links.Add({ Index, false });
	}
	return Index;
}

void UEnemySurfaceGraphSubsystem::DrawDebug() const
{
#if ENABLE_DRAW_DEBUG
	for (const TUniquePtr<FEnemySurfaceGraph>& Graph : Graphs)
	{
		for (const FEnemySurfaceNode& Node : Graph->Nodes)
		{
			if (!Node.bUsed) { continue; }
			DrawDebugPoint(GetWorld(), Node.Place, 7.f, Node.bCeiling ? FColor::Cyan : Node.bMount && Node.bDismount ? FColor::Green : FColor::Orange, false, 0.f);
			for (const FEnemySurfaceLink& Link : Node.Links)
			{
				if (&Graph->Nodes[Link.To] > &Node) { DrawDebugLine(GetWorld(), Node.Place, Graph->Nodes[Link.To].Place, Link.bCorner ? FColor::Magenta : FColor(60, 90, 110), false, 0.f, 0, 0.5f); }
			}
		}
	}
#endif
}
