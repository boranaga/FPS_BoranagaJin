// FPS.GasMask.*: temporary world.
// FPS.GasMaskRuntime.*: needs a real viewport. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5 -game -ExecCmds="Automation RunTests FPS.GasMaskRuntime; Quit" [-GasMaskShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "Items/GasMaskCameraModifier.h"
#include "Items/GasMaskItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace GasMaskTests
{
	// Game code logs errors in its normal flow, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	bool Store(ACharacterPlayer* Player)
	{
		AItemPickUp* PickUp = Player->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C")),
			Player->GetActorLocation(), FRotator::ZeroRotator, true);
		return PickUp && Player->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored;
	}

	AGasMaskItem* Worn(const ACharacterPlayer* Player)
	{
		return Player ? Cast<AGasMaskItem>(Player->GetInventorySystemComponent()->GetEquippedHeadgear()) : nullptr;
	}

	UGasMaskCameraModifier* FindView(const APlayerController* Controller)
	{
		return Cast<UGasMaskCameraModifier>(Controller->PlayerCameraManager->FindCameraModifierByClass(UGasMaskCameraModifier::StaticClass()));
	}

	/** A possessed player who wears a gas mask. */
	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		AGasMaskItem* Item = nullptr;
		UGasMaskCameraModifier* View = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
			Controller = World->SpawnActor<APlayerController>();
			if (!Player || !Controller) return;
			Controller->SetAsLocalPlayerController();
			Controller->Possess(Player);
			Store(Player);
			Tick(1.f);
			Item = Worn(Player);
			View = FindView(Controller);
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 0.05f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		}

		/** One drawn frame. The temporary world has no viewport that would ask for it. */
		void Draw(float DeltaTime = 0.02f) const
		{
			FPostProcessSettings Post;
			float Weight = 0.f;
			View->ModifyPostProcess(DeltaTime, Weight, Post);
		}
	};
}

#define GAS_MASK_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, GasMaskTests::FTestBase, "FPS.GasMask." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
#define GAS_MASK_SCOPE() GasMaskTests::FScope Scope; \
	if (!TestNotNull(TEXT("Mask worn after the pickup"), Scope.Item) || !TestNotNull(TEXT("View"), Scope.View)) return false; \
	UGasMaskCameraModifier* View = Scope.View

GAS_MASK_TEST(FGasMaskFogTest, "FogAmount")
bool FGasMaskFogTest::RunTest(const FString& Parameters)
{
	const FGasMaskViewSettings Settings;
	for (const float Load : { 0.f, 0.5f, 1.f })
	{
		for (const bool bDepleted : { false, true })
		{
			FGasMaskFog Last = Settings.GetFog(Load, 0.f, bDepleted);
			for (float Exhale = 0.1f; Exhale <= 1.f; Exhale += 0.1f)
			{
				const FGasMaskFog Fog = Settings.GetFog(Load, Exhale, bDepleted);
				TestTrue(TEXT("Grows with the exhale"), Fog.Reach > Last.Reach && Fog.Opacity >= Last.Opacity && Fog.Opacity <= 1.f);
				Last = Fog;
			}
		}
		TestTrue(TEXT("A used up filter leaves more fog after the inhale"), Settings.GetFog(Load, 0.f, true).Reach > 2.f * Settings.GetFog(Load, 0.f, false).Reach);
		TestTrue(TEXT("A used up filter: more fog"), Settings.GetFog(Load, 1.f, true).Reach > Settings.GetFog(Load, 1.f, false).Reach);
	}
	TestTrue(TEXT("Some fog at rest"), Settings.GetFog(0.f, 1.f, false).Opacity > 0.2f);
	TestTrue(TEXT("More fog out of breath"), Settings.GetFog(1.f, 1.f, false).Reach > 1.5f * Settings.GetFog(0.f, 1.f, false).Reach);
	return true;
}

GAS_MASK_TEST(FGasMaskSyncTest, "FogFollowsBreath")
bool FGasMaskSyncTest::RunTest(const FString& Parameters)
{
	GAS_MASK_SCOPE();
	const UPlayerBreathingComponent* Breathing = Scope.Player->GetBreathingComponent();
	int32 Exhales = 0;
	int32 Wrong = 0;
	int32 Checked = 0;
	bool bWasExhaling = false;
	float Last = 0.f;
	float Smallest = 1.f;
	float Largest = 0.f;
	for (int32 Frame = 0; Frame < 400; ++Frame)
	{
		Scope.Tick(0.05f);
		Scope.Draw(0.05f);
		const FPlayerBreathState& Breath = Breathing->GetBreathState();
		const bool bExhaling = Breath.Phase >= Breath.InhaleRatio;
		if (bExhaling && !bWasExhaling) ++Exhales;
		bWasExhaling = bExhaling;
		const float Reach = View->GetFog().Reach;
		// The smoothing is a few frames late, so the moments around each turn do not count.
		const float Part = bExhaling ? (Breath.Phase - Breath.InhaleRatio) / (1.f - Breath.InhaleRatio) : Breath.Phase / Breath.InhaleRatio;
		if (Frame > 10 && Part > 0.3f && Part < 0.95f)
		{
			++Checked;
			if (bExhaling ? Reach <= Last : Reach >= Last) ++Wrong;
		}
		if (Frame > 100)
		{
			Smallest = FMath::Min(Smallest, Reach);
			Largest = FMath::Max(Largest, Reach);
		}
		Last = Reach;
	}
	TestTrue(FString::Printf(TEXT("Several breaths (%d)"), Exhales), Exhales >= 3);
	TestTrue(TEXT("Enough moments"), Checked > 100);
	TestEqual(TEXT("Grows in every exhale and shrinks in every inhale"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("Clear difference (%.3f to %.3f)"), Smallest, Largest), Largest > 3.f * Smallest);
	return true;
}

GAS_MASK_TEST(FGasMaskLifeTest, "ViewFollowsMask")
bool FGasMaskLifeTest::RunTest(const FString& Parameters)
{
	GAS_MASK_SCOPE();
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	Scope.Draw();
	TestTrue(TEXT("On after the pickup"), View->IsOn());
	TestTrue(TEXT("Taken off"), Inventory->TryUnequipHeadgearToItemInventory());
	Scope.Tick(0.1f);
	Scope.Draw();
	TestFalse(TEXT("Off after taking it off"), View->IsOn());
	TestTrue(TEXT("Put on"), Inventory->TryEquipHeadgearFromItemInventory(0));
	Scope.Tick(0.1f);
	Scope.Draw();
	TestTrue(TEXT("On again"), View->IsOn());

	Scope.Controller->UnPossess();
	Scope.Draw();
	TestFalse(TEXT("Off without the player"), View->IsOn());
	Scope.Controller->Possess(Scope.Player);
	Scope.Tick(0.1f);
	Scope.Draw();
	TestTrue(TEXT("On after the player is possessed again"), View->IsOn());

	TestTrue(TEXT("Dropped"), Inventory->TryDropEquippedHeadgear());
	Scope.Tick(0.1f);
	Scope.Draw();
	TestFalse(TEXT("Off after the drop"), View->IsOn());

	GasMaskTests::FScope Other;
	if (!TestNotNull(TEXT("Second mask"), Other.Item) || !TestNotNull(TEXT("Second view"), Other.View)) return false;
	Other.Item->Destroy();
	Other.Draw();
	TestFalse(TEXT("Off after it is destroyed"), Other.View->IsOn());
	return true;
}

GAS_MASK_TEST(FGasMaskOptionTest, "Options")
bool FGasMaskOptionTest::RunTest(const FString& Parameters)
{
	GAS_MASK_SCOPE();
	const FGasMaskViewSettings& Settings = Scope.Item->GetViewSettings();
	TestNotNull(TEXT("Material in the Blueprint"), Settings.Material.Get());
	TestTrue(TEXT("Panoramic by default"), Settings.FrameShape == EGasMaskFrameShape::Panoramic);
	Scope.Tick(1.f);
	FMinimalViewInfo Info;
	View->ModifyCamera(1.f, Info); // Fades in.
	Scope.Draw();
	TestTrue(TEXT("Draws the shape of the item"), View->GetCurrentShape() == Settings.FrameShape);

	IConsoleVariable* Shape = IConsoleManager::Get().FindConsoleVariable(TEXT("fps.GasMask.Shape"));
	if (!TestNotNull(TEXT("Console variable"), Shape)) return false;
	for (int32 Index = 0; Index <= static_cast<int32>(EGasMaskFrameShape::Goggles); ++Index)
	{
		const EGasMaskFrameShape Wanted = static_cast<EGasMaskFrameShape>(Index);
		TestEqual(TEXT("Every shape but NoFrame has a size"), Settings.Frames.Contains(Wanted), Wanted != EGasMaskFrameShape::NoFrame);
		Shape->Set(Index);
		Scope.Draw();
		TestTrue(TEXT("Shape changes while it is worn"), View->GetCurrentShape() == Wanted);
	}
	Shape->Set(-1);

	// The fog stays on the glass of a used up mask, and clears when the breath stops.
	Scope.Item->ConsumeGasProtection(10000.f);
	TestTrue(TEXT("Used up"), Scope.Item->IsDepleted());
	float Smallest = 1.f;
	for (int32 Frame = 0; Frame < 200; ++Frame)
	{
		Scope.Tick(0.05f);
		Scope.Draw(0.05f);
		if (Frame > 40) Smallest = FMath::Min(Smallest, View->GetFog().Reach);
	}
	TestTrue(TEXT("Does not clear with a used up filter"), Smallest > 1.5f * Settings.GetFog(0.f, 0.f, false).Reach);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

namespace GasMaskTests
{
	APlayerController* LocalController()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if (Context.WorldType == EWorldType::Game && Context.GameViewport && Context.World()) return Context.World()->GetFirstPlayerController();
		return nullptr;
	}

	ACharacterPlayer* LocalPlayer() { return LocalController() ? Cast<ACharacterPlayer>(LocalController()->GetPawn()) : nullptr; }

	void Shot(const FString& Name)
	{
		FString Folder;
		const UGasMaskCameraModifier* View = FindView(LocalController());
		if (View) UE_LOG(LogTemp, Display, TEXT("GasMask shot %s: reach %.3f opacity %.3f"), *Name, View->GetFog().Reach, View->GetFog().Opacity);
		if (FParse::Value(FCommandLine::Get(), TEXT("GasMaskShots="), Folder)) FScreenshotRequest::RequestScreenshot(Folder / Name, true, false);
	}

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	/** A picture just before the end of the next inhale or exhale. */
	void ShotAtTurn(FAutomationTestBase* Test, const FString& Name, bool bAfterExhale)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Name, bAfterExhale]
		{
			const FPlayerBreathState& Breath = LocalPlayer()->GetBreathingComponent()->GetBreathState();
			const float End = bAfterExhale ? 1.f : Breath.InhaleRatio;
			if (Breath.Phase < End - 0.06f || Breath.Phase >= End) return false;
			Shot(Name);
			return true;
		}, [Test, Name] { Test->AddError(Name + TEXT(": no breath")); return true; }, 12.f));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(0.3f));
	}

	/** Out of breath. It wears off within seconds. */
	void Exhaust()
	{
		Step([] { const_cast<FPlayerBreathState&>(LocalPlayer()->GetBreathingComponent()->GetBreathState()).Exertion = 1.f; }, 0.f);
	}

	void SetShape(int32 Shape) { IConsoleManager::Get().FindConsoleVariable(TEXT("fps.GasMask.Shape"))->Set(Shape); }
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasMaskLookTest, GasMaskTests::FTestBase, "FPS.GasMaskRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasMaskLookTest::RunTest(const FString& Parameters)
{
	using namespace GasMaskTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalPlayer() != nullptr && LocalPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([] { Shot(TEXT("00_no_mask.png")); });
	Step([this] { TestTrue(TEXT("Stored"), Store(LocalPlayer())); }, 2.f);
	Step([this] { TestTrue(TEXT("View on"), FindView(LocalController()) && FindView(LocalController())->IsOn()); }, 0.f);
	ShotAtTurn(this, TEXT("01_calm_in.png"), false);
	ShotAtTurn(this, TEXT("02_calm_out.png"), true);
	Exhaust();
	ShotAtTurn(this, TEXT("03_heavy_out.png"), true);
	ShotAtTurn(this, TEXT("04_heavy_in.png"), false);
	const TCHAR* Names[] = { TEXT("05_no_frame.png"), TEXT("06_thin.png"), TEXT("07_panoramic.png"), TEXT("08_twin.png"), TEXT("09_goggles.png") };
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Names); ++Index)
	{
		Step([Index] { SetShape(Index); }, 0.f);
		Exhaust();
		ShotAtTurn(this, Names[Index], true);
	}
	Step([this]
	{
		SetShape(-1);
		Worn(LocalPlayer())->ConsumeGasProtection(10000.f);
		TestTrue(TEXT("Used up"), Worn(LocalPlayer())->IsDepleted());
	}, 1.f);
	Exhaust();
	ShotAtTurn(this, TEXT("10_depleted_out.png"), true);
	ShotAtTurn(this, TEXT("11_depleted_in.png"), false);
	// White screen of a flashbang: neither frame nor fog may show.
	Step([] { LocalController()->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::White, false); });
	Step([] { Shot(TEXT("12_white.png")); });
	Step([] { LocalController()->PlayerCameraManager->StopCameraFade(); }, 0.f);
	return true;
}

#endif
