#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Characters/Enemies/EnemyMachineSettings.h"
#include "EnemyStrategySettings.generated.h"

/**
 * Personality and tuning of the strategy layer (EnemyAI_Design.md 4.3, 5.2, 5.3, 6.1-6.3).
 * One row per creature type in DT_EnemyStrategy (rows Shadow / Trickster / Hunter).
 * Values are starting hypotheses for playtests, not final balance.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyStrategySettings : public FTableRowBase
{
	GENERATED_BODY()

	// ---- Switches ----
	/** Off = only Patrol / Investigate / DirectEngage / GenuineRetreat (legacy-like results). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategy")
	bool bEnableStealthStrategies = true;

	/** Off = no Feint / FakeRetreat / Reveal (Phase 4). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategy")
	bool bEnableDeceiveStrategies = true;

	/** Off by default: lights, doors and props are only used once a map is prepared (10.2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategy")
	bool bEnableEnvironmentalActions = false;

	/** Debug / Hunter: every sight goes straight to Chase. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Strategy")
	bool bAlwaysEngageOnSight = false;

	// ---- Personality [0,1] ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Personality", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Aggression = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Personality", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Patience = 0.7f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Personality", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RiskAversion = 0.5f;

	/** Taste for deception (Trickster high). Biases Feint / FakeRetreat / Reveal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Personality", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Cunning = 0.5f;

	/** Largest score change personality may make. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Personality", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float PersonalityInfluence = 0.15f;

	// ---- Strategy weights W_s ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightPatrol = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightInvestigate = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightObserve = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightStalk = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightAmbush = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightDirectEngage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightGenuineRetreat = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightFeint = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightFakeRetreat = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightReveal = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weights", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float WeightManipulateEnvironment = 1.f;

	// ---- Stabilization (5.3) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.1", Units = "s"))
	float DecisionInterval = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", Units = "s"))
	float MinimumPlanCommitTime = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SwitchUtilityMargin = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", ClampMax = "0.5"))
	float NearTieTolerance = 0.05f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RepeatPenaltyPerUse = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxRepeatPenalty = 0.24f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "1.0", Units = "s"))
	float RepeatMemorySeconds = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", Units = "s"))
	float CandidateFailureCooldown = 5.f;
	/** P below this never selects Observe / Stalk / Ambush on cover alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumCueConfidence = 0.2f;
	/** Sight safety net: no decision by then = Chase (2.5.3). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stabilization", meta = (ClampMin = "0.1", Units = "s"))
	float SightDecisionTimeout = 0.5f;

	// ---- Context ----
	/** Darkness assumed where no light was observed (no level light map yet). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Context", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AssumedDarkness = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Context", meta = (ClampMin = "100.0", Units = "cm"))
	float TacticalSearchRadius = 3000.f;

	// ---- Observe (6.1) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observe", meta = (ClampMin = "0.5", Units = "s"))
	float ObserveMinSeconds = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observe", meta = (ClampMin = "0.5", Units = "s"))
	float ObserveMaxSeconds = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observe", meta = (ClampMin = "0.0", Units = "cm"))
	float ObserveApproachDistance = 900.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Observe", meta = (ClampMin = "0.0", Units = "cm"))
	float ObserveRelocateMaxDistance = 600.f;

	// ---- Stalk (6.2) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "100.0", Units = "cm"))
	float StalkMinDistance = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "100.0", Units = "cm"))
	float StalkMaxDistance = 1400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "0.2", Units = "s"))
	float StalkRepathInterval = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "0.0", Units = "cm"))
	float StalkGoalChangeThreshold = 200.f;
	/** Player looking at the Enemy this long while it stalks = exposed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "0.1", Units = "s"))
	float StalkExposedSeconds = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stalk", meta = (ClampMin = "1.0", Units = "s"))
	float StalkMaxSeconds = 20.f;

	// ---- Creep (12.29) ----
	/** Off = never sneaks up on a player who turned away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep")
	bool bEnableCreep = true;
	/** The player looks at the Enemy within this angle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "deg"))
	float CreepLookAngle = 25.f;
	/** Looked at this long in total = they have met. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepContactSeconds = 0.5f;
	/** The meeting is forgotten this long after the last look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepContactMemory = 10.f;
	/** The player has turned away beyond this angle... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "deg"))
	float CreepTurnAngle = 100.f;
	/** ...for this long: the Enemy starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepTurnSeconds = 0.4f;
	/** Creeping, the Enemy freezes inside this angle... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "deg"))
	float CreepFreezeAngle = 60.f;
	/** ...and goes on beyond this one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "deg"))
	float CreepResumeAngle = 75.f;
	/** Stared at this long: jumps at a close player, else hides or gives up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.1", Units = "s"))
	float CreepCaughtSeconds = 1.5f;
	/** Frozen this long, it decides once whether to slip behind cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepReactSeconds = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "cm"))
	float CreepMinStartDistance = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "cm"))
	float CreepMaxStartDistance = 2000.f;
	/** Gives up when the player is farther away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "100.0", Units = "cm"))
	float CreepMaxDistance = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "1.0", Units = "cm/s"))
	float CreepSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.1", Units = "s"))
	float CreepRepathInterval = 0.5f;
	/** Without the time behind cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "1.0", Units = "s"))
	float CreepMaxSeconds = 20.f;
	/** From the end of one approach to the next. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepCooldown = 15.f;
	/** Seen from at least this far, it prefers cover to freezing. Nearer only when aimed at or hurt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "cm"))
	float CreepHideDistance = 900.f;
	/** Share of health below which it prefers cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0"))
	float CreepHideHealth = 0.5f;
	/** Longest way to a cover. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "100.0", Units = "cm"))
	float CreepHideMaxPath = 700.f;
	/** Time behind cover before it comes out again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepHideMinSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0.0", Units = "s"))
	float CreepHideMaxSeconds = 4.f;
	/** Times it slips behind cover in one approach. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Creep", meta = (ClampMin = "0"))
	int32 CreepMaxHides = 2;

	// ---- Relocate / Ambush (6.3) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambush", meta = (ClampMin = "0.5", Units = "s"))
	float AmbushMinWait = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambush", meta = (ClampMin = "0.5", Units = "s"))
	float AmbushMaxWait = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambush", meta = (ClampMin = "0.0", Units = "s"))
	float AmbushAlertDelay = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambush", meta = (ClampMin = "1.0", Units = "s"))
	float RelocateTimeout = 12.f;
	/** Ambush points closer than this to the seen player are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambush", meta = (ClampMin = "0.0", Units = "cm"))
	float AmbushMinDistanceFromPlayer = 500.f;

	// ---- Deceive (Phase 4, 6.5-6.7) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "s"))
	float FeintCooldown = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "s"))
	float FakeRetreatCooldown = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "s"))
	float RevealCooldown = 30.f;
	/** Feint starts only in this distance band (closer is a forced Chase anyway). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "cm"))
	float FeintMinStartDistance = 700.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "cm"))
	float FeintMaxStartDistance = 1600.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float FeintApproachMinSeconds = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float FeintApproachMaxSeconds = 2.f;
	/** The charge stops here, well outside the attack range. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "cm"))
	float FeintStopDistance = 350.f;
	/** Telegraph time before the feint breaks off (before any attack would commit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "s"))
	float FeintTelegraphSeconds = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float FeintWithdrawSeconds = 2.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FakeRetreatMinHealth = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "100.0", Units = "cm"))
	float FakeRetreatDistance = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float FakeRetreatHoldSeconds = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "1.0", Units = "s"))
	float FakeRetreatMaxSeconds = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "cm"))
	float RevealMinDistance = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "cm"))
	float RevealMaxDistance = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float RevealPauseMinSeconds = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.1", Units = "s"))
	float RevealPauseMaxSeconds = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "1.0", Units = "s"))
	float RevealMaxSeconds = 12.f;
	/** A pursuit seen during a fake retreat raises ambush value for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Deceive", meta = (ClampMin = "0.0", Units = "s"))
	float PursuitAmbushBonusSeconds = 15.f;

	// ---- Environment (Phase 5, 8.1) ----
	/** Objects are noticed within this distance, with a clear line of sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "cm"))
	float EnvironmentScanRadius = 2000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.1", Units = "s"))
	float EnvironmentScanInterval = 1.f;
	/** Any environment action is followed by this pause. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "s"))
	float EnvironmentCooldown = 20.f;
	/** A refused object (locked, protected) is not asked again for this long (P03). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "s"))
	float EnvironmentFailureCooldown = 30.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "1.0", Units = "s"))
	float EnvironmentApproachTimeout = 10.f;
	/** Warning (sound) before the action; P3~P5 cannot cut in from here until the result. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "s"))
	float EnvironmentTelegraphSeconds = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "s"))
	float EnvironmentConfirmSeconds = 0.6f;
	/** The object may not move farther than this from where it was offered (E01). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", Units = "cm"))
	float EnvironmentTargetMoveTolerance = 150.f;
	/** Creature resistance to gas and alarms: 1 ignores remembered hazards entirely. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HazardTolerance = 0.f;
	/** Tactical points in nodes remembered at least this dangerous are skipped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HazardAvoidThreshold = 0.6f;

	/** Turns generators and temperature regulators off and on (12.44). Not part of bEnableEnvironmentalActions. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Environment")
	FEnemyMachineSettings Machines;

	/**
	 * Fixes negative, NaN and reversed (Min > Max) values in place.
	 * Returns true when something had to change.
	 */
	bool Validate();

	/** Built-in rows for Shadow / Trickster / Hunter (4.3) when no DataTable is set. */
	static FEnemyStrategySettings MakePreset(FName PresetName);

	float GetWeight(uint8 StrategyIndex) const;
};
