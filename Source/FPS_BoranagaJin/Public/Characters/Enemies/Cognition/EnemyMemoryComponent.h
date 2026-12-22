#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/Enemies/Cognition/EnemyEvidence.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"
#include "EnemyMemoryComponent.generated.h"

/**
 * What this Enemy has observed (EnemyAI_Design.md 3.2, Step 1-2).
 * Evidence is copied in by the senses and fades with a per-kind half-life.
 * The legacy FSM keeps its own variables; the strategy layer reads only this.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UEnemyMemoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyMemoryComponent();

	/** Store an observation. Returns its id (the existing id when merged by CorrelationId). */
	uint32 AddEvidence(FEnemyEvidence Evidence);

	/** Confidence of an entry at time Now, after decay. */
	float GetConfidenceAt(const FEnemyEvidence& Evidence, double Now) const;

	/** Remove entries past their TTL or faded below MinimumConfidence. */
	void PruneExpired(double Now);

	/** Strongest positional clue (sight, sound, light, blood...) at or above MinConfidence. */
	bool GetBestClue(double Now, float MinConfidence, FEnemyEvidence& OutEvidence) const;
	bool GetBestClue(float MinConfidence, FEnemyEvidence& OutEvidence) const;

	/** Newest SightConfirmed or SightLost entry. */
	bool GetLastVisual(FEnemyEvidence& OutEvidence) const;

	const TArray<FEnemyEvidence>& GetAllEvidence() const { return Evidence; }
	int32 CountKind(EEnemyEvidenceKind Kind) const;
	const FEnemyEvidenceDecay& GetDecay(EEnemyEvidenceKind Kind) const;
	double GetNow() const;

	/** Stop timers and drawing; called on death. */
	void ShutdownAI();

	// ---- Room belief (Phase 2, EnemyAI_Design.md 3.3) ----
	/** P(player in node) over the room graph. Empty = no idea where the player is. */
	const TMap<FName, float>& GetRoomBelief() const { return RoomBelief; }
	/** How much the belief is still backed by evidence, [0,1]. */
	float GetLocationConfidence() const { return LocationConfidence; }
	bool HasUsableBelief(float MinConfidence) const { return !RoomBelief.IsEmpty() && LocationConfidence >= MinConfidence; }
	/** One prediction step (also run by the 1 s timer). */
	void AdvanceBelief(float DeltaSeconds);
	void ResetBelief();

	// ---- Environment knowledge (Phase 5, 8.2): only what this Enemy looked at ----
	/** Records a look at an object. Returns true when its visible state changed since the last look. */
	bool NoteObjectSeen(AActor* Actor, FName NodeId, double Now);
	FEnemyKnownObject* FindKnownObject(const AActor* Actor);
	const TMap<TWeakObjectPtr<AActor>, FEnemyKnownObject>& GetKnownObjects() const { return KnownObjects; }
	void NoteObjectFailed(const AActor* Actor, float Until);
	void NoteObjectChangedBySelf(const AActor* Actor, float Until);

	/** Danger felt or seen in a node; fades with HazardMemorySeconds. */
	void NoteNodeHazard(FName NodeId, float Hazard01, double Now);
	float GetNodeHazard01(FName NodeId, double Now) const;

	/** Remembered dangers fade with this time constant. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Environment", meta = (ClampMin = "1.0", Units = "s"))
	float HazardMemorySeconds = 90.f;

	/** Objects not looked at for this long are forgotten. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Environment", meta = (ClampMin = "1.0", Units = "s"))
	float ObjectMemorySeconds = 180.f;

	/** Spread of belief between connected rooms per second. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Belief", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float BeliefMoveRate = 0.12f;

	/** LocationConfidence halves every this many seconds without new evidence. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Belief", meta = (ClampMin = "1.0"))
	float LocationConfidenceHalfLife = 20.f;

	/** Below this the belief is dropped (the Enemy no longer has a lead). */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Belief", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BeliefDropConfidence = 0.05f;

	/** Likelihood for a room that was searched with full confidence and found empty. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory|Belief", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ClearedRoomLikelihood = 0.2f;

	/** Debug overlay, shown with ai.Enemy.DrawMemory 1. */
	void DrawDebugMemory() const;

	UPROPERTY(EditAnywhere, Category = "Enemy|Memory", meta = (ClampMin = "1"))
	int32 MaxEvidencePerKind = 8;

	UPROPERTY(EditAnywhere, Category = "Enemy|Memory", meta = (ClampMin = "1"))
	int32 MaxEvidenceTotal = 64;

	/** Faded entries below this are dropped. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumConfidence = 0.02f;

	/** Half-life and TTL per evidence kind. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Memory")
	TMap<EEnemyEvidenceKind, FEnemyEvidenceDecay> DecayByKind;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	void PruneOnTimer();
	void EnforceCapacity(EEnemyEvidenceKind NewKind);
	FName FindRoomIdAt(const FVector& Location) const;
	void ApplyEvidenceToBelief(const FEnemyEvidence& NewEvidence);
	bool GetGraph(TMap<FName, TArray<FName>>& OutGraph) const;

	TMap<FName, float> RoomBelief;
	TMap<TWeakObjectPtr<AActor>, FEnemyKnownObject> KnownObjects;
	TMap<FName, FEnemyNodeHazard> NodeHazards;
	float LocationConfidence = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Memory")
	TArray<FEnemyEvidence> Evidence;

	uint32 NextEvidenceId = 1;
	FTimerHandle PruneTimerHandle;
	bool bShutDown = false;
};
