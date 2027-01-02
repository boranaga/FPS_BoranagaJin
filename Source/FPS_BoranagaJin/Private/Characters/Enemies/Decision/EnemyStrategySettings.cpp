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
	Fix(Cunning, 0.f, 1.f, 0.5f, bChanged);
	Fix(PersonalityInfluence, 0.f, 0.5f, 0.15f, bChanged);

	Fix(WeightPatrol, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightInvestigate, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightObserve, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightStalk, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightAmbush, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightDirectEngage, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightGenuineRetreat, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightFeint, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightFakeRetreat, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightReveal, 0.f, 2.f, 1.f, bChanged);
	Fix(WeightManipulateEnvironment, 0.f, 2.f, 1.f, bChanged);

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

	Fix(CreepLookAngle, 0.0f, 180.0f, 25.f, bChanged);
	Fix(CreepContactSeconds, 0.0f, Big, 0.5f, bChanged);
	Fix(CreepContactMemory, 0.0f, Big, 10.f, bChanged);
	Fix(CreepTurnAngle, 0.0f, 180.0f, 100.f, bChanged);
	Fix(CreepTurnSeconds, 0.0f, Big, 0.4f, bChanged);
	Fix(CreepFreezeAngle, 0.0f, 180.0f, 60.f, bChanged);
	Fix(CreepResumeAngle, 0.0f, 180.0f, 75.f, bChanged);
	FixRange(CreepFreezeAngle, CreepResumeAngle, bChanged);
	Fix(CreepCaughtSeconds, 0.1f, Big, 1.5f, bChanged);
	Fix(CreepReactSeconds, 0.0f, Big, 0.3f, bChanged);
	Fix(CreepMinStartDistance, 0.0f, Big, 500.f, bChanged);
	Fix(CreepMaxStartDistance, 0.0f, Big, 2000.f, bChanged);
	FixRange(CreepMinStartDistance, CreepMaxStartDistance, bChanged);
	Fix(CreepMaxDistance, 100.0f, Big, 2500.f, bChanged);
	Fix(CreepSpeed, 1.0f, Big, 150.f, bChanged);
	Fix(CreepRepathInterval, 0.1f, Big, 0.5f, bChanged);
	Fix(CreepMaxSeconds, 1.0f, Big, 20.f, bChanged);
	Fix(CreepCooldown, 0.0f, Big, 15.f, bChanged);
	Fix(CreepHideDistance, 0.0f, Big, 900.f, bChanged);
	Fix(CreepHideHealth, 0.0f, 1.0f, 0.5f, bChanged);
	Fix(CreepHideMaxPath, 100.0f, Big, 700.f, bChanged);
	Fix(CreepHideMinSeconds, 0.0f, Big, 2.f, bChanged);
	Fix(CreepHideMaxSeconds, 0.0f, Big, 4.f, bChanged);
	FixRange(CreepHideMinSeconds, CreepHideMaxSeconds, bChanged);

	Fix(AmbushMinWait, 0.5f, Big, 4.f, bChanged);
	Fix(AmbushMaxWait, 0.5f, Big, 12.f, bChanged);
	FixRange(AmbushMinWait, AmbushMaxWait, bChanged);
	Fix(AmbushAlertDelay, 0.f, 5.f, 0.35f, bChanged);
	Fix(RelocateTimeout, 1.f, Big, 12.f, bChanged);
	Fix(AmbushMinDistanceFromPlayer, 0.f, Big, 500.f, bChanged);

	Fix(FeintCooldown, 0.f, Big, 20.f, bChanged);
	Fix(FakeRetreatCooldown, 0.f, Big, 35.f, bChanged);
	Fix(RevealCooldown, 0.f, Big, 30.f, bChanged);
	Fix(FeintMinStartDistance, 0.f, Big, 700.f, bChanged);
	Fix(FeintMaxStartDistance, 0.f, Big, 1600.f, bChanged);
	FixRange(FeintMinStartDistance, FeintMaxStartDistance, bChanged);
	Fix(FeintApproachMinSeconds, 0.1f, Big, 1.2f, bChanged);
	Fix(FeintApproachMaxSeconds, 0.1f, Big, 2.f, bChanged);
	FixRange(FeintApproachMinSeconds, FeintApproachMaxSeconds, bChanged);
	Fix(FeintStopDistance, 0.f, Big, 350.f, bChanged);
	Fix(FeintTelegraphSeconds, 0.f, 5.f, 0.25f, bChanged);
	Fix(FeintWithdrawSeconds, 0.1f, Big, 2.5f, bChanged);
	Fix(FakeRetreatMinHealth, 0.f, 1.f, 0.35f, bChanged);
	Fix(FakeRetreatDistance, 100.f, Big, 1000.f, bChanged);
	Fix(FakeRetreatHoldSeconds, 0.1f, Big, 4.f, bChanged);
	Fix(FakeRetreatMaxSeconds, 1.f, Big, 12.f, bChanged);
	Fix(RevealMinDistance, 0.f, Big, 800.f, bChanged);
	Fix(RevealMaxDistance, 0.f, Big, 1800.f, bChanged);
	FixRange(RevealMinDistance, RevealMaxDistance, bChanged);
	Fix(RevealPauseMinSeconds, 0.1f, Big, 1.f, bChanged);
	Fix(RevealPauseMaxSeconds, 0.1f, Big, 2.f, bChanged);
	FixRange(RevealPauseMinSeconds, RevealPauseMaxSeconds, bChanged);
	Fix(RevealMaxSeconds, 1.f, Big, 12.f, bChanged);
	Fix(PursuitAmbushBonusSeconds, 0.f, Big, 15.f, bChanged);

	Fix(EnvironmentScanRadius, 0.f, Big, 2000.f, bChanged);
	Fix(EnvironmentScanInterval, 0.1f, Big, 1.f, bChanged);
	Fix(EnvironmentCooldown, 0.f, Big, 20.f, bChanged);
	Fix(EnvironmentFailureCooldown, 0.f, Big, 30.f, bChanged);
	Fix(EnvironmentApproachTimeout, 1.f, Big, 10.f, bChanged);
	Fix(EnvironmentTelegraphSeconds, 0.f, 5.f, 0.5f, bChanged);
	Fix(EnvironmentConfirmSeconds, 0.f, 5.f, 0.6f, bChanged);
	Fix(EnvironmentTargetMoveTolerance, 0.f, Big, 150.f, bChanged);
	Fix(HazardTolerance, 0.f, 1.f, 0.f, bChanged);
	Fix(HazardAvoidThreshold, 0.f, 1.f, 0.6f, bChanged);

	const FEnemyMachineSettings Defaults;
	Fix(Machines.MaxDistance, 100.f, Big, Defaults.MaxDistance, bChanged);
	Fix(Machines.ReachHeight, 0.f, Big, Defaults.ReachHeight, bChanged);
	Fix(Machines.ApproachTimeout, 1.f, Big, Defaults.ApproachTimeout, bChanged);
	Fix(Machines.MinimumScore, 0.f, 1.f, Defaults.MinimumScore, bChanged);
	Fix(Machines.MinPlayerDistance, 0.f, Big, Defaults.MinPlayerDistance, bChanged);
	Fix(Machines.DarkHoldTime, 0.f, Big, Defaults.DarkHoldTime, bChanged);
	Fix(Machines.ColdHoldTime, 0.f, Big, Defaults.ColdHoldTime, bChanged);
	Fix(Machines.EnemyCooldown, 0.f, Big, Defaults.EnemyCooldown, bChanged);
	Fix(Machines.TurnOffCooldown, 0.f, Big, Defaults.TurnOffCooldown, bChanged);
	Fix(Machines.TurnOnCooldown, 0.f, Big, Defaults.TurnOnCooldown, bChanged);
	Fix(Machines.PlayerRestoredProtection, 0.f, Big, Defaults.PlayerRestoredProtection, bChanged);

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
		Settings.Cunning = 0.4f;
	}
	else if (PresetName == TEXT("Trickster"))
	{
		Settings.Aggression = 0.5f;
		Settings.Patience = 0.7f;
		Settings.RiskAversion = 0.45f;
		Settings.Cunning = 0.85f;
	}
	else if (PresetName == TEXT("Hunter"))
	{
		Settings.Aggression = 0.75f;
		Settings.Patience = 0.45f;
		Settings.RiskAversion = 0.35f;
		Settings.Cunning = 0.3f;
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
	case EEnemyStrategy::Feint:          return WeightFeint;
	case EEnemyStrategy::FakeRetreat:    return WeightFakeRetreat;
	case EEnemyStrategy::Reveal:         return WeightReveal;
	case EEnemyStrategy::ManipulateEnvironment: return WeightManipulateEnvironment;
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

	FString ReactionName(EEnemyObservedReaction Reaction)
	{
		const UEnum* Enum = StaticEnum<EEnemyObservedReaction>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Reaction)) : FString::FromInt(static_cast<int32>(Reaction));
	}

	FString ResultName(EEnemyPlanResult Result)
	{
		const UEnum* Enum = StaticEnum<EEnemyPlanResult>();
		return Enum ? Enum->GetNameStringByValue(static_cast<int64>(Result)) : FString::FromInt(static_cast<int32>(Result));
	}
}
