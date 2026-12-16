#include "Objects/CCTVMonitor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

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
