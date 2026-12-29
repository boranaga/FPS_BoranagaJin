// FPS.Throwable.Flare.*: the lit flare in the hand and on the floor, gas and the Enemy (Docs/ThrowableFlare_Design.md).

#include "ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/HealthComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Items/Weapons/ThrowableWeapon/Flare.h"
#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"
#include "Items/Weapons/ThrowableWeapon/FlareSubsystem.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Room.h"

using namespace ThrowableTests;

namespace FlareTests
{
	// Opens the protected input for the test.
	struct FOpen : AFlare
	{
		using AThrowableWeapon::PrepareToFire;
		using AThrowableWeapon::HandleSingleFire;
	};
	void Aim(AFlare* Flare) { void (AFlare::*Do)() = &FOpen::PrepareToFire; (Flare->*Do)(); }
	void Fire(AFlare* Flare) { void (AFlare::*Do)(int32) = &FOpen::HandleSingleFire; (Flare->*Do)(0); }

	void SetNumber(UObject* Object, const TCHAR* Name, int32 Value)
	{
		FIntProperty* Property = FindFProperty<FIntProperty>(Object->GetClass(), Name);
		Property->SetPropertyValue_InContainer(Object, Value);
	}

	AFlare* Equip(const FScope& Scope, int32 Count)
	{
		UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
		AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Flare.BP_PickUp_Flare_C")), Scope.Player->GetActorLocation(), FRotator::ZeroRotator, true);
		if (!PickUp || Inventory->TryStorePickup(PickUp) != EPickupResult::Stored) { return nullptr; }
		Scope.Tick(4.f);
		AFlare* Flare = Cast<AFlare>(const_cast<AItem*>(Inventory->GetCurrentItem()));
		if (Flare) { SetNumber(Flare, TEXT("TotalAmmo"), Count); }
		return Flare;
	}

	AThrowableWeaponProjectile* FindBurning(const FScope& Scope)
	{
		for (TActorIterator<AThrowableWeaponProjectile> It(Scope.World); It; ++It)
		{
			if (It->IsActiveInPool() && It->GetFlareBurn() && It->GetFlareBurn()->IsBurning()) { return *It; }
		}
		return nullptr;
	}

	/** A burning flare that falls to the floor. */
	AThrowableWeaponProjectile* Drop(const FScope& Scope, const FVector& Location)
	{
		const FVector From(Location.X, Location.Y, FloorZ + 30.f);
		AThrowableWeaponProjectile* Flare = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Flare")), From, FRotator::ZeroRotator);
		Flare->InitProjectile(Scope.Player, nullptr);
		Flare->LaunchProjectile(From, FVector::DownVector, 50.f);
		Flare->LightFlare();
		return Flare;
	}

	/** Carries a burning flare without the weapon. */
	UFlareBurnComponent* Carry(const FScope& Scope)
	{
		UFlareBurnComponent* Burn = NewObject<UFlareBurnComponent>(Scope.Player);
		Burn->SetupAttachment(Scope.Player->GetRootComponent());
		Burn->RegisterComponent();
		Burn->SetHeld(true);
		Burn->Ignite(FRowScope(TEXT("Flare")).Row->Flare, nullptr);
		return Burn;
	}

	bool IsLit(const FScope& Scope, const AActor* Actor, float Margin = 0.f)
	{
		return Scope.World->GetSubsystem<UFlareSubsystem>()->IsLitAt(CastChecked<APawn>(Actor)->GetNavAgentLocation(), Margin);
	}

	void SpawnCorridor(const FScope& Scope)
	{
		Scope.SpawnBox(FVector(0.f, 160.f, 50.f), FVector(10400.f, 20.f, 300.f));
		Scope.SpawnBox(FVector(0.f, -160.f, 50.f), FVector(10400.f, 20.f, 300.f));
	}

	void See(const FScope& Scope, AEnemyBase* Enemy)
	{
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->NotifyThreatSeen(Scope.Player);
		if (State->GetCurrentState() == EEnemyStateType::Idle || State->GetCurrentState() == EEnemyStateType::Patrol)
		{
			State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		}
	}

}

using namespace FlareTests;

THROWABLE_TEST(FFlareIgniteTest, "Flare.Ignite")
bool FFlareIgniteTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	AFlare* Flare = Equip(Scope, 3);
	if (!TestNotNull(TEXT("In the hand"), Flare)) { return false; }
	TestFalse(TEXT("Not lit yet"), Flare->IsLit());
	Aim(Flare);
	TestTrue(TEXT("Lit by aiming"), Flare->IsLit() && Flare->IsAiming());
	TestEqual(TEXT("Used up"), Flare->GetTotalAmmo(), 2);
	Scope.Tick(1.f);
	TestTrue(TEXT("Full light"), Flare->GetBurn()->GetBrightness() > 0.99f && Flare->GetBurn()->GetLight() && Flare->GetBurn()->GetLight()->GetVisibleFlag());
	Aim(Flare);
	TestTrue(TEXT("Burns on"), Flare->IsLit() && !Flare->IsAiming());
	Aim(Flare);
	TestEqual(TEXT("Only once"), Flare->GetTotalAmmo(), 2);
	Fire(Flare);
	Scope.Tick(0.6f);
	const AThrowableWeaponProjectile* Thrown = FindBurning(Scope);
	if (!TestNotNull(TEXT("Flies burning"), Thrown)) { return false; }
	TestTrue(TEXT("Another one in the hand"), !Flare->IsLit() && Flare->IsHandMeshShown() == false);
	TestTrue(TEXT("Same time"), FMath::IsNearlyEqual(Thrown->GetFlareBurn()->GetSecondsLeft(), 60.f - 1.6f, 0.3f));
	TestEqual(TEXT("Not paid twice"), Flare->GetTotalAmmo(), 2);
	Scope.Tick(6.f);
	TestTrue(TEXT("Lies on the floor and marks it"), Thrown->GetActorLocation().Z < FloorZ + 20.f && Thrown->GetFlareBurn()->GetMarkCount() > 20);
	AddInfo(FString::Printf(TEXT("dbg %.0f cm away, %d marks, light %.0f above the flame"), FVector::Dist2D(Thrown->GetActorLocation(), Scope.Player->GetActorLocation()),
		Thrown->GetFlareBurn()->GetMarkCount(), Thrown->GetFlareBurn()->GetLightLocation().Z - Thrown->GetFlareBurn()->GetFlameLocation().Z));
	TestTrue(TEXT("Next one is shown"), Flare->IsHandMeshShown() && !Flare->IsLit());
	return true;
}

THROWABLE_TEST(FFlareBurnTimeTest, "Flare.BurnTime")
bool FFlareBurnTimeTest::RunTest(const FString& Parameters)
{
	{
		const FScope Scope;
		AFlare* Flare = Equip(Scope, 3);
		if (!TestNotNull(TEXT("In the hand"), Flare)) { return false; }
		Aim(Flare);
		Scope.Tick(20.f);
		Fire(Flare);
		Scope.Tick(1.f);
		const AThrowableWeaponProjectile* Thrown = FindBurning(Scope);
		if (!TestNotNull(TEXT("Flies"), Thrown)) { return false; }
		Scope.Tick(34.f);
		TestTrue(TEXT("Darker at the end"), Thrown->GetFlareBurn()->GetBrightness() > 0.4f && Thrown->GetFlareBurn()->GetBrightness() < 0.6f);
		Scope.Tick(4.f);
		TestTrue(TEXT("Still burning"), Thrown->IsActiveInPool());
		Scope.Tick(2.f);
		TestTrue(TEXT("Out after 60 s"), !Thrown->IsActiveInPool() && !Thrown->GetFlareBurn()->IsBurning());
		TestFalse(TEXT("Nothing is lit"), Scope.World->GetSubsystem<UFlareSubsystem>()->HasFlares());
	}
	{
		// Burns out in the hand, and during the throw.
		const FScope Scope;
		AFlare* Flare = Equip(Scope, 3);
		if (!Flare) { return false; }
		Aim(Flare);
		Flare->GetBurn()->SetSecondsLeft(0.2f);
		Scope.Tick(0.3f);
		TestTrue(TEXT("Out in the hand"), !Flare->IsLit() && !Flare->IsAiming() && Flare->GetTotalAmmo() == 2);
		Aim(Flare);
		Flare->GetBurn()->SetSecondsLeft(0.2f);
		Fire(Flare);
		Scope.Tick(0.6f);
		TestNotNull(TEXT("Still leaves the hand burning"), FindBurning(Scope));
		Scope.Tick(2.f);
		TestNull(TEXT("Then it goes out"), FindBurning(Scope));
	}
	return true;
}

THROWABLE_TEST(FFlareLastOneTest, "Flare.LastOne")
bool FFlareLastOneTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	AFlare* Flare = Equip(Scope, 1);
	if (!TestNotNull(TEXT("In the hand"), Flare)) { return false; }
	Aim(Flare);
	Scope.Tick(1.f);
	TestTrue(TEXT("Still held"), Flare->GetTotalAmmo() == 0 && Flare->IsLit() && !Flare->IsHandEmpty() && Flare->IsHandMeshShown());
	TestTrue(TEXT("Still the current item"), Scope.Player->GetInventorySystemComponent()->GetCurrentItem() == Flare);
	Aim(Flare);
	Aim(Flare);
	TestTrue(TEXT("Can aim again"), Flare->IsAiming());
	Fire(Flare);
	Scope.Tick(2.f);
	TestNotNull(TEXT("Can be thrown"), FindBurning(Scope));
	TestTrue(TEXT("Hand is empty"), Flare->IsHandEmpty());
	Aim(Flare);
	TestFalse(TEXT("No more"), Flare->IsLit());
	return true;
}

THROWABLE_TEST(FFlareDropTest, "Flare.Drop")
bool FFlareDropTest::RunTest(const FString& Parameters)
{
	// 0: another item, 1: dropped, 2: death, 3: menu
	for (int32 Case = 0; Case < 4; ++Case)
	{
		const FScope Scope;
		AFlare* Flare = Equip(Scope, 3);
		if (!TestNotNull(TEXT("In the hand"), Flare)) { return false; }
		Aim(Flare);
		Scope.Tick(1.f);
		int32 PickUps = 0;
		for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It) { if (It->IsActiveInPool()) { ++PickUps; } }
		switch (Case)
		{
		case 0: Flare->Unequip(Scope.Player); break;
		case 1: Aim(Flare); Scope.Player->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("ThrowableWeaponInventory"), 0); break;
		case 2: Scope.Player->GetHealthComponent()->ApplyDamage(10000.f); break;
		default: Flare->OnGameplayItemInputBlockChanged(true); break;
		}
		Scope.Tick(2.f);
		const AThrowableWeaponProjectile* Dropped = FindBurning(Scope);
		if (Case == 3)
		{
			TestTrue(TEXT("Stays lit in the hand"), Flare->IsLit() && !Flare->IsAiming() && !Dropped);
			continue;
		}
		TestFalse(FString::Printf(TEXT("case %d: not in the hand"), Case), Flare->IsLit());
		if (!TestNotNull(FString::Printf(TEXT("case %d: burns on the floor"), Case), Dropped)) { continue; }
		TestTrue(TEXT("At the feet"), FVector::Dist2D(Dropped->GetActorLocation(), Scope.Player->GetActorLocation()) < 250.f);
		TestTrue(TEXT("Same time"), FMath::IsNearlyEqual(Dropped->GetFlareBurn()->GetSecondsLeft(), 57.f, 0.5f));
		if (Case == 1)
		{
			int32 Left = 0;
			for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It) { if (It->IsActiveInPool()) { ++Left; } }
			TestEqual(TEXT("The rest lies beside it"), Left, PickUps + 1);
		}
	}
	return true;
}

THROWABLE_TEST(FFlarePoolTest, "Flare.Pool")
bool FFlarePoolTest::RunTest(const FString& Parameters)
{
	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	const UFlareSubsystem* Flares = Scope.World->GetSubsystem<UFlareSubsystem>();
	TArray<AThrowableWeaponProjectile*> Lit;
	for (int32 Index = 0; Index < 4; ++Index) { Lit.Add(Drop(Scope, FVector(Index * 300.f, 0.f, 0.f))); Scope.Tick(0.5f); }
	TestEqual(TEXT("Four burn"), Flares->GetBurningCount(), 4);
	const UFlareBurnComponent* Held = Carry(Scope);
	Scope.Tick(1.f);
	TestTrue(TEXT("The oldest fades"), Lit[0]->GetFlareBurn()->IsFading());
	Scope.Tick(1.f);
	TestTrue(TEXT("Four again"), Flares->GetBurningCount() == 4 && !Lit[0]->IsActiveInPool() && Lit[1]->GetFlareBurn()->IsBurning() && Held->IsBurning());

	AThrowableWeaponProjectile* Again = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Flare")), FVector(0.f, 0.f, 200.f), FRotator::ZeroRotator);
	TestTrue(TEXT("Comes out of the pool unlit"), Again == Lit[0] && !Again->GetFlareBurn()->IsBurning() && Again->GetFlareBurn()->GetMarkCount() == 0);

	// On something that moves, and then disappears.
	const FScope Lift(FVector(-3000.f, 0.f, 0.f));
	Lift.SpawnBox(FVector(0.f, 0.f, 0.f), FVector(200.f, 200.f, 20.f));
	AStaticMeshActor* Box = nullptr;
	for (TActorIterator<AStaticMeshActor> It(Lift.World); It; ++It) { if (It->GetActorLocation().Z > -50.f) { Box = *It; } }
	AThrowableWeaponProjectile* Riding = Lift.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Flare")), FVector(0.f, 0.f, 60.f), FRotator::ZeroRotator);
	Riding->InitProjectile(Lift.Player, nullptr);
	Riding->LaunchProjectile(FVector(0.f, 0.f, 60.f), FVector::DownVector, 10.f);
	Riding->LightFlare();
	Lift.Tick(2.f);
	const float Height = Riding->GetActorLocation().Z;
	Box->SetActorLocation(FVector(0.f, 0.f, 100.f));
	Lift.Tick(0.6f);
	TestTrue(TEXT("Rides along"), FMath::IsNearlyEqual(Riding->GetActorLocation().Z, Height + 100.f, 3.f));
	Box->Destroy();
	Lift.Tick(2.f);
	AddInfo(FString::Printf(TEXT("dbg height %.0f, then %.0f"), Height, Riding->GetActorLocation().Z));
	TestTrue(TEXT("Falls and burns on"), Riding->GetActorLocation().Z < FloorZ + 20.f && Riding->IsActiveInPool() && Riding->GetFlareBurn()->IsBurning());
	return true;
}

THROWABLE_TEST(FFlareGasTest, "Flare.Gas")
bool FFlareGasTest::RunTest(const FString& Parameters)
{
	// 0: on the floor, 1: in the hand, 2: off in the project settings, 3: off in the room, 4: no oxygen
	for (int32 Case = 0; Case < 5; ++Case)
	{
		UFireSettings* Settings = GetMutableDefault<UFireSettings>();
		const TGuardValue<bool> Guard(Settings->bEnableGasExplosion, Case != 2);
		const FScope Scope(Case == 1 ? FVector::ZeroVector : FVector(-3000.f, 0.f, 0.f));
		ARoom* Room = Scope.World->SpawnActorDeferred<ARoom>(ARoom::StaticClass(), FTransform(FVector(0.f, 0.f, 50.f)));
		for (UActorComponent* Component : Room->GetComponents())
		{
			if (Component->GetName() == TEXT("RoomBounds")) { CastChecked<UBoxComponent>(Component)->SetBoxExtent(FVector(600.f, 550.f, 150.f)); }
		}
		Room->FinishSpawning(FTransform(FVector(0.f, 0.f, 50.f)));
		if (Case == 3) { Room->SetGasExplosionAllowed(false); }
		if (Case == 4) { Room->SetOxygenConcentration(0.1f); }
		ADestructibleObject* Crate = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(80.f, 0.f, -50.f));
		Scope.Tick(0.3f);
		if (Case == 1) { Carry(Scope); } else { Drop(Scope, FVector::ZeroVector); }
		Scope.Tick(1.5f);
		TestFalse(TEXT("Sets nothing on fire"), Crate->IsBurning());
		const float Health = Scope.Player->GetCurrentHealth();
		Room->AddGas(Room->GetRoomVolume() * 0.08f);
		Scope.Tick(0.6f);
		AddInfo(FString::Printf(TEXT("case %d: gas %.3f, player %.1f -> %.1f"), Case, Room->GetGasConcentration(), Health, Scope.Player->GetCurrentHealth()));
		TestTrue(TEXT("Room gas is burnt up"), (Room->GetGasConcentration() < 0.04f) == (Case < 2));
		TestTrue(TEXT("The holder is hurt"), (Scope.Player->GetCurrentHealth() < Health - 20.f) == (Case == 1));
	}
	return true;
}

THROWABLE_TEST(FFlareEnemyAvoidTest, "Flare.EnemyAvoid")
bool FFlareEnemyAvoidTest::RunTest(const FString& Parameters)
{
	const FRowScope Data(TEXT("Flare"));
	Data.Row->Flare.BurnTime = 12.f;
	Data.Row->Flare.FadeTime = 4.f;
	// 0: free space beside the light, 1: the light fills a corridor, 2: a wall between the light and the way
	for (int32 Case = 0; Case < 3; ++Case)
	{
		const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
		if (Case == 1) { SpawnCorridor(Scope); }
		if (Case == 2) { Scope.SpawnBox(FVector(0.f, 160.f, 50.f), FVector(10400.f, 20.f, 300.f)); }
		const FVector Goal(1200.f, 0.f, FloorZ);
		BuildNavigation(Scope);
		const AThrowableWeaponProjectile* Flare = Drop(Scope, FVector(0.f, Case == 2 ? 300.f : 0.f, 0.f));
		TickWithNavigation(Scope, 2.f, [] {});
		AEnemyBase* Enemy = SpawnPatrol(Scope, FVector(-1200.f, 0.f, 0.f), Goal);
		const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		bool bWaited = false, bEvaded = false, bLitWhenArrived = false, bArrived = false;
		float InLight = 0.f, Closest = BIG_NUMBER, Arrival = 0.f, Time = 0.f;
		TickWithNavigation(Scope, 24.f, [&]
		{
			Time += 0.05f;
			bWaited |= State->IsWaitingForLight();
			bEvaded |= State->IsEvadingLight();
			if (Flare->GetFlareBurn()->IsBurning())
			{
				if (IsLit(Scope, Enemy)) { InLight += 0.05f; }
				if (Flare->GetFlareBurn()->GetBrightness() > 0.99f) { Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), Flare->GetActorLocation())); }
			}
			if (!bArrived && FVector::Dist2D(Enemy->GetActorLocation(), Goal) < 200.f) { bArrived = true; Arrival = Time; bLitWhenArrived = Flare->GetFlareBurn()->IsBurning(); }
		});
		AddInfo(FString::Printf(TEXT("case %d: waited %d, evaded %d, in light %.2f s, closest %.0f, arrived after %.1f s (lit %d), %s"), Case, bWaited, bEvaded, InLight, Closest, Arrival, bLitWhenArrived, *StateName(Enemy)));
		TestTrue(TEXT("Stays out of the light"), InLight < 0.3f);
		TestTrue(TEXT("Waits only without a way round"), bWaited == (Case == 1));
		TestTrue(TEXT("Gets there"), bArrived);
		if (Case == 1) { TestTrue(TEXT("Stops at the edge"), Closest > 490.f && Closest < 700.f); }
		if (Case == 2) { TestTrue(TEXT("Does not care behind a wall"), !bEvaded && Closest < 350.f); }
	}
	return true;
}

THROWABLE_TEST(FFlareEnemyBackOffTest, "Flare.EnemyBackOff")
bool FFlareEnemyBackOffTest::RunTest(const FString& Parameters)
{
	// The player walks towards a chasing Enemy with a burning flare. 1: strategic AI
	for (int32 Case = 0; Case < 2; ++Case)
	{
		const FScope Scope(FVector(-1500.f, 0.f, 0.f));
		BuildNavigation(Scope);
		TickWithNavigation(Scope, 0.5f, [] {});
		Carry(Scope);
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(-600.f, 0.f, 0.f), 180.f);
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		if (Case == 1) { FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->SetPropertyValue_InContainer(State, true); }
		bool bWaited = false, bEvaded = false;
		float InLight = 0.f, Closest = BIG_NUMBER, Passive = 0.f;
		int32 Changes = 0;
		EEnemyStateType Last = State->GetCurrentState();
		TArray<FString> States;
		const float Health = Scope.Player->GetCurrentHealth();
		float Time = 0.f;
		TickWithNavigation(Scope, 12.f, [&]
		{
			Time += 0.05f;
			// 100 cm/s for 6 s, then the player stands still.
			if (Time < 6.f) { Scope.Player->SetActorLocation(Scope.Player->GetActorLocation() + FVector(5.f, 0.f, 0.f)); }
			if (Case == 0) { See(Scope, Enemy); } else { State->NotifyThreatSeen(Scope.Player); }
			bWaited |= State->IsWaitingForLight();
			bEvaded |= State->IsEvadingLight();
			if (State->GetCurrentState() == EEnemyStateType::Idle || State->GetCurrentState() == EEnemyStateType::Patrol) { Passive += 0.05f; }
			if (IsLit(Scope, Enemy)) { InLight += 0.05f; }
			Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), Scope.Player->GetActorLocation()));
			if (State->GetCurrentState() != Last) { Last = State->GetCurrentState(); ++Changes; States.Add(StateName(Enemy)); }
		});
		AddInfo(FString::Printf(TEXT("case %d: waited %d, evaded %d, in light %.2f s, closest %.0f, passive %.1f s, %d changes: %s"), Case, bWaited, bEvaded, InLight, Closest, Passive, Changes, *FString::Join(States, TEXT(" "))));
		TestTrue(TEXT("Backs off"), bEvaded && Closest > 350.f);
		TestTrue(TEXT("Not long in the light"), InLight < 2.f);
		TestEqual(TEXT("Cannot attack"), Scope.Player->GetCurrentHealth(), Health);
		TestTrue(TEXT("No jitter"), Changes < 30);
		TestTrue(TEXT("Always does something about the player"), Passive < 5.f);
		if (Case == 1) { TestTrue(TEXT("Watches from the dark"), States.Contains(TEXT("Observe")) || States.Contains(TEXT("Stalk")) || States.Contains(TEXT("Relocate"))); }
	}
	return true;
}

THROWABLE_TEST(FFlareEnemyCorneredTest, "Flare.EnemyCornered")
bool FFlareEnemyCorneredTest::RunTest(const FString& Parameters)
{
	// The Enemy stands at the closed end of a corridor.
	const FScope Scope(FVector(0.f, 0.f, 0.f));
	SpawnCorridor(Scope);
	Scope.SpawnBox(FVector(420.f, 0.f, 50.f), FVector(20.f, 340.f, 300.f));
	BuildNavigation(Scope);
	TickWithNavigation(Scope, 0.5f, [] {});
	Carry(Scope);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(340.f, 0.f, 0.f), 180.f);
	const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	const float Health = Scope.Player->GetCurrentHealth();
	bool bEvaded = false, bIgnored = false, bAttacked = false;
	float FirstIgnore = -1.f, Time = 0.f;
	TickWithNavigation(Scope, 8.f, [&]
	{
		Time += 0.05f;
		See(Scope, Enemy);
		bEvaded |= State->IsEvadingLight();
		bIgnored |= State->IsIgnoringLight();
		if (bIgnored && FirstIgnore < 0.f) { FirstIgnore = Time; }
		bAttacked |= State->GetCurrentState() == EEnemyStateType::Attack;
	});
	AddInfo(FString::Printf(TEXT("case cornered: evaded %d, ignored after %.2f s, attacked %d, player %.0f -> %.0f, %s"), bEvaded, FirstIgnore, bAttacked, Health, Scope.Player->GetCurrentHealth(), *StateName(Enemy)));
	TestTrue(TEXT("Looks for a way out first"), bEvaded && FirstIgnore > 0.9f && FirstIgnore < 1.8f);
	TestTrue(TEXT("Then fights"), bAttacked);
	return true;
}

#endif
