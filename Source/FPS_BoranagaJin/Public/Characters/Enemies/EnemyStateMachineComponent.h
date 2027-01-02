#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/GameDamageType.h"
#include "EnemyStateType.h"
#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/Decision/EnemyStrategyTypes.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"
#include "Engine/DataTable.h"
#include "Navigation/PathFollowingComponent.h" // FAIRequestID, EPathFollowingResult
#include "Characters/Enemies/EnemyGazeTracker.h"
#include "Characters/Enemies/EnemyHitReactionTypes.h"
#include "Characters/Enemies/EnemyAttackSettings.h"
#include "Characters/Enemies/EnemyMeleeTypes.h"
#include "Characters/Enemies/EnemyCabinetSettings.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Objects/Gas/GasJet.h"
#include "EnemyStateMachineComponent.generated.h"

class AEnemyBase;
class AEnemyBaseAIController;
class AEnemyPatrolPoint;
struct FNavigationPath;

class UHealthComponent;
class UStaminaComponent;
class UAnimMontage;
class USoundBase;
class UEnemyAudioComponent;
class UEnemyMemoryComponent;
class UEnemyDecisionComponent;
struct FEnemyStrategySettings;

/** A plan submitted with SubmitIntent ended (EnemyAI_Design.md 2.5.6). */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEnemyPlanFinished, int32 /*PlanId*/, EEnemyPlanResult /*Result*/);
struct FEnemyEvidence;
class ABloodStainActor;
class AEnemyTacticalPoint;
class UEnemyTacticalSubsystem;
class ADestructibleDoor;
class ADoorControlPanel;
class APowerSwitchPanel;
class ADestructibleLadder;
class ADestructibleCabinet;
class AController;
class AEnemyCrawlPassage;
class AEnemyTraversalLink;
class ACharacterPlayer;
struct FEnemyStateMachineSettings;

enum class EEnemyIdleLookPhase : uint8
{
	Waiting,
	Rotating
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UEnemyStateMachineComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyStateMachineComponent();

	/** Select a DataTable and RowName (e.g. DT_EnemyStateMachine / Grunt). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Configuration",
		meta = (RowType = "/Script/FPS_BORANAGAJIN.EnemyStateMachineSettings"))
	FDataTableRowHandle StateMachineSettingsRow;

	/** Reapply values from the selected row (usually called only in BeginPlay). */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Configuration")
	bool ReloadSettingsFromDataTable();

private:
	void ResolvePatrolPointsFromDataTableTags(const TArray<FName>& PointTags);

protected:
	// ==== State movement speed (cm/s) ====
	// DataTable values are applied to these fields once at BeginPlay or on explicit reload.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds")
	bool bEnableStateMovementSpeed = true; // Enable state-dependent movement speed

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds")
	bool bInterpolateStateMovementSpeed = false; // Smooth transition between movement speeds

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds")
	bool bInstantApplyStationarySpeed = true; // Instantly apply speed for idle/attack/hide/recover/dead

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float StateMovementSpeedInterpRate = 8.f; // FInterpTo speed for smooth transition

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float StateMovementSpeedScale = 1.f; // Global DataTable speed scale

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float IdleMovementSpeed = 0.f; // Idle

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float PatrolMovementSpeed = 260.f; // Patrol

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float ChaseMovementSpeed = 480.f; // Chase normal

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float CombatDodgeMovementSpeed = 520.f; // Chase + active zigzag waypoint

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float AttackMovementSpeed = 0.f; // Attack

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float InvestigateMovementSpeed = 320.f; // Investigate

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float TrackBloodMovementSpeed = 300.f; // TrackBlood

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float FleeMovementSpeed = 580.f; // Flee

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float HideMovementSpeed = 0.f; // Hide

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float RecoverMovementSpeed = 0.f; // Recover

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float DeadMovementSpeed = 0.f; // Dead

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float EvadeImpactMovementSpeed = 620.f; // EvadeImpact

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Movement - State Speeds", meta = (ClampMin = "0.0"))
	float BreachDoorMovementSpeed = 230.f; // BreachDoor approach

	// Chase - Hit Reaction settings (overridden by EnemyStateMachineSettings DataTable).
	/** Master switch for a short hit reaction while Chase is active. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bEnableChaseHitReaction = true;

	/** React to EGameDamageType::Bullet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bChaseHitReactToBulletDamage = true;

	/** Compatibility with existing AProjectile paths that currently report Melee. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bChaseHitReactToMeleeDamage = true;

	/** Optionally react to explosion damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bChaseHitReactToExplosionDamage = false;

	/** Instantly zero current movement velocity while retaining the current MoveTo path. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bChaseHitStopVelocityOnImpact = true;

	/** Minimum ACTUALLY applied damage to trigger the reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
	float ChaseHitMinimumDamage = 1.f;

	/** Minimum spacing between new reactions; prevents automatic fire from freezing AI. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
	float ChaseHitReactionCooldown = 0.85f;

	/** Brief flinch phase in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
	float ChaseHitStaggerDuration = 0.10f;

	/** Flinch-phase maximum walk speed multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChaseHitStaggerSpeedMultiplier = 0.10f;

	/** Reduced speed hold after flinch in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
	float ChaseHitSlowdownDuration = 0.25f;

	/** Post-hit reduced maximum walk speed multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChaseHitSlowdownSpeedMultiplier = 0.50f;

	/** Smooth recovery from slowdown back to 1.0 in seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction", meta = (ClampMin = "0.0"))
	float ChaseHitRecoveryDuration = 0.40f;

	/** Log actual hit reaction trigger and skip by zigzag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Hit Reaction")
	bool bLogChaseHitReaction = false;

private:
	// This is runtime-only; initialize once from the pawn's CharacterMovement.
	float InitialCharacterMaxWalkSpeed = 0.f;
	bool bHasCapturedOriginalMovementSpeed = false;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "Movement - Runtime")
	float RuntimeMovementSpeedMultiplier = 1.f;

	// Transient hit-reaction state: only one window at a time, no extra timers.
	bool bChaseHitReactionActive = false;
	float ChaseHitReactionStartTime = -BIG_NUMBER;
	float LastChaseHitReactionTime = -BIG_NUMBER;

	bool IsZigzagChaseMovementActive() const;
	float GetChaseHitSpeedMultiplier() const;
	void TryStartChaseHitReaction(float AppliedDamage, EGameDamageType DamageType);
	void ClearChaseHitReaction();

	float SelectBaseMovementSpeed(EEnemyStateType State) const;
	bool IsStationaryMovementState(EEnemyStateType State) const;
	void ApplyStateMovementSpeed(float DeltaTime, bool bForceImmediate = false);

public:
	/** True only during an active normal-Chase hit reaction; never during zigzag. */
	UFUNCTION(BlueprintPure, Category = "Enemy|Movement")
	bool IsChaseHitReactionActive() const;

	/** State-specific target speed after DataTable and runtime multipliers. */
	UFUNCTION(BlueprintPure, Category = "Enemy|Movement")
	float GetDesiredStateMovementSpeed() const;

	/** Actual CharacterMovement MaxWalkSpeed, which may still be interpolating. */
	UFUNCTION(BlueprintPure, Category = "Enemy|Movement")
	float GetAppliedMovementSpeed() const;

	/** Optional modifier for stamina, damage debuffs or temporary buffs. Not saved in DT. */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Movement")
	void SetRuntimeMovementSpeedMultiplier(float NewMultiplier);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	virtual void TickComponent(
		float DeltaTime,
		ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction
	) override;

private:
	UPROPERTY()
	TObjectPtr<AEnemyBase> Enemy;

	UPROPERTY()
	TObjectPtr<AEnemyBaseAIController> AIController;

	UPROPERTY()
	TObjectPtr<AActor> TargetActor;

	// Sight is authoritative. Heard sound never marks a target as visible.
	bool bTargetCurrentlyVisible = false;
	FVector LastSeenTargetLocation = FVector::ZeroVector;
	bool bHasLastSeenTargetLocation = false;

	// Last confirmed location is valid only until TargetMemoryDuration expires.
	// No live TargetActor position is used when sight is lost.
	float LastSeenTargetTime = -BIG_NUMBER;

	// Throttle movement requests to estimated positions. NOT part of the DataTable.
	bool bPlayerMemoryMoveIssued = false;
	float LastPlayerMemoryMoveTime = -BIG_NUMBER;
	FVector LastPlayerMemoryMoveGoal = FVector::ZeroVector;

	// Player memory requires a confirmed sighting; hearing/light hypotheses
	// NEVER become verified player memory or trigger Chase by themselves.
	bool GetRememberedPlayerLocation(FVector& OutLocation) const;
	// Save a hypothesis for Investigate, without registering its source Actor.
	void ProcessUnconfirmedInvestigationClue(const FVector& EstimatedLocation,
		float SignificantMoveDistance);
	void UpdatePlayerMemoryChase(float DeltaTime);
	void ResetPlayerMemoryMove();

	UPROPERTY(VisibleAnywhere, Category = "Enemy|State")
	EEnemyStateType CurrentState = EEnemyStateType::Idle;

	UPROPERTY(EditAnywhere, Category = "Target")
	float TargetMemoryDuration = 3.f;

	FTimerHandle TargetDurationTimerHandle;

	float LastAttackTime = -999.f;

	// <AudioComponent>
private:
	UPROPERTY()
	TObjectPtr<UEnemyAudioComponent> EnemyAudioComponent;
	// <Stamina and Health>
private:
	UPROPERTY()
	TObjectPtr<UHealthComponent> HealthComponent;

	UPROPERTY()
	TObjectPtr<UStaminaComponent> StaminaComponent;

	UPROPERTY(EditAnywhere, Category = "Enemy|Stamina")
	float AttackStaminaCost = 20.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Stamina")
	float ChaseStaminaCostPerSecond = 5.f;

	// <Idle>
#pragma region Idle
private:
	FTimerHandle IdleToPatrolTimerHandle;
	UPROPERTY(EditAnywhere, Category = "Enemy|Idle", meta = (ClampMin = "0.0"))
	float IdleToPatrolTime = 4.f;

	FRotator IdleBaseRotation = FRotator::ZeroRotator;
	FRotator IdleTargetRotation = FRotator::ZeroRotator;

	int32 IdleLookDirectionIndex = 0;

	EEnemyIdleLookPhase IdleLookPhase = EEnemyIdleLookPhase::Waiting;

	float IdlePhaseStartTime = 0.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Idle")
	TArray<float> IdleLookYawOffsets =
	{
		-60.f,
		0.f,
		60.f,
		0.f
	};

	UPROPERTY(EditAnywhere, Category = "Enemy|Idle")
	float IdleLookRotationRate = 120.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Idle")
	float IdleLookAcceptanceAngle = 2.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Idle")
	float IdleLookWaitTimeMin = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Idle")
	float IdleLookWaitTimeMax = 1.8f;

	float CurrentIdleLookWaitTime = 1.f;
private:
	void OnIdleFinished();

	void BeginIdleLook();
	void UpdateIdleLook(float DeltaTime);
	void SelectNextIdleLookDirection();
	bool HasReachedIdleLookRotation() const;

	//void SetOrientRotationToMovement(bool bEnable);
#pragma endregion
// <Patrol Point>
private:
	UPROPERTY(EditInstanceOnly, Category = "Enemy|Patrol")
	TArray<AEnemyPatrolPoint*> PatrolPoints;

	UPROPERTY(EditAnywhere, Category = "Enemy|Patrol")
	float PatrolWaitTime = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Patrol")
	float PatrolAcceptanceRadius = 100.f;

	/** No patrol point can be reached (closed doors): walk to random points this far around instead. 0: stand still. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Patrol", meta = (ClampMin = "0.0", Units = "cm"))
	float PatrolRoamRadius = 1500.f;

	int32 CurrentPatrolIndex = 0;

	bool bIsWaitingAtPatrolPoint = false;

	/** NavMesh point of the current patrol move: a patrol point, or a roam point. */
	FVector PatrolGoal = FVector::ZeroVector;
	bool bHasPatrolGoal = false;
	bool bPatrolRoaming = false;
	bool bPatrolBlockedLogged = false;
	float LastPatrolMoveTime = -BIG_NUMBER;
	TMap<int32, float> PatrolPointBlockedUntil;
	float PatrolProgressTime = 0.f;
	FVector PatrolProgressLocation = FVector::ZeroVector;

	FTimerHandle PatrolWaitTimerHandle;

public:
	void SetTarget(AActor* NewTarget);
	void ClearTarget();
	AActor* GetTrackedTarget() const { return TargetActor.Get(); }
	/** Confirmed by UAISense_Sight only; a light cue never sets this flag. */
	bool IsTargetCurrentlyVisible() const { return bTargetCurrentlyVisible; }

	/** Only confirmed sight or an unexpired LAST VISUAL sighting permits Chase.
	 *  Hearing and player-light estimates are INVESTIGATE clues, not target memory. */
	UFUNCTION(BlueprintPure, Category = "Enemy|Target Memory")
	bool HasPriorityPlayerPositionMemory() const;

	/** Returns visible Actor location or an unexpired last-seen location only. */
	UFUNCTION(BlueprintCallable, Category = "Enemy|Target Memory")
	bool GetPriorityPlayerMemoryLocation(FVector& OutLocation) const;

	void OnTargetFound();
	void OnTargetMissed();

	/** The only way to change state (EnemyAI_Design.md 2.5.2). Returns true when the state changed. */
	bool RequestStateTransition(EEnemyStateType NewState, EEnemyTransitionReason Reason,
		EEnemyTransitionPriority Priority, int32 PlanId = INDEX_NONE);
	/** Sight path from the AIController: Chase unless stamina is spent and no forced engage applies. */
	bool RequestChaseFromSight();
	/** Ordinary sound (footsteps, reload) copied into the memory as Hearing evidence. */
	void RememberHeardClue(const FVector& Location, float Strength);
	EEnemyStateType GetCurrentState() const;

	/** Pure transition rule, kept static so it can be tested without a world. */
	static bool IsTransitionAllowed(EEnemyStateType From, EEnemyStateType To,
		EEnemyTransitionPriority Priority);
	const FEnemyTransitionLog& GetTransitionLog() const { return TransitionLog; }
	bool HasEnteredInitialState() const { return bInitialStateEntered; }
	bool IsChaseExhausted() const { return bChaseExhausted; }
	/** Arrival rule of Patrol: floor distance from the feet, same floor. */
	static bool HasReachedPatrolGoal(const FVector& Feet, const FVector& Goal, float Radius);
	/** Where path following may end a move: acceptance plus its share of the capsule, with a small tolerance. */
	static float CalculateMoveStopDistance(float MoveAcceptanceRadius, float CapsuleRadius);
	bool IsIdleTimerActive() const;

	/** Strategy layer switch. Off = the legacy FSM, unchanged (EnemyAI_Design.md 2.5.6). */
	UFUNCTION(BlueprintPure, Category = "Enemy|Strategic AI")
	bool IsStrategicModeActive() const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Strategic AI")
	bool bEnableStrategicAI = false;

	// ---- Strategy plans (Phase 3) ----
	/** Start a Decision plan (P5). Rejects stale plan ids and anything outside strategic mode. */
	bool SubmitIntent(const FEnemyActionIntent& Intent);
	const FEnemyActionIntent& GetActiveIntent() const { return ActiveIntent; }
	FOnEnemyPlanFinished OnPlanFinished;
	/** States only the strategy layer enters and leaves (Observe / Stalk / Relocate / AmbushWait). */
	static bool IsStrategyOwnedState(EEnemyStateType State);

	/** Asked by the door's NavMesh link: paths of this Enemy may lead through the closed door now. */
	bool CanPlanPathThroughDoor(const ADestructibleDoor* Door) const;
	/** The Enemy is on its way to a door panel, presses it or waits for the door. The state is only paused. */
	bool IsOpeningDoor() const { return DoorOpenStep != EEnemyDoorOpenStep::None; }
	/** One line for the debug displays, empty when no door is being opened. */
	FString DescribeDoorOpen() const;

	// ---- Ladders (EnemyStateMachineComponent_Traversal.cpp) ----
	/** Asked by the NavMesh link of the ladder: paths of this Enemy may lead over it now. */
	bool CanUseLadder(const ADestructibleLadder* Ladder) const;
	/** The same for a wall or a gap. */
	bool CanUseLink(const AEnemyTraversalLink* Link) const;
	/** The same for a vent (EnemyStateMachineComponent_Passage.cpp). */
	bool CanUsePassage(const AEnemyCrawlPassage* Passage) const;
	/** On a ladder or falling off it. The state is paused, and every change except death waits for the floor. */
	bool IsTraversing() const;
	/** Behaves so that it keeps low: stalks or creeps up. */
	bool IsSneaking() const;
	/** May the state climb walls now? */
	bool CanUseSurface() const;
	/** Pauses the state, climbs the wall in this direction and comes down again. bInAnyState: for tests. */
	bool StartWallClimb(const FVector& Direction, float Height, float HoldTime, bool bInAnyState = false);
	bool IsWaitingAtLadder() const { return bWaitingAtLadder; }
	/** To the ceiling (EnemyStateMachineComponent_Ceiling.cpp). HoldTime > 0: waits above Goal, 0: comes down near it. nullptr: on the way, otherwise why not. */
	const TCHAR* StartCeiling(const FVector& Goal, float HoldTime, bool bInAnyState = false);
	bool CanUseCeiling() const;
	/** While it sneaks and sees the player: where the player looks. */
	bool GetSightToAvoid(FVector& OutEyes, FVector& OutLook) const;
	const FEnemyTraversalSettings& GetTraversalSettings() const { return Traversal; }
	EEnemyLadderPursuit GetLadderPursuit() const;
	/** One line for the debug displays, empty on the floor. */
	FString DescribeTraversal() const;
	bool IsSightDecisionPending() const { return bSightDecisionPending; }
	/** A sound or other clue arrived while a strategy state runs: let Decision rethink. */
	void RequestStrategyEvaluation(EEnemyTransitionReason Reason);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float ObserveMovementSpeed = 120.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float StalkMovementSpeed = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float RelocateMovementSpeed = 360.f;

	/** Deceive (Phase 4): Feint charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float FeintMovementSpeed = 520.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float FakeRetreatMovementSpeed = 420.f;

	/** Deceive (Phase 4): slow walk into view for Reveal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float RevealMovementSpeed = 160.f;

	/** InteractEnvironment (Phase 5): walk to a light, door or prop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Movement Speed", meta = (ClampMin = "0.0", Units = "cm/s"))
	float InteractEnvironmentMovementSpeed = 230.f;

	/** True from the warning until the result is known: only P0~P2 may interrupt (5-2). */
	bool IsEnvironmentActionCommitted() const { return bEnvironmentCommitted; }

	/** Deceive phase for debug and animation (meaning depends on the sub-action). */
	uint8 GetDeceivePhase() const { return DeceivePhase; }

	bool IsInDefensiveState() const;
	void NotifyThreatSeen(AActor* SeenThreat);

	/** A flashbang went off in view (EnemyStateMachineComponent_Flash.cpp). bStun: it also stands still and cannot attack. */
	void ApplyFlashBlind(float Duration, bool bStun);
	bool IsFlashBlind() const;
	bool IsFlashStunned() const { return bFlashStunned; }

	/** Gas shot out of a new hole in a pipe and hit the body (EnemyStateMachineComponent_Gas.cpp). LeakAge: seconds since the hole. */
	void ApplyGasBurst(const FGasJet& Jet, float LeakAge);
	bool CanBeSurprisedByGas(float LeakAge) const;
	bool IsGasBlind() const;
	bool IsGasPanicking() const { return bGasPanicking; }

	/** A noise of the player at this place (EnemyStateMachineComponent_Cabinet.cpp). true: it came from a cabinet, and the Enemy goes there. */
	bool NotifyCabinetNoise(const FVector& Location, bool bDoor);
	const FEnemyCabinetSettings& GetCabinetSettings() const { return Cabinet; }
	/** Has hold of the player in the cabinet. */
	bool IsPullingPlayer() const;
	/** The button under a hand that presses a panel now: of a machine (12.44) or of a door (12.14). */
	bool GetPressHand(FVector& OutPlace, bool& bOutRight) const;
	/** For the debug panel: which machine it turns off or on. Empty when it does not. */
	FString DescribeMachineAction() const;
	/** Where its hands are on the door or the player (world space). */
	bool GetCabinetHands(FVector& OutLeft, FVector& OutRight, bool& bOutLeft, bool& bOutRight) const;
	/** One line for the debug displays, empty in other states. */
	FString DescribeCabinetSearch() const;

	/** The blow it strikes now (EnemyStateMachineComponent_Attack.cpp). */
	const FEnemyAttackAction& GetAttackAction() const { return AttackAction; }
	/** Winds up or strikes. The state pauses meanwhile. */
	bool IsStriking() const;
	/** One line for the debug displays, empty when it does not attack. */
	FString DescribeAttack() const;

	/** Sneaks up on a player who turned away (EnemyStateMachineComponent_Creep.cpp). */
	bool IsCreeping() const;
	/** One word for the debug displays, empty when it does not creep. */
	FString DescribeCreep() const;
	const FEnemyGazeTracker& GetGaze() const { return Gaze; }

	/** Steps out of the line of the player's gun (EnemyStateMachineComponent_AimDodge.cpp). */
	bool IsAimDodging() const { return bAimDodging; }
	/** A bullet hit this bone while flying along Direction (EnemyStateMachineComponent_HitReaction.cpp). */
	void NotifyBodyPartHit(FName Bone, const FVector& Direction);
	bool IsHitStaggering() const { return bHitStaggering; }

	/** A melee weapon of the player hit it (EnemyStateMachineComponent_Melee.cpp). Also when it does no damage. */
	void NotifyMeleeHit(const struct FDamageParams& Damage);
	/** The player blocked its blow. */
	void NotifyAttackBlocked();
	const FEnemyMeleeSettings& GetMeleeSettings() const { return Melee; }
	void SetMeleeSettings(const FEnemyMeleeSettings& Settings) { Melee = Settings; }
	bool IsImmuneToMelee() const { return Melee.Response == EEnemyMeleeResponse::Immune; }
	/** Walking and running after hits on the legs. 1: unhurt. */
	float GetLegHitSpeedScale() const;
	/** Longer after hits on an arm. */
	float GetAttackCooldown() const;
	/** For the debug panel. Empty: nothing. */
	FString DescribeHitReaction() const;
	/** 0: does not feel aimed at. 1: dodges. */
	float GetAimNotice() const { return AimNotice; }

	/** The body caught fire (EnemyStateMachineComponent_Fire.cpp): leave the fire, then flee. */
	void NotifyCaughtFire(AActor* Fire);
	bool IsEvadingFire() const { return bEvadingFire; }
	bool IsWaitingForFire() const { return bWaitingForFire; }

	/** Light of a flare (EnemyStateMachineComponent_Flare.cpp). */
	bool IsEvadingLight() const { return bEvadingLight; }
	bool IsWaitingForLight() const { return bWaitingForLight; }
	bool IsIgnoringLight() const;
	/** A place this Enemy keeps away from now. */
	bool IsLightAvoidedAt(const FVector& FloorPoint) const;
	/** The player is in such a place, as far as this Enemy knows. */
	bool IsKnownPlayerInLight() const;

	// Called by AIController after UAISense_Hearing detects the sound. Never assigns TargetActor.
	void NotifyGunshotHeard(const FVector& SoundLocation, float Loudness, float MaxRange,
		const AActor* NoiseInstigator = nullptr);
	/** Called by AIController after it has visually observed a player-operated light.
	 * SourceActor is intentionally not a chase target. */
	void NotifyPlayerLightObserved(
		const FVector& EstimatedPosition, bool bEmitterDirectlyVisible,
		const AActor* SourceActor = nullptr);

	void NotifyProjectileImpactHeard(
		const FVector& ImpactLocation,
		const FVector& ProjectileTravelDirection,
		float Loudness,
		float MaxRange,
		bool bMayInferShooterFromDirection = true,
		const AActor* NoiseInstigator = nullptr);


private:
	void SetState(EEnemyStateType NewState);
	void ForceEnterInitialState(EEnemyStateType InitialState);
	void ReturnToPassiveBehavior(EEnemyTransitionReason Reason);

	FEnemyTransitionLog TransitionLog;
	bool bInitialStateEntered = false;

	// <Memory (Phase 1): every sense also copies what it observed into the memory>
	UPROPERTY()
	TObjectPtr<UEnemyMemoryComponent> MemoryComponent;
	int32 GunshotEpisode = 0;
	int32 LightCueEpisode = 0;
	void RememberEvidence(const FEnemyEvidence& Evidence);
	void RememberGunshotEstimate(float Audibility);

	// <Search: strategy-layer room search (Step 2-7), EnemyStateMachineComponent_Strategic.cpp>
	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "1.0", Units = "s"))
	float SearchBudgetSeconds = 20.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "1.0", Units = "s"))
	float SearchPointTimeout = 8.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "0.0", Units = "s"))
	float SearchLookAroundSeconds = 1.5f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "0.0", Units = "s"))
	float SearchFailedPointCooldown = 5.f;

	/** Belief confidence needed to start or keep searching. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SearchMinimumBeliefConfidence = 0.15f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "1", ClampMax = "8"))
	int32 SearchMaxPoints = 4;

	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "30.0", Units = "cm"))
	float SearchAcceptanceRadius = 120.f;

	/** Radius a finished look-around counts as cleared. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "50.0", Units = "cm"))
	float SearchClearRadius = 400.f;

	/** After a search ends with nothing, wait this long before another one. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Search", meta = (ClampMin = "0.0", Units = "s"))
	float SearchRepeatCooldown = 10.f;

	struct FSearchPoint
	{
		FVector Location = FVector::ZeroVector;
		FName NodeId = NAME_None;
		TWeakObjectPtr<AEnemyTacticalPoint> TacticalPoint;
		float Score = 0.f;
	};
	TArray<FSearchPoint> SearchPoints;
	int32 SearchPointIndex = INDEX_NONE;
	float SearchStartTime = 0.f;
	float SearchPointStartTime = 0.f;
	float SearchLookStartTime = 0.f;
	float LastSearchMoveTime = -BIG_NUMBER;
	float SearchCooldownUntil = -BIG_NUMBER;
	float SearchLookYawSign = 1.f;
	bool bSearchLooking = false;
	bool bSearchMoveFailed = false;
	bool bSearchEndPending = false;
	FAIRequestID SearchMoveRequestID;
	TMap<FName, float> SearchedNodeTimes;
	TMap<FName, float> FailedSearchNodeUntil;
	TWeakObjectPtr<AEnemyBaseAIController> MoveDelegateController;

	UEnemyTacticalSubsystem* GetTacticalSubsystem() const;
	bool CanStartSearch() const;
	void EnterSearch();
	void ExitSearch();
	void UpdateSearch(float DeltaTime);
	bool BuildSearchPoints();
	void BeginSearchPoint(int32 Index);
	void AdvanceSearchPoint(bool bReached);
	void EndSearch();
	void IssueSearchMove();
	void EnsureMoveDelegateBound();
	void HandleLocationMoveFinished(FAIRequestID RequestID, EPathFollowingResult::Type Result);

	// <Strategy plans and states (Phase 3), EnemyStateMachineComponent_Strategic.cpp>
	friend class UEnemyDecisionComponent;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyDecisionComponent> DecisionComponent;

	FEnemyActionIntent ActiveIntent;
	int32 HighestPlanId = INDEX_NONE;
	bool bSightDecisionPending = false;
	float SightDecisionPendingSince = 0.f;
	FAIRequestID StrategicMoveRequestID;
	bool bStrategicMoveFailed = false;
	float LastStrategicMoveTime = -BIG_NUMBER;
	FVector LastStrategicGoal = FVector::ZeroVector;
	float LastStrategicAcceptance = 60.f;

	float StrategyStateStartTime = 0.f;
	float StrategyStateDuration = 0.f;
	float LastStrategyEvaluationRequest = -BIG_NUMBER;
	FVector StalkGoal = FVector::ZeroVector;
	bool bHasStalkGoal = false;
	float StalkLookedAtSeconds = 0.f;
	float AmbushAlertStartTime = -1.f;
	float StrategyLastSeenTime = 0.f;
	bool CheckStrategyForcedEngage();

	const FEnemyStrategySettings& GetStrategySettings() const;
	void FinishActivePlan(EEnemyPlanResult Result);
	bool HandleSightAcquired(EEnemyTransitionReason Reason);
	/** Sight pending a decision: hold still, face the target, Chase after the timeout. Returns true while it holds. */
	bool UpdateSightDecisionPending(float DeltaTime);
	bool IsStrategyChaseAllowed() const;
	bool IsPlayerLookingAtEnemy(float CosineThreshold) const;
	bool IssueStrategicMove(const FVector& Goal, float AcceptanceRadius);
	/** Arrived = inside AcceptanceRadius, or where the last move to this goal is allowed to stop. */
	bool HasStrategicArrived(const FVector& Goal, float AcceptanceRadius) const;
	/** Farthest from its goal that a finished move can leave the Enemy. */
	float GetMoveStopDistance(float MoveAcceptanceRadius) const;

	void EnterStrategyState(EEnemyStateType State);
	void ExitStrategyState(EEnemyStateType State);
	void UpdateObserve(float DeltaTime);
	void UpdateStalk(float DeltaTime);
	void UpdateRelocate(float DeltaTime);
	void UpdateAmbushWait(float DeltaTime);
	bool ChooseStalkGoal(FVector& OutGoal) const;

	// <Creep (12.29), EnemyStateMachineComponent_Creep.cpp>
	enum class EEnemyCreepPhase : uint8 { Approach, Freeze, ToCover, Hide };
	FEnemyGazeTracker Gaze;
	EEnemyCreepPhase CreepPhase = EEnemyCreepPhase::Approach;
	float CreepPhaseStartTime = 0.f;
	float CreepHideDuration = 0.f;
	int32 CreepHideCount = 0;
	/** It has already chosen between freezing and cover for this look. */
	bool bCreepReacted = false;
	void UpdateGaze(float DeltaTime);
	bool TryStartCreep();
	void SetCreepPhase(EEnemyCreepPhase Phase);
	void UpdateCreep(float DeltaTime);
	void UpdateCreepMove(bool bVisible, float Now);
	/** Right behind the player. */
	FVector GetCreepGoal() const;
	bool WantsCreepCover(float Distance) const;
	/** Nearest place in a short walk that hides the whole body from the player. */
	bool FindCreepCover(FVector& OutLocation) const;

	// <Deceive (Phase 4)>
	uint8 DeceivePhase = 0;
	float DeceivePhaseStartTime = 0.f;
	float DeceivePhaseDuration = 0.f;
	FVector DeceiveGoal = FVector::ZeroVector;
	bool bHasDeceiveGoal = false;
	float LastDeceiveMoveTime = -BIG_NUMBER;

	// Observed reaction of the current deception (Step 4-5).
	FEnemyEncounterEpisode DeceiveEpisode;
	bool bDeceiveEpisodeOpen = false;
	float DeceiveClosingSpeedSum = 0.f;
	int32 DeceiveReactionSamples = 0;
	float DeceiveLastVisibleTime = -BIG_NUMBER;
	bool bDeceiveSawShot = false;

	EEnemyDeceiveAction GetDeceiveAction() const;
	void EnterDeceive();
	void ExitDeceive();
	void UpdateDeceive(float DeltaTime);
	void UpdateFeint(float DeltaTime, float Now);
	void UpdateFakeRetreat(float DeltaTime, float Now);
	void UpdateReveal(float DeltaTime, float Now);
	void SetDeceivePhase(uint8 Phase, float Duration);
	void SampleDeceiveReaction(float DeltaTime);
	void CloseDeceiveEpisode();
	/** Navigable point about Distance away from From, preferring one hidden from it. */
	bool FindDeceiveExitPoint(const FVector& From, float Distance, FVector& OutPoint) const;
	bool FindFeintWithdrawPoint(FVector& OutPoint) const;
	// <InteractEnvironment (Phase 5)>
	uint8 EnvironmentPhase = 0;
	float EnvironmentPhaseStartTime = 0.f;
	FVector EnvironmentTargetStart = FVector::ZeroVector;
	bool bEnvironmentCommitted = false;

	EEnemyEnvironmentAction GetEnvironmentAction() const;
	/** No fight, no clue to follow and the player out of sight. Turning on is for the quiet states only. */
	bool CanStartMachineAction(bool bTurnOff) const;
	/** On the floor in front of the panel, with the buttons within reach and a way to it. */
	bool FindMachineStandLocation(const APowerSwitchPanel& Panel, float ReachHeight, FVector& OutLocation) const;
	bool IsMachineAction() const;
	bool IsAtMachinePanel() const;
	bool IsFacingPanel(const AActor* Panel) const;
	/** Negative until the button is pressed. */
	float MachinePressedAt = -1.f;
	float DoorPressedAt = -BIG_NUMBER;
	void EnterInteractEnvironment();
	void ExitInteractEnvironment();
	void UpdateInteractEnvironment(float DeltaTime);
	/** Target gone, moved, blocked or no longer offering the action (E01). */
	bool IsEnvironmentTargetStillValid() const;

	/** Where the Enemy believes the player is: live while seen, else the last sighting. */
	bool GetPlayerGuess(FVector& OutLocation) const;

	// <Threat, kept apart from the visual target (B4)>
	// ThreatActor is who hurt or scared this Enemy. Its live position is used only
	// while it is the visible target; otherwise the last known snapshot is used.
	TWeakObjectPtr<AActor> ThreatActor;
	FVector LastKnownThreatViewLocation = FVector::ZeroVector;
	float LastKnownThreatTime = -BIG_NUMBER;
	bool bHasKnownThreatLocation = false;

	void RecordThreat(AActor* NewThreat);
	void RefreshThreatFromSight();
	void ClearThreat();
	bool IsThreatCurrentlyVisible() const;
	/** Eye-height point to hide from, and the actor to ignore in the trace. */
	bool GetThreatViewLocation(FVector& OutViewLocation, const AActor*& OutIgnoreActor) const;

	// <Chase stamina gate (B3)>
	UPROPERTY(EditAnywhere, Category = "Enemy|Stamina", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ChaseResumeStaminaPercent = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Stamina", meta = (ClampMin = "0.0"))
	float ForcedEngageAfterDamageWindow = 3.f;

	bool bChaseExhausted = false;
	float LastDamageTakenTime = -BIG_NUMBER;

	/** Close visible target, target in attack range, or damage taken just now. */
	bool IsForcedEngageCondition() const;
	/** Remembered sight allows Chase unless stamina is spent (forced engage still wins). */
	bool CanStartChaseFromMemory() const;
	void UpdateChaseExhaustion();

	void EnterState(EEnemyStateType NewState);
	void ExitState(EEnemyStateType OldState);

	void UpdateState(float DeltaTime);

	void UpdateIdle(float DeltaTime);
	void UpdatePatrol(float DeltaTime);
	void UpdateChase(float DeltaTime);
	void UpdateAttack(float DeltaTime);
	void UpdateBreachDoor(float DeltaTime);
	void UpdateFlee(float DeltaTime);
	void UpdateHide(float DeltaTime);
	void UpdateRecover(float DeltaTime);
	void UpdateInvestigate(float DeltaTime);
	void UpdateEvadeImpact(float DeltaTime);
	void UpdateDead(float DeltaTime);

	bool CanSeeTarget() const;
	bool HasTarget() const;
	bool IsTargetInAttackRange() const;
	bool CanAttack() const;
	bool ShouldLoseTarget() const;

	bool ShouldFlee() const;
	bool IsDefensiveState() const;

	bool FindHideLocation(AActor* InThreatActor, FVector& OutLocation) const;
	bool FindHideLocation_Upgrade(const FVector& ThreatViewLocation, const AActor* IgnoreActor,
		FVector& OutLocation) const;
	bool FindHideLocationFromThreat(FVector& OutLocation) const;
	bool IsLocationHiddenFromActor(const FVector& Location, AActor* Observer) const;
	bool IsLocationHiddenFromPoint(const FVector& Location, const FVector& ViewLocation,
		const AActor* IgnoreActor) const;
	/** True when there is a threat to hide from and Location is visible to it. */
	bool IsLocationExposedToThreat(const FVector& Location) const;

	bool IsAtHideLocation() const;
	bool IsRecoveryComplete() const;
	bool HasMinimumHideTimeElapsed() const;
	bool HasMaximumHideTimeElapsed() const;

	void BeginFlee(AActor* NewThreat);
	bool IsFleeOnCooldown() const;
	/** Take a new hide location and move there. False: no reachable location is left. */
	bool SelectNextHideLocation();
	/** No cover, stuck or out of time: leave Flee instead of standing in it. */
	void EndFleeWithoutCover(const TCHAR* Why);
	/** bMayOpenDoors: closed doors that this Enemy can open with their panel do not count as closed. */
	bool IsReachableByCompletePath(const FVector& Location, bool bMayOpenDoors = false) const;
	bool IsClosedDoorOnPath(const FNavigationPath& Path, bool bMayOpenDoors) const;
	/** Null when there is no path, or only a partial one. */
	FNavPathSharedPtr FindCompletePath(const FVector& Location) const;

	enum class EEnemyHideRoute : uint8 { None, ThroughDoor, Free };
	/** How the Enemy could get to a hide location now. Doors that the threat is closer to are not used. */
	EEnemyHideRoute FindHideRoute(const FVector& Location, const FVector& ThreatLocation) const;
	void ReturnToPreviousBehavior();
	void StopChase();

	void Task_MoveToTarget();
	void Task_AttackTarget();
	void Task_MoveToHideLocation();
	void Task_StopMovement();

	// <Door Breach: player path obstruction>
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach")
	bool bEnableDoorBreach = true;

	// Optional: only when a recent gunshot points to the destination.
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach")
	bool bAllowGunshotInvestigationDoorBreach = true;

	// An observed illuminated patch can also point toward a weak blocking door.
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach")
	bool bAllowLightInvestigationDoorBreach = true;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "500.0"))
	float DoorBreachDetectionRadius = 750.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "0.1"))
	float DoorBreachSearchInterval = 0.45f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "0.1"))
	float DoorBreachStallDuration = 0.85f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "10.0"))
	float DoorBreachStallProgressDistance = 45.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "1.0"))
	float DoorBreachDetourRatio = 1.85f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "20.0"))
	float DoorBreachAttackReach = 170.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "10.0"))
	float DoorBreachApproachOffset = 105.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "10.0"))
	float DoorBreachApproachAcceptance = 65.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "0.1"))
	float DoorBreachMoveRequestInterval = 0.85f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "1.0"))
	float DoorBreachMaximumDuration = 12.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach", meta = (ClampMin = "0.0"))
	float DoorBreachFailureCooldown = 5.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Breach")
	bool bDrawDoorBreachDebug = false;

	UPROPERTY(Transient)
	TWeakObjectPtr<ADestructibleDoor> BreachDoorTarget;

	EEnemyStateType DoorBreachReturnState = EEnemyStateType::Chase;
	float DoorBreachStartedAt = -BIG_NUMBER;
	float LastDoorBreachCheckAt = -BIG_NUMBER;
	float LastDoorApproachMoveAt = -BIG_NUMBER;
	float LastDoorBreachAbortAt = -BIG_NUMBER;
	float LastDoorChaseProgressAt = -BIG_NUMBER;
	FVector LastDoorChaseProgressLocation = FVector::ZeroVector;
	FVector DoorBreachApproachPosition = FVector::ZeroVector;
	bool bHasDoorBreachApproachPosition = false;

	void UpdateDoorChaseMovementProgress();
	bool IsDoorChaseMovementStalled() const;
	bool IsDoorBlockingLineTo(const ADestructibleDoor* Door, const FVector& Goal) const;
	bool FindDoorBlockingDestination(const FVector& Goal, ADestructibleDoor*& OutDoor) const;
	bool IsDoorSignificantObstacle(const FVector& Goal) const;
	bool TryBeginDoorBreach(const FVector& Goal, EEnemyStateType ReturnState);
	bool FindDoorBreachApproachPosition(const ADestructibleDoor* Door, FVector& OutLocation) const;
	void FinishDoorBreach(bool bFailed);
	void ResetDoorBreachProgress();

	// <Door open: use the control panel of a door in the way, EnemyStateMachineComponent_Door.cpp>
private:
	enum class EEnemyDoorOpenStep : uint8 { None, Approach, Press, Wait };

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open")
	bool bEnableDoorOpen = true;

	/** How far ahead on its path the Enemy reacts to a closed door. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open", meta = (ClampMin = "100.0", Units = "cm"))
	float DoorOpenTriggerDistance = 350.f;

	/** From the Enemy's center to the panel, horizontally. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open", meta = (ClampMin = "80.0", Units = "cm"))
	float DoorOpenReach = 150.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open", meta = (ClampMin = "0.0", Units = "s"))
	float DoorOpenPressDelay = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open", meta = (ClampMin = "1.0", Units = "s"))
	float DoorOpenMaximumDuration = 8.f;

	/** A door that could not be opened is left to BreachDoor or another route for this long. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Door Open", meta = (ClampMin = "1.0", Units = "s"))
	float DoorOpenFailureCooldown = 10.f;

	EEnemyDoorOpenStep DoorOpenStep = EEnemyDoorOpenStep::None;
	TWeakObjectPtr<ADestructibleDoor> DoorToOpen;
	TWeakObjectPtr<ADoorControlPanel> DoorOpenPanel;
	TMap<TWeakObjectPtr<const ADestructibleDoor>, float> DoorOpenBlockedUntil;
	FVector DoorOpenStandLocation = FVector::ZeroVector;
	float DoorOpenStartedAt = 0.f;
	float DoorOpenPressAt = 0.f;
	float LastDoorOpenMoveAt = -BIG_NUMBER;
	float LastDoorAheadCheckAt = -BIG_NUMBER;

	static bool CanOpenDoorsInState(EEnemyStateType State);
	bool MayUseDoorPanel(const ADestructibleDoor* Door) const;
	/** The Enemy could press an open button of this door from the side that From is on. */
	bool CanOpenDoorFrom(const ADestructibleDoor* Door, const FVector& From) const;
	ADestructibleDoor* FindClosedDoorOnSegment(const FVector& Start, const FVector& End, FVector* OutHit = nullptr) const;
	/** The next closed door on the path being followed, within DoorOpenTriggerDistance. */
	ADestructibleDoor* FindDoorAhead() const;
	bool FindPanelStandLocation(const ADoorControlPanel& Panel, FVector& OutLocation) const;
	bool TryBeginDoorOpen(ADestructibleDoor* Door);
	/** True while the current state has to wait. */
	bool UpdateDoorOpen(float DeltaTime);
	void CancelDoorOpen();
	/** Continue the move of the current state. */
	void FinishDoorOpen(bool bOpened);
	/** The current state goes on after a pause: its time limits are moved and its move is requested again. */
	void ResumeStateAfterPause(float Elapsed, bool bKeepHideLocation);

	/** true while stunned: the state does not run. */
	bool UpdateFlashStun(float DeltaTime);
	bool bFlashStunned = false;
	float FlashBlindUntil = -BIG_NUMBER;
	float FlashStunUntil = -BIG_NUMBER;
	float FlashStunStartedAt = 0.f;
	/** Does not forget the player during a pause. */
	void HoldTargetMemory(float DeltaTime);

	// <Gas>
	/** A sudden burst of gas from a pipe makes the Enemy flinch, stagger out of the jet and lose sight. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas")
	bool bReactToGasBurst = true;
	/** Only a hole younger than this is a surprise. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "s"))
	float GasSurpriseWindow = 1.f;
	/** First part of the panic: stands still. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "s"))
	float GasFlinchDuration = 0.5f;
	/** Whole panic, including the flinch. 0: only the sight is lost. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "s"))
	float GasPanicDuration = 1.5f;
	/** Sees nothing for this long, counted from the hit. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "s"))
	float GasBlindDuration = 3.f;
	/** No new panic for this long, counted from the hit. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "s"))
	float GasPanicCooldown = 8.f;
	/** Fastest step while it staggers out of the jet. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas", meta = (ClampMin = "0.0", Units = "cm/s"))
	float GasPanicMovementSpeed = 200.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas")
	TObjectPtr<UAnimMontage> GasPanicMontage;
	UPROPERTY(EditAnywhere, Category = "Enemy|Gas")
	TObjectPtr<USoundBase> GasPanicSound;
	/** true while panicking: the state does not run. */
	bool UpdateGasPanic(float DeltaTime);
	void StopGasPanic();
	float GetGasPanicSpeed() const;
	/** The nearest place outside the jet. */
	bool FindGasExit(FVector& OutLocation) const;
	bool bGasPanicking = false;
	bool bHasGasPanicExit = false;
	float GasPanicStartedAt = 0.f;
	float GasPanicReadyAt = -BIG_NUMBER;
	float GasBlindUntil = -BIG_NUMBER;
	uint32 GasPanicMoveID = 0;
	FVector GasPanicExit = FVector::ZeroVector;
	FGasJet GasPanicJet;

	// <Cabinet (12.40), EnemyStateMachineComponent_Cabinet.cpp>
	UPROPERTY(EditAnywhere, Category = "Enemy|Cabinet")
	FEnemyCabinetSettings Cabinet;
	/** In this order. From Open on it sees inside. */
	enum class EEnemyCabinetStep : uint8 { None, Approach, Listen, Grip, Open, StepIn, Grab, Pull, Release, Empty };
	EEnemyCabinetStep CabinetStep = EEnemyCabinetStep::None;
	EEnemyCabinetClue CabinetClue = EEnemyCabinetClue::Search;
	TWeakObjectPtr<ADestructibleCabinet> CabinetToSearch;
	/** Found inside. */
	TWeakObjectPtr<ACharacterPlayer> CabinetPlayer;
	FVector CabinetStand = FVector::ZeroVector;
	float CabinetStepTime = 0.f;
	float LastCabinetMoveTime = -BIG_NUMBER;
	TMap<TWeakObjectPtr<ADestructibleCabinet>, float> CabinetCheckedAt;
	TMap<TWeakObjectPtr<ADestructibleCabinet>, float> CabinetSkippedUntil;
	/** The player was lost from sight, and no cabinet was considered for it yet. */
	bool bCabinetSightLost = false;
	bool bCabinetSightJudged = false;
	FVector PullPlayerStart = FVector::ZeroVector;
	FVector PullPlayerGoal = FVector::ZeroVector;
	FVector PullEnemyStart = FVector::ZeroVector;
	FVector PullEnemyGoal = FVector::ZeroVector;
	TWeakObjectPtr<AController> PullController;
	bool bPulledPlayerHeld = false;

	bool CanSuspectCabinet() const;
	bool FindCabinetStand(const ADestructibleCabinet& Target, FVector& OutLocation) const;
	/** Decides by the clue whether to look, and goes there. ClueTime: newer than the last look, it counts again. */
	bool TrySearchCabinet(ADestructibleCabinet* Target, EEnemyCabinetClue Clue, float ClueTime);
	bool TrySearchCabinetNear(const FVector& Location, float Radius, EEnemyCabinetClue Clue, float ClueTime);
	/** The player disappeared in the door of a cabinet. */
	bool UpdateCabinetSighting();
	/** At the last place it saw the player. */
	bool TrySearchCabinetAfterChase();
	bool IsInClosedCabinet(const FVector& Location) const;
	void EnterCabinetSearch();
	void ExitCabinetSearch();
	void UpdateCabinetSearch(float DeltaTime);
	void SetCabinetStep(EEnemyCabinetStep Step);
	void FinishCabinetSearch(bool bFoundPlayer, bool bLookedInside);
	bool HoldsCabinetTransition(EEnemyTransitionReason Reason, EEnemyTransitionPriority Priority) const;
	/** The door is open: what it sees inside does not start another behavior. */
	bool IsOccupiedWithCabinet() const;
	float GetCabinetMovementSpeed() const;
	ACharacterPlayer* FindPlayerInCabinet() const;
	/** Without a path, over a few steps. true: there. */
	bool WalkStraightTo(const FVector& Goal, float Tolerance);
	/** false: no room, or the player cannot be moved now. */
	bool StartCabinetPull(ACharacterPlayer* Player);
	void UpdateCabinetPull(float DeltaTime);
	/** Gives the control back to the player. */
	void ReleasePulledPlayer();

	// <Traversal>
	UPROPERTY(EditAnywhere, Category = "Enemy|Traversal")
	FEnemyTraversalSettings Traversal;
	struct FEnemyHeldTransition
	{
		bool bValid = false;
		EEnemyStateType State = EEnemyStateType::Idle;
		EEnemyTransitionReason Reason = EEnemyTransitionReason::Debug;
		EEnemyTransitionPriority Priority = EEnemyTransitionPriority::Strategy;
		float Time = 0.f;
	};
	/** Asked for while it could not stop. */
	FEnemyHeldTransition HeldTransition;
	/** From the first rung until it stands on a floor again. */
	bool bTraversing = false;
	/** Climbs behind the player (FollowAndAttack). */
	bool bFollowingClimber = false;
	bool bWaitingAtLadder = false;
	bool bLadderUp = true;
	bool bLadderHadPlayer = false;
	/** The place in front of the ladder it was sent to. */
	float LadderPlaceX = 0.f;
	/** Of the player: waiting only counts while they do not move. */
	int32 LadderPlayerRung = INDEX_NONE;
	float LadderWaited = 0.f;
	float LadderFreeFor = 0.f;
	float TraversalStartedAt = 0.f;
	float TraversalFallStartedAt = -1.f;
	TWeakObjectPtr<ADestructibleLadder> LadderToClimb;
	static bool CanClimbInState(EEnemyStateType State);
	/** Both return true while the state has to wait. The first one comes before all reactions, the second one after them. */
	bool UpdateTraversal(float DeltaTime);
	bool UpdateLadderApproach(float DeltaTime);
	bool UpdateLadderWait(float DeltaTime);
	void CancelLadderWait();
	/** true: stands there. X in ladder space, negative = on the lower floor. */
	bool GoToLadderPlace(float X, float Tolerance);
	/** The path leads over a ladder that another Enemy is on, close ahead. */
	ADestructibleLadder* FindOccupiedLadderAhead(bool& bOutUp) const;
	void EndLadderWait(bool bBlock);
	bool StartLadderClimb(bool bFollow);
	bool StartTraversalLink(AEnemyTraversalLink* Link, bool bForward);
	bool CanTraverseNow(const AActor* Way) const;
	bool StartPassage(AEnemyCrawlPassage* Passage, bool bForward);
	/** Strikes at a player right ahead in the vent. */
	void UpdatePassageCrawl();
	/** The chased player hides in a vent: goes to the opening it saw the player at, and in. true: on the way there. */
	bool UpdatePassagePursuit(float DeltaTime);
	void EndPassagePursuit(bool bBlock);
	TWeakObjectPtr<AEnemyCrawlPassage> PursuedPassage;
	bool bPursuedPassageForward = true;
	float PassagePursuitTime = 0.f;
	void UpdateLadderClimb();
	void HoldTransition(EEnemyStateType NewState, EEnemyTransitionReason Reason, EEnemyTransitionPriority Priority);
	void FinishTraversal();
	void BeginSurfaceTraversal();

	// ---- Ceilings (EnemyStateMachineComponent_Ceiling.cpp) ----
	enum class EEnemyCeilingUse : uint8 { None, Ambush, Travel, Chase };
	EEnemyCeilingUse CeilingUse = EEnemyCeilingUse::None;
	bool TryCeilingAmbush();
	bool TryCeilingTravel(const FVector& Goal);
	void UpdateCeiling(float DeltaTime);
	/** true: an ambush that waited to the end. */
	bool FinishCeiling();
	/** Behind the player, if it knows where that is. */
	void DropFromCeiling(EEnemyPlanResult Result);
	ACharacterPlayer* FindPlayerBelow(float Radius) const;
	void NotePlayerBelow(ACharacterPlayer* Player);
	bool IsCeilingRoomBlocked(const FName& Room) const;
	void BlockCeilingRoom(const FName& Room);
	/** No way was found there: not looked for again until then. */
	TMap<FName, float> CeilingBlockedRooms;
	float NextCeilingTryAt = -BIG_NUMBER;
	float CeilingDropAt = -1.f;
	/** The player below: for how long, and the nearest so far. */
	float CeilingPlayerNear = 0.f;
	float CeilingPlayerDistance = BIG_NUMBER;

	/** While chasing, over fire, light, a long detour or out of the line of a gun. true: on the way up. */
	bool TryCeilingChase(float DeltaTime);
	/** Why the floor will not do. nullptr: it will. */
	const TCHAR* FindCeilingChaseReason() const;
	void UpdateCeilingChase(float DeltaTime);
	/** A place on the floor beside the player to come down at. InOutTry: the next side to look at. */
	bool FindChaseGoal(int32& InOutTry, FVector& OutGoal) const;
	FVector CeilingChaseGoal = FVector::ZeroVector;
	float NextCeilingRepathAt = 0.f;
	/** The warning sound, and a moment later the drop. */
	void AnnounceDrop();
	/** Lands a few steps from the player it sees, or else right below. */
	void DropInChase();
	float NextCeilingChaseAt = -BIG_NUMBER;
	/** Aimed at for this long. */
	float CeilingAimedTime = 0.f;
	float CeilingChaseTime = 0.f;
	float CeilingChaseFloor = 0.f;
	int32 CeilingChaseTries = 0;
	/** Flash, gas or fire: lets go. */
	void StartleOffLadder();
	bool TryLadderAttack(ACharacterPlayer* Player);
	ACharacterPlayer* FindPlayerOnLadder(const ADestructibleLadder* Ladder) const;
	bool CanSeeClimber(ACharacterPlayer* Player) const;
	/** The ladder the chased player is on, when the Enemy stands at one end of it. */
	ADestructibleLadder* FindPursuedLadder(bool& bOutUp) const;

	// <Attack Motion (12.42), EnemyStateMachineComponent_Attack.cpp>
	UPROPERTY(EditAnywhere, Category = "Enemy|Attack Motion")
	FEnemyAttackSettings AttackMotion;
	FEnemyAttackAction AttackAction;
	/** AttackAction holds a blow, maybe an old one. */
	bool bHasStruck = false;
	/** The last blow missed because the player was too far away. */
	bool bLastBlowFellShort = false;
	float LungeSpeed = 0.f;
	/** DoorReach: how far the door may be away. 0: a player. */
	void BeginAttackAction(AActor* Target, float DoorReach = 0.f);
	/** true while it strikes: the state does not run. */
	bool UpdateAttackAction(float DeltaTime);
	void UpdateAttackAim();
	void UpdateLunge();
	void StrikeBlow();
	bool CanBlowHit() const;
	void CancelAttackAction();
	bool HoldsAttackTransition(EEnemyTransitionPriority Priority) const;
	EEnemyAttackMotion SelectAttackMotion(const AActor& Target) const;
	/** Steps forward with the blow, or stands still. */
	bool ShouldLunge(const AActor& Player) const;
	/** Free way on the NavMesh without fire (cm). */
	float GetRoomAhead(const FVector& Direction, float Distance) const;

	// <Hit Reaction>
	UPROPERTY(EditAnywhere, Category = "Enemy|Hit Reaction")
	FEnemyHitReactionSettings HitReaction;
	bool CanHitStagger() const;
	void StartHitStagger(float Duration, UAnimSequence* Animation);
	/** true while staggering: the state does not run. */
	bool UpdateHitStagger(float DeltaTime);
	void StopHitStagger();
	bool bHitStaggering = false;
	float HitStaggerStartedAt = 0.f;
	float HitStaggerUntil = -BIG_NUMBER;
	float LegSlowUntil = -BIG_NUMBER;
	float LimpUntil = -BIG_NUMBER;
	float ArmWeakUntil = -BIG_NUMBER;
	/** Times of the hits on each EEnemyBodyPart that count for its next big reaction. */
	TArray<float> RecentPartHits[static_cast<int32>(EEnemyBodyPart::Count)];
	float BigHitReactionReadyAt[static_cast<int32>(EEnemyBodyPart::Count)] = {};

	// <Melee>
	/** Melee weapons of the player. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Melee")
	FEnemyMeleeSettings Melee;
	void StartMeleePush(const FVector& Direction, float Speed);
	void StopMeleePush();
	/** Time and stagger power of the last hits. */
	TArray<FVector2f> RecentMeleeHits;
	float MeleeStaggerReadyAt = -BIG_NUMBER;
	uint16 MeleePushId = 0;

	// <Aim Dodge>
	/** Steps aside when it sees that the player points a gun at it. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge")
	bool bDodgePlayerAim = true;
	/** Has to be aimed at for this long before it reacts: aiming down sights, and from the hip. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float AimDodgeSightsNoticeTime = 0.25f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float AimDodgeHipNoticeTime = 0.5f;
	/** No new dodge for this long, counted from the end of the last one. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "s"))
	float AimDodgeCooldown = 2.f;
	/** The aim line may miss the body by this much and still count. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "cm"))
	float AimDodgeLineMargin = 50.f;
	/** Closer than this it attacks instead. The attack range always counts as close. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "cm"))
	float AimDodgeMinimumDistance = 300.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "cm"))
	float AimDodgeMaximumDistance = 3000.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "100.0", Units = "cm"))
	float AimDodgeMinimumStep = 200.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "100.0", Units = "cm"))
	float AimDodgeMaximumStep = 400.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.0", Units = "cm/s"))
	float AimDodgeMovementSpeed = 800.f;
	/** Gives up the dodge after this long. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge", meta = (ClampMin = "0.1", Units = "s"))
	float AimDodgeMaximumDuration = 1.2f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Aim Dodge")
	TObjectPtr<UAnimMontage> AimDodgeMontage;
	/** true while dodging: the state does not run. */
	bool UpdateAimDodge(float DeltaTime);
	void StopAimDodge();
	bool CanAimDodgeInState() const;
	bool CanStartAimDodge() const;
	/** false: the player holds no gun that is ready to shoot. */
	bool GetPlayerAimLine(FVector& OutOrigin, FVector& OutDirection, bool& bOutAimingDownSights) const;
	bool IsAimedAtByPlayer(bool& bOutAimingDownSights) const;
	bool IsHiddenFromAim(const FVector& Origin, const FVector& Point) const;
	bool FindAimDodgeGoal(FVector& OutLocation) const;
	bool bAimDodging = false;
	/** It stood at its observation point when the dodge began. */
	bool bAimDodgeLeavesPost = false;
	float AimNotice = 0.f;
	float AimDodgeStartedAt = 0.f;
	float AimDodgeReadyAt = -BIG_NUMBER;
	uint32 AimDodgeMoveID = 0;
	FVector AimDodgeGoal = FVector::ZeroVector;

	// <Fire>
	/** An Enemy waits this far from a fire that lies on its way. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Fire", meta = (ClampMin = "50.0", Units = "cm"))
	float FireStopDistance = 150.f;
	/** true while a fire blocks the way: the state does not run. */
	bool UpdateFireHazard(float DeltaTime);
	void BeginFireEvasion();
	void FinishFireEvasion();
	bool UpdateFireWait(float DeltaTime);
	/** The nearest place outside every fire. */
	bool FindFireExit(FVector& OutLocation) const;
	bool IsFireOnPath(const FNavigationPath& Path) const;
	bool bEvadingFire = false;
	bool bFleeFromFire = false;
	bool bWaitingForFire = false;
	EEnemyStateType FireWaitState = EEnemyStateType::Idle;
	FVector FireWaitGoal = FVector::ZeroVector;
	TWeakObjectPtr<AActor> FireWaitGoalActor;
	float FireWaitStartedAt = 0.f;
	float LastFireCheckAt = -BIG_NUMBER;

	// <ChemLight>
public:
	bool CanNoticeChemLights() const;
	float GetChemLightNoticeRange() const { return ChemLightNoticeRange; }
	bool KnowsChemLight(const class AChemLightMarker& Stick) const;
	/** Goes to look at a stick it sees for the first time, unless it has something better to do. */
	void NotifyChemLightSeen(const class AChemLightMarker& Stick);
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|ChemLight")
	bool bInvestigateChemLight = true;
	UPROPERTY(EditAnywhere, Category = "Enemy|ChemLight", meta = (ClampMin = "0.0", Units = "cm"))
	float ChemLightNoticeRange = 1200.f;
	/** Sticks seen this long after it went to look at one are only remembered, so that a trail does not lead to the player. */
	UPROPERTY(EditAnywhere, Category = "Enemy|ChemLight", meta = (ClampMin = "0.0", Units = "s"))
	float ChemLightInvestigateCooldown = 30.f;
	TSet<FGuid> SeenChemLights;
	float ChemLightReadyAt = -BIG_NUMBER;

	// <Flare>
	/** Keeps out of the light of a burning flare. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare")
	bool bAvoidFlareLight = true;
	/** Leaves the light by this much more, so that it does not go in and out at the edge. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare", meta = (ClampMin = "0.0", Units = "cm"))
	float LightLeaveMargin = 100.f;
	/** Waits this far from a light that lies on its way. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare", meta = (ClampMin = "50.0", Units = "cm"))
	float LightStopDistance = 150.f;
	/** Strategic Enemies do something else after waiting this long. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare", meta = (ClampMin = "0.0", Units = "s"))
	float LightWaitLimit = 3.f;
	/** Without a way out for this long it stops caring about the light and fights. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare", meta = (ClampMin = "0.0", Units = "s"))
	float LightCorneredTime = 1.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Flare", meta = (ClampMin = "0.0", Units = "s"))
	float LightIgnoreDuration = 4.f;
	/** true while a light blocks the way: the state does not run. */
	bool UpdateFlareLight(float DeltaTime);
	void BeginLightEvasion();
	void FinishLightEvasion();
	void RethinkInFrontOfLight();
	/** Asks Decision again while the player is in sight and in the light, and once more when the light is gone. */
	void KeepThinkingAboutLight();
	bool UpdateLightWait(float DeltaTime);
	/** The nearest place in the dark that can be reached without going closer to the flare. */
	bool FindLightExit(FVector& OutLocation) const;
	bool IsLightOnPath(const FNavigationPath& Path) const;
	/** nullptr if nothing burns or this Enemy does not care now. */
	const class UFlareSubsystem* GetAvoidedFlares() const;
	bool bEvadingLight = false;
	bool bWaitingForLight = false;
	EEnemyStateType LightWaitState = EEnemyStateType::Idle;
	FVector LightWaitGoal = FVector::ZeroVector;
	TWeakObjectPtr<AActor> LightWaitGoalActor;
	float LightWaitStartedAt = 0.f;
	float LastLightCheckAt = -BIG_NUMBER;
	float LastLightThoughtAt = -BIG_NUMBER;
	float LightThoughtUntil = -BIG_NUMBER;
	/** < 0: there is a way out. */
	float LightCorneredSince = -1.f;
	float IgnoreLightUntil = -BIG_NUMBER;

	// <Patrol Point>
private:
	void MoveToCurrentPatrolPoint();
	void SelectNextPatrolPoint();
	void OnPatrolWaitFinished();
	/** Move to Goal when a complete path leads there. */
	bool TryStartPatrolMove(const FVector& Goal);
	bool StartPatrolRoam();
	bool IsAtPatrolGoal() const;
	FVector GetCurrPatrolPointLocation() const;

	// <Investigate>
private:
	FVector LastHeardLocation = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Enemy|Investigate")
	float InvestigateAcceptanceRadius = 100.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Investigate")
	float InvestigateWaitTime = 2.f;

	// Fail-safe for unreachable/invalid investigation destinations.
	UPROPERTY(EditAnywhere, Category = "Enemy|Investigate", meta = (ClampMin = "1.0"))
	float InvestigateMaximumTravelTime = 12.f;

	float InvestigateStartTime = 0.f;
	float LastInvestigateMoveTime = -BIG_NUMBER;
	FVector LastRequestedInvestigateLocation = FVector::ZeroVector;
	/** Where on the NavMesh that request really leads. Can be beside the sound, for example in a doorway. */
	FVector InvestigateMoveGoal = FVector::ZeroVector;

	bool bHasHeardLocation = false;
	bool bIsWaitingAtInvestigateLocation = false;

	FTimerHandle InvestigateWaitTimerHandle;

public:
	void SetLastHeardLocation(const FVector& NewLocation);
	/** An ordinary sound was heard during Investigate: stop waiting at the old place if the new one is elsewhere. */
	void ResumeInvestigation();

private:
	void MoveToLastHeardLocation();
	bool IsAtLastHeardLocation() const;
	void OnInvestigateWaitFinished();

	// <Combat Hearing> -- all distances are in centimeters.
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float CombatHearingRange = 3500.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float OccludedSoundMultiplier = 0.55f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumAudibility = 0.06f;

	// At low audibility a larger position error is applied to gunshots.
	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotMinimumEstimateError = 120.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotMaximumEstimateError = 800.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotMemoryDuration = 10.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotMoveRetargetInterval = 0.65f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotRetargetDistance = 150.f;

	// Optional projectile flight bearing can refine (not reveal) a recent shot.
	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GunshotImpactFusionWeight = 0.25f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "0.0"))
	float GunshotImpactFusionMaxCorrection = 700.f;

	/** With only a bullet bearing, hypothesize a point somewhere behind the impact. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "100.0"))
	float ImpactOnlyMinimumSourceEstimateDistance = 1200.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hearing", meta = (ClampMin = "100.0"))
	float ImpactOnlyMaximumSourceEstimateDistance = 2200.f;

	FVector EstimatedGunshotLocation = FVector::ZeroVector;
	bool bHasGunshotMemory = false;
	float LastGunshotTime = -BIG_NUMBER;
	float LastGunshotMoveTime = -BIG_NUMBER;

	bool TryHearCombatNoise(const FVector& NoiseLocation, float Loudness,
		float MaxRange, float& OutAudibility) const;
	FVector EstimateGunshotLocation(const FVector& NoiseLocation, float Audibility) const;
	bool HasRecentGunshotMemory() const;
	void RefineGunshotEstimateFromImpact(const FVector& ImpactLocation,
		const FVector& ProjectileTravelDirection);

	// <Player light perception>: independent of gunshot memory.
protected:
	UPROPERTY(EditAnywhere, Category = "Enemy|Light Perception", meta = (ClampMin = "0.0"))
	float LightCueMemoryDuration = 7.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Light Perception", meta = (ClampMin = "0.1"))
	float LightCueRetargetInterval = 1.0f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Light Perception", meta = (ClampMin = "20.0"))
	float LightCueRetargetDistance = 160.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Light Perception", meta = (ClampMin = "0.0"))
	float LightCueMinimumMoveDistance = 80.f;

	FVector LastEstimatedLightSource = FVector::ZeroVector;
	bool bHasLightCue = false;
	float LastLightCueTime = -BIG_NUMBER;
	float LastLightCueMoveTime = -BIG_NUMBER;
	bool HasRecentLightCue() const;

	// When a visually confirmed player is this close, Chase uses direct
	// MoveToActor instead of an impact-escape path or zigzag waypoint.
	// Setting distance to 0 effectively disables the range override.
	UPROPERTY(EditAnywhere, Category = "Chase - Direct Pursuit")
	bool bPrioritizeDirectChaseWhenClose = true;

	UPROPERTY(EditAnywhere, Category = "Chase - Direct Pursuit",
		meta = (ClampMin = "0.0", UIMin = "0.0", Units = "cm"))
	float DirectChaseOverrideDistance = 600.f;

	// Chase uses these values only while following a CONFIRMED last-seen position.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Player Memory", meta = (ClampMin = "0.1"))
	float PlayerMemoryMoveRequestInterval = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Player Memory", meta = (ClampMin = "10.0"))
	float PlayerMemoryRetargetDistance = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Player Memory", meta = (ClampMin = "20.0"))
	float PlayerMemoryAcceptanceRadius = 110.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chase - Player Memory")
	bool bDrawPlayerMemoryDebug = false;

	bool ShouldPrioritizeDirectChase() const;

	// <Impact Evasion> -- independent of health-based Flee/Hide/Recover.
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "0.0"))
	float ImpactReactionRadius = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "0.0"))
	float ImpactSafeDistance = 1650.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "100.0"))
	float ImpactEvadeSearchRadius = 1300.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "1", UIMin = "1"))
	int32 ImpactEvadeSampleCount = 20;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "10.0"))
	float ImpactEvadeAcceptanceRadius = 110.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "0.0"))
	float ImpactEvadeMinimumTime = 0.8f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "0.1"))
	float ImpactEvadeMaximumTime = 6.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Impact Avoidance", meta = (ClampMin = "0.0"))
	float ImpactNoiseCooldown = 0.35f;

	FVector LastImpactLocation = FVector::ZeroVector;
	FVector LastImpactTravelDirection = FVector::ZeroVector;
	FVector ImpactEvadeLocation = FVector::ZeroVector;
	bool bHasImpactEvadeLocation = false;
	float ImpactEvadeStartTime = 0.f;
	float LastImpactTime = -BIG_NUMBER;
	float LastImpactMoveTime = -BIG_NUMBER;
	float LastImpactRepathTime = -BIG_NUMBER;
	EEnemyStateType StateBeforeImpactEvade = EEnemyStateType::Patrol;

	bool FindImpactEvadeLocation(FVector& OutLocation) const;
	void MoveToImpactEvadeLocation();
	void FinishImpactEvasion();

	// <Combat Chase / Zigzag>
private:
	// Only used while a player is confirmed by sight AND recent combat sound exists.
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge")
	bool bEnableCombatZigzag = true;

	// How long a gunshot or dangerous impact keeps the enemy maneuvering (seconds).
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.2"))
	float CombatDodgeThreatMemory = 2.8f;

	// Each sideways waypoint also advances toward the player (centimeters).
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "100.0"))
	float CombatDodgeForwardStep = 430.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "50.0"))
	float CombatDodgeLateralStep = 370.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.25"))
	float CombatDodgeSideSwitchInterval = 0.95f;

	// Prevent rebuilding paths on every Tick / every individual rifle shot.
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.2"))
	float CombatDodgeMinimumRepathInterval = 0.35f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.2"))
	float CombatDodgeMaximumRepathInterval = 1.15f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "50.0"))
	float CombatDodgeTargetMoveRepathDistance = 420.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "20.0"))
	float CombatDodgeWaypointAcceptance = 95.f;

	// At this distance from the last impact, survival has priority over progress.
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "50.0"))
	float CombatDodgeHazardRadius = 620.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.0"))
	float CombatDodgeImpactAwayBias = 480.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge", meta = (ClampMin = "0.2"))
	float CombatDodgeImpactMemory = 2.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Combat Dodge")
	bool bDrawCombatDodgeDebug = true;

	float LastCombatThreatTime = -BIG_NUMBER;
	float LastCombatDodgePathTime = -BIG_NUMBER;
	float LastCombatDodgeSideChangeTime = -BIG_NUMBER;
	int32 CombatDodgeSide = 1;
	bool bHasCombatDodgeWaypoint = false;
	bool bForceCombatDodgeRepath = false;
	FVector CombatDodgeWaypoint = FVector::ZeroVector;
	FVector CombatDodgeTargetAtPathTime = FVector::ZeroVector;

	void RegisterCombatThreat(bool bUrgent);
	bool IsCombatDodgeActive() const;
	bool IsRecentImpactForDodge() const;
	bool TryFindCombatDodgeWaypoint(FVector& OutWaypoint) const;
	bool UpdateCombatDodgeChase();
	void ResetCombatDodgeMovement();

	// <Damaged>
public:
	void NotifyDamageReceived(float DamageAmount, AActor* DamageInstigator,
		EGameDamageType DamageType = EGameDamageType::None, bool bMeleeWeapon = false);

	// <Flee>
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float FleeHealthThresholdPercent = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float BurstDamageThreshold = 35.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float BurstDamageWindow = 1.5f;

	float AccumulatedBurstDamage = 0.f;
	float BurstDamageWindowEndTime = 0.f;

	// <Hide and Heal>
	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float FleeSearchRadius = 1800.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	TArray<float> FleeSearchRadii =
	{
		600.f,
		1000.f,
		1500.f
	};

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float MinimumFleeDistanceFromPlayer = 200.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	float HideAcceptanceRadius = 120.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Flee")
	int32 HideLocationSampleCount = 12;

	/** Total running time of one retreat. After this the Enemy stops fleeing. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flee", meta = (ClampMin = "1.0", Units = "s"))
	float MaximumFleeTime = 12.f;

	/** No progress for this long: the hide location is given up. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flee", meta = (ClampMin = "0.2", Units = "s"))
	float FleeStuckTime = 1.f;

	/** After a retreat without cover, fight or patrol this long before fleeing again. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Flee", meta = (ClampMin = "0.0", Units = "s"))
	float FleeRetryCooldown = 6.f;

	FVector HideLocation = FVector::ZeroVector;
	bool bHasValidHideLocation = false;

	/** Running time of the current retreat; Hide -> Flee continues it, Recover restarts it. */
	float FleeElapsed = 0.f;
	float FleeProgressTime = 0.f;
	FVector FleeProgressLocation = FVector::ZeroVector;
	/** Locations given up in a row without moving: the Enemy itself is wedged. */
	int32 FleeBlockedCount = 0;
	float LastHideMoveTime = -BIG_NUMBER;
	float FleeCooldownUntil = -BIG_NUMBER;
	/** Hide locations that failed during this retreat. */
	TArray<FVector> RejectedHideLocations;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hide")
	float MinimumHideTime = 3.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Hide")
	float MaximumHideTime = 8.f;

	float HideStartTime = 0.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Recovery")
	float RecoveryHealthPerSecond = 8.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Recovery", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RecoveryHealthCapPercent = 0.65f;

	float RecoveryHealthCap = 0.f;

	EEnemyStateType StateBeforeFlee = EEnemyStateType::Patrol;

	// <Attack>
private:
	void RotateToTarget(float DeltaTime);
	void RotateToTargetDirection(float DeltaTime, FVector TargetLocation);

#pragma region BloodStain
private:
	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float BloodDetectionRadius = 700.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float BloodTrackAcceptanceRadius = 150.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float BloodTrailLinkRadius = 1200.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float MaximumTrackableBloodAge = 25.f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float BloodSearchInterval = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Enemy|Blood Tracking")
	float BloodTrailLostWaitTime = 2.f;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Blood Tracking")
	float LastBloodSearchTime = -BIG_NUMBER;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Blood Tracking")
	float BloodTrailLostStartTime = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Blood Tracking")
	TObjectPtr<ABloodStainActor> CurrentBloodStain;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Blood Tracking")
	TWeakObjectPtr<AActor> TrackedBloodOwner;

	UPROPERTY(VisibleAnywhere, Category = "Enemy|Blood Tracking")
	int32 CurrentBloodSequenceIndex = INDEX_NONE;

private:
	void UpdateTrackBlood(float DeltaTime);

	bool CanSearchForBlood() const;
	bool TryAcquireBloodTrail();
	bool FindInitialBloodStain(ABloodStainActor*& OutBloodStain) const;

	bool FindNextBloodStain(ABloodStainActor*& OutBloodStain) const;

	bool IsBloodStainValid(const ABloodStainActor* BloodStain) const;

	bool IsAtCurrentBloodStain() const;

	void SetCurrentBloodStain(ABloodStainActor* NewBloodStain);

	void ClearBloodTrail();
	void ReturnFromBloodTracking();

#pragma endregion

#pragma region Debuging
public:
	void DrawDebug() const;
#pragma endregion
};