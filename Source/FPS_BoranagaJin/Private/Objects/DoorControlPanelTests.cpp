//// FPS.Door.*: 문 조작 패널 테스트.
//
//#include "Misc/AutomationTest.h"
//
//#if WITH_DEV_AUTOMATION_TESTS
//
//#include "Camera/CameraComponent.h"
//#include "Camera/PlayerCameraManager.h"
//#include "Characters/DamageParams.h"
//#include "Characters/InteractionComponent.h"
//#include "Characters/Player/CharacterPlayer.h"
//#include "Characters/Player/PlayerMovementComponent.h"
//#include "Components/ControlPanelButtonComponent.h"
//#include "Components/ControlPanelComponent.h"
//#include "Components/StaticMeshComponent.h"
//#include "Engine/Engine.h"
//#include "Engine/StaticMesh.h"
//#include "Engine/StaticMeshActor.h"
//#include "Engine/World.h"
//#include "GameFramework/PlayerController.h"
//#include "GameFramework/WorldSettings.h"
//#include "Objects/DestructibleDoor.h"
//#include "Objects/DoorControlPanel.h"
//#include "Objects/ElevatorLandingDoor.h"
//
//namespace DoorControlPanelTests
//{
//	// Game code logs errors in its normal flow, so only the checks decide.
//	class FTestBase : public FAutomationTestBase
//	{
//	public:
//		using FAutomationTestBase::FAutomationTestBase;
//		virtual bool SuppressLogErrors() override { return true; }
//		virtual bool SuppressLogWarnings() override { return true; }
//	};
//
//	/** A door at the origin and the real player Blueprint in front of it (+X). */
//	struct FScope
//	{
//		UWorld* World = nullptr;
//		ACharacterPlayer* Player = nullptr;
//		APlayerController* Controller = nullptr;
//
//		FScope()
//		{
//			World = UWorld::CreateWorld(EWorldType::Game, false);
//			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
//			World->InitializeActorsForPlay(FURL());
//			World->BeginPlay();
//			World->GetWorldSettings()->NotifyBeginPlay();
//
//			FActorSpawnParameters Params;
//			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
//			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
//				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform(FVector(130, 0, 95)), Params);
//			Controller = World->SpawnActor<APlayerController>();
//			Controller->Possess(Player);
//			Controller->SetViewTarget(Player);
//			// Only a real viewport updates the camera manager.
//			Controller->PlayerCameraManager->bUseClientSideCameraUpdates = false;
//			Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false); // There is no floor.
//		}
//		~FScope()
//		{
//			GEngine->DestroyWorldContext(World);
//			World->DestroyWorld(false);
//		}
//
//		template <typename T>
//		static void Set(UObject* Object, const TCHAR* Name, T NewValue)
//		{
//			*Object->GetClass()->FindPropertyByName(Name)->ContainerPtrToValuePtr<T>(Object) = NewValue;
//		}
//
//		template <typename T = ADestructibleDoor>
//		T* SpawnDoor(EDoorInteractionType Type, TFunctionRef<void(T*)> Configure = [](T*) {}) const
//		{
//			T* Door = World->SpawnActorDeferred<T>(T::StaticClass(), FTransform::Identity);
//			Set(Door, TEXT("InteractionType"), Type);
//			UStaticMeshComponent* Mesh = Door->template FindComponentByClass<UStaticMeshComponent>();
//			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
//			Mesh->SetRelativeLocation(FVector(0, 0, 105));
//			Mesh->SetRelativeScale3D(FVector(0.05, 1.0, 2.1));
//			Configure(Door);
//			Door->FinishSpawning(FTransform::Identity);
//			return Door;
//		}
//
//		void Tick(float Seconds) const
//		{
//			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
//			{
//				++GFrameCounter;
//				World->Tick(LEVELTICK_All, 0.02f);
//			}
//		}
//
//		UInteractionComponent* LookAt(const FVector& Point) const
//		{
//			Tick(0.02f);
//			UCameraComponent* Camera = Player->GetCameraComponent();
//			Controller->SetControlRotation((Point - Camera->GetComponentLocation()).Rotation());
//			Camera->SetWorldRotation(Controller->GetControlRotation());
//			Controller->PlayerCameraManager->UpdateCamera(0.02f);
//			Player->GetInteractionComponent()->UpdateInteractionTarget();
//			return Player->GetInteractionComponent();
//		}
//
//		bool Aims(const UControlPanelButtonComponent* Button) const
//		{
//			return LookAt(Button->GetComponentLocation())->GetAimedPanelButton() == Button;
//		}
//		/** Aim with the real trace and press with the real key handler. */
//		bool Press(const UControlPanelButtonComponent* Button, UControlPanelComponent* Panel) const
//		{
//			Panel->InputMode = EControlPanelInputOverride::InteractKey;
//			const bool bAimed = Aims(Button);
//			Player->GetInteractionComponent()->TryInteract();
//			return bAimed;
//		}
//	};
//
//	const FVector DoorCenter(0, 0, 105);
//}
//
//using namespace DoorControlPanelTests;
//#define DOOR_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, DoorControlPanelTests::FTestBase, "FPS.Door." Name, \
//	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
//
//DOOR_TEST(FDoorPromptTest, "PromptModeUnchanged")
//bool FDoorPromptTest::RunTest(const FString& Parameters)
//{
//	TestTrue(TEXT("Prompt is the default"), !GetDefault<ADestructibleDoor>()->UsesControlPanel());
//	const FScope Scope;
//	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::Prompt);
//	TestTrue(TEXT("No panels"), !Door->GetFrontControlPanel() && !Door->GetBackControlPanel());
//	UInteractionComponent* Interaction = Scope.LookAt(DoorCenter);
//	TestTrue(TEXT("The door is the target"), Interaction->GetCurrentInteractionTarget() == Door);
//	Interaction->TryInteract();
//	TestTrue(TEXT("The key opens it"), Door->IsDoorOpen());
//	Scope.Tick(4.f);
//	Scope.LookAt(DoorCenter)->TryInteract();
//	TestFalse(TEXT("The key closes it"), Door->IsDoorOpen());
//	return true;
//}
//
//DOOR_TEST(FDoorPanelTest, "PanelOpensAndCloses")
//bool FDoorPanelTest::RunTest(const FString& Parameters)
//{
//	const FScope Scope;
//	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);
//	const ADoorControlPanel* Front = Door->GetFrontControlPanel();
//	const ADoorControlPanel* Back = Door->GetBackControlPanel();
//	if (!TestTrue(TEXT("A panel on both sides"), Front && Back && Front->GetDoor() == Door && Back->GetDoor() == Door)) { return false; }
//
//	UInteractionComponent* Interaction = Scope.LookAt(DoorCenter);
//	TestTrue(TEXT("The door itself is no target"), !Interaction->GetCurrentInteractionTarget() && !Interaction->GetCurrentControlPanel());
//	Interaction->TryInteract();
//	TestFalse(TEXT("The key on the door does nothing"), Door->IsDoorOpen() || Door->IsDoorMoving());
//
//	TestFalse(TEXT("Close does nothing on a closed door"), Scope.Aims(Front->GetCloseButton()));
//	TestTrue(TEXT("Open aimed"), Scope.Press(Front->GetOpenButton(), Front->GetPanel()));
//	TestTrue(TEXT("Opening"), Door->IsDoorOpen() && Door->IsDoorMoving());
//	TestTrue(TEXT("No button while moving"), !Scope.Aims(Front->GetOpenButton()) && !Scope.Aims(Front->GetCloseButton()));
//	Scope.Tick(4.f);
//	TestFalse(TEXT("Opened"), Door->IsDoorMoving());
//	TestFalse(TEXT("Open does nothing on an open door"), Scope.Aims(Front->GetOpenButton()));
//
//	Scope.Player->SetActorLocation(FVector(-130, 0, 95));
//	TestTrue(TEXT("Close aimed from behind"), Scope.Press(Back->GetCloseButton(), Back->GetPanel()));
//	TestTrue(TEXT("Closing"), !Door->IsDoorOpen() && Door->IsDoorMoving());
//	Scope.Tick(4.f);
//	TestTrue(TEXT("Open aimed from behind"), Scope.Aims(Back->GetOpenButton()));
//
//	Door->RequestEmergencyClosure(true);
//	TestFalse(TEXT("A locked door does not open"), Scope.Aims(Back->GetOpenButton()));
//	return true;
//}
//
//DOOR_TEST(FDoorPanelBreakTest, "PanelAfterBreakAndRestore")
//bool FDoorPanelBreakTest::RunTest(const FString& Parameters)
//{
//	const FScope Scope;
//	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::ControlPanel);
//	const ADoorControlPanel* Front = Door->GetFrontControlPanel();
//	FDamageParams Damage;
//	Damage.DamageAmount = 100000.f;
//	Door->ReceiveDamage(Damage);
//	TestTrue(TEXT("Broken"), Door->IsDead());
//	TestFalse(TEXT("The buttons are dead"), Scope.Aims(Front->GetOpenButton()) || Scope.Aims(Front->GetCloseButton()));
//	Door->RestoreDestructibleObject();
//	TestTrue(TEXT("Works again after a restore"), Scope.Press(Front->GetOpenButton(), Front->GetPanel()) && Door->IsDoorOpen());
//	return true;
//}
//
//DOOR_TEST(FDoorPanelOptionsTest, "PanelOptions")
//bool FDoorPanelOptionsTest::RunTest(const FString& Parameters)
//{
//	const FScope Scope;
//	ADestructibleDoor* OneSided = Scope.SpawnDoor<ADestructibleDoor>(EDoorInteractionType::ControlPanel,
//		[](ADestructibleDoor* Door) { FScope::Set(Door, TEXT("bCreateBackPanel"), false); });
//	TestTrue(TEXT("Front only"), OneSided->GetFrontControlPanel() && !OneSided->GetBackControlPanel());
//	OneSided->Destroy();
//
//	const AElevatorLandingDoor* Landing = Scope.SpawnDoor<AElevatorLandingDoor>(EDoorInteractionType::ControlPanel);
//	TestTrue(TEXT("An elevator door ignores the option"), !Landing->UsesControlPanel() && !Landing->GetFrontControlPanel());
//	const_cast<AElevatorLandingDoor*>(Landing)->Destroy();
//
//	// Doors as in the project's Blueprints: 200 wide along X, centered on the actor, scaled in the level.
//	ADestructibleDoor* Wide = Scope.World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform::Identity);
//	FScope::Set(Wide, TEXT("InteractionType"), EDoorInteractionType::ControlPanel);
//	UStaticMeshComponent* Mesh = Wide->FindComponentByClass<UStaticMeshComponent>();
//	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
//	Mesh->SetRelativeScale3D(FVector(2.0, 0.1, 2.0));
//	Wide->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.5, 1.0, 1.0)));
//	const FTransform Front = Wide->GetFrontControlPanel()->GetActorTransform();
//	const FTransform Back = Wide->GetBackControlPanel()->GetActorTransform();
//	TestTrue(TEXT("Front beside the door"), Front.GetLocation().Equals(FVector(180, 5, 10), 0.1) && Front.GetUnitAxis(EAxis::X).Equals(FVector::YAxisVector, 0.01));
//	TestTrue(TEXT("Back beside the door"), Back.GetLocation().Equals(FVector(180, -5, 10), 0.1) && Back.GetUnitAxis(EAxis::X).Equals(-FVector::YAxisVector, 0.01));
//	{
//		// A wall of the level 40 cm in front of the door's surface, then a crate that can move.
//		AStaticMeshActor* Boxes[2];
//		for (int32 Index = 0; Index < 2; ++Index)
//		{
//			const FTransform At(FRotator::ZeroRotator, FVector(180, Index == 0 ? 40 : 70, 10), FVector(0.5, 0.1, 1.0));
//			Boxes[Index] = Scope.World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At);
//			Boxes[Index]->SetMobility(EComponentMobility::Movable); // A static one does not accept a mesh.
//			Boxes[Index]->GetStaticMeshComponent()->SetStaticMesh(Mesh->GetStaticMesh());
//			if (Index == 0) { Boxes[Index]->SetMobility(EComponentMobility::Static); }
//			Boxes[Index]->FinishSpawning(At);
//		}
//		ADestructibleDoor* Covered = Scope.World->SpawnActorDeferred<ADestructibleDoor>(ADestructibleDoor::StaticClass(), FTransform::Identity, nullptr, nullptr,
//			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
//		FScope::Set(Covered, TEXT("InteractionType"), EDoorInteractionType::ControlPanel);
//		UStaticMeshComponent* CoveredMesh = Covered->FindComponentByClass<UStaticMeshComponent>();
//		CoveredMesh->SetStaticMesh(Mesh->GetStaticMesh());
//		CoveredMesh->SetRelativeScale3D(FVector(2.0, 0.1, 2.0));
//		Covered->FinishSpawning(FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(1.5, 1.0, 1.0)));
//		const double Y = Covered->GetFrontControlPanel()->GetActorLocation().Y;
//		TestTrue(FString::Printf(TEXT("On the wall in front, not on the crate (%.1f)"), Y), FMath::IsNearlyEqual(Y, 45.0, 0.1));
//		TestTrue(TEXT("The back is free"), FMath::IsNearlyEqual(Covered->GetBackControlPanel()->GetActorLocation().Y, -5.0, 0.1));
//		Covered->Destroy();
//		for (AStaticMeshActor* Box : Boxes) { Box->Destroy(); }
//	}
//	TestTrue(TEXT("Not scaled"), Front.GetScale3D().Equals(FVector::OneVector, 0.001));
//	Wide->Destroy();
//
//	// A panel placed by hand for a door that keeps its prompt.
//	ADestructibleDoor* Door = Scope.SpawnDoor(EDoorInteractionType::Prompt);
//	const FTransform Place(FVector(20, 130, 120));
//	ADoorControlPanel* Panel = Scope.World->SpawnActorDeferred<ADoorControlPanel>(ADoorControlPanel::StaticClass(), Place);
//	FScope::Set(Panel, TEXT("Door"), TObjectPtr<ADestructibleDoor>(Door));
//	Panel->FinishSpawning(Place);
//	TestTrue(TEXT("The placed panel opens the door"), Scope.Press(Panel->GetOpenButton(), Panel->GetPanel()) && Door->IsDoorOpen());
//	Scope.Tick(4.f);
//	TestTrue(TEXT("The prompt still works"), Scope.LookAt(DoorCenter)->GetCurrentInteractionTarget() == Door);
//	return true;
//}
//
//#endif
