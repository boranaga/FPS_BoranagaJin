// FPS.EnemyAI.Gas.*: a sudden burst of gas from a pipe (Docs/EnemyAI_Design.md 12.21).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Objects/Gas/GasJet.h"
#include "Objects/Gas/GasPipe.h"

#define GAS_BURST_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Gas." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace GasBurstTests
{
	using namespace ThrowableTests;

	AGasPipe* SpawnPipe(const FScope& Scope) { return SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector(0.f, 0.f, -50.f)); }

	/** A bullet into the side of the pipe that faces +X. The gas shoots out along +X. */
	void Shoot(const FScope& Scope, AGasPipe* Pipe, float Y = 0.f, float Z = -20.f)
	{
		FHitResult Hit;
		Scope.World->LineTraceSingleByChannel(Hit, FVector(56.f, Y, Z), FVector(0.f, Y, Z), ECC_Visibility);
		FDamageParams Bullet;
		Bullet.DamageAmount = 5.f;
		Bullet.DamageType = EGameDamageType::Bullet;
		Bullet.DamageCauser = Scope.Player;
		Pipe->ReceiveDamageAtHit(Bullet, Hit);
	}

	UEnemyStateMachineComponent* Chase(const FScope& Scope, AEnemyBase* Enemy)
	{
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->SetTarget(Scope.Player);
		State->OnTargetFound();
		State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		return State;
	}

	bool InJet(const AEnemyBase* Enemy)
	{
		const FGasJet Jet{ FVector(50.f, 0.f, -20.f), FVector::ForwardVector, 250.f, 3.f, FMath::Tan(FMath::DegreesToRadians(13.f)) };
		return Jet.Touches(Enemy->GetActorLocation(), Enemy->GetSimpleCollisionHalfHeight(), Enemy->GetSimpleCollisionRadius());
	}
}

GAS_BURST_TEST(FEnemyGasPanicTest, "Panic")
bool FEnemyGasPanicTest::RunTest(const FString& Parameters)
{
	using namespace GasBurstTests;
	const FScope Scope(FVector(1200.f, 0.f, 0.f), 180.f);
	BuildNavigation(Scope);
	AGasPipe* Pipe = SpawnPipe(Scope);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(150.f, 0.f, 0.f), 0.f);
	TickWithNavigation(Scope, 0.3f, [] {});
	Enemy->SetActorLocation(FVector(150.f, 0.f, 0.f));
	UEnemyStateMachineComponent* State = Chase(Scope, Enemy);
	TestTrue(TEXT("Sees the player before"), State->IsTargetCurrentlyVisible());
	const FVector Start = Enemy->GetActorLocation();
	Shoot(Scope, Pipe);
	TestEqual(TEXT("Leaking"), Pipe->GetHoleCount(), 1);

	float Time = 0.f, Hit = -1.f, PanicEnd = -1.f, Left = -1.f, BlindEnd = -1.f, FlinchMove = 0.f, SeenAgain = -1.f;
	bool bSawWhileBlind = false, bChaseAfter = false;
	FVector HitLocation = Start;
	TickWithNavigation(Scope, 5.f, [&]
	{
		Time += 0.05f;
		if (Hit < 0.f && State->IsGasPanicking()) { Hit = Time; HitLocation = Enemy->GetActorLocation(); }
		if (Hit < 0.f) { return; }
		if (Time - Hit < 0.45f) { FlinchMove = FMath::Max(FlinchMove, static_cast<float>(FVector::Dist2D(HitLocation, Enemy->GetActorLocation()))); }
		if (Left < 0.f && !InJet(Enemy)) { Left = Time - Hit; }
		if (PanicEnd < 0.f && !State->IsGasPanicking()) { PanicEnd = Time - Hit; }
		if (BlindEnd < 0.f && !State->IsGasBlind()) { BlindEnd = Time - Hit; }
		bSawWhileBlind |= State->IsGasBlind() && State->IsTargetCurrentlyVisible();
		if (SeenAgain < 0.f && State->IsTargetCurrentlyVisible()) { SeenAgain = Time - Hit; }
		bChaseAfter |= PanicEnd >= 0.f && State->GetCurrentState() == EEnemyStateType::Chase;
	});
	AddInfo(FString::Printf(TEXT("hit %.2f, flinch %.0f cm, left the jet %.2f, panic %.2f, blind %.2f, seen again %.2f, health %.0f"),
		Hit, FlinchMove, Left, PanicEnd, BlindEnd, SeenAgain, Enemy->GetCurrentHealth()));
	TestTrue(TEXT("Surprised at once"), Hit >= 0.f && Hit <= 0.3f);
	TestTrue(TEXT("Stands still first"), FlinchMove < 20.f);
	TestTrue(TEXT("Then leaves the jet"), Left > 0.4f && Left < 1.6f);
	TestTrue(TEXT("Panics 1.5 s"), FMath::IsNearlyEqual(PanicEnd, 1.5f, 0.11f));
	TestTrue(TEXT("Blind 3 s"), FMath::IsNearlyEqual(BlindEnd, 3.f, 0.11f));
	TestFalse(TEXT("Sees nothing meanwhile"), bSawWhileBlind);
	TestTrue(TEXT("Goes on chasing"), bChaseAfter);

	// Again while the cooldown runs, and once it is over.
	for (const bool bLater : { false, true })
	{
		if (bLater) { Scope.Tick(4.f); }
		Enemy->SetActorLocation(FVector(150.f, 0.f, 0.f));
		Shoot(Scope, Pipe, bLater ? 20.f : -20.f);
		bool bPanicked = false;
		for (int32 Step = 0; Step < 8; ++Step)
		{
			Scope.Tick(0.05f);
			bPanicked |= State->IsGasPanicking();
		}
		TestEqual(TEXT("Cooldown"), bPanicked, bLater);
	}
	return true;
}

GAS_BURST_TEST(FEnemyGasSightTest, "SightReturns")
bool FEnemyGasSightTest::RunTest(const FString& Parameters)
{
	using namespace GasBurstTests;
	// The Enemy of the game with its real senses. The bullet is heard too, as in the game.
	UClass* Class = LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C"));
	if (!TestNotNull(TEXT("Enemy class"), Class)) { return false; }
	const FScope Scope(FVector(1500.f, 0.f, 0.f), 180.f);
	Scope.World->CreateAISystem();
	BuildNavigation(Scope);
	AGasPipe* Pipe = SpawnPipe(Scope);
	AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(Class, FTransform(FVector(160.f, 0.f, 0.f)));
	if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	float Seen = -1.f, Time = 0.f;
	TickWithNavigation(Scope, 1.5f, [&]
	{
		Time += 0.05f;
		if (Seen < 0.f && State->IsTargetCurrentlyVisible()) { Seen = Time; }
	});
	if (!TestTrue(TEXT("Sees the player by itself"), Seen >= 0.f)) { return false; }
	Enemy->SetActorLocation(FVector(180.f, 0.f, Enemy->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
	Scope.Tick(0.05f);
	Shoot(Scope, Pipe);
	State->NotifyProjectileImpactHeard(FVector(50.f, 0.f, -20.f), -FVector::ForwardVector, 1.f, 2000.f, true, Scope.Player);

	FString Log;
	float Hit = -1.f, Again = -1.f;
	bool bSawWhileBlind = false, bChased = false;
	EEnemyStateType Last = EEnemyStateType::Dead;
	Time = 0.f;
	TickWithNavigation(Scope, 6.f, [&]
	{
		Time += 0.05f;
		if (Hit < 0.f && State->IsGasPanicking()) { Hit = Time; }
		if (State->GetCurrentState() != Last)
		{
			Last = State->GetCurrentState();
			Log += FString::Printf(TEXT(" %.2f %s"), Time, *StaticEnum<EEnemyStateType>()->GetNameStringByValue(static_cast<int64>(Last)));
		}
		if (Hit < 0.f) { return; }
		bSawWhileBlind |= State->IsGasBlind() && State->IsTargetCurrentlyVisible();
		if (Again < 0.f && !State->IsGasBlind() && State->IsTargetCurrentlyVisible()) { Again = Time - Hit; }
		bChased |= Again >= 0.f && (Last == EEnemyStateType::Chase || Last == EEnemyStateType::Attack);
	});
	AddInfo(FString::Printf(TEXT("first seen %.2f, hit %.2f, seen again %.2f, at %s, states:%s"), Seen, Hit, Again, *Enemy->GetActorLocation().ToCompactString(), *Log));
	TestTrue(TEXT("Surprised"), Hit >= 0.f);
	TestFalse(TEXT("Sees nothing meanwhile"), bSawWhileBlind);
	TestTrue(TEXT("Sees the player again"), Again >= 2.9f && Again < 5.f);
	TestTrue(TEXT("Attacks again"), bChased);
	return true;
}

GAS_BURST_TEST(FEnemyGasRulesTest, "Rules")
bool FEnemyGasRulesTest::RunTest(const FString& Parameters)
{
	using namespace GasBurstTests;
	// 0: in the jet, 1: beside it, 2: too far, 3: behind a wall, 4: steps into an old leak, 5: turned off, 6: supply cut
	for (int32 Case = 0; Case < 7; ++Case)
	{
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		AGasPipe* Pipe = SpawnPipe(Scope);
		if (Case == 3) { Scope.SpawnBox(FVector(100.f, 0.f, 0.f), FVector(10.f, 600.f, 400.f)); }
		if (Case == 6) { Pipe->SetGasSupplyEnabled(false); }
		const FVector InFront(170.f, 0.f, 0.f);
		const FVector Place = Case == 1 ? FVector(120.f, 200.f, 0.f) : Case == 2 ? FVector(420.f, 0.f, 0.f) : Case == 4 ? FVector(900.f, 600.f, 0.f) : InFront;
		AEnemyBase* Enemy = Scope.SpawnEnemy(Place, 0.f);
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		if (Case == 5) { *FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bReactToGasBurst"))->ContainerPtrToValuePtr<bool>(State) = false; }
		Shoot(Scope, Pipe);
		TestEqual(TEXT("Leaking"), Pipe->GetHoleCount(), 1);
		if (Case == 4) { Scope.Tick(1.3f); Enemy->SetActorLocation(InFront); }
		bool bPanicked = false, bBlind = false;
		for (int32 Step = 0; Step < 10; ++Step)
		{
			Scope.Tick(0.05f);
			bPanicked |= State->IsGasPanicking();
			bBlind |= State->IsGasBlind();
		}
		AddInfo(FString::Printf(TEXT("case %d: panic %d, blind %d"), Case, bPanicked, bBlind));
		TestTrue(FString::Printf(TEXT("Case %d"), Case), bPanicked == (Case == 0) && bBlind == (Case == 0));
		if (Case != 0) { continue; }

		// A flashbang during the panic takes over, and everything ends.
		State->ApplyFlashBlind(1.f, true);
		TestTrue(TEXT("Only the flash is left"), State->IsFlashStunned() && !State->IsGasPanicking());
		Scope.Tick(3.5f);
		TestFalse(TEXT("It recovers"), State->IsFlashStunned() || State->IsGasPanicking() || State->IsGasBlind());
	}

	// Death during the panic.
	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	AGasPipe* Pipe = SpawnPipe(Scope);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(170.f, 0.f, 0.f), 0.f);
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	Shoot(Scope, Pipe);
	Scope.Tick(0.3f);
	TestTrue(TEXT("Panics"), State->IsGasPanicking());
	FDamageParams Kill;
	Kill.DamageAmount = 100000.f;
	Kill.DamageType = EGameDamageType::Bullet;
	Enemy->ReceiveDamage(Kill);
	Scope.Tick(0.2f);
	TestTrue(TEXT("Dies"), Enemy->IsDead() && State->GetCurrentState() == EEnemyStateType::Dead);
	return true;
}

#undef GAS_BURST_TEST

#endif
