// FPS.Throwable.Molotov.*: the bottle, the fire on the floor, oxygen, gas and the Enemy (Docs/ThrowableWeapon_Analysis.md 13).

#include "ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/BurnStatusComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyPatrolPoint.h"
#include "Components/BoxComponent.h"
#include "HAL/PlatformProcess.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Room.h"

using namespace ThrowableTests;

namespace MolotovTests
{
	constexpr float FloorZ = -100.f;

	AFireZone* StartFire(const FScope& Scope, const FVector& Location, float Duration = 10.f, float Radius = 300.f)
	{
		FFireZoneParams Params;
		Params.Radius = Radius;
		Params.Duration = Duration;
		return AFireZone::Start(Scope.World, FVector(Location.X, Location.Y, FloorZ), Params);
	}

	AFireZone* FindFire(const FScope& Scope)
	{
		TActorIterator<AFireZone> It(Scope.World);
		return It ? *It : nullptr;
	}

	AThrowableWeaponProjectile* Throw(const FScope& Scope, const FVector& From, const FVector& Direction)
	{
		AThrowableWeaponProjectile* Projectile = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Molotov")), From, Direction.Rotation());
		Projectile->InitProjectile(Scope.Player, nullptr);
		Projectile->LaunchProjectile(From, Direction, 1000.f);
		return Projectile;
	}

	ARoom* SpawnRoom(const FScope& Scope, const FVector& HalfExtent = FVector(600.f, 550.f, 150.f))
	{
		ARoom* Room = Scope.World->SpawnActorDeferred<ARoom>(ARoom::StaticClass(), FTransform(FVector(0.f, 0.f, 50.f)));
		for (UActorComponent* Component : Room->GetComponents())
		{
			if (Component->GetName() == TEXT("RoomBounds")) { CastChecked<UBoxComponent>(Component)->SetBoxExtent(HalfExtent); }
		}
		Room->FinishSpawning(FTransform(FVector(0.f, 0.f, 50.f)));
		return Room;
	}

	template <typename T>
	T* SpawnObject(const FScope& Scope, UClass* Class, const FVector& Location)
	{
		const FTransform Transform(Location);
		T* Object = Scope.World->SpawnActorDeferred<T>(Class, Transform);
		UStaticMeshComponent* Mesh = Object->template FindComponentByClass<UStaticMeshComponent>();
		if (Mesh && !Mesh->GetStaticMesh()) { Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))); }
		*FindFProperty<FFloatProperty>(ADestructibleObject::StaticClass(), TEXT("MaxHealth"))->ContainerPtrToValuePtr<float>(Object) = 500.f; // Outlives the test
		Object->FinishSpawning(Transform);
		return Object;
	}

	struct FSettingsScope
	{
		const bool bOld = GetDefault<UFireSettings>()->bEnableGasExplosion;
		explicit FSettingsScope(bool bEnabled) { GetMutableDefault<UFireSettings>()->bEnableGasExplosion = bEnabled; }
		~FSettingsScope() { GetMutableDefault<UFireSettings>()->bEnableGasExplosion = bOld; }
	};

	/** NavMesh over the whole test world. */
	void BuildNavigation(const FScope& Scope)
	{
		FNavigationSystem::AddNavigationSystemToWorld(*Scope.World, FNavigationSystemRunMode::GameMode);
		UNavigationSystemV1* Navigation = UNavigationSystemV1::GetCurrent(Scope.World);
		Navigation->bWholeWorldNavigable = true;
		// The boxes were there before the navigation system.
		for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It) { UNavigationSystemV1::UpdateActorAndComponentsInNavOctree(**It); }
		Navigation->Build();
	}

	/** The NavMesh is rebuilt by worker threads, which need real time. */
	void TickWithNavigation(const FScope& Scope, float Seconds, TFunctionRef<void()> Each)
	{
		for (float Time = 0.f; Time < Seconds; Time += 0.05f)
		{
			Scope.Tick(0.05f);
			FPlatformProcess::Sleep(0.003f);
			Each();
		}
	}

	AEnemyBase* SpawnPatrol(const FScope& Scope, const FVector& Start, const FVector& Goal)
	{
		AEnemyBase* Enemy = Scope.SpawnEnemy(Start, 0.f);
		AEnemyPatrolPoint* Point = Scope.Spawn<AEnemyPatrolPoint>(AEnemyPatrolPoint::StaticClass(), FTransform::Identity);
		// The class has no root of its own, so it would stay at the origin.
		Point->SetRootComponent(NewObject<USceneComponent>(Point));
		Point->SetActorLocation(Goal);
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->GetClass()->FindPropertyByName(TEXT("PatrolPoints"))->ContainerPtrToValuePtr<TArray<AEnemyPatrolPoint*>>(State)->Add(Point);
		State->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death);
		return Enemy;
	}

	FString StateName(const AEnemyBase* Enemy) { return StaticEnum<EEnemyStateType>()->GetNameStringByValue(static_cast<int64>(Enemy->GetStateMachineComponent()->GetCurrentState())); }
}

using namespace MolotovTests;

THROWABLE_TEST(FMolotovBreakTest, "Molotov.Breaks")
bool FMolotovBreakTest::RunTest(const FString& Parameters)
{
	{
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		AThrowableWeaponProjectile* Bottle = Throw(Scope, FVector(0.f, 0.f, 100.f), FVector::DownVector);
		Scope.Tick(1.5f);
		const AFireZone* Fire = FindFire(Scope);
		TestTrue(TEXT("Breaks on the floor"), Fire && !Bottle->IsActiveInPool());
		if (!Fire) { return false; }
		AddInfo(FString::Printf(TEXT("%d flames"), Fire->GetFlameCount()));
		TestTrue(TEXT("Whole circle"), Fire->GetFlameCount() >= 13);
		Scope.Tick(11.f);
		TestTrue(TEXT("Goes out"), !Fire->IsBurning() && !Scope.World->GetSubsystem<UFireSubsystem>()->HasFires());
		Scope.Tick(3.f);
		TestNull(TEXT("Nothing is left"), FindFire(Scope));
	}
	{
		// Against a wall: the fire burns at its foot, on this side only.
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		Scope.SpawnBox(FVector(500.f, 0.f, 100.f), FVector(20.f, 3000.f, 400.f));
		Throw(Scope, FVector(200.f, 0.f, 150.f), FVector::ForwardVector);
		Scope.Tick(1.5f);
		const AFireZone* Fire = FindFire(Scope);
		if (!TestNotNull(TEXT("Breaks on a wall"), Fire)) { return false; }
		TestTrue(TEXT("At the foot of the wall"), Fire->GetActorLocation().X > 400.f && Fire->GetActorLocation().X < 490.f && FMath::IsNearlyEqual(Fire->GetActorLocation().Z, double(FloorZ), 5.0));
		for (const FVector& Flame : Fire->GetFlameLocations()) { TestTrue(TEXT("No flame behind the wall"), Flame.X < 490.f); }
	}
	{
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(300.f, 0.f, 0.f), 180.f);
		Throw(Scope, FVector(0.f, 0.f, 40.f), FVector::ForwardVector);
		for (int32 Step = 0; Step < 30 && !Enemy->GetBurnStatusComponent()->IsBurning(); ++Step) { Scope.Tick(0.05f); }
		TestTrue(TEXT("A direct hit sets the Enemy alight"), Enemy->GetBurnStatusComponent()->IsBurning());
	}
	{
		// Nothing below the bottle.
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		Scope.Detonate(TEXT("Molotov"), FVector(0.f, 0.f, 900.f));
		TestNull(TEXT("No floating fire"), FindFire(Scope));
	}
	return true;
}

THROWABLE_TEST(FMolotovDamageTest, "Molotov.Damage")
bool FMolotovDamageTest::RunTest(const FString& Parameters)
{
	float Lost[2] = {};
	for (int32 Fires = 1; Fires <= 2; ++Fires)
	{
		const FScope Scope;
		AEnemyBase* Covered = Scope.SpawnEnemy(FVector(0.f, 200.f, 0.f), 0.f);
		Scope.SpawnBox(FVector(0.f, 120.f, 0.f), FVector(2000.f, 20.f, 600.f));
		const float CoveredHealth = Covered->GetCurrentHealth();
		for (int32 Index = 0; Index < Fires; ++Index) { StartFire(Scope, FVector::ZeroVector); }
		Scope.Tick(0.6f);
		const float Before = Scope.Player->GetCurrentHealth();
		Scope.Tick(2.f);
		Lost[Fires - 1] = Before - Scope.Player->GetCurrentHealth();
		TestEqual(TEXT("Nothing behind a wall"), Covered->GetCurrentHealth(), CoveredHealth);
		if (Fires > 1) { continue; }

		UBurnStatusComponent* Burn = Scope.Player->GetBurnStatusComponent();
		TestTrue(TEXT("In the fire"), Burn->IsInFire());
		Scope.Player->SetActorLocation(FVector(-2000.f, -500.f, 0.f));
		Scope.Tick(0.5f);
		const float Outside = Scope.Player->GetCurrentHealth();
		TestTrue(TEXT("Still burning outside"), Burn->IsBurning() && !Burn->IsInFire());
		Scope.Tick(1.f);
		const float Afterburn = Outside - Scope.Player->GetCurrentHealth();
		AddInfo(FString::Printf(TEXT("afterburn %.1f in 1 s"), Afterburn));
		TestTrue(TEXT("Afterburn is weaker"), Afterburn > 2.f && Afterburn < 8.f);
		Scope.Tick(2.5f);
		TestFalse(TEXT("It ends"), Burn->IsBurning());
	}
	AddInfo(FString::Printf(TEXT("2 s in one fire %.1f, in two %.1f"), Lost[0], Lost[1]));
	TestTrue(TEXT("About 10 per second"), Lost[0] >= 15.f && Lost[0] <= 25.f);
	TestTrue(TEXT("Fires do not add up"), FMath::IsNearlyEqual(Lost[0], Lost[1], 3.f));

	for (const float Scale : { 1.f, 0.f })
	{
		const FRowScope Data(TEXT("Molotov"));
		Data.Row->OwnerDamageScale = Scale;
		const FScope Scope;
		const float Health = Scope.Player->GetCurrentHealth();
		Scope.Detonate(TEXT("Molotov"), FVector(60.f, 0.f, -80.f));
		Scope.Tick(1.5f);
		TestTrue(TEXT("OwnerDamageScale"), (Scope.Player->GetCurrentHealth() < Health) == (Scale > 0.f));
	}
	return true;
}

THROWABLE_TEST(FMolotovObjectsTest, "Molotov.Objects")
bool FMolotovObjectsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Path : { TEXT("/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_1.BP_ExitDoor_1_C"), TEXT("/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_2.BP_ExitDoor_2_C"),
		TEXT("/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_3.BP_ExitDoor_3_C"), TEXT("/Game/BORANAGA/Objects/ExitDoor/BP_ExitDoor_4.BP_ExitDoor_4_C"),
		TEXT("/Game/BORANAGA/Objects/Door/BP_DestructibleDoor_Rotate_Exit.BP_DestructibleDoor_Rotate_Exit_C"),
		TEXT("/Game/BORANAGA/Objects/Elevator/BP_DestructibleElevator.BP_DestructibleElevator_C"), TEXT("/Game/BORANAGA/Objects/Elevator/BP_ElevatorLandingDoor.BP_ElevatorLandingDoor_C"),
		TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C"), TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Molotov.BP_PickUp_Molotov_C") })
	{
		const UClass* Class = LoadClass<ADestructibleObject>(nullptr, Path);
		if (TestNotNull(Path, Class)) { TestFalse(FString(Path) + TEXT(" does not burn"), Class->GetDefaultObject<ADestructibleObject>()->CanCatchFire()); }
	}

	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	ADestructibleObject* Crate = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(150.f, 0.f, -50.f));
	AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
		LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C")), FVector(-100.f, 0.f, -90.f), FRotator::ZeroRotator, true);
	StartFire(Scope, FVector::ZeroVector);
	Scope.Tick(1.f);
	TestFalse(TEXT("Not at once"), Crate->IsBurning());
	Scope.Tick(2.f);
	TestTrue(TEXT("A crate catches fire"), Crate->IsBurning());
	TestTrue(TEXT("A pick-up stays"), IsValid(PickUp) && PickUp->IsActiveInPool() && !PickUp->IsBurning());

	// The burning crate hurts the player too.
	const FScope Other;
	ADestructibleObject* Burning = SpawnObject<ADestructibleObject>(Other, ADestructibleObject::StaticClass(), FVector(120.f, 0.f, -50.f));
	const float Health = Other.Player->GetCurrentHealth();
	Burning->Ignite();
	Other.Tick(2.f);
	TestTrue(TEXT("A burning object hurts the player"), Burning->IsBurning() && Other.Player->GetCurrentHealth() < Health);
	return true;
}

THROWABLE_TEST(FMolotovOxygenTest, "Molotov.Oxygen")
bool FMolotovOxygenTest::RunTest(const FString& Parameters)
{
	float Seconds[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		ARoom* Room = SpawnRoom(Scope);
		Room->SetOxygenConcentration(Index ? 0.45f : 1.f);
		const AFireZone* Fire = StartFire(Scope, FVector::ZeroVector);
		if (!TestNotNull(TEXT("Fire"), Fire)) { return false; }
		while (Fire->IsBurning() && Seconds[Index] < 15.f) { Scope.Tick(0.05f); Seconds[Index] += 0.05f; }
	}
	AddInfo(FString::Printf(TEXT("normal air %.1f s, thin air %.1f s"), Seconds[0], Seconds[1]));
	TestTrue(TEXT("Normal air"), FMath::IsNearlyEqual(Seconds[0], 10.f, 0.5f));
	TestTrue(TEXT("Shorter in thin air"), Seconds[1] > 2.f && Seconds[1] < 6.f);

	const FScope Scope;
	ARoom* Room = SpawnRoom(Scope);
	const AFireZone* Fire = StartFire(Scope, FVector(300.f, 0.f, 0.f));
	ADestructibleObject* Crate = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(-300.f, 300.f, -50.f));
	Crate->Ignite();
	Scope.Tick(1.f);
	TestTrue(TEXT("Burning"), Fire->IsBurning() && Crate->IsBurning());
	Room->SetOxygenConcentration(0.1f);
	Scope.Tick(1.5f);
	TestFalse(TEXT("No oxygen, no fire"), Fire->IsBurning() || Crate->IsBurning());
	TestNull(TEXT("Nothing starts"), StartFire(Scope, FVector::ZeroVector));
	return true;
}

THROWABLE_TEST(FMolotovGasTest, "Molotov.GasExplosion")
bool FMolotovGasTest::RunTest(const FString& Parameters)
{
	// 0: explodes, 1: off in the project settings, 2: off in the room, 3: too little gas
	for (int32 Case = 0; Case < 4; ++Case)
	{
		const FSettingsScope Settings(Case != 1);
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		ARoom* Room = SpawnRoom(Scope);
		if (Case == 2) { Room->SetGasExplosionAllowed(false); }
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(0.f, 100.f, 0.f), 0.f);
		const float Health = Enemy->GetCurrentHealth();
		Room->AddGas(Room->GetRoomVolume() * (Case == 3 ? 0.02f : 0.08f));
		Scope.Tick(0.5f);
		const float Before = Room->GetGasConcentration();
		StartFire(Scope, FVector(0.f, -250.f, 0.f), 10.f, 100.f);
		Scope.Tick(0.6f);
		AddInfo(FString::Printf(TEXT("case %d: gas %.3f -> %.3f, enemy %.1f -> %.1f"), Case, Before, Room->GetGasConcentration(), Health, Enemy->GetCurrentHealth()));
		TestTrue(TEXT("Room gas is burnt up"), (Room->GetGasConcentration() < 0.5f * Before) == (Case == 0));
		TestTrue(TEXT("Blast hurts"), (Enemy->GetCurrentHealth() < Health) == (Case == 0));
	}
	for (int32 Case = 0; Case < 3; ++Case)
	{
		const FSettingsScope Settings(Case != 1);
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		ARoom* Room = SpawnRoom(Scope);
		if (Case == 2) { Room->SetGasExplosionAllowed(false); }
		AGasPipe* Pipe = SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector(0.f, 0.f, -50.f));
		FHitResult Hit;
		Scope.World->LineTraceSingleByChannel(Hit, FVector(500.f, 0.f, -50.f), FVector(0.f, 0.f, -50.f), ECC_Visibility);
		FDamageParams Bullet;
		Bullet.DamageAmount = 5.f;
		Bullet.DamageType = EGameDamageType::Bullet;
		Pipe->ReceiveDamageAtHit(Bullet, Hit);
		TestEqual(TEXT("Leaking"), Pipe->GetHoleCount(), 1);
		StartFire(Scope, FVector(250.f, 0.f, 0.f), 6.f, 100.f);
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(60.f, 200.f, 0.f), 0.f);
		const float Health = Enemy->GetCurrentHealth();
		Scope.Tick(0.6f);
		const float After = Enemy->GetCurrentHealth();
		AddInfo(FString::Printf(TEXT("leak case %d: enemy %.1f -> %.1f"), Case, Health, After));
		TestTrue(TEXT("Leak explodes"), (After < Health - 9.f) == (Case == 0));
	}
	return true;
}

THROWABLE_TEST(FMolotovEnemyEscapeTest, "Molotov.EnemyEscape")
bool FMolotovEnemyEscapeTest::RunTest(const FString& Parameters)
{
	const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
	Scope.SpawnBox(FVector(900.f, 0.f, 50.f), FVector(100.f, 600.f, 300.f)); // Something to hide behind
	AEnemyBase* Enemy = SpawnPatrol(Scope, FVector::ZeroVector, FVector(3000.f, 0.f, FloorZ));
	BuildNavigation(Scope);
	TickWithNavigation(Scope, 0.2f, [] {});
	const FVector Start = Enemy->GetActorLocation();
	AFireZone* Fire = StartFire(Scope, Start);
	const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	bool bEvaded = false, bFled = false;
	float InFire = 0.f;
	TickWithNavigation(Scope, 5.f, [&]
	{
		bEvaded |= State->IsEvadingFire();
		bFled |= State->GetCurrentState() == EEnemyStateType::Flee;
		if (Fire->GetFireArea()->ContainsPoint(Enemy->GetNavAgentLocation())) { InFire += 0.05f; }
	});
	AddInfo(FString::Printf(TEXT("in the fire %.1f s, health %.0f, %.0f cm away, %s"), InFire, Enemy->GetCurrentHealth(), FVector::Dist2D(Start, Enemy->GetActorLocation()), *StateName(Enemy)));
	TestTrue(TEXT("Leaves the fire first"), bEvaded);
	TestTrue(TEXT("Gets out quickly"), InFire < 2.5f && !Fire->GetFireArea()->ContainsPoint(Enemy->GetNavAgentLocation()));
	TestTrue(TEXT("Then flees"), bFled);
	TestFalse(TEXT("It ends"), State->IsEvadingFire());
	return true;
}

THROWABLE_TEST(FMolotovEnemyPathTest, "Molotov.EnemyPath")
bool FMolotovEnemyPathTest::RunTest(const FString& Parameters)
{
	// 0: free space beside the fire, 1: the fire fills a corridor
	for (int32 Case = 0; Case < 2; ++Case)
	{
		const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
		if (Case == 1)
		{
			Scope.SpawnBox(FVector(0.f, 160.f, 50.f), FVector(10400.f, 20.f, 300.f));
			Scope.SpawnBox(FVector(0.f, -160.f, 50.f), FVector(10400.f, 20.f, 300.f));
		}
		const FVector Goal(1000.f, 0.f, FloorZ);
		BuildNavigation(Scope);
		AFireZone* Fire = StartFire(Scope, FVector::ZeroVector, 8.f);
		TickWithNavigation(Scope, 1.f, [] {});
		AEnemyBase* Enemy = SpawnPatrol(Scope, FVector(-900.f, 0.f, 0.f), Goal);
		const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		const float Health = Enemy->GetCurrentHealth();
		bool bWaited = false, bTouched = false, bArrived = false;
		float Arrival = 0.f, Time = 0.f, Closest = BIG_NUMBER;
		TickWithNavigation(Scope, 22.f, [&]
		{
			Time += 0.05f;
			bWaited |= State->IsWaitingForFire();
			if (IsValid(Fire) && Fire->IsBurning())
			{
				bTouched |= Fire->GetFireArea()->ContainsPoint(Enemy->GetNavAgentLocation());
				Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), FVector::ZeroVector));
			}
			if (!bArrived && FVector::Dist2D(Enemy->GetActorLocation(), Goal) < 200.f) { bArrived = true; Arrival = Time; }
		});
		AddInfo(FString::Printf(TEXT("case %d: waited %d, touched %d, closest %.0f, arrived after %.1f s, at %s, %s"), Case, bWaited, bTouched, Closest, Arrival, *Enemy->GetActorLocation().ToCompactString(), *StateName(Enemy)));
		TestFalse(TEXT("Never walks into the fire"), bTouched);
		TestEqual(TEXT("Not hurt"), Enemy->GetCurrentHealth(), Health);
		TestTrue(TEXT("Waits only without a way round"), bWaited == (Case == 1));
		TestTrue(TEXT("Gets there"), bArrived);
	}
	return true;
}

THROWABLE_TEST(FMolotovEnemyChaseTest, "Molotov.EnemyChase")
bool FMolotovEnemyChaseTest::RunTest(const FString& Parameters)
{
	// The player stands behind a fire that fills the corridor.
	const FScope Scope(FVector(900.f, 0.f, 0.f), 180.f);
	Scope.SpawnBox(FVector(0.f, 160.f, 50.f), FVector(10400.f, 20.f, 300.f));
	Scope.SpawnBox(FVector(0.f, -160.f, 50.f), FVector(10400.f, 20.f, 300.f));
	BuildNavigation(Scope);
	AFireZone* Fire = StartFire(Scope, FVector::ZeroVector, 6.f);
	TickWithNavigation(Scope, 0.5f, [] {});
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(-900.f, 0.f, 0.f), 0.f);
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	const float Health = Enemy->GetCurrentHealth();
	bool bWaited = false, bTouched = false;
	float Closest = BIG_NUMBER;
	TickWithNavigation(Scope, 10.f, [&]
	{
		State->NotifyThreatSeen(Scope.Player);
		if (State->GetCurrentState() == EEnemyStateType::Idle || State->GetCurrentState() == EEnemyStateType::Patrol)
		{
			State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		}
		bWaited |= State->IsWaitingForFire();
		bTouched |= IsValid(Fire) && Fire->IsBurning() && Fire->GetFireArea()->ContainsPoint(Enemy->GetNavAgentLocation());
		Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), Scope.Player->GetActorLocation()));
	});
	AddInfo(FString::Printf(TEXT("case chase: waited %d, touched %d, %.0f cm from the player, %s"), bWaited, bTouched, Closest, *StateName(Enemy)));
	TestTrue(TEXT("Waits"), bWaited);
	TestFalse(TEXT("Never walks into the fire"), bTouched);
	TestEqual(TEXT("Not hurt"), Enemy->GetCurrentHealth(), Health);
	TestTrue(TEXT("Goes on when the fire is out"), Closest < 300.f);
	return true;
}

#endif
