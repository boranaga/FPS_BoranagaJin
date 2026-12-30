// FPS.EnemyAI.AimDodge.*: steps out of the line of the player's gun (Docs/EnemyAI_Design.md 12.27).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Items/Weapons/Weapon.h"

#define AIM_DODGE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.AimDodge." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace AimDodgeTests
{
	using namespace ThrowableTests;

	/** The player picks up a rifle and holds it. */
	AWeapon* GiveRifle(const FScope& Scope)
	{
		UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
		AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C")), Scope.Player->GetActorLocation(), FRotator::ZeroRotator, true);
		if (!PickUp || Inventory->TryStorePickup(PickUp) != EPickupResult::Stored) { return nullptr; }
		if (!Inventory->GetHeldWeapon()) { Inventory->SelectQuickSlot(0); }
		Scope.Tick(3.f); // Until it is ready to shoot
		return Inventory->GetHeldWeapon();
	}

	/** Points the camera, and so the gun, at a place beside the middle of the Enemy. */
	void Aim(const FScope& Scope, const AEnemyBase* Enemy, float Beside = 0.f)
	{
		UCameraComponent* Camera = Scope.Player->GetCameraComponent();
		const FVector ToEnemy = (Enemy->GetActorLocation() - Camera->GetComponentLocation()).GetSafeNormal2D();
		const FVector Target = Enemy->GetActorLocation() + FVector(-ToEnemy.Y, ToEnemy.X, 0.f) * Beside;
		Camera->SetWorldRotation((Target - Camera->GetComponentLocation()).Rotation());
	}

	UEnemyStateMachineComponent* See(const FScope& Scope, AEnemyBase* Enemy, EEnemyStateType NewState)
	{
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->SetTarget(Scope.Player);
		State->OnTargetFound();
		State->RequestStateTransition(NewState, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		return State;
	}

	/** The world has no perception, so the controller would lose the player again. */
	void KeepSeeing(UEnemyStateMachineComponent* State) { if (!State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); } }

	/** Distance of the Enemy from the line of the gun, seen from above. */
	float OffLine(const FVector& Origin, const FVector& Direction, const AEnemyBase* Enemy)
	{
		return FMath::Abs(FVector::CrossProduct(Direction.GetSafeNormal2D(), (Enemy->GetActorLocation() - Origin)).Z);
	}
}

AIM_DODGE_TEST(FEnemyAimDodgeStepTest, "Step")
bool FEnemyAimDodgeStepTest::RunTest(const FString& Parameters)
{
	using namespace AimDodgeTests;
	for (const bool bDownSights : { false, true })
	{
		const FScope Scope(FVector::ZeroVector);
		BuildNavigation(Scope);
		AWeapon* Rifle = GiveRifle(Scope);
		if (!TestNotNull(TEXT("Rifle in the hands"), Rifle)) { return false; }
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(2600.f, 0.f, 0.f), 180.f);
		TickWithNavigation(Scope, 0.5f, [] {});
		UEnemyStateMachineComponent* State = See(Scope, Enemy, EEnemyStateType::Chase);
		if (bDownSights) { Rifle->ZoomIn(); }
		TestEqual(TEXT("Aims down sights"), Rifle->IsAiming(), bDownSights);

		float Time = 0.f, Began = -1.f, Ended = -1.f, Again = -1.f, Off = 0.f;
		bool bWasDodging = false, bChasing = true;
		int32 Dodges = 0;
		FVector Origin = FVector::ZeroVector, Direction = FVector::ForwardVector;
		TickWithNavigation(Scope, 4.f, [&]
		{
			Time += 0.05f;
			KeepSeeing(State);
			const bool bDodging = State->IsAimDodging();
			if (bDodging && !bWasDodging)
			{
				if (++Dodges == 1) { Began = Time; }
				else if (Dodges == 2) { Again = Time; }
			}
			if (!bDodging && bWasDodging && Ended < 0.f) { Ended = Time; Off = OffLine(Origin, Direction, Enemy); }
			bWasDodging = bDodging;
			bChasing &= State->GetCurrentState() == EEnemyStateType::Chase;
			// Follows the Enemy like a perfect player, but holds still while it steps aside.
			if (bDodging) { return; }
			Aim(Scope, Enemy);
			Origin = Scope.Player->GetCameraComponent()->GetComponentLocation();
			Direction = Scope.Player->GetCameraComponent()->GetForwardVector();
		});
		AddInfo(FString::Printf(TEXT("sights %d: dodges at %.2f, ends %.2f, %.0f cm off the line, again %.2f, %d dodges, at %s"),
			bDownSights, Began, Ended, Off, Again, Dodges, *Enemy->GetActorLocation().ToCompactString()));
		const float Notice = bDownSights ? 0.25f : 0.5f;
		TestTrue(TEXT("Reacts after the notice time"), Began >= Notice && Began <= Notice + 0.16f);
		TestTrue(TEXT("Leaves the line"), Off >= 150.f && Off <= 450.f);
		TestTrue(TEXT("Quickly"), Ended - Began <= 1.25f);
		TestTrue(TEXT("Leaves 2 s to shoot"), Again < 0.f || Again - Ended >= 2.f);
		TestTrue(TEXT("Dodges again later"), Dodges >= 2 || State->GetCurrentState() != EEnemyStateType::Chase ||
			FVector::Dist2D(Enemy->GetActorLocation(), Scope.Player->GetActorLocation()) < 400.f);
		TestTrue(TEXT("Goes on toward the player"), Enemy->GetActorLocation().X < 2000.f);
	}
	return true;
}

AIM_DODGE_TEST(FEnemyAimDodgeRulesTest, "Rules")
bool FEnemyAimDodgeRulesTest::RunTest(const FString& Parameters)
{
	using namespace AimDodgeTests;
	struct FCase { const TCHAR* Name; bool bDodges; };
	const FCase Cases[] = { { TEXT("aimed at"), true }, { TEXT("just beside the body"), true }, { TEXT("well beside the body"), false }, { TEXT("not seen by the Enemy"), false },
		{ TEXT("wall between"), false }, { TEXT("no gun"), false }, { TEXT("in attack range"), false }, { TEXT("turned off"), false }, { TEXT("too far"), false },
		{ TEXT("fleeing"), false }, { TEXT("gun put away"), false }, { TEXT("observing"), true }, { TEXT("investigating"), true } };
	for (int32 Case = 0; Case < UE_ARRAY_COUNT(Cases); ++Case)
	{
		const FScope Scope(FVector::ZeroVector);
		if (Case == 4) { Scope.SpawnBox(FVector(500.f, 0.f, 0.f), FVector(20.f, 1000.f, 600.f)); }
		BuildNavigation(Scope);
		if (Case != 5 && !TestNotNull(TEXT("Rifle in the hands"), GiveRifle(Scope))) { return false; }
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(Case == 6 ? 190.f : Case == 8 ? 3600.f : 1500.f, 0.f, 0.f), 180.f);
		TickWithNavigation(Scope, 0.5f, [] {});
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		if (Case == 7) { *FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(State) = false; }
		if (Case == 11) { *FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = true; }
		if (Case == 12) { State->SetLastHeardLocation(FVector(1500.f, 900.f, 0.f)); }
		See(Scope, Enemy, Case == 9 ? EEnemyStateType::Flee : Case == 11 ? EEnemyStateType::Observe : Case == 12 ? EEnemyStateType::Investigate : EEnemyStateType::Chase);
		if (Case == 3) { State->OnTargetMissed(); }
		if (Case == 10) { Scope.Player->GetInventorySystemComponent()->SetGameplayItemInputBlockedByCarry(true); }
		const FString Before = StateName(Enemy);
		bool bDodged = false;
		TickWithNavigation(Scope, 0.8f, [&]
		{
			if (Case != 3) { KeepSeeing(State); }
			Aim(Scope, Enemy, Case == 1 ? 70.f : Case == 2 ? 200.f : 0.f);
			bDodged |= State->IsAimDodging();
		});
		AddInfo(FString::Printf(TEXT("%s: dodged %d, %s -> %s"), Cases[Case].Name, bDodged, *Before, *StateName(Enemy)));
		TestEqual(Cases[Case].Name, bDodged, Cases[Case].bDodges);
	}
	return true;
}

AIM_DODGE_TEST(FEnemyAimDodgeCoverTest, "Cover")
bool FEnemyAimDodgeCoverTest::RunTest(const FString& Parameters)
{
	using namespace AimDodgeTests;
	// A pillar on one side only. The Enemy goes behind it, whichever side it would have liked.
	for (const float Side : { 1.f, -1.f, 1.f, -1.f })
	{
		const FScope Scope(FVector::ZeroVector);
		Scope.SpawnBox(FVector(1150.f, 270.f * Side, 50.f), FVector(60.f, 260.f, 300.f));
		BuildNavigation(Scope);
		if (!TestNotNull(TEXT("Rifle in the hands"), GiveRifle(Scope))) { return false; }
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(1300.f, 0.f, 0.f), 180.f);
		TickWithNavigation(Scope, 0.5f, [] {});
		*FindFProperty<FFloatProperty>(UEnemyStateMachineComponent::StaticClass(), TEXT("ChaseMovementSpeed"))->ContainerPtrToValuePtr<float>(Enemy->GetStateMachineComponent()) = 1.f; // Keeps its place
		UEnemyStateMachineComponent* State = See(Scope, Enemy, EEnemyStateType::Chase);
		bool bDodged = false, bDone = false;
		FVector End = FVector::ZeroVector;
		TickWithNavigation(Scope, 2.f, [&]
		{
			KeepSeeing(State);
			if (State->IsAimDodging()) { bDodged = true; }
			else if (bDodged && !bDone) { bDone = true; End = Enemy->GetActorLocation(); }
			if (!bDodged) { Aim(Scope, Enemy); }
		});
		AddInfo(FString::Printf(TEXT("pillar at %.0f: ends at %s"), 270.f * Side, *End.ToCompactString()));
		TestTrue(TEXT("Behind the pillar"), bDone && End.Y * Side > 100.f);
	}
	return true;
}

AIM_DODGE_TEST(FEnemyAimDodgeInterruptTest, "Interrupt")
bool FEnemyAimDodgeInterruptTest::RunTest(const FString& Parameters)
{
	using namespace AimDodgeTests;
	// 0: flashbang, 1: flight, 2: death, in the middle of a dodge
	for (int32 Case = 0; Case < 3; ++Case)
	{
		const FScope Scope(FVector::ZeroVector);
		BuildNavigation(Scope);
		if (!TestNotNull(TEXT("Rifle in the hands"), GiveRifle(Scope))) { return false; }
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(1500.f, 0.f, 0.f), 180.f);
		TickWithNavigation(Scope, 0.5f, [] {});
		UEnemyStateMachineComponent* State = See(Scope, Enemy, EEnemyStateType::Chase);
		for (int32 Step = 0; Step < 30 && !State->IsAimDodging(); ++Step) { KeepSeeing(State); Aim(Scope, Enemy); Scope.Tick(0.05f); }
		TestTrue(TEXT("Dodges"), State->IsAimDodging());
		if (Case == 0) { State->ApplyFlashBlind(1.f, true); }
		if (Case == 1) { State->RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::DamageFlee, EEnemyTransitionPriority::Survival); }
		if (Case == 2)
		{
			FDamageParams Kill;
			Kill.DamageAmount = 100000.f;
			Kill.DamageType = EGameDamageType::Bullet;
			Enemy->ReceiveDamage(Kill);
		}
		Scope.Tick(0.1f);
		TestFalse(FString::Printf(TEXT("Case %d ends the dodge"), Case), State->IsAimDodging());
		if (Case == 0) { TestTrue(TEXT("Stunned"), State->IsFlashStunned()); Scope.Tick(1.2f); TestFalse(TEXT("Recovers"), State->IsFlashStunned()); }
		if (Case == 2) { TestTrue(TEXT("Dead"), State->GetCurrentState() == EEnemyStateType::Dead); }
	}
	return true;
}

AIM_DODGE_TEST(FEnemyAimDodgeSensesTest, "Senses")
bool FEnemyAimDodgeSensesTest::RunTest(const FString& Parameters)
{
	using namespace AimDodgeTests;
	// The Enemy of the game with its real senses and strategy. 0: faces the player, 1: turned away
	UClass* Class = LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C"));
	if (!TestNotNull(TEXT("Enemy class"), Class)) { return false; }
	for (const bool bAway : { false, true })
	{
		const FScope Scope(FVector::ZeroVector);
		Scope.World->CreateAISystem();
		BuildNavigation(Scope);
		if (!TestNotNull(TEXT("Rifle in the hands"), GiveRifle(Scope))) { return false; }
		AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(Class, FTransform(FRotator(0.f, bAway ? 0.f : 180.f, 0.f), FVector(1500.f, 0.f, 0.f)));
		if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		float Time = 0.f, Seen = -1.f, Dodge = -1.f;
		int32 Dodges = 0;
		bool bWas = false, bBlindDodge = false;
		FString Log;
		EEnemyStateType Last = EEnemyStateType::Dead;
		TickWithNavigation(Scope, bAway ? 1.5f : 8.f, [&]
		{
			Time += 0.05f;
			Aim(Scope, Enemy);
			if (Seen < 0.f && State->IsTargetCurrentlyVisible()) { Seen = Time; }
			const bool bIs = State->IsAimDodging();
			if (bIs && !bWas)
			{
				++Dodges;
				bBlindDodge |= Seen < 0.f;
				if (Dodge < 0.f) { Dodge = Time; }
				Log += FString::Printf(TEXT(" %.2f dodge"), Time);
			}
			bWas = bIs;
			if (State->GetCurrentState() != Last)
			{
				Last = State->GetCurrentState();
				Log += FString::Printf(TEXT(" %.2f %s"), Time, *StateName(Enemy));
			}
		});
		AddInfo(FString::Printf(TEXT("away %d: seen %.2f, first dodge %.2f, %d dodges, at %s:%s"), bAway, Seen, Dodge, Dodges, *Enemy->GetActorLocation().ToCompactString(), *Log));
		TestFalse(TEXT("Never without seeing the player"), bBlindDodge);
		if (bAway) { TestEqual(TEXT("Knows nothing of a gun behind its back"), Dodges, 0); }
		else { TestTrue(TEXT("Dodges"), Dodge >= 0.f); }
	}
	return true;
}

#undef AIM_DODGE_TEST

#endif
