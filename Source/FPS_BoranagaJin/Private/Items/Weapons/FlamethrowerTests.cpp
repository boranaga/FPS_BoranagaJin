// FPS.Flamethrower.*: a possessed player with the real weapon in a temporary world. Values are read from the weapon, so tuning it does not break the tests.

#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Characters/BurnStatusComponent.h"
#include "Components/BoxComponent.h"
#include "Items/Weapons/Flamethrower.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/Room.h"
#include "Tickable.h"

namespace FlamethrowerTests
{
	using namespace ThrowableTests;

	// Opens the trigger and the reload for the test.
	struct FOpenFlamethrower : AFlamethrower { using AWeapon::StartFullAutoShot; using AWeapon::StopFullAutoShot; using AWeapon::UnequipWeapon_Legacy; };

	struct FFlameScope : FScope
	{
		AFlamethrower* Weapon = nullptr;

		explicit FFlameScope(const FVector& Location = FVector::ZeroVector) : FScope(Location)
		{
			APlayerController* Controller = World->SpawnActor<APlayerController>();
			Controller->SetAsLocalPlayerController();
			Controller->Possess(Player);
			AItemPickUp* PickUp = World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
				LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Flamethrower.BP_PickUp_Flamethrower_C")), Location, FRotator::ZeroRotator, true);
			if (!PickUp || Player->GetInventorySystemComponent()->TryStorePickup(PickUp) != EPickupResult::Stored) { return; }
			for (int32 Try = 0; Try < 60 && !IsReady(); ++Try) { Run(0.1f); }
			Weapon = Cast<AFlamethrower>(Player->GetInventorySystemComponent()->GetHeldWeapon());
		}
		bool IsReady() const
		{
			const AWeapon* Held = Player->GetInventorySystemComponent()->GetHeldWeapon();
			return Held && Held->GetCurrentState() == EWeaponStateType::WeaponStateType_Idle;
		}
		void Run(float Seconds) const
		{
			FlushAsyncLoading();
			Tick(Seconds);
		}
		/** Steps of a real frame: the fire rate is a multiple of the frame time. Nobody asks for the view here, and the camera only turns when somebody does. */
		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 1.f / 60.f)
			{
				FMinimalViewInfo View;
				Player->GetCameraComponent()->GetCameraView(0.f, View);
				FScope::Tick(0.01f, 1.f / 60.f);
			}
		}
		void Aim(const FVector& Point) const
		{
			Player->GetController()->SetControlRotation((Point - Player->GetCameraComponent()->GetComponentLocation()).Rotation());
			Tick(0.1f);
		}
		void Press() const { static_cast<FOpenFlamethrower*>(Weapon)->StartFullAutoShot(); }
		void Release() const { static_cast<FOpenFlamethrower*>(Weapon)->StopFullAutoShot(); }
		void Burn(float Seconds) const { Press(); Tick(Seconds); Release(); }
	};

	ARoom* SpawnFlameRoom(const FScope& Scope)
	{
		ARoom* Room = Scope.World->SpawnActorDeferred<ARoom>(ARoom::StaticClass(), FTransform(FVector(0.f, 0.f, 50.f)));
		for (UActorComponent* Component : Room->GetComponents())
		{
			if (Component->GetName() == TEXT("RoomBounds")) { CastChecked<UBoxComponent>(Component)->SetBoxExtent(FVector(900.f, 550.f, 150.f)); }
		}
		Room->FinishSpawning(FTransform(FVector(0.f, 0.f, 50.f)));
		return Room;
	}
	/** Head height of the player, so the stream passes over the floor. */
	FVector Ahead(const FFlameScope& Scope, float Distance) { return FVector(Distance, 0.f, Scope.Player->GetCameraComponent()->GetComponentLocation().Z - 20.f); }
}

using namespace FlamethrowerTests;

#define FLAME_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.Flamethrower." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

FLAME_TEST(FFlamethrowerDamageTest, "Damage")
bool FFlamethrowerDamageTest::RunTest(const FString& Parameters)
{
	// 0: in the stream, 1: beside it, 2: too far, 3: behind a wall
	for (int32 Case = 0; Case < 4; ++Case)
	{
		const FFlameScope Scope;
		if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
		const float Range = Scope.Weapon->Flame.Range;
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(Case == 2 ? Range + 300.f : 400.f, Case == 1 ? 250.f : 0.f, 0.f), 180.f);
		if (Case == 3) { Scope.SpawnBox(FVector(250.f, 0.f, 0.f), FVector(20.f, 800.f, 600.f)); }
		Scope.Aim(Ahead(Scope, 400.f));
		const float Health = Enemy->GetCurrentHealth();
		const int32 Fuel = Scope.Weapon->GetLeftAmmoInCurrentMag();
		Scope.Press();
		Scope.Tick(1.f);
		const float Lost = Health - Enemy->GetCurrentHealth();
		const int32 Used = Fuel - Scope.Weapon->GetLeftAmmoInCurrentMag();
		AddInfo(FString::Printf(TEXT("case %d: %.1f damage and %d fuel in 1 s, floor fires %d"), Case, Lost, Used, Scope.Weapon->GetFloorFireCount()));
		TestTrue(TEXT("Burning stream"), Scope.Weapon->IsStreamBurning());
		TestTrue(TEXT("Fuel"), Used >= 7 && Used <= 13);
		TestTrue(TEXT("Only what is in the stream burns"), (Lost > 0.f) == (Case == 0));
		if (Case > 0) { continue; }
		TestTrue(TEXT("Damage per second"), FMath::IsNearlyEqual(Lost, Scope.Weapon->Flame.DamagePerSecond, 0.4f * Scope.Weapon->Flame.DamagePerSecond));
		Scope.Release();
		Scope.Tick(0.1f);
		TestFalse(TEXT("Stops with the button"), Scope.Weapon->IsStreamBurning());
		TestTrue(TEXT("The body burns on"), Enemy->FindComponentByClass<UBurnStatusComponent>()->IsBurning());
		TestTrue(TEXT("The Enemy knows fire, not the player"), Enemy->FindComponentByClass<UBurnStatusComponent>()->GetFire() != Scope.Player);
	}
	return true;
}

FLAME_TEST(FFlamethrowerTappingTest, "Tapping")
bool FFlamethrowerTappingTest::RunTest(const FString& Parameters)
{
	// Every tap uses fuel, but it must not heat an object faster than holding the button.
	const FFlameScope Scope;
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	ADestructibleObject* Crate = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(350.f, 0.f, -50.f));
	Scope.Aim(FVector(350.f, 0.f, -30.f));
	const float Delay = Scope.Weapon->Flame.ObjectIgniteDelay;
	float Held = 0.f;
	while (!Crate->IsBurning() && Held < 3.f) { Scope.Press(); Scope.Tick(0.05f); Scope.Release(); Held += 0.05f; }
	AddInfo(FString::Printf(TEXT("a crate burns after %.2f s of tapping"), Held));
	TestTrue(TEXT("Ignites in time"), Held > 0.6f * Delay && Held < 3.f);
	return true;
}

FLAME_TEST(FFlamethrowerObjectsTest, "Objects")
bool FFlamethrowerObjectsTest::RunTest(const FString& Parameters)
{
	const FFlameScope Scope;
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	ADestructibleObject* Crate = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(350.f, 0.f, -50.f));
	ADestructibleObject* Aside = SpawnObject<ADestructibleObject>(Scope, ADestructibleObject::StaticClass(), FVector(350.f, 400.f, -50.f));
	AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
		LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_FlamethrowerFuel.BP_PickUp_FlamethrowerFuel_C")), FVector(250.f, 0.f, -90.f), FRotator::ZeroRotator, true);
	Scope.Aim(FVector(350.f, 0.f, -30.f));
	Scope.Press();
	Scope.Tick(0.2f);
	TestFalse(TEXT("Not at once"), Crate->IsBurning());
	Scope.Tick(1.f);
	TestTrue(TEXT("A crate catches fire"), Crate->IsBurning());
	TestFalse(TEXT("One beside the stream does not"), Aside->IsBurning());
	TestTrue(TEXT("A pick-up stays"), IsValid(PickUp) && !PickUp->IsBurning());
	return true;
}

FLAME_TEST(FFlamethrowerFloorTest, "FloorFire")
bool FFlamethrowerFloorTest::RunTest(const FString& Parameters)
{
	const FFlameScope Scope;
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	const FFlamethrowerSettings& Flame = Scope.Weapon->Flame;
	Scope.Aim(FVector(400.f, 0.f, FloorZ));
	Scope.Burn(1.5f);
	TestEqual(TEXT("One spot, one fire"), Scope.Weapon->GetFloorFireCount(), 1);
	Scope.Tick(Flame.FloorFireDuration - 1.f);
	TestEqual(TEXT("It burns on"), Scope.Weapon->GetFloorFireCount(), 1);
	Scope.Tick(3.f);
	TestEqual(TEXT("It goes out"), Scope.Weapon->GetFloorFireCount(), 0);

	// A sweep over the floor.
	int32 Most = 0;
	Scope.Press();
	for (int32 Step = 0; Step < 80; ++Step)
	{
		const float Angle = FMath::DegreesToRadians(-60.f + 1.5f * Step);
		Scope.Player->GetController()->SetControlRotation((FVector(500.f * FMath::Cos(Angle), 500.f * FMath::Sin(Angle), FloorZ) - Scope.Player->GetCameraComponent()->GetComponentLocation()).Rotation());
		Scope.Tick(0.1f);
		Most = FMath::Max(Most, Scope.Weapon->GetFloorFireCount());
	}
	Scope.Release();
	AddInfo(FString::Printf(TEXT("sweep: %d fires"), Most));
	TestTrue(TEXT("A sweep leaves several"), Most >= 3 && Most <= Flame.MaxFloorFires);

	// The player's own fire hurts.
	const FFlameScope Own;
	Own.Aim(FVector(60.f, 0.f, FloorZ));
	const float Health = Own.Player->GetCurrentHealth();
	Own.Burn(1.5f);
	Own.Tick(0.5f);
	AddInfo(FString::Printf(TEXT("player %.1f -> %.1f"), Health, Own.Player->GetCurrentHealth()));
	TestTrue(TEXT("Own fire hurts"), (Own.Player->GetCurrentHealth() < Health) == (Flame.OwnerDamageScale > 0.f));
	return true;
}

FLAME_TEST(FFlamethrowerFuelTest, "Fuel")
bool FFlamethrowerFuelTest::RunTest(const FString& Parameters)
{
	const FFlameScope Scope;
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	Scope.Aim(Ahead(Scope, 800.f));
	Scope.Press();
	float Seconds = 0.f;
	while (Scope.Weapon->IsStreamBurning() && Seconds < 60.f) { Scope.Tick(0.05f); Seconds += 0.05f; }
	AddInfo(FString::Printf(TEXT("a tank lasts %.1f s"), Seconds));
	TestTrue(TEXT("The tank runs empty"), Seconds > 2.f && Seconds < 60.f && Scope.Weapon->GetLeftAmmoInCurrentMag() == 0);
	Scope.Run(5.f);
	TestTrue(TEXT("Reloaded from the reserve"), Scope.Weapon->GetLeftAmmoInCurrentMag() > 0);

	Scope.Press();
	Scope.Tick(0.3f);
	TestTrue(TEXT("Burns again"), Scope.Weapon->IsStreamBurning());
	Scope.Weapon->Unequip(Scope.Player);
	TestFalse(TEXT("Putting it away stops it"), Scope.Weapon->IsStreamBurning());
	const int32 Fuel = Scope.Weapon->GetLeftAmmoInCurrentMag();
	Scope.Run(1.f);
	TestEqual(TEXT("No fuel is used in the bag"), Scope.Weapon->GetLeftAmmoInCurrentMag(), Fuel);
	return true;
}

FLAME_TEST(FFlamethrowerAirTest, "OxygenAndGas")
bool FFlamethrowerAirTest::RunTest(const FString& Parameters)
{
	{
		const FFlameScope Scope;
		ARoom* Room = SpawnFlameRoom(Scope);
		if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
		Room->SetOxygenConcentration(0.05f);
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(400.f, 0.f, 0.f), 180.f);
		Scope.Aim(Ahead(Scope, 400.f));
		const int32 Fuel = Scope.Weapon->GetLeftAmmoInCurrentMag();
		Scope.Burn(1.f);
		TestTrue(TEXT("Fuel is used"), Scope.Weapon->GetLeftAmmoInCurrentMag() < Fuel);
		TestTrue(TEXT("But nothing burns"), !Scope.Weapon->IsStreamBurning() && Scope.Weapon->GetFloorFireCount() == 0 && !Enemy->FindComponentByClass<UBurnStatusComponent>()->IsBurning()); // It loses health without air anyway.
	}
	TGuardValue<bool> Explosions(GetMutableDefault<UFireSettings>()->bEnableGasExplosion, true);
	const FFlameScope Scope(FVector(-700.f, 0.f, 0.f));
	ARoom* Room = SpawnFlameRoom(Scope);
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	Scope.Tick(0.2f);
	Room->AddGas(Room->GetRoomVolume() * 0.08f);
	Scope.Tick(0.3f);
	const float Before = Room->GetGasConcentration();
	Scope.Aim(Ahead(Scope, 0.f));
	Scope.Burn(0.5f);
	AddInfo(FString::Printf(TEXT("gas %.3f -> %.3f"), Before, Room->GetGasConcentration()));
	TestTrue(TEXT("Room gas explodes"), Before > 0.05f && Room->GetGasConcentration() < 0.5f * Before);
	return true;
}

FLAME_TEST(FFlamethrowerPilotTest, "Pilot")
bool FFlamethrowerPilotTest::RunTest(const FString& Parameters)
{
	const FFlameScope Scope;
	ARoom* Room = SpawnFlameRoom(Scope);
	if (!TestNotNull(TEXT("Weapon in hand"), Scope.Weapon)) { return false; }
	Scope.Tick(0.1f);
	TestTrue(TEXT("Burns while the weapon waits"), Scope.Weapon->IsPilotBurning());
	Scope.Press();
	Scope.Tick(0.3f);
	TestTrue(TEXT("The stream takes over"), Scope.Weapon->IsStreamBurning() && !Scope.Weapon->IsPilotBurning());
	Scope.Release();
	Scope.Tick(0.2f);
	TestTrue(TEXT("Back after the stream"), !Scope.Weapon->IsStreamBurning() && Scope.Weapon->IsPilotBurning());
	const float Air = Room->GetOxygenConcentration();
	Room->SetOxygenConcentration(0.05f);
	Scope.Tick(0.1f);
	TestFalse(TEXT("Out without oxygen"), Scope.Weapon->IsPilotBurning());
	Room->SetOxygenConcentration(Air);
	Scope.Tick(0.1f);
	TestTrue(TEXT("Burns again with air"), Scope.Weapon->IsPilotBurning());
	// What the end of the unequip motion does, without the inventory taking the next item in hand.
	static_cast<FOpenFlamethrower*>(Scope.Weapon)->UnequipWeapon_Legacy(Scope.Player);
	Scope.Tick(0.1f);
	TestTrue(TEXT("Put away"), Scope.Weapon->GetCurrentState() == EWeaponStateType::WeaponStateType_Unequipped);
	TestTrue(TEXT("Out and without a tick when put away"), !Scope.Weapon->IsPilotBurning() && !Scope.Weapon->IsActorTickEnabled());
	Scope.Weapon->Equip(Scope.Player);
	Scope.Tick(3.f);
	TestTrue(TEXT("Burns again when taken out"), Scope.IsReady() && Scope.Weapon->IsPilotBurning());
	return true;
}

#endif
