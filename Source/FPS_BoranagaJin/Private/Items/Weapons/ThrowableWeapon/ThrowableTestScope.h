#pragma once

// World, throwables and data rows shared by the FPS.Throwable.* tests.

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
#include "Objects/Fire/FireZone.h"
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

	const TCHAR* const Names[] = { TEXT("Grenade"), TEXT("SmokeGrenade"), TEXT("Flashbang"), TEXT("Molotov") };
	const EThrowableProjectileType Types[] = { EThrowableProjectileType::Grenade, EThrowableProjectileType::SmokeGrenade, EThrowableProjectileType::Flashbang, EThrowableProjectileType::Molotov };

	inline UClass* ProjectileClass(const TCHAR* Name)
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

#define THROWABLE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.Throwable." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

#endif
