// FPS.EnemyAI.Melee.*: what melee weapons do to an Enemy, and blocking its blows (Docs/EnemyAI_Design.md 12.43).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/Enemies/EnemyAttackSettings.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "TimerManager.h"

#define ENEMY_MELEE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Melee." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace EnemyMeleeTests
{
	using namespace ThrowableTests;

	/** The Enemy of the game at the origin, looking at the player who stands Gap ahead (+X). */
	struct FDuel
	{
		static constexpr float Step = 0.02f;
		const FScope Scope;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		mutable bool bFighting = false;

		explicit FDuel(float Gap) : Scope(FVector(Gap, 0.f, 0.f), 180.f)
		{
			BuildNavigation(Scope);
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator::ZeroRotator, FVector(0.f, 0.f, 25.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			State = Enemy->GetStateMachineComponent();
			for (const TCHAR* Name : { TEXT("bEnableStrategicAI"), TEXT("bDodgePlayerAim") }) { *FindFProperty<FBoolProperty>(State->GetClass(), Name)->ContainerPtrToValuePtr<bool>(State) = false; }
			TickWithNavigation(Scope, 1.f, [] {});
			// There is no real sight in the test world.
			if (Enemy->GetController()) { Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController()); }
		}

		float PlayerHealth() const { return Scope.Player->GetHealthComponent()->GetCurrentHealth(); }
		float Hurt() const { return Enemy->GetMaxHealth() - Enemy->GetCurrentHealth(); }
		float Now() const { return Scope.World->GetTimeSeconds(); }

		/** Crowbar: 12, 1, 250. Wrench: 25, 2, 400. */
		void Hit(float Damage, float Power, float Push) const
		{
			FDamageParams Params;
			Params.DamageAmount = Damage;
			Params.DamageType = EGameDamageType::Melee;
			Params.DamageCauser = Scope.Player;
			Params.HitDirection = (Enemy->GetActorLocation() - Scope.Player->GetActorLocation()).GetSafeNormal2D();
			Params.ImpactPoint = Enemy->GetActorLocation() - Params.HitDirection * 35.f + FVector(0.f, 0.f, 20.f);
			Params.ImpulseDirection = Params.HitDirection;
			Params.ImpulseMagnitude = Push;
			Params.bMeleeWeapon = true;
			Params.MeleeStaggerPower = Power;
			Enemy->ReceiveDamage(Params);
		}
		void Crowbar() const { Hit(12.f, 1.f, 250.f); }
		void Wrench() const { Hit(25.f, 2.f, 400.f); }

		void Shoot(float Damage) const
		{
			FDamageParams Params;
			Params.DamageAmount = Damage;
			Params.DamageType = EGameDamageType::Melee;
			Params.DamageCauser = Scope.Player;
			Enemy->ReceiveDamage(Params);
		}

		void Fight() const
		{
			bFighting = true;
			State->SetTarget(Scope.Player);
			State->OnTargetFound();
			State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		}

		bool RunUntil(float Seconds, TFunctionRef<bool()> Done) const
		{
			for (float Time = 0.f; Time < Seconds; Time += Step)
			{
				if (bFighting && !State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); }
				Scope.Tick(Step * 0.9f, Step);
				if (Done()) { return true; }
			}
			return false;
		}
		void Run(float Seconds) const { RunUntil(Seconds, [] { return false; }); }
	};
}

ENEMY_MELEE_TEST(FEnemyMeleeStaggerTest, "Stagger")
bool FEnemyMeleeStaggerTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMeleeTests;
	{
		const FDuel Test(130.f);
		Test.Crowbar();
		TestEqual(TEXT("Damage"), Test.Hurt(), 12.f);
		TestFalse(TEXT("One hit of the crowbar is not enough"), Test.State->IsHitStaggering());
		Test.Run(0.5f);
		const FVector Before = Test.Enemy->GetActorLocation();
		const float Yaw = Test.Enemy->GetActorRotation().Yaw;
		Test.Crowbar();
		TestTrue(TEXT("The second one is"), Test.State->IsHitStaggering());
		Test.Run(0.4f);
		const FVector Way = Test.Enemy->GetActorLocation() - Before;
		AddInfo(FString::Printf(TEXT("Crowbar pushes %s"), *Way.ToCompactString()));
		TestTrue(TEXT("Pushed away from the player"), Way.X < -25.f && Way.X > -50.f && FMath::Abs(Way.Y) < 5.f);
		TestTrue(TEXT("Without turning around"), FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, static_cast<float>(Test.Enemy->GetActorRotation().Yaw))) < 20.f);
		Test.Run(0.5f);
		TestFalse(TEXT("Over"), Test.State->IsHitStaggering());
		for (int32 Index = 0; Index < 4; ++Index) { Test.Crowbar(); Test.Run(0.5f); TestFalse(TEXT("Not again so soon"), Test.State->IsHitStaggering()); }
		Test.Run(1.5f);
		Test.Crowbar();
		Test.Run(0.4f);
		Test.Crowbar();
		TestTrue(TEXT("Later it works again"), Test.State->IsHitStaggering());
	}
	{
		const FDuel Test(130.f);
		const FVector Before = Test.Enemy->GetActorLocation();
		Test.Wrench();
		TestTrue(TEXT("The wrench does it at once"), Test.State->IsHitStaggering());
		Test.Run(0.4f);
		AddInfo(FString::Printf(TEXT("Wrench pushes %.0f cm"), FVector::Dist2D(Before, Test.Enemy->GetActorLocation())));
	}
	{
		// Too long between the two.
		const FDuel Test(130.f);
		Test.Crowbar();
		Test.Run(3.5f);
		Test.Crowbar();
		TestFalse(TEXT("The first hit is forgotten"), Test.State->IsHitStaggering());
	}
	return true;
}

ENEMY_MELEE_TEST(FEnemyMeleeImmuneTest, "Immune")
bool FEnemyMeleeImmuneTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMeleeTests;
	const FDuel Test(130.f);
	FEnemyMeleeSettings Settings;
	Settings.Response = EEnemyMeleeResponse::Immune;
	Test.State->SetMeleeSettings(Settings);
	const FVector Before = Test.Enemy->GetActorLocation();
	for (int32 Index = 0; Index < 3; ++Index) { Test.Wrench(); }
	TestEqual(TEXT("No damage"), Test.Hurt(), 0.f);
	TestFalse(TEXT("No stagger"), Test.State->IsHitStaggering());
	Test.Scope.Tick(0.1f);
	TestTrue(TEXT("Not pushed"), FVector::Dist2D(Before, Test.Enemy->GetActorLocation()) < 3.f);
	Test.Shoot(50.f);
	TestEqual(TEXT("Bullets still hurt"), Test.Hurt(), 50.f);

	// And the weapon bounces off.
	const FDuel Real(140.f);
	Real.State->SetMeleeSettings(Settings);
	UInventorySystemComponent* Inventory = Real.Scope.Player->GetInventorySystemComponent();
	Inventory->TryStorePickup(Real.Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
		LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Crowbar.BP_PickUp_Crowbar_C")), FVector(140.f, 300.f, 0.f), FRotator::ZeroRotator, true));
	Real.Scope.Tick(3.f);
	AMeleeWeapon* Weapon = Inventory->GetHeldMeleeWeapon();
	if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
	// It walked around meanwhile.
	Real.State->SetComponentTickEnabled(false);
	Real.Enemy->GetCharacterMovement()->StopMovementImmediately();
	Real.Enemy->SetActorLocation(FVector(0.f, 0.f, 22.f));
	Weapon->PressAttack();
	float Time = 0.f;
	while (Weapon->GetState() == EMeleeWeaponState::Swinging && Time < 3.f) { Real.Scope.Tick(0.01f, 0.02f); Time += 0.02f; }
	AddInfo(FString::Printf(TEXT("Swing against an immune Enemy: %.2f s"), Time));
	TestTrue(TEXT("0.35 s longer"), FMath::IsNearlyEqual(Time, 0.95f, 0.05f));
	return true;
}

ENEMY_MELEE_TEST(FEnemyMeleeNoFleeTest, "NoFlee")
bool FEnemyMeleeNoFleeTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMeleeTests;
	const auto Flees = [](const FDuel& Test) { return Test.State->GetCurrentState() == EEnemyStateType::Flee; };
	{
		const FDuel Test(130.f);
		Test.Fight();
		const float Blow = Test.Enemy->GetMaxHealth() * 0.08f;
		for (int32 Index = 0; Index < 11 && !Flees(Test); ++Index) { Test.Hit(Blow, 1.f, 250.f); Test.Run(0.1f); }
		AddInfo(FString::Printf(TEXT("Health %.0f of %.0f"), Test.Enemy->GetCurrentHealth(), Test.Enemy->GetMaxHealth()));
		TestFalse(TEXT("Melee weapons never make it flee"), Flees(Test));
	}
	{
		const FDuel Test(130.f);
		Test.Fight();
		for (int32 Index = 0; Index < 11 && !Flees(Test); ++Index) { Test.Shoot(Test.Enemy->GetMaxHealth() * 0.08f); Test.Run(0.1f); }
		TestTrue(TEXT("Bullets do, as before"), Flees(Test));
	}
	return true;
}

ENEMY_MELEE_TEST(FEnemyMeleeInterruptTest, "Interrupt")
bool FEnemyMeleeInterruptTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMeleeTests;
	const FDuel Test(130.f);
	Test.Fight();
	if (!TestTrue(TEXT("Attacks"), Test.RunUntil(3.f, [&] { return Test.State->IsStriking(); }))) { return false; }
	const float Health = Test.PlayerHealth();
	Test.Run(0.2f);
	Test.Wrench();
	const float At = Test.Now();
	TestFalse(TEXT("The blow is lost"), Test.State->IsStriking());
	Test.Run(0.7f);
	TestEqual(TEXT("No damage"), Test.PlayerHealth(), Health);
	if (!TestTrue(TEXT("Attacks again"), Test.RunUntil(5.f, [&] { return Test.State->IsStriking(); }))) { return false; }
	AddInfo(FString::Printf(TEXT("Next blow %.2f s after the hit"), Test.Now() - At));
	TestTrue(TEXT("After the whole wait"), Test.Now() - At >= Test.State->GetAttackCooldown() - 0.05f);
	return true;
}

ENEMY_MELEE_TEST(FEnemyMeleeBlockTest, "Block")
bool FEnemyMeleeBlockTest::RunTest(const FString& Parameters)
{
	using namespace EnemyMeleeTests;
	const FDuel Test(130.f);
	ACharacterPlayer* Player = Test.Scope.Player;
	UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
	Inventory->TryStorePickup(Test.Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
		LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Crowbar.BP_PickUp_Crowbar_C")), FVector(130.f, 300.f, 0.f), FRotator::ZeroRotator, true));
	Test.Scope.Tick(3.f);
	AMeleeWeapon* Weapon = Inventory->GetHeldMeleeWeapon();
	if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
	Player->GetHealthComponent()->Heal(1000.f);
	Player->GetStaminaComponent()->ResetStamina();
	Weapon->PressGuard();
	Test.Fight();
	const float Health = Test.PlayerHealth();
	if (!TestTrue(TEXT("Is hit"), Test.RunUntil(4.f, [&] { return Test.PlayerHealth() < Health; }))) { return false; }
	const float At = Test.Now();
	AddInfo(FString::Printf(TEXT("Damage %.1f"), Health - Test.PlayerHealth()));
	TestTrue(TEXT("Most of it is blocked"), FMath::IsNearlyEqual(Health - Test.PlayerHealth(), Test.Enemy->AttackDamage * 0.3f, 0.05f));
	Test.RunUntil(1.f, [&] { return !Test.State->IsStriking(); });
	if (!TestTrue(TEXT("Attacks again"), Test.RunUntil(4.f, [&] { return Test.State->IsStriking(); }))) { return false; }
	AddInfo(FString::Printf(TEXT("Next blow begins %.2f s after the block"), Test.Now() - At));
	TestTrue(TEXT("The wait counts from the block"), FMath::IsNearlyEqual(Test.Now() - At, Test.State->GetAttackCooldown(), 0.15f));
	return true;
}

#endif
