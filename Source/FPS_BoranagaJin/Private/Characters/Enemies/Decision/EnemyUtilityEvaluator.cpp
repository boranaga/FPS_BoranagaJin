#include "Characters/Enemies/Decision/EnemyUtilityEvaluator.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"

float FEnemyUtilityEvaluator::BaseUtility(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context)
{
	const float D = FMath::Clamp(Context.LocalDarkness01, 0.f, 1.f);
	const float K = FMath::Clamp(Context.CoverQuality01, 0.f, 1.f);
	const float P = FMath::Clamp(Context.LocationConfidence01, 0.f, 1.f);
	const float E = FMath::Clamp(Context.ExpectedEncounter01, 0.f, 1.f);
	const float R = FMath::Clamp(Context.Risk01, 0.f, 1.f);
	const float C = FMath::Clamp(Context.SelfConfidence01, 0.f, 1.f);
	const float O = FMath::Clamp(Context.Opportunity01, 0.f, 1.f);
	const float N = FMath::Clamp(Context.ClueConfidence01, 0.f, 1.f);
	const float H = FMath::Clamp(Context.SelfHealth01, 0.f, 1.f);
	const float A = FMath::Clamp(Context.PlayerAggression01, 0.f, 1.f);
	const float T = FMath::Clamp(Context.PursuitEstimate01, 0.f, 1.f);

	switch (Strategy)
	{
	case EEnemyStrategy::Patrol:         return 0.20f + 0.60f * (1.f - P);
	case EEnemyStrategy::Investigate:    return 0.45f * N + 0.35f * (1.f - P) + 0.20f * (1.f - R);
	case EEnemyStrategy::Observe:        return 0.35f * K + 0.30f * P + 0.20f * D + 0.15f * (1.f - R);
	case EEnemyStrategy::Stalk:          return 0.30f * D + 0.30f * P + 0.25f * K + 0.15f * (1.f - R);
	case EEnemyStrategy::Ambush:         return 0.25f * D + 0.30f * K + 0.30f * E + 0.15f * (1.f - R);
	case EEnemyStrategy::DirectEngage:   return (0.40f * C + 0.35f * O + 0.25f * P) * (1.f - 0.70f * R);
	case EEnemyStrategy::GenuineRetreat: return 0.45f * R + 0.35f * (1.f - H) + 0.20f * (1.f - C);
	case EEnemyStrategy::Feint:          return 0.35f * A + 0.25f * C + 0.25f * K + 0.15f * (1.f - R);
	case EEnemyStrategy::FakeRetreat:    return 0.35f * T + 0.30f * K + 0.20f * C + 0.15f * (1.f - R);
	case EEnemyStrategy::Reveal:         return 0.35f * K + 0.30f * P + 0.20f * C + 0.15f * (1.f - R);
	case EEnemyStrategy::ManipulateEnvironment:
		return 0.55f * FMath::Clamp(Context.EnvironmentBenefit01, 0.f, 1.f) + 0.25f * O + 0.20f * (1.f - R);
	default:                             return 0.f;
	}
}

bool FEnemyUtilityEvaluator::IsStealthStrategy(EEnemyStrategy Strategy)
{
	return Strategy == EEnemyStrategy::Observe || Strategy == EEnemyStrategy::Stalk ||
		Strategy == EEnemyStrategy::Ambush || Strategy == EEnemyStrategy::Creep;
}

const TCHAR* FEnemyUtilityEvaluator::CheckRequirements(EEnemyStrategy Strategy,
	const FEnemyDecisionContext& Context, const FEnemyStrategySettings& Settings)
{
	if (IsEnemyDeceiveStrategy(Strategy))
	{
		if (!Settings.bEnableDeceiveStrategies) { return TEXT("deceive off"); }
		if (Context.bImmediateDanger) { return TEXT("danger"); }
		if (Context.bCanAttack) { return TEXT("attack range"); }
		if (Context.bPlayerInLight) { return TEXT("player in light"); }
	}

	if (IsStealthStrategy(Strategy))
	{
		if (!Settings.bEnableStealthStrategies) { return TEXT("stealth off"); }
		if (Context.bImmediateDanger) { return TEXT("danger"); }
		if (Context.bCanAttack) { return TEXT("attack range"); }
		if (!Context.bSightConfirmed && Context.LocationConfidence01 < Settings.MinimumCueConfidence)
		{
			return TEXT("no lead");
		}
	}

	switch (Strategy)
	{
	case EEnemyStrategy::Patrol:
		return Context.bSightConfirmed ? TEXT("player in sight") : nullptr;

	case EEnemyStrategy::Investigate:
		if (Context.bSightConfirmed) { return TEXT("player in sight"); }
		return Context.bHasInvestigationClue || Context.bHasUsableBelief ? nullptr : TEXT("no clue");

	case EEnemyStrategy::Observe:
		return nullptr;

	case EEnemyStrategy::Stalk:
		if (!Context.bHasLastVisualMemory) { return TEXT("never seen"); }
		return Context.SelfStamina01 < 0.2f ? TEXT("stamina") : nullptr;

	case EEnemyStrategy::Creep:
		if (!Settings.bEnableCreep) { return TEXT("creep off"); }
		if (!Context.bSightConfirmed) { return TEXT("no contact"); }
		if (Context.bPlayerInLight) { return TEXT("player in light"); }
		if (Context.DistanceToTargetCm < Settings.CreepMinStartDistance || Context.DistanceToTargetCm > Settings.CreepMaxStartDistance) { return TEXT("distance"); }
		return Context.SelfStamina01 < 0.2f ? TEXT("stamina") : nullptr;

	case EEnemyStrategy::Ambush:
		if (!Context.bHasAmbushCandidate) { return TEXT("no ambush point"); }
		return Context.ExpectedEncounter01 <= 0.f ? TEXT("no expected encounter") : nullptr;

	case EEnemyStrategy::DirectEngage:
		if (!Context.bSightConfirmed && !Context.bHasLastVisualMemory) { return TEXT("no target"); }
		// The edge of the light is not safe.
		if (Context.bPlayerInLight && !Context.bCanAttack) { return TEXT("player in light"); }
		return Context.bChaseAllowed ? nullptr : TEXT("exhausted");

	case EEnemyStrategy::GenuineRetreat:
		if (!Context.bRetreatAllowed) { return TEXT("no cover lately"); }
		if (!Context.bSightConfirmed && !Context.bHasLastVisualMemory) { return TEXT("no threat"); }
		return Context.SelfHealth01 <= 0.35f || Context.Risk01 >= 0.8f ? nullptr : TEXT("not hurt");

	case EEnemyStrategy::ManipulateEnvironment:
		if (!Settings.bEnableEnvironmentalActions) { return TEXT("environment off"); }
		if (Context.bImmediateDanger) { return TEXT("danger"); }
		if (Context.bCanAttack) { return TEXT("attack range"); }
		return Context.bHasEnvironmentOffer ? nullptr : TEXT("no known object");

	case EEnemyStrategy::Feint:
		// A real, current encounter at a distance where a charge can be read and broken off.
		if (!Context.bSightConfirmed) { return TEXT("no contact"); }
		if (Context.DistanceToTargetCm < Settings.FeintMinStartDistance ||
			Context.DistanceToTargetCm > Settings.FeintMaxStartDistance) { return TEXT("distance"); }
		return Context.SelfHealth01 < 0.5f ? TEXT("health") : nullptr;

	case EEnemyStrategy::FakeRetreat:
		// Never a cover for a real retreat: enough health, a real encounter, somewhere to go.
		if (!Context.bSightConfirmed) { return TEXT("no contact"); }
		if (Context.SelfHealth01 <= Settings.FakeRetreatMinHealth) { return TEXT("really hurt"); }
		return Context.bHasRetreatCandidate ? nullptr : TEXT("no retreat point");

	case EEnemyStrategy::Reveal:
		if (!Context.bHasRevealCandidate) { return TEXT("no reveal point"); }
		if (Context.LocationConfidence01 < Settings.MinimumCueConfidence) { return TEXT("no lead"); }
		return Context.SelfHealth01 < 0.5f ? TEXT("health") : nullptr;

	default:
		return TEXT("unknown");
	}
}

float FEnemyUtilityEvaluator::PersonalityBias(EEnemyStrategy Strategy, const FEnemyStrategySettings& Settings)
{
	// Each trait moves a score by at most +-Influence around the neutral 0.5.
	const float Influence = Settings.PersonalityInfluence;
	const float Aggressive = (Settings.Aggression - 0.5f) * 2.f * Influence;
	const float Patient = (Settings.Patience - 0.5f) * 2.f * Influence;
	const float Careful = (Settings.RiskAversion - 0.5f) * 2.f * Influence;

	switch (Strategy)
	{
	case EEnemyStrategy::Observe:        return Patient * 0.7f + Careful * 0.3f;
	case EEnemyStrategy::Stalk:          return Patient * 0.5f;
	case EEnemyStrategy::Ambush:         return Patient;
	case EEnemyStrategy::DirectEngage:   return Aggressive - Careful * 0.5f;
	case EEnemyStrategy::GenuineRetreat: return Careful;
	case EEnemyStrategy::Feint:
	case EEnemyStrategy::FakeRetreat:
	case EEnemyStrategy::Reveal:         return (Settings.Cunning - 0.5f) * 2.f * Influence - Careful * 0.3f;
	case EEnemyStrategy::ManipulateEnvironment: return (Settings.Cunning - 0.5f) * Influence + (Settings.Patience - 0.5f) * Influence;
	default:                             return 0.f;
	}
}

FEnemyDecisionResult FEnemyUtilityEvaluator::Evaluate(const FEnemyDecisionContext& Context,
	const FEnemyStrategySettings& Settings, const FEnemyStrategyHistory& History, float Now,
	FRandomStream& Random, uint32 CandidateMask)
{
	FEnemyDecisionResult Result;
	Result.Scores.Reserve(EnemyStrategyCount);

	const FEnemyStrategyScore* Best = nullptr;
	for (int32 Index = 1; Index < EnemyStrategyCount; ++Index)
	{
		const EEnemyStrategy Strategy = static_cast<EEnemyStrategy>(Index);
		FEnemyStrategyScore& Score = Result.Scores.AddDefaulted_GetRef();
		Score.Strategy = Strategy;

		if (!(CandidateMask & Bit(Strategy)) || Strategy == EEnemyStrategy::Creep)
		{
			Score.bExcluded = true;
			Score.ExcludedReason = TEXT("not offered");
			continue;
		}
		if (const TCHAR* Reason = CheckRequirements(Strategy, Context, Settings))
		{
			Score.bExcluded = true;
			Score.ExcludedReason = Reason;
			continue;
		}
		if (Now < History.FailureUntil[Index])
		{
			Score.bExcluded = true;
			Score.ExcludedReason = TEXT("failure cooldown");
			continue;
		}
		if (Now < History.CooldownUntil[Index])
		{
			Score.bExcluded = true;
			Score.ExcludedReason = TEXT("cooldown");
			continue;
		}
		if (IsEnemyDeceiveStrategy(Strategy) && History.LastDeceive == Strategy && History.Current != Strategy)
		{
			Score.bExcluded = true;
			Score.ExcludedReason = TEXT("same deception twice");
			continue;
		}

		Score.Base = BaseUtility(Strategy, Context);
		const float Repeat = IsStealthStrategy(Strategy) || IsEnemyDeceiveStrategy(Strategy) ||
			Strategy == EEnemyStrategy::ManipulateEnvironment
			? FMath::Min(History.UseCount[Index] * Settings.RepeatPenaltyPerUse, Settings.MaxRepeatPenalty) : 0.f;
		const float Final = Settings.GetWeight(static_cast<uint8>(Index)) * Score.Base +
			PersonalityBias(Strategy, Settings) - Repeat;
		Score.Final = FMath::IsFinite(Final) ? FMath::Clamp(Final, 0.f, 1.f) : 0.f;
	}

	for (const FEnemyStrategyScore& Score : Result.Scores)
	{
		if (!Score.bExcluded && (!Best || Score.Final > Best->Final)) { Best = &Score; }
	}
	if (!Best) { return Result; }

	// Hysteresis: keep a still-valid plan unless it is young or clearly beaten.
	if (History.Current != EEnemyStrategy::None)
	{
		const FEnemyStrategyScore* Current = Result.Find(History.Current);
		if (Current && !Current->bExcluded)
		{
			const bool bYoung = Now - History.CurrentSince < Settings.MinimumPlanCommitTime;
			const bool bNotBeaten = Best->Final < Current->Final + Settings.SwitchUtilityMargin;
			if (bYoung || bNotBeaten)
			{
				Result.Chosen = History.Current;
				Result.bKeptCurrent = true;
				return Result;
			}
		}
	}

	// Light variety only among near ties; a clearly better strategy always wins.
	TArray<EEnemyStrategy, TInlineAllocator<EnemyStrategyCount>> Ties;
	for (const FEnemyStrategyScore& Score : Result.Scores)
	{
		if (!Score.bExcluded && Score.Final >= Best->Final - Settings.NearTieTolerance)
		{
			Ties.Add(Score.Strategy);
		}
	}
	if (Ties.Num() > 1)
	{
		Result.Chosen = Ties[Random.RandRange(0, Ties.Num() - 1)];
		Result.bNearTieRoll = true;
	}
	else
	{
		Result.Chosen = Best->Strategy;
	}
	return Result;
}
