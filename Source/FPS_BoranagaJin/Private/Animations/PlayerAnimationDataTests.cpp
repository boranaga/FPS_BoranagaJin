#include "Animations/PlayerCharacterAnimInstance.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/PlayerAnimationData.h"
#include "Data/WeaponData.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/AutomationTest.h"
#include "ObjectPoolSubsystem.h"
#include "SaveSystem/QuickSlotSaveData.h"
#include "TimerManager.h"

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

	// Moves the player without physics: the test world has no floor.
	enum class EGait { Stand, Walk, Crouch, Sprint };

	template <typename T>
	void SetProperty(UObject* Object, const TCHAR* Name, T Value)
	{
		const FProperty* Property = Object->GetClass()->FindPropertyByName(Name);
		check(Property && Property->GetElementSize() == sizeof(T));
		*Property->ContainerPtrToValuePtr<T>(Object) = Value;
	}

	float GetFloat(const FScope& Scope, const TCHAR* Name)
	{
		return *FindFProperty<FFloatProperty>(Scope.Anim->GetClass(), Name)->ContainerPtrToValuePtr<float>(Scope.Anim);
	}

	FVector GetVector(const FScope& Scope, const TCHAR* Name)
	{
		return *FindFProperty<FStructProperty>(Scope.Anim->GetClass(), Name)->ContainerPtrToValuePtr<FVector>(Scope.Anim);
	}

	/** Runs the arms for a while and returns OffHandReleaseAlpha. */
	float Animate(const FScope& Scope, EGait Gait, float Seconds)
	{
		UPlayerMovementComponent* Movement = Scope.Character->GetPlayerMovementComponent();
		const float Speed = Gait == EGait::Stand ? 0.f : Gait == EGait::Walk ? Movement->GetWalkSpeed() : Gait == EGait::Crouch ? Movement->GetCrouchSpeed() : Movement->GetRunSpeed();
		constexpr float Step = 1.f / 60.f;
		Scope.World->DeltaTimeSeconds = Step;
		for (float Time = 0.f; Time < Seconds; Time += Step)
		{
			++GFrameCounter;
			SetProperty(Movement, TEXT("CurrentMovementState"), EMovementState::EMS_Move);
			SetProperty(Movement, TEXT("bIsRunning"), Gait == EGait::Sprint);
			SetProperty(Movement, TEXT("bIsCrouching"), Gait == EGait::Crouch);
			Movement->Velocity = FVector(Speed, 0.f, 0.f);
			SetProperty(Movement, TEXT("ActualVelocity"), Movement->Velocity);
			Scope.Character->GetArmMesh()->TickAnimation(Step, false);
			Scope.Character->GetArmMesh()->RefreshBoneTransforms();
		}
		return GetFloat(Scope, TEXT("OffHandReleaseAlpha"));
	}

	const TCHAR* Pistol = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Pistol.BP_PickUp_Pistol_C");
	const TCHAR* Rifle = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C");
	const TCHAR* Shotgun = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_ShotGun.BP_PickUp_ShotGun_C");
	const TCHAR* Grenade = TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C");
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
	TestTrue(TEXT("One-handed sprint"), FOneHandedSprintSettings::StaticStruct()->CompareScriptStruct(&Row->OneHandedSprintSettings, &Weapon->GetOneHandedSprintSettings(), PPF_None));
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

PLAYER_ANIM_TEST(FPlayerAnimOneHandedArmTest, "OneHandedSprint.ArmPose")
bool FPlayerAnimOneHandedArmTest::RunTest(const FString& Parameters)
{
	const FBareHandSwingSettings Arms;
	const FOneHandedSprintSettings Settings;
	double LeftPath = 0.0, RightPath = 0.0;
	FVector Left = Arms.EvaluateArm(-1.f, 0.f, FVector(0, 0, 1)).Hand;
	FVector Right = Settings.EvaluateRightArm(Arms, 0.f, 1.f).Hand;
	for (int32 Step = 1; Step <= 200; ++Step)
	{
		const FVector NewLeft = Arms.EvaluateArm(-1.f, Step / 200.f, FVector(0, 0, 1)).Hand;
		const FVector NewRight = Settings.EvaluateRightArm(Arms, Step / 200.f, 1.f).Hand;
		// The right arm points ahead, so its front end is the high one.
		if (FMath::Abs(NewLeft.X - Left.X) > 0.1 && FMath::Abs(NewRight.Z - Right.Z) > 0.02)
		{
			TestTrue(TEXT("Arms move in opposite directions"), (NewLeft.X > Left.X) == (NewRight.Z < Right.Z));
		}
		LeftPath += FVector::Dist(Left, NewLeft);
		RightPath += FVector::Dist(Right, NewRight);
		Left = NewLeft;
		Right = NewRight;
	}
	TestTrue(TEXT("The weapon hand moves, but much less than the free hand"), RightPath > 10.0 && RightPath < LeftPath * 0.35);

	const FBareHandArmPose Still = Settings.EvaluateRightArm(Arms, 0.2f, 0.f);
	TestTrue(TEXT("No sprint weight: the swing stops in the middle"), Still.Hand.Equals(Settings.EvaluateRightArm(Arms, 0.7f, 0.f).Hand, 0.001));
	TestTrue(TEXT("Weapon rotation"), Still.Wrist.Equals(Settings.CarryRotation, 0.001f));
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimOneHandedReleaseTest, "OneHandedSprint.Release")
bool FPlayerAnimOneHandedReleaseTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	FScope Scope;
	if (!TestNotNull(TEXT("Anim instance"), Scope.Anim)) return false;
	TestTrue(TEXT("Rifle"), Scope.PickUp(Rifle));
	TestTrue(TEXT("Pistol"), Scope.PickUp(Pistol));
	TestTrue(TEXT("Flashlight"), Scope.PickUp(Flashlight));
	TestTrue(TEXT("Grenade"), Scope.PickUp(Grenade));
	Scope.Tick(3.f);

	auto Hold = [&](bool bTwoHanded)
	{
		for (int32 Slot = 0; Slot < 4; ++Slot)
		{
			Scope.Inventory->SelectQuickSlot(Slot);
			Scope.Tick(5.f);
			AWeapon* Weapon = Scope.Inventory->GetHeldWeapon();
			if (Weapon && Weapon->IsTwoHandedWeapon() == bTwoHanded) return Weapon;
		}
		return static_cast<AWeapon*>(nullptr);
	};

	if (!TestNotNull(TEXT("Rifle in hand"), Hold(true))) return false;
	TestEqual(TEXT("Two-handed weapon never releases"), Animate(Scope, EGait::Sprint, 2.f), 0.f);
	TestTrue(TEXT("The rifle does sprint"), GetFloat(Scope, TEXT("SprintAlpha")) > 0.9f);

	AWeapon* Weapon = Hold(false);
	if (!TestNotNull(TEXT("Pistol in hand"), Weapon)) return false;
	TestEqual(TEXT("Stand"), Animate(Scope, EGait::Stand, 1.f), 0.f);
	TestEqual(TEXT("Walk"), Animate(Scope, EGait::Walk, 1.f), 0.f);
	TestEqual(TEXT("Crouch"), Animate(Scope, EGait::Crouch, 1.f), 0.f);
	const USkeletalMeshComponent* Arms = Scope.Character->GetArmMesh();
	auto GetGripGap = [&]() { return FVector::Dist(Arms->GetSocketLocation(TEXT("hand_l")), Weapon->GetWeaponMesh()->GetSocketLocation(TEXT("LeftHand"))); };
	TestTrue(TEXT("Both hands on the weapon"), GetGripGap() < 1.0);
	TestEqual(TEXT("Sprint"), Animate(Scope, EGait::Sprint, 2.f), 1.f);

	// The ABP nodes put the hands exactly there.
	TestTrue(TEXT("ABP left hand"), Arms->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation().Equals(GetVector(Scope, TEXT("OneHandLeftLocation")), 0.5));
	TestTrue(TEXT("ABP right hand"), Arms->GetSocketTransform(TEXT("hand_r"), RTS_Component).GetLocation().Equals(GetVector(Scope, TEXT("OneHandRightLocation")), 0.5));
	TestTrue(TEXT("The left hand let go"), GetGripGap() > 10.0);

	// Both hands really swing, the free one more.
	FBox LeftBox(ForceInit), RightBox(ForceInit);
	for (int32 Index = 0; Index < 60; ++Index)
	{
		Animate(Scope, EGait::Sprint, 0.01f);
		LeftBox += GetVector(Scope, TEXT("OneHandLeftLocation"));
		RightBox += GetVector(Scope, TEXT("OneHandRightLocation"));
	}
	TestTrue(TEXT("Left swing"), LeftBox.GetSize().Size() > 40.0);
	TestTrue(TEXT("Right swing is smaller"), RightBox.GetSize().Size() > 8.0 && RightBox.GetSize().Size() < LeftBox.GetSize().Size() * 0.5);

	for (const EWeaponStateType State : { EWeaponStateType::WeaponStateType_Firing, EWeaponStateType::WeaponStateType_Reloading })
	{
		SetProperty(Weapon, TEXT("CurrentState"), State);
		TestTrue(TEXT("Busy weapon: gripped again within 0.3 s"), Animate(Scope, EGait::Sprint, 0.3f) < 0.02f);
		SetProperty(Weapon, TEXT("CurrentState"), EWeaponStateType::WeaponStateType_Idle);
		TestTrue(TEXT("Still gripped right after it"), Animate(Scope, EGait::Sprint, 0.3f) < 0.02f);
		TestEqual(TEXT("Released again"), Animate(Scope, EGait::Sprint, 2.f), 1.f);
	}

	Scope.Inventory->ZoomIn(true);
	TestEqual(TEXT("Zoom"), Animate(Scope, EGait::Sprint, 1.f), 0.f);
	TestTrue(TEXT("Both hands on the weapon while zooming"), GetGripGap() < 1.0);
	Scope.Inventory->ZoomIn(false);
	TestEqual(TEXT("After zoom"), Animate(Scope, EGait::Sprint, 3.f), 1.f);

	Scope.Inventory->SelectQuickSlot(4);
	Scope.Tick(5.f);
	TestTrue(TEXT("Off-hand flashlight"), Scope.Inventory->IsOffHandFlashlightActive());
	TestEqual(TEXT("The left hand holds the flashlight"), Animate(Scope, EGait::Sprint, 2.f), 0.f);

	Scope.Inventory->SelectQuickSlot(3);
	Scope.Tick(5.f);
	TestTrue(TEXT("Throwable in hand, the pistol is the last gun"), !Scope.Inventory->GetHeldWeapon() && Scope.Inventory->GetCurrentWeapon() == Weapon);
	TestEqual(TEXT("Throwable"), Animate(Scope, EGait::Sprint, 2.f), 0.f);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimFlashlightLeftArmTest, "Flashlight.FreeLeftArm")
bool FPlayerAnimFlashlightLeftArmTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	// Bare: nothing held. Light: flashlight only. Rifle: flashlight taken instead of a rifle. Still: the motion is switched off.
	FScope Bare, Light, WithRifle, Still;
	if (!TestTrue(TEXT("Anim instances"), Bare.Anim && Light.Anim && WithRifle.Anim && Still.Anim)) return false;
	TestTrue(TEXT("Rifle"), WithRifle.PickUp(Rifle));
	WithRifle.Tick(3.f);
	for (FScope* Scope : { &Light, &WithRifle, &Still })
	{
		// Extra wrist motion must reach the left hand only.
		const_cast<FPlayerAnimationData&>(Scope->Anim->GetAnimSettings()).BareHandSettings.Walk.WristSwing = FRotator(20.f, 0.f, 0.f);
		const_cast<FPlayerAnimationData&>(Scope->Anim->GetAnimSettings()).FlashlightLeftHandInwardScale = 1.f; // Exactly the bare hand path.
		TestTrue(TEXT("Flashlight"), Scope->PickUp(Flashlight));
		Scope->Tick(3.f);
	}
	const_cast<FPlayerAnimationData&>(Bare.Anim->GetAnimSettings()).BareHandSettings.Walk.WristSwing = FRotator(20.f, 0.f, 0.f);
	const_cast<FPlayerAnimationData&>(Still.Anim->GetAnimSettings()).BareHandSettings.bEnable = false;
	WithRifle.Inventory->SelectQuickSlot(4);
	for (FScope* Scope : { &Bare, &Light, &WithRifle, &Still }) Scope->Tick(5.f);
	if (!TestTrue(TEXT("Flashlight in the right hand"), Light.Inventory->IsUsingFlashLight() && WithRifle.Inventory->IsUsingFlashLight() && Still.Inventory->IsUsingFlashLight())) return false;

	const auto Bone = [](const FScope& Scope, const TCHAR* Name) { return Scope.Character->GetArmMesh()->GetSocketTransform(Name, RTS_Component); };
	const auto Finger = [](const FScope& Scope) { return Scope.Character->GetArmMesh()->GetSocketTransform(TEXT("index_02_l"), RTS_ParentBoneSpace); };
	const auto Left = [](const FScope& Scope) { return GetFloat(Scope, TEXT("FreeLeftArmAlpha")); };
	const auto Full = [](const FScope& Scope) { return GetFloat(Scope, TEXT("BareHandAlpha")); };

	for (const EGait Gait : { EGait::Stand, EGait::Walk, EGait::Crouch, EGait::Sprint })
	{
		const FString Name = FString::Printf(TEXT("Gait %d: "), static_cast<int32>(Gait));
		for (FScope* Scope : { &Bare, &Light, &WithRifle, &Still }) Animate(*Scope, Gait, 2.f);
		TestTrue(Name + TEXT("alphas"), Left(Light) == 1.f && Full(Light) == 0.f && Left(WithRifle) == 1.f && Left(Still) == 0.f && Left(Bare) == 0.f && Full(Bare) == 1.f);

		FBox Swing(ForceInit);
		bool bSameAsBare = true, bSameWithRifle = true, bOnTarget = true, bRightUnchanged = true;
		for (int32 Frame = 0; Frame < 60; ++Frame)
		{
			for (FScope* Scope : { &Bare, &Light, &WithRifle, &Still }) Animate(*Scope, Gait, 0.001f);
			for (const TCHAR* Joint : { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_02_l") })
			{
				bSameAsBare &= Bone(Light, Joint).Equals(Bone(Bare, Joint), 0.1);
				bSameWithRifle &= Bone(WithRifle, Joint).Equals(Bone(Light, Joint), 0.1);
			}
			bSameAsBare &= Finger(Light).Equals(Finger(Bare), 0.1);
			bOnTarget &= Bone(Light, TEXT("hand_l")).GetLocation().Equals(GetVector(Light, TEXT("BareLeftHandLocation")), 0.1);
			bRightUnchanged &= Bone(Light, TEXT("hand_r")).Equals(Bone(Still, TEXT("hand_r")), 0.1) && Bone(Light, TEXT("index_02_r")).Equals(Bone(Still, TEXT("index_02_r")), 0.1);
			Swing += Bone(Light, TEXT("hand_l")).GetLocation();
		}
		TestTrue(Name + TEXT("left arm and fingers are the bare hand ones"), bSameAsBare);
		TestTrue(Name + TEXT("a holstered rifle changes nothing"), bSameWithRifle);
		TestTrue(Name + TEXT("left hand on the computed place"), bOnTarget);
		TestTrue(Name + TEXT("right hand keeps its flashlight motion"), bRightUnchanged);
		TestTrue(Name + TEXT("swing"), Gait == EGait::Stand ? Swing.GetSize().Size() < 1.0 : Swing.GetSize().Size() > 30.0);
	}

	// With the default settings the left hand passes next to the flashlight, not through it.
	const_cast<FPlayerAnimationData&>(Light.Anim->GetAnimSettings()).FlashlightLeftHandInwardScale = FPlayerAnimationData().FlashlightLeftHandInwardScale;
	const UStaticMeshComponent* Mesh = Light.Inventory->GetCurrFlashLightItem()->FindComponentByClass<UStaticMeshComponent>();
	const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
	USkeletalMeshComponent* LightArms = Light.Character->GetArmMesh();
	for (const EGait Gait : { EGait::Walk, EGait::Crouch, EGait::Sprint })
	{
		double Gap = UE_BIG_NUMBER;
		Animate(Light, Gait, 2.f);
		for (int32 Frame = 0; Frame < 120; ++Frame)
		{
			Animate(Light, Gait, 0.001f);
			LightArms->UpdateChildTransforms();
			const FTransform InWorld = Mesh->GetComponentTransform();
			for (const TCHAR* Joint : { TEXT("hand_l"), TEXT("thumb_03_l"), TEXT("index_03_l"), TEXT("middle_03_l"), TEXT("pinky_03_l") })
			{
				const FVector Point = InWorld.InverseTransformPosition(LightArms->GetSocketLocation(Joint));
				Gap = FMath::Min(Gap, ((Point - Box.GetClosestPointTo(Point)) * InWorld.GetScale3D()).Size());
			}
		}
		TestTrue(FString::Printf(TEXT("Gait %d: clear of the flashlight (%.1f cm)"), static_cast<int32>(Gait), Gap), Gap > 2.0);
	}

	// Largest step of the left hand, the share of the bare hand motion and the final alphas while standing.
	double MaxStep = 0.0;
	float MinShare = 1.f;
	const auto Run = [&](FScope& Scope, float Seconds)
	{
		MaxStep = 0.0;
		MinShare = 1.f;
		FVector Last = Bone(Scope, TEXT("hand_l")).GetLocation();
		for (float Time = 0.f; Time < Seconds; Time += 1.f / 60.f)
		{
			Animate(Scope, EGait::Stand, 0.001f);
			const FVector Now = Bone(Scope, TEXT("hand_l")).GetLocation();
			MaxStep = FMath::Max(MaxStep, FVector::Dist(Last, Now));
			MinShare = FMath::Min(MinShare, 1.f - (1.f - Left(Scope)) * (1.f - Full(Scope)));
			Last = Now;
		}
	};

	// Flashlight -> nothing -> flashlight: only the right arm changes.
	for (FScope* Scope : { &Light, &WithRifle }) Animate(*Scope, EGait::Stand, 3.f);
	AItem* Item = Light.Inventory->GetCurrentItem();
	SetProperty<AItem*>(Light.Inventory, TEXT("CurrItem"), nullptr);
	Run(Light, 2.f);
	TestTrue(FString::Printf(TEXT("Emptied: the left arm goes on (%.2f cm, %.3f)"), MaxStep, MinShare), Full(Light) == 1.f && MinShare > 0.999f && MaxStep < 0.5);
	SetProperty(Light.Inventory, TEXT("CurrItem"), Item);
	Run(Light, 0.1f);
	const double FirstStep = MaxStep;
	const float FirstShare = MinShare;
	Run(Light, 2.f);
	TestTrue(FString::Printf(TEXT("Taken again: the left arm goes on (%.2f cm, %.3f)"), FMath::Max(FirstStep, MaxStep), MinShare), Full(Light) == 0.f && Left(Light) == 1.f && FMath::Min(FirstShare, MinShare) > 0.999f && FMath::Max(FirstStep, MaxStep) < 0.5);

	// Back to the rifle: the left hand returns to it.
	for (int32 Slot = 0; Slot < 8 && !WithRifle.Inventory->GetHeldWeapon(); ++Slot)
	{
		WithRifle.Inventory->SelectQuickSlot(Slot);
		WithRifle.Tick(5.f);
	}
	AWeapon* Gun = WithRifle.Inventory->GetHeldWeapon();
	if (!TestNotNull(TEXT("Rifle again"), Gun)) return false;
	Animate(WithRifle, EGait::Stand, 2.f);
	TestTrue(TEXT("Rifle: no free left arm"), Left(WithRifle) == 0.f && Full(WithRifle) == 0.f);
	TestTrue(TEXT("Rifle: left hand on it"), FVector::Dist(WithRifle.Character->GetArmMesh()->GetSocketLocation(TEXT("hand_l")), Gun->GetWeaponMesh()->GetSocketLocation(TEXT("LeftHand"))) < 1.0);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimHarriesTest, "Harries")
bool FPlayerAnimHarriesTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	FScope Scope;
	if (!TestNotNull(TEXT("Anim instance"), Scope.Anim)) return false;
	TestTrue(TEXT("Pistol"), Scope.PickUp(Pistol));
	TestTrue(TEXT("Flashlight"), Scope.PickUp(Flashlight));
	Scope.Tick(3.f);
	AWeapon* Weapon = Scope.Inventory->GetHeldWeapon();
	AFlashlightItem* Light = Scope.Inventory->GetCurrFlashLightItem();
	USkeletalMeshComponent* Arms = Scope.Character->GetArmMesh();
	if (!TestTrue(TEXT("Items"), Weapon && Light) || !TestTrue(TEXT("Socket"), Arms->DoesSocketExist(TEXT("HarriesLeftHand")))) return false;
	const USpotLightComponent* Spot = Light->FindComponentByClass<USpotLightComponent>();
	const UPrimitiveComponent* Mesh = Light->FindComponentByClass<UStaticMeshComponent>();

	// The flashlight runs on a timer, the arms on the animation: both advance by the same frame. Returns the largest step of the left hand.
	const auto Run = [&](EGait Gait, float Seconds)
	{
		double MaxStep = 0.0;
		FVector Last = Arms->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation();
		for (float Time = 0.f; Time < Seconds; Time += 1.f / 60.f)
		{
			++GFrameCounter;
			Scope.World->GetTimerManager().Tick(1.f / 60.f);
			Animate(Scope, Gait, 0.001f);
			Arms->UpdateChildTransforms();
			const FVector Now = Arms->GetSocketTransform(TEXT("hand_l"), RTS_Component).GetLocation();
			MaxStep = FMath::Max(MaxStep, FVector::Dist(Last, Now));
			Last = Now;
		}
		return MaxStep;
	};
	const auto Alpha = [&]() { return GetFloat(Scope, TEXT("HarriesAlpha")); };
	const auto GripGap = [&]() { return FVector::Dist(Arms->GetSocketLocation(TEXT("hand_l")), Weapon->GetWeaponMesh()->GetSocketLocation(TEXT("LeftHand"))); };
	const auto CheckPose = [&](const TCHAR* What)
	{
		TestEqual(What, Alpha(), 1.f);
		const FTransform Target = Arms->GetSocketTransform(TEXT("HarriesLeftHand")), Hand = Arms->GetSocketTransform(TEXT("hand_l"));
		TestTrue(FString::Printf(TEXT("%s: left hand under the right wrist"), What), FVector::Dist(Target.GetLocation(), Hand.GetLocation()) < 0.5 && Target.GetRotation().AngularDistance(Hand.GetRotation()) < 0.02);
		TestTrue(FString::Printf(TEXT("%s: beam along the barrel"), What), (Spot->GetForwardVector() | Weapon->GetWeaponMesh()->GetSocketQuaternion(TEXT("Aim")).GetForwardVector()) > 0.996);
		TestEqual(FString::Printf(TEXT("%s: the arms do not swing"), What), GetFloat(Scope, TEXT("OffHandReleaseAlpha")), 0.f);
		TestEqual(FString::Printf(TEXT("%s: the left hand is not free"), What), GetFloat(Scope, TEXT("FreeLeftArmAlpha")), 0.f);
	};

	Run(EGait::Stand, 1.f);
	TestEqual(TEXT("No light, no pose"), Alpha(), 0.f);
	TestTrue(TEXT("Both hands on the weapon"), GripGap() < 1.0);

	// Bring it out: hidden, then visible, then on. The default times are used.
	TestTrue(TEXT("Enabled"), Scope.Inventory->SelectQuickSlot(4));
	double MaxStep = Run(EGait::Stand, 0.15f);
	TestFalse(TEXT("Hidden while the hand goes down"), Mesh->IsVisible());
	MaxStep = FMath::Max(MaxStep, Run(EGait::Stand, 0.15f));
	TestTrue(TEXT("Visible on the way up, still dark"), Mesh->IsVisible() && !Light->IsFlashlightOn());
	const float Halfway = Alpha();

	// Turn back halfway, twice.
	Scope.Inventory->SelectQuickSlot(4);
	MaxStep = FMath::Max(MaxStep, Run(EGait::Stand, 0.05f));
	TestTrue(TEXT("Turns back from where it was"), Alpha() < Halfway && Alpha() > 0.05f);
	Scope.Inventory->SelectQuickSlot(4);
	MaxStep = FMath::Max(MaxStep, Run(EGait::Stand, 1.f));
	TestTrue(TEXT("The left hand never jumps"), MaxStep < 5.0);
	TestTrue(TEXT("On in the end"), Light->IsFlashlightOn());
	CheckPose(TEXT("Stand"));

	Run(EGait::Walk, 1.f);
	CheckPose(TEXT("Walk"));
	Run(EGait::Crouch, 1.f);
	CheckPose(TEXT("Crouch"));
	Run(EGait::Sprint, 2.f);
	TestTrue(TEXT("Really sprinting"), GetFloat(Scope, TEXT("SprintAlpha")) > 0.9f);
	CheckPose(TEXT("Sprint"));
	SetProperty(Weapon, TEXT("CurrentState"), EWeaponStateType::WeaponStateType_Firing);
	Run(EGait::Stand, 0.5f);
	CheckPose(TEXT("Fire"));

	SetProperty(Weapon, TEXT("CurrentState"), EWeaponStateType::WeaponStateType_Reloading);
	Run(EGait::Stand, 0.8f);
	TestEqual(TEXT("Reload"), Alpha(), 0.f);
	TestTrue(TEXT("Reload: left hand on the weapon, light still on"), GripGap() < 1.0 && Light->IsFlashlightOn() && Mesh->IsVisible());
	SetProperty(Weapon, TEXT("CurrentState"), EWeaponStateType::WeaponStateType_Idle);
	Run(EGait::Stand, 1.5f);
	CheckPose(TEXT("After reload"));

	Scope.Inventory->ZoomIn(true);
	Run(EGait::Stand, 2.f);
	CheckPose(TEXT("Zoom"));
	const FVector Sight = Scope.Character->GetCameraComponent()->GetComponentTransform().InverseTransformPosition(Weapon->GetWeaponMesh()->GetSocketLocation(TEXT("Aim")));
	TestTrue(TEXT("Zoom: the sight is centered"), FMath::Abs(Sight.Y) < 0.5 && FMath::Abs(Sight.Z) < 0.5);
	Scope.Inventory->ZoomIn(false);
	Run(EGait::Stand, 2.f);

	Scope.Inventory->SelectQuickSlot(4);
	TestFalse(TEXT("Dark at once"), Light->IsFlashlightOn());
	TestTrue(TEXT("Put away without a jump"), Run(EGait::Stand, 1.f) < 5.0);
	TestEqual(TEXT("Put away"), Alpha(), 0.f);
	TestTrue(TEXT("Both hands on the weapon again"), GripGap() < 1.0 && !Mesh->IsVisible());
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimThrowCurveTest, "ThrowMotion.Curve")
bool FPlayerAnimThrowCurveTest::RunTest(const FString& Parameters)
{
	const FThrowMotionSettings Settings;
	const FVector RightShoulder(6.35, 16.73, -21.02);
	for (const bool bOverhand : { true, false })
	{
		const TCHAR* Name = bOverhand ? TEXT("Overhand") : TEXT("Underhand");
		const FVector Direction = FRotator(bOverhand ? 30.f : -10.f, 0.f, 0.f).Vector();
		const auto GetHand = [&](float Time) { return Settings.EvaluateRight(bOverhand, Time, Direction); };
		const float Release = Settings.GetRightTrack(bOverhand).Release.Time;

		// The hand throws where the projectile flies.
		const FVector Speed = (GetHand(Release + 0.001f).Hand - GetHand(Release - 0.001f).Hand) / 0.002;
		TestTrue(FString::Printf(TEXT("%s: released along the throw"), Name), (Speed.GetSafeNormal() | Direction) > FMath::Cos(FMath::DegreesToRadians(5.0)));
		TestTrue(FString::Printf(TEXT("%s: release speed"), Name), FMath::IsNearlyEqual(Speed.Size(), static_cast<double>(Settings.ReleaseHandSpeed), 20.0));

		double MaxReach = 0.0, MaxStep = 0.0, MaxTurn = 0.0;
		FThrowArmPose Last = GetHand(0.f);
		for (int32 Index = 1; Index <= 1000; ++Index)
		{
			const FThrowArmPose Pose = GetHand(Index / 1000.f);
			MaxReach = FMath::Max(MaxReach, FVector::Dist(Pose.Hand, RightShoulder));
			MaxStep = FMath::Max(MaxStep, FVector::Dist(Pose.Hand, Last.Hand));
			MaxTurn = FMath::Max(MaxTurn, FMath::RadiansToDegrees(Pose.Rotation.AngularDistance(Last.Rotation)));
			Last = Pose;
		}
		TestTrue(FString::Printf(TEXT("%s: the arm is long enough (%.1f cm)"), Name, MaxReach), MaxReach < 60.0);
		TestTrue(FString::Printf(TEXT("%s: no jump (%.2f cm, %.2f deg in 1 ms)"), Name, MaxStep, MaxTurn), MaxStep < 0.6 && MaxTurn < 3.0);
		TestTrue(FString::Printf(TEXT("%s: ends in the hold pose"), Name), Last.Hand.Equals(Settings.RightHold.Hand, 0.01));

		// The launch and the release pose agree for any times in the DataTable.
		for (const FVector2f Times : { FVector2f(0.34f, 1.f), FVector2f(0.8f, 2.f), FVector2f(0.1f, 0.3f) })
		{
			TestEqual(TEXT("Start"), Settings.GetKeyTime(bOverhand, 0.f, Times.X, Times.Y), 0.f);
			TestEqual(TEXT("Launch"), Settings.GetKeyTime(bOverhand, Times.X, Times.X, Times.Y), Release);
			TestEqual(TEXT("End"), Settings.GetKeyTime(bOverhand, Times.Y, Times.X, Times.Y), 1.f);
		}
		TestEqual(TEXT("No delay"), Settings.GetKeyTime(bOverhand, 0.f, 0.f, 1.f), Release);
		TestEqual(TEXT("No time after the launch"), Settings.GetKeyTime(bOverhand, 1.f, 1.f, 1.f), 1.f);
	}

	FThrowMotionSettings Broken;
	Broken.Overhand.WindUp.Time = 0.9f;
	Broken.Overhand.Release.Time = 0.2f;
	Broken.Overhand.Lower.Time = 0.f;
	Broken.Sanitize();
	const FThrowArmTrack& Track = Broken.Overhand;
	TestTrue(TEXT("Keys in order"), Track.WindUp.Time > 0.f && Track.Release.Time > Track.WindUp.Time && Track.Follow.Time > Track.Release.Time && Track.Lower.Time > Track.Follow.Time && Track.Lower.Time < 1.f);
	return true;
}

namespace PlayerAnimationDataTests
{
	struct FThrowScope : FScope
	{
		AThrowableWeapon* Throwable = nullptr;
		double MaxStep = 0.0; // largest movement of the right hand in one frame since it was reset

		const USkeletalMeshComponent* GetArms() const { return Character->GetArmMesh(); }
		FVector GetBone(const TCHAR* Name) const { return GetArms()->GetSocketTransform(Name, RTS_Component).GetLocation(); }
		float GetAlpha() const { return GetFloat(*this, TEXT("ThrowAlpha")); }

		/** Takes the grenade into the hand. */
		bool Equip(int32 Ammo)
		{
			if (!Anim || !PickUp(Grenade)) return false;
			Tick(3.f);
			for (int32 Slot = 0; Slot < 8 && !Inventory->GetHeldThrowableWeapon(); ++Slot)
			{
				Inventory->SelectQuickSlot(Slot);
				Tick(5.f);
			}
			Throwable = Inventory->GetHeldThrowableWeapon();
			if (!Throwable) return false;
			SetProperty(Throwable, TEXT("TotalAmmo"), Ammo);
			Run(EGait::Stand, 2.f);
			return true;
		}

		/** The throw runs on timers, the arms on the animation: both advance by the same frame. */
		void Run(EGait Gait, float Seconds)
		{
			FVector Last = GetBone(TEXT("hand_r"));
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 1.f / 60.f)
			{
				++GFrameCounter;
				World->GetTimerManager().Tick(1.f / 60.f);
				if (Throwable) static_cast<AActor*>(Throwable)->Tick(1.f / 60.f);
				Animate(*this, Gait, 0.001f);
				Character->GetArmMesh()->UpdateChildTransforms();
				const FVector Now = GetBone(TEXT("hand_r"));
				MaxStep = FMath::Max(MaxStep, FVector::Dist(Last, Now));
				Last = Now;
			}
		}

		void Throw() const
		{
			Throwable->SetState(EThrowableWeaponStateType::Firing);
			Throwable->Throw(Character->GetCameraComponent()->GetForwardVector());
		}

		AThrowableWeaponProjectile* GetProjectile() const
		{
			for (TActorIterator<AThrowableWeaponProjectile> It(World); It; ++It)
			{
				if (!It->IsHidden()) return *It;
			}
			return nullptr;
		}
	};
}

PLAYER_ANIM_TEST(FPlayerAnimThrowArmsTest, "ThrowMotion.Arms")
bool FPlayerAnimThrowArmsTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	FThrowScope Scope;
	if (!TestTrue(TEXT("Grenade in hand"), Scope.Equip(5))) return false;
	AThrowableWeapon* Throwable = Scope.Throwable;
	const FThrowMotionSettings& Settings = Scope.Anim->GetAnimSettings().ThrowSettings;
	const UCameraComponent* Camera = Scope.Character->GetCameraComponent();
	if (!TestNotNull(TEXT("Motion is on"), Throwable->GetThrowMotion())) return false;

	// The ABP puts the hands where the code wants them.
	const auto CheckHands = [&](const TCHAR* What)
	{
		TestTrue(FString::Printf(TEXT("%s: layer"), What), Scope.GetAlpha() > 0.99f);
		TestTrue(FString::Printf(TEXT("%s: right hand"), What), Scope.GetBone(TEXT("hand_r")).Equals(GetVector(Scope, TEXT("ThrowRightLocation")), 0.7));
		TestTrue(FString::Printf(TEXT("%s: left hand"), What), Scope.GetBone(TEXT("hand_l")).Equals(GetVector(Scope, TEXT("ThrowLeftLocation")), 0.7));
	};
	const auto GetHandInCamera = [&]() { return Camera->GetComponentTransform().InverseTransformPosition(Scope.GetArms()->GetSocketLocation(TEXT("hand_r"))); };
	CheckHands(TEXT("Hold"));
	TestTrue(TEXT("Hold pose"), GetHandInCamera().Equals(Settings.RightHold.Hand, 1.5));
	TestTrue(TEXT("Grenade visible"), Throwable->GetHandMesh()->IsVisible() && Throwable->GetHandMesh()->GetStaticMesh());
	TestTrue(TEXT("Fist"), GetFloat(Scope, TEXT("ThrowGripAlpha")) == 1.f);

	for (const EGait Gait : { EGait::Walk, EGait::Crouch, EGait::Sprint })
	{
		Scope.Run(Gait, 1.5f);
		CheckHands(Gait == EGait::Walk ? TEXT("Walk") : Gait == EGait::Crouch ? TEXT("Crouch") : TEXT("Sprint"));
		TestTrue(TEXT("Only a sprint frees the left hand"), (GetFloat(Scope, TEXT("ThrowLeftRotationAlpha")) < 0.01f) == (Gait == EGait::Sprint));
	}
	Scope.Run(EGait::Stand, 2.f);

	for (const bool bOverhand : { true, false })
	{
		const TCHAR* Name = bOverhand ? TEXT("Overhand") : TEXT("Underhand");
		const int32 Ammo = Throwable->GetTotalAmmo();
		Throwable->SetFireMode(bOverhand ? EThrowableWeaponFireMode::Upward : EThrowableWeaponFireMode::Downward);
		Scope.MaxStep = 0.0;
		Throwable->SetState(EThrowableWeaponStateType::Aiming);
		Scope.Run(EGait::Stand, 1.f);
		CheckHands(Name);
		TestTrue(FString::Printf(TEXT("%s: aim pose"), Name), GetHandInCamera().Equals(Settings.GetRightTrack(bOverhand).Aim.Hand, 1.5));

		Scope.Throw();
		TestFalse(TEXT("No montage"), Scope.Anim->IsAnyMontagePlaying());
		Scope.Run(EGait::Stand, 0.3f);
		TestTrue(FString::Printf(TEXT("%s: still in the hand"), Name), !Scope.GetProjectile() && Throwable->GetHandMesh()->IsVisible());

		// The player turns during the throw: it goes where they look at the release.
		Scope.Character->GetCameraComponent()->SetWorldRotation(FRotator(10.f, 25.f, 0.f));
		const FTransform View = Camera->GetComponentTransform();
		const FVector Start = View.TransformPosition(Settings.GetReleasePoint(bOverhand));
		for (int32 Frame = 0; Frame < 6 && !Scope.GetProjectile(); ++Frame) Scope.Run(EGait::Stand, 1.f / 60.f);

		const AThrowableWeaponProjectile* Projectile = Scope.GetProjectile();
		if (!TestNotNull(FString::Printf(TEXT("%s: launched"), Name), Projectile)) return false;
		TestTrue(FString::Printf(TEXT("%s: starts where the hand opens"), Name), Projectile->GetActorLocation().Equals(Start, 2.0));
		const FVector InHand = Scope.GetArms()->GetSocketTransform(TEXT("hand_r")).TransformPositionNoScale(Settings.GrenadeInHand.GetLocation());
		TestTrue(FString::Printf(TEXT("%s: the hand is there (%.1f cm)"), Name, FVector::Dist(InHand, Start)), FVector::Dist(InHand, Start) < 12.0);
		TestTrue(FString::Printf(TEXT("%s: flies where the player looks"), Name), FMath::Abs(FRotator::NormalizeAxis(Projectile->FindComponentByClass<UProjectileMovementComponent>()->Velocity.Rotation().Yaw - View.Rotator().Yaw)) < 1.f);
		TestTrue(FString::Printf(TEXT("%s: gone from the hand"), Name), !Throwable->GetHandMesh()->IsVisible() && Throwable->GetTotalAmmo() == Ammo - 1);
		Scope.Run(EGait::Stand, 0.1f);
		TestEqual(FString::Printf(TEXT("%s: the fingers open"), Name), GetFloat(Scope, TEXT("ThrowGripAlpha")), 0.f);

		Scope.Run(EGait::Stand, 0.4f);
		TestTrue(FString::Printf(TEXT("%s: the next one"), Name), Throwable->GetHandMesh()->IsVisible() && Throwable->IsFiring());
		Scope.Run(EGait::Stand, 0.6f);
		TestTrue(FString::Printf(TEXT("%s: finished"), Name), Throwable->GetCurrentState() == EThrowableWeaponStateType::Idle);
		TestTrue(FString::Printf(TEXT("%s: the hand never jumps (%.1f cm)"), Name, Scope.MaxStep), Scope.MaxStep < 12.0);
		TestTrue(FString::Printf(TEXT("%s: hold again"), Name), GetHandInCamera().Equals(Settings.RightHold.Hand, 1.5));
		for (TActorIterator<AThrowableWeaponProjectile> It(Scope.World); It; ++It) It->SetActorHiddenInGame(true);
	}

	// Cancelled in the middle of the swing.
	const int32 Ammo = Throwable->GetTotalAmmo();
	Scope.MaxStep = 0.0;
	Scope.Throw();
	Scope.Run(EGait::Stand, 0.25f);
	Throwable->OnGameplayItemInputBlockChanged(true);
	Scope.Run(EGait::Stand, 1.f);
	TestTrue(TEXT("Cancel: nothing is thrown"), !Scope.GetProjectile() && Throwable->GetTotalAmmo() == Ammo && !Throwable->IsFiring());
	TestTrue(TEXT("Cancel: no jump"), Scope.MaxStep < 12.0);
	TestTrue(TEXT("Cancel: hold pose with the grenade"), GetHandInCamera().Equals(Settings.RightHold.Hand, 1.5) && Throwable->GetHandMesh()->IsVisible());
	Throwable->OnGameplayItemInputBlockChanged(false);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimThrowLaunchTest, "ThrowMotion.Launch")
bool FPlayerAnimThrowLaunchTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;

	// Standing at a wall: the projectile starts in front of it. The last one: bare hands afterwards.
	{
		FThrowScope Scope;
		if (!TestTrue(TEXT("Grenade in hand"), Scope.Equip(1))) return false;
		const FTransform View = Scope.Character->GetCameraComponent()->GetComponentTransform();
		constexpr double WallDistance = 35.0;
		AActor* Wall = Scope.World->SpawnActor<AActor>();
		UBoxComponent* Box = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Box);
		Box->SetBoxExtent(FVector(10.0, 300.0, 300.0));
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		Box->SetWorldTransform(FTransform(View.GetRotation(), View.TransformPosition(FVector(WallDistance + 10.0, 0.0, 0.0))));

		Scope.Throw();
		for (int32 Frame = 0; Frame < 30 && !Scope.GetProjectile(); ++Frame) Scope.Run(EGait::Stand, 1.f / 60.f);
		const AThrowableWeaponProjectile* Projectile = Scope.GetProjectile();
		if (!TestNotNull(TEXT("Launched"), Projectile)) return false;
		const double Distance = View.InverseTransformPosition(Projectile->GetActorLocation()).X;
		TestTrue(FString::Printf(TEXT("In front of the wall (%.1f cm)"), Distance), Distance > 0.0 && Distance < WallDistance);

		Scope.Run(EGait::Stand, 0.2f);
		TestTrue(TEXT("The empty hand finishes the throw"), Scope.GetAlpha() > 0.99f && !Scope.Throwable->GetHandMesh()->IsVisible());
		Scope.Run(EGait::Stand, 2.f);
		TestTrue(TEXT("Nothing left"), Scope.Inventory->GetHeldThrowableWeapon() == nullptr || Scope.Throwable->IsHandEmpty());
		TestEqual(TEXT("Throw layer off"), Scope.GetAlpha(), 0.f);
		TestTrue(TEXT("Bare hands"), GetFloat(Scope, TEXT("BareHandAlpha")) > 0.99f);
	}

	// With a gun before it: the launch does not depend on the last gun, and the gun pose comes back.
	{
		FThrowScope Scope;
		if (!TestNotNull(TEXT("Anim instance"), Scope.Anim) || !TestTrue(TEXT("Pistol"), Scope.PickUp(Pistol))) return false;
		Scope.Tick(3.f);
		AWeapon* Gun = Scope.Inventory->GetHeldWeapon();
		if (!TestNotNull(TEXT("Pistol in hand"), Gun)) return false;
		Scope.Run(EGait::Stand, 1.f);
		TestEqual(TEXT("Gun: no throw layer"), Scope.GetAlpha(), 0.f);
		const FVector GunHand = Scope.GetBone(TEXT("hand_r"));
		if (!TestTrue(TEXT("Grenade in hand after the pistol"), Scope.Equip(3))) return false;

		const FThrowMotionSettings& Settings = Scope.Anim->GetAnimSettings().ThrowSettings;
		const FTransform View = Scope.Character->GetCameraComponent()->GetComponentTransform();
		TestTrue(TEXT("Same hold pose as without a gun"), View.InverseTransformPosition(Scope.GetArms()->GetSocketLocation(TEXT("hand_r"))).Equals(Settings.RightHold.Hand, 1.5));
		Scope.Throw();
		for (int32 Frame = 0; Frame < 30 && !Scope.GetProjectile(); ++Frame) Scope.Run(EGait::Stand, 1.f / 60.f);
		const AThrowableWeaponProjectile* Projectile = Scope.GetProjectile();
		if (!TestNotNull(TEXT("Launched"), Projectile)) return false;
		TestTrue(TEXT("Same start as without a gun"), View.InverseTransformPosition(Projectile->GetActorLocation()).Equals(Settings.GetReleasePoint(true), 2.0));
		Scope.Run(EGait::Stand, 1.f);

		for (int32 Slot = 0; Slot < 8 && !Scope.Inventory->GetHeldWeapon(); ++Slot)
		{
			Scope.Inventory->SelectQuickSlot(Slot);
			Scope.Tick(5.f);
		}
		Scope.Throwable = nullptr;
		Scope.Run(EGait::Stand, 2.f);
		TestTrue(TEXT("Pistol again"), Scope.Inventory->GetHeldWeapon() == Gun);
		TestEqual(TEXT("Gun again: no throw layer"), Scope.GetAlpha(), 0.f);
		TestTrue(TEXT("Gun pose unchanged"), Scope.GetBone(TEXT("hand_r")).Equals(GunHand, 1.0));
	}
	return true;
}

namespace PlayerAnimationDataTests
{
	struct FPickupScope : FScope
	{
		UPickupMotionComponent* Motion = nullptr;

		FPickupScope()
		{
			Motion = Character ? Character->GetPickupMotionComponent() : nullptr;

			// Scripted movement only starts on the ground.
			AActor* Floor = World->SpawnActor<AActor>();
			UBoxComponent* Box = NewObject<UBoxComponent>(Floor);
			Floor->SetRootComponent(Box);
			Box->SetBoxExtent(FVector(500.0, 500.0, 10.0));
			Box->SetCollisionProfileName(TEXT("BlockAll"));
			Box->RegisterComponent();
			Box->SetWorldLocation(FVector(0.0, 0.0, -102.0));
		}

		const FPickupMotionSettings& GetSettings() const { return Anim->GetAnimSettings().PickupSettings; }
		FTransform GetView() const { return Character->GetCameraComponent()->GetComponentTransform(); }
		FVector GetHand(const TCHAR* Bone) const { return GetView().InverseTransformPosition(Character->GetArmMesh()->GetSocketLocation(Bone)); }

		/** The same order as UInteractionComponent::TryPickUpItem, which needs a viewport. */
		bool Take(const TCHAR* Path, const FVector& InView = FVector(90.0, 0.0, -40.0)) const
		{
			UClass* Class = LoadClass<AItemPickUp>(nullptr, Path);
			AItemPickUp* Item = Class ? World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(Class, GetView().TransformPosition(InView), FRotator::ZeroRotator, true) : nullptr;
			if (!Item || !Motion->CanPlay()) { return false; }
			const bool bRight = Motion->ShouldUseRightHand();
			const bool bWasPending = Inventory->IsPickupEquipPending();
			if (Inventory->TryStorePickup(Item, Motion->GetGrabTime()) != EPickupResult::Stored) { return false; }
			Motion->Play(*Item, bRight, true, !bWasPending && Inventory->IsPickupEquipPending());
			Item->DeactivateItemPickUp();
			return true;
		}

		/** Animate() with running world time and timers. Returns the longest step of both hands in one frame (cm). */
		double Run(float Seconds) const
		{
			constexpr float Step = 1.f / 60.f;
			double Longest = 0.0;
			FVector Left = GetHand(TEXT("hand_l")), Right = GetHand(TEXT("hand_r"));
			for (int32 Frame = 0; Frame < FMath::RoundToInt32(Seconds / Step); ++Frame)
			{
				World->TimeSeconds += Step;
				Animate(*this, EGait::Stand, Step * 0.5f);
				World->GetTimerManager().Tick(Step);
				if (Motion->IsPlaying()) { Motion->TickComponent(Step, LEVELTICK_All, nullptr); }
				const FVector NewLeft = GetHand(TEXT("hand_l")), NewRight = GetHand(TEXT("hand_r"));
				Longest = FMath::Max3(Longest, FVector::Dist(Left, NewLeft), FVector::Dist(Right, NewRight));
				Left = NewLeft;
				Right = NewRight;
			}
			return Longest;
		}

		int32 CountMeshes() const
		{
			TInlineComponentArray<UMeshComponent*> Meshes(Character);
			return Meshes.Num();
		}
	};

	const TCHAR* Battery = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Battery.BP_PickUp_Battery_C");
}

PLAYER_ANIM_TEST(FPlayerAnimPickupCurveTest, "PickupMotion.Curve")
bool FPlayerAnimPickupCurveTest::RunTest(const FString& Parameters)
{
	const FPickupMotionSettings Settings;
	TestEqual(TEXT("Alpha at the start"), Settings.GetAlpha(0.f), 0.f);
	TestEqual(TEXT("Alpha at the end"), Settings.GetAlpha(Settings.TotalTime), 0.f);
	TestEqual(TEXT("Alpha at the grab"), Settings.GetAlpha(Settings.GrabTime), 1.f);
	TestEqual(TEXT("Item still in the world"), Settings.GetPull(0.f), 0.f);
	TestEqual(TEXT("Item in the hand"), Settings.GetPull(Settings.GrabTime), 1.f);

	// Near, far, sideways, behind and exactly in the shoulder: always within reach, never a jump.
	const FVector Items[] = { FVector(90, 0, -40), FVector(300, 100, -150), FVector(30, -90, 0), FVector(-50, 0, -100), FVector(6, 17, -21), FVector(40, 10, 60) };
	for (const bool bRight : { false, true })
	{
		const FVector Shoulder(6.0, bRight ? 17.0 : -17.0, -21.0);
		for (const FVector& Item : Items)
		{
			double Farthest = 0.0, Fastest = 0.0;
			bool bFinite = true;
			FVector Last = Settings.Evaluate(bRight, 0.f, Shoulder, Item).Hand;
			for (float Time = 0.f; Time <= Settings.TotalTime; Time += 0.001f)
			{
				const FThrowArmPose Pose = Settings.Evaluate(bRight, Time, Shoulder, Item);
				bFinite &= !Pose.Hand.ContainsNaN() && !Pose.Rotation.ContainsNaN() && Pose.Rotation.IsNormalized();
				Farthest = FMath::Max(Farthest, FVector::Dist(Shoulder, Pose.Hand));
				Fastest = FMath::Max(Fastest, FVector::Dist(Last, Pose.Hand));
				Last = Pose.Hand;
			}
			TestTrue(TEXT("Finite"), bFinite);
			TestTrue(FString::Printf(TEXT("Within reach (%.1f cm)"), Farthest), Farthest < 60.0);
			TestTrue(FString::Printf(TEXT("No jump (%.2f cm per ms)"), Fastest), Fastest < 1.0);
		}
	}

	FPickupMotionSettings Broken;
	Broken.ReachTime = Broken.GrabTime = Broken.StowTime = Broken.TotalTime = 0.f;
	Broken.PullDelay = 1.f;
	Broken.Sanitize();
	TestTrue(TEXT("Times in order"), Broken.ReachTime > 0.f && Broken.GrabTime > Broken.ReachTime && Broken.GrabTime > Broken.PullDelay && Broken.StowTime > Broken.GrabTime && Broken.TotalTime > Broken.StowTime);
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimPickupHandsTest, "PickupMotion.Hands")
bool FPlayerAnimPickupHandsTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	struct FCase { const TCHAR* Name; const TCHAR* Held; bool bOffHandLight; bool bRight; };
	const FCase Cases[] = { { TEXT("Rifle"), Rifle, false, false }, { TEXT("Pistol"), Pistol, false, false }, { TEXT("Flashlight"), Flashlight, false, false },
		{ TEXT("Grenade"), Grenade, false, false }, { TEXT("Pistol and flashlight"), Pistol, true, false }, { TEXT("Bare hands"), nullptr, false, true } };

	for (const FCase& Case : Cases)
	{
		FPickupScope Scope;
		if (!TestNotNull(TEXT("Anim instance"), Scope.Anim) || !TestNotNull(TEXT("Motion"), Scope.Motion)) return false;
		if (Case.Held && !TestTrue(TEXT("Stored"), Scope.PickUp(Case.Held))) return false;
		Scope.Tick(4.f);
		if (Case.bOffHandLight)
		{
			Scope.PickUp(Flashlight);
			Scope.Inventory->SelectQuickSlot(4);
			Scope.Tick(2.f);
			if (!TestTrue(TEXT("Flashlight in the left hand"), Scope.Inventory->IsOffHandFlashlightActive())) return false;
		}
		Scope.Run(1.5f);

		const TCHAR* UsedBone = Case.bRight ? TEXT("hand_r") : TEXT("hand_l");
		const TCHAR* OtherBone = Case.bRight ? TEXT("hand_l") : TEXT("hand_r");
		const FVector Used = Scope.GetHand(UsedBone), Other = Scope.GetHand(OtherBone);
		const int32 Meshes = Scope.CountMeshes();
		const AItem* Held = Scope.Inventory->GetCurrentItem();

		if (!TestTrue(FString(Case.Name) + TEXT(": taken"), Scope.Take(Battery))) return false;
		TestEqual(FString(Case.Name) + TEXT(": hand"), Scope.Motion->IsRightHand(), Case.bRight);
		TestNotNull(FString(Case.Name) + TEXT(": item shown"), Scope.Motion->GetShownItem());

		Scope.Run(Scope.GetSettings().ReachTime);
		TestTrue(FString::Printf(TEXT("%s: hand reaches out (%s)"), Case.Name, *Scope.GetHand(UsedBone).ToCompactString()), Scope.GetHand(UsedBone).X > 50.0 && FVector::Dist(Scope.GetHand(UsedBone), Used) > 10.0);
		TestTrue(FString(Case.Name) + TEXT(": other hand stays"), Scope.GetHand(OtherBone).Equals(Other, 1.5));
		// Its own bounds stay at the body, 30 cm and more behind the hand, and the hand would be culled.
		const double OutOfBounds = FMath::Sqrt(Scope.Character->GetHandsMesh()->Bounds.GetBox().ComputeSquaredDistanceToPoint(Scope.Character->GetArmMesh()->GetSocketLocation(UsedBone)));
		TestTrue(FString::Printf(TEXT("%s: bounds of the hands follow the arm (%.1f cm)"), Case.Name, OutOfBounds), OutOfBounds < 20.0);

		Scope.Run(Scope.GetSettings().GrabTime - Scope.GetSettings().ReachTime + 0.05f);
		if (const USceneComponent* Item = Scope.Motion->GetShownItem())
		{
			const double Distance = FVector::Dist(Item->GetComponentLocation(), Scope.Character->GetArmMesh()->GetSocketLocation(UsedBone));
			TestTrue(FString::Printf(TEXT("%s: item in the hand (%.1f cm)"), Case.Name, Distance), Distance < 15.0);
		}
		else { AddError(FString(Case.Name) + TEXT(": item lost before the hand is out of view")); }
		if (Case.bOffHandLight) { TestTrue(TEXT("The flashlight stays in the hand"), Scope.Inventory->IsOffHandFlashlightActive() && GetFloat(Scope, TEXT("PickupLeftGripAlpha")) == 0.f); }

		Scope.Run(1.f);
		TestFalse(FString(Case.Name) + TEXT(": finished"), Scope.Motion->IsPlaying());
		TestTrue(FString(Case.Name) + TEXT(": layer off"), GetFloat(Scope, TEXT("PickupLeftAlpha")) == 0.f && GetFloat(Scope, TEXT("PickupRightAlpha")) == 0.f);
		TestTrue(FString(Case.Name) + TEXT(": hand is back"), Scope.GetHand(UsedBone).Equals(Used, 1.5));
		TestEqual(FString(Case.Name) + TEXT(": nothing left"), Scope.CountMeshes(), Meshes);
		TestTrue(FString(Case.Name) + TEXT(": same item in hand"), Scope.Inventory->GetCurrentItem() == Held);
	}
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimPickupInterruptTest, "PickupMotion.Interrupt")
bool FPlayerAnimPickupInterruptTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;
	FPickupScope Scope;
	if (!TestNotNull(TEXT("Anim instance"), Scope.Anim) || !TestTrue(TEXT("Pistol"), Scope.PickUp(Pistol)) || !TestTrue(TEXT("Rifle"), Scope.PickUp(Rifle))) return false;
	Scope.Tick(4.f);
	Scope.Run(1.5f);
	const int32 Meshes = Scope.CountMeshes();

	// How far the hand moves in one frame without any interruption.
	if (!TestTrue(TEXT("Taken"), Scope.Take(Battery))) return false;
	const double Normal = Scope.Run(1.5f);

	// A second item while the hand is still at the first one.
	for (const float Delay : { 0.1f, 0.2f, 0.3f, 0.5f })
	{
		if (!TestTrue(TEXT("First"), Scope.Take(Battery))) return false;
		Scope.Run(Delay);
		if (!TestTrue(TEXT("Second"), Scope.Take(Battery, FVector(90.0, -30.0, 0.0)))) return false;
		TestEqual(TEXT("Only one item is shown"), Scope.CountMeshes(), Meshes + 1);
		const double Step = Scope.Run(1.5f);
		TestTrue(FString::Printf(TEXT("Second item after %.1f s: no jump (%.1f cm, normal %.1f cm)"), Delay, Step, Normal), Step < Normal * 1.5);
		TestEqual(TEXT("Nothing left"), Scope.CountMeshes(), Meshes);
	}

	// Cancelled, as by firing: the arm returns quickly and without a jump.
	if (!TestTrue(TEXT("Taken"), Scope.Take(Battery))) return false;
	Scope.Run(0.16f);
	Scope.Motion->Cancel();
	TestEqual(TEXT("Item gone at once"), Scope.CountMeshes(), Meshes);
	const double Step = Scope.Run(0.4f);
	TestTrue(FString::Printf(TEXT("Cancel: no jump (%.1f cm, normal %.1f cm)"), Step, Normal), Step < Normal * 1.5);
	TestTrue(TEXT("Cancel: arm is back"), GetFloat(Scope, TEXT("PickupLeftAlpha")) < 0.01f);

	// A shot: the state every fire mode sets first.
	Scope.Run(1.f);
	if (!TestTrue(TEXT("Taken"), Scope.Take(Battery))) return false;
	Scope.Run(0.1f);
	Scope.Inventory->GetHeldWeapon()->SetState(EWeaponStateType::WeaponStateType_Firing);
	Scope.Run(0.05f);
	TestFalse(TEXT("Firing ends the motion"), Scope.Motion->IsPlaying());
	Scope.Inventory->GetHeldWeapon()->SetState(EWeaponStateType::WeaponStateType_Idle);

	// Reload and switch make the item busy or replace it.
	Scope.Tick(1.f);
	Scope.Run(1.f);
	if (!TestTrue(TEXT("Taken"), Scope.Take(Battery))) return false;
	Scope.Run(0.1f);
	const AItem* Held = Scope.Inventory->GetCurrentItem();
	for (int32 Slot = 0; Slot < 3 && !(IsValid(Held) && Held->IsBusy()); ++Slot) { Scope.Inventory->SelectQuickSlot(Slot); }
	if (TestTrue(TEXT("Switching"), Held->IsBusy() || Scope.Inventory->GetCurrentItem() != Held))
	{
		Scope.Run(0.05f);
		TestFalse(TEXT("Switching ends the motion"), Scope.Motion->IsPlaying());
		TestEqual(TEXT("Nothing left after switching"), Scope.CountMeshes(), Meshes);
	}

	// Scripted movement, e.g. climbing into a cabinet.
	Scope.Tick(5.f);
	Scope.Run(1.f);
	if (!TestTrue(TEXT("Taken"), Scope.Take(Battery))) return false;
	AActor* Driver = Scope.World->SpawnActor<AActor>();
	if (TestTrue(TEXT("Scripted movement"), Scope.Character->GetPlayerMovementComponent()->BeginScriptedMovement(Driver)))
	{
		TestFalse(TEXT("No motion while a script moves the player"), Scope.Motion->CanPlay());
		Scope.Run(0.05f);
		TestFalse(TEXT("A script ends the motion"), Scope.Motion->IsPlaying());
	}
	return true;
}

PLAYER_ANIM_TEST(FPlayerAnimPickupEquipTest, "PickupMotion.Equip")
bool FPlayerAnimPickupEquipTest::RunTest(const FString& Parameters)
{
	using namespace PlayerAnimationDataTests;

	// Bare hands: the gun is stored at once and equipped when the hand has reached it.
	{
		FPickupScope Scope;
		if (!TestNotNull(TEXT("Anim instance"), Scope.Anim)) return false;
		Scope.Tick(1.f);
		Scope.Run(1.f);
		if (!TestTrue(TEXT("Taken"), Scope.Take(Pistol))) return false;
		TestTrue(TEXT("Right hand"), Scope.Motion->IsRightHand());
		TestTrue(TEXT("Waits for the hand"), Scope.Inventory->IsPickupEquipPending() && Scope.Inventory->IsBareHanded());

		// A save in between must not lose the selection.
		TArray<FQuickSlotSaveData> Slots;
		int32 Selected = INDEX_NONE;
		Scope.Inventory->WriteQuickSlotSaveData(Slots, Selected);
		TestTrue(TEXT("Saved as selected"), Selected != INDEX_NONE);

		Scope.Run(0.15f);
		TestTrue(TEXT("Still waiting"), Scope.Inventory->IsPickupEquipPending());
		Scope.Run(0.15f);
		TestFalse(TEXT("Not waiting any more"), Scope.Inventory->IsPickupEquipPending());
		TestFalse(TEXT("Motion over"), Scope.Motion->IsPlaying());
		Scope.Tick(4.f);
		TestNotNull(TEXT("Pistol in hand"), Scope.Inventory->GetHeldWeapon());
	}

	// Two guns in a row: the first one is equipped, as without the motion.
	{
		FPickupScope Scope;
		Scope.Tick(1.f);
		Scope.Run(1.f);
		if (!TestTrue(TEXT("Pistol"), Scope.Take(Pistol))) return false;
		Scope.Run(0.1f);
		if (!TestTrue(TEXT("Rifle"), Scope.Take(Rifle))) return false;
		Scope.Run(1.f);
		Scope.Tick(4.f);
		const AWeapon* Gun = Scope.Inventory->GetHeldWeapon();
		TestTrue(FString::Printf(TEXT("First gun in hand (%s)"), *GetNameSafe(Gun)), Gun && Gun->GetName().Contains(TEXT("Pistol")));
	}

	// The player picks another slot while the hand is on its way: that one wins.
	{
		FPickupScope Scope;
		Scope.Tick(1.f);
		Scope.Run(1.f);
		if (!TestTrue(TEXT("Pistol"), Scope.Take(Pistol)) || !TestTrue(TEXT("Rifle"), Scope.Take(Rifle))) return false;
		TArray<FQuickSlotSaveData> Slots;
		int32 Waiting = INDEX_NONE;
		Scope.Inventory->WriteQuickSlotSaveData(Slots, Waiting);
		const FQuickSlotSaveData* Other = Slots.FindByPredicate([Waiting](const FQuickSlotSaveData& Slot) { return Slot.QuickSlotIndex != Waiting; });
		if (!TestNotNull(TEXT("Slot of the rifle"), Other)) return false;
		TestTrue(TEXT("Selected"), Scope.Inventory->SelectQuickSlot(Other->QuickSlotIndex));
		TestFalse(TEXT("The pistol does not wait any more"), Scope.Inventory->IsPickupEquipPending());
		Scope.Run(1.f);
		Scope.Tick(4.f);
		const AWeapon* Gun = Scope.Inventory->GetHeldWeapon();
		TestTrue(FString::Printf(TEXT("Chosen gun in hand (%s)"), *GetNameSafe(Gun)), Gun && Gun->GetName().Contains(TEXT("Rifle")));
	}

	// Blocked in between: equipped afterwards.
	{
		FPickupScope Scope;
		Scope.Tick(1.f);
		Scope.Run(1.f);
		if (!TestTrue(TEXT("Pistol"), Scope.Take(Pistol))) return false;
		AActor* Driver = Scope.World->SpawnActor<AActor>();
		UPlayerMovementComponent* Movement = Scope.Character->GetPlayerMovementComponent();
		if (!TestTrue(TEXT("Scripted movement"), Movement->BeginScriptedMovement(Driver))) return false;
		Scope.Run(0.6f);
		TestTrue(TEXT("Not equipped while blocked"), Scope.Inventory->IsPickupEquipPending() && !Scope.Inventory->GetHeldWeapon());
		Movement->EndScriptedMovement(Driver);
		Scope.Run(0.3f);
		Scope.Tick(4.f);
		TestNotNull(TEXT("Equipped afterwards"), Scope.Inventory->GetHeldWeapon());
	}

	// Without the motion nothing changes: equipped at once.
	{
		FPickupScope Scope;
		Scope.Tick(1.f);
		if (!TestTrue(TEXT("Pistol"), Scope.PickUp(Pistol))) return false;
		TestFalse(TEXT("No delay"), Scope.Inventory->IsPickupEquipPending() || Scope.Motion->IsPlaying());
		TestFalse(TEXT("Not bare-handed"), Scope.Inventory->IsBareHanded());
	}
	return true;
}

#endif
