// FPS.Monitor.*: temporary world.
// FPS.MonitorRuntime.*: needs a real viewport. Run with -game on a map that has a player and a BP_CCTVMonitor (LV_1):
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_1 -game -ExecCmds="Automation RunTests FPS.MonitorRuntime; Quit" [-MonitorShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/LightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputAction.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Misc/CommandLine.h"
#include "Objects/CCTVCamera.h"
#include "Objects/CCTVMonitor.h"
#include "Settings/FPSGameUserSettings.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/BaseUIWidget.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace MonitorTests
{
	// Game code logs errors in its normal flow, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	template <typename T>
	T* Find(AActor* Actor, const TCHAR* Name) { return Cast<T>(Actor->GetDefaultSubobjectByName(Name)); }

	void SetTarget(ACCTVMonitor* Monitor, ACCTVCamera* Camera)
	{
		CastFieldChecked<FObjectProperty>(ACCTVMonitor::StaticClass()->FindPropertyByName(TEXT("TargetCamera")))
			->SetObjectPropertyValue_InContainer(Monitor, Camera);
	}

	ACCTVCamera* GetTarget(const ACCTVMonitor* Monitor)
	{
		return Cast<ACCTVCamera>(CastFieldChecked<FObjectProperty>(ACCTVMonitor::StaticClass()->FindPropertyByName(TEXT("TargetCamera")))
			->GetObjectPropertyValue_InContainer(Monitor));
	}

	/** A player at the origin looking at +X, and a monitor 180 cm away that faces the player. */
	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		ACCTVMonitor* Monitor = nullptr;
		ACCTVCamera* Camera = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -10), FRotator::ZeroRotator);
			Floor->SetMobility(EComponentMobility::Movable);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(20, 20, 0.2));

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform(FVector(0, 0, 95)), Params);
			Controller = World->SpawnActor<APlayerController>();
			if (Player) { Controller->Possess(Player); }
			Camera = World->SpawnActor<ACCTVCamera>(FVector(0, 500, 300), FRotator(-35, 60, 0), Params);
			Monitor = World->SpawnActor<ACCTVMonitor>(FVector(180, 0, 150), FRotator(0, 180, 0), Params);
			SetTarget(Monitor, Camera);
			Tick(0.5f);
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		FMinimalViewInfo View() const
		{
			FMinimalViewInfo Info;
			Player->CalcCamera(0.02f, Info);
			return Info;
		}
	};
}

#define MONITOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, MonitorTests::FTestBase, Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

MONITOR_TEST(FMonitorFocusTest, "FPS.Monitor.Focus")
bool FMonitorFocusTest::RunTest(const FString& Parameters)
{
	MonitorTests::FScope Scope;
	if (!TestNotNull(TEXT("Player"), Scope.Player)) { return false; }
	ACCTVMonitor* Monitor = Scope.Monitor;
	UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
	UInteractionComponent* Interaction = Scope.Player->GetInteractionComponent();
	USkeletalMeshComponent* Arms = Scope.Player->GetArmMesh();
	const FVector Arm = Arms->GetRelativeLocation();
	const FRotator Control = Scope.Controller->GetControlRotation();
	const FVector Location = Scope.Player->GetActorLocation();
	const FVector Screen = MonitorTests::Find<UStaticMeshComponent>(Monitor, TEXT("Screen"))->GetComponentLocation();

	Monitor->SetActorRotation(FRotator::ZeroRotator);
	TestFalse(TEXT("Not from behind"), IInteractableInterface::Execute_CanInteract(Monitor, Scope.Player));
	Monitor->SetActorRotation(FRotator(0, 180, 0));
	if (!TestTrue(TEXT("Can interact"), IInteractableInterface::Execute_CanInteract(Monitor, Scope.Player))) { return false; }

	const FMinimalViewInfo Before = Scope.View();
	IInteractableInterface::Execute_Interact(Monitor, Scope.Player);
	TestTrue(TEXT("Focus started"), Interaction->GetFocusedMonitor() == Monitor);
	TestTrue(TEXT("Movement and items locked"), Movement->IsScriptedMovementDriver(Monitor) && Movement->IsGameplayActionBlocked());
	TestTrue(TEXT("The view does not jump"), Scope.View().Location.Equals(Before.Location, 1.0));
	Scope.Tick(0.2f);
	const double Middle = FVector::Dist(Scope.View().Location, Screen);
	TestTrue(TEXT("On the way"), !Monitor->IsScreenFocused() && Middle < FVector::Dist(Before.Location, Screen));
	Scope.Tick(0.6f);
	if (!TestTrue(TEXT("Focused"), Monitor->IsScreenFocused())) { return false; }
	const FMinimalViewInfo Focused = Scope.View();
	TestTrue(TEXT("View on the axis of the screen"), FMath::IsNearlyEqual(Focused.Location.Y, Screen.Y, 0.1) && FMath::IsNearlyEqual(Focused.Location.Z, Screen.Z, 0.1));
	TestTrue(TEXT("View straight at the screen"), Focused.Rotation.Equals(FRotator::ZeroRotator, 0.1));
	const double HalfWidth = FMath::RadiansToDegrees(FMath::Atan(40.0 / (Screen.X - Focused.Location.X)));
	TestTrue(FString::Printf(TEXT("The screen fits the view (%.1f of %.1f degrees)"), HalfWidth, Focused.FOV * 0.5), HalfWidth < Focused.FOV * 0.5 && HalfWidth > Focused.FOV * 0.35);
	TestTrue(TEXT("Arms hidden from the player"), Scope.Controller->HiddenActors.Contains(Scope.Player));

	// Range 1: only the aim moves.
	Monitor->AddAimInput(FVector2D(20, 10));
	Scope.Tick(0.3f);
	TestTrue(TEXT("Aim stays inside range 1"), Monitor->GetFocusAim().Equals(FVector2D(20, 10), 0.01));
	TestTrue(TEXT("Camera still"), Scope.View().Rotation.Equals(FRotator::ZeroRotator, 0.1));
	TestTrue(TEXT("Aim to the right and up on the display"), Monitor->GetAimViewOffset().X > 0.3 && Monitor->GetAimViewOffset().Y > 0.1);

	// Between the ranges: the camera follows.
	Monitor->AddAimInput(FVector2D(12, 0));
	TestTrue(TEXT("Camera follows the aim"), FMath::IsNearlyEqual(Scope.View().Rotation.Yaw, 7.0, 0.1));
	Monitor->AddAimInput(FVector2D(500, -500));
	TestTrue(TEXT("Never beyond range 2"), Monitor->GetFocusAim().Equals(FVector2D(40, -27), 0.01));
	TestTrue(TEXT("Camera limit"), Scope.View().Rotation.Equals(FRotator(-12, 15, 0), 0.5));

	// The spring.
	Scope.Tick(0.2f);
	const FVector2D Pulled = Monitor->GetFocusAim();
	TestTrue(TEXT("Pulled back"), Pulled.X < 40.0 && Pulled.X > 25.0 && Pulled.Y > -27.0 && Pulled.Y < -15.0);
	Scope.Tick(2.f);
	TestTrue(TEXT("Back at the edge of range 1"), Monitor->GetFocusAim().Equals(FVector2D(25, -15), 0.1));
	TestTrue(TEXT("Camera straight again"), Scope.View().Rotation.Equals(FRotator::ZeroRotator, 0.2));

	// Movement input does nothing.
	for (int32 Step = 0; Step < 20; ++Step) { Movement->AddInputVector(FVector(0, 1, 0)); Scope.Tick(0.02f); }
	TestTrue(TEXT("The player did not move"), Scope.Player->GetActorLocation().Equals(Location, 1.0));

	// The interact key leaves.
	Interaction->TryInteract();
	TestFalse(TEXT("Leaving"), Monitor->IsScreenFocused());
	Scope.Tick(0.7f);
	TestNull(TEXT("Released"), Interaction->GetFocusedMonitor());
	TestFalse(TEXT("Movement released"), Movement->IsGameplayActionBlocked());
	TestTrue(TEXT("Arms restored"), Arms->GetRelativeLocation().Equals(Arm, 0.001) && Scope.Controller->HiddenActors.IsEmpty());
	TestTrue(TEXT("Same control rotation"), Scope.Controller->GetControlRotation().Equals(Control, 0.1));
	TestTrue(TEXT("Same view"), Scope.View().Location.Equals(Before.Location, 1.0) && FMath::IsNearlyEqual(Scope.View().FOV, Before.FOV, 0.5f));

	// Losing the movement (teleport, load) and losing the monitor both release the player at once.
	TestTrue(TEXT("Again"), Monitor->StartScreenFocus(Scope.Player));
	Scope.Tick(0.7f);
	Scope.Player->TeleportTo(FVector(0, 0, 95), FRotator::ZeroRotator);
	Scope.Tick(0.1f);
	TestTrue(TEXT("A teleport ends it"), !Interaction->GetFocusedMonitor() && Scope.Controller->HiddenActors.IsEmpty());
	TestTrue(TEXT("Once more"), Monitor->StartScreenFocus(Scope.Player));
	Scope.Tick(0.3f);
	Monitor->Destroy();
	TestTrue(TEXT("Destroying the monitor ends it"), !Interaction->GetFocusedMonitor() && !Movement->IsScriptedMovementActive()
		&& Arms->GetRelativeLocation().Equals(Arm, 0.001) && Scope.Controller->HiddenActors.IsEmpty());
	return true;
}

MONITOR_TEST(FMonitorOrientationTest, "FPS.Monitor.ScreenOrientation")
bool FMonitorOrientationTest::RunTest(const FString& Parameters)
{
	MonitorTests::FScope Scope;
	const UStaticMeshComponent* Screen = MonitorTests::Find<UStaticMeshComponent>(Scope.Monitor, TEXT("Screen"));
	// The viewer looks along +X, so the right side is +Y. U grows along the plane's X and V (downward in a picture) along its Y.
	TestTrue(TEXT("Faces the viewer"), Screen->GetUpVector().Equals(FVector(-1, 0, 0), 0.001));
	TestTrue(TEXT("U to the right"), Screen->GetForwardVector().Equals(FVector(0, 1, 0), 0.001));
	TestTrue(TEXT("V down"), Screen->GetRightVector().Equals(FVector(0, 0, -1), 0.001));
	return true;
}

MONITOR_TEST(FCCTVCameraTurnTest, "FPS.Monitor.CameraTurn")
bool FCCTVCameraTurnTest::RunTest(const FString& Parameters)
{
	MonitorTests::FScope Scope;
	if (!TestNotNull(TEXT("Player"), Scope.Player)) { return false; }
	ACCTVCamera* Camera = Scope.Camera;
	const USceneCaptureComponent2D* Lens = MonitorTests::Find<USceneCaptureComponent2D>(Camera, TEXT("Lens"));
	const UStaticMeshComponent* Body = MonitorTests::Find<UStaticMeshComponent>(Camera, TEXT("IntactMesh"));

	Camera->SetPanTilt(45.f, 10.f);
	TestTrue(TEXT("Level picture"), Lens->GetComponentRotation().Equals(FRotator(-25, 105, 0), 0.05));
	TestTrue(TEXT("The body turns with it"), Body->GetComponentRotation().Equals(Lens->GetComponentRotation(), 0.05));
	TestTrue(TEXT("The lens stays at the front"), FVector::Dist(Lens->GetComponentLocation(),
		Camera->GetActorLocation() + Lens->GetForwardVector() * 17.0) < 0.1);
	Camera->SetPanTilt(500.f, -500.f);
	TestTrue(TEXT("Limits"), Camera->GetPanYaw() == 60.f && Camera->GetPanPitch() == -30.f);
	TestTrue(TEXT("Blocked at the limit"), !Camera->CanTurn(FVector2D(1, 0)) && Camera->CanTurn(FVector2D(-1, 0))
		&& !Camera->CanTurn(FVector2D(0, -1)) && Camera->CanTurn(FVector2D(0, 1)));
	Camera->SetPanTilt(0.f, 0.f);
	TestTrue(TEXT("Back"), Lens->GetComponentRotation().Equals(FRotator(-35, 60, 0), 0.05));

	// From the monitor.
	UInteractionComponent* Interaction = Scope.Player->GetInteractionComponent();
	Scope.Monitor->StartScreenFocus(Scope.Player);
	Scope.Tick(0.7f);
	if (!TestTrue(TEXT("Focused"), Scope.Monitor->IsScreenFocused())) { return false; }
	const TPair<const TCHAR*, FVector2D> Buttons[] = { { TEXT("TurnLeftButton"), FVector2D(-1, 0) }, { TEXT("TurnRightButton"), FVector2D(1, 0) },
		{ TEXT("TurnUpButton"), FVector2D(0, 1) }, { TEXT("TurnDownButton"), FVector2D(0, -1) } };
	for (const TPair<const TCHAR*, FVector2D>& Entry : Buttons)
	{
		UControlPanelButtonComponent* Button = MonitorTests::Find<UControlPanelButtonComponent>(Scope.Monitor, Entry.Key);
		if (!TestNotNull(Entry.Key, Button)) { continue; }
		const FVector Direction = Button->GetComponentLocation() - Scope.View().Location;
		const FRotator Angles = Direction.Rotation(); // The focused view looks along +X.
		Scope.Monitor->AddAimInput((FVector2D(Angles.Yaw, Angles.Pitch) - Scope.Monitor->GetFocusAim()));
		Scope.Tick(0.04f);
		TestTrue(FString(Entry.Key) + TEXT(" aimed"), Interaction->GetAimedPanelButton() == Button);
		Camera->SetPanTilt(0.f, 0.f);
		Button->SetHeld(true, Scope.Player);
		Scope.Tick(0.5f);
		const FVector2D Turned(Camera->GetPanYaw(), Camera->GetPanPitch());
		TestTrue(FString::Printf(TEXT("%s turns the camera (%s)"), Entry.Key, *Turned.ToString()), (Turned / 15.0).Equals(Entry.Value, 0.1));
		Button->SetHeld(false, Scope.Player);
		Scope.Tick(0.1f);
		TestTrue(TEXT("Stops when released"), Turned.Equals(FVector2D(Camera->GetPanYaw(), Camera->GetPanPitch()), 0.001));
	}

	Scope.Monitor->StopScreenFocus(true);
	Scope.Tick(0.1f);
	TestNull(TEXT("No panel without the focus"), Interaction->GetCurrentControlPanel());
	return true;
}

MONITOR_TEST(FCCTVViewModeTest, "FPS.Monitor.ViewMode")
bool FCCTVViewModeTest::RunTest(const FString& Parameters)
{
	MonitorTests::FScope Scope;
	if (!TestNotNull(TEXT("Player"), Scope.Player)) { return false; }
	ACCTVCamera* Camera = Scope.Camera;
	UInteractionComponent* Interaction = Scope.Player->GetInteractionComponent();
	TestTrue(TEXT("Starts in the normal mode"), Camera->GetViewMode() == ECCTVViewMode::Normal);
	const FProperty* Saved = ACCTVCamera::StaticClass()->FindPropertyByName(TEXT("ViewMode"));
	TestTrue(TEXT("The mode is saved"), Saved && Saved->HasAnyPropertyFlags(CPF_SaveGame));

	Scope.Monitor->StartScreenFocus(Scope.Player);
	Scope.Tick(0.7f);
	if (!TestTrue(TEXT("Focused"), Scope.Monitor->IsScreenFocused())) { return false; }
	const TPair<const TCHAR*, ECCTVViewMode> Buttons[] = { { TEXT("ModeNightGreenButton"), ECCTVViewMode::NightVisionGreen },
		{ TEXT("ModeNightMonoButton"), ECCTVViewMode::NightVisionMono }, { TEXT("ModeNormalButton"), ECCTVViewMode::Normal } };
	for (const TPair<const TCHAR*, ECCTVViewMode>& Entry : Buttons)
	{
		UControlPanelButtonComponent* Button = MonitorTests::Find<UControlPanelButtonComponent>(Scope.Monitor, Entry.Key);
		if (!TestNotNull(Entry.Key, Button)) { continue; }
		const FRotator Angles = (Button->GetComponentLocation() - Scope.View().Location).Rotation();
		Scope.Monitor->AddAimInput((FVector2D(Angles.Yaw, Angles.Pitch) - Scope.Monitor->GetFocusAim()));
		Scope.Tick(0.04f);
		TestTrue(FString(Entry.Key) + TEXT(" aimed"), Interaction->GetAimedPanelButton() == Button);
		Button->Press(Scope.Player);
		TestTrue(FString(Entry.Key) + TEXT(" sets the mode"), Camera->GetViewMode() == Entry.Value);
		Scope.Tick(0.1f);
		TestTrue(TEXT("The camera does not turn"), Camera->GetPanYaw() == 0.f && Camera->GetPanPitch() == 0.f);
	}

	Camera->SetViewMode(ECCTVViewMode::NightVisionGreen);
	Scope.Monitor->StopScreenFocus(true);
	Scope.Tick(0.1f);
	TestTrue(TEXT("Kept without the focus"), Camera->GetViewMode() == ECCTVViewMode::NightVisionGreen);
	UControlPanelButtonComponent* Normal = MonitorTests::Find<UControlPanelButtonComponent>(Scope.Monitor, TEXT("ModeNormalButton"));
	if (Normal) { Normal->Press(Scope.Player); }
	TestTrue(TEXT("No press without the focus"), Camera->GetViewMode() == ECCTVViewMode::NightVisionGreen);
	return true;
}

namespace MonitorTests
{
	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }

	void Inject(const TCHAR* Action, const FInputActionValue& Value)
	{
		LocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->InjectInputForAction(
			LoadObject<UInputAction>(nullptr, Action), Value, {}, {});
	}
	void Interact() { Inject(TEXT("/Game/BORANAGA/Input/IA_PlayerInteract.IA_PlayerInteract"), FInputActionValue(true)); }

	/** Every HUD widget on the screen has this opacity, and there is at least one of each type. */
	bool IsHUDOpacity(float Opacity)
	{
		TSet<EUIType> Types;
		for (TObjectIterator<UBaseUIWidget> It; It; ++It)
		{
			if (!It->IsInViewport() || !UPlayerUISubsystem::IsHUDType(It->GetUIType())) { continue; }
			if (!FMath::IsNearlyEqual(It->GetRenderOpacity(), Opacity)) { return false; }
			Types.Add(It->GetUIType());
		}
		return Types.Num() == 4;
	}

	void Click(bool bDown)
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("MonitorShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	/** Moves the aim of a focused monitor onto one of its buttons. */
	void AimAt(ACCTVMonitor* Monitor, const TCHAR* ButtonName)
	{
		FVector Start;
		FVector Direction;
		Monitor->AddAimInput(-Monitor->GetFocusAim());
		Monitor->GetAimRay(Start, Direction);
		const FVector Local = FRotationMatrix::MakeFromXZ(Direction, -Find<UStaticMeshComponent>(Monitor, TEXT("Screen"))->GetRightVector())
			.InverseTransformVector(Find<UControlPanelButtonComponent>(Monitor, ButtonName)->GetComponentLocation() - Start);
		Monitor->AddAimInput(FVector2D(Local.Rotation().Yaw, Local.Rotation().Pitch));
	}

	/** Mean brightness (0 to 255) of what the camera sends in its current mode. */
	double Capture(ACCTVCamera* Camera)
	{
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
		Target->RenderTargetFormat = RTF_RGBA8_SRGB;
		Target->InitAutoFormat(320, 180);
		Camera->CaptureForMonitor(Target);
		TArray<FColor> Pixels;
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
		double Sum = 0.0;
		for (const FColor& Pixel : Pixels) { Sum += (Pixel.R + Pixel.G + Pixel.B) / 3.0; }
		return Pixels.IsEmpty() ? 0.0 : Sum / Pixels.Num();
	}

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FMonitorRuntimeTest, MonitorTests::FTestBase, "FPS.MonitorRuntime.UseCCTV",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FMonitorRuntimeTest::RunTest(const FString& Parameters)
{
	using namespace MonitorTests;
	const TSharedRef<TWeakObjectPtr<ACCTVMonitor>> Monitor = MakeShared<TWeakObjectPtr<ACCTVMonitor>>();
	const TSharedRef<FRotator> Before = MakeShared<FRotator>();
	const TSharedRef<double> FirstAim = MakeShared<double>(0.0);

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(1.f));
	Step([this]
	{
		// The rifle has to get out of the way and come back.
		AItemPickUp* PickUp = Controller()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C")),
			Player()->GetActorLocation(), FRotator::ZeroRotator, true);
		TestTrue(TEXT("Rifle stored"), PickUp && Player()->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored);
		if (PickUp) { PickUp->DeactivateItemPickUp(); }
	}, 3.f);
	Step([this, Monitor]
	{
		for (TActorIterator<ACCTVMonitor> It(Controller()->GetWorld()); It; ++It)
		{
			if (GetTarget(*It)) { *Monitor = *It; break; }
		}
		if (!TestTrue(TEXT("A connected monitor"), Monitor->IsValid())) { return; }
		// In front of the screen, on the floor.
		const UStaticMeshComponent* Screen = Find<UStaticMeshComponent>(Monitor->Get(), TEXT("Screen"));
		const FVector Front = Screen->GetComponentLocation() + Screen->GetUpVector().GetSafeNormal2D() * 160.0;
		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Player());
		Player()->GetWorld()->LineTraceSingleByChannel(Hit, Front, Front - FVector(0, 0, 600), ECC_WorldStatic, Params);
		Player()->SetActorLocation((Hit.bBlockingHit ? Hit.ImpactPoint : Front) + FVector(0, 0, Player()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0),
			false, nullptr, ETeleportType::TeleportPhysics);
		Player()->ResetPlayerMovementAfterTeleport();
	}, 1.f);
	Step([Monitor, Before]
	{
		if (!Monitor->IsValid()) { return; }
		*Before = (Find<UStaticMeshComponent>(Monitor->Get(), TEXT("Screen"))->GetComponentLocation() - Player()->GetCameraComponent()->GetComponentLocation()).Rotation();
		Controller()->SetControlRotation(*Before);
	}, 1.5f);
	Step([this, Monitor]
	{
		TestTrue(TEXT("The monitor is the target"), Player()->GetInteractionComponent()->GetCurrentInteractionTarget() == Monitor->Get());
		TestTrue(TEXT("HUD shown"), IsHUDOpacity(1.f));
		Shot(TEXT("1_before.png"));
	});
	Step([] { Interact(); }, 0.f);
	Step([] { Shot(TEXT("2_entering.png")); }, 1.2f);
	Step([this, Monitor]
	{
		TestTrue(TEXT("Focused"), Monitor->IsValid() && (*Monitor)->IsScreenFocused());
		TestTrue(TEXT("HUD hidden"), IsHUDOpacity(0.f));
		Shot(TEXT("3_focused.png"));
	});
	Step([this, Monitor]
	{
		if (!Monitor->IsValid()) { return; }
		// The mouse: right on the look axis.

		Inject(TEXT("/Game/BORANAGA/Input/IA_PlayerLook.IA_PlayerLook"), FInputActionValue(FVector2D(3, 0)));
	}, 0.2f);
	Step([this, Monitor, FirstAim]
	{
		if (!Monitor->IsValid()) { return; }
		TestTrue(FString::Printf(TEXT("The mouse moves the aim right (%s)"), *(*Monitor)->GetFocusAim().ToString()), (*Monitor)->GetFocusAim().X > 0.5);
		*FirstAim = (*Monitor)->GetFocusAim().X;
		(*Monitor)->AddAimInput(-(*Monitor)->GetFocusAim());
		// The player's setting applies at once.
		UFPSGameUserSettings::Get()->MonitorSensitivityMultiplier *= 0.5f;
		Inject(TEXT("/Game/BORANAGA/Input/IA_PlayerLook.IA_PlayerLook"), FInputActionValue(FVector2D(3, 0)));
	}, 0.2f);
	Step([this, Monitor, FirstAim]
	{
		if (!Monitor->IsValid()) { return; }
		UFPSGameUserSettings::Get()->MonitorSensitivityMultiplier *= 2.f;
		TestTrue(FString::Printf(TEXT("Half the sensitivity, half the way (%.2f, %.2f)"), *FirstAim, (*Monitor)->GetFocusAim().X),
			FMath::IsNearlyEqual((*Monitor)->GetFocusAim().X, *FirstAim * 0.5, 0.05));
		// To the right arrow.
		const UControlPanelButtonComponent* Button = Find<UControlPanelButtonComponent>(Monitor->Get(), TEXT("TurnRightButton"));
		FVector Start;
		FVector Direction;
		(*Monitor)->AddAimInput(-(*Monitor)->GetFocusAim());
		(*Monitor)->GetAimRay(Start, Direction);
		const FVector Local = FRotationMatrix::MakeFromXZ(Direction, -Find<UStaticMeshComponent>(Monitor->Get(), TEXT("Screen"))->GetRightVector())
			.InverseTransformVector(Button->GetComponentLocation() - Start);
		(*Monitor)->AddAimInput(FVector2D(Local.Rotation().Yaw, Local.Rotation().Pitch));
	});
	Step([this, Monitor]
	{
		const UControlPanelButtonComponent* Button = Player()->GetInteractionComponent()->GetAimedPanelButton();
		TestTrue(TEXT("Right arrow aimed"), Button && Button->ButtonId == TEXT("TurnRight"));
		Shot(TEXT("4_on_button.png"));
	});
	Step([] { Click(true); }, 1.f);
	Step([this, Monitor]
	{
		Click(false);
		const float Yaw = Monitor->IsValid() ? GetTarget(Monitor->Get())->GetPanYaw() : 0.f;
		TestTrue(FString::Printf(TEXT("Holding the mouse turned the camera (%.1f)"), Yaw), Yaw > 15.f);
	});
	Step([this, Monitor]
	{
		if (!Monitor->IsValid()) { return; }
		const float Yaw = GetTarget(Monitor->Get())->GetPanYaw();
		TestTrue(TEXT("Not at the limit"), Yaw < 60.f);
		GetTarget(Monitor->Get())->SetPanTilt(Yaw, 90.f); // The up arrow shows the limit.
	});
	Step([] { Shot(TEXT("5_turned.png")); });
	// The view modes, with the lights on and off.
	const TPair<const TCHAR*, ECCTVViewMode> Modes[] = { { TEXT("NightGreen"), ECCTVViewMode::NightVisionGreen }, { TEXT("NightMono"), ECCTVViewMode::NightVisionMono } };
	const TSharedRef<TArray<TWeakObjectPtr<ULightComponent>>> Lights = MakeShared<TArray<TWeakObjectPtr<ULightComponent>>>();
	for (const bool bDark : { false, true })
	{
		if (bDark)
		{
			Step([Monitor, Lights]
			{
				if (!Monitor->IsValid()) { return; }
				GetTarget(Monitor->Get())->SetViewMode(ECCTVViewMode::Normal);
				for (TObjectIterator<ULightComponent> It; It; ++It)
				{
					if (It->GetWorld() == Player()->GetWorld() && It->IsVisible()) { It->SetVisibility(false); Lights->Add(*It); }
				}
			}, 2.f);
			Step([] { Shot(TEXT("dark_Normal.png")); });
		}
		for (const TPair<const TCHAR*, ECCTVViewMode>& Mode : Modes)
		{
			const FString Name = Mode.Key;
			const ECCTVViewMode Wanted = Mode.Value;
			Step([Monitor, Name] { if (Monitor->IsValid()) { AimAt(Monitor->Get(), *(TEXT("Mode") + Name + TEXT("Button"))); } });
			Step([] { Click(true); }, 0.2f);
			Step([] { Click(false); }, 0.8f);
			Step([this, Monitor, Name, Wanted, bDark]
			{
				TestTrue(Name + TEXT(" chosen with the mouse"), Monitor->IsValid() && GetTarget(Monitor->Get())->GetViewMode() == Wanted);
				Shot((bDark ? TEXT("dark_") : TEXT("lit_")) + Name + TEXT(".png"));
			});
		}
	}
	Step([this, Monitor]
	{
		if (!Monitor->IsValid()) { return; }
		// A second camera at the same place stands for every other view.
		ACCTVCamera* Camera = GetTarget(Monitor->Get());
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ACCTVCamera* Other = Camera->GetWorld()->SpawnActor<ACCTVCamera>(Camera->GetClass(), Camera->GetActorTransform(), Params);
		Other->SetPanTilt(Camera->GetPanYaw(), Camera->GetPanPitch());
		Other->SetActorEnableCollision(false);
		Camera->SetViewMode(ECCTVViewMode::Normal);
		const double Dark = Capture(Camera);
		const double Before = Capture(Other);
		Camera->SetViewMode(ECCTVViewMode::NightVisionGreen);
		const double Night = Capture(Camera);
		const double After = Capture(Other);
		TestTrue(FString::Printf(TEXT("Night vision lights a dark room (%.2f, %.2f)"), Dark, Night), Night > Dark + 5.0);
		TestTrue(FString::Printf(TEXT("Other views do not see the light (%.3f, %.3f)"), Before, After), FMath::IsNearlyEqual(Before, After, 0.05));
		AddInfo(FString::Printf(TEXT("dark %.3f night %.3f other before %.3f after %.3f"), Dark, Night, Before, After));
		TestFalse(TEXT("The light is off between captures"), Find<USpotLightComponent>(Camera, TEXT("InfraredLight"))->IsVisible());
		Other->Destroy();
		Camera->SetViewMode(ECCTVViewMode::Normal);
	});
	Step([Lights] { for (const TWeakObjectPtr<ULightComponent>& Light : *Lights) { if (Light.IsValid()) { Light->SetVisibility(true); } } }, 1.f);
	Step([Monitor] { if (Monitor->IsValid()) { (*Monitor)->AddAimInput(FVector2D(100, -100)); } }, 0.f);
	Step([] { Shot(TEXT("6_range2.png")); }, 1.5f);
	Step([] { Interact(); }, 1.2f);
	Step([this, Monitor, Before]
	{
		TestNull(TEXT("Released"), Player()->GetInteractionComponent()->GetFocusedMonitor());
		TestTrue(TEXT("The original view"), Controller()->PlayerCameraManager->GetCameraRotation().Equals(*Before, 3.0));
		TestTrue(TEXT("The monitor is the target again"), Player()->GetInteractionComponent()->GetCurrentInteractionTarget() == Monitor->Get());
		TestTrue(TEXT("HUD shown again"), IsHUDOpacity(1.f));
		Shot(TEXT("7_after.png"));
	}, 1.f);
	// Losing the monitor must not leave the HUD hidden.
	Step([] { Interact(); }, 1.2f);
	Step([this, Monitor]
	{
		TestTrue(TEXT("HUD hidden again"), IsHUDOpacity(0.f));
		if (Monitor->IsValid()) { (*Monitor)->Destroy(); }
		TestTrue(TEXT("HUD back at once"), IsHUDOpacity(1.f));
	});
	return true;
}

#endif
