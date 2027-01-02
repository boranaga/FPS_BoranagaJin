// FPS.EnemyAI.Attack.*: windup, blow, step forward and the pose of the arms (Docs/EnemyAI_Design.md 12.42).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/EnemyAnimInstance.h"
#include "Characters/Enemies/EnemyAttackSettings.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Objects/DestructibleDoor.h"
#include "TimerManager.h"

#define ENEMY_ATTACK_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Attack." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace EnemyAttackTests
{
	using namespace ThrowableTests;

	/** The Enemy of the game at the origin. The player stands Gap ahead (+X). */
	struct FDuel
	{
		static constexpr float Step = 0.02f;
		const FScope Scope;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		FEnemyAttackSettings* Settings = nullptr;
		float FullHealth = 0.f;

		explicit FDuel(float Gap) : Scope(FVector(Gap, 0.f, 0.f), 180.f)
		{
			BuildNavigation(Scope);
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 25.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			State = Enemy->GetStateMachineComponent();
			for (const TCHAR* Name : { TEXT("bEnableStrategicAI"), TEXT("bDodgePlayerAim") }) { *FindFProperty<FBoolProperty>(State->GetClass(), Name)->ContainerPtrToValuePtr<bool>(State) = false; }
			Settings = FindFProperty<FStructProperty>(State->GetClass(), TEXT("AttackMotion"))->ContainerPtrToValuePtr<FEnemyAttackSettings>(State);
			TickWithNavigation(Scope, 1.f, [] {});
			// There is no real sight in the test world: its controller would lose the player between two frames.
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
			FullHealth = Health();
		}

		float Health() const { return Scope.Player->GetHealthComponent()->GetCurrentHealth(); }
		bool IsHurt() const { return Health() < FullHealth; }
		bool Attacks() const { return State->GetCurrentState() == EEnemyStateType::Attack; }
		const FEnemyAttackAction& Blow() const { return State->GetAttackAction(); }
		const UEnemyAnimInstance* Anim() const { return Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance()); }
		void PlacePlayer(const FVector& Location) const { Scope.Player->SetActorLocation(Location); }

		void Fight() const
		{
			State->SetTarget(Scope.Player);
			State->OnTargetFound();
			State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		}

		bool RunUntil(float Seconds, TFunctionRef<bool()> Done) const
		{
			for (float Time = 0.f; Time < Seconds; Time += Step)
			{
				if (!State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); }
				Scope.Tick(Step * 0.9f, Step);
				if (Done()) { return true; }
			}
			return false;
		}

		bool BeginBlow() const
		{
			Fight();
			return RunUntil(3.f, [&] { return State->IsStriking(); });
		}
		bool FinishBlow() const { return RunUntil(3.f, [&] { return !State->IsStriking(); }); }
	};
}

ENEMY_ATTACK_TEST(FEnemyAttackTimingTest, "Timing")
bool FEnemyAttackTimingTest::RunTest(const FString& Parameters)
{
	using namespace EnemyAttackTests;
	const FDuel Test(130.f);
	Test.Fight();
	TSet<EEnemyAttackMotion> Seen;
	EEnemyAttackMotion Last = EEnemyAttackMotion::Count;
	float Health = Test.Health(), LastStart = -1.f;
	for (int32 Index = 0; Index < 14; ++Index)
	{
		// The fight goes on.
		Test.Enemy->GetStaminaComponent()->ResetStamina();
		if (!TestTrue(TEXT("Attacks"), Test.RunUntil(3.f, [&] { return Test.State->IsStriking(); }))) { return false; }
		const float Start = Test.Scope.World->GetTimeSeconds();
		const EEnemyAttackMotion Motion = Test.Blow().Motion;
		TestTrue(TEXT("Never the same motion twice"), Motion != Last);
		TestFalse(TEXT("No step at a player who stands close"), Test.Blow().bLunge);
		TestEqual(TEXT("Not hurt yet"), Test.Health(), Health);
		Last = Motion;
		Seen.Add(Motion);
		float Nearest = BIG_NUMBER, Jump = 0.f;
		FVector LastHands[2] = { Test.Enemy->GetMesh()->GetBoneLocation(TEXT("hand_l")), Test.Enemy->GetMesh()->GetBoneLocation(TEXT("hand_r")) };
		TestTrue(TEXT("Hurts the player"), Test.RunUntil(2.f, [&]
		{
			for (int32 Hand = 0; Hand < 2; ++Hand)
			{
				const FVector Place = Test.Enemy->GetMesh()->GetBoneLocation(Hand ? TEXT("hand_r") : TEXT("hand_l"));
				Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Place, Test.Blow().AimPoint)));
				Jump = FMath::Max(Jump, static_cast<float>(FVector::Dist(Place, LastHands[Hand])));
				LastHands[Hand] = Place;
			}
			return Test.Health() < Health;
		}));
		const float Delay = Test.Scope.World->GetTimeSeconds() - Start;
		AddInfo(FString::Printf(TEXT("motion %d: %.0f damage after %.2f s, hand %.0f cm from the chest, %.0f cm in one frame, since the last one %.2f s"), static_cast<int32>(Motion), Health - Test.Health(), Delay, Nearest, Jump, LastStart < 0.f ? 0.f : Start - LastStart));
		TestTrue(TEXT("Half a second after the start"), FMath::IsNearlyEqual(Delay, 0.5f, 0.05f));
		TestTrue(TEXT("The hand reaches the player"), Nearest < 45.f);
		TestTrue(TEXT("The hands do not jump"), Jump < 60.f);
		if (LastStart >= 0.f) { TestTrue(TEXT("The time between two attacks is the same as before"), FMath::IsNearlyEqual(Start - LastStart, Test.State->GetAttackCooldown(), 0.1f)); }
		LastStart = Start;
		Health = Test.Health();
		if (Test.Scope.Player->IsDead()) { break; }
		// One damage per blow, and the arms come back.
		TestTrue(TEXT("The arms come back"), Test.RunUntil(1.f, [&] { return Test.Anim()->GetAttackPose().Weight <= 0.f; }));
		TestEqual(TEXT("Only once"), Test.Health(), Health);
		if (Health < 25.f) { Test.Scope.Player->GetHealthComponent()->Heal(1000.f); Health = Test.Health(); }
	}
	AddInfo(FString::Printf(TEXT("%d different motions"), Seen.Num()));
	TestTrue(TEXT("Different motions"), Seen.Num() >= 3);
	return true;
}

ENEMY_ATTACK_TEST(FEnemyAttackMissTest, "Miss")
bool FEnemyAttackMissTest::RunTest(const FString& Parameters)
{
	using namespace EnemyAttackTests;
	struct FCase { const TCHAR* Name; float At; FVector Place; bool bWall; bool bHit; };
	const FCase Cases[] = {
		{ TEXT("stands still"), 0.3f, FVector(130.f, 0.f, 0.f), false, true },
		{ TEXT("backs off a little"), 0.3f, FVector(215.f, 0.f, 0.f), false, true },
		{ TEXT("backs off"), 0.3f, FVector(290.f, 0.f, 0.f), false, false },
		{ TEXT("steps aside early"), 0.05f, FVector(70.f, 110.f, 0.f), false, true },
		{ TEXT("steps aside late"), 0.4f, FVector(70.f, 110.f, 0.f), false, false },
		{ TEXT("behind a wall"), 0.4f, FVector(150.f, 0.f, 0.f), true, false } };
	for (const FCase& Case : Cases)
	{
		const FDuel Test(130.f);
		Test.Settings->bEnableLunge = false;
		if (!TestTrue(TEXT("Attacks"), Test.BeginBlow())) { continue; }
		Test.RunUntil(1.f, [&] { return Test.Blow().Age >= Case.At; });
		Test.PlacePlayer(Case.Place);
		if (Case.bWall) { Test.Scope.SpawnBox(FVector(75.f, 0.f, 50.f), FVector(6.f, 400.f, 300.f)); }
		bool bStayed = true;
		Test.RunUntil(2.f, [&] { bStayed &= Test.Attacks() || !Test.State->IsStriking(); return !Test.State->IsStriking(); });
		AddInfo(FString::Printf(TEXT("%s: %s, %s"), Case.Name, Test.IsHurt() ? TEXT("hit") : TEXT("missed"), *Test.State->DescribeAttack()));
		TestEqual(FString::Printf(TEXT("%s: hit"), Case.Name), Test.IsHurt(), Case.bHit);
		TestTrue(TEXT("Attacks to the end"), bStayed);
	}
	return true;
}

ENEMY_ATTACK_TEST(FEnemyAttackCancelTest, "Cancel")
bool FEnemyAttackCancelTest::RunTest(const FString& Parameters)
{
	using namespace EnemyAttackTests;
	enum class EStop { Head, Arm, Flash, Flee, Death, Shots };
	const TCHAR* const StopNames[] = { TEXT("hits on the head"), TEXT("hits on the arm"), TEXT("flash"), TEXT("flees"), TEXT("dies"), TEXT("bullets beside it") };
	for (const EStop Stop : { EStop::Head, EStop::Arm, EStop::Flash, EStop::Flee, EStop::Death, EStop::Shots })
	{
		const TCHAR* Name = StopNames[static_cast<int32>(Stop)];
		const FDuel Test(130.f);
		if (!TestTrue(TEXT("Attacks"), Test.BeginBlow())) { continue; }
		Test.RunUntil(1.f, [&] { return Test.Blow().Age >= 0.3f; });
		switch (Stop)
		{
		case EStop::Head: for (int32 Hit = 0; Hit < 2; ++Hit) { Test.State->NotifyBodyPartHit(TEXT("head"), FVector::ForwardVector); } break;
		case EStop::Arm: for (int32 Hit = 0; Hit < 5; ++Hit) { Test.State->NotifyBodyPartHit(TEXT("hand_r"), FVector::ForwardVector); Test.Scope.Tick(0.018f, 0.02f); } break;
		case EStop::Flash: Test.State->ApplyFlashBlind(1.f, true); break;
		case EStop::Flee: Test.State->RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Survival); break;
		case EStop::Death: Test.Enemy->GetHealthComponent()->ApplyDamage(1000000.f); break;
		case EStop::Shots: Test.State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::ForcedCombat); break;
		}
		const bool bCancelled = !Test.State->IsStriking();
		const float Weight = Test.Anim()->GetAttackPose().Weight;
		Test.RunUntil(0.4f, [] { return false; });
		AddInfo(FString::Printf(TEXT("%s: %s, player %s, arms %.2f -> %.2f"), Name, bCancelled ? TEXT("cancelled") : TEXT("goes on"), Test.IsHurt() ? TEXT("hurt") : TEXT("unhurt"), Weight, Test.Anim()->GetAttackPose().Weight));
		TestEqual(FString::Printf(TEXT("%s: cancelled"), Name), bCancelled, Stop != EStop::Shots);
		TestEqual(FString::Printf(TEXT("%s: hurt"), Name), Test.IsHurt(), Stop == EStop::Shots);
		if (bCancelled) { TestEqual(TEXT("The arms go back"), Test.Anim()->GetAttackPose().Weight, 0.f); }
	}

	const FDuel Test(130.f);
	Test.Settings->WindupTime = 0.f;
	TestTrue(TEXT("Attacks"), Test.BeginBlow());
	TestTrue(TEXT("Without a windup the damage comes at once"), Test.IsHurt());
	return true;
}

ENEMY_ATTACK_TEST(FEnemyAttackLungeTest, "Lunge")
bool FEnemyAttackLungeTest::RunTest(const FString& Parameters)
{
	using namespace EnemyAttackTests;
	struct FCase { const TCHAR* Name; float Gap; float Retreat; bool bWall; bool bLimps; bool bLunge; bool bHit; };
	const FCase Cases[] = {
		{ TEXT("close"), 130.f, 0.f, false, false, false, true },
		{ TEXT("at the edge of its reach"), 198.f, 0.f, false, false, true, true },
		{ TEXT("walks backward"), 150.f, 220.f, false, false, true, true },
		{ TEXT("runs away"), 150.f, 600.f, false, false, true, false },
		{ TEXT("limps"), 198.f, 0.f, false, true, false, true },
		{ TEXT("a low obstacle between"), 190.f, 0.f, true, false, false, true } };
	for (const FCase& Case : Cases)
	{
		const FDuel Test(Case.Gap);
		if (Case.bWall)
		{
			Test.Scope.SpawnBox(FVector(85.f, 0.f, -70.f), FVector(20.f, 600.f, 60.f));
			for (TActorIterator<AStaticMeshActor> It(Test.Scope.World); It; ++It) { UNavigationSystemV1::UpdateActorAndComponentsInNavOctree(**It); }
			UNavigationSystemV1::GetCurrent(Test.Scope.World)->Build();
			TickWithNavigation(Test.Scope, 0.5f, [] {});
		}
		if (Case.bLimps) { for (int32 Hit = 0; Hit < 5; ++Hit) { Test.State->NotifyBodyPartHit(TEXT("calf_r"), FVector::ForwardVector); Test.Scope.Tick(0.05f); } TickWithNavigation(Test.Scope, 1.2f, [] {}); }
		FVector Place = Test.Scope.Player->GetActorLocation();
		Test.State->SetTarget(Test.Scope.Player);
		// The walk is known from the first frame on.
		const auto Walk = [&]
		{
			if (Case.Retreat <= 0.f) { return; }
			Place.X += Case.Retreat * FDuel::Step;
			Test.PlacePlayer(Place);
			*FindFProperty<FStructProperty>(UPlayerMovementComponent::StaticClass(), TEXT("ActualVelocity"))->ContainerPtrToValuePtr<FVector>(Test.Scope.Player->GetPlayerMovementComponent()) = FVector(Case.Retreat, 0.f, 0.f);
		};
		if (Case.Retreat > 0.f) { Test.Scope.Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false); Walk(); }
		Test.Fight();
		Test.RunUntil(3.f, [&] { Walk(); return Test.State->IsStriking(); });
		const bool bLunge = Test.Blow().bLunge;
		const FVector Start = Test.Enemy->GetActorLocation();
		float Fastest = 0.f, AtBlow = -1.f, FootAhead = 0.f;
		Test.RunUntil(3.f, [&]
		{
			Walk();
			Fastest = FMath::Max(Fastest, static_cast<float>(Test.Enemy->GetVelocity().Size2D()));
			FootAhead = FMath::Max(FootAhead, FMath::Abs(static_cast<float>(Test.Enemy->GetMesh()->GetBoneLocation(TEXT("foot_l")).X - Test.Enemy->GetMesh()->GetBoneLocation(TEXT("foot_r")).X)));
			if (AtBlow < 0.f && Test.Blow().bStruck) { AtBlow = static_cast<float>(FVector::Dist2D(Test.Enemy->GetActorLocation(), Test.Scope.Player->GetActorLocation())); }
			return !Test.State->IsStriking();
		});
		const float Moved = static_cast<float>(FVector::Dist2D(Start, Test.Enemy->GetActorLocation()));
		AddInfo(FString::Printf(TEXT("%s: %s, moved %.0f cm, up to %.0f cm/s, %.0f cm from the player at the blow, feet %.0f cm apart, speed afterwards %.0f, %s"), Case.Name, bLunge ? TEXT("steps") : TEXT("stands"), Moved, Fastest, AtBlow, FootAhead, Test.Enemy->GetVelocity().Size2D(), Test.IsHurt() ? TEXT("hit") : TEXT("missed")));
		TestEqual(FString::Printf(TEXT("%s: steps"), Case.Name), bLunge, Case.bLunge);
		TestEqual(FString::Printf(TEXT("%s: hit"), Case.Name), Test.IsHurt(), Case.bHit);
		if (!bLunge) { TestTrue(TEXT("Stays where it is"), Moved < 5.f); }
		else { TestTrue(TEXT("A short step"), Moved > 40.f && Moved < 150.f && AtBlow > 90.f); }
	}

	// Between the two distances it is a matter of chance.
	int32 Steps = 0;
	for (int32 Index = 0; Index < 16; ++Index)
	{
		const FDuel Test(175.f);
		Test.BeginBlow();
		Steps += Test.Blow().bLunge ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("175 cm: %d of 16 with a step"), Steps));
	TestTrue(TEXT("Both"), Steps > 0 && Steps < 16);
	return true;
}

ENEMY_ATTACK_TEST(FEnemyAttackDoorTest, "Door")
bool FEnemyAttackDoorTest::RunTest(const FString& Parameters)
{
	using namespace EnemyAttackTests;
	const FDuel Test(3000.f);
	ADestructibleDoor* Door = Test.Scope.World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform(FVector(160.f, 0.f, FloorZ)));
	UStaticMeshComponent* Mesh = Door->FindComponentByClass<UStaticMeshComponent>();
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Mesh->SetRelativeLocation(FVector(0.f, 0.f, 105.f));
	Mesh->SetRelativeScale3D(FVector(0.05f, 1.f, 2.1f));
	*FindFProperty<FFloatProperty>(ADestructibleDoor::StaticClass(), TEXT("EnemyBreachMaximumDurability"))->ContainerPtrToValuePtr<float>(Door) = 100000.f; // Weak enough for the Enemy
	Door->FinishSpawning(FTransform(FVector(160.f, 0.f, FloorZ)));
	Test.State->SetTarget(Test.Scope.Player);
	Test.State->OnTargetFound();
	*FindFProperty<FWeakObjectProperty>(Test.State->GetClass(), TEXT("BreachDoorTarget"))->ContainerPtrToValuePtr<FWeakObjectPtr>(Test.State) = Door;
	Test.State->RequestStateTransition(EEnemyStateType::BreachDoor, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
	const float Health = Door->GetRemainingDurability();
	if (!TestTrue(TEXT("Strikes the door"), Test.RunUntil(2.f, [&] { return Test.State->IsStriking(); }))) { AddInfo(StateName(Test.Enemy)); return false; }
	TestEqual(TEXT("Not at once"), Door->GetRemainingDurability(), Health);
	const float Start = Test.Scope.World->GetTimeSeconds();
	float Nearest = BIG_NUMBER;
	TestTrue(TEXT("Damages the door"), Test.RunUntil(1.f, [&]
	{
		for (const TCHAR* Hand : { TEXT("hand_l"), TEXT("hand_r") }) { Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Test.Enemy->GetMesh()->GetBoneLocation(Hand), Test.Blow().AimPoint))); }
		return Door->GetRemainingDurability() < Health;
	}));
	AddInfo(FString::Printf(TEXT("%.0f damage after %.2f s, hand %.0f cm from the door"), Health - Door->GetRemainingDurability(), Test.Scope.World->GetTimeSeconds() - Start, Nearest));
	TestFalse(TEXT("No step at a door"), Test.Blow().bLunge);
	return true;
}

#endif
