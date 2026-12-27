// FPS.Heartbeat.*: heartbeat of the player (Docs/PlayerHeartbeat_Design.md).
// FPS.HeartbeatRuntime.* needs a map with a player:
// UnrealEditor-Cmd <project> <map> -game -RenderOffscreen -muteaudio -userdir=<temp> -ExecCmds="Automation RunTests FPS.HeartbeatRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerHeartbeatComponent.h"
#include "Characters/Player/PlayerHeartbeatModel.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Objects/DestructibleCabinet.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "Tests/AutomationCommon.h"

namespace PlayerHeartbeatTests
{
	constexpr EAutomationTestFlags ModelFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	struct FSimulation
	{
		FPlayerHeartbeatSettings Settings;
		FPlayerHeartInputs Inputs;
		FPlayerHeartState State;
		int32 Beats = 0;
		int32 PaceChanges = 0;

		void Run(float Seconds, float Rate = 60.f)
		{
			const int32 Frames = FMath::RoundToInt(Seconds * Rate);
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				const EPlayerHeartPace Pace = State.Pace;
				State.Update(Settings, Inputs, 1.f / Rate);
				PaceChanges += State.Pace != Pace ? 1 : 0;
				Beats += State.AdvancePhase(Settings, 1.f / Rate) ? 1 : 0;
			}
		}
		float Rate() const { return State.GetBeatsPerMinute(Settings); }
		float Volume() const { return State.GetVolume(Settings); }
	};

	ACharacterPlayer* GetPlayer()
	{
		const ULocalPlayer* Local = GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr;
		const APlayerController* Controller = Local ? Local->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	}

	class FRuntimeTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		// The game itself logs at Error level.
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatLoadTest, "FPS.Heartbeat.Load", PlayerHeartbeatTests::ModelFlags)
bool FPlayerHeartbeatLoadTest::RunTest(const FString& Parameters)
{
	using namespace PlayerHeartbeatTests;
	// The table of chapter 5.
	for (const float Rate : { 30.f, 60.f, 144.f })
	{
		const FString Name = FString::Printf(TEXT("%.0f fps, "), Rate);
		FSimulation Chase;
		Chase.Inputs.Fear = FPlayerHeartState::GetFear(Chase.Settings, 800.f, true);
		Chase.Run(3.f, Rate);
		TestEqual(Name + TEXT("rate after 3 s of a chase"), Chase.Rate(), 133.f, 2.f);
		TestEqual(Name + TEXT("volume after 3 s of a chase"), Chase.Volume(), 0.86f, 0.03f);
		Chase.Run(26.f, Rate);
		TestEqual(Name + TEXT("a chase stays loud"), Chase.Volume(), 0.84f, 0.03f);
		Chase.Run(1.f, Rate);
		Chase.Inputs.Fear = 0.f;
		Chase.Run(10.f, Rate);
		TestEqual(Name + TEXT("rate 10 s after the chase"), Chase.Rate(), 87.f, 2.f);
		TestTrue(Name + TEXT("calm again"), Chase.Volume() < 0.03f);
	}

	FSimulation Sim;
	Sim.Run(20.f);
	TestEqual(TEXT("rate at rest"), Sim.Rate(), 65.f, 0.01f);
	TestEqual(TEXT("silent at rest"), Sim.Volume(), 0.f);

	Sim.Inputs.Exertion = 1.f;
	Sim.Run(30.f);
	TestTrue(TEXT("exertion alone is fast but quiet"), Sim.Rate() > 140.f && Sim.Volume() <= 0.35f);

	Sim = FSimulation();
	Sim.State.AddHit(Sim.Settings, 0.25f);
	Sim.Run(1.f / 60.f);
	TestEqual(TEXT("rate after one hit"), Sim.Rate(), 87.f, 1.5f);
	TestTrue(TEXT("one hit is not heard"), Sim.Volume() < 0.02f);
	for (int32 Index = 0; Index < 20; ++Index) { Sim.State.AddHit(Sim.Settings, NAN); }
	TestEqual(TEXT("shock is limited"), Sim.State.Shock, Sim.Settings.MaxShock);

	TestEqual(TEXT("no fear far away"), FPlayerHeartState::GetFear(Sim.Settings, 2000.f, true), 0.f);
	TestEqual(TEXT("full fear"), FPlayerHeartState::GetFear(Sim.Settings, 100.f, true), 1.f);
	TestEqual(TEXT("an Enemy that does not hunt"), FPlayerHeartState::GetFear(Sim.Settings, 100.f, false), 0.6f, 0.001f);

	FPlayerHeartbeatSettings Bad;
	Bad.BeatsPerMinute = FVector2f(NAN, -1.f);
	Bad.FearHalfLife = FVector2f(0.f, NAN);
	Bad.FearDistance = FVector2f(500.f, 100.f);
	Bad.HabituationRange = 0.f;
	Bad.PaceEnter = FVector2f(120.f, 60.f);
	Bad.Sanitize();
	Sim = FSimulation();
	Sim.Settings = Bad;
	Sim.Inputs = { NAN, 5.f, -3.f, 7.f };
	Sim.Run(5.f);
	TestTrue(TEXT("bad settings and inputs are repaired"), FMath::IsFinite(Sim.Rate()) && Sim.Rate() > 0.f && FMath::IsFinite(Sim.Volume())
		&& Sim.State.Load >= 0.f && Sim.State.Load <= 1.f && Sim.State.Danger >= 0.f && Sim.State.Danger <= 1.f && Bad.PaceEnter.Y >= Bad.PaceEnter.X);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatPhaseTest, "FPS.Heartbeat.Phase", PlayerHeartbeatTests::ModelFlags)
bool FPlayerHeartbeatPhaseTest::RunTest(const FString& Parameters)
{
	using namespace PlayerHeartbeatTests;
	for (const float Rate : { 30.f, 60.f, 144.f })
	{
		FSimulation Sim;
		Sim.Run(60.f, Rate);
		TestTrue(FString::Printf(TEXT("%.0f fps, 65 beats in a minute"), Rate), FMath::Abs(Sim.Beats - 65) <= 1);
	}

	FSimulation Sim;
	TestTrue(TEXT("a hitch gives one beat"), Sim.State.AdvancePhase(Sim.Settings, 30.f));
	TestTrue(TEXT("phase after a hitch"), Sim.State.Phase >= 0.f && Sim.State.Phase < 1.f);
	TestFalse(TEXT("NaN frame"), Sim.State.AdvancePhase(Sim.Settings, NAN));
	TestFalse(TEXT("paused"), Sim.State.AdvancePhase(Sim.Settings, 0.f));

	// Around 90 beats per minute the fear rises and falls all the time.
	Sim = FSimulation();
	for (int32 Index = 0; Index < 200; ++Index)
	{
		Sim.Inputs.Injury = (90.f - 65.f) / 105.f / Sim.Settings.InjuryRate + (Index % 2 ? 0.03f : -0.03f);
		Sim.Run(0.2f);
	}
	TestTrue(TEXT("medium"), Sim.State.Pace == EPlayerHeartPace::Medium);
	TestEqual(TEXT("the sound does not flicker"), Sim.PaceChanges, 1);
	Sim.Inputs = { 1.f, 1.f, 1.f, 1.f };
	Sim.Run(20.f);
	TestTrue(TEXT("fast"), Sim.State.Pace == EPlayerHeartPace::Fast);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatHabituationTest, "FPS.Heartbeat.Habituation", PlayerHeartbeatTests::ModelFlags)
bool FPlayerHeartbeatHabituationTest::RunTest(const FString& Parameters)
{
	using namespace PlayerHeartbeatTests;
	FSimulation Sim;
	// 20% health.
	Sim.Inputs.Injury = 0.857f;
	Sim.Run(15.f);
	TestTrue(TEXT("a new injury is loud"), Sim.Volume() > 0.95f);
	Sim.Run(75.f);
	TestEqual(TEXT("then it fades"), Sim.Volume(), 0.46f, 0.03f);
	Sim.Inputs.Fear = FPlayerHeartState::GetFear(Sim.Settings, 800.f, true);
	Sim.Run(2.f);
	TestTrue(TEXT("a new danger is loud again"), Sim.Volume() > 0.8f);

	// A loaded game with an injury starts loud.
	Sim.Inputs.Fear = 0.f;
	Sim.State.Reset(Sim.Settings, Sim.Inputs);
	TestTrue(TEXT("loud after a reset"), Sim.Volume() > 0.95f);
	TestEqual(TEXT("no fear after a reset"), Sim.State.Fear, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatAssetsTest, "FPS.Heartbeat.Assets", PlayerHeartbeatTests::ModelFlags)
bool FPlayerHeartbeatAssetsTest::RunTest(const FString& Parameters)
{
	const UGameSoundDataAsset* Sounds = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
	const USoundClass* SFXClass = LoadObject<USoundClass>(nullptr, TEXT("/Game/BORANAGA/Sound/Settings/SC_SFX.SC_SFX"));
	if (!TestNotNull(TEXT("Sound data asset"), Sounds) || !TestNotNull(TEXT("SC_SFX"), SFXClass)) { return false; }
	// The fastest beat of each pace must not run into the next one.
	const FPlayerHeartbeatSettings Settings;
	const TPair<ESoundID, float> Paces[] = { { ESoundID::Player_Heartbeat_Slow, Settings.PaceEnter.X },
		{ ESoundID::Player_Heartbeat_Medium, Settings.PaceEnter.Y }, { ESoundID::Player_Heartbeat_Fast, Settings.BeatsPerMinute.Y } };
	for (const TPair<ESoundID, float>& Pace : Paces)
	{
		const FString Name = UEnum::GetValueAsString(Pace.Key);
		const FGameSoundData* Data = Sounds->FindSoundData(Pace.Key);
		if (!TestTrue(Name, Data && Data->Sound)) { continue; }
		TestTrue(Name + TEXT(" uses SC_SFX"), Data->Sound->SoundClassObject == SFXClass);
		TestTrue(Name + TEXT(" is shorter than one beat"), Data->Sound->GetDuration() > 0.1f && Data->Sound->GetDuration() < 60.f / Pace.Value);
		TestNull(Name + TEXT(" has no attenuation"), Data->Attenuation.Get());
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatRuntimeTest, PlayerHeartbeatTests::FRuntimeTestBase, "FPS.HeartbeatRuntime.Player",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPlayerHeartbeatRuntimeTest::RunTest(const FString& Parameters)
{
	using namespace PlayerHeartbeatTests;
	const TSharedRef<TArray<FPlayerHeartbeatEvent>> Events = MakeShared<TArray<FPlayerHeartbeatEvent>>();
	const auto Step = [](TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	};
	const auto Heart = [] { return GetPlayer()->GetHeartbeatComponent(); };
	const auto Report = [this, Events](const TCHAR* Name)
	{
		int32 Played = 0;
		FString Text;
		for (const FPlayerHeartbeatEvent& Event : *Events)
		{
			Played += Event.bPlayed ? 1 : 0;
			Text += FString::Printf(TEXT(" %.0f(%.2f%s)"), Event.BeatsPerMinute, Event.Volume, Event.bPlayed ? TEXT("") : TEXT(", silent"));
		}
		AddInfo(FString::Printf(TEXT("%s: %d beats, %d played:%s"), Name, Events->Num(), Played, *Text));
		return Played;
	};

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetPlayer() && GetPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Needs a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this, Heart, Events]
	{
		if (!TestNotNull(TEXT("Heartbeat component"), Heart())) { return; }
		for (TActorIterator<AEnemyBase> It(GetPlayer()->GetWorld()); It; ++It) { It->Destroy(); }
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
		Heart()->OnHeartbeat.AddLambda([Events](const FPlayerHeartbeatEvent& Event) { Events->Add(Event); });
	}, 4.f);
	Step([this, Events, Report]
	{
		TestEqual(TEXT("silent at rest"), Report(TEXT("rest")), 0);
		TestTrue(TEXT("the heart still beats"), Events->Num() >= 3);
		GetPlayer()->GetHealthComponent()->SetCurrHealth(GetPlayer()->GetHealthComponent()->GetMaxHealth() * 0.2f);
	}, 4.f);
	Step([Events] { Events->Reset(); }, 3.f);
	Step([this, Heart, Events, Report]
	{
		TestTrue(TEXT("low health is heard"), Report(TEXT("low health")) >= 4);
		TestTrue(TEXT("and faster"), Heart()->GetHeartRate() > 95.f);
		FDamageParams Hit;
		Hit.DamageType = EGameDamageType::Melee;
		Hit.DamageAmount = 5.f;
		const float Before = Heart()->GetHeartState().Shock;
		GetPlayer()->ReceiveDamage(Hit);
		TestTrue(TEXT("a hit is a shock"), Heart()->GetHeartState().Shock > Before + 0.1f);
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
	}, 0.5f);
	Step([this, Heart, Events]
	{
		TestEqual(TEXT("a reset forgets the shock"), Heart()->GetHeartState().Shock, 0.f, 0.001f);
		TestTrue(TEXT("but not the injury"), Heart()->GetHeartState().Injury > 0.7f);
		FDamageParams Kill;
		Kill.DamageType = EGameDamageType::Melee;
		Kill.DamageAmount = 100000.f;
		GetPlayer()->ReceiveDamage(Kill);
		TestTrue(TEXT("dead"), GetPlayer()->IsDead());
		Events->Reset();
	}, 3.f);
	Step([this, Heart, Events]
	{
		TestEqual(TEXT("no beat after death"), Events->Num(), 0);
		TestEqual(TEXT("no heart rate after death"), Heart()->GetHeartRate(), 0.f);
	}, 0.1f);
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FPlayerHeartbeatFearTest, PlayerHeartbeatTests::FRuntimeTestBase, "FPS.HeartbeatRuntime.Fear",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FPlayerHeartbeatFearTest::RunTest(const FString& Parameters)
{
	using namespace PlayerHeartbeatTests;
	struct FScene
	{
		TWeakObjectPtr<AEnemyBase> Enemy;
		TWeakObjectPtr<AActor> Wall;
		FRotator View = FRotator::ZeroRotator;
	};
	const TSharedRef<FScene> Scene = MakeShared<FScene>();
	const auto Step = [](TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	};
	const auto Heart = [] { return GetPlayer()->GetHeartbeatComponent(); };
	const auto Look = [](const FRotator& Rotation) { GetPlayer()->GetController()->SetControlRotation(Rotation); };
	/** Far above the map, so that nothing of it is in the way. */
	const auto SpawnBox = [](const FVector& Location, const FVector& Extent, bool bInteractionBox)
	{
		AActor* Actor = GetPlayer()->GetWorld()->SpawnActor<AActor>();
		UPrimitiveComponent* Part = nullptr;
		if (bInteractionBox)
		{
			UBoxComponent* Box = NewObject<UBoxComponent>(Actor);
			Box->SetBoxExtent(Extent);
			Part = Box;
		}
		else
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Actor);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetWorldScale3D(Extent / 50.0);
			Part = Mesh;
		}
		Actor->SetRootComponent(Part);
		Part->SetCollisionProfileName(TEXT("BlockAll"));
		Part->RegisterComponent();
		Actor->SetActorLocation(Location);
		return Actor;
	};

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetPlayer() && GetPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Needs a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([Scene, Look, SpawnBox]
	{
		UWorld* World = GetPlayer()->GetWorld();
		for (TActorIterator<AEnemyBase> It(World); It; ++It) { It->Destroy(); }
		const FVector Base(0.0, 0.0, 50000.0);
		SpawnBox(Base - FVector(0.0, 0.0, 50.0), FVector(3000.0, 3000.0, 50.0), false);
		GetPlayer()->SetActorLocation(Base + FVector(0.0, 0.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
		Look(FRotator::ZeroRotator);

		// 6 m in front of the player, without a brain, behind a wall.
		const FTransform Place(FRotator(0.0, 180.0, 0.0), Base + FVector(600.0, 0.0, 100.0));
		AEnemyBase* Enemy = World->SpawnActorDeferred<AEnemyBase>(AEnemyBase::StaticClass(), Place, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Enemy->AutoPossessAI = EAutoPossessAI::Disabled;
		Enemy->FinishSpawning(Place);
		Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
		Scene->Enemy = Enemy;
		Scene->Wall = SpawnBox(Base + FVector(300.0, 0.0, 200.0), FVector(10.0, 1000.0, 300.0), false);
	}, 2.f);
	Step([this, Scene, Heart, SpawnBox]
	{
		const double Distance = FVector::Dist(GetPlayer()->GetActorLocation(), Scene->Enemy->GetActorLocation());
		AddInfo(FString::Printf(TEXT("distance %.0f, state %s"), Distance,
			*UEnum::GetValueAsString(Scene->Enemy->GetStateMachineComponent()->GetCurrentState())));
		TestTrue(TEXT("the Enemy is close"), Distance < 800.0);
		TestFalse(TEXT("not seen behind the wall"), Heart()->CanSeeEnemy(Scene->Enemy.Get()));
		TestEqual(TEXT("no fear of an Enemy behind a wall"), Heart()->GetFear(), 0.f);
		// An invisible interaction box takes the place of the wall.
		const FVector Location = Scene->Wall->GetActorLocation();
		Scene->Wall->Destroy();
		Scene->Wall = SpawnBox(Location, FVector(10.0, 1000.0, 300.0), true);
	}, 3.f);
	Step([this, Scene, Heart, Look]
	{
		TestTrue(TEXT("seen through the interaction box"), Heart()->CanSeeEnemy(Scene->Enemy.Get()));
		const float Expected = FPlayerHeartState::GetFear(Heart()->GetHeartbeatSettings(),
			FVector::Dist(GetPlayer()->GetActorLocation(), Scene->Enemy->GetActorLocation()), false);
		TestEqual(TEXT("fear of an Enemy that does not hunt"), Heart()->GetFear(), Expected, 0.03f);
		UEnemyStateMachineComponent* StateMachine = Scene->Enemy->GetStateMachineComponent();
		StateMachine->SetTarget(GetPlayer());
		StateMachine->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::SightAcquired, EEnemyTransitionPriority::ForcedCombat);
		TestTrue(TEXT("the Enemy hunts"), StateMachine->GetCurrentState() == EEnemyStateType::Chase);
	}, 2.5f);
	Step([this, Scene, Heart, Look]
	{
		AddInfo(FString::Printf(TEXT("hunted: fear %.2f, %.0f/min"), Heart()->GetFear(), Heart()->GetHeartRate()));
		TestTrue(TEXT("more fear of an Enemy that hunts"), Heart()->GetFear() > 0.85f);
		Look(FRotator(0.0, 180.0, 0.0));
	}, 3.f);
	Step([this, Scene, Heart]
	{
		TestFalse(TEXT("out of the view"), Heart()->CanSeeEnemy(Scene->Enemy.Get()));
		TestTrue(TEXT("still remembered"), Heart()->GetFear() > 0.85f);
	}, 5.f);
	Step([this, Scene, Heart]
	{
		AddInfo(FString::Printf(TEXT("8 s out of the view: fear %.2f"), Heart()->GetFear()));
		TestTrue(TEXT("then the fear fades"), Heart()->GetFear() < 0.8f);
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
	}, 0.5f);
	Step([this, Scene, Heart]
	{
		TestEqual(TEXT("a reset forgets the Enemy"), Heart()->GetFear(), 0.f, 0.01f);
		FDamageParams Hit;
		Hit.DamageType = EGameDamageType::Melee;
		Hit.DamageAmount = 5.f;
		Hit.DamageCauser = Scene->Enemy.Get();
		GetPlayer()->ReceiveDamage(Hit);
	}, 2.f);
	Step([this, Heart] { TestTrue(TEXT("fear of an Enemy that hit from behind"), Heart()->GetFear() > 0.7f); }, 0.1f);

	// In the cabinet: the door is closed, the Enemy stands outside in front of it.
	Step([this, Scene, Heart, Look]
	{
		UClass* Class = LoadClass<ADestructibleCabinet>(nullptr, TEXT("/Game/BORANAGA/Objects/Cabinet/BP_DestructibleCabinet.BP_DestructibleCabinet_C"));
		if (!TestNotNull(TEXT("Cabinet"), Class)) { return; }
		Scene->Wall->Destroy();
		const FVector Base(1500.0, 1500.0, 50000.0);
		ADestructibleCabinet* Cabinet = GetPlayer()->GetWorld()->SpawnActor<ADestructibleCabinet>(Class, Base, FRotator::ZeroRotator);
		Scene->Wall = Cabinet;
		GetPlayer()->SetActorLocation(Base + FVector(-60.0, 0.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		GetPlayer()->GetPlayerMovementComponent()->ResetMovementRuntime();
		Scene->Enemy->SetActorLocation(Base + FVector(500.0, 0.0, 100.0), false, nullptr, ETeleportType::TeleportPhysics);
		Look(FRotator::ZeroRotator);
	}, 2.f);
	Step([this, Scene, Heart]
	{
		ADestructibleCabinet* Cabinet = Cast<ADestructibleCabinet>(Scene->Wall.Get());
		if (!Cabinet) { return; }
		const FVector Eye = GetPlayer()->GetCameraComponent()->GetComponentLocation() - Cabinet->GetActorLocation();
		TestTrue(TEXT("the player is in the cabinet"), Cabinet->IsActorInside(GetPlayer()));
		// The vents follow the eyes, then they are far below.
		Cabinet->SetVentHeights(Eye.Z, 31.f);
		AddInfo(FString::Printf(TEXT("eye %s"), *Eye.ToCompactString()));
		TestTrue(TEXT("seen through the vents"), Heart()->CanSeeEnemy(Scene->Enemy.Get()));
		Cabinet->SetVentHeights(80.f, 31.f);
		TestFalse(TEXT("not seen through the closed door"), Heart()->CanSeeEnemy(Scene->Enemy.Get()));
	}, 0.1f);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
