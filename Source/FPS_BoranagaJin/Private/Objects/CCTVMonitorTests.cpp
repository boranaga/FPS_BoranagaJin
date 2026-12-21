#include "Objects/CCTVMonitor.h"
#include "Objects/CCTVMonitorSchedulerSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCCTVMonitorSchedulerTest, "FPS.CCTV.MonitorScheduler",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCCTVMonitorSchedulerTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	auto* Scheduler = World->GetSubsystem<UCCTVMonitorSchedulerSubsystem>();
	auto* A = World->SpawnActor<ACCTVMonitor>();
	auto* B = World->SpawnActor<ACCTVMonitor>();
	if (TestNotNull(TEXT("Scheduler"), Scheduler) && TestNotNull(TEXT("A"), A) && TestNotNull(TEXT("B"), B))
	{
		// Visible screens without a signal need a refresh to turn off. Select without rendering.
		Scheduler->RegisterMonitor(*A, 1.0);
		Scheduler->RegisterMonitor(*B, 1.0);
		Scheduler->RegisterMonitor(*A, 1.0);
		TestEqual(TEXT("Unique registrations"), Scheduler->Schedules.Num(), 2);
		TestTrue(TEXT("First screen"), Scheduler->TakeNext(0, 1) == A);
		TestNull(TEXT("Stagger initial refresh"), Scheduler->TakeNext(0.25, 2));
		TestTrue(TEXT("Second screen"), Scheduler->TakeNext(0.5, 3) == B);
		TestTrue(TEXT("Oldest after hitch"), Scheduler->TakeNext(10, 4) == A);
		TestNull(TEXT("One per frame"), Scheduler->TakeNext(10, 4));
		TestTrue(TEXT("Deferred screen"), Scheduler->TakeNext(10.1, 5) == B);
		TestNull(TEXT("No catch-up"), Scheduler->TakeNext(10.2, 6));
		CastChecked<UStaticMeshComponent>(A->GetDefaultSubobjectByName(TEXT("Screen")))->SetVisibility(false);
		TestTrue(TEXT("Skip inactive screen"), Scheduler->TakeNext(12, 7) == B);
		Scheduler->UnregisterMonitor(*B);
		A->Destroy();
		TestNull(TEXT("Discard invalid monitor"), Scheduler->TakeNext(14, 8));
		TestTrue(TEXT("Empty registry"), Scheduler->Schedules.IsEmpty());
	}
	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCCTVMonitorLayoutTest, "FPS.CCTV.MonitorLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCCTVMonitorLayoutTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

	for (const FVector& Scale : { FVector(1.0), FVector(2.0), FVector(2.5, 2.25, 1.0) })
	{
		const FTransform Transform(FRotator::ZeroRotator, FVector::ZeroVector, Scale);
		ACCTVMonitor* Monitor = World->SpawnActor<ACCTVMonitor>(ACCTVMonitor::StaticClass(), Transform);
		if (!TestNotNull(TEXT("Monitor"), Monitor))
		{
			break;
		}
		const auto GetSize = [Monitor](const TCHAR* Name)
		{
			return CastChecked<UStaticMeshComponent>(Monitor->GetDefaultSubobjectByName(Name))->Bounds.BoxExtent * 2.0;
		};
		const FVector Screen = GetSize(TEXT("Screen"));
		const FVector Body = GetSize(TEXT("IntactMesh"));
		const FString Label = Scale.ToString();
		TestNearlyEqual(*(Label + TEXT(" screen width")), Screen.Y, 80.0 * Scale.Y, 0.1);
		TestNearlyEqual(*(Label + TEXT(" screen height")), Screen.Z, 45.0 * Scale.Z, 0.1);
		TestNearlyEqual(*(Label + TEXT(" body width")), Body.Y, 84.0 * Scale.Y, 0.1);
		TestNearlyEqual(*(Label + TEXT(" body height")), Body.Z, 49.0 * Scale.Z, 0.1);
		Monitor->Destroy();
	}

	GEngine->DestroyWorldContext(World);
	World->DestroyWorld(false);
	return true;
}

#endif
