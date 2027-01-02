// FPS.LightSparks.*: broken lights that spark at random times (Docs/DestructibleLight_Sparks.md).

#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Objects/EmergencyLight.h"
#include "Objects/Gas/GasPipe.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"

// The tests stay in the namespace: files of a unity build share their names.
namespace LightSparkTests
{
	using ThrowableTests::FScope;
	using ThrowableTests::FloorZ;

	const FVector Far(-4000.0, -4000.0, 0.0);

	template <typename T>
	T& Ref(UObject* Object, const TCHAR* Name)
	{
		FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		check(Property);
		return *Property->ContainerPtrToValuePtr<T>(Object);
	}

	/** A flat lamp that sparks every 0.5 to 1 s. */
	template <typename T>
	T* SpawnLight(const FScope& Scope, const FVector& Location)
	{
		T* Light = Scope.World->SpawnActorDeferred<T>(T::StaticClass(), FTransform(Location));
		UStaticMeshComponent* Mesh = Ref<TObjectPtr<UStaticMeshComponent>>(Light, TEXT("IntactMesh"));
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mesh->SetRelativeScale3D(FVector(1.0, 0.4, 0.1));
		Ref<FVector2f>(Light, TEXT("DamagedSparkInterval")) = Ref<FVector2f>(Light, TEXT("DestroyedSparkInterval")) = FVector2f(0.5f, 1.f);
		Light->FinishSpawning(FTransform(Location));
		return Light;
	}

	void Hurt(ADestructibleLight* Light, float Part)
	{
		FDamageParams Damage;
		Damage.DamageAmount = Light->GetMaximumDurability() * Part;
		Damage.DamageType = EGameDamageType::Bullet;
		Damage.ImpactPoint = Light->GetActorLocation();
		Light->ReceiveDamage(Damage);
	}

	UPointLightComponent* Flash(ADestructibleLight* Light) { return Ref<TObjectPtr<UPointLightComponent>>(Light, TEXT("SparkLight")); }

	/** Start times of the bursts: each one lights the flash up again. */
	TArray<float> Watch(const FScope& Scope, ADestructibleLight* Light, float Seconds, TFunction<void()> Each = nullptr)
	{
		TArray<float> Times;
		// A burst that is still there when it starts does not count.
		float Before = Flash(Light) && Flash(Light)->IsVisible() ? 1.f : 0.f;
		for (float Time = 0.f; Time < Seconds; Time += 0.02f)
		{
			Scope.Tick(0.02f, 0.02f);
			const float Left = Flash(Light) && Flash(Light)->IsVisible() ? 1.f : 0.f;
			if (Left > Before) { Times.Add(Time); }
			Before = Left;
			if (Each) { Each(); }
		}
		return Times;
	}

#define LIGHT_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.LightSparks." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

LIGHT_TEST(FLightSparkStatesTest, "States")
bool FLightSparkStatesTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	TestTrue(TEXT("Effects and sounds are there"), GetDefault<ADestructibleLight>() && Ref<TObjectPtr<UObject>>(GetMutableDefault<ADestructibleLight>(), TEXT("SparkEffect"))
		&& Ref<TObjectPtr<UObject>>(GetMutableDefault<ADestructibleLight>(), TEXT("SparkSmokeEffect")) && Ref<TArray<TObjectPtr<UObject>>>(GetMutableDefault<ADestructibleLight>(), TEXT("SparkSounds")).Num() == 3);

	ADestructibleLight* Light = SpawnLight<ADestructibleLight>(Scope, FVector(0, 0, 200));
	TestEqual(TEXT("Whole: no sparks"), Watch(Scope, Light, 2.f).Num(), 0);

	Hurt(Light, 0.5f);
	TestTrue(TEXT("Flickers"), Ref<bool>(Light, TEXT("bIsMalfunctioning")) && Light->ShouldSpark());
	const UPointLightComponent* Lamp = Ref<TObjectPtr<UPointLightComponent>>(Light, TEXT("PointLightComponent"));
	// Always on, so that only the spark can make it dark.
	Ref<float>(Light, TEXT("MinFlickerInterval")) = Ref<float>(Light, TEXT("MaxFlickerInterval")) = 100.f;
	Light->TurnOffLight();
	Light->TurnOnLight();
	int32 DarkAlone = 0, DarkFrames = 0;
	TArray<float> Times = Watch(Scope, Light, 12.f, [&]
	{
		if (Lamp->IsVisible()) { return; }
		++DarkFrames;
		if (!Flash(Light) || !Flash(Light)->IsVisible()) { ++DarkAlone; }
	});
	double Shortest = 100.0, Longest = 0.0;
	for (int32 Index = 1; Index < Times.Num(); ++Index)
	{
		Shortest = FMath::Min<double>(Shortest, Times[Index] - Times[Index - 1]);
		Longest = FMath::Max<double>(Longest, Times[Index] - Times[Index - 1]);
	}
	AddInfo(FString::Printf(TEXT("%d bursts, %.2f to %.2f s apart, %d dark frames, %d of them without a burst"), Times.Num(), Shortest, Longest, DarkFrames, DarkAlone));
	TestTrue(TEXT("Again and again at random times"), Times.Num() >= 8 && Shortest > 0.45 && Longest < 1.06 && Longest - Shortest > 0.05);
	TestTrue(TEXT("The lamp is dark for a moment with each burst"), DarkFrames >= Times.Num() * 4 && DarkFrames <= Times.Num() * 12 && DarkAlone <= 1);

	Light->TurnOffLight();
	TestTrue(TEXT("Nothing is left when it is switched off"), !Light->ShouldSpark() && Watch(Scope, Light, 2.f).IsEmpty() && !Flash(Light)->IsVisible());
	Light->TurnOnLight();
	TestTrue(TEXT("Sparks again"), Watch(Scope, Light, 2.f).Num() > 0);
	Light->SetExternalPowerAvailable(false);
	TestTrue(TEXT("No power"), Watch(Scope, Light, 2.f).IsEmpty());
	Light->SetExternalPowerAvailable(true);

	Hurt(Light, 2.f);
	TestTrue(TEXT("Destroyed: dark but live"), Light->IsDead() && !Lamp->IsVisible() && Watch(Scope, Light, 3.f).Num() >= 2);
	TestFalse(TEXT("The lamp stays off"), Lamp->IsVisible());
	Light->SetExternalPowerAvailable(false);
	TestTrue(TEXT("Destroyed without power"), Watch(Scope, Light, 2.f).IsEmpty());
	Light->SetExternalPowerAvailable(true);
	TestTrue(TEXT("The power is back"), Watch(Scope, Light, 2.f).Num() > 0);
	Light->CompleteRepair();
	TestTrue(TEXT("Repaired"), !Light->ShouldSpark() && Watch(Scope, Light, 2.f).IsEmpty() && Lamp->IsVisible());

	Hurt(Light, 0.5f);
	Ref<bool>(Light, TEXT("bEnableSparks")) = false;
	TestTrue(TEXT("Can be switched off"), Watch(Scope, Light, 2.f).IsEmpty());
	return true;
}

LIGHT_TEST(FLightSparkEmergencyTest, "Emergency")
bool FLightSparkEmergencyTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	AEmergencyLight* Light = SpawnLight<AEmergencyLight>(Scope, FVector(0, 0, 200));
	Hurt(Light, 0.5f);
	TestTrue(TEXT("Damaged, but not needed"), Watch(Scope, Light, 2.f).IsEmpty());
	Light->ActivateEmergencyLight();
	TestTrue(TEXT("Sparks in an emergency"), Watch(Scope, Light, 2.f).Num() > 0);
	Light->DeactivateEmergencyLight();
	TestTrue(TEXT("The emergency is over"), Watch(Scope, Light, 2.f).IsEmpty());
	Hurt(Light, 2.f);
	TestTrue(TEXT("Destroyed, not needed"), Watch(Scope, Light, 2.f).IsEmpty());
	Light->ActivateEmergencyLight();
	TestTrue(TEXT("Destroyed, in an emergency"), Watch(Scope, Light, 2.f).Num() > 0);
	return true;
}

LIGHT_TEST(FLightSparkPlaceTest, "Place")
bool FLightSparkPlaceTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	const auto GetEffects = [&]
	{
		TArray<FTransform> Places;
		for (TObjectIterator<UNiagaraComponent> It; It; ++It)
		{
			if (It->GetWorld() == Scope.World && It->GetAsset() && It->GetAsset()->GetName() == TEXT("NS_LightSpark")) { Places.Add(It->GetComponentTransform()); }
		}
		return Places;
	};
	// Under a ceiling, and turned on its side at a wall.
	ADestructibleLight* Light = SpawnLight<ADestructibleLight>(Scope, FVector(0, 0, 200));
	Hurt(Light, 2.f);
	Scope.Tick(1.1f, 0.02f);
	TArray<FTransform> Places = GetEffects();
	if (!TestTrue(TEXT("Effect of the ceiling lamp"), Places.Num() > 0)) { return false; }
	TestTrue(TEXT("Under the lamp, downward"), FMath::IsNearlyEqual(Places[0].GetLocation().Z, 194.0, 0.5) && FMath::Abs(Places[0].GetLocation().X) < 36.0
		&& Places[0].GetUnitAxis(EAxis::X).Z < -0.99);
	Light->Destroy();
	Light = SpawnLight<ADestructibleLight>(Scope, FVector(0, 600, 200));
	Light->SetActorRotation(FRotator(90.0, 0.0, 0.0));
	Hurt(Light, 2.f);
	Scope.Tick(1.1f, 0.02f);
	Places = GetEffects();
	TestTrue(TEXT("Lower edge of a lamp that stands upright"), Places.ContainsByPredicate([](const FTransform& Place) { return Place.GetLocation().Y > 500.0 && FMath::IsNearlyEqual(Place.GetLocation().Z, 149.0, 0.5); }));
	Light->Destroy();
	SpawnLight<ADestructibleLight>(Scope, FVector(0, 1200, FloorZ + 5.5))->SetActorRotation(FRotator::ZeroRotator);
	for (TActorIterator<ADestructibleLight> It(Scope.World); It; ++It) { if (IsValid(*It)) { Hurt(*It, 2.f); } }
	Scope.Tick(1.1f, 0.02f);
	Places = GetEffects();
	TestTrue(TEXT("A lamp on the floor sparks upward"), Places.ContainsByPredicate([](const FTransform& Place) { return Place.GetLocation().Y > 1100.0 && Place.GetLocation().Z > FloorZ + 10.0 && Place.GetUnitAxis(EAxis::X).Z > 0.99; }));
	return true;
}

LIGHT_TEST(FLightSparkOptionsTest, "DamageAndGas")
bool FLightSparkOptionsTest::RunTest(const FString& Parameters)
{
	{
		const FScope Scope(FVector::ZeroVector);
		ADestructibleLight* Light = SpawnLight<ADestructibleLight>(Scope, FVector(0, 0, 220));
		Hurt(Light, 2.f);
		const float Full = Scope.Player->GetCurrentHealth();
		TestTrue(TEXT("Bursts"), Watch(Scope, Light, 3.f).Num() > 0);
		TestEqual(TEXT("Only a look by default"), Scope.Player->GetCurrentHealth(), Full);
		Ref<float>(Light, TEXT("SparkDamage")) = 3.f;
		const int32 Count = Watch(Scope, Light, 3.f).Num();
		AddInfo(FString::Printf(TEXT("%d bursts, health %.1f of %.1f"), Count, Scope.Player->GetCurrentHealth(), Full));
		TestEqual(TEXT("3 for each burst"), Scope.Player->GetCurrentHealth(), Full - 3.f * Count, 0.01f);
		Scope.Player->SetActorLocation(FVector(300, 0, 0));
		const float Health = Scope.Player->GetCurrentHealth();
		Watch(Scope, Light, 2.f);
		TestEqual(TEXT("Harmless beside it"), Scope.Player->GetCurrentHealth(), Health);
	}
	for (const bool bIgnite : { true, false })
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
		ADestructibleLight* Light = SpawnLight<ADestructibleLight>(Scope, FVector(130, 0, 150));
		Ref<bool>(Light, TEXT("bSparksIgniteGas")) = bIgnite;
		AEnemyBase* Enemy = Scope.SpawnEnemy(FVector(60, 200, 0), 0.f);
		const float Health = Enemy->GetCurrentHealth();
		Hurt(Light, 2.f);
		Scope.Tick(1.2f, 0.02f);
		AddInfo(FString::Printf(TEXT("ignite %d: enemy %.1f -> %.1f"), bIgnite, Health, Enemy->GetCurrentHealth()));
		TestEqual(TEXT("Only with the option the leak below explodes"), Enemy->GetCurrentHealth() < Health - 9.f, bIgnite);
	}
	return true;
}

LIGHT_TEST(FLightSparkSaveTest, "Save")
bool FLightSparkSaveTest::RunTest(const FString& Parameters)
{
	const FScope Scope(Far);
	const auto Save = [](ADestructibleLight* Light)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes, true);
		FSaveGameArchive Archive(Writer);
		Light->OnBeforeSave();
		Light->Serialize(Archive);
		return Bytes;
	};
	const auto Load = [](ADestructibleLight* Light, const TArray<uint8>& Bytes)
	{
		FMemoryReader Reader(Bytes, true);
		FSaveGameArchive Archive(Reader);
		Light->Serialize(Archive);
		Light->OnAfterLoad();
	};
	ADestructibleLight* Light = SpawnLight<ADestructibleLight>(Scope, FVector(0, 0, 200));
	const TArray<uint8> Whole = Save(Light);
	Hurt(Light, 0.5f);
	const TArray<uint8> Damaged = Save(Light);
	Hurt(Light, 2.f);
	const TArray<uint8> Destroyed = Save(Light);
	Watch(Scope, Light, 1.1f);
	Load(Light, Whole);
	TestTrue(TEXT("Loaded whole"), Watch(Scope, Light, 2.f).IsEmpty());
	Load(Light, Destroyed);
	TestTrue(TEXT("Loaded destroyed"), Light->IsDead() && Watch(Scope, Light, 2.f).Num() > 0);
	Load(Light, Damaged);
	TestTrue(TEXT("Loaded damaged"), !Light->IsDead() && Watch(Scope, Light, 2.f).Num() > 0);
	return true;
}

/** Stills of a burst: -game <map> -RenderOffscreen -LightSparkShots=<folder>. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FLightSparkLookTest, ThrowableTests::FTestBase, "FPS.LightSparksRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FLightSparkLookTest::RunTest(const FString& Parameters)
{
	static TWeakObjectPtr<ADestructibleLight> Light;
	static double Ground = 0.0;
	static const auto Controller = [] { return GEngine->GetFirstLocalPlayerController(AutomationCommon::GetAnyGameWorld()); };
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Controller() && Controller()->GetPawn() && Controller()->GetPawn()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	for (const int32 Place : { 0, 1 })
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Place]
		{
			// A lamp (then an emergency light) hung up 2.5 m in front of the player, where there is the most room.
			if (Light.IsValid()) { Light->Destroy(); }
			UWorld* World = Controller()->GetWorld();
			APawn* Pawn = Controller()->GetPawn();
			Pawn->SetCanBeDamaged(false);
			const FVector Eye = Pawn->GetActorLocation() + FVector(0.0, 0.0, 60.0);
			const FCollisionQueryParams Params(NAME_None, false, Pawn);
			FVector Way = FVector::ForwardVector;
			double Best = 0.0;
			for (int32 Yaw = 0; Yaw < 360; Yaw += 15)
			{
				FHitResult Hit;
				const FVector Try = FRotator(0.0, Yaw, 0.0).Vector();
				const double Free = World->LineTraceSingleByChannel(Hit, Eye, Eye + Try * 2000.0, ECC_Visibility, Params) ? Hit.Distance : 2000.0;
				if (Free > Best) { Best = Free; Way = Try; }
			}
			FHitResult Floor;
			const FVector Below = Eye + Way * 250.0;
			if (!TestTrue(TEXT("Floor"), World->LineTraceSingleByChannel(Floor, Below, Below - FVector(0.0, 0.0, 400.0), ECC_Visibility, Params))) { return true; }
			Ground = Floor.ImpactPoint.Z;
			UClass* Class = LoadClass<ADestructibleLight>(nullptr, Place == 0 ? TEXT("/Game/BORANAGA/Objects/Light/BP_DestructibleLongLED.BP_DestructibleLongLED_C") : TEXT("/Game/BORANAGA/Objects/EmergencyLight/BP_EmergencyLight.BP_EmergencyLight_C"));
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Light = Class ? World->SpawnActor<ADestructibleLight>(Class, FTransform(Floor.ImpactPoint + FVector(0.0, 0.0, 230.0)), Spawn) : nullptr;
			if (!TestTrue(TEXT("A light to look at"), Light.IsValid())) { return true; }
			UE_LOG(LogTemp, Display, TEXT("LightSparks look at %s"), *Light->GetName());
			Ref<FVector2f>(Light.Get(), TEXT("DamagedSparkInterval")) = Ref<FVector2f>(Light.Get(), TEXT("DestroyedSparkInterval")) = FVector2f(2.f, 2.1f);
			if (AEmergencyLight* Emergency = Cast<AEmergencyLight>(Light.Get())) { Emergency->ActivateEmergencyLight(); }
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(1.f));
		for (const float Part : { 0.5f, 2.f })
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Part]
			{
				if (!Light.IsValid()) { return true; }
				FVector Eye; FRotator Unused;
				Controller()->GetPlayerViewPoint(Eye, Unused);
				// First the lamp, then the floor where the sparks bounce.
				FVector Target = Light->GetComponentsBoundingBox().GetCenter() - FVector(0.0, 0.0, 70.0);
				if (Part > 1.f) { Target.Z = Ground + 50.0; }
				Controller()->SetControlRotation((Target - Eye).Rotation());
				Hurt(Light.Get(), Part);
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(0.5f));
			ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return !Light.IsValid() || (Flash(Light.Get()) && Flash(Light.Get())->IsVisible()); },
				[this] { AddError(TEXT("No burst")); return true; }, 6.f));
			for (int32 Shot = 0; Shot < 8; ++Shot)
			{
				ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(0.15f));
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Place, Part, Shot]
				{
					FString Folder;
					if (FParse::Value(FCommandLine::Get(), TEXT("LightSparkShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("%d_%s_%d.png"), Place, Part < 1.f ? TEXT("flicker") : TEXT("destroyed"), Shot), false, false); }
					return true;
				}));
			}
			ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(0.5f));
		}
	}
	return true;
}
}

#undef LIGHT_TEST
#endif
