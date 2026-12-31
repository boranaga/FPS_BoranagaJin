#include "Characters/Enemies/EnemyAITypes.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/HealthComponent.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace EnemyTransitionTests
{
	constexpr EAutomationTestFlags TransitionTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// A bare world has no NavMesh or settings rows, so the game code logs errors
	// on its normal path. Judge by checks only.
	class FTransitionTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	// Temporary game world with one native AEnemyBase and no patrol points.
	struct FTransitionScope
	{
		UWorld* World = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;

		FTransitionScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Enemy = World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(),
				FTransform(FVector(0.f, 0.f, 100.f)), Params);
			StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
		}

		~FTransitionScope()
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
	};

	FEnemyTransitionRecord MakeRecord(EEnemyStateType To, int32 PlanId)
	{
		FEnemyTransitionRecord Record;
		Record.To = To;
		Record.PlanId = PlanId;
		return Record;
	}
}

using namespace EnemyTransitionTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyTransitionRulesTest, "FPS.EnemyAI.Transition.Rules", TransitionTestFlags)

bool FEnemyTransitionRulesTest::RunTest(const FString& Parameters)
{
	using S = EEnemyStateType;
	using P = EEnemyTransitionPriority;

	TestTrue(TEXT("Ordinary change"), UEnemyStateMachineComponent::IsTransitionAllowed(S::Patrol, S::Chase, P::ForcedCombat));
	TestTrue(TEXT("Strategy may change passive states"), UEnemyStateMachineComponent::IsTransitionAllowed(S::Idle, S::Investigate, P::Strategy));
	TestFalse(TEXT("Same state is a no-op"), UEnemyStateMachineComponent::IsTransitionAllowed(S::Chase, S::Chase, P::ForcedCombat));

	const UEnum* Priorities = StaticEnum<EEnemyTransitionPriority>();
	for (int32 Index = 0; Index < Priorities->NumEnums() - 1; ++Index)
	{
		const P Priority = static_cast<P>(Priorities->GetValueByIndex(Index));
		TestFalse(FString::Printf(TEXT("Dead stays Dead (P%d)"), Index),
			UEnemyStateMachineComponent::IsTransitionAllowed(S::Dead, S::Idle, Priority));
		TestEqual(FString::Printf(TEXT("Only Death enters Dead (P%d)"), Index),
			UEnemyStateMachineComponent::IsTransitionAllowed(S::Chase, S::Dead, Priority),
			Priority == P::Death);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyTransitionLogTest, "FPS.EnemyAI.Transition.LogRingBuffer", TransitionTestFlags)

bool FEnemyTransitionLogTest::RunTest(const FString& Parameters)
{
	FEnemyTransitionLog Log;
	TestEqual(TEXT("Empty"), Log.Num(), 0);
	TestNull(TEXT("Empty read"), Log.GetRecent(0));

	Log.Add(MakeRecord(EEnemyStateType::Chase, 1));
	Log.Add(MakeRecord(EEnemyStateType::Attack, 2));
	TestEqual(TEXT("Two records"), Log.Num(), 2);
	TestEqual(TEXT("Newest first"), Log.GetRecent(0)->PlanId, 2);
	TestEqual(TEXT("Then older"), Log.GetRecent(1)->PlanId, 1);
	TestNull(TEXT("Past the end"), Log.GetRecent(2));

	for (int32 Id = 3; Id <= 40; ++Id)
	{
		Log.Add(MakeRecord(EEnemyStateType::Patrol, Id));
	}
	TestEqual(TEXT("Capped at capacity"), Log.Num(), FEnemyTransitionLog::Capacity);
	TestEqual(TEXT("Newest after wrap"), Log.GetRecent(0)->PlanId, 40);
	TestEqual(TEXT("Oldest kept"), Log.GetRecent(FEnemyTransitionLog::Capacity - 1)->PlanId, 40 - FEnemyTransitionLog::Capacity + 1);

	Log.Reset();
	TestEqual(TEXT("Reset"), Log.Num(), 0);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyInitialStateTest, FTransitionTestBase, "FPS.EnemyAI.Transition.InitialStateEntered", TransitionTestFlags)

bool FEnemyInitialStateTest::RunTest(const FString& Parameters)
{
	FTransitionScope Scope;
	if (!TestNotNull(TEXT("Enemy"), Scope.StateMachine)) return false;

	// No patrol points: the Enemy starts in Idle and Idle's EnterState must run (B1).
	TestTrue(TEXT("Initial state"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Idle);
	TestTrue(TEXT("Initial state entered"), Scope.StateMachine->HasEnteredInitialState());
	TestTrue(TEXT("Idle timer started"), Scope.StateMachine->IsIdleTimerActive());

	const FEnemyTransitionRecord* First = Scope.StateMachine->GetTransitionLog().GetRecent(0);
	if (TestNotNull(TEXT("Initial record"), First))
	{
		TestTrue(TEXT("Initial reason"), First->Reason == EEnemyTransitionReason::Initial);
	}
	TestFalse(TEXT("Legacy mode by default"), Scope.StateMachine->IsStrategicModeActive());
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyDeadTerminalTest, FTransitionTestBase, "FPS.EnemyAI.Transition.DeadIsTerminal", TransitionTestFlags)

bool FEnemyDeadTerminalTest::RunTest(const FString& Parameters)
{
	FTransitionScope Scope;
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	if (!TestNotNull(TEXT("Enemy"), SM)) return false;

	TestFalse(TEXT("Dead needs the Death priority"),
		SM->RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Emergency));
	TestTrue(TEXT("Death enters Dead"),
		SM->RequestStateTransition(EEnemyStateType::Dead, EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death));
	TestTrue(TEXT("Now Dead"), SM->GetCurrentState() == EEnemyStateType::Dead);
	TestFalse(TEXT("Idle timer cleared on death"), SM->IsIdleTimerActive());

	TestFalse(TEXT("Chase after death"),
		SM->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat));
	TestFalse(TEXT("Flee after death"),
		SM->RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::DamageFlee, EEnemyTransitionPriority::Survival));
	TestTrue(TEXT("Still Dead"), SM->GetCurrentState() == EEnemyStateType::Dead);

	const FEnemyTransitionRecord* Last = SM->GetTransitionLog().GetRecent(0);
	if (TestNotNull(TEXT("Rejected record"), Last))
	{
		TestFalse(TEXT("Rejection is logged"), Last->bAccepted);
	}

	// Nothing pending may pull the Enemy out of Dead later.
	Scope.Tick(1.f);
	TestTrue(TEXT("Dead after ticking"), SM->GetCurrentState() == EEnemyStateType::Dead);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPatrolArrivalTest, "FPS.EnemyAI.Patrol.Arrival", TransitionTestFlags)

bool FEnemyPatrolArrivalTest::RunTest(const FString& Parameters)
{
	using SM = UEnemyStateMachineComponent;
	const FVector Goal(1000.f, 0.f, 10.f);
	TestTrue(TEXT("Standing on the point"), SM::HasReachedPatrolGoal(FVector(1000.f, 0.f, 0.f), Goal, 100.f));
	TestTrue(TEXT("Inside the radius on the floor"), SM::HasReachedPatrolGoal(FVector(905.f, 0.f, 2.f), Goal, 100.f));
	TestFalse(TEXT("Outside the radius"), SM::HasReachedPatrolGoal(FVector(890.f, 0.f, 2.f), Goal, 100.f));
	TestFalse(TEXT("Another floor"), SM::HasReachedPatrolGoal(FVector(1000.f, 0.f, 410.f), Goal, 100.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyMoveStopDistanceTest, "FPS.EnemyAI.Move.StopDistance", TransitionTestFlags)

bool FEnemyMoveStopDistanceTest::RunTest(const FString& Parameters)
{
	using SM = UEnemyStateMachineComponent;
	// A 45 cm capsule ends a 60 cm move up to 109.5 cm away, and a Search move (72 cm) up to 121.5 cm away.
	TestTrue(TEXT("Covers a strategic move"), SM::CalculateMoveStopDistance(60.f, 45.f) > 109.5f);
	TestTrue(TEXT("Covers a search move"), SM::CalculateMoveStopDistance(72.f, 45.f) > 121.5f);
	TestTrue(TEXT("Stays close to the goal"), SM::CalculateMoveStopDistance(60.f, 45.f) < 120.f);
	return true;
}

// The bare world has no NavMesh, so no hide location is ever reachable.
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyFleeWithoutCoverTest, FTransitionTestBase, "FPS.EnemyAI.Flee.EndsWithoutCover", TransitionTestFlags)

bool FEnemyFleeWithoutCoverTest::RunTest(const FString& Parameters)
{
	FTransitionScope Scope;
	UEnemyStateMachineComponent* SM = Scope.StateMachine;
	UHealthComponent* Health = Scope.Enemy ? Scope.Enemy->FindComponentByClass<UHealthComponent>() : nullptr;
	if (!TestNotNull(TEXT("State machine"), SM) || !TestNotNull(TEXT("Health"), Health)) { return false; }

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEnemyBase* Attacker = Scope.World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(),
		FTransform(FVector(600.f, 0.f, 100.f)), Params);
	Scope.Tick(0.1f);

	SM->NotifyDamageReceived(1000.f, Attacker);
	TestEqual(TEXT("Burst damage starts Flee"), SM->GetCurrentState(), EEnemyStateType::Flee);
	TestFalse(TEXT("Still alive"), Health->IsDead());

	Scope.Tick(0.5f);
	TestNotEqual(TEXT("Never stands in Flee without cover"), SM->GetCurrentState(), EEnemyStateType::Flee);

	SM->NotifyDamageReceived(1000.f, Attacker);
	TestNotEqual(TEXT("No new Flee during the cooldown"), SM->GetCurrentState(), EEnemyStateType::Flee);

	Scope.Tick(6.5f);
	SM->NotifyDamageReceived(1000.f, Attacker);
	TestEqual(TEXT("Flee is possible again after the cooldown"), SM->GetCurrentState(), EEnemyStateType::Flee);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyDeathPathTest, FTransitionTestBase, "FPS.EnemyAI.Death.SinglePath", TransitionTestFlags)

bool FEnemyDeathPathTest::RunTest(const FString& Parameters)
{
	FTransitionScope Scope;
	if (!TestNotNull(TEXT("Enemy"), Scope.StateMachine)) return false;

	// This world has no floor. In the air the body would fall first (FPS.EnemyAI.Traversal.Fall).
	Scope.Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	// Lethal damage through the Health component must run the whole Die() path (B2).
	UHealthComponent* Health = Scope.Enemy->GetHealthComponent();
	Health->ApplyDamage(Health->GetMaxHealth() + 1000.f);

	TestTrue(TEXT("Enemy dead"), Scope.Enemy->IsDead());
	TestTrue(TEXT("State Dead"), Scope.StateMachine->GetCurrentState() == EEnemyStateType::Dead);
	TestTrue(TEXT("Capsule collision off"), Scope.Enemy->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Life span set"), Scope.Enemy->GetLifeSpan() > 0.f);
	return true;
}

#endif
