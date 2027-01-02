// FPS.EnemyAI.Creep.*: sneaks up on a player who saw it and turned away (Docs/EnemyAI_Design.md 12.29).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Items/Weapons/Weapon.h"
#include "TimerManager.h"

#define CREEP_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Creep." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace CreepTests
{
	using namespace ThrowableTests;

	/** One player at the origin and one Enemy that watches it. */
	struct FEncounter
	{
		const FScope Scope;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UEnemyDecisionComponent* Decision = nullptr;
		/** Off = the Enemy does not see the player. */
		bool bSees = true;
		/** Angle between the look of the player and the Enemy. */
		float Look = 0.f;

		explicit FEncounter(float Distance, bool bGun = false, TFunctionRef<void(const FScope&)> Build = [](const FScope&) {}, bool bStrategic = true) : Scope(FVector::ZeroVector)
		{
			Build(Scope);
			BuildNavigation(Scope);
			if (bGun)
			{
				UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
				AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
					LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C")), Scope.Player->GetActorLocation(), FRotator::ZeroRotator, true);
				if (PickUp) { Inventory->TryStorePickup(PickUp); }
				if (!Inventory->GetHeldWeapon()) { Inventory->SelectQuickSlot(0); }
				Scope.Tick(3.f); // Until it is ready to shoot
			}
			Enemy = Scope.SpawnEnemy(FVector(Distance, 0.f, 0.f), 180.f);
			State = Enemy->GetStateMachineComponent();
			Decision = Enemy->FindComponentByClass<UEnemyDecisionComponent>();
			// Always watches: the other strategies have tests of their own.
			Decision->Settings.bEnableDeceiveStrategies = false;
			Decision->Settings.WeightDirectEngage = 0.f;
			TickWithNavigation(Scope, 0.5f, [] {});
			// Without real perception its controller would lose the player between two frames.
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = bStrategic;
			State->SetTarget(Scope.Player);
			State->OnTargetFound();
			State->RequestStateTransition(EEnemyStateType::Observe, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		}

		void Run(float Seconds, TFunctionRef<void()> Each = [] {})
		{
			TickWithNavigation(Scope, Seconds, [&]
			{
				if (!bSees) { if (State->IsTargetCurrentlyVisible()) { State->OnTargetMissed(); } }
				else
				{
					State->SetTarget(Scope.Player);
					if (!State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); }
				}
				UCameraComponent* Camera = Scope.Player->GetCameraComponent();
				FRotator Rotation = (Enemy->GetActorLocation() - Camera->GetComponentLocation()).Rotation();
				Rotation.Yaw += Look;
				Camera->SetWorldRotation(Rotation);
				Each();
			});
		}

		/** Looks at the Enemy and turns away. */
		void Meet()
		{
			Look = 0.f;
			Run(0.7f);
			Look = 180.f;
			Run(0.6f);
		}

		float Distance() const { return FVector::Dist2D(Enemy->GetActorLocation(), Scope.Player->GetActorLocation()); }
	};
}

CREEP_TEST(FEnemyCreepGazeTest, "Gaze")
bool FEnemyCreepGazeTest::RunTest(const FString& Parameters)
{
	const FEnemyStrategySettings Settings;
	FEnemyGazeTracker Gaze;
	float Now = 0.f;
	const auto Look = [&](float Angle, float Seconds) { for (float Time = 0.f; Time < Seconds - 0.01f; Time += 0.1f) { Now += 0.1f; Gaze.Update(Angle, 0.1f, Now, Settings); } };
	Look(170.f, 2.f);
	TestFalse(TEXT("They never met"), Gaze.HasTurnedAway(Now, Settings));
	Look(10.f, 0.3f);
	Look(40.f, 0.5f);
	TestTrue(TEXT("On the screen"), Gaze.bWatched);
	Look(10.f, 0.3f);
	Look(70.f, 0.1f);
	TestTrue(TEXT("Still watched up to 75 degrees"), Gaze.bWatched);
	Look(90.f, 1.f);
	TestFalse(TEXT("Not watched"), Gaze.bWatched);
	TestFalse(TEXT("Looking to the side is not turning away"), Gaze.HasTurnedAway(Now, Settings));
	Look(70.f, 0.1f);
	TestFalse(TEXT("Not watched again before 60 degrees"), Gaze.bWatched);
	Look(150.f, 0.2f);
	TestFalse(TEXT("Not at once"), Gaze.HasTurnedAway(Now, Settings));
	Look(150.f, 0.3f);
	TestTrue(TEXT("Turned away"), Gaze.HasTurnedAway(Now, Settings));
	Gaze.Lose();
	TestFalse(TEXT("Out of sight"), Gaze.HasTurnedAway(Now, Settings));
	Look(150.f, 0.5f);
	TestTrue(TEXT("Remembers the meeting"), Gaze.HasTurnedAway(Now, Settings));
	Look(150.f, 10.f);
	TestFalse(TEXT("But not forever"), Gaze.HasTurnedAway(Now, Settings));

	FEnemyStrategySettings Bad;
	Bad.CreepSpeed = -1.f;
	Bad.CreepFreezeAngle = 90.f;
	TestTrue(TEXT("Repairs settings"), Bad.Validate() && Bad.CreepSpeed > 0.f && Bad.CreepFreezeAngle < Bad.CreepResumeAngle);
	TestFalse(TEXT("The default needs no repair"), FEnemyStrategySettings().Validate());
	return true;
}

CREEP_TEST(FEnemyCreepApproachTest, "Approach")
bool FEnemyCreepApproachTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	FEncounter Test(1200.f);
	Test.Look = 0.f;
	Test.Run(0.7f);
	TestFalse(TEXT("Not while it is looked at"), Test.State->IsCreeping());
	Test.Look = 180.f;
	float Time = 0.f, Began = -1.f, Ended = -1.f, EndDistance = 0.f, Nearest = BIG_NUMBER, Fastest = 0.f;
	EEnemyStateType After = EEnemyStateType::Observe;
	Test.Run(12.f, [&]
	{
		Time += 0.05f;
		const bool bCreeps = Test.State->IsCreeping();
		if (bCreeps && Began < 0.f) { Began = Time; }
		if (bCreeps)
		{
			Nearest = FMath::Min(Nearest, Test.Distance());
			if (Time > Began + 0.3f) { Fastest = FMath::Max(Fastest, Test.Enemy->GetVelocity().Size2D()); }
		}
		else if (Began >= 0.f && Ended < 0.f) { Ended = Time; EndDistance = Test.Distance(); After = Test.State->GetCurrentState(); }
	});
	AddInfo(FString::Printf(TEXT("begins %.2f, ends %.2f at %.0f cm in %s, fastest %.0f"), Began, Ended, EndDistance, *StaticEnum<EEnemyStateType>()->GetNameStringByValue(static_cast<int64>(After)), Fastest));
	TestTrue(TEXT("Starts soon after the turn"), Began >= 0.35f && Began <= 0.6f);
	TestTrue(TEXT("Walks slowly"), Fastest > 100.f && Fastest <= 160.f);
	TestTrue(TEXT("Comes close without charging"), Nearest <= 210.f);
	TestTrue(TEXT("Then attacks"), After == EEnemyStateType::Chase || After == EEnemyStateType::Attack);
	return true;
}

CREEP_TEST(FEnemyCreepRulesTest, "Rules")
bool FEnemyCreepRulesTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	struct FCase { const TCHAR* Name; float Distance; bool bCreeps; };
	const FCase Cases[] = { { TEXT("met and turned"), 1200.f, true }, { TEXT("never looked"), 1200.f, false }, { TEXT("looks to the side"), 1200.f, false }, { TEXT("too close"), 430.f, false },
		{ TEXT("too far"), 2200.f, false }, { TEXT("turned off"), 1200.f, false }, { TEXT("legacy"), 1200.f, false }, { TEXT("turns out of sight"), 1200.f, false }, { TEXT("just hurt"), 1200.f, false } };
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(Cases); ++Case)
	{
		FEncounter Test(Cases[Case].Distance, false, [](const FScope&) {}, Case != 6);
		if (Case == 5) { Test.Decision->Settings.bEnableCreep = false; }
		Test.Look = Case == 1 ? 180.f : 0.f;
		Test.Run(0.7f);
		if (Case == 8)
		{
			FDamageParams Hit;
			Hit.DamageAmount = 1.f;
			Hit.DamageType = EGameDamageType::Bullet;
			Hit.DamageCauser = Test.Scope.Player;
			Test.Enemy->ReceiveDamage(Hit);
		}
		Test.bSees = Case != 7;
		Test.Look = Case == 2 ? 85.f : 180.f;
		bool bCrept = false;
		Test.Run(1.f, [&] { bCrept |= Test.State->IsCreeping(); });
		AddInfo(FString::Printf(TEXT("%s: %d, %s"), Cases[Case].Name, bCrept, *StateName(Test.Enemy)));
		TestEqual(Cases[Case].Name, bCrept, Cases[Case].bCreeps);
	}
	return true;
}

CREEP_TEST(FEnemyCreepFreezeTest, "Freeze")
bool FEnemyCreepFreezeTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	FEncounter Test(850.f);
	Test.Meet();
	Test.Run(1.f);
	TestTrue(TEXT("Creeps"), Test.State->IsCreeping());
	for (int32 Turn = 0; Turn < 2; ++Turn)
	{
		// On the edge of the screen: not caught, however long it takes.
		Test.Look = 45.f;
		Test.Run(0.4f);
		const FVector Stopped = Test.Enemy->GetActorLocation();
		Test.Run(2.f);
		TestTrue(TEXT("Stands still while it is watched"), FVector::Dist2D(Stopped, Test.Enemy->GetActorLocation()) < 3.f);
		TestTrue(TEXT("Keeps low"), Test.Enemy->bIsCrouched);
		TestEqual(TEXT("Frozen"), Test.State->DescribeCreep(), FString(TEXT("freeze")));
		TestTrue(TEXT("Faces the player"), FVector::DotProduct(Test.Enemy->GetActorForwardVector(), (Test.Scope.Player->GetActorLocation() - Stopped).GetSafeNormal2D()) > 0.98f);
		Test.Look = 180.f;
		Test.Run(1.f);
		TestTrue(TEXT("Goes on"), Test.State->IsCreeping() && FVector::Dist2D(Stopped, Test.Enemy->GetActorLocation()) > 80.f);
	}
	// Stared at: gives up from afar, and does not start again for a while.
	Test.Look = 0.f;
	const float Far = Test.Distance();
	bool bGaveUp = false;
	Test.Run(2.f, [&] { bGaveUp |= !Test.State->IsCreeping(); });
	AddInfo(FString::Printf(TEXT("stared at from %.0f cm: %s"), Far, *StateName(Test.Enemy)));
	TestTrue(TEXT("Gives up from afar"), Far > 500.f ? bGaveUp && Test.State->GetCurrentState() != EEnemyStateType::Chase : true);
	Test.Look = 180.f;
	bool bAgain = false;
	Test.Run(3.f, [&] { bAgain |= Test.State->IsCreeping(); });
	TestFalse(TEXT("Rests first"), bAgain);
	return true;
}

CREEP_TEST(FEnemyCreepPounceTest, "Pounce")
bool FEnemyCreepPounceTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	FEncounter Test(700.f);
	Test.Meet();
	for (int32 Step = 0; Step < 100 && Test.Distance() > 430.f; ++Step) { Test.Run(0.05f); }
	TestTrue(TEXT("Creeps within 5 m"), Test.State->IsCreeping() && Test.Distance() < 440.f);
	Test.Look = 0.f;
	float Time = 0.f, Charged = -1.f;
	Test.Run(3.f, [&]
	{
		Time += 0.05f;
		if (Charged < 0.f && !Test.State->IsCreeping()) { Charged = Time; TestTrue(TEXT("Charges"), Test.State->GetCurrentState() == EEnemyStateType::Chase); }
	});
	AddInfo(FString::Printf(TEXT("charges after %.2f s"), Charged));
	TestTrue(TEXT("The player has time to react"), Charged >= 1.7f && Charged <= 2.1f);
	return true;
}

CREEP_TEST(FEnemyCreepCoverTest, "Cover")
bool FEnemyCreepCoverTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	// A wide pillar beside the way, unless there is none.
	struct FCase { const TCHAR* Name; float Start; bool bGun; bool bPillar; bool bHides; };
	const FCase Cases[] = { { TEXT("far"), 1350.f, false, true, true }, { TEXT("farther"), 1500.f, false, true, true }, { TEXT("just far enough"), 1130.f, false, true, true }, { TEXT("far without cover"), 1350.f, false, false, false }, { TEXT("near"), 850.f, false, true, false }, { TEXT("near, aimed at"), 850.f, true, true, true } };
	for (const FCase& Case : Cases)
	{
		FEncounter Test(Case.Start, Case.bGun, [&](const FScope& Scope)
		{
			if (Case.bPillar) { Scope.SpawnBox(FVector(Case.Start - 200.f, 330.f, 50.f), FVector(60.f, 400.f, 300.f)); }
		});
		// Only the choice of the creeping Enemy counts here, not its other dodge.
		*FindFProperty<FBoolProperty>(Test.State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(Test.State) = false;
		Test.Meet();
		Test.Run(0.5f);
		TestTrue(TEXT("Creeps"), Test.State->IsCreeping());
		// Turns back just long enough to be seen. The wall takes the sight of the Enemy, like in the game.
		Test.Look = 0.f;
		bool bHid = false, bHidden = false;
		const auto Watch = [&]
		{
			bHid |= Test.State->DescribeCreep() == TEXT("to cover");
			FHitResult Hit;
			FCollisionQueryParams Params(NAME_None, false, Test.Enemy);
			Params.AddIgnoredActor(Test.Scope.Player);
			const bool bBlocked = Test.Scope.World->LineTraceSingleByChannel(Hit, Test.Scope.Player->GetCameraComponent()->GetComponentLocation(), Test.Enemy->GetActorLocation(), ECC_Visibility, Params) &&
				Hit.GetActor() && Hit.GetActor()->IsA<AStaticMeshActor>();
			Test.bSees = !bBlocked;
			bHidden |= bBlocked && Test.State->DescribeCreep() == TEXT("behind cover");
		};
		Test.Run(1.2f, Watch);
		const FString Reaction = Test.State->DescribeCreep();
		Test.Look = 180.f;
		Test.Run(1.8f, Watch);
		const FVector Cover = Test.Enemy->GetActorLocation();
		float Nearest = BIG_NUMBER;
		Test.Run(9.f, [&] { Watch(); Nearest = FMath::Min(Nearest, Test.Distance()); });
		AddInfo(FString::Printf(TEXT("%s: %s, hidden %d at %s, later as near as %.0f cm"), Case.Name, *Reaction, bHidden, *Cover.ToCompactString(), Nearest));
		TestEqual(FString::Printf(TEXT("%s: slips behind cover"), Case.Name), bHid, Case.bHides);
		if (Case.bHides) { TestTrue(TEXT("Out of sight"), bHidden); }
		else { TestEqual(TEXT("Freezes"), Reaction, FString(TEXT("freeze"))); }
		TestTrue(TEXT("Goes on afterwards"), Nearest < Case.Start - 450.f);
	}
	return true;
}

CREEP_TEST(FEnemyCreepInterruptTest, "Interrupt")
bool FEnemyCreepInterruptTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	// 0: hit by a bullet, 1: the player is gone, 2: flashbang, 3: the player walks away faster
	for (int32 Case = 0; Case < 4; ++Case)
	{
		FEncounter Test(1200.f);
		Test.Meet();
		Test.Run(0.5f);
		TestTrue(TEXT("Creeps"), Test.State->IsCreeping());
		if (Case == 0)
		{
			FDamageParams Hit;
			Hit.DamageAmount = 1.f;
			Hit.DamageType = EGameDamageType::Bullet;
			Hit.DamageCauser = Test.Scope.Player;
			Test.Enemy->ReceiveDamage(Hit);
			Test.Run(0.5f);
			TestTrue(TEXT("Fights back"), Test.State->GetCurrentState() == EEnemyStateType::Chase);
		}
		if (Case == 1)
		{
			const FVector LastSeen = Test.Scope.Player->GetActorLocation();
			Test.bSees = false;
			Test.Run(0.1f);
			Test.Scope.Player->SetActorLocation(FVector(-3000.f, 3000.f, 0.f));
			Test.Run(2.f);
			TestTrue(TEXT("Goes on to the last place"), Test.State->IsCreeping());
			float Nearest = BIG_NUMBER;
			Test.Run(8.f, [&] { Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist2D(Test.Enemy->GetActorLocation(), LastSeen))); });
			AddInfo(FString::Printf(TEXT("gone: as near as %.0f cm, then %s"), Nearest, *StateName(Test.Enemy)));
			TestTrue(TEXT("Reaches it and does something else"), Nearest < 120.f && !Test.State->IsCreeping());
		}
		if (Case == 2)
		{
			Test.State->ApplyFlashBlind(1.f, true);
			Test.Run(0.3f);
			TestTrue(TEXT("Stunned"), Test.State->IsFlashStunned());
			Test.Run(1.5f);
			TestFalse(TEXT("Recovers"), Test.State->IsFlashStunned());
		}
		if (Case == 3)
		{
			float Ended = -1.f, Time = 0.f;
			Test.Run(6.f, [&]
			{
				Time += 0.05f;
				Test.Scope.Player->AddActorWorldOffset(FVector(-25.f, 0.f, 0.f));
				if (Ended < 0.f && !Test.State->IsCreeping()) { Ended = Time; }
			});
			AddInfo(FString::Printf(TEXT("runs away: gives up after %.2f s"), Ended));
			TestTrue(TEXT("Gives up beyond 25 m"), Ended > 2.f && Ended < 5.f);
		}
	}
	return true;
}

CREEP_TEST(FEnemyCreepSensesTest, "Senses")
bool FEnemyCreepSensesTest::RunTest(const FString& Parameters)
{
	using namespace CreepTests;
	// The Enemy of the game with its real sight, strategy and data. It must come up in ordinary play, not only in a prepared state.
	UClass* Class = LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C"));
	if (!TestNotNull(TEXT("Enemy class"), Class)) { return false; }
	int32 Crept = 0, Reached = 0;
	constexpr int32 Runs = 5;
	for (int32 Run = 0; Run < Runs; ++Run)
	{
		const FScope Scope(FVector::ZeroVector);
		Scope.World->CreateAISystem();
		BuildNavigation(Scope);
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(Class, FTransform(FRotator(0.f, 180.f, 0.f), FVector(1200.f + 150.f * Run, 0.f, 0.f)));
		if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		float Time = 0.f, Began = -1.f;
		bool bReached = false;
		FString Log, Last;
		TickWithNavigation(Scope, 13.f, [&]
		{
			Time += 0.05f;
			UCameraComponent* Camera = Scope.Player->GetCameraComponent();
			FRotator Rotation = (Enemy->GetActorLocation() - Camera->GetComponentLocation()).Rotation();
			if (Time > 1.5f) { Rotation.Yaw += 180.f; }
			Camera->SetWorldRotation(Rotation);
			if (State->IsCreeping() && Began < 0.f) { Began = Time; }
			const float Distance = FVector::Dist2D(Enemy->GetActorLocation(), Scope.Player->GetActorLocation());
			bReached |= State->IsCreeping() && Distance < 300.f;
			const FString Now = State->IsCreeping() ? TEXT("creep: ") + State->DescribeCreep() : StateName(Enemy);
			if (Now != Last) { Last = Now; Log += FString::Printf(TEXT(" %.2f %s (%.0f)"), Time, *Now, Distance); }
		});
		AddInfo(FString::Printf(TEXT("run %d:%s"), Run, *Log));
		Crept += Began >= 0.f;
		Reached += bReached;
	}
	TestTrue(TEXT("Creeps up in ordinary play"), Crept >= 2);
	TestTrue(TEXT("And gets behind the player"), Reached >= 1);
	return true;
}

#endif
