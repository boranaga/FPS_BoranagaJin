#include "Animations/PlayerCharacterAnimInstance.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/PlayerAnimationData.h"
#include "Data/WeaponData.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Items/FlashlightItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Misc/AutomationTest.h"
#include "ObjectPoolSubsystem.h"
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
	TestTrue(TEXT("Grenade"), Scope.PickUp(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Grenade.BP_PickUp_Grenade_C")));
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

#endif
