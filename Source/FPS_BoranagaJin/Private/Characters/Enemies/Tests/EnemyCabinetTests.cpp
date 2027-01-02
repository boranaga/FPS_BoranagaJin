// FPS.EnemyAI.Cabinet.*: suspects a cabinet, opens it, attacks or pulls the player out (Docs/EnemyAI_Design.md 12.40).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/BloodStainActor.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Objects/DestructibleCabinet.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"

#define CABINET_AI_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Cabinet." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace EnemyCabinetTests
{
	using namespace ThrowableTests;

	/** The cabinet of the game at X = 600. Its door faces the Enemy, which comes from -X. */
	struct FHideout
	{
		const FScope Scope;
		ADestructibleCabinet* Cabinet = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		FEnemyCabinetSettings* Settings = nullptr;
		APlayerController* Controller = nullptr;

		explicit FHideout(bool bPlayerInside, const FVector& EnemyLocation = FVector(0.f, 0.f, 25.f), bool bStrategic = false)
			: Scope(FVector(-4500.f, 4500.f, 0.f))
		{
			Scope.World->CreateAISystem();
			Cabinet = Scope.Spawn<ADestructibleCabinet>(LoadClass<ADestructibleCabinet>(nullptr, TEXT("/Game/BORANAGA/Objects/Cabinet/BP_DestructibleCabinet.BP_DestructibleCabinet_C")),
				FTransform(FRotator(0.f, 180.f, 0.f), FVector(600.f, 0.f, FloorZ)));
			Controller = Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity);
			Controller->SetAsLocalPlayerController(); // The player only breathes for a local one.
			Controller->Possess(Scope.Player);
			BuildNavigation(Scope);
			UNavigationSystemV1::UpdateActorAndComponentsInNavOctree(*Cabinet);
			if (bPlayerInside) { PutInside(); }
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, 180.f, 0.f), EnemyLocation));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			State = Enemy->GetStateMachineComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = bStrategic;
			Settings = FindFProperty<FStructProperty>(State->GetClass(), TEXT("Cabinet"))->ContainerPtrToValuePtr<FEnemyCabinetSettings>(State);
			TickWithNavigation(Scope, 1.f, [] {});
			// There is no real sight in the test world: its controller would lose the player between two frames.
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
		}

		void PutInside() const
		{
			Scope.Player->SetActorLocation(Cabinet->GetInsideLocation() + FVector(0.f, 0.f, 95.f));
			Controller->SetControlRotation(FRotator(0.f, 180.f, 0.f));
		}

		bool Searches() const { return State->GetCurrentState() == EEnemyStateType::CabinetSearch; }
		bool IsHeld() const { return Scope.Player->GetPlayerMovementComponent()->IsScriptedMovementDriver(Enemy); }
		float Health() const { return Scope.Player->GetHealthComponent()->GetCurrentHealth(); }

		/** Until Done, or the time is over. */
		bool RunUntil(float Seconds, TFunctionRef<bool()> Done) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.05f)
			{
				TickWithNavigation(Scope, 0.04f, [] {});
				if (Done()) { return true; }
			}
			return false;
		}

		void Breathe(const FVector& Location, float Range = 400.f) const { UAISense_Hearing::ReportNoiseEvent(Scope.World, Location, 1.f, Scope.Player, Range, TEXT("Breath")); }

		ABloodStainActor* Bleed(const FVector& Location, int32 Index) const
		{
			ABloodStainActor* Stain = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<ABloodStainActor>(ABloodStainActor::StaticClass(), Location, FRotator::ZeroRotator);
			if (Stain) { Stain->InitializeBloodStain(Scope.Player, Index, FVector::UpVector); }
			return Stain;
		}
	};
}

CABINET_AI_TEST(FEnemyCabinetPullTest, "PullOut")
bool FEnemyCabinetPullTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	const FHideout Test(true, FVector(300.f, 0.f, 25.f));
	Test.Settings->PullChance = 1.f;
	if (!TestTrue(TEXT("The player is inside"), Test.Cabinet->IsActorInside(Test.Scope.Player))) { return false; }
	TestFalse(TEXT("Knows nothing"), Test.Searches());
	Test.Breathe(Test.Scope.Player->GetActorLocation());
	if (!TestTrue(TEXT("Hears the player in the cabinet"), Test.RunUntil(0.5f, [&] { return Test.Searches(); }))) { return false; }

	float Time = 0.f, StillSince = -1.f, OpenAt = -1.f, HeldAt = -1.f, FreeAt = -1.f, HurtAt = -1.f, FaceError = 180.f, Gap = BIG_NUMBER, Hand = BIG_NUMBER, Grip = BIG_NUMBER;
	const float Health = Test.Health();
	FVector FreePlace = FVector::ZeroVector;
	bool bLocked = false;
	const bool bHurt = Test.RunUntil(14.f, [&]
	{
		Time += 0.05f;
		if (Test.Enemy->GetVelocity().Size2D() > 5.f) { StillSince = Time; }
		if (OpenAt < 0.f && Test.Cabinet->IsDoorOpen())
		{
			OpenAt = Time;
			AddInfo(FString::Printf(TEXT("opens at %.2f, stood still since %.2f"), OpenAt, StillSince));
			TestTrue(TEXT("Waits about a second before it opens"), Time - StillSince >= 0.9f);
		}
		FVector Left, Right;
		bool bLeft, bRight;
		if (Test.State->GetCabinetHands(Left, Right, bLeft, bRight))
		{
			// The wrist is 12 cm away from what the palm touches.
			float& Nearest = Test.IsHeld() ? Grip : Hand;
			if (bLeft) { Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Test.Enemy->GetMesh()->GetSocketLocation(TEXT("hand_l")), Left))); }
			if (bRight) { Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Test.Enemy->GetMesh()->GetSocketLocation(TEXT("hand_r")), Right))); }
		}
		if (Test.IsHeld())
		{
			if (HeldAt < 0.f) { HeldAt = Time; }
			bLocked |= Test.Controller->IsLookInputIgnored();
			Gap = FMath::Min(Gap, static_cast<float>(FVector::Dist2D(Test.Enemy->GetActorLocation(), Test.Scope.Player->GetActorLocation())));
			FaceError = FMath::Abs(FMath::FindDeltaAngleDegrees(Test.Controller->GetControlRotation().Yaw, (Test.Enemy->GetActorLocation() - Test.Scope.Player->GetActorLocation()).Rotation().Yaw));
			TestEqual(TEXT("No damage while it is held"), Test.Health(), Health);
		}
		else if (HeldAt > 0.f && FreeAt < 0.f) { FreeAt = Time; FreePlace = Test.Scope.Player->GetActorLocation(); }
		if (Test.Health() < Health) { HurtAt = Time; }
		return HurtAt > 0.f;
	});
	AddInfo(FString::Printf(TEXT("held %.2f, free %.2f at %s, hurt %.2f, gap %.0f, face %.0f deg, hand %.0f cm from the handle, %.0f cm from the player, state %s"), HeldAt, FreeAt, *FreePlace.ToCompactString(), HurtAt, Gap, FaceError, Hand, Grip, *StateName(Test.Enemy)));
	TestTrue(TEXT("Took hold"), HeldAt > 0.f);
	TestTrue(TEXT("Let go after about a second"), FreeAt > HeldAt && FreeAt - HeldAt <= 1.7f);
	TestTrue(TEXT("Outside"), !Test.Cabinet->IsActorInside(Test.Scope.Player) && FreePlace.X < 540.f);
	TestTrue(TEXT("The view was held and given back"), bLocked && !Test.Controller->IsLookInputIgnored());
	TestTrue(TEXT("Looks at its face"), FaceError < 12.f);
	TestTrue(TEXT("Hands on the door and on the player"), Hand < 20.f && Grip < 25.f);
	TestTrue(TEXT("Not through each other"), Gap >= 70.f);
	TestTrue(TEXT("A moment to react, then the attack"), bHurt && HurtAt - FreeAt >= 0.5f);
	TestFalse(TEXT("Items are free again"), Test.Scope.Player->GetPlayerMovementComponent()->IsGameplayActionBlocked());
	return true;
}

CABINET_AI_TEST(FEnemyCabinetStrikeTest, "AttackInside")
bool FEnemyCabinetStrikeTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	const FHideout Test(true, FVector(300.f, 0.f, 25.f));
	Test.Settings->PullChance = 0.f;
	const float Health = Test.Health();
	Test.Breathe(Test.Scope.Player->GetActorLocation());
	bool bHeld = false;
	TestTrue(TEXT("Strikes"), Test.RunUntil(12.f, [&] { bHeld |= Test.IsHeld(); return Test.Health() < Health; }));
	TestFalse(TEXT("Without pulling"), bHeld);
	TestTrue(TEXT("While the player is still inside"), Test.Cabinet->IsActorInside(Test.Scope.Player) && Test.Cabinet->IsDoorOpen());
	return true;
}

CABINET_AI_TEST(FEnemyCabinetEmptyTest, "Empty")
bool FEnemyCabinetEmptyTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	const FHideout Test(false);
	Test.Settings->SearchChance = 1.f;
	const FVector Inside = Test.Cabinet->GetInsideLocation() + FVector(0.f, 0.f, 95.f);
	if (!TestTrue(TEXT("A noise"), Test.State->NotifyCabinetNoise(Inside, false))) { return false; }
	TestTrue(TEXT("Opens it"), Test.RunUntil(12.f, [&] { return Test.Cabinet->IsDoorOpen(); }));
	TestTrue(TEXT("Goes away"), Test.RunUntil(5.f, [&] { return !Test.Searches(); }));
	TestTrue(TEXT("Leaves the door open"), Test.Cabinet->IsDoorOpen() && !Test.Cabinet->IsDoorMoving());
	Test.Settings->DoorSoundChance = 0.f;
	Test.Cabinet->SetDoorOpenBy(false, Test.Scope.Player);
	TickWithNavigation(Test.Scope, 2.f, [] {});
	// A place it searches next to the cabinet.
	Test.State->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
	Test.State->RememberHeardClue(FVector(450.f, 0.f, FloorZ), 1.f);
	Test.State->RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
	TestFalse(TEXT("Does not look again"), Test.RunUntil(8.f, [&] { return Test.Searches(); }));
	TestTrue(TEXT("Unless something is heard"), Test.State->NotifyCabinetNoise(Inside, false));
	return true;
}

CABINET_AI_TEST(FEnemyCabinetClueTest, "Clues")
bool FEnemyCabinetClueTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	for (const bool bStrategic : { false, true })
	{
		const TCHAR* Mode = bStrategic ? TEXT("strategic") : TEXT("basic");
		const auto Name = [&](const TCHAR* What) { return FString::Printf(TEXT("%s (%s)"), What, Mode); };
		for (const float Chance : { 1.f, 0.f })
		{
			const TCHAR* Luck = Chance > 0.f ? TEXT("goes there") : TEXT("leaves it");
			{
				// The trail leads to the door. The last drops are behind it.
				const FHideout Test(true, FVector(0.f, 0.f, 25.f), bStrategic);
				Test.Settings->BloodChance = Chance;
				int32 Index = 0;
				for (float X = 100.f; X <= 680.f; X += 100.f) { Test.Bleed(FVector(X, 0.f, FloorZ), Index++); }
				TestEqual(Name(*FString::Printf(TEXT("Blood: %s"), Luck)), Test.RunUntil(Chance > 0.f ? 25.f : 12.f, [&] { return Test.Searches(); }), Chance > 0.f);
			}
			{
				// Chased, and gone near the cabinet.
				const FHideout Test(false, FVector(0.f, 0.f, 25.f), bStrategic);
				Test.Settings->LostSightChance = Chance;
				Test.Settings->SearchChance = 0.f;
				Test.Scope.Player->SetActorLocation(FVector(420.f, 250.f, 0.f));
				Test.State->SetTarget(Test.Scope.Player);
				Test.State->OnTargetFound();
				Test.State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
				TickWithNavigation(Test.Scope, 0.1f, [] {});
				Test.PutInside();
				Test.State->OnTargetMissed();
				TestEqual(Name(*FString::Printf(TEXT("Lost sight: %s"), Luck)), Test.RunUntil(Chance > 0.f ? 12.f : 7.f, [&] { return Test.Searches(); }), Chance > 0.f);
			}
			{
				const FHideout Test(false, FVector(0.f, 0.f, 25.f), bStrategic);
				Test.Settings->DoorSoundChance = Chance;
				Test.Settings->SearchChance = 0.f;
				UAISense_Hearing::ReportNoiseEvent(Test.Scope.World, Test.Cabinet->GetActorLocation(), 1.f, Test.Scope.Player, 1500.f, TEXT("Door"));
				TestEqual(Name(*FString::Printf(TEXT("Door sound: %s"), Luck)), Test.RunUntil(0.6f, [&] { return Test.Searches(); }), Chance > 0.f);
			}
			{
				const FHideout Test(false, FVector(0.f, 0.f, 25.f), bStrategic);
				Test.Settings->SearchChance = Chance;
				UAISense_Hearing::ReportNoiseEvent(Test.Scope.World, FVector(350.f, 200.f, FloorZ), 1.f, Test.Scope.Player, 1500.f, NAME_None);
				TestEqual(Name(*FString::Printf(TEXT("Search: %s"), Luck)), Test.RunUntil(Chance > 0.f ? 20.f : 10.f, [&] { return Test.Searches(); }), Chance > 0.f);
			}
		}
		{
			// It saw the player go in: no doubt.
			const FHideout Test(false, FVector(0.f, 0.f, 25.f), bStrategic);
			Test.PutInside();
			Test.State->SetTarget(Test.Scope.Player);
			Test.State->OnTargetFound();
			Test.State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
			TickWithNavigation(Test.Scope, 0.1f, [] {});
			TestFalse(Name(TEXT("Chases what it sees")), Test.Searches());
			Test.State->OnTargetMissed();
			TestTrue(Name(TEXT("Seen entering")), Test.RunUntil(0.3f, [&] { return Test.Searches(); }));
			TestTrue(Name(TEXT("And opens it")), Test.RunUntil(10.f, [&] { return Test.Cabinet->IsDoorOpen(); }));
		}
	}
	return true;
}

CABINET_AI_TEST(FEnemyCabinetHearingTest, "Hearing")
bool FEnemyCabinetHearingTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	{
		const FHideout Test(true, FVector(0.f, 0.f, 25.f));
		Test.Breathe(Test.Scope.Player->GetActorLocation());
		TestFalse(TEXT("Too far away for a breath"), Test.RunUntil(0.5f, [&] { return Test.Searches(); }));
	}
	for (const bool bExhausted : { false, true })
	{
		// The real breath of the player.
		const FHideout Test(true, FVector(330.f, 0.f, 25.f));
		UStaminaComponent* Stamina = Test.Scope.Player->GetStaminaComponent();
		const bool bHeard = Test.RunUntil(10.f, [&]
		{
			if (bExhausted) { Stamina->ConsumeStamina(Stamina->GetCurrentStamina() - 20.f); }
			return Test.Searches();
		});
		AddInfo(FString::Printf(TEXT("exhausted %d, tier %d, heard %d"), bExhausted, static_cast<int32>(Test.Scope.Player->FindComponentByClass<UPlayerBreathingComponent>()->GetBreathTier()), bHeard));
		TestEqual(bExhausted ? TEXT("Hears the panting") : TEXT("Calm breath is silent"), bHeard, bExhausted);
	}
	{
		// The same panting in the open is no sound for it.
		const FHideout Test(false, FVector(330.f, 0.f, 25.f));
		Test.Scope.Player->SetActorLocation(FVector(600.f, 400.f, 0.f));
		UStaminaComponent* Stamina = Test.Scope.Player->GetStaminaComponent();
		TestFalse(TEXT("Only out of a cabinet"), Test.RunUntil(6.f, [&]
		{
			Stamina->ConsumeStamina(Stamina->GetCurrentStamina() - 20.f);
			return Test.Searches() || Test.State->GetCurrentState() == EEnemyStateType::Investigate;
		}));
	}
	return true;
}

CABINET_AI_TEST(FEnemyCabinetInterruptTest, "Interrupted")
bool FEnemyCabinetInterruptTest::RunTest(const FString& Parameters)
{
	using namespace EnemyCabinetTests;
	const TCHAR* const Interruptions[] = { TEXT("killed"), TEXT("flash"), TEXT("removed"), TEXT("player dies") };
	for (int32 Kind = 0; Kind < 4; ++Kind)
	{
		const FHideout Test(true, FVector(300.f, 0.f, 25.f));
		Test.Settings->PullChance = 1.f;
		Test.State->NotifyCabinetNoise(Test.Scope.Player->GetActorLocation(), false);
		if (!TestTrue(*FString::Printf(TEXT("%s: takes hold"), Interruptions[Kind]), Test.RunUntil(12.f, [&] { return Test.IsHeld(); }))) { continue; }
		switch (Kind)
		{
		case 0: Test.Enemy->GetHealthComponent()->ApplyDamage(100000.f); break;
		case 1: Test.State->ApplyFlashBlind(3.f, true); break;
		case 2: Test.Enemy->Destroy(); break;
		default: Test.Scope.Player->GetHealthComponent()->ApplyDamage(100000.f); break;
		}
		TickWithNavigation(Test.Scope, 0.3f, [] {});
		TestFalse(*FString::Printf(TEXT("%s: lets go"), Interruptions[Kind]), Test.Scope.Player->GetPlayerMovementComponent()->IsScriptedMovementDriver(Test.Enemy));
		TestFalse(*FString::Printf(TEXT("%s: the view is free"), Interruptions[Kind]), Test.Controller->IsLookInputIgnored());
	}

	FEnemyCabinetSettings Bad;
	Bad.PullChance = 2.f;
	Bad.PullSpeed = NAN;
	Bad.Validate();
	TestTrue(TEXT("Repairs settings"), Bad.PullChance == 0.7f && Bad.PullSpeed == FEnemyCabinetSettings().PullSpeed);
	return true;
}

#endif
