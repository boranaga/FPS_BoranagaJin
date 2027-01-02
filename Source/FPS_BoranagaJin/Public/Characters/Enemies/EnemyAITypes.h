#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/EnemyStateType.h"
#include "EnemyAITypes.generated.h"

FPS_BORANAGAJIN_API DECLARE_LOG_CATEGORY_EXTERN(LogEnemyAI, Log, All);

/**
 * Who may interrupt whom. Lower value = higher priority (EnemyAI_Design.md 2.5.2).
 * P0..P4 are the existing FSM rules, P5 is the strategy layer.
 */
UENUM(BlueprintType)
enum class EEnemyTransitionPriority : uint8
{
	Death = 0,
	Emergency = 1,
	Survival = 2,
	Invalidation = 3,
	ForcedCombat = 4,
	Strategy = 5
};

/** Why a state changed. Used for the transition log and debugging only. */
UENUM(BlueprintType)
enum class EEnemyTransitionReason : uint8
{
	Initial,
	SightAcquired,
	SightMemoryExpired,
	HearingClue,
	CombatNoiseClue,
	LightClue,
	BloodFound,
	BloodLost,
	ImpactHazard,
	ImpactFinished,
	DamageFlee,
	DamageReaction,
	HideReached,
	HideExposed,
	RecoveryDone,
	AttackRange,
	AttackRangeLost,
	TargetLost,
	StaminaExhausted,
	DoorBlocked,
	DoorFinished,
	PatrolTimer,
	PatrolPointsMissing,
	InvestigateFinished,
	SearchFinished,
	PlanIntent,
	PlanFinished,
	PlanFailed,
	Debug,
	Death,
	FireHazard,
	LightHazard,
	CabinetSuspected
};

USTRUCT()
struct FEnemyTransitionRecord
{
	GENERATED_BODY()

	float Time = 0.f;
	EEnemyStateType From = EEnemyStateType::Idle;
	EEnemyStateType To = EEnemyStateType::Idle;
	EEnemyTransitionReason Reason = EEnemyTransitionReason::Initial;
	EEnemyTransitionPriority Priority = EEnemyTransitionPriority::Strategy;
	int32 PlanId = INDEX_NONE;
	bool bAccepted = false;
};

/** Fixed-size ring buffer of the most recent transitions (newest first on read). */
struct FPS_BORANAGAJIN_API FEnemyTransitionLog
{
	static constexpr int32 Capacity = 32;

	void Add(const FEnemyTransitionRecord& Record);
	void Reset();
	int32 Num() const { return Count; }
	/** 0 = newest. Returns nullptr when out of range. */
	const FEnemyTransitionRecord* GetRecent(int32 IndexFromNewest) const;

private:
	FEnemyTransitionRecord Records[Capacity];
	int32 NextIndex = 0;
	int32 Count = 0;
};

/** Console variables shared by the Enemy AI classes (EnemyAI_Design.md 11.1). */
namespace EnemyAIConsole
{
	/** ai.Enemy.StrategicAI: 0 forces the legacy FSM, 1 follows each Enemy's setting. */
	FPS_BORANAGAJIN_API bool IsStrategicAIAllowed();
	/** ai.Enemy.LogTransitions */
	FPS_BORANAGAJIN_API bool ShouldLogTransitions();
	/** ai.Enemy.LogDecisions */
	FPS_BORANAGAJIN_API bool ShouldLogDecisions();
	/** ai.Enemy.Debug */
	FPS_BORANAGAJIN_API bool ShouldDrawStrategyDebug();
	/** ai.Enemy.DrawMemory */
	FPS_BORANAGAJIN_API bool ShouldDrawMemory();
	/** ai.Enemy.DrawRoomGraph */
	FPS_BORANAGAJIN_API bool ShouldDrawRoomGraph();
	/** ai.Enemy.DrawTacticalPoints */
	FPS_BORANAGAJIN_API bool ShouldDrawTacticalPoints();
	/** ai.Enemy.InfoPanel: strategy and state panel on the left of the player's screen (N key). */
	FPS_BORANAGAJIN_API bool ShouldDrawInfoPanel();
	/**
	 * ai.Enemy.DrawOverhead (M key): the master switch of everything an Enemy draws in the world. The other ShouldDraw functions
	 * except ShouldDrawInfoPanel are false without it. New Enemy debug drawing has to ask one of them.
	 */
	FPS_BORANAGAJIN_API bool ShouldDrawOverhead();
	FPS_BORANAGAJIN_API void ToggleInfoPanel();
	/** -1: the settings of the Enemy decide. Otherwise the value of EEnemyLadderPursuit / EEnemySurfacePathMode. */
	FPS_BORANAGAJIN_API int32 GetLadderPursuitOverride();
	FPS_BORANAGAJIN_API int32 GetSurfacePathModeOverride();
	/** ai.Enemy.DrawTraversal */
	FPS_BORANAGAJIN_API bool ShouldDrawTraversal();
	/** Turning it off also clears the search shapes that are still on screen. */
	FPS_BORANAGAJIN_API void ToggleOverhead(const UWorld* World);
}

namespace EnemyAIText
{
	FPS_BORANAGAJIN_API FString StateName(EEnemyStateType State);
	FPS_BORANAGAJIN_API FString ReasonName(EEnemyTransitionReason Reason);
}
