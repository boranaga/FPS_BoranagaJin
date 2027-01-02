// FPS.ElectricWire.*: wires that hang down and are live after they were cut (Docs/DestructibleElectricWire.md).

#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Objects/DestructibleElectricWire.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/PowerGenerator.h"
#include "Objects/Repair/RepairSubsystem.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace ElectricWireTests
{
	using ThrowableTests::FScope;
	using ThrowableTests::FloorZ;

	template <typename T>
	T& Ref(UObject* Object, const TCHAR* Name)
	{
		FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		check(Property);
		return *Property->ContainerPtrToValuePtr<T>(Object);
	}

	/** Far away from the player of the scope. */
	const FVector Far(-4000.0, -4000.0, 0.0);

	/** The Blueprint along the points, without sparks unless they are asked for. */
	ADestructibleElectricWire* SpawnWire(const FScope& Scope, const TArray<FVector>& Points, bool bSparks = false)
	{
		UClass* Class = LoadClass<ADestructibleElectricWire>(nullptr, TEXT("/Game/BORANAGA/Objects/ElectricWire/BP_DestructibleElectricWire.BP_DestructibleElectricWire_C"));
		ADestructibleElectricWire* Wire = Scope.World->SpawnActorDeferred<ADestructibleElectricWire>(Class, FTransform(Points[0]));
		USplineComponent* Spline = const_cast<USplineComponent*>(Wire->GetWireSpline());
		TArray<FVector> Local;
		for (const FVector& Point : Points) { Local.Add(Point - Points[0]); }
		Spline->SetSplinePoints(Local, ESplineCoordinateSpace::Local);
		for (int32 Point = 0; Point < Points.Num(); ++Point) { Spline->SetSplinePointType(Point, ESplinePointType::Linear); }
		if (!bSparks) { Ref<float>(Wire, TEXT("SparkDamage")) = 0.f; }
		Wire->FinishSpawning(FTransform(Points[0]));
		return Wire;
	}

	void Shoot(ADestructibleElectricWire* Wire, const FVector& Point, const FVector& Direction = FVector::ZeroVector)
	{
		FDamageParams Damage;
		Damage.DamageAmount = 15.f;
		Damage.DamageType = EGameDamageType::Bullet;
		Damage.ImpactPoint = Point;
		Damage.HitDirection = Direction;
		Wire->ReceiveDamage(Damage);
	}

	bool IsAwake(const ADestructibleElectricWire* Wire)
	{
		TArray<UElectricWireSegment*> Bodies;
		Wire->GetComponents(Bodies);
		return Bodies.ContainsByPredicate([](UElectricWireSegment* Body) { return Body->IsSimulatingPhysics() && Body->IsAnyRigidBodyAwake(); });
	}
}

// The tests stay in the namespace: files of a unity build share their names.
namespace ElectricWireTests
{
#define WIRE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.ElectricWire." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

WIRE_TEST(FWireCeilingTest, "Ceiling")
bool FWireCeilingTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	// 3.5 m above the floor, 8 m long.
	Scope.SpawnBox(FVector(400, 0, 265), FVector(1000, 400, 20));
	ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 0, 250), FVector(800, 0, 250) });
	Scope.Tick(0.2f);
	TestTrue(TEXT("Whole: no ends, no tick"), Wire->GetCutEnds().IsEmpty() && !Wire->IsActorTickEnabled() && !Wire->IsLive());

	FHitResult Hit;
	const FCollisionShape Bullet = FCollisionShape::MakeSphere(3.f);
	TestTrue(TEXT("Shots hit it"), Scope.World->SweepSingleByChannel(Hit, FVector(600, -300, 250), FVector(600, 300, 250), FQuat::Identity, ECC_GameTraceChannel3, Bullet) && Hit.GetActor() == Wire);
	TestFalse(TEXT("Nobody is blind behind it"), Scope.World->LineTraceTestByChannel(FVector(600, -300, 250), FVector(600, 300, 250), ECC_Visibility));

	Shoot(Wire, FVector(600, 0, 250), FVector(0, 1, 0));
	TArray<FVector> Ends = Wire->GetCutEnds();
	if (!TestEqual(TEXT("Two ends"), Ends.Num(), 2)) { return false; }
	TestTrue(TEXT("Cut where it was hit"), FVector::Dist(Ends[0], FVector(600, 0, 250)) < 3.0 && FVector::Dist(Ends[1], FVector(600, 0, 250)) < 3.0);
	double Longest = 0.0, Lowest = 1000.0;
	for (int32 Step = 0; Step < 200; ++Step)
	{
		Scope.Tick(0.02f, 0.02f);
		Longest = FMath::Max(Longest, FVector::Dist(Wire->GetCutEnds()[0], FVector(350, 0, 250)));
		Lowest = FMath::Min(Lowest, Wire->GetCutEnds()[0].Z);
	}
	Ends = Wire->GetCutEnds();
	AddInfo(FString::Printf(TEXT("after 4 s: %s and %s, longest %.1f, lowest %.1f"), *Ends[0].ToCompactString(), *Ends[1].ToCompactString(), Longest, Lowest));
	TestTrue(TEXT("Does not stretch"), Longest < 260.0);
	float Time = 4.f;
	for (; Time < 40.f && IsAwake(Wire); Time += 0.5f) { Scope.Tick(0.5f, 0.02f); }
	Ends = Wire->GetCutEnds();
	AddInfo(FString::Printf(TEXT("still after %.1f s: %s and %s"), Time, *Ends[0].ToCompactString(), *Ends[1].ToCompactString()));
	TestTrue(TEXT("Comes to rest"), Time < 40.f);
	// 250 cm come off on the left, the 200 cm up to the end on the right.
	TestTrue(TEXT("The left part hangs from the ceiling at chest height"), FVector::Dist(Ends[0], FVector(350, 0, 0)) < 25.0);
	TestTrue(TEXT("The right part hangs from its end"), FVector::Dist(Ends[1], FVector(800, 0, 50)) < 25.0);
	TestTrue(TEXT("Shots push it a little"), [&]
	{
		TArray<UElectricWireSegment*> Bodies;
		Wire->GetComponents(Bodies);
		UElectricWireSegment** Body = Bodies.FindByPredicate([&](UElectricWireSegment* Other) { return Other->IsSimulatingPhysics() && FMath::Abs(Other->GetComponentLocation().Z - 60.0) < 20.0; });
		if (!Body) { return false; }
		(*Body)->AddImpulseAtLocation(FVector(0, 2000000, 0), (*Body)->GetComponentLocation());
		Scope.Tick(0.1f, 0.02f);
		const double Speed = (*Body)->GetPhysicsLinearVelocity().Size();
		return Speed > 5.0 && Speed < 600.0;
	}());
	return true;
}

WIRE_TEST(FWireFloorTest, "Floor")
bool FWireFloorTest::RunTest(const FString& Parameters)
{
	// Along the foot of a wall and around its corner.
	for (const double Cut : { 200.0, 250.0, 300.0, 350.0, 380.0 })
	{
		for (const float Loose : { 150.f, 250.f })
		{
			const FScope Scope(Far);
			Scope.SpawnBox(FVector(200, 110, 0), FVector(400, 200, 200));
			ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 6, FloorZ + 3), FVector(406, 6, FloorZ + 3), FVector(406, 200, FloorZ + 3) });
			Ref<float>(Wire, TEXT("LooseLength")) = Loose;
			Shoot(Wire, FVector(Cut, 6, FloorZ + 3), FVector(0, -1, 0));
			Scope.Tick(8.f, 0.02f);
			TArray<UElectricWireSegment*> Bodies;
			Wire->GetComponents(Bodies);
			double Lowest = 1000.0, Highest = -1000.0;
			for (const UElectricWireSegment* Body : Bodies)
			{
				Lowest = FMath::Min(Lowest, Body->GetComponentLocation().Z - FloorZ);
				Highest = FMath::Max(Highest, Body->GetComponentLocation().Z - FloorZ);
			}
			const FString What = FString::Printf(TEXT("cut at %.0f, %.0f loose: %.1f to %.1f cm above the floor"), Cut, Loose, Lowest, Highest);
			TestTrue(What + TEXT(", lies on it"), Lowest > 0.0 && Highest < 10.0);
			TestFalse(What + TEXT(", at rest"), IsAwake(Wire));
		}
	}
	return true;
}

WIRE_TEST(FWireShockTest, "Shock")
bool FWireShockTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 0, 250), FVector(800, 0, 250) });
	Shoot(Wire, FVector(400, 0, 250));
	Scope.Tick(12.f, 0.02f);
	const FVector End = Wire->GetCutEnds()[0];
	const float Full = Scope.Player->GetCurrentHealth();

	// Without power it only hangs in the way, and gives way.
	Wire->SetExternalPowerAvailable(false);
	Scope.Player->SetActorLocation(FVector(End.X - 20, 0, 0));
	Scope.Tick(1.5f, 0.02f);
	TestEqual(TEXT("Harmless without power"), Scope.Player->GetCurrentHealth(), Full);
	const double Gap = FVector::Dist2D(Wire->GetCutEnds()[0], Scope.Player->GetActorLocation());
	AddInfo(FString::Printf(TEXT("end %.1f cm beside the player"), Gap));
	TestTrue(TEXT("Pushed out of the body"), Gap > 20.0);

	Scope.World->SpawnActor<APlayerController>()->Possess(Scope.Player);
	Scope.Tick(0.5f, 0.02f);
	const FVector Before = Scope.Player->GetActorLocation();
	Wire->SetExternalPowerAvailable(true);
	Scope.Tick(0.3f, 0.02f);
	TestEqual(TEXT("One shock"), Scope.Player->GetCurrentHealth(), Full - 20.f);
	Scope.Tick(0.5f, 0.02f);
	const double Moved = FVector::Dist2D(Before, Scope.Player->GetActorLocation());
	AddInfo(FString::Printf(TEXT("knocked back %.1f cm"), Moved));
	TestTrue(TEXT("Knocked back"), Moved > 10.0 && Moved < 250.0);
	Scope.Player->SetActorLocation(Far);

	Scope.Tick(6.f, 0.02f);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(Wire->GetCutEnds()[0].X - 25, 0, 0), 180.f);
	const float Health = Enemy->GetCurrentHealth();
	Scope.Tick(0.5f, 0.02f);
	TestTrue(TEXT("Enemies are hurt too"), Enemy->GetCurrentHealth() <= Health - 20.f);
	return true;
}

WIRE_TEST(FWireSparkTest, "Sparks")
bool FWireSparkTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 0, 200), FVector(400, 0, 200) }, true);
	Ref<float>(Wire, TEXT("ShockDamage")) = 0.f;
	Ref<FVector2f>(Wire, TEXT("SparkInterval")) = FVector2f(1.f, 3.f);
	Shoot(Wire, FVector(200, 0, 200));
	Scope.Tick(8.f, 0.02f);
	const float Full = Scope.Player->GetCurrentHealth();
	Scope.Player->SetActorLocation(FVector(Wire->GetCutEnds()[0].X - 60, 0, 0));
	TArray<float> Times;
	float Health = Full;
	for (float Time = 0.f; Time < 14.f; Time += 0.02f)
	{
		Scope.Tick(0.02f, 0.02f);
		if (Scope.Player->GetCurrentHealth() < Health)
		{
			TestEqual(TEXT("Damage of a burst"), Health - Scope.Player->GetCurrentHealth(), 5.f, 0.01f);
			Health = Scope.Player->GetCurrentHealth();
			Times.Add(Time);
		}
	}
	double Shortest = 100.0, Longest = 0.0;
	for (int32 Index = 1; Index < Times.Num(); ++Index)
	{
		Shortest = FMath::Min<double>(Shortest, Times[Index] - Times[Index - 1]);
		Longest = FMath::Max<double>(Longest, Times[Index] - Times[Index - 1]);
	}
	AddInfo(FString::Printf(TEXT("%d bursts hurt, %.2f to %.2f s apart"), Times.Num(), Shortest, Longest));
	TestTrue(TEXT("Again and again"), Times.Num() >= 3);
	TestTrue(TEXT("At random times"), Shortest > 0.95 && Longest - Shortest > 0.05);
	return true;
}

WIRE_TEST(FWireGasTest, "Gas")
bool FWireGasTest::RunTest(const FString& Parameters)
{
	for (const bool bPower : { true, false })
	{
		const FScope Scope(Far);
		UClass* PipeClass = LoadClass<AGasPipe>(nullptr, TEXT("/Game/BORANAGA/Objects/Gas/BP_GasPipe.BP_GasPipe_C"));
		AGasPipe* Pipe = Scope.World->SpawnActorDeferred<AGasPipe>(PipeClass ? PipeClass : AGasPipe::StaticClass(), FTransform::Identity);
		UStaticMeshComponent* Body = Ref<TObjectPtr<UStaticMeshComponent>>(Pipe, TEXT("IntactMesh"));
		Body->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Body->SetWorldScale3D(FVector(0.2, 0.2, 1.0));
		Pipe->FinishSpawning(FTransform::Identity);
		FHitResult Hit;
		if (!TestTrue(TEXT("The pipe is there"), Body->LineTraceComponent(Hit, FVector(300, 0, 0), FVector::ZeroVector, FCollisionQueryParams(NAME_None, true)))) { return false; }
		FDamageParams Bullet;
		Bullet.DamageAmount = 5.f;
		Bullet.DamageType = EGameDamageType::Bullet;
		Pipe->ReceiveDamageAtHit(Bullet, Hit);
		if (!TestEqual(TEXT("Leaking"), Pipe->GetHoleCount(), 1)) { return false; }

		ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(150, -100, 0), FVector(150, 100, 0) }, true);
		Wire->SetExternalPowerAvailable(bPower);
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(60, 200, 0), 0.f);
		const float Health = Enemy->GetCurrentHealth();
		Shoot(Wire, FVector(150, 0, 0));
		Scope.Tick(0.4f, 0.02f);
		AddInfo(FString::Printf(TEXT("power %d: enemy %.1f -> %.1f"), bPower, Health, Enemy->GetCurrentHealth()));
		TestEqual(TEXT("Only a live wire explodes the leak"), Enemy->GetCurrentHealth() < Health - 9.f, bPower);
	}
	return true;
}

WIRE_TEST(FWirePowerTest, "Power")
bool FWirePowerTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 0, 250), FVector(400, 0, 250) });
	APowerGenerator* Generator = Scope.World->SpawnActorDeferred<APowerGenerator>(APowerGenerator::StaticClass(), FTransform(Far));
	Ref<TArray<TObjectPtr<ADestructibleElectricWire>>>(Generator, TEXT("PoweredElectricWires")).Add(Wire);
	Generator->FinishSpawning(FTransform(Far));
	Scope.Tick(0.1f);
	Shoot(Wire, FVector(200, 0, 250));
	TestTrue(TEXT("Live"), Wire->IsLive());
	Generator->SetGeneratorPowered(false);
	TestTrue(TEXT("Dead, but still cut"), !Wire->IsLive() && Wire->GetCutEnds().Num() == 2);
	Generator->SetGeneratorPowered(true);
	TestTrue(TEXT("Live again"), Wire->IsLive());
	return true;
}

WIRE_TEST(FWireStateTest, "RepairAndSave")
bool FWireStateTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	const auto Save = [](ADestructibleElectricWire* Wire)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FSaveGameArchive Archive(Writer);
		Wire->OnBeforeSave();
		Wire->Serialize(Archive);
		return Bytes;
	};
	const auto Load = [](ADestructibleElectricWire* Wire, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes, true);
		FSaveGameArchive Archive(Reader);
		Wire->Serialize(Archive);
		Wire->OnAfterLoad();
	};
	ADestructibleElectricWire* Wire = SpawnWire(Scope, { FVector(0, 0, 250), FVector(400, 0, 250) });
	const TArray<uint8> Whole = Save(Wire);
	Shoot(Wire, FVector(220, 0, 250));
	for (float Time = 0.f; Time < 30.f && (Time < 1.f || IsAwake(Wire)); Time += 0.5f) { Scope.Tick(0.5f, 0.02f); }
	const TArray<uint8> Cut = Save(Wire);
	const TArray<FVector> Ends = Wire->GetCutEnds();

	const URepairSubsystem* Repairs = Scope.World->GetSubsystem<URepairSubsystem>();
	const FVector Eye = Ends[0] + FVector(-20, -150, 20);
	TestTrue(TEXT("The hanging end is the place to repair"), Repairs->FindTarget(Eye, (Ends[0] - Eye).GetSafeNormal(), Scope.Player) == Wire);
	TestTrue(TEXT("Repaired"), Wire->CompleteRepair());
	TestTrue(TEXT("Whole again"), !Wire->IsDead() && Wire->GetCutEnds().IsEmpty() && !Wire->IsActorTickEnabled());
	Shoot(Wire, FVector(100, 0, 250));
	TestEqual(TEXT("Can be cut again"), Wire->GetCutEnds().Num(), 2);

	Load(Wire, Cut);
	TArray<FVector> Loaded = Wire->GetCutEnds();
	if (!TestEqual(TEXT("Loaded cut"), Loaded.Num(), 2)) { return false; }
	TestTrue(TEXT("As it hung"), FVector::Dist(Loaded[0], Ends[0]) < 1.0 && FVector::Dist(Loaded[1], Ends[1]) < 1.0);
	for (int32 Step = 0; Step < 50; ++Step)
	{
		Scope.Tick(0.02f, 0.02f);
		Loaded = Wire->GetCutEnds();
	}
	AddInfo(FString::Printf(TEXT("a second after loading %.1f and %.1f cm away"), FVector::Dist(Loaded[0], Ends[0]), FVector::Dist(Loaded[1], Ends[1])));
	TestTrue(TEXT("Stays there"), FVector::Dist(Loaded[0], Ends[0]) < 15.0 && FVector::Dist(Loaded[1], Ends[1]) < 15.0);
	Load(Wire, Whole);
	TestTrue(TEXT("Loaded whole"), !Wire->IsDead() && Wire->GetCutEnds().IsEmpty());

	ADestructibleElectricWire* Old = Scope.World->SpawnActorDeferred<ADestructibleElectricWire>(ADestructibleElectricWire::StaticClass(), FTransform(FVector(0, 1000, 250)));
	Ref<bool>(Old, TEXT("bStartsCut")) = true;
	Old->FinishSpawning(FTransform(FVector(0, 1000, 250)));
	TestTrue(TEXT("Cut from the start"), Old->IsLive() && Old->GetCutEnds().Num() == 2);
	return true;
}
}

#undef WIRE_TEST
#endif
