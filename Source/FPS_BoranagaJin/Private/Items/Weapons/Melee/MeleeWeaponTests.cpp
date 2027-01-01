// FPS.Melee.*: crowbar and pipe wrench of the player (Docs/MeleeWeapon_Design.md chapter 14).
// FPS.MeleeRuntime.*: real keys and the real screen, so it runs with -game. -MeleeShots=<folder> saves pictures.
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<folder> -ExecCmds="Automation RunTests FPS.MeleeRuntime; Quit"

#include "../ThrowableWeapon/ThrowableTestScope.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Items/Weapons/Weapon.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "PlayerUISubsystem.h"
#include "SaveSystem/SaveDataTypes.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

#define MELEE_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.Melee." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace MeleeTests
{
	using namespace ThrowableTests;
	const TCHAR* const Crowbar = TEXT("Crowbar");
	const TCHAR* const Wrench = TEXT("PipeWrench");

	struct FFight : FScope
	{
		UInventorySystemComponent* Inventory = nullptr;
		UStaminaComponent* Stamina = nullptr;
		UPlayerMeleeComponent* Component = nullptr;

		FFight()
		{
			Inventory = Player->GetInventorySystemComponent();
			Stamina = Player->GetStaminaComponent();
			Component = Player->GetMeleeComponent();
			Player->GetArmMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Tick(0.3f);
		}

		EPickupResult PickUp(const TCHAR* Name) const
		{
			UClass* Class = LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), Name, Name));
			AItemPickUp* Pickup = Class ? World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(Class, FVector(0.f, 300.f, 0.f), FRotator::ZeroRotator, true) : nullptr;
			const EPickupResult Result = Pickup ? Inventory->TryStorePickup(Pickup) : EPickupResult::Failed;
			if (Pickup && Result != EPickupResult::Stored) { Pickup->Destroy(); }
			return Result;
		}

		AMeleeWeapon* Owned() const { return Inventory->GetOwnedMeleeWeapon(); }

		/** In the hand and ready. */
		AMeleeWeapon* Take(const TCHAR* Name) const
		{
			if (PickUp(Name) != EPickupResult::Stored) { return nullptr; }
			if (Inventory->GetHeldMeleeWeapon() != Owned()) { Inventory->SelectQuickSlot(UInventorySystemComponent::MeleeQuickSlotIndex); }
			Tick(3.f);
			AMeleeWeapon* Weapon = Inventory->GetHeldMeleeWeapon();
			return Weapon && Weapon->GetState() == EMeleeWeaponState::Idle ? Weapon : nullptr;
		}

		FVector Eye() const { return Player->GetCameraComponent()->GetComponentLocation(); }
		float Health() const { return Player->GetHealthComponent()->GetCurrentHealth(); }

		/** An Enemy without a mind in the height of the player, Angle degrees right of the view. */
		AEnemyBase* Dummy(float Distance, float Angle = 0.f) const
		{
			AEnemyBase* Enemy = SpawnEnemy(FRotator(0.f, Angle, 0.f).RotateVector(FVector(Distance, 0.f, 0.f)), 180.f);
			Enemy->GetStateMachineComponent()->SetComponentTickEnabled(false);
			return Enemy;
		}

		/** Seconds until the swing is over. */
		float Strike(AMeleeWeapon& Weapon, float Step = 0.02f) const
		{
			Stamina->ResetStamina();
			Weapon.PressAttack();
			float Time = 0.f;
			while (Weapon.GetState() == EMeleeWeaponState::Swinging && Time < 5.f) { Tick(Step * 0.5f, Step); Time += Step; }
			return Time;
		}

		float Hurt(const AEnemyBase& Enemy) const { return Enemy.GetMaxHealth() - Enemy.GetCurrentHealth(); }
	};

	float Durability(const ADestructibleObject& Object) { return Object.GetRemainingDurability(); }
}

MELEE_TEST(FMeleeInventoryTest, "Inventory")
bool FMeleeInventoryTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	const FFight Test;
	if (!TestEqual(TEXT("Taken"), Test.PickUp(Crowbar), EPickupResult::Stored)) { return false; }
	AMeleeWeapon* Weapon = Test.Owned();
	if (!TestNotNull(TEXT("Owned"), Weapon)) { return false; }
	TestEqual(TEXT("The same again"), Test.PickUp(Crowbar), EPickupResult::AlreadyOwnedWeapon);
	TestEqual(TEXT("Another one"), Test.PickUp(Wrench), EPickupResult::MeleeSlotFull);
	Test.Tick(3.f);
	TestTrue(TEXT("Empty hands take it at once"), Test.Inventory->GetHeldMeleeWeapon() == Weapon);
	TestTrue(TEXT("It has an icon"), IsValid(Weapon->GetInventoryImage()));
	TestFalse(TEXT("It has a name"), Weapon->GetItemDisplayName().IsEmpty());

	TestEqual(TEXT("Rifle"), Test.PickUp(TEXT("Rifle")), EPickupResult::Stored);
	Test.Inventory->SelectQuickSlot(0);
	Test.Tick(4.f);
	TestTrue(TEXT("Slot 1 is still the rifle"), Test.Inventory->GetHeldWeapon() != nullptr);
	TestEqual(TEXT("Put away"), Weapon->GetState(), EMeleeWeaponState::Unequipped);
	TestTrue(TEXT("Back to slot 6"), Test.Inventory->SelectQuickSlot(5));
	Test.Tick(4.f);
	TestTrue(TEXT("Held again"), Test.Inventory->GetHeldMeleeWeapon() == Weapon && Weapon->IsEquipFinished());

	Test.Player->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("MeleeWeaponInventory"), 0);
	Test.Tick(1.f);
	TestNull(TEXT("Dropped"), Test.Owned());
	TestNull(TEXT("Nothing in the hand"), Test.Inventory->GetHeldMeleeWeapon());
	TestEqual(TEXT("Room for the wrench"), Test.PickUp(Wrench), EPickupResult::Stored);
	return true;
}

MELEE_TEST(FMeleeSaveTest, "Save")
bool FMeleeSaveTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	FPlayerSaveData Data;
	FGuid ID;
	{
		const FFight Test;
		if (!TestNotNull(TEXT("Wrench"), Test.Take(Wrench))) { return false; }
		ID = Test.Owned()->GetInstanceID();
		Test.Player->WritePlayerSaveData(Data);
		TestEqual(TEXT("One slot"), Data.MeleeWeaponInventorySlots.Num(), 1);
	}
	{
		const FFight Test;
		Test.Player->LoadPlayerSaveData(Data);
		Test.Tick(3.f);
		const AMeleeWeapon* Weapon = Test.Owned();
		if (!TestNotNull(TEXT("Loaded"), Weapon)) { return false; }
		TestEqual(TEXT("The same one"), Weapon->GetInstanceID(), ID);
		TestEqual(TEXT("With its values"), Weapon->GetData().EnemyDamage, 25.f);
		TestTrue(TEXT("In the hand as before"), Test.Inventory->GetHeldMeleeWeapon() == Weapon && Weapon->IsEquipFinished());

		// A save of version 5.
		Data.MeleeWeaponInventorySlots.Reset();
		Data.EquippedQuickSlotIndex = INDEX_NONE;
		Data.QuickSlots.SetNum(FMath::Min(Data.QuickSlots.Num(), 5));
		TestTrue(TEXT("Older saves are accepted"), Test.Inventory->CanRestoreInventory(Data.MeleeWeaponInventorySlots, EInventoryName::MeleeWeapon));
		Test.Player->LoadPlayerSaveData(Data);
		Test.Tick(1.f);
		TestNull(TEXT("And have none"), Test.Owned());
		TestEqual(TEXT("The slot still works"), Test.PickUp(Crowbar), EPickupResult::Stored);
	}
	return true;
}

MELEE_TEST(FMeleeTraceTest, "Trace")
bool FMeleeTraceTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	for (const float Step : { 1.f / 15.f, 1.f / 30.f, 1.f / 120.f, 0.5f })
	{
		const FFight Test;
		AMeleeWeapon* Weapon = Test.Take(Crowbar);
		if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
		const AEnemyBase* Front = Test.Dummy(130.f);
		const AEnemyBase* Far = Test.Dummy(300.f);
		const AEnemyBase* Side = Test.Dummy(130.f, 80.f);
		Test.Strike(*Weapon, Step);
		AddInfo(FString::Printf(TEXT("step %.3f: front %.0f, far %.0f, side %.0f"), Step, Test.Hurt(*Front), Test.Hurt(*Far), Test.Hurt(*Side)));
		TestEqual(TEXT("Once"), Test.Hurt(*Front), 12.f);
		TestEqual(TEXT("Out of reach"), Test.Hurt(*Far), 0.f);
		TestEqual(TEXT("Out of the swing"), Test.Hurt(*Side), 0.f);
	}
	{
		const FFight Test;
		AMeleeWeapon* Weapon = Test.Take(Crowbar);
		const AEnemyBase* Enemies[] = { Test.Dummy(140.f, 30.f), Test.Dummy(140.f, 0.f), Test.Dummy(140.f, -30.f) };
		int32 Hits = 0;
		Test.Strike(*Weapon);
		for (const AEnemyBase* Enemy : Enemies) { Hits += Test.Hurt(*Enemy) > 0.f ? 1 : 0; }
		TestEqual(TEXT("At most two"), Hits, 2);
	}
	{
		const FFight Test;
		AMeleeWeapon* Weapon = Test.Take(Crowbar);
		Test.SpawnBox(FVector(70.f, 0.f, 0.f), FVector(10.f, 400.f, 400.f));
		const AEnemyBase* Behind = Test.Dummy(140.f);
		const float Time = Test.Strike(*Weapon);
		TestEqual(TEXT("Not through a wall"), Test.Hurt(*Behind), 0.f);
		AddInfo(FString::Printf(TEXT("Swing against a wall: %.2f s"), Time));
		TestTrue(TEXT("The wall throws it back"), FMath::IsNearlyEqual(Time, 0.75f, 0.05f));
	}
	return true;
}

MELEE_TEST(FMeleeObjectsTest, "Objects")
bool FMeleeObjectsTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	{
		const FFight Test;
		AMeleeWeapon* Weapon = Test.Take(Crowbar);
		if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
		const FVector Eye = Test.Eye();
		const ADestructibleObject* Middle = SpawnObject<ADestructibleObject>(Test, ADestructibleObject::StaticClass(), Eye + FVector(150.f, 0.f, 0.f));
		const ADestructibleObject* Side = SpawnObject<ADestructibleObject>(Test, ADestructibleObject::StaticClass(), Eye + FVector(110.f, 120.f, 0.f));
		const float Before = Durability(*Middle);
		const float Time = Test.Strike(*Weapon);
		TestEqual(TEXT("The one in the middle"), Before - Durability(*Middle), 35.f);
		TestEqual(TEXT("Not the one beside it"), Before - Durability(*Side), 0.f);
		TestTrue(TEXT("No bounce off something that breaks"), FMath::IsNearlyEqual(Time, 0.6f, 0.05f));

		// An Enemy in front of it takes the blow.
		const AEnemyBase* Enemy = Test.Dummy(70.f);
		Test.Strike(*Weapon);
		TestEqual(TEXT("The Enemy is hit"), Test.Hurt(*Enemy), 12.f);
		TestEqual(TEXT("And nothing behind it"), Before - Durability(*Middle), 35.f);
	}
	{
		const FFight Test;
		AMeleeWeapon* Weapon = Test.Take(Crowbar);
		UClass* WindowClass = LoadClass<ADestructibleWindow>(nullptr, TEXT("/Script/FPS_BoranagaJin.DestructibleWindow"));
		const ADestructibleWindow* Window = SpawnObject<ADestructibleWindow>(Test, WindowClass, Test.Eye() + FVector(140.f, 0.f, 0.f));
		const float Before = Durability(*Window);
		Test.Strike(*Weapon);
		TestTrue(TEXT("Glass"), Durability(*Window) < Before);
	}
	return true;
}

MELEE_TEST(FMeleeStaminaTest, "Stamina")
bool FMeleeStaminaTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	const FFight Test;
	AMeleeWeapon* Weapon = Test.Take(Wrench);
	if (!TestNotNull(TEXT("Wrench"), Weapon)) { return false; }
	Test.Stamina->ResetStamina();
	const float Full = Test.Stamina->GetCurrentStamina();
	Weapon->PressAttack();
	TestEqual(TEXT("Paid at the start"), Full - Test.Stamina->GetCurrentStamina(), 150.f);
	Test.Tick(0.1f);
	// A menu.
	Test.Inventory->SetGameplayItemInputBlockedByUI(true);
	TestEqual(TEXT("Cancelled"), Weapon->GetState(), EMeleeWeaponState::Idle);
	TestTrue(TEXT("Not paid back"), Test.Stamina->GetCurrentStamina() < Full - 100.f);
	Weapon->PressAttack();
	TestEqual(TEXT("Nothing starts in a menu"), Weapon->GetState(), EMeleeWeaponState::Idle);
	Test.Inventory->SetGameplayItemInputBlockedByUI(false);
	Test.Tick(0.3f);

	Test.Stamina->ResetStamina();
	Test.Stamina->ConsumeStamina(Test.Stamina->GetCurrentStamina() - 100.f);
	Weapon->PressAttack();
	TestEqual(TEXT("Too tired"), Weapon->GetState(), EMeleeWeaponState::Idle);

	// Pressed during the recovery: the next one follows at once.
	Test.Stamina->ResetStamina();
	Weapon->PressAttack();
	Test.Tick(0.28f, 0.02f);
	Weapon->PressAttack();
	TestEqual(TEXT("Too early to count"), Weapon->GetState(), EMeleeWeaponState::Swinging);
	Test.Tick(0.6f, 0.02f);
	Weapon->PressAttack();
	Test.Tick(0.24f, 0.02f);
	TestEqual(TEXT("The second swing"), Weapon->GetState(), EMeleeWeaponState::Swinging);
	Test.Tick(1.2f, 0.02f);
	TestEqual(TEXT("Only one more"), Weapon->GetState(), EMeleeWeaponState::Idle);
	return true;
}

MELEE_TEST(FMeleeGuardTest, "Guard")
bool FMeleeGuardTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	const FFight Test;
	AMeleeWeapon* Weapon = Test.Take(Crowbar);
	if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
	AEnemyBase* Front = Test.Dummy(150.f);
	AEnemyBase* Right = Test.Dummy(150.f, 85.f);
	AEnemyBase* Behind = Test.Dummy(150.f, 180.f);
	AEnemyBase* Heavy = Test.Dummy(160.f, 20.f);
	FEnemyMeleeSettings Settings;
	Settings.bAttackCanBeBlocked = false;
	Heavy->GetStateMachineComponent()->SetMeleeSettings(Settings);
	const auto Blow = [&](AActor* Causer, EGameDamageType Type = EGameDamageType::Melee)
	{
		Test.Player->GetHealthComponent()->Heal(1000.f);
		const float Before = Test.Health();
		FDamageParams Damage;
		Damage.DamageAmount = 10.f;
		Damage.DamageType = Type;
		Damage.DamageCauser = Causer;
		Test.Player->ReceiveDamage(Damage);
		return Before - Test.Health();
	};
	const float Normal = Blow(Front);
	TestEqual(TEXT("Without a guard"), Normal, 10.f);
	Weapon->PressGuard();
	Test.Tick(0.05f);
	TestEqual(TEXT("Still going up"), Blow(Front), Normal);
	Test.Tick(0.2f);
	if (!TestTrue(TEXT("Up"), Weapon->IsGuardActive())) { return false; }
	Test.Stamina->ResetStamina();
	const float Full = Test.Stamina->GetCurrentStamina();
	TestTrue(TEXT("Blocked"), FMath::IsNearlyEqual(Blow(Front), 3.f, 0.01f));
	TestEqual(TEXT("Costs stamina"), Full - Test.Stamina->GetCurrentStamina(), 120.f);
	TestEqual(TEXT("From the side"), Blow(Right), Normal);
	TestEqual(TEXT("From behind"), Blow(Behind), Normal);
	TestEqual(TEXT("One that cannot be blocked"), Blow(Heavy), Normal);
	TestEqual(TEXT("Explosion"), Blow(Front, EGameDamageType::Explosion), Blow(nullptr, EGameDamageType::Explosion));
	// Bullets have the type Melee. Their causer is the one who shot.
	TestEqual(TEXT("Bullet"), Blow(Test.Player), Normal);
	TestTrue(TEXT("Still up"), Weapon->IsGuardActive());
	TestTrue(TEXT("Slow"), Test.Inventory->GetFiringMovementSpeedMultiplier() < 0.7f);

	// Attacking out of the guard, and back into it while the key is still held.
	Test.Stamina->ResetStamina();
	Weapon->PressAttack();
	TestEqual(TEXT("Strikes out of the guard"), Weapon->GetState(), EMeleeWeaponState::Swinging);
	Test.Tick(0.4f, 0.02f);
	TestEqual(TEXT("And guards again after the hit"), Weapon->GetState(), EMeleeWeaponState::Guarding);
	Test.Tick(0.2f);

	Test.Stamina->ResetStamina();
	Test.Stamina->ConsumeStamina(Test.Stamina->GetCurrentStamina() - 50.f);
	TestEqual(TEXT("Too tired to block"), Blow(Front), Normal);
	TestEqual(TEXT("The guard breaks"), Weapon->GetState(), EMeleeWeaponState::GuardBroken);
	Weapon->PressAttack();
	TestEqual(TEXT("No attack meanwhile"), Weapon->GetState(), EMeleeWeaponState::GuardBroken);
	Test.Tick(1.2f);
	TestEqual(TEXT("Press again to block again"), Weapon->GetState(), EMeleeWeaponState::Idle);
	Weapon->PressGuard();
	Test.Tick(0.1f);
	TestEqual(TEXT("Guards"), Weapon->GetState(), EMeleeWeaponState::Guarding);
	Weapon->ReleaseGuard();
	Test.Tick(0.1f);
	TestEqual(TEXT("Released"), Weapon->GetState(), EMeleeWeaponState::Idle);
	return true;
}

MELEE_TEST(FMeleeQuickTest, "Quick")
bool FMeleeQuickTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	const FFight Test;
	if (!TestEqual(TEXT("Rifle"), Test.PickUp(TEXT("Rifle")), EPickupResult::Stored) || !TestEqual(TEXT("Crowbar"), Test.PickUp(Crowbar), EPickupResult::Stored)) { return false; }
	Test.Inventory->SelectQuickSlot(0);
	Test.Tick(4.f);
	AMeleeWeapon* Weapon = Test.Owned();
	AWeapon* Gun = Test.Inventory->GetHeldWeapon();
	if (!TestNotNull(TEXT("Gun in the hand"), Gun) || !TestTrue(TEXT("Ready"), Gun->IsEquipFinished())) { return false; }
	const AEnemyBase* Enemy = Test.Dummy(130.f);

	Test.Stamina->ResetStamina();
	Test.Component->HandleQuickMeleePressed();
	TestTrue(TEXT("Strikes"), Test.Component->GetQuickWeapon() == Weapon);
	TestTrue(TEXT("The gun is blocked"), Test.Inventory->IsGameplayItemInputBlocked());
	TestEqual(TEXT("In the left hand"), Weapon->GetAttachParentSocketName(), FName(TEXT("hand_l")));
	Test.Tick(1.f, 0.02f);
	TestTrue(TEXT("Less damage"), FMath::IsNearlyEqual(Test.Hurt(*Enemy), 12.f * 0.7f, 0.01f));
	TestNull(TEXT("Over"), Test.Component->GetQuickWeapon());
	TestFalse(TEXT("The gun works again"), Test.Inventory->IsGameplayItemInputBlocked());
	TestTrue(TEXT("And is still in the hand"), Test.Inventory->GetHeldWeapon() == Gun && Gun->IsEquipFinished());

	struct FCase { const TCHAR* Name; TFunction<void()> Stop, Undo; };
	const FCase Cases[] = {
		{ TEXT("menu"), [&] { Test.Inventory->SetGameplayItemInputBlockedByUI(true); }, [&] { Test.Inventory->SetGameplayItemInputBlockedByUI(false); } },
		{ TEXT("dropped"), [&] { Test.Player->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("MeleeWeaponInventory"), 0); }, [&] { Test.PickUp(Crowbar); } } };
	for (const FCase& Case : Cases)
	{
		Test.Stamina->ResetStamina();
		TestTrue(FString::Printf(TEXT("%s: starts"), Case.Name), Test.Component->TryQuickMelee());
		Test.Tick(0.1f, 0.02f);
		Case.Stop();
		Test.Tick(0.06f, 0.02f);
		TestNull(FString::Printf(TEXT("%s: stops"), Case.Name), Test.Component->GetQuickWeapon());
		Case.Undo();
		Test.Tick(0.5f);
		TestFalse(FString::Printf(TEXT("%s: the gun works again"), Case.Name), Test.Inventory->IsGameplayItemInputBlocked());
	}

	// With a grenade in the hand the key takes the weapon out instead.
	TestEqual(TEXT("Grenade"), Test.PickUp(TEXT("Grenade")), EPickupResult::Stored);
	Test.Inventory->SelectQuickSlot(3);
	Test.Tick(4.f);
	TestTrue(TEXT("Grenade in the hand"), Test.Inventory->GetHeldThrowableWeapon() != nullptr);
	Test.Component->HandleQuickMeleePressed();
	Test.Tick(4.f);
	TestTrue(TEXT("Crowbar in the hand"), Test.Inventory->GetHeldMeleeWeapon() != nullptr);
	Test.Stamina->ResetStamina();
	Test.Component->HandleQuickMeleePressed();
	TestEqual(TEXT("And then strikes with it"), Test.Owned()->GetState(), EMeleeWeaponState::Swinging);

	// Dying in the middle of it.
	const FFight Last;
	Last.PickUp(TEXT("Rifle"));
	Last.PickUp(Crowbar);
	Last.Inventory->SelectQuickSlot(0);
	Last.Tick(4.f);
	Last.Stamina->ResetStamina();
	TestTrue(TEXT("Dying: starts"), Last.Component->TryQuickMelee());
	Last.Tick(0.1f, 0.02f);
	FDamageParams Damage;
	Damage.DamageAmount = 100000.f;
	Last.Player->ReceiveDamage(Damage);
	Last.Tick(0.06f, 0.02f);
	TestNull(TEXT("Dying: stops"), Last.Component->GetQuickWeapon());
	TestEqual(TEXT("Dying: the weapon is put away"), Last.Owned() ? Last.Owned()->GetState() : EMeleeWeaponState::Unequipped, EMeleeWeaponState::Unequipped);
	return true;
}

MELEE_TEST(FMeleeMotionTest, "Motion")
bool FMeleeMotionTest::RunTest(const FString& Parameters)
{
	using namespace MeleeTests;
	for (const bool bQuick : { false, true })
	{
		const FFight Test;
		if (bQuick) { Test.PickUp(TEXT("Rifle")); }
		AMeleeWeapon* Weapon = nullptr;
		if (bQuick)
		{
			Test.PickUp(Crowbar);
			Test.Inventory->SelectQuickSlot(0);
			Test.Tick(4.f);
			Weapon = Test.Owned();
		}
		else { Weapon = Test.Take(Crowbar); }
		if (!TestNotNull(TEXT("Crowbar"), Weapon)) { return false; }
		const USkeletalMeshComponent* Arms = Test.Player->GetArmMesh();
		const FName Hand = bQuick ? TEXT("hand_l") : TEXT("hand_r"), Shoulder = bQuick ? TEXT("upperarm_l") : TEXT("upperarm_r");
		const FTransform Camera = Test.Player->GetCameraComponent()->GetComponentTransform();
		const auto Place = [&] { return Camera.InverseTransformPosition(Arms->GetBoneLocation(Hand)); };
		const FVector Rest = Place();
		float Jump = 0.f, Reach = 0.f, Miss = 0.f, Forward = -BIG_NUMBER;
		FVector Last = Rest;
		const FMeleeMotionSettings Settings;
		Test.Stamina->ResetStamina();
		if (bQuick) { Test.Component->TryQuickMelee(); }
		else { Weapon->PressAttack(); }
		for (int32 Frame = 0; Frame < 80; ++Frame)
		{
			int32 Id = 0;
			FThrowArmPose Want = Weapon->EvaluatePose(Settings, Id);
			Test.Tick(0.005f, 0.01f);
			const FVector Now = Place();
			Jump = FMath::Max(Jump, static_cast<float>(FVector::Dist(Now, Last)));
			Reach = FMath::Max(Reach, static_cast<float>(FVector::Dist(Arms->GetBoneLocation(Hand), Arms->GetBoneLocation(Shoulder))));
			Forward = FMath::Max(Forward, static_cast<float>(Now.X));
			if (!bQuick && Frame % 8 == 0)
			{
				const FVector Head = Camera.InverseTransformPosition(Weapon->GetActorLocation());
				AddInfo(FString::Printf(TEXT("%.2f s: hand %s, wanted %s"), Frame * 0.01f, *Now.ToCompactString(), *Want.Hand.ToCompactString()));
				Miss = FMath::Max(Miss, static_cast<float>(FVector::Dist(Head, Now)));
			}
			Last = Now;
		}
		AddInfo(FString::Printf(TEXT("%s: rest %s, furthest forward %.0f cm, arm %.1f cm, %.1f cm in one frame, weapon %.1f cm from the hand, end %.1f cm from the start"), bQuick ? TEXT("quick") : TEXT("held"), *Rest.ToCompactString(), Forward, Reach, Jump, Miss, FVector::Dist(Last, Rest)));
		TestTrue(TEXT("The hand goes forward"), Forward > 40.f);
		TestTrue(TEXT("The arm is long enough"), Reach <= 60.f);
		TestTrue(TEXT("No jump"), Jump < 12.f);
		TestTrue(TEXT("The weapon stays in the hand"), Miss < 1.f);
		TestTrue(TEXT("Comes back"), FVector::Dist(Last, Rest) < 3.f);
	}
	return true;
}

namespace MeleeRuntime
{
	APlayerController* Controller()
	{
		ULocalPlayer* Local = GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr;
		return Local ? Local->GetPlayerController(nullptr) : nullptr;
	}
	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }
	UInventorySystemComponent* Inventory() { return Player()->GetInventorySystemComponent(); }
	void Key(const FKey& Which, bool bDown) { Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); }

	void Step(TFunction<void()> Action, float Wait = 0.5f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}
	void Tap(const FKey& Which, float Wait)
	{
		Step([Which] { Key(Which, true); }, 0.1f);
		Step([Which] { Key(Which, false); }, Wait);
	}
	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("MeleeShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / (Name + TEXT(".png")), true, false); }
	}
	void Slow(float Dilation) { Step([Dilation] { Player()->GetWorld()->GetWorldSettings()->SetTimeDilation(Dilation); }, 0.05f); }

	/** Presses the key in slow motion and takes a picture each time the motion passes one of the times. */
	void Film(const TCHAR* Name, const FKey& Which, std::initializer_list<float> Times)
	{
		const TSharedRef<float> Start = MakeShared<float>(0.f);
		Slow(0.1f);
		Step([Which, Start] { Key(Which, true); *Start = Player()->GetWorld()->GetTimeSeconds(); }, 0.f);
		for (const float Time : Times)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Start, Time] { return Player()->GetWorld()->GetTimeSeconds() - *Start >= Time; }));
			Step([Name, Time] { Shot(FString::Printf(TEXT("%s_%03d"), Name, FMath::RoundToInt(Time * 100.f))); }, 0.1f);
		}
		Step([Which] { Key(Which, false); }, 0.05f);
		Slow(1.f);
		Step([] {}, 1.5f);
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FMeleeRuntimeTest, ThrowableTests::FTestBase, "FPS.MeleeRuntime.KeysAndScreen", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FMeleeRuntimeTest::RunTest(const FString& Parameters)
{
	using namespace MeleeRuntime;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Needs a map with a player")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	const auto Give = [this](const TCHAR* Name)
	{
		AItemPickUp* PickUp = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), Name, Name)), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
		TestTrue(Name, PickUp && Inventory()->TryStorePickup(PickUp) == EPickupResult::Stored);
	};
	FString Name = TEXT("Crowbar");
	FParse::Value(FCommandLine::Get(), TEXT("MeleeItem="), Name);

	Step([this, Give, Name] { FSlateApplication::Get().SetAllUserFocusToGameViewport(); Give(*Name); }, 3.f);
	Step([this]
	{
		TestNotNull(TEXT("In the hand"), Inventory()->GetHeldMeleeWeapon());
		Shot(TEXT("hold"));
	});
	Film(TEXT("swing"), EKeys::LeftMouseButton, { 0.06f, 0.14f, 0.19f, 0.24f, 0.35f, 0.5f });
	Film(TEXT("guard"), EKeys::RightMouseButton, { 0.08f, 0.5f });

	Step([this] { Player()->GetStaminaComponent()->ResetStamina(); Key(EKeys::LeftMouseButton, true); }, 0.15f);
	Step([this] { TestEqual(TEXT("The left button strikes"), Inventory()->GetHeldMeleeWeapon()->GetState(), EMeleeWeaponState::Swinging); Key(EKeys::LeftMouseButton, false); }, 1.5f);
	Step([] { Key(EKeys::RightMouseButton, true); }, 0.5f);
	Step([this] { TestTrue(TEXT("The right button guards"), Inventory()->GetHeldMeleeWeapon()->IsGuardActive()); Key(EKeys::RightMouseButton, false); }, 0.5f);
	Step([this] { TestEqual(TEXT("Released"), Inventory()->GetHeldMeleeWeapon()->GetState(), EMeleeWeaponState::Idle); }, 0.1f);

	Step([Give] { Give(TEXT("Rifle")); }, 1.f);
	Tap(EKeys::One, 3.f);
	Step([this] { TestNotNull(TEXT("1: the gun"), Inventory()->GetHeldWeapon()); Shot(TEXT("gun")); });
	Film(TEXT("quick"), EKeys::C, { 0.06f, 0.14f, 0.19f, 0.24f, 0.35f, 0.5f });
	Step([] { Player()->GetStaminaComponent()->ResetStamina(); Key(EKeys::C, true); }, 0.15f);
	Step([this] { TestNotNull(TEXT("C: a quick hit"), Player()->GetMeleeComponent()->GetQuickWeapon()); Key(EKeys::C, false); }, 1.5f);
	Step([this] { TestTrue(TEXT("The gun is back"), Inventory()->GetHeldWeapon() != nullptr && !Inventory()->IsGameplayItemInputBlocked()); }, 0.1f);
	Tap(EKeys::Six, 2.5f);
	Step([this] { TestNotNull(TEXT("6: the melee weapon"), Inventory()->GetHeldMeleeWeapon()); Shot(TEXT("six")); });
	Step([] { Controller()->GetLocalPlayer()->GetSubsystem<UPlayerUISubsystem>()->OpenInventory(); }, 1.f);
	Step([] { Shot(TEXT("inventory")); });
	Step([] { Controller()->GetLocalPlayer()->GetSubsystem<UPlayerUISubsystem>()->CloseInventory(); });
	return true;
}

#endif
