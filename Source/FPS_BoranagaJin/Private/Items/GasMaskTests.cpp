// FPS.GasMask.*: temporary world.
// FPS.GasMaskRuntime.*: needs a real viewport. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5 -game -ExecCmds="Automation RunTests FPS.GasMaskRuntime; Quit" [-GasMaskShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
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

GAS_MASK_TEST(FGasMaskMotionTest, "MovesWithCamera")
bool FGasMaskMotionTest::RunTest(const FString& Parameters)
{
	GAS_MASK_SCOPE();
	UCameraComponent* Camera = Scope.Player->GetCameraComponent();
	const auto Frame = [&](const FVector& Offset, const FRotator& Rotation, float DeltaTime = 0.02f)
	{
		FMinimalViewInfo Info;
		Info.Location = Camera->GetComponentLocation() + Scope.Controller->GetControlRotation().RotateVector(Offset);
		Info.Rotation = (Scope.Controller->GetControlRotation().Quaternion() * Rotation.Quaternion()).Rotator();
		const FMinimalViewInfo Before = Info;
		View->ModifyCamera(DeltaTime, Info);
		TestTrue(TEXT("The view itself stays"), Info.Location.Equals(Before.Location) && Info.Rotation.Equals(Before.Rotation));
		return View->GetMotion();
	};
	const auto Rest = [&] { for (int32 Index = 0; Index < 250; ++Index) Frame(FVector::ZeroVector, FRotator::ZeroRotator); return View->GetMotion(); };
	const auto IsStill = [](const FGasMaskMotion& Motion) { return Motion.Move.Size() < 0.0005f && FMath::Abs(Motion.Tilt) < 0.01f; };
	TestTrue(TEXT("Still at rest"), IsStill(Rest()));

	// The same frame and the same direction as the camera.
	TestTrue(TEXT("Camera down: frame down"), Frame(FVector(0, 0, -1), FRotator::ZeroRotator).Move.Y > 0.004f);
	Rest();
	TestTrue(TEXT("Nod down: frame down"), Frame(FVector::ZeroVector, FRotator(-0.5, 0, 0)).Move.Y > 0.005f);
	Rest();
	TestTrue(TEXT("Camera right: frame right"), Frame(FVector(0, 1, 0), FRotator(0, 0.3, 0)).Move.X > 0.006f);
	Rest();
	TestTrue(TEXT("Roll: frame tilts"), Frame(FVector::ZeroVector, FRotator(0, 0, 0.8)).Tilt > 0.5f);
	TestTrue(TEXT("Lean: limited"), FMath::IsNearlyEqual(Frame(FVector::ZeroVector, FRotator(0, 0, -15)).Tilt, -2.f, 0.01f));
	Rest();
	TestTrue(TEXT("Hard hit: limited"), Frame(FVector(0, 0, -15), FRotator(-10, 0, 0)).Move.Size() <= 0.0251f);
	TestTrue(TEXT("Comes back"), IsStill(Rest()));

	// Mouse and recoil.
	Scope.Controller->SetControlRotation(FRotator(0, 170, 0));
	Rest();
	float Largest = 0.f;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Scope.Controller->SetControlRotation(FRotator(0, 170 + 3 * Index, 0)); // Over the 180 degree seam.
		Largest = FMath::Max(Largest, Frame(FVector::ZeroVector, FRotator::ZeroRotator).Move.X);
	}
	TestTrue(FString::Printf(TEXT("Turn right: frame right (%.4f)"), Largest), Largest > 0.008f && Largest < 0.02f);
	TestTrue(TEXT("Comes back after the turn"), IsStill(Rest()));
	Scope.Controller->SetControlRotation(Scope.Controller->GetControlRotation() + FRotator(1, 0, 0));
	float Highest = 0.f;
	for (int32 Index = 0; Index < 10; ++Index) Highest = FMath::Min(Highest, Frame(FVector::ZeroVector, FRotator::ZeroRotator).Move.Y);
	TestTrue(FString::Printf(TEXT("Recoil: frame up (%.4f)"), Highest), Highest < -0.001f);
	Rest();

	// A monitor takes over the view.
	for (int32 Index = 0; Index < 100; ++Index) Frame(FVector(100, 0, 0), FRotator(0, 0, 10));
	TestTrue(TEXT("Still while something else holds the view"), IsStill(View->GetMotion()));
	return true;
}

GAS_MASK_TEST(FGasMaskMotionOptionTest, "MovementOptions")
bool FGasMaskMotionOptionTest::RunTest(const FString& Parameters)
{
	FGasMaskViewSettings Settings;
	const FVector2f Body(0.01f, 0.f);
	const FVector2f Look(0.f, 0.01f);
	TestTrue(TEXT("Both by default"), Settings.GetMotion(Body, Look, 1.f).Move.GetMin() > 0.005f);
	Settings.Movement.LookStrength = 0.f;
	TestEqual(TEXT("No look"), Settings.GetMotion(Body, Look, 1.f).Move.Y, 0.f);
	Settings.Movement.MoveStrength = Settings.Movement.TiltStrength = 0.f;
	TestTrue(TEXT("None"), Settings.GetMotion(Body, Look, 1.f).Move.IsZero() && Settings.GetMotion(Body, Look, 1.f).Tilt == 0.f);
	Settings.Movement = FGasMaskMoveSettings();
	Settings.Movement.MaxMove = Settings.Movement.MaxTilt = 0.f;
	TestTrue(TEXT("Largest shift 0 = none"), Settings.GetMotion(Body, Look, 1.f).Move.IsZero() && Settings.GetMotion(Body, Look, 1.f).Tilt == 0.f);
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

namespace GasMaskTests
{
	void Key(const FKey& Which, bool bDown) { LocalController()->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); }

	/** Compares the frame with the real steps of the camera for a while. */
	struct FMotionRecord
	{
		int32 Frames = 0;
		double SumCamera = 0, SumFrame = 0, SumBoth = 0, SumCamera2 = 0, SumFrame2 = 0;
		float Lowest = 1.f, Highest = -1.f, Left = 1.f, Right = -1.f, Tilt = 0.f, Speed = 0.f;

		void Add()
		{
			ACharacterPlayer* Player = LocalPlayer();
			const FGasMaskMotion& Motion = FindView(LocalController())->GetMotion();
			const FTransform& Bob = Player->GetPlayerCameraComponent()->GetLocomotionBobOffset();
			const double Camera = -Bob.Rotator().Pitch * 0.015 - Bob.GetLocation().Z * 0.006;
			++Frames;
			SumCamera += Camera; SumFrame += Motion.Move.Y; SumBoth += Camera * Motion.Move.Y; SumCamera2 += Camera * Camera; SumFrame2 += Motion.Move.Y * Motion.Move.Y;
			Lowest = FMath::Min(Lowest, Motion.Move.Y); Highest = FMath::Max(Highest, Motion.Move.Y);
			Left = FMath::Min(Left, Motion.Move.X); Right = FMath::Max(Right, Motion.Move.X);
			Tilt = FMath::Max(Tilt, FMath::Abs(Motion.Tilt));
			Speed = FMath::Max(Speed, static_cast<float>(Player->GetPlayerMovementComponent()->GetActualVelocity().Size2D()));
		}
		double Match() const
		{
			const double Spread = FMath::Sqrt((Frames * SumCamera2 - SumCamera * SumCamera) * (Frames * SumFrame2 - SumFrame * SumFrame));
			return Spread > 0 ? (Frames * SumBoth - SumCamera * SumFrame) / Spread : 0;
		}
		FString ToString(const TCHAR* Name) const
		{
			return FString::Printf(TEXT("GasMask motion %s: frames %d speed %.0f match %.3f vertical %.4f..%.4f sideways %.4f..%.4f tilt %.2f"),
				Name, Frames, Speed, Match(), Lowest, Highest, Left, Right, Tilt);
		}
	};

	/** Records for some seconds. Turn = degrees per second of the view. */
	void Record(const TCHAR* Name, float Seconds, TFunction<void(const FMotionRecord&)> Check, float Turn = 0.f)
	{
		TSharedRef<FMotionRecord> Data = MakeShared<FMotionRecord>();
		TSharedRef<double> Start = MakeShared<double>(0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]
		{
			const double Now = LocalPlayer()->GetWorld()->GetTimeSeconds();
			if (*Start == 0) *Start = Now;
			if (Turn != 0.f) LocalController()->SetControlRotation(LocalController()->GetControlRotation() + FRotator(0, Turn * LocalPlayer()->GetWorld()->GetDeltaSeconds(), 0));
			Data->Add();
			if (Now - *Start < Seconds) return false;
			UE_LOG(LogTemp, Display, TEXT("%s"), *Data->ToString(Name));
			if (Check) Check(*Data);
			return true;
		}));
	}

	void ShotWhen(const FString& Name, TFunction<bool(const FGasMaskMotion&)> When)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=] { if (!When(FindView(LocalController())->GetMotion())) return false; Shot(Name); return true; },
			[Name] { UE_LOG(LogTemp, Display, TEXT("GasMask shot %s: moment not reached"), *Name); return true; }, 3.f));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(0.2f));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasMaskMoveTest, GasMaskTests::FTestBase, "FPS.GasMaskRuntime.Move",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasMaskMoveTest::RunTest(const FString& Parameters)
{
	using namespace GasMaskTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalPlayer() != nullptr && LocalPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this] { TestTrue(TEXT("Stored"), Store(LocalPlayer())); }, 2.f);
	Record(TEXT("rest"), 1.f, [this](const FMotionRecord& Data) { TestTrue(TEXT("Nearly still at rest"), Data.Highest - Data.Lowest < 0.004f); });
	Step([] { Shot(TEXT("m0_rest.png")); });
	const auto Steps = [this](const FMotionRecord& Data)
	{
		TestTrue(TEXT("Moved"), Data.Speed > 50.f);
		TestTrue(TEXT("Follows the steps of the camera"), Data.Match() > 0.9 && Data.Highest - Data.Lowest > 0.004f);
	};
	Step([] { Key(EKeys::W, true); }, 0.7f);
	Record(TEXT("walk"), 1.5f, Steps);
	Step([] { Key(EKeys::W, false); Key(EKeys::S, true); }, 0.7f);
	Record(TEXT("walk back"), 1.5f, Steps);
	Step([] { Key(EKeys::S, false); LocalController()->SetControlRotation(LocalController()->GetControlRotation() + FRotator(0, 180, 0)); Key(EKeys::W, true); Key(EKeys::LeftShift, true); }, 0.6f);
	ShotWhen(TEXT("m1_sprint_down.png"), [](const FGasMaskMotion& Motion) { return Motion.Move.Y > 0.008f; });
	ShotWhen(TEXT("m2_sprint_up.png"), [](const FGasMaskMotion& Motion) { return Motion.Move.Y < -0.008f; });
	Record(TEXT("sprint"), 1.f, Steps);
	Step([] { Key(EKeys::LeftShift, false); Key(EKeys::W, false); }, 1.5f);
	Record(TEXT("turn right 180 deg/s"), 1.f, [this](const FMotionRecord& Data) { TestTrue(TEXT("Turn moves the frame"), Data.Right > 0.008f && Data.Right <= 0.0251f); }, 180.f);
	Step([] {}, 0.8f);
	for (const FKey& Lean : { EKeys::Q, EKeys::E })
	{
		Step([Lean] { Key(Lean, true); }, 0.6f);
		Record(Lean == EKeys::Q ? TEXT("lean left") : TEXT("lean right"), 0.2f, [this, Lean](const FMotionRecord& Data)
		{
			TestTrue(TEXT("Leaning moves and tilts the frame to that side"), Data.Tilt > 1.f && (Lean == EKeys::Q ? Data.Left < -0.01f : Data.Right > 0.01f));
		});
		Step([Lean] { Shot(TEXT("m3_") + Lean.ToString() + TEXT(".png")); });
		if (Lean == EKeys::E)
			for (int32 Shape : { 1, 3, 4, 0 })
			{
				Step([Shape] { SetShape(Shape); });
				Step([Shape] { Shot(FString::Printf(TEXT("m4_lean_shape%d.png"), Shape)); });
			}
		Step([Lean] { SetShape(-1); Key(Lean, false); }, 0.8f);
	}
	return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FGasMaskMomentTest, GasMaskTests::FTestBase, "FPS.GasMaskRuntime.Moments",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGasMaskMomentTest::RunTest(const FString& Parameters)
{
	using namespace GasMaskTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return LocalPlayer() != nullptr && LocalPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this] { TestTrue(TEXT("Stored"), Store(LocalPlayer())); }, 2.f);
	const auto Moment = [this](const TCHAR* Name, TFunction<void()> Action, bool bMustMove)
	{
		Step(Action, 0.f);
		Record(Name, 1.2f, [this, Name, bMustMove](const FMotionRecord& Data)
		{
			const float Range = FMath::Max3(Data.Highest - Data.Lowest, Data.Right - Data.Left, FMath::DegreesToRadians(Data.Tilt));
			if (bMustMove) TestTrue(FString(Name) + TEXT(" moves the frame"), Range > 0.003f);
			TestTrue(FString(Name) + TEXT(": limited"), FMath::Max3(Data.Highest, Data.Right, -FMath::Min(Data.Lowest, Data.Left)) <= 0.0251f);
		});
		Step([] {}, 1.f);
	};
	const auto Camera = [] { return LocalPlayer()->GetPlayerCameraComponent(); };
	const auto Body = [] { return LocalPlayer()->GetPlayerMovementComponent(); };
	Moment(TEXT("jump"), [] { LocalController()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::SpaceBar, IE_Pressed, 1.f)); }, false);
	Step([] { Key(EKeys::SpaceBar, false); }, 0.f);
	Moment(TEXT("light landing"), [Body] { Body()->OnLandDelegate.Broadcast(-1000.f); }, false); // This shake is almost nothing.
	Moment(TEXT("strong landing"), [Body] { Body()->OnLandDelegate.Broadcast(-3000.f); }, true);
	Moment(TEXT("dash"), [Body] { Body()->OnDashDelegate.Broadcast(FVector2D(0, 1)); }, false); // Does not turn or shift the camera sideways.
	Moment(TEXT("hit"), [Camera] { Camera()->OnDamaged(); }, true);
	Moment(TEXT("recoil 1 degree"), [] { LocalController()->SetControlRotation(LocalController()->GetControlRotation() + FRotator(1, 0, 0)); }, false);
	// Crouching goes down and standing up goes up, like the eyes.
	const auto Crouch = [](bool bDown)
	{
		const TArray<FKey> Keys = LocalController()->GetLocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->QueryKeysMappedToAction(
			LoadObject<UInputAction>(nullptr, TEXT("/Game/BORANAGA/Input/IA_PlayerCrouch.IA_PlayerCrouch")));
		if (Keys.Num()) Key(Keys[0], bDown);
	};
	Step([Crouch] { Crouch(true); }, 0.f);
	Record(TEXT("crouch"), 1.5f, [this](const FMotionRecord& Data) { TestTrue(TEXT("Crouch: frame down"), Data.Highest > 0.01f && Data.Highest > -Data.Lowest); });
	Step([] {}, 1.5f);
	Step([Crouch]
	{
		Crouch(false);
	}, 0.f);
	Record(TEXT("stand up"), 1.5f, [this](const FMotionRecord& Data) { TestTrue(TEXT("Standing up: frame up"), Data.Lowest < -0.01f && -Data.Lowest > Data.Highest); });
	return true;
}

#endif
