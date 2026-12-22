#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/Enemies/Decision/EnemyStrategyTypes.h"

namespace
{
	/** Clamp into [Min, Max]; NaN or infinity becomes Default. Reports changes. */
	void Fix(float& Value, float Min, float Max, float Default, bool& bChanged)
	{
		const float Fixed = FMath::IsFinite(Value) ? FMath::Clamp(Value, Min, Max) : Default;
		if (Fixed != Value || !FMath::IsFinite(Value))
		{
			Value = Fixed;
			bChanged = true;
		}
	}

	void FixRange(float& MinValue, float& MaxValue, bool& bChanged)
	{
		if (MinValue > MaxValue)
		{
			Swap(MinValue, MaxValue);
			bChanged = true;
		}
	}
}

bool FEnemyStrategySettings::Validate()
{
	bool bChanged = false;
	constexpr float Big = 1.e6f;

	Fix(Aggression, 0.f, 1.f, 0.5f, bChanged);
	Fix(Patience, 0.f, 1.f, 0.7f, bChanged);
	Fix(RiskAversion, 0.f, 1.f, 0.5f, bChanged);
	Fix(PersonalityInfluence, 0.f, 0.5f, 0.15f, bChanged);

	Fix(WeightPatrol, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightInvestigate, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightObserve, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightStalk, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightAmbush, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightDirectEngage, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightGenuineRetreat, 0.f, 2.f, 1.f, bChanged);

	Fix(DecisionInterval, 0.1f, 10.f, 0.5f, bChanged);
	Fix(MinimumPlanCommitTime, 0.f, 60.f, 2.f, bChanged);
	Fix(SwitchUtilityMargin, 0.f, 1.f, 0.12f, bChanged);
	Fix(NearTieTolerance, 0.f, 0.5f, 0.05f, bChanged);
	Fix(RepeatPenaltyPerUse, 0.f, 1.f, 0.08f, bChanged);
	Fix(MaxRepeatPenalty, 0.f, 1.f, 0.24f, bChanged);
	Fix(RepeatMemorySeconds, 1.f, Big, 30.f, bChanged);
	Fix(CandidateFailureCooldown, 0.f, Big, 5.f, bChanged);
	Fix(MinimumCueConfidence, 0.f, 1.f, 0.2f, bChanged);
	Fix(SightDecisionTimeout, 0.1f, 5.f, 0.5f, bChanged);

	Fix(AssumedDarkness, 0.f, 1.f, 0.6f, bChanged);
	Fix(TacticalSearchRadius, 100.f, Big, 3000.f, bChanged);

	Fix(ObserveMinSeconds, 0.5f, Big, 3.f, bChanged);
	Fix(ObserveMaxSeconds, 0.5f, Big, 10.f, bChanged);
	FixRange(ObserveMinSeconds, ObserveMaxSeconds, bChanged);
	Fix(ObserveApproachDistance, 0.f, Big, 900.f, bChanged);
	Fix(ObserveRelocateMaxDistance, 0.f, Big, 600.f, bChanged);

	Fix(StalkMinDistance, 100.f, Big, 600.f, bChanged);
	Fix(StalkMaxDistance, 100.f, Big, 1400.f, bChanged);
	FixRange(StalkMinDistance, StalkMaxDistance, bChanged);
	Fix(StalkRepathInterval, 0.2f, Big, 1.f, bChanged);
	Fix(StalkGoalChangeThreshold, 0.f, Big, 200.f, bChanged);
	Fix(StalkExposedSeconds, 0.1f, Big, 0.8f, bChanged);
	Fix(StalkMaxSeconds, 1.f, Big, 20.f, bChanged);

	Fix(AmbushMinWait, 0.5f, Big, 4.f, bChanged);
	Fix(AmbushMaxWait, 0.5f, Big, 12.f, bChanged);
	FixRange(AmbushMinWait, AmbushMaxWait, bChanged);
	Fix(AmbushAlertDelay, 0.f, 5.f, 0.35f, bChanged);
	Fix(RelocateTimeout, 1.f, Big, 12.f, bChanged);
	Fix(AmbushMinDistanceFromPlayer, 0.f, Big, 500.f, bChanged);

	return bChanged;
}

FEnemyStrategySettings FEnemyStrategySettings::MakePreset(FName PresetName)
{
	FEnemyStrategySettings Settings;
	if (PresetName == TEXT("Shadow"))
	{
		Settings.Aggression = 0.35f;
		Settings.Patience = 0.85f;
		Settings.RiskAversion = 0.65f;
	}
	else if (PresetName == TEXT("Trickster"))
	{
		Settings.Aggression = 0.5f;
		Settings.Patience = 0.7f;
		Settings.RiskAversion = 0.45f;
	}
	else if (PresetName == TEXT("Hunter"))
	{
		Settings.Aggression = 0.75f;
		Settings.Patience = 0.45f;
		Settings.RiskAversion = 0.35f;
	}
	return Settings;
}

float FEnemyStrategySettings::GetWeight(uint8 StrategyIndex) const
{
	switch (static_cast<EEnemyStrategy>(StrategyIndex))
	{
	case EEnemyStrategy::Patrol:         return WeightPatrol;
	case EEnemyStrategy::Investigate:    return WeightInvestigate;
	case EEnemyStrategy::Observe:        return WeightObserve;
	case EEnemyStrategy::Stalk:          return WeightStalk;
	case EEnemyStrategy::Ambush:         return WeightAmbush;
	case EEnemyStrategy::DirectEngage:   return WeightDirectEngage;
	case EEnemyStrategy::GenuineRetreat: return WeightGenuineRetreat;
	default:                             return 0.f;
	}
}

namespace EnemyStrategyText
{
	FString Name(EEnemyStrategy Strategy)
	{
		const UEnum* Enum = StaticEnum<EEnemyStrategy>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Strategy)) : FString::FromInt(static_cast<int32>(Strategy));
	}

	FString ResultName(EEnemyPlanResult Result)
	{
		const UEnum* Enum = StaticEnum<EEnemyPlanResult>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Result)) : FString::FromInt(static_cast<int32>(Result));
	}
}
