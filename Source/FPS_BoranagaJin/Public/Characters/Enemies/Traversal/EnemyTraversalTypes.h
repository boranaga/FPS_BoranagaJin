#pragma once

// Special ways to move of an Enemy: ladders, later walls, ceilings and vents (Docs/EnemyTraversal_Design.md).

#include "CoreMinimal.h"
#include "EnemyTraversalTypes.generated.h"

class UPrimitiveComponent;

enum class EEnemyTraversalType : uint8 { None, Ladder, Mantle, Jump, Surface, Crawl };

/** What the Enemy does when the player it chases is on a ladder. */
UENUM(BlueprintType)
enum class EEnemyLadderPursuit : uint8
{
	/** Attacks what it can reach from the floor and climbs after the player has got off. */
	WaitForPlayer,
	/** Climbs behind the player and attacks the feet. */
	FollowAndAttack
};

/** How ways over walls and ceilings are found. */
UENUM(BlueprintType)
enum class EEnemySurfacePathMode : uint8
{
	/** One straight way, looked for when it is needed. */
	Planned,
	/** Crawls freely over a graph of the surfaces of the room. */
	FreeCrawl
};

/** Why the Enemy let go. */
enum class EEnemyTraversalEnd : uint8
{
	None,
	Arrived,
	/** Steps off on purpose, close to the floor. */
	LetGo,
	/** Something stood in the way for too long. */
	Blocked,
	/** The ladder broke or is gone. */
	SupportLost,
	/** Too much damage in a short time. */
	Damage,
	/** Blast or decompression. */
	Pushed,
	/** Flash, gas or fire. */
	Startled
};

/** One piece of the way. The body moves from Start to End in Duration. */
struct FEnemyTraversalSegment
{
	/** Middle of the capsule. */
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	/** Out of the surface: up on a floor, away from the wall on a ladder. */
	FVector SurfaceNormal = FVector::UpVector;
	float Duration = 1.f;
	float StartYaw = 0.f;
	float EndYaw = 0.f;
	/** Ladder: the rung the hands belong to, and a step of one rung up or down from it. 0: a plain move. */
	int32 Rung = 0;
	int32 RungStep = 0;
	/** The body rests on Rung at Start, so it can turn round there. */
	bool bStartsOnRung = false;
	/** Hold of the hands and feet at Start and End. */
	float StartGrip = 1.f;
	float EndGrip = 1.f;
	/** A free arc from Start to End instead of a straight line. */
	bool bBallistic = false;
	/** The feet hit the floor at End. */
	bool bLands = false;
	/** Before and after a jump: goes down into the knees and up again. */
	bool bCrouches = false;

	/** Walls: the capsule is only a ball round the middle, the mesh is turned to the surface. */
	bool bSmallBody = false;
	/** The way is searched with a body that is this much bigger (cm). */
	float Margin = -1.f;
	/** Of the mesh. X: ahead, Z: out of the surface. */
	FQuat StartFrame = FQuat::Identity;
	FQuat EndFrame = FQuat::Identity;
	/** 0: stands upright, 1: crawls on hands and feet. */
	float StartCrawl = 0.f;
	float EndCrawl = 0.f;
	/** Starts from a stand or comes to one. */
	bool bEaseIn = false;
	bool bEaseOut = false;
	/** In a duct: no room to fall or to stand. */
	bool bInside = false;
	/** Knocks off the grate of the opening it comes to. */
	bool bOpensCover = false;
	/** Hangs on whatever ceiling is there, not on Surface. */
	bool bOnCeiling = false;
	/** Waits here until the time is over or EndHold is called. */
	bool bHolds = false;
	/** What it holds on to. Not set: Surface of the plan. */
	TWeakObjectPtr<UPrimitiveComponent> Surface;

	static constexpr float Gravity = 980.f;
	FVector GetPlace(float Alpha) const;
	/** Even speed, except where it eases. */
	float GetSurfaceAlpha(float Progress) const;
};

/** A place on a wall or a ceiling. */
struct FEnemySurfacePoint
{
	FVector Place = FVector::ZeroVector;
	/** Out of the surface. */
	FVector Normal = FVector::UpVector;
	bool bCeiling = false;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
};

/** Where the crawling body is while a plan is made, and which way it looks. */
struct FEnemyCrawlState
{
	FEnemySurfacePoint At;
	FVector Heading = FVector::UpVector;
	/** Of the capsule. */
	float Yaw = 0.f;
};

/** The whole way. Every kind of traversal is turned into this, so moving, stopping and falling exist only once. */
struct FEnemyTraversalPlan
{
	EEnemyTraversalType Type = EEnemyTraversalType::None;
	TArray<FEnemyTraversalSegment> Segments;
	/** Falls when it breaks or disappears. */
	TWeakObjectPtr<AActor> Support;
	/** Feet at the end. */
	FVector ExitLocation = FVector::ZeroVector;
	bool bUp = true;
	/** Mantle: the hands go to the upper edge of the wall. */
	bool bHasEdge = false;
	FVector Edge = FVector::ZeroVector;
	/** Surface: what it holds on to. */
	TWeakObjectPtr<UPrimitiveComponent> Surface;
	/** Leads along a ceiling. */
	bool bCeiling = false;

	bool IsValid() const { return Type != EEnemyTraversalType::None && Segments.Num() > 0; }
};
