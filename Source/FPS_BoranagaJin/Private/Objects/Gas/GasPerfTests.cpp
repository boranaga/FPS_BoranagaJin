// FPS.GasPerf.Cases: GPU and CPU cost of the gas effects, case by case, written to a CSV file. See Docs/GasEffect_Performance.md.
// Needs a real viewport: UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5_2F -game -RenderOffscreen -ResX=1920 -ResY=1080 -ForceRes
//   -ExecCmds="Automation RunTests FPS.GasPerf; Quit"
// Tools/Gas/read_gas_perf.py turns the CSV (Saved/Profiling/CSV) and the log into a table.

#include "../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS && CSV_PROFILER

#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "NiagaraComponent.h"
#include "NiagaraEmitter.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSpriteRendererProperties.h"
#include "NiagaraSystem.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Tests/AutomationCommon.h"

CSV_DEFINE_CATEGORY(GasPerf, true);

namespace GasPerfTests
{
	int32 Current = 0;
	int32 Next = 0;
	TWeakObjectPtr<AGasPipe> Pipe;
	TWeakObjectPtr<ARoom> Room;
	TArray<TWeakObjectPtr<AGasPipe>> Others;
	FHitResult Hole;
	FVector Eye, Target;

	APlayerController* Player()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game && Context.GameViewport && Context.World()) { return Context.World()->GetFirstPlayerController(); }
		}
		return nullptr;
	}

	void Set(const TCHAR* Name, float Value)
	{
		if (IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name)) { Variable->Set(Value, ECVF_SetByConsole); }
		else { UE_LOG(LogTemp, Error, TEXT("GasPerf: no %s"), Name); }
	}

	void Shoot(AGasPipe* At, const FHitResult& Hit)
	{
		FDamageParams Bullet;
		Bullet.DamageAmount = 1.f;
		Bullet.DamageType = EGameDamageType::Bullet;
		At->ReceiveDamageAtHit(Bullet, Hit);
	}

	/** Spread along the pipe, farther apart than HoleMergeDistance. */
	void Holes(int32 Count)
	{
		const UStaticMeshComponent* Mesh = Pipe.IsValid() ? Pipe->FindComponentByClass<UStaticMeshComponent>() : nullptr;
		if (!Mesh) { return; }
		const FVector Along = Mesh->Bounds.BoxExtent.X > Mesh->Bounds.BoxExtent.Y ? FVector::ForwardVector : FVector::RightVector;
		for (int32 Index = 0; Pipe.IsValid() && Pipe->GetHoleCount() < Count && Index < 16; ++Index)
		{
			FHitResult Hit = Hole;
			Hit.ImpactPoint += Along * ((Index % 2 ? 1 : -1) * ((Index + 1) / 2) * 15.f);
			Shoot(Pipe.Get(), Hit);
		}
	}

	TArray<UNiagaraComponent*> Jets(const AActor* Actor)
	{
		TArray<UNiagaraComponent*> All;
		if (Actor) { Actor->GetComponents(All); }
		All.RemoveAll([](const UNiagaraComponent* Jet) { return !Jet->GetAsset() || Jet->GetAsset()->GetName() != TEXT("NS_GasJet"); });
		return All;
	}

	void Show(FName Emitter, bool bShow) { for (UNiagaraComponent* Jet : Jets(Pipe.Get())) { Jet->SetEmitterEnable(Emitter, bShow); } }

	void Gas(float Concentration)
	{
		if (!Room.IsValid()) { return; }
		Room->PurgeGas();
		Room->AddGas(Room->GetRoomVolume() * Concentration);
	}

	void Look(const FVector& From, const FVector& At)
	{
		APawn* Pawn = Player()->GetPawn();
		Pawn->TeleportTo(From - FVector(0.f, 0.f, 65.f), FRotator::ZeroRotator, false, true);
		Player()->SetControlRotation((At - From).Rotation());
	}

	void LookInside()
	{
		Look(Hole.ImpactPoint + Hole.ImpactNormal.GetSafeNormal2D() * 60.f - FVector(0.f, 0.f, 90.f) + (Eye - Target).GetSafeNormal2D() * 110.f, Target);
	}

	/** Same search as in GasPipeTests: a free hole in the light that the player can stand 380 cm beside. */
	bool FindView(UWorld* World)
	{
		for (TActorIterator<AGasPipe> It(World); It; ++It)
		{
			const UStaticMeshComponent* Mesh = It->FindComponentByClass<UStaticMeshComponent>();
			if (!Mesh || !Mesh->GetStaticMesh()) { continue; }
			const FVector Center = Mesh->Bounds.Origin;
			for (int32 Side = 0; Side < 12; ++Side)
			{
				const FVector Out = FRotator(-25.f, Side * 30.f, 0.f).Vector();
				const FCollisionQueryParams Params(NAME_None, true);
				FHitResult Block;
				if (!World->LineTraceSingleByChannel(Hole, Center + Out * 200.f, Center, ECC_Visibility, Params) || Hole.GetActor() != *It || Hole.bStartPenetrating) { continue; }
				if (World->LineTraceSingleByChannel(Block, Hole.ImpactPoint + Hole.ImpactNormal * 5.f, Hole.ImpactPoint + Hole.ImpactNormal * 200.f, ECC_Visibility, Params)) { continue; }
				const FVector Across = FVector::CrossProduct(Hole.ImpactNormal, FVector::UpVector).GetSafeNormal();
				for (const float Sign : { 1.f, -1.f })
				{
					Target = Hole.ImpactPoint + Hole.ImpactNormal * 90.f - FVector(0.f, 0.f, 40.f);
					Eye = Target + (Across * Sign + Hole.ImpactNormal * 0.35f).GetSafeNormal2D() * 380.f;
					if (!World->LineTraceSingleByChannel(Block, Eye, Eye - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params)) { continue; }
					Eye.Z = Block.ImpactPoint.Z + 165.f;
					if (Across.IsNearlyZero() || World->OverlapBlockingTestByChannel(Eye - FVector(0.f, 0.f, 60.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeCapsule(35.f, 90.f))
						|| World->LineTraceSingleByChannel(Block, Eye, Hole.ImpactPoint + Hole.ImpactNormal * 5.f, ECC_Visibility, Params)
						|| World->LineTraceSingleByChannel(Block, Eye, Target, ECC_Visibility, Params)) { continue; }
					Pipe = *It;
					return true;
				}
			}
		}
		return false;
	}

	void Step(TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	/** Particles of GasCloud in all jets of the pipe. */
	int32 Puffs()
	{
		int32 Count = 0;
		for (const UNiagaraComponent* Jet : Jets(Pipe.Get()))
		{
			const FNiagaraSystemInstanceControllerConstPtr Controller = Jet->GetSystemInstanceController();
			const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
			if (!Instance) { continue; }
			for (const FNiagaraEmitterInstanceRef& Emitter : Instance->GetEmitters())
			{
				if (Emitter->GetEmitterHandle().GetName() == TEXT("GasCloud")) { Count += Emitter->GetNumParticles(); }
			}
		}
		return Count;
	}

	/** Changes the scene, waits until it settles and then marks the frames of Measure seconds with the number of the case. */
	void Case(const FString& Label, TFunction<void()> Setup, float Settle, float Measure = 1.5f)
	{
		const int32 Number = ++Next;
		Step(Setup, Settle);
		Step([Number, Label]
		{
			int32 Live = 0;
			for (TActorIterator<AGasPipe> It(Player()->GetWorld()); It; ++It) { Live += Jets(*It).Num(); }
			UE_LOG(LogTemp, Display, TEXT("GasPerf case %d|%s|%d jet components, %d puffs in view"), Number, *Label, Live, Puffs());
			FString Folder;
			if (FParse::Value(FCommandLine::Get(), TEXT("GasPipeShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / FString::Printf(TEXT("perf%02d.png"), Number), false, false); }
		}, 0.25f);
		Step([Number] { Current = Number; }, Measure);
		Step([] { Current = 0; }, 0.05f);
	}

	/** Gives both emitters of the leak an unlit material with half the instructions, or the real ones back. Only in memory. */
	void CheapMaterial(bool bCheap)
	{
		static TMap<UNiagaraSpriteRendererProperties*, TStrongObjectPtr<UMaterialInterface>> Real; // Strong: nothing else keeps them while they are replaced
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/BORANAGA/Effect/Gas/NS_GasJet.NS_GasJet"));
		UMaterialInterface* Cheap = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BORANAGA/Effect/Gas/MI_GasJet.MI_GasJet"));
		if (!System || !Cheap || !Pipe.IsValid()) { return; }
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			for (UNiagaraRendererProperties* Renderer : Handle.GetEmitterData()->GetRenderers())
			{
				UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer);
				if (!Sprite) { continue; }
				if (bCheap) { Real.Add(Sprite, TStrongObjectPtr<UMaterialInterface>(Sprite->Material.Get())); }
				Sprite->Material = bCheap ? Cheap : Real.FindRef(Sprite).Get();
			}
		}
		if (!bCheap) { Real.Reset(); }
		for (UNiagaraComponent* Jet : Jets(Pipe.Get())) { Jet->ReinitializeSystem(); }
	}

	void Reset() { for (UNiagaraComponent* Jet : Jets(Pipe.Get())) { Jet->ReinitializeSystem(); } }

	/** Draws the cloud with another material, or with its own one again if Path is empty. Only in memory. */
	void CloudMaterial(const FString& Path)
	{
		static TStrongObjectPtr<UMaterialInterface> Real; // Strong: nothing else keeps it while it is replaced
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/BORANAGA/Effect/Gas/NS_GasJet.NS_GasJet"));
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			if (Handle.GetName() != TEXT("GasCloud")) { continue; }
			for (UNiagaraRendererProperties* Renderer : Handle.GetEmitterData()->GetRenderers())
			{
				UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer);
				if (!Sprite) { continue; }
				if (!Real.IsValid()) { Real.Reset(Sprite->Material.Get()); }
				UMaterialInterface* Other = Path.IsEmpty() ? Real.Get() : LoadObject<UMaterialInterface>(nullptr, *Path);
				if (Other) { Sprite->Material = Other; }
				if (Path.IsEmpty()) { Real.Reset(); }
				UE_LOG(LogTemp, Display, TEXT("GasPerf cloud material %s"), *GetNameSafe(Sprite->Material));
			}
		}
		Reset();
	}

	/** Puffs closer to the camera than this are not drawn. 0 turns it off. Only in memory. */
	void NearCull(float Distance)
	{
		UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/BORANAGA/Effect/Gas/NS_GasJet.NS_GasJet"));
		for (const FNiagaraEmitterHandle& Handle : System->GetEmitterHandles())
		{
			for (UNiagaraRendererProperties* Renderer : Handle.GetEmitterData()->GetRenderers())
			{
				if (UNiagaraSpriteRendererProperties* Sprite = Cast<UNiagaraSpriteRendererProperties>(Renderer))
				{
					Sprite->bEnableCameraDistanceCulling = Distance > 0.f;
					Sprite->MinCameraDistance = Distance;
				}
			}
		}
		Reset();
	}

	/** Leaks in pipes at least 25 m away, behind walls. Each gets as many of the 5 holes as it allows. */
	void LeakElsewhere(int32 Pipes, bool bPauseUnseen)
	{
		for (TActorIterator<AGasPipe> It(Player()->GetWorld()); It && Others.Num() < Pipes; ++It)
		{
			UStaticMeshComponent* Mesh = It->FindComponentByClass<UStaticMeshComponent>();
			if (*It == Pipe || It->GetHoleCount() > 0 || !Mesh || FVector::Dist(Mesh->Bounds.Origin, Eye) < 2500.f) { continue; }
			const FVector Along = Mesh->Bounds.BoxExtent.X > Mesh->Bounds.BoxExtent.Y ? FVector::ForwardVector : FVector::RightVector;
			for (int32 Index = 0; Index < 5; ++Index)
			{
				FHitResult Hit;
				Hit.Component = Mesh;
				Hit.ImpactNormal = FVector::DownVector;
				Hit.ImpactPoint = Mesh->Bounds.Origin + Along * (Index * 15.f);
				Shoot(*It, Hit);
			}
			Others.Add(*It);
		}
		for (const auto& Other : Others) { if (Other.IsValid()) { Other->SetPauseUnseenLeaks(bPauseUnseen); } }
	}

	struct FMark : FTickableGameObject
	{
		virtual void Tick(float) override { CSV_CUSTOM_STAT(GasPerf, Case, Current, ECsvCustomStatOp::Set); }
		virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(GasPerfMark, STATGROUP_Tickables); }
	};
	TUniquePtr<FMark> Mark;
	const TCHAR* Scale = TEXT("r.SeparateTranslucencyScreenPercentage");

	void Begin(FAutomationTestBase& Test)
	{
		Current = Next = 0;
		Others.Reset();
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() && Player()->GetPawn() && Player()->GetPawn()->HasActorBegunPlay(); },
			[Test = &Test] { Test->AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
		Step([Test = &Test]
		{
			UWorld* World = Player()->GetWorld();
			if (!Test->TestTrue(TEXT("A pipe to look at"), FindView(World))) { return; }
			Room = World->GetSubsystem<UGasSystemSubsystem>()->FindRoomAt(Eye);
			for (TActorIterator<AEnemyBase> It(World); It; ++It) { It->Destroy(); } // They would add noise to the numbers
			Player()->GetPawn()->SetCanBeDamaged(false);
			Set(TEXT("t.MaxFPS"), 0.f);
			Set(TEXT("r.VSync"), 0.f);
			Set(TEXT("r.ScreenPercentage"), 100.f);
			Set(TEXT("r.GPUCsvStatsEnabled"), 1.f);
			Look(Eye, Target);
			Mark = MakeUnique<FMark>();
			FCsvProfiler::Get()->BeginCapture();
			UE_LOG(LogTemp, Display, TEXT("GasPerf room %.0f m3, screen percentage %.0f, effects quality %d"), Room.IsValid() ? Room->GetRoomVolume() : 0.f,
				IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))->GetFloat(), IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"))->GetInt());
		}, 3.f);
	}

	void End()
	{
		Step([] { FCsvProfiler::Get()->EndCapture(); }, 2.f);
		Step([] { Mark.Reset(); }, 0.1f);
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPerfCasesTest, ThrowableTests::FTestBase, "FPS.GasPerf.Cases",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)
bool FGasPerfCasesTest::RunTest(const FString& Parameters)
{
	using namespace GasPerfTests;
	Begin(*this);
	Case(TEXT("no gas"), [] {}, 1.f);
	for (const int32 Count : { 1, 2, 3 }) { Case(FString::Printf(TEXT("%d holes"), Count), [Count] { Holes(Count); }, 5.f); }
	Case(TEXT("3 holes, cloud only"), [] { Show(TEXT("GasJetEmitter"), false); }, 2.f);
	Case(TEXT("3 holes, streaks only"), [] { Show(TEXT("GasJetEmitter"), true); Show(TEXT("GasCloud"), false); }, 4.5f);
	Case(TEXT("3 holes, translucency 50%"), [] { Show(TEXT("GasCloud"), true); Set(Scale, 50.f); }, 5.f);
	Case(TEXT("3 holes, looking away"), [] { Set(Scale, 100.f); Look(Eye, Eye * 2.0 - Target); }, 1.5f);
	Case(TEXT("3 holes, inside the cloud"), [] { LookInside(); }, 1.5f);
	Case(TEXT("3 holes, inside, translucency 50%"), [] { Set(Scale, 50.f); }, 1.f);
	Case(TEXT("3 holes, inside, unlit material"), [] { Set(Scale, 100.f); CheapMaterial(true); }, 5.f);
	Step([]
	{
		CheapMaterial(false);
		Look(Eye, Target);
		if (!Pipe.IsValid()) { return; }
		const double Start = FPlatformTime::Seconds();
		for (int32 Index = 0; Index < 50; ++Index) { Pipe->Simulate(0.2f); }
		UE_LOG(LogTemp, Display, TEXT("GasPerf Simulate with %d holes: %.3f ms"), Pipe->GetHoleCount(), (FPlatformTime::Seconds() - Start) * 20.0);
		Pipe->RestoreDestructibleObject();
		Gas(0.f);
	}, 5.f);
	// Every new hole rebuilds all jets of the pipe while the old steam is still in the air.
	const int32 Quick = ++Next;
	UE_LOG(LogTemp, Display, TEXT("GasPerf case %d|3 quick shots|"), Quick);
	Step([Quick] { Current = Quick; }, 0.1f);
	for (int32 Shot = 1; Shot <= 3; ++Shot)
	{
		Step([Shot]
		{
			const double Start = FPlatformTime::Seconds();
			Holes(Shot);
			UE_LOG(LogTemp, Display, TEXT("GasPerf Simulate none, adding hole %d: %.3f ms"), Shot, (FPlatformTime::Seconds() - Start) * 1000.0);
		}, 0.15f);
	}
	Step([] {}, 0.8f);
	Step([] { Current = 0; }, 0.05f);
	Step([] { if (Pipe.IsValid()) { Pipe->RestoreDestructibleObject(); } }, 5.f);
	for (const int32 Percent : { 5, 17, 100 }) { Case(FString::Printf(TEXT("room fog %d%%"), Percent), [Percent] { Gas(Percent * 0.01f); }, 1.5f); }
	Case(TEXT("room fog 100%, translucency 50%"), [] { Set(Scale, 50.f); }, 1.f);
	Case(TEXT("room fog 100% and 3 holes"), [] { Set(Scale, 100.f); Gas(1.f); Holes(3); }, 5.f);
	Case(TEXT("room fog 100% and 3 holes, translucency 50%"), [] { Set(Scale, 50.f); }, 1.f);
	Step([] { Set(Scale, 100.f); if (Pipe.IsValid()) { Pipe->RestoreDestructibleObject(); } Gas(0.f); }, 5.f);
	Case(TEXT("no gas again"), [] {}, 0.5f);

	// Leaks elsewhere, behind walls and the camera.
	for (const int32 Pipes : { 20, 60 })
	{
		Case(FString::Printf(TEXT("%d other pipes with 5 holes"), Pipes), [Pipes] { LeakElsewhere(Pipes, false); }, 5.f);
	}
	auto ForOthers = [](TFunction<void(UNiagaraComponent*)> Do) { for (const auto& Other : Others) { for (UNiagaraComponent* Jet : Jets(Other.Get())) { Do(Jet); } } };
	Case(TEXT("60 other pipes, jets paused"), [ForOthers] { ForOthers([](UNiagaraComponent* Jet) { Jet->SetPaused(true); }); }, 1.f);
	Case(TEXT("60 other pipes, jets stopped"), [ForOthers] { ForOthers([](UNiagaraComponent* Jet) { Jet->DeactivateImmediate(); }); }, 1.f);
	Step([]
	{
		const double Start = FPlatformTime::Seconds();
		for (const auto& Other : Others) { if (Other.IsValid()) { Other->Simulate(0.2f); } }
		UE_LOG(LogTemp, Display, TEXT("GasPerf Simulate of %d pipes: %.3f ms"), Others.Num(), (FPlatformTime::Seconds() - Start) * 1000.0);
	}, 0.1f);
	End();
	return true;
}

/** Shared clouds (AGasPipe::bShareCloud) against a full cloud for every hole. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPerfSharingTest, ThrowableTests::FTestBase, "FPS.GasPerf.Sharing",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)
bool FGasPerfSharingTest::RunTest(const FString& Parameters)
{
	using namespace GasPerfTests;
	Begin(*this);
	Case(TEXT("no gas"), [] {}, 1.f);
	Step([]
	{
		// The placed pipes allow 3 or 4 holes, BP_GasPipe 10.
		if (Pipe.IsValid()) { FindFProperty<FIntProperty>(AGasPipe::StaticClass(), TEXT("MaxHoles"))->SetPropertyValue_InContainer(Pipe.Get(), 10); }
	}, 0.1f);
	for (const int32 Count : { 1, 3, 8 })
	{
		for (const bool bInside : { false, true })
		{
			if (Count == 1 && bInside) { continue; }
			// A single hole is the same either way: the three numbers show how far equal scenes differ.
			TArray<bool> Order = { false, true };
			if (Count == 1) { Order.Add(false); }
			for (const bool bShare : Order)
			{
				Case(FString::Printf(TEXT("%d holes %s, sharing %s"), Count, bInside ? TEXT("inside") : TEXT("outside"), bShare ? TEXT("on") : TEXT("off")), [Count, bInside, bShare]
				{
					if (bInside) { LookInside(); } else { Look(Eye, Target); }
					if (Pipe.IsValid()) { Pipe->SetShareCloud(bShare); }
					Holes(Count);
				}, 5.f);
			}
		}
	}
	Case(TEXT("8 holes inside, sharing on, translucency 50%"), [] { Set(Scale, 50.f); }, 1.f);
	Step([] { Set(Scale, 100.f); }, 0.1f);
	End();
	return true;
}

/** Leaks out of sight with AGasPipe::bPauseUnseenLeaks off and on. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPerfUnseenTest, ThrowableTests::FTestBase, "FPS.GasPerf.Unseen",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)
bool FGasPerfUnseenTest::RunTest(const FString& Parameters)
{
	using namespace GasPerfTests;
	Begin(*this);
	Case(TEXT("no gas"), [] {}, 1.f);
	// In view nothing pauses, but the option also keeps the steam out of ray tracing.
	for (const int32 Run : { 0, 1, 2, 3 })
	{
		const bool bPause = Run % 2 == 1;
		Case(FString::Printf(TEXT("3 holes in view, pause %s%s"), bPause ? TEXT("on") : TEXT("off"), Run > 1 ? TEXT(" again") : TEXT("")),
			[bPause] { if (Pipe.IsValid()) { Pipe->SetPauseUnseenLeaks(bPause); } Holes(3); }, 6.f, 2.5f);
	}
	Step([] { if (Pipe.IsValid()) { Pipe->RestoreDestructibleObject(); } Gas(0.f); }, 5.f);
	for (const int32 Pipes : { 1, 20, 60 })
	{
		// Off twice: the difference between the two shows how far equal scenes differ.
		for (const int32 Run : { 0, 1, 2 })
		{
			const bool bPause = Run == 1;
			Case(FString::Printf(TEXT("%d pipes, pause %s%s"), Pipes, bPause ? TEXT("on") : TEXT("off"), Run == 2 ? TEXT(" again") : TEXT("")),
				[Pipes, bPause] { LeakElsewhere(Pipes, bPause); }, Run == 0 ? 6.f : 2.f, 2.5f);
			Step([]
			{
				int32 Paused = 0, All = 0;
				for (const auto& Other : Others) { for (const UNiagaraComponent* Jet : Jets(Other.Get())) { ++All; Paused += Jet->IsPaused(); } }
				UE_LOG(LogTemp, Display, TEXT("GasPerf room, %d of %d jets paused"), Paused, All);
				const double Start = FPlatformTime::Seconds();
				for (int32 Index = 0; Index < 100; ++Index) { for (const auto& Other : Others) { if (Other.IsValid()) { Other->UpdateUnseenLeaks(); } } }
				UE_LOG(LogTemp, Display, TEXT("GasPerf Simulate none, looking for unseen leaks: %.4f ms"), (FPlatformTime::Seconds() - Start) * 10.0);
				const double Simulated = FPlatformTime::Seconds();
				for (const auto& Other : Others) { if (Other.IsValid()) { Other->Simulate(0.2f); } }
				UE_LOG(LogTemp, Display, TEXT("GasPerf Simulate of %d pipes: %.3f ms"), Others.Num(), (FPlatformTime::Seconds() - Simulated) * 1000.0);
			}, 0.1f);
		}
	}
	End();
	return true;
}

/** What the changes proposed in the document would save, seen from inside the cloud and from 380 cm. */
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasPerfCandidatesTest, ThrowableTests::FTestBase, "FPS.GasPerf.Candidates",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::PerfFilter)
bool FGasPerfCandidatesTest::RunTest(const FString& Parameters)
{
	using namespace GasPerfTests;
	Begin(*this);
	Step([] { Holes(3); }, 4.f);
	for (const bool bInside : { true, false })
	{
		const FString View = bInside ? TEXT("inside: ") : TEXT("outside: ");
		Step([bInside] { if (bInside) { LookInside(); } else { Look(Eye, Target); } }, 1.f);
		Case(View + TEXT("now"), [] { Reset(); }, 5.f);
		Case(View + TEXT("near cull 100 cm"), [] { NearCull(100.f); }, 5.f);
		Case(View + TEXT("near cull 150 cm"), [] { NearCull(150.f); }, 5.f);
		Step([] { NearCull(0.f); }, 0.1f);
		// -GasPerfMaterials=/Game/A.A+/Game/B.B compares other materials of the cloud.
		FString List;
		FParse::Value(FCommandLine::Get(), TEXT("GasPerfMaterials="), List);
		TArray<FString> Paths;
		List.ParseIntoArray(Paths, TEXT("+"));
		for (const FString& Path : Paths)
		{
			Case(View + FPaths::GetBaseFilename(Path), [Path] { CloudMaterial(Path); }, 6.f);
			Case(View + FPaths::GetBaseFilename(Path) + TEXT(", translucency 50%"), [] { Set(Scale, 50.f); }, 1.f);
			Step([] { Set(Scale, 100.f); CloudMaterial(FString()); }, 0.1f);
		}
	}
	End();
	return true;
}

#endif
