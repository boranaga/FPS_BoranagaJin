// FPS.Throwable.ChemLight.*: glow sticks that mark a place (Docs/ChemLight_Design.md).

#include "ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/PointLightComponent.h"
#include "Characters/DamageParams.h"
#include "Engine/GameInstance.h"
#include "Items/Weapons/ThrowableWeapon/ChemLight.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightSubsystem.h"
#include "Objects/Room.h"
#include "SaveSystem/SaveGameCustom.h"
#include "SaveSystem/SaveGameSubsystem.h"
#include "SaveSystem/SaveDataTypes.h"

using namespace ThrowableTests;

namespace ChemLightTests
{
	// Opens the private capture and restore of the world actors for the test.
	using FCapture = void (USaveGameSubsystem::*)(UFPSGameSave&);
	using FRestore = void (USaveGameSubsystem::*)(const UFPSGameSave&);
	FCapture CaptureActors();
	FRestore RestoreActors();
	template <FCapture Capture, FRestore Restore>
	struct TOpenSave
	{
		friend FCapture CaptureActors() { return Capture; }
		friend FRestore RestoreActors() { return Restore; }
	};
	template struct TOpenSave<&USaveGameSubsystem::CaptureWorldActorData_Upgrade, &USaveGameSubsystem::RestoreRuntimeSpawnedWorldActorData>;

	struct FOpen : AChemLight
	{
		using AThrowableWeapon::PrepareToFire;
		using AThrowableWeapon::HandleSingleFire;
	};
	void Throw(AChemLight* Weapon)
	{
		void (AChemLight::*Aim)() = &FOpen::PrepareToFire;
		void (AChemLight::*Fire)(int32) = &FOpen::HandleSingleFire;
		(Weapon->*Aim)();
		(Weapon->*Fire)(0);
	}

	UClass* PickUpClass(const TCHAR* Name) { return LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/%s.%s_C"), Name, Name)); }

	EPickupResult Store(const FScope& Scope, const TCHAR* Name)
	{
		AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(PickUpClass(Name), Scope.Player->GetActorLocation(), FRotator::ZeroRotator, true);
		return PickUp ? Scope.Player->GetInventorySystemComponent()->TryStorePickup(PickUp) : EPickupResult::Failed;
	}

	void SetTotal(AThrowableWeapon* Weapon, int32 Value) { FindFProperty<FIntProperty>(Weapon->GetClass(), TEXT("TotalAmmo"))->SetPropertyValue_InContainer(Weapon, Value); }

	TArray<AChemLightMarker*> Markers(const FScope& Scope)
	{
		TArray<AChemLightMarker*> Out;
		Scope.World->GetSubsystem<UChemLightSubsystem>()->FindWithin(FVector::ZeroVector, 1.e6f, Out);
		return Out;
	}

	AChemLightMarker* Place(const FScope& Scope, const FVector& Location)
	{
		return Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AChemLightMarker>(PickUpClass(TEXT("BP_ChemLightMarker")), Location, FRotator::ZeroRotator, true);
	}

	AThrowableWeaponProjectile* DropStick(const FScope& Scope, const FVector& From)
	{
		AThrowableWeaponProjectile* Stick = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("ChemLight")), From, FRotator::ZeroRotator);
		Stick->InitProjectile(Scope.Player, nullptr);
		Stick->LaunchProjectile(From, FVector::DownVector, 50.f);
		return Stick;
	}

	bool Glows(const AChemLightMarker* Stick) { return Stick && Stick->GetGlow()->GetVisibleFlag() && Stick->GetGlow()->Intensity > 0.f && !Stick->GetGlow()->CastShadows; }
}

using namespace ChemLightTests;

THROWABLE_TEST(FChemLightThrowTest, "ChemLight.ThrowAndPickUp")
bool FChemLightThrowTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	TestTrue(TEXT("New sticks"), Store(Scope, TEXT("BP_PickUp_ChemLight")) == EPickupResult::Stored);
	Scope.Tick(4.f);
	AChemLight* Weapon = Cast<AChemLight>(const_cast<AItem*>(Inventory->GetCurrentItem()));
	if (!TestNotNull(TEXT("In the hand"), Weapon)) { return false; }
	TestEqual(TEXT("A bundle of three"), Weapon->GetTotalAmmo(), 3);
	TestEqual(TEXT("New ones do not glow"), Markers(Scope).Num(), 0);
	Throw(Weapon);
	Scope.Tick(0.7f);
	TestEqual(TEXT("Used up"), Weapon->GetTotalAmmo(), 2);
	const AThrowableWeaponProjectile* Flying = nullptr;
	for (TActorIterator<AThrowableWeaponProjectile> It(Scope.World); It; ++It) { if (It->IsActiveInPool() && It->GetChemGlow()) { Flying = *It; } }
	TestTrue(TEXT("Glows in the air"), Flying && Flying->GetChemGlow()->GetVisibleFlag());
	Scope.Tick(8.f);
	TArray<AChemLightMarker*> Lying = Markers(Scope);
	if (!TestEqual(TEXT("Lies there"), Lying.Num(), 1)) { return false; }
	TestTrue(TEXT("Glows on the floor"), Glows(Lying[0]) && FMath::IsNearlyEqual(Lying[0]->GetActorLocation().Z, FloorZ + AChemLightMarker::StickRadius, 1.f));
	TestTrue(TEXT("Projectile is dark and back in the pool"), Flying && !Flying->IsActiveInPool() && !Flying->GetChemGlow()->GetVisibleFlag());
	AddInfo(FString::Printf(TEXT("case throw: %.0f cm away, up %s"), FVector::Dist2D(Lying[0]->GetActorLocation(), Scope.Player->GetActorLocation()), *Lying[0]->GetActorUpVector().ToCompactString()));

	SetTotal(Weapon, 20);
	TestTrue(TEXT("Full"), Inventory->TryStorePickup(Lying[0]) == EPickupResult::AmmoFull && Glows(Lying[0]));
	SetTotal(Weapon, 2);
	TestTrue(TEXT("Taken"), Inventory->TryStorePickup(Lying[0]) == EPickupResult::Stored);
	TestEqual(TEXT("One back"), Weapon->GetTotalAmmo(), 3);
	Lying[0]->DeactivateItemPickUp_Pool(); // What the interaction does
	TestEqual(TEXT("Gone"), Markers(Scope).Num(), 0);
	return true;
}

THROWABLE_TEST(FChemLightNoWeaponTest, "ChemLight.PickUpWithoutWeapon")
bool FChemLightNoWeaponTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	TestTrue(TEXT("Taken"), Store(Scope, TEXT("BP_ChemLightMarker")) == EPickupResult::Stored);
	Scope.Tick(4.f);
	const AChemLight* Weapon = Cast<AChemLight>(Scope.Player->GetInventorySystemComponent()->GetCurrentItem());
	TestTrue(TEXT("One stick"), Weapon && Weapon->GetTotalAmmo() == 1);
	return true;
}

THROWABLE_TEST(FChemLightSaveTest, "ChemLight.Save")
bool FChemLightSaveTest::RunTest(const FString& Parameters)
{
	const FVector Places[] = { FVector(500.f, 0.f, FloorZ + 1.f), FVector(900.f, 300.f, FloorZ + 1.f), FVector(-700.f, 200.f, FloorZ + 1.f) };
	UFPSGameSave* Save = nullptr;
	for (int32 Round = 0; Round < 3; ++Round)
	{
		const FScope Scope;
		UGameInstance* Game = NewObject<UGameInstance>(GEngine);
		Game->InitializeStandalone();
		UWorld* Own = Game->GetWorldContext()->World();
		Game->GetWorldContext()->SetCurrentWorld(Scope.World);
		USaveGameSubsystem* Saver = Game->GetSubsystem<USaveGameSubsystem>();
		if (Round == 0) { for (const FVector& Spot : Places) { Place(Scope, Spot); } DropStick(Scope, FVector(0.f, 900.f, 800.f)); }
		else { (Saver->*RestoreActors())(*Save); }
		Scope.Tick(0.3f);
		const TArray<AChemLightMarker*> Sticks = Markers(Scope);
		TestEqual(TEXT("Three sticks"), Sticks.Num(), 3);
		for (const FVector& Spot : Places)
		{
			const AChemLightMarker* const* Found = Sticks.FindByPredicate([&Spot](const AChemLightMarker* Stick) { return Stick->GetActorLocation().Equals(Spot, 1.5f); });
			TestTrue(TEXT("Glows at the same place"), Found && Glows(*Found) && (*Found)->GetAmmo() == 1 && (*Found)->WasRestored() == (Round > 0));
		}
		Save = NewObject<UFPSGameSave>();
		Save->AddToRoot();
		(Saver->*CaptureActors())(*Save);
		AddInfo(FString::Printf(TEXT("case round %d: %d saved"), Round, Save->RuntimeSpawnedWorldActorData.Num()));
		Game->GetWorldContext()->SetCurrentWorld(Own);
		Game->Shutdown();
		GEngine->DestroyWorldContext(Own);
		Own->DestroyWorld(false);
	}
	return true;
}

THROWABLE_TEST(FChemLightPoolTest, "ChemLight.Pool")
bool FChemLightPoolTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	const AThrowableWeaponProjectile* First = DropStick(Scope, FVector(300.f, 0.f, 0.f));
	const UStaticMeshComponent* Mesh = First->GetProjectileMesh();
	const UMaterialInterface* Lit = Mesh->GetMaterial(0);
	Scope.Tick(4.f);
	TestFalse(TEXT("Returned"), First->IsActiveInPool());
	const AThrowableWeaponProjectile* Again = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("ChemLight")), FVector::ZeroVector, FRotator::ZeroRotator);
	TestTrue(TEXT("Same one, dark"), Again == First && !First->GetChemGlow()->GetVisibleFlag() && Mesh->GetMaterial(0) != Lit);
	return true;
}

THROWABLE_TEST(FChemLightMovingTest, "ChemLight.Moving")
bool FChemLightMovingTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	Scope.SpawnBox(FVector(400.f, 0.f, 100.f), FVector(200.f, 200.f, 20.f)); // Movable, top at 110
	AStaticMeshActor* Lift = nullptr;
	for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It) { if (It->GetActorLocation().X > 100.f) { Lift = *It; } }
	DropStick(Scope, FVector(400.f, 0.f, 140.f));
	Scope.Tick(2.f);
	TArray<AChemLightMarker*> Sticks = Markers(Scope);
	if (!TestEqual(TEXT("On the lift"), Sticks.Num(), 1)) { return false; }
	const AChemLightMarker* Stick = Sticks[0];
	for (int32 Step = 0; Step < 40; ++Step) { Lift->SetActorLocation(Lift->GetActorLocation() + FVector(0.f, 0.f, 10.f)); Scope.Tick(0.05f); }
	TestTrue(TEXT("Rides"), FMath::IsNearlyEqual(Stick->GetActorLocation().Z, 511.f, 2.f));
	Lift->Destroy();
	Scope.Tick(3.f);
	TestTrue(TEXT("Falls to the floor"), IsValid(Stick) && Glows(Stick) && FMath::IsNearlyEqual(Stick->GetActorLocation().Z, FloorZ + 1.f, 1.f));
	AddInfo(FString::Printf(TEXT("case moving: %s"), *Stick->GetActorLocation().ToCompactString()));

	// Somebody stands below: it does not stay on the head.
	const AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(-600.f, 0.f, 0.f), 0.f);
	DropStick(Scope, FVector(-600.f, 0.f, 140.f));
	Scope.Tick(6.f);
	Sticks = Markers(Scope);
	TestTrue(TEXT("Beside the Enemy on the floor"), Sticks.Num() == 2 && Sticks.ContainsByPredicate([&](const AChemLightMarker* It) { return It != Stick && It->GetActorLocation().Z < FloorZ + 3.f; }));
	return true;
}

THROWABLE_TEST(FChemLightNeverStopsTest, "ChemLight.NeverStops")
bool FChemLightNeverStopsTest::RunTest(const FString& Parameters)
{
	const FRowScope Data(TEXT("ChemLight"));
	Data.Row->InitialLifeSpan = 0.5f;
	const FScope Scope;
	const AThrowableWeaponProjectile* Stick = DropStick(Scope, FVector(300.f, 0.f, 1500.f));
	Scope.Tick(1.f);
	TestTrue(TEXT("Put on the floor below"), !Stick->IsActiveInPool() && Markers(Scope).Num() == 1 && Markers(Scope)[0]->GetActorLocation().Z < FloorZ + 3.f);
	const AThrowableWeaponProjectile* Lost = DropStick(Scope, FVector(9000.f, 0.f, 0.f)); // Beside the floor
	Scope.Tick(1.f);
	TestTrue(TEXT("Gone below the level"), !Lost->IsActiveInPool() && Markers(Scope).Num() == 1);
	return true;
}

THROWABLE_TEST(FChemLightDurableTest, "ChemLight.Durable")
bool FChemLightDurableTest::RunTest(const FString& Parameters)
{
	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	ARoom* Room = Scope.World->SpawnActor<ARoom>(ARoom::StaticClass(), FTransform(FVector(2000.f, 0.f, 50.f)));
	AChemLightMarker* Stick = Place(Scope, FVector(300.f, 0.f, FloorZ + 1.f));
	Place(Scope, FVector(2000.f, 0.f, FloorZ + 1.f));
	for (const EGameDamageType Type : { EGameDamageType::Melee, EGameDamageType::Explosion, EGameDamageType::Fire })
	{
		FDamageParams Damage;
		Damage.DamageAmount = 500.f;
		Damage.DamageType = Type;
		Stick->ReceiveDamage(Damage);
	}
	Stick->Ignite();
	Scope.Detonate(TEXT("Grenade"), FVector(350.f, 0.f, FloorZ + 10.f));
	Scope.Detonate(TEXT("Molotov"), FVector(300.f, 0.f, FloorZ + 10.f));
	Scope.Tick(0.5f);
	Room->AddGas(Room->GetRoomVolume() * 0.08f);
	Scope.Tick(3.f);
	AddInfo(FString::Printf(TEXT("case durable: gas %.4f, %d sticks"), Room->GetGasConcentration(), Markers(Scope).Num()));
	TestTrue(TEXT("Still glows"), Markers(Scope).Num() == 2 && Glows(Stick) && !Stick->IsBurning());
	TestTrue(TEXT("Does not light gas"), Room->GetGasConcentration() > 0.07f);
	return true;
}

THROWABLE_TEST(FChemLightInvestigateTest, "ChemLight.EnemyInvestigate")
bool FChemLightInvestigateTest::RunTest(const FString& Parameters)
{
	// 0: in the open, 1: behind a wall, 2: too far away, 3: from a save, 4: in the light of a flare that burns there, 5: taken on the way
	for (int32 Case = 0; Case < 6; ++Case)
	{
		const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
		if (Case == 1) { Scope.SpawnBox(FVector(400.f, 0.f, 50.f), FVector(20.f, 2000.f, 300.f)); }
		BuildNavigation(Scope);
		TickWithNavigation(Scope, 0.5f, [] {});
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector::ZeroVector, 0.f);
		const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		const FVector Spot(Case == 2 ? 1500.f : 800.f, 0.f, FloorZ + 1.f);
		if (Case == 4)
		{
			AThrowableWeaponProjectile* Flare = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Flare")), Spot, FRotator::ZeroRotator);
			Flare->InitProjectile(Scope.Player, nullptr);
			Flare->LaunchProjectile(FVector(900.f, 0.f, FloorZ + 30.f), FVector::DownVector, 50.f);
			Flare->LightFlare();
			TickWithNavigation(Scope, 1.f, [] {});
		}
		AChemLightMarker* Stick = Place(Scope, Spot);
		if (Case == 3) { Stick->OnAfterLoad(); }
		bool bLooked = false;
		float Closest = BIG_NUMBER;
		TickWithNavigation(Scope, 12.f, [&]
		{
			bLooked |= State->GetCurrentState() == EEnemyStateType::Investigate;
			Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), Spot));
			if (Case == 5 && bLooked && IsValid(Stick) && Stick->IsActiveInPool()) { Stick->DeactivateItemPickUp_Pool(); }
		});
		AddInfo(FString::Printf(TEXT("case %d: looked %d, closest %.0f, %s"), Case, bLooked, Closest, *StateName(Enemy)));
		TestTrue(TEXT("Looks at what it can see"), bLooked == (Case == 0 || Case == 5));
		TestTrue(TEXT("Goes there"), (Closest < 200.f) == (Case == 0 || Case == 5));
		TestTrue(TEXT("Goes on afterwards"), State->GetCurrentState() != EEnemyStateType::Investigate);
		if (Case != 0) { continue; }
		// The cooldown is over, but it knows this one.
		bLooked = false;
		TickWithNavigation(Scope, 25.f, [&] { bLooked |= State->GetCurrentState() == EEnemyStateType::Investigate; });
		TestFalse(TEXT("Not twice"), bLooked);
		Enemy->SetActorLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Place(Scope, FVector(700.f, 200.f, FloorZ + 1.f));
		TickWithNavigation(Scope, 3.f, [&] { bLooked |= State->GetCurrentState() == EEnemyStateType::Investigate; });
		TestTrue(TEXT("A new one again"), bLooked);
	}
	return true;
}

THROWABLE_TEST(FChemLightTrailTest, "ChemLight.EnemyTrail")
bool FChemLightTrailTest::RunTest(const FString& Parameters)
{
	const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
	BuildNavigation(Scope);
	TickWithNavigation(Scope, 0.5f, [] {});
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector::ZeroVector, 0.f);
	for (int32 Index = 1; Index <= 6; ++Index) { Place(Scope, FVector(500.f * Index, 0.f, FloorZ + 1.f)); }
	float Farthest = 0.f;
	int32 Looks = 0;
	bool bWas = false;
	TickWithNavigation(Scope, 25.f, [&]
	{
		const bool bIs = Enemy->GetStateMachineComponent()->GetCurrentState() == EEnemyStateType::Investigate;
		Looks += bIs && !bWas;
		bWas = bIs;
		Farthest = FMath::Max(Farthest, Enemy->GetActorLocation().X);
	});
	AddInfo(FString::Printf(TEXT("case trail: %d looks, came as far as %.0f"), Looks, Farthest));
	TestEqual(TEXT("Only the first one"), Looks, 1);
	TestTrue(TEXT("Does not follow the trail"), Farthest > 300.f && Farthest < 900.f);
	return true;
}

THROWABLE_TEST(FChemLightBusyTest, "ChemLight.EnemyBusy")
bool FChemLightBusyTest::RunTest(const FString& Parameters)
{
	{
		const FScope Scope(FVector(1500.f, 0.f, 0.f));
		BuildNavigation(Scope);
		TickWithNavigation(Scope, 0.5f, [] {});
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector::ZeroVector, 0.f);
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		State->NotifyThreatSeen(Scope.Player);
		State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		const AChemLightMarker* Stick = Place(Scope, FVector(500.f, 300.f, FloorZ + 1.f));
		bool bLooked = false;
		TickWithNavigation(Scope, 3.f, [&] { State->NotifyThreatSeen(Scope.Player); bLooked |= State->GetCurrentState() == EEnemyStateType::Investigate; });
		TestTrue(TEXT("Goes on chasing and remembers the stick"), !bLooked && State->KnowsChemLight(*Stick));
	}
	// It lands behind the back of an Enemy. 0: near, 1: out of earshot
	for (int32 Case = 0; Case < 2; ++Case)
	{
		const FScope Scope(FVector(-4000.f, -4000.f, 0.f));
		Scope.World->CreateAISystem(); // Hearing
		BuildNavigation(Scope);
		TickWithNavigation(Scope, 0.5f, [] {});
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector::ZeroVector, 0.f);
		const UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		TickWithNavigation(Scope, 1.f, [] {});
		const float Distance = Case == 0 ? 500.f : 1000.f;
		// Hearing only: it could turn around and see the stick.
		FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bInvestigateChemLight"))->SetPropertyValue_InContainer(const_cast<UEnemyStateMachineComponent*>(State), false);
		DropStick(Scope, FVector(-Distance, 0.f, 100.f));
		TSet<FString> Seen;
		float Closest = BIG_NUMBER, Away = 0.f;
		TickWithNavigation(Scope, 8.f, [&]
		{
			Seen.Add(StateName(Enemy));
			Closest = FMath::Min(Closest, FVector::Dist2D(Enemy->GetActorLocation(), FVector(-Distance, 0.f, 0.f)));
			Away = FMath::Max(Away, Enemy->GetActorLocation().X);
		});
		AddInfo(FString::Printf(TEXT("case noise %d: %s, closest %.0f, away %.0f"), Case, *FString::Join(Seen, TEXT(" ")), Closest, Away));
		TestTrue(TEXT("Comes to look only when it is near"), Seen.Contains(TEXT("Investigate")) == (Case == 0) && (Closest < 200.f) == (Case == 0));
		TestTrue(TEXT("Never runs away"), !Seen.Contains(TEXT("EvadeImpact")) && !Seen.Contains(TEXT("Flee")) && Away < 100.f);
	}
	return true;
}

THROWABLE_TEST(FChemLightSlotsTest, "ChemLight.Slots")
bool FChemLightSlotsTest::RunTest(const FString& Parameters)
{
	const FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	for (const TCHAR* Name : { TEXT("BP_PickUp_Grenade"), TEXT("BP_PickUp_SmokeGrenade"), TEXT("BP_PickUp_Flashbang"), TEXT("BP_PickUp_Molotov"), TEXT("BP_PickUp_Flare"), TEXT("BP_PickUp_ChemLight") })
	{
		TestTrue(Name, Store(Scope, Name) == EPickupResult::Stored);
		Scope.Tick(3.f);
	}
	const TArray<FInventorySlot>* Slots = Inventory->GetInventoryConst(EInventoryName::ThrowableWeapon);
	TestTrue(TEXT("Six kinds at once"), Slots && Slots->Num() == 6 && !Slots->ContainsByPredicate([](const FInventorySlot& Slot) { return Slot.IsEmpty(); }));

	FPlayerSaveData Data;
	Scope.Player->WritePlayerSaveData(Data);
	Data.ThrowableWeaponInventorySlots.SetNum(3); // An old save
	ACharacterPlayer* Loaded = Scope.Spawn<ACharacterPlayer>(Scope.Player->GetClass(), FTransform(FVector(0.f, 500.f, 0.f)));
	Loaded->LoadPlayerSaveData(Data);
	const TArray<FInventorySlot>* Old = Loaded->GetInventorySystemComponent()->GetInventoryConst(EInventoryName::ThrowableWeapon);
	int32 Used = 0;
	for (const FInventorySlot& Slot : *Old) { Used += !Slot.IsEmpty(); }
	TestTrue(TEXT("Old save gets three more slots"), Old->Num() == 6 && Used == 3);
	return true;
}

#endif
