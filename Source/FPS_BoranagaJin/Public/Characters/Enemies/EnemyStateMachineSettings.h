#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Characters/Enemies/EnemyAttackSettings.h"
#include "Characters/Enemies/EnemyCabinetSettings.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "EnemyStateMachineSettings.generated.h"

/**
 * Tunable values used by UEnemyStateMachineComponent.
 * One DataTable row can be shared by many enemy instances.
 * Runtime memory/state and level Actor pointers are intentionally excluded.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyStateMachineSettings : public FTableRowBase
{
    GENERATED_BODY()
public:

    // State-dependent movement speeds (cm/s). One value per EEnemyStateType,
    // with CombatDodgeMovementSpeed as a specialized Chase speed.
    /** Enable state-dependent movement speed. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds")
    bool bEnableStateMovementSpeed = true;

    /** Smooth transition between movement speeds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds")
    bool bInterpolateStateMovementSpeed = false;

    /** Instantly apply speed for idle/attack/hide/recover/dead. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds")
    bool bInstantApplyStationarySpeed = true;

    /** FInterpTo speed for smooth transition. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float StateMovementSpeedInterpRate = 8.f;

    /** Global DataTable speed scale. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float StateMovementSpeedScale = 1.f;

    /** Idle. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float IdleMovementSpeed = 0.f;

    /** Patrol. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float PatrolMovementSpeed = 260.f;

    /** Chase normal. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float ChaseMovementSpeed = 480.f;

    /** Chase + active zigzag waypoint. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float CombatDodgeMovementSpeed = 520.f;

    /** Attack. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float AttackMovementSpeed = 0.f;

    /** Investigate. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float InvestigateMovementSpeed = 320.f;

    /** TrackBlood. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float TrackBloodMovementSpeed = 300.f;

    /** Flee. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float FleeMovementSpeed = 580.f;

    /** Hide. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float HideMovementSpeed = 0.f;

    /** Recover. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float RecoverMovementSpeed = 0.f;

    /** Dead. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float DeadMovementSpeed = 0.f;

    /** EvadeImpact. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float EvadeImpactMovementSpeed = 620.f;

    /** BreachDoor approach. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
    float BreachDoorMovementSpeed = 230.f;

    // Common - Target
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Common - Target")
    float TargetMemoryDuration = 3.f;

    // Combat - Stamina
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack - Stamina")
    float AttackStaminaCost = 20.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Stamina")
    float ChaseStaminaCostPerSecond = 5.f;

    // After running out of stamina, Chase resumes only at this stamina ratio
    // (close-range engage and fresh damage still force Chase).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Stamina", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float ChaseResumeStaminaPercent = 0.35f;

    // Damage taken within this many seconds forces Chase from remembered sight.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Stamina", meta = (ClampMin = "0.0"))
    float ForcedEngageAfterDamageWindow = 3.f;

    // Idle
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle", meta = (ClampMin = "0.0"))
    float IdleToPatrolTime = 4.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle")
    TArray<float> IdleLookYawOffsets =
    {
        -60.f,
        0.f,
        60.f,
        0.f
    };

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle")
    float IdleLookRotationRate = 120.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle")
    float IdleLookAcceptanceAngle = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle")
    float IdleLookWaitTimeMin = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Idle")
    float IdleLookWaitTimeMax = 1.8f;

    // Patrol
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
    float PatrolWaitTime = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
    float PatrolAcceptanceRadius = 100.f;

    /** No patrol point can be reached (closed doors): walk to random points this far around instead. 0: stand still. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol", meta = (ClampMin = "0.0", Units = "cm"))
    float PatrolRoamRadius = 1500.f;

    // BreachDoor
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor")
    bool bEnableDoorBreach = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor")
    bool bAllowGunshotInvestigationDoorBreach = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor")
    bool bAllowLightInvestigationDoorBreach = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "500.0"))
    float DoorBreachDetectionRadius = 750.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "0.1"))
    float DoorBreachSearchInterval = 0.45f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "0.1"))
    float DoorBreachStallDuration = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "10.0"))
    float DoorBreachStallProgressDistance = 45.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "1.0"))
    float DoorBreachDetourRatio = 1.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "20.0"))
    float DoorBreachAttackReach = 170.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "10.0"))
    float DoorBreachApproachOffset = 105.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "10.0"))
    float DoorBreachApproachAcceptance = 65.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "0.1"))
    float DoorBreachMoveRequestInterval = 0.85f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "1.0"))
    float DoorBreachMaximumDuration = 12.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor", meta = (ClampMin = "0.0"))
    float DoorBreachFailureCooldown = 5.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreachDoor")
    bool bDrawDoorBreachDebug = false;

    // Door open: use the control panel of a door in the way. BreachDoor is only for doors without a usable panel.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen")
    bool bEnableDoorOpen = true;

    /** How far ahead on its path the Enemy reacts to a closed door. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen", meta = (ClampMin = "100.0", Units = "cm"))
    float DoorOpenTriggerDistance = 350.f;

    /** From the Enemy's center to the panel, horizontally. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen", meta = (ClampMin = "80.0", Units = "cm"))
    float DoorOpenReach = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen", meta = (ClampMin = "0.0", Units = "s"))
    float DoorOpenPressDelay = 0.4f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen", meta = (ClampMin = "1.0", Units = "s"))
    float DoorOpenMaximumDuration = 8.f;

    /** A door that could not be opened is left to BreachDoor or another route for this long. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DoorOpen", meta = (ClampMin = "1.0", Units = "s"))
    float DoorOpenFailureCooldown = 10.f;

    // Investigate
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Investigate")
    float InvestigateAcceptanceRadius = 100.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Investigate")
    float InvestigateWaitTime = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Investigate", meta = (ClampMin = "1.0"))
    float InvestigateMaximumTravelTime = 12.f;

    // Perception - Hearing
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float CombatHearingRange = 3500.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float OccludedSoundMultiplier = 0.55f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float MinimumAudibility = 0.06f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotMinimumEstimateError = 120.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotMaximumEstimateError = 800.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotMemoryDuration = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotMoveRetargetInterval = 0.65f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotRetargetDistance = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float GunshotImpactFusionWeight = 0.25f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "0.0"))
    float GunshotImpactFusionMaxCorrection = 700.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "100.0"))
    float ImpactOnlyMinimumSourceEstimateDistance = 1200.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Hearing", meta = (ClampMin = "100.0"))
    float ImpactOnlyMaximumSourceEstimateDistance = 2200.f;

    // Perception - Light
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Light", meta = (ClampMin = "0.0"))
    float LightCueMemoryDuration = 7.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Light", meta = (ClampMin = "0.1"))
    float LightCueRetargetInterval = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Light", meta = (ClampMin = "20.0"))
    float LightCueRetargetDistance = 160.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Perception - Light", meta = (ClampMin = "0.0"))
    float LightCueMinimumMoveDistance = 80.f;

    // EvadeImpact
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "0.0"))
    float ImpactReactionRadius = 1500.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "0.0"))
    float ImpactSafeDistance = 1650.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "100.0"))
    float ImpactEvadeSearchRadius = 1300.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "1", UIMin = "1"))
    int32 ImpactEvadeSampleCount = 20;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "10.0"))
    float ImpactEvadeAcceptanceRadius = 110.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "0.0"))
    float ImpactEvadeMinimumTime = 0.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "0.1"))
    float ImpactEvadeMaximumTime = 6.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "EvadeImpact", meta = (ClampMin = "0.0"))
    float ImpactNoiseCooldown = 0.35f;

    // Chase - Direct Pursuit
    // Overrides impact evasion and zigzag only while a player is confirmed
    // visible and close enough. Defensive states and door breaching retain
    // their normal priorities.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Direct Pursuit")
    bool bPrioritizeDirectChaseWhenClose = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Direct Pursuit",
        meta = (ClampMin = "0.0", UIMin = "0.0", Units = "cm"))
    float DirectChaseOverrideDistance = 600.f;

    // Chase - Player Position Memory (cm, seconds)
    /** Minimum gap between requests while chasing an estimated position. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Player Memory", meta = (ClampMin = "0.1"))
    float PlayerMemoryMoveRequestInterval = 0.85f;

    /** Minimum change to the remembered search goal before requesting a new path. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Player Memory", meta = (ClampMin = "10.0"))
    float PlayerMemoryRetargetDistance = 150.f;

    /** Distance at which the enemy waits at an estimated destination. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Player Memory", meta = (ClampMin = "20.0"))
    float PlayerMemoryAcceptanceRadius = 110.f;

    /** Draw currently remembered location / pursuit mode in PIE. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Player Memory")
    bool bDrawPlayerMemoryDebug = false;

    // Chase - Hit Reaction (temporary damage-induced speed reduction)
    // The reaction only works during ordinary Chase, never during an active
    // navigated zigzag waypoint. No AI MoveTo is canceled or reissued.
    /** Master switch for a short hit reaction while Chase is active. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bEnableChaseHitReaction = true;

    /** React to EGameDamageType::Bullet. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bChaseHitReactToBulletDamage = true;

    /** Compatibility with existing AProjectile paths that currently report Melee. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bChaseHitReactToMeleeDamage = true;

    /** Optionally react to explosion damage. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bChaseHitReactToExplosionDamage = false;

    /** Instantly zero current movement velocity while retaining the current MoveTo path. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bChaseHitStopVelocityOnImpact = true;

    /** Minimum ACTUALLY applied damage to trigger the reaction. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
    float ChaseHitMinimumDamage = 1.f;

    /** Minimum spacing between new reactions; prevents automatic fire from freezing AI. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
    float ChaseHitReactionCooldown = 0.85f;

    /** Brief flinch phase in seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
    float ChaseHitStaggerDuration = 0.10f;

    /** Flinch-phase maximum walk speed multiplier. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float ChaseHitStaggerSpeedMultiplier = 0.10f;

    /** Reduced speed hold after flinch in seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
    float ChaseHitSlowdownDuration = 0.25f;

    /** Post-hit reduced maximum walk speed multiplier. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float ChaseHitSlowdownSpeedMultiplier = 0.50f;

    /** Smooth recovery from slowdown back to 1.0 in seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
    float ChaseHitRecoveryDuration = 0.40f;

    /** Log actual hit reaction trigger and skip by zigzag. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Hit Reaction")
    bool bLogChaseHitReaction = false;

    // Chase - Combat Dodge
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge")
    bool bEnableCombatZigzag = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.2"))
    float CombatDodgeThreatMemory = 2.8f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "100.0"))
    float CombatDodgeForwardStep = 430.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "50.0"))
    float CombatDodgeLateralStep = 370.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.25"))
    float CombatDodgeSideSwitchInterval = 0.95f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.2"))
    float CombatDodgeMinimumRepathInterval = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.2"))
    float CombatDodgeMaximumRepathInterval = 1.15f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "50.0"))
    float CombatDodgeTargetMoveRepathDistance = 420.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "20.0"))
    float CombatDodgeWaypointAcceptance = 95.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "50.0"))
    float CombatDodgeHazardRadius = 620.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.0"))
    float CombatDodgeImpactAwayBias = 480.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge", meta = (ClampMin = "0.2"))
    float CombatDodgeImpactMemory = 2.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Chase - Combat Dodge")
    bool bDrawCombatDodgeDebug = true;

    // Flee
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float FleeHealthThresholdPercent = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float BurstDamageThreshold = 35.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float BurstDamageWindow = 1.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float FleeSearchRadius = 1800.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    TArray<float> FleeSearchRadii =
    {
        600.f,
        1000.f,
        1500.f
    };

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float MinimumFleeDistanceFromPlayer = 200.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    float HideAcceptanceRadius = 120.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee")
    int32 HideLocationSampleCount = 12;

    /** Total running time of one retreat. After this the Enemy stops fleeing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee", meta = (ClampMin = "1.0", Units = "s"))
    float MaximumFleeTime = 12.f;

    /** No progress for this long: the hide location is given up. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee", meta = (ClampMin = "0.2", Units = "s"))
    float FleeStuckTime = 1.f;

    /** After a retreat without cover, fight or patrol this long before fleeing again. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flee", meta = (ClampMin = "0.0", Units = "s"))
    float FleeRetryCooldown = 6.f;

    // Hide
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hide")
    float MinimumHideTime = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hide")
    float MaximumHideTime = 8.f;

    // Recover
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recover")
    float RecoveryHealthPerSecond = 8.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Recover", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float RecoveryHealthCapPercent = 0.65f;

    // TrackBlood
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float BloodDetectionRadius = 700.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float BloodTrackAcceptanceRadius = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float BloodTrailLinkRadius = 1200.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float MaximumTrackableBloodAge = 25.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float BloodSearchInterval = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TrackBlood")
    float BloodTrailLostWaitTime = 2.f;

    // Patrol point selection: place matching Actor Tags on AEnemyPatrolPoint instances.
    // If no tags are provided, component instance PatrolPoints are used as before.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Patrol")
    TArray<FName> PatrolPointTags;

    /** Ladders, later walls, ceilings and vents (Docs/EnemyTraversal_Design.md). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traversal")
    FEnemyTraversalSettings Traversal;

    /** Cabinets the player may hide in (Docs/EnemyAI_Design.md 12.40). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet")
    FEnemyCabinetSettings Cabinet;

    /** Windup, blow and step forward (Docs/EnemyAI_Design.md 12.42). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion")
    FEnemyAttackSettings AttackMotion;

};
