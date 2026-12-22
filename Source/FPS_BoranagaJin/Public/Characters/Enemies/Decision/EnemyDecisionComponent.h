#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataTable.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/Enemies/Decision/EnemyStrategyTypes.h"
#include "EnemyDecisionComponent.generated.h"

class AEnemyBase;
class AEnemyTacticalPoint;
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

	/** Stop timers and release reservations; called on death before the memory. */
	void ShutdownAI();

	FEnemyDecisionContext BuildContext() const;
	const FEnemyStrategySettings& GetSettings() const { return Settings; }
	EEnemyStrategy GetCurrentStrategy() const { return History.Current; }
	int32 GetActivePlanId() const { return ActivePlanId; }
	const FEnemyDecisionResult& GetLastResult() const { return LastResult; }

	/** Damage lowers self-confidence by damage / max HP (4.2). */
	void NotifyDamageTaken(float DamageAmount, float MaxHealth);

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
	bool SubmitStrategy(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context);
	AEnemyTacticalPoint* FindAmbushPoint(float* OutExpectedEncounter) const;
	AEnemyTacticalPoint* FindObservePoint() const;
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
	int32 NextPlanId = 1;
	int32 ActivePlanId = INDEX_NONE;
	float LastInternalUpdateTime = -1.f;
	bool bShutDown = false;

	// Internal state values (4.2), game values in [0,1].
	float Confidence = 0.6f;
	float Suspicion = 0.f;
	float Frustration = 0.f;
};
