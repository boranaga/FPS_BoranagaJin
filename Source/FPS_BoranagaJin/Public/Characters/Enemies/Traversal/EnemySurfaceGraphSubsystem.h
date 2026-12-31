#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "EnemySurfaceGraphSubsystem.generated.h"

class UEnemyTraversalComponent;
class UPrimitiveComponent;

/** From one place on a surface to another one. */
struct FEnemySurfaceLink
{
	int32 To = INDEX_NONE;
	/** Between a wall and the ceiling. */
	bool bCorner = false;
	/** Something was found in the way: not used until then. */
	float BlockedUntil = -BIG_NUMBER;
};

/** A place where the small body of an Enemy fits on a wall or a ceiling. */
struct FEnemySurfaceNode
{
	FVector Place = FVector::ZeroVector;
	/** Out of the surface. */
	FVector Normal = FVector::UpVector;
	bool bCeiling = false;
	/** false: something changed there. */
	bool bUsed = true;
	/** Low on a wall: an Enemy can take hold here, or come down to the floor. */
	bool bMount = false;
	bool bDismount = false;
	/** The middle of a body that stands at the wall, and the floor there. Only for those two. */
	FVector Foot = FVector::ZeroVector;
	float FloorZ = 0.f;
	/** Of a ceiling: its height. */
	float CeilingZ = 0.f;
	TWeakObjectPtr<UPrimitiveComponent> Surface;
	TArray<FEnemySurfaceLink> Links;
};

/** Walls and ceiling of one room, for one size of body. */
struct FEnemySurfaceGraph
{
	FName Room;
	FBox Bounds = FBox(ForceInit);
	float Radius = 0.f;
	float HalfHeight = 0.f;
	float FloorZ = 0.f;
	float Spacing = 100.f;
	float MaxHeight = 600.f;
	TArray<FEnemySurfaceNode> Nodes;
	/** Still to look at. */
	TArray<FVector2D> Points;
	int32 NextPart = 0;
	/** Complete once. Later repairs do not take that back. */
	bool bReady = false;
	/** Whose body is used to look for room. */
	TWeakObjectPtr<UEnemyTraversalComponent> Prober;

	/** For the measurements. */
	double WorkTime = 0.0;
	double LongestStep = 0.0;
	int32 Frames = 0;
};

/**
 * Where Enemies can crawl on walls and ceilings (Docs/EnemyTraversal_Design.md 5.6, 18). Only for EEnemySurfacePathMode::FreeCrawl.
 *
 * A room is looked at when the first Enemy asks for it, a little in every frame. All Enemies of the same size share the result.
 */
UCLASS()
class FPS_BORANAGAJIN_API UEnemySurfaceGraphSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The graph of the room the Enemy is in, begun if there is none. nullptr: not in a room. */
	FEnemySurfaceGraph* RequestGraph(UEnemyTraversalComponent& Mover);
	/** Something broke or appeared: looks at this part again a moment later. */
	void NotifyChanged(const FBox& Box);
	/** Tests and measurements: works until nothing is left. */
	void FinishAll();
	bool IsWorking() const;
	const TArray<TUniquePtr<FEnemySurfaceGraph>>& GetGraphs() const { return Graphs; }

	/** The most time for all rooms together in one frame (s). */
	static constexpr double TimePerFrame = 0.0005;

private:
	/** The next small piece. false: nothing left or nobody to ask. */
	bool Step(FEnemySurfaceGraph& Graph);
	void ProbeCeiling(FEnemySurfaceGraph& Graph, const FVector2D& Point, const UEnemyTraversalComponent& Mover) const;
	void ProbeWall(FEnemySurfaceGraph& Graph, const FVector2D& Point, const FVector& Way, float Height, const UEnemyTraversalComponent& Mover) const;
	void ProbeCorner(FEnemySurfaceGraph& Graph, int32 WallNode, const UEnemyTraversalComponent& Mover) const;
	/** Links it to its neighbours. */
	int32 AddNode(FEnemySurfaceGraph& Graph, FEnemySurfaceNode&& Node, const UEnemyTraversalComponent& Mover) const;
	void AddPoints(FEnemySurfaceGraph& Graph, const FBox& Box) const;
	void Repair(const FBox& Box);
	void DrawDebug() const;

	TArray<TUniquePtr<FEnemySurfaceGraph>> Graphs;
	TArray<TPair<FBox, float>> Changes;
};
