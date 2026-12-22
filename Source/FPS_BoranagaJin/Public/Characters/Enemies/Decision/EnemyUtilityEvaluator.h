#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Decision/EnemyStrategyTypes.h"

struct FEnemyStrategySettings;

/**
 * Utility scoring without UObjects (EnemyAI_Design.md 5.2, 5.3):
 * hard filter -> base formula -> personality / repeat / failure -> hysteresis -> near-tie roll.
 */
struct FPS_BORANAGAJIN_API FEnemyUtilityEvaluator
{
	/** 5.2 base formulas, [0,1]. */
	static float BaseUtility(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context);

	/** Hard filter. nullptr = allowed, otherwise the reason it is excluded. */
	static const TCHAR* CheckRequirements(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context,
		const FEnemyStrategySettings& Settings);

	/** Personality bias, bounded by Settings.PersonalityInfluence. */
	static float PersonalityBias(EEnemyStrategy Strategy, const FEnemyStrategySettings& Settings);

	static bool IsStealthStrategy(EEnemyStrategy Strategy);

	/**
	 * Scores every strategy in CandidateMask (bit = 1 << strategy) and picks one.
	 * Keeps History.Current while it is allowed and either younger than the commit
	 * time or not beaten by SwitchUtilityMargin.
	 */
	static FEnemyDecisionResult Evaluate(const FEnemyDecisionContext& Context, const FEnemyStrategySettings& Settings,
		const FEnemyStrategyHistory& History, float Now, FRandomStream& Random, uint32 CandidateMask = ~0u);

	static constexpr uint32 Bit(EEnemyStrategy Strategy) { return 1u << static_cast<uint32>(Strategy); }
};
