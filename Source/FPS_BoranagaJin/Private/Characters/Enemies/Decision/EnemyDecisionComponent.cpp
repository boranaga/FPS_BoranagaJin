#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Decision/EnemyUtilityEvaluator.h"
#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/Atmosphere/RoomTemperatureModel.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"

#include "CollisionQueryParams.h"
#include "DrawDebugHelpers.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	/** Added to the expected encounter of an ambush place of the other kind (floor or ceiling) than last time. */
	constexpr float AmbushChangeBonus = 0.05f;
}

UEnemyDecisionComponent::UEnemyDecisionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UEnemyDecisionComponent::BeginPlay()
{
	Super::BeginPlay();

	if (const FEnemyStrategySettings* Row = SettingsRow.GetRow<FEnemyStrategySettings>(TEXT("EnemyDecisionComponent")))
	{
		Settings = *Row;
	}
	if (Settings.Validate())
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("[%s] strategy settings had invalid values and were corrected"), *GetNameSafe(GetOwner()));
	}

	Random.Initialize(RandomSeed != 0 ? RandomSeed : FMath::Rand());

	if (UWorld* World = GetWorld())
	{
		// Random phase so many Enemies do not all think on the same frame.
		const float Interval = Settings.DecisionInterval;
		World->GetTimerManager().SetTimer(IntervalTimerHandle, this, &UEnemyDecisionComponent::OnTimer,
			Interval, true, Random.FRandRange(0.f, Interval));

		// Room alarms reach the Enemy as events; HandleRoomEmergency keeps only nearby ones.
		for (TActorIterator<ARoom> It(World); It; ++It)
		{
			It->OnEmergencyPhaseChanged().AddUObject(this, &UEnemyDecisionComponent::HandleRoomEmergency);
			BoundRooms.Add(*It);
		}
	}
}

void UEnemyDecisionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShutdownAI();
	Super::EndPlay(EndPlayReason);
}

void UEnemyDecisionComponent::ShutdownAI()
{
	if (bShutDown) { return; }
	bShutDown = true;

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(IntervalTimerHandle);
		World->GetTimerManager().ClearTimer(UrgentTimerHandle);
	}
	if (StateMachine)
	{
		StateMachine->OnPlanFinished.RemoveAll(this);
	}
	for (const TWeakObjectPtr<ARoom>& Room : BoundRooms)
	{
		if (ARoom* Bound = Room.Get()) { Bound->OnEmergencyPhaseChanged().RemoveAll(this); }
	}
	BoundRooms.Reset();
	ReleaseReservation();
	ActivePlanId = INDEX_NONE;
	History.Current = EEnemyStrategy::None;
}

bool UEnemyDecisionComponent::CacheComponents()
{
	if (StateMachine && Memory && Enemy) { return true; }

	Enemy = Cast<AEnemyBase>(GetOwner());
	if (!Enemy) { return false; }
	Memory = Enemy->GetMemoryComponent();
	if (!StateMachine)
	{
		StateMachine = Enemy->GetStateMachineComponent();
		if (StateMachine)
		{
			StateMachine->OnPlanFinished.AddUObject(this, &UEnemyDecisionComponent::HandlePlanFinished);
		}
	}
	return StateMachine && Memory;
}

void UEnemyDecisionComponent::RequestEvaluation(EEnemyTransitionReason Reason, bool bUrgent)
{
	if (bShutDown || !GetWorld()) { return; }
	PendingReason = Reason;

	// Never evaluate inside the event that asked (re-entrancy); merge until the next tick.
	if (bUrgent && !GetWorld()->GetTimerManager().IsTimerPending(UrgentTimerHandle))
	{
		UrgentTimerHandle = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UEnemyDecisionComponent::OnTimer);
	}
}

void UEnemyDecisionComponent::OnTimer()
{
	if (!bShutDown && GetWorld() && CacheComponents() && StateMachine->IsStrategicModeActive() &&
		GetWorld()->GetTimeSeconds() - LastEnvironmentScanTime >= Settings.EnvironmentScanInterval)
	{
		ScanEnvironment();
		if (TryStartMachineAction()) { return; }
	}
	EvaluateNow();
}

bool UEnemyDecisionComponent::ShouldArbitrate() const
{
	if (!StateMachine || !StateMachine->IsStrategicModeActive() || !StateMachine->HasEnteredInitialState() || StateMachine->IsTraversing()) { return false; }

	const EEnemyStateType State = StateMachine->GetCurrentState();
	if (StateMachine->IsSightDecisionPending()) { return true; }
	return UEnemyStateMachineComponent::IsStrategyOwnedState(State);
}

EEnemyStrategy UEnemyDecisionComponent::EvaluateNow()
{
	if (bShutDown || !CacheComponents() || !GetWorld()) { return EEnemyStrategy::None; }

	const float Now = GetWorld()->GetTimeSeconds();
	UpdateInternalState(Now);
	if (!ShouldArbitrate()) { return EEnemyStrategy::None; }

	const EEnemyTransitionReason Reason = PendingReason;
	PendingReason = EEnemyTransitionReason::PlanIntent;

	// A deception is a short scripted sequence: let it play out unless P0~P4 cut in.
	if (IsRunningScriptedPlan()) { return History.Current; }

	// A plan the state machine no longer runs is not "current" any more.
	if (ActivePlanId != INDEX_NONE && StateMachine->GetActiveIntent().PlanId != ActivePlanId)
	{
		ActivePlanId = INDEX_NONE;
		History.Current = EEnemyStrategy::None;
	}

	const FEnemyDecisionContext Context = BuildContext();
	LastResult = FEnemyUtilityEvaluator::Evaluate(Context, Settings, History, Now, Random);
	LogDecision(Reason, Context);

	if (LastResult.Chosen == EEnemyStrategy::None)
	{
		// Nothing fits: hand control back to the legacy FSM.
		if (UEnemyStateMachineComponent::IsStrategyOwnedState(StateMachine->GetCurrentState()))
		{
			StateMachine->ReturnToPassiveBehavior(EEnemyTransitionReason::PlanFinished);
		}
		return EEnemyStrategy::None;
	}

	if (LastResult.bKeptCurrent && ActivePlanId != INDEX_NONE)
	{
		return LastResult.Chosen;
	}

	if (!SubmitStrategy(LastResult.Chosen, Context))
	{
		History.NoteFailure(LastResult.Chosen, Now + Settings.CandidateFailureCooldown);
		if (UEnemyStateMachineComponent::IsStrategyOwnedState(StateMachine->GetCurrentState()))
		{
			StateMachine->ReturnToPassiveBehavior(EEnemyTransitionReason::PlanFailed);
		}
		return EEnemyStrategy::None;
	}
	return LastResult.Chosen;
}

bool UEnemyDecisionComponent::SubmitStrategy(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context, const FEnemyEnvironmentOffer* GivenOffer)
{
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();

	FEnemyActionIntent Intent;
	Intent.PlanId = NextPlanId++;
	Intent.Strategy = Strategy;
	Intent.StartTime = Now;

	ReleaseReservation();

	switch (Strategy)
	{
	case EEnemyStrategy::Patrol:
		Intent.ExecState = EEnemyStateType::Patrol;
		Intent.ExpireTime = Now + 60.f;
		break;

	case EEnemyStrategy::Investigate:
		Intent.ExecState = Context.bHasUsableBelief ? EEnemyStateType::Search : EEnemyStateType::Investigate;
		Intent.ExpireTime = Now + 30.f;
		break;

	case EEnemyStrategy::Observe:
	{
		Intent.ExecState = EEnemyStateType::Observe;
		Intent.ExpireTime = Now + Settings.ObserveMaxSeconds + 5.f;
		if (AEnemyTacticalPoint* Point = FindObservePoint())
		{
			UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>();
			if (Tactics && Tactics->TryReserve(Point, Enemy, Intent.PlanId, Settings.ObserveMaxSeconds + 5.f))
			{
				ReservedPoint = Point;
				Intent.TacticalPoint = Point;
				Intent.GoalLocation = Point->GetActorLocation();
				Intent.FacingDirection = Point->GetFacingDirection();
				Intent.bHasGoal = true;
			}
		}
		break;
	}

	case EEnemyStrategy::Stalk:
		Intent.ExecState = EEnemyStateType::Stalk;
		Intent.ExpireTime = Now + Settings.StalkMaxSeconds;
		break;

	case EEnemyStrategy::Creep:
		Intent.ExecState = EEnemyStateType::Stalk;
		Intent.ExpireTime = Now + Settings.CreepMaxSeconds;
		break;

	case EEnemyStrategy::Ambush:
	{
		AEnemyTacticalPoint* Point = FindAmbushPoint(nullptr);
		UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>();
		const float Hold = Settings.RelocateTimeout + Settings.AmbushMaxWait + 2.f;
		if (!Point || !Tactics || !Tactics->TryReserve(Point, Enemy, Intent.PlanId, Hold))
		{
			return false;
		}
		ReservedPoint = Point;
		bLastAmbushOnCeiling = Point->HasType(EEnemyTacticalPointType::CeilingAmbush);
		Intent.ExecState = EEnemyStateType::Relocate;
		Intent.TacticalPoint = Point;
		Intent.GoalLocation = Point->GetActorLocation();
		Intent.FacingDirection = Point->GetFacingDirection();
		Intent.bHasGoal = true;
		Intent.ExpireTime = Now + Hold;
		break;
	}

	case EEnemyStrategy::DirectEngage:
		Intent.ExecState = EEnemyStateType::Chase;
		Intent.ExpireTime = Now + 60.f;
		break;

	case EEnemyStrategy::Feint:
		Intent.ExecState = EEnemyStateType::Deceive;
		Intent.SubAction = static_cast<uint8>(EEnemyDeceiveAction::FeintApproach);
		Intent.ExpireTime = Now + Settings.FeintApproachMaxSeconds + Settings.FeintTelegraphSeconds + Settings.FeintWithdrawSeconds + 1.f;
		break;

	case EEnemyStrategy::FakeRetreat:
	{
		AEnemyTacticalPoint* Point = nullptr;
		if (!FindRetreatGoal(Intent.GoalLocation, &Point)) { return false; }
		UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>();
		if (Point && Tactics && Tactics->TryReserve(Point, Enemy, Intent.PlanId, Settings.FakeRetreatMaxSeconds + Settings.FakeRetreatHoldSeconds))
		{
			ReservedPoint = Point;
			Intent.TacticalPoint = Point;
		}
		Intent.ExecState = EEnemyStateType::Deceive;
		Intent.SubAction = static_cast<uint8>(EEnemyDeceiveAction::FakeRetreat);
		Intent.bHasGoal = true;
		Intent.ExpireTime = Now + Settings.FakeRetreatMaxSeconds + Settings.FakeRetreatHoldSeconds;
		break;
	}

	case EEnemyStrategy::Reveal:
	{
		AEnemyTacticalPoint* Point = FindRevealPoint();
		UEnemyTacticalSubsystem* Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>();
		if (!Point || !Tactics || !Tactics->TryReserve(Point, Enemy, Intent.PlanId, Settings.RevealMaxSeconds + 6.f)) { return false; }
		ReservedPoint = Point;
		Intent.ExecState = EEnemyStateType::Deceive;
		Intent.SubAction = static_cast<uint8>(EEnemyDeceiveAction::IntentionalExposure);
		Intent.TacticalPoint = Point;
		Intent.GoalLocation = Point->GetActorLocation();
		Intent.bHasGoal = true;
		Intent.ExpireTime = Now + Settings.RevealMaxSeconds + 6.f;
		break;
	}

	case EEnemyStrategy::ManipulateEnvironment:
	{
		FEnemyEnvironmentOffer Offer;
		float Score = 0.f;
		if (GivenOffer) { Offer = *GivenOffer; }
		else if (!FindBestEnvironmentOffer(Offer, Score)) { return false; }
		if (!Offer.Target.IsValid()) { return false; }
		Intent.ExecState = EEnemyStateType::InteractEnvironment;
		Intent.SubAction = static_cast<uint8>(Offer.Action);
		Intent.InteractTarget = Offer.Target;
		Intent.GoalLocation = Offer.InteractionLocation;
		Intent.bHasGoal = true;
		Intent.ExpireTime = Now + (GivenOffer ? Settings.Machines.ApproachTimeout : Settings.EnvironmentApproachTimeout) + Settings.EnvironmentTelegraphSeconds +
			Settings.EnvironmentConfirmSeconds + 2.f;
		ActiveEnvironmentTarget = Offer.Target;
		break;
	}

	case EEnemyStrategy::GenuineRetreat:
		// The legacy Flee / Hide / Recover chain owns retreat; it needs no plan.
		StateMachine->BeginFlee(StateMachine->TargetActor);
		History.Current = EEnemyStrategy::None;
		ActivePlanId = INDEX_NONE;
		return StateMachine->IsDefensiveState();

	default:
		return false;
	}

	if (!StateMachine->SubmitIntent(Intent))
	{
		ReleaseReservation();
		return false;
	}

	ActivePlanId = Intent.PlanId;
	History.Current = Strategy;
	History.CurrentSince = Now;
	History.NoteUse(Strategy);
	if (IsEnemyDeceiveStrategy(Strategy))
	{
		// Cooldowns start when a deception is used, whatever its outcome (5.3).
		const float Cooldown = Strategy == EEnemyStrategy::Feint ? Settings.FeintCooldown
			: Strategy == EEnemyStrategy::FakeRetreat ? Settings.FakeRetreatCooldown : Settings.RevealCooldown;
		History.NoteCooldown(Strategy, Now + Cooldown);
		History.LastDeceive = Strategy;
	}
	else if (Strategy == EEnemyStrategy::ManipulateEnvironment)
	{
		History.NoteCooldown(Strategy, Now + Settings.EnvironmentCooldown);
	}
	return true;
}

bool UEnemyDecisionComponent::StartCreep()
{
	if (bShutDown || !CacheComponents() || !GetWorld() || !StateMachine->IsStrategicModeActive()) { return false; }
	if (GetWorld()->GetTimeSeconds() < History.CooldownUntil[static_cast<int32>(EEnemyStrategy::Creep)]) { return false; }

	// Only what the requirements ask for: the full context searches the map.
	FEnemyDecisionContext Context;
	Context.bSightConfirmed = StateMachine->bTargetCurrentlyVisible && StateMachine->HasTarget();
	Context.LocationConfidence01 = 1.f;
	Context.bImmediateDanger = StateMachine->IsDefensiveState();
	Context.bCanAttack = Context.bSightConfirmed && StateMachine->IsTargetInAttackRange();
	Context.bPlayerInLight = StateMachine->IsKnownPlayerInLight();
	const UStaminaComponent* Stamina = Enemy->GetStaminaComponent();
	Context.SelfStamina01 = Stamina ? FMath::Clamp(Stamina->GetStaminaPercent(), 0.f, 1.f) : 1.f;
	if (Context.bSightConfirmed) { Context.DistanceToTargetCm = FVector::Dist2D(Enemy->GetActorLocation(), StateMachine->TargetActor->GetActorLocation()); }
	return !FEnemyUtilityEvaluator::CheckRequirements(EEnemyStrategy::Creep, Context, Settings) && SubmitStrategy(EEnemyStrategy::Creep, Context);
}

void UEnemyDecisionComponent::HandlePlanFinished(int32 PlanId, EEnemyPlanResult Result)
{
	// Reports for older plans are stale; they must not change the current one (S03).
	if (PlanId != ActivePlanId || PlanId == INDEX_NONE) { return; }

	const EEnemyStrategy Finished = History.Current;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	switch (Result)
	{
	case EEnemyPlanResult::Succeeded:
		if (Finished == EEnemyStrategy::Ambush) { Confidence = FMath::Min(1.f, Confidence + 0.1f); }
		break;
	case EEnemyPlanResult::Preempted:
		break;
	default:
		History.NoteFailure(Finished, Now + Settings.CandidateFailureCooldown);
		if (Finished == EEnemyStrategy::Investigate) { Frustration = FMath::Min(1.f, Frustration + 0.15f); }
		break;
	}

	if (Finished == EEnemyStrategy::Creep) { History.NoteCooldown(Finished, Now + Settings.CreepCooldown); }

	// A refused or unreachable object is not asked again for a while (P03).
	if (Finished == EEnemyStrategy::ManipulateEnvironment && Memory && Result != EEnemyPlanResult::Succeeded &&
		Result != EEnemyPlanResult::Preempted)
	{
		Memory->NoteObjectFailed(ActiveEnvironmentTarget.Get(), Now + Settings.EnvironmentFailureCooldown);
	}
	if (Finished == EEnemyStrategy::ManipulateEnvironment) { NoteMachinePlanFinished(ActiveEnvironmentTarget.Get(), Result); }
	ActiveEnvironmentTarget.Reset();

	ReleaseReservation();
	ActivePlanId = INDEX_NONE;
	History.Current = EEnemyStrategy::None;

	// A plan pushed aside by a higher priority is not resumed automatically (2.5.6).
	if (Result != EEnemyPlanResult::Preempted)
	{
		RequestEvaluation(Result == EEnemyPlanResult::Succeeded
			? EEnemyTransitionReason::PlanFinished : EEnemyTransitionReason::PlanFailed, true);
	}
}

void UEnemyDecisionComponent::ReleaseReservation()
{
	if (!ReservedPoint.IsValid()) { return; }
	if (UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr)
	{
		Tactics->Release(ReservedPoint.Get(), Enemy);
	}
	ReservedPoint.Reset();
}

void UEnemyDecisionComponent::NotifyDamageTaken(float DamageAmount, float MaxHealth)
{
	if (DamageAmount <= 0.f || MaxHealth <= 0.f) { return; }
	Confidence = FMath::Clamp(Confidence - DamageAmount / MaxHealth, 0.f, 1.f);
	Suspicion = 1.f;
}

void UEnemyDecisionComponent::UpdateInternalState(float Now)
{
	if (LastInternalUpdateTime < 0.f)
	{
		LastInternalUpdateTime = Now;
		return;
	}
	const float Delta = FMath::Max(0.f, Now - LastInternalUpdateTime);
	LastInternalUpdateTime = Now;

	// Event driven, decaying 0.02 per second toward rest (4.2).
	const float Decay = 0.02f * Delta;
	Frustration = FMath::Max(0.f, Frustration - Decay);
	Confidence = Confidence < 0.6f ? FMath::Min(0.6f, Confidence + Decay) : FMath::Max(0.6f, Confidence - Decay);

	float NewSuspicion = FMath::Max(0.f, Suspicion - Decay);
	if (Memory)
	{
		FEnemyEvidence Clue;
		if (Memory->GetBestClue(static_cast<double>(Now), 0.05f, Clue))
		{
			NewSuspicion = FMath::Max(NewSuspicion, Memory->GetConfidenceAt(Clue, Now));
		}
	}
	Suspicion = FMath::Clamp(NewSuspicion, 0.f, 1.f);
	History.Decay(Delta, Settings.RepeatMemorySeconds);
}

// -----------------------------------------------------------------------------
// Context (5.1): only what this Enemy perceived or remembers.
// -----------------------------------------------------------------------------

FEnemyDecisionContext UEnemyDecisionComponent::BuildContext() const
{
	FEnemyDecisionContext Context;
	if (!StateMachine || !Memory || !Enemy || !GetWorld()) { return Context; }

	const UEnemyStateMachineComponent& SM = *StateMachine;
	const float Now = GetWorld()->GetTimeSeconds();

	Context.bSightConfirmed = SM.bTargetCurrentlyVisible && SM.HasTarget();
	Context.bHasLastVisualMemory = SM.HasPriorityPlayerPositionMemory();
	Context.bHasInvestigationClue = SM.bHasHeardLocation;
	Context.bHasUsableBelief = Memory->HasUsableBelief(Settings.MinimumCueConfidence);
	Context.bCanAttack = Context.bSightConfirmed && SM.IsTargetInAttackRange();
	Context.bImmediateDanger = SM.IsDefensiveState() || SM.CurrentState == EEnemyStateType::EvadeImpact;
	Context.bChaseAllowed = !SM.bChaseExhausted;
	Context.bPlayerInLight = SM.IsKnownPlayerInLight();
	Context.bRetreatAllowed = !SM.IsFleeOnCooldown();

	const UHealthComponent* Health = Enemy->GetHealthComponent();
	Context.SelfHealth01 = Health && Health->GetMaxHealth() > 0.f
		? FMath::Clamp(Health->GetCurrentHealth() / Health->GetMaxHealth(), 0.f, 1.f) : 1.f;
	const UStaminaComponent* Stamina = Enemy->GetStaminaComponent();
	Context.SelfStamina01 = Stamina ? FMath::Clamp(Stamina->GetStaminaPercent(), 0.f, 1.f) : 1.f;

	Context.LocationConfidence01 = Context.bSightConfirmed ? 1.f : Memory->GetLocationConfidence();
	if (Context.bHasLastVisualMemory)
	{
		Context.LocationConfidence01 = FMath::Max(Context.LocationConfidence01, 0.75f);
	}

	FEnemyEvidence Clue;
	if (Memory->GetBestClue(static_cast<double>(Now), 0.05f, Clue))
	{
		Context.ClueConfidence01 = Memory->GetConfidenceAt(Clue, Now);
	}

	// Light the Enemy noticed lowers how dark it treats its surroundings.
	float LightSeen = 0.f;
	for (const FEnemyEvidence& Entry : Memory->GetAllEvidence())
	{
		if (Entry.Kind == EEnemyEvidenceKind::LightCue)
		{
			LightSeen = FMath::Max(LightSeen, Memory->GetConfidenceAt(Entry, Now));
		}
	}
	Context.LocalDarkness01 = Settings.AssumedDarkness * (1.f - 0.6f * LightSeen);

	// Distance only while seen; otherwise to the remembered sighting.
	FVector ThreatLocation = FVector::ZeroVector;
	bool bHasThreatLocation = false;
	if (Context.bSightConfirmed)
	{
		ThreatLocation = SM.TargetActor->GetActorLocation();
		bHasThreatLocation = true;
	}
	else if (SM.bHasLastSeenTargetLocation && Context.bHasLastVisualMemory)
	{
		ThreatLocation = SM.LastSeenTargetLocation;
		bHasThreatLocation = true;
	}
	if (bHasThreatLocation)
	{
		Context.DistanceToTargetCm = FVector::Dist2D(Enemy->GetActorLocation(), ThreatLocation);
	}

	const float Closeness = Context.DistanceToTargetCm >= 0.f
		? 1.f - FMath::Clamp((Context.DistanceToTargetCm - 300.f) / 1500.f, 0.f, 1.f) : 0.f;
	const bool bRecentlyHurt = Now - SM.LastDamageTakenTime <= SM.ForcedEngageAfterDamageWindow;
	Context.Risk01 = FMath::Clamp(0.45f * (1.f - Context.SelfHealth01) + 0.35f * Closeness +
		(bRecentlyHurt ? 0.2f : 0.f), 0.f, 1.f);

	Context.Opportunity01 = Context.bSightConfirmed
		? FMath::Clamp(1.f - Context.DistanceToTargetCm / 2000.f + (Context.bCanAttack ? 0.3f : 0.f), 0.f, 1.f) : 0.f;
	Context.SelfConfidence01 = Confidence;
	Context.PlayerAggression01 = AggressionRate.Bounded();
	Context.PursuitEstimate01 = PursuitRate.Bounded();
	if (Settings.bEnableDeceiveStrategies)
	{
		FVector Unused;
		Context.bHasRetreatCandidate = Context.bSightConfirmed && FindRetreatGoal(Unused, nullptr);
		Context.bHasRevealCandidate = FindRevealPoint() != nullptr;
	}

	if (Settings.bEnableEnvironmentalActions)
	{
		FEnemyEnvironmentOffer Offer;
		float Score = 0.f;
		Context.bHasEnvironmentOffer = FindBestEnvironmentOffer(Offer, Score);
		Context.EnvironmentBenefit01 = Score;
	}

	Context.CoverQuality01 = ComputeCoverQuality();
	float Expected = 0.f;
	Context.bHasAmbushCandidate = FindAmbushPoint(&Expected) != nullptr;
	Context.ExpectedEncounter01 = Expected;
	return Context;
}

float UEnemyDecisionComponent::ComputeCoverQuality() const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Enemy) { return 0.2f; }

	const FVector Location = Enemy->GetActorLocation();
	const float RadiusSq = FMath::Square(Settings.ObserveRelocateMaxDistance * 2.f);
	int32 Count = 0;
	for (EEnemyTacticalPointType Type : { EEnemyTacticalPointType::Observe, EEnemyTacticalPointType::Ambush, EEnemyTacticalPointType::Hide })
	{
		TArray<AEnemyTacticalPoint*> Points;
		Tactics->FindTacticalPoints(NAME_None, Type, Points);
		for (const AEnemyTacticalPoint* Point : Points)
		{
			if (FVector::DistSquared(Point->GetActorLocation(), Location) <= RadiusSq) { ++Count; }
		}
	}
	// Without designer points the Enemy still has walls and corners, but not good ones.
	return FMath::Clamp(0.2f + 0.25f * Count, 0.f, 1.f);
}

AEnemyTacticalPoint* UEnemyDecisionComponent::FindObservePoint() const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Enemy) { return nullptr; }

	TArray<AEnemyTacticalPoint*> Points;
	Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::Observe, Points);

	AEnemyTacticalPoint* Best = nullptr;
	float BestDistSq = FMath::Square(Settings.ObserveRelocateMaxDistance);
	for (AEnemyTacticalPoint* Point : Points)
	{
		const float DistSq = FVector::DistSquared(Point->GetActorLocation(), Enemy->GetActorLocation());
		if (DistSq <= BestDistSq && !Tactics->IsReservedByOther(Point, Enemy) && !IsHazardousPoint(Point))
		{
			Best = Point;
			BestDistSq = DistSq;
		}
	}
	return Best;
}

AEnemyTacticalPoint* UEnemyDecisionComponent::FindAmbushPoint(float* OutExpectedEncounter) const
{
	if (OutExpectedEncounter) { *OutExpectedEncounter = 0.f; }
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Enemy || !Memory || !StateMachine || Memory->GetRoomBelief().IsEmpty()) { return nullptr; }

	TArray<AEnemyTacticalPoint*> Points;
	Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::Ambush, Points);
	if (StateMachine->GetTraversalSettings().bEnableSurface && StateMachine->GetTraversalSettings().bEnableCeiling)
	{
		TArray<AEnemyTacticalPoint*> Ceilings;
		Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::CeilingAmbush, Ceilings);
		for (AEnemyTacticalPoint* Point : Ceilings) { Points.AddUnique(Point); }
	}
	if (Points.IsEmpty()) { return nullptr; }

	// Where will the player be in a few seconds? Spread the belief forward in time.
	TMap<FName, TArray<FName>> Graph;
	Tactics->GetAdjacency(Graph);
	TMap<FName, float> Predicted = Memory->GetRoomBelief();
	EnemyBeliefMath::Predict(Predicted, Graph, 4.f, Memory->BeliefMoveRate);
	float MaxPredicted = 0.f;
	for (const TPair<FName, float>& Pair : Predicted) { MaxPredicted = FMath::Max(MaxPredicted, Pair.Value); }
	if (MaxPredicted <= 0.f) { return nullptr; }

	const UEnemyStateMachineComponent& SM = *StateMachine;
	const float Now = GetWorld()->GetTimeSeconds();
	FVector ThreatView = FVector::ZeroVector;
	FVector PlayerGuess = FVector::ZeroVector;
	const AActor* IgnoreActor = nullptr;
	const bool bHasThreatView = GetThreatView(ThreatView, PlayerGuess, IgnoreActor);
	const float MaxDistSq = FMath::Square(Settings.TacticalSearchRadius);

	AEnemyTacticalPoint* Best = nullptr;
	float BestScore = 0.f, BestRank = 0.f;
	for (AEnemyTacticalPoint* Point : Points)
	{
		const FVector Location = Point->GetActorLocation();
		if (Tactics->IsReservedByOther(Point, Enemy) || IsHazardousPoint(Point)) { continue; }
		if (FVector::DistSquared(Location, Enemy->GetActorLocation()) > MaxDistSq) { continue; }
		if (bHasThreatView && FVector::Dist2D(Location, PlayerGuess) < Settings.AmbushMinDistanceFromPlayer) { continue; }
		// A point the player can see right now is no ambush.
		if (bHasThreatView && !SM.IsLocationHiddenFromPoint(Location + FVector(0.f, 0.f, 60.f), ThreatView, IgnoreActor)) { continue; }

		// A pursuit actually seen in a fake retreat makes the player's next move easier to guess.
		const float PursuitBonus = Now - LastPursuitObservedTime <= Settings.PursuitAmbushBonusSeconds ? 0.2f : 0.f;
		// Remembered gas or alarms make a spot worse (Hazard term of 7.2).
		const float Expected = FMath::Clamp(Predicted.FindRef(Point->GetNodeId()) / MaxPredicted + PursuitBonus -
			0.25f * GetEffectiveHazard01(Point->GetNodeId()), 0.f, 1.f);
		if (Expected <= 0.f) { continue; }
		// Of two places in the same room it takes the other kind than last time, or the ceilings would never be used.
		const float Rank = Expected + (Point->HasType(EEnemyTacticalPointType::CeilingAmbush) != bLastAmbushOnCeiling ? AmbushChangeBonus : 0.f);
		if (Rank > BestRank)
		{
			BestRank = Rank;
			BestScore = Expected;
			Best = Point;
		}
	}
	if (OutExpectedEncounter) { *OutExpectedEncounter = BestScore; }
	return Best;
}

bool UEnemyDecisionComponent::GetThreatView(FVector& OutView, FVector& OutPlayerGuess, const AActor*& OutIgnore) const
{
	if (!StateMachine) { return false; }
	const UEnemyStateMachineComponent& SM = *StateMachine;
	OutIgnore = nullptr;
	if (SM.GetThreatViewLocation(OutView, OutIgnore))
	{
		OutPlayerGuess = SM.bTargetCurrentlyVisible && SM.HasTarget() ? SM.TargetActor->GetActorLocation() : OutView;
		return true;
	}
	if (SM.bHasLastSeenTargetLocation)
	{
		OutPlayerGuess = SM.LastSeenTargetLocation;
		OutView = SM.LastSeenTargetLocation + FVector(0.f, 0.f, 60.f);
		return true;
	}
	return false;
}

bool UEnemyDecisionComponent::IsRunningDeception() const
{
	return StateMachine && ActivePlanId != INDEX_NONE && IsEnemyDeceiveStrategy(History.Current) &&
		StateMachine->GetActiveIntent().PlanId == ActivePlanId &&
		StateMachine->GetCurrentState() == EEnemyStateType::Deceive;
}

bool UEnemyDecisionComponent::FindRetreatGoal(FVector& OutGoal, AEnemyTacticalPoint** OutPoint) const
{
	if (OutPoint) { *OutPoint = nullptr; }
	if (!StateMachine || !Enemy || !GetWorld()) { return false; }

	FVector View;
	FVector PlayerGuess;
	const AActor* Ignore = nullptr;
	if (!GetThreatView(View, PlayerGuess, Ignore)) { return false; }

	// Designer Retreat points that lead away from the player first.
	if (UEnemyTacticalSubsystem* Tactics = GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>())
	{
		TArray<AEnemyTacticalPoint*> Points;
		Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::Retreat, Points);
		const float EnemyToPlayer = FVector::Dist2D(Enemy->GetActorLocation(), PlayerGuess);
		const float MaxDistSq = FMath::Square(Settings.TacticalSearchRadius);
		float BestDistSq = MaxDistSq;
		AEnemyTacticalPoint* Best = nullptr;
		for (AEnemyTacticalPoint* Point : Points)
		{
			const FVector Location = Point->GetActorLocation();
			const float DistSq = FVector::DistSquared(Location, Enemy->GetActorLocation());
			if (DistSq > BestDistSq || Tactics->IsReservedByOther(Point, Enemy) || IsHazardousPoint(Point)) { continue; }
			if (FVector::Dist2D(Location, PlayerGuess) < EnemyToPlayer + 300.f) { continue; }
			Best = Point;
			BestDistSq = DistSq;
		}
		if (Best)
		{
			OutGoal = Best->GetActorLocation();
			if (OutPoint) { *OutPoint = Best; }
			return true;
		}
	}
	return StateMachine->FindDeceiveExitPoint(PlayerGuess, Settings.FakeRetreatDistance, OutGoal);
}

AEnemyTacticalPoint* UEnemyDecisionComponent::FindRevealPoint() const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Enemy || !StateMachine) { return nullptr; }

	FVector View;
	FVector PlayerGuess;
	const AActor* Ignore = nullptr;
	if (!GetThreatView(View, PlayerGuess, Ignore)) { return nullptr; }

	TArray<AEnemyTacticalPoint*> Points;
	Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::Observe, Points);
	const float MaxDistSq = FMath::Square(Settings.TacticalSearchRadius);
	AEnemyTacticalPoint* Best = nullptr;
	float BestDistSq = MaxDistSq;
	for (AEnemyTacticalPoint* Point : Points)
	{
		const FVector Location = Point->GetActorLocation();
		const float FromPlayer = FVector::Dist2D(Location, PlayerGuess);
		if (FromPlayer < Settings.RevealMinDistance || FromPlayer > Settings.RevealMaxDistance) { continue; }
		const float DistSq = FVector::DistSquared(Location, Enemy->GetActorLocation());
		if (DistSq > BestDistSq || Tactics->IsReservedByOther(Point, Enemy) || IsHazardousPoint(Point)) { continue; }
		// It must be a spot the player can actually see from where it was last seen.
		if (StateMachine->IsLocationHiddenFromPoint(Location + FVector(0.f, 0.f, 60.f), View, Ignore)) { continue; }
		Best = Point;
		BestDistSq = DistSq;
	}
	return Best;
}

bool UEnemyDecisionComponent::IsRunningScriptedPlan() const
{
	if (IsRunningDeception() || (StateMachine && StateMachine->IsCreeping())) { return true; }
	return StateMachine && ActivePlanId != INDEX_NONE && History.Current == EEnemyStrategy::ManipulateEnvironment &&
		StateMachine->GetActiveIntent().PlanId == ActivePlanId &&
		StateMachine->GetCurrentState() == EEnemyStateType::InteractEnvironment;
}

// -----------------------------------------------------------------------------
// Environment (Phase 5)
// -----------------------------------------------------------------------------

float UEnemyDecisionComponent::ComputeRoomHazard01(const ARoom* Room)
{
	if (!Room) { return 0.f; }
	// Gas against the default toxic threshold (0.15), thin air, and the room's own alarm.
	float Hazard = FMath::Clamp(Room->GetGasConcentration() / 0.15f, 0.f, 1.f);
	Hazard = FMath::Max(Hazard, FMath::Clamp((0.6f - Room->GetOxygenConcentration()) / 0.4f, 0.f, 1.f));
	switch (Room->GetEmergencyPhase())
	{
	case ERoomEmergencyPhase::Countdown:
	case ERoomEmergencyPhase::ClosingDoors: Hazard = FMath::Max(Hazard, 0.5f); break;
	case ERoomEmergencyPhase::Secured:      Hazard = FMath::Max(Hazard, 0.3f); break;
	case ERoomEmergencyPhase::AlarmOnly:    Hazard = FMath::Max(Hazard, 0.2f); break;
	default: break;
	}
	// Only heat. Cold does nothing to an Enemy, so a frozen room is no safe place for the player.
	if (Room->IsTemperatureEnabled()) { Hazard = FMath::Max(Hazard, RoomTemperature::GetEnemyHazard01(Room->GetTemperature(), *GetDefault<UTemperatureSettings>())); }
	return Hazard;
}

float UEnemyDecisionComponent::GetEffectiveHazard01(FName NodeId) const
{
	if (!Memory || NodeId.IsNone() || !GetWorld()) { return 0.f; }
	return Memory->GetNodeHazard01(NodeId, GetWorld()->GetTimeSeconds()) * (1.f - Settings.HazardTolerance);
}

bool UEnemyDecisionComponent::IsHazardousNode(FName NodeId) const
{
	return GetEffectiveHazard01(NodeId) >= Settings.HazardAvoidThreshold;
}

bool UEnemyDecisionComponent::IsHazardousPoint(const AEnemyTacticalPoint* Point) const
{
	return IsHazardousNode(Point->GetNodeId()) || (StateMachine && StateMachine->IsLightAvoidedAt(Point->GetActorLocation()));
}

FName UEnemyDecisionComponent::FindRoomNode(const ARoom* Room) const
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Room) { return NAME_None; }
	for (const TPair<FName, FEnemyTacticalNode>& Pair : Tactics->GetNodes())
	{
		if (Pair.Value.Source.Get() == Room) { return Pair.Key; }
	}
	return NAME_None;
}

bool UEnemyDecisionComponent::ObserveRoomHazard(FName RoomNode, float Hazard01)
{
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !CacheComponents() || RoomNode.IsNone()) { return false; }

	// Only what the Enemy can perceive: its own room or the next one (alarm through the door).
	const FName Here = Tactics->FindNodeAt(Enemy->GetActorLocation());
	const TArray<FName>* Neighbors = Here.IsNone() ? nullptr : Tactics->GetNeighbors(Here);
	if (RoomNode != Here && !(Neighbors && Neighbors->Contains(RoomNode))) { return false; }

	Memory->NoteNodeHazard(RoomNode, Hazard01, GetWorld()->GetTimeSeconds());
	return true;
}

void UEnemyDecisionComponent::HandleRoomEmergency(ARoom* Room)
{
	if (bShutDown || !StateMachine || !StateMachine->IsStrategicModeActive()) { return; }
	ObserveRoomHazard(FindRoomNode(Room), ComputeRoomHazard01(Room));
}

void UEnemyDecisionComponent::ScanEnvironment()
{
	UWorld* World = GetWorld();
	UEnemyTacticalSubsystem* Tactics = World ? World->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;
	if (!Tactics || !Enemy || !Memory) { return; }
	const float Now = World->GetTimeSeconds();
	LastEnvironmentScanTime = Now;

	// The room it stands in: gas, air and alarm are felt directly.
	const FName Here = Tactics->FindNodeAt(Enemy->GetActorLocation());
	if (const FEnemyTacticalNode* Node = Here.IsNone() ? nullptr : Tactics->GetNode(Here))
	{
		if (const ARoom* Room = Cast<ARoom>(Node->Source.Get()))
		{
			Memory->NoteNodeHazard(Here, ComputeRoomHazard01(Room), Now);
		}
	}

	// Objects in view: their state is remembered as seen, and changes it did not cause are clues.
	const FVector Eyes = Enemy->GetPawnViewLocation();
	const float RadiusSq = FMath::Square(Settings.EnvironmentScanRadius);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyEnvironmentScan), false, Enemy);
	for (const TWeakObjectPtr<AActor>& Weak : Tactics->GetInteractables())
	{
		AActor* Actor = Weak.Get();
		if (!Actor || FVector::DistSquared(Actor->GetActorLocation(), Eyes) > RadiusSq) { continue; }

		Params.ClearIgnoredSourceObjects();
		Params.AddIgnoredActor(Enemy);
		Params.AddIgnoredActor(Actor);
		const APowerSwitchPanel* Panel = Cast<APowerSwitchPanel>(Actor);
		if (Panel)
		{
			// Readable only from its front. The machine behind it does not hide it.
			if (((Eyes - Panel->GetActorLocation()) | Panel->GetActorForwardVector()) <= 0.0) { continue; }
			Params.AddIgnoredActor(Panel->GetMachine());
		}
		FHitResult Hit;
		if (World->LineTraceSingleByChannel(Hit, Eyes, Actor->GetActorLocation(), ECC_Visibility, Params)) { continue; }

		const bool bChanged = Memory->NoteObjectSeen(Actor, Tactics->FindNodeAt(Actor->GetActorLocation()), Now);
		FEnemyKnownObject* Known = Memory->FindKnownObject(Actor);
		// What an Enemy switched, with the lights of that room, says nothing about the player.
		const bool bByEnemy = Known && bChanged && (Panel ? Tactics->GetMachineRecord(Panel->GetMachine()).bLastByEnemy : Known->bPowerChanged && Tactics->IsRoomPowerFromEnemy(Known->NodeId));
		if (Panel && bChanged && Known && Known->MachineState == EPowerSwitchState::Off) { Known->bOffByOther = !bByEnemy; }
		if (bChanged && !bByEnemy && Known && Now > Known->SelfChangedUntil)
		{
			// Somebody turned a light or moved a door: a weak lead at the object, not the player's position.
			Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::EnvironmentalChange, Actor->GetActorLocation(), 0.4f, 400.f));
		}
	}
}

float UEnemyDecisionComponent::ScoreEnvironmentOffer(const FEnemyEnvironmentOffer& Offer, const FEnemyKnownObject& Known) const
{
	if (!Enemy || !Memory || !StateMachine) { return 0.f; }
	UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr;

	const bool bSeen = StateMachine->bTargetCurrentlyVisible && StateMachine->HasTarget();
	FVector View;
	FVector PlayerGuess;
	const AActor* Ignore = nullptr;
	const bool bHasGuess = GetThreatView(View, PlayerGuess, Ignore);
	const float Confidence01 = bSeen ? 1.f : Memory->GetLocationConfidence();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	const FName Here = Tactics ? Tactics->FindNodeAt(EnemyLocation) : NAME_None;

	float Benefit = 0.f;
	switch (Offer.Action)
	{
	case EEnemyEnvironmentAction::DamageLight:
	case EEnemyEnvironmentAction::TurnOffLight:
	{
		// Darkness where the Enemy works: worth more where it is bright now.
		if (FVector::Dist2D(Known.Location, EnemyLocation) > 1500.f) { break; }
		const float Darkness = Settings.AssumedDarkness;
		Benefit = 0.4f + 0.4f * (1.f - Darkness) +
			(bHasGuess && FVector::Dist2D(PlayerGuess, Known.Location) < 3000.f ? 0.2f : 0.f);
		break;
	}
	case EEnemyEnvironmentAction::OpenDoor:
	case EEnemyEnvironmentAction::CloseDoor:
	{
		if (!Tactics) { break; }
		TArray<FName> DoorNodes;
		Tactics->GetDoorNodes(Cast<ADestructibleDoor>(Offer.Target.Get()), DoorNodes);
		float Beyond = 0.f;
		for (const FName& Node : DoorNodes)
		{
			if (Node != Here) { Beyond = FMath::Max(Beyond, Memory->GetRoomBelief().FindRef(Node)); }
		}
		if (Offer.Action == EEnemyEnvironmentAction::OpenDoor)
		{
			// Quietly open the way to where it thinks the player is.
			Benefit = Memory->GetLocationConfidence() >= Settings.MinimumCueConfidence ? 0.3f + 0.6f * Beyond : 0.f;
		}
		else if (!bSeen && Beyond >= 0.3f)
		{
			// Cut the line of sight from the player's likely room while it moves.
			Benefit = 0.35f + 0.3f * Beyond;
		}
		break;
	}
	case EEnemyEnvironmentAction::DisturbProp:
		// A real sound away from itself while unseen draws attention off the Enemy.
		if (!bSeen && bHasGuess && FVector::Dist2D(PlayerGuess, Known.Location) < 2000.f &&
			FVector::Dist2D(Known.Location, EnemyLocation) >= 500.f)
		{
			Benefit = 0.3f + 0.5f * Confidence01;
		}
		break;
	default:
		break;
	}
	if (Benefit <= 0.f) { return 0.f; }

	const float Cost = FMath::Clamp(FVector::Dist(EnemyLocation, Offer.InteractionLocation) / 2000.f, 0.f, 1.f);
	return FMath::Clamp(Benefit * Offer.BaseBenefit01 / 0.5f * (1.f - 0.4f * Cost) - 0.5f * GetEffectiveHazard01(Known.NodeId), 0.f, 1.f);
}

bool UEnemyDecisionComponent::FindBestEnvironmentOffer(FEnemyEnvironmentOffer& OutOffer, float& OutScore) const
{
	OutScore = 0.f;
	if (!Memory || !Enemy || !GetWorld()) { return false; }
	const float Now = GetWorld()->GetTimeSeconds();

	bool bFound = false;
	for (const TPair<TWeakObjectPtr<AActor>, FEnemyKnownObject>& Pair : Memory->GetKnownObjects())
	{
		AActor* Actor = Pair.Key.Get();
		const FEnemyKnownObject& Known = Pair.Value;
		// Only objects in view right now: planning never uses a state it has not seen (8.1-1).
		if (!Actor || Now - Known.LastSeenTime > Settings.EnvironmentScanInterval * 2.f + 0.1f) { continue; }
		if (Now < Known.FailedUntil || Now < Known.SelfChangedUntil) { continue; }

		TArray<FEnemyEnvironmentOffer> Offers;
		EnemyEnvironment::QueryOffers(Actor, Enemy, Offers);
		for (const FEnemyEnvironmentOffer& Offer : Offers)
		{
			const float Score = ScoreEnvironmentOffer(Offer, Known);
			if (Score > OutScore)
			{
				OutScore = Score;
				OutOffer = Offer;
				bFound = true;
			}
		}
	}
	return bFound && OutScore >= 0.2f;
}

void UEnemyDecisionComponent::RecordEpisode(const FEnemyEncounterEpisode& Episode)
{
	Episodes.Add(Episode);
	if (Episodes.Num() > 16) { Episodes.RemoveAt(0); }

	if (EnemyAIConsole::ShouldLogDecisions())
	{
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] episode %s: %s%s (%.1fs)"), *GetNameSafe(GetOwner()),
			*EnemyStrategyText::Name(Episode.Action), *EnemyStrategyText::ReactionName(Episode.Reaction),
			Episode.bPlayerLookedAtEnemy ? TEXT(", looked at") : TEXT(""), Episode.EndTime - Episode.StartTime);
	}

	// Unobserved answers are neither success nor failure (4.1, M06).
	if (!Episode.IsObserved()) { return; }

	const bool bPressed = Episode.Reaction == EEnemyObservedReaction::Fired ||
		Episode.Reaction == EEnemyObservedReaction::Approached;
	AggressionRate.Add(bPressed);

	if (Episode.Action == EEnemyStrategy::FakeRetreat)
	{
		const bool bPursued = Episode.Reaction == EEnemyObservedReaction::Approached;
		PursuitRate.Add(bPursued);
		if (bPursued) { LastPursuitObservedTime = Episode.EndTime; }
	}
}

// -----------------------------------------------------------------------------
// Debug (3-10)
// -----------------------------------------------------------------------------

FString UEnemyDecisionComponent::DescribeTopScores(int32 MaxCount) const
{
	TArray<const FEnemyStrategyScore*> Ranked;
	for (const FEnemyStrategyScore& Score : LastResult.Scores)
	{
		if (!Score.bExcluded) { Ranked.Add(&Score); }
	}
	Ranked.Sort([](const FEnemyStrategyScore& A, const FEnemyStrategyScore& B) { return A.Final > B.Final; });

	FString Top;
	for (int32 Index = 0; Index < FMath::Min(MaxCount, Ranked.Num()); ++Index)
	{
		Top += FString::Printf(TEXT("%s%s %.2f"), Index > 0 ? TEXT(", ") : TEXT(""),
			*EnemyStrategyText::Name(Ranked[Index]->Strategy), Ranked[Index]->Final);
	}
	return Top;
}

void UEnemyDecisionComponent::LogDecision(EEnemyTransitionReason Reason, const FEnemyDecisionContext& Context) const
{
	if (!EnemyAIConsole::ShouldLogDecisions() && !EnemyAIConsole::ShouldDrawStrategyDebug()) { return; }

	const FString Top = DescribeTopScores();
	FString Excluded;
	for (const FEnemyStrategyScore& Score : LastResult.Scores)
	{
		if (Score.bExcluded && FCString::Strcmp(Score.ExcludedReason, TEXT("not offered")) != 0)
		{
			Excluded += FString::Printf(TEXT(" %s(%s)"), *EnemyStrategyText::Name(Score.Strategy), Score.ExcludedReason);
		}
	}

	if (EnemyAIConsole::ShouldLogDecisions())
	{
		UE_LOG(LogEnemyAI, Log, TEXT("[%s] decide (%s): %s%s | top: %s | out:%s | P=%.2f D=%.2f K=%.2f E=%.2f R=%.2f C=%.2f"),
			*GetNameSafe(GetOwner()), *EnemyAIText::ReasonName(Reason),
			*EnemyStrategyText::Name(LastResult.Chosen),
			LastResult.bKeptCurrent ? TEXT(" (kept)") : (LastResult.bNearTieRoll ? TEXT(" (tie roll)") : TEXT("")),
			*Top, *Excluded, Context.LocationConfidence01, Context.LocalDarkness01, Context.CoverQuality01,
			Context.ExpectedEncounter01, Context.Risk01, Context.SelfConfidence01);
	}

#if ENABLE_DRAW_DEBUG
	if (EnemyAIConsole::ShouldDrawStrategyDebug() && Enemy && GetWorld())
	{
		const FString Text = FString::Printf(TEXT("%s / %s  plan %d\n%s\nConf %.2f  Susp %.2f  Frus %.2f"),
			*EnemyStrategyText::Name(History.Current), *EnemyAIText::StateName(StateMachine->GetCurrentState()),
			ActivePlanId, *Top, Confidence, Suspicion, Frustration);
		DrawDebugString(GetWorld(), Enemy->GetActorLocation() + FVector(0.f, 0.f, 150.f), Text, nullptr,
			FColor::Cyan, Settings.DecisionInterval, true);
	}
#endif
}

void UEnemyDecisionComponent::DrawDebug() const
{
}
