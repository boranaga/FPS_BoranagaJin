#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/Enemies/Decision/EnemyStrategyTypes.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"
#include "EnemyDecisionComponent.generated.h"

class AEnemyBase;
class AEnemyTacticalPoint;
class ARoom;
class UEnemyMemoryComponent;
class UEnemyStateMachineComponent;

/**
 * Strategy layer (EnemyAI_Design.md 2.4, 5, Step 3-3).
 * Every DecisionInterval it scores strategies and hands one plan to the state machine
 * with SubmitIntent. It only arbitrates when the player was just seen or while the
 * Enemy runs one of its own states (Observe / Stalk / Relocate / AmbushWait):
 * everything else is the legacy FSM, unchanged. Inactive when strategic mode is off.
 */
UCLASS(ClassGroup = (AI), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UEnemyDecisionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyDecisionComponent();

	/** Queue an evaluation. Several in one interval merge; urgent ones run next tick. */
	void RequestEvaluation(EEnemyTransitionReason Reason, bool bUrgent = false);

	/** Runs one evaluation right away (tests, debug). Returns the chosen strategy. */
	EEnemyStrategy EvaluateNow();

	/** The player looked at the Enemy and turned away: replaces the current plan at once (12.29). */
	bool StartCreep();

	/** Stop timers and release reservations; called on death before the memory. */
	void ShutdownAI();

	FEnemyDecisionContext BuildContext() const;
	const FEnemyStrategySettings& GetSettings() const { return Settings; }
	EEnemyStrategy GetCurrentStrategy() const { return History.Current; }
	int32 GetActivePlanId() const { return ActivePlanId; }
	const FEnemyDecisionResult& GetLastResult() const { return LastResult; }
	/** "Stalk 0.72, Observe 0.61": best candidates of the last evaluation, for debug text. */
	FString DescribeTopScores(int32 MaxCount = 3) const;

	/** Damage lowers self-confidence by damage / max HP (4.2). */
	void NotifyDamageTaken(float DamageAmount, float MaxHealth);

	/** A deception ended; NoObservation episodes are kept but never counted (M06). */
	void RecordEpisode(const FEnemyEncounterEpisode& Episode);
	const TArray<FEnemyEncounterEpisode>& GetEpisodes() const { return Episodes; }
	const FEnemyObservedRate& GetAggressionRate() const { return AggressionRate; }
	const FEnemyObservedRate& GetPursuitRate() const { return PursuitRate; }

	// ---- Environment (Phase 5) ----
	/** Look around for lights, doors and props in view, and note the current room's danger. */
	void ScanEnvironment();
	/** Best action on an object in view now; false when none is worth anything. */
	bool FindBestEnvironmentOffer(FEnemyEnvironmentOffer& OutOffer, float& OutScore) const;
	/** Goes to turn a known generator or temperature regulator off or on, if one is worth it now (12.44). */
	bool TryStartMachineAction();
	/** The best known panel for this, with a place to stand in front of it. bOnlyPlayers: turns on only what the player turned off. */
	bool FindMachineOffer(bool bTurnOn, FEnemyEnvironmentOffer& OutOffer, bool bOnlyPlayers = false) const;
	/** Chance that the player is or soon will be in a room of this machine. 0 without a lead. */
	float GetPlayerChanceAt(const AActor* Machine) const;
	/** A room's danger counts only when the Enemy is in it or next to it (5-6). */
	bool ObserveRoomHazard(FName RoomNode, float Hazard01);
	static float ComputeRoomHazard01(const ARoom* Room);
	/** Remembered danger of a node after this creature's tolerance. */
	float GetEffectiveHazard01(FName NodeId) const;

	float GetConfidence() const { return Confidence; }
	float GetSuspicion() const { return Suspicion; }
	float GetFrustration() const { return Frustration; }
	float GetPatience() const { return Settings.Patience; }

	/** Tuning; overwritten by SettingsRow when that is set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Strategy")
	FEnemyStrategySettings Settings;

	/** Optional DT_EnemyStrategy row (Shadow / Trickster / Hunter). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Strategy", meta = (RowType = "/Script/FPS_BoranagaJin.EnemyStrategySettings"))
	FDataTableRowHandle SettingsRow;

	/** Fixed seed for reproducible near-tie rolls; 0 = random per Enemy. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Strategy")
	int32 RandomSeed = 0;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	friend class UEnemyStateMachineComponent;

	void OnTimer();
	void HandlePlanFinished(int32 PlanId, EEnemyPlanResult Result);
	bool CacheComponents();
	bool ShouldArbitrate() const;
	/** GivenOffer: ManipulateEnvironment uses this one instead of looking for the best. */
	bool SubmitStrategy(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context, const FEnemyEnvironmentOffer* GivenOffer = nullptr);
	void NoteMachinePlanFinished(const AActor* Target, EEnemyPlanResult Result);
	AEnemyTacticalPoint* FindAmbushPoint(float* OutExpectedEncounter) const;
	AEnemyTacticalPoint* FindObservePoint() const;
	bool FindRetreatGoal(FVector& OutGoal, AEnemyTacticalPoint** OutPoint) const;
	AEnemyTacticalPoint* FindRevealPoint() const;
	/** Threat viewpoint and the player's guessed position, both from what was seen. */
	bool GetThreatView(FVector& OutView, FVector& OutPlayerGuess, const AActor*& OutIgnore) const;
	bool IsRunningDeception() const;
	/** A deception or an environment action is mid-sequence: no re-evaluation. */
	bool IsRunningScriptedPlan() const;
	bool IsHazardousNode(FName NodeId) const;
	/** Its room is dangerous, or a flare lights it. */
	bool IsHazardousPoint(const AEnemyTacticalPoint* Point) const;
	float ScoreEnvironmentOffer(const FEnemyEnvironmentOffer& Offer, const FEnemyKnownObject& Known) const;
	void HandleRoomEmergency(ARoom* Room);
	FName FindRoomNode(const ARoom* Room) const;
	float ComputeCoverQuality() const;
	void UpdateInternalState(float Now);
	void LogDecision(EEnemyTransitionReason Reason, const FEnemyDecisionContext& Context) const;
	void DrawDebug() const;
	void ReleaseReservation();

	UPROPERTY(Transient)
	TObjectPtr<AEnemyBase> Enemy;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyStateMachineComponent> StateMachine;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyMemoryComponent> Memory;

	FEnemyStrategyHistory History;
	FEnemyDecisionResult LastResult;
	FRandomStream Random;
	FTimerHandle IntervalTimerHandle;
	FTimerHandle UrgentTimerHandle;
	EEnemyTransitionReason PendingReason = EEnemyTransitionReason::PlanIntent;
	TWeakObjectPtr<AEnemyTacticalPoint> ReservedPoint;
	bool bLastAmbushOnCeiling = false;
	int32 NextPlanId = 1;
	int32 ActivePlanId = INDEX_NONE;
	float LastInternalUpdateTime = -1.f;
	bool bShutDown = false;

	TArray<TWeakObjectPtr<ARoom>> BoundRooms;
	TWeakObjectPtr<AActor> ActiveEnvironmentTarget;
	float LastEnvironmentScanTime = -BIG_NUMBER;
	float NextMachineActionAt = -BIG_NUMBER;
	bool bTurnedOffMachine = false;
	bool bLastOffWasGenerator = false;

	TArray<FEnemyEncounterEpisode> Episodes;
	FEnemyObservedRate AggressionRate;
	FEnemyObservedRate PursuitRate;
	float LastPursuitObservedTime = -BIG_NUMBER;

	// Internal state values (4.2), game values in [0,1].
	float Confidence = 0.6f;
	float Suspicion = 0.f;
	float Frustration = 0.f;
};
