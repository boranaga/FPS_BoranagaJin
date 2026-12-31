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
	// Phase 4 deceptions (Deceive state)
	Feint,
	FakeRetreat,
	Reveal,
	// Phase 5 (InteractEnvironment state)
	ManipulateEnvironment,
	/** Started by the player turning away, never by its score (12.29). */
	Creep,
	Count UMETA(Hidden)
};

inline constexpr int32 EnemyStrategyCount = static_cast<int32>(EEnemyStrategy::Count);

/** Sub-action of the Deceive state, carried in FEnemyActionIntent::SubAction (Step 4-1). */
UENUM(BlueprintType)
enum class EEnemyDeceiveAction : uint8
{
	FeintApproach,
	FakeRetreat,
	IntentionalExposure
};

/** What the Enemy itself saw the player do in answer to a deception (Step 4-5). */
UENUM(BlueprintType)
enum class EEnemyObservedReaction : uint8
{
	NoObservation, // never saw the answer: not a sample
	Fired,
	Approached,
	Retreated,
	Held
};

/** One deception and the observed answer: input of the player model (Phase 6). */
struct FEnemyEncounterEpisode
{
	float StartTime = 0.f;
	float EndTime = 0.f;
	EEnemyStrategy Action = EEnemyStrategy::None;
	EEnemyObservedReaction Reaction = EEnemyObservedReaction::NoObservation;
	/** Reveal only: the player looked at the Enemy while it was exposed. */
	bool bPlayerLookedAtEnemy = false;

	bool IsObserved() const { return Reaction != EEnemyObservedReaction::NoObservation; }
};

/** Beta-style rate with a (1,1) prior (EnemyAI_Design.md 4.1). */
struct FEnemyObservedRate
{
	float SuccessMass = 1.f;
	float FailureMass = 1.f;
	int32 EpisodeCount = 0;

	float Estimate() const { return SuccessMass / FMath::Max(UE_SMALL_NUMBER, SuccessMass + FailureMass); }
	void Add(bool bSuccess, float Weight = 1.f)
	{
		SuccessMass += bSuccess ? Weight : 0.f;
		FailureMass += bSuccess ? 0.f : Weight;
		++EpisodeCount;
	}
	/** 0.5 until 3 samples, then the estimate, moved at most +-MaxShift from 0.5. */
	float Bounded(float MaxShift = 0.15f) const
	{
		return EpisodeCount < 3 ? 0.5f : 0.5f + FMath::Clamp(Estimate() - 0.5f, -MaxShift, MaxShift);
	}
};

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
	/** InteractEnvironment: the object (SubAction = EEnemyEnvironmentAction). */
	TWeakObjectPtr<AActor> InteractTarget;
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
	/** The player is in the light of a flare, where this Enemy does not go. */
	bool bPlayerInLight = false;
	/** False for a while after a retreat that found no cover. */
	bool bRetreatAllowed = true;
	bool bHasAmbushCandidate = false;
	bool bHasRevealCandidate = false;
	bool bHasRetreatCandidate = false;
	bool bHasEnvironmentOffer = false;

	float LocationConfidence01 = 0.f; // P
	float LocalDarkness01 = 0.5f;     // D
	float CoverQuality01 = 0.f;       // K
	float ExpectedEncounter01 = 0.f;  // E
	float Risk01 = 0.f;               // R
	float SelfConfidence01 = 0.6f;    // C
	float Opportunity01 = 0.f;        // O
	float PursuitEstimate01 = 0.5f;   // T
	float PlayerAggression01 = 0.5f;  // A
	float EnvironmentBenefit01 = 0.f; // Benefit of the best known object action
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
	float CooldownUntil[EnemyStrategyCount] = {};
	/** Last deception used; the same one is never used twice in a row (4-4). */
	EEnemyStrategy LastDeceive = EEnemyStrategy::None;

	void NoteUse(EEnemyStrategy Strategy) { UseCount[static_cast<int32>(Strategy)] += 1.f; }
	void NoteFailure(EEnemyStrategy Strategy, float Until) { FailureUntil[static_cast<int32>(Strategy)] = Until; }
	void NoteCooldown(EEnemyStrategy Strategy, float Until) { CooldownUntil[static_cast<int32>(Strategy)] = Until; }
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
	FPS_BORANAGAJIN_API FString ReactionName(EEnemyObservedReaction Reaction);
}

inline bool IsEnemyDeceiveStrategy(EEnemyStrategy Strategy)
{
	return Strategy == EEnemyStrategy::Feint || Strategy == EEnemyStrategy::FakeRetreat ||
		Strategy == EEnemyStrategy::Reveal;
}
