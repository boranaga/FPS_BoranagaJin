// FPS.EnemyAI.Traversal.*: Enemies on ladders (Docs/EnemyTraversal_Design.md).

#include "../../../Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "AIController.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Animations/EnemyAnimInstance.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalPoint.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemySurfaceGraphSubsystem.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "HAL/IConsoleManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "Items/Projectile/Projectile.h"
#include "Objects/DestructibleLadder.h"
#include "Objects/DestructibleLight.h"
#include "Camera/CameraComponent.h"
#include "Characters/BurnStatusComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Items/Weapons/Weapon.h"
#include "Objects/Fire/FireZone.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "SoundSystem/SoundData.h"
#include "TimerManager.h"

#define TRAVERSAL_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.EnemyAI.Traversal." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace TraversalTests
{
	using namespace ThrowableTests;

	constexpr float LadderX = 500.f;

	/** A ladder at X = 500 from the floor to an upper floor that begins right behind it. No stairs. */
	struct FLadderWorld
	{
		const FScope Scope;
		ADestructibleLadder* Ladder = nullptr;
		float Height = 600.f;

		explicit FLadderWorld(float InHeight = 600.f, const FVector& PlayerLocation = FVector(-4000.f, 4000.f, 0.f), TFunctionRef<void(const FScope&)> Build = [](const FScope&) {})
			: Scope(PlayerLocation), Height(InHeight)
		{
			Scope.SpawnBox(FVector(LadderX + 510.f, 0.f, FloorZ + Height - 10.f), FVector(1000.f, 1400.f, 20.f));
			Build(Scope);
			UClass* Class = LoadClass<ADestructibleLadder>(nullptr, TEXT("/Game/BORANAGA/Objects/Ladder/BP_DestructibleLadder.BP_DestructibleLadder_C"));
			const FTransform Transform(FVector(LadderX, 0.f, FloorZ));
			Ladder = Scope.World->SpawnActorDeferred<ADestructibleLadder>(Class, Transform);
			*FindFProperty<FBoolProperty>(Class, TEXT("bFitToHeight"))->ContainerPtrToValuePtr<bool>(Ladder) = true;
			*FindFProperty<FFloatProperty>(Class, TEXT("UpperFloorHeight"))->ContainerPtrToValuePtr<float>(Ladder) = Height;
			Ladder->FinishSpawning(Transform);
			BuildNavigation(Scope);
			TickWithNavigation(Scope, 0.5f, [] {});
		}

		float UpperZ() const { return FloorZ + Height; }

		AEnemyBase* SpawnMonster(const FVector& Location, float Yaw = 0.f) const
		{
			AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, Yaw, 0.f), Location));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			return Enemy;
		}

		/** Looks at the ladder and gets on. */
		bool PutPlayerOnLadder() const
		{
			if (!Scope.Player->GetController()) { Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity)->Possess(Scope.Player); }
			Scope.Player->GetController()->SetControlRotation(FRotator::ZeroRotator);
			Scope.Tick(0.3f);
			return Scope.Player->GetPlayerMovementComponent()->TryGrabLadder(Ladder);
		}
	};

	FEnemyTraversalSettings& Settings(AEnemyBase* Enemy)
	{
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		return *FindFProperty<FStructProperty>(State->GetClass(), TEXT("Traversal"))->ContainerPtrToValuePtr<FEnemyTraversalSettings>(State);
	}

	float FeetZ(const AEnemyBase* Enemy) { return Enemy->GetNavAgentLocation().Z; }

	/** The body does not pass through the ladder world: neither jumps nor stands in the upper floor. */
	struct FWatch
	{
		FVector Last;
		float Fastest = 0.f, Highest = -BIG_NUMBER, Lowest = BIG_NUMBER, Hung = 0.f;
		bool bHung = false, bInFloor = false;
		void Look(const FLadderWorld& Test, const AEnemyBase* Enemy)
		{
			const FVector Now = Enemy->GetActorLocation();
			if (bHung || Hung > 0.f) { Fastest = FMath::Max(Fastest, FVector::Dist(Now, Last) / 0.05f); }
			Last = Now;
			bHung = Enemy->GetTraversalComponent()->IsMoving();
			Hung += bHung ? 0.05f : 0.f;
			Highest = FMath::Max(Highest, FeetZ(Enemy));
			Lowest = FMath::Min(Lowest, FeetZ(Enemy));
			const float Radius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(), Half = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			bInFloor |= Now.X + Radius > LadderX + 11.f && FMath::Abs(Now.Z - (Test.UpperZ() - 10.f)) < Half + 8.f;
		}
	};

	void Hit(AEnemyBase* Enemy, const FScope& Scope, float Amount)
	{
		FDamageParams Damage;
		Damage.DamageAmount = Amount;
		Damage.DamageType = EGameDamageType::Melee;
		Damage.DamageCauser = Scope.Player;
		Enemy->ReceiveDamage(Damage);
	}

	/** Goes to the ladder on patrol until it hangs at least this high. */
	AEnemyBase* PutEnemyOnLadder(const FLadderWorld& Test, float Above)
	{
		AEnemyBase* Enemy = SpawnPatrol(Test.Scope, FVector(200.f, 0.f, 20.f), FVector(LadderX + 600.f, 0.f, Test.UpperZ()));
		for (int32 Index = 0; Index < 60 && !(Enemy->GetTraversalComponent()->IsMoving() && FeetZ(Enemy) >= FloorZ + Above); ++Index) { TickWithNavigation(Test.Scope, 0.25f, [] {}); }
		return Enemy;
	}

	/** Chases the player on the ladder, which it sees as long as bSees. */
	struct FPursuit
	{
		FLadderWorld World;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UPlayerMovementComponent* Movement = nullptr;
		bool bSees = false;
		float PlayerInput = 0.f;
		FString Log, Last;
		float Time = 0.f;
		/** Done to the player. */
		float Damage = 0.f;

		FPursuit(EEnemyLadderPursuit Mode, const FVector& PlayerAt, const FVector& EnemyAt) : World(600.f, PlayerAt)
		{
			Movement = World.Scope.Player->GetPlayerMovementComponent();
			Enemy = World.SpawnMonster(EnemyAt);
			State = Enemy->GetStateMachineComponent();
			World.Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController());
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(State) = false;
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			Settings(Enemy).LadderPursuit = Mode;
		}

		void Chase()
		{
			bSees = true;
			State->SetTarget(World.Scope.Player);
			State->OnTargetFound();
			State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		}

		void Run(float Seconds, TFunctionRef<void()> Each = [] {})
		{
			TickWithNavigation(World.Scope, Seconds, [&]
			{
				if (bSees)
				{
					State->SetTarget(World.Scope.Player);
					if (!State->IsTargetCurrentlyVisible()) { State->OnTargetFound(); }
				}
				// The player outlives the test.
				UHealthComponent* Health = World.Scope.Player->FindComponentByClass<UHealthComponent>();
				Damage += Health->GetMaxHealth() - Health->GetCurrentHealth();
				Health->LoadHealthSaveData(Health->GetMaxHealth());
				Movement->SetMovementInputVector(FVector2D(0.f, PlayerInput));
				Time += 0.05f;
				const FString Now = StateName(Enemy) + TEXT(" ") + State->DescribeTraversal().Left(12) + (Movement->IsOnLadder() ? FString::Printf(TEXT(" P%d r%d"), static_cast<int32>(Movement->GetLadderPhase()), Movement->GetLadderRung()) : FString());
				if (Now != Last)
				{
					Last = Now;
					const FVector At = Enemy->GetActorLocation();
					Log += FString::Printf(TEXT(" | %.1f %s (%.0f %.0f %.0f) player feet %.0f"), Time, *Now, At.X, At.Y, FeetZ(Enemy), PlayerFeet());
				}
				Each();
			});
		}

		float PlayerFeet() const { return World.Scope.Player->GetActorLocation().Z - World.Scope.Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }
		float EnemyHead() const { return Enemy->GetActorLocation().Z + Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }
		/** Climbs until the feet are this high above the lower floor. */
		void ClimbPlayer(float Above)
		{
			PlayerInput = 1.f;
			for (int32 Index = 0; Index < 400 && Movement->IsOnLadder() && PlayerFeet() < FloorZ + Above; ++Index) { Run(0.05f); }
			if (Movement->IsOnLadder() && PlayerFeet() < FloorZ + Above)
			{
				FHitResult Hit;
				const FVector At = World.Scope.Player->GetActorLocation();
				FCollisionQueryParams Params;
				Params.AddIgnoredActor(World.Scope.Player);
				Params.AddIgnoredActor(World.Ladder);
				const UCapsuleComponent* Capsule = World.Scope.Player->GetCapsuleComponent();
				World.Scope.World->SweepSingleByProfile(Hit, At, At + FVector(0, 0, 35), FQuat::Identity, Capsule->GetCollisionProfileName(), FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f), Params);
				Log += FString::Printf(TEXT(" STUCK by %s pen %d at %s, enemy %s, input %s dead %d action %d"), *GetNameSafe(Hit.GetActor()), Hit.bStartPenetrating, *At.ToCompactString(), *Enemy->GetActorLocation().ToCompactString(), *Movement->GetMovementInputVector().ToString(), World.Scope.Player->IsDead(), (int32)Movement->GetActionState());
			}
			PlayerInput = 0.f;
			Run(0.05f);
		}
	};
}

TRAVERSAL_TEST(FEnemyTraversalSettingsTest, "Settings")
bool FEnemyTraversalSettingsTest::RunTest(const FString& Parameters)
{
	FEnemyTraversalSettings Bad;
	Bad.LadderSpeed = NAN;
	Bad.LadderStandOff = 0.f;
	Bad.FallDamageThreshold = 4.f;
	Bad.JumpMaxDrop = -1.f;
	Bad.MantleMaxHeight = NAN;
	Bad.CrouchHeight = 0.f;
	Bad.ClimbSpeed = Bad.CrawlSpeed = Bad.CrawlChaseSpeed = 0.f;
	Bad.CrouchSpeedScale = NAN;
	Bad.Validate();
	const FEnemyTraversalSettings Good;
	TestEqual(TEXT("Speed"), Bad.LadderSpeed, Good.LadderSpeed);
	TestEqual(TEXT("Stand-off"), Bad.LadderStandOff, Good.LadderStandOff);
	TestEqual(TEXT("Threshold"), Bad.FallDamageThreshold, Good.FallDamageThreshold);
	TestTrue(TEXT("Mantle and jump"), Bad.JumpMaxDrop == Good.JumpMaxDrop && Bad.MantleMaxHeight == Good.MantleMaxHeight);
	TestTrue(TEXT("Crouch"), Bad.CrouchHeight == Good.CrouchHeight && Bad.CrouchSpeedScale == Good.CrouchSpeedScale && Bad.ClimbSpeed == Good.ClimbSpeed && Bad.CrawlSpeed == Good.CrawlSpeed && Bad.CrawlChaseSpeed == Good.CrawlChaseSpeed);
	TestTrue(TEXT("Defaults the user chose"), Good.LadderPursuit == EEnemyLadderPursuit::WaitForPlayer && Good.SurfacePathMode == EEnemySurfacePathMode::Planned);
	const UClass* Monster = LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C"));
	TestTrue(TEXT("The Enemy of the game has the new movement"), Monster && Monster->GetDefaultObject<AEnemyBase>()->GetCharacterMovement()->IsA<UEnemyMovementComponent>());
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalPatrolTest, "Patrol")
bool FEnemyTraversalPatrolTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	for (const float Height : { 400.f, 600.f })
	{
		for (const bool bUp : { true, false })
		{
			const FLadderWorld Test(Height);
			const FVector Low(200.f, 0.f, FloorZ), High(LadderX + 600.f, 0.f, Test.UpperZ());
			AEnemyBase* Enemy = SpawnPatrol(Test.Scope, (bUp ? Low : High) + FVector(0.f, 0.f, 120.f), bUp ? High : Low);
			FWatch Watch;
			float Arrived = -1.f, Time = 0.f;
			bool bMovedAway = false, bWasReserved = false;
			TickWithNavigation(Test.Scope, 35.f, [&]
			{
				Time += 0.05f;
				Watch.Look(Test, Enemy);
				if (Watch.bHung)
				{
					bMovedAway |= FMath::Abs(Enemy->GetActorLocation().Y) > 60.f;
					bWasReserved |= Test.Ladder->GetClimber() == Enemy;
				}
				if (Arrived < 0.f && FVector::Dist2D(Enemy->GetActorLocation(), bUp ? High : Low) < 150.f && FMath::Abs(FeetZ(Enemy) - (bUp ? High.Z : Low.Z)) < 10.f) { Arrived = Time; }
			});
			const FString Name = FString::Printf(TEXT("%.0f %s: "), Height, bUp ? TEXT("up") : TEXT("down"));
			AddInfo(FString::Printf(TEXT("%shung %.1fs, arrived %.1fs, fastest %.0f cm/s, feet %.0f..%.0f"), *Name, Watch.Hung, Arrived, Watch.Fastest, Watch.Lowest, Watch.Highest));
			TestTrue(Name + TEXT("climbed"), Watch.Hung > 3.f);
			TestTrue(Name + TEXT("arrived"), Arrived > 0.f);
			TestFalse(Name + TEXT("not through the upper floor"), Watch.bInFloor);
			TestFalse(Name + TEXT("stays at the ladder"), bMovedAway);
			TestTrue(Name + TEXT("no jump"), Watch.Fastest < 700.f);
			TestTrue(Name + TEXT("one climber"), bWasReserved && Test.Ladder->GetClimber() == nullptr);
			TestTrue(Name + TEXT("walks again"), Enemy->GetCharacterMovement()->IsMovingOnGround());
		}
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalRefusedTest, "Refused")
bool FEnemyTraversalRefusedTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	{
		const FLadderWorld Test;
		AEnemyBase* Enemy = SpawnPatrol(Test.Scope, FVector(200.f, 0.f, 20.f), FVector(LadderX + 600.f, 0.f, Test.UpperZ()));
		Settings(Enemy).bEnableLadder = false;
		TickWithNavigation(Test.Scope, 8.f, [&] { TestFalse(TEXT("Off: never climbs"), Enemy->GetTraversalComponent()->IsHanging()); });
	}
	{
		// A box on the way: does not even start, and does not stand in front of the ladder for ever.
		const FLadderWorld Test(600.f, FVector(-4000.f, 4000.f, 0.f), [](const FScope& Scope) { Scope.SpawnBox(FVector(LadderX - 60.f, 0.f, 350.f), FVector(60.f, 60.f, 20.f)); });
		AEnemyBase* Enemy = SpawnPatrol(Test.Scope, FVector(200.f, 0.f, 20.f), FVector(LadderX + 600.f, 0.f, Test.UpperZ()));
		bool bHung = false;
		TickWithNavigation(Test.Scope, 8.f, [&] { bHung |= Enemy->GetTraversalComponent()->IsHanging(); });
		TestFalse(TEXT("Blocked way: stays on the floor"), bHung);
		TestTrue(TEXT("Tried it"), Enemy->GetTraversalComponent()->IsWayBlocked(Test.Ladder));
		TestFalse(TEXT("Does not wait"), Enemy->GetStateMachineComponent()->IsWaitingAtLadder());
		TestNull(TEXT("Free for others"), Test.Ladder->GetClimber());
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalFallTest, "Fall")
bool FEnemyTraversalFallTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	enum { Broken, LittleDamage, SlowDamage, MuchDamage, Launched, Flashed, Pulled, Died, Count };
	const TCHAR* CaseNames[] = { TEXT("broken"), TEXT("14 percent"), TEXT("twice 10 percent, slowly"), TEXT("twice 8 percent"), TEXT("launched"), TEXT("flash"), TEXT("pulled"), TEXT("died") };
	for (int32 Case = 0; Case < Count; ++Case)
	{
		const FString Name = FString(CaseNames[Case]) + TEXT(": ");
		const FLadderWorld Test;
		AEnemyBase* Enemy = PutEnemyOnLadder(Test, 200.f);
		UEnemyTraversalComponent* Traversal = Enemy->GetTraversalComponent();
		if (!TestTrue(Name + TEXT("on the ladder"), Traversal->IsMoving())) { continue; }
		const float MaxHealth = Enemy->GetHealthComponent()->GetMaxHealth();
		switch (Case)
		{
		case Broken: { FDamageParams Damage; Damage.DamageAmount = 100000.f; Damage.DamageType = EGameDamageType::Explosion; Damage.bCanForceDamage = true; Test.Ladder->ReceiveDamage(Damage); break; }
		case LittleDamage: Hit(Enemy, Test.Scope, MaxHealth * 0.14f); break;
		case SlowDamage: Hit(Enemy, Test.Scope, MaxHealth * 0.1f); TickWithNavigation(Test.Scope, 1.2f, [] {}); Hit(Enemy, Test.Scope, MaxHealth * 0.1f); break;
		case MuchDamage: Hit(Enemy, Test.Scope, MaxHealth * 0.08f); TickWithNavigation(Test.Scope, 0.3f, [] {}); Hit(Enemy, Test.Scope, MaxHealth * 0.08f); break;
		case Launched: Enemy->LaunchCharacter(FVector(-300.f, 0.f, 100.f), true, true); break;
		case Flashed: Enemy->GetStateMachineComponent()->ApplyFlashBlind(1.f, true); break;
		case Pulled: Enemy->AddActorWorldOffset(FVector(-40.f, 0.f, 0.f)); break;
		case Died: Hit(Enemy, Test.Scope, MaxHealth * 2.f); break;
		default: break;
		}
		bool bFell = false, bStaggered = false, bLanded = false;
		TickWithNavigation(Test.Scope, 2.5f, [&]
		{
			bFell |= Enemy->GetCharacterMovement()->IsFalling();
			bStaggered |= Enemy->GetStateMachineComponent()->IsHitStaggering();
			// Later it may climb again.
			bLanded |= !Traversal->IsHanging() && FMath::Abs(FeetZ(Enemy) - FloorZ) < 10.f;
		});
		const bool bShouldFall = Case != LittleDamage && Case != SlowDamage;
		TestEqual(Name + TEXT("falls"), bFell, bShouldFall);
		TestEqual(Name + TEXT("staggers"), bStaggered, Case == MuchDamage);
		if (!bShouldFall)
		{
			TestTrue(Name + TEXT("still climbs"), Traversal->IsMoving() || FeetZ(Enemy) > 400.f);
			continue;
		}
		TestTrue(Name + TEXT("on the lower floor"), bLanded);
		TestTrue(Name + TEXT("ladder free"), Test.Ladder->GetClimber() == nullptr || Traversal->IsMoving());
		if (Case == Died)
		{
			TestEqual(Name + TEXT("the body lies still"), static_cast<int32>(Enemy->GetCharacterMovement()->MovementMode), static_cast<int32>(MOVE_None));
			TestEqual(Name + TEXT("without collision"), static_cast<int32>(Enemy->GetCapsuleComponent()->GetCollisionEnabled()), static_cast<int32>(ECollisionEnabled::NoCollision));
			TestEqual(Name + TEXT("state"), StateName(Enemy), FString(TEXT("Dead")));
		}
		else if (Case == Broken)
		{
			TickWithNavigation(Test.Scope, 5.f, [&] { TestFalse(Name + TEXT("does not climb a broken ladder"), Traversal->IsHanging()); });
		}
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalHeldTest, "HeldTransition")
bool FEnemyTraversalHeldTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FLadderWorld Test;
	AEnemyBase* Enemy = PutEnemyOnLadder(Test, 100.f);
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	if (!TestTrue(TEXT("On the ladder"), State->IsTraversing())) { return false; }
	TestFalse(TEXT("Idle waits"), State->RequestStateTransition(EEnemyStateType::Idle, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Strategy));
	TestFalse(TEXT("Investigate waits"), State->RequestStateTransition(EEnemyStateType::Investigate, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat));
	TestFalse(TEXT("Search waits, but is less urgent"), State->RequestStateTransition(EEnemyStateType::Search, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Strategy));
	TestEqual(TEXT("Still on patrol"), StateName(Enemy), FString(TEXT("Patrol")));
	AAIController* Controller = Cast<AAIController>(Enemy->GetController());
	TestTrue(TEXT("Cannot walk now"), Controller->MoveToLocation(FVector::ZeroVector) == EPathFollowingRequestResult::Failed);
	const int32 Before = State->GetTransitionLog().Num();
	EEnemyStateType First = EEnemyStateType::Patrol;
	TickWithNavigation(Test.Scope, 20.f, [&]
	{
		for (int32 Index = State->GetTransitionLog().Num() - Before - 1; Index >= 0 && First == EEnemyStateType::Patrol; --Index)
		{
			if (const FEnemyTransitionRecord* Record = State->GetTransitionLog().GetRecent(Index); Record && Record->bAccepted) { First = Record->To; }
		}
	});
	TestTrue(TEXT("On the floor the most urgent one comes"), First == EEnemyStateType::Investigate);
	TestTrue(TEXT("It finished the climb first"), Enemy->GetTraversalComponent()->GetLastEnd() == EEnemyTraversalEnd::Arrived);
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalTwoTest, "OneAtATime")
bool FEnemyTraversalTwoTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FLadderWorld Test(400.f);
	AEnemyBase* Enemies[] = { SpawnPatrol(Test.Scope, FVector(250.f, 60.f, 20.f), FVector(LadderX + 700.f, 200.f, Test.UpperZ())), SpawnPatrol(Test.Scope, FVector(50.f, -60.f, 20.f), FVector(LadderX + 700.f, -200.f, Test.UpperZ())) };
	for (AEnemyBase* Enemy : Enemies) { Settings(Enemy).LadderWaitTime = 30.f; }
	bool bBoth = false, bWaited = false;
	FString Log, Last;
	float Time = 0.f;
	TickWithNavigation(Test.Scope, 50.f, [&]
	{
		Time += 0.05f;
		FString Now;
		for (const AEnemyBase* Enemy : Enemies) { Now += FString::Printf(TEXT("[%s %s %.0f %.0f]"), *StateName(Enemy), *Enemy->GetStateMachineComponent()->DescribeTraversal().Left(10), FMath::GridSnap(Enemy->GetActorLocation().X, 100.0), Enemy->GetVelocity().Size2D() > 5.f ? 1.f : 0.f); }
		if (Now != Last) { Last = Now; Log += FString::Printf(TEXT(" %.1f %s"), Time, *Now); }
		bBoth |= Enemies[0]->GetTraversalComponent()->IsMoving() && Enemies[1]->GetTraversalComponent()->IsMoving();
		for (const AEnemyBase* Enemy : Enemies) { bWaited |= Enemy->GetStateMachineComponent()->IsWaitingAtLadder(); }
	});
	AddInfo(TEXT("run ") + Log);
	TestFalse(TEXT("Never both"), bBoth);
	TestTrue(TEXT("The second one waits"), bWaited);
	for (const AEnemyBase* Enemy : Enemies) { TestTrue(FString::Printf(TEXT("Both get up (feet %.0f)"), FeetZ(Enemy)), FeetZ(Enemy) > Test.UpperZ() - 10.f); }
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalWaitTest, "WaitForPlayer")
bool FEnemyTraversalWaitTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	FPursuit Test(EEnemyLadderPursuit::WaitForPlayer, FVector(LadderX - 60.f, 0.f, 0.f), FVector(-300.f, 0.f, 25.f));
	Test.Run(0.3f);
	if (!TestTrue(TEXT("Player on the ladder"), Test.World.PutPlayerOnLadder())) { return false; }
	Test.ClimbPlayer(100.f);
	Test.Chase();
	const float Damage = Test.Damage;
	bool bHung = false;
	Test.Run(4.f, [&] { bHung |= Test.State->IsTraversing(); });
	TestTrue(TEXT("Attacks the player in reach from the floor"), Test.Damage > Damage);
	TestTrue(TEXT("At the foot of the ladder"), Test.State->IsWaitingAtLadder());
	Test.ClimbPlayer(400.f);
	const float Damage2 = Test.Damage;
	Test.Run(3.f, [&] { bHung |= Test.State->IsTraversing(); });
	TestEqual(TEXT("Out of reach: no attack"), Test.Damage, Damage2);
	TestFalse(TEXT("Does not climb while the player is on the ladder"), bHung);

	// The player reaches the upper floor and goes on.
	Test.PlayerInput = 1.f;
	float OffAt = -1.f, OnAt = -1.f, Time = 0.f;
	Test.Run(25.f, [&]
	{
		Time += 0.05f;
		if (OffAt < 0.f && !Test.Movement->IsOnLadder()) { OffAt = Time; }
		if (OnAt < 0.f && Test.State->IsTraversing())
		{
			OnAt = Time;
			Test.PlayerInput = 0.f;
			Test.World.Scope.Player->SetActorLocation(FVector(LadderX + 700.f, 0.f, Test.World.UpperZ() + 100.f));
		}
	});
	AddInfo(FString::Printf(TEXT("player off at %.2f, Enemy on at %.2f, feet %.0f, %s, player at %s"), OffAt, OnAt, FeetZ(Test.Enemy), *StateName(Test.Enemy), *Test.World.Scope.Player->GetActorLocation().ToCompactString()));
	TestTrue(TEXT("Climbs after the player got off"), OffAt > 0.f && OnAt >= OffAt + 0.4f && OnAt < OffAt + 4.f);
	TestTrue(TEXT("Gets up"), FeetZ(Test.Enemy) > Test.World.UpperZ() - 10.f);

	AddInfo(TEXT("run") + Test.Log);

	// The other way round: the Enemy stands on the upper floor, and the player goes down.
	FPursuit Above(EEnemyLadderPursuit::WaitForPlayer, FVector(LadderX - 60.f, 0.f, 0.f), FVector(LadderX + 300.f, 0.f, 525.f));
	Above.Run(0.3f);
	Above.World.PutPlayerOnLadder();
	Above.ClimbPlayer(300.f);
	Above.Chase();
	bool bWaitedAbove = false;
	Above.Run(3.f, [&] { bWaitedAbove |= Above.State->IsWaitingAtLadder(); });
	Above.Movement->LetGoOfLadder();
	Above.World.Scope.Player->SetActorLocation(FVector(-200.f, 0.f, 0.f));
	Above.Run(20.f);
	AddInfo(TEXT("run above") + Above.Log.Right(500));
	TestTrue(TEXT("Waits at the upper end"), bWaitedAbove);
	TestTrue(TEXT("Comes down after the player"), FMath::Abs(FeetZ(Above.Enemy) - FloorZ) < 10.f);

	// Too long out of reach: gives up.
	FPursuit Long(EEnemyLadderPursuit::WaitForPlayer, FVector(LadderX - 60.f, 0.f, 0.f), FVector(200.f, 0.f, 25.f));
	Long.Run(0.3f);
	Long.World.PutPlayerOnLadder();
	Long.ClimbPlayer(400.f);
	Long.Chase();
	Long.Run(9.f);
	AddInfo(TEXT("run") + Long.Log);
	TestTrue(TEXT("Gives the ladder up after a while"), Long.Enemy->GetTraversalComponent()->IsWayBlocked(Long.World.Ladder));
	TestFalse(TEXT("And goes on"), Long.State->IsWaitingAtLadder());
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalFollowTest, "FollowAndAttack")
bool FEnemyTraversalFollowTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	for (const bool bJumpsOff : { false, true })
	{
		FPursuit Test(EEnemyLadderPursuit::FollowAndAttack, FVector(LadderX - 60.f, 0.f, 0.f), FVector(200.f, 0.f, 25.f));
		Test.Run(0.3f);
		if (!TestTrue(TEXT("Player on the ladder"), Test.World.PutPlayerOnLadder())) { return false; }
		Test.ClimbPlayer(400.f);
		Test.Chase();
		const float Damage = Test.Damage;
		float Closest = BIG_NUMBER;
		bool bHung = false;
		Test.Run(7.f, [&]
		{
			bHung |= Test.State->IsTraversing();
			Closest = FMath::Min(Closest, Test.PlayerFeet() - Test.EnemyHead());
		});
		AddInfo(TEXT("run") + Test.Log);
		AddInfo(FString::Printf(TEXT("closest %.0f cm, damage %.0f"), Closest, Test.Damage - Damage));
		TestTrue(TEXT("Climbs behind the player"), bHung);
		TestTrue(TEXT("Attacks the feet"), Test.Damage > Damage);
		TestTrue(TEXT("Not into the player"), Closest > -5.f);
		TestTrue(TEXT("Player still on the ladder"), Test.Movement->IsOnLadder());
		if (bJumpsOff)
		{
			Test.Movement->LetGoOfLadder();
			Test.World.Scope.Player->SetActorLocation(FVector(0.f, 0.f, 0.f));
			Test.Run(3.f);
			TestFalse(TEXT("Comes down after the player"), Test.State->IsTraversing());
			TestTrue(TEXT("On the lower floor"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 10.f);
		}
		else
		{
			Test.PlayerInput = 1.f;
			for (int32 Index = 0; Index < 400 && Test.Movement->IsOnLadder(); ++Index) { Test.Run(0.05f); }
			Test.PlayerInput = 0.f;
			// The player stays right at the top.
			const float AtTop = Test.Damage;
			Test.Run(10.f);
			TestTrue(TEXT("Attacks the player at the end of the ladder"), Test.Damage > AtTop && Test.State->IsTraversing());
			Test.World.Scope.Player->SetActorLocation(FVector(LadderX + 700.f, 0.f, Test.World.UpperZ() + 100.f));
			Test.Run(8.f);
			AddInfo(TEXT("run late") + Test.Log.Right(400));
			TestTrue(TEXT("Follows to the upper floor"), FeetZ(Test.Enemy) > Test.World.UpperZ() - 10.f);
		}
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalPoseTest, "Pose")
bool FEnemyTraversalPoseTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FLadderWorld Test;
	AEnemyBase* Enemy = Test.SpawnMonster(FVector(LadderX - 90.f, 0.f, 25.f));
	Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
	Test.Scope.Tick(0.5f);
	UEnemyTraversalComponent* Traversal = Enemy->GetTraversalComponent();
	const UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Enemy->GetMesh()->GetAnimInstance());
	if (!TestNotNull(TEXT("Animation"), Anim) || !TestTrue(TEXT("Starts"), Traversal->StartLadder(Test.Ladder, true, 60.f))) { return false; }
	float Worst[4] = {}, Sum[4] = {};
	int32 Samples = 0;
	const USkeletalMeshComponent* Mesh = Enemy->GetMesh();
	for (int32 Frame = 0; Frame < 600 && Traversal->IsMoving(); ++Frame)
	{
		Test.Scope.Tick(1.f / 30.f, 1.f / 30.f);
		const FEnemyClimbPose& Pose = Anim->GetClimbPose();
		if (!Traversal->IsMoving() || Pose.Weight < 1.f || Pose.Limbs[2].Weight < 1.f || Traversal->GetLadderPose().Climb.Direction == 0) { continue; }
		++Samples;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float Miss = FVector::Dist(Mesh->GetBoneLocation(Pose.Limbs[Index].Bones[2]), Mesh->GetComponentTransform().TransformPosition(Pose.Limbs[Index].Target));
			Worst[Index] = FMath::Max(Worst[Index], Miss);
			Sum[Index] += Miss;
		}
	}
	AddInfo(FString::Printf(TEXT("%d frames, worst miss: hands %.1f %.1f, feet %.1f %.1f; mean %.1f %.1f %.1f %.1f"), Samples, Worst[0], Worst[1], Worst[2], Worst[3],
		Sum[0] / Samples, Sum[1] / Samples, Sum[2] / Samples, Sum[3] / Samples));
	TestTrue(TEXT("Enough frames"), Samples > 100);
	for (int32 Index = 0; Index < 4; ++Index) { TestTrue(FString::Printf(TEXT("Limb %d holds the ladder"), Index), Worst[Index] < 9.f); }
	Test.Scope.Tick(0.5f);
	TestEqual(TEXT("Off after the ladder"), Anim->GetClimbPose().Weight, 0.f);
	return true;
}

namespace TraversalTests
{
	/** Two places joined by one link. Without the link there is no way, or only a very long one. */
	struct FLinkWorld
	{
		const FScope Scope;
		AEnemyTraversalLink* Link = nullptr;
		AEnemyBase* Enemy = nullptr;
		FVector Goal;

		FLinkWorld(EEnemyTraversalLinkType Type, const FVector& Start, const FVector& End, const FVector& Spawn, const FVector& InGoal, TFunctionRef<void(const FScope&)> Build, bool bBackward = true, AActor* Support = nullptr)
			: Scope(FVector(-4000.f, 4000.f, 0.f)), Goal(InGoal)
		{
			Build(Scope);
			const FTransform Transform(Start);
			Link = Scope.World->SpawnActorDeferred<AEnemyTraversalLink>(AEnemyTraversalLink::StaticClass(), Transform);
			Link->Setup(Type, End, true, bBackward);
			Link->FinishSpawning(Transform);
			BuildNavigation(Scope);
			TickWithNavigation(Scope, 0.5f, [] {});
			// The monster of the game with its real size, 240 cm.
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(Spawn + FVector(0.f, 0.f, 122.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			AEnemyPatrolPoint* Point = Scope.Spawn<AEnemyPatrolPoint>(AEnemyPatrolPoint::StaticClass(), FTransform::Identity);
			Point->SetRootComponent(NewObject<USceneComponent>(Point));
			Point->SetActorLocation(Goal);
			TArray<AEnemyPatrolPoint*>& Points = *FindFProperty<FArrayProperty>(State->GetClass(), TEXT("PatrolPoints"))->ContainerPtrToValuePtr<TArray<AEnemyPatrolPoint*>>(State);
			Points.Reset();
			Points.Add(Point);
			State->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death);
		}

		struct FResult
		{
			float Moved = 0.f, Arrived = -1.f, Fastest = 0.f, Highest = -BIG_NUMBER;
			bool bFell = false, bInside = false;
		};

		FResult Run(float Seconds)
		{
			FResult Result;
			float Time = 0.f;
			FVector Last = Enemy->GetActorLocation();
			TickWithNavigation(Scope, Seconds, [&]
			{
				Time += 0.05f;
				const UEnemyTraversalComponent* Mover = Enemy->GetTraversalComponent();
				Result.bFell |= Mover->IsFalling();
				if (Mover->IsMoving())
				{
					Result.Moved += 0.05f;
					Result.Fastest = FMath::Max(Result.Fastest, FVector::Dist(Enemy->GetActorLocation(), Last) / 0.05f);
					Result.Highest = FMath::Max(Result.Highest, FeetZ(Enemy));
				}
				Last = Enemy->GetActorLocation();
				const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
				FCollisionQueryParams Params;
				Params.AddIgnoredActor(Enemy);
				Result.bInside |= Scope.World->OverlapBlockingTestByChannel(Last, FQuat::Identity, Capsule->GetCollisionObjectType(),
					FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 3.f, Capsule->GetScaledCapsuleHalfHeight() - 3.f), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
				if (Result.Arrived < 0.f && FVector::Dist2D(Last, Goal) < 150.f && FMath::Abs(FeetZ(Enemy) - Goal.Z) < 10.f && !Mover->IsHanging()) { Result.Arrived = Time; }
			});
			return Result;
		}

		/** Runs until it is on the way, in the given piece. */
		bool WaitForPiece(bool bInFlight)
		{
			for (int32 Index = 0; Index < 300; ++Index)
			{
				Scope.Tick(1.f / 60.f, 1.f / 60.f);
				FPlatformProcess::Sleep(0.002f);
				if (Enemy->GetTraversalComponent()->IsMoving() && (!bInFlight || Enemy->GetTraversalComponent()->GetLinkPose().bInAir)) { return true; }
			}
			return false;
		}
	};

	/** Platforms with a gap along X from 0 to Gap. The left one is Height above the floor, the right one RightHeight. */
	void BuildGap(const FScope& Scope, float Gap, float Height, float RightHeight)
	{
		Scope.SpawnBox(FVector(-500.f, 0.f, FloorZ + Height * 0.5f), FVector(1000.f, 600.f, Height));
		if (RightHeight > 0.f) { Scope.SpawnBox(FVector(Gap + 500.f, 0.f, FloorZ + RightHeight * 0.5f), FVector(1000.f, 600.f, RightHeight)); }
	}
}

TRAVERSAL_TEST(FEnemyTraversalMantleTest, "Mantle")
bool FEnemyTraversalMantleTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	// Onto a box and down again.
	for (const float Height : { 60.f, 120.f, 195.f, 240.f })
	{
		for (const bool bUp : { true, false })
		{
			const FVector Low(-300.f, 0.f, FloorZ), High(300.f, 0.f, FloorZ + Height);
			FLinkWorld Test(EEnemyTraversalLinkType::Mantle, FVector(-70.f, 0.f, FloorZ), FVector(70.f, 0.f, FloorZ + Height), bUp ? Low : High, bUp ? High : Low,
				[&](const FScope& Scope) { Scope.SpawnBox(FVector(300.f, 0.f, FloorZ + Height * 0.5f), FVector(600.f, 600.f, Height)); });
			if (Height > 200.f) { AddExpectedMessagePlain(TEXT("too high"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 0); }
			const FLinkWorld::FResult Result = Test.Run(8.f);
			const FString Name = FString::Printf(TEXT("%.0f %s: "), Height, bUp ? TEXT("up") : TEXT("down"));
			AddInfo(FString::Printf(TEXT("%smoved %.2fs, arrived %.1fs, fastest %.0f, at %s %s"), *Name, Result.Moved, Result.Arrived, Result.Fastest, *Test.Enemy->GetActorLocation().ToCompactString(), *StateName(Test.Enemy)));
			TestEqual(Name + TEXT("arrives"), Result.Arrived > 0.f, Height <= 200.f);
			TestEqual(Name + TEXT("starts"), Result.Moved > 0.f, Height <= 200.f);
			TestTrue(Name + TEXT("about a second"), Result.Moved < 2.f);
			TestTrue(Name + TEXT("no jump"), Result.Fastest < 750.f);
			TestFalse(Name + TEXT("never inside the box"), Result.bInside);
			TestFalse(Name + TEXT("does not fall"), Result.bFell);
		}
	}
	// Over a wall to the same floor.
	for (const float Thick : { 20.f, 80.f })
	{
		FLinkWorld Test(EEnemyTraversalLinkType::Mantle, FVector(-Thick * 0.5f - 70.f, 0.f, FloorZ), FVector(Thick * 0.5f + 70.f, 0.f, FloorZ), FVector(-400.f, 0.f, FloorZ), FVector(400.f, 0.f, FloorZ),
			[&](const FScope& Scope) { Scope.SpawnBox(FVector(0.f, 0.f, FloorZ + 60.f), FVector(Thick, 6000.f, 120.f)); });
		const FLinkWorld::FResult Result = Test.Run(8.f);
		const FString Name = FString::Printf(TEXT("wall %.0f: "), Thick);
		AddInfo(FString::Printf(TEXT("%smoved %.2fs, arrived %.1fs, highest feet %.0f"), *Name, Result.Moved, Result.Arrived, Result.Highest - FloorZ));
		TestTrue(Name + TEXT("arrives"), Result.Arrived > 0.f && Result.Moved > 0.f);
		TestTrue(Name + TEXT("just over the top"), Result.Highest - FloorZ > 118.f && Result.Highest - FloorZ < 135.f);
		TestFalse(Name + TEXT("never inside"), Result.bInside);
	}
	{
		// No room above the box: does not start.
		FLinkWorld Test(EEnemyTraversalLinkType::Mantle, FVector(-70.f, 0.f, FloorZ), FVector(70.f, 0.f, FloorZ + 100.f), FVector(-300.f, 0.f, FloorZ), FVector(300.f, 0.f, FloorZ + 100.f), [&](const FScope& Scope)
		{
			Scope.SpawnBox(FVector(300.f, 0.f, FloorZ + 50.f), FVector(600.f, 600.f, 100.f));
			Scope.SpawnBox(FVector(300.f, 0.f, FloorZ + 310.f), FVector(600.f, 600.f, 20.f));
		});
		const FLinkWorld::FResult Result = Test.Run(5.f);
		FString Way;
		for (const FEnemyTraversalSegment& Segment : Test.Enemy->GetTraversalComponent()->GetPlan().Segments) { Way += Segment.Start.ToCompactString() + TEXT(" > ") + Segment.End.ToCompactString() + TEXT("  "); }
		AddInfo(FString::Printf(TEXT("low ceiling: moved %.2f, at %s, way %s"), Result.Moved, *Test.Enemy->GetActorLocation().ToCompactString(), *Way));
		TestEqual(TEXT("low ceiling: does not start"), Result.Moved, 0.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalJumpTest, "Jump")
bool FEnemyTraversalJumpTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	struct FCase { const TCHAR* Name; float Gap, Left, Right; bool bBack, bPossible; };
	const FCase Cases[] = {
		{ TEXT("gap 200"), 200.f, 300.f, 300.f, false, true }, { TEXT("gap 300 back"), 300.f, 300.f, 300.f, true, true }, { TEXT("gap 500"), 500.f, 300.f, 300.f, false, false },
		{ TEXT("90 higher"), 200.f, 300.f, 390.f, false, true }, { TEXT("150 higher"), 200.f, 300.f, 450.f, false, false },
		{ TEXT("down 300"), 100.f, 300.f, 0.f, false, true }, { TEXT("down 480"), 100.f, 480.f, 0.f, false, true }, { TEXT("down 600"), 100.f, 600.f, 0.f, false, false } };
	AddExpectedMessagePlain(TEXT("for a jump"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 0);
	for (const FCase& Case : Cases)
	{
		const FVector Left(-400.f, 0.f, FloorZ + Case.Left), Right(Case.Gap + 400.f, 0.f, FloorZ + Case.Right);
		FLinkWorld Test(EEnemyTraversalLinkType::Jump, FVector(-50.f, 0.f, Left.Z), FVector(Case.Gap + 50.f, 0.f, Right.Z), Case.bBack ? Right : Left, Case.bBack ? Left : Right,
			[&](const FScope& Scope) { BuildGap(Scope, Case.Gap, Case.Left, Case.Right); }, Case.bBack);
		const FLinkWorld::FResult Result = Test.Run(8.f);
		const FString Name = FString(Case.Name) + TEXT(": ");
		AddInfo(FString::Printf(TEXT("%smoved %.2fs, arrived %.1fs, fastest %.0f, highest %.0f"), *Name, Result.Moved, Result.Arrived, Result.Fastest, Result.Highest - Left.Z));
		TestEqual(Name + TEXT("arrives"), Result.Arrived > 0.f, Case.bPossible);
		TestEqual(Name + TEXT("jumps"), Result.Moved > 0.f, Case.bPossible);
		TestFalse(Name + TEXT("does not fall"), Result.bFell);
		TestFalse(Name + TEXT("touches nothing"), Result.bInside);
	}
	{
		// Only one way: there is no path back.
		FLinkWorld Test(EEnemyTraversalLinkType::Jump, FVector(-50.f, 0.f, FloorZ + 300.f), FVector(150.f, 0.f, FloorZ), FVector(500.f, 0.f, FloorZ), FVector(-400.f, 0.f, FloorZ + 300.f),
			[&](const FScope& Scope) { BuildGap(Scope, 100.f, 300.f, 0.f); }, false);
		TestEqual(TEXT("One way: not back up"), Test.Run(4.f).Moved, 0.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalLinkInterruptTest, "LinkInterrupt")
bool FEnemyTraversalLinkInterruptTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	enum { Flashed, Held, Hurt, Died, Blocked, SupportGone, Disabled, Count };
	const TCHAR* LinkCases[] = { TEXT("flash"), TEXT("held"), TEXT("hurt"), TEXT("died"), TEXT("blocked"), TEXT("support gone"), TEXT("off") };
	for (int32 Case = 0; Case < Count; ++Case)
	{
		const FString Name = FString(LinkCases[Case]) + TEXT(": ");
		const bool bMantle = Case == SupportGone;
		const FVector Goal = bMantle ? FVector(300.f, 0.f, FloorZ + 150.f) : FVector(600.f, 0.f, FloorZ + 300.f);
		AActor* Box = nullptr;
		FLinkWorld Test(bMantle ? EEnemyTraversalLinkType::Mantle : EEnemyTraversalLinkType::Jump, bMantle ? FVector(-70.f, 0.f, FloorZ) : FVector(-50.f, 0.f, FloorZ + 300.f),
			bMantle ? FVector(70.f, 0.f, FloorZ + 150.f) : FVector(250.f, 0.f, FloorZ + 300.f), bMantle ? FVector(-250.f, 0.f, FloorZ) : FVector(-300.f, 0.f, FloorZ + 300.f), Goal, [&](const FScope& Scope)
		{
			if (bMantle) { Scope.SpawnBox(FVector(300.f, 0.f, FloorZ + 75.f), FVector(600.f, 600.f, 150.f)); }
			else { BuildGap(Scope, 200.f, 300.f, 300.f); }
			// Not the floor. The order of the actors is not fixed.
			for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It) { if (It->GetActorLocation().Z > FloorZ) { Box = *It; } }
		});
		AEnemyBase* Enemy = Test.Enemy;
		UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
		if (Case == Disabled)
		{
			Settings(Enemy).bEnableJump = false;
			TestEqual(Name + TEXT("never jumps"), Test.Run(4.f).Moved, 0.f);
			continue;
		}
		if (bMantle) { Test.Link->SetSupport(Box); }
		if (!TestTrue(Name + TEXT("on the way"), Test.WaitForPiece(!bMantle))) { continue; }
		Test.Scope.Tick(bMantle ? 0.4f : 0.2f, 1.f / 60.f);
		const float MaxHealth = Enemy->GetHealthComponent()->GetMaxHealth();
		switch (Case)
		{
		case Flashed: State->ApplyFlashBlind(1.f, true); break;
		case Held: State->RequestStateTransition(EEnemyStateType::Idle, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat); break;
		case Hurt: Hit(Enemy, Test.Scope, MaxHealth * 0.2f); break;
		case Died: Hit(Enemy, Test.Scope, MaxHealth * 2.f); break;
		case Blocked: Test.Scope.SpawnBox(FVector(150.f, 0.f, FloorZ + 450.f), FVector(20.f, 600.f, 600.f)); break;
		case SupportGone: Box->Destroy(); break;
		default: break;
		}
		TestEqual(Name + TEXT("stays in its state until it lands"), StateName(Enemy), FString(Case == Died ? TEXT("Dead") : TEXT("Patrol")));
		bool bStaggered = false, bFell = false, bChanged = false;
		TickWithNavigation(Test.Scope, 2.5f, [&]
		{
			bStaggered |= State->IsHitStaggering();
			bFell |= Enemy->GetTraversalComponent()->IsFalling();
			bChanged |= StateName(Enemy) == TEXT("Idle");
		});
		const float Feet = FeetZ(Enemy) - FloorZ;
		AddInfo(FString::Printf(TEXT("%sfeet %.0f, x %.0f, %s"), *Name, Feet, Enemy->GetActorLocation().X, *StateName(Enemy)));
		if (Case == Flashed || Case == Held || Case == Hurt) { TestTrue(Name + TEXT("lands on the other side"), Feet > 295.f && Enemy->GetActorLocation().X > 200.f && !bFell); }
		else { TestTrue(Name + TEXT("down on a floor"), FMath::Abs(Feet) < 10.f || (Case == Died && FMath::Abs(Feet - 300.f) < 10.f)); } // A dead body flies on.
		TestEqual(Name + TEXT("staggers"), bStaggered, Case == Hurt);
		TestEqual(Name + TEXT("then changes"), bChanged, Case == Held);
		if (Case == Died) { TestEqual(Name + TEXT("lies still"), static_cast<int32>(Enemy->GetCharacterMovement()->MovementMode), static_cast<int32>(MOVE_None)); }
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalClimbBackTest, "ClimbBack")
bool FEnemyTraversalClimbBackTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	// Someone steps to the other side of a narrow wall after it has started.
	FLinkWorld Test(EEnemyTraversalLinkType::Mantle, FVector(-90.f, 0.f, FloorZ), FVector(90.f, 0.f, FloorZ), FVector(-400.f, 0.f, FloorZ), FVector(400.f, 0.f, FloorZ),
		[&](const FScope& Scope) { Scope.SpawnBox(FVector(0.f, 0.f, FloorZ + 75.f), FVector(50.f, 6000.f, 150.f)); });
	if (!TestTrue(TEXT("on the way"), Test.WaitForPiece(false))) { return false; }
	for (int32 Index = 0; Index < 200 && FeetZ(Test.Enemy) < FloorZ + 145.f; ++Index) { Test.Scope.Tick(1.f / 60.f, 1.f / 60.f); }
	TestTrue(TEXT("High up"), FeetZ(Test.Enemy) > FloorZ + 140.f && Test.Enemy->GetTraversalComponent()->IsMoving());
	Test.Scope.SpawnBox(FVector(80.f, 0.f, FloorZ + 200.f), FVector(20.f, 6000.f, 400.f));
	UEnemyTraversalComponent* Mover = Test.Enemy->GetTraversalComponent();
	float Time = 0.f;
	for (; Time < 8.f && Mover->IsHanging(); Time += 0.05f) { TickWithNavigation(Test.Scope, 0.05f, [] {}); }
	AddInfo(FString::Printf(TEXT("run back after %.1f s at %s"), Time, *Test.Enemy->GetActorLocation().ToCompactString()));
	TestTrue(TEXT("Back on the floor where it came from"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 10.f && Test.Enemy->GetActorLocation().X < -60.f);
	TestTrue(TEXT("Does not try again at once"), Mover->IsWayBlocked(Test.Link));
	return true;
}

namespace TraversalTests
{
	/** A wall across the room with one passage through it, from X = -200 to 200. */
	struct FTunnelWorld
	{
		const FScope Scope;
		AEnemyBase* Enemy = nullptr;
		AEnemyPatrolPoint* Point = nullptr;
		FString Log;
		float Time = 0.f;

		FTunnelWorld(float Height, const FVector& Goal, float Width = 160.f) : Scope(FVector(-4000.f, 4000.f, 0.f))
		{
			for (const float Side : { -1.f, 1.f }) { Scope.SpawnBox(FVector(0.f, Side * (Width * 0.5f + 1500.f), FloorZ + 200.f), FVector(400.f, 3000.f, 400.f)); }
			Scope.SpawnBox(FVector(0.f, 0.f, FloorZ + (Height + 400.f) * 0.5f), FVector(400.f, Width, 400.f - Height));
			BuildNavigation(Scope);
			TickWithNavigation(Scope, 0.5f, [] {});
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FVector(-600.f, 0.f, FloorZ + 122.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			Point = Scope.Spawn<AEnemyPatrolPoint>(AEnemyPatrolPoint::StaticClass(), FTransform::Identity);
			Point->SetRootComponent(NewObject<USceneComponent>(Point));
			Point->SetActorLocation(Goal);
			auto* Points = State->GetClass()->FindPropertyByName(TEXT("PatrolPoints"))->ContainerPtrToValuePtr<TArray<AEnemyPatrolPoint*>>(State);
			Points->Reset();
			Points->Add(Point);
		}

		float GetHeight() const { return Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 2.f; }
		bool IsUnder() const { return FMath::Abs(Enemy->GetActorLocation().X) < 200.f; }

		struct FResult
		{
			float Arrived = -1.f, Tallest = 0.f, Lowest = BIG_NUMBER, SlowestUnder = BIG_NUMBER, CrouchedAt = BIG_NUMBER, HighestBone = 0.f;
			int32 Changes = 0;
			bool bInside = false;
		};

		FResult Run(float Seconds, const FVector& Goal)
		{
			FResult Result;
			Enemy->GetStateMachineComponent()->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death);
			bool bWas = Enemy->bIsCrouched;
			const float End = Time + Seconds;
			while (Result.Arrived < 0.f && Time < End) { TickWithNavigation(Scope, 0.05f, [&]
			{
				Time += 0.05f;
				const FVector At = Enemy->GetActorLocation();
				if (Enemy->bIsCrouched != bWas)
				{
					bWas = !bWas;
					++Result.Changes;
					if (bWas) { Result.CrouchedAt = FMath::Min(Result.CrouchedAt, FMath::Abs(At.X)); }
					Log += FString::Printf(TEXT(" | %.1f %s at %.0f"), Time, bWas ? TEXT("down") : TEXT("up"), At.X);
				}
				if (IsUnder())
				{
					Result.Tallest = FMath::Max(Result.Tallest, GetHeight());
					if (FMath::Abs(At.X) < 100.f)
					{
						Result.SlowestUnder = FMath::Min(Result.SlowestUnder, static_cast<float>(Enemy->GetVelocity().Size2D()));
						for (const TCHAR* Bone : { TEXT("head"), TEXT("spine_03"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("u_lowerarm_l_001"), TEXT("u_lowerarm_r_001"), TEXT("u_hand_l_001"), TEXT("u_hand_r_001") })
						{
							Result.HighestBone = FMath::Max(Result.HighestBone, static_cast<float>(Enemy->GetMesh()->GetBoneLocation(Bone).Z) - FloorZ);
						}
					}
				}
				Result.Lowest = FMath::Min(Result.Lowest, GetHeight());
				const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
				FCollisionQueryParams Params;
				Params.AddIgnoredActor(Enemy);
				Result.bInside |= Scope.World->OverlapBlockingTestByChannel(At, FQuat::Identity, Capsule->GetCollisionObjectType(),
					FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 3.f, Capsule->GetScaledCapsuleHalfHeight() - 3.f), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
				if (FVector::Dist2D(At, Goal) < 105.f) { Result.Arrived = Time; }
			}); }
			return Result;
		}
	};
}

TRAVERSAL_TEST(FEnemyTraversalCrouchTest, "Crouch")
bool FEnemyTraversalCrouchTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FVector Goal(700.f, 0.f, FloorZ);
	for (const float Height : { 160.f, 190.f, 230.f, 270.f })
	{
		FTunnelWorld Test(Height, Goal);
		const FTunnelWorld::FResult Result = Test.Run(15.f, Goal);
		const FString Name = FString::Printf(TEXT("%.0f: "), Height);
		AddInfo(FString::Printf(TEXT("run %sarrived %.1fs, height %.0f, slowest %.0f, highest bone %.0f, inside %d, at %s%s"), *Name, Result.Arrived, Result.Tallest, Result.SlowestUnder, Result.HighestBone, Result.bInside, *Test.Enemy->GetActorLocation().ToCompactString(), *Test.Log));
		TestTrue(Name + TEXT("gets through"), Result.Arrived > 0.f);
		TestTrue(Name + TEXT("never stuck"), Result.SlowestUnder > 50.f);
		TestFalse(Name + TEXT("never inside the ceiling"), Result.bInside);
		TickWithNavigation(Test.Scope, 0.5f, [] {});
		TestTrue(Name + TEXT("stands afterwards"), !Test.Enemy->bIsCrouched && Test.GetHeight() > 235.f);
		if (Height < 240.f)
		{
			TestTrue(Name + TEXT("body fits"), Result.Tallest < 141.f);
			TestEqual(Name + TEXT("once down, once up"), Result.Changes, 2);
			TestTrue(Name + TEXT("the pose is low too"), Result.HighestBone < 155.f);
		}
		else { TestEqual(Name + TEXT("room enough: stays up"), Result.Changes, 0); }
	}
	{
		// Too low for the NavMesh.
		FTunnelWorld Test(125.f, Goal);
		const FTunnelWorld::FResult Result = Test.Run(5.f, Goal);
		TestTrue(TEXT("125: no way"), Result.Arrived < 0.f && Test.Enemy->GetActorLocation().X < -150.f);
	}
	{
		FTunnelWorld Test(180.f, Goal);
		Settings(Test.Enemy).bEnableCrouch = false;
		const FTunnelWorld::FResult Result = Test.Run(6.f, Goal);
		TestTrue(TEXT("Off: as before, it does not get through"), Result.Arrived < 0.f && Result.Changes == 0);
	}
	{
		// Waits in the passage: stays down, also when something else wants it to stand.
		const FVector Middle(0.f, 0.f, FloorZ);
		FTunnelWorld Test(180.f, Middle);
		const FTunnelWorld::FResult Result = Test.Run(8.f, Middle);
		TestTrue(TEXT("stops in the passage"), Result.Arrived > 0.f);
		Test.Enemy->GetStateMachineComponent()->RequestStateTransition(EEnemyStateType::Idle, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death);
		TickWithNavigation(Test.Scope, 1.f, [&] { TestTrue(TEXT("still down"), Test.Enemy->bIsCrouched); });
		TestFalse(TEXT("no room for a climb"), Test.Enemy->GetTraversalComponent()->StandUp());
		TestTrue(TEXT("on the floor"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f);
		// Dies there.
		Hit(Test.Enemy, Test.Scope, 100000.f);
		Test.Scope.Tick(0.5f);
		TestTrue(TEXT("dead and still low"), Test.Enemy->IsDead() && Test.GetHeight() < 141.f && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalSneakTest, "CrouchSneak")
bool FEnemyTraversalSneakTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FScope Scope(FVector(800.f, 0.f, 0.f));
	AEnemyBase* Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FVector(-300.f, 0.f, FloorZ + 122.f)));
	if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
	UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent();
	Scope.Tick(0.2f);
	State->SetComponentTickEnabled(false);
	const auto SetState = [&](EEnemyStateType New) { *CastFieldChecked<FEnumProperty>(State->GetClass()->FindPropertyByName(TEXT("CurrentState")))->ContainerPtrToValuePtr<EEnemyStateType>(State) = New; };
	const auto Update = [&](EEnemyStateType New)
	{
		for (int32 Index = 0; Index < 10; ++Index)
		{
			SetState(New); // Without a plan the Enemy leaves it.
			Enemy->GetTraversalComponent()->UpdateCrouch(State->IsSneaking());
			Scope.Tick(0.05f);
		}
	};
	const float FeetBefore = FeetZ(Enemy);
	const float MeshBefore = Enemy->GetMesh()->GetComponentLocation().Z;
	Update(EEnemyStateType::Stalk);
	TestTrue(TEXT("Stalk: down"), Enemy->bIsCrouched && Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() < 71.f);
	TestTrue(TEXT("Neither floats nor sinks"), FMath::Abs(FeetZ(Enemy) - FeetBefore) < 3.f && FMath::Abs(Enemy->GetMesh()->GetComponentLocation().Z - MeshBefore) < 3.f);
	TestFalse(TEXT("Not because of the ceiling"), Enemy->GetTraversalComponent()->IsUnderLowCeiling());
	Enemy->GetCharacterMovement()->MaxWalkSpeed = 200.f;
	TestEqual(TEXT("Speed of the state"), Enemy->GetCharacterMovement()->GetMaxSpeed(), 200.f);
	Update(EEnemyStateType::Chase);
	TestTrue(TEXT("Chase: up"), !Enemy->bIsCrouched && Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 118.f);
	Settings(Enemy).bCrouchToSneak = false;
	Update(EEnemyStateType::Stalk);
	TestFalse(TEXT("Option off: up"), Enemy->bIsCrouched);
	return true;
}

namespace TraversalTests
{
	/** A wall with its front at X = 0, the room is on the side of +X. */
	struct FWallWorld
	{
		const FScope Scope;
		AStaticMeshActor* Wall = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UEnemyTraversalComponent* Mover = nullptr;

		explicit FWallWorld(float Height = 600.f, bool bStatic = true, float Ceiling = 0.f, float Distance = 150.f) : Scope(FVector(4000.f, 4000.f, 0.f))
		{
			Scope.SpawnBox(FVector(-10.f, 0.f, FloorZ + Height * 0.5f), FVector(20.f, 1200.f, Height));
			for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It) { if (FMath::IsNearlyEqual(It->GetActorLocation().X, -10.0, 0.5)) { Wall = *It; } }
			if (bStatic) { Wall->SetMobility(EComponentMobility::Static); }
			if (Ceiling > 0.f) { Scope.SpawnBox(FVector(500.f, 0.f, FloorZ + Ceiling + 10.f), FVector(1000.f, 1200.f, 20.f)); }
			BuildNavigation(Scope);
			TickWithNavigation(Scope, 0.5f, [] {});
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, 90.f, 0.f), FVector(Distance, 0.f, FloorZ + 122.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			State = Enemy->GetStateMachineComponent();
			Mover = Enemy->GetTraversalComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			TickWithNavigation(Scope, 0.2f, [] {});
		}

		bool Climb(float Height = 260.f, float Hold = 0.5f) const { return State->StartWallClimb(-FVector::ForwardVector, Height, Hold, true); }
		/** Until the middle of the body is this high above the floor. */
		void ClimbTo(float Height, float Hold = 5.f) const
		{
			Climb(FMath::Max(Height - 120.f, 100.f), Hold);
			for (int32 Index = 0; Index < 100 && GetHeight() < Height - 3.f; ++Index) { TickWithNavigation(Scope, 0.05f, [] {}); }
		}
		float GetHeight() const { return Enemy->GetActorLocation().Z - FloorZ; }
		bool IsWhole() const
		{
			const ACharacter* Default = Enemy->GetClass()->GetDefaultObject<ACharacter>();
			return !Mover->HasSmallBody() && Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 119.f && Enemy->GetMesh()->GetRelativeTransform().Equals(Default->GetMesh()->GetRelativeTransform(), 0.5)
				&& !Enemy->GetSurfaceHitBody()->IsQueryCollisionEnabled() && Enemy->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_GameTraceChannel3) == Default->GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_GameTraceChannel3);
		}
		bool IsInside() const
		{
			const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(Enemy);
			return Scope.World->OverlapBlockingTestByChannel(Enemy->GetActorLocation(), FQuat::Identity, Capsule->GetCollisionObjectType(),
				FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 2.f, FMath::Max(Capsule->GetScaledCapsuleHalfHeight() - 2.f, Capsule->GetScaledCapsuleRadius() - 2.f)), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
		}
	};
}

TRAVERSAL_TEST(FEnemyTraversalWallTest, "Wall")
bool FEnemyTraversalWallTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	for (const float Ceiling : { 0.f, 360.f })
	{
		const FString Name = Ceiling > 0.f ? TEXT("Under a ceiling: ") : TEXT("Open: ");
		const FWallWorld Test(600.f, true, Ceiling);
		const FVector Start = Test.Enemy->GetActorLocation();
		TestTrue(Name + TEXT("starts"), Test.Climb());
		TestTrue(Name + TEXT("the state pauses"), Test.State->IsTraversing());
		FVector Last = Start;
		FTransform LastMesh = Test.Enemy->GetMesh()->GetComponentTransform();
		float Fastest = 0.f, Highest = 0.f, HeadHighest = 0.f, MeshFastest = 0.f, MeshTurn = 0.f, Slip = 0.f, OnWall = 0.f, Time = 0.f, Done = -1.f;
		bool bInside = false, bHandsOnWall = true;
		FVector LastPlant[4];
		float PlantAge[4] = {};
		TickWithNavigation(Test.Scope, 7.f, [&]
		{
			Time += 0.05f;
			const FVector At = Test.Enemy->GetActorLocation();
			const FTransform Mesh = Test.Enemy->GetMesh()->GetComponentTransform();
			if (Test.Mover->IsMoving())
			{
				Fastest = FMath::Max(Fastest, FVector::Dist(At, Last) / 0.05f);
				MeshFastest = FMath::Max(MeshFastest, FVector::Dist(Mesh.TransformPosition(FVector(0.0, 0.0, 70.0)), LastMesh.TransformPosition(FVector(0.0, 0.0, 70.0))) / 0.05f);
				MeshTurn = FMath::Max(MeshTurn, FMath::RadiansToDegrees(static_cast<float>(Mesh.GetRotation().AngularDistance(LastMesh.GetRotation()))));
				Highest = FMath::Max(Highest, Test.GetHeight());
				HeadHighest = FMath::Max(HeadHighest, static_cast<float>(Test.Enemy->GetMesh()->GetBoneLocation(TEXT("head")).Z) - FloorZ);
				bInside |= Test.IsInside();
			}
			else if (Done < 0.f) { Done = Time; }
			const UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Test.Enemy->GetMesh()->GetAnimInstance());
			if (Test.Mover->GetCrawl() >= 1.f)
			{
				OnWall += 0.05f;
				const TCHAR* Bones[] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
				for (int32 Index = 0; Index < 4; ++Index)
				{
					const FVector Bone = Test.Enemy->GetMesh()->GetBoneLocation(Bones[Index]);
					const FEnemyCrawlPose::FLimb& Limb = Anim->GetCrawlPose().Limbs[Index];
					PlantAge[Index] = Limb.Step >= 1.f ? PlantAge[Index] + 0.05f : 0.f;
					// What holds does not slide.
					if (PlantAge[Index] > 0.12f) { Slip = FMath::Max(Slip, static_cast<float>(FVector::Dist(Bone, LastPlant[Index]))); }
					if (PlantAge[Index] > 0.f) { bHandsOnWall &= FMath::Min(FMath::Abs(Bone.X), FMath::Abs(Bone.Z - FloorZ)) < 25.f; }
					LastPlant[Index] = Bone;
				}
			}
			Last = At;
			LastMesh = Mesh;
		});
		AddInfo(FString::Printf(TEXT("run %s done %.1fs, on hands and feet %.1fs, fastest %.0f, mesh %.0f cm/s %.0f deg, highest %.0f head %.0f, slip %.1f, inside %d, end %s at %s"), *Name, Done, OnWall, Fastest, MeshFastest, MeshTurn, Highest, HeadHighest, Slip, bInside, *StateName(Test.Enemy), *Test.Enemy->GetActorLocation().ToCompactString()));
		TestTrue(Name + TEXT("arrives"), Done > 0.f && Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && !Test.State->IsTraversing());
		TestFalse(Name + TEXT("never inside anything"), bInside);
		TestTrue(Name + TEXT("no jumps"), Fastest < 340.f && MeshFastest < 700.f && MeshTurn < 32.f);
		TestTrue(Name + TEXT("high enough"), Ceiling > 0.f ? HeadHighest < Ceiling && Highest > 220.f : FMath::Abs(Highest - 383.f) < 8.f);
		TestTrue(Name + TEXT("hands and feet are on the wall"), bHandsOnWall && OnWall > 1.f);
		TestTrue(Name + TEXT("and hold"), Slip < 6.f);
		TestTrue(Name + TEXT("whole again"), Test.IsWhole());
		TestTrue(Name + TEXT("stands on the floor in front of it"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f && Test.Enemy->GetActorLocation().X > 100.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalWallRulesTest, "WallRules")
bool FEnemyTraversalWallRulesTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	{
		const FWallWorld Test;
		TestFalse(TEXT("Not in every state"), Test.State->StartWallClimb(-FVector::ForwardVector, 200.f, 0.f));
		TestFalse(TEXT("No wall there"), Test.State->StartWallClimb(FVector::ForwardVector, 200.f, 0.f, true));
		TestTrue(TEXT("It keeps its body"), Test.IsWhole() && !Test.State->IsTraversing());
		Settings(Test.Enemy).bEnableSurface = false;
		*CastFieldChecked<FEnumProperty>(Test.State->GetClass()->FindPropertyByName(TEXT("CurrentState")))->ContainerPtrToValuePtr<EEnemyStateType>(Test.State) = EEnemyStateType::Chase;
		TestFalse(TEXT("Turned off"), Test.State->CanUseSurface());
		Settings(Test.Enemy).bEnableSurface = true;
		TestTrue(TEXT("Chase may"), Test.State->CanUseSurface());
	}
	{
		const FWallWorld Test(600.f, false);
		TestFalse(TEXT("Not on what can move"), Test.Climb());
	}
	{
		const FWallWorld Test(200.f);
		TestFalse(TEXT("Too low"), Test.Climb());
	}
	{
		const FWallWorld Test(600.f, true, 250.f);
		TestFalse(TEXT("Ceiling too low"), Test.Climb());
	}
	{
		const FWallWorld Test;
		Test.Scope.SpawnBox(FVector(60.f, 0.f, FloorZ + 300.f), FVector(60.f, 300.f, 20.f));
		Test.Climb(400.f);
		TestTrue(TEXT("Stays below a shelf"), !Test.Mover->IsMoving() || FMath::Max(Test.Mover->GetPlan().Segments[2].End.Z, Test.Mover->GetPlan().Segments[3].End.Z) - FloorZ < 200.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalWallFallTest, "WallFall")
bool FEnemyTraversalWallFallTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const auto Land = [&](const FWallWorld& Test, const TCHAR* Name, EEnemyTraversalEnd Why)
	{
		TestEqual(FString(Name) + TEXT(": lets go"), static_cast<int32>(Test.Mover->GetLastEnd()), static_cast<int32>(Why));
		bool bInside = false;
		TickWithNavigation(Test.Scope, 1.5f, [&] { bInside |= Test.IsInside(); });
		AddInfo(FString::Printf(TEXT("run %s: height %.1f whole %d inside %d mesh %s"), Name, Test.GetHeight(), Test.IsWhole(), bInside, *Test.Enemy->GetMesh()->GetRelativeTransform().ToString()));
		TestTrue(FString(Name) + TEXT(": on the floor"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f);
		TestTrue(FString(Name) + TEXT(": whole"), Test.IsWhole());
		TestFalse(FString(Name) + TEXT(": never inside"), bInside);
		TestFalse(FString(Name) + TEXT(": the state goes on"), Test.State->IsTraversing());
	};
	// At different heights: close to the floor there is no room below for the whole body.
	for (const float Height : { 160.f, 300.f, 420.f })
	{
		const FWallWorld Test;
		Test.ClimbTo(Height);
		TestTrue(TEXT("Hangs"), Test.Mover->IsOnSurface() && Test.Mover->HasSmallBody());
		Hit(Test.Enemy, Test.Scope, Test.Enemy->GetMaxHealth() * 0.05f);
		TestTrue(TEXT("A scratch: holds on"), Test.Mover->IsOnSurface());
		Hit(Test.Enemy, Test.Scope, Test.Enemy->GetMaxHealth() * 0.2f);
		Land(Test, *FString::Printf(TEXT("Damage at %.0f"), Height), EEnemyTraversalEnd::Damage);
	}
	{
		const FWallWorld Test;
		Test.ClimbTo(300.f);
		Test.State->ApplyFlashBlind(1.f, true);
		Land(Test, TEXT("Startled"), EEnemyTraversalEnd::Startled);
	}
	{
		const FWallWorld Test;
		Test.ClimbTo(300.f);
		Test.Wall->Destroy();
		TickWithNavigation(Test.Scope, 0.1f, [] {});
		Land(Test, TEXT("Wall gone"), EEnemyTraversalEnd::SupportLost);
	}
	{
		const FWallWorld Test;
		Test.ClimbTo(300.f);
		Test.Enemy->LaunchCharacter(FVector(600.f, 0.f, 100.f), true, true);
		TickWithNavigation(Test.Scope, 0.1f, [] {});
		Land(Test, TEXT("Blast"), EEnemyTraversalEnd::Pushed);
	}
	{
		const FWallWorld Test;
		Test.ClimbTo(300.f);
		Hit(Test.Enemy, Test.Scope, 100000.f);
		TickWithNavigation(Test.Scope, 1.5f, [] {});
		float Lowest = BIG_NUMBER;
		for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r") }) { Lowest = FMath::Min(Lowest, static_cast<float>(Test.Enemy->GetMesh()->GetBoneLocation(Bone).Z) - FloorZ); }
		AddInfo(FString::Printf(TEXT("run dead: height %.1f lowest bone %.1f"), Test.GetHeight(), Lowest));
		TestTrue(TEXT("Dead: lies on the floor"), Test.Enemy->IsDead() && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f && Lowest > -10.f && Lowest < 40.f);
	}
	{
		// Someone holds a place it wants to pass: waits, then falls.
		const FWallWorld Test;
		Test.ClimbTo(200.f, 0.f);
		Test.Climb();
		Test.Scope.SpawnBox(FVector(50.f, 0.f, Test.Enemy->GetActorLocation().Z + 90.f), FVector(90.f, 200.f, 10.f));
		TickWithNavigation(Test.Scope, 4.f, [] {});
		TestTrue(TEXT("Blocked: comes down somehow"), !Test.State->IsTraversing() && Test.IsWhole() && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalWallHitTest, "WallHit")
bool FEnemyTraversalWallHitTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FWallWorld Test;
	Test.ClimbTo(350.f);
	TickWithNavigation(Test.Scope, 0.4f, [] {});
	const USkeletalMeshComponent* Mesh = Test.Enemy->GetMesh();
	TestTrue(TEXT("The body that takes bullets is on"), Test.Enemy->GetSurfaceHitBody()->IsQueryCollisionEnabled());
	struct FCase { const TCHAR* Bone; EEnemyBodyPart Part; };
	for (const FCase& Case : { FCase{ TEXT("head"), EEnemyBodyPart::Head }, FCase{ TEXT("spine_02"), EEnemyBodyPart::Torso }, FCase{ TEXT("pelvis"), EEnemyBodyPart::Torso }, FCase{ TEXT("calf_l"), EEnemyBodyPart::LegLeft }, FCase{ TEXT("calf_r"), EEnemyBodyPart::LegRight }, FCase{ TEXT("lowerarm_l"), EEnemyBodyPart::ArmLeft }, FCase{ TEXT("lowerarm_r"), EEnemyBodyPart::ArmRight } })
	{
		// From the room, a little from below, like the player.
		const FVector Aim = Mesh->GetBoneLocation(Case.Bone);
		const FVector From = Aim + FVector(700.f, 0.f, -150.f), Way = (Aim - From).GetSafeNormal();
		FHitResult Hit;
		const bool bHit = Test.Scope.World->SweepSingleByChannel(Hit, From, Aim + Way * 60.f, FQuat::Identity, ECC_GameTraceChannel3, FCollisionShape::MakeSphere(3.f));
		TestTrue(FString(Case.Bone) + TEXT(" is hit"), bHit && Hit.GetActor() == Test.Enemy);
		TestNotEqual(FString(Case.Bone) + TEXT(": not by the capsule for walking"), Hit.GetComponent(), static_cast<UPrimitiveComponent*>(Test.Enemy->GetCapsuleComponent()));
		const FName Bone = Test.Enemy->FindHitBone(Hit.ImpactPoint, Way, Hit.BoneName);
		AddInfo(FString::Printf(TEXT("run %s: %s at %s, component %s"), Case.Bone, *Bone.ToString(), *Hit.ImpactPoint.ToCompactString(), *GetNameSafe(Hit.GetComponent())));
		TestEqual(FString(Case.Bone) + TEXT(": the right part"), static_cast<int32>(Test.Enemy->GetBodyPart(Bone)), static_cast<int32>(Case.Part));
	}
	// A real bullet that flies on through bodies counts once.
	UClass* Class = LoadClass<AProjectile>(nullptr, TEXT("/Game/BORANAGA/Weapons/Projectile/BP_Projectile_Pistol.BP_Projectile_Pistol_C"));
	for (const int32 Penetrable : { 0, 8 })
	{
		const float Before = Test.Enemy->GetCurrentHealth();
		const FVector Muzzle = Mesh->GetBoneLocation(TEXT("spine_02")) + FVector(600.f, 0.f, 0.f);
		AProjectile* Bullet = Test.Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AProjectile>(Class, Muzzle, FRotator(0.f, 180.f, 0.f));
		Bullet->InitProjectile(Test.Scope.Player, nullptr, 0.f, 0.f, Penetrable);
		Bullet->LaunchProjectile(Muzzle, FRotator(0.f, 180.f, 0.f));
		Test.Scope.Tick(0.3f, 0.02f);
		TestEqual(FString::Printf(TEXT("Damage once, penetrates %d"), Penetrable), Before - Test.Enemy->GetCurrentHealth(), 1.f);
	}
	FVector Eyes;
	FRotator View;
	Test.Enemy->GetController()->GetActorEyesViewPoint(Eyes, View);
	TestTrue(TEXT("The eyes are at the head"), FVector::Dist(Eyes, Mesh->GetBoneLocation(TEXT("head"))) < 45.f);
	TestTrue(TEXT("It looks into the room"), View.Vector().X > 0.9f);
	return true;
}

namespace TraversalTests
{
	/** Two rooms, at X < 0 and at X > Length, that only the vent joins. */
	struct FVentWorld
	{
		const FScope Scope;
		AEnemyCrawlPassage* Passage = nullptr;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UEnemyTraversalComponent* Mover = nullptr;
		AEnemyPatrolPoint* Point = nullptr;
		float Time = 0.f;
		FString Log, Last;

		/** Above: heights of the two openings (middle). The line may bend in between. */
		explicit FVentWorld(const TArray<FVector>& Line, bool bCovers = false, bool bBackward = false, const FVector& PlayerAt = FVector(-4000.f, 4000.f, 0.f)) : Scope(PlayerAt)
		{
			const FVector From = Line[0] + FVector(0.0, 0.0, FloorZ), To = Line.Last() + FVector(0.0, 0.0, FloorZ);
			AddWall(From, 10.f);
			AddWall(To, -10.f);
			TArray<FVector> Places;
			for (const FVector& Place : Line) { Places.Add(Place + FVector(0.0, 0.0, FloorZ)); }
			Passage = Scope.World->SpawnActorDeferred<AEnemyCrawlPassage>(AEnemyCrawlPassage::StaticClass(), FTransform(From));
			Passage->SetActorLocation(From);
			Passage->Setup(Places, 110.f, bCovers);
			Passage->FinishSpawning(FTransform(From));
			BuildNavigation(Scope);
			UNavigationSystemV1::UpdateActorAndComponentsInNavOctree(*Passage);
			TickWithNavigation(Scope, 0.8f, [] {});
			const FVector Left(From.X - 500.f, From.Y, FloorZ + 122.f), Right(To.X + 500.f, To.Y, FloorZ + 122.f);
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(bBackward ? Right : Left));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			State = Enemy->GetStateMachineComponent();
			Mover = Enemy->GetTraversalComponent();
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = false;
			Point = Scope.Spawn<AEnemyPatrolPoint>(AEnemyPatrolPoint::StaticClass(), FTransform::Identity);
			Point->SetRootComponent(NewObject<USceneComponent>(Point));
			Point->SetActorLocation(bBackward ? Left : Right);
			auto* Points = State->GetClass()->FindPropertyByName(TEXT("PatrolPoints"))->ContainerPtrToValuePtr<TArray<AEnemyPatrolPoint*>>(State);
			Points->Reset();
			Points->Add(Point);
		}

		/** 20 cm thick, 700 high, with a hole for the opening. */
		void AddWall(const FVector& Mouth, float Middle) const
		{
			const float X = Mouth.X + Middle, Hole = 59.f, Wide = 3000.f, Top = FloorZ + 700.f;
			const float Low = Mouth.Z - Hole, High = Mouth.Z + Hole;
			for (const float Side : { -1.f, 1.f }) { Scope.SpawnBox(FVector(X, Mouth.Y + Side * (Hole + Wide * 0.5f), FloorZ + 350.f), FVector(20.f, Wide, 700.f)); }
			if (Low > FloorZ + 1.f) { Scope.SpawnBox(FVector(X, Mouth.Y, (Low + FloorZ) * 0.5f), FVector(20.f, Hole * 2.f, Low - FloorZ)); }
			Scope.SpawnBox(FVector(X, Mouth.Y, (High + Top) * 0.5f), FVector(20.f, Hole * 2.f, Top - High));
		}

		void Patrol() const { State->RequestStateTransition(EEnemyStateType::Patrol, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death); }
		void Run(float Seconds, TFunctionRef<void()> Each = [] {})
		{
			TickWithNavigation(Scope, Seconds, [&]
			{
				Time += 0.05f;
				const FString Now = StateName(Enemy) + TEXT(" ") + State->DescribeTraversal();
				if (Now != Last)
				{
					Last = Now;
					Log += FString::Printf(TEXT(" | %.1f %s (%.0f %.0f %.0f)"), Time, *Now, Enemy->GetActorLocation().X, Enemy->GetActorLocation().Y, Enemy->GetActorLocation().Z - FloorZ);
				}
				Each();
			});
		}
		/** Until it is in the vent and has come this far along X. */
		bool RunInto(float X)
		{
			Patrol();
			for (int32 Index = 0; Index < 400 && !(Mover->IsInPassage() && Enemy->GetActorLocation().X >= X); ++Index) { Run(0.05f); }
			return Mover->IsInPassage();
		}
		bool IsWhole() const { return !Mover->HasSmallBody() && Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 119.f && !Enemy->GetSurfaceHitBody()->IsQueryCollisionEnabled(); }
		bool IsInside() const
		{
			const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(Enemy);
			for (const bool bEnd : { false, true }) { if (UStaticMeshComponent* Cover = Passage->GetCover(bEnd)) { Params.AddIgnoredComponent(Cover); } }
			return Scope.World->OverlapBlockingTestByChannel(Enemy->GetActorLocation(), FQuat::Identity, Capsule->GetCollisionObjectType(),
				FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 2.f, FMath::Max(Capsule->GetScaledCapsuleHalfHeight() - 2.f, Capsule->GetScaledCapsuleRadius() - 2.f)), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
		}
	};

	/** Height of the middle of an opening at floor level: 55 + the sheet metal. */
	constexpr double LowVent = 59.0;
}

TRAVERSAL_TEST(FEnemyTraversalVentTest, "Vent")
bool FEnemyTraversalVentTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	struct FCase { const TCHAR* Name; TArray<FVector> Line; };
	const FCase Cases[] = {
		{ TEXT("straight"), { FVector(0, 0, LowVent), FVector(500, 0, LowVent) } },
		{ TEXT("bent"), { FVector(0, 0, LowVent), FVector(200, 0, LowVent), FVector(200, 300, LowVent), FVector(500, 300, LowVent) } },
		{ TEXT("raised"), { FVector(0, 0, 160), FVector(500, 0, 160) } },
		{ TEXT("high"), { FVector(0, 0, 330), FVector(500, 0, 330) } },
		{ TEXT("up"), { FVector(0, 0, LowVent), FVector(250, 0, LowVent), FVector(250, 0, 350), FVector(500, 0, 350) } },
	};
	for (const FCase& Case : Cases)
	{
		for (const bool bBackward : { false, true })
		{
			const FString Name = FString(Case.Name) + (bBackward ? TEXT(" backward: ") : TEXT(" forward: "));
			FVentWorld Test(Case.Line, false, bBackward);
			TestTrue(Name + TEXT("usable"), Test.Passage->IsUsable());
			Test.Patrol();
			float Done = -1.f, Fastest = 0.f, MeshTurn = 0.f, Crawled = 0.f, Blocked = 0.f;
			bool bStuck = false, bUsed = false;
			FVector LastAt = Test.Enemy->GetActorLocation();
			FQuat LastTurn = Test.Enemy->GetMesh()->GetComponentQuat();
			for (int32 Index = 0; Index < 400 && Done < 0.f; ++Index)
			{
				Test.Run(0.05f, [&]
				{
					const FVector At = Test.Enemy->GetActorLocation();
					const FQuat Turn = Test.Enemy->GetMesh()->GetComponentQuat();
					if (Test.Mover->IsMoving())
					{
						bUsed = true;
						Fastest = FMath::Max(Fastest, FVector::Dist(At, LastAt) / 0.05f);
						MeshTurn = FMath::Max(MeshTurn, FMath::RadiansToDegrees(static_cast<float>(Turn.AngularDistance(LastTurn))));
						bStuck |= Test.IsInside();
						Crawled += Test.Mover->IsInPassage() ? 0.05f : 0.f;
						Blocked += Test.Mover->IsBlocked() ? 0.05f : 0.f;
					}
					else if (bUsed) { Done = Test.Time; }
					LastAt = At;
					LastTurn = Turn;
				});
			}
			const bool bThere = bBackward ? Test.Enemy->GetActorLocation().X < -100.f : Test.Enemy->GetActorLocation().X > 600.f;
			const EEnemyTraversalEnd End = Test.Mover->GetLastEnd();
			const float Floor = FeetZ(Test.Enemy) - FloorZ;
			Test.Run(0.5f);
			AddInfo(FString::Printf(TEXT("run %s done %.1f, in the vent %.1f s, blocked %.1f, fastest %.0f, mesh %.0f deg, end %d feet %.0f stuck %d%s"), *Name, Done, Crawled, Blocked, Fastest, MeshTurn, static_cast<int32>(End), Floor, bStuck, *Test.Log));
			TestTrue(Name + TEXT("comes out on the other side"), Done > 0.f && bThere && End == EEnemyTraversalEnd::Arrived);
			TestFalse(Name + TEXT("never inside a wall"), bStuck);
			TestTrue(Name + TEXT("does not wait"), Blocked <= 0.f);
			TestTrue(Name + TEXT("no jumps"), Fastest < 320.f && MeshTurn < 35.f);
			TestTrue(Name + TEXT("whole, on the floor"), Test.IsWhole() && FMath::Abs(Floor) < 8.f);
			TestTrue(Name + TEXT("free for the next one"), !Test.Passage->GetUser());
			TestEqual(Name + TEXT("the state goes on"), StateName(Test.Enemy), FString(TEXT("Patrol")));
		}
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalVentRulesTest, "VentRules")
bool FEnemyTraversalVentRulesTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const TArray<FVector> Straight = { FVector(0, 0, LowVent), FVector(500, 0, LowVent) };
	{
		FVentWorld Test(Straight, true);
		Settings(Test.Enemy).bEnableCrawl = false;
		Test.Patrol();
		Test.Run(5.f);
		TestTrue(TEXT("Turned off: stays"), !Test.Mover->IsMoving() && Test.Enemy->GetActorLocation().X < 0.f && Test.Passage->GetCover(false));
		Settings(Test.Enemy).bEnableCrawl = true;
		Test.State->RequestStateTransition(EEnemyStateType::Idle, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Death);
		TestTrue(TEXT("Goes in"), Test.RunInto(100.f));
		TestTrue(TEXT("The first grate is off, the other one not yet"), !Test.Passage->GetCover(false) && Test.Passage->GetCover(true));
		TestTrue(TEXT("Taken"), Test.Passage->GetUser() == Test.Enemy);
		Test.Run(6.f);
		TestTrue(TEXT("Both are off"), !Test.Passage->GetCover(true) && Test.Enemy->GetActorLocation().X > 600.f && Test.IsWhole());
	}
	struct FBad { const TCHAR* Name; TArray<FVector> Line; };
	for (const FBad& Bad : { FBad{ TEXT("short piece"), { FVector(0, 0, 59), FVector(100, 0, 59), FVector(100, 300, 59), FVector(400, 300, 59) } }, FBad{ TEXT("opening upwards"), { FVector(0, 0, 59), FVector(0, 0, 400) } }, FBad{ TEXT("slanted corner"), { FVector(0, 0, 59), FVector(200, 0, 59), FVector(400, 200, 59) } } })
	{
		const FScope Scope(FVector(-4000.f, 4000.f, 0.f));
		AEnemyCrawlPassage* Passage = Scope.World->SpawnActorDeferred<AEnemyCrawlPassage>(AEnemyCrawlPassage::StaticClass(), FTransform::Identity);
		Passage->Setup(Bad.Line);
		AddExpectedMessagePlain(TEXT("cannot be used"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 0);
		Passage->FinishSpawning(FTransform::Identity);
		TestTrue(FString(Bad.Name) + TEXT(": not usable"), !Passage->IsUsable() && Passage->FindProblem());
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalVentInterruptTest, "VentInterrupt")
bool FEnemyTraversalVentInterruptTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const TArray<FVector> Line = { FVector(0, 0, LowVent), FVector(700, 0, LowVent) };
	const auto Finish = [&](FVentWorld& Test, const TCHAR* Name, bool bBack)
	{
		bool bStuck = false;
		for (int32 Index = 0; Index < 240 && Test.Mover->IsMoving(); ++Index) { Test.Run(0.05f, [&] { bStuck |= Test.IsInside(); }); }
		AddInfo(FString::Printf(TEXT("run %s: end at %s whole %d%s"), Name, *Test.Enemy->GetActorLocation().ToCompactString(), Test.IsWhole(), *Test.Log));
		TestTrue(FString(Name) + TEXT(": out at the right end"), !Test.Mover->IsMoving() && (bBack ? Test.Enemy->GetActorLocation().X < -100.f : Test.Enemy->GetActorLocation().X > 800.f));
		TestTrue(FString(Name) + TEXT(": whole, never inside a wall"), Test.IsWhole() && !bStuck);
	};
	{
		FVentWorld Test(Line);
		TestTrue(TEXT("In the vent"), Test.RunInto(350.f));
		const FVector At = Test.Enemy->GetActorLocation();
		Hit(Test.Enemy, Test.Scope, Test.Enemy->GetMaxHealth() * 0.2f);
		Test.Run(0.2f);
		TestTrue(TEXT("Hit hard: stops for a moment"), Test.Mover->IsInPassage() && FVector::Dist(At, Test.Enemy->GetActorLocation()) < 12.f);
		Finish(Test, TEXT("Hit"), false);
	}
	for (const float X : { 150.f, 500.f })
	{
		FVentWorld Test(Line);
		Test.RunInto(X);
		Test.State->ApplyFlashBlind(1.f, true);
		Finish(Test, X < 300.f ? TEXT("Flash near the entry") : TEXT("Flash near the exit"), X < 300.f);
	}
	{
		FVentWorld Test(Line);
		Test.RunInto(300.f);
		Test.Enemy->LaunchCharacter(FVector(-900.f, 0.f, 300.f), true, true);
		Finish(Test, TEXT("Blast"), false);
	}
	{
		FVentWorld Test(Line);
		Test.RunInto(200.f);
		Test.Scope.SpawnBox(FVector(450.f, 0.f, FloorZ + LowVent), FVector(20.f, 100.f, 100.f));
		Finish(Test, TEXT("Blocked"), true);
		TestTrue(TEXT("Blocked: not again soon"), Test.Mover->IsWayBlocked(Test.Passage));
	}
	{
		FVentWorld Test(Line);
		Test.RunInto(300.f);
		Hit(Test.Enemy, Test.Scope, 100000.f);
		Test.Run(1.5f);
		float Highest = 0.f, Lowest = BIG_NUMBER;
		for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("spine_03"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r"), TEXT("hand_l"), TEXT("hand_r") })
		{
			const float Z = Test.Enemy->GetMesh()->GetBoneLocation(Bone).Z - FloorZ;
			Highest = FMath::Max(Highest, Z);
			Lowest = FMath::Min(Lowest, Z);
		}
		AddInfo(FString::Printf(TEXT("run dead: at %s bones %.0f to %.0f"), *Test.Enemy->GetActorLocation().ToCompactString(), Lowest, Highest));
		TestTrue(TEXT("Dead: lies in the vent"), Test.Enemy->IsDead() && Test.Enemy->GetActorLocation().X > 250.f && Test.Enemy->GetActorLocation().X < 400.f && Highest < 110.f && Lowest > 0.f);
		TestFalse(TEXT("Dead: the vent is not reserved"), Test.Passage->GetUser() != nullptr);
	}
	{
		FVentWorld Test(Line);
		Test.RunInto(300.f);
		Test.Passage->Destroy();
		Test.Run(1.5f);
		AddInfo(FString::Printf(TEXT("run gone: at %s whole %d%s"), *Test.Enemy->GetActorLocation().ToCompactString(), Test.IsWhole(), *Test.Log));
		TestTrue(TEXT("Vent gone: stands on the floor"), !Test.State->IsTraversing() && Test.IsWhole() && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 8.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalVentPlayerTest, "VentPlayer")
bool FEnemyTraversalVentPlayerTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	// The player lies in the vent. Seen going in: the Enemy follows and strikes from 1 m. Otherwise it does not know.
	for (const bool bSeen : { true, false })
	{
		FVentWorld Test({ FVector(0, 0, LowVent), FVector(700, 0, LowVent) });
		if (!bSeen) { Test.Point->SetActorLocation(Test.Enemy->GetActorLocation()); }
		ACharacterPlayer* Player = Test.Scope.Player;
		Player->GetPlayerMovementComponent()->SetComponentTickEnabled(false);
		Player->GetCapsuleComponent()->SetCapsuleSize(30.f, 30.f);
		const FVector Hidden(450.f, 0.f, FloorZ + 36.f);
		// Seen far from the vent, then gone.
		Player->SetActorLocation(bSeen ? Hidden : FVector(-400.f, 1500.f, FloorZ + 90.f), false, nullptr, ETeleportType::TeleportPhysics);
		Test.Scope.World->GetTimerManager().ClearAllTimersForObject(Test.Enemy->GetController());
		*FindFProperty<FBoolProperty>(Test.State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(Test.State) = false;
		UHealthComponent* Health = Player->FindComponentByClass<UHealthComponent>();
		float Damage = 0.f, Nearest = BIG_NUMBER, InVent = 0.f;
		Test.State->SetTarget(Player);
		Test.State->OnTargetFound();
		Test.State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		if (!bSeen) { Test.State->OnTargetMissed(); }
		Player->SetActorLocation(Hidden, false, nullptr, ETeleportType::TeleportPhysics);
		Test.Run(12.f, [&]
		{
			Test.State->SetTarget(Player);
			if (bSeen && !Test.State->IsTargetCurrentlyVisible()) { Test.State->OnTargetFound(); }
			if (!bSeen && Test.State->IsTargetCurrentlyVisible()) { Test.State->OnTargetMissed(); }
			Damage += Health->GetMaxHealth() - Health->GetCurrentHealth();
			Health->LoadHealthSaveData(Health->GetMaxHealth());
			if (Test.Mover->IsInPassage())
			{
				InVent += 0.05f;
				Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist(Test.Enemy->GetActorLocation(), Player->GetActorLocation())));
			}
		});
		AddInfo(FString::Printf(TEXT("run player seen %d: in the vent %.1f s, nearest %.0f, damage %.0f%s"), bSeen, InVent, Nearest, Damage, *Test.Log.Left(900)));
		if (bSeen)
		{
			TestTrue(TEXT("Follows into the vent"), InVent > 3.f);
			TestTrue(TEXT("Stops in front of the player"), Nearest > 120.f && Nearest < 165.f);
			TestTrue(TEXT("Strikes"), Damage > 0.f);
			// The player gets out at the other end.
			Player->SetActorLocation(FVector(1300.f, 300.f, FloorZ + 90.f), false, nullptr, ETeleportType::TeleportPhysics);
			Test.Run(5.f, [&] { Health->LoadHealthSaveData(Health->GetMaxHealth()); });
			TestTrue(TEXT("Comes out after the player"), !Test.Mover->IsMoving() && Test.Enemy->GetActorLocation().X > 800.f && Test.IsWhole());
		}
		else { TestTrue(TEXT("Not seen: does not go in"), InVent <= 0.f); }
	}
	return true;
}

// -----------------------------------------------------------------------------
// Ceilings
// -----------------------------------------------------------------------------

namespace TraversalTests
{
	/** A closed room from X = 0 to 1600 and Y = 0 to 1200. */
	struct FCeilingWorld
	{
		const FScope Scope;
		TArray<AStaticMeshActor*> Walls;
		AStaticMeshActor* Ceiling = nullptr;
		float Height = 360.f;
		AEnemyBase* Enemy = nullptr;
		UEnemyStateMachineComponent* State = nullptr;
		UEnemyTraversalComponent* Mover = nullptr;

		static constexpr float Length = 1600.f, Width = 1200.f;

		AStaticMeshActor* AddBox(const FVector& Location, const FVector& Size, bool bStatic = true) const
		{
			TSet<AStaticMeshActor*> Before;
			for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It) { Before.Add(*It); }
			Scope.SpawnBox(Location, Size);
			for (TActorIterator<AStaticMeshActor> It(Scope.World); It; ++It)
			{
				if (Before.Contains(*It)) { continue; }
				if (bStatic) { It->SetMobility(EComponentMobility::Static); }
				return *It;
			}
			return nullptr;
		}

		explicit FCeilingWorld(float InHeight = 360.f, const FVector& EnemyAt = FVector(250.f, 600.f, 0.f), const FVector& PlayerAt = FVector(-4000.f, 4000.f, 0.f), bool bStatic = true, TFunctionRef<void(const FCeilingWorld&)> Build = [](const FCeilingWorld&) {})
			: Scope(PlayerAt), Height(InHeight)
		{
			const float Middle = FloorZ + Height * 0.5f;
			Walls.Add(AddBox(FVector(-10.f, Width * 0.5f, Middle), FVector(20.f, Width + 40.f, Height), bStatic));
			Walls.Add(AddBox(FVector(Length + 10.f, Width * 0.5f, Middle), FVector(20.f, Width + 40.f, Height), bStatic));
			Walls.Add(AddBox(FVector(Length * 0.5f, -10.f, Middle), FVector(Length, 20.f, Height), bStatic));
			Walls.Add(AddBox(FVector(Length * 0.5f, Width + 10.f, Middle), FVector(Length, 20.f, Height), bStatic));
			Ceiling = AddBox(FVector(Length * 0.5f, Width * 0.5f, FloorZ + Height + 10.f), FVector(Length + 40.f, Width + 40.f, 20.f), bStatic);
			Build(*this);
			BuildNavigation(Scope);
			TickWithNavigation(Scope, 0.5f, [] {});
			Enemy = Scope.Spawn<AEnemyBase>(LoadClass<AEnemyBase>(nullptr, TEXT("/Game/BORANAGA/Enemy/EnemyPawn/BP_EnemyMonster_B.BP_EnemyMonster_B_C")), FTransform(FRotator(0.f, 40.f, 0.f), FVector(EnemyAt.X, EnemyAt.Y, FloorZ + 122.f)));
			if (!Enemy->GetController()) { Enemy->SpawnDefaultController(); }
			Enemy->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Enemy->GetMesh()->bEnableUpdateRateOptimizations = false;
			State = Enemy->GetStateMachineComponent();
			Mover = Enemy->GetTraversalComponent();
			// Only what the test asks for.
			Enemy->GetDecisionComponent()->SetComponentTickEnabled(false);
			Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetDecisionComponent());
			Scope.World->GetTimerManager().ClearAllTimersForObject(Enemy->GetController());
			*FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(State) = false;
			SetStrategic(false);
			TickWithNavigation(Scope, 0.2f, [] {});
		}

		void SetStrategic(bool bOn) const { *FindFProperty<FBoolProperty>(State->GetClass(), TEXT("bEnableStrategicAI"))->ContainerPtrToValuePtr<bool>(State) = bOn; }
		FVector At(float X, float Y) const { return FVector(X, Y, FloorZ); }
		float GetHeight() const { return Enemy->GetActorLocation().Z - FloorZ; }
		bool IsWhole() const
		{
			const ACharacter* Default = Enemy->GetClass()->GetDefaultObject<ACharacter>();
			return !Mover->HasSmallBody() && Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 119.f && Enemy->GetMesh()->GetRelativeTransform().Equals(Default->GetMesh()->GetRelativeTransform(), 0.5) && !Enemy->GetSurfaceHitBody()->IsQueryCollisionEnabled();
		}
		bool IsInside() const
		{
			const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(Enemy);
			return Scope.World->OverlapBlockingTestByChannel(Enemy->GetActorLocation(), FQuat::Identity, Capsule->GetCollisionObjectType(),
				FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() - 2.f, FMath::Max(Capsule->GetScaledCapsuleHalfHeight() - 2.f, Capsule->GetScaledCapsuleRadius() - 2.f)), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
		}
		/** Furthest out of the room. */
		float GetOut(const FVector& Place) const { return FMath::Max3(FMath::Max(-Place.X, Place.X - Length), FMath::Max(-Place.Y, Place.Y - Width), Place.Z - FloorZ - Height); }
		bool WaitForCeiling(float Seconds = 12.f) const
		{
			for (float Time = 0.f; Time < Seconds && !Mover->IsOnCeiling(); Time += 0.05f) { TickWithNavigation(Scope, 0.05f, [] {}); }
			return Mover->IsOnCeiling();
		}

		/** The player with a controller, looking there. */
		void Look(const FVector& Way) const
		{
			if (!Scope.Player->GetController()) { Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity)->Possess(Scope.Player); }
			Scope.Player->GetController()->SetControlRotation(Way.Rotation());
			Scope.Player->SetActorRotation(FRotator(0.f, Way.Rotation().Yaw, 0.f));
		}
		void See() const
		{
			State->SetTarget(Scope.Player);
			State->OnTargetFound();
		}
		bool Submit(EEnemyStateType Exec, EEnemyStrategy Strategy, const FVector& Goal, AEnemyTacticalPoint* Point = nullptr) const
		{
			SetStrategic(true);
			FEnemyActionIntent Intent;
			Intent.PlanId = ++LastPlan + 1000;
			Intent.Strategy = Strategy;
			Intent.ExecState = Exec;
			Intent.GoalLocation = Goal;
			Intent.bHasGoal = true;
			Intent.TacticalPoint = Point;
			Intent.FacingDirection = FVector::ForwardVector;
			Intent.ExpireTime = Scope.World->GetTimeSeconds() + 60.f;
			return State->SubmitIntent(Intent);
		}
		AEnemyTacticalPoint* AddPoint(const FVector& Place, EEnemyTacticalPointType Type) const
		{
			AEnemyTacticalPoint* Point = Scope.Spawn<AEnemyTacticalPoint>(AEnemyTacticalPoint::StaticClass(), FTransform(Place + FVector(0.f, 0.f, 10.f)));
			Point->PointTypes = static_cast<int32>(Type);
			return Point;
		}
		mutable int32 LastPlan = 0;
	};
}

TRAVERSAL_TEST(FEnemyTraversalCeilingTest, "Ceiling")
bool FEnemyTraversalCeilingTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	struct FCase { const TCHAR* Name; float Height; float Hold; int32 Things; };
	for (const FCase& Case : { FCase{ TEXT("Low, across"), 320.f, 0.f, 0 }, FCase{ TEXT("Across"), 360.f, 0.f, 0 }, FCase{ TEXT("There and back"), 440.f, 1.f, 0 }, FCase{ TEXT("High"), 580.f, 0.f, 0 },
		FCase{ TEXT("Round a beam"), 400.f, 0.f, 1 }, FCase{ TEXT("Below pipes"), 400.f, 0.f, 2 }, FCase{ TEXT("Beams in the corners"), 400.f, 0.f, 3 }, FCase{ TEXT("Walls that bulge"), 400.f, 0.f, 4 } })
	{
		const FString Name = FString(Case.Name) + TEXT(": ");
		const FCeilingWorld Test(Case.Height, FVector(250.f, 600.f, 0.f), FVector(-4000.f, 4000.f, 0.f), true, [&](const FCeilingWorld& World)
		{
			if (Case.Things == 1) { World.AddBox(FVector(800.f, 450.f, FloorZ + Case.Height - 40.f), FVector(60.f, 900.f, 80.f)); }
			for (const float X : { 0.f, FCeilingWorld::Length })
			{
				if (Case.Things == 3) { World.AddBox(FVector(X, 600.f, FloorZ + Case.Height - 20.f), FVector(80.f, 1200.f, 40.f)); }
				if (Case.Things == 4) { World.AddBox(FVector(X, 600.f, FloorZ + 70.f), FVector(30.f, 1200.f, 60.f)); }
			}
			if (Case.Things == 2) { World.AddBox(FVector(800.f, 600.f, FloorZ + Case.Height - 7.f), FVector(14.f, 1200.f, 14.f)); }
		});
		const FVector Goal = Test.At(1300.f, 600.f);
		const double Before = FPlatformTime::Seconds();
		const TCHAR* Problem = Test.State->StartCeiling(Goal, Case.Hold, true);
		const double Search = (FPlatformTime::Seconds() - Before) * 1000.0;
		TestNull(Name + TEXT("finds a way"), Problem);
		if (Problem)
		{
			AddInfo(FString::Printf(TEXT("run %s %s"), *Name, Problem));
			continue;
		}
		TestTrue(Name + TEXT("the state pauses"), Test.State->IsTraversing());
		FVector Last = Test.Enemy->GetActorLocation();
		FTransform LastMesh = Test.Enemy->GetMesh()->GetComponentTransform();
		float Fastest = 0.f, MeshFastest = 0.f, MeshTurn = 0.f, Slip = 0.f, OnCeiling = 0.f, Time = 0.f, Done = -1.f, Out = -BIG_NUMBER, Nearest = BIG_NUMBER;
		bool bInside = false;
		int32 Held = 0, Loose = 0;
		FString OutBone;
		FVector LastPlant[4];
		float PlantAge[4] = {};
		TickWithNavigation(Test.Scope, Case.Hold > 0.f ? 32.f : 22.f, [&]
		{
			Time += 0.05f;
			const FVector At = Test.Enemy->GetActorLocation();
			const FTransform Mesh = Test.Enemy->GetMesh()->GetComponentTransform();
			if (Test.Mover->IsMoving())
			{
				Fastest = FMath::Max(Fastest, FVector::Dist(At, Last) / 0.05f);
				MeshFastest = FMath::Max(MeshFastest, FVector::Dist(Mesh.TransformPosition(FVector(0.0, 0.0, 70.0)), LastMesh.TransformPosition(FVector(0.0, 0.0, 70.0))) / 0.05f);
				MeshTurn = FMath::Max(MeshTurn, FMath::RadiansToDegrees(static_cast<float>(Mesh.GetRotation().AngularDistance(LastMesh.GetRotation()))));
				bInside |= Test.IsInside();
				if (Test.Mover->IsOnCeiling())
				{
					OnCeiling += 0.05f;
					Nearest = FMath::Min(Nearest, FVector::Dist2D(At, Goal));
				}
			}
			else if (Done < 0.f) { Done = Time; }
			const UEnemyAnimInstance* Anim = Cast<UEnemyAnimInstance>(Test.Enemy->GetMesh()->GetAnimInstance());
			if (Test.Mover->GetCrawl() >= 1.f)
			{
				const TCHAR* Bones[] = { TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r") };
				for (int32 Index = 0; Index < 4; ++Index)
				{
					const FVector Bone = Test.Enemy->GetMesh()->GetBoneLocation(Bones[Index]);
					const FEnemyCrawlPose::FLimb& Limb = Anim->GetCrawlPose().Limbs[Index];
					PlantAge[Index] = Limb.Step >= 1.f ? PlantAge[Index] + 0.05f : 0.f;
					if (PlantAge[Index] > 0.12f) { Slip = FMath::Max(Slip, static_cast<float>(FVector::Dist(Bone, LastPlant[Index]))); }
					if (PlantAge[Index] > 0.f) { Test.GetOut(Bone) > -30.f || Bone.Z - FloorZ < 25.f ? ++Held : ++Loose; }
					LastPlant[Index] = Bone;
				}
				for (const TCHAR* BoneName : { TEXT("head"), TEXT("pelvis"), TEXT("spine_03"), TEXT("calf_l"), TEXT("calf_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r") })
				{
					const float Far = Test.GetOut(Test.Enemy->GetMesh()->GetBoneLocation(BoneName));
					if (Far > Out) { Out = Far; OutBone = FString::Printf(TEXT("%s in piece %s"), BoneName, *Test.State->DescribeTraversal()); }
				}
			}
			Last = At;
			LastMesh = Mesh;
		});
		AddInfo(FString::Printf(TEXT("run %s search %.2f ms, done %.1fs, on the ceiling %.1fs, fastest %.0f, mesh %.0f cm/s %.0f deg, slip %.1f, held %d loose %d, out %.0f (%s), nearest %.0f, inside %d, end %d at %s"), *Name, Search, Done, OnCeiling, Fastest, MeshFastest, MeshTurn, Slip, Held, Loose, Out, *OutBone, Nearest, bInside, static_cast<int32>(Test.Mover->GetLastEnd()), *Test.Enemy->GetActorLocation().ToCompactString()));
		TestTrue(Name + TEXT("arrives"), Done > 0.f && Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && !Test.State->IsTraversing());
		TestFalse(Name + TEXT("never inside anything"), bInside);
		TestTrue(Name + TEXT("no jumps"), Fastest < 340.f && MeshFastest < 700.f && MeshTurn < 32.f);
		// Below pipes the arms are nearly stretched. On the way round a beam they reach for nothing for a moment.
		TestTrue(Name + TEXT("hands and feet hold"), Slip < (Case.Things == 2 ? 12.f : 6.f) && Loose <= Held / (Case.Things == 3 ? 30 : 50));
		TestTrue(Name + TEXT("the body stays in the room"), Out < 5.f);
		TestTrue(Name + TEXT("whole again"), Test.IsWhole());
		TestTrue(Name + TEXT("on the floor"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f);
		if (Case.Hold > 0.f) { TestTrue(Name + TEXT("was above the place"), Nearest < 5.f); }
		else { TestTrue(Name + TEXT("comes down near the goal"), FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal) < 400.f); }
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalCeilingRulesTest, "CeilingRules")
bool FEnemyTraversalCeilingRulesTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const auto Refuses = [&](const FCeilingWorld& Test, const TCHAR* Name, float Hold = 0.f)
	{
		const double Before = FPlatformTime::Seconds();
		const TCHAR* Problem = Test.State->StartCeiling(Test.At(1300.f, 600.f), Hold, true);
		AddInfo(FString::Printf(TEXT("run %s: %s, %.2f ms"), Name, Problem ? Problem : TEXT("starts"), (FPlatformTime::Seconds() - Before) * 1000.0));
		TestTrue(Name, Problem && Test.IsWhole() && !Test.State->IsTraversing());
	};
	Refuses(FCeilingWorld(300.f), TEXT("Too low"));
	Refuses(FCeilingWorld(660.f), TEXT("Too high"));
	Refuses(FCeilingWorld(360.f, FVector(250.f, 600.f, 0.f), FVector(-4000.f, 4000.f, 0.f), false), TEXT("Not on what can move"));
	const auto Beam = [](const FCeilingWorld& World) { World.AddBox(FVector(800.f, 600.f, FloorZ + World.Height - 40.f), FVector(60.f, 1200.f, 80.f)); };
	Refuses(FCeilingWorld(360.f, FVector(250.f, 600.f, 0.f), FVector(-4000.f, 4000.f, 0.f), true, Beam), TEXT("A beam from wall to wall"));
	Refuses(FCeilingWorld(360.f, FVector(250.f, 600.f, 0.f), FVector(-4000.f, 4000.f, 0.f), true, Beam), TEXT("A beam from wall to wall, ambush"), 2.f);
	{
		const FCeilingWorld Test;
		Test.Enemy->GetCharacterMovement()->DisableMovement();
		Refuses(Test, TEXT("Not on its feet"));
	}
	{
		// Every wall near the goal is closer than 2 m to the player.
		const FCeilingWorld Test(360.f, FVector(250.f, 600.f, 0.f), FVector(1380.f, 600.f, 0.f));
		Test.See();
		const TCHAR* Problem = Test.State->StartCeiling(Test.At(1300.f, 600.f), 0.f, true);
		TestTrue(TEXT("Keeps 2 m away from the player"), Problem || FVector::Dist2D(Test.Mover->GetPlan().ExitLocation, Test.Scope.Player->GetActorLocation()) >= 200.f);
	}
	{
		const FCeilingWorld Test;
		const auto SetState = [&](EEnemyStateType NewState) { *CastFieldChecked<FEnumProperty>(Test.State->GetClass()->FindPropertyByName(TEXT("CurrentState")))->ContainerPtrToValuePtr<EEnemyStateType>(Test.State) = NewState; };
		SetState(EEnemyStateType::Patrol);
		TestFalse(TEXT("Not on patrol"), Test.State->CanUseCeiling());
		SetState(EEnemyStateType::Stalk);
		TestTrue(TEXT("Stalk may"), Test.State->CanUseCeiling());
		Settings(Test.Enemy).bEnableCeiling = false;
		TestFalse(TEXT("Turned off"), Test.State->CanUseCeiling());
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalCeilingFallTest, "CeilingFall")
bool FEnemyTraversalCeilingFallTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const auto Land = [&](const FCeilingWorld& Test, const TCHAR* Name, EEnemyTraversalEnd Why)
	{
		TestEqual(FString(Name) + TEXT(": lets go"), static_cast<int32>(Test.Mover->GetLastEnd()), static_cast<int32>(Why));
		bool bInside = false;
		TickWithNavigation(Test.Scope, 1.8f, [&] { bInside |= Test.IsInside(); });
		AddInfo(FString::Printf(TEXT("run %s: height %.1f whole %d inside %d"), Name, Test.GetHeight(), Test.IsWhole(), bInside));
		TestTrue(FString(Name) + TEXT(": on the floor and whole"), FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 6.f && Test.IsWhole() && !bInside && !Test.State->IsTraversing());
	};
	const auto Hang = [&](const FCeilingWorld& Test)
	{
		TestNull(TEXT("Starts"), Test.State->StartCeiling(Test.At(1300.f, 600.f), 0.f, true));
		TestTrue(TEXT("Hangs"), Test.WaitForCeiling());
		TickWithNavigation(Test.Scope, 0.8f, [] {});
		TestTrue(TEXT("Still hangs"), Test.Mover->IsOnCeiling());
	};
	for (const float Height : { 330.f, 560.f })
	{
		const FCeilingWorld Test(Height);
		Hang(Test);
		Hit(Test.Enemy, Test.Scope, Test.Enemy->GetMaxHealth() * 0.2f);
		Land(Test, *FString::Printf(TEXT("Damage at %.0f"), Height), EEnemyTraversalEnd::Damage);
	}
	{
		const FCeilingWorld Test;
		Hang(Test);
		Test.State->ApplyFlashBlind(1.f, true);
		Land(Test, TEXT("Startled"), EEnemyTraversalEnd::Startled);
	}
	{
		const FCeilingWorld Test;
		Hang(Test);
		Test.Ceiling->Destroy();
		TickWithNavigation(Test.Scope, 0.1f, [] {});
		Land(Test, TEXT("Ceiling gone"), EEnemyTraversalEnd::SupportLost);
	}
	{
		// The panel of a lamp is a ceiling until it breaks.
		ADestructibleLight* Lamp = nullptr;
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), FVector(-4000.f, 4000.f, 0.f), true, [&](const FCeilingWorld& World)
		{
			World.Ceiling->Destroy();
			Lamp = World.Scope.Spawn<ADestructibleLight>(ADestructibleLight::StaticClass(), FTransform(World.At(800.f, 600.f) + FVector(0.f, 0.f, 410.f)));
			UStaticMeshComponent* Panel = nullptr;
			for (UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(Lamp)) { if (Mesh->GetName() == TEXT("IntactMesh")) { Panel = Mesh; } }
			Panel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Panel->SetCollisionProfileName(TEXT("BlockAll"));
			Panel->SetWorldScale3D(FVector(16.4, 12.4, 0.2));
		});
		Hang(Test);
		FDamageParams Damage;
		Damage.DamageAmount = 100000.f;
		Lamp->ReceiveDamage(Damage);
		TickWithNavigation(Test.Scope, 0.1f, [] {});
		Land(Test, TEXT("Lamp breaks"), EEnemyTraversalEnd::SupportLost);
	}
	{
		const FCeilingWorld Test;
		Hang(Test);
		Test.AddBox(Test.Enemy->GetActorLocation() + FVector(170.f, 0.f, 0.f), FVector(20.f, 600.f, 90.f));
		TickWithNavigation(Test.Scope, 4.f, [] {});
		Land(Test, TEXT("Blocked"), EEnemyTraversalEnd::Blocked);
	}
	{
		const FCeilingWorld Test;
		Hang(Test);
		Hit(Test.Enemy, Test.Scope, 100000.f);
		TickWithNavigation(Test.Scope, 1.8f, [] {});
		float Lowest = BIG_NUMBER, Highest = -BIG_NUMBER;
		for (const TCHAR* Bone : { TEXT("pelvis"), TEXT("head"), TEXT("foot_l"), TEXT("foot_r") })
		{
			const float Above = static_cast<float>(Test.Enemy->GetMesh()->GetBoneLocation(Bone).Z) - FloorZ;
			Lowest = FMath::Min(Lowest, Above);
			Highest = FMath::Max(Highest, Above);
		}
		AddInfo(FString::Printf(TEXT("run dead: bones %.0f to %.0f"), Lowest, Highest));
		TestTrue(TEXT("Dead: lies on the floor"), Test.Enemy->IsDead() && Lowest > -10.f && Lowest < 40.f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalCeilingAmbushTest, "CeilingAmbush")
bool FEnemyTraversalCeilingAmbushTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	struct FCase { const TCHAR* Name; FVector From; FVector Way; };
	for (const FCase& Case : { FCase{ TEXT("Passes right below"), FVector(1500.f, 600.f, 0.f), FVector(-250.f, 0.f, 0.f) }, FCase{ TEXT("Passes beside it"), FVector(1500.f, 740.f, 0.f), FVector(-250.f, 0.f, 0.f) }, FCase{ TEXT("Stands there"), FVector(950.f, 700.f, 0.f), FVector::ZeroVector } })
	{
		const FString Name = FString(Case.Name) + TEXT(": ");
		const FCeilingWorld Test(400.f, FVector(300.f, 600.f, 0.f), FVector(3500.f, 3500.f, 0.f));
		AEnemyTacticalPoint* Point = Test.AddPoint(Test.At(800.f, 600.f), EEnemyTacticalPointType::CeilingAmbush);
		TestTrue(Name + TEXT("the plan starts"), Test.Submit(EEnemyStateType::AmbushWait, EEnemyStrategy::Ambush, Point->GetActorLocation(), Point));
		// A lead, or there would be nobody to wait for.
		Test.State->SetTarget(Test.Scope.Player);
		Test.State->OnTargetFound();
		Test.State->OnTargetMissed();
		for (int32 Index = 0; Index < 300 && !Test.Mover->IsHoldingStill(); ++Index) { TickWithNavigation(Test.Scope, 0.05f, [] {}); }
		TestTrue(Name + TEXT("waits above the point"), Test.Mover->IsHoldingStill() && FVector::Dist2D(Test.Enemy->GetActorLocation(), Point->GetActorLocation()) < 5.f);
		TickWithNavigation(Test.Scope, 0.5f, [] {});

		Test.Scope.Player->SetActorLocation(FVector(Case.From.X, Case.From.Y, FloorZ + 98.f), false, nullptr, ETeleportType::TeleportPhysics);
		Test.Look(Case.Way.IsZero() ? FVector::ForwardVector : Case.Way);
		float Time = 0.f, Dropped = -1.f, Landed = -1.f, Blow = -1.f, Behind = 0.f, Apart = BIG_NUMBER, Touched = 0.f;
		FString States;
		UHealthComponent* Health = Test.Scope.Player->FindComponentByClass<UHealthComponent>();
		for (int32 Index = 0; Index < 360; ++Index)
		{
			const bool bWalks = Landed < 0.f && !Case.Way.IsZero();
			Test.Scope.Player->GetPlayerMovementComponent()->SetMovementInputVector(FVector2D(0.f, bWalks ? 1.f : 0.f));
			if (bWalks) { Test.Scope.Player->AddMovementInput(Case.Way.GetSafeNormal()); }
			Test.Scope.Tick(0.025f, 0.025f);
			FPlatformProcess::Sleep(0.002f);
			Time += 0.025f;
			// It lands with its face to the player.
			if (Landed > 0.f && !Test.State->IsTargetCurrentlyVisible()) { Test.See(); }
			if (!States.EndsWith(StateName(Test.Enemy))) { States += FString::Printf(TEXT(" %.1f "), Time) + StateName(Test.Enemy); }
			if (Dropped < 0.f && Test.Mover->IsFalling()) { Dropped = Time; }
			if (Dropped > 0.f && Landed < 0.f && !Test.State->IsTraversing())
			{
				Landed = Time;
				const FVector Away = Test.Enemy->GetActorLocation() - Test.Scope.Player->GetActorLocation();
				Apart = Away.Size2D();
				Behind = FVector::DotProduct(Away.GetSafeNormal2D(), Test.Scope.Player->GetActorForwardVector());
			}
			if (Landed > 0.f && Blow < 0.f && Health->GetCurrentHealth() < Health->GetMaxHealth()) { Blow = Time; }
			if (Landed < 0.f) { Touched = FMath::Max(Touched, Health->GetMaxHealth() - Health->GetCurrentHealth()); }
			Health->LoadHealthSaveData(Health->GetMaxHealth());
		}
		AddInfo(FString::Printf(TEXT("run %s dropped %.2f landed %.2f blow %.2f, %.0f cm away, behind %.2f, hurt before %.0f, states%s, whole %d"), *Name, Dropped, Landed, Blow, Apart, Behind, Touched, *States, Test.IsWhole()));
		TestTrue(Name + TEXT("drops"), Dropped > 0.f && Landed > Dropped && Landed - Dropped < 1.2f);
		TestTrue(Name + TEXT("lands beside the player, behind the back"), Apart > 85.f && Apart < 300.f && Behind < -0.3f);
		TestTrue(Name + TEXT("goes on to chase"), States.Contains(TEXT("Chase")));
		TestTrue(Name + TEXT("and hits"), Blow > 0.f);
		TestTrue(Name + TEXT("the fall does not hurt, and no blow within half a second"), Touched <= 0.f && (Blow < 0.f || Blow - Landed >= 0.45f));
		TestTrue(Name + TEXT("whole"), Test.IsWhole() && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 8.f);
	}
	{
		// Nobody comes: climbs down again, and that plan is over.
		const FCeilingWorld Test(400.f, FVector(300.f, 600.f, 0.f), FVector(3500.f, 3500.f, 0.f));
		AEnemyTacticalPoint* Point = Test.AddPoint(Test.At(800.f, 600.f), EEnemyTacticalPointType::CeilingAmbush);
		int32 Ended = -1;
		Test.State->OnPlanFinished.AddLambda([&](int32, EEnemyPlanResult Result) { Ended = static_cast<int32>(Result); });
		Test.Submit(EEnemyStateType::AmbushWait, EEnemyStrategy::Ambush, Point->GetActorLocation(), Point);
		Test.State->SetTarget(Test.Scope.Player);
		Test.State->OnTargetFound();
		Test.State->OnTargetMissed();
		TestTrue(TEXT("Climbs up"), Test.WaitForCeiling());
		float Time = 0.f, Down = -1.f;
		TickWithNavigation(Test.Scope, 40.f, [&] { Time += 0.05f; if (Down < 0.f && !Test.State->IsTraversing()) { Down = Time; } });
		AddInfo(FString::Printf(TEXT("run nobody comes: down after %.1f s, plan ended %d, end %d, now %s"), Down, Ended, static_cast<int32>(Test.Mover->GetLastEnd()), *StateName(Test.Enemy)));
		TestTrue(TEXT("Climbs down again"), Down > 0.f && Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && Test.IsWhole() && !Test.State->IsTraversing());
		TestEqual(TEXT("The plan is over"), Ended, static_cast<int32>(EEnemyPlanResult::Timeout));
	}
	{
		// An ordinary point: stays on the floor.
		const FCeilingWorld Test(400.f, FVector(300.f, 600.f, 0.f), FVector(3500.f, 3500.f, 0.f));
		AEnemyTacticalPoint* Point = Test.AddPoint(Test.At(800.f, 600.f), EEnemyTacticalPointType::Ambush);
		Test.Submit(EEnemyStateType::AmbushWait, EEnemyStrategy::Ambush, Point->GetActorLocation(), Point);
		TickWithNavigation(Test.Scope, 1.f, [] {});
		TestFalse(TEXT("Not above an ordinary point"), Test.State->IsTraversing());
	}
	return true;
}

namespace TraversalTests
{
	/** A chase in the closed room, step by step. */
	struct FCeilingChase
	{
		const FCeilingWorld& Test;
		float Time = 0.f, Climbed = -1.f, Hung = -1.f, Dropped = -1.f, Landed = -1.f, Apart = -1.f;
		FVector LandedAt = FVector::ZeroVector;
		bool bSees = true;
		bool bAims = false;

		explicit FCeilingChase(const FCeilingWorld& InTest) : Test(InTest)
		{
			Test.See();
			Test.State->RequestStateTransition(EEnemyStateType::Chase, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::ForcedCombat);
		}

		void Aim() const
		{
			UCameraComponent* Camera = Test.Scope.Player->GetCameraComponent();
			Camera->SetWorldRotation((Test.Enemy->GetActorLocation() - Camera->GetComponentLocation()).Rotation());
		}

		/** Until it stands on the floor again or, without a climb, until the time is over. */
		void Run(float Seconds, TFunctionRef<void()> Each = [] {})
		{
			Climbed = Hung = Dropped = Landed = Apart = -1.f;
			for (const float End = Time + Seconds; Time < End && Landed < 0.f;)
			{
				if (bSees && !Test.State->IsTargetCurrentlyVisible()) { Test.State->OnTargetFound(); }
				if (bAims) { Aim(); }
				Each();
				TickWithNavigation(Test.Scope, 0.05f, [] {});
				Time += 0.05f;
				if (Climbed < 0.f && Test.State->IsTraversing()) { Climbed = Time; }
				if (Hung < 0.f && Test.Mover->IsOnCeiling()) { Hung = Time; }
				if (Climbed > 0.f && Dropped < 0.f && Test.Mover->IsFalling()) { Dropped = Time; }
				if (Climbed > 0.f && !Test.State->IsTraversing())
				{
					Landed = Time;
					LandedAt = Test.Enemy->GetActorLocation();
					Apart = FVector::Dist2D(LandedAt, Test.Scope.Player->GetActorLocation());
				}
			}
		}

		FString Describe() const
		{
			return FString::Printf(TEXT("climbed %.2f ceiling %.2f dropped %.2f landed %.2f, %.0f cm apart, %s, whole %d"), Climbed, Hung, Dropped, Landed, Apart, *StateName(Test.Enemy), Test.IsWhole());
		}
	};

	AWeapon* GiveRifleTo(const FScope& Scope)
	{
		UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
		AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C")), Scope.Player->GetActorLocation(), FRotator::ZeroRotator, true);
		if (!PickUp || Inventory->TryStorePickup(PickUp) != EPickupResult::Stored) { return nullptr; }
		if (!Inventory->GetHeldWeapon()) { Inventory->SelectQuickSlot(0); }
		Scope.Tick(3.f);
		return Inventory->GetHeldWeapon();
	}
}

TRAVERSAL_TEST(FEnemyTraversalCeilingChaseTest, "CeilingChase")
bool FEnemyTraversalCeilingChaseTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FVector Near(200.f, 600.f, 0.f), Far(1400.f, 600.f, 0.f);
	const auto Lands = [&](FCeilingChase& Chase, const TCHAR* Name)
	{
		AddInfo(FString::Printf(TEXT("run %s: %s"), Name, *Chase.Describe()));
		const FString Text = FString(Name) + TEXT(": ");
		TestTrue(Text + TEXT("climbs, hangs, drops, lands"), Chase.Climbed > 0.f && Chase.Hung > Chase.Climbed && Chase.Dropped > Chase.Hung && Chase.Landed > Chase.Dropped);
		TestTrue(Text + TEXT("lands 2 to 4 m from the player"), Chase.Apart >= 195.f && Chase.Apart <= 405.f);
		TestTrue(Text + TEXT("stands whole"), Chase.Test.IsWhole() && !Chase.Test.IsInside() && FMath::Abs(FeetZ(Chase.Test.Enemy) - FloorZ) < 8.f);
	};
	const auto SpreadFire = [](const FCeilingWorld& Test)
	{
		for (const float Y : { 100.f, 350.f, 600.f, 850.f, 1100.f })
		{
			FFireZoneParams Params;
			Params.Radius = 170.f;
			Params.Duration = 60.f;
			AFireZone::Start(Test.Scope.World, Test.At(800.f, Y), Params);
		}
		TickWithNavigation(Test.Scope, 1.f, [] {});
	};

	{
		// Nothing in the way and no gun: runs. The same with a wall that is only a small detour.
		for (const bool bWall : { false, true })
		{
			const FCeilingWorld Test(400.f, Near, Far, true, [&](const FCeilingWorld& World) { if (bWall) { World.AddBox(FVector(800.f, 600.f, FloorZ + 100.f), FVector(20.f, 500.f, 200.f)); } });
			FCeilingChase Chase(Test);
			Chase.Run(6.f);
			AddInfo(FString::Printf(TEXT("run free way, wall %d: %s, %.0f cm from the player"), bWall, *Chase.Describe(), FVector::Dist2D(Test.Enemy->GetActorLocation(), Test.Scope.Player->GetActorLocation())));
			TestTrue(TEXT("A free way: stays on the floor and arrives"), Chase.Climbed < 0.f && FVector::Dist2D(Test.Enemy->GetActorLocation(), Test.Scope.Player->GetActorLocation()) < 300.f);
		}
	}
	{
		const FCeilingWorld Test(400.f, Near, Far);
		SpreadFire(Test);
		FCeilingChase Chase(Test);
		const float Health = Test.Enemy->GetCurrentHealth();
		Chase.Run(20.f);
		Lands(Chase, TEXT("Fire"));
		TestTrue(TEXT("Fire: not burnt"), Test.Enemy->GetCurrentHealth() >= Health && !Test.Enemy->GetBurnStatusComponent()->IsBurning());
		UHealthComponent* PlayerHealth = Test.Scope.Player->FindComponentByClass<UHealthComponent>();
		float Blow = -1.f, After = 0.f;
		TickWithNavigation(Test.Scope, 4.f, [&]
		{
			After += 0.05f;
			if (!Test.State->IsTargetCurrentlyVisible()) { Test.State->OnTargetFound(); }
			if (Blow < 0.f && PlayerHealth->GetCurrentHealth() < PlayerHealth->GetMaxHealth()) { Blow = After; }
		});
		AddInfo(FString::Printf(TEXT("run blow %.2f s after the landing"), Blow));
		TestTrue(TEXT("Goes on to attack, not within half a second"), Blow >= 0.45f);
	}
	{
		// Low wall with a gap at one end: sees the player over it.
		const FCeilingWorld Test(400.f, FVector(300.f, 200.f, 0.f), FVector(1000.f, 200.f, 0.f), true, [](const FCeilingWorld& World) { World.AddBox(FVector(650.f, 480.f, FloorZ + 80.f), FVector(20.f, 960.f, 160.f)); });
		FCeilingChase Chase(Test);
		Chase.Run(20.f);
		Lands(Chase, TEXT("Detour"));
	}
	{
		// The light of a flare from wall to wall.
		const FCeilingWorld Test(400.f, Near, FVector(1500.f, 600.f, 0.f));
		const FVector From(700.f, 600.f, FloorZ + 30.f);
		AThrowableWeaponProjectile* Flare = Test.Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(TEXT("Flare")), From, FRotator::ZeroRotator);
		Flare->InitProjectile(Test.Scope.Player, nullptr);
		Flare->LaunchProjectile(From, FVector::DownVector, 50.f);
		Flare->LightFlare();
		TickWithNavigation(Test.Scope, 1.f, [] {});
		FCeilingChase Chase(Test);
		Chase.Run(20.f);
		AddInfo(FString::Printf(TEXT("run light: %s, lands in it %d"), *Chase.Describe(), Test.State->IsLightAvoidedAt(Chase.LandedAt - FVector(0.f, 0.f, 120.f))));
		if (Chase.Climbed > 0.f) { Lands(Chase, TEXT("Light")); }
		TestTrue(TEXT("Light: goes over it"), Chase.Climbed > 0.f);
	}
	{
		// The step aside comes first, then the ceiling.
		const FCeilingWorld Test(400.f, Near, FVector(1500.f, 600.f, 0.f));
		if (!TestNotNull(TEXT("Rifle"), GiveRifleTo(Test.Scope))) { return false; }
		*FindFProperty<FBoolProperty>(Test.State->GetClass(), TEXT("bDodgePlayerAim"))->ContainerPtrToValuePtr<bool>(Test.State) = true;
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		float Dodged = -1.f;
		Chase.Run(20.f, [&] { if (Dodged < 0.f && Test.State->IsAimDodging()) { Dodged = Chase.Time; } });
		AddInfo(FString::Printf(TEXT("run dodge at %.2f: %s"), Dodged, *Chase.Describe()));
		TestTrue(TEXT("Dodges first"), Dodged > 0.f && (Chase.Climbed < 0.f || Chase.Climbed > Dodged) && Test.IsWhole());
	}
	{
		// The gun, then 15 s of rest.
		const FCeilingWorld Test(400.f, Near, Far);
		AWeapon* Rifle = GiveRifleTo(Test.Scope);
		if (!TestNotNull(TEXT("Rifle"), Rifle)) { return false; }
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		Chase.Run(20.f);
		Lands(Chase, TEXT("Gun"));
		TestTrue(TEXT("Not at the first moment"), Chase.Climbed >= 0.6f);
		const float Landed = Chase.Landed;
		Chase.Run(25.f, [&]
		{
			if (Test.State->IsTraversing()) { return; }
			// Kept away, so that only the time counts.
			Test.Enemy->SetActorLocation(FVector(Near.X, Near.Y, Test.Enemy->GetActorLocation().Z));
			Test.Scope.Player->FindComponentByClass<UHealthComponent>()->LoadHealthSaveData(100.f);
		});
		AddInfo(FString::Printf(TEXT("run again %.2f s after the landing"), Chase.Climbed - Landed));
		TestTrue(TEXT("Again only after 15 s"), Chase.Climbed - Landed >= 14.9f && Chase.Climbed - Landed < 17.f);
	}
	{
		// Bullets around it are no reason to let go, the wish to flee is.
		const FCeilingWorld Test(400.f, Near, Far);
		SpreadFire(Test);
		FCeilingChase Chase(Test);
		Chase.Run(12.f, [&]
		{
			if (Chase.Hung < 0.f || Chase.Time > Chase.Hung + 1.f) { return; }
			Test.State->RequestStateTransition(EEnemyStateType::EvadeImpact, EEnemyTransitionReason::ImpactHazard, EEnemyTransitionPriority::Emergency);
			if (Chase.Time < Chase.Hung + 0.01f) { Hit(Test.Enemy, Test.Scope, Test.Enemy->GetMaxHealth() * 0.05f); }
		});
		TestTrue(TEXT("Shots: goes on"), Chase.Dropped > Chase.Hung + 1.5f);
		Lands(Chase, TEXT("Shots"));
	}
	{
		const FCeilingWorld Test(400.f, Near, Far);
		SpreadFire(Test);
		FCeilingChase Chase(Test);
		Chase.Run(12.f, [&]
		{
			if (Chase.Hung > 0.f && Chase.Dropped < 0.f) { Test.State->RequestStateTransition(EEnemyStateType::Flee, EEnemyTransitionReason::Debug, EEnemyTransitionPriority::Survival); }
		});
		AddInfo(FString::Printf(TEXT("run flee: %s"), *Chase.Describe()));
		TestTrue(TEXT("Flees: drops at once"), Chase.Dropped > 0.f && Chase.Dropped - Chase.Hung < 0.3f);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalCeilingChaseLimitsTest, "CeilingChaseLimits")
bool FEnemyTraversalCeilingChaseLimitsTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FVector Near(200.f, 600.f, 0.f), Far(1400.f, 600.f, 0.f);
	enum class ECase { TooNear, TooFar, OtherRoom, Off, Hidden, Searching, NoGun, Nothing };
	for (const ECase Case : { ECase::TooNear, ECase::TooFar, ECase::OtherRoom, ECase::Off, ECase::Hidden, ECase::Searching, ECase::NoGun, ECase::Nothing })
	{
		const FCeilingWorld Test(400.f, Near, Far);
		if (Case != ECase::NoGun && !TestNotNull(TEXT("Rifle"), GiveRifleTo(Test.Scope))) { return false; }
		// Aimed at all the time, but one condition is missing.
		if (Case == ECase::TooNear) { Settings(Test.Enemy).CeilingChaseMinDistance = 1300.f; }
		if (Case == ECase::TooFar) { Settings(Test.Enemy).CeilingChaseMaxDistance = 1000.f; }
		if (Case == ECase::Off) { Settings(Test.Enemy).bUseCeilingInChase = false; }
		if (Case == ECase::OtherRoom)
		{
			TArray<FEnemyTacticalNode> Rooms;
			for (const float X : { 0.f, 800.f })
			{
				FEnemyTacticalNode& Room = Rooms.AddDefaulted_GetRef();
				Room.Id = X > 0.f ? TEXT("B") : TEXT("A");
				Room.Bounds = FBox(FVector(X, 0.f, FloorZ - 10.f), FVector(X + 800.f, 1200.f, FloorZ + 400.f));
				Room.Center = Room.Bounds.GetCenter();
			}
			Test.Scope.World->GetSubsystem<UEnemyTacticalSubsystem>()->SetGraphForTesting(Rooms);
		}
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		if (Case == ECase::Hidden) { Test.State->OnTargetMissed(); }
		Chase.bSees = Case != ECase::Hidden;
		const EEnemyStateType Kept = Case == ECase::Searching ? EEnemyStateType::Search : EEnemyStateType::Chase;
		Chase.Run(4.f, [&]
		{
			if (Test.State->IsTraversing()) { return; }
			Test.Enemy->SetActorLocation(FVector(Near.X, Near.Y, Test.Enemy->GetActorLocation().Z));
			*CastFieldChecked<FEnumProperty>(Test.State->GetClass()->FindPropertyByName(TEXT("CurrentState")))->ContainerPtrToValuePtr<EEnemyStateType>(Test.State) = Kept;
		});
		AddInfo(FString::Printf(TEXT("run case %d: %s"), static_cast<int32>(Case), *Chase.Describe()));
		TestEqual(FString::Printf(TEXT("Case %d: climbs only if nothing is missing"), static_cast<int32>(Case)), Chase.Climbed > 0.f, Case == ECase::Nothing);
	}
	{
		// Too long up there.
		const FCeilingWorld Test(400.f, Near, Far);
		GiveRifleTo(Test.Scope);
		Settings(Test.Enemy).CeilingChaseMaxTime = 2.f;
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		Chase.Run(20.f);
		AddInfo(FString::Printf(TEXT("run time over: %s"), *Chase.Describe()));
		TestTrue(TEXT("Comes down when the time is over"), Chase.Hung > 0.f && FMath::Abs(Chase.Dropped - Chase.Hung - 2.f) < 0.2f && Chase.Apart > 400.f && Test.IsWhole());
	}
	{
		// Loses sight on the way up: goes to where it saw the player, not to where the player is now.
		const FCeilingWorld Test(400.f, FVector(200.f, 300.f, 0.f), FVector(1300.f, 300.f, 0.f));
		GiveRifleTo(Test.Scope);
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		const FVector Seen = Test.Scope.Player->GetActorLocation();
		Chase.Run(20.f, [&]
		{
			if (Chase.Climbed < 0.f || !Chase.bSees) { return; }
			Chase.bSees = Chase.bAims = false;
			Test.State->OnTargetMissed();
			Test.Scope.Player->SetActorLocation(Seen + FVector(0.f, 750.f, 0.f));
		});
		const float FromSeen = FVector::Dist2D(Chase.LandedAt, Seen);
		AddInfo(FString::Printf(TEXT("run lost: %s, %.0f cm from the last seen place"), *Chase.Describe(), FromSeen));
		TestTrue(TEXT("Lost: lands near the last seen place"), Chase.Landed > 0.f && FromSeen >= 195.f && FromSeen <= 405.f);
	}
	{
		// The player comes towards it: drops earlier.
		const FCeilingWorld Test(400.f, Near, Far);
		GiveRifleTo(Test.Scope);
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		Chase.Run(20.f, [&]
		{
			if (Chase.Hung > 0.f && Test.Scope.Player->GetActorLocation().X > 750.f) { Test.Scope.Player->AddActorWorldOffset(FVector(-15.f, 0.f, 0.f)); }
		});
		AddInfo(FString::Printf(TEXT("run comes closer: %s"), *Chase.Describe()));
		TestTrue(TEXT("Comes closer: still 2 to 4 m away"), Chase.Apart >= 195.f && Chase.Apart <= 405.f && Chase.LandedAt.X < 1000.f && Test.IsWhole());
	}
	return true;
}

namespace TraversalTests
{
	/** The whole box is one room, and the Enemy crawls freely. */
	UEnemySurfaceGraphSubsystem* CrawlFreely(const FCeilingWorld& Test)
	{
		FEnemyTacticalNode Room;
		Room.Id = TEXT("Room");
		Room.Bounds = FBox(FVector(0.f, 0.f, FloorZ - 10.f), FVector(FCeilingWorld::Length, FCeilingWorld::Width, FloorZ + Test.Height));
		Room.Center = Room.Bounds.GetCenter();
		Test.Scope.World->GetSubsystem<UEnemyTacticalSubsystem>()->SetGraphForTesting({ Room });
		Settings(Test.Enemy).SurfacePathMode = EEnemySurfacePathMode::FreeCrawl;
		return Test.Scope.World->GetSubsystem<UEnemySurfaceGraphSubsystem>();
	}

	/** Two beams that leave only an S-shaped way. The simple way has one bend at most. */
	void AddMaze(const FCeilingWorld& World)
	{
		World.AddBox(FVector(550.f, 450.f, FloorZ + World.Height - 40.f), FVector(60.f, 900.f, 80.f));
		World.AddBox(FVector(1000.f, 750.f, FloorZ + World.Height - 40.f), FVector(60.f, 900.f, 80.f));
	}
}

TRAVERSAL_TEST(FEnemyTraversalSurfaceGraphTest, "SurfaceGraph")
bool FEnemyTraversalSurfaceGraphTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	const FVector Nobody(-4000.f, 4000.f, 0.f), Begin(200.f, 300.f, 0.f);
	for (const float Hold : { 0.f, 1.f })
	{
		const FCeilingWorld Test(400.f, Begin, Nobody, true, AddMaze);
		const FString Name = Hold > 0.f ? TEXT("There and back: ") : TEXT("Across: ");
		const FVector Goal = Test.At(1350.f, 900.f);
		TestNotNull(Name + TEXT("too hard for the simple way"), Test.State->StartCeiling(Goal, Hold, true));
		UEnemySurfaceGraphSubsystem* Surfaces = CrawlFreely(Test);
		TestNotNull(Name + TEXT("not before the surfaces are known"), Test.State->StartCeiling(Goal, Hold, true));
		TestTrue(Name + TEXT("on their way"), Test.Mover->IsWaitingForSurfaces());
		float Wait = 0.f;
		for (; Wait < 20.f && Test.Mover->IsWaitingForSurfaces(); Wait += 0.05f) { TickWithNavigation(Test.Scope, 0.05f, [] {}); }
		const FEnemySurfaceGraph& Graph = *Surfaces->GetGraphs()[0];
		int32 Counts[4] = {}, Links = 0;
		for (const FEnemySurfaceNode& Node : Graph.Nodes) { ++Counts[Node.bCeiling ? 0 : 1]; Counts[2] += Node.bMount; Counts[3] += Node.bDismount; Links += Node.Links.Num(); }
		AddInfo(FString::Printf(TEXT("run %sceiling %d wall %d mounts %d down %d links %d, %.1f ms in %d frames, longest step %.2f ms"), *Name, Counts[0], Counts[1], Counts[2], Counts[3], Links / 2, Graph.WorkTime * 1000.0, Graph.Frames, Graph.LongestStep * 1000.0));
		const double Before = FPlatformTime::Seconds();
		const TCHAR* Problem = Test.State->StartCeiling(Goal, Hold, true);
		AddInfo(FString::Printf(TEXT("run %s%s, %.2f ms, %d pieces"), *Name, Problem ? Problem : TEXT("starts"), (FPlatformTime::Seconds() - Before) * 1000.0, Test.Mover->GetPlan().Segments.Num()));
		if (!TestNull(Name + TEXT("finds the way"), Problem)) { continue; }
		bool bInside = false;
		float Time = 0.f, Nearest = BIG_NUMBER, Out = -BIG_NUMBER, Blocked = 0.f, Jump = 0.f;
		FQuat Frame = Test.Mover->GetSurfaceFrame();
		TickWithNavigation(Test.Scope, 70.f, [&]
		{
			if (!Test.State->IsTraversing()) { return; }
			Time += 0.05f;
			bInside |= Test.IsInside();
			Out = FMath::Max(Out, Test.GetOut(Test.Enemy->GetActorLocation()));
			if (Test.Mover->IsOnCeiling()) { Nearest = FMath::Min(Nearest, static_cast<float>(FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal))); }
			if (Test.Mover->IsBlocked()) { Blocked += 0.05f; }
			if (Test.Mover->GetCrawl() > 0.9f) { Jump = FMath::Max(Jump, FMath::RadiansToDegrees(static_cast<float>(Frame.AngularDistance(Test.Mover->GetSurfaceFrame())))); }
			Frame = Test.Mover->GetSurfaceFrame();
		});
		AddInfo(FString::Printf(TEXT("run %s%.1f s, end %d, inside %d, out %.0f, blocked %.2f, nearest %.0f, biggest turn in a step %.0f, exit %.0f from the goal, whole %d"), *Name, Time, static_cast<int32>(Test.Mover->GetLastEnd()), bInside, Out, Blocked, Nearest, Jump, FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal), Test.IsWhole()));
		TestTrue(Name + TEXT("arrives"), Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && Test.IsWhole() && !Test.State->IsTraversing() && FMath::Abs(FeetZ(Test.Enemy) - FloorZ) < 8.f);
		TestTrue(Name + TEXT("never in a wall, never stuck"), !bInside && Out < -40.f && Blocked <= 0.f && Jump < 30.f);
		TestTrue(Name + TEXT("comes to the goal"), Hold > 0.f ? Nearest < 125.f : FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal) < 430.f);
	}
	{
		// The simple way serves until the surfaces are known.
		const FCeilingWorld Test(400.f, Begin);
		CrawlFreely(Test);
		TestNull(TEXT("Starts at once in an open room"), Test.State->StartCeiling(Test.At(1350.f, 900.f), 0.f, true));
	}
	{
		// Furniture before all walls but at the far end: walks round it.
		const FCeilingWorld Test(400.f, FVector(450.f, 600.f, 0.f), Nobody, true, [](const FCeilingWorld& World)
		{
			World.AddBox(FVector(400.f, 30.f, FloorZ + 60.f), FVector(800.f, 60.f, 120.f));
			World.AddBox(FVector(400.f, 1170.f, FloorZ + 60.f), FVector(800.f, 60.f, 120.f));
			World.AddBox(FVector(30.f, 600.f, FloorZ + 60.f), FVector(60.f, 1200.f, 120.f));
			World.AddBox(FVector(700.f, 600.f, FloorZ + 60.f), FVector(60.f, 700.f, 120.f));
		});
		UEnemySurfaceGraphSubsystem* Surfaces = CrawlFreely(Test);
		TestTrue(TEXT("Asks for the surfaces"), Test.Mover->IsWaitingForSurfaces());
		Surfaces->FinishAll();
		const TCHAR* Problem = Test.State->StartCeiling(Test.At(500.f, 600.f), 1.f, true);
		AddInfo(FString::Printf(TEXT("run furniture: %s, %d pieces"), Problem ? Problem : TEXT("starts"), Test.Mover->GetPlan().Segments.Num()));
		TestNull(TEXT("Walks round the furniture to a wall"), Problem);
		float Time = 0.f;
		while (Time < 60.f && Test.State->IsTraversing()) { TickWithNavigation(Test.Scope, 0.05f, [] {}); Time += 0.05f; }
		TickWithNavigation(Test.Scope, 1.f, [] {});
		AddInfo(FString::Printf(TEXT("run furniture: %.1f s, end %d, whole %d"), Time, static_cast<int32>(Test.Mover->GetLastEnd()), Test.IsWhole()));
		TestTrue(TEXT("and comes back"), Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && Test.IsWhole());
	}
	{
		// Something from wall to wall that can break.
		ADestructibleLight* Beam = nullptr;
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), Nobody, true, [&](const FCeilingWorld& World)
		{
			Beam = World.Scope.Spawn<ADestructibleLight>(ADestructibleLight::StaticClass(), FTransform(World.At(800.f, 600.f) + FVector(0.f, 0.f, 290.f)));
			UStaticMeshComponent* Panel = nullptr;
			for (UStaticMeshComponent* Mesh : TInlineComponentArray<UStaticMeshComponent*>(Beam)) { if (Mesh->GetName() == TEXT("IntactMesh")) { Panel = Mesh; } }
			Panel->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Panel->SetCollisionProfileName(TEXT("BlockAll"));
			Panel->SetWorldScale3D(FVector(0.6, 12.0, 2.2));
		});
		UEnemySurfaceGraphSubsystem* Surfaces = CrawlFreely(Test);
		Test.Mover->IsWaitingForSurfaces();
		Surfaces->FinishAll();
		const FVector Goal = Test.At(1350.f, 600.f);
		TestNotNull(TEXT("No way past it"), Test.State->StartCeiling(Goal, 0.f, true));
		const double Whole = Surfaces->GetGraphs()[0]->WorkTime;
		FDamageParams Damage;
		Damage.DamageAmount = 100000.f;
		Beam->ReceiveDamage(Damage);
		TestTrue(TEXT("Has to look again"), Surfaces->IsWorking());
		FEnemyTraversalPlan Plan;
		for (float Time = 0.f; Time < 20.f && Surfaces->IsWorking(); Time += 0.05f) { TickWithNavigation(Test.Scope, 0.05f, [] {}); }
		AddInfo(FString::Printf(TEXT("run repair %.1f ms of %.1f ms"), (Surfaces->GetGraphs()[0]->WorkTime - Whole) * 1000.0, Whole * 1000.0));
		Settings(Test.Enemy).CeilingMaxHeight = 600.f;
		int32 Across = 0;
		for (const FEnemySurfaceNode& Node : Surfaces->GetGraphs()[0]->Nodes) { Across += Node.bUsed && Node.bCeiling && FMath::Abs(Node.Place.X - 800.f) < 60.f; }
		AddInfo(FString::Printf(TEXT("run %d places where it was"), Across));
		TestTrue(TEXT("Broken: new places there"), Across > 5);
		TestNull(TEXT("and a way"), Test.State->StartCeiling(Goal, 0.f, true));
	}
	{
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), Nobody);
		UEnemySurfaceGraphSubsystem* Surfaces = CrawlFreely(Test);
		Test.Mover->IsWaitingForSurfaces();
		Surfaces->FinishAll();
		AddMaze(Test);
		// Each try learns more about it, and that part is looked at again.
		int32 Tries = 1;
		while (Test.State->StartCeiling(Test.At(1350.f, 900.f), 0.f, true) && Tries < 12) { ++Tries; TickWithNavigation(Test.Scope, 0.5f, [] {}); }
		AddInfo(FString::Printf(TEXT("run new things: %d tries"), Tries));
		TestTrue(TEXT("Finds the way round new things"), Test.State->IsTraversing());
		float Time = 0.f;
		while (Time < 60.f && Test.State->IsTraversing()) { TickWithNavigation(Test.Scope, 0.05f, [] {}); Time += 0.05f; }
		TickWithNavigation(Test.Scope, 1.f, [] {});
		TestTrue(TEXT("and arrives"), Test.Mover->GetLastEnd() == EEnemyTraversalEnd::Arrived && Test.IsWhole());
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalFreeCrawlChaseTest, "FreeCrawlChase")
bool FEnemyTraversalFreeCrawlChaseTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	for (const bool bFree : { false, true })
	{
		// The player walks along the far wall while the Enemy is on the ceiling.
		const FCeilingWorld Test(400.f, FVector(200.f, 250.f, 0.f), FVector(1350.f, 200.f, 0.f));
		if (!TestNotNull(TEXT("Rifle"), GiveRifleTo(Test.Scope))) { return false; }
		UEnemySurfaceGraphSubsystem* Surfaces = CrawlFreely(Test);
		Test.Mover->IsWaitingForSurfaces();
		Surfaces->FinishAll();
		if (!bFree) { Settings(Test.Enemy).SurfacePathMode = EEnemySurfacePathMode::Planned; }
		FCeilingChase Chase(Test);
		Chase.bAims = true;
		bool bInside = false;
		double Worst = 0.0;
		Chase.Run(25.f, [&]
		{
			bInside |= Test.State->IsTraversing() && Test.IsInside();
			if (Chase.Climbed > 0.f && Test.Scope.Player->GetActorLocation().Y < 1000.f) { Test.Scope.Player->AddActorWorldOffset(FVector(0.f, 8.f, 0.f)); }
		});
		AddInfo(FString::Printf(TEXT("run free %d: %s, inside %d"), bFree, *Chase.Describe(), bInside));
		TestTrue(TEXT("Lands whole"), Chase.Landed > 0.f && Test.IsWhole() && !bInside);
		if (bFree) { TestTrue(TEXT("Follows the player: 2 to 4 m away"), Chase.Apart >= 195.f && Chase.Apart <= 405.f); }
		else { TestTrue(TEXT("The simple way does not follow"), Chase.Apart > 405.f); }
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalCeilingSneakTest, "CeilingSneak")
bool FEnemyTraversalCeilingSneakTest::RunTest(const FString& Parameters)
{
	using namespace TraversalTests;
	{
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), FVector(3500.f, 3500.f, 0.f));
		const FVector Goal = Test.At(1300.f, 600.f);
		Test.State->SetTarget(Test.Scope.Player);
		TestTrue(TEXT("Relocate starts"), Test.Submit(EEnemyStateType::Relocate, EEnemyStrategy::Ambush, Goal));
		TestTrue(TEXT("Goes over the ceiling"), Test.WaitForCeiling());
		float Time = 0.f, Down = -1.f;
		FString States;
		Test.State->OnPlanFinished.AddLambda([&](int32, EEnemyPlanResult Result) { States += FString::Printf(TEXT(" (ended %d at %.2f)"), static_cast<int32>(Result), Time); });
		TickWithNavigation(Test.Scope, 20.f, [&]
		{
			Time += 0.05f;
			if (Down < 0.f && !Test.State->IsTraversing()) { Down = Time; }
			if (!States.EndsWith(StateName(Test.Enemy))) { States += TEXT(" ") + StateName(Test.Enemy); }
		});
		AddInfo(FString::Printf(TEXT("run relocate: down after %.1f, states%s, %.0f cm from the goal"), Down, *States, FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal)));
		TestTrue(TEXT("Then walks to the goal and waits there"), Down > 0.f && FVector::Dist2D(Test.Enemy->GetActorLocation(), Goal) < 130.f && States.Contains(TEXT("AmbushWait")));
	}
	{
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), FVector(3500.f, 3500.f, 0.f));
		Test.Submit(EEnemyStateType::Relocate, EEnemyStrategy::Ambush, Test.At(800.f, 600.f));
		bool bClimbed = false;
		TickWithNavigation(Test.Scope, 2.f, [&] { bClimbed |= Test.State->IsTraversing(); });
		TestFalse(TEXT("A short way: walks"), bClimbed);
	}
	for (const bool bLooks : { false, true })
	{
		const FCeilingWorld Test(400.f, FVector(250.f, 600.f, 0.f), FVector(1450.f, 200.f, 0.f));
		Test.Look(bLooks ? Test.Enemy->GetActorLocation() - Test.Scope.Player->GetActorLocation() : FVector::ForwardVector);
		Test.See();
		Test.Submit(EEnemyStateType::Relocate, EEnemyStrategy::Ambush, Test.At(1300.f, 1000.f));
		bool bClimbed = false;
		TickWithNavigation(Test.Scope, 1.f, [&] { bClimbed |= Test.State->IsTraversing(); });
		TestEqual(bLooks ? TEXT("The player looks: walks") : TEXT("The player looks away: climbs"), bClimbed, !bLooks);
		if (bLooks) { continue; }

		// Noticed on the way: drops and chases.
		TestTrue(TEXT("Reaches the ceiling"), Test.WaitForCeiling());
		TickWithNavigation(Test.Scope, 0.5f, [&] { Test.State->OnTargetFound(); });
		TestTrue(TEXT("Not noticed yet"), Test.Mover->IsOnCeiling());
		float Time = 0.f, Dropped = -1.f;
		TickWithNavigation(Test.Scope, 3.f, [&]
		{
			Time += 0.05f;
			Test.State->SetTarget(Test.Scope.Player);
			if (!Test.State->IsTargetCurrentlyVisible()) { Test.State->OnTargetFound(); }
			if (Dropped < 0.f) { Test.Look(Test.Enemy->GetActorLocation() - Test.Scope.Player->GetPawnViewLocation()); }
			if (Dropped < 0.f && Test.Mover->IsFalling()) { Dropped = Time; }
		});
		AddInfo(FString::Printf(TEXT("run noticed: dropped after %.2f s, %s"), Dropped, *StateName(Test.Enemy)));
		TestTrue(TEXT("Noticed: drops after a moment"), Dropped > 0.5f && Dropped < 1.5f);
		TestTrue(TEXT("and chases"), Test.State->GetCurrentState() == EEnemyStateType::Chase || Test.State->GetCurrentState() == EEnemyStateType::Attack);
	}
	return true;
}

TRAVERSAL_TEST(FEnemyTraversalSoundsTest, "Sounds")
bool FEnemyTraversalSoundsTest::RunTest(const FString& Parameters)
{
	const UGameSoundDataAsset* Sounds = GetDefault<UGameAudioSettings>()->SoundDataAsset.LoadSynchronous();
	if (!TestNotNull(TEXT("Sound data asset"), Sounds)) { return false; }
	struct FCase { ESoundID ID; const TCHAR* Cue; };
	for (const FCase& Case : { FCase{ ESoundID::Enemy_Climb, TEXT("EnemyClimb_Cue") }, FCase{ ESoundID::Enemy_VentCrawl, TEXT("EnemyVentCrawl_Cue") }, FCase{ ESoundID::Enemy_VentCover, TEXT("EnemyVentCover_Cue") }, FCase{ ESoundID::Enemy_CeilingDrop, TEXT("EnemyCeilingDrop_Cue") } })
	{
		const FGameSoundData* Data = Sounds->FindSoundData(Case.ID);
		if (!TestNotNull(Case.Cue, Data) || !TestNotNull(Case.Cue, Data->Sound.Get())) { continue; }
		TestEqual(TEXT("The right cue"), Data->Sound->GetName(), FString(Case.Cue));
		TestNotNull(FString(Case.Cue) + TEXT(": attenuation, or it is heard everywhere"), Data->Attenuation.Get());
		TestEqual(FString(Case.Cue) + TEXT(": Enemy volume of the settings"), GetNameSafe(static_cast<const UObject*>(Data->Sound->GetSoundClass())), FString(TEXT("SC_Enemy")));
		TestTrue(FString(Case.Cue) + TEXT(": short"), Data->Sound->GetDuration() > 0.2f && Data->Sound->GetDuration() < 2.f);
	}
	return true;
}

#endif
