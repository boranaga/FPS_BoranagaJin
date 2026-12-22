#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Decision/EnemyUtilityEvaluator.h"
#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "TimerManager.h"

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
	EvaluateNow();
}

bool UEnemyDecisionComponent::ShouldArbitrate() const
{
	if (!StateMachine || !StateMachine->IsStrategicModeActive() || !StateMachine->HasEnteredInitialState()) { return false; }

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
	if (IsRunningDeception()) { return History.Current; }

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

bool UEnemyDecisionComponent::SubmitStrategy(EEnemyStrategy Strategy, const FEnemyDecisionContext& Context)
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
	return true;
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
		if (DistSq <= BestDistSq && !Tactics->IsReservedByOther(Point, Enemy))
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
	float BestScore = 0.f;
	for (AEnemyTacticalPoint* Point : Points)
	{
		const FVector Location = Point->GetActorLocation();
		if (Tactics->IsReservedByOther(Point, Enemy)) { continue; }
		if (FVector::DistSquared(Location, Enemy->GetActorLocation()) > MaxDistSq) { continue; }
		if (bHasThreatView && FVector::Dist2D(Location, PlayerGuess) < Settings.AmbushMinDistanceFromPlayer) { continue; }
		// A point the player can see right now is no ambush.
		if (bHasThreatView && !SM.IsLocationHiddenFromPoint(Location + FVector(0.f, 0.f, 60.f), ThreatView, IgnoreActor)) { continue; }

		// A pursuit actually seen in a fake retreat makes the player's next move easier to guess.
		const float PursuitBonus = Now - LastPursuitObservedTime <= Settings.PursuitAmbushBonusSeconds ? 0.2f : 0.f;
		const float Expected = FMath::Min(1.f, Predicted.FindRef(Point->GetNodeId()) / MaxPredicted + PursuitBonus);
		if (Expected > BestScore)
		{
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
			if (DistSq > BestDistSq || Tactics->IsReservedByOther(Point, Enemy)) { continue; }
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
		if (DistSq > BestDistSq || Tactics->IsReservedByOther(Point, Enemy)) { continue; }
		// It must be a spot the player can actually see from where it was last seen.
		if (StateMachine->IsLocationHiddenFromPoint(Location + FVector(0.f, 0.f, 60.f), View, Ignore)) { continue; }
		Best = Point;
		BestDistSq = DistSq;
	}
	return Best;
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

void UEnemyDecisionComponent::LogDecision(EEnemyTransitionReason Reason, const FEnemyDecisionContext& Context) const
{
	if (!EnemyAIConsole::ShouldLogDecisions() && !EnemyAIConsole::ShouldDrawStrategyDebug()) { return; }

	TArray<const FEnemyStrategyScore*> Ranked;
	for (const FEnemyStrategyScore& Score : LastResult.Scores)
	{
		if (!Score.bExcluded) { Ranked.Add(&Score); }
	}
	Ranked.Sort([](const FEnemyStrategyScore& A, const FEnemyStrategyScore& B) { return A.Final > B.Final; });

	FString Top;
	for (int32 Index = 0; Index < FMath::Min(3, Ranked.Num()); ++Index)
	{
		Top += FString::Printf(TEXT("%s%s %.2f"), Index > 0 ? TEXT(", ") : TEXT(""),
			*EnemyStrategyText::Name(Ranked[Index]->Strategy), Ranked[Index]->Final);
	}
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
