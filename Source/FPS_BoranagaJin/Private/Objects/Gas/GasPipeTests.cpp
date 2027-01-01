// FPS.GasPipe.*: temporary world.
// FPS.GasPipeRuntime.*: needs a real viewport. Run with -game on a map that has a player and gas pipes:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5_2F -game -ExecCmds="Automation RunTests FPS.GasPipeRuntime; Quit" [-GasPipeShots=<folder>]

#include "../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Characters/DamageParams.h"
#include "Engine/GameViewportClient.h"
#include "Misc/CommandLine.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Objects/Gas/GasPipe.h"
#include "RHI.h"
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

	float Reach(const UNiagaraComponent* Jet)
	{
		bool bValid = false;
		return Jet->GetVariableFloat(TEXT("User.JetLength"), bValid);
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

#endif
