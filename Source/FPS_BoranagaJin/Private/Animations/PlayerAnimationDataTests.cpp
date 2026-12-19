#include "Animations/PlayerCharacterAnimInstance.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Data/PlayerAnimationData.h"
#include "Data/WeaponData.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/AutomationTest.h"
#include "ObjectPoolSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace PlayerAnimationDataTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	// The game logs at Error level in normal play, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
	};

	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Character = nullptr;
		UInventorySystemComponent* Inventory = nullptr;
		UPlayerCharacterAnimInstance* Anim = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			UClass* Class = LoadClass<ACharacterPlayer>(nullptr, TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C"));
			Character = World->SpawnActor<ACharacterPlayer>(Class, FTransform::Identity, Params);
			if (Character)
			{
				Inventory = Character->GetInventorySystemComponent();
				Anim = Cast<UPlayerCharacterAnimInstance>(Character->GetArmMesh()->GetAnimInstance());
			}
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		bool PickUp(const TCHAR* Path) const
		{
			UClass* Class = LoadClass<AItemPickUp>(nullptr, Path);
			AItemPickUp* Item = Class ? World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(Class, FVector::ZeroVector, FRotator::ZeroRotator, true) : nullptr;
			return Item && Inventory->TryStorePickup(Item) == EPickupResult::Stored;
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds; Time += 0.05f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
			Anim->NativeUpdateAnimation(0.05f); // The mesh may not tick its animation without a viewport.
		}

		FTransform GetHandSocket() const
		{
			const FStructProperty* Property = FindFProperty<FStructProperty>(Anim->GetClass(), TEXT("RightHandSocketTransform"));
			return *Property->ContainerPtrToValuePtr<FTransform>(Anim);
		}
	};

	const TCHAR* Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
	const TCHAR* Shotgun = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
	const TCHAR* Flashlight = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_FlashLight.BP_PickUp_FlashLight_C");
}

#define PLAYER_ANIM_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, PlayerAnimationDataTests::FTestBase, "FPS.PlayerAnim." Name, PlayerAnimationDataTests::Flags)

PLAYER_ANIM_TEST(FPlayerAnimCommonRowTest, "CommonRow")
bool FPlayerAnimCommonRowTest::RunTest(const FString& Parameters)
{
	UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/BORANAGA/DataTables/DT_PlayerAnim.DT_PlayerAnim"));
	FPlayerAnimationData* Row = Table ? Table->FindRow<FPlayerAnimationData>(TEXT("Default"), TEXT("Test")) : nullptr;
	PlayerAnimationDataTests::FScope Scope;
	if (!TestNotNull(TEXT("Row"), Row) || !TestNotNull(TEXT("Anim instance"), Scope.Anim)) return false;

	const FPlayerAnimationData& Used = Scope.Anim->GetAnimSettings();
	TestTrue(TEXT("The whole row is loaded"), FPlayerAnimationData::StaticStruct()->CompareScriptStruct(Row, &Used, PPF_None));

	// A row edited while playing is applied at once, and a broken value cannot reach the ring buffer.
	const FPlayerAnimationData Original = *Row;
	Row->HandTiltScale = 0.7f;
	Row->BareHandSettings.Walk.FrontAngle = 50.f;
	Row->MLSBufferSize = 0;
	Table->HandleDataTableChanged(TEXT("Default"));
	TestEqual(TEXT("Edited value"), Used.HandTiltScale, 0.7f);
	TestEqual(TEXT("Edited nested value"), Used.BareHandSettings.Walk.FrontAngle, 50.f);
	TestEqual(TEXT("Buffer size clamped"), Used.MLSBufferSize, 2);
	Scope.Tick(0.2f);

	*Row = Original;
	Table->HandleDataTableChanged(TEXT("Default"));
	TestEqual(TEXT("Restored"), Used.HandTiltScale, Original.HandTiltScale);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimWeaponRowTest, "WeaponRow")
bool FPlayerAnimWeaponRowTest::RunTest(const FString& Parameters)
{
	PlayerAnimationDataTests::FScope Scope;
	if (!TestNotNull(TEXT("Anim instance"), Scope.Anim) || !TestTrue(TEXT("Rifle"), Scope.PickUp(PlayerAnimationDataTests::Rifle))) return false;
	Scope.Tick(3.f);

	AWeapon* Weapon = Scope.Inventory->GetCurrentWeapon();
	UDataTable* Table = Weapon ? Weapon->WeaponDataTable.LoadSynchronous() : nullptr;
	FWeaponData* Row = Table ? Table->FindRow<FWeaponData>(Weapon->WeaponRowName, TEXT("Test")) : nullptr;
	if (!TestNotNull(TEXT("Row"), Row)) return false;

	TestTrue(TEXT("ADS"), FWeaponAdsSettings::StaticStruct()->CompareScriptStruct(&Row->AdsSettings, &Weapon->GetAdsSettings(), PPF_None));
	TestTrue(TEXT("Sprint"), FWeaponSprintSettings::StaticStruct()->CompareScriptStruct(&Row->SprintSettings, &Weapon->GetSprintSettings(), PPF_None));
	TestTrue(TEXT("Walk"), FWeaponGaitMotionSettings::StaticStruct()->CompareScriptStruct(&Row->WalkMotion, &Weapon->GetWalkMotion(), PPF_None));
	TestTrue(TEXT("Crouch"), FWeaponGaitMotionSettings::StaticStruct()->CompareScriptStruct(&Row->CrouchMotion, &Weapon->GetCrouchMotion(), PPF_None));

	const FVector PoseLocation = Row->SprintSettings.PoseLocation;
	const FTransform Socket = Row->RightHandSocketTransform;
	const int32 Ammo = Weapon->GetLeftAmmoInCurrentMag();
	Row->SprintSettings.PoseLocation = FVector(1.f, 2.f, 3.f);
	Row->RightHandSocketTransform.AddToTranslation(FVector(5.f, 0.f, 0.f));
	Table->HandleDataTableChanged(Weapon->WeaponRowName);
	Scope.Tick(0.1f);
	TestEqual(TEXT("Edited sprint pose"), Weapon->GetSprintSettings().PoseLocation, FVector(1.f, 2.f, 3.f));
	TestTrue(TEXT("Edited hand socket reaches the arms"), Scope.GetHandSocket().Equals(Row->RightHandSocketTransform));
	TestEqual(TEXT("Ammo is not reset"), Weapon->GetLeftAmmoInCurrentMag(), Ammo);

	Row->SprintSettings.PoseLocation = PoseLocation;
	Row->RightHandSocketTransform = Socket;
	Table->HandleDataTableChanged(Weapon->WeaponRowName);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimSocketSwitchTest, "HandSocketFollowsHeldItem")
bool FPlayerAnimSocketSwitchTest::RunTest(const FString& Parameters)
{
	PlayerAnimationDataTests::FScope Scope;
	if (!TestNotNull(TEXT("Anim instance"), Scope.Anim)) return false;
	TestTrue(TEXT("Shotgun"), Scope.PickUp(PlayerAnimationDataTests::Shotgun)); // The rifle has the same sockets as the flashlight.
	TestTrue(TEXT("Flashlight"), Scope.PickUp(PlayerAnimationDataTests::Flashlight));
	Scope.Tick(3.f);

	// Twice: the sockets used to be copied only when the cached item pointer changed, so one item kept the other one's.
	for (int32 Round = 0; Round < 2; ++Round)
	{
		Scope.Inventory->SelectQuickSlot(4);
		Scope.Tick(5.f);
		if (!TestTrue(TEXT("Flashlight in hand"), Scope.Inventory->IsUsingFlashLight())) return false;
		TestTrue(TEXT("Flashlight socket"), Scope.GetHandSocket().Equals(Scope.Anim->GetAnimSettings().FlashlightHandSocketTransform));

		Scope.Inventory->SelectQuickSlot(0);
		Scope.Tick(5.f);
		if (!TestFalse(TEXT("Shotgun in hand"), Scope.Inventory->IsUsingFlashLight())) return false;
		TestTrue(TEXT("Shotgun socket"), Scope.GetHandSocket().Equals(Scope.Inventory->GetCurrentWeapon()->GetRightHandSocketTransform()));
	}
	return true;
}

#endif
