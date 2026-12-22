#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/Enemies/Decision/EnemyUtilityEvaluator.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/GameDamageType.h"

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace EnemyDecisionTests
{
	constexpr EAutomationTestFlags DecisionTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using FEval = FEnemyUtilityEvaluator;

	class FDecisionTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** The worked example of 5.2: D=.8 K=.7 E=.75 P=.75 R=.25 C=.55 O=.6. */
	FEnemyDecisionContext ExampleContext()
	{
		FEnemyDecisionContext Context;
		Context.bSightConfirmed = true;
		Context.bHasLastVisualMemory = true;
		Context.bHasAmbushCandidate = true;
		Context.LocalDarkness01 = 0.8f;
		Context.CoverQuality01 = 0.7f;
		Context.ExpectedEncounter01 = 0.75f;
		Context.LocationConfidence01 = 0.75f;
		Context.Risk01 = 0.25f;
		Context.SelfConfidence01 = 0.55f;
		Context.Opportunity01 = 0.6f;
		return Context;
	}

	/** Neutral personality so only the formulas count. */
	FEnemyStrategySettings NeutralSettings()
	{
		FEnemyStrategySettings Settings;
		Settings.Aggression = 0.5f;
		Settings.Patience = 0.5f;
		Settings.RiskAversion = 0.5f;
		return Settings;
	}

	struct FDecisionScope
	{
		UWorld* World = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;
		UEnemyDecisionComponent* Decision = nullptr;

		explicit FDecisionScope(bool bStrategic)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Enemy = World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FVector(0.f, 0.f, 100.f)), Params);
			StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
			Decision = Enemy ? Enemy->GetDecisionComponent() : nullptr;
			if (StateMachine) { StateMachine->bEnableStrategicAI = bStrategic; }
		}

		~FDecisionScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		/** A seen "player" at a distance (plain actor: perception never reports it lost). */
		AActor* SeeTargetAt(float Distance) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AActor* Target = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
			// A bare AActor has no root, so it would sit at the origin whatever the spawn transform says.
			USceneComponent* Root = NewObject<USceneComponent>(Target, TEXT("Root"));
			Target->SetRootComponent(Root);
			Root->RegisterComponent();
			Target->SetActorLocation(FVector(Distance, 0.f, 100.f));
			StateMachine->SetTarget(Target);
			StateMachine->OnTargetFound();
			return Target;
		}

		FEnemyActionIntent MakeIntent(int32 PlanId, EEnemyStrategy Strategy, EEnemyStateType State) const
		{
			FEnemyActionIntent Intent;
			Intent.PlanId = PlanId;
			Intent.Strategy = Strategy;
			Intent.ExecState = State;
			return Intent;
		}
	};
}

using namespace EnemyDecisionTests;

// -----------------------------------------------------------------------------
// Settings and utility math
// -----------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemySettingsValidateTest, "FPS.EnemyAI.Settings.Validate", DecisionTestFlags)

bool FEnemySettingsValidateTest::RunTest(const FString& Parameters)
{
	FEnemyStrategySettings Clean;
	TestFalse(TEXT("Defaults are valid"), Clean.Validate());

	FEnemyStrategySettings Broken;
	Broken.Patience = -3.f;
	Broken.Aggression = NAN;
	Broken.DecisionInterval = 0.f;
	Broken.ObserveMinSeconds = 12.f;
	Broken.ObserveMaxSeconds = 4.f;
	Broken.AmbushMinWait = 20.f;
	Broken.AmbushMaxWait = 5.f;
	Broken.SwitchUtilityMargin = INFINITY;
	TestTrue(TEXT("Broken values reported"), Broken.Validate());

	TestEqual(TEXT("Negative clamped"), Broken.Patience, 0.f);
	TestEqual(TEXT("NaN to default"), Broken.Aggression, 0.5f);
	TestTrue(TEXT("Interval above zero"), Broken.DecisionInterval >= 0.1f);
	TestTrue(TEXT("Observe range ordered"), Broken.ObserveMinSeconds <= Broken.ObserveMaxSeconds);
	TestTrue(TEXT("Ambush range ordered"), Broken.AmbushMinWait <= Broken.AmbushMaxWait);
	TestTrue(TEXT("Infinity fixed"), FMath::IsFinite(Broken.SwitchUtilityMargin));
	TestFalse(TEXT("Second pass is clean"), Broken.Validate());

	const FEnemyStrategySettings Shadow = FEnemyStrategySettings::MakePreset(TEXT("Shadow"));
	const FEnemyStrategySettings Hunter = FEnemyStrategySettings::MakePreset(TEXT("Hunter"));
	TestTrue(TEXT("Shadow more patient than Hunter"), Shadow.Patience > Hunter.Patience);
	TestTrue(TEXT("Hunter more aggressive"), Hunter.Aggression > Shadow.Aggression);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyUtilityExampleTest, "FPS.EnemyAI.Utility.DesignExample", DecisionTestFlags)

bool FEnemyUtilityExampleTest::RunTest(const FString& Parameters)
{
	const FEnemyDecisionContext Context = ExampleContext();
	TestEqual(TEXT("Ambush .7475"), FEval::BaseUtility(EEnemyStrategy::Ambush, Context), 0.7475f, 1e-4f);
	TestEqual(TEXT("DirectEngage .5094"), FEval::BaseUtility(EEnemyStrategy::DirectEngage, Context), 0.5094f, 1e-4f);

	FEnemyStrategyHistory History;
	FRandomStream Random(7);
	const FEnemyDecisionResult Result = FEval::Evaluate(Context, NeutralSettings(), History, 0.f, Random);
	const FEnemyStrategyScore* Ambush = Result.Find(EEnemyStrategy::Ambush);
	const FEnemyStrategyScore* Direct = Result.Find(EEnemyStrategy::DirectEngage);
	TestTrue(TEXT("Ambush clearly above DirectEngage"), Ambush && Direct && Ambush->Final > Direct->Final + 0.2f);
	// Observe / Stalk / Ambush are near each other here; any of them is a fair pick.
	TestTrue(TEXT("A stealth strategy chosen"), FEval::IsStealthStrategy(Result.Chosen));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyUtilityFilterTest, "FPS.EnemyAI.Utility.HardFilter", DecisionTestFlags)

bool FEnemyUtilityFilterTest::RunTest(const FString& Parameters)
{
	// U01: a high score never rescues a strategy whose requirements fail.
	FEnemyDecisionContext Context = ExampleContext();
	Context.bHasAmbushCandidate = false;

	FEnemyStrategyHistory History;
	FRandomStream Random(1);
	FEnemyDecisionResult Result = FEval::Evaluate(Context, NeutralSettings(), History, 0.f, Random);
	const FEnemyStrategyScore* Ambush = Result.Find(EEnemyStrategy::Ambush);
	TestTrue(TEXT("Ambush excluded"), Ambush && Ambush->bExcluded);
	TestTrue(TEXT("Not chosen"), Result.Chosen != EEnemyStrategy::Ambush);

	const FEnemyStrategyScore* Patrol = Result.Find(EEnemyStrategy::Patrol);
	TestTrue(TEXT("No patrolling with the player in sight"), Patrol && Patrol->bExcluded);

	FEnemyStrategySettings NoStealth = NeutralSettings();
	NoStealth.bEnableStealthStrategies = false;
	Result = FEval::Evaluate(ExampleContext(), NoStealth, History, 0.f, Random);
	TestTrue(TEXT("Stealth off leaves DirectEngage"), Result.Chosen == EEnemyStrategy::DirectEngage);

	// No lead at all: cover alone must not start Observe / Stalk (P = 0).
	FEnemyDecisionContext Blind;
	Blind.CoverQuality01 = 1.f;
	Blind.LocalDarkness01 = 1.f;
	Result = FEval::Evaluate(Blind, NeutralSettings(), History, 0.f, Random);
	TestTrue(TEXT("Observe excluded without a lead"), Result.Find(EEnemyStrategy::Observe)->bExcluded);
	TestTrue(TEXT("Blind Enemy patrols"), Result.Chosen == EEnemyStrategy::Patrol);

	FEnemyStrategyHistory Failed;
	Failed.NoteFailure(EEnemyStrategy::Ambush, 10.f);
	Result = FEval::Evaluate(ExampleContext(), NeutralSettings(), Failed, 5.f, Random);
	TestTrue(TEXT("Failure cooldown excludes"), Result.Find(EEnemyStrategy::Ambush)->bExcluded);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyUtilityHysteresisTest, "FPS.EnemyAI.Utility.Hysteresis", DecisionTestFlags)

bool FEnemyUtilityHysteresisTest::RunTest(const FString& Parameters)
{
	// U02: small changes back and forth never flip the plan.
	const FEnemyStrategySettings Settings = NeutralSettings();
	FEnemyStrategyHistory History;
	History.Current = EEnemyStrategy::Observe;
	History.CurrentSince = 0.f;
	FRandomStream Random(3);

	int32 Switches = 0;
	for (int32 Step = 0; Step < 40; ++Step)
	{
		FEnemyDecisionContext Context = ExampleContext();
		Context.bHasAmbushCandidate = false;
		Context.bCanAttack = false;
		// Darkness wobbles: Stalk gains a little, never the full margin over Observe.
		Context.LocalDarkness01 = Step % 2 == 0 ? 0.8f : 0.95f;
		const FEnemyDecisionResult Result = FEval::Evaluate(Context, Settings, History, 10.f + Step * 0.5f, Random);
		if (Result.Chosen != History.Current) { ++Switches; }
	}
	TestEqual(TEXT("No switches"), Switches, 0);

	// A young plan is kept even against a much better option.
	FEnemyDecisionContext Better = ExampleContext();
	History.CurrentSince = 9.f;
	const FEnemyDecisionResult Young = FEval::Evaluate(Better, Settings, History, 10.f, Random);
	TestTrue(TEXT("Kept while young"), Young.bKeptCurrent && Young.Chosen == EEnemyStrategy::Observe);

	History.CurrentSince = 0.f;
	History.Current = EEnemyStrategy::Patrol; // excluded in sight: must not be kept
	const FEnemyDecisionResult Invalid = FEval::Evaluate(Better, Settings, History, 10.f, Random);
	TestTrue(TEXT("Invalid current plan replaced"), Invalid.Chosen != EEnemyStrategy::Patrol);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyUtilitySeedTest, "FPS.EnemyAI.Utility.SameSeed", DecisionTestFlags)

bool FEnemyUtilitySeedTest::RunTest(const FString& Parameters)
{
	// U03: a near tie rolls, and the same seed rolls the same way.
	FEnemyDecisionContext Context = ExampleContext();
	Context.bHasAmbushCandidate = false;
	FEnemyStrategySettings Settings = NeutralSettings();
	Settings.NearTieTolerance = 0.5f; // everything allowed is a tie

	FEnemyStrategyHistory History;
	TArray<EEnemyStrategy> First;
	TArray<EEnemyStrategy> Second;
	FRandomStream A(42);
	FRandomStream B(42);
	bool bRolled = false;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		const FEnemyDecisionResult RA = FEval::Evaluate(Context, Settings, History, 0.f, A);
		First.Add(RA.Chosen);
		Second.Add(FEval::Evaluate(Context, Settings, History, 0.f, B).Chosen);
		bRolled |= RA.bNearTieRoll;
	}
	TestTrue(TEXT("Rolled"), bRolled);
	TestTrue(TEXT("Same sequence"), First == Second);
	return true;
}

// -----------------------------------------------------------------------------
// Plans and the sight hand-off (world tests)
// -----------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyStalePlanTest, FDecisionTestBase, "FPS.EnemyAI.Plan.StaleIdsIgnored", DecisionTestFlags)

bool FEnemyStalePlanTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;

	TArray<TPair<int32, EEnemyPlanResult>> Reports;
	SM->OnPlanFinished.AddLambda([&Reports](int32 PlanId, EEnemyPlanResult Result) { Reports.Emplace(PlanId, Result); });

	Scope.SeeTargetAt(2000.f);
	TestTrue(TEXT("Plan 100 accepted"), SM->SubmitIntent(Scope.MakeIntent(100, EEnemyStrategy::Observe, EEnemyStateType::Observe)));
	TestTrue(TEXT("Observing"), SM->GetCurrentState() == EEnemyStateType::Observe);
	TestFalse(TEXT("Older plan rejected"), SM->SubmitIntent(Scope.MakeIntent(90, EEnemyStrategy::Stalk, EEnemyStateType::Stalk)));
	TestFalse(TEXT("Same id rejected"), SM->SubmitIntent(Scope.MakeIntent(100, EEnemyStrategy::Stalk, EEnemyStateType::Stalk)));
	TestTrue(TEXT("Still observing"), SM->GetCurrentState() == EEnemyStateType::Observe);
	TestEqual(TEXT("Active plan"), SM->GetActiveIntent().PlanId, 100);

	// A higher priority takes over: the plan is reported as preempted, once.
	SM->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
	TestEqual(TEXT("One report"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		TestEqual(TEXT("Report for plan 100"), Reports[0].Key, 100);
		TestTrue(TEXT("Preempted"), Reports[0].Value == EEnemyPlanResult::Preempted);
	}
	TestFalse(TEXT("No active plan"), SM->GetActiveIntent().IsValid());

	FDecisionScope Legacy(false);
	TestFalse(TEXT("Legacy refuses plans"), Legacy.StateMachine->SubmitIntent(
		Legacy.MakeIntent(1, EEnemyStrategy::Observe, EEnemyStateType::Observe)));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyCloseSightTest, FDecisionTestBase, "FPS.EnemyAI.Sight.CloseSightAlwaysChases", DecisionTestFlags)

bool FEnemyCloseSightTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	if (!TestNotNull(TEXT("Enemy"), Scope.StateMachine)) return false;

	// Within 600 cm the strategy layer never gets a say (forced engagement, P4).
	Scope.SeeTargetAt(400.f);
	Scope.StateMachine->RequestChaseFromSight();
	TestTrue(TEXT("Chase at once"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Chase);
	TestFalse(TEXT("No pending decision"), Scope.StateMachine->IsSightDecisionPending());
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyFarSightTest, FDecisionTestBase, "FPS.EnemyAI.Sight.FarSightUsesStrategy", DecisionTestFlags)

bool FEnemyFarSightTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM) || !TestNotNull(TEXT("Decision"), Scope.Decision)) return false;

	Scope.SeeTargetAt(2000.f);
	SM->RequestChaseFromSight();
	TestTrue(TEXT("Waiting for a decision"), SM->IsSightDecisionPending());
	TestTrue(TEXT("Not chasing yet"), SM->GetCurrentState() != EEnemyStateType::Chase);

	Scope.Tick(0.3f);
	const EEnemyStateType State = SM->GetCurrentState();
	AddInfo(FString::Printf(TEXT("Chosen %s, state %s"),
		*EnemyStrategyText::Name(Scope.Decision->GetCurrentStrategy()), *EnemyAIText::StateName(State)));
	TestTrue(TEXT("A strategy state, decided in time"),
		State == EEnemyStateType::Observe || State == EEnemyStateType::Stalk || State == EEnemyStateType::Chase);
	TestFalse(TEXT("Decision made"), SM->IsSightDecisionPending());
	TestTrue(TEXT("Through a plan"), SM->GetActiveIntent().IsValid());

	// Legacy Enemies keep the old reaction: far sight is still an immediate Chase.
	FDecisionScope Legacy(false);
	Legacy.SeeTargetAt(2000.f);
	Legacy.StateMachine->RequestChaseFromSight();
	TestTrue(TEXT("Legacy chases"), Legacy.StateMachine->GetCurrentState() == EEnemyStateType::Chase);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemySightSafetyTest, FDecisionTestBase, "FPS.EnemyAI.Sight.DecisionTimeoutChases", DecisionTestFlags)

bool FEnemySightSafetyTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;

	// A Decision that never answers must not freeze the Enemy: Chase after the timeout.
	Scope.Decision->ShutdownAI();
	Scope.SeeTargetAt(2000.f);
	SM->RequestChaseFromSight();
	TestTrue(TEXT("Pending"), SM->IsSightDecisionPending());
	Scope.Tick(0.7f);
	TestTrue(TEXT("Chase after timeout"), SM->GetCurrentState() == EEnemyStateType::Chase);
	return true;
}

// -----------------------------------------------------------------------------
// Phase 4: deceptions
// -----------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyDeceiveFilterTest, "FPS.EnemyAI.Deceive.Requirements", DecisionTestFlags)

bool FEnemyDeceiveFilterTest::RunTest(const FString& Parameters)
{
	const FEnemyStrategySettings Settings = NeutralSettings();
	FEnemyDecisionContext Context = ExampleContext();
	Context.DistanceToTargetCm = 1000.f;
	Context.bHasRetreatCandidate = true;
	Context.bHasRevealCandidate = true;

	TestNull(TEXT("Feint allowed in band"), FEval::CheckRequirements(EEnemyStrategy::Feint, Context, Settings));
	TestNull(TEXT("FakeRetreat allowed"), FEval::CheckRequirements(EEnemyStrategy::FakeRetreat, Context, Settings));
	TestNull(TEXT("Reveal allowed"), FEval::CheckRequirements(EEnemyStrategy::Reveal, Context, Settings));

	FEnemyDecisionContext Close = Context;
	Close.DistanceToTargetCm = 400.f;
	TestNotNull(TEXT("No feint up close"), FEval::CheckRequirements(EEnemyStrategy::Feint, Close, Settings));

	FEnemyDecisionContext Unseen = Context;
	Unseen.bSightConfirmed = false;
	TestNotNull(TEXT("No feint without contact"), FEval::CheckRequirements(EEnemyStrategy::Feint, Unseen, Settings));
	TestNotNull(TEXT("No fake retreat without contact"), FEval::CheckRequirements(EEnemyStrategy::FakeRetreat, Unseen, Settings));

	// A really hurt Enemy retreats for real; it never fakes it (P06, no Flee confusion).
	FEnemyDecisionContext Hurt = Context;
	Hurt.SelfHealth01 = 0.3f;
	TestNotNull(TEXT("No fake retreat when hurt"), FEval::CheckRequirements(EEnemyStrategy::FakeRetreat, Hurt, Settings));
	TestNull(TEXT("Genuine retreat instead"), FEval::CheckRequirements(EEnemyStrategy::GenuineRetreat, Hurt, Settings));

	FEnemyDecisionContext Danger = Context;
	Danger.bImmediateDanger = true;
	TestNotNull(TEXT("No deception in danger"), FEval::CheckRequirements(EEnemyStrategy::Reveal, Danger, Settings));

	FEnemyStrategySettings Off = Settings;
	Off.bEnableDeceiveStrategies = false;
	TestNotNull(TEXT("Switch off"), FEval::CheckRequirements(EEnemyStrategy::Feint, Context, Off));

	// Formulas of 5.2 with A = T = .5.
	TestEqual(TEXT("Feint"), FEval::BaseUtility(EEnemyStrategy::Feint, Context), 0.35f * 0.5f + 0.25f * 0.55f + 0.25f * 0.7f + 0.15f * 0.75f, 1e-4f);
	TestEqual(TEXT("FakeRetreat"), FEval::BaseUtility(EEnemyStrategy::FakeRetreat, Context), 0.35f * 0.5f + 0.30f * 0.7f + 0.20f * 0.55f + 0.15f * 0.75f, 1e-4f);
	TestEqual(TEXT("Reveal"), FEval::BaseUtility(EEnemyStrategy::Reveal, Context), 0.35f * 0.7f + 0.30f * 0.75f + 0.20f * 0.55f + 0.15f * 0.75f, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyDeceiveRepeatTest, "FPS.EnemyAI.Deceive.NoRepeat", DecisionTestFlags)

bool FEnemyDeceiveRepeatTest::RunTest(const FString& Parameters)
{
	FEnemyStrategySettings Settings = NeutralSettings();
	Settings.bEnableStealthStrategies = false; // leave deceptions and DirectEngage only
	FEnemyDecisionContext Context = ExampleContext();
	Context.DistanceToTargetCm = 1000.f;
	Context.bHasRetreatCandidate = true;
	Context.bHasRevealCandidate = true;
	FRandomStream Random(5);

	FEnemyStrategyHistory History;
	History.LastDeceive = EEnemyStrategy::Reveal;
	FEnemyDecisionResult Result = FEval::Evaluate(Context, Settings, History, 0.f, Random);
	TestTrue(TEXT("Same deception never twice in a row"), Result.Find(EEnemyStrategy::Reveal)->bExcluded);

	History.LastDeceive = EEnemyStrategy::None;
	History.NoteCooldown(EEnemyStrategy::Feint, 20.f);
	Result = FEval::Evaluate(Context, Settings, History, 10.f, Random);
	TestTrue(TEXT("Cooldown excludes"), Result.Find(EEnemyStrategy::Feint)->bExcluded);
	Result = FEval::Evaluate(Context, Settings, History, 25.f, Random);
	TestFalse(TEXT("Cooldown over"), Result.Find(EEnemyStrategy::Feint)->bExcluded);

	// Use counts lower the score of a deception that keeps being picked.
	const float Fresh = Result.Find(EEnemyStrategy::Feint)->Final;
	History.UseCount[static_cast<int32>(EEnemyStrategy::Feint)] = 3.f;
	Result = FEval::Evaluate(Context, Settings, History, 25.f, Random);
	TestTrue(TEXT("Repeat penalty"), Result.Find(EEnemyStrategy::Feint)->Final < Fresh - 0.2f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyEpisodeTest, "FPS.EnemyAI.Deceive.EpisodeSamples", DecisionTestFlags)

bool FEnemyEpisodeTest::RunTest(const FString& Parameters)
{
	UEnemyDecisionComponent* Decision = NewObject<UEnemyDecisionComponent>();

	// M06: an answer the Enemy never saw is kept but is not a sample.
	FEnemyEncounterEpisode Unseen;
	Unseen.Action = EEnemyStrategy::FakeRetreat;
	Decision->RecordEpisode(Unseen);
	TestEqual(TEXT("Kept"), Decision->GetEpisodes().Num(), 1);
	TestEqual(TEXT("No aggression sample"), Decision->GetAggressionRate().EpisodeCount, 0);
	TestEqual(TEXT("No pursuit sample"), Decision->GetPursuitRate().EpisodeCount, 0);

	FEnemyEncounterEpisode Chased = Unseen;
	Chased.Reaction = EEnemyObservedReaction::Approached;
	Decision->RecordEpisode(Chased);
	TestEqual(TEXT("Pursuit sample"), Decision->GetPursuitRate().EpisodeCount, 1);
	TestTrue(TEXT("Pursuit above prior"), Decision->GetPursuitRate().Estimate() > 0.5f);

	FEnemyEncounterEpisode Shot;
	Shot.Action = EEnemyStrategy::Feint;
	Shot.Reaction = EEnemyObservedReaction::Fired;
	Decision->RecordEpisode(Shot);
	TestEqual(TEXT("Feint is no pursuit sample"), Decision->GetPursuitRate().EpisodeCount, 1);
	TestEqual(TEXT("Aggression samples"), Decision->GetAggressionRate().EpisodeCount, 2);

	// One or two samples never move the utility input (minimum 3, at most +-0.15).
	TestEqual(TEXT("Bounded before 3"), Decision->GetAggressionRate().Bounded(), 0.5f);
	FEnemyObservedRate Rate;
	for (int32 Index = 0; Index < 10; ++Index) { Rate.Add(true); }
	TestEqual(TEXT("Shift capped"), Rate.Bounded(), 0.65f, 1e-4f);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyFeintTest, FDecisionTestBase, "FPS.EnemyAI.Deceive.FeintNeverAttacks", DecisionTestFlags)

bool FEnemyFeintTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;
	Scope.Decision->ShutdownAI(); // the test drives the plan itself

	TArray<TPair<int32, EEnemyPlanResult>> Reports;
	SM->OnPlanFinished.AddLambda([&Reports](int32 PlanId, EEnemyPlanResult Result) { Reports.Emplace(PlanId, Result); });

	Scope.SeeTargetAt(1000.f);
	FEnemyActionIntent Intent = Scope.MakeIntent(200, EEnemyStrategy::Feint, EEnemyStateType::Deceive);
	Intent.SubAction = static_cast<uint8>(EEnemyDeceiveAction::FeintApproach);
	TestTrue(TEXT("Feint accepted"), SM->SubmitIntent(Intent));
	TestTrue(TEXT("Deceiving"), SM->GetCurrentState() == EEnemyStateType::Deceive);

	Scope.Tick(4.f);

	// The feint ends on its own and never turns into a real attack.
	TestEqual(TEXT("One report"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		TestTrue(TEXT("Succeeded"), Reports[0].Value == EEnemyPlanResult::Succeeded);
	}
	const FEnemyTransitionLog& Log = SM->GetTransitionLog();
	for (int32 Index = 0; Index < Log.Num(); ++Index)
	{
		const FEnemyTransitionRecord* Record = Log.GetRecent(Index);
		TestFalse(TEXT("Never Attack"), Record && Record->bAccepted && Record->To == EEnemyStateType::Attack);
	}

	TestEqual(TEXT("Episode recorded"), Scope.Decision->GetEpisodes().Num(), 1);
	if (Scope.Decision->GetEpisodes().Num() == 1)
	{
		// The target stood still in view: observed, and it held its ground.
		TestTrue(TEXT("Held"), Scope.Decision->GetEpisodes()[0].Reaction == EEnemyObservedReaction::Held);
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyFeintHitTest, FDecisionTestBase, "FPS.EnemyAI.Deceive.DamageInterrupts", DecisionTestFlags)

bool FEnemyFeintHitTest::RunTest(const FString& Parameters)
{
	FDecisionScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;
	Scope.Decision->ShutdownAI();

	TArray<TPair<int32, EEnemyPlanResult>> Reports;
	SM->OnPlanFinished.AddLambda([&Reports](int32 PlanId, EEnemyPlanResult Result) { Reports.Emplace(PlanId, Result); });

	AActor* Target = Scope.SeeTargetAt(1000.f);
	FEnemyActionIntent Intent = Scope.MakeIntent(300, EEnemyStrategy::Feint, EEnemyStateType::Deceive);
	Intent.SubAction = static_cast<uint8>(EEnemyDeceiveAction::FeintApproach);
	SM->SubmitIntent(Intent);
	Scope.Tick(0.1f);

	// S01: a real hit during a feint goes to the existing damage policy at once.
	SM->NotifyDamageReceived(5.f, Target, EGameDamageType::Bullet);
	TestTrue(TEXT("Left Deceive"), SM->GetCurrentState() != EEnemyStateType::Deceive);
	TestEqual(TEXT("One report"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		TestTrue(TEXT("Preempted"), Reports[0].Value == EEnemyPlanResult::Preempted);
	}
	TestEqual(TEXT("Episode recorded"), Scope.Decision->GetEpisodes().Num(), 1);
	if (Scope.Decision->GetEpisodes().Num() == 1)
	{
		TestTrue(TEXT("Hit counts as fired"), Scope.Decision->GetEpisodes()[0].Reaction == EEnemyObservedReaction::Fired);
	}

	FDecisionScope Legacy(false);
	FEnemyActionIntent LegacyIntent = Legacy.MakeIntent(1, EEnemyStrategy::Feint, EEnemyStateType::Deceive);
	TestFalse(TEXT("Legacy never deceives"), Legacy.StateMachine->SubmitIntent(LegacyIntent));
	return true;
}

#endif
