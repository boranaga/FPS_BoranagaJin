// FPS.EnemyAI.ContainerNoise: hears the player open and close containers and lockers (Docs/EnemyAI_Design.md 12.41).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Objects/DestructibleContainer.h"
#include "TimerManager.h"

namespace EnemyContainerNoiseTests
{
	using namespace ThrowableTests;

	/** A container at X = 600. The player stands in front of it at X = 490, the Enemy farther away on the same side. */
	struct FNoisyContainer
	{
		const FScope Scope;
		ADestructibleContainer* Container = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		APlayerController* Controller = nullptr;

		FNoisyContainer(const TCHAR* Class, float Yaw, float EnemyDistance)
			: Scope(FVector(490.f, 0.f, 0.f))
		{
			Scope.World->CreateAISystem();
			Container = Scope.Spawn<ADestructibleContainer>(LoadClass<ADestructibleContainer>(nullptr, Class), FTransform(FRotator(0.f, Yaw, 0.f), FVector(600.f, 0.f, FloorZ)));
			Controller = Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity);
			Controller->Possess(Scope.Player);
			BuildNavigation(Scope);
			UNavigationSystemV1::UpdateActorAndComponentsInNavOctree(*Container);
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")),
				FTransform(FRotator(0.f, 180.f, 0.f), FVector(490.f - EnemyDistance, 0.f, 25.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			State = Enemy->GetStateMachineComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			TickWithNavigation(Scope, 0.5f, [] {});
			// There is no real sight in the test world.
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
		}

		bool Investigates() const { return State->GetCurrentState() == EEnemyStateType::Investigate; }
		void Wait(float Seconds) const { TickWithNavigation(Scope, Seconds, [] {}); }

		/** Like the interaction key. An open container only reacts to a look at its lid. */
		bool Use() const
		{
			const UStaticMeshComponent* Lid = Cast<UStaticMeshComponent>(CastFieldChecked<FObjectPropertyBase>(Container->GetClass()->FindPropertyByName(TEXT("LidMesh")))->GetObjectPropertyValue_InContainer(Container));
			FMinimalViewInfo View;
			View.Location = Scope.Player->GetActorLocation() + FVector(0.f, 0.f, 60.f);
			View.Rotation = (Lid->Bounds.Origin - View.Location).Rotation();
			FCameraCacheEntry* Cache = FindFProperty<FStructProperty>(APlayerCameraManager::StaticClass(), TEXT("CameraCachePrivate"))->ContainerPtrToValuePtr<FCameraCacheEntry>(Controller->PlayerCameraManager);
			Cache->POV = View;
			Cache->TimeStamp = 1.f; // 0 counts as never updated.
			const bool bWasOpen = Container->IsLidOpen();
			IInteractableInterface::Execute_Interact(Container, Scope.Player);
			return Container->IsLidOpen() != bWasOpen;
		}
	};
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FEnemyContainerNoiseTest, ThrowableTests::FTestBase, "FPS.EnemyAI.ContainerNoise",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FEnemyContainerNoiseTest::RunTest(const FString& Parameters)
{
	using namespace EnemyContainerNoiseTests;
	const struct { const TCHAR* Name; const TCHAR* Class; float Yaw; } Kinds[] =
	{
		{ TEXT("Box"), TEXT("/Game/BORANAGA/Objects/Container/BP_DestructibleContainer.BP_DestructibleContainer_C"), 180.f },
		{ TEXT("Locker"), TEXT("/Game/Fab/Furniture/BP_SteelLocker.BP_SteelLocker_C"), 90.f }
	};
	for (const auto& Kind : Kinds)
	{
		const auto Name = [&](const TCHAR* What) { return FString::Printf(TEXT("%s: %s"), Kind.Name, What); };
		{
			const FNoisyContainer Test(Kind.Class, Kind.Yaw, 700.f);
			Test.Container->SetLidOpen(true);
			Test.Wait(1.f);
			Test.Container->SetLidOpen(false);
			Test.Wait(1.f);
			TestFalse(Name(TEXT("No clue without a character")), Test.Investigates());

			const FVector Feet = Test.Scope.Player->GetNavAgentLocation();
			TestTrue(Name(TEXT("Opens")), Test.Use() && Test.Container->IsLidOpen());
			Test.Wait(0.3f);
			if (!TestTrue(Name(TEXT("Opening is heard at 7 m")), Test.Investigates())) { continue; }
			Test.Scope.Player->SetActorLocation(FVector(-4500.f, 4500.f, 0.f));
			double Nearest = BIG_NUMBER;
			for (float Time = 0.f; Time < 12.f && Nearest > 150.0; Time += 0.1f)
			{
				Test.Wait(0.1f);
				Nearest = FMath::Min(Nearest, FVector::Dist2D(Test.Enemy->GetActorLocation(), Feet));
			}
			TestTrue(Name(*FString::Printf(TEXT("Comes to look (%.0f cm)"), Nearest)), Nearest <= 150.0);
		}
		{
			const FNoisyContainer Test(Kind.Class, Kind.Yaw, 880.f);
			TestTrue(Name(TEXT("Opens again")), Test.Use() && Test.Container->IsLidOpen());
			Test.Wait(1.f);
			TestFalse(Name(TEXT("Opening is not heard at 8.8 m")), Test.Investigates());
			TestTrue(Name(TEXT("Closes")), Test.Use() && !Test.Container->IsLidOpen());
			Test.Wait(0.3f);
			TestTrue(Name(TEXT("Closing is")), Test.Investigates());
		}
		{
			const FNoisyContainer Test(Kind.Class, Kind.Yaw, 1050.f);
			Test.Use();
			Test.Wait(1.f);
			Test.Use();
			Test.Wait(0.5f);
			TestFalse(Name(TEXT("Nothing is heard at 10.5 m")), Test.Investigates());
		}
	}
	return true;
}

#endif
