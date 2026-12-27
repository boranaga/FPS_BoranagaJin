#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/Enemies/Decision/EnemyUtilityEvaluator.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentAdapter.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleLight.h"
#include "Objects/EmergencyLight.h"

#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace EnemyEnvironmentTests
{
	constexpr EAutomationTestFlags EnvTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	class FEnvTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	struct FEnvScope
	{
		UWorld* World = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;
		UEnemyDecisionComponent* Decision = nullptr;

		explicit FEnvScope(bool bStrategic, bool bSpawnEnemy = true)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			if (!bSpawnEnemy) { return; }

			Enemy = Spawn<AEnemyBase>(FVector(0.f, 0.f, 100.f));
			StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
			Decision = Enemy ? Enemy->GetDecisionComponent() : nullptr;
			if (StateMachine) { StateMachine->bEnableStrategicAI = bStrategic; }
		}

		~FEnvScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Spawn(const FVector& Location) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), FTransform(Location), Params);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		FEnemyActionIntent MakeIntent(int32 PlanId, AActor* Target, EEnemyEnvironmentAction Action, const FVector& Goal) const
		{
			FEnemyActionIntent Intent;
			Intent.PlanId = PlanId;
			Intent.Strategy = EEnemyStrategy::ManipulateEnvironment;
			Intent.ExecState = EEnemyStateType::InteractEnvironment;
			Intent.SubAction = static_cast<uint8>(Action);
			Intent.InteractTarget = Target;
			Intent.GoalLocation = Goal;
			Intent.bHasGoal = true;
			return Intent;
		}
	};

	bool HasAction(const TArray<FEnemyEnvironmentOffer>& Offers, EEnemyEnvironmentAction Action)
	{
		return Offers.ContainsByPredicate([Action](const FEnemyEnvironmentOffer& Offer) { return Offer.Action == Action; });
	}
}

using namespace EnemyEnvironmentTests;

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyEnvOffersTest, FEnvTestBase, "FPS.EnemyAI.Environment.Offers", EnvTestFlags)

bool FEnemyEnvOffersTest::RunTest(const FString& Parameters)
{
	FEnvScope Scope(true, false);
	TArray<FEnemyEnvironmentOffer> Offers;

	// 5-1: no interface and no adapter = no candidate.
	AActor* Plain = Scope.Spawn<AActor>(FVector::ZeroVector);
	TestFalse(TEXT("Plain actor is no candidate"), EnemyEnvironment::IsCandidate(Plain));
	EnemyEnvironment::QueryOffers(Plain, nullptr, Offers);
	TestEqual(TEXT("Plain actor offers nothing"), Offers.Num(), 0);

	ADestructibleLight* Light = Scope.Spawn<ADestructibleLight>(FVector(0.f, 0.f, 300.f));
	if (!TestNotNull(TEXT("Light"), Light)) return false;
	TestTrue(TEXT("Light is a candidate"), EnemyEnvironment::IsCandidate(Light));
	Offers.Reset();
	EnemyEnvironment::QueryOffers(Light, nullptr, Offers);
	TestTrue(TEXT("Lit light can be broken"), HasAction(Offers, EEnemyEnvironmentAction::DamageLight));

	// Policy tag (E02).
	Light->Tags.Add(EnemyEnvironment::BlockedTag);
	Offers.Reset();
	EnemyEnvironment::QueryOffers(Light, nullptr, Offers);
	TestEqual(TEXT("Tagged light offers nothing"), Offers.Num(), 0);
	TestFalse(TEXT("Tagged light refuses"), EnemyEnvironment::TryExecute(Light, nullptr, 1, EEnemyEnvironmentAction::DamageLight));

	AEmergencyLight* Emergency = Scope.Spawn<AEmergencyLight>(FVector(500.f, 0.f, 300.f));
	if (Emergency)
	{
		Offers.Reset();
		EnemyEnvironment::QueryOffers(Emergency, nullptr, Offers);
		TestEqual(TEXT("Emergency lighting is protected"), Offers.Num(), 0);
	}

	// A light that gives no light is worth nothing.
	ADestructibleLight* Off = Scope.Spawn<ADestructibleLight>(FVector(0.f, 500.f, 300.f));
	Off->TurnOffLight();
	Offers.Reset();
	EnemyEnvironment::QueryOffers(Off, nullptr, Offers);
	TestEqual(TEXT("Dark light offers nothing"), Offers.Num(), 0);

	ADestructibleDoor* Door = Scope.Spawn<ADestructibleDoor>(FVector(1000.f, 0.f, 100.f));
	if (!TestNotNull(TEXT("Door"), Door)) return false;
	Offers.Reset();
	EnemyEnvironment::QueryOffers(Door, nullptr, Offers);
	TestTrue(TEXT("Closed door can be opened"), HasAction(Offers, EEnemyEnvironmentAction::OpenDoor));

	// P03: the emergency system owns a locked door.
	Door->RequestEmergencyClosure(true);
	Scope.Tick(0.1f);
	if (Door->IsEmergencyLocked())
	{
		Offers.Reset();
		EnemyEnvironment::QueryOffers(Door, nullptr, Offers);
		TestEqual(TEXT("Locked door offers nothing"), Offers.Num(), 0);
		TestFalse(TEXT("Locked door refuses"), EnemyEnvironment::TryExecute(Door, nullptr, 1, EEnemyEnvironmentAction::OpenDoor));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyEnvUtilityTest, "FPS.EnemyAI.Environment.Utility", EnvTestFlags)

bool FEnemyEnvUtilityTest::RunTest(const FString& Parameters)
{
	FEnemyStrategySettings Settings;
	Settings.bEnableEnvironmentalActions = true;
	FEnemyDecisionContext Context;
	Context.bHasEnvironmentOffer = true;
	Context.EnvironmentBenefit01 = 0.8f;
	Context.Opportunity01 = 0.4f;
	Context.Risk01 = 0.25f;

	TestNull(TEXT("Allowed"), FEnemyUtilityEvaluator::CheckRequirements(EEnemyStrategy::ManipulateEnvironment, Context, Settings));
	TestEqual(TEXT("8.1 formula"), FEnemyUtilityEvaluator::BaseUtility(EEnemyStrategy::ManipulateEnvironment, Context),
		0.55f * 0.8f + 0.25f * 0.4f + 0.20f * 0.75f, 1e-4f);

	FEnemyDecisionContext None = Context;
	None.bHasEnvironmentOffer = false;
	TestNotNull(TEXT("No known object"), FEnemyUtilityEvaluator::CheckRequirements(EEnemyStrategy::ManipulateEnvironment, None, Settings));

	FEnemyStrategySettings Off;
	TestFalse(TEXT("Off by default"), Off.bEnableEnvironmentalActions);
	TestNotNull(TEXT("Switch off"), FEnemyUtilityEvaluator::CheckRequirements(EEnemyStrategy::ManipulateEnvironment, Context, Off));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyEnvInteractTest, FEnvTestBase, "FPS.EnemyAI.Environment.InteractCommit", EnvTestFlags)

bool FEnemyEnvInteractTest::RunTest(const FString& Parameters)
{
	FEnvScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;
	Scope.Decision->ShutdownAI();

	TArray<TPair<int32, EEnemyPlanResult>> Reports;
	SM->OnPlanFinished.AddLambda([&Reports](int32 PlanId, EEnemyPlanResult Result) { Reports.Emplace(PlanId, Result); });

	ADestructibleDoor* Door = Scope.Spawn<ADestructibleDoor>(FVector(100.f, 0.f, 100.f));
	if (!TestNotNull(TEXT("Door"), Door)) return false;

	// The Enemy already stands at the door: approach ends at once, the warning starts.
	TestTrue(TEXT("Accepted"), SM->SubmitIntent(Scope.MakeIntent(10, Door, EEnemyEnvironmentAction::OpenDoor, FVector(30.f, 0.f, 100.f))));
	TestTrue(TEXT("Interacting"), SM->GetCurrentState() == EEnemyStateType::InteractEnvironment);
	Scope.Tick(0.1f);
	TestTrue(TEXT("Committed"), SM->IsEnvironmentActionCommitted());

	// 5-2: P3~P5 cannot cut into the committed part; survival (P2) could.
	TestFalse(TEXT("Forced combat waits"), SM->RequestStateTransition(EEnemyStateType::Chase,
		EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat));
	TestTrue(TEXT("Still interacting"), SM->GetCurrentState() == EEnemyStateType::InteractEnvironment);

	Scope.Tick(1.5f);
	TestEqual(TEXT("One report"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		TestTrue(TEXT("Succeeded"), Reports[0].Value == EEnemyPlanResult::Succeeded);
	}
	TestTrue(TEXT("Door opened through its own API"), Door->IsDoorOpen());
	TestFalse(TEXT("Commit released"), SM->IsEnvironmentActionCommitted());

	FEnvScope Legacy(false);
	TestFalse(TEXT("Legacy never interacts"),
		Legacy.StateMachine->SubmitIntent(Legacy.MakeIntent(1, Door, EEnemyEnvironmentAction::OpenDoor, FVector::ZeroVector)));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyEnvCancelTest, FEnvTestBase, "FPS.EnemyAI.Environment.TargetGoneCancels", EnvTestFlags)

bool FEnemyEnvCancelTest::RunTest(const FString& Parameters)
{
	FEnvScope Scope(true);
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;
	Scope.Decision->ShutdownAI();

	TArray<TPair<int32, EEnemyPlanResult>> Reports;
	SM->OnPlanFinished.AddLambda([&Reports](int32 PlanId, EEnemyPlanResult Result) { Reports.Emplace(PlanId, Result); });

	ADestructibleDoor* Door = Scope.Spawn<ADestructibleDoor>(FVector(1500.f, 0.f, 100.f));
	if (!TestNotNull(TEXT("Door"), Door)) return false;
	SM->SubmitIntent(Scope.MakeIntent(20, Door, EEnemyEnvironmentAction::OpenDoor, FVector(1400.f, 0.f, 100.f)));

	// E01: the object is destroyed on the way.
	Door->Destroy();
	Scope.Tick(0.1f);
	TestEqual(TEXT("One report"), Reports.Num(), 1);
	if (Reports.Num() == 1)
	{
		TestTrue(TEXT("Invalid goal"), Reports[0].Value == EEnemyPlanResult::InvalidGoal);
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyEnvHazardTest, FEnvTestBase, "FPS.EnemyAI.Environment.HazardOnlyNearby", EnvTestFlags)

bool FEnemyEnvHazardTest::RunTest(const FString& Parameters)
{
	FEnvScope Scope(true);
	if (!TestNotNull(TEXT("Enemy"), Scope.Enemy)) return false;
	UEnemyTacticalSubsystem* Tactics = Scope.World->GetSubsystem<UEnemyTacticalSubsystem>();
	if (!TestNotNull(TEXT("Tactics"), Tactics)) return false;

	auto MakeNode = [](FName Id, const FVector& Min, const FVector& Max, TArray<FName> Links)
	{
		FEnemyTacticalNode Node;
		Node.Id = Id;
		Node.Bounds = FBox(Min, Max);
		Node.Center = Node.Bounds.GetCenter();
		Node.Neighbors = MoveTemp(Links);
		return Node;
	};
	// The Enemy stands in A at (0,0,100).
	Tactics->SetGraphForTesting({
		MakeNode("A", FVector(-500, -500, 0), FVector(500, 500, 400), { "B" }),
		MakeNode("B", FVector(500, -500, 0), FVector(1500, 500, 400), { "A", "C" }),
		MakeNode("C", FVector(1500, -500, 0), FVector(2500, 500, 400), { "B" }),
	});

	UEnemyDecisionComponent* Decision = Scope.Decision;
	UEnemyMemoryComponent* Memory = Scope.Enemy->GetMemoryComponent();
	const double Now = Scope.World->GetTimeSeconds();

	// P08 / 5-6: a far room's alarm is not known to this Enemy.
	TestFalse(TEXT("Far room ignored"), Decision->ObserveRoomHazard("C", 0.9f));
	TestEqual(TEXT("No knowledge of C"), Memory->GetNodeHazard01("C", Now), 0.f);
	TestTrue(TEXT("Next room heard"), Decision->ObserveRoomHazard("B", 0.9f));
	TestTrue(TEXT("B remembered"), Memory->GetNodeHazard01("B", Now) > 0.8f);
	TestTrue(TEXT("Fades"), Memory->GetNodeHazard01("B", Now + 300.0) < 0.1f);
	return true;
}

#endif
