// FPS.Temperature.*: temporary world (Docs/RoomTemperature_Design.md, Docs/TemperatureRegulator_Design.md).
// FPS.TemperatureRuntime.Look: needs a real viewport. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5 -game -ExecCmds="Automation RunTests FPS.TemperatureRuntime; Quit" [-TemperatureShots=<folder>]

#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AssetCompilingManager.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerThermalComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/GameViewportClient.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Objects/Atmosphere/RoomTemperatureModel.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/FireAreaComponent.h"
#include "Objects/Gas/GasRoomVolume.h"
#include "Objects/PowerGenerator.h"
#include "Objects/Room.h"
#include "Objects/TemperatureRegulator.h"
#include "SaveSystem/SaveDataTypes.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace TemperatureTests
{
	using ThrowableTests::FScope;

	template <typename T>
	T& Ref(UObject* Object, const TCHAR* Name)
	{
		FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		check(Property);
		return *Property->ContainerPtrToValuePtr<T>(Object);
	}

	/** Size in cm. 1000 x 1000 x 400 = 400 m^3. */
	template <typename T = ARoom>
	T* SpawnRoom(const FScope& Scope, const FVector& Center, float SetPoint = 21.f, float Initial = 21.f, const FVector& Size = FVector(1000, 1000, 400))
	{
		const FTransform Transform(Center);
		T* Room = Scope.World->SpawnActorDeferred<T>(T::StaticClass(), Transform);
		Ref<TObjectPtr<UBoxComponent>>(Room, TEXT("RoomBounds"))->SetBoxExtent(Size / 2);
		Ref<float>(Room, TEXT("SetPoint")) = SetPoint;
		Ref<float>(Room, TEXT("InitialTemperature")) = Initial;
		Room->FinishSpawning(Transform);
		return Room;
	}

	ATemperatureRegulator* SpawnRegulator(const FScope& Scope, const TArray<ARoom*>& Rooms, UClass* Class = ATemperatureRegulator::StaticClass(), const FVector& Location = FVector(-3000, 0, 0))
	{
		const FTransform Transform(Location);
		ATemperatureRegulator* Regulator = Scope.World->SpawnActorDeferred<ATemperatureRegulator>(Class, Transform);
		for (ARoom* Room : Rooms) { Ref<TArray<TObjectPtr<ARoom>>>(Regulator, TEXT("ControlledRooms")).Add(Room); }
		Regulator->FinishSpawning(Transform);
		return Regulator;
	}

	APowerGenerator* SpawnGenerator(const FScope& Scope, ATemperatureRegulator* Regulator)
	{
		APowerGenerator* Generator = Scope.World->SpawnActorDeferred<APowerGenerator>(APowerGenerator::StaticClass(), FTransform(FVector(-3500, 0, 0)));
		if (Regulator) { Ref<TArray<TObjectPtr<ATemperatureRegulator>>>(Generator, TEXT("PoweredTemperatureRegulators")).Add(Regulator); }
		Generator->FinishSpawning(FTransform(FVector(-3500, 0, 0)));
		return Generator;
	}

	void Break(ADestructibleObject* Object)
	{
		FDamageParams Damage;
		Damage.DamageAmount = 100000.f;
		Object->ReceiveDamage(Damage);
	}

	TArray<uint8> Save(AActor* Actor)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FSaveGameArchive Archive(Writer);
		Actor->Serialize(Archive);
		return Bytes;
	}

	void Load(AActor* Actor, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes, true);
		FSaveGameArchive Archive(Reader);
		Actor->Serialize(Archive);
	}
}

#define TEMPERATURE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.Temperature." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

TEMPERATURE_TEST(FTemperatureModelTest, "Model")
bool FTemperatureModelTest::RunTest(const FString& Parameters)
{
	const UTemperatureSettings& Rules = *GetDefault<UTemperatureSettings>();
	const auto Run = [&Rules](float Start, const FRoomTemperatureInputs& Inputs, float Seconds, float Step = 0.2f)
	{
		for (int32 Index = FMath::RoundToInt32(Seconds / Step); Index > 0; --Index) { Start = RoomTemperature::Integrate(Start, Inputs, Rules, Step); }
		return Start;
	};
	FRoomTemperatureInputs In;
	In.VolumeM3 = 406.0;
	TestEqual(TEXT("Regulated room keeps its temperature"), Run(21.f, In, 600.f), 21.f, 0.05f);
	In.WindowLeak = 10.0;
	In.VolumeM3 = 487.0;
	TestEqual(TEXT("Broken window, regulated"), Run(21.f, In, 2000.f), -6.f, 1.f);

	In = FRoomTemperatureInputs();
	In.VolumeM3 = 406.0;
	In.bControlled = false;
	TestEqual(TEXT("Outage: 0 degrees after 5 minutes"), Run(21.f, In, 300.f), 0.f, 0.5f);
	TestEqual(TEXT("The step does not matter"), Run(21.f, In, 300.f, 0.2f), Run(21.f, In, 300.f, 5.f), 0.05f);
	In.SetPoint = -20.f;
	const float Store = Run(-20.f, In, 60.f);
	TestTrue(TEXT("A cold store without power gets colder only slowly"), Store < -20.f && Store > -23.f);

	In = FRoomTemperatureInputs();
	In.VolumeM3 = 406.0;
	In.bControlled = false;
	TestTrue(TEXT("Walls take the heat of a fire"), Run(80.f, In, 120.f) < 45.f);
	In.Flames = 100000.0;
	TestEqual(TEXT("Limit"), Run(21.f, In, 60.f), Rules.MaxTemperature);

	float A = 40.f, B = -20.f;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		RoomTemperature::Exchange(A, B, 100.0, 300.0, 0.02f, 0.2f);
		TestEqual(TEXT("Heat is kept"), A * 100.f + B * 300.f, 4000.f - 6000.f, 0.5f);
	}
	TestTrue(TEXT("They even out"), A < 40.f && B > -20.f && A > B);

	TestEqual(TEXT("Enemy: cold is harmless"), RoomTemperature::GetEnemyHazard01(-60.f, Rules), 0.f);
	TestEqual(TEXT("Enemy: 40"), RoomTemperature::GetEnemyHazard01(40.f, Rules), 0.f);
	TestEqual(TEXT("Enemy: 55"), RoomTemperature::GetEnemyHazard01(55.f, Rules), 0.6f, 0.001f);
	TestEqual(TEXT("Enemy: 100"), RoomTemperature::GetEnemyHazard01(100.f, Rules), 0.8f, 0.001f);
	TestTrue(TEXT("Avoided from 55 on"), RoomTemperature::GetEnemyHazard01(55.5f, Rules) >= FEnemyStrategySettings().HazardAvoidThreshold);
	return true;
}

TEMPERATURE_TEST(FTemperatureBodyTest, "Body")
bool FTemperatureBodyTest::RunTest(const FString& Parameters)
{
	const FPlayerThermalSettings Body;
	TestEqual(TEXT("-20"), Body.GetTarget(-20.f), -1.f);
	TestEqual(TEXT("0"), Body.GetTarget(0.f), -0.5f, 0.001f);
	TestEqual(TEXT("10"), Body.GetTarget(10.f), 0.f);
	TestEqual(TEXT("35"), Body.GetTarget(35.f), 0.f);
	TestEqual(TEXT("60"), Body.GetTarget(60.f), 1.f);
	float Last = -1.f;
	for (float T = -40.f; T < 90.f; T += 1.f)
	{
		TestTrue(TEXT("Steady"), Body.GetTarget(T) >= Last - 0.0001f);
		Last = Body.GetTarget(T);
	}
	TestEqual(TEXT("Slow to freeze"), Body.Advance(0.f, -60.f, 90.f), -0.632f, 0.01f);
	TestEqual(TEXT("Faster to warm up"), Body.Advance(-1.f, 21.f, 30.f), -0.368f, 0.01f);
	TestEqual(TEXT("From cold through the comfortable range to hot"), Body.Advance(-0.5f, 60.f, 0.f), -0.5f);

	for (const float Load : { -0.24f, 0.f, 0.24f })
	{
		TestEqual(TEXT("No effect: stamina"), Body.GetStaminaRecovery(Load), 1.f);
		TestEqual(TEXT("No effect: speed"), Body.GetMoveSpeed(Load), 1.f);
		TestEqual(TEXT("No effect: damage"), Body.GetDamagePerSecond(Load), 0.f);
		TestTrue(TEXT("No effect: shiver"), Body.GetShiver(Load, 3.0).IsZero());
	}
	TestEqual(TEXT("Stamina at the worst"), Body.GetStaminaRecovery(-1.f), 0.4f, 0.001f);
	TestEqual(TEXT("Speed at the worst"), Body.GetMoveSpeed(-1.f), 0.85f, 0.001f);
	TestEqual(TEXT("Heat does not slow down"), Body.GetMoveSpeed(1.f), 1.f);
	TestEqual(TEXT("Heat brings no frost"), Body.GetFrost01(1.f), 0.f);
	TestEqual(TEXT("Damage starts"), Body.GetDamagePerSecond(0.9f), 0.5f, 0.001f);
	TestEqual(TEXT("Damage at the worst"), Body.GetDamagePerSecond(-1.f), 2.f, 0.001f);
	float Largest = 0.f;
	for (double Time = 0.0; Time < 20.0; Time += 0.01) { Largest = FMath::Max(Largest, Body.GetShiver(-1.f, Time).Size()); }
	TestTrue(FString::Printf(TEXT("Shiver stays small (%.2f degrees)"), Largest), Largest > 0.15f && Largest < 0.5f);
	return true;
}

TEMPERATURE_TEST(FTemperatureRegulatorTest, "Regulator")
bool FTemperatureRegulatorTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	ARoom* Far = SpawnRoom(Scope, FVector(20000, 0, 0));
	ARoom* Shared = SpawnRoom(Scope, FVector(30000, 0, 0));
	ARoom* Free = SpawnRoom(Scope, FVector(40000, 0, 0));
	ATemperatureRegulator* First = SpawnRegulator(Scope, { Far, Shared, nullptr });
	ATemperatureRegulator* Second = SpawnRegulator(Scope, { Shared });
	Scope.Tick(0.3f);
	TestTrue(TEXT("Works without a generator"), First->IsOperating() && Far->IsTemperatureControlled());
	Scope.Tick(20.f, 0.2f);
	TestEqual(TEXT("Keeps the temperature"), Far->GetTemperature(), 21.f, 0.05f);

	Break(First);
	TestFalse(TEXT("Broken"), First->IsOperating());
	Scope.Tick(60.f, 0.2f);
	TestEqual(TEXT("Its room cools down"), Far->GetTemperature(), 21.f - 81.f * (1.f - FMath::Exp(-0.06f)), 0.3f);
	TestEqual(TEXT("A second regulator is enough"), Shared->GetTemperature(), 21.f, 0.05f);
	TestEqual(TEXT("A room without any regulator stays warm"), Free->GetTemperature(), 21.f, 0.05f);

	First->SetExternalPowerAvailable(true);
	TestFalse(TEXT("Power does not repair it"), First->IsOperating() || Far->IsTemperatureControlled());
	First->RestoreDestructibleObject();
	TestTrue(TEXT("Repaired"), First->IsOperating() && Far->IsTemperatureControlled());
	const float Cold = Far->GetTemperature();
	Scope.Tick(60.f, 0.2f);
	TestTrue(TEXT("Warms up again"), Far->GetTemperature() > Cold + 1.f);

	First->Destroy();
	Scope.Tick(0.3f);
	TestFalse(TEXT("A regulator that is gone does not count as never there"), Far->IsTemperatureControlled());
	TestTrue(TEXT("Second one still works"), Shared->IsTemperatureControlled() && Second->IsOperating());
	return true;
}

TEMPERATURE_TEST(FTemperatureGeneratorTest, "Generator")
bool FTemperatureGeneratorTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	for (int32 Order = 0; Order < 3; ++Order)
	{
		// Every order of BeginPlay ends the same way.
		ARoom* Room = SpawnRoom(Scope, FVector(20000.f + 10000.f * Order, 0, 0));
		ATemperatureRegulator* Regulator = nullptr;
		APowerGenerator* Generator = nullptr;
		if (Order == 0)
		{
			Regulator = SpawnRegulator(Scope, { Room });
			Generator = SpawnGenerator(Scope, Regulator);
		}
		else
		{
			// The regulator exists, but begins play after its generator.
			const FTransform Transform(FVector(-3000, 1000 * Order, 0));
			Regulator = Scope.World->SpawnActorDeferred<ATemperatureRegulator>(ATemperatureRegulator::StaticClass(), Transform);
			Ref<TArray<TObjectPtr<ARoom>>>(Regulator, TEXT("ControlledRooms")).Add(Room);
			Generator = SpawnGenerator(Scope, Regulator);
			if (Order == 2) { Generator->SetGeneratorPowered(false); }
			Regulator->FinishSpawning(Transform);
		}
		Scope.Tick(0.2f);
		TestEqual(FString::Printf(TEXT("Start %d"), Order), Regulator->IsOperating(), Order != 2);
		Generator->SetGeneratorPowered(true);
		TestTrue(TEXT("On"), Regulator->IsOperating() && Room->IsTemperatureControlled());
		Break(Generator);
		TestFalse(TEXT("Outage stops it"), Regulator->IsOperating() || Room->IsTemperatureControlled());
		TestFalse(TEXT("Without breaking it"), Regulator->HasExternalPower());
		Generator->RestoreDestructibleObject();
		Generator->SetGeneratorPowered(true);
		TestTrue(TEXT("On again"), Regulator->IsOperating() && Room->IsTemperatureControlled());
		Break(Regulator);
		Generator->SetGeneratorPowered(false);
		Generator->SetGeneratorPowered(true);
		TestFalse(TEXT("Power does not start a broken one"), Regulator->IsOperating());
	}

	// PoweredRooms is only about lights.
	ARoom* Room = SpawnRoom(Scope, FVector(60000, 0, 0));
	APowerGenerator* Lights = SpawnGenerator(Scope, nullptr);
	Ref<TArray<TObjectPtr<ARoom>>>(Lights, TEXT("PoweredRooms")).Add(Room);
	Break(Lights);
	Scope.Tick(10.f, 0.2f);
	TestTrue(TEXT("PoweredRooms has no effect"), Room->IsTemperatureControlled());
	TestEqual(TEXT("Still warm"), Room->GetTemperature(), 21.f, 0.05f);
	return true;
}

TEMPERATURE_TEST(FTemperatureNeighborTest, "Neighbors")
bool FTemperatureNeighborTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	const auto Pair = [&Scope](float X, ADestructibleDoor* Door, float GasRate)
	{
		TArray<ARoom*> Rooms = { SpawnRoom(Scope, FVector(X, 0, 0), 0.f, 0.f), SpawnRoom(Scope, FVector(X + 1000.f, 0, 0)) };
		for (ARoom* Room : Rooms)
		{
			Ref<float>(Room, TEXT("GasExchangeRate")) = GasRate;
			if (Door) { Ref<TArray<TObjectPtr<ADestructibleDoor>>>(Room, TEXT("Doors")).Add(Door); }
		}
		return Rooms;
	};
	ADestructibleDoor* Door = ThrowableTests::SpawnObject<ADestructibleDoor>(Scope, ADestructibleDoor::StaticClass(), FVector(40500, 0, 0));
	const TArray<ARoom*> Open = Pair(20000.f, nullptr, 0.f);
	const TArray<ARoom*> Closed = Pair(40000.f, Door, 0.1f);
	Scope.Tick(400.f, 0.2f);
	TestEqual(TEXT("Open way, cold side, also without gas exchange"), Open[0]->GetTemperature(), 7.f, 1.6f);
	TestEqual(TEXT("Open way, warm side"), Open[1]->GetTemperature(), 14.f, 1.6f);
	TestEqual(TEXT("Closed door, cold side"), Closed[0]->GetTemperature(), 0.f, 0.05f);
	TestEqual(TEXT("Closed door, warm side"), Closed[1]->GetTemperature(), 21.f, 0.05f);
	Break(Door);
	Scope.Tick(60.f, 0.2f);
	TestTrue(TEXT("A broken door lets the cold in"), Closed[1]->GetTemperature() < 17.f);
	return true;
}

TEMPERATURE_TEST(FTemperatureRoomChoiceTest, "RoomChoice")
bool FTemperatureRoomChoiceTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	ARoom* Big = SpawnRoom(Scope, FVector(20000, 0, 0), 5.f, 5.f);
	AGasRoomVolume* Gas = SpawnRoom<AGasRoomVolume>(Scope, FVector(20000, 0, 0), 21.f, 21.f, FVector(300, 300, 300));
	const UGasSystemSubsystem* Rooms = Scope.World->GetSubsystem<UGasSystemSubsystem>();
	TestTrue(TEXT("Gas still finds the small volume"), Rooms->FindRoomAt(FVector(20000, 0, 0)) == Gas);
	TestTrue(TEXT("Temperature looks through it"), Rooms->FindTemperatureRoomAt(FVector(20000, 0, 0)) == Big);
	TestNull(TEXT("Nothing outside"), Rooms->FindTemperatureRoomAt(FVector(50000, 0, 0)));

	UTemperatureSettings* Rules = GetMutableDefault<UTemperatureSettings>();
	Rules->bEnableTemperature = false;
	Scope.Player->SetActorLocation(FVector(20000, 0, 0));
	Scope.Tick(0.5f);
	const float Off = Scope.Player->GetThermalComponent()->GetAirTemperature();
	Rules->bEnableTemperature = true;
	Scope.Tick(0.5f);
	TestEqual(TEXT("System off: comfortable"), Off, 21.f);
	TestEqual(TEXT("System on"), Scope.Player->GetThermalComponent()->GetAirTemperature(), 5.f, 0.1f);
	return true;
}

TEMPERATURE_TEST(FTemperatureSaveTest, "Save")
bool FTemperatureSaveTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	TArray<uint8> RoomBytes, RegulatorBytes, OldBytes;
	{
		FScope Scope;
		ARoom* Room = SpawnRoom(Scope, FVector(20000, 0, 0));
		ATemperatureRegulator* Regulator = SpawnRegulator(Scope, { Room });
		Scope.Tick(0.3f);
		// A save from before this feature has no mark.
		OldBytes = Save(Room);
		Break(Regulator);
		Room->SetTemperature(-12.f);
		Room->OnBeforeSave();
		Regulator->OnBeforeSave();
		RoomBytes = Save(Room);
		RegulatorBytes = Save(Regulator);
	}
	FScope Scope;
	ARoom* Room = SpawnRoom(Scope, FVector(20000, 0, 0));
	ATemperatureRegulator* Regulator = SpawnRegulator(Scope, { Room });
	Scope.Tick(0.3f);
	Load(Regulator, RegulatorBytes);
	Regulator->OnAfterLoad();
	Load(Room, RoomBytes);
	Room->OnAfterLoad();
	Scope.Tick(0.3f);
	TestEqual(TEXT("Temperature restored"), Room->GetTemperature(), -12.f, 0.2f);
	TestFalse(TEXT("Still broken"), Regulator->IsOperating() || Room->IsTemperatureControlled());
	Scope.Tick(30.f, 0.2f);
	TestTrue(TEXT("Keeps cooling"), Room->GetTemperature() < -12.5f);

	ARoom* Old = SpawnRoom(Scope, FVector(40000, 0, 0), 21.f, 8.f);
	Load(Old, OldBytes);
	Old->OnAfterLoad();
	TestEqual(TEXT("An old save starts from InitialTemperature"), Old->GetTemperature(), 8.f, 0.01f);

	// Loaded before BeginPlay: the start value must not win.
	const FTransform Late(FVector(60000, 0, 0));
	ARoom* Early = Scope.World->SpawnActorDeferred<ARoom>(ARoom::StaticClass(), Late);
	Load(Early, RoomBytes);
	Early->OnAfterLoad();
	Early->FinishSpawning(Late);
	TestEqual(TEXT("Restored before BeginPlay"), Early->GetTemperature(), -12.f, 0.01f);

	Scope.Player->GetThermalComponent()->SetThermalLoad(-0.7f);
	FPlayerSaveData Data;
	Scope.Player->WritePlayerSaveData(Data);
	TestEqual(TEXT("Body in the save"), Data.ThermalLoad, -0.7f, 0.01f);
	Scope.Player->GetThermalComponent()->SetThermalLoad(0.f);
	Scope.Player->LoadPlayerSaveData(Data);
	TestEqual(TEXT("Body restored"), Scope.Player->GetThermalComponent()->GetThermalLoad(), -0.7f, 0.01f);
	return true;
}

TEMPERATURE_TEST(FTemperatureFireTest, "Fire")
bool FTemperatureFireTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope(FVector(20000, 0, 0));
	Scope.SpawnBox(FVector(20000, 0, -110), FVector(3000, 3000, 20));
	ARoom* Room = SpawnRoom(Scope, FVector(20000, 0, 80));
	ARoom* Other = SpawnRoom(Scope, FVector(40000, 0, 80));
	FFireZoneParams Params;
	AFireZone* Zone = AFireZone::Start(Scope.World, FVector(20300, 0, ThrowableTests::FloorZ), Params);
	if (!TestNotNull(TEXT("Fire"), Zone)) { return false; }
	Scope.Tick(3.f);
	const UFireAreaComponent* Fire = Zone->FindComponentByClass<UFireAreaComponent>();
	const double Flames = Fire->GetHeatInFlames();
	TestTrue(FString::Printf(TEXT("Several flames (%.0f)"), Flames), Flames >= 3.0);
	TestTrue(FString::Printf(TEXT("The room heats up (%.1f)"), Room->GetTemperature()), Room->GetTemperature() > 21.5f);
	TestEqual(TEXT("Only the room of the fire"), Other->GetTemperature(), 21.f, 0.05f);

	const FVector Near = Fire->GetFireCenter() + FVector(0, 350, 60);
	TestTrue(TEXT("Warm next to it"), Fire->GetWarmth01(Near, 400.f) > 0.1f);
	TestEqual(TEXT("Not from far away"), Fire->GetWarmth01(Near + FVector(0, 900, 0), 400.f), 0.f);
	Scope.SpawnBox(Fire->GetFireCenter() + FVector(0, 320, 0), FVector(1000, 10, 600));
	TestEqual(TEXT("Not through a wall"), Fire->GetWarmth01(Near, 400.f), 0.f);
	return true;
}

TEMPERATURE_TEST(FTemperaturePlayerTest, "Player")
bool FTemperaturePlayerTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	ACharacterPlayer* Player = Scope.Player;
	UPlayerThermalComponent* Thermal = Player ? Player->GetThermalComponent() : nullptr;
	if (!TestNotNull(TEXT("Thermal component on the Blueprint"), Thermal)) { return false; }
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Player);
	Scope.Tick(1.f);
	TestEqual(TEXT("Comfortable outside of rooms"), Thermal->GetFeltTemperature(), 21.f);
	UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	const float Speed = Movement->GetVoluntarySpeedMultiplier();

	ARoom* Room = SpawnRoom(Scope, FVector::ZeroVector, -60.f, -60.f);
	Scope.Tick(30.f);
	TestEqual(TEXT("Cooling down after 30 s"), Thermal->GetThermalLoad(), -(1.f - FMath::Exp(-30.f / 90.f)), 0.03f);
	TestTrue(TEXT("No damage yet"), Player->GetHealthComponent()->GetCurrentHealth() >= Player->GetHealthComponent()->GetMaxHealth());

	Thermal->SetThermalLoad(-1.f);
	Scope.Tick(0.1f);
	TestEqual(TEXT("Slower"), Movement->GetVoluntarySpeedMultiplier(), Speed * 0.85f, 0.01f);
	TestTrue(TEXT("Weapon trembles"), Thermal->GetShiver01() > 0.99f);
	const float Health = Player->GetHealthComponent()->GetCurrentHealth();
	Scope.Tick(5.f);
	const float Lost = Health - Player->GetHealthComponent()->GetCurrentHealth();
	TestTrue(FString::Printf(TEXT("About 2 damage per second (%.1f in 5 s)"), Lost), Lost > 6.f && Lost < 12.f);
	TestEqual(TEXT("No slowdown of a hit"), Movement->GetVoluntarySpeedMultiplier(), Speed * 0.85f, 0.01f);
	TestTrue(TEXT("Cold and heat are environmental damage"), UPlayerMovementComponent::IsEnvironmentalDamage(EGameDamageType::Cold)
		&& UPlayerMovementComponent::IsEnvironmentalDamage(EGameDamageType::Heat));

	UStaminaComponent* Stamina = Player->GetStaminaComponent();
	const auto Recovered = [&](float Load)
	{
		Thermal->SetThermalLoad(Load);
		Ref<float>(Stamina, TEXT("CurrentStamina")) = 10.f;
		Stamina->RecoverStamina(1.f);
		return Ref<float>(Stamina, TEXT("CurrentStamina")) - 10.f;
	};
	const float Normal = Recovered(0.f);
	TestTrue(TEXT("Stamina recovers"), Normal > 0.f);
	TestEqual(TEXT("Slower recovery in the cold"), Recovered(-1.f), Normal * 0.4f, 0.01f);
	TestEqual(TEXT("Slower recovery in the heat"), Recovered(1.f), Normal * 0.4f, 0.01f);

	// Warm room: the damage stops at once.
	Thermal->SetThermalLoad(-1.f);
	Room->Destroy();
	Scope.Tick(0.5f);
	const float Warm = Player->GetHealthComponent()->GetCurrentHealth();
	Scope.Tick(3.f);
	TestTrue(TEXT("No damage while warming up"), Player->GetHealthComponent()->GetCurrentHealth() >= Warm);
	return true;
}

TEMPERATURE_TEST(FTemperatureBreathTest, "Breath")
bool FTemperatureBreathTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Scope.Player);
	UPlayerThermalComponent* Thermal = Scope.Player->GetThermalComponent();
	int32 Exhales = 0, Cold = 0, Others = 0;
	float Loudest = 0.f;
	Scope.Player->GetBreathingComponent()->OnBreath.AddLambda([&](const FPlayerBreathEvent& Event)
	{
		Exhales += Event.bInhale ? 0 : 1;
		const bool bCold = Event.SoundID == ESoundID::Player_Breath_Cold_In || Event.SoundID == ESoundID::Player_Breath_Cold_Out;
		++(bCold ? Cold : Others);
		if (bCold) { Loudest = FMath::Max(Loudest, Event.Volume); }
	});
	const auto Clouds = [&Scope]
	{
		const UObject* Vapor = GetDefault<UTemperatureSettings>()->BreathVapor.LoadSynchronous();
		int32 Count = 0;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It) { Count += It->GetWorld() == Scope.World && It->GetAsset() == Vapor ? 1 : 0; }
		return Count;
	};
	Scope.Tick(12.f);
	TestTrue(TEXT("Breathes"), Exhales >= 2);
	TestEqual(TEXT("Nothing to see in a warm room"), Clouds(), 0);
	TestEqual(TEXT("No shivering"), Cold, 0);

	SpawnRoom(Scope, FVector::ZeroVector, 5.f, 5.f);
	Exhales = Others = 0;
	int32 Most = 0;
	for (int32 Index = 0; Index < 40; ++Index) { Scope.Tick(0.2f); Most = FMath::Max(Most, Clouds()); }
	TestTrue(TEXT("Breath shows below 10 degrees"), Exhales > 0 && Most > 0);
	TestEqual(TEXT("Cold air alone does not shiver"), Cold, 0);

	Others = 0;
	for (int32 Index = 0; Index < 60; ++Index) { Thermal->SetThermalLoad(-0.8f); Scope.Tick(0.2f); }
	TestTrue(FString::Printf(TEXT("Shivers (%d of %d)"), Cold, Cold + Others), Cold >= 3 && Others <= 1);
	TestTrue(FString::Printf(TEXT("Audible at rest (%.2f)"), Loudest), Loudest > 0.15f);
	return true;
}

TEMPERATURE_TEST(FTemperatureEnemyTest, "Enemy")
bool FTemperatureEnemyTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	FScope Scope;
	ARoom* Room = SpawnRoom(Scope, FVector(20000, 0, 0));
	Room->SetTemperature(-60.f);
	TestEqual(TEXT("Cold is no danger"), UEnemyDecisionComponent::ComputeRoomHazard01(Room), 0.f);
	Room->SetTemperature(35.f);
	TestEqual(TEXT("Warm is no danger"), UEnemyDecisionComponent::ComputeRoomHazard01(Room), 0.f);
	Room->SetTemperature(55.f);
	TestEqual(TEXT("Hot room"), UEnemyDecisionComponent::ComputeRoomHazard01(Room), 0.6f, 0.01f);

	// Cold and heat of the room hurt nobody but the player.
	SpawnRoom(Scope, FVector(0, 0, 0), -60.f, -60.f);
	AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(300, 0, 0), 0.f);
	const float Health = Enemy->GetHealthComponent()->GetCurrentHealth();
	Scope.Tick(20.f);
	TestEqual(TEXT("Enemy unhurt at -60"), Enemy->GetHealthComponent()->GetCurrentHealth(), Health);
	return true;
}

TEMPERATURE_TEST(FTemperatureAssetsTest, "Assets")
bool FTemperatureAssetsTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	const UTemperatureSettings* Rules = GetDefault<UTemperatureSettings>();
	TestNotNull(TEXT("Frost"), Rules->FrostScreenMaterial.LoadSynchronous());
	TestNotNull(TEXT("Breath"), Rules->BreathVapor.LoadSynchronous());
	const UGameSoundDataAsset* Sounds = LoadObject<UGameSoundDataAsset>(nullptr, TEXT("/Game/BORANAGA/Sound/GameSoundDataAsset"));
	for (const ESoundID Id : { ESoundID::Player_Breath_Cold_In, ESoundID::Player_Breath_Cold_Out })
	{
		const FGameSoundData* Data = Sounds ? Sounds->FindSoundData(Id) : nullptr;
		TestTrue(TEXT("Shivering breath"), Data && Data->Sound && Data->Sound->GetName().Contains(TEXT("Cold")));
	}

	UClass* Class = LoadClass<ATemperatureRegulator>(nullptr, TEXT("/Game/BORANAGA/Objects/TemperatureRegulator/BP_TemperatureRegulator.BP_TemperatureRegulator_C"));
	if (!TestNotNull(TEXT("Blueprint"), Class)) { return false; }
#if WITH_EDITOR
	// A mesh that was never loaded on this computer is still being built, and has no collision until then.
	FAssetCompilingManager::Get().FinishAllCompilation();
#endif
	FScope Scope;
	ARoom* Room = SpawnRoom(Scope, FVector(20000, 0, 0));
	const FVector Place(1500, 0, ThrowableTests::FloorZ);
	ATemperatureRegulator* Regulator = SpawnRegulator(Scope, { Room }, Class, Place);
	Scope.Tick(0.3f);
	const UStaticMeshComponent* Lamp = Ref<TObjectPtr<UStaticMeshComponent>>(Regulator, TEXT("StatusLamp"));
	const UStaticMeshComponent* Broken = Ref<TObjectPtr<UStaticMeshComponent>>(Regulator, TEXT("BrokenMesh"));
	const UMaterialInterface* On = Lamp->GetMaterial(0);
	TestTrue(TEXT("Lamp and mesh"), Lamp->GetStaticMesh() && On && Lamp->IsVisible());
	FHitResult Hit;
	const FVector Middle = Place + FVector(0, 0, 70);
	const bool bHit = Scope.World->LineTraceSingleByChannel(Hit, Middle + FVector(0, 300, 0), Middle, ECC_Visibility);
	TestTrue(FString::Printf(TEXT("Bullets hit it (%s)"), bHit ? *GetNameSafe(Hit.GetActor()) : TEXT("nothing")), bHit && Hit.GetActor() == Regulator);
	TestTrue(TEXT("Blocks the way"), Scope.World->SweepSingleByChannel(Hit, Middle + FVector(0, 300, 30), Middle + FVector(0, 0, 30), FQuat::Identity, ECC_Pawn,
		FCollisionShape::MakeCapsule(34.f, 80.f)) && Hit.GetActor() == Regulator);
	Regulator->SetExternalPowerAvailable(false);
	TestTrue(TEXT("Another lamp without power"), Lamp->GetMaterial(0) != On);
	Regulator->SetExternalPowerAvailable(true);
	TestTrue(TEXT("Lamp on again"), Lamp->GetMaterial(0) == On);
	Break(Regulator);
	Scope.Tick(12.f);
	TestFalse(TEXT("No lamp when broken"), Lamp->IsVisible());
	TestTrue(TEXT("The wreck stays"), IsValid(Regulator) && Broken->IsVisible() && FVector::Dist(Broken->GetComponentLocation(), Place) < 200.0);
	return true;
}

#pragma region Runtime
namespace TemperatureTests
{
	APlayerController* LookController()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if (Context.WorldType == EWorldType::Game && Context.GameViewport && Context.World()) { return Context.World()->GetFirstPlayerController(); }
		return nullptr;
	}
	ACharacterPlayer* LookPlayer() { return LookController() ? Cast<ACharacterPlayer>(LookController()->GetPawn()) : nullptr; }

	void LookStep(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void LookShot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("TemperatureShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	void SetRoom(float Temperature)
	{
		const ACharacterPlayer* Player = LookPlayer();
		if (ARoom* Room = Player->GetWorld()->GetSubsystem<UGasSystemSubsystem>()->FindTemperatureRoomAt(Player->GetPawnViewLocation())) { Room->SetTemperature(Temperature); }
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FTemperatureLookTest, ThrowableTests::FTestBase, "FPS.TemperatureRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTemperatureLookTest::RunTest(const FString& Parameters)
{
	using namespace TemperatureTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LookPlayer() != nullptr && LookPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	LookStep([] { LookShot(TEXT("00_warm.png")); });
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const float Load = -0.25f * (Index + 1);
		LookStep([Load] { SetRoom(-20.f); LookPlayer()->GetThermalComponent()->SetThermalLoad(Load); }, 0.4f);
		LookStep([Index, Load] { LookPlayer()->GetThermalComponent()->SetThermalLoad(Load); LookShot(FString::Printf(TEXT("0%d_frost_%d.png"), Index + 1, 25 * (Index + 1))); });
	}
	LookStep([] { LookPlayer()->GetThermalComponent()->SetThermalLoad(0.f); }, 0.f);
	// Half a second into the next exhale.
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([]
	{
		SetRoom(0.f);
		const FPlayerBreathState& Breath = LookPlayer()->GetBreathingComponent()->GetBreathState();
		return Breath.Phase > Breath.InhaleRatio && Breath.Phase < Breath.InhaleRatio + 0.05f;
	}, [this] { AddError(TEXT("No breath")); return true; }, 12.f));
	for (int32 Index = 0; Index < 4; ++Index) { LookStep([Index] { LookShot(FString::Printf(TEXT("1%d_breath.png"), Index)); }); }
	LookStep([]
	{
		const ACharacterPlayer* Player = LookPlayer();
		const FVector Ahead = Player->GetControlRotation().Vector().GetSafeNormal2D();
		FVector Floor = Player->GetActorLocation() + Ahead * 260.f;
		AFireZone::FindFloor(Player->GetWorld(), Floor, 500.f, Floor);
		Player->GetWorld()->SpawnActor<ATemperatureRegulator>(LoadClass<ATemperatureRegulator>(nullptr,
			TEXT("/Game/BORANAGA/Objects/TemperatureRegulator/BP_TemperatureRegulator.BP_TemperatureRegulator_C")), FTransform((-Ahead).Rotation() - FRotator(0.f, 90.f, 0.f), Floor));
	}, 1.f);
	LookStep([] { LookShot(TEXT("20_regulator_on.png")); });
	LookStep([] { for (TActorIterator<ATemperatureRegulator> It(LookPlayer()->GetWorld()); It; ++It) { It->SetExternalPowerAvailable(false); } });
	LookStep([] { LookShot(TEXT("21_regulator_off.png")); });
	LookStep([] { for (TActorIterator<ATemperatureRegulator> It(LookPlayer()->GetWorld()); It; ++It) { Break(*It); } }, 1.f);
	LookStep([] { LookShot(TEXT("22_regulator_broken.png")); });
	return true;
}
#pragma endregion

#endif
