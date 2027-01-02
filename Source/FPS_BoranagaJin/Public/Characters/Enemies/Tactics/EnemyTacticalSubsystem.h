#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "EnemyTacticalSubsystem.generated.h"

class ADestructibleDoor;
class ARoom;
class AEnemySearchZone;
class UControlPanelButtonComponent;

/** One graph node: an ARoom or an AEnemySearchZone (EnemyAI_Design.md 3.3). */
struct FEnemyTacticalNode
{
	FName Id = NAME_None;
	TWeakObjectPtr<AActor> Source;
	FBox Bounds = FBox(ForceInit);
	FVector Center = FVector::ZeroVector;
	TArray<FName> Neighbors;
};

/** Connection between two nodes. Door portals are where the door stands. */
struct FEnemyTacticalPortal
{
	FVector Location = FVector::ZeroVector;
	TWeakObjectPtr<ADestructibleDoor> Door;
	bool HasDoor() const { return Door.IsValid(); }
};

/** Who last switched a generator or temperature regulator. Shared by all Enemies (12.44). */
struct FEnemyMachineRecord
{
	bool bOn = false;
	bool bOffByEnemy = false;
	bool bLastByEnemy = false;
	double EnemyOffAt = -1.0e9;
	double EnemyOnAt = -1.0e9;
	/** Turned on or repaired by someone else. */
	double PlayerOnAt = -1.0e9;
};

/**
 * World-wide Enemy spatial knowledge: the room graph built once from ARoom and
 * AEnemySearchZone, plus tactical points and their reservations. The graph is the
 * world's structure only; whether a door is open is something each Enemy observes.
 */
UCLASS()
class FPS_BORANAGAJIN_API UEnemyTacticalSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	// ---- Graph ----
	/** Builds the graph on first use; call again if rooms are added at runtime. */
	void RebuildGraph();
	void EnsureGraph() { if (bGraphDirty) { RebuildGraph(); } }

	/** Smallest room containing the point, else a search zone, else None. */
	FName FindNodeAt(const FVector& Location);
	const FEnemyTacticalNode* GetNode(FName NodeId);
	const TArray<FName>* GetNeighbors(FName NodeId);
	bool GetPortal(FName From, FName To, FEnemyTacticalPortal& OutPortal);
	const TMap<FName, FEnemyTacticalNode>& GetNodes() { EnsureGraph(); return Nodes; }
	/** Neighbor lists of every node, in the form the belief math uses. */
	void GetAdjacency(TMap<FName, TArray<FName>>& OutAdjacency);
	/** Distance from a point to a node's box (0 inside). */
	float GetDistanceToNode(FName NodeId, const FVector& Location);
	int32 GetEdgeCount();

	/** Test/manual graph construction: replaces the graph with these nodes and links. */
	void SetGraphForTesting(const TArray<FEnemyTacticalNode>& InNodes);

	// ---- Tactical points ----
	void RegisterTacticalPoint(AEnemyTacticalPoint* Point);
	void UnregisterTacticalPoint(AEnemyTacticalPoint* Point);
	void FindTacticalPoints(FName NodeId, EEnemyTacticalPointType Type, TArray<AEnemyTacticalPoint*>& OutPoints) const;

	/** Reserve a point for one Enemy. Fails while another live reservation holds it. */
	bool TryReserve(AEnemyTacticalPoint* Point, AActor* Owner, int32 PlanId, float TimeToLiveSeconds);
	void Release(AEnemyTacticalPoint* Point, const AActor* Owner);
	/** Release everything an Enemy holds (death, EndPlay). */
	void ReleaseAll(const AActor* Owner);
	bool IsReservedByOther(const AEnemyTacticalPoint* Point, const AActor* Owner) const;

	/** Door portals: the nodes a door connects (empty if it links none). */
	void GetDoorNodes(const ADestructibleDoor* Door, TArray<FName>& OutNodes);

	// ---- Environment objects (Phase 5) ----
	/** Lights, doors and interface objects in the world. Rescanned at most every few seconds. */
	const TArray<TWeakObjectPtr<AActor>>& GetInteractables();
	void MarkInteractablesDirty() { bInteractablesDirty = true; }

	// ---- Machines with an APowerSwitchPanel (12.44) ----
	FEnemyMachineRecord GetMachineRecord(const AActor* Machine) const { return Machines.FindRef(Machine); }
	/** The press of an Enemy, so that it is not taken for the player's. */
	void PressMachineButton(const AActor* Machine, UControlPanelButtonComponent& Button, AActor* Enemy);
	/** A generator of this room was last switched by an Enemy: what its lights do says nothing about the player. */
	bool IsRoomPowerFromEnemy(FName NodeId);

	void DrawDebugGraph();

private:
	struct FReservation
	{
		TWeakObjectPtr<AActor> Owner;
		int32 PlanId = INDEX_NONE;
		double ExpiresAt = 0.0;
	};

	void TrackMachine(AActor* Machine);
	void HandleMachineChanged(const AActor* Machine);
	TMap<TWeakObjectPtr<const AActor>, FEnemyMachineRecord> Machines;
	const AActor* PressedByEnemy = nullptr;

	void AddLink(FName A, FName B, const FEnemyTacticalPortal& Portal);
	static TPair<FName, FName> MakePair(FName A, FName B);
	double GetNow() const;

	TMap<FName, FEnemyTacticalNode> Nodes;
	TMap<TPair<FName, FName>, FEnemyTacticalPortal> Portals;
	bool bGraphDirty = true;

	TArray<TWeakObjectPtr<AEnemyTacticalPoint>> TacticalPoints;
	TArray<TWeakObjectPtr<AActor>> Interactables;
	bool bInteractablesDirty = true;
	double InteractablesScanTime = -1.0e9;
	TMap<TWeakObjectPtr<AEnemyTacticalPoint>, FReservation> Reservations;
};
