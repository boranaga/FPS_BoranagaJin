#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Traversal/EnemyTraversalTypes.h"
#include "Characters/Player/LadderClimbState.h"
#include "Components/ActorComponent.h"
#include "EnemyTraversalComponent.generated.h"

class ADestructibleLadder;
class AEnemyBase;
class AEnemyCrawlPassage;
class AEnemyTraversalLink;
class UEnemyMovementComponent;
struct FEnemySurfaceGraph;
struct FEnemySurfaceNode;
struct FEnemyWallSpot;
struct FEnemyTraversalSettings;
struct FPlayerLadderSettings;

/** The body while it climbs over something or jumps, for the animation. */
struct FEnemyLinkPose
{
	/** Hands on the upper edge of a wall: 0..1. */
	float EdgeWeight = 0.f;
	FVector Edge = FVector::ZeroVector;
	float Yaw = 0.f;
	/** The left foot on that edge: 0..1. */
	float StepWeight = 0.f;
	/** The hips go down this far (cm). */
	float Squat = 0.f;
	bool bInAir = false;
};

/** The body on a wall, for the animation. The mesh itself is turned by the component. */
struct FEnemySurfacePose
{
	/** 0: upright, 1: on hands and feet. */
	float Crawl = 0.f;
};

/** Hands and feet on a ladder, for the animation. */
struct FEnemyLadderPose
{
	bool bActive = false;
	/** Hands and feet are on their way to the ladder or off it: 0..1. */
	float Weight = 0.f;
	FLadderClimbState Climb;
	FLadderGeometry Geometry;
	FTransform Ladder = FTransform::Identity;
};

/**
 * Leads the body of an Enemy along a plan: starts, stops, falls (Docs/EnemyTraversal_Design.md 4.2).
 *
 * It does not decide where to go: UEnemyStateMachineComponent pauses its state, asks for the way and goes on afterwards
 * (EnemyStateMachineComponent_Traversal.cpp). UEnemyMovementComponent calls MoveBody.
 */
UCLASS()
class FPS_BORANAGAJIN_API UEnemyTraversalComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyTraversalComponent();
	virtual void OnRegister() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	/** Only after a wall: turns the mesh upright again and gives the body its height back. */
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** On the way or falling: the Enemy cannot walk now. */
	bool IsHanging() const { return bMoving || bFalling; }
	bool IsMoving() const { return bMoving; }
	bool IsFalling() const { return bFalling; }
	bool IsGoingUp() const { return Plan.bUp; }
	const FEnemyTraversalPlan& GetPlan() const { return Plan; }
	ADestructibleLadder* GetLadder() const;
	/** Of the last traversal. */
	EEnemyTraversalEnd GetLastEnd() const { return LastEnd; }

	/** Path following has reached the link of a ladder or an AEnemyTraversalLink. bUp: from its start to its end. Taken once by the state machine. */
	void RequestWay(AActor* Way, bool bUp);
	void ClearRequest() { RequestedWay.Reset(); }
	AActor* TakeRequest(bool& bOutUp);

	bool StartLadder(ADestructibleLadder* Ladder, bool bUp, float Speed);
	/** Over a wall or a gap. */
	bool StartLink(AEnemyTraversalLink* Link, bool bForward);
	// ---- Walls (EnemySurfacePlan.cpp) ----
	/** To the wall in this direction, up by Height (or as far as there is room), waits HoldTime, comes down head first and stands in front of it. */
	bool StartWallClimb(const FVector& Direction, float Height, float HoldTime);
	/** Also in a vent. */
	bool IsOnSurface() const { return bMoving && (Plan.Type == EEnemyTraversalType::Surface || Plan.Type == EEnemyTraversalType::Crawl); }
	/** 0: upright, 1: along the surface. */
	float GetCrawl() const { return SurfaceCrawl; }
	/** X: ahead, Z: out of the surface. Only while GetCrawl() > 0. */
	const FQuat& GetSurfaceFrame() const { return SurfaceFrame; }
	bool HasSmallBody() const { return bSmallBody; }
	float GetStandingHalfHeight() const;
	FEnemySurfacePose GetSurfacePose() const { return { SurfaceCrawl }; }

	// ---- Ceilings (EnemyCeilingPlan.cpp) ----
	/** Up a wall and along the ceiling. HoldTime > 0: to the place above Goal, waits there, comes back. 0: comes down a wall near Goal, not close to KeepAwayFrom. nullptr: on the way, otherwise why not. */
	const TCHAR* StartCeiling(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom = nullptr);
	/** Only looks for the way: over the graph of the room if it crawls freely, otherwise or if that fails a simple one. */
	const TCHAR* MakeCeilingPlan(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom, FEnemyTraversalPlan& OutPlan) const;
	bool IsOnCeiling() const;
	bool IsHoldingStill() const;
	/** Goes on at once. */
	void EndHold();
	/** Lets go and lands at Feet, if there is room on the way. */
	void DropTo(const FVector& Feet, float Yaw);

	// ---- FreeCrawl (EnemyFreeCrawlPlan.cpp) ----
	EEnemySurfacePathMode GetPathMode() const;
	/** The graph of this room is still being made. */
	bool IsWaitingForSurfaces() const;
	/** On the ceiling: goes on to the place above Goal from the end of this piece, and holds there. false: keeps its way. */
	bool RedirectCeiling(const FVector& Goal, float HoldTime);

	// ---- Vents (EnemyCrawlPlan.cpp) ----
	bool StartPassage(AEnemyCrawlPassage* Passage, bool bForward, bool bFast);
	AEnemyCrawlPassage* GetPassage() const;
	/** Between the openings: it can neither fall nor stand up. */
	bool IsInPassage() const;
	/** Backwards, it has no room to turn round. */
	bool IsCrawlingBack() const { return bCrawlsBack; }
	bool LiesInPassage() const { return bLiesInPassage; }
	/** Stops on the way for this long. */
	void HoldStill(float Seconds);

	// ---- Crouching (EnemyCrouch.cpp). A posture, not a traversal: it goes on walking. ----
	/** Goes down before a low ceiling and while bSneaks, and gets up where there is room. Every tick. */
	void UpdateCrouch(bool bSneaks);
	/** The ceiling makes it crouch, not its behaviour. */
	bool IsUnderLowCeiling() const { return bLowCeiling; }
	/** At once. False: no room. */
	bool StandUp();

	/** Turns round at the next rung. */
	void Reverse();
	/** Lets go and falls. */
	void Drop(EEnemyTraversalEnd Reason);
	/** On the floor again after a fall. */
	void NotifyLanded();
	/** Death: forgets everything, the caller lets the body fall. */
	void Shutdown();
	/** Whoever stands in the way is being attacked: goes on waiting. */
	void KeepWaiting() { BlockedTime = 0.f; }
	bool IsBlocked() const { return BlockedTime > 0.f; }

	void NotifyDamage(float Amount, float MaxHealth);
	/** Something else (a blast) made the body fall. */
	void NotifyMovementTakenOver();

	/** Not used again for Seconds. Negative: FailureCooldown. */
	void BlockWay(const AActor* Way, float Seconds = -1.f);
	bool IsWayBlocked(const AActor* Way) const;

	/** Called by the movement component instead of walking. */
	void MoveBody(float DeltaTime);

	FEnemyLadderPose GetLadderPose() const;
	FEnemyLinkPose GetLinkPose() const;
	/** One arm is free for a blow until then. */
	void NotifyAttack();
	float GetAttackAlpha() const;
	FString Describe() const;
	void DrawDebug() const;

	/** Rhythm of hands and feet of an Enemy. */
	static const FPlayerLadderSettings& GetRhythm();

private:
	friend class UEnemySurfaceGraphSubsystem;

	/** EnemyFreeCrawlPlan.cpp */
	FEnemySurfaceGraph* RequestSurfaceGraph() const;
	static FEnemyWallSpot MakeSpot(const FEnemySurfaceNode& Node);
	const TCHAR* MakeFreePlan(const FVector& Goal, float HoldTime, const FVector* KeepAwayFrom, FEnemyTraversalPlan& OutPlan) const;
	/** Like AddMount, but also round the furniture. */
	const TCHAR* AddWalk(const FEnemyWallSpot& Spot, const FVector& Start, FEnemyTraversalPlan& OutPlan) const;
	/** A*. Starts: nodes and what it costs to get there (s). bOverCeiling: a way that stays on the walls does not count. */
	bool FindCrawl(FEnemySurfaceGraph& Graph, TConstArrayView<TPair<int32, float>> Starts, TFunctionRef<bool(const FEnemySurfaceNode&)> IsGoal, const FVector& Goal, bool bOverCeiling, TArray<int32>& OutNodes) const;
	/** Fewer bends. Looks at every piece as it is now. false: something is in the way, that link is not used again for a while. */
	bool SmoothCrawl(FEnemySurfaceGraph& Graph, TConstArrayView<int32> Nodes, const FEnemySurfacePoint* First, const FEnemySurfacePoint* Last, TArray<FEnemySurfacePoint>& OutPoints) const;
	bool IsCrawlClear(const FEnemySurfacePoint& From, const FEnemySurfacePoint& To) const;
	/** Room for the ball, and a wall under both hands all the way. */
	bool IsWallWayClear(const FVector& From, const FVector& To, const FVector& Out) const;
	bool TraceSurface(FHitResult& OutHit, const FVector& From, const FVector& To) const;
	/** The next pieces of a plan: turn on the spot, crawl to a place, wait on the ceiling. */
	void TurnCrawl(FEnemyTraversalPlan& OutPlan, FEnemyCrawlState& State, const FVector& NewHeading) const;
	void AddCrawl(FEnemyTraversalPlan& OutPlan, FEnemyCrawlState& State, const FEnemySurfacePoint& To, float LongestLeg = 0.f) const;
	void AddHold(FEnemyTraversalPlan& OutPlan, const FEnemyCrawlState& State, float HoldTime) const;

	/** EnemyLadderPlan.cpp */
	bool MakeLadderPlan(const ADestructibleLadder& Ladder, bool bUp, float Speed, FEnemyTraversalPlan& OutPlan) const;
	/** From a rung to one end of the ladder. */
	bool AddClimb(const ADestructibleLadder& Ladder, int32 FromRung, bool bUp, float Speed, FEnemyTraversalPlan& OutPlan) const;

	/** EnemyLinkPlan.cpp. nullptr: a good plan, otherwise what is wrong. */
	const TCHAR* MakeMantlePlan(const FVector& Start, const FVector& End, FEnemyTraversalPlan& OutPlan) const;
	const TCHAR* MakeJumpPlan(const FVector& Start, const FVector& End, FEnemyTraversalPlan& OutPlan) const;
	const TCHAR* MakeWallPlan(const FVector& Direction, float Height, float HoldTime, FEnemyTraversalPlan& OutPlan) const;
	/** EnemySurfacePlan.cpp: the pieces of a way over walls. */
	const TCHAR* FindWall(const FVector& Start, const FVector& Direction, float Height, FEnemyWallSpot& OutSpot) const;
	const TCHAR* AddMount(const FEnemyWallSpot& Spot, const FVector& Start, FEnemyTraversalPlan& OutPlan) const;
	const TCHAR* AddDismount(const FEnemyWallSpot& Spot, const FVector& Top, FEnemyTraversalPlan& OutPlan) const;
	/** EnemyCeilingPlan.cpp */
	const TCHAR* FindCeilingWalls(const FVector& Start, TArray<FEnemyWallSpot>& OutSpots) const;
	bool FindCeilingWay(const FVector& From, const FVector& To, const FVector& Along, TArray<FVector>& OutWay, int32& InOutTries) const;
	bool IsCeilingWayClear(const FVector& From, const FVector& To) const;
	bool HasCeilingAt(const FVector& Place, const FVector& Ahead) const;
	bool HangsOnCeiling() const;
	const TCHAR* MakeCrawlPlan(const AEnemyCrawlPassage& Passage, bool bForward, float Speed, FEnemyTraversalPlan& OutPlan) const;
	/** The way it came. */
	void CrawlBack();
	/** To the nearer opening. */
	void LeavePassageSoon();
	/** It would let go anywhere else. true: it stays on its way. */
	bool KeepsInPassage(EEnemyTraversalEnd Reason);
	void ReleasePassage();
	bool bCrawlsBack = false;
	bool bLiesInPassage = false;
	float HeldUntil = -BIG_NUMBER;
	/** Moves and turns the mesh for this moment of the segment. */
	void UpdateSurfaceBody(const FEnemyTraversalSegment& Segment, float Alpha);
	void SetSmallBody();
	/** Upright again. The mesh follows smoothly. */
	void LeaveSurface();
	/** The whole height of the body, where there is room. */
	bool RestoreBody();
	FTransform GetUprightMesh() const;
	void EnableHitBody(bool bEnable);
	bool bSmallBody = false;
	/** Unscaled, before it became small. */
	float FullHalfHeight = 0.f;
	float SurfaceCrawl = 0.f;
	FQuat SurfaceFrame = FQuat::Identity;
	/** Of the mesh, when it left the surface. */
	FTransform MeshFrom = FTransform::Identity;
	float MeshReturn = 1.f;
	/** Since the last sound of a hand or foot (cm). */
	float SurfaceTravel = 0.f;

	bool IsSegmentClear(const FEnemyTraversalSegment& Segment, bool bIgnorePawns) const;
	void Begin(FEnemyTraversalPlan&& NewPlan);
	/** Someone stands on the other side of the wall: climbs back to where it came from. */
	void ClimbBack();
	/** Between take-off and landing nothing stops it. */
	bool IsInFlight() const;

	/** Is there a place on the next bit of the way where only the crouched body fits? */
	bool IsCeilingLowAhead() const;
	bool IsCeilingLowAt(const FVector& Place) const;
	bool bLowCeiling = false;
	float LastCeilingCheckAt = -BIG_NUMBER;
	float LowCeilingSeenAt = -BIG_NUMBER;

	const FEnemyTraversalSettings& GetSettings() const;
	UEnemyMovementComponent* GetMovement() const;
	bool IsSupportGood() const;
	bool IsAheadClear() const;
	void AddBlockedTime(float DeltaTime);
	void Stop(EEnemyTraversalEnd Reason);
	void ReleaseLadder();
	/** The ladder is solid again once the body is clear of it. */
	void UpdateIgnoredLadder();
	/** The rung the body rests on between two steps, INDEX_NONE on the other parts of the way. */
	int32 GetRestingRung() const;
	void PlayStepSounds(const FEnemyTraversalSegment& Segment, float Before, float After);

	UPROPERTY(Transient)
	TObjectPtr<AEnemyBase> Enemy;

	FEnemyTraversalPlan Plan;
	int32 SegmentIndex = 0;
	float Progress = 0.f;
	bool bSegmentStarted = false;
	bool bMoving = false;
	bool bFalling = false;
	bool bReverseRequested = false;
	bool bTurnedBack = false;
	float ClimbSpeed = 40.f;
	float BlockedTime = 0.f;
	FVector LastBodyLocation = FVector::ZeroVector;
	EEnemyTraversalEnd LastEnd = EEnemyTraversalEnd::None;
	float LastAttackAt = -BIG_NUMBER;

	/** Hit hard during a jump: staggers after the landing. */
	bool bHurtInFlight = false;
	float RecentDamage = 0.f;
	float RecentDamageSince = -BIG_NUMBER;

	TWeakObjectPtr<AActor> RequestedWay;
	bool bRequestedUp = true;
	TWeakObjectPtr<ADestructibleLadder> IgnoredLadder;
	FTimerHandle IgnoredLadderTimer;
	TMap<TWeakObjectPtr<const AActor>, float> BlockedWays;
};
