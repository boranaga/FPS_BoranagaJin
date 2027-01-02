#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/EnemyStateMachineSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/EnemyPatrolPoint.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "Characters/BloodStainActor.h"
#include "SoundSystem/EnemyAudioComponent.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleObject.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "UObject/EnumProperty.h"

UEnemyStateMachineComponent::UEnemyStateMachineComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

bool UEnemyStateMachineComponent::ReloadSettingsFromDataTable()
{
	const UDataTable* Table = StateMachineSettingsRow.DataTable.Get();
	if (!IsValid(Table) || StateMachineSettingsRow.RowName.IsNone())
	{
		// With no row assigned, preserve the class / Blueprint instance defaults.
		return false;
	}

	if (Table->GetRowStruct() != FEnemyStateMachineSettings::StaticStruct())
	{
		UE_LOG(LogEnemyAI, Error, TEXT("[EnemyStateMachine] Wrong DataTable row struct for %s: %s"),
			*GetNameSafe(GetOwner()), *GetNameSafe(Table));
		return false;
	}

	const FEnemyStateMachineSettings* Row = Table->FindRow<FEnemyStateMachineSettings>(
		StateMachineSettingsRow.RowName, TEXT("EnemyStateMachine.Settings"), true);
	if (!Row)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("[EnemyStateMachine] Missing row %s in %s for %s"),
			*StateMachineSettingsRow.RowName.ToString(), *GetNameSafe(Table),
			*GetNameSafe(GetOwner()));
		return false;
	}

	// Copy ALL editable configuration fields; never copy runtime state/timers.
	bEnableStateMovementSpeed = Row->bEnableStateMovementSpeed;
	bInterpolateStateMovementSpeed = Row->bInterpolateStateMovementSpeed;
	bInstantApplyStationarySpeed = Row->bInstantApplyStationarySpeed;
	StateMovementSpeedInterpRate = Row->StateMovementSpeedInterpRate;
	StateMovementSpeedScale = Row->StateMovementSpeedScale;
	IdleMovementSpeed = Row->IdleMovementSpeed;
	PatrolMovementSpeed = Row->PatrolMovementSpeed;
	ChaseMovementSpeed = Row->ChaseMovementSpeed;
	CombatDodgeMovementSpeed = Row->CombatDodgeMovementSpeed;
	AttackMovementSpeed = Row->AttackMovementSpeed;
	InvestigateMovementSpeed = Row->InvestigateMovementSpeed;
	TrackBloodMovementSpeed = Row->TrackBloodMovementSpeed;
	FleeMovementSpeed = Row->FleeMovementSpeed;
	HideMovementSpeed = Row->HideMovementSpeed;
	RecoverMovementSpeed = Row->RecoverMovementSpeed;
	DeadMovementSpeed = Row->DeadMovementSpeed;
	EvadeImpactMovementSpeed = Row->EvadeImpactMovementSpeed;
	BreachDoorMovementSpeed = Row->BreachDoorMovementSpeed;

	// Temporary Chase hit reaction settings.
	bEnableChaseHitReaction = Row->bEnableChaseHitReaction;
	bChaseHitReactToBulletDamage = Row->bChaseHitReactToBulletDamage;
	bChaseHitReactToMeleeDamage = Row->bChaseHitReactToMeleeDamage;
	bChaseHitReactToExplosionDamage = Row->bChaseHitReactToExplosionDamage;
	bChaseHitStopVelocityOnImpact = Row->bChaseHitStopVelocityOnImpact;
	ChaseHitMinimumDamage = FMath::Max(0.f, Row->ChaseHitMinimumDamage);
	ChaseHitReactionCooldown = FMath::Max(0.f, Row->ChaseHitReactionCooldown);
	ChaseHitStaggerDuration = FMath::Max(0.f, Row->ChaseHitStaggerDuration);
	ChaseHitStaggerSpeedMultiplier = FMath::Clamp(Row->ChaseHitStaggerSpeedMultiplier, 0.f, 1.f);
	ChaseHitSlowdownDuration = FMath::Max(0.f, Row->ChaseHitSlowdownDuration);
	ChaseHitSlowdownSpeedMultiplier = FMath::Clamp(Row->ChaseHitSlowdownSpeedMultiplier, 0.f, 1.f);
	ChaseHitRecoveryDuration = FMath::Max(0.f, Row->ChaseHitRecoveryDuration);
	bLogChaseHitReaction = Row->bLogChaseHitReaction;

	TargetMemoryDuration = Row->TargetMemoryDuration;
	AttackStaminaCost = Row->AttackStaminaCost;
	ChaseStaminaCostPerSecond = Row->ChaseStaminaCostPerSecond;
	ChaseResumeStaminaPercent = FMath::Clamp(Row->ChaseResumeStaminaPercent, 0.f, 1.f);
	ForcedEngageAfterDamageWindow = FMath::Max(0.f, Row->ForcedEngageAfterDamageWindow);
	IdleToPatrolTime = Row->IdleToPatrolTime;
	IdleLookYawOffsets = Row->IdleLookYawOffsets;
	IdleLookRotationRate = Row->IdleLookRotationRate;
	IdleLookAcceptanceAngle = Row->IdleLookAcceptanceAngle;
	IdleLookWaitTimeMin = Row->IdleLookWaitTimeMin;
	IdleLookWaitTimeMax = Row->IdleLookWaitTimeMax;
	PatrolWaitTime = Row->PatrolWaitTime;
	PatrolAcceptanceRadius = Row->PatrolAcceptanceRadius;
	PatrolRoamRadius = Row->PatrolRoamRadius;
	bEnableDoorBreach = Row->bEnableDoorBreach;
	bAllowGunshotInvestigationDoorBreach = Row->bAllowGunshotInvestigationDoorBreach;
	bAllowLightInvestigationDoorBreach = Row->bAllowLightInvestigationDoorBreach;
	DoorBreachDetectionRadius = Row->DoorBreachDetectionRadius;
	DoorBreachSearchInterval = Row->DoorBreachSearchInterval;
	DoorBreachStallDuration = Row->DoorBreachStallDuration;
	DoorBreachStallProgressDistance = Row->DoorBreachStallProgressDistance;
	DoorBreachDetourRatio = Row->DoorBreachDetourRatio;
	DoorBreachAttackReach = Row->DoorBreachAttackReach;
	DoorBreachApproachOffset = Row->DoorBreachApproachOffset;
	DoorBreachApproachAcceptance = Row->DoorBreachApproachAcceptance;
	DoorBreachMoveRequestInterval = Row->DoorBreachMoveRequestInterval;
	DoorBreachMaximumDuration = Row->DoorBreachMaximumDuration;
	DoorBreachFailureCooldown = Row->DoorBreachFailureCooldown;
	bDrawDoorBreachDebug = Row->bDrawDoorBreachDebug;
	bEnableDoorOpen = Row->bEnableDoorOpen;
	DoorOpenTriggerDistance = FMath::Max(100.f, Row->DoorOpenTriggerDistance);
	DoorOpenReach = FMath::Max(80.f, Row->DoorOpenReach);
	DoorOpenPressDelay = FMath::Max(0.f, Row->DoorOpenPressDelay);
	DoorOpenMaximumDuration = FMath::Max(1.f, Row->DoorOpenMaximumDuration);
	DoorOpenFailureCooldown = FMath::Max(1.f, Row->DoorOpenFailureCooldown);
	InvestigateAcceptanceRadius = Row->InvestigateAcceptanceRadius;
	InvestigateWaitTime = Row->InvestigateWaitTime;
	InvestigateMaximumTravelTime = Row->InvestigateMaximumTravelTime;
	CombatHearingRange = Row->CombatHearingRange;
	OccludedSoundMultiplier = Row->OccludedSoundMultiplier;
	MinimumAudibility = Row->MinimumAudibility;
	GunshotMinimumEstimateError = Row->GunshotMinimumEstimateError;
	GunshotMaximumEstimateError = Row->GunshotMaximumEstimateError;
	GunshotMemoryDuration = Row->GunshotMemoryDuration;
	GunshotMoveRetargetInterval = Row->GunshotMoveRetargetInterval;
	GunshotRetargetDistance = Row->GunshotRetargetDistance;
	GunshotImpactFusionWeight = Row->GunshotImpactFusionWeight;
	GunshotImpactFusionMaxCorrection = Row->GunshotImpactFusionMaxCorrection;
	ImpactOnlyMinimumSourceEstimateDistance = Row->ImpactOnlyMinimumSourceEstimateDistance;
	ImpactOnlyMaximumSourceEstimateDistance = Row->ImpactOnlyMaximumSourceEstimateDistance;
	LightCueMemoryDuration = Row->LightCueMemoryDuration;
	LightCueRetargetInterval = Row->LightCueRetargetInterval;
	LightCueRetargetDistance = Row->LightCueRetargetDistance;
	LightCueMinimumMoveDistance = Row->LightCueMinimumMoveDistance;
	bPrioritizeDirectChaseWhenClose = Row->bPrioritizeDirectChaseWhenClose;
	DirectChaseOverrideDistance = FMath::Max(0.f, Row->DirectChaseOverrideDistance);
	PlayerMemoryMoveRequestInterval = FMath::Max(0.1f, Row->PlayerMemoryMoveRequestInterval);
	PlayerMemoryRetargetDistance = FMath::Max(10.f, Row->PlayerMemoryRetargetDistance);
	PlayerMemoryAcceptanceRadius = FMath::Max(20.f, Row->PlayerMemoryAcceptanceRadius);
	bDrawPlayerMemoryDebug = Row->bDrawPlayerMemoryDebug;
	ImpactReactionRadius = Row->ImpactReactionRadius;
	ImpactSafeDistance = Row->ImpactSafeDistance;
	ImpactEvadeSearchRadius = Row->ImpactEvadeSearchRadius;
	ImpactEvadeSampleCount = Row->ImpactEvadeSampleCount;
	ImpactEvadeAcceptanceRadius = Row->ImpactEvadeAcceptanceRadius;
	ImpactEvadeMinimumTime = Row->ImpactEvadeMinimumTime;
	ImpactEvadeMaximumTime = Row->ImpactEvadeMaximumTime;
	ImpactNoiseCooldown = Row->ImpactNoiseCooldown;
	bEnableCombatZigzag = Row->bEnableCombatZigzag;
	CombatDodgeThreatMemory = Row->CombatDodgeThreatMemory;
	CombatDodgeForwardStep = Row->CombatDodgeForwardStep;
	CombatDodgeLateralStep = Row->CombatDodgeLateralStep;
	CombatDodgeSideSwitchInterval = Row->CombatDodgeSideSwitchInterval;
	CombatDodgeMinimumRepathInterval = Row->CombatDodgeMinimumRepathInterval;
	CombatDodgeMaximumRepathInterval = Row->CombatDodgeMaximumRepathInterval;
	CombatDodgeTargetMoveRepathDistance = Row->CombatDodgeTargetMoveRepathDistance;
	CombatDodgeWaypointAcceptance = Row->CombatDodgeWaypointAcceptance;
	CombatDodgeHazardRadius = Row->CombatDodgeHazardRadius;
	CombatDodgeImpactAwayBias = Row->CombatDodgeImpactAwayBias;
	CombatDodgeImpactMemory = Row->CombatDodgeImpactMemory;
	bDrawCombatDodgeDebug = Row->bDrawCombatDodgeDebug;
	FleeHealthThresholdPercent = Row->FleeHealthThresholdPercent;
	BurstDamageThreshold = Row->BurstDamageThreshold;
	BurstDamageWindow = Row->BurstDamageWindow;
	FleeSearchRadius = Row->FleeSearchRadius;
	FleeSearchRadii = Row->FleeSearchRadii;
	MinimumFleeDistanceFromPlayer = Row->MinimumFleeDistanceFromPlayer;
	HideAcceptanceRadius = Row->HideAcceptanceRadius;
	HideLocationSampleCount = Row->HideLocationSampleCount;
	MaximumFleeTime = Row->MaximumFleeTime;
	FleeStuckTime = Row->FleeStuckTime;
	FleeRetryCooldown = Row->FleeRetryCooldown;
	MinimumHideTime = Row->MinimumHideTime;
	MaximumHideTime = Row->MaximumHideTime;
	RecoveryHealthPerSecond = Row->RecoveryHealthPerSecond;
	RecoveryHealthCapPercent = Row->RecoveryHealthCapPercent;
	BloodDetectionRadius = Row->BloodDetectionRadius;
	BloodTrackAcceptanceRadius = Row->BloodTrackAcceptanceRadius;
	BloodTrailLinkRadius = Row->BloodTrailLinkRadius;
	MaximumTrackableBloodAge = Row->MaximumTrackableBloodAge;
	BloodSearchInterval = Row->BloodSearchInterval;
	BloodTrailLostWaitTime = Row->BloodTrailLostWaitTime;
	Traversal = Row->Traversal;
	Traversal.Validate();
	Cabinet = Row->Cabinet;
	Cabinet.Validate();
	AttackMotion = Row->AttackMotion;
	AttackMotion.Validate();

	if (!bEnableChaseHitReaction)
	{
		ClearChaseHitReaction();
	}

	ResolvePatrolPointsFromDataTableTags(Row->PatrolPointTags);

	// Safe for runtime reload: update speed even when the state is unchanged.
	if (IsValid(Enemy))
	{
		ApplyStateMovementSpeed(0.f, true);
	}

	UE_LOG(LogEnemyAI, Log, TEXT("[EnemyStateMachine] Applied %s / %s to %s"),
		*GetNameSafe(Table), *StateMachineSettingsRow.RowName.ToString(),
		*GetNameSafe(GetOwner()));
	return true;
}

void UEnemyStateMachineComponent::ResolvePatrolPointsFromDataTableTags(
	const TArray<FName>& PointTags)
{
	if (PointTags.IsEmpty() || !GetWorld())
	{
		// Keep hand-picked per-level patrol points for backwards compatibility.
		return;
	}

	TArray<AEnemyPatrolPoint*> Resolved;
	for (const FName Tag : PointTags)
	{
		if (Tag.IsNone()) continue;
		AEnemyPatrolPoint* Match = nullptr;
		int32 MatchCount = 0;
		for (TActorIterator<AEnemyPatrolPoint> It(GetWorld()); It; ++It)
		{
			AEnemyPatrolPoint* Candidate = *It;
			if (IsValid(Candidate) && Candidate->ActorHasTag(Tag))
			{
				++MatchCount;
				if (!Match) Match = Candidate;
			}
		}
		if (Match && !Resolved.Contains(Match))
		{
			Resolved.Add(Match);
		}
		if (MatchCount != 1)
		{
			UE_LOG(LogEnemyAI, Warning,
				TEXT("[EnemyStateMachine] Patrol tag %s matched %d points in %s (expected 1)."),
				*Tag.ToString(), MatchCount, *GetNameSafe(GetOwner()));
		}
	}

	// If all tags fail, do not erase valid, previously assigned level patrols.
	if (!Resolved.IsEmpty())
	{
		PatrolPoints = MoveTemp(Resolved);
		CurrentPatrolIndex = 0;
	}
}

void UEnemyStateMachineComponent::BeginPlay()
{
	Super::BeginPlay();

	// Load tunables before entering Idle or Patrol, so timers use DT values.
	ReloadSettingsFromDataTable();

	Enemy = Cast<AEnemyBase>(GetOwner());

	if (Enemy)
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
		HealthComponent = Enemy->GetHealthComponent();
		StaminaComponent = Enemy->GetStaminaComponent();
		EnemyAudioComponent = Enemy->GetAudioComponent();
		MemoryComponent = Enemy->GetMemoryComponent();
		DecisionComponent = Enemy->GetDecisionComponent();
	}

	TargetActor = nullptr;

	LastSeenTargetTime = -BIG_NUMBER;
	ResetPlayerMemoryMove();

	// Store the Blueprint/class MaxWalkSpeed before changing it.
	if (IsValid(Enemy) && IsValid(Enemy->GetCharacterMovement()))
	{
		InitialCharacterMaxWalkSpeed = Enemy->GetCharacterMovement()->MaxWalkSpeed;
		bHasCapturedOriginalMovementSpeed = true;
	}

	ForceEnterInitialState(PatrolPoints.Num() > 0 ? EEnemyStateType::Patrol : EEnemyStateType::Idle);

	ApplyStateMovementSpeed(0.f, true);
}

void UEnemyStateMachineComponent::TickComponent(
	float DeltaTime,
	ELevelTick TickType,
	FActorComponentTickFunction* ThisTickFunction
)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Controllers can possess the Enemy after BeginPlay.
	if (Enemy && !IsValid(AIController))
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
	}
	UpdateGaze(DeltaTime);
	if (UEnemyTraversalComponent* Mover = Enemy ? Enemy->GetTraversalComponent() : nullptr) { Mover->UpdateCrouch(IsSneaking()); }
	// First: on a ladder it cannot stop for anything else.
	if (UpdateTraversal(DeltaTime))
	{
		CancelAttackAction();
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	// A grip on the player is not let go for anything but a flash or gas in the face.
	if (IsPullingPlayer())
	{
		if (!bFlashStunned && !bGasPanicking && !Enemy->IsDead())
		{
			UpdateCabinetSearch(DeltaTime);
			ApplyStateMovementSpeed(DeltaTime, true);
			return;
		}
		FinishCabinetSearch(true, true);
	}
	if (UpdateFlashStun(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	// Before it stops in front of a fire or a light.
	if (TryCeilingChase(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateFireHazard(DeltaTime))
	{
		CancelAttackAction();
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateGasPanic(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateHitStagger(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	// A blow that has begun is carried out.
	if (UpdateAttackAction(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateFlareLight(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateLadderApproach(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	if (UpdateAimDodge(DeltaTime))
	{
		ApplyStateMovementSpeed(DeltaTime, true);
		return;
	}
	UpdateChaseExhaustion();
	RefreshThreatFromSight();
	UpdateState(DeltaTime);

	// A remembered player location has global priority over both passive search states.
	// This also self-heals state set via legacy code/delegates on earlier frames.
	if (CanStartChaseFromMemory() &&
		(CurrentState == EEnemyStateType::TrackBlood ||
			CurrentState == EEnemyStateType::Investigate ||
			CurrentState == EEnemyStateType::Search))
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
	}

	// IMPORTANT: a newly accepted zigzag waypoint exempts this enemy from
	// the entire hit reaction, including one already started a frame earlier.
	// Do not alter the AIController path here. Only restore MaxWalkSpeed.
	if (bChaseHitReactionActive && IsZigzagChaseMovementActive())
	{
		ClearChaseHitReaction();
		ApplyStateMovementSpeed(0.f, true);
	}
	else if (bChaseHitReactionActive && !IsChaseHitReactionActive())
	{
		ClearChaseHitReaction();
	}

	// After behavior code: combat dodge waypoint selection can become active or
	// expire without a ChangeState call, so Chase speed must be updated here.
	ApplyStateMovementSpeed(DeltaTime);
}

// -----------------------------------------------------------------------------
// State-based movement speed (one CharacterMovement MaxWalkSpeed source of truth).
// Uses the existing StateMachine DataTable; no new AIController MoveTo requests.
// -----------------------------------------------------------------------------
float UEnemyStateMachineComponent::SelectBaseMovementSpeed(EEnemyStateType State) const
{
	switch (State)
	{
	case EEnemyStateType::Idle:        return IdleMovementSpeed;
	case EEnemyStateType::Patrol:      return PatrolMovementSpeed;
	case EEnemyStateType::Chase:
		// Only boost speed when the zigzag waypoint move was actually accepted.
		// A failed/unavailable dodge route should retain ordinary Chase speed.
		return IsZigzagChaseMovementActive()
			? CombatDodgeMovementSpeed : ChaseMovementSpeed;
	case EEnemyStateType::Attack:      return AttackMovementSpeed;
	case EEnemyStateType::Investigate: return InvestigateMovementSpeed;
	case EEnemyStateType::Search:      return InvestigateMovementSpeed;
	case EEnemyStateType::Observe:     return ObserveMovementSpeed;
	case EEnemyStateType::Stalk:
		if (!IsCreeping()) { return StalkMovementSpeed; }
		return CreepPhase == EEnemyCreepPhase::ToCover ? RelocateMovementSpeed : GetStrategySettings().CreepSpeed;
	case EEnemyStateType::Relocate:    return RelocateMovementSpeed;
	case EEnemyStateType::AmbushWait:  return 0.f;
	case EEnemyStateType::Deceive:
		switch (GetDeceiveAction())
		{
		case EEnemyDeceiveAction::FeintApproach:
			return DeceivePhase >= 2 ? RelocateMovementSpeed : FeintMovementSpeed; // withdraw at relocate pace
		case EEnemyDeceiveAction::FakeRetreat:
			return FakeRetreatMovementSpeed;
		default:
			return DeceivePhase >= 2 ? RelocateMovementSpeed : RevealMovementSpeed; // leave quickly
		}
	case EEnemyStateType::InteractEnvironment: return InteractEnvironmentMovementSpeed;
	case EEnemyStateType::TrackBlood:  return TrackBloodMovementSpeed;
	case EEnemyStateType::Flee:        return FleeMovementSpeed;
	case EEnemyStateType::Hide:        return HideMovementSpeed;
	case EEnemyStateType::Recover:     return RecoverMovementSpeed;
	case EEnemyStateType::Dead:        return DeadMovementSpeed;
	case EEnemyStateType::EvadeImpact: return EvadeImpactMovementSpeed;
	case EEnemyStateType::BreachDoor:  return BreachDoorMovementSpeed;
	case EEnemyStateType::CabinetSearch: return GetCabinetMovementSpeed();
	default:
		return bHasCapturedOriginalMovementSpeed ? InitialCharacterMaxWalkSpeed : 0.f;
	}
}

bool UEnemyStateMachineComponent::IsStationaryMovementState(EEnemyStateType State) const
{
	return State == EEnemyStateType::Idle || State == EEnemyStateType::Attack ||
		State == EEnemyStateType::Hide || State == EEnemyStateType::Recover ||
		State == EEnemyStateType::Dead || State == EEnemyStateType::AmbushWait;
}

float UEnemyStateMachineComponent::GetDesiredStateMovementSpeed() const
{
	if (bFlashStunned) { return 0.f; }
	if (bGasPanicking) { return GetGasPanicSpeed(); }
	if (bHitStaggering) { return 0.f; }
	if (IsStriking()) { return LungeSpeed; }
	if (bAimDodging) { return AimDodgeMovementSpeed * GetChaseHitSpeedMultiplier() * GetLegHitSpeedScale(); }
	// Preserve the old behavior if per-state movement is disabled, but still
	// allow a short hit reaction when ordinary Chase is active.
	const float BaseSpeed = bEnableStateMovementSpeed
		? FMath::Max(0.f, SelectBaseMovementSpeed(CurrentState))
		: FMath::Max(0.f, InitialCharacterMaxWalkSpeed);

	const float StateScale = bEnableStateMovementSpeed
		? FMath::Max(0.f, StateMovementSpeedScale) : 1.f;
	const float RuntimeScale = bEnableStateMovementSpeed
		? FMath::Max(0.f, RuntimeMovementSpeedMultiplier) : 1.f;

	return BaseSpeed * StateScale * RuntimeScale * GetChaseHitSpeedMultiplier() * GetLegHitSpeedScale();
}

float UEnemyStateMachineComponent::GetAppliedMovementSpeed() const
{
	if (IsValid(Enemy))
	{
		if (const UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
		{
			return Movement->MaxWalkSpeed;
		}
	}
	return 0.f;
}

void UEnemyStateMachineComponent::SetRuntimeMovementSpeedMultiplier(float NewMultiplier)
{
	if (!FMath::IsFinite(NewMultiplier))
	{
		return;
	}
	RuntimeMovementSpeedMultiplier = FMath::Max(0.f, NewMultiplier);
	// React to damage/stamina debuffs promptly; this does not change state or path.
	ApplyStateMovementSpeed(0.f, true);
}

void UEnemyStateMachineComponent::ApplyStateMovementSpeed(
	float DeltaTime, bool bForceImmediate)
{
	if (!IsValid(Enemy))
	{
		return;
	}

	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	if (!IsValid(Movement))
	{
		return;
	}

	// Allows this function to be called after BeginPlay even if Enemy's
	// CharacterMovement was not valid on the first initialization attempt.
	if (!bHasCapturedOriginalMovementSpeed)
	{
		InitialCharacterMaxWalkSpeed = Movement->MaxWalkSpeed;
		bHasCapturedOriginalMovementSpeed = true;
	}

	const float DesiredSpeed = GetDesiredStateMovementSpeed();
	if (!FMath::IsFinite(DesiredSpeed))
	{
		return; // Avoid propagating corrupt DT data into movement physics.
	}

	const bool bStationary = bInstantApplyStationarySpeed &&
		IsStationaryMovementState(CurrentState);
	// Hit-react timing owns its own stagger/hold/recovery curve, so it must not
	// be distorted by the general state-transition FInterpTo setting.
	const bool bSnap = bForceImmediate || !bEnableStateMovementSpeed ||
		!bInterpolateStateMovementSpeed || bStationary ||
		IsChaseHitReactionActive();

	float NewSpeed = DesiredSpeed;
	if (!bSnap)
	{
		if (DeltaTime <= 0.f)
		{
			return; // Wait for next Tick; avoid overwriting the old speed.
		}
		NewSpeed = FMath::FInterpTo(Movement->MaxWalkSpeed,
			DesiredSpeed, DeltaTime, FMath::Max(0.f, StateMovementSpeedInterpRate));
		if (FMath::IsNearlyEqual(NewSpeed, DesiredSpeed, 0.1f))
		{
			NewSpeed = DesiredSpeed;
		}
	}

	NewSpeed = FMath::Max(0.f, NewSpeed);
	if (!FMath::IsNearlyEqual(Movement->MaxWalkSpeed, NewSpeed, 0.1f))
	{
		Movement->MaxWalkSpeed = NewSpeed;
	}
}

// -----------------------------------------------------------------------------
// Brief hit reaction while directly chasing (never during zigzag path following).
// Modifies ONLY CharacterMovement->MaxWalkSpeed; preserves the active MoveTo.
// -----------------------------------------------------------------------------
bool UEnemyStateMachineComponent::IsZigzagChaseMovementActive() const
{
	// bHasCombatDodgeWaypoint is only set when MoveToCombatDodgeLocation accepted
	// a navigation request. A recent shot ALONE is not a zigzag movement.
	return CurrentState == EEnemyStateType::Chase &&
		bHasCombatDodgeWaypoint && IsCombatDodgeActive();
}

bool UEnemyStateMachineComponent::IsChaseHitReactionActive() const
{
	if (!bChaseHitReactionActive || !bEnableChaseHitReaction ||
		CurrentState != EEnemyStateType::Chase || !GetWorld() ||
		IsZigzagChaseMovementActive())
	{
		return false;
	}

	const float TotalDuration =
		FMath::Max(0.f, ChaseHitStaggerDuration) +
		FMath::Max(0.f, ChaseHitSlowdownDuration) +
		FMath::Max(0.f, ChaseHitRecoveryDuration);

	return TotalDuration > 0.f &&
		(GetWorld()->GetTimeSeconds() - ChaseHitReactionStartTime) < TotalDuration;
}

float UEnemyStateMachineComponent::GetChaseHitSpeedMultiplier() const
{
	if (!IsChaseHitReactionActive())
	{
		return 1.f;
	}

	const float Elapsed = FMath::Max(0.f,
		GetWorld()->GetTimeSeconds() - ChaseHitReactionStartTime);
	const float StaggerTime = FMath::Max(0.f, ChaseHitStaggerDuration);
	const float SlowTime = FMath::Max(0.f, ChaseHitSlowdownDuration);
	const float RecoverTime = FMath::Max(0.f, ChaseHitRecoveryDuration);
	const float StaggerFactor = FMath::Clamp(ChaseHitStaggerSpeedMultiplier, 0.f, 1.f);
	const float SlowFactor = FMath::Clamp(ChaseHitSlowdownSpeedMultiplier, 0.f, 1.f);

	if (Elapsed < StaggerTime)
	{
		return StaggerFactor;
	}
	if (Elapsed < StaggerTime + SlowTime)
	{
		return SlowFactor;
	}
	if (RecoverTime <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	// Smoothstep recovery from SlowFactor to 1.0, independent of the
	// state speed interpolation setting.
	const float Alpha = FMath::Clamp(
		(Elapsed - StaggerTime - SlowTime) / RecoverTime, 0.f, 1.f);
	const float SmoothAlpha = Alpha * Alpha * (3.f - 2.f * Alpha);
	return FMath::Lerp(SlowFactor, 1.f, SmoothAlpha);
}

void UEnemyStateMachineComponent::ClearChaseHitReaction()
{
	bChaseHitReactionActive = false;
	ChaseHitReactionStartTime = -BIG_NUMBER;
	// Keep LastChaseHitReactionTime so rapid state changes do not bypass cooldown.
}

void UEnemyStateMachineComponent::TryStartChaseHitReaction(
	float AppliedDamage, EGameDamageType DamageType)
{
	if (!bEnableChaseHitReaction || !IsValid(Enemy) || !GetWorld() ||
		CurrentState != EEnemyStateType::Chase ||
		!FMath::IsFinite(AppliedDamage) ||
		AppliedDamage < FMath::Max(0.f, ChaseHitMinimumDamage))
	{
		return;
	}

	// Required exception: an active zigzag path never gets slowed or stopped.
	if (IsZigzagChaseMovementActive())
	{
		if (bLogChaseHitReaction)
		{
			UE_LOG(LogEnemyAI, Log, TEXT("[EnemyChaseHit] Ignored during zigzag: %s"),
				*GetNameSafe(Enemy));
		}
		return;
	}

	bool bEligibleDamage = false;
	switch (DamageType)
	{
	case EGameDamageType::Bullet:
		bEligibleDamage = bChaseHitReactToBulletDamage;
		break;
	case EGameDamageType::Melee:
		// The current project also reports several bullet projectile hits as Melee.
		bEligibleDamage = bChaseHitReactToMeleeDamage;
		break;
	case EGameDamageType::Explosion:
		bEligibleDamage = bChaseHitReactToExplosionDamage;
		break;
	default:
		break;
	}
	if (!bEligibleDamage) return;

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastChaseHitReactionTime < FMath::Max(0.f, ChaseHitReactionCooldown))
	{
		return;
	}

	const float TotalDuration =
		FMath::Max(0.f, ChaseHitStaggerDuration) +
		FMath::Max(0.f, ChaseHitSlowdownDuration) +
		FMath::Max(0.f, ChaseHitRecoveryDuration);
	if (TotalDuration <= 0.f) return;

	bChaseHitReactionActive = true;
	ChaseHitReactionStartTime = Now;
	LastChaseHitReactionTime = Now;

	// Reset instantaneous velocity via NavMovementComponent, KEEP following path.
	// The controller keeps its goal/path and resumes issuing acceleration.
	if (bChaseHitStopVelocityOnImpact)
	{
		if (UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement())
		{
			Movement->StopMovementKeepPathing();
		}
	}

	ApplyStateMovementSpeed(0.f, true);

	if (bLogChaseHitReaction)
	{
		UE_LOG(LogEnemyAI, Log,
			TEXT("[EnemyChaseHit] Trigger: %s Damage=%.1f Type=%d SpeedFactor=%.2f"),
			*GetNameSafe(Enemy), AppliedDamage, static_cast<int32>(DamageType),
			GetChaseHitSpeedMultiplier());
	}
}

void UEnemyStateMachineComponent::OnIdleFinished()
{
	RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::PatrolTimer, EEnemyTransitionPriority::Strategy);
}

void UEnemyStateMachineComponent::BeginIdleLook()
{
	if (!Enemy || !GetWorld()) { return; }

	Task_StopMovement();
	//SetOrientRotationToMovement(false);

	IdleBaseRotation = Enemy->GetActorRotation();
	IdleBaseRotation.Pitch = 0.f;
	IdleBaseRotation.Roll = 0.f;

	IdleLookDirectionIndex = 0;
	IdleLookPhase = EEnemyIdleLookPhase::Waiting;
	IdlePhaseStartTime = GetWorld()->GetTimeSeconds();

	CurrentIdleLookWaitTime = FMath::FRandRange(IdleLookWaitTimeMin, IdleLookWaitTimeMax);

	IdleTargetRotation = IdleBaseRotation;
}

void UEnemyStateMachineComponent::UpdateIdleLook(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }

	switch (IdleLookPhase)
	{
	case EEnemyIdleLookPhase::Waiting:
	{
		const float ElapsedTime = GetWorld()->GetTimeSeconds() - IdlePhaseStartTime;

		if (ElapsedTime >= CurrentIdleLookWaitTime)
		{
			SelectNextIdleLookDirection();
			IdleLookPhase = EEnemyIdleLookPhase::Rotating;
		}
		break;
	}

	case EEnemyIdleLookPhase::Rotating:
	{
		const FRotator CurrentRotation = Enemy->GetActorRotation();

		const FRotator NewRotation = FMath::RInterpConstantTo(
			CurrentRotation,
			IdleTargetRotation,
			DeltaTime,
			IdleLookRotationRate
		);

		Enemy->SetActorRotation(FRotator(0.f, NewRotation.Yaw, 0.f));

		if (HasReachedIdleLookRotation())
		{
			Enemy->SetActorRotation(IdleTargetRotation);

			IdleLookPhase = EEnemyIdleLookPhase::Waiting;
			IdlePhaseStartTime = GetWorld()->GetTimeSeconds();

			CurrentIdleLookWaitTime = FMath::FRandRange(IdleLookWaitTimeMin, IdleLookWaitTimeMax);
		}

		break;
	}
	}
}

void UEnemyStateMachineComponent::SelectNextIdleLookDirection()
{
	if (!Enemy || IdleLookYawOffsets.IsEmpty()) { return; }

	if (!IdleLookYawOffsets.IsValidIndex(IdleLookDirectionIndex))
	{
		IdleLookDirectionIndex = 0;
	}

	const float YawOffset = IdleLookYawOffsets[IdleLookDirectionIndex];

	IdleTargetRotation = FRotator(0.f, IdleBaseRotation.Yaw + YawOffset, 0.f);
	IdleTargetRotation.Normalize();
	IdleLookDirectionIndex = (IdleLookDirectionIndex + 1) % IdleLookYawOffsets.Num();
}

bool UEnemyStateMachineComponent::HasReachedIdleLookRotation() const
{
	if (!Enemy) { return false; }
	const float YawDifference = FMath::Abs(
		FMath::FindDeltaAngleDegrees(Enemy->GetActorRotation().Yaw, IdleTargetRotation.Yaw));
	return YawDifference <= IdleLookAcceptanceAngle;
}

//void UEnemyStateMachineComponent::SetOrientRotationToMovement(bool bEnable)
//{
//	if (!Enemy) { return; }
//
//	//TODO: Rotation �Լ� �����ϱ�
//	if (UCharacterMovementComponent* MovementComponent = Enemy->GetCharacterMovement())
//	{
//		MovementComponent->bOrientRotationToMovement = bEnable;
//	}
//
//	/*
//	 * ���� Actor�� ȸ���� ���̹Ƿ�
//	 * Controller Rotation Yaw�� ������� �ʴ´�.
//	 */
//	Enemy->bUseControllerRotationYaw = false;
//}

bool UEnemyStateMachineComponent::HasRecentLightCue() const
{
	return bHasLightCue && GetWorld() &&
		GetWorld()->GetTimeSeconds() - LastLightCueTime <= LightCueMemoryDuration;
}

// -----------------------------------------------------------------------------
// Confirmed PLAYER memory only. A sound bearing or illuminated surface is an
// INVESTIGATION CLUE, even if it originated from a player-controlled source.
// Never equate a hypothesis with a visually confirmed Actor position.
// -----------------------------------------------------------------------------
bool UEnemyStateMachineComponent::GetRememberedPlayerLocation(FVector& OutLocation) const
{
	OutLocation = FVector::ZeroVector;
	const UWorld* World = GetWorld();
	if (!World || !bHasLastSeenTargetLocation) return false;

	const float Age = World->GetTimeSeconds() - LastSeenTargetTime;
	if (LastSeenTargetTime <= -BIG_NUMBER / 2.f || Age < 0.f ||
		Age >= FMath::Max(0.f, TargetMemoryDuration))
	{
		return false;
	}

	OutLocation = LastSeenTargetLocation;
	return true;
}

// Records the best current estimated source position without ever calling
// SetTarget() or reading the sound instigator's actual Actor position.
// Policy belongs to the clue receiver, NOT to SetState().
void UEnemyStateMachineComponent::ProcessUnconfirmedInvestigationClue(
	const FVector& EstimatedLocation, float SignificantMoveDistance)
{
	if (!GetWorld() || !IsValid(Enemy) || Enemy->IsDead() ||
		!FMath::IsFinite(EstimatedLocation.X) ||
		!FMath::IsFinite(EstimatedLocation.Y) ||
		!FMath::IsFinite(EstimatedLocation.Z))
	{
		return;
	}

	const bool bNewGoal = !bHasHeardLocation ||
		FVector::DistSquared2D(LastHeardLocation, EstimatedLocation) >=
		FMath::Square(FMath::Max(10.f, SignificantMoveDistance));

	// Keep the previous goal for small noise variations to avoid path jitter.
	if (bNewGoal)
	{
		SetLastHeardLocation(EstimatedLocation);
	}

	// Higher-priority, VISUALLY confirmed player memory must remain in Chase;
	// preserve the clue so it may be used after that memory expires.
	if (HasPriorityPlayerPositionMemory() || IsDefensiveState() ||
		CurrentState == EEnemyStateType::Dead ||
		CurrentState == EEnemyStateType::BreachDoor ||
		CurrentState == EEnemyStateType::EvadeImpact)
	{
		return;
	}

	if (CurrentState == EEnemyStateType::Investigate)
	{
		if (bNewGoal)
		{
			// A fresh, substantially different clue supersedes the old wait.
			bIsWaitingAtInvestigateLocation = false;
			GetWorld()->GetTimerManager().ClearTimer(InvestigateWaitTimerHandle);
			InvestigateStartTime = GetWorld()->GetTimeSeconds();
			// UpdateInvestigate will issue the next path request with its
			// existing cadence; do not flood AIController with per-shot MoveTo.
		}
		return;
	}

	if (bHasHeardLocation &&
		(CurrentState == EEnemyStateType::Idle ||
			CurrentState == EEnemyStateType::Patrol ||
			CurrentState == EEnemyStateType::TrackBlood ||
			CurrentState == EEnemyStateType::Search ||
			CurrentState == EEnemyStateType::Chase ||
			(CurrentState == EEnemyStateType::Attack && !bTargetCurrentlyVisible)))
	{
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::CombatNoiseClue, EEnemyTransitionPriority::Strategy);
	}
}

bool UEnemyStateMachineComponent::GetPriorityPlayerMemoryLocation(
	FVector& OutLocation) const
{
	// Exact current player position may only come from a confirmed sight stimulus.
	if (bTargetCurrentlyVisible && HasTarget())
	{
		OutLocation = TargetActor->GetActorLocation();
		return true;
	}
	return GetRememberedPlayerLocation(OutLocation);
}

bool UEnemyStateMachineComponent::HasPriorityPlayerPositionMemory() const
{
	if (!IsValid(Enemy) || Enemy->IsDead()) return false;
	FVector UnusedLocation;
	return GetPriorityPlayerMemoryLocation(UnusedLocation);
}

void UEnemyStateMachineComponent::ResetPlayerMemoryMove()
{
	bPlayerMemoryMoveIssued = false;
	LastPlayerMemoryMoveTime = -BIG_NUMBER;
	LastPlayerMemoryMoveGoal = FVector::ZeroVector;
}

void UEnemyStateMachineComponent::UpdatePlayerMemoryChase(float DeltaTime)
{
	FVector Goal;
	if (!GetRememberedPlayerLocation(Goal))
	{
		StopChase();
		return;
	}

	if (!IsValid(AIController) && IsValid(Enemy))
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
	}
	if (!IsValid(AIController) || !IsValid(Enemy) || !GetWorld()) return;

	// Door breaching may still be necessary at an inferred, NOT exact, location.
	UpdateDoorChaseMovementProgress();
	if (TryBeginDoorBreach(Goal, EEnemyStateType::Chase)) return;

	// Do not use IsTargetInAttackRange / MoveToTarget while the target is unseen.
	// Both read the live Actor location and would grant information through walls.
	RotateToTargetDirection(DeltaTime, Goal);

	const float Now = GetWorld()->GetTimeSeconds();
	// Chase memory is only the last visually confirmed location.
	const float RetargetDistance = FMath::Max(10.f, PlayerMemoryRetargetDistance);
	const float MoveInterval = FMath::Max(0.1f, PlayerMemoryMoveRequestInterval);
	const float AcceptanceRadius = FMath::Max(20.f, PlayerMemoryAcceptanceRadius);

	const bool bGoalMoved = !bPlayerMemoryMoveIssued ||
		FVector::DistSquared2D(LastPlayerMemoryMoveGoal, Goal) >=
		FMath::Square(FMath::Max(10.f, RetargetDistance));
	const bool bAtGoal = FVector::DistSquared2D(Enemy->GetActorLocation(), Goal) <=
		FMath::Square(FMath::Max(20.f, AcceptanceRadius));

	if (bAtGoal)
	{
		if (TrySearchCabinetAfterChase()) { return; }
		// Wait at the predicted point for either a fresh clue or memory expiry.
		// Also cancel a previously active MoveToActor on the very first
		// sight-lost frame: otherwise it could keep following a hidden player.
		if (!bPlayerMemoryMoveIssued || AIController->IsFollowingAPath())
		{
			AIController->StopAIMovement();
		}
		bPlayerMemoryMoveIssued = true;
		LastPlayerMemoryMoveGoal = Goal;
		return;
	}

	const bool bPathFinished = !AIController->IsFollowingAPath();
	const bool bNeedMove = !bPlayerMemoryMoveIssued || bGoalMoved || bPathFinished;
	if (bNeedMove && (!bPlayerMemoryMoveIssued ||
		Now - LastPlayerMemoryMoveTime >= FMath::Max(0.1f, MoveInterval)))
	{
		// A location-only request: no target Actor tracking, no Tick-level repath.
		AIController->MoveToLocationPoint(Goal, AcceptanceRadius);
		LastPlayerMemoryMoveGoal = Goal;
		LastPlayerMemoryMoveTime = Now;
		bPlayerMemoryMoveIssued = true;
	}
}

void UEnemyStateMachineComponent::NotifyPlayerLightObserved(
	const FVector& EstimatedPosition, bool bEmitterDirectlyVisible,
	const AActor* SourceActor)
{
	if (!IsValid(Enemy) || Enemy->IsDead() || !GetWorld() ||
		IsDefensiveState() || CurrentState == EEnemyStateType::Dead)
	{
		return;
	}

	// A light cue is NOT direct vision of the player: never SetTarget(),
	// OnTargetFound() or set bTargetCurrentlyVisible from this method.
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bPreviousCueValid = HasRecentLightCue();

	FVector NewEstimate = EstimatedPosition;
	if (UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld()))
	{
		FNavLocation Projected;
		if (Nav->ProjectPointToNavigation(NewEstimate, Projected, FVector(350.f, 350.f, 450.f)))
		{
			NewEstimate = Projected.Location;
		}
	}

	if (bPreviousCueValid)
	{
		// Smooth frequent samples; no knowledge of the player's precise actor position.
		LastEstimatedLightSource = FMath::Lerp(LastEstimatedLightSource, NewEstimate,
			bEmitterDirectlyVisible ? 0.5f : 0.25f);
	}
	else
	{
		LastEstimatedLightSource = NewEstimate;
	}

	if (!bPreviousCueValid) { ++LightCueEpisode; }
	bHasLightCue = true;
	LastLightCueTime = Now;
	{
		FEnemyEvidence Light = FEnemyEvidence::At(EEnemyEvidenceKind::LightCue, LastEstimatedLightSource,
			bEmitterDirectlyVisible ? 0.7f : 0.4f, bEmitterDirectlyVisible ? 150.f : 400.f);
		Light.CorrelationId = FName(TEXT("Light"), LightCueEpisode);
		RememberEvidence(Light);
	}

	// A sound cue can take priority over a less reliable indirect light patch.
	// The light estimate is still kept for later; neither grants exact sight.
	if (HasRecentGunshotMemory() && !bEmitterDirectlyVisible) return;

	if (CurrentState == EEnemyStateType::Dead || IsDefensiveState() ||
		CurrentState == EEnemyStateType::BreachDoor ||
		CurrentState == EEnemyStateType::EvadeImpact)
	{
		return;
	}

	// Seeing a light patch/emitter does NOT confirm the player Actor.
	// It supplies a location for Investigate unless a real visual sighting
	// already authorizes Chase. Never use Player->GetActorLocation() here.
	ProcessUnconfirmedInvestigationClue(LastEstimatedLightSource,
		LightCueRetargetDistance);
}

void UEnemyStateMachineComponent::SetTarget(AActor* NewTarget)
{
	// Never transfer the previous target's exact sight memory to a new actor.
	if (TargetActor.Get() != NewTarget)
	{
		bHasLastSeenTargetLocation = false;
		LastSeenTargetLocation = FVector::ZeroVector;
		LastSeenTargetTime = -BIG_NUMBER;
		ResetPlayerMemoryMove();
	}
	TargetActor = NewTarget;
}

void UEnemyStateMachineComponent::ClearTarget()
{
	TargetActor = nullptr;
	bTargetCurrentlyVisible = false;
	ResetCombatDodgeMovement();
}


void UEnemyStateMachineComponent::OnTargetFound()
{
	bCabinetSightLost = false;
	const bool bSightJustRegained = !bTargetCurrentlyVisible;
	bTargetCurrentlyVisible = true;
	LastSeenTargetTime = GetWorld() ? GetWorld()->GetTimeSeconds() : -BIG_NUMBER;
	ResetPlayerMemoryMove();
	if (HasTarget())
	{
		LastSeenTargetLocation = TargetActor->GetActorLocation();
		bHasLastSeenTargetLocation = true;

		// Snapshot of what was seen; the velocity direction is observable only now.
		FEnemyEvidence Seen = FEnemyEvidence::At(EEnemyEvidenceKind::SightConfirmed,
			LastSeenTargetLocation, 1.f, 0.f);
		const FVector Velocity = TargetActor->GetVelocity();
		if (Velocity.SizeSquared2D() > FMath::Square(10.f))
		{
			Seen.ObservedDirection = Velocity.GetSafeNormal2D();
			Seen.bHasDirection = true;
		}
		RememberEvidence(Seen);
	}
	// If sight was regained while escaping an impact, use the same sound
	// memory to begin lateral movement immediately on resuming Chase.
	if (bSightJustRegained && !ShouldPrioritizeDirectChase() &&
		IsRecentImpactForDodge() && Enemy &&
		FVector::Dist2D(Enemy->GetActorLocation(), LastImpactLocation) <= ImpactReactionRadius)
	{
		RegisterCombatThreat(true);
	}
	// Also when it is paused by a door being opened.
	GetWorld()->GetTimerManager().ClearTimer(TargetDurationTimerHandle);
}

void UEnemyStateMachineComponent::OnTargetMissed()
{
	bTargetCurrentlyVisible = false;
	// Freeze the last visually confirmed position for a finite memory window.
	if (bHasLastSeenTargetLocation && GetWorld())
	{
		LastSeenTargetTime = GetWorld()->GetTimeSeconds();
	}
	ResetPlayerMemoryMove();
	bCabinetSightLost = bHasLastSeenTargetLocation;
	bCabinetSightJudged = false;
	if (bHasLastSeenTargetLocation)
	{
		RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::SightLost,
			LastSeenTargetLocation, 1.f, 0.f));
	}
	// TargetMemoryDuration remains intact; do not use live Actor coordinates
	// for new lateral waypoints after sight is lost.
	bHasCombatDodgeWaypoint = false;
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(TargetDurationTimerHandle, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->StopChase();
			}
		}), TargetMemoryDuration, false);
}

// -----------------------------------------------------------------------------
// Transition entry point (EnemyAI_Design.md 2.5.2). Every state change goes
// through RequestStateTransition; SetState is the private implementation.
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::IsTransitionAllowed(
	EEnemyStateType From, EEnemyStateType To, EEnemyTransitionPriority Priority)
{
	// Dead is terminal: nothing leaves it, whatever the priority.
	if (From == EEnemyStateType::Dead) { return false; }
	// Only the death path may enter Dead.
	if (To == EEnemyStateType::Dead) { return Priority == EEnemyTransitionPriority::Death; }
	return From != To;
}

bool UEnemyStateMachineComponent::RequestStateTransition(
	EEnemyStateType NewState, EEnemyTransitionReason Reason,
	EEnemyTransitionPriority Priority, int32 PlanId)
{
	// Re-requesting the current state is a normal no-op, not a rejection.
	if (NewState == CurrentState) { return false; }

	const EEnemyStateType From = CurrentState;
	// Strategy-layer states exist only with the strategic AI on; legacy Enemies never enter them.
	const bool bStrategyOnly = static_cast<uint8>(NewState) >= static_cast<uint8>(EEnemyStateType::Search) && NewState != EEnemyStateType::CabinetSearch;
	// The committed part of an environment action yields only to death, emergency and survival.
	const bool bCommitHolds = From == EEnemyStateType::InteractEnvironment && bEnvironmentCommitted &&
		Priority > EEnemyTransitionPriority::Survival;
	// Out of the fire first, whatever else happens.
	const bool bFireHolds = From == EEnemyStateType::EvadeImpact && bEvadingFire && Priority > EEnemyTransitionPriority::Emergency;
	const bool bLightHolds = From == EEnemyStateType::EvadeImpact && bEvadingLight && Priority > EEnemyTransitionPriority::Survival;
	// Hanging on a ladder. Taken up again on the floor.
	const bool bTraversalHolds = IsTraversing() && Priority > EEnemyTransitionPriority::Death && IsTransitionAllowed(From, NewState, Priority);
	const bool bAccepted = IsTransitionAllowed(From, NewState, Priority) &&
		(!bStrategyOnly || IsStrategicModeActive()) && !bCommitHolds && !bFireHolds && !bLightHolds && !bTraversalHolds &&
		!HoldsCabinetTransition(Reason, Priority) && !HoldsAttackTransition(Priority);
	if (bTraversalHolds && (!bStrategyOnly || IsStrategicModeActive())) { HoldTransition(NewState, Reason, Priority); }

	FEnemyTransitionRecord Record;
	Record.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	Record.From = From;
	Record.To = NewState;
	Record.Reason = Reason;
	Record.Priority = Priority;
	Record.PlanId = PlanId;
	Record.bAccepted = bAccepted;
	TransitionLog.Add(Record);

	if (EnemyAIConsole::ShouldLogTransitions())
	{
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] %s -> %s (%s, P%d)%s"),
			*GetNameSafe(GetOwner()),
			*EnemyAIText::StateName(From), *EnemyAIText::StateName(NewState),
			*EnemyAIText::ReasonName(Reason), static_cast<int32>(Priority),
			bAccepted ? TEXT("") : TEXT(" REJECTED"));
	}

	if (!bAccepted) { return false; }

	// Any accepted change ends a pending sight decision; a different plan ends the active one.
	bSightDecisionPending = false;
	if (ActiveIntent.IsValid() && PlanId != ActiveIntent.PlanId)
	{
		const bool bEngageContinues = ActiveIntent.Strategy == EEnemyStrategy::DirectEngage &&
			(NewState == EEnemyStateType::Chase || NewState == EEnemyStateType::Attack ||
				NewState == EEnemyStateType::BreachDoor);
		if (!bEngageContinues)
		{
			FinishActivePlan(EEnemyPlanResult::Preempted);
		}
	}

	SetState(NewState);
	return true;
}

void UEnemyStateMachineComponent::ForceEnterInitialState(EEnemyStateType InitialState)
{
	if (bInitialStateEntered || CurrentState == EEnemyStateType::Dead) { return; }
	bInitialStateEntered = true;

	// CurrentState defaults to Idle, so SetState(Idle) used to skip EnterState
	// and the Idle timer/look never started (B1). Enter explicitly instead.
	CurrentState = InitialState;
	ApplyStateMovementSpeed(0.f);
	EnterState(CurrentState);

	FEnemyTransitionRecord Record;
	Record.Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	Record.From = InitialState;
	Record.To = InitialState;
	Record.Reason = EEnemyTransitionReason::Initial;
	Record.Priority = EEnemyTransitionPriority::Strategy;
	Record.bAccepted = true;
	TransitionLog.Add(Record);

	if (EnemyAudioComponent)
	{
		EnemyAudioComponent->NotifyStateChanged(CurrentState);
	}
}

void UEnemyStateMachineComponent::ReturnToPassiveBehavior(EEnemyTransitionReason Reason)
{
	// Legacy order, shared by every 'go back to normal' branch:
	// remembered sight -> Chase, open clue -> Investigate, patrol points -> Patrol, else Idle.
	// The strategy layer adds Search here in Phase 2 (EnemyAI_Design.md 2.5.4).
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, Reason, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (bHasHeardLocation)
	{
		RequestStateTransition(EEnemyStateType::Investigate, Reason, EEnemyTransitionPriority::Invalidation);
		return;
	}

	// Strategy layer only: a cold trail still worth following becomes a room search.
	if (CanStartSearch())
	{
		RequestStateTransition(EEnemyStateType::Search, Reason, EEnemyTransitionPriority::Strategy);
		return;
	}

	RequestStateTransition(
		PatrolPoints.Num() > 0 ? EEnemyStateType::Patrol : EEnemyStateType::Idle,
		Reason, EEnemyTransitionPriority::Invalidation);
}

bool UEnemyStateMachineComponent::IsStrategicModeActive() const
{
	// The decision layer arrives in Phase 3; until then the flag only gates
	// strategy-only branches such as Search.
	return bEnableStrategicAI && EnemyAIConsole::IsStrategicAIAllowed();
}

void UEnemyStateMachineComponent::SetState(EEnemyStateType NewState)
{
	if (CurrentState == NewState) return;

	CancelDoorOpen();
	CancelLadderWait();
	// After the blow the arms go back while it walks on.
	if (IsStriking() || NewState == EEnemyStateType::Dead) { CancelAttackAction(); }
	ExitState(CurrentState);
	CurrentState = NewState;
	if (!CanAimDodgeInState()) { StopAimDodge(); }
	if (NewState == EEnemyStateType::Dead) { StopHitStagger(); }

	// Transition effects belong to the state lifecycle; no AI-priority policy here.
	ApplyStateMovementSpeed(0.f);
	EnterState(CurrentState);

	if (EnemyAudioComponent)
	{
		EnemyAudioComponent->NotifyStateChanged(CurrentState);
	}
}

EEnemyStateType UEnemyStateMachineComponent::GetCurrentState() const
{
	return CurrentState;
}

bool UEnemyStateMachineComponent::IsInDefensiveState() const
{
	return IsDefensiveState();
}

void UEnemyStateMachineComponent::NotifyThreatSeen(AActor* SeenThreat)
{
	if (SeenThreat)
	{
		// Called only from a real sight event, so the live position is known here.
		TargetActor = SeenThreat;
		bTargetCurrentlyVisible = true;
		RecordThreat(SeenThreat);
	}
}

void UEnemyStateMachineComponent::EnterState(EEnemyStateType NewState)
{
	switch (NewState)
	{
	case EEnemyStateType::Idle:
		Task_StopMovement();
		GetWorld()->GetTimerManager().SetTimer(
			IdleToPatrolTimerHandle,
			this,
			&UEnemyStateMachineComponent::OnIdleFinished,
			IdleToPatrolTime,
			false
		);
		BeginIdleLook();
		break;

	case EEnemyStateType::Patrol:
		bIsWaitingAtPatrolPoint = false;
		MoveToCurrentPatrolPoint();
		//SetOrientRotationToMovement(true);
		break;

	case EEnemyStateType::Chase:
		// A Chase owns no blood-trail tracking context.
		ClearBloodTrail();
		ResetDoorBreachProgress();
		ResetPlayerMemoryMove();
		bHasCombatDodgeWaypoint = false;
		bForceCombatDodgeRepath = true;

		//FTimerManager& TimerManager = GetWorld()->GetTimerManager();
		GetWorld()->GetTimerManager().ClearTimer(TargetDurationTimerHandle);

		if (EnemyAudioComponent)
		{
			EnemyAudioComponent->PlayEvent(EEnemyAudioEvent::ChaseStart);
		}

		break;

	case EEnemyStateType::BreachDoor:
	{
		Task_StopMovement();
		DoorBreachStartedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		LastDoorApproachMoveAt = -BIG_NUMBER;
		bHasDoorBreachApproachPosition = false;
		break;
	}

	case EEnemyStateType::EvadeImpact:
	{
		Task_StopMovement();
		ImpactEvadeStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
		if (bHasImpactEvadeLocation)
		{
			MoveToImpactEvadeLocation();
		}
		break;
	}

	case EEnemyStateType::Investigate:
		InvestigateStartTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		bIsWaitingAtInvestigateLocation = false;
		MoveToLastHeardLocation();
		break;

	case EEnemyStateType::Search:
		EnterSearch();
		break;

	case EEnemyStateType::Observe:
	case EEnemyStateType::Stalk:
	case EEnemyStateType::Relocate:
	case EEnemyStateType::AmbushWait:
		EnterStrategyState(NewState);
		break;

	case EEnemyStateType::Deceive:
		EnterDeceive();
		break;

	case EEnemyStateType::InteractEnvironment:
		EnterInteractEnvironment();
		break;

	case EEnemyStateType::CabinetSearch:
		EnterCabinetSearch();
		break;

	case EEnemyStateType::TrackBlood:
	{
		if (CurrentBloodStain && AIController)
		{
			AIController->MoveToLocationPoint_Upgrade(CurrentBloodStain->GetActorLocation(), BloodTrackAcceptanceRadius);
		}
		break;
	}
	case EEnemyStateType::Flee:
	{
		AccumulatedBurstDamage = 0.f;
		FleeBlockedCount = 0;
		FleeProgressTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
		FleeProgressLocation = Enemy ? Enemy->GetActorLocation() : FVector::ZeroVector;

		// Searched here and not before the transition: only Flee may plan a way through a closed door.
		// Without a location UpdateFlee searches again, or ends the retreat.
		if (!SelectNextHideLocation())
		{
			Task_StopMovement();
		}
		break;
	}

	case EEnemyStateType::Hide:
		Task_StopMovement();
		HideStartTime = GetWorld()->GetTimeSeconds();
		break;

	case EEnemyStateType::Recover:
		Task_StopMovement();
		// Real cover was found: a later exposure starts a fresh retreat.
		FleeElapsed = 0.f;
		RejectedHideLocations.Reset();
		break;

	case EEnemyStateType::Attack:
		Task_StopMovement();
		break;

	case EEnemyStateType::Dead:
		// Pending callbacks (target memory, idle, patrol, investigate wait...)
		// must not try to leave Dead after death (B7).
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearAllTimersForObject(this);
		}
		Task_StopMovement();
		ClearTarget();
		ClearThreat();
		bChaseExhausted = false;

		if (EnemyAudioComponent)
		{
			EnemyAudioComponent->NotifyDeath();
		}

		SetComponentTickEnabled(false);
		break;
	}
}

void UEnemyStateMachineComponent::ExitState(EEnemyStateType OldState)
{
	switch (OldState)
	{
	case EEnemyStateType::Search:
		ExitSearch();
		break;
	case EEnemyStateType::Observe:
	case EEnemyStateType::Stalk:
	case EEnemyStateType::Relocate:
	case EEnemyStateType::AmbushWait:
		ExitStrategyState(OldState);
		break;
	case EEnemyStateType::Deceive:
		ExitDeceive();
		break;
	case EEnemyStateType::InteractEnvironment:
		ExitInteractEnvironment();
		break;
	case EEnemyStateType::CabinetSearch:
		ExitCabinetSearch();
		break;
	case EEnemyStateType::Idle:
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearTimer(IdleToPatrolTimerHandle);
		}
		break;
	case EEnemyStateType::Patrol:
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearTimer(PatrolWaitTimerHandle);
		}
		bIsWaitingAtPatrolPoint = false;
		break;

	case EEnemyStateType::Chase:
		ResetCombatDodgeMovement();
		ResetPlayerMemoryMove();
		ClearChaseHitReaction();
		break;

	case EEnemyStateType::TrackBlood:
		// Leaving TrackBlood always releases tracked stain/owner memory.
		ClearBloodTrail();
		break;

	case EEnemyStateType::BreachDoor:
		BreachDoorTarget.Reset();
		bHasDoorBreachApproachPosition = false;
		break;

	case EEnemyStateType::EvadeImpact:
		bHasImpactEvadeLocation = false;
		break;

	case EEnemyStateType::Investigate:
		if (GetWorld())
		{
			GetWorld()->GetTimerManager().ClearTimer(InvestigateWaitTimerHandle);
		}
		bIsWaitingAtInvestigateLocation = false;
		break;

	case EEnemyStateType::Flee:
		break;

	case EEnemyStateType::Hide:
		break;

	case EEnemyStateType::Recover:
		break;

	case EEnemyStateType::Attack:
		break;

	case EEnemyStateType::Dead:
		break;
	}
}

void UEnemyStateMachineComponent::UpdateState(float DeltaTime)
{
	if (!Enemy) return;

	if (Enemy->IsDead())
	{
		RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
		return;
	}

	if (UpdateSightDecisionPending(DeltaTime)) { return; }
	if (UpdateDoorOpen(DeltaTime)) { return; }
	if (UpdateCabinetSighting()) { return; }

	switch (CurrentState)
	{
	case EEnemyStateType::CabinetSearch:
		UpdateCabinetSearch(DeltaTime);
		break;

	case EEnemyStateType::Idle:
		UpdateIdle(DeltaTime);
		break;

	case EEnemyStateType::Patrol:
		UpdatePatrol(DeltaTime);
		break;

	case EEnemyStateType::Chase:
		UpdateChase(DeltaTime);
		break;

	case EEnemyStateType::BreachDoor:
		UpdateBreachDoor(DeltaTime);
		break;

	case EEnemyStateType::EvadeImpact:
		UpdateEvadeImpact(DeltaTime);
		break;

	case EEnemyStateType::Investigate:
		UpdateInvestigate(DeltaTime);
		break;

	case EEnemyStateType::TrackBlood:
		UpdateTrackBlood(DeltaTime);
		break;

	case EEnemyStateType::Flee:
		UpdateFlee(DeltaTime);
		break;

	case EEnemyStateType::Hide:
		UpdateHide(DeltaTime);
		break;

	case EEnemyStateType::Recover:
		UpdateRecover(DeltaTime);
		break;

	case EEnemyStateType::Attack:
		UpdateAttack(DeltaTime);
		break;

	case EEnemyStateType::Dead:
		UpdateDead(DeltaTime);
		break;

	case EEnemyStateType::Search:
		UpdateSearch(DeltaTime);
		break;

	case EEnemyStateType::Observe:
		UpdateObserve(DeltaTime);
		break;

	case EEnemyStateType::Stalk:
		UpdateStalk(DeltaTime);
		break;

	case EEnemyStateType::Relocate:
		UpdateRelocate(DeltaTime);
		break;

	case EEnemyStateType::AmbushWait:
		UpdateAmbushWait(DeltaTime);
		break;

	case EEnemyStateType::Deceive:
		UpdateDeceive(DeltaTime);
		break;

	case EEnemyStateType::InteractEnvironment:
		UpdateInteractEnvironment(DeltaTime);
		break;

	default:
		break;
	}
}

void UEnemyStateMachineComponent::UpdateIdle(float DeltaTime)
{
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanSearchForBlood())
	{
		LastBloodSearchTime = GetWorld()->GetTimeSeconds();
		if (TryAcquireBloodTrail()) { return; }
	}

	UpdateIdleLook(DeltaTime);
}

void UEnemyStateMachineComponent::UpdatePatrol(float DeltaTime)
{
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanSearchForBlood())
	{
		LastBloodSearchTime = GetWorld()->GetTimeSeconds();
		if (TryAcquireBloodTrail()) { return; }
	}

	if (PatrolPoints.Num() <= 0)
	{
		RequestStateTransition(EEnemyStateType::Idle, EEnemyTransitionReason::PatrolPointsMissing, EEnemyTransitionPriority::Invalidation);
		return;
	}

	if (bIsWaitingAtPatrolPoint)
	{
		return;
	}

	FVector TargetLocation = Enemy->GetActorLocation() + Enemy->GetVelocity();
	RotateToTargetDirection(DeltaTime, TargetLocation);
	//RotateToTargetDirection(DeltaTime, GetCurrPatrolPointLocation());

	const float Now = GetWorld()->GetTimeSeconds();
	if (IsAtPatrolGoal())
	{
		bIsWaitingAtPatrolPoint = true;
		Task_StopMovement();

		GetWorld()->GetTimerManager().SetTimer(
			PatrolWaitTimerHandle,
			this,
			&UEnemyStateMachineComponent::OnPatrolWaitFinished,
			PatrolWaitTime,
			false
		);

		return;
	}

	if (FVector::DistSquared2D(Enemy->GetActorLocation(), PatrolProgressLocation) > FMath::Square(30.f))
	{
		PatrolProgressLocation = Enemy->GetActorLocation();
		PatrolProgressTime = Now;
	}

	// A move can fail or end early (door closed on the way, no controller or NavMesh yet,
	// another pawn in the way). One request per state entry left the Enemy standing here.
	const bool bMoving = IsValid(AIController) && AIController->IsFollowingAPath();
	const bool bStuck = Now - PatrolProgressTime >= 2.f;
	if ((!bMoving || bStuck) && Now - LastPatrolMoveTime >= 1.f)
	{
		if (bHasPatrolGoal && bStuck && !bPatrolRoaming)
		{
			// Something the NavMesh does not know blocks the way: leave this point out for a while.
			PatrolPointBlockedUntil.Add(CurrentPatrolIndex, Now + 30.f);
			SelectNextPatrolPoint();
		}
		MoveToCurrentPatrolPoint();
	}
}


// -----------------------------------------------------------------------------
// Door breach (AI knows an obstructing door, NOT the player position through it)
// -----------------------------------------------------------------------------
void UEnemyStateMachineComponent::ResetDoorBreachProgress()
{
	if (!GetWorld() || !Enemy) return;
	LastDoorChaseProgressLocation = Enemy->GetActorLocation();
	LastDoorChaseProgressAt = GetWorld()->GetTimeSeconds();
}

void UEnemyStateMachineComponent::UpdateDoorChaseMovementProgress()
{
	if (!Enemy || !GetWorld()) return;
	const FVector Here = Enemy->GetActorLocation();
	if (LastDoorChaseProgressAt < -100000.f ||
		FVector::DistSquared2D(Here, LastDoorChaseProgressLocation) >=
		FMath::Square(DoorBreachStallProgressDistance))
	{
		LastDoorChaseProgressLocation = Here;
		LastDoorChaseProgressAt = GetWorld()->GetTimeSeconds();
	}
}

bool UEnemyStateMachineComponent::IsDoorChaseMovementStalled() const
{
	return IsValid(Enemy) && GetWorld() &&
		Enemy->GetVelocity().SizeSquared2D() < FMath::Square(35.f) &&
		GetWorld()->GetTimeSeconds() - LastDoorChaseProgressAt >= DoorBreachStallDuration;
}

bool UEnemyStateMachineComponent::IsDoorBlockingLineTo(
	const ADestructibleDoor* Door, const FVector& Goal) const
{
	if (!IsValid(Door) || !IsValid(Enemy) || !GetWorld()) return false;
	FVector Start = Enemy->GetActorLocation() + FVector(0.f, 0.f, 80.f);
	FVector End = Goal + FVector(0.f, 0.f, 80.f);
	if (FVector::DistSquared2D(Start, End) < FMath::Square(40.f)) return false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyDoorBlockingTrace), false);
	Params.AddIgnoredActor(Enemy);
	if (HasTarget()) Params.AddIgnoredActor(TargetActor.Get());

	FHitResult Result;
	return GetWorld()->LineTraceSingleByChannel(Result, Start, End, ECC_Visibility, Params)
		&& Result.GetActor() == Door;
}

bool UEnemyStateMachineComponent::FindDoorBlockingDestination(
	const FVector& Goal, ADestructibleDoor*& OutDoor) const
{
	OutDoor = nullptr;
	if (!IsValid(Enemy) || !GetWorld()) return false;
	const FVector Start = Enemy->GetActorLocation() + FVector(0.f, 0.f, 80.f);
	const FVector End = Goal + FVector(0.f, 0.f, 80.f);
	if (FVector::DistSquared2D(Start, End) <= FMath::Square(80.f)) return false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyDoorCandidateTrace), false);
	Params.AddIgnoredActor(Enemy);
	if (HasTarget()) Params.AddIgnoredActor(TargetActor.Get());
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(
		Hit, Start, End, ECC_Visibility, Params)) return false;

	// A door that can be opened with its panel, or one that is weak enough to be breached.
	ADestructibleDoor* Candidate = Cast<ADestructibleDoor>(Hit.GetActor());
	if (!IsValid(Candidate) || Candidate->OpensByItselfFor(Enemy) || (!Candidate->CanEnemyBreachDoor() &&
		!CanOpenDoorFrom(Candidate, Enemy->GetActorLocation()))) return false;
	const FVector Surface = Candidate->GetEnemyBreachSurfacePoint(Enemy->GetActorLocation());
	if (FVector::DistSquared2D(Enemy->GetActorLocation(), Surface) >
		FMath::Square(DoorBreachDetectionRadius)) return false;

	OutDoor = Candidate;
	return true;
}

bool UEnemyStateMachineComponent::IsDoorSignificantObstacle(const FVector& Goal) const
{
	if (!IsValid(Enemy) || !GetWorld()) return false;
	// Prefer a reasonable walking detour over needlessly attacking a door.
	const FVector Start = Enemy->GetActorLocation();
	const float Direct = FVector::Dist2D(Start, Goal);
	if (Direct < 80.f) return false;
	UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
		GetWorld(), Start, Goal, Enemy);
	if (!IsValid(Path) || !Path->IsValid() || Path->IsPartial() ||
		Path->PathPoints.Num() < 2)
	{
		return true; // no complete NavMesh route to a tracked/investigated goal
	}
	// The link through a door with a panel makes the route complete although the door is closed.
	if (Path->GetPath().IsValid() && IsClosedDoorOnPath(*Path->GetPath(), false)) { return true; }

	float RouteLength = 0.f;
	for (int32 Index = 1; Index < Path->PathPoints.Num(); ++Index)
	{
		RouteLength += FVector::Dist2D(Path->PathPoints[Index - 1], Path->PathPoints[Index]);
	}
	return RouteLength > Direct * DoorBreachDetourRatio || IsDoorChaseMovementStalled();
}

bool UEnemyStateMachineComponent::TryBeginDoorBreach(
	const FVector& Goal, EEnemyStateType ReturnState)
{
	if ((!bEnableDoorBreach && !bEnableDoorOpen) || !Enemy || !GetWorld() ||
		CurrentState == EEnemyStateType::BreachDoor || IsDefensiveState()) return false;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - LastDoorBreachCheckAt < DoorBreachSearchInterval ||
		Now - LastDoorBreachAbortAt < DoorBreachFailureCooldown) return false;
	LastDoorBreachCheckAt = Now;

	ADestructibleDoor* Found = nullptr;
	if (!FindDoorBlockingDestination(Goal, Found) ||
		!IsDoorSignificantObstacle(Goal)) return false;

	// Breaking the door is only for doors whose panel cannot be used.
	if (TryBeginDoorOpen(Found)) return true;
	if (!bEnableDoorBreach || !Found->CanEnemyBreachDoor()) return false;

	BreachDoorTarget = Found;
	DoorBreachReturnState = ReturnState;
	RequestStateTransition(EEnemyStateType::BreachDoor, EEnemyTransitionReason::DoorBlocked, EEnemyTransitionPriority::ForcedCombat);
	return true;
}

bool UEnemyStateMachineComponent::FindDoorBreachApproachPosition(
	const ADestructibleDoor* Door, FVector& OutLocation) const
{
	if (!IsValid(Door) || !Enemy || !GetWorld()) return false;
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) return false;
	const FVector Start = Enemy->GetActorLocation();
	const FVector Surface = Door->GetEnemyBreachSurfacePoint(Start);
	FVector Away = (Start - Surface).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = (Start - Door->GetActorLocation()).GetSafeNormal2D();
	if (Away.IsNearlyZero()) Away = Enemy->GetActorForwardVector() * -1.f;

	const float Reach = FMath::Min(DoorBreachAttackReach,
		FMath::Max(35.f, Enemy->AttackRange));
	// Try progressively nearer approach points on THIS side of the door.
	// Only choose a NavMesh location from which melee can actually reach it.
	const float OffsetScales[] = { 1.f, 0.68f, 0.45f };
	for (const float Scale : OffsetScales)
	{
		const FVector Candidate = Surface + Away * DoorBreachApproachOffset * Scale;
		FNavLocation Projected;
		if (!Nav->ProjectPointToNavigation(Candidate, Projected,
			FVector(140.f, 140.f, 280.f))) continue;
		// Rejected projections that landed on the far side of the doorway.
		if (FVector::DotProduct(Projected.Location - Surface, Away) < 5.f) continue;
		if (FVector::Dist2D(Projected.Location,
			Door->GetEnemyBreachSurfacePoint(Projected.Location)) > Reach - 10.f)
			continue;

		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
			GetWorld(), Start, Projected.Location, Enemy);
		if (!IsValid(Path) || !Path->IsValid() || Path->IsPartial()) continue;

		OutLocation = Projected.Location;
		return true;
	}
	return false;
}

void UEnemyStateMachineComponent::UpdateBreachDoor(float DeltaTime)
{
	if (!Enemy || !GetWorld()) return;
	ADestructibleDoor* Door = BreachDoorTarget.Get();
	if (!IsValid(Door) || Door->IsDead() || Door->IsDoorOpen() ||
		!Door->CanEnemyBreachDoor())
	{
		FinishDoorBreach(false);
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - DoorBreachStartedAt >= DoorBreachMaximumDuration)
	{
		FinishDoorBreach(true);
		return;
	}

	// The door must STILL be the first obstruction toward our last-known
	// sight position (or the approximate gunshot investigation destination).
	// Never allow raw interface damage on a door behind some other wall.
	FVector IntendedGoal = DoorBreachReturnState == EEnemyStateType::Investigate
		? LastHeardLocation : LastSeenTargetLocation;
	const bool bHaveIntendedGoal = DoorBreachReturnState == EEnemyStateType::Investigate
		? bHasHeardLocation : bHasLastSeenTargetLocation;
	if (bHaveIntendedGoal &&
		!IsDoorBlockingLineTo(Door,
			bTargetCurrentlyVisible && HasTarget()
			? TargetActor->GetActorLocation() : IntendedGoal))
	{
		FinishDoorBreach(false);
		return;
	}

	const FVector Here = Enemy->GetActorLocation();
	const FVector Surface = Door->GetEnemyBreachSurfacePoint(Here);
	const float Distance = FVector::Dist2D(Here, Surface);
	const float AttackReach = FMath::Min(DoorBreachAttackReach,
		FMath::Max(35.f, Enemy->AttackRange));

	if (Distance <= AttackReach)
	{
		Task_StopMovement();
		RotateToTargetDirection(DeltaTime, Surface);
		// CanAttack() requires a Player target in the original implementation;
		// door damage must use the same cooldown even after sight memory expires.
		const bool bCooldownReady = Now - LastAttackTime >= GetAttackCooldown();
		if (bCooldownReady)
		{
			if (StaminaComponent && !StaminaComponent->CanConsume(AttackStaminaCost))
			{
				FinishDoorBreach(true); // no endless empty attack animation
				return;
			}
			if (StaminaComponent) StaminaComponent->ConsumeStamina(AttackStaminaCost);
			// The damage is done when the hands reach the door.
			BeginAttackAction(Door, AttackReach);
		}
		return;
	}

	// Door remains ahead; move only to a point on our side of the intact mesh.
	if (Now - LastDoorApproachMoveAt >= DoorBreachMoveRequestInterval)
	{
		LastDoorApproachMoveAt = Now;
		FVector Approach;
		if (!FindDoorBreachApproachPosition(Door, Approach))
		{
			FinishDoorBreach(true);
			return;
		}
		DoorBreachApproachPosition = Approach;
		bHasDoorBreachApproachPosition = true;
		if (!IsValid(AIController))
			AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
		if (!IsValid(AIController) ||
			// Stop close enough to hit the door from there.
			!AIController->MoveToDoorBreachPosition(Approach, FMath::Min(DoorBreachApproachAcceptance,
				(AttackReach - FVector::Dist2D(Approach, Door->GetEnemyBreachSurfacePoint(Approach))) * 0.7f)))
		{
			FinishDoorBreach(true);
			return;
		}
	}
	const FVector FacingPoint = Enemy->GetActorLocation() + Enemy->GetVelocity();
	RotateToTargetDirection(DeltaTime, FacingPoint);

#if ENABLE_DRAW_DEBUG
	if (bDrawDoorBreachDebug && EnemyAIConsole::ShouldDrawOverhead())
	{
		DrawDebugSphere(GetWorld(), Surface, 18.f, 10, FColor::Orange, false, 0.15f);
		if (bHasDoorBreachApproachPosition)
			DrawDebugLine(GetWorld(), Here, DoorBreachApproachPosition, FColor::Orange, false, 0.15f, 0, 2.f);
	}
#endif
}

void UEnemyStateMachineComponent::FinishDoorBreach(bool bFailed)
{
	if (!GetWorld()) return;
	if (bFailed) LastDoorBreachAbortAt = GetWorld()->GetTimeSeconds();
	Task_StopMovement();

	// ExitState(BreachDoor) clears the weak pointer.
	if (DoorBreachReturnState == EEnemyStateType::Chase &&
		CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::DoorFinished, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::DoorFinished, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	// Hearing is not equivalent to an exact player location. If sight has
	// expired, investigate the last known sight position or earlier sound.
	if (bHasHeardLocation)
	{
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::DoorFinished, EEnemyTransitionPriority::Invalidation);
	}
	else
	{
		ReturnToPassiveBehavior(EEnemyTransitionReason::DoorFinished);
	}
}

void UEnemyStateMachineComponent::UpdateChase(float DeltaTime)
{
	if (!HasPriorityPlayerPositionMemory())
	{
		StopChase();
		return;
	}

	if (HealthComponent && HealthComponent->IsDead())
	{
		RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
		return;
	}

	if (StaminaComponent)
	{
		const float ChaseCost = ChaseStaminaCostPerSecond * DeltaTime;

		// ConsumeStamina(0) returns false, so a zero cost must not end the Chase.
		const bool bOutOfStamina = ChaseCost > 0.f && !StaminaComponent->ConsumeStamina(ChaseCost);
		if (bOutOfStamina && !IsForcedEngageCondition())
		{
			// Stay out of Chase until stamina recovers to ChaseResumeStaminaPercent,
			// otherwise remembered sight pulls the Enemy straight back (B3).
			bChaseExhausted = true;
			ReturnToPassiveBehavior(EEnemyTransitionReason::StaminaExhausted);
			return;
		}
	}

	// When vision is lost, navigate ONLY to the last VISUALLY confirmed position.
	// This branch never reads TargetActor's live position and never attacks blindly.
	if (!bTargetCurrentlyVisible || !HasTarget())
	{
		UpdatePlayerMemoryChase(DeltaTime);
		return;
	}

	// Continue the normal moving-Actor Chase only with confirmed sight.
	bPlayerMemoryMoveIssued = false;

	// A closed, weakened door may be blocking the chase even when NavMesh
	// suggests a direct path through it. Detect only the FIRST visible blocker.
	// Zigzag / attack target only after this obstacle priority is resolved.
	if (bTargetCurrentlyVisible && HasTarget())
	{
		LastSeenTargetLocation = TargetActor->GetActorLocation();
		bHasLastSeenTargetLocation = true;
		LastSeenTargetTime = GetWorld() ? GetWorld()->GetTimeSeconds() : LastSeenTargetTime;
	}
	UpdateDoorChaseMovementProgress();
	if (bTargetCurrentlyVisible || bHasLastSeenTargetLocation)
	{
		const FVector ObstacleGoal = bTargetCurrentlyVisible
			? TargetActor->GetActorLocation() : LastSeenTargetLocation;
		if (TryBeginDoorBreach(ObstacleGoal, EEnemyStateType::Chase)) return;
	}

	// Movement plan: first honor the existing melee range, then use
	// time-limited, navmesh-based lateral waypoints while under fire.
	const bool bDirectChaseNearTarget = ShouldPrioritizeDirectChase();
	const bool bImmediateImpactDanger = !bDirectChaseNearTarget &&
		IsCombatDodgeActive() && IsRecentImpactForDodge() &&
		FVector::Dist2D(Enemy->GetActorLocation(), LastImpactLocation) <= CombatDodgeHazardRadius;
	if (IsTargetInAttackRange() && !bImmediateImpactDanger)
	{
		RequestStateTransition(EEnemyStateType::Attack, EEnemyTransitionReason::AttackRange, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	const FVector MovementLookPoint = Enemy->GetActorLocation() + Enemy->GetVelocity();
	RotateToTargetDirection(DeltaTime, MovementLookPoint);

	// A close, sight-confirmed player has priority over impact avoidance.
	// Cancel the lateral waypoint state and request the real moving Actor goal.
	// AEnemyBaseAIController caches MoveToActor requests, so this is safe per Tick.
	if (bDirectChaseNearTarget)
	{
		ResetCombatDodgeMovement();
		Task_MoveToTarget();
		return;
	}

	if (UpdateCombatDodgeChase())
	{
		return;
	}

	// Previous behavior when not seeing the target, when fire stopped, or
	// if no complete navigable lateral path exists.
	Task_MoveToTarget();
}

void UEnemyStateMachineComponent::UpdateAttack(float DeltaTime)
{
	// An Actor reference is not equivalent to live sight.
	if (!bTargetCurrentlyVisible)
	{
		if (HasPriorityPlayerPositionMemory())
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::AttackRangeLost, EEnemyTransitionPriority::ForcedCombat);
		}
		else
		{
			StopChase();
		}
		return;
	}

	if (!HasTarget())
	{
		RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::TargetLost, EEnemyTransitionPriority::Invalidation);
		return;
	}

	if (ShouldLoseTarget())
	{
		ClearTarget();
		RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::TargetLost, EEnemyTransitionPriority::Invalidation);
		return;
	}

	if (!IsTargetInAttackRange())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::AttackRangeLost, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	// The player can be in melee range but behind a closed door.
	UpdateDoorChaseMovementProgress();
	if ((bTargetCurrentlyVisible || bHasLastSeenTargetLocation) && TryBeginDoorBreach(
		bTargetCurrentlyVisible ? TargetActor->GetActorLocation() : LastSeenTargetLocation,
		EEnemyStateType::Chase)) return;

	Task_StopMovement();
	RotateToTarget(DeltaTime);

	if (CanAttack())
	{
		if (StaminaComponent && !StaminaComponent->CanConsume(AttackStaminaCost))
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::AttackRangeLost, EEnemyTransitionPriority::ForcedCombat);
			return;
		}

		if (StaminaComponent)
		{
			StaminaComponent->ConsumeStamina(AttackStaminaCost);
		}

		BeginAttackAction(TargetActor);
	}
}

void UEnemyStateMachineComponent::UpdateFlee(float DeltaTime)
{
	if (!Enemy || !HealthComponent)
	{
		return;
	}

	if (HealthComponent->IsDead())
	{
		RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
		return;
	}

	// Every way out of Flee is bounded: cover reached, no location left, or time over.
	const float Now = GetWorld()->GetTimeSeconds();
	FleeElapsed += DeltaTime;
	if (FleeElapsed >= MaximumFleeTime)
	{
		EndFleeWithoutCover(TEXT("time over"));
		return;
	}

	if (!bHasValidHideLocation && !SelectNextHideLocation())
	{
		EndFleeWithoutCover(TEXT("no reachable hide location"));
		return;
	}

	RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());

	// Judge the spot where the Enemy really stands, the same way Hide does.
	if (IsAtHideLocation() && !IsLocationExposedToThreat(Enemy->GetNavAgentLocation()))
	{
		RequestStateTransition(EEnemyStateType::Hide, EEnemyTransitionReason::HideReached, EEnemyTransitionPriority::Survival);
		return;
	}

	if (FVector::DistSquared2D(Enemy->GetActorLocation(), FleeProgressLocation) > FMath::Square(50.f))
	{
		FleeProgressLocation = Enemy->GetActorLocation();
		FleeProgressTime = Now;
		FleeBlockedCount = 0;
	}

	const bool bMoving = IsValid(AIController) && AIController->IsFollowingAPath();
	const bool bArrivedExposed = !bMoving && IsAtHideLocation();
	if (bArrivedExposed || Now - FleeProgressTime >= FleeStuckTime)
	{
		// Still visible there, or the way is blocked: never wait at this location.
		RejectedHideLocations.Add(HideLocation);
		if (!bArrivedExposed && ++FleeBlockedCount >= 3)
		{
			EndFleeWithoutCover(TEXT("cannot move"));
		}
		else if (!SelectNextHideLocation())
		{
			EndFleeWithoutCover(TEXT("no reachable hide location"));
		}
		return;
	}

	if (!bMoving && Now - LastHideMoveTime >= 0.25f)
	{
		Task_MoveToHideLocation();
	}
}

bool UEnemyStateMachineComponent::SelectNextHideLocation()
{
	bHasValidHideLocation = FindHideLocationFromThreat(HideLocation);
	if (!bHasValidHideLocation) { return false; }

	FleeProgressTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	FleeProgressLocation = Enemy ? Enemy->GetActorLocation() : FVector::ZeroVector;
	Task_MoveToHideLocation();
	return true;
}

void UEnemyStateMachineComponent::EndFleeWithoutCover(const TCHAR* Why)
{
	UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] Flee ended without cover: %s (%.1fs)"),
		*GetNameSafe(Enemy), Why, FleeElapsed);

	FleeCooldownUntil = (GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f) + FleeRetryCooldown;
	Task_StopMovement();
	ReturnToPreviousBehavior();
}

bool UEnemyStateMachineComponent::IsFleeOnCooldown() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < FleeCooldownUntil;
}

FNavPathSharedPtr UEnemyStateMachineComponent::FindCompletePath(const FVector& Location) const
{
	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Enemy || !NavigationSystem) { return nullptr; }

	const FVector Start = Enemy->GetNavAgentLocation();
	const ANavigationData* NavData = NavigationSystem->GetNavDataForProps(Enemy->GetNavAgentPropertiesRef(), Start);
	if (!NavData) { return nullptr; }

	const FPathFindingResult Result = NavigationSystem->FindPathSync(FPathFindingQuery(Enemy, *NavData, Start, Location));
	return Result.IsSuccessful() && Result.Path.IsValid() && !Result.Path->IsPartial() ? Result.Path : nullptr;
}

bool UEnemyStateMachineComponent::IsReachableByCompletePath(const FVector& Location, bool bMayOpenDoors) const
{
	const FNavPathSharedPtr Path = FindCompletePath(Location);
	return Path.IsValid() && !IsClosedDoorOnPath(*Path, bMayOpenDoors);
}

void UEnemyStateMachineComponent::UpdateHide(float DeltaTime)
{
	if (!Enemy || !HealthComponent)
	{
		return;
	}

	if (HealthComponent->IsDead())
	{
		RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
		return;
	}

	if (IsLocationExposedToThreat(Enemy->GetNavAgentLocation()))
	{
		RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::HideExposed, EEnemyTransitionPriority::Survival);
		return;
	}

	if (!HasMinimumHideTimeElapsed())
	{
		return;
	}

	if (HealthComponent->GetCurrentHealth() < RecoveryHealthCap)
	{
		RequestStateTransition(EEnemyStateType::Recover, EEnemyTransitionReason::HideReached, EEnemyTransitionPriority::Survival);
		return;
	}

	ReturnToPreviousBehavior();
}

void UEnemyStateMachineComponent::UpdateRecover(float DeltaTime)
{
	if (!Enemy || !HealthComponent)
	{
		return;
	}

	if (HealthComponent->IsDead())
	{
		RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
		return;
	}

	if (IsLocationExposedToThreat(Enemy->GetNavAgentLocation()))
	{
		RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::HideExposed, EEnemyTransitionPriority::Survival);
		return;
	}

	if (!IsRecoveryComplete())
	{
		const float RemainingRecoverableHealth =
			RecoveryHealthCap -
			HealthComponent->GetCurrentHealth();

		const float HealAmount = FMath::Min(
			RecoveryHealthPerSecond * DeltaTime,
			RemainingRecoverableHealth
		);

		HealthComponent->Heal(HealAmount);
	}

	if (IsRecoveryComplete() || HasMaximumHideTimeElapsed())
	{
		ReturnToPreviousBehavior();
	}
}

void UEnemyStateMachineComponent::UpdateDead(float DeltaTime)
{
	// ��� �� ó��
	// Collision ����, Ragdoll, Destroy Timer ��
}

bool UEnemyStateMachineComponent::HasTarget() const
{
	return IsValid(TargetActor);
}

bool UEnemyStateMachineComponent::CanSeeTarget() const
{
	return HasTarget();
}

bool UEnemyStateMachineComponent::IsTargetInAttackRange() const
{
	if (!Enemy || !HasTarget()) return false;
	const float Distance = FVector::Dist(Enemy->GetActorLocation(), TargetActor->GetActorLocation());
	return Distance <= Enemy->AttackRange;
}

bool UEnemyStateMachineComponent::CanAttack() const
{
	if (!Enemy || !HasTarget()) return false;

	const float CurrentTime = GetWorld()->GetTimeSeconds();

	return CurrentTime - LastAttackTime >= GetAttackCooldown();
}

bool UEnemyStateMachineComponent::ShouldLoseTarget() const
{
	if (!Enemy || !HasTarget()) return true;

	// A visually confirmed player remains chaseable even outside the soft
	// memory distance. Sight/lose-sight perception controls visibility; this
	// distance is only a fallback once the player has disappeared.
	// NOTE: SightRadius (2000) was greater than EnemyBase::LoseTargetDistance
	// (1500), which could cancel Chase immediately after seeing the player.
	if (bTargetCurrentlyVisible) return false;

	// Out of sight: judge by the last place the player was SEEN, never by the
	// live actor position behind walls (EnemyAI_Design.md 0.4.1).
	if (!bHasLastSeenTargetLocation) return true;

	const float Distance = FVector::Dist(
		Enemy->GetActorLocation(),
		LastSeenTargetLocation
	);

	return Distance >= Enemy->LoseTargetDistance;
}

bool UEnemyStateMachineComponent::ShouldFlee() const
{
	if (!HealthComponent || HealthComponent->IsDead() || IsFleeOnCooldown())
	{
		return false;
	}

	const bool bLowHealth = HealthComponent->GetHealthPercent() <= FleeHealthThresholdPercent;
	const bool bReceivedBurstDamage = AccumulatedBurstDamage >= BurstDamageThreshold;

	return bLowHealth || bReceivedBurstDamage;
}

bool UEnemyStateMachineComponent::IsDefensiveState() const
{
	return CurrentState == EEnemyStateType::Flee
		|| CurrentState == EEnemyStateType::Hide
		|| CurrentState == EEnemyStateType::Recover;
}

bool UEnemyStateMachineComponent::FindHideLocation(AActor* InThreatActor, FVector& OutLocation) const
{
	if (!Enemy || !InThreatActor || !GetWorld())
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("FindHideLocation Error 1"));

		return false;
	}

	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());

	if (!NavigationSystem)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("FindHideLocation Error 2"));

		return false;
	}

	const FVector EnemyLocation = Enemy->GetActorLocation();
	const FVector ThreatLocation = InThreatActor->GetActorLocation();

	bool bFoundLocation = false;
	float BestScore = -FLT_MAX;
	FVector BestLocation = FVector::ZeroVector;

	for (int32 Index = 0; Index < HideLocationSampleCount; ++Index)
	{
		FNavLocation CandidateNavLocation;

		const bool bFoundReachablePoint =
			NavigationSystem->GetRandomReachablePointInRadius(
				EnemyLocation,
				FleeSearchRadius,
				CandidateNavLocation
			);

		if (!bFoundReachablePoint)
		{
			continue;
		}

		const FVector CandidateLocation = CandidateNavLocation.Location;

		const float DistanceFromThreat = FVector::Dist2D(
			CandidateLocation,
			ThreatLocation
		);

		if (DistanceFromThreat < MinimumFleeDistanceFromPlayer)
		{
			continue;
		}

		if (!IsLocationHiddenFromActor(CandidateLocation, InThreatActor))
		{
			continue;
		}

		const float DistanceFromEnemy = FVector::Dist2D(
			CandidateLocation,
			EnemyLocation
		);

		const float Score =
			DistanceFromThreat -
			DistanceFromEnemy * 0.25f;

		if (Score > BestScore)
		{
			BestScore = Score;
			BestLocation = CandidateLocation;
			bFoundLocation = true;
		}
	}

	if (!bFoundLocation)
	{
		return false;
	}

	OutLocation = BestLocation;

#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawOverhead())
	{
		DrawDebugSphere(
			GetWorld(),
			OutLocation,
			40.f,
			12,
			FColor::Blue,
			false,
			5.f
		);
	}
#endif

	return true;
}

bool UEnemyStateMachineComponent::FindHideLocation_Upgrade(const FVector& ThreatViewLocation, const AActor* IgnoreActor, FVector& OutLocation) const
{
	if (!Enemy || !GetWorld())
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("FindHideLocation failed: invalid Enemy or World"));
		return false;
	}

	UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());

	if (!NavigationSystem)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("FindHideLocation failed: NavigationSystem is null"));
		return false;
	}

	if (FleeSearchRadii.IsEmpty() || HideLocationSampleCount <= 0)
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("FindHideLocation failed: invalid search radii or sample count"));
		return false;
	}

	const FVector EnemyLocation = Enemy->GetActorLocation();
	const FVector ThreatLocation = ThreatViewLocation;
	const float CurrentDistanceFromThreat = FVector::Dist2D(EnemyLocation, ThreatLocation);

	struct FHideCandidate
	{
		FVector Location;
		float Score;
		bool bHidden;
	};
	TArray<FHideCandidate> Candidates;

	const float AngleStep = 360.f / static_cast<float>(HideLocationSampleCount);

	for (int32 RadiusIndex = 0; RadiusIndex < FleeSearchRadii.Num(); ++RadiusIndex)
	{
		const float SearchRadius = FleeSearchRadii[RadiusIndex];

		if (SearchRadius <= 0.f) { continue; }

		const float RingAngleOffset = RadiusIndex % 2 == 0 ? 0.f : AngleStep * 0.5f;

		for (int32 SampleIndex = 0; SampleIndex < HideLocationSampleCount; ++SampleIndex)
		{
			const float AngleDegrees = SampleIndex * AngleStep + RingAngleOffset;
			const float AngleRadians = FMath::DegreesToRadians(AngleDegrees);

			const FVector Direction(FMath::Cos(AngleRadians), FMath::Sin(AngleRadians), 0.f);

			const FVector RawCandidateLocation = EnemyLocation + Direction * SearchRadius;

			FNavLocation ProjectedNavLocation;

			const FVector ProjectionExtent(
				100.f,
				100.f,
				300.f
			);

			const bool bProjectedToNavigation =
				NavigationSystem->ProjectPointToNavigation(
					RawCandidateLocation,
					ProjectedNavLocation,
					ProjectionExtent
				);

			if (!bProjectedToNavigation)
			{
#if ENABLE_DRAW_DEBUG
				if (EnemyAIConsole::ShouldDrawOverhead())
				{
					DrawDebugSphere(
						GetWorld(),
						RawCandidateLocation,
						20.f,
						8,
						FColor::Red,
						false,
						10.f
					);
				}
#endif

				continue;
			}

			const FVector CandidateLocation = ProjectedNavLocation.Location;

			const float DistanceFromThreat = FVector::Dist2D(CandidateLocation, ThreatLocation);

			if (DistanceFromThreat < MinimumFleeDistanceFromPlayer)
			{
#if ENABLE_DRAW_DEBUG
				if (EnemyAIConsole::ShouldDrawOverhead())
				{
					DrawDebugSphere(
						GetWorld(),
						CandidateLocation,
						20.f,
						8,
						FColor::Orange,
						false,
						10.f
					);
				}
#endif

				continue;
			}

			if (RejectedHideLocations.ContainsByPredicate([&CandidateLocation](const FVector& Rejected)
				{ return FVector::DistSquared(Rejected, CandidateLocation) <= FMath::Square(150.f); }))
			{
				continue;
			}

			const float DistanceFromEnemy = FVector::Dist2D(CandidateLocation, EnemyLocation);
			const float Score = DistanceFromThreat - DistanceFromEnemy * 0.25f;

			if (!IsLocationHiddenFromPoint(CandidateLocation, ThreatViewLocation, IgnoreActor))
			{
				// Second choice only: visible, but clearly farther from the threat.
				if (DistanceFromThreat > CurrentDistanceFromThreat + 100.f)
				{
					Candidates.Add({ CandidateLocation, Score, false });
				}
#if ENABLE_DRAW_DEBUG
				if (EnemyAIConsole::ShouldDrawOverhead())
				{
					DrawDebugSphere(
						GetWorld(),
						CandidateLocation,
						20.f,
						8,
						FColor::Yellow,
						false,
						2.f
					);
				}
#endif

				continue;
			}

			Candidates.Add({ CandidateLocation, Score, true });

#if ENABLE_DRAW_DEBUG
			if (EnemyAIConsole::ShouldDrawOverhead())
			{
				DrawDebugSphere(
					GetWorld(),
					CandidateLocation,
					25.f,
					8,
					FColor::Green,
					false,
					3.f
				);
			}
#endif
		}
	}

	Candidates.Sort([](const FHideCandidate& A, const FHideCandidate& B)
	{
		return A.bHidden != B.bHidden ? A.bHidden : A.Score > B.Score;
	});

	// A point behind a closed door or a wall projects onto the NavMesh too, but only a
	// partial path leads there. Walking it left the Enemy standing in Flee forever.
	// Opening a door costs a few seconds under fire: an equally good location with a free way comes first.
	const FHideCandidate* Best = nullptr;
	for (const FHideCandidate& Candidate : Candidates)
	{
		if (Best && Best->bHidden != Candidate.bHidden) { break; } // Hidden behind a door beats visible.

		const EEnemyHideRoute Route = FindHideRoute(Candidate.Location, ThreatLocation);
		if (Route == EEnemyHideRoute::Free)
		{
			Best = &Candidate;
			break;
		}
		if (Route == EEnemyHideRoute::ThroughDoor && !Best) { Best = &Candidate; }
	}

	if (!Best)
	{
		UE_LOG(LogEnemyAI, Verbose, TEXT("FindHideLocation failed: no reachable hide location (%d candidates)"),
			Candidates.Num());
		return false;
	}

	OutLocation = Best->Location;

#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawOverhead())
	{
		DrawDebugSphere(
			GetWorld(),
			OutLocation,
			50.f,
			16,
			FColor::Blue,
			false,
			5.f,
			0,
			3.f
		);

		DrawDebugLine(
			GetWorld(),
			EnemyLocation,
			OutLocation,
			FColor::Blue,
			false,
			5.f,
			0,
			2.f
		);
	}
#endif

	return true;
}

bool UEnemyStateMachineComponent::IsLocationHiddenFromActor(const FVector& Location, AActor* Observer) const
{
	if (!Observer || !GetWorld()) { return false; }

	FVector ViewLocation;
	FRotator ViewRotation;
	Observer->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	return IsLocationHiddenFromPoint(Location, ViewLocation, Observer);
}

bool UEnemyStateMachineComponent::IsLocationHiddenFromPoint(
	const FVector& Location, const FVector& ViewLocation, const AActor* IgnoreActor) const
{
	if (!GetWorld()) { return false; }

	const FVector CandidateViewLocation = Location + FVector(0.f, 0.f, 80.f);

	FHitResult HitResult;

	FCollisionQueryParams QueryParams(
		SCENE_QUERY_STAT(EnemyHideVisibility),
		false
	);

	if (IgnoreActor)
	{
		QueryParams.AddIgnoredActor(IgnoreActor);
	}

	if (Enemy)
	{
		QueryParams.AddIgnoredActor(Enemy);
	}

	const bool bBlocked = GetWorld()->LineTraceSingleByChannel(
		HitResult,
		ViewLocation,
		CandidateViewLocation,
		ECC_Visibility,
		QueryParams
	);

#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawOverhead())
	{
		DrawDebugLine(
			GetWorld(),
			ViewLocation,
			CandidateViewLocation,
			bBlocked ? FColor::Green : FColor::Red,
			false,
			10.f,
			0,
			1.f
		);
	}
#endif

	return bBlocked;
}

bool UEnemyStateMachineComponent::IsLocationExposedToThreat(const FVector& Location) const
{
	FVector ThreatView;
	const AActor* IgnoreActor = nullptr;
	if (!GetThreatViewLocation(ThreatView, IgnoreActor)) { return false; }
	return !IsLocationHiddenFromPoint(Location, ThreatView, IgnoreActor);
}

bool UEnemyStateMachineComponent::FindHideLocationFromThreat(FVector& OutLocation) const
{
	FVector ThreatView;
	const AActor* IgnoreActor = nullptr;
	if (!GetThreatViewLocation(ThreatView, IgnoreActor)) { return false; }
	return FindHideLocation_Upgrade(ThreatView, IgnoreActor, OutLocation);
}

// -----------------------------------------------------------------------------
// Threat knowledge (B4). The threat's live position is read only while it is
// the visible target; otherwise the last known snapshot is used.
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::IsThreatCurrentlyVisible() const
{
	return ThreatActor.IsValid() && bTargetCurrentlyVisible &&
		TargetActor.Get() == ThreatActor.Get();
}

void UEnemyStateMachineComponent::RecordThreat(AActor* NewThreat)
{
	if (!IsValid(NewThreat)) { return; }

	ThreatActor = NewThreat;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	if (bTargetCurrentlyVisible && TargetActor.Get() == NewThreat)
	{
		FRotator ViewRotation;
		NewThreat->GetActorEyesViewPoint(LastKnownThreatViewLocation, ViewRotation);
	}
	else if (HasRecentGunshotMemory())
	{
		// Heard but not seen: hide from the estimated shot origin (eye height).
		LastKnownThreatViewLocation = EstimatedGunshotLocation + FVector(0.f, 0.f, 150.f);
	}
	else if (bHasLastSeenTargetLocation && GetWorld() &&
		Now - LastSeenTargetTime <= TargetMemoryDuration)
	{
		LastKnownThreatViewLocation = LastSeenTargetLocation + FVector(0.f, 0.f, 60.f);
	}
	else
	{
		// Unseen attacker with no other clue: one snapshot at the moment of the hit,
		// i.e. the direction the damage came from. It is never refreshed while unseen.
		FRotator ViewRotation;
		NewThreat->GetActorEyesViewPoint(LastKnownThreatViewLocation, ViewRotation);
	}

	LastKnownThreatTime = Now;
	bHasKnownThreatLocation = true;
}

void UEnemyStateMachineComponent::RefreshThreatFromSight()
{
	// While defending, whoever the Enemy can see is the threat to hide from.
	if (!IsDefensiveState() || !bTargetCurrentlyVisible || !HasTarget()) { return; }

	ThreatActor = TargetActor.Get();
	FRotator ViewRotation;
	TargetActor->GetActorEyesViewPoint(LastKnownThreatViewLocation, ViewRotation);
	LastKnownThreatTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	bHasKnownThreatLocation = true;
}

void UEnemyStateMachineComponent::ClearThreat()
{
	ThreatActor.Reset();
	bHasKnownThreatLocation = false;
	LastKnownThreatTime = -BIG_NUMBER;
	LastKnownThreatViewLocation = FVector::ZeroVector;
}

bool UEnemyStateMachineComponent::GetThreatViewLocation(
	FVector& OutViewLocation, const AActor*& OutIgnoreActor) const
{
	OutIgnoreActor = ThreatActor.Get();

	if (IsThreatCurrentlyVisible())
	{
		FRotator ViewRotation;
		ThreatActor->GetActorEyesViewPoint(OutViewLocation, ViewRotation);
		return true;
	}

	if (bHasKnownThreatLocation)
	{
		OutViewLocation = LastKnownThreatViewLocation;
		return true;
	}

	return false;
}

// -----------------------------------------------------------------------------
// Chase stamina gate (B3)
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::IsForcedEngageCondition() const
{
	if (ShouldPrioritizeDirectChase()) { return true; }
	if (bTargetCurrentlyVisible && IsTargetInAttackRange()) { return true; }
	// Damage does not drive it into the light.
	if (IsKnownPlayerInLight()) { return false; }

	return GetWorld() && HasPriorityPlayerPositionMemory() &&
		GetWorld()->GetTimeSeconds() - LastDamageTakenTime <= ForcedEngageAfterDamageWindow;
}

bool UEnemyStateMachineComponent::CanStartChaseFromMemory() const
{
	if (!HasPriorityPlayerPositionMemory()) { return false; }
	// Strategic mode: a remembered player is a lead for Decision, not an order to Chase (2.5.3).
	if (IsStrategicModeActive() && DecisionComponent && !IsStrategyChaseAllowed()) { return false; }
	// It would only stand in front of the light. A legacy Enemy has nothing better to do.
	if (IsStrategicModeActive() && DecisionComponent && IsKnownPlayerInLight() && !(bTargetCurrentlyVisible && IsTargetInAttackRange())) { return false; }
	return !bChaseExhausted || IsForcedEngageCondition();
}

void UEnemyStateMachineComponent::UpdateChaseExhaustion()
{
	if (!bChaseExhausted) { return; }

	if (!StaminaComponent ||
		StaminaComponent->GetStaminaPercent() >= ChaseResumeStaminaPercent)
	{
		bChaseExhausted = false;
	}
}

bool UEnemyStateMachineComponent::RequestChaseFromSight()
{
	if (CurrentState == EEnemyStateType::BreachDoor || IsDefensiveState() || IsOccupiedWithCabinet()) { return false; }
	if (IsStrategicModeActive() && DecisionComponent)
	{
		return HandleSightAcquired(EEnemyTransitionReason::SightAcquired);
	}
	if (!CanStartChaseFromMemory()) { return false; }

	return RequestStateTransition(EEnemyStateType::Chase,
		EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
}

bool UEnemyStateMachineComponent::IsIdleTimerActive() const
{
	return GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(IdleToPatrolTimerHandle);
}

bool UEnemyStateMachineComponent::IsAtHideLocation() const
{
	if (!Enemy || !bHasValidHideLocation)
	{
		return false;
	}

	// Same 2D spot on another floor is not the hide location.
	const FVector Feet = Enemy->GetNavAgentLocation();
	return FVector::Dist2D(Feet, HideLocation) <= HideAcceptanceRadius &&
		FMath::Abs(Feet.Z - HideLocation.Z) <= 150.f;
}

bool UEnemyStateMachineComponent::IsRecoveryComplete() const
{
	if (!HealthComponent)
	{
		return true;
	}

	return HealthComponent->GetCurrentHealth()
		>= RecoveryHealthCap - KINDA_SMALL_NUMBER;
}

bool UEnemyStateMachineComponent::HasMinimumHideTimeElapsed() const
{
	if (!GetWorld())
	{
		return false;
	}

	return GetWorld()->GetTimeSeconds() - HideStartTime
		>= MinimumHideTime;
}

bool UEnemyStateMachineComponent::HasMaximumHideTimeElapsed() const
{
	if (!GetWorld())
	{
		return false;
	}

	return GetWorld()->GetTimeSeconds() - HideStartTime
		>= MaximumHideTime;
}

void UEnemyStateMachineComponent::BeginFlee(AActor* NewThreat)
{
	if (!Enemy || !HealthComponent) { return; }
	if (CurrentState == EEnemyStateType::Dead) { return; }
	if (!IsDefensiveState() && IsFleeOnCooldown()) { return; }

	// The damage instigator is a threat to hide from, NOT a visual target (B4).
	RecordThreat(NewThreat);

	if (!IsDefensiveState())
	{
		StateBeforeFlee = CurrentState;
		FleeElapsed = 0.f;
		RejectedHideLocations.Reset();
	}

	RecoveryHealthCap = HealthComponent->GetMaxHealth() * RecoveryHealthCapPercent;

	RecoveryHealthCap = FMath::Max(RecoveryHealthCap, HealthComponent->GetCurrentHealth());

	// UpdateFlee owns the destination: hits while running must not change it.
	if (CurrentState == EEnemyStateType::Flee) { return; }

	RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::DamageFlee, EEnemyTransitionPriority::Survival);
}

void UEnemyStateMachineComponent::ReturnToPreviousBehavior()
{
	bHasValidHideLocation = false;
	AccumulatedBurstDamage = 0.f;
	ClearThreat();

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::RecoveryDone, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	switch (StateBeforeFlee)
	{
	case EEnemyStateType::Patrol:
	case EEnemyStateType::Idle:
	case EEnemyStateType::Investigate:
		RequestStateTransition(StateBeforeFlee, EEnemyTransitionReason::RecoveryDone, EEnemyTransitionPriority::Invalidation);
		break;

	default:
		RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::RecoveryDone, EEnemyTransitionPriority::Invalidation);
		break;
	}
}

void UEnemyStateMachineComponent::StopChase()
{
	if (bTargetCurrentlyVisible && HasTarget()) return;

	// Sight-based actor memory has expired. Keep the hearing clue for a
	// separate Investigate; it must never extend confirmed Chase by itself.
	ClearTarget();

	if (CurrentState == EEnemyStateType::BreachDoor)
	{
		return; // allow a committed door strike to complete
	}
	if (CurrentState != EEnemyStateType::Chase &&
		CurrentState != EEnemyStateType::Attack)
	{
		return;
	}
	if (TrySearchCabinetAfterChase()) { return; }

	if (CanStartChaseFromMemory())
	{
		ResetPlayerMemoryMove();
		if (CurrentState != EEnemyStateType::Chase)
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::TargetLost, EEnemyTransitionPriority::ForcedCombat);
		}
		return;
	}

	// No confirmed visual memory remains. Auditory/light clues are for Investigate.
	if (bHasHeardLocation)
	{
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::HearingClue, EEnemyTransitionPriority::Invalidation);
	}
	else
	{
		ReturnToPassiveBehavior(EEnemyTransitionReason::SightMemoryExpired);
	}
}

void UEnemyStateMachineComponent::Task_MoveToTarget()
{
	if (!AIController || !HasTarget()) return;

	AIController->MoveToTarget(TargetActor);
}

void UEnemyStateMachineComponent::Task_AttackTarget()
{
	if (!Enemy || !HasTarget()) return;

	LastAttackTime = GetWorld()->GetTimeSeconds();

	//TODO: AnimNotify���� �ذ��ϱ�
	if (EnemyAudioComponent)
	{
		EnemyAudioComponent->NotifyAttack();
	}

	Enemy->AttackTarget(TargetActor);
}

void UEnemyStateMachineComponent::Task_MoveToHideLocation()
{
	if (!AIController || !bHasValidHideLocation)
	{
		return;
	}

	LastHideMoveTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	AIController->MoveToExactLocationPoint(HideLocation);
}

void UEnemyStateMachineComponent::Task_StopMovement()
{
	if (!AIController) return;

	AIController->StopAIMovement();
}

void UEnemyStateMachineComponent::MoveToCurrentPatrolPoint()
{
	bHasPatrolGoal = false;
	bPatrolRoaming = false;
	if (!Enemy || !GetWorld()) return;

	LastPatrolMoveTime = GetWorld()->GetTimeSeconds();
	PatrolProgressTime = LastPatrolMoveTime;
	PatrolProgressLocation = Enemy->GetActorLocation();
	if (!IsValid(AIController)) return;

	// Points behind closed doors only have a partial path: skip them, in patrol order.
	for (int32 Offset = 0; Offset < PatrolPoints.Num(); ++Offset)
	{
		const int32 Index = (FMath::Max(CurrentPatrolIndex, 0) + Offset) % PatrolPoints.Num();
		const AEnemyPatrolPoint* PatrolPoint = PatrolPoints[Index];
		if (PatrolPointBlockedUntil.FindRef(Index) > LastPatrolMoveTime) { continue; }
		if (IsValid(PatrolPoint) && TryStartPatrolMove(PatrolPoint->GetActorLocation()))
		{
			CurrentPatrolIndex = Index;
			return;
		}
	}

	bPatrolRoaming = StartPatrolRoam();
	if (!bPatrolRoaming && !bPatrolBlockedLogged && Enemy->GetCharacterMovement()->IsMovingOnGround())
	{
		bPatrolBlockedLogged = true;
		UE_LOG(LogEnemyAI, Warning, TEXT("[%s] Patrol: nowhere to walk from %s. Is the Enemy placed on the NavMesh?"),
			*GetNameSafe(Enemy), *Enemy->GetNavAgentLocation().ToCompactString());
	}
}

bool UEnemyStateMachineComponent::TryStartPatrolMove(const FVector& Goal)
{
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	FNavLocation Projected;
	if (!NavigationSystem ||
		!NavigationSystem->ProjectPointToNavigation(Goal, Projected, FVector(100.f, 100.f, 300.f)) ||
		// Already there: with a single reachable point the Enemy would never leave it.
		HasReachedPatrolGoal(Enemy->GetNavAgentLocation(), Projected.Location, PatrolAcceptanceRadius) ||
		!IsReachableByCompletePath(Projected.Location, true) ||
		!AIController->MoveToExactLocationPoint(Projected.Location))
	{
		return false;
	}

	PatrolGoal = Projected.Location;
	bHasPatrolGoal = true;
	return true;
}

bool UEnemyStateMachineComponent::StartPatrolRoam()
{
	const UNavigationSystemV1* NavigationSystem = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!NavigationSystem || PatrolRoamRadius <= 0.f) { return false; }

	const FVector Feet = Enemy->GetNavAgentLocation();
	for (int32 Try = 0; Try < 16; ++Try)
	{
		FNavLocation Candidate;
		if (NavigationSystem->GetRandomReachablePointInRadius(Feet, PatrolRoamRadius, Candidate) &&
			FVector::Dist2D(Feet, Candidate.Location) >= PatrolAcceptanceRadius * 1.3f &&
			TryStartPatrolMove(Candidate.Location))
		{
			return true;
		}
	}
	return false;
}

void UEnemyStateMachineComponent::SelectNextPatrolPoint()
{

	if (PatrolPoints.Num() <= 0) return;

	CurrentPatrolIndex++;

	if (CurrentPatrolIndex >= PatrolPoints.Num())
	{
		CurrentPatrolIndex = 0;
	}
}

void UEnemyStateMachineComponent::OnPatrolWaitFinished()
{

	bIsWaitingAtPatrolPoint = false;

	if (CurrentState != EEnemyStateType::Patrol)
	{
		return;
	}

	// A roam point does not use up a patrol point: the route continues once it can be reached.
	if (!bPatrolRoaming) { SelectNextPatrolPoint(); }
	MoveToCurrentPatrolPoint();
}

bool UEnemyStateMachineComponent::IsAtPatrolGoal() const
{
	if (!Enemy || !bHasPatrolGoal) return false;

	// Feet, not the capsule center: points lie on the floor and the center of a tall
	// Enemy is farther above it than PatrolAcceptanceRadius.
	return HasReachedPatrolGoal(Enemy->GetNavAgentLocation(), PatrolGoal, PatrolAcceptanceRadius);
}

bool UEnemyStateMachineComponent::HasReachedPatrolGoal(const FVector& Feet, const FVector& Goal, float Radius)
{
	return FVector::Dist2D(Feet, Goal) <= Radius && FMath::Abs(Feet.Z - Goal.Z) <= 150.f;
}

FVector UEnemyStateMachineComponent::GetCurrPatrolPointLocation() const
{
	if (PatrolPoints.Num() <= 0) return FVector();
	if (!PatrolPoints.IsValidIndex(CurrentPatrolIndex)) return FVector();

	const AEnemyPatrolPoint* PatrolPoint = PatrolPoints[CurrentPatrolIndex];
	if (!PatrolPoint) return FVector();
	return PatrolPoint->GetActorLocation();
}

void UEnemyStateMachineComponent::SetLastHeardLocation(const FVector& NewLocation)
{
	LastHeardLocation = NewLocation;
	bHasHeardLocation = true;
}

void UEnemyStateMachineComponent::ResumeInvestigation()
{
	if (CurrentState != EEnemyStateType::Investigate || !bIsWaitingAtInvestigateLocation ||
		!GetWorld() || IsAtLastHeardLocation())
	{
		return;
	}
	// UpdateInvestigate asks for the new path.
	bIsWaitingAtInvestigateLocation = false;
	GetWorld()->GetTimerManager().ClearTimer(InvestigateWaitTimerHandle);
	InvestigateStartTime = GetWorld()->GetTimeSeconds();
}

void UEnemyStateMachineComponent::UpdateInvestigate(float DeltaTime)
{
	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanSearchForBlood())
	{
		LastBloodSearchTime = GetWorld()->GetTimeSeconds();
		if (TryAcquireBloodTrail()) { return; }
	}

	if (!bHasHeardLocation)
	{
		bHasGunshotMemory = false;
		ReturnToPassiveBehavior(EEnemyTransitionReason::InvestigateFinished);
		return;
	}

	// Only recent combat or visual-light clues authorize an investigation
	// breach. Ordinary footsteps or stale locations do not.
	const bool bStrongClueForDoor =
		(bAllowGunshotInvestigationDoorBreach && HasRecentGunshotMemory()) ||
		(bAllowLightInvestigationDoorBreach && HasRecentLightCue());
	if (bStrongClueForDoor &&
		TryBeginDoorBreach(LastHeardLocation, EEnemyStateType::Investigate)) return;

	// Fail-safe: don't keep requesting a route forever if a location is unreachable.
	if (GetWorld() && GetWorld()->GetTimeSeconds() - InvestigateStartTime >
		InvestigateMaximumTravelTime)
	{
		bHasGunshotMemory = false;
		bHasHeardLocation = false;
		ReturnToPassiveBehavior(EEnemyTransitionReason::InvestigateFinished);
		return;
	}

	if (bIsWaitingAtInvestigateLocation)
	{
		return;
	}

	if (IsAtLastHeardLocation())
	{
		Task_StopMovement();

		bIsWaitingAtInvestigateLocation = true;

		GetWorld()->GetTimerManager().SetTimer(
			InvestigateWaitTimerHandle,
			this,
			&UEnemyStateMachineComponent::OnInvestigateWaitFinished,
			InvestigateWaitTime,
			false
		);

		return;
	}

	FVector TargetLocation = Enemy->GetActorLocation() + Enemy->GetVelocity();
	RotateToTargetDirection(DeltaTime, TargetLocation);

	// Every new rifle round can refine the guess. Never replace an active
	// MoveTo on every round/frame: require BOTH elapsed time and a need to move.
	const float CurrentTime = GetWorld()->GetTimeSeconds();
	const bool bGunshotClue = HasRecentGunshotMemory();
	const bool bLightClue = !bGunshotClue && HasRecentLightCue();
	const float RetargetInterval = bGunshotClue ? GunshotMoveRetargetInterval :
		(bLightClue ? LightCueRetargetInterval : 0.85f);
	const float RetargetDistance = bGunshotClue ? GunshotRetargetDistance :
		(bLightClue ? LightCueRetargetDistance : 150.f);
	const bool bTimeToRetry = CurrentTime - LastInvestigateMoveTime >=
		FMath::Max(0.1f, RetargetInterval);
	const bool bClueMoved = FVector::DistSquared2D(
		LastRequestedInvestigateLocation, LastHeardLocation) >=
		FMath::Square(FMath::Max(10.f, RetargetDistance));
	const bool bNoActivePath = !IsValid(AIController) || !AIController->IsFollowingAPath();
	if (bTimeToRetry && (bClueMoved || bNoActivePath))
	{
		MoveToLastHeardLocation();
	}
}

void UEnemyStateMachineComponent::MoveToLastHeardLocation()
{
	if (!AIController || !bHasHeardLocation) return;

	AIController->MoveToLocationPoint_Upgrade(
		LastHeardLocation,
		InvestigateAcceptanceRadius
	);
	if (!AIController->FindGroundNavLocation(LastHeardLocation, InvestigateMoveGoal)) { InvestigateMoveGoal = LastHeardLocation; }
	LastRequestedInvestigateLocation = LastHeardLocation;
	LastInvestigateMoveTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
}

bool UEnemyStateMachineComponent::IsAtLastHeardLocation() const
{
	if (!Enemy || !bHasHeardLocation) return false;

	// Feet, not the capsule center: footsteps and doors are heard at floor level, and the center of a tall
	// Enemy never gets that close. Not smaller than the distance at which the move itself ends.
	const FVector Feet = Enemy->GetNavAgentLocation();
	const float Radius = CalculateMoveStopDistance(InvestigateAcceptanceRadius, Enemy->GetSimpleCollisionRadius());
	return HasReachedPatrolGoal(Feet, LastHeardLocation, Radius) ||
		(LastRequestedInvestigateLocation == LastHeardLocation && HasReachedPatrolGoal(Feet, InvestigateMoveGoal, Radius));
}

void UEnemyStateMachineComponent::OnInvestigateWaitFinished()
{
	if (CanStartChaseFromMemory())
	{
		bIsWaitingAtInvestigateLocation = false;
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}
	bIsWaitingAtInvestigateLocation = false;
	if (CurrentState == EEnemyStateType::Investigate && bHasHeardLocation)
	{
		// Looked here and found nothing: lowers that room's belief in Phase 2.
		RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::ClearSearch,
			LastHeardLocation, 0.6f, InvestigateAcceptanceRadius));
		if (TrySearchCabinetNear(LastHeardLocation, Cabinet.SearchRadius, EEnemyCabinetClue::Search, -BIG_NUMBER))
		{
			bHasHeardLocation = false;
			bHasGunshotMemory = false;
			return;
		}
	}
	bHasHeardLocation = false;

	if (CurrentState == EEnemyStateType::Investigate)
	{
		// This search is complete; do not restart it on a stale gunshot memory.
		bHasGunshotMemory = false;
		ReturnToPassiveBehavior(EEnemyTransitionReason::InvestigateFinished);
	}
}

void UEnemyStateMachineComponent::NotifyDamageReceived(
	float DamageAmount, AActor* DamageInstigator, EGameDamageType DamageType, bool bMeleeWeapon)
{
	if (!Enemy || !HealthComponent || HealthComponent->IsDead())
	{
		return;
	}

	if (DamageAmount <= 0.f) { return; }
	Enemy->GetTraversalComponent()->NotifyDamage(DamageAmount, HealthComponent->GetMaxHealth());
	// A DamageCauser/Instigator pointer is NOT visual confirmation. Do not
	// make the shooter a Chase target merely because the Enemy took damage.
	// Only OnTargetFound (Sight) grants that authority.

	if (EnemyAudioComponent)
	{
		EnemyAudioComponent->NotifyDamage(
			DamageAmount
		);
	}

	if (DamageType == EGameDamageType::Fire)
	{
		// NotifyCaughtFire already decided what to do. The many small hits must neither bring the Enemy back
		// to the chase nor tell it where someone is.
		if (DecisionComponent) { DecisionComponent->NotifyDamageTaken(DamageAmount, HealthComponent->GetMaxHealth()); }
		return;
	}

	const float CurrentTime = GetWorld()->GetTimeSeconds();

	if (CurrentTime > BurstDamageWindowEndTime)
	{
		AccumulatedBurstDamage = 0.f;
		BurstDamageWindowEndTime = CurrentTime + BurstDamageWindow;
	}

	// Melee weapons drive it back, but never away.
	if (!bMeleeWeapon) { AccumulatedBurstDamage += DamageAmount; }
	LastDamageTakenTime = CurrentTime;
	if (DecisionComponent)
	{
		DecisionComponent->NotifyDamageTaken(DamageAmount, HealthComponent->GetMaxHealth());
	}

	// Only the direction the hit came from, never the instigator's position.
	if (IsValid(DamageInstigator) && DamageInstigator != Enemy)
	{
		RememberEvidence(FEnemyEvidence::Toward(EEnemyEvidenceKind::Damage,
			(DamageInstigator->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D(), 1.f));
	}

	if (!bMeleeWeapon && ShouldFlee())
	{
		BeginFlee(DamageInstigator);
		return;
	}

	// State is still Chase here if the hit was non-fatal and did not cause Flee.
	// Enqueue ONLY the speed reaction; never StopAIMovement/MoveTo here.
	TryStartChaseHitReaction(DamageAmount, DamageType);

	if (!IsDefensiveState() && DamageInstigator)
	{
		// A known player remains a priority. If sight was never confirmed,
		// retain the separate combat-noise hypothesis for Investigate instead.
		if (HasPriorityPlayerPositionMemory())
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::DamageReaction, EEnemyTransitionPriority::ForcedCombat);
		}
		else if (HasRecentGunshotMemory())
		{
			ProcessUnconfirmedInvestigationClue(EstimatedGunshotLocation,
				GunshotRetargetDistance);
		}
	}
}

void UEnemyStateMachineComponent::RotateToTarget(float DeltaTime)
{
	if (!Enemy || !HasTarget()) return;

	FVector Direction = TargetActor->GetActorLocation() - Enemy->GetActorLocation();
	Direction.Z = 0.f;

	if (Direction.IsNearlyZero()) return;

	const FRotator TargetRotation = Direction.Rotation();

	const FRotator NewRotation = FMath::RInterpTo(
		Enemy->GetActorRotation(),
		TargetRotation,
		DeltaTime,
		Enemy->AttackRotationSpeed
	);

	Enemy->SetActorRotation(NewRotation);
}

void UEnemyStateMachineComponent::RotateToTargetDirection(float DeltaTime, FVector TargetLocation)
{
	FVector Direction = TargetLocation - Enemy->GetActorLocation();
	Direction.Z = 0.f;

	if (Direction.IsNearlyZero()) return;

	const FRotator TargetRotation = Direction.Rotation();

	const FRotator NewRotation = FMath::RInterpTo(
		Enemy->GetActorRotation(),
		TargetRotation,
		DeltaTime,
		Enemy->AttackRotationSpeed
	);

	Enemy->SetActorRotation(NewRotation);
}

// -----------------------------------------------------------------------------
// Perceived combat noise behavior (range first gated by UAISense_Hearing).
// -----------------------------------------------------------------------------

bool UEnemyStateMachineComponent::TryHearCombatNoise(
	const FVector& NoiseLocation, float Loudness, float MaxRange,
	float& OutAudibility) const
{
	OutAudibility = 0.f;
	if (!IsValid(Enemy) || !GetWorld() || Enemy->IsDead() ||
		CurrentState == EEnemyStateType::Dead ||
		Loudness <= 0.f || MaxRange <= 0.f || CombatHearingRange <= 0.f)
	{
		return false;
	}

	// The enemy cannot hear infinitely far away, even if an event is very loud.
	const float EffectiveRange = FMath::Min(CombatHearingRange, MaxRange * Loudness);
	const FVector ListenerLocation = Enemy->GetActorLocation() + FVector(0.f, 0.f, 75.f);
	const float Distance = FVector::Dist(ListenerLocation, NoiseLocation);
	if (Distance > EffectiveRange)
	{
		return false;
	}

	OutAudibility = FMath::Clamp(1.f - Distance / FMath::Max(EffectiveRange, 1.f), 0.f, 1.f);

	// A wall attenuates the perceived strength; the exact propagation system can
	// later be replaced with portal/acoustic-propagation based attenuation.
	FHitResult BlockingHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemyCombatSoundOcclusion), false);
	QueryParams.AddIgnoredActor(Enemy);

	if (GetWorld()->LineTraceSingleByChannel(
		BlockingHit, ListenerLocation, NoiseLocation, ECC_Visibility, QueryParams))
	{
		// Ignore a blocking hit at the source itself (e.g. a bullet hits the wall).
		if (FVector::DistSquared(BlockingHit.ImpactPoint, NoiseLocation) > FMath::Square(35.f))
		{
			OutAudibility *= FMath::Clamp(OccludedSoundMultiplier, 0.f, 1.f);
		}
	}

	return OutAudibility >= MinimumAudibility;
}

FVector UEnemyStateMachineComponent::EstimateGunshotLocation(
	const FVector& NoiseLocation, float Audibility) const
{
	if (!Enemy) { return NoiseLocation; }

	// Hearing provides bearing + a rough distance, never a perfect actor location.
	const FVector ListenerLocation = Enemy->GetActorLocation();
	const FVector ToSource = NoiseLocation - ListenerLocation;
	const float ApproxDistance = FMath::Max(ToSource.Size2D(), 1.f);
	const float ErrorRadius = FMath::Lerp(
		GunshotMaximumEstimateError,
		GunshotMinimumEstimateError,
		FMath::Clamp(Audibility, 0.f, 1.f));

	const FVector Direction = FVector(ToSource.X, ToSource.Y, 0.f).GetSafeNormal();
	if (Direction.IsNearlyZero())
	{
		const FVector2D Offset = FMath::RandPointInCircle(ErrorRadius);
		return NoiseLocation + FVector(Offset.X, Offset.Y, 0.f);
	}

	// Both distance and bearing are perturbed. Gunshots occluded by walls will
	// naturally have a larger error because their audibility is lower.
	const float BearingErrorRadians = FMath::Atan2(ErrorRadius, ApproxDistance);
	const float Angle = FMath::FRandRange(-BearingErrorRadians, BearingErrorRadians);
	const FVector NoisyDirection = Direction.RotateAngleAxis(
		FMath::RadiansToDegrees(Angle), FVector::UpVector);
	const float NoisyDistance = FMath::Max(80.f,
		ApproxDistance + FMath::FRandRange(-ErrorRadius, ErrorRadius));

	FVector ApproxLocation = ListenerLocation + NoisyDirection * NoisyDistance;
	ApproxLocation.Z = NoiseLocation.Z;

	// Guns fire above the floor. Project the estimate onto NavMesh for MoveTo.
	if (UNavigationSystemV1* NavSystem = UNavigationSystemV1::GetCurrent(GetWorld()))
	{
		FNavLocation Projected;
		if (NavSystem->ProjectPointToNavigation(
			ApproxLocation, Projected, FVector(300.f, 300.f, 450.f)))
		{
			return Projected.Location;
		}
	}
	// MoveToLocationPoint_Upgrade handles fallback projection if available.
	return ApproxLocation;
}

bool UEnemyStateMachineComponent::HasRecentGunshotMemory() const
{
	return bHasGunshotMemory && GetWorld() &&
		(GetWorld()->GetTimeSeconds() - LastGunshotTime <= GunshotMemoryDuration);
}

void UEnemyStateMachineComponent::NotifyGunshotHeard(
	const FVector& SoundLocation, float Loudness, float MaxRange,
	const AActor* NoiseInstigator)
{
	float Audibility;
	if (!TryHearCombatNoise(SoundLocation, Loudness, MaxRange, Audibility))
	{
		return;
	}

	const float CurrentTime = GetWorld()->GetTimeSeconds();
	const FVector NewEstimate = EstimateGunshotLocation(SoundLocation, Audibility);

	// Consecutive shots refine the current approximate hypothesis. They do not
	// grant knowledge of Shooter or set TargetActor.
	if (HasRecentGunshotMemory())
	{
		const float BlendAlpha = 0.35f;
		EstimatedGunshotLocation = FMath::Lerp(EstimatedGunshotLocation, NewEstimate, BlendAlpha);
	}
	else
	{
		EstimatedGunshotLocation = NewEstimate;
		++GunshotEpisode;
	}
	bHasGunshotMemory = true;
	LastGunshotTime = CurrentTime;
	RememberGunshotEstimate(Audibility);

	// Hearing alone does not reveal player position. But if sight already
	// identified the same actor, the heard gunshot signals incoming fire.
	if (bTargetCurrentlyVisible && HasTarget() && NoiseInstigator == TargetActor.Get())
	{
		RegisterCombatThreat(false);
	}

	// Hearing a shot is evidence of a SOURCE, not proof of Player identity.
	// An Enemy that has never visually identified the player MUST Investigate.
	// A confirmed, unexpired last sighting still takes precedence as Chase.
	ProcessUnconfirmedInvestigationClue(EstimatedGunshotLocation,
		GunshotRetargetDistance);
}


void UEnemyStateMachineComponent::RefineGunshotEstimateFromImpact(
	const FVector& ImpactLocation, const FVector& ProjectileTravelDirection)
{
	if (!HasRecentGunshotMemory() ||
		ProjectileTravelDirection.IsNearlyZero() ||
		GunshotImpactFusionWeight <= 0.f)
	{
		return;
	}

	// A bullet arriving at the impact point had approximately traveled along
	// +FlightDirection. This is optional: do NOT supply a bogus direction for
	// a grenade that has bounced several times, or for an inaudible bullet.
	const FVector ReverseFlight = -ProjectileTravelDirection.GetSafeNormal2D();
	const FVector ImpactToShot = EstimatedGunshotLocation - ImpactLocation;
	const float ProjectionLength = FVector::DotProduct(ImpactToShot, ReverseFlight);
	if (ProjectionLength <= 0.f) { return; }

	FVector Candidate = ImpactLocation + ReverseFlight * ProjectionLength;
	Candidate.Z = EstimatedGunshotLocation.Z;
	const float Correction = FVector::Dist2D(Candidate, EstimatedGunshotLocation);
	if (Correction > GunshotImpactFusionMaxCorrection) { return; }

	// Only correct the lateral estimate; keep distance uncertainty. Never
	// assign TargetActor or otherwise imply direct visual confirmation.
	EstimatedGunshotLocation = FMath::Lerp(
		EstimatedGunshotLocation, Candidate,
		FMath::Clamp(GunshotImpactFusionWeight, 0.f, 1.f));
}

void UEnemyStateMachineComponent::NotifyProjectileImpactHeard(
	const FVector& ImpactLocation,
	const FVector& ProjectileTravelDirection,
	float Loudness,
	float MaxRange,
	bool bMayInferShooterFromDirection,
	const AActor* NoiseInstigator)
{
	float Audibility = 0.f;
	if (!TryHearCombatNoise(ImpactLocation, Loudness, MaxRange, Audibility) ||
		!Enemy || IsDefensiveState() || bEvadingFire || bEvadingLight)
	{
		return;
	}

	const float CurrentTime = GetWorld()->GetTimeSeconds();
	if (CurrentTime - LastImpactTime < ImpactNoiseCooldown &&
		FVector::DistSquared2D(ImpactLocation, LastImpactLocation) < FMath::Square(300.f))
	{
		return; // Ignore repeated collision callbacks / same surface impact.
	}

	LastImpactLocation = ImpactLocation;
	LastImpactTravelDirection = ProjectileTravelDirection.GetSafeNormal2D();
	LastImpactTime = CurrentTime;

	// Travel direction is useful ONLY for an unbounced bullet. In particular,
	// grenade bounce direction is never used as the original thrower's bearing.
	if (bMayInferShooterFromDirection && !LastImpactTravelDirection.IsNearlyZero())
	{
		if (HasRecentGunshotMemory())
		{
			RefineGunshotEstimateFromImpact(ImpactLocation, LastImpactTravelDirection);
		}
		else
		{
			// Hearing the hit alone cannot reveal distance to the shooter:
			// choose an uncertain point along the reverse trajectory, not the
			// exact owner actor position (which the stimulus might expose).
			const float MinEstimate = FMath::Max(100.f, ImpactOnlyMinimumSourceEstimateDistance);
			const float MaxEstimate = FMath::Max(MinEstimate, ImpactOnlyMaximumSourceEstimateDistance);
			const float GuessDistance = FMath::FRandRange(MinEstimate, MaxEstimate);
			const FVector GuessedSource = ImpactLocation - LastImpactTravelDirection * GuessDistance;
			EstimatedGunshotLocation = EstimateGunshotLocation(GuessedSource, Audibility);
			bHasGunshotMemory = true;
			++GunshotEpisode;
		}
		LastGunshotTime = CurrentTime;
		// The impact only hints at the shooter's line, so it counts for less than the shot.
		RememberGunshotEstimate(Audibility * 0.6f);

		if (CurrentState == EEnemyStateType::Investigate)
		{
			SetLastHeardLocation(EstimatedGunshotLocation);
		}
		else if (CurrentState == EEnemyStateType::Idle ||
			CurrentState == EEnemyStateType::Patrol ||
			CurrentState == EEnemyStateType::TrackBlood)
		{
			SetLastHeardLocation(EstimatedGunshotLocation);
		}
	}

	// A nearby, visually confirmed player takes priority over impact evasion.
	// This is intentionally limited to an existing Chase (or an impact evasion
	// that originated in Chase). Hearing alone must never reveal player position.
	const bool bFromChase = CurrentState == EEnemyStateType::Chase ||
		(CurrentState == EEnemyStateType::EvadeImpact &&
			StateBeforeImpactEvade == EEnemyStateType::Chase);
	if (bFromChase && ShouldPrioritizeDirectChase())
	{
		if (CurrentState == EEnemyStateType::EvadeImpact)
		{
			// Stop the old escape MoveTo; regular Chase will issue MoveToActor.
			FinishImpactEvasion();
		}
		else
		{
			ResetCombatDodgeMovement();
		}
		return;
	}

	// A distant impact may refine an investigation but is NOT a reason to dodge.
	const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), ImpactLocation);

	// Protect door breaching from frequent noise interruptions. Exception:
	// a dangerous nearby impact still requires immediate evasion.
	if (CurrentState == EEnemyStateType::BreachDoor)
	{
		if (Distance <= FMath::Min(ImpactReactionRadius, CombatDodgeHazardRadius))
		{
			StateBeforeImpactEvade = EEnemyStateType::BreachDoor;
			RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::Emergency);
		}
		return;
	}

	// Sight-confirmed target: stay in Chase, dodge AWAY from the fresh impact,
	// and approach the player in a zigzag. Health-based Flee remains higher
	// priority and is already filtered at the start of this function.
	if (bTargetCurrentlyVisible && HasTarget() &&
		NoiseInstigator != Enemy.Get() && Distance <= ImpactReactionRadius &&
		(CurrentState == EEnemyStateType::Chase ||
			CurrentState == EEnemyStateType::Attack ||
			CurrentState == EEnemyStateType::Investigate ||
			CurrentState == EEnemyStateType::EvadeImpact))
	{
		// When the source is identifiable, do not treat a different player's
		// non-threatening gunshot as the current target's aim. A nearby impact
		// is nevertheless an immediate positional hazard, whoever fired it.
		RegisterCombatThreat(true);
		if (CurrentState != EEnemyStateType::Chase &&
			(!IsTargetInAttackRange() || Distance <= CombatDodgeHazardRadius))
		{
			RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::ForcedCombat);
		}
		return;
	}

	if (Distance > ImpactReactionRadius)
	{
		if (bHasGunshotMemory &&
			(CurrentState == EEnemyStateType::Idle ||
				CurrentState == EEnemyStateType::Patrol ||
				CurrentState == EEnemyStateType::TrackBlood))
		{
			// Decide the next state here, not in SetState().
			// A credible player-position hypothesis takes precedence over
			// passive investigation even when the impact is far away.
			if (CanStartChaseFromMemory())
			{
				RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::CombatNoiseClue, EEnemyTransitionPriority::ForcedCombat);
			}
			else
			{
				RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::CombatNoiseClue, EEnemyTransitionPriority::Strategy);
			}
		}
		return;
	}

	if (CurrentState == EEnemyStateType::EvadeImpact)
	{
		ImpactEvadeStartTime = CurrentTime;
		bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
		if (bHasImpactEvadeLocation) MoveToImpactEvadeLocation();
		return;
	}

	StateBeforeImpactEvade = CurrentState;
	RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::Emergency);
}

bool UEnemyStateMachineComponent::FindImpactEvadeLocation(FVector& OutLocation) const
{
	if (!Enemy || !GetWorld()) { return false; }
	if (bEvadingFire) { return FindFireExit(OutLocation); }
	if (bEvadingLight) { return FindLightExit(OutLocation); }
	UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Navigation) { return false; }
	const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>();

	const FVector EnemyLocation = Enemy->GetActorLocation();
	const float CurrentDistanceFromImpact = FVector::Dist2D(EnemyLocation, LastImpactLocation);
	FVector Away = EnemyLocation - LastImpactLocation;
	Away.Z = 0.f;

	if (!Away.Normalize())
	{
		// Enemy is virtually on the impact: dodge perpendicular to the
		// incoming projectile direction if available.
		Away = FVector::CrossProduct(LastImpactTravelDirection, FVector::UpVector);
		if (Away.IsNearlyZero())
		{
			Away = Enemy->GetActorRightVector();
		}
		Away.Z = 0.f;
		Away.Normalize();
	}

	bool bFound = false;
	float BestScore = -BIG_NUMBER;
	FVector BestCandidate = FVector::ZeroVector;

	// Random reachable points are generated from the ENEMY's navmesh island,
	// rather than merely projecting a potentially unreachable desired point.
	for (int32 Index = 0; Index < FMath::Max(1, ImpactEvadeSampleCount); ++Index)
	{
		FNavLocation Candidate;
		if (!Navigation->GetRandomReachablePointInRadius(
			EnemyLocation, ImpactEvadeSearchRadius, Candidate))
		{
			continue;
		}

		const FVector Position = Candidate.Location;
		const float DistanceFromImpact = FVector::Dist2D(Position, LastImpactLocation);
		if (DistanceFromImpact <= CurrentDistanceFromImpact + 80.f || (Fires && Fires->FindFireAt(Position, 30.f)) || IsLightAvoidedAt(Position))
		{
			continue;
		}

		const FVector ToCandidate = (Position - EnemyLocation).GetSafeNormal2D();
		const float DirectionAlignment = FVector::DotProduct(ToCandidate, Away);
		const float TravelDistance = FVector::Dist2D(Position, EnemyLocation);
		const float SafetyBonus = DistanceFromImpact >= ImpactSafeDistance ? 500.f : 0.f;

		const float Score = DistanceFromImpact * 1.5f
			+ DirectionAlignment * 300.f
			- TravelDistance * 0.2f + SafetyBonus;

		if (Score > BestScore)
		{
			BestScore = Score;
			BestCandidate = Position;
			bFound = true;
		}
	}

	if (bFound)
	{
		OutLocation = BestCandidate;
	}
	return bFound;
}

void UEnemyStateMachineComponent::MoveToImpactEvadeLocation()
{
	if (!Enemy || !bHasImpactEvadeLocation) { return; }
	if (!IsValid(AIController))
	{
		AIController = Cast<AEnemyBaseAIController>(Enemy->GetController());
	}
	if (!AIController) { return; }

	if (bEvadingFire || bEvadingLight)
	{
		// The exit is just outside the flames. Close to it is still in the fire.
		AIController->MoveToExactLocationPoint(ImpactEvadeLocation, 10.f);
	}
	else
	{
		// Reuse the project's existing ground-adjusting movement API.
		AIController->MoveToLocationPoint_Upgrade(
			ImpactEvadeLocation, ImpactEvadeAcceptanceRadius);
	}
	LastImpactMoveTime = GetWorld()->GetTimeSeconds();
}

void UEnemyStateMachineComponent::UpdateEvadeImpact(float DeltaTime)
{
	if (!Enemy || !GetWorld()) { return; }

	if (bEvadingFire || bEvadingLight)
	{
		// UpdateFireHazard or UpdateFlareLight ends it. The flames may still spread and the player may carry the flare,
		// so look again from time to time.
		if (GetWorld()->GetTimeSeconds() - LastImpactMoveTime >= (bEvadingFire ? 0.5f : 0.25f))
		{
			LastImpactMoveTime = GetWorld()->GetTimeSeconds();
			bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
			if (!bHasImpactEvadeLocation && bEvadingLight) { Task_StopMovement(); }
			MoveToImpactEvadeLocation();
		}
		RotateToTargetDirection(DeltaTime, Enemy->GetActorLocation() + Enemy->GetVelocity());
		return;
	}

	// The player can move into this radius after an evasion has already begun.
	// Do not wait for ImpactEvadeMinimumTime/ImpactEvadeMaximumTime in that case.
	if (StateBeforeImpactEvade == EEnemyStateType::Chase &&
		ShouldPrioritizeDirectChase())
	{
		FinishImpactEvasion();
		return;
	}

	const float CurrentTime = GetWorld()->GetTimeSeconds();
	const float ElapsedTime = CurrentTime - ImpactEvadeStartTime;
	const float DistanceFromImpact = FVector::Dist2D(
		Enemy->GetActorLocation(), LastImpactLocation);

	if (ElapsedTime >= ImpactEvadeMaximumTime ||
		(ElapsedTime >= ImpactEvadeMinimumTime &&
			DistanceFromImpact >= ImpactSafeDistance))
	{
		FinishImpactEvasion();
		return;
	}

	if (bHasImpactEvadeLocation)
	{
		const bool bAtDestination = FVector::DistSquared2D(
			Enemy->GetActorLocation(), ImpactEvadeLocation) <=
			FMath::Square(ImpactEvadeAcceptanceRadius);

		if (bAtDestination && CurrentTime - LastImpactRepathTime >= 0.65f)
		{
			LastImpactRepathTime = CurrentTime;
			bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
			if (bHasImpactEvadeLocation)
			{
				MoveToImpactEvadeLocation();
			}
		}
		else if (!bAtDestination && CurrentTime - LastImpactMoveTime >= 1.0f)
		{
			MoveToImpactEvadeLocation();
		}
	}
	else if (CurrentTime - LastImpactRepathTime >= 0.65f)
	{
		LastImpactRepathTime = CurrentTime;
		bHasImpactEvadeLocation = FindImpactEvadeLocation(ImpactEvadeLocation);
		if (bHasImpactEvadeLocation)
		{
			MoveToImpactEvadeLocation();
		}
	}

	if (Enemy->GetVelocity().SizeSquared2D() > FMath::Square(15.f))
	{
		RotateToTargetDirection(DeltaTime,
			Enemy->GetActorLocation() + Enemy->GetVelocity());
	}
}

void UEnemyStateMachineComponent::FinishImpactEvasion()
{
	Task_StopMovement();
	bHasImpactEvadeLocation = false;

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::ImpactFinished, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::ImpactFinished, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	// Prefer a previously HEARD gunshot over the impact point; going to the
	// impact point would directly contradict the requested evasive behavior.
	if (HasRecentGunshotMemory() &&
		FVector::Dist2D(EstimatedGunshotLocation, LastImpactLocation) >=
		ImpactSafeDistance * 0.7f)
	{
		SetLastHeardLocation(EstimatedGunshotLocation);
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::ImpactFinished, EEnemyTransitionPriority::Invalidation);
		return;
	}

	if (StateBeforeImpactEvade == EEnemyStateType::TrackBlood &&
		IsBloodStainValid(CurrentBloodStain))
	{
		RequestStateTransition(EEnemyStateType::TrackBlood, EEnemyTransitionReason::ImpactFinished, EEnemyTransitionPriority::Invalidation);
		return;
	}

	if (StateBeforeImpactEvade == EEnemyStateType::Investigate &&
		bHasHeardLocation &&
		FVector::Dist2D(LastHeardLocation, LastImpactLocation) >=
		ImpactSafeDistance * 0.7f)
	{
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::ImpactFinished, EEnemyTransitionPriority::Invalidation);
		return;
	}

	bHasGunshotMemory = false;
	bHasHeardLocation = false;
	ReturnToPassiveBehavior(EEnemyTransitionReason::ImpactFinished);
}

// -----------------------------------------------------------------------------
// Combat movement: zigzag while CHASING a visually confirmed Player.
// All expensive navigation work happens on a bounded, time-based cadence.
// -----------------------------------------------------------------------------

void UEnemyStateMachineComponent::RegisterCombatThreat(bool bUrgent)
{
	if (!GetWorld() || IsDefensiveState() || CurrentState == EEnemyStateType::Dead)
	{
		return;
	}

	const bool bWasActive = IsCombatDodgeActive();
	LastCombatThreatTime = GetWorld()->GetTimeSeconds();

	// New attack or nearby impact gets a fresh waypoint; automatic rifle fire
	// only refreshes memory, it does not force navigation 10+ times per second.
	if (bUrgent || !bWasActive)
	{
		bForceCombatDodgeRepath = true;
	}

	if (bUrgent && Enemy && HasTarget() && IsRecentImpactForDodge())
	{
		const FVector ToTarget = (TargetActor->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
		const FVector Right(-ToTarget.Y, ToTarget.X, 0.f);
		const FVector Away = (Enemy->GetActorLocation() - LastImpactLocation).GetSafeNormal2D();
		const float SideDot = FVector::DotProduct(Away, Right);
		if (FMath::Abs(SideDot) > 0.15f)
		{
			CombatDodgeSide = SideDot >= 0.f ? +1 : -1;
		}
		else if (!LastImpactTravelDirection.IsNearlyZero())
		{
			// For a near-center impact, move perpendicular to incoming bullets.
			const FVector Perpendicular(-LastImpactTravelDirection.Y, LastImpactTravelDirection.X, 0.f);
			CombatDodgeSide = FVector::DotProduct(Perpendicular, Right) >= 0.f ? +1 : -1;
		}
		LastCombatDodgeSideChangeTime = GetWorld()->GetTimeSeconds();
	}
}

bool UEnemyStateMachineComponent::IsRecentImpactForDodge() const
{
	return GetWorld() && (GetWorld()->GetTimeSeconds() - LastImpactTime <= CombatDodgeImpactMemory);
}

bool UEnemyStateMachineComponent::ShouldPrioritizeDirectChase() const
{
	// A memory of a previously seen player is not enough: require live sight.
	// Compare horizontal distance to avoid eye/capsule height skewing the range.
	return bPrioritizeDirectChaseWhenClose &&
		DirectChaseOverrideDistance > 0.f &&
		IsValid(Enemy) && HasTarget() && bTargetCurrentlyVisible &&
		FVector::DistSquared2D(Enemy->GetActorLocation(), TargetActor->GetActorLocation())
		<= FMath::Square(DirectChaseOverrideDistance) && !IsKnownPlayerInLight();
}

bool UEnemyStateMachineComponent::IsCombatDodgeActive() const
{
	return bEnableCombatZigzag && GetWorld() && Enemy && HasTarget() &&
		bTargetCurrentlyVisible && !IsDefensiveState() &&
		!ShouldPrioritizeDirectChase() &&
		GetWorld()->GetTimeSeconds() - LastCombatThreatTime <= CombatDodgeThreatMemory;
}

void UEnemyStateMachineComponent::ResetCombatDodgeMovement()
{
	bHasCombatDodgeWaypoint = false;
	bForceCombatDodgeRepath = false;
	CombatDodgeWaypoint = FVector::ZeroVector;
}

bool UEnemyStateMachineComponent::TryFindCombatDodgeWaypoint(FVector& OutWaypoint) const
{
	if (!IsValid(Enemy) || !HasTarget() || !GetWorld()) return false;
	UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
	if (!Nav) return false;

	const FVector Start = Enemy->GetActorLocation();
	const FVector TargetLocation = TargetActor->GetActorLocation();
	const FVector Forward = (TargetLocation - Start).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) return false;
	const FVector Right(-Forward.Y, Forward.X, 0.f);

	const float DistanceToTarget = FVector::Dist2D(Start, TargetLocation);
	const float Advance = FMath::Clamp(
		DistanceToTarget - Enemy->AttackRange * 0.8f,
		100.f, CombatDodgeForwardStep);
	const bool bImpactRecent = IsRecentImpactForDodge();
	const float ImpactDistance = bImpactRecent
		? FVector::Dist2D(Start, LastImpactLocation) : BIG_NUMBER;
	const bool bInsideDanger = bImpactRecent && ImpactDistance < CombatDodgeHazardRadius;
	const FVector AwayFromImpact = bImpactRecent
		? (Start - LastImpactLocation).GetSafeNormal2D() : FVector::ZeroVector;

	// Two lateral distances per side; prefer the alternating side, but permit
	// the other one if the preferred side is blocked or close to an impact.
	constexpr float WidthScales[] = { 1.0f, 0.65f, 1.30f };
	float BestScore = -BIG_NUMBER;
	bool bFound = false;

	for (int32 SideAttempt = 0; SideAttempt < 2; ++SideAttempt)
	{
		const int32 Side = SideAttempt == 0 ? CombatDodgeSide : -CombatDodgeSide;
		for (float WidthScale : WidthScales)
		{
			FVector Desired = Start + Forward * Advance +
				Right * (Side * CombatDodgeLateralStep * WidthScale);

			if (bImpactRecent)
			{
				const float ImpactAlpha = FMath::Clamp(
					1.f - ImpactDistance / FMath::Max(ImpactReactionRadius, 1.f), 0.f, 1.f);
				Desired += AwayFromImpact * CombatDodgeImpactAwayBias * ImpactAlpha;
			}

			FNavLocation NavLocation;
			if (!Nav->ProjectPointToNavigation(Desired, NavLocation, FVector(220.f, 220.f, 350.f)))
			{
				continue;
			}

			const FVector Candidate = NavLocation.Location;
			const float TravelDistance = FVector::Dist2D(Start, Candidate);
			if (TravelDistance < CombatDodgeWaypointAcceptance * 1.3f) continue;

			const float CandidateTargetDistance = FVector::Dist2D(Candidate, TargetLocation);
			const float Progress = DistanceToTarget - CandidateTargetDistance;
			// Keep approaching the player. The exception is an emergency
			// dodge when the Enemy is already within the impact danger radius.
			if (!bInsideDanger && Progress < 55.f) continue;
			if (bInsideDanger && Progress < -220.f) continue;

			// Projection alone does not guarantee reachable destinations.
			// Check an actual non-partial NavMesh route before issuing MoveTo.
			UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(
				GetWorld(), Start, Candidate, Enemy);
			if (!IsValid(Path) || !Path->IsValid() || Path->IsPartial()) continue;
			if (Path->GetPath().IsValid() && IsClosedDoorOnPath(*Path->GetPath(), false)) continue;

			float Score = Progress * 1.5f + (Side == CombatDodgeSide ? 180.f : 0.f)
				- TravelDistance * 0.1f;

			if (bImpactRecent)
			{
				const float CandidateDistanceFromImpact = FVector::Dist2D(Candidate, LastImpactLocation);
				Score += (CandidateDistanceFromImpact - ImpactDistance) * 1.45f;

				// Inspect all actual nav path segments; a destination that is
				// safe but whose path walks through impact is NOT desirable.
				float ClosestPathDistance = BIG_NUMBER;
				const TArray<FVector>& Points = Path->PathPoints;
				for (int32 Index = 1; Index < Points.Num(); ++Index)
				{
					const FVector Segment = Points[Index] - Points[Index - 1];
					const FVector ImpactOffset = LastImpactLocation - Points[Index - 1];
					const FVector2D SegmentXY(Segment.X, Segment.Y);
					const FVector2D OffsetXY(ImpactOffset.X, ImpactOffset.Y);
					const float SegLengthSquared = SegmentXY.SizeSquared();
					const float T = SegLengthSquared > KINDA_SMALL_NUMBER
						? FMath::Clamp(static_cast<float>(FVector2D::DotProduct(OffsetXY, SegmentXY) / SegLengthSquared), 0.f, 1.f)
						: 0.f;
					const FVector Closest = Points[Index - 1] + Segment * T;
					ClosestPathDistance = FMath::Min(ClosestPathDistance,
						static_cast<float>(FVector::Dist2D(Closest, LastImpactLocation)));
				}
				if (ClosestPathDistance < CombatDodgeHazardRadius)
				{
					// When starting inside the hazard every route includes a
					// dangerous initial segment; penalize instead of rejecting.
					Score -= (CombatDodgeHazardRadius - ClosestPathDistance) *
						(bInsideDanger ? 0.45f : 2.0f);
				}

				// An unbounced bullet's line suggests a likely firing lane.
				// It is a soft cue, not a perfect/clairvoyant bullet predictor.
				if (!LastImpactTravelDirection.IsNearlyZero())
				{
					const FVector LaneDirection = LastImpactTravelDirection.GetSafeNormal2D();
					const FVector ImpactToCandidate = Candidate - LastImpactLocation;
					const float LateralDist = FMath::Abs(
						FVector::CrossProduct(LaneDirection, ImpactToCandidate).Z);
					Score += FMath::Min(LateralDist, 700.f) * 0.15f;
				}
			}

			if (!bFound || Score > BestScore)
			{
				BestScore = Score;
				OutWaypoint = Candidate;
				bFound = true;
			}
		}
	}
	return bFound;
}

bool UEnemyStateMachineComponent::UpdateCombatDodgeChase()
{
	if (!IsCombatDodgeActive() || !IsValid(AIController))
	{
		// If the threat expired, let normal Chase refresh the MoveToActor path.
		ResetCombatDodgeMovement();
		return false;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	const FVector CurrentLocation = Enemy->GetActorLocation();
	const bool bReachedWaypoint = bHasCombatDodgeWaypoint &&
		FVector::DistSquared2D(CurrentLocation, CombatDodgeWaypoint) <=
		FMath::Square(CombatDodgeWaypointAcceptance);
	const bool bPlayerMoved = bHasCombatDodgeWaypoint &&
		FVector::DistSquared2D(TargetActor->GetActorLocation(), CombatDodgeTargetAtPathTime) >=
		FMath::Square(CombatDodgeTargetMoveRepathDistance);
	const bool bSideDue = (Now - LastCombatDodgeSideChangeTime >= CombatDodgeSideSwitchInterval);
	const bool bPathTooOld = Now - LastCombatDodgePathTime >= CombatDodgeMaximumRepathInterval;
	const bool bNeedWaypoint = !bHasCombatDodgeWaypoint || bReachedWaypoint ||
		bPlayerMoved || bSideDue || bPathTooOld || bForceCombatDodgeRepath;

	if (bNeedWaypoint &&
		(Now - LastCombatDodgePathTime >= CombatDodgeMinimumRepathInterval))
	{
		if (LastCombatDodgeSideChangeTime < -100000.f)
		{
			LastCombatDodgeSideChangeTime = Now; // Keep preferred side on first move.
		}
		else if (bSideDue || bReachedWaypoint)
		{
			CombatDodgeSide *= -1;
			LastCombatDodgeSideChangeTime = Now;
		}

		LastCombatDodgePathTime = Now;
		bForceCombatDodgeRepath = false;

		FVector NewWaypoint;
		if (TryFindCombatDodgeWaypoint(NewWaypoint))
		{
			CombatDodgeWaypoint = NewWaypoint;
			CombatDodgeTargetAtPathTime = TargetActor->GetActorLocation();
			bHasCombatDodgeWaypoint = AIController->MoveToCombatDodgeLocation(
				CombatDodgeWaypoint, CombatDodgeWaypointAcceptance);
		}
		else
		{
			bHasCombatDodgeWaypoint = false;
		}
	}

	// When we have a valid route, do NOT call MoveToActor every frame;
	// it would overwrite our lateral waypoint path.
	return bHasCombatDodgeWaypoint;
}

void UEnemyStateMachineComponent::DrawDebug() const
{
	// The M key hides everything that is drawn here.
	if (!Enemy || !EnemyAIConsole::ShouldDrawOverhead()) { return; }

	const UEnum* Enum = StaticEnum<EEnemyStateType>();

	const FString StateString = Enum
		? Enum->GetNameStringByValue(static_cast<int64>(CurrentState))
		: TEXT("Unknown");

	const FVector BaseLocation = Enemy->GetActorLocation() + FVector(0.f, 0.f, 140.f);
	if (EnemyAIConsole::ShouldDrawTraversal()) { Enemy->GetTraversalComponent()->DrawDebug(); }

	DrawDebugString(
		GetWorld(),
		BaseLocation,
		FString::Printf(TEXT("State : %s"), *StateString),
		nullptr,
		FColor::Cyan,
		0.f,
		true
	);

	if (HealthComponent)
	{
		DrawDebugString(
			GetWorld(),
			BaseLocation + FVector(0.f, 0.f, -15.f),
			FString::Printf(
				TEXT("HP : %.0f / %.0f"),
				HealthComponent->GetCurrentHealth(),
				HealthComponent->GetMaxHealth()
			),
			nullptr,
			FColor::Green,
			0.f,
			true
		);
	}

	if (StaminaComponent)
	{
		DrawDebugString(
			GetWorld(),
			BaseLocation + FVector(0.f, 0.f, -30.f),
			FString::Printf(
				TEXT("ST : %.0f / %.0f"),
				StaminaComponent->GetCurrentStamina(),
				StaminaComponent->GetMaxStamina()
			),
			nullptr,
			FColor::Yellow,
			0.f,
			true
		);
	}

	if (bDrawPlayerMemoryDebug && GetWorld())
	{
		FVector MemoryGoal;
		if (GetPriorityPlayerMemoryLocation(MemoryGoal))
		{
			DrawDebugSphere(GetWorld(), MemoryGoal, 45.f, 12,
				FColor::Magenta, false, 0.f, 0, 2.f);
			DrawDebugLine(GetWorld(), Enemy->GetActorLocation(), MemoryGoal,
				FColor::Magenta, false, 0.f, 0, 1.5f);
		}
	}

	if (HasRecentGunshotMemory())
	{
		DrawDebugSphere(GetWorld(), EstimatedGunshotLocation, 35.f, 10,
			FColor::Cyan, false, 0.f);
	}
	if (CurrentState == EEnemyStateType::EvadeImpact)
	{
		DrawDebugSphere(GetWorld(), LastImpactLocation, 55.f, 12,
			FColor::Red, false, 0.f);
		if (bHasImpactEvadeLocation)
		{
			DrawDebugSphere(GetWorld(), ImpactEvadeLocation, 45.f, 10,
				FColor::Green, false, 0.f);
			DrawDebugLine(GetWorld(), Enemy->GetActorLocation(),
				ImpactEvadeLocation, FColor::Green, false, 0.f);
		}
	}
#if ENABLE_DRAW_DEBUG
	if (bDrawCombatDodgeDebug && GetWorld() && bHasCombatDodgeWaypoint &&
		CurrentState == EEnemyStateType::Chase && IsCombatDodgeActive())
	{
		const FVector From = Enemy->GetActorLocation() + FVector(0.f, 0.f, 35.f);
		const FVector To = CombatDodgeWaypoint + FVector(0.f, 0.f, 35.f);
		DrawDebugLine(GetWorld(), From, To, FColor::Cyan, false, 0.f, 0, 3.f);
		DrawDebugSphere(GetWorld(), To, 32.f, 8, FColor::Cyan, false, 0.f);
		if (IsRecentImpactForDodge())
		{
			DrawDebugSphere(GetWorld(), LastImpactLocation, CombatDodgeHazardRadius,
				16, FColor::Orange, false, 0.f, 0, 1.f);
		}
	}
#endif

}

void UEnemyStateMachineComponent::UpdateTrackBlood(float DeltaTime)
{
	if (CanStartChaseFromMemory())
	{
		ClearBloodTrail();
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}
	if (!Enemy || !AIController) { return; }

	if (CanStartChaseFromMemory())
	{
		ClearBloodTrail();
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (!IsBloodStainValid(CurrentBloodStain))
	{
		ReturnFromBloodTracking();
		return;
	}

	FVector TargetLocation = Enemy->GetActorLocation() + Enemy->GetVelocity();
	RotateToTargetDirection(DeltaTime, TargetLocation);

	if (!IsAtCurrentBloodStain())
	{
		AIController->MoveToLocationPoint_Upgrade(CurrentBloodStain->GetActorLocation(), BloodTrackAcceptanceRadius - 50.f);
		return;
	}

	ABloodStainActor* NextBloodStain = nullptr;

	if (FindNextBloodStain(NextBloodStain))
	{

		SetCurrentBloodStain(NextBloodStain);

		AIController->MoveToLocationPoint_Upgrade(CurrentBloodStain->GetActorLocation(), BloodTrackAcceptanceRadius);

		return;
	}

	if (BloodTrailLostStartTime <= 0.f)
	{
		BloodTrailLostStartTime = GetWorld()->GetTimeSeconds();
		Task_StopMovement();
		return;
	}

	const float LostDuration = GetWorld()->GetTimeSeconds() - BloodTrailLostStartTime;

	if (LostDuration >= BloodTrailLostWaitTime)
	{
		ReturnFromBloodTracking();
	}
}

bool UEnemyStateMachineComponent::CanSearchForBlood() const
{
	if (!GetWorld() || HasPriorityPlayerPositionMemory()) return false;
	// Do not abandon an ongoing sound/light investigation for incidental
	// blood before reaching/checking the estimated source position.
	if (CurrentState == EEnemyStateType::Investigate && bHasHeardLocation)
	{
		return false;
	}

	const bool bPassiveState =
		CurrentState == EEnemyStateType::Idle ||
		CurrentState == EEnemyStateType::Patrol ||
		CurrentState == EEnemyStateType::Investigate ||
		CurrentState == EEnemyStateType::Search;

	if (!bPassiveState) { return false; }

	return GetWorld()->GetTimeSeconds() - LastBloodSearchTime >= BloodSearchInterval;
}

bool UEnemyStateMachineComponent::TryAcquireBloodTrail()
{
	if (HasPriorityPlayerPositionMemory()) return false;
	ABloodStainActor* FoundBloodStain = nullptr;
	if (!FindInitialBloodStain(FoundBloodStain)) { return false; }
	SetCurrentBloodStain(FoundBloodStain);
	RequestStateTransition(EEnemyStateType::TrackBlood, EEnemyTransitionReason::BloodFound, EEnemyTransitionPriority::Strategy);
	return true;
}

bool UEnemyStateMachineComponent::FindInitialBloodStain(ABloodStainActor*& OutBloodStain) const
{
	OutBloodStain = nullptr;
	if (!Enemy || !GetWorld()) { return false; }

	float BestDistanceSquared = TNumericLimits<float>::Max();

	for (TActorIterator<ABloodStainActor> Iterator(GetWorld()); Iterator; ++Iterator)
	{
		ABloodStainActor* BloodStain = *Iterator;

		if (!IsBloodStainValid(BloodStain)) { continue; }

		AActor* TrailOwner = BloodStain->GetTrailOwner();

		if (!TrailOwner || !TrailOwner->ActorHasTag(TEXT("Player")))
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(Enemy->GetActorLocation(), BloodStain->GetActorLocation());

		if (DistanceSquared > FMath::Square(BloodDetectionRadius) || IsInClosedCabinet(BloodStain->GetActorLocation()))
		{
			continue;
		}

		if (DistanceSquared < BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			OutBloodStain = BloodStain;
		}
	}

	return OutBloodStain != nullptr;
}

bool UEnemyStateMachineComponent::FindNextBloodStain(ABloodStainActor*& OutBloodStain) const
{

	OutBloodStain = nullptr;
	if (!CurrentBloodStain || !TrackedBloodOwner.IsValid() || !GetWorld())
	{
		return false;
	}

	int32 BestSequenceIndex = MAX_int32;
	float BestDistanceSquared = TNumericLimits<float>::Max();

	for (TActorIterator<ABloodStainActor> Iterator(GetWorld()); Iterator; ++Iterator)
	{

		ABloodStainActor* Candidate = *Iterator;

		if (!IsBloodStainValid(Candidate)) { continue; }

		if (Candidate == CurrentBloodStain) { continue; }

		if (Candidate->GetTrailOwner() != TrackedBloodOwner.Get())
		{
			continue;
		}

		const int32 CandidateSequence = Candidate->GetSequenceIndex();

		if (CandidateSequence <= CurrentBloodSequenceIndex)
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared2D(CurrentBloodStain->GetActorLocation(), Candidate->GetActorLocation());

		// Blood behind a closed door cannot be seen: the trail ends in front of it.
		if (DistanceSquared > FMath::Square(BloodTrailLinkRadius) || IsInClosedCabinet(Candidate->GetActorLocation()))
		{
			continue;
		}

		const bool bBetterSequence = CandidateSequence < BestSequenceIndex;

		const bool bSameSequenceButCloser =
			CandidateSequence == BestSequenceIndex &&
			DistanceSquared < BestDistanceSquared;

		if (bBetterSequence || bSameSequenceButCloser)
		{
			BestSequenceIndex = CandidateSequence;
			BestDistanceSquared = DistanceSquared;
			OutBloodStain = Candidate;
		}
	}

	return OutBloodStain != nullptr;
}

bool UEnemyStateMachineComponent::IsBloodStainValid(const ABloodStainActor* BloodStain) const
{
	if (!IsValid(BloodStain) || !BloodStain->IsBloodStainActive() || !GetWorld()) { return false; }
	const float BloodAge = GetWorld()->GetTimeSeconds() - BloodStain->GetBloodSpawnTime();
	return BloodAge <= MaximumTrackableBloodAge;
}

bool UEnemyStateMachineComponent::IsAtCurrentBloodStain() const
{
	if (!Enemy || !CurrentBloodStain)
	{
		return false;
	}

	return FVector::DistSquared2D(Enemy->GetActorLocation(), CurrentBloodStain->GetActorLocation()) <= FMath::Square(BloodTrackAcceptanceRadius);
}

void UEnemyStateMachineComponent::SetCurrentBloodStain(ABloodStainActor* NewBloodStain)
{
	CurrentBloodStain = NewBloodStain;
	if (!CurrentBloodStain) { return; }

	TrackedBloodOwner = CurrentBloodStain->GetTrailOwner();
	CurrentBloodSequenceIndex = CurrentBloodStain->GetSequenceIndex();
	BloodTrailLostStartTime = 0.f;

	if (GetWorld())
	{
		const float Age = GetWorld()->GetTimeSeconds() - CurrentBloodStain->GetBloodSpawnTime();
		FEnemyEvidence Blood = FEnemyEvidence::At(EEnemyEvidenceKind::BloodTrace,
			CurrentBloodStain->GetActorLocation(),
			1.f - Age / FMath::Max(1.f, MaximumTrackableBloodAge), 0.f);
		// Pooled stains are reused: name + sequence identifies this placement (M07).
		Blood.CorrelationId = FName(*CurrentBloodStain->GetName(), CurrentBloodSequenceIndex + 1);
		RememberEvidence(Blood);
	}
}

void UEnemyStateMachineComponent::RememberEvidence(const FEnemyEvidence& Evidence)
{
	if (!IsValid(MemoryComponent) && Enemy)
	{
		MemoryComponent = Enemy->GetMemoryComponent();
	}
	if (IsValid(MemoryComponent) && CurrentState != EEnemyStateType::Dead)
	{
		MemoryComponent->AddEvidence(Evidence);
	}
}

void UEnemyStateMachineComponent::RememberGunshotEstimate(float Audibility)
{
	// Same error model as EstimateGunshotLocation. Every shot of one burst refines
	// the same entry instead of stacking as independent evidence.
	const float ErrorRadius = FMath::Lerp(GunshotMaximumEstimateError, GunshotMinimumEstimateError,
		FMath::Clamp(Audibility, 0.f, 1.f));
	FEnemyEvidence Heard = FEnemyEvidence::At(EEnemyEvidenceKind::Hearing,
		EstimatedGunshotLocation, Audibility, ErrorRadius);
	Heard.CorrelationId = FName(TEXT("Gunshot"), GunshotEpisode);
	RememberEvidence(Heard);
}

void UEnemyStateMachineComponent::RememberHeardClue(const FVector& Location, float Strength)
{
	RememberEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::Hearing, Location,
		FMath::Clamp(Strength, 0.3f, 0.8f), 300.f));
}

void UEnemyStateMachineComponent::ClearBloodTrail()
{
	CurrentBloodStain = nullptr;
	TrackedBloodOwner.Reset();
	CurrentBloodSequenceIndex = INDEX_NONE;
	BloodTrailLostStartTime = 0.f;
}

void UEnemyStateMachineComponent::ReturnFromBloodTracking()
{
	FVector LastBloodLocation = FVector::ZeroVector;
	float LastBloodTime = -BIG_NUMBER;

	if (CurrentBloodStain)
	{
		LastBloodLocation = CurrentBloodStain->GetActorLocation();
		LastBloodTime = CurrentBloodStain->GetBloodSpawnTime();
	}

	ClearBloodTrail();
	// The trail ends in front of a cabinet.
	if (!LastBloodLocation.IsNearlyZero() &&
		TrySearchCabinetNear(LastBloodLocation, Cabinet.BloodRadius, EEnemyCabinetClue::Blood, LastBloodTime)) { return; }

	if (CanStartChaseFromMemory())
	{
		RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::BloodLost, EEnemyTransitionPriority::ForcedCombat);
		return;
	}

	if (!LastBloodLocation.IsNearlyZero())
	{
		SetLastHeardLocation(LastBloodLocation);
		RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::BloodLost, EEnemyTransitionPriority::Invalidation);
	}
	else
	{
		ReturnToPassiveBehavior(EEnemyTransitionReason::BloodLost);
	}
}
