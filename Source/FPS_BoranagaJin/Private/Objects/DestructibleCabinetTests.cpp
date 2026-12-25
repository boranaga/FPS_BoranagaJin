#include "Objects/DestructibleCabinet.h"

#include "Camera/CameraComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DestructibleCabinetTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// 게임 코드가 정상 흐름에서도 Error 로그를 남기므로 로그 대신 검사 결과로만 판정한다.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
	};

	// 원점에 +X를 바라보는 캐비넷(내부 120x120)과 실제 Blueprint 캐릭터가 있는 임시 월드
	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		ADestructibleCabinet* Cabinet = nullptr;

		explicit FScope(const FVector& PlayerLocation = FVector(220.f, 30.f, 95.f), bool bSolidBody = false, float OpenAngle = 90.f)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			SpawnBox(FVector(0, 0, -10), FVector(2000, 2000, 20));
			SpawnBox(FVector(-125, 0, 110), FVector(10, 140, 220));
			SpawnBox(FVector(-62, 65, 110), FVector(115, 10, 220));
			SpawnBox(FVector(-62, -65, 110), FVector(115, 10, 220));

			Cabinet = World->SpawnActorDeferred<ADestructibleCabinet>(ADestructibleCabinet::StaticClass(), FTransform::Identity);
			Find<USceneComponent>(TEXT("DoorPivot"))->SetRelativeLocation(FVector(0, -60, 0));
			SetCube(Find<UStaticMeshComponent>(TEXT("IntactMesh")), FVector(0, 60, 110), FVector(5, 118, 215));
			SetValue<FFloatProperty>(TEXT("OpenAngle"), OpenAngle);
			if (bSolidBody) SetCube(Find<UStaticMeshComponent>(TEXT("CabinetMesh")), FVector(-60, 0, 110), FVector(100, 100, 200));
			Cabinet->FinishSpawning(FTransform::Identity);

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform(PlayerLocation), Params);
			Controller = World->SpawnActor<APlayerController>();
			if (Player) Controller->Possess(Player);
			Controller->SetControlRotation(FRotator(-10, 180, 0));
			Tick(0.5f);
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Find(const TCHAR* Name) const { return CastChecked<T>(Cabinet->GetDefaultSubobjectByName(Name)); }

		template <typename TProperty, typename TValue>
		void SetValue(const TCHAR* Name, TValue Value) const
		{
			CastFieldChecked<TProperty>(Cabinet->GetClass()->FindPropertyByName(Name))->SetPropertyValue_InContainer(Cabinet, Value);
		}

		static void SetCube(UStaticMeshComponent* Mesh, const FVector& Center, const FVector& Size)
		{
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Mesh->SetRelativeLocation(Center);
			Mesh->SetRelativeScale3D(Size / 100.f);
		}

		void SpawnBox(const FVector& Center, const FVector& Size) const
		{
			const FTransform Transform(FRotator::ZeroRotator, Center);
			AStaticMeshActor* Box = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
			Box->SetMobility(EComponentMobility::Movable);
			Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Box->FinishSpawning(Transform);
			Box->SetActorScale3D(Size / 100.f);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.02f)
			{
				++GFrameCounter;
				// 뷰포트가 없으면 카메라가 컨트롤러의 시선을 따라가지 않는다.
				if (Player) Player->GetCameraComponent()->SetWorldRotation(Controller->GetControlRotation());
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}

		void Interact() const { IInteractableInterface::Execute_Interact(Cabinet, Player); }
		bool CanInteract() const { return IInteractableInterface::Execute_CanInteract(Cabinet, Player); }
		bool IsBusy() const { return Cabinet->GetCurrentSequence() != ECabinetSequence::None; }
		double YawError(double Yaw) const { return FMath::Abs(FMath::FindDeltaAngleDegrees(Controller->GetControlRotation().Yaw, Yaw)); }

		bool WaitUntilDone() const
		{
			for (int32 Count = 0; Count < 100 && IsBusy(); ++Count) Tick(0.1f);
			return !IsBusy();
		}
	};
}

#define CABINET_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, DestructibleCabinetTests::FTestBase, "FPS.Cabinet." Name, DestructibleCabinetTests::Flags)

CABINET_TEST(FCabinetEnterExitTest, "EnterMoveExit")
bool FCabinetEnterExitTest::RunTest(const FString& Parameters)
{
	DestructibleCabinetTests::FScope Scope;
	if (!TestNotNull(TEXT("Player"), Scope.Player)) return false;
	UPlayerMovementComponent* Movement = Scope.Player->GetPlayerMovementComponent();
	if (!TestTrue(TEXT("Can enter"), Scope.CanInteract())) return false;
	Scope.Interact();
	if (!TestTrue(TEXT("Entering"), Scope.Cabinet->GetCurrentSequence() == ECabinetSequence::Entering)) return false;
	TestTrue(TEXT("Look locked"), Scope.Controller->IsLookInputIgnored());
	TestTrue(TEXT("Items locked"), Movement->IsGameplayActionBlocked());
	TestFalse(TEXT("No re-entry"), Scope.CanInteract());
	Scope.Tick(0.3f);
	TestFalse(TEXT("Door waits for the hand"), Scope.Cabinet->IsDoorOpen());
	Scope.Tick(1.7f);
	TestTrue(TEXT("Door opening"), Scope.Cabinet->IsDoorOpen());

	if (!TestTrue(TEXT("Enter finished"), Scope.WaitUntilDone())) return false;
	TestTrue(TEXT("Inside"), Scope.Cabinet->IsActorInside(Scope.Player));
	TestTrue(TEXT("Faces the door"), Scope.YawError(0.0) < 1.0);
	TestTrue(TEXT("Door closed"), !Scope.Cabinet->IsDoorOpen() && !Scope.Cabinet->IsDoorMoving());
	TestFalse(TEXT("Look released"), Scope.Controller->IsLookInputIgnored());
	TestFalse(TEXT("Items released"), Movement->IsGameplayActionBlocked());

	// 안에서 자유 이동: 뒤로는 움직이고, 앞으로는 닫힌 문에 막힌다.
	Scope.Tick(0.2f);
	const double Before = Scope.Player->GetActorLocation().X;
	for (int32 Index = 0; Index < 20; ++Index) { Movement->AddInputVector(FVector::BackwardVector); Scope.Tick(0.02f); }
	TestTrue(TEXT("Moves inside"), Scope.Player->GetActorLocation().X < Before - 5.0);
	for (int32 Index = 0; Index < 60; ++Index) { Movement->AddInputVector(FVector::ForwardVector); Scope.Tick(0.02f); }
	TestTrue(TEXT("Closed door blocks"), Scope.Cabinet->IsActorInside(Scope.Player));
	TestTrue(TEXT("Stays on the floor"), Movement->IsGrounded());

	Scope.Controller->SetControlRotation(FRotator(0, 180, 0));
	TestFalse(TEXT("No exit while facing the back"), Scope.CanInteract());
	Scope.Controller->SetControlRotation(FRotator(0, 20, 0));
	if (!TestTrue(TEXT("Can exit"), Scope.CanInteract())) return false;
	Scope.Interact();
	if (!TestTrue(TEXT("Exiting"), Scope.Cabinet->GetCurrentSequence() == ECabinetSequence::Exiting)) return false;
	if (!TestTrue(TEXT("Exit finished"), Scope.WaitUntilDone())) return false;
	TestFalse(TEXT("Outside"), Scope.Cabinet->IsActorInside(Scope.Player));
	TestTrue(TEXT("At OutsidePoint"), FMath::IsNearlyEqual(Scope.Player->GetActorLocation().X, 120.0, 2.0));
	TestTrue(TEXT("Backed out"), Scope.YawError(180.0) < 1.0);
	TestFalse(TEXT("Door closed again"), Scope.Cabinet->IsDoorOpen());
	TestTrue(TEXT("Can enter again"), Scope.CanInteract());
	return true;
}

// 바깥으로 열리는 문: 손이 잡은 뒤에 문이 움직이고, 손은 문이 멈출 때까지 잡은 지점을 따라간다.
CABINET_TEST(FCabinetHandTest, "HandHoldsDoor")
bool FCabinetHandTest::RunTest(const FString& Parameters)
{
	for (const bool bBackOut : { true, false })
	{
		DestructibleCabinetTests::FScope Scope(FVector(220.f, 30.f, 95.f), false, -90.f);
		if (!TestNotNull(TEXT("Player"), Scope.Player)) return false;
		Scope.SetValue<FBoolProperty>(TEXT("bBackOutOnExit"), bBackOut);
		const UPickupMotionComponent* Motion = Scope.Player->GetPickupMotionComponent();

		for (const bool bEnter : { true, false })
		{
			const TCHAR* Name = bEnter ? TEXT("enter") : TEXT("exit");
			Scope.Interact();
			if (!TestTrue(FString::Printf(TEXT("Busy (%s)"), Name), Scope.IsBusy())) return false;
			int32 Moving = 0, Held = 0, Grips = 0;
			double MaxShoulder = 0.0;
			bool bMovedWithoutHand = false, bWasGripped = false, bWasMoving = false;
			for (int32 Frame = 0; Frame < 700 && Scope.IsBusy(); ++Frame)
			{
				Scope.Tick(0.01f);
				const bool bGripped = Motion->IsHandleGripped();
				const bool bMoving = Scope.Cabinet->IsDoorMoving();
				Grips += bGripped && !bWasGripped;
				bMovedWithoutHand |= bMoving && !bWasMoving && !bGripped;
				Moving += bMoving;
				Held += bMoving && bGripped;
				if (bGripped)
				{
					const FVector Shoulder = Scope.Player->GetArmMesh()->GetSocketLocation(Motion->IsRightHand() ? TEXT("upperarm_r") : TEXT("upperarm_l"));
					MaxShoulder = FMath::Max(MaxShoulder, FVector::Dist(Shoulder, Motion->GetItemLocation()));
				}
				bWasGripped = bGripped;
				bWasMoving = bMoving;
			}
			TestFalse(FString::Printf(TEXT("Finished (%s)"), Name), Scope.IsBusy());
			TestEqual(FString::Printf(TEXT("Grips to open and to close (%s)"), Name), Grips, 2);
			TestFalse(FString::Printf(TEXT("Door never starts without the hand (%s)"), Name), bMovedWithoutHand);
			TestTrue(FString::Printf(TEXT("Held while moving %d/%d (%s)"), Held, Moving, Name), Moving > 50 && Held >= Moving - 4);
			TestTrue(FString::Printf(TEXT("Within reach %.1f (%s)"), MaxShoulder, Name), MaxShoulder < 75.0);
			TestFalse(FString::Printf(TEXT("Released (%s)"), Name), Motion->IsPlaying());
			TestTrue(FString::Printf(TEXT("Final view (%s)"), Name), Scope.YawError(bEnter ? 0.0 : 180.0) < 1.0);
			TestEqual(FString::Printf(TEXT("Final side (%s)"), Name), Scope.Cabinet->IsActorInside(Scope.Player), bEnter);
			TestTrue(FString::Printf(TEXT("Final place (%s)"), Name), FMath::IsNearlyEqual(Scope.Player->GetActorLocation().X, bEnter ? -60.0 : 120.0, 2.0));
		}
	}
	{
		// 모션을 끄면 이전처럼 문이 바로 열린다.
		DestructibleCabinetTests::FScope Scope;
		Scope.SetValue<FBoolProperty>(TEXT("bUseHandMotion"), false);
		Scope.Interact();
		Scope.Tick(0.3f);
		TestTrue(TEXT("Opens at once without the motion"), Scope.Cabinet->IsDoorOpen());
		TestFalse(TEXT("No hand"), Scope.Player->GetPickupMotionComponent()->IsPlaying());
		TestTrue(TEXT("Finished without the motion"), Scope.WaitUntilDone() && Scope.Cabinet->IsActorInside(Scope.Player));
	}
	return true;
}

CABINET_TEST(FCabinetRefuseTest, "RefusesInvalidEntry")
bool FCabinetRefuseTest::RunTest(const FString& Parameters)
{
	{
		DestructibleCabinetTests::FScope Scope(FVector(-200.f, 0.f, 95.f));
		TestFalse(TEXT("From behind"), Scope.CanInteract());
	}
	{
		DestructibleCabinetTests::FScope Scope(FVector(220.f, 0.f, 95.f), true);
		Scope.Interact();
		TestFalse(TEXT("Solid body"), Scope.IsBusy());
	}
	{
		DestructibleCabinetTests::FScope Scope(FVector(300.f, 0.f, 95.f));
		Scope.SpawnBox(FVector(200, 0, 100), FVector(20, 200, 200));
		Scope.Interact();
		TestFalse(TEXT("Blocked path"), Scope.IsBusy());
	}
	return true;
}

CABINET_TEST(FCabinetInterruptTest, "Interruptions")
bool FCabinetInterruptTest::RunTest(const FString& Parameters)
{
	{
		DestructibleCabinetTests::FScope Scope;
		Scope.Interact();
		Scope.Tick(0.3f);
		FDamageParams Damage;
		Damage.DamageAmount = 10000.f;
		Scope.Cabinet->ReceiveDamage(Damage);
		TestTrue(TEXT("Door broken"), Scope.Cabinet->IsDead());
		TestTrue(TEXT("Finishes without a door"), Scope.IsBusy() && Scope.WaitUntilDone());
		TestTrue(TEXT("Inside"), Scope.Cabinet->IsActorInside(Scope.Player));
		TestFalse(TEXT("Look released"), Scope.Controller->IsLookInputIgnored());
	}
	{
		DestructibleCabinetTests::FScope Scope;
		Scope.Interact();
		Scope.Tick(0.3f);
		Scope.Player->TeleportTo(FVector(500, 500, 95), FRotator::ZeroRotator);
		Scope.Tick(0.1f);
		TestFalse(TEXT("Teleport cancels"), Scope.IsBusy());
		TestTrue(TEXT("Stays at destination"), FVector::Dist2D(Scope.Player->GetActorLocation(), FVector(500, 500, 0)) < 5.0);
		TestFalse(TEXT("Look released"), Scope.Controller->IsLookInputIgnored());
	}
	{
		DestructibleCabinetTests::FScope Scope;
		Scope.Interact();
		Scope.Tick(0.3f);
		Scope.Cabinet->Destroy();
		TestFalse(TEXT("Destroy releases look"), Scope.Controller->IsLookInputIgnored());
		TestFalse(TEXT("Destroy releases movement"), Scope.Player->GetPlayerMovementComponent()->IsGameplayActionBlocked());
	}
	for (const int32 Case : { 0, 1, 2 })
	{
		// 문을 잡고 있을 때 부서지거나, 순간 이동하거나, 캐비닛이 사라진다.
		DestructibleCabinetTests::FScope Scope(FVector(220.f, 30.f, 95.f), false, -90.f);
		const UPickupMotionComponent* Motion = Scope.Player->GetPickupMotionComponent();
		Scope.Interact();
		for (int32 Frame = 0; Frame < 200 && !Scope.Cabinet->IsDoorMoving(); ++Frame) Scope.Tick(0.01f);
		Scope.Tick(0.2f);
		TestTrue(FString::Printf(TEXT("Holding the door %d"), Case), Motion->IsHandleGripped());
		FDamageParams Damage;
		Damage.DamageAmount = 10000.f;
		if (Case == 0) Scope.Cabinet->ReceiveDamage(Damage);
		if (Case == 1) { Scope.Player->TeleportTo(FVector(500, 500, 95), FRotator::ZeroRotator); Scope.Tick(0.1f); }
		if (Case == 2) Scope.Cabinet->Destroy();
		TestFalse(FString::Printf(TEXT("Lets go %d"), Case), Motion->IsPlaying());
		if (Case == 0) TestTrue(TEXT("Goes on without the door"), Scope.WaitUntilDone() && Scope.Cabinet->IsActorInside(Scope.Player));
	}
	return true;
}

// 실제 Blueprint의 크기로 놓은 문의 구멍이 지정한 높이로 옮겨지고, 문을 벗어나거나 겹치지 않는다.
CABINET_TEST(FCabinetVentTest, "VentHeight")
bool FCabinetVentTest::RunTest(const FString& Parameters)
{
	DestructibleCabinetTests::FScope Scope;
	const FVector Origin(1000.f, 0.f, 50.f);
	ADestructibleCabinet* Cabinet = Scope.World->SpawnActor<ADestructibleCabinet>(LoadClass<ADestructibleCabinet>(nullptr,
		TEXT("/Game/BORANAGA/Objects/Cabinet/BP_DestructibleCabinet.BP_DestructibleCabinet_C")), FTransform(FRotator(0, 90, 0), Origin));
	if (!TestNotNull(TEXT("Cabinet"), Cabinet)) return false;

	for (const TCHAR* Name : { TEXT("IntactMesh"), TEXT("BrokenMesh") })
	{
		UStaticMeshComponent* Mesh = CastChecked<UStaticMeshComponent>(Cabinet->GetDefaultSubobjectByName(Name));
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_DoorL_Vent.SM_Furn_SteelLocker_DoorL_Vent")));
		if (!TestTrue(FString::Printf(TEXT("%s has vents"), Name), Mesh->DoesSocketExist(TEXT("VentUpper")) && Mesh->DoesSocketExist(TEXT("VentLower")))) return false;
		const auto Height = [&](const TCHAR* Socket, int32 Index)
		{
			const FVector Local = Mesh->GetStaticMesh()->FindSocket(Socket)->RelativeLocation;
			const TArray<float>& Data = Mesh->GetCustomPrimitiveData().Data;
			return Data.IsValidIndex(Index) ? Mesh->GetComponentTransform().TransformPosition(Local + FVector(0, 0, Data[Index])).Z - Origin.Z : -1.0;
		};
		const auto Check = [&](float Upper, float Lower, double ExpectedUpper, double ExpectedLower)
		{
			Cabinet->SetVentHeights(Upper, Lower);
			TestEqual(FString::Printf(TEXT("%s upper %.0f"), Name, Upper), Height(TEXT("VentUpper"), 0), ExpectedUpper, 0.1);
			TestEqual(FString::Printf(TEXT("%s lower %.0f"), Name, Lower), Height(TEXT("VentLower"), 1), ExpectedLower, 0.1);
		};
		Check(160.f, 31.f, 160.0, 31.0);
		Check(120.f, 60.f, 120.0, 60.0);
		// 문은 4.9~225.1cm이고, 묶음 중심은 문 끝에서 9.9cm, 서로 19.8cm 이상 떨어진다.
		Check(500.f, -500.f, 215.2, 14.8);
		Check(100.f, 150.f, 100.0, 80.2);
	}
	return true;
}

#endif
