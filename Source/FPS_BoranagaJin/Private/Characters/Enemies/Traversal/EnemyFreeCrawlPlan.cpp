// EEnemySurfacePathMode::FreeCrawl (Docs/EnemyTraversal_Design.md 5.6, 18): ways over the graph of the walls and the ceiling of a room.

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "Algo/Reverse.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemySurfaceGraphSubsystem.h"
#include "Characters/Enemies/Traversal/EnemySurfaceTools.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "NavMesh/NavMeshPath.h"
#include "NavigationData.h"
#include "NavigationSystem.h"

namespace
{
	/** On foot to the wall, in a straight line and along the path. */
	constexpr float FreeWalkReach = 800.f;
	constexpr float FreeLongestWalk = 1200.f;
	constexpr float FreeWalkSpeed = 200.f;
	constexpr float FreeMountTime = 0.55f;
	/** The wall it comes down is at most this far from the goal. */
	constexpr float FreeLandingReach = 400.f;
	/** Hangs at most this far beside the goal. */
	constexpr float FreeHoldReach = 120.f;
	/** Of a way in the sight of the player. */
	constexpr float FreeSightCost = 3.f;
	/** Something was in the way: looks for another one. */
	constexpr int32 FreeMostSearches = 8;
	/** So that the end of a piece, where the way may change, is never far. */
	constexpr float FreeLongestPiece = 150.f;
}

EEnemySurfacePathMode UEnemyTraversalComponent::GetPathMode() const
{
	const int32 Forced = EnemyAIConsole::GetSurfacePathModeOverride();
	return Forced < 0 ? GetSettings().SurfacePathMode : Forced == 0 ? EEnemySurfacePathMode::Planned : EEnemySurfacePathMode::FreeCrawl;
}

FEnemySurfaceGraph* UEnemyTraversalComponent::RequestSurfaceGraph() const
{
	UEnemySurfaceGraphSubsystem* Surfaces = GetWorld() ? GetWorld()->GetSubsystem<UEnemySurfaceGraphSubsystem>() : nullptr;
	return Surfaces && GetPathMode() == EEnemySurfacePathMode::FreeCrawl ? Surfaces->RequestGraph(*const_cast<UEnemyTraversalComponent*>(this)) : nullptr;
}

bool UEnemyTraversalComponent::IsWaitingForSurfaces() const
{
	const FEnemySurfaceGraph* Graph = RequestSurfaceGraph();
	return Graph && (!Graph->bReady || !Graph->Points.IsEmpty());
}

FEnemyWallSpot UEnemyTraversalComponent::MakeSpot(const FEnemySurfaceNode& Node)
{
	FEnemyWallSpot Spot;
	Spot.Foot = Node.Foot;
	Spot.Out = Node.Normal;
	Spot.FloorZ = Node.FloorZ;
	Spot.Surface = Node.Surface;
	return Spot;
}

bool UEnemyTraversalComponent::TraceSurface(FHitResult& OutHit, const FVector& From, const FVector& To) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemySurface), false, Enemy);
	FCollisionResponseParams Responses;
	GetMovement()->InitCollisionParams(Params, Responses);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	return GetWorld()->LineTraceSingleByChannel(OutHit, From, To, Enemy->GetCapsuleComponent()->GetCollisionObjectType(), Params, Responses) && !OutHit.bStartPenetrating;
}

bool UEnemyTraversalComponent::IsWallWayClear(const FVector& From, const FVector& To, const FVector& Out) const
{
	using namespace EnemySurface;
	const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius();
	if (!GetMovement()->IsWayClear(From, To, nullptr, true, Radius, 1.f)) { return false; }
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Out) * 30.0;
	const int32 Pieces = FMath::CeilToInt(FVector::Dist(From, To) / 20.f);
	for (int32 Index = 0; Index <= Pieces; ++Index)
	{
		const FVector Place = Pieces > 0 ? FMath::Lerp(From, To, static_cast<float>(Index) / Pieces) : From;
		for (const float Across : { -1.f, 1.f })
		{
			FHitResult Hit;
			// 24: it keeps more distance where the wall bulges.
			if (!TraceSurface(Hit, Place + Side * Across, Place + Side * Across - Out * (Radius + SurfaceGap + HandDepth + 24.f)) || !IsGoodSurface(Hit.GetComponent())) { return false; }
		}
	}
	return true;
}

bool UEnemyTraversalComponent::IsCrawlClear(const FEnemySurfacePoint& From, const FEnemySurfacePoint& To) const
{
	if (From.bCeiling != To.bCeiling) { return GetMovement()->IsWayClear(From.Place, To.Place, nullptr, true, Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(), 1.f); }
	return From.bCeiling ? IsCeilingWayClear(From.Place, To.Place) : IsWallWayClear(From.Place, To.Place, From.Normal);
}

// -----------------------------------------------------------------------------
// From places to a plan, for both ways to look for them.
// -----------------------------------------------------------------------------

void UEnemyTraversalComponent::TurnCrawl(FEnemyTraversalPlan& OutPlan, FEnemyCrawlState& State, const FVector& NewHeading) const
{
	using namespace EnemySurface;
	const FVector Axis = State.At.bCeiling ? FVector::UpVector : State.At.Normal;
	const float Angle = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(FVector::DotProduct(Axis, FVector::CrossProduct(State.Heading, NewHeading))), static_cast<float>(FVector::DotProduct(State.Heading, NewHeading))));
	if (FMath::Abs(Angle) < 2.f) { return; }
	// In halves: half a turn has no shortest way.
	const int32 Steps = FMath::Abs(Angle) > 100.f ? 2 : 1;
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		const FVector Next = State.Heading.RotateAngleAxis(Angle / Steps, Axis);
		FEnemyTraversalSegment& Piece = Add(OutPlan, State.At.Place, State.At.Place, HalfTurnTime * FMath::Max(FMath::Abs(Angle) / Steps / 90.f, 0.3f), MakeFrame(State.Heading, State.At.Normal), MakeFrame(Next, State.At.Normal), State.Yaw);
		Piece.bEaseIn = Step == 0;
		Piece.bEaseOut = Step == Steps - 1;
		Piece.bOnCeiling = State.At.bCeiling;
		if (State.At.bCeiling)
		{
			State.Yaw += Angle / Steps;
			Piece.EndYaw = State.Yaw;
		}
		else { Piece.Surface = State.At.Surface; }
		State.Heading = Next;
	}
}

void UEnemyTraversalComponent::AddCrawl(FEnemyTraversalPlan& OutPlan, FEnemyCrawlState& State, const FEnemySurfacePoint& To, float LongestLeg) const
{
	using namespace EnemySurface;
	const FEnemySurfacePoint From = State.At;
	const FEnemyTraversalSettings& Settings = GetSettings();
	const FVector Up = FVector::UpVector;
	if (From.bCeiling != To.bCeiling)
	{
		// Head first round the corner.
		const FVector Out = From.bCeiling ? To.Normal : From.Normal;
		TurnCrawl(OutPlan, State, From.bCeiling ? -Out : Up);
		const FVector After = From.bCeiling ? -Up : Out;
		const float Reach = ReachAhead - Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius() - SurfaceGap;
		FEnemyTraversalSegment& Corner = Add(OutPlan, From.Place, To.Place, CeilingCornerTime * FMath::Max(1.f, static_cast<float>(FMath::Abs(FVector::DotProduct(To.Place - From.Place, Out))) / Reach),
			MakeFrame(State.Heading, From.Normal), MakeFrame(After, To.Normal), State.Yaw);
		Corner.Surface = From.bCeiling ? To.Surface : From.Surface;
		if (!From.bCeiling) { Corner.EndYaw = State.Yaw = State.Yaw + 180.f; }
		State.Heading = After;
	}
	else if (const FVector Delta = To.Place - From.Place; Delta.Size() > 1.f)
	{
		const FVector Along = From.bCeiling ? Delta.GetSafeNormal2D() : FVector::VectorPlaneProject(Delta, From.Normal).GetSafeNormal();
		if (!Along.IsNearlyZero()) { TurnCrawl(OutPlan, State, Along); }
		const int32 Pieces = LongestLeg > 0.f ? FMath::Max(1, FMath::CeilToInt(Delta.Size() / LongestLeg)) : 1;
		const FQuat Frame = MakeFrame(State.Heading, From.Normal);
		for (int32 Index = 0; Index < Pieces; ++Index)
		{
			FEnemyTraversalSegment& Leg = Add(OutPlan, From.Place + Delta * Index / Pieces, From.Place + Delta * (Index + 1) / Pieces, Delta.Size() / Pieces / (From.bCeiling ? Settings.CeilingSpeed : Settings.ClimbSpeed), Frame, Frame, State.Yaw);
			Leg.bOnCeiling = From.bCeiling;
			if (!From.bCeiling) { Leg.Surface = From.Surface; }
		}
	}
	State.At = To;
}

void UEnemyTraversalComponent::AddHold(FEnemyTraversalPlan& OutPlan, const FEnemyCrawlState& State, float HoldTime) const
{
	const FQuat Frame = EnemySurface::MakeFrame(State.Heading, State.At.Normal);
	FEnemyTraversalSegment& Hold = EnemySurface::Add(OutPlan, State.At.Place, State.At.Place, HoldTime, Frame, Frame, State.Yaw);
	Hold.bOnCeiling = Hold.bHolds = true;
}

// -----------------------------------------------------------------------------
// The search.
// -----------------------------------------------------------------------------

const TCHAR* UEnemyTraversalComponent::AddWalk(const FEnemyWallSpot& Spot, const FVector& Start, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	if (FVector::Dist2D(Start, Spot.Foot) <= WallSearchDistance && !AddMount(Spot, Start, OutPlan)) { return nullptr; }
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* Data = Navigation ? Navigation->GetDefaultNavDataInstance() : nullptr;
	const float Half = GetStandingHalfHeight();
	const FVector Up = FVector::UpVector;
	// A step away from the wall, where the NavMesh begins.
	FNavLocation Before;
	if (!Data || !Navigation->ProjectPointToNavigation(FVector(Spot.Foot.X, Spot.Foot.Y, Spot.FloorZ) + Spot.Out * 40.f, Before, FVector(60.0, 60.0, 60.0))) { return TEXT("no way to the wall"); }
	const FPathFindingResult Found = Navigation->FindPathSync(FPathFindingQuery(Enemy, *Data, Start - Up * (Half + FeetClearance), Before.Location));
	if (!Found.IsSuccessful() || Found.IsPartial() || Found.Path->GetPathPoints().Num() < 2 || Found.Path->GetLength() > FreeLongestWalk) { return TEXT("no way to the wall"); }

	const UEnemyMovementComponent* Movement = GetMovement();
	const TArray<FNavPathPoint>& Points = Found.Path->GetPathPoints();
	// Ladders, doors and jumps are not for this.
	for (const FNavPathPoint& Point : Points) { if (FNavMeshNodeFlags(Point.Flags).IsNavLink()) { return TEXT("no way to the wall"); } }
	FEnemyTraversalPlan Walk;
	FVector Place;
	float Yaw = 0.f;
	const auto WalkAlong = [&](float Wider)
	{
		Walk.Segments.Reset();
		Place = Start;
		Yaw = Enemy->GetActorRotation().Yaw;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			FVector Point = Points[Index].Location;
			if (Index + 1 < Points.Num())
			{
				// The path touches the corners of the furniture, on the inside of the bend.
				const FVector Inside = (Points[Index - 1].Location - Point).GetSafeNormal2D() + (Points[Index + 1].Location - Point).GetSafeNormal2D();
				Point -= Inside.GetSafeNormal2D() * Wider;
			}
			FVector Floor;
			if (!Movement->FindFloorAt(Point, 40.f, nullptr, Floor)) { return false; }
			// The highest of a few steps: the floor of the map has small edges.
			bool bClear = false;
			for (const float Lift : { 0.f, 6.f, 14.f, 24.f })
			{
				const FVector Next = Floor + Up * (Half + FeetClearance + Lift);
				const FVector Way = Next - Place;
				if (Way.Size2D() < 5.f) { bClear = true; break; }
				if (!Movement->IsWayClear(Place, Next, nullptr, true, Half)) { continue; }
				const float NewYaw = Yaw + FRotator::NormalizeAxis(Way.Rotation().Yaw - Yaw);
				const FQuat Frame = MakeFrame(Way.GetSafeNormal2D(), Up);
				FEnemyTraversalSegment& Leg = Add(Walk, Place, Next, Way.Size() / FreeWalkSpeed, Frame, Frame, NewYaw, 0.f, 0.f);
				Leg.bSmallBody = false;
				Leg.Margin = -1.f;
				Leg.StartYaw = Yaw;
				Yaw = NewYaw;
				Place = Next;
				bClear = true;
				break;
			}
			if (!bClear) { return false; }
		}
		return true;
	};
	if (!WalkAlong(0.f) && !WalkAlong(20.f) && !WalkAlong(40.f)) { return TEXT("something is on the way to the wall"); }
	if (const TCHAR* Problem = AddMount(Spot, Place, OutPlan)) { return Problem; }
	if (Walk.Segments.IsEmpty()) { return nullptr; }
	FEnemyTraversalSegment& Turning = OutPlan.Segments[0];
	Turning.StartYaw = Turning.EndYaw - FRotator::NormalizeAxis(Turning.EndYaw - Yaw);
	Walk.Segments.Append(OutPlan.Segments);
	OutPlan.Segments = MoveTemp(Walk.Segments);
	return nullptr;
}

bool UEnemyTraversalComponent::FindCrawl(FEnemySurfaceGraph& Graph, TConstArrayView<TPair<int32, float>> Starts, TFunctionRef<bool(const FEnemySurfaceNode&)> IsGoal, const FVector& Goal, bool bOverCeiling, TArray<int32>& OutNodes) const
{
	const FEnemyTraversalSettings& Settings = GetSettings();
	const float Now = GetWorld()->GetTimeSeconds();
	const float Fastest = FMath::Max(Settings.ClimbSpeed, Settings.CeilingSpeed);
	FVector Eyes, Look;
	const bool bAvoidSight = Enemy->GetStateMachineComponent() && Enemy->GetStateMachineComponent()->GetSightToAvoid(Eyes, Look);
	struct FEntry { float Total; int32 Node; bool operator<(const FEntry& Other) const { return Total < Other.Total; } };
	TArray<FEntry> Open;
	TArray<float> Costs;
	TArray<int32> Parents;
	// Every place counts twice: the second time after it was on the ceiling.
	const int32 Count = Graph.Nodes.Num();
	TBitArray<> Closed(false, Count * 2);
	Costs.Init(BIG_NUMBER, Count * 2);
	Parents.Init(INDEX_NONE, Count * 2);
	const auto Left = [&](int32 Index) { return FMath::Max(0.f, static_cast<float>(FVector::Dist(Graph.Nodes[Index % Count].Place, Goal)) - FreeLandingReach) / Fastest; };
	for (const TPair<int32, float>& Start : Starts)
	{
		const int32 Index = Start.Key + (!bOverCeiling || Graph.Nodes[Start.Key].bCeiling ? Count : 0);
		if (Start.Value >= Costs[Index]) { continue; }
		Costs[Index] = Start.Value;
		Open.HeapPush({ Start.Value + Left(Index), Index });
	}
	while (!Open.IsEmpty())
	{
		FEntry Entry;
		Open.HeapPop(Entry, EAllowShrinking::No);
		if (Closed[Entry.Node]) { continue; }
		Closed[Entry.Node] = true;
		const FEnemySurfaceNode& Node = Graph.Nodes[Entry.Node % Count];
		if (Entry.Node >= Count && IsGoal(Node))
		{
			OutNodes.Reset();
			for (int32 Index = Entry.Node; Index != INDEX_NONE; Index = Parents[Index]) { OutNodes.Add(Index % Count); }
			Algo::Reverse(OutNodes);
			return true;
		}
		const int32 Parent = Parents[Entry.Node];
		const FVector Heading = Parent != INDEX_NONE ? (Node.Place - Graph.Nodes[Parent % Count].Place).GetSafeNormal() : FVector::ZeroVector;
		for (const FEnemySurfaceLink& Link : Node.Links)
		{
			const FEnemySurfaceNode& Next = Graph.Nodes[Link.To];
			const int32 To = Link.To + (Entry.Node >= Count || Next.bCeiling ? Count : 0);
			if (Closed[To] || !Next.bUsed || Link.BlockedUntil > Now) { continue; }
			const FVector Delta = Next.Place - Node.Place;
			// Other surfaces and bends take time.
			float Cost = Link.bCorner ? 1.f : Delta.Size() / (Node.bCeiling ? Settings.CeilingSpeed : Settings.ClimbSpeed);
			if (!Heading.IsZero() && !Link.bCorner) { Cost += 0.3f * (1.f - static_cast<float>(FVector::DotProduct(Heading, Delta.GetSafeNormal()))); }
			if (bAvoidSight && FVector::DotProduct((Next.Place - Eyes).GetSafeNormal(), Look) > 0.64) { Cost *= FreeSightCost; }
			if (Costs[Entry.Node] + Cost >= Costs[To]) { continue; }
			Costs[To] = Costs[Entry.Node] + Cost;
			Parents[To] = Entry.Node;
			Open.HeapPush({ Costs[To] + Left(To), To });
		}
	}
	return false;
}

bool UEnemyTraversalComponent::SmoothCrawl(FEnemySurfaceGraph& Graph, TConstArrayView<int32> Nodes, const FEnemySurfacePoint* First, const FEnemySurfacePoint* Last, TArray<FEnemySurfacePoint>& OutPoints) const
{
	TArray<FEnemySurfacePoint> Raw;
	if (First) { Raw.Add(*First); }
	for (const int32 Index : Nodes) { const FEnemySurfaceNode& Node = Graph.Nodes[Index]; Raw.Add({ Node.Place, Node.Normal, Node.bCeiling, Node.Surface }); }
	if (Last) { Raw.Add(*Last); }
	const int32 Offset = First ? 1 : 0;
	OutPoints.Reset();
	OutPoints.Add(Raw[0]);
	for (int32 At = 0; At < Raw.Num() - 1;)
	{
		// As far as it goes straight on the same surface.
		int32 End = At + 1;
		while (End + 1 < Raw.Num() && Raw[End + 1].bCeiling == Raw[At].bCeiling && Raw[End].bCeiling == Raw[At].bCeiling) { ++End; }
		for (; End > At + 1; --End) { if (IsCrawlClear(Raw[At], Raw[End])) { break; } }
		if (End == At + 1 && !IsCrawlClear(Raw[At], Raw[End]))
		{
			// Not there when the graph was made.
			const int32 A = At - Offset, B = End - Offset;
			if (!Nodes.IsValidIndex(A) || !Nodes.IsValidIndex(B)) { return false; }
			const float Until = GetWorld()->GetTimeSeconds() + GetSettings().FailureCooldown;
			// What is there is rarely in the way of one link only.
			const auto MakePoint = [&](int32 Index) { const FEnemySurfaceNode& Node = Graph.Nodes[Index]; return FEnemySurfacePoint{ Node.Place, Node.Normal, Node.bCeiling, Node.Surface }; };
			for (const int32 From : { Nodes[A], Nodes[B] })
			{
				for (FEnemySurfaceLink& Link : Graph.Nodes[From].Links)
				{
					if (Link.BlockedUntil > GetWorld()->GetTimeSeconds() || IsCrawlClear(MakePoint(From), MakePoint(Link.To))) { continue; }
					Link.BlockedUntil = Until;
					for (FEnemySurfaceLink& Back : Graph.Nodes[Link.To].Links) { if (Back.To == From) { Back.BlockedUntil = Until; } }
				}
			}
			// This part of the room is not as it was.
			FBox Changed(ForceInit);
			Changed += Raw[At].Place;
			Changed += Raw[End].Place;
			if (UEnemySurfaceGraphSubsystem* Surfaces = GetWorld()->GetSubsystem<UEnemySurfaceGraphSubsystem>()) { Surfaces->NotifyChanged(Changed); }
			return false;
		}
		OutPoints.Add(Raw[End]);
		At = End;
	}
	return true;
}

const TCHAR* UEnemyTraversalComponent::MakeFreePlan(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom, FEnemyTraversalPlan& OutPlan) const
{
	using namespace EnemySurface;
	FEnemySurfaceGraph* Graph = RequestSurfaceGraph();
	if (!Graph) { return TEXT("not in a room"); }
	if (!Graph->bReady) { return TEXT("the surfaces of the room are not ready"); }
	const FEnemyTraversalSettings& Settings = GetSettings();
	const FVector Up = FVector::UpVector;
	const FVector Start = Enemy->GetActorLocation() + Up * FeetClearance;
	const float FloorZ = Enemy->GetNavAgentLocation().Z;
	const bool bComesBack = HoldTime > 0.f;
	const auto IsHeightGood = [&](const FEnemySurfaceNode& Node) { return !Node.bCeiling || (Node.CeilingZ - FloorZ >= Settings.CeilingMinHeight - 3.f && Node.CeilingZ - FloorZ <= Settings.CeilingMaxHeight + 3.f); };

	TArray<TPair<int32, float>> Starts;
	for (int32 Index = 0; Index < Graph->Nodes.Num(); ++Index)
	{
		const FEnemySurfaceNode& Node = Graph->Nodes[Index];
		if (Node.bUsed && Node.bMount && (!bComesBack || Node.bDismount) && FMath::Abs(Node.FloorZ - FloorZ) < 30.f && FVector::Dist2D(Node.Foot, Start) <= FreeWalkReach) { Starts.Emplace(Index, FVector::Dist2D(Node.Foot, Start) / FreeWalkSpeed + FreeMountTime); }
	}
	if (Starts.IsEmpty()) { return TEXT("no wall there"); }

	TSet<int32> BadEnds;
	const TCHAR* Problem = TEXT("no way over the surfaces");
	for (int32 Search = 0; Search < FreeMostSearches; ++Search)
	{
		TArray<int32> Nodes;
		const auto IsGoal = [&](const FEnemySurfaceNode& Node)
		{
			if (BadEnds.Contains(UE_PTRDIFF_TO_INT32(&Node - Graph->Nodes.GetData()))) { return false; }
			if (bComesBack) { return Node.bCeiling && IsHeightGood(Node) && FVector::Dist2D(Node.Place, Goal) <= FreeHoldReach; }
			return Node.bDismount && FMath::Abs(Node.FloorZ - Goal.Z) < 60.f && FVector::Dist2D(Node.Foot, Goal) <= FreeLandingReach && (!KeepAwayFrom || FVector::Dist2D(Node.Foot + Node.Normal * 126.f, *KeepAwayFrom) >= 200.f);
		};
		if (!FindCrawl(*Graph, Starts, IsGoal, FVector(Goal.X, Goal.Y, Start.Z), true, Nodes)) { return Problem; }
		const FEnemySurfaceNode& First = Graph->Nodes[Nodes[0]];
		const FEnemySurfaceNode& Last = Graph->Nodes[Nodes.Last()];
		for (const int32 Index : Nodes) { if (!IsHeightGood(Graph->Nodes[Index])) { return TEXT("ceiling too high or too low"); } }
		FEnemyTraversalPlan Whole;
		if (const TCHAR* Text = AddWalk(MakeSpot(First), Start, Whole))
		{
			Problem = Text;
			Starts.RemoveAll([&](const TPair<int32, float>& Entry) { return Entry.Key == Nodes[0]; });
			if (Starts.IsEmpty()) { return Problem; }
			continue;
		}
		// Right above the goal, if that works.
		const FEnemySurfacePoint Above{ FVector(Goal.X, Goal.Y, Last.Place.Z), FVector::DownVector, true, Last.Surface };
		const FEnemySurfacePoint* End = bComesBack && IsCeilingWayClear(Last.Place, Above.Place) ? &Above : nullptr;
		TArray<FEnemySurfacePoint> Points;
		if (!SmoothCrawl(*Graph, Nodes, nullptr, End, Points))
		{
			Problem = TEXT("something is in the way");
			continue;
		}

		FEnemyCrawlState State;
		State.At = Points[0];
		State.At.Place = Whole.Segments.Last().End;
		State.Heading = Up;
		State.Yaw = (-First.Normal).Rotation().Yaw;
		// The node itself is within a few centimetres.
		for (int32 Index = 1; Index < Points.Num(); ++Index) { AddCrawl(Whole, State, Points[Index], FreeLongestPiece); }
		if (bComesBack)
		{
			AddHold(Whole, State, HoldTime);
			for (int32 Index = Points.Num() - 2; Index >= 0; --Index) { AddCrawl(Whole, State, Points[Index], FreeLongestPiece); }
		}
		TurnCrawl(Whole, State, -Up);
		const int32 LastNode = bComesBack ? Nodes[0] : Nodes.Last();
		const int32 Before = Whole.Segments.Num();
		const TCHAR* Text = AddDismount(MakeSpot(Graph->Nodes[LastNode]), State.At.Place, Whole);
		for (int32 Index = Before; Index < Whole.Segments.Num() && !Text; ++Index) { if (!IsSegmentClear(Whole.Segments[Index], true)) { Text = TEXT("something is in front of the wall"); } }
		if (Text)
		{
			Problem = Text;
			if (bComesBack) { Starts.RemoveAll([&](const TPair<int32, float>& Entry) { return Entry.Key == LastNode; }); }
			else { BadEnds.Add(LastNode); }
			if (Starts.IsEmpty()) { return Problem; }
			continue;
		}
		Whole.Type = EEnemyTraversalType::Surface;
		Whole.bCeiling = true;
		Whole.Surface = First.Surface;
		Whole.Support = First.Surface.IsValid() ? First.Surface->GetOwner() : nullptr;
		OutPlan = MoveTemp(Whole);
		return nullptr;
	}
	return Problem;
}

bool UEnemyTraversalComponent::RedirectCeiling(const FVector& Goal, float HoldTime)
{
	FEnemySurfaceGraph* Graph = IsOnCeiling() && !IsHoldingStill() ? RequestSurfaceGraph() : nullptr;
	if (!Graph || !Graph->bReady) { return false; }
	// Goes on to the end of this piece, then the new way.
	const FEnemyTraversalSegment& Now = Plan.Segments[SegmentIndex];
	FEnemyCrawlState State;
	State.At = { Now.End, FVector::DownVector, true, Now.Surface };
	State.Heading = Now.EndFrame.GetForwardVector().GetSafeNormal2D();
	State.Yaw = Now.EndYaw;

	TArray<TPair<int32, float>> Starts;
	for (int32 Index = 0; Index < Graph->Nodes.Num(); ++Index)
	{
		const FEnemySurfaceNode& Node = Graph->Nodes[Index];
		const float Distance = FVector::Dist(Node.Place, State.At.Place);
		if (Node.bUsed && Node.bCeiling && Distance <= Graph->Spacing * 1.5f && IsCeilingWayClear(State.At.Place, Node.Place)) { Starts.Emplace(Index, Distance / GetSettings().CeilingSpeed); }
	}
	for (int32 Search = 0; Search < FreeMostSearches && !Starts.IsEmpty(); ++Search)
	{
		TArray<int32> Nodes;
		if (!FindCrawl(*Graph, Starts, [&](const FEnemySurfaceNode& Node) { return Node.bCeiling && FVector::Dist2D(Node.Place, Goal) <= FreeHoldReach; }, FVector(Goal.X, Goal.Y, State.At.Place.Z), false, Nodes)) { return false; }
		// Down a wall and up again is no way to follow somebody.
		if (Nodes.ContainsByPredicate([&](int32 Index) { return !Graph->Nodes[Index].bCeiling; })) { return false; }
		const FEnemySurfaceNode& Last = Graph->Nodes[Nodes.Last()];
		const FEnemySurfacePoint Above{ FVector(Goal.X, Goal.Y, Last.Place.Z), FVector::DownVector, true, Last.Surface };
		TArray<FEnemySurfacePoint> Points;
		if (!SmoothCrawl(*Graph, Nodes, &State.At, IsCeilingWayClear(Last.Place, Above.Place) ? &Above : nullptr, Points)) { continue; }
		FEnemyTraversalPlan Rest;
		for (int32 Index = 1; Index < Points.Num(); ++Index) { AddCrawl(Rest, State, Points[Index], FreeLongestPiece); }
		AddHold(Rest, State, HoldTime);
		Plan.Segments.SetNum(SegmentIndex + 1);
		Plan.Segments.Append(Rest.Segments);
		return true;
	}
	return false;
}
