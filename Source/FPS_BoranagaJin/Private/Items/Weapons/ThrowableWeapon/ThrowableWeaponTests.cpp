// FPS.Throwable.*: grenade, smoke grenade and flashbang with the real Blueprints and data tables (Docs/ThrowableWeapon_Analysis.md).

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/PlayerCameraManager.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Data/ItemData.h"
#include "Data/ThrowableWeaponProjectileData.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/ThrowableWeapon/FlashAfterimageCameraModifier.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h"
#include "ObjectPoolSubsystem.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/Gas/GasSystemSubsystem.h"

namespace ThrowableTests
{
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	// Opens the protected burst fire for the test.
	struct FOpenWeapon : AThrowableWeapon { using AThrowableWeapon::HandleBurstFire; };

	const TCHAR* Names[] = { TEXT("Grenade"), TEXT("SmokeGrenade"), TEXT("Flashbang") };
	const EThrowableProjectileType Types[] = { EThrowableProjectileType::Grenade, EThrowableProjectileType::SmokeGrenade, EThrowableProjectileType::Flashbang };

	UClass* ProjectileClass(const TCHAR* Name)
	{
		return LoadClass<AThrowableWeaponProjectile>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/ThrowableWeaponProjectile/BP_%sProjectile.BP_%sProjectile_C"), Name, Name));
	}

	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;

		explicit FScope(const FVector& PlayerLocation = FVector::ZeroVector, float PlayerYaw = 0.f)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			SpawnBox(FVector(0.f, 0.f, -110.f), FVector(10000.f, 10000.f, 20.f)); // Floor, top at -100
			Player = Spawn<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr, TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")),
				FTransform(FRotator(0.f, PlayerYaw, 0.f), PlayerLocation));
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Spawn(UClass* Class, const FTransform& Transform) const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(Class, Transform, Params);
		}

		void SpawnBox(const FVector& Center, const FVector& Size) const
		{
			const FTransform Transform(FRotator::ZeroRotator, Center, Size / 100.f);
			AStaticMeshActor* Box = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform);
			Box->SetMobility(EComponentMobility::Movable);
			Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Box->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			Box->FinishSpawning(Transform);
		}

		AEnemyBase* SpawnEnemy(const FVector& Location, float Yaw) const
		{
			return Spawn<AEnemyBase>(AEnemyBase::StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Location));
		}

		/** Thrown by the player, but the payload goes off at Location right away. */
		AThrowableWeaponProjectile* Detonate(const TCHAR* Name, const FVector& Location) const
		{
			AThrowableWeaponProjectile* Projectile = World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AThrowableWeaponProjectile>(ProjectileClass(Name), Location, FRotator::ZeroRotator);
			if (!Projectile) { return nullptr; }
			Projectile->InitProjectile(Player, nullptr);
			Projectile->SetActorLocation(Location);
			Projectile->ActivatePayload();
			return Projectile;
		}

		void Tick(float Seconds, float Step = 0.05f) const
		{
			for (float Time = 0.f; Time < Seconds; Time += Step) { ++GFrameCounter; World->Tick(LEVELTICK_All, Step); }
		}
	};

	/** Changes a value of a data table row and puts the old one back. */
	struct FRowScope
	{
		FThrowableWeaponProjectileData* Row;
		FThrowableWeaponProjectileData Old;
		explicit FRowScope(const TCHAR* Name)
		{
			UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/BORANAGA/DataTables/DT_ThrowableWeaponProjectile"));
			Row = Table->FindRow<FThrowableWeaponProjectileData>(Name, TEXT(""));
			Old = *Row;
		}
		~FRowScope() { *Row = Old; }
	};
}

using namespace ThrowableTests;
#define THROWABLE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.Throwable." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

THROWABLE_TEST(FThrowableAssetTest, "Assets")
bool FThrowableAssetTest::RunTest(const FString& Parameters)
{
	const UDataTable* Rows = LoadObject<UDataTable>(nullptr, TEXT("/Game/BORANAGA/DataTables/DT_ThrowableWeaponProjectile"));
	const UDataTable* Items = LoadObject<UDataTable>(nullptr, TEXT("/Game/BORANAGA/DataTables/DT_Item"));
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FString Name = Names[Index];
		const auto* Row = Rows->FindRow<FThrowableWeaponProjectileData>(*Name, TEXT(""));
		if (!TestNotNull(Name + TEXT(" row"), Row)) { continue; }
		TestTrue(Name + TEXT(" type"), Row->ProjectileType == Types[Index]);
		TestTrue(Name + TEXT(" explodes only as a grenade"), Row->bIsExplosive == (Index == 0));
		TestTrue(Name + TEXT(" effect and sound"), Index == 0 ? Row->ExplosionEffect && Row->DetonationSound : Index == 1 ? Row->SmokeEffect && Row->SmokeStartSound : Row->FlashEffect && Row->FlashSound);
		const FItemData* Item = Items->FindRow<FItemData>(*Name, TEXT(""));
		TestTrue(Name + TEXT(" icon"), Item && Item->ItemImage);
	}
	return true;
}

THROWABLE_TEST(FThrowableThrowTest, "PickUpAndThrow")
bool FThrowableThrowTest::RunTest(const FString& Parameters)
{
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FString Name = Names[Index];
		const FScope Scope;
		UInventorySystemComponent* Inventory = Scope.Player ? Scope.Player->GetInventorySystemComponent() : nullptr;
		UClass* PickUpClass = LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), *Name, *Name));
		if (!TestTrue(Name + TEXT(" classes"), Inventory && PickUpClass)) { continue; }
		AItemPickUp* PickUp = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(PickUpClass, FVector::ZeroVector, FRotator::ZeroRotator, true);
		TestTrue(Name + TEXT(" stored"), PickUp && Inventory->TryStorePickup(PickUp) == EPickupResult::Stored);
		Scope.Tick(4.f);
		AThrowableWeapon* Weapon = Cast<AThrowableWeapon>(const_cast<AItem*>(Inventory->GetCurrentItem()));
		if (!TestNotNull(Name + TEXT(" in the hand"), Weapon)) { continue; }

		// The burst path had no fuse before.
		void (AThrowableWeapon::*Burst)(int32) = &FOpenWeapon::HandleBurstFire;
		(Weapon->*Burst)(0);
		AThrowableWeaponProjectile* Thrown = nullptr;
		for (TActorIterator<AThrowableWeaponProjectile> It(Scope.World); It; ++It) { if (It->IsActiveInPool()) { Thrown = *It; } }
		if (!TestNotNull(Name + TEXT(" flies"), Thrown)) { continue; }
		TestTrue(Name + TEXT(" is the right projectile"), Thrown->GetClass() == ProjectileClass(*Name));
		Scope.Tick(1.f);
		TestTrue(Name + TEXT(" still waits for the fuse"), Thrown->IsActiveInPool());
		TestTrue(Name + TEXT(" flew away"), FVector::Dist(Thrown->GetActorLocation(), Scope.Player->GetActorLocation()) > 300.f);
		Scope.Tick(Index == 1 ? 17.f : 2.5f);
		TestFalse(Name + TEXT(" is over"), Thrown->IsActiveInPool());
	}
	return true;
}

THROWABLE_TEST(FThrowableGrenadeTest, "GrenadeDamage")
bool FThrowableGrenadeTest::RunTest(const FString& Parameters)
{
	{
		const FScope Scope;
		AEnemyBase* Near = Scope.SpawnEnemy(FVector(400.f, 0.f, 0.f), 0.f);
		AEnemyBase* Covered = Scope.SpawnEnemy(FVector(200.f, 250.f, 0.f), 0.f);
		Scope.SpawnBox(FVector(200.f, 120.f, 0.f), FVector(600.f, 20.f, 600.f));
		const float PlayerHealth = Scope.Player->GetCurrentHealth(), NearHealth = Near->GetCurrentHealth(), CoveredHealth = Covered->GetCurrentHealth();
		Scope.Detonate(TEXT("Grenade"), FVector(200.f, 0.f, -90.f));
		AddInfo(FString::Printf(TEXT("player %.1f -> %.1f, enemy %.1f -> %.1f"), PlayerHealth, Scope.Player->GetCurrentHealth(), NearHealth, Near->GetCurrentHealth()));
		TestTrue(TEXT("The thrower is hurt"), Scope.Player->GetCurrentHealth() < PlayerHealth);
		TestTrue(TEXT("The Enemy is hurt"), Near->GetCurrentHealth() < NearHealth);
		TestEqual(TEXT("Nothing behind a wall"), Covered->GetCurrentHealth(), CoveredHealth);
	}
	{
		const FRowScope Data(TEXT("Grenade"));
		Data.Row->OwnerDamageScale = 0.f;
		const FScope Scope;
		const float Health = Scope.Player->GetCurrentHealth();
		Scope.Detonate(TEXT("Grenade"), FVector(200.f, 0.f, -90.f));
		TestEqual(TEXT("OwnerDamageScale 0"), Scope.Player->GetCurrentHealth(), Health);
	}
	for (const bool bDamagesWindows : { true, false })
	{
		const FRowScope Data(TEXT("Grenade"));
		Data.Row->bExplosionDamagesWindows = bDamagesWindows;
		const FScope Scope(FVector(-3000.f, 0.f, 0.f));
		ADestructibleWindow* Window = Scope.Spawn<ADestructibleWindow>(LoadClass<ADestructibleWindow>(nullptr, TEXT("/Game/BORANAGA/Objects/Window/BP_DestructibleWindow.BP_DestructibleWindow_C")), FTransform::Identity);
		const FVector Center = Window->GetComponentsBoundingBox(false).GetCenter();
		const float Durability = Window->GetRemainingDurability();
		Scope.Detonate(TEXT("Grenade"), Center + Window->GetActorForwardVector() * 60.f + Window->GetActorRightVector() * 60.f);
		TestTrue(TEXT("Window setting"), (Window->GetRemainingDurability() < Durability) == bDamagesWindows);
	}
	return true;
}

THROWABLE_TEST(FThrowableSmokeTest, "SmokeBlocksEnemySight")
bool FThrowableSmokeTest::RunTest(const FString& Parameters)
{
	const FScope Scope(FVector(-3000.f, 0.f, 0.f));
	const UWorld* World = Scope.World;
	Scope.SpawnBox(FVector(0.f, 250.f, 100.f), FVector(2000.f, 20.f, 1000.f));
	const FVector A(-900.f, 0.f, 60.f), B(900.f, 0.f, 60.f), WallSide(0.f, 400.f, 0.f);
	TestFalse(TEXT("Clear before"), UGasSystemSubsystem::BlocksSight(World, A, B));
	AThrowableWeaponProjectile* Smoke = Scope.Detonate(TEXT("SmokeGrenade"), FVector(0.f, 0.f, -90.f));
	Scope.Tick(2.f);
	TestTrue(TEXT("Blocked through the smoke"), UGasSystemSubsystem::BlocksSight(World, A, B));
	TestFalse(TEXT("Clear beside it"), UGasSystemSubsystem::BlocksSight(World, A - FVector(0.f, 700.f, 0.f), B - FVector(0.f, 700.f, 0.f)));
	TestFalse(TEXT("Clear behind the wall"), UGasSystemSubsystem::BlocksSight(World, A + WallSide, B + WallSide));
	TestFalse(TEXT("Close neighbours see each other"), UGasSystemSubsystem::BlocksSight(World, FVector::ZeroVector, FVector(80.f, 0.f, 0.f)));
	FHitResult Hit;
	TestFalse(TEXT("Interaction traces pass"), World->LineTraceSingleByChannel(Hit, A, B, ECC_Visibility));
	Scope.Tick(17.f);
	TestFalse(TEXT("Clear afterwards"), UGasSystemSubsystem::BlocksSight(World, A, B));
	TestFalse(TEXT("Projectile returned"), Smoke && Smoke->IsActiveInPool());
	return true;
}

THROWABLE_TEST(FThrowableFlashEnemyTest, "FlashStunsEnemy")
bool FThrowableFlashEnemyTest::RunTest(const FString& Parameters)
{
	for (const EEnemyFlashReaction Reaction : { EEnemyFlashReaction::StunAndBlind, EEnemyFlashReaction::BlindOnly, EEnemyFlashReaction::None })
	{
		const FRowScope Data(TEXT("Flashbang"));
		Data.Row->EnemyFlashReaction = Reaction;
		const FScope Scope(FVector(-5000.f, 0.f, 0.f));
		AEnemyBase* Facing = Scope.SpawnEnemy(FVector(300.f, 0.f, 0.f), 180.f);
		AEnemyBase* Away = Scope.SpawnEnemy(FVector(-300.f, 0.f, 0.f), 180.f);
		AEnemyBase* Covered = Scope.SpawnEnemy(FVector(0.f, 400.f, 0.f), -90.f);
		Scope.SpawnBox(FVector(0.f, 250.f, 0.f), FVector(600.f, 20.f, 600.f));
		const float Health = Facing->GetCurrentHealth();
		Scope.Detonate(TEXT("Flashbang"), FVector(0.f, 0.f, -90.f));
		const UEnemyStateMachineComponent* F = Facing->GetStateMachineComponent();
		const UEnemyStateMachineComponent* R = Away->GetStateMachineComponent();
		TestTrue(TEXT("Blind"), F->IsFlashBlind() == (Reaction != EEnemyFlashReaction::None));
		TestTrue(TEXT("Stunned"), F->IsFlashStunned() == (Reaction == EEnemyFlashReaction::StunAndBlind));
		TestFalse(TEXT("Not behind a wall"), Covered->GetStateMachineComponent()->IsFlashBlind());
		TestEqual(TEXT("No damage"), Facing->GetCurrentHealth(), Health);
		if (Reaction != EEnemyFlashReaction::StunAndBlind) { continue; }
		Scope.Tick(2.5f);
		TestTrue(TEXT("Facing it lasts longer"), F->IsFlashStunned() && !R->IsFlashStunned());
		Scope.Tick(3.f);
		TestFalse(TEXT("It recovers"), F->IsFlashStunned() || F->IsFlashBlind());
	}
	return true;
}

THROWABLE_TEST(FThrowableFlashPlayerTest, "FlashBlindsPlayer")
bool FThrowableFlashPlayerTest::RunTest(const FString& Parameters)
{
	float Amount[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FScope Scope(FVector::ZeroVector, Index ? 180.f : 0.f);
		APlayerController* Controller = Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity);
		Controller->SetAsLocalPlayerController();
		if (!Controller->PlayerCameraManager) { Controller->SpawnPlayerCameraManager(); }
		Controller->Possess(Scope.Player);
		Controller->SetControlRotation(FRotator(0.f, Index ? 180.f : 0.f, 0.f));
		APlayerCameraManager* Camera = Controller->PlayerCameraManager;
		if (!TestNotNull(TEXT("Camera"), Camera)) { return false; }
		Scope.Detonate(TEXT("Flashbang"), FVector(400.f, 0.f, 0.f));
		Amount[Index] = Camera->bEnableFading ? Camera->FadeAlpha.X : 0.f;
		Scope.Tick(5.f);
		TestFalse(TEXT("The view clears"), Camera->bEnableFading && Camera->FadeAmount > 0.01f);
	}
	AddInfo(FString::Printf(TEXT("facing %.2f, away %.2f"), Amount[0], Amount[1]));
	TestTrue(TEXT("Facing the flash"), Amount[0] > 0.6f);
	TestTrue(TEXT("Looking away is weaker"), Amount[1] > 0.05f && Amount[1] < 0.5f * Amount[0]);
	return true;
}

THROWABLE_TEST(FThrowableFlashAfterimageTest, "FlashAfterimage")
bool FThrowableFlashAfterimageTest::RunTest(const FString& Parameters)
{
	using FModifier = UFlashAfterimageCameraModifier;
	TestEqual(TEXT("Whole picture until FadeStart"), FModifier::GetFade(2.7f, 4.f, 0.7f), 1.f);
	TestEqual(TEXT("Half way"), FModifier::GetFade(3.4f, 4.f, 0.7f), 0.5f, 0.001f);
	TestEqual(TEXT("Gone at the end"), FModifier::GetFade(4.f, 4.f, 0.7f), 0.f, 0.001f);

	// The flash is 60 degrees to the side, behind or ahead of the player, near or far.
	struct FCase { float Yaw; float Distance; bool bShows; };
	const FCase Cases[] = { { 0.f, 400.f, true }, { 0.f, 1200.f, true }, { 40.f, 400.f, true }, { 60.f, 400.f, false }, { 180.f, 400.f, false } };
	float Durations[2] = {};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Cases); ++Index)
	{
		const FCase& Case = Cases[Index];
		const FScope Scope;
		APlayerController* Controller = Scope.Spawn<APlayerController>(APlayerController::StaticClass(), FTransform::Identity);
		Controller->SetAsLocalPlayerController();
		Controller->Player = NewObject<ULocalPlayer>(GEngine); // The camera manager is only updated for a real player.
		if (!Controller->PlayerCameraManager) { Controller->SpawnPlayerCameraManager(); }
		Controller->Possess(Scope.Player);
		Controller->SetControlRotation(FRotator(0.f, Case.Yaw, 0.f));
		APlayerCameraManager* Camera = Controller->PlayerCameraManager;
		if (!TestNotNull(TEXT("Camera"), Camera)) { return false; }
		Scope.Detonate(TEXT("Flashbang"), FVector(Case.Distance, 0.f, 0.f));
		TestTrue(TEXT("White screen in every direction"), Camera->bEnableFading);
		const FModifier* Modifier = Cast<FModifier>(Camera->FindCameraModifierByClass(FModifier::StaticClass()));
		const bool bShows = Modifier && Modifier->IsShowing();
		TestEqual(FString::Printf(TEXT("Afterimage at yaw %.0f, %.0f cm"), Case.Yaw, Case.Distance), bShows, Case.bShows);
		if (!bShows) { continue; }
		const float Duration = Modifier->GetDuration();
		if (Index < 2) { Durations[Index] = Duration; }
		// It ends together with the white screen, not before.
		Scope.Tick(Duration - 0.2f);
		TestTrue(TEXT("Still showing"), Modifier->IsShowing());
		TestTrue(TEXT("Still white"), Camera->bEnableFading && Camera->FadeAmount > 0.f);
		Scope.Tick(0.4f);
		TestFalse(TEXT("Gone"), Modifier->IsShowing());
		TestFalse(TEXT("White screen gone"), Camera->bEnableFading && Camera->FadeAmount > 0.01f);
	}
	AddInfo(FString::Printf(TEXT("4 m %.2f s, 12 m %.2f s"), Durations[0], Durations[1]));
	TestTrue(TEXT("Longer when closer"), Durations[0] > Durations[1] + 0.5f);
	return true;
}

#endif
