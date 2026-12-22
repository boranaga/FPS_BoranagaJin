#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/EnemyStateType.h"
#include "EnemyStrategyTypes.generated.h"

class AEnemyTacticalPoint;

/** Why the Enemy acts (EnemyAI_Design.md 2.2). Append only. */
UENUM(BlueprintType)
enum class EEnemyStrategy : uint8
{
	None,
	Patrol,
	Investigate,
	Observe,
	Stalk,
	Ambush,
	DirectEngage,
	GenuineRetreat,
	Count UMETA(Hidden)
};

inline constexpr int32 EnemyStrategyCount = static_cast<int32>(EEnemyStrategy::Count);

/** How a submitted plan ended (EnemyAI_Design.md 2.5.6). */
UENUM(BlueprintType)
enum class EEnemyPlanResult : uint8
{
	Succeeded,
	Unreachable,
	Blocked,
	Interrupted,
	Timeout,
	InvalidGoal,
	Preempted,
	Exposed
};

/** One plan handed from Decision to the state machine. */
struct FEnemyActionIntent
{
	int32 PlanId = INDEX_NONE;
	EEnemyStrategy Strategy = EEnemyStrategy::None;
	EEnemyStateType ExecState = EEnemyStateType::Patrol;
	uint8 SubAction = 0;
	FVector GoalLocation = FVector::ZeroVector;
	bool bHasGoal = false;
	FVector FacingDirection = FVector::ZeroVector;
	TWeakObjectPtr<AEnemyTacticalPoint> TacticalPoint;
	float StartTime = 0.f;
	float ExpireTime = 0.f;

	bool IsValid() const { return PlanId != INDEX_NONE; }
};

/**
 * Everything one evaluation looks at, built once (EnemyAI_Design.md 5.1).
 * Only what the Enemy itself perceived or remembers: never the player's real
 * position when unseen, health or inventory.
 */
struct FEnemyDecisionContext
{
	bool bSightConfirmed = false;
	bool bHasLastVisualMemory = false;
	bool bHasInvestigationClue = false;
	bool bHasUsableBelief = false;
	bool bCanAttack = false;
	bool bImmediateDanger = false;
	bool bChaseAllowed = true;
	bool bHasAmbushCandidate = false;

	float LocationConfidence01 = 0.f; // P
	float LocalDarkness01 = 0.5f;     // D
	float CoverQuality01 = 0.f;       // K
	float ExpectedEncounter01 = 0.f;  // E
	float Risk01 = 0.f;               // R
	float SelfConfidence01 = 0.6f;    // C
	float Opportunity01 = 0.f;        // O
	float PursuitEstimate01 = 0.5f;   // T
	float ClueConfidence01 = 0.f;     // N
	float SelfHealth01 = 1.f;         // H
	float SelfStamina01 = 1.f;
	float DistanceToTargetCm = -1.f;
};

/** One candidate's line in the decision record (debug and tests). */
struct FEnemyStrategyScore
{
	EEnemyStrategy Strategy = EEnemyStrategy::None;
	float Base = 0.f;
	float Final = 0.f;
	bool bExcluded = false;
	const TCHAR* ExcludedReason = TEXT("");
};

struct FEnemyDecisionResult
{
	EEnemyStrategy Chosen = EEnemyStrategy::None;
	bool bKeptCurrent = false;
	bool bNearTieRoll = false;
	TArray<FEnemyStrategyScore> Scores;

	const FEnemyStrategyScore* Find(EEnemyStrategy Strategy) const
	{
		return Scores.FindByPredicate([Strategy](const FEnemyStrategyScore& Score) { return Score.Strategy == Strategy; });
	}
};

/** What the evaluator needs to know about earlier choices. */
struct FEnemyStrategyHistory
{
	EEnemyStrategy Current = EEnemyStrategy::None;
	float CurrentSince = -BIG_NUMBER;
	float UseCount[EnemyStrategyCount] = {};
	float FailureUntil[EnemyStrategyCount] = {};

	void NoteUse(EEnemyStrategy Strategy) { UseCount[static_cast<int32>(Strategy)] += 1.f; }
	void NoteFailure(EEnemyStrategy Strategy, float Until) { FailureUntil[static_cast<int32>(Strategy)] = Until; }
	/** Repeat counts fade with this time constant. */
	void Decay(float DeltaSeconds, float MemorySeconds)
	{
		const float Factor = FMath::Exp(-FMath::Max(0.f, DeltaSeconds) / FMath::Max(1.f, MemorySeconds));
		for (float& Count : UseCount) { Count *= Factor; }
	}
};

namespace EnemyStrategyText
{
	FPS_BORANAGAJIN_API FString Name(EEnemyStrategy Strategy);
	FPS_BORANAGAJIN_API FString ResultName(EEnemyPlanResult Result);
}
