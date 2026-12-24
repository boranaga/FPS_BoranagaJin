// FPS.ControlPanel.*: 임시 월드 테스트.
// FPS.ControlPanelRuntime.*: 실제 게임 화면과 입력이 필요한 테스트. -game으로 실행한다.
// UnrealEditor-Cmd <프로젝트> <맵> -game -userdir=<임시 폴더> -ExecCmds="Automation RunTests FPS.ControlPanelRuntime; Quit"

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/ControlPanelTestListener.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputAction.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Tests/AutomationCommon.h"
#include "UI/ControlPanelAimWidget.h"
#include "UI/InteractionWidget.h"
#include "UnrealClient.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

namespace ControlPanelTests
{
	// Game code logs errors in its normal flow, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	/** A machine that is not an elevator and has no IInteractableInterface: two buttons, 20 cm apart. */
	struct FMachine
	{
		TWeakObjectPtr<AActor> Actor;
		UControlPanelComponent* Panel = nullptr;
		UControlPanelButtonComponent* Left = nullptr;
		UControlPanelButtonComponent* Right = nullptr;
		TStrongObjectPtr<UControlPanelTestListener> Listener;

		/** Transform: the left button, with +X toward the player. */
		void Spawn(UWorld* World, const FTransform& Transform, EControlPanelInputOverride Mode)
		{
			AActor* NewActor = World->SpawnActor<AActor>();
			Actor = NewActor;
			Listener.Reset(NewObject<UControlPanelTestListener>());
			USceneComponent* Root = Add<USceneComponent>(nullptr, FVector::ZeroVector);
			Root->SetWorldTransform(Transform);
			Panel = NewObject<UControlPanelComponent>(NewActor);
			Panel->SetupAttachment(Root);
			Panel->SetRelativeLocation(FVector(0, 10, 0));
			Panel->SetBoxExtent(FVector(3, 25, 15));
			Panel->InputMode = Mode;
			// The panel collects the buttons below it in BeginPlay, so they come first, as in a Blueprint.
			Left = AddButton(-10.f);
			Right = AddButton(10.f);
			Panel->RegisterComponent();
			UStaticMeshComponent* Board = Add<UStaticMeshComponent>(Root, FVector(-4, 10, 0));
			Board->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Board->SetRelativeScale3D(FVector(0.02, 0.5, 0.3));
			Board->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		void Destroy() { if (Actor.IsValid()) { Actor->Destroy(); } }

	private:
		template <typename T>
		T* Add(USceneComponent* Parent, const FVector& Location)
		{
			T* Component = NewObject<T>(Actor.Get());
			Component->SetMobility(EComponentMobility::Movable);
			if (Parent) { Component->SetupAttachment(Parent); }
			else { Actor->SetRootComponent(Component); }
			Component->SetRelativeLocation(Location);
			Component->RegisterComponent();
			return Component;
		}

		UControlPanelButtonComponent* AddButton(float Y)
		{
			UControlPanelButtonComponent* Button = NewObject<UControlPanelButtonComponent>(Actor.Get());
			Button->SetupAttachment(Panel);
			Button->SetRelativeLocation(FVector(0, Y, 0));
			Button->OnPressed.AddDynamic(Listener.Get(), &UControlPanelTestListener::HandlePressed);
			Button->RegisterComponent();
			UStaticMeshComponent* Mesh = Add<UStaticMeshComponent>(Button, FVector::ZeroVector);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetRelativeScale3D(FVector(0.03, 0.08, 0.08));
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			return Button;
		}
	};
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FControlPanelAimTest, ControlPanelTests::FTestBase, "FPS.ControlPanel.AimAndPress",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FControlPanelAimTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ACharacterPlayer* Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
		TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
	if (!TestNotNull(TEXT("Player"), Player)) { return false; }
	APlayerController* Controller = World->SpawnActor<APlayerController>();
	Controller->Possess(Player);
	Controller->SetViewTarget(Player);
	// Only a real viewport updates the camera manager.
	Controller->PlayerCameraManager->bUseClientSideCameraUpdates = false;
	UInteractionComponent* Interaction = Player->GetInteractionComponent();

	Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false); // There is no floor.
	const auto LookAt = [&](const FVector& Point)
	{
		++GFrameCounter;
		World->Tick(LEVELTICK_All, 0.02f);
		UCameraComponent* Camera = Player->GetCameraComponent();
		Controller->SetControlRotation((Point - Camera->GetComponentLocation()).Rotation());
		Camera->SetWorldRotation(Controller->GetControlRotation());
		Controller->PlayerCameraManager->UpdateCamera(0.02f);
		Interaction->UpdateInteractionTarget();
	};

	ControlPanelTests::FMachine Machine;
	LookAt(FVector(1000, 0, 0));
	const FVector Eye = Player->GetCameraComponent()->GetComponentLocation();
	Machine.Spawn(World, FTransform(FRotator(0, 180, 0), Eye + FVector(150, 0, 0)), EControlPanelInputOverride::InteractKey);

	LookAt(Machine.Left->GetComponentLocation());
	TestTrue(TEXT("The panel is the target"), Interaction->GetCurrentControlPanel() == Machine.Panel);
	TestNull(TEXT("No normal interaction target, so no prompt"), Interaction->GetCurrentInteractionTarget());
	TestTrue(TEXT("Left button aimed"), Interaction->GetAimedPanelButton() == Machine.Left && Machine.Left->IsAimed());
	Interaction->TryInteract();
	TestTrue(TEXT("Left button pressed once"), Machine.Listener->Count == 1 && Machine.Listener->Last == Machine.Left);

	LookAt(Machine.Right->GetComponentLocation());
	TestTrue(TEXT("Right button aimed"), Interaction->GetAimedPanelButton() == Machine.Right);
	TestFalse(TEXT("Left button released"), Machine.Left->IsAimed());
	Interaction->TryInteract();
	TestTrue(TEXT("Right button pressed"), Machine.Listener->Count == 2 && Machine.Listener->Last == Machine.Right);

	LookAt(Machine.Panel->GetComponentLocation());
	TestTrue(TEXT("Between the buttons: panel only"), Interaction->GetCurrentControlPanel() == Machine.Panel && !Interaction->GetAimedPanelButton());
	Interaction->TryInteract();
	TestEqual(TEXT("Nothing pressed"), Machine.Listener->Count, 2);

	Machine.Right->bButtonEnabled = false;
	LookAt(Machine.Right->GetComponentLocation());
	TestNull(TEXT("A disabled button is not aimed at"), Interaction->GetAimedPanelButton());

	Machine.Panel->InputMode = EControlPanelInputOverride::MouseClick;
	LookAt(Machine.Left->GetComponentLocation());
	Interaction->TryInteract();
	TestEqual(TEXT("The interact key does nothing in click mode"), Machine.Listener->Count, 2);

	Machine.Panel->SetPanelEnabled(false);
	LookAt(Machine.Left->GetComponentLocation());
	TestTrue(TEXT("A disabled panel is ignored"), !Interaction->GetCurrentControlPanel() && !Machine.Left->IsAimed());
	Machine.Panel->SetPanelEnabled(true);

	LookAt(Machine.Left->GetComponentLocation());
	Machine.Actor->SetActorLocation(Eye + FVector(1000, 0, 0));
	LookAt(Machine.Left->GetComponentLocation());
	TestTrue(TEXT("Out of range"), !Interaction->GetCurrentControlPanel() && !Interaction->GetAimedPanelButton() && !Machine.Left->IsAimed());
	return true;
}

namespace ControlPanelTests
{
	ULocalPlayer* LocalPlayer() { return GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; }
	APlayerController* Controller() { return LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr; }
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	AWeapon* Weapon() { return Cast<AWeapon>(Player()->GetInventorySystemComponent()->GetCurrentItem()); }
	int32 Ammo() { return Weapon() ? Weapon()->GetLeftAmmoInCurrentMag() : -1; }

	void Mouse(bool bDown)
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}

	template <typename T>
	T* FindWidget()
	{
		for (TObjectIterator<T> It; It; ++It)
		{
			if (It->IsInViewport() && It->GetWorld() == Controller()->GetWorld()) { return *It; }
		}
		return nullptr;
	}
	bool IsDotVisible() { const UControlPanelAimWidget* Dot = FindWidget<UControlPanelAimWidget>(); return Dot && Dot->IsVisible(); }
	bool IsPromptVisible() { const UInteractionWidget* Prompt = FindWidget<UInteractionWidget>(); return Prompt && Prompt->IsVisible(); }

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("PanelShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / Name, true, false); }
	}

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FControlPanelClickTest, ControlPanelTests::FTestBase, "FPS.ControlPanelRuntime.ClickDoesNotFire",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FControlPanelClickTest::RunTest(const FString& Parameters)
{
	using namespace ControlPanelTests;
	const TSharedRef<FMachine> Machine = MakeShared<FMachine>();
	const TSharedRef<int32> Before = MakeShared<int32>(0);
	const auto Spawn = [Machine](EControlPanelInputOverride Mode)
	{
		FVector Location;
		FRotator Rotation;
		Controller()->GetPlayerViewPoint(Location, Rotation);
		Machine->Spawn(Controller()->GetWorld(), FTransform((-Rotation.Vector()).Rotation(), Location + Rotation.Vector() * 80.0), Mode);
		// Center the left button.
		Machine->Actor->AddActorWorldOffset(Machine->Actor->GetActorLocation() - Machine->Left->GetComponentLocation());
	};

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("플레이어가 있는 맵에서 실행해야 한다.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(1.f));
	Step([this]
	{
		UClass* Class = LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C"));
		AItemPickUp* PickUp = Controller()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			Class, Player()->GetActorLocation(), FRotator::ZeroRotator, true);
		TestTrue(TEXT("Rifle stored"), PickUp && Player()->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored);
		if (PickUp) { PickUp->DeactivateItemPickUp(); }
	}, 4.f);

	// Without a panel the button fires.
	Step([this, Before] { TestNotNull(TEXT("Rifle in hand"), Weapon()); *Before = Ammo(); Mouse(true); });
	Step([] { Mouse(false); }, 0.6f);
	Step([this, Before] { TestTrue(FString::Printf(TEXT("Fires without a panel (%d to %d)"), *Before, Ammo()), Ammo() < *Before); });

	// On a panel it presses the aimed button.
	Step([Spawn] { Spawn(EControlPanelInputOverride::MouseClick); }, 0.5f);
	Step([this, Machine, Before]
	{
		TestTrue(TEXT("Button aimed"), Player()->GetInteractionComponent()->GetAimedPanelButton() == Machine->Left);
		TestTrue(TEXT("Dot visible"), IsDotVisible());
		TestFalse(TEXT("Prompt hidden"), IsPromptVisible());
		Shot(TEXT("panel_on_button.png"));
		*Before = Ammo();
	});
	Step([] { Mouse(true); });
	Step([] { Mouse(false); });
	Step([this, Machine, Before]
	{
		TestEqual(TEXT("Pressed once"), Machine->Listener->Count, 1);
		TestEqual(TEXT("Did not fire"), Ammo(), *Before);
		Machine->Actor->AddActorWorldOffset(Machine->Left->GetComponentLocation() - Machine->Panel->GetComponentLocation());
	});
	Step([this] { TestTrue(TEXT("Dot visible beside the buttons"), IsDotVisible()); Shot(TEXT("panel_off_button.png")); });
	Step([] { Mouse(true); });

	// The panel goes away while the button is held.
	Step([Machine] { Machine->Destroy(); }, 0.6f);
	Step([this, Machine, Before]
	{
		TestEqual(TEXT("A miss presses nothing"), Machine->Listener->Count, 1);
		TestEqual(TEXT("A held click does not turn into fire"), Ammo(), *Before);
		TestFalse(TEXT("Dot hidden again"), IsDotVisible());
		Shot(TEXT("no_panel.png"));
		Mouse(false);
	});

	// A panel appears while the rifle is firing: it must stop with the release.
	Step([] { Mouse(true); });
	Step([this, Spawn, Before] { TestTrue(TEXT("Fires again"), Ammo() < *Before); Spawn(EControlPanelInputOverride::MouseClick); });
	Step([] { Mouse(false); }, 0.6f);
	Step([Before] { *Before = Ammo(); }, 0.6f);
	Step([this, Before] { TestEqual(TEXT("Stopped firing"), Ammo(), *Before); Mouse(true); });
	Step([] { Mouse(false); });
	Step([this, Machine, Before]
	{
		TestEqual(TEXT("The next click presses"), Machine->Listener->Count, 1);
		TestEqual(TEXT("And does not fire"), Ammo(), *Before);

		// Interact key mode: the key presses, the mouse still fires.
		Machine->Panel->InputMode = EControlPanelInputOverride::InteractKey;
	});
	Step([]
	{
		LocalPlayer()->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>()->InjectInputForAction(
			LoadObject<UInputAction>(nullptr, TEXT("/Game/BORANAGA/Input/IA_PlayerInteract.IA_PlayerInteract")), FInputActionValue(true), {}, {});
	});
	Step([this, Machine] { TestEqual(TEXT("The interact key presses"), Machine->Listener->Count, 2); Mouse(true); });
	Step([] { Mouse(false); }, 0.6f);
	Step([this, Machine, Before]
	{
		TestEqual(TEXT("The mouse does not press"), Machine->Listener->Count, 2);
		TestTrue(TEXT("The mouse fires"), Ammo() < *Before);
		Machine->Destroy();
	});
	return true;
}

#endif
