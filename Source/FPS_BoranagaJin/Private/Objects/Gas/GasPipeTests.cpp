// FPS.GasPipe.*: temporary world.
// FPS.GasPipeRuntime.*: needs a real viewport. Run with -game on a map that has a player and gas pipes:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5_2F -game -ExecCmds="Automation RunTests FPS.GasPipeRuntime; Quit" [-GasPipeShots=<folder>]

#include "../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraModifier_CameraShake.h"
#include "Characters/DamageParams.h"
#include "Characters/Player/PlayerHeartbeatComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "AssetCompilingManager.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Items/HeadgearItem.h"
#include "Misc/CommandLine.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHI.h"
#include "Sound/SoundSubmixSend.h"
#include "Sound/SoundWave.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace GasPipeTests
{
	const TCHAR* PipePath = TEXT("/Game/BORANAGA/Objects/Gas/BP_GasPipe.BP_GasPipe_C");

	void Shoot(AGasPipe* Pipe, const FHitResult& Hit)
	{
		FDamageParams Bullet;
		Bullet.DamageAmount = 1.f;
		Bullet.DamageType = EGameDamageType::Bullet;
		Pipe->ReceiveDamageAtHit(Bullet, Hit);
	}

	TArray<UNiagaraComponent*> Jets(const AGasPipe* Pipe)
	{
		TArray<UNiagaraComponent*> All;
		Pipe->GetComponents(All);
		All.RemoveAll([](const UNiagaraComponent* Jet) { return !Jet->GetAsset() || Jet->GetAsset()->GetName() != TEXT("NS_GasJet"); });
		return All;
	}

	/** Sounds of the pipe that play this wave. */
	TArray<UAudioComponent*> Loops(const AGasPipe* Pipe, const TCHAR* Wave)
	{
		TArray<UAudioComponent*> All;
		Pipe->GetComponents(All);
		All.RemoveAll([Wave](const UAudioComponent* Loop) { return !Loop->Sound || Loop->Sound->GetName() != Wave; });
		return All;
	}
	const TCHAR* FlowWave = TEXT("SW_Gas_Flow");
	const TCHAR* LeakWave = TEXT("SW_Gas_Leak");

	float Reach(const UNiagaraComponent* Jet)
	{
		bool bValid = false;
		return Jet->GetVariableFloat(TEXT("User.JetLength"), bValid);
	}

	/** Particles in all jets of the pipe. */
	int32 Puffs(const AGasPipe* Pipe)
	{
		int32 Count = 0;
		for (const UNiagaraComponent* Jet : Jets(Pipe))
		{
			const FNiagaraSystemInstanceControllerConstPtr Controller = Jet->GetSystemInstanceController();
			const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
			if (!Instance) { continue; }
			for (const FNiagaraEmitterInstanceRef& Emitter : Instance->GetEmitters()) { Count += Emitter->GetNumParticles(); }
		}
		return Count;
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeJetReachTest, ThrowableTests::FTestBase, "FPS.GasPipe.JetReach",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeJetReachTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope(FVector(-1500.f, 0.f, 0.f));
	UClass* Blueprint = LoadClass<AGasPipe>(nullptr, PipePath);
	if (!TestNotNull(TEXT("Blueprint"), Blueprint)) { return false; }
	const FObjectProperty* Effect = FindFProperty<FObjectProperty>(AGasPipe::StaticClass(), TEXT("JetEffect"));
	AGasPipe* Pipe = ThrowableTests::SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector::ZeroVector); // A cube
	Effect->SetObjectPropertyValue_InContainer(Pipe, Effect->GetObjectPropertyValue_InContainer(GetDefault<AGasPipe>(Blueprint)));
	FHitResult Hit;
	if (!TestTrue(TEXT("Hits the pipe"), Scope.World->LineTraceSingleByChannel(Hit, FVector(200.f, 0.f, 0.f), FVector::ZeroVector, ECC_Visibility) && Hit.GetActor() == Pipe)) { return false; }
	Shoot(Pipe, Hit);
	TArray<UNiagaraComponent*> Found = Jets(Pipe);
	if (!TestEqual(TEXT("One jet"), Found.Num(), 1)) { return false; }
	const float Free = Reach(Found[0]);
	TestTrue(TEXT("Full length in the open"), Free >= 250.f);

	Scope.SpawnBox(Hit.ImpactPoint + FVector(110.f, 0.f, 0.f), FVector(20.f, 400.f, 400.f)); // Its front is 100 cm away
	Scope.Tick(1.f);
	TestTrue(TEXT("Ends at the wall that came later"), FMath::IsNearlyEqual(Reach(Found[0]), 100.f, 2.f));

	// The steam in the air fades out by itself instead of vanishing.
	Pipe->SetGasSupplyEnabled(false);
	TestTrue(TEXT("No new gas"), Jets(Pipe).Num() == 0 || Found[0]->GetRequestedExecutionState() != ENiagaraExecutionState::Active);
	Scope.Tick(6.f);
	TestEqual(TEXT("Gone in the end"), Jets(Pipe).Num(), 0);
	return true;
}

namespace GasPipeTests
{
	/** A pipe at the origin that leaks along Direction. Without damage of its own it is a cube with 100 cm sides. */
	AGasPipe* SpawnLeak(const ThrowableTests::FScope& Scope, const FVector& Direction)
	{
		AGasPipe* Pipe = ThrowableTests::SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector::ZeroVector);
		FHitResult Hit;
		if (!Scope.World->LineTraceSingleByChannel(Hit, Direction * 90.0, FVector::ZeroVector, ECC_Visibility) || Hit.GetActor() != Pipe) { return nullptr; }
		Shoot(Pipe, Hit);
		return Pipe->GetHoleCount() == 1 ? Pipe : nullptr;
	}

	/** Gas damage as it arrives from a jet (with a push) or from the air of a room. */
	void Breathe(ACharacterPlayer* Player, const FVector& Push)
	{
		FDamageParams Gas;
		Gas.DamageAmount = 1.f;
		Gas.DamageType = EGameDamageType::Gas;
		Gas.ImpulseDirection = Push;
		Player->ReceiveDamage(Gas);
	}

	/** Starts a camera shake? */
	int32 Shakes(const APlayerController* Controller)
	{
		TArray<FActiveCameraShakeInfo> Active;
		if (const UCameraModifier_CameraShake* Modifier = Cast<UCameraModifier_CameraShake>(Controller->PlayerCameraManager->FindCameraModifierByClass(UCameraModifier_CameraShake::StaticClass()))) { Modifier->GetActiveCameraShakes(Active); }
		return Active.Num();
	}
}

/** The player staggers when a jet hurts: fully at the first touch, weakly as long as it lasts. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipePlayerReactionTest, ThrowableTests::FTestBase, "FPS.GasPipe.PlayerReaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipePlayerReactionTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	// Along a level jet, and below a jet from the ceiling, a little beside its middle.
	for (const bool bCeiling : { false, true })
	{
		const TCHAR* Name = bCeiling ? TEXT("ceiling") : TEXT("level");
		const FVector Away(-2000.f, 0.f, 0.f);
		const ThrowableTests::FScope Scope(Away);
		APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
		Controller->SetAsLocalPlayerController();
		Controller->Possess(Scope.Player);
		AGasPipe* Pipe = SpawnLeak(Scope, bCeiling ? FVector::DownVector : FVector::ForwardVector);
		if (!TestNotNull(TEXT("Leak"), Pipe)) { return false; }
		if (bCeiling) { Pipe->SetActorLocation(FVector(0, 0, 250)); }
		Scope.Tick(1.f, 0.02f);
		UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
		const float Full = Scope.Player->GetCurrentHealth();
		const FVector Start = bCeiling ? FVector(0, 12, Scope.Player->GetActorLocation().Z) : FVector(120, 0, Scope.Player->GetActorLocation().Z);
		Scope.Player->SetActorLocation(Start);
		const int32 Calm = Shakes(Controller);
		TestEqual(TEXT("Normal speed"), Movement->GetVoluntarySpeedMultiplier(), 1.f);

		bool bSlow = false, bShaken = false;
		float FirstHit = -1.f, SlowEnd = -1.f;
		for (float Time = 0.f; Time < 1.5f; Time += 0.02f)
		{
			Scope.Tick(0.01f, 0.02f);
			if (FirstHit < 0.f && Scope.Player->GetCurrentHealth() < Full)
			{
				FirstHit = Time;
				TestEqual(TEXT("Slowed"), Movement->GetVoluntarySpeedMultiplier(), 0.7f);
				TestTrue(TEXT("Heart"), Scope.Player->FindComponentByClass<UPlayerHeartbeatComponent>()->GetHeartState().Shock > 0.1f);
				bSlow = true;
			}
			bShaken |= Shakes(Controller) > Calm;
			if (bSlow && SlowEnd < 0.f && Movement->GetVoluntarySpeedMultiplier() == 1.f) { SlowEnd = Time - FirstHit; }
		}
		const FVector Moved = Scope.Player->GetActorLocation() - Start;
		AddInfo(FString::Printf(TEXT("%s: hurt after %.2f s, slow for %.2f s, pushed %s, health %.1f of %.1f"), Name, FirstHit, SlowEnd, *Moved.ToCompactString(), Scope.Player->GetCurrentHealth(), Full));
		TestTrue(TEXT("Hurt"), FirstHit >= 0.f);
		TestTrue(TEXT("Camera shake"), bShaken);
		TestTrue(TEXT("Slow for half a second"), FMath::IsNearlyEqual(SlowEnd, 0.5f, 0.05f));
		const double Push = bCeiling ? Moved.Y : Moved.X;
		TestTrue(TEXT("Pushed with the gas"), Push > 5.0 && Push < 200.0 && Moved.Size2D() < Push * 1.1);
		TestTrue(TEXT("Stays on the floor"), FMath::Abs(Moved.Z) < 2.0);
	}
	return true;
}

/** When the reaction comes, and when it does not. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeReactionTimingTest, ThrowableTests::FTestBase, "FPS.GasPipe.ReactionTiming",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeReactionTimingTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope;
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Scope.Player);
	Scope.Tick(1.f, 0.02f);
	UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
	const auto Distance = [&](const FVector& Push, int32 Steps)
	{
		const FVector Before = Scope.Player->GetActorLocation();
		for (int32 Step = 0; Step < Steps; ++Step) { Breathe(Scope.Player, Push); Scope.Tick(0.19f, 0.02f); }
		return FVector::Dist2D(Before, Scope.Player->GetActorLocation());
	};

	TestTrue(TEXT("Gas in the air of a room does not push"), Distance(FVector::ZeroVector, 3) < 0.5);
	TestEqual(TEXT("nor slow down"), Movement->GetVoluntarySpeedMultiplier(), 1.f);
	const double First = Distance(FVector::RightVector, 5); // One second
	const double Second = Distance(FVector::RightVector, 5);
	AddInfo(FString::Printf(TEXT("pushed %.1f cm in the first second, %.1f cm in the next"), First, Second));
	TestTrue(TEXT("The first touch is the strong one"), First > 5.0 && Second > 1.0 && Second < First * 0.7);
	TestEqual(TEXT("Only the first one slows down"), Movement->GetVoluntarySpeedMultiplier(), 1.f);
	Scope.Tick(1.5f, 0.02f);
	Breathe(Scope.Player, FVector::RightVector);
	TestEqual(TEXT("A new touch is a first one again"), Movement->GetVoluntarySpeedMultiplier(), 0.7f);
	return true;
}

/** A working gas mask stops the damage and with it the reaction. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeMaskTest, ThrowableTests::FTestBase, "FPS.GasPipe.ReactionMask",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeMaskTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope(FVector(-2000.f, 0.f, 0.f));
	Scope.World->SpawnActor<APlayerController>()->Possess(Scope.Player);
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	AItemPickUp* PickUp = Scope.Spawn<AItemPickUp>(LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C")), Scope.Player->GetActorTransform());
	Inventory->TryStorePickup(PickUp);
	Scope.Tick(1.f, 0.02f);
	if (!TestTrue(TEXT("Mask on"), Inventory->IsHeadgearActuallyEquipped()) || !TestNotNull(TEXT("Leak"), SpawnLeak(Scope, FVector::ForwardVector))) { return false; }
	const float Full = Scope.Player->GetCurrentHealth();
	const FVector Start(120, 0, Scope.Player->GetActorLocation().Z);
	Scope.Player->SetActorLocation(Start);
	Scope.Tick(1.f, 0.02f);
	TestEqual(TEXT("No damage"), Scope.Player->GetCurrentHealth(), Full);
	TestTrue(TEXT("No push"), FVector::Dist2D(Scope.Player->GetActorLocation(), Start) < 0.5);
	TestEqual(TEXT("No slowdown"), Scope.Player->GetPlayerMovementComponent()->GetVoluntarySpeedMultiplier(), 1.f);

	Inventory->GetEquippedHeadgear()->ConsumeGasProtection(10000.f);
	Scope.Tick(0.6f, 0.02f);
	TestTrue(TEXT("An empty filter does not help"), Scope.Player->GetCurrentHealth() < Full && FVector::Dist2D(Scope.Player->GetActorLocation(), Start) > 3.0);
	return true;
}

/** Jets that end close together share one cloud, far ones and switched off ones do not. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeCloudShareTest, ThrowableTests::FTestBase, "FPS.GasPipe.CloudShare",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeCloudShareTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope(FVector(-1500.f, 0.f, 0.f));
	UClass* Blueprint = LoadClass<AGasPipe>(nullptr, PipePath);
	if (!TestNotNull(TEXT("Blueprint"), Blueprint)) { return false; }
	const FObjectProperty* Effect = FindFProperty<FObjectProperty>(AGasPipe::StaticClass(), TEXT("JetEffect"));
	AGasPipe* Pipe = ThrowableTests::SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector::ZeroVector); // A cube
	Effect->SetObjectPropertyValue_InContainer(Pipe, Effect->GetObjectPropertyValue_InContainer(GetDefault<AGasPipe>(Blueprint)));
	const auto ShootFrom = [&](const FVector& From, const FVector& To)
	{
		FHitResult Hit;
		if (TestTrue(TEXT("Hits the pipe"), Scope.World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility) && Hit.GetActor() == Pipe)) { Shoot(Pipe, Hit); }
	};
	// Only the jets of the last rebuild; older ones are fading out.
	const auto Rates = [&]
	{
		TArray<float> Found;
		for (const UNiagaraComponent* Jet : Jets(Pipe))
		{
			bool bValid = false;
			if (Jet->GetRequestedExecutionState() != ENiagaraExecutionState::Active) { continue; }
			Found.Add(Jet->GetVariableFloat(TEXT("User.CloudRate"), bValid));
			TestTrue(TEXT("The effect has User.CloudRate"), bValid);
		}
		Found.Sort();
		return Found;
	};
	const auto Check = [&](const TCHAR* What, const TArray<float>& Wanted)
	{
		const TArray<float> Found = Rates();
		if (!TestEqual(What, Found.Num(), Wanted.Num())) { return; }
		for (int32 Index = 0; Index < Wanted.Num(); ++Index) { TestEqual(What, Found[Index], Wanted[Index], 0.01f); }
	};
	TestTrue(TEXT("On by default"), Pipe->IsSharingCloud());
	ShootFrom(FVector(200.f, 0.f, 0.f), FVector::ZeroVector);
	Check(TEXT("One hole has a full cloud"), { 15.f });
	ShootFrom(FVector(200.f, 10.f, 0.f), FVector(0.f, 10.f, 0.f));
	ShootFrom(FVector(200.f, -10.f, 0.f), FVector(0.f, -10.f, 0.f));
	Check(TEXT("Three near holes make 1.5 clouds"), { 7.5f, 7.5f, 7.5f });
	ShootFrom(FVector(-200.f, 0.f, 0.f), FVector::ZeroVector);
	Check(TEXT("A hole on the other side keeps its own"), { 7.5f, 7.5f, 7.5f, 15.f });
	Pipe->SetShareCloud(false);
	Check(TEXT("Switched off"), { 15.f, 15.f, 15.f, 15.f });
	Pipe->SetShareCloud(true);
	Check(TEXT("Switched on again"), { 7.5f, 7.5f, 7.5f, 15.f });
	TestEqual(TEXT("The holes stay"), Pipe->GetHoleCount(), 4);
	return true;
}

/** Nothing is drawn in this world, so every leak is an unseen one. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipePauseUnseenTest, ThrowableTests::FTestBase, "FPS.GasPipe.PauseUnseen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipePauseUnseenTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope(FVector(-1500.f, 0.f, 0.f));
	UClass* Blueprint = LoadClass<AGasPipe>(nullptr, PipePath);
	if (!TestNotNull(TEXT("Blueprint"), Blueprint)) { return false; }
	const FObjectProperty* Effect = FindFProperty<FObjectProperty>(AGasPipe::StaticClass(), TEXT("JetEffect"));
	AGasPipe* Pipe = ThrowableTests::SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector::ZeroVector); // A cube
	Effect->SetObjectPropertyValue_InContainer(Pipe, Effect->GetObjectPropertyValue_InContainer(GetDefault<AGasPipe>(Blueprint)));
	FHitResult Hit;
	if (!TestTrue(TEXT("Hits the pipe"), Scope.World->LineTraceSingleByChannel(Hit, FVector(200.f, 0.f, 0.f), FVector::ZeroVector, ECC_Visibility) && Hit.GetActor() == Pipe)) { return false; }
	TestTrue(TEXT("On by default"), Pipe->IsPausingUnseenLeaks());
	Shoot(Pipe, Hit);
	const TArray<UNiagaraComponent*> Found = Jets(Pipe);
	if (!TestEqual(TEXT("One jet"), Found.Num(), 1)) { return false; }
	Scope.Tick(3.f);
	TestFalse(TEXT("A new leak fills its cloud first"), Found[0]->IsPaused());
	Scope.Tick(2.5f);
	TestTrue(TEXT("Then it pauses"), Found[0]->IsPaused());
	const int32 Filled = Puffs(Pipe);
	TestTrue(TEXT("With a full cloud"), Filled > 20);
	Scope.Tick(3.f);
	TestEqual(TEXT("Which stays as it is"), Puffs(Pipe), Filled);

	Scope.SpawnBox(Hit.ImpactPoint + FVector(110.f, 0.f, 0.f), FVector(20.f, 400.f, 400.f)); // Its front is 100 cm away
	Pipe->SetPauseUnseenLeaks(false);
	TestFalse(TEXT("Switched off: runs at once"), Found[0]->IsPaused());
	TestTrue(TEXT("And knows the wall that came meanwhile"), FMath::IsNearlyEqual(Reach(Found[0]), 100.f, 2.f));
	Scope.Tick(3.f);
	TestFalse(TEXT("And keeps running"), Found[0]->IsPaused());
	Pipe->SetPauseUnseenLeaks(true);
	TestTrue(TEXT("Switched on again"), Found[0]->IsPaused());

	// The frozen steam must not hang in the air when the leak ends.
	Pipe->SetGasSupplyEnabled(false);
	Scope.Tick(6.f);
	TestEqual(TEXT("Gone in the end"), Jets(Pipe).Num(), 0);
	return true;
}

/** Which sound the pipe has, and where. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeSoundTest, ThrowableTests::FTestBase, "FPS.GasPipe.Sound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeSoundTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	const ThrowableTests::FScope Scope(FVector(-1500.f, 0.f, 0.f));
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Scope.Player);
	UClass* Blueprint = LoadClass<AGasPipe>(nullptr, PipePath);
	if (!TestNotNull(TEXT("Blueprint"), Blueprint)) { return false; }
	for (const TCHAR* Name : { TEXT("FlowLoopSound"), TEXT("LeakLoopSound") })
	{
		const FObjectProperty* Property = FindFProperty<FObjectProperty>(AGasPipe::StaticClass(), Name);
		const USoundWave* Wave = Cast<USoundWave>(Property->GetObjectPropertyValue_InContainer(GetDefault<AGasPipe>(Blueprint)));
		if (!TestNotNull(Name, Wave)) { return false; }
		TestTrue(TEXT("Loops"), Wave->bLooping);
		TestTrue(TEXT("Has a distance"), Wave->GetMaxDistance() < 5000.f);
	}
	AGasPipe* Pipe = ThrowableTests::SpawnObject<AGasPipe>(Scope, AGasPipe::StaticClass(), FVector::ZeroVector); // A cube
	FHitResult Hit;
	if (!TestTrue(TEXT("Hits the pipe"), Scope.World->LineTraceSingleByChannel(Hit, FVector(200.f, 0.f, 0.f), FVector::ZeroVector, ECC_Visibility) && Hit.GetActor() == Pipe)) { return false; }
	const auto Stand = [&](const FVector& Where) { Scope.Player->SetActorLocation(Where); Scope.Tick(1.5f); };
	TestEqual(TEXT("Far away: silent"), Loops(Pipe, FlowWave).Num(), 0);
	Stand(FVector(-250.f, 0.f, 0.f));
	if (!TestEqual(TEXT("Near: flows"), Loops(Pipe, FlowWave).Num(), 1)) { return false; }
	TestTrue(TEXT("On the near side"), Loops(Pipe, FlowWave)[0]->GetComponentLocation().X < -40.f);
	Stand(FVector(250.f, 0.f, 0.f));
	if (!TestEqual(TEXT("Still one"), Loops(Pipe, FlowWave).Num(), 1)) { return false; }
	TestTrue(TEXT("Followed to the other side"), Loops(Pipe, FlowWave)[0]->GetComponentLocation().X > 40.f);
	Pipe->SetGasSupplyEnabled(false);
	Scope.Tick(1.f);
	TestEqual(TEXT("No supply: silent"), Loops(Pipe, FlowWave).Num(), 0);
	Pipe->SetGasSupplyEnabled(true);
	Scope.Tick(1.f);
	TestEqual(TEXT("Supply back: flows"), Loops(Pipe, FlowWave).Num(), 1);

	Shoot(Pipe, Hit);
	Scope.Tick(1.f);
	TestEqual(TEXT("Hole: no flow"), Loops(Pipe, FlowWave).Num(), 0);
	const TArray<UAudioComponent*> First = Loops(Pipe, LeakWave);
	if (!TestEqual(TEXT("Hole: hisses"), First.Num(), 1)) { return false; }
	TestTrue(TEXT("At the hole"), FVector::Dist(First[0]->GetComponentLocation(), Hit.ImpactPoint) < 12.f);
	FHitResult Next = Hit;
	Next.ImpactPoint.Z += 20.f;
	Shoot(Pipe, Next);
	const TArray<UAudioComponent*> Both = Loops(Pipe, LeakWave);
	TestEqual(TEXT("Two holes"), Both.Num(), 2);
	TestTrue(TEXT("The first sound goes on"), Both.Contains(First[0]));
	Pipe->SetGasSupplyEnabled(false);
	Scope.Tick(1.f);
	TestEqual(TEXT("Supply off: no hiss"), Loops(Pipe, LeakWave).Num(), 0);
	Pipe->SetGasSupplyEnabled(true);
	TestEqual(TEXT("Supply on: both hiss"), Loops(Pipe, LeakWave).Num(), 2);
	Pipe->RestoreDestructibleObject();
	Scope.Tick(1.f);
	TestEqual(TEXT("Repaired: no hiss"), Loops(Pipe, LeakWave).Num(), 0);
	TestEqual(TEXT("Repaired: flows"), Loops(Pipe, FlowWave).Num(), 1);
	Stand(FVector(-1500.f, 0.f, 0.f));
	TestEqual(TEXT("Gone away: silent"), Loops(Pipe, FlowWave).Num(), 0);

	FDamageParams Blast;
	Blast.DamageAmount = 100000.f;
	Blast.DamageType = EGameDamageType::Explosion;
	Pipe->ReceiveDamage(Blast);
	Stand(FVector(250.f, 0.f, 0.f));
	TestEqual(TEXT("Broken: no flow"), Loops(Pipe, FlowWave).Num(), 0);
	TestEqual(TEXT("Broken: hisses"), Loops(Pipe, LeakWave).Num(), 1);
	return true;
}

/** The sound of every pipe Blueprint lies on the pipe, also when it is a group of bent pipes. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeFlowPlaceTest, ThrowableTests::FTestBase, "FPS.GasPipe.FlowPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeFlowPlaceTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TArray<FAssetData> Assets;
	Registry.ScanPathsSynchronous({ TEXT("/Game/BORANAGA/Objects/Gas") });
	Registry.GetAssetsByPath(TEXT("/Game/BORANAGA/Objects/Gas"), Assets);
	const ThrowableTests::FScope Scope(FVector(-5000.f, 0.f, 0.f));
	APlayerController* Controller = Scope.World->SpawnActor<APlayerController>();
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Scope.Player);
	Scope.Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false); // Some pipes lie below the floor of the test world.
	int32 Count = 0;
	for (const FAssetData& Asset : Assets)
	{
		UClass* Class = LoadClass<AGasPipe>(nullptr, *(Asset.GetObjectPathString() + TEXT("_C")), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Class) { continue; }
#if WITH_EDITOR
		FAssetCompilingManager::Get().FinishAllCompilation(); // A mesh that was loaded just now has no collision yet.
#endif
		AGasPipe* Pipe = Scope.World->SpawnActor<AGasPipe>(Class, FVector::ZeroVector, FRotator(0.f, 30.f, 0.f));
		UStaticMeshComponent* Mesh = Pipe ? FindObjectFast<UStaticMeshComponent>(Pipe, TEXT("IntactMesh")) : nullptr;
		if (!TestTrue(*Asset.AssetName.ToString(), Mesh && Mesh->GetStaticMesh())) { continue; }
		++Count;
		const FBox Box = Mesh->Bounds.GetBox();
		// In the middle of the box, where many of these meshes are empty, and beside it.
		for (const FVector& Where : { Box.GetCenter(), FVector(Box.Max.X + 150.f, Box.GetCenter().Y, Box.Min.Z) })
		{
			Scope.Player->SetActorLocation(Where);
			const double Start = FPlatformTime::Seconds();
			Pipe->UpdateFlowSound();
			const double Took = (FPlatformTime::Seconds() - Start) * 1000.0;
			Scope.Tick(2.f);
			const TArray<UAudioComponent*> Found = Loops(Pipe, FlowWave);
			if (!TestEqual(Asset.AssetName.ToString() + TEXT(" flows"), Found.Num(), 1)) { continue; }
			const FVector At = Found[0]->GetComponentLocation();
			FVector Eye; FVector Front, Right;
			Controller->GetAudioListenerPosition(Eye, Front, Right);
			FHitResult Touch;
			const bool bOnPipe = Mesh->SweepComponent(Touch, At, At + FVector(0.f, 0.f, 0.1f), FQuat::Identity, FCollisionShape::MakeSphere(25.f), true);
			const UBodySetup* Body = Mesh->GetStaticMesh()->GetBodySetup();
			const bool bHasCollision = Body && !Body->TriMeshGeometries.IsEmpty();
			if (bHasCollision) { TestTrue(Asset.AssetName.ToString() + TEXT(" on the pipe"), bOnPipe); }
			UE_LOG(LogTemp, Display, TEXT("GasPipe flow: %s size %s, heard from %.0f cm, %.2f ms%s"), *Asset.AssetName.ToString(), *Box.GetSize().ToCompactString(), FVector::Dist(At, Eye), Took,
				bHasCollision ? TEXT("") : TEXT(", no collision"));
		}
		Pipe->Destroy();
	}
	TestTrue(TEXT("Blueprints"), Count > 30);
	return true;
}

namespace GasPipeTests
{
	/** Where the runtime test looks at a hole from. */
	struct FView
	{
		TWeakObjectPtr<AGasPipe> Pipe;
		FHitResult Hit;
		FVector Eye = FVector::ZeroVector;
		FVector Target = FVector::ZeroVector;
	};
	FView View;

	APlayerController* LocalController()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game && Context.GameViewport && Context.World()) { return Context.World()->GetFirstPlayerController(); }
		}
		return nullptr;
	}

	/** A pipe with a free jet that a player can stand beside. */
	bool FindView(UWorld* World, int32 Skip)
	{
		for (TActorIterator<AGasPipe> It(World); It; ++It)
		{
			UStaticMeshComponent* Mesh = It->FindComponentByClass<UStaticMeshComponent>();
			if (!Mesh || !Mesh->GetStaticMesh()) { continue; }
			const FVector Center = Mesh->Bounds.Origin;
			for (int32 Side = 0; Side < 12; ++Side)
			{
				const FVector Out = FRotator(-25.f, Side * 30.f, 0.f).Vector();
				const FCollisionQueryParams Params(NAME_None, true);
				FHitResult Hit, Block;
				if (!World->LineTraceSingleByChannel(Hit, Center + Out * 200.f, Center, ECC_Visibility, Params) || Hit.GetActor() != *It || Hit.bStartPenetrating) { continue; }
				const FVector End = Hit.ImpactPoint + Hit.ImpactNormal * 200.f;
				if (World->LineTraceSingleByChannel(Block, Hit.ImpactPoint + Hit.ImpactNormal * 5.f, End, ECC_Visibility, Params)) { continue; }
				const FVector Across = FVector::CrossProduct(Hit.ImpactNormal, FVector::UpVector).GetSafeNormal();
				for (const float Sign : { 1.f, -1.f })
				{
					const FVector Target = Hit.ImpactPoint + Hit.ImpactNormal * 90.f - FVector(0.f, 0.f, 40.f);
					FVector Eye = Target + (Across * Sign + Hit.ImpactNormal * 0.35f).GetSafeNormal2D() * 380.f;
					if (!World->LineTraceSingleByChannel(Block, Eye, Eye - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params)) { continue; }
					Eye.Z = Block.ImpactPoint.Z + 165.f;
					if (Across.IsNearlyZero() || World->OverlapBlockingTestByChannel(Eye - FVector(0.f, 0.f, 60.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeCapsule(35.f, 90.f))
						|| World->LineTraceSingleByChannel(Block, Eye, Hit.ImpactPoint + Hit.ImpactNormal * 5.f, ECC_Visibility, Params)
						|| World->LineTraceSingleByChannel(Block, Eye, Target, ECC_Visibility, Params)) { continue; }
					if (Skip-- > 0) { break; }
					View = { *It, Hit, Eye, Target };
					return true;
				}
			}
		}
		return false;
	}

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("GasPipeShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, false, false); }
	}

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	/** Average GPU time of the frames in the next 1.5 seconds. */
	void MeasureGpu(const FString& Label)
	{
		TSharedRef<FVector3d> Sum = MakeShared<FVector3d>(0.0); // X time, Y frames, Z start
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Sum, Label]
		{
			if (Sum->Z == 0.0) { Sum->Z = FPlatformTime::Seconds(); }
			Sum->X += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
			Sum->Y += 1.0;
			if (FPlatformTime::Seconds() - Sum->Z < 1.5) { return false; }
			UE_LOG(LogTemp, Display, TEXT("GasPipe GPU %s: %.2f ms (%.0f frames)"), *Label, Sum->X / Sum->Y, Sum->Y);
			return true;
		}));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeLookTest, ThrowableTests::FTestBase, "FPS.GasPipeRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeLookTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalController() && LocalController()->GetPawn() && LocalController()->GetPawn()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	for (int32 Place = 0; Place < 2; ++Place)
	{
		const FString Name = FString::Printf(TEXT("%d_"), Place);
		Step([this, Place]
		{
			View = FView();
			if (!TestTrue(TEXT("A pipe to look at"), FindView(LocalController()->GetWorld(), Place * 9))) { return; }
			APawn* Pawn = LocalController()->GetPawn();
			Pawn->SetCanBeDamaged(false);
			Pawn->TeleportTo(View.Eye - FVector(0.f, 0.f, 65.f), FRotator::ZeroRotator, false, true);
			UE_LOG(LogTemp, Display, TEXT("GasPipe look at %s from %s"), *View.Hit.ImpactPoint.ToString(), *View.Eye.ToString());
		}, 1.f);
		Step([]
		{
			FVector Eye; FRotator Unused;
			LocalController()->GetPlayerViewPoint(Eye, Unused);
			LocalController()->SetControlRotation((View.Target - Eye).Rotation());
		}, 1.f);
		Step([Name] { Shot(Name + TEXT("a_before.png")); });
		MeasureGpu(Name + TEXT("no hole"));
		Step([this]
		{
			if (!View.Pipe.IsValid()) { return; }
			Shoot(View.Pipe.Get(), View.Hit);
			TestEqual(TEXT("Leaks"), View.Pipe->GetHoleCount(), 1);
		}, 0.4f);
		Step([Name] { Shot(Name + TEXT("b_start.png")); }, 4.f);
		Step([Name] { Shot(Name + TEXT("c_one_hole.png")); });
		MeasureGpu(Name + TEXT("one hole"));
		Step([]
		{
			for (int32 Index = 1; Index < 8 && View.Pipe.IsValid(); ++Index)
			{
				FHitResult Next = View.Hit;
				Next.ImpactPoint += FVector(0.f, 0.f, Index * 4.f);
				Shoot(View.Pipe.Get(), Next);
			}
		}, 4.f);
		Step([Name] { Shot(Name + TEXT("d_eight_holes.png")); });
		MeasureGpu(Name + TEXT("eight holes"));
		Step([] { if (View.Pipe.IsValid()) { View.Pipe->SetGasSupplyEnabled(false); } }, 0.8f);
		Step([Name] { Shot(Name + TEXT("e_closed.png")); });
	}
	return true;
}

/** A leak pauses behind the back of the player, not in front of a camera, and is complete when the player turns to it. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeUnseenTest, ThrowableTests::FTestBase, "FPS.GasPipeRuntime.Unseen",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeUnseenTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalController() && LocalController()->GetPawn() && LocalController()->GetPawn()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	const auto Turn = [](bool bToLeak)
	{
		FVector Eye; FRotator Unused;
		LocalController()->GetPlayerViewPoint(Eye, Unused);
		LocalController()->SetControlRotation(((View.Target - Eye) * (bToLeak ? 1.0 : -1.0)).Rotation());
	};
	const auto Check = [this](const TCHAR* What, bool bPaused)
	{
		const TArray<UNiagaraComponent*> Found = View.Pipe.IsValid() ? Jets(View.Pipe.Get()) : TArray<UNiagaraComponent*>();
		TestEqual(What, Found.Num(), 1);
		for (const UNiagaraComponent* Jet : Found)
		{
			TestEqual(What, Jet->IsPaused(), bPaused);
			UE_LOG(LogTemp, Display, TEXT("GasPipe unseen: last drawn %.2f s ago, with shadows %.2f s"), Jet->GetWorld()->TimeSince(Jet->GetLastRenderTimeOnScreen()), Jet->GetWorld()->TimeSince(Jet->GetLastRenderTime()));
		}
		UE_LOG(LogTemp, Display, TEXT("GasPipe unseen: %s, %d particles"), What, View.Pipe.IsValid() ? Puffs(View.Pipe.Get()) : 0);
	};
	Step([this]
	{
		View = FView();
		UWorld* World = LocalController()->GetWorld();
		if (!TestTrue(TEXT("A pipe to look at"), FindView(World, 0))) { return; }
		View.Pipe->RestoreDestructibleObject(); // Another test may have used it.
		View.Pipe->SetGasSupplyEnabled(true);
		// Farther back than in the other tests: right behind the camera the engine still counts the large bounds as in view.
		const FCollisionQueryParams Params(NAME_None, true);
		float Away = 0.f;
		for (float Distance = 1200.f; Distance >= 700.f && Away == 0.f; Distance -= 100.f)
		{
			for (int32 Yaw = 0; Yaw < 360 && Away == 0.f; Yaw += 15)
			{
				FVector Eye = View.Target + FRotator(0.f, Yaw, 0.f).Vector() * Distance;
				FHitResult Block;
				if (!World->LineTraceSingleByChannel(Block, Eye, Eye - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params)) { continue; }
				Eye.Z = Block.ImpactPoint.Z + 165.f;
				if (World->OverlapBlockingTestByChannel(Eye - FVector(0.f, 0.f, 60.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeCapsule(35.f, 90.f))
					|| World->LineTraceSingleByChannel(Block, Eye, View.Target, ECC_Visibility, Params)) { continue; }
				View.Eye = Eye;
				Away = Distance;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("GasPipe unseen: seen from %.0f cm"), Away);
		if (!TestTrue(TEXT("A place to stand"), Away > 0.f)) { return; }
		APawn* Pawn = LocalController()->GetPawn();
		Pawn->SetCanBeDamaged(false);
		Pawn->TeleportTo(View.Eye - FVector(0.f, 0.f, 65.f), FRotator::ZeroRotator, false, true);
	}, 1.f);
	Step([Turn] { Turn(true); if (View.Pipe.IsValid()) { Shoot(View.Pipe.Get(), View.Hit); } }, 7.f);
	Step([Check] { Check(TEXT("Seen: runs"), false); Shot(TEXT("unseen_a_before.png")); });
	Step([Turn] { Turn(false); }, 4.f);
	Step([Check] { Check(TEXT("Behind the player: paused"), true); Shot(TEXT("unseen_away.png")); });
	Step([Turn] { Turn(true); }, 0.05f);
	Step([] { Shot(TEXT("unseen_b_turned_back.png")); }, 0.1f);
	Step([Check] { Check(TEXT("Turned back: runs"), false); }, 1.f);
	Step([] { Shot(TEXT("unseen_c_later.png")); });
	// A CCTV camera draws it while the player looks away.
	TSharedRef<TWeakObjectPtr<ASceneCapture2D>> Camera = MakeShared<TWeakObjectPtr<ASceneCapture2D>>();
	Step([Turn, Camera]
	{
		Turn(false);
		ASceneCapture2D* Spawned = LocalController()->GetWorld()->SpawnActor<ASceneCapture2D>(View.Eye, (View.Target - View.Eye).Rotation());
		USceneCaptureComponent2D* Lens = Spawned->GetCaptureComponent2D();
		Lens->TextureTarget = NewObject<UTextureRenderTarget2D>(Lens);
		Lens->TextureTarget->InitAutoFormat(256, 144);
		*Camera = Spawned;
	}, 4.f);
	Step([Check] { Check(TEXT("On a camera: runs"), false); });
	Step([Camera] { if (Camera->IsValid()) { (*Camera)->Destroy(); } }, 3.f);
	Step([Check] { Check(TEXT("Camera gone: paused"), true); });
	Step([] { if (View.Pipe.IsValid()) { View.Pipe->SetPauseUnseenLeaks(false); } }, 3.f);
	Step([Check] { Check(TEXT("Option off: runs unseen"), false); });
	return true;
}

/** The haze of a whole room at several concentrations, and together with a leak. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRoomFogLookTest, ThrowableTests::FTestBase, "FPS.RoomFogRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FRoomFogLookTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalController() && LocalController()->GetPawn() && LocalController()->GetPawn()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	for (int32 Place = 0; Place < 2; ++Place)
	{
		TSharedRef<TWeakObjectPtr<ARoom>> Room = MakeShared<TWeakObjectPtr<ARoom>>();
		const FString Name = FString::Printf(TEXT("fog%d_"), Place);
		Step([this, Place, Room]
		{
			View = FView();
			UWorld* World = LocalController()->GetWorld();
			if (!TestTrue(TEXT("A pipe to look at"), FindView(World, Place * 9))) { return; }
			*Room = World->GetSubsystem<UGasSystemSubsystem>()->FindRoomAt(View.Eye);
			if (!TestTrue(TEXT("The view is in a room"), Room->IsValid())) { return; }
			APawn* Pawn = LocalController()->GetPawn();
			Pawn->SetCanBeDamaged(false);
			Pawn->TeleportTo(View.Eye - FVector(0.f, 0.f, 65.f), FRotator::ZeroRotator, false, true);
			UE_LOG(LogTemp, Display, TEXT("RoomFog look at %s, %.0f m3"), *(*Room)->GetName(), (*Room)->GetRoomVolume());
		}, 1.f);
		Step([Place]
		{
			// First toward the leak, which is in the light; then along the longest free line.
			FVector Eye; FRotator Unused;
			LocalController()->GetPlayerViewPoint(Eye, Unused);
			float Best = 0.f;
			FRotator Look = FRotator::ZeroRotator;
			for (int32 Yaw = 0; Yaw < 360; Yaw += 15)
			{
				FHitResult Hit;
				const FRotator Try(-5.f, Yaw, 0.f);
				FCollisionQueryParams Params(NAME_None, true, LocalController()->GetPawn());
				const bool bHit = LocalController()->GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + Try.Vector() * 3000.f, ECC_Visibility, Params);
				const float Distance = bHit ? Hit.Distance : 3000.f;
				if (Distance > Best) { Best = Distance; Look = Try; }
			}
			if (Place == 0) { Look = (View.Target - Eye).Rotation(); }
			UE_LOG(LogTemp, Display, TEXT("RoomFog free line %.0f cm"), Best);
			LocalController()->SetControlRotation(Look);
		}, 1.f);
		for (const int32 Percent : { 0, 5, 17, 40, 100 })
		{
			const FString Label = Name + FString::Printf(TEXT("%03d"), Percent);
			Step([Room, Percent]
			{
				if (!Room->IsValid()) { return; }
				(*Room)->PurgeGas();
				(*Room)->AddGas((*Room)->GetRoomVolume() * Percent * 0.01f);
			}, 1.2f);
			Step([this, Room, Percent, Label]
			{
				if (!Room->IsValid()) { return; }
				TestEqual(TEXT("Haze runs only with gas"), (*Room)->IsRoomFogVisible(), Percent > 0);
				if (Percent > 0)
				{
					const int32 Wanted = FMath::RoundToInt(FMath::Clamp((*Room)->GetRoomVolume() * 0.12f, 18.f, 170.f));
					int32 Puffs = 0;
					TInlineComponentArray<UNiagaraComponent*> Effects(Room->Get());
					for (const UNiagaraComponent* Effect : Effects)
					{
						const FNiagaraSystemInstanceControllerConstPtr Controller = Effect->GetSystemInstanceController();
						const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
						if (!Instance) { continue; }
						for (const FNiagaraEmitterInstanceRef& Emitter : Instance->GetEmitters()) { Puffs += Emitter->GetNumParticles(); }
					}
					const double Start = FPlatformTime::Seconds();
					for (UNiagaraComponent* Effect : Effects) { Effect->AdvanceSimulation(96, 0.125f); }
					UE_LOG(LogTemp, Display, TEXT("RoomFog %s: gas %.3f, %d puffs, wanted %d, filling a room takes %.1f ms"), *Label, (*Room)->GetGasConcentration(), Puffs, Wanted, (FPlatformTime::Seconds() - Start) * 1000.0);
					TestTrue(TEXT("Number of puffs follows the room size"), FMath::Abs(Puffs - Wanted) <= FMath::Max(8, Wanted / 3));
				}
				Shot(Label + TEXT(".png"));
			});
			MeasureGpu(Label);
		}
		// A leak in front of its own haze.
		Step([Room]
		{
			if (!Room->IsValid() || !View.Pipe.IsValid()) { return; }
			(*Room)->PurgeGas();
			(*Room)->AddGas((*Room)->GetRoomVolume() * 0.2f);
			Shoot(View.Pipe.Get(), View.Hit);
			FVector Eye; FRotator Unused;
			LocalController()->GetPlayerViewPoint(Eye, Unused);
			LocalController()->SetControlRotation((View.Target - Eye).Rotation());
		}, 4.f);
		Step([Name] { Shot(Name + TEXT("leak.png")); });
		MeasureGpu(Name + TEXT("leak"));
		Step([Room]
		{
			if (View.Pipe.IsValid()) { View.Pipe->SetGasSupplyEnabled(false); }
			if (Room->IsValid()) { (*Room)->PurgeGas(); }
		});
	}
	return true;
}

/** Records what the player hears: run with -muteaudio and without -nosound; -GasPipeShots=<folder> gets the recordings. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPipeHearTest, ThrowableTests::FTestBase, "FPS.GasPipeRuntime.Hear",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasPipeHearTest::RunTest(const FString& Parameters)
{
	using namespace GasPipeTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalController() && LocalController()->GetPawn() && LocalController()->GetPawn()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	// Through reflection: the game does not need the AudioMixer module for anything else.
	const auto Call = [this](const TCHAR* Name, void* Values)
	{
		UClass* Library = FindObject<UClass>(nullptr, TEXT("/Script/AudioMixer.AudioMixerBlueprintLibrary"));
		UFunction* Function = Library ? Library->FindFunctionByName(Name) : nullptr;
		if (TestNotNull(Name, Function)) { Library->GetDefaultObject()->ProcessEvent(Function, Values); }
	};
	const auto Record = [this, Call](const FString& Name)
	{
		Step([Call]
		{
			// Without the music and the other sounds of the room
			for (TObjectIterator<UAudioComponent> It; It; ++It) { if (It->GetOwner() != View.Pipe.Get() && It->IsPlaying()) { It->Stop(); } }
			struct { const UObject* World; float Seconds; UObject* Submix; } Values{ LocalController()->GetWorld(), 3.f, nullptr };
			Call(TEXT("StartRecordingOutput"), &Values);
		}, 2.5f);
		Step([this, Call, Name]
		{
			FString Folder;
			FParse::Value(FCommandLine::Get(), TEXT("GasPipeShots="), Folder);
			struct { const UObject* World; EAudioRecordingExportType Type; FString Name; FString Path; UObject* Submix; UObject* Old; UObject* Result; }
				Values{ LocalController()->GetWorld(), EAudioRecordingExportType::WavFile, Name, Folder, nullptr, nullptr, nullptr };
			Call(TEXT("StopRecordingOutput"), &Values);
			const int32 Flows = Loops(View.Pipe.Get(), FlowWave).Num(), Leaks = Loops(View.Pipe.Get(), LeakWave).Num();
			FVector Eye; FRotator Unused;
			LocalController()->GetPlayerViewPoint(Eye, Unused);
			UE_LOG(LogTemp, Display, TEXT("GasPipe hear %s: %d flow, %d leak, %.0f cm"), *Name, Flows, Leaks, FVector::Dist(Eye, View.Hit.ImpactPoint));
			for (UAudioComponent* Loop : Loops(View.Pipe.Get(), Flows ? FlowWave : LeakWave)) { TestTrue(Name + TEXT(" plays"), Loop->IsPlaying()); }
		}, 0.5f);
	};
	// A game without a window in front is silent.
	TSharedRef<float> Unfocused = MakeShared<float>(FApp::GetUnfocusedVolumeMultiplier());
	FApp::SetUnfocusedVolumeMultiplier(1.f);
	const auto Stand = [](float Distance)
	{
		Step([Distance]
		{
			const FVector Out = (View.Eye - View.Hit.ImpactPoint).GetSafeNormal2D();
			FVector Place = View.Hit.ImpactPoint + Out * Distance;
			Place.Z = View.Eye.Z - 65.f;
			LocalController()->GetPawn()->TeleportTo(Place, (-Out).Rotation(), false, true);
			LocalController()->SetControlRotation((-Out).Rotation());
		}, 1.5f);
	};
	Step([this]
	{
		View = FView();
		UWorld* World = LocalController()->GetWorld();
		if (!TestTrue(TEXT("A pipe to hear"), FindView(World, 0))) { return; }
		LocalController()->GetPawn()->SetCanBeDamaged(false);
		for (TActorIterator<AGasPipe> It(World); It; ++It) { It->RestoreDestructibleObject(); It->SetGasSupplyEnabled(false); }
	});
	Stand(100.f);
	Record(TEXT("a_closed"));
	Step([] { View.Pipe->SetGasSupplyEnabled(true); }, 2.f);
	Record(TEXT("b_flow_1m"));
	Stand(250.f);
	Record(TEXT("c_flow_2m5"));
	Stand(100.f);
	Step([] { Shoot(View.Pipe.Get(), View.Hit); }, 1.f);
	Record(TEXT("d_leak_1m"));
	Stand(400.f);
	Record(TEXT("e_leak_4m"));
	Step([]
	{
		for (int32 Index = 1; Index < 8; ++Index) { FHitResult Next = View.Hit; Next.ImpactPoint.Z += Index * 4.f; Shoot(View.Pipe.Get(), Next); }
	}, 1.f);
	Stand(100.f);
	Record(TEXT("f_many_leaks_1m"));
	Step([] { View.Pipe->SetGasSupplyEnabled(false); }, 1.5f);
	Record(TEXT("g_closed_again"));
	Step([Unfocused] { FApp::SetUnfocusedVolumeMultiplier(*Unfocused); });
	return true;
}

#endif
