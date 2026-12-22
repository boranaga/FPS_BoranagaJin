#include "Characters/Enemies/Cognition/EnemyBeliefMath.h"
#include "Characters/Enemies/Cognition/EnemyEvidence.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Tactics/EnemySearchZone.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace EnemyTacticalTests
{
	constexpr EAutomationTestFlags TacticalTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	using EnemyBeliefMath::FBelief;
	using EnemyBeliefMath::FAdjacency;

	class FTacticalTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	float Sum(const FBelief& Belief)
	{
		float Total = 0.f;
		for (const TPair<FName, float>& Pair : Belief) { Total += Pair.Value; }
		return Total;
	}

	/** A - B - C - D in a line. */
	FAdjacency LineGraph()
	{
		FAdjacency Graph;
		Graph.Add("A", { "B" });
		Graph.Add("B", { "A", "C" });
		Graph.Add("C", { "B", "D" });
		Graph.Add("D", { "C" });
		return Graph;
	}

	FEnemyTacticalNode MakeNode(FName Id, const FVector& Min, const FVector& Max, TArray<FName> Links)
	{
		FEnemyTacticalNode Node;
		Node.Id = Id;
		Node.Bounds = FBox(Min, Max);
		Node.Center = Node.Bounds.GetCenter();
		Node.Neighbors = MoveTemp(Links);
		return Node;
	}

	struct FTacticalScope
	{
		UWorld* World = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* StateMachine = nullptr;
		UEnemyMemoryComponent* Memory = nullptr;
		UEnemyTacticalSubsystem* Tactics = nullptr;

		explicit FTacticalScope(bool bStrategic = false)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Tactics = World->GetSubsystem<UEnemyTacticalSubsystem>();

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Enemy = World->SpawnActor<AEnemyBase>(AEnemyBase::StaticClass(),
				FTransform(FVector(500.f, 500.f, 100.f)), Params);
			StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
			Memory = Enemy ? Enemy->GetMemoryComponent() : nullptr;
			if (StateMachine) { StateMachine->bEnableStrategicAI = bStrategic; }
		}

		~FTacticalScope()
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

		/** Three 1000 cm rooms in a row: A - B - C. */
		void UseLineRooms() const
		{
			Tactics->SetGraphForTesting({
				MakeNode("A", FVector(0, 0, 0), FVector(1000, 1000, 400), { "B" }),
				MakeNode("B", FVector(1000, 0, 0), FVector(2000, 1000, 400), { "A", "C" }),
				MakeNode("C", FVector(2000, 0, 0), FVector(3000, 1000, 400), { "B" }),
			});
		}
	};
}

using namespace EnemyTacticalTests;

// -----------------------------------------------------------------------------
// Belief math (EnemyAI_Design.md 3.3)
// -----------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyBeliefSumTest, "FPS.EnemyAI.Belief.SumToOne", TacticalTestFlags)

bool FEnemyBeliefSumTest::RunTest(const FString& Parameters)
{
	const FAdjacency Graph = LineGraph();
	FBelief Belief;
	EnemyBeliefMath::InitializeAt(Belief, Graph, "B", 0.8f);
	TestEqual(TEXT("Init sums to 1"), Sum(Belief), 1.f, 1e-4f);
	TestEqual(TEXT("Last node keeps 0.8"), Belief["B"], 0.8f, 1e-4f);
	TestEqual(TEXT("Neighbors share the rest"), Belief["A"], 0.1f, 1e-4f);

	for (int32 Step = 0; Step < 50; ++Step)
	{
		EnemyBeliefMath::Predict(Belief, Graph, 1.f, 0.3f);
		TestEqual(TEXT("Predict keeps the total"), Sum(Belief), 1.f, 1e-4f);
	}
	TestTrue(TEXT("Spread reaches the far room"), Belief["D"] > 0.05f);

	TMap<FName, float> Likelihood;
	Likelihood.Add("C", 3.f);
	EnemyBeliefMath::Update(Belief, Likelihood);
	TestEqual(TEXT("Update sums to 1"), Sum(Belief), 1.f, 1e-4f);

	FBelief Prior;
	EnemyBeliefMath::MakeUniform(Prior, Graph);
	EnemyBeliefMath::MixWithPrior(Belief, Prior, 0.1f);
	TestEqual(TEXT("Mix sums to 1"), Sum(Belief), 1.f, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyBeliefFallbackTest, "FPS.EnemyAI.Belief.AllZeroFallback", TacticalTestFlags)

bool FEnemyBeliefFallbackTest::RunTest(const FString& Parameters)
{
	FBelief Belief;
	EnemyBeliefMath::InitializeAt(Belief, LineGraph(), "A", 1.f);

	TMap<FName, float> Nothing;
	Nothing.Add("A", 0.f);
	const bool bExplained = EnemyBeliefMath::Update(Belief, Nothing);

	// Evidence that rules out every room means the model is wrong: fall back to uniform.
	TestFalse(TEXT("Reported as a fallback"), bExplained);
	for (const TPair<FName, float>& Pair : Belief)
	{
		TestEqual(*FString::Printf(TEXT("Uniform %s"), *Pair.Key.ToString()), Pair.Value, 0.25f, 1e-4f);
	}

	FBelief Empty;
	TestFalse(TEXT("Empty belief"), EnemyBeliefMath::Normalize(Empty));
	TestTrue(TEXT("No most likely"), EnemyBeliefMath::GetMostLikely(Empty).IsNone());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyBeliefClearedRoomTest, "FPS.EnemyAI.Belief.ClearedRoomExample", TacticalTestFlags)

bool FEnemyBeliefClearedRoomTest::RunTest(const FString& Parameters)
{
	// The worked example of the design document: B searched, likelihood 0.2.
	FBelief Belief;
	Belief.Add("A", 0.10f);
	Belief.Add("B", 0.55f);
	Belief.Add("C", 0.25f);
	Belief.Add("D", 0.10f);

	TMap<FName, float> Likelihood;
	Likelihood.Add("B", 0.2f);
	TestTrue(TEXT("Explained"), EnemyBeliefMath::Update(Belief, Likelihood));

	TestEqual(TEXT("A"), Belief["A"], 0.179f, 1e-3f);
	TestEqual(TEXT("B"), Belief["B"], 0.196f, 1e-3f);
	TestEqual(TEXT("C"), Belief["C"], 0.446f, 1e-3f);
	TestEqual(TEXT("D"), Belief["D"], 0.179f, 1e-3f);
	TestTrue(TEXT("C is now the best guess"), EnemyBeliefMath::GetMostLikely(Belief) == FName("C"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyBeliefNoNaNTest, "FPS.EnemyAI.Belief.NoNaN", TacticalTestFlags)

bool FEnemyBeliefNoNaNTest::RunTest(const FString& Parameters)
{
	FBelief Belief;
	Belief.Add("A", NAN);
	Belief.Add("B", -1.f);
	Belief.Add("C", INFINITY);
	EnemyBeliefMath::Normalize(Belief);

	TMap<FName, float> Likelihood;
	Likelihood.Add("A", NAN);
	Likelihood.Add("B", -5.f);
	EnemyBeliefMath::Update(Belief, Likelihood);
	EnemyBeliefMath::Predict(Belief, LineGraph(), 1000.f, 1000.f);

	for (const TPair<FName, float>& Pair : Belief)
	{
		TestTrue(*FString::Printf(TEXT("%s finite"), *Pair.Key.ToString()), FMath::IsFinite(Pair.Value));
		TestTrue(*FString::Printf(TEXT("%s non-negative"), *Pair.Key.ToString()), Pair.Value >= 0.f);
	}
	TestEqual(TEXT("Still a distribution"), Sum(Belief), 1.f, 1e-4f);
	return true;
}

// -----------------------------------------------------------------------------
// Room graph, reservations and memory belief (world tests)
// -----------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyRoomGraphTest, FTacticalTestBase, "FPS.EnemyAI.Tactics.RoomGraph", TacticalTestFlags)

bool FEnemyRoomGraphTest::RunTest(const FString& Parameters)
{
	FTacticalScope Scope;
	if (!TestNotNull(TEXT("Tactics subsystem"), Scope.Tactics)) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector Extent(500.f, 500.f, 200.f);

	// Two touching zones and one far away.
	AEnemySearchZone* Left = Scope.World->SpawnActor<AEnemySearchZone>(AEnemySearchZone::StaticClass(), FTransform(FVector(0, 0, 200)), Params);
	AEnemySearchZone* Right = Scope.World->SpawnActor<AEnemySearchZone>(AEnemySearchZone::StaticClass(), FTransform(FVector(1000, 0, 200)), Params);
	AEnemySearchZone* Far = Scope.World->SpawnActor<AEnemySearchZone>(AEnemySearchZone::StaticClass(), FTransform(FVector(5000, 0, 200)), Params);
	if (!TestNotNull(TEXT("Zones"), Left) || !Right || !Far) return false;
	for (AEnemySearchZone* Zone : { Left, Right, Far })
	{
		Zone->GetZoneBounds()->SetBoxExtent(Extent);
	}

	Scope.Tactics->RebuildGraph();
	TestEqual(TEXT("Three nodes"), Scope.Tactics->GetNodes().Num(), 3);
	TestEqual(TEXT("One link"), Scope.Tactics->GetEdgeCount(), 1);

	const TArray<FName>* LeftNeighbors = Scope.Tactics->GetNeighbors(Left->GetFName());
	TestTrue(TEXT("Left links Right"), LeftNeighbors && LeftNeighbors->Contains(Right->GetFName()));
	const TArray<FName>* FarNeighbors = Scope.Tactics->GetNeighbors(Far->GetFName());
	TestTrue(TEXT("Far is alone"), FarNeighbors && FarNeighbors->IsEmpty());

	TestTrue(TEXT("Point in Left"), Scope.Tactics->FindNodeAt(FVector(-100, 0, 200)) == Left->GetFName());
	TestTrue(TEXT("Point in Far"), Scope.Tactics->FindNodeAt(FVector(5100, 0, 200)) == Far->GetFName());
	TestTrue(TEXT("Point nowhere"), Scope.Tactics->FindNodeAt(FVector(3000, 0, 200)).IsNone());

	FEnemyTacticalPortal Portal;
	TestTrue(TEXT("Portal exists"), Scope.Tactics->GetPortal(Left->GetFName(), Right->GetFName(), Portal));
	TestEqual(TEXT("Portal on the shared face"), Portal.Location.X, 500.0, 60.0);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyReservationTest, FTacticalTestBase, "FPS.EnemyAI.Tactics.Reservation", TacticalTestFlags)

bool FEnemyReservationTest::RunTest(const FString& Parameters)
{
	FTacticalScope Scope;
	if (!TestNotNull(TEXT("Tactics subsystem"), Scope.Tactics)) return false;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEnemyTacticalPoint* Point = Scope.World->SpawnActor<AEnemyTacticalPoint>(AEnemyTacticalPoint::StaticClass(), FTransform(FVector(0, 0, 100)), Params);
	AActor* OwnerA = Scope.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	AActor* OwnerB = Scope.World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
	if (!TestNotNull(TEXT("Point"), Point) || !OwnerA || !OwnerB) return false;

	TArray<AEnemyTacticalPoint*> Found;
	Scope.Tactics->FindTacticalPoints(NAME_None, EEnemyTacticalPointType::Search, Found);
	TestEqual(TEXT("Point registered"), Found.Num(), 1);

	TestTrue(TEXT("A reserves"), Scope.Tactics->TryReserve(Point, OwnerA, 1, 2.f));
	TestTrue(TEXT("A again"), Scope.Tactics->TryReserve(Point, OwnerA, 1, 2.f));
	TestFalse(TEXT("B blocked"), Scope.Tactics->TryReserve(Point, OwnerB, 2, 2.f));
	TestTrue(TEXT("Reserved for B"), Scope.Tactics->IsReservedByOther(Point, OwnerB));

	// Reservations expire on their own, so a dead or stuck owner cannot hold a point.
	Scope.Tick(2.2f);
	TestTrue(TEXT("B after expiry"), Scope.Tactics->TryReserve(Point, OwnerB, 2, 5.f));

	Scope.Tactics->Release(Point, OwnerA);
	TestTrue(TEXT("Release by non-owner ignored"), Scope.Tactics->IsReservedByOther(Point, OwnerA));
	Scope.Tactics->ReleaseAll(OwnerB);
	TestTrue(TEXT("A after release"), Scope.Tactics->TryReserve(Point, OwnerA, 3, 5.f));
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyMemoryBeliefTest, FTacticalTestBase, "FPS.EnemyAI.Belief.MemoryUpdates", TacticalTestFlags)

bool FEnemyMemoryBeliefTest::RunTest(const FString& Parameters)
{
	FTacticalScope Scope;
	if (!TestNotNull(TEXT("Memory"), Scope.Memory) || !Scope.Tactics) return false;
	Scope.UseLineRooms();

	// Player lost in room A: 0.8 there, 0.2 to its only neighbor B.
	Scope.Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::SightLost, FVector(500, 500, 100), 1.f, 50.f));
	const TMap<FName, float>& Belief = Scope.Memory->GetRoomBelief();
	TestEqual(TEXT("A after loss"), Belief.FindRef("A"), 0.8f, 1e-3f);
	TestEqual(TEXT("B after loss"), Belief.FindRef("B"), 0.2f, 1e-3f);
	TestEqual(TEXT("C after loss"), Belief.FindRef("C"), 0.f, 1e-3f);
	TestEqual(TEXT("Full confidence"), Scope.Memory->GetLocationConfidence(), 1.f, 1e-3f);

	// A searched with full confidence: 0.16 / 0.36.
	Scope.Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::ClearSearch, FVector(500, 500, 100), 1.f, 400.f));
	TestEqual(TEXT("A after search"), Belief.FindRef("A"), 0.444f, 1e-3f);
	TestEqual(TEXT("B after search"), Belief.FindRef("B"), 0.556f, 1e-3f);

	// A noise in C, a room the belief had ruled out, still pulls the belief there.
	Scope.Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::Hearing, FVector(2500, 500, 100), 0.8f, 300.f));
	TestTrue(TEXT("C reachable after the noise"), Belief.FindRef("C") > 0.25f);
	TestTrue(TEXT("C above A"), Belief.FindRef("C") > Belief.FindRef("A"));
	TestEqual(TEXT("Sums to 1 after the noise"), Sum(Belief), 1.f, 1e-3f);

	Scope.Memory->AdvanceBelief(1.f);
	TestEqual(TEXT("Still sums to 1"), Sum(Belief), 1.f, 1e-3f);

	// With no new evidence the lead goes cold and is dropped.
	for (int32 Step = 0; Step < 200 && !Belief.IsEmpty(); ++Step)
	{
		Scope.Memory->AdvanceBelief(1.f);
	}
	TestTrue(TEXT("Cold lead dropped"), Belief.IsEmpty());
	return true;
}

// -----------------------------------------------------------------------------
// Search state
// -----------------------------------------------------------------------------

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyLegacyNeverSearchesTest, FTacticalTestBase, "FPS.EnemyAI.Search.LegacyNeverSearches", TacticalTestFlags)

bool FEnemyLegacyNeverSearchesTest::RunTest(const FString& Parameters)
{
	FTacticalScope Scope(false);
	if (!TestNotNull(TEXT("Enemy"), Scope.StateMachine)) return false;
	Scope.UseLineRooms();
	Scope.Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::SightLost, FVector(500, 500, 100), 1.f, 50.f));

	TestFalse(TEXT("Legacy rejects Search"), Scope.StateMachine->RequestStateTransition(
		EEnemyStateType::Search, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Strategy));
	Scope.Tick(1.f);
	TestTrue(TEXT("Never in Search"), Scope.StateMachine->GetCurrentState() != EEnemyStateType::Search);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemySearchEndsTest, FTacticalTestBase, "FPS.EnemyAI.Search.EndsWithoutNavMesh", TacticalTestFlags)

bool FEnemySearchEndsTest::RunTest(const FString& Parameters)
{
	FTacticalScope Scope(true);
	if (!TestNotNull(TEXT("Enemy"), Scope.StateMachine)) return false;
	Scope.UseLineRooms();
	Scope.Memory->AddEvidence(FEnemyEvidence::At(EEnemyEvidenceKind::SightLost, FVector(500, 500, 100), 1.f, 50.f));

	TestTrue(TEXT("Strategic mode on"), Scope.StateMachine->IsStrategicModeActive());
	TestTrue(TEXT("Search accepted"), Scope.StateMachine->RequestStateTransition(
		EEnemyStateType::Search, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Strategy));

	// No NavMesh here, so no point can be reached: the search must give up, not hang.
	Scope.Tick(1.f);
	TestTrue(TEXT("Left Search"), Scope.StateMachine->GetCurrentState() != EEnemyStateType::Search);
	TestTrue(TEXT("Back to a passive state"),
		Scope.StateMachine->GetCurrentState() == EEnemyStateType::Idle ||
		Scope.StateMachine->GetCurrentState() == EEnemyStateType::Patrol);

	// The repeat cooldown stops an immediate re-entry loop.
	Scope.Tick(1.f);
	int32 SearchEntries = 0;
	const FEnemyTransitionLog& Log = Scope.StateMachine->GetTransitionLog();
	for (int32 Index = 0; Index < Log.Num(); ++Index)
	{
		const FEnemyTransitionRecord* Record = Log.GetRecent(Index);
		if (Record && Record->bAccepted && Record->To == EEnemyStateType::Search) { ++SearchEntries; }
	}
	TestEqual(TEXT("Entered Search once"), SearchEntries, 1);
	return true;
}

#endif
