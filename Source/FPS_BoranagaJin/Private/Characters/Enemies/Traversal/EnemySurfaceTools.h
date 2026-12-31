#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Traversal/EnemyTraversalTypes.h"
#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"
#include "Objects/DestructibleLight.h"

/** Sizes and times of a body on walls and ceilings, shared by EnemySurfacePlan.cpp and EnemyCeilingPlan.cpp. */
namespace EnemySurface
{
	/** Between the ball round the middle of the body and the surface. */
	inline constexpr float SurfaceGap = 4.f;
	inline constexpr float FeetClearance = 3.f;
	inline constexpr float WallSearchDistance = 600.f;
	/** From the middle of the body to the fingers that reach ahead. */
	inline constexpr float ReachAhead = 105.f;
	/** A groove in the surface may be this deep. */
	inline constexpr float HandDepth = 28.f;
	inline constexpr float HalfTurnTime = 0.55f;
	/** From the wall to the ceiling and back. */
	inline constexpr float CeilingCornerTime = 0.8f;
	/** Pipes and lamps: the body may hang this much lower. The hands still reach the ceiling. */
	inline constexpr float CeilingDrops[] = { 0.f, 14.f, 26.f };

	inline FQuat MakeFrame(const FVector& Ahead, const FVector& Out) { return FRotationMatrix::MakeFromXZ(Ahead, Out).ToQuat(); }

	/** Only what neither moves nor breaks. */
	inline bool IsGoodSurface(const UPrimitiveComponent* Component)
	{
		return Component && Component->Mobility != EComponentMobility::Movable && !Component->IsSimulatingPhysics() && !Cast<APawn>(Component->GetOwner());
	}

	/** Also the ceiling panels that belong to a lamp: they never move, and the body falls when one breaks. */
	inline bool IsGoodCeiling(const UPrimitiveComponent* Component)
	{
		return IsGoodSurface(Component) || (Component && Cast<ADestructibleLight>(Component->GetOwner()) && !Component->IsSimulatingPhysics() && FMath::Min(Component->Bounds.BoxExtent.X, Component->Bounds.BoxExtent.Y) >= 60.0);
	}

	/** One more piece of the way, with the small body. */
	inline FEnemyTraversalSegment& Add(FEnemyTraversalPlan& Plan, const FVector& From, const FVector& To, float Duration, const FQuat& FrameFrom, const FQuat& FrameTo, float Yaw, float CrawlFrom = 1.f, float CrawlTo = 1.f)
	{
		FEnemyTraversalSegment& Segment = Plan.Segments.AddDefaulted_GetRef();
		Segment.Start = From;
		Segment.End = To;
		Segment.SurfaceNormal = FrameTo.GetUpVector();
		Segment.Duration = FMath::Max(Duration, 0.05f);
		Segment.StartYaw = Segment.EndYaw = Yaw;
		Segment.StartGrip = Segment.EndGrip = 0.f;
		Segment.StartFrame = FrameFrom;
		Segment.EndFrame = FrameTo;
		Segment.StartCrawl = CrawlFrom;
		Segment.EndCrawl = CrawlTo;
		Segment.bSmallBody = true;
		Segment.Margin = 1.f;
		return Segment;
	}
}

/** A place on a wall to climb, found by UEnemyTraversalComponent::FindWall. */
struct FEnemyWallSpot
{
	/** Beside the wall, at the height of the middle of a standing body. */
	FVector Foot = FVector::ZeroVector;
	/** Away from the wall. */
	FVector Out = FVector::ForwardVector;
	float FloorZ = 0.f;
	/** Above Foot: how far there is room for the ball and an even wall, how far for the whole body, and the ceiling (0: none). */
	float Free = 0.f;
	float Climb = 0.f;
	float Ceiling = 0.f;
	bool bGoodCeiling = false;
	/** Leaves the wall this much lower and reaches the ceiling this much farther out: beams and slopes in the corner. */
	float Cut = 0.f;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
};
