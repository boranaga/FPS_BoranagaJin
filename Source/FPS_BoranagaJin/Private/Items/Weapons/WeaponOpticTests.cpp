// FPS.WeaponAttachment.Optic*: temporary world.
// FPS.WeaponOpticRuntime.*: aims with every optic in the real view. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<folder> -ExecCmds="Automation RunTests FPS.WeaponOpticRuntime; Quit" [-OpticShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Camera/CameraComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/HeadgearItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/NightVisionItem.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponOpticAttachmentItem.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

namespace WeaponOpticTests
{
	// Test files share unity blobs, so these names must be unique in the module.
	const FName OpticPrimary = TEXT("PrimaryWeaponInventory");
	const FName OpticSecondary = TEXT("SecondaryWeaponInventory");
	constexpr EWeaponAttachmentSlot OpticSlot = EWeaponAttachmentSlot::Optic;

	struct FOpticCase
	{
		const TCHAR* Name;
		float Magnification;
		float AimSpeed;
		bool bRifle;
		bool bShotgun;
		bool bPistol;
	};
	const FOpticCase OpticCases[] = {
		{ TEXT("RedDotSight"), 1.f, 1.f, true, true, true },
		{ TEXT("Scope2x"), 2.f, 1.f, true, true, false },
		{ TEXT("Scope4x"), 4.f, 0.85f, true, false, false },
		{ TEXT("Scope8x"), 8.f, 0.7f, true, false, false } };

	// Game code logs errors in its normal flow, so only the checks decide.
	class FOpticTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	bool StoreOpticPickup(ACharacterPlayer* Player, const FString& Path)
	{
		AItemPickUp* PickUp = Player->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, *Path), Player->GetActorLocation(), FRotator::ZeroRotator, true);
		return PickUp && Player->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored;
	}
	bool StoreOptic(ACharacterPlayer* Player, const FString& Name)
	{
		return StoreOpticPickup(Player, FString::Printf(TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_%s.BP_PickUp_%s_C"), *Name, *Name));
	}
	bool StoreOpticGun(ACharacterPlayer* Player, const FString& Name)
	{
		return StoreOpticPickup(Player, FString::Printf(TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_%s.BP_PickUp_%s_C"), *Name, *Name));
	}

	const TArray<FInventorySlot>& GetOpticSlots(const UInventorySystemComponent* Inventory, FName Property)
	{
		return *FindFProperty<FProperty>(UInventorySystemComponent::StaticClass(), Property)->ContainerPtrToValuePtr<TArray<FInventorySlot>>(Inventory);
	}
	AWeapon* GetOpticGun(const UInventorySystemComponent* Inventory, FName Property, int32 Index)
	{
		const TArray<FInventorySlot>& Slots = GetOpticSlots(Inventory, Property);
		return Slots.IsValidIndex(Index) ? Cast<AWeapon>(Slots[Index].GetItem()) : nullptr;
	}
	/** Bag index of an optic, by item id. */
	int32 FindOptic(const UInventorySystemComponent* Inventory, FName ItemID)
	{
		return GetOpticSlots(Inventory, TEXT("ItemInventory")).IndexOfByPredicate([ItemID](const FInventorySlot& Entry)
		{
			const AWeaponOpticAttachmentItem* Item = Cast<AWeaponOpticAttachmentItem>(Entry.GetItem());
			return Item && Item->GetItemID() == ItemID;
		});
	}
	bool AttachOptic(UInventorySystemComponent* Inventory, FName WeaponInventory, int32 Index, FName ItemID)
	{
		return Inventory->TryTransferWeaponAttachment(WeaponInventory, Index, OpticSlot, FindOptic(Inventory, ItemID), true);
	}
	bool DetachOptic(UInventorySystemComponent* Inventory, FName WeaponInventory, int32 Index)
	{
		const int32 Empty = GetOpticSlots(Inventory, TEXT("ItemInventory")).IndexOfByPredicate([](const FInventorySlot& Entry) { return Entry.IsEmpty(); });
		return Inventory->TryTransferWeaponAttachment(WeaponInventory, Index, OpticSlot, Empty, false);
	}
	float GetOpticAimAlpha(ACharacterPlayer* Player)
	{
		return CastChecked<UPlayerCharacterAnimInstance>(Player->GetArmMesh()->GetAnimInstance())->GetAdsAlpha();
	}
	/** Sight point in camera space: X = distance, Y and Z = offset from the centre of the screen. */
	FVector GetSightInCamera(const AWeapon* Weapon, ACharacterPlayer* Player)
	{
		FTransform Sight;
		return Weapon->GetSightTransform(Sight) ? Player->GetCameraComponent()->GetComponentTransform().InverseTransformPosition(Sight.GetLocation()) : FVector(-1.0);
	}

	/** A possessed player who holds a rifle (primary 0) and owns a shotgun (primary 1) and a pistol (secondary 0). */
	struct FOpticTestScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		UInventorySystemComponent* Inventory = nullptr;
		AWeapon* Rifle = nullptr;
		AWeapon* Shotgun = nullptr;
		AWeapon* Pistol = nullptr;
		UEnhancedInputComponent* Input = nullptr;

		FOpticTestScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Player = World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr,
				TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C")), FTransform::Identity, Params);
			APlayerController* Controller = World->SpawnActor<APlayerController>();
			if (!Player || !Controller) return;
			Controller->SetAsLocalPlayerController();
			Input = NewObject<UEnhancedInputComponent>(Controller);
			Controller->InputComponent = Input;
			Controller->Possess(Player);
			Inventory = Player->GetInventorySystemComponent();
			for (const TCHAR* Gun : { TEXT("Rifle"), TEXT("ShotGun"), TEXT("Pistol") }) StoreOpticGun(Player, Gun);
			Rifle = GetOpticGun(Inventory, OpticPrimary, 0);
			Shotgun = GetOpticGun(Inventory, OpticPrimary, 1);
			Pistol = GetOpticGun(Inventory, OpticSecondary, 0);
			Tick(3.f);
		}
		~FOpticTestScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}
		void Tick(float Seconds)
		{
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 0.02f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.02f);
			}
		}
		bool IsReady() const { return Rifle && Shotgun && Pistol && Inventory->GetHeldWeapon() == Rifle; }
	};

	/** Leaves the player's settings as they were. */
	struct FOpticSettingsScope
	{
		UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		UFPSGameUserSettings* Saved = NewObject<UFPSGameUserSettings>();
		FOpticSettingsScope() { Saved->CopyValuesFrom(*Settings); }
		~FOpticSettingsScope() { Settings->CopyValuesFrom(*Saved); }
	};
}

#define WEAPON_OPTIC_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, WeaponOpticTests::FOpticTestBase, "FPS.WeaponAttachment." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

WEAPON_OPTIC_TEST(FWeaponOpticFitTest, "OpticFit")
bool FWeaponOpticFitTest::RunTest(const FString& Parameters)
{
	using namespace WeaponOpticTests;
	FOpticTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	for (const FOpticCase& Case : OpticCases)
	{
		const FString Name = Case.Name;
		TestTrue(Name + TEXT(" stored"), StoreOptic(Scope.Player, Name));
		const auto Check = [&](const TCHAR* Gun, FName WeaponInventory, int32 Index, bool bFits)
		{
			const AWeapon* Weapon = GetOpticGun(Inventory, WeaponInventory, Index);
			TestEqual(Name + TEXT(" on the ") + Gun, AttachOptic(Inventory, WeaponInventory, Index, Case.Name), bFits);
			TestEqual(Name + TEXT(" mounted on the ") + Gun, Weapon->GetMountedOptic() != nullptr, bFits);
			TestEqual(Name + TEXT(" in the bag"), FindOptic(Inventory, Case.Name) == INDEX_NONE, bFits);
			if (!bFits) return;
			TestEqual(Name + TEXT(" magnification"), Weapon->GetMountedOptic()->Magnification, Case.Magnification);
			TestEqual(Name + TEXT(" aim speed"), Weapon->GetMountedOptic()->AimSpeedMultiplier, Case.AimSpeed);
			TestTrue(Name + TEXT(" comes off"), DetachOptic(Inventory, WeaponInventory, Index));
		};
		Check(TEXT("rifle"), OpticPrimary, 0, Case.bRifle);
		Check(TEXT("shotgun"), OpticPrimary, 1, Case.bShotgun);
		Check(TEXT("pistol"), OpticSecondary, 0, Case.bPistol);
	}

	// Straight from gun to gun the same limits apply, in both directions of an exchange.
	TestTrue(TEXT("4x on the rifle"), AttachOptic(Inventory, OpticPrimary, 0, TEXT("Scope4x")));
	TestTrue(TEXT("Red dot on the shotgun"), AttachOptic(Inventory, OpticPrimary, 1, TEXT("RedDotSight")));
	TestFalse(TEXT("4x does not go to the shotgun"), Inventory->TryMoveWeaponAttachment(OpticPrimary, 0, OpticSlot, OpticPrimary, 1, OpticSlot));
	TestFalse(TEXT("nor in exchange for the red dot"), Inventory->TryMoveWeaponAttachment(OpticPrimary, 1, OpticSlot, OpticPrimary, 0, OpticSlot));
	TestTrue(TEXT("Both stayed"), Scope.Rifle->GetMountedOptic() && Scope.Rifle->GetMountedOptic()->Magnification == 4.f &&
		Scope.Shotgun->GetMountedOptic() && Scope.Shotgun->GetMountedOptic()->Magnification == 1.f);
	TestTrue(TEXT("The red dot goes to the pistol"), Inventory->TryMoveWeaponAttachment(OpticPrimary, 1, OpticSlot, OpticSecondary, 0, OpticSlot));

	// Saved with the gun.
	Inventory->DropItemInventorySlot(OpticPrimary, 0);
	AItemPickUp* Dropped = nullptr;
	for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It)
	{
		if (It->HasDroppedItemState() && !It->IsHidden() && It->GetItemClass() && It->GetItemClass()->IsChildOf(AWeapon::StaticClass())) Dropped = *It;
	}
	if (!TestNotNull(TEXT("Rifle on the floor"), Dropped)) return false;
	TestEqual(TEXT("Rifle picked up"), Inventory->TryStorePickup(Dropped), EPickupResult::Stored);
	const AWeapon* Restored = GetOpticGun(Inventory, OpticPrimary, 0);
	TestTrue(TEXT("The scope comes back with the rifle"), Restored && Restored->GetMountedOptic() && Restored->GetMountedOptic()->Magnification == 4.f);
	return true;
}

WEAPON_OPTIC_TEST(FWeaponOpticAimTest, "OpticAim")
bool FWeaponOpticAimTest::RunTest(const FString& Parameters)
{
	using namespace WeaponOpticTests;
	// Things on the lens look exactly Magnification times larger: the picture covers the angle of the lens divided by it.
	for (const float Magnification : { 1.f, 2.f, 4.f, 8.f })
	{
		const float Tangent = FMath::Tan(FMath::DegreesToRadians(AWeaponOpticAttachmentItem::GetImageFOV(1.8f, 6.f, Magnification) * 0.5f));
		TestNearlyEqual(TEXT("Magnification"), 0.3f / Tangent, Magnification, 0.001f);
	}

	FOpticSettingsScope SettingsScope;
	SettingsScope.Settings->MouseSensitivity = SettingsScope.Settings->MouseYScale = SettingsScope.Settings->AdsSensitivityMultiplier = 1.f;
	SettingsScope.Settings->bAdsFovCompensation = true;
	SettingsScope.Settings->Scope2xSensitivityMultiplier = 0.9f;
	SettingsScope.Settings->Scope4xSensitivityMultiplier = 0.8f;
	SettingsScope.Settings->Scope8xSensitivityMultiplier = 0.5f;

	FOpticTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	UInventorySystemComponent* Inventory = Scope.Inventory;
	const FVector IronSight = [&] { Scope.Rifle->ZoomIn(); Scope.Tick(1.5f); return GetSightInCamera(Scope.Rifle, Scope.Player); }();
	TestTrue(TEXT("Iron sight is centred"), FMath::Abs(IronSight.Y) < 0.1 && FMath::Abs(IronSight.Z) < 0.1);
	const double IronLook = Scope.Player->GetLookInputScale().X;
	Scope.Rifle->ZoomOut();
	Scope.Tick(1.5f);

	const float ExpectedLook[] = { static_cast<float>(IronLook), 0.9f / 2.f, 0.8f / 4.f, 0.5f / 8.f };
	int32 Index = 0;
	for (const FOpticCase& Case : OpticCases)
	{
		const FString Name = Case.Name;
		StoreOptic(Scope.Player, Name);
		if (!TestTrue(Name + TEXT(" attached"), AttachOptic(Inventory, OpticPrimary, 0, Case.Name))) return false;
		const AWeaponOpticAttachmentItem* Optic = Scope.Rifle->GetMountedOptic();
		Scope.Tick(0.2f);
		TestFalse(Name + TEXT(": no picture at the hip"), Optic->IsShowingImage());
		TestNearlyEqual(Name + TEXT(": normal sensitivity at the hip"), Scope.Player->GetLookInputScale().X, 1.0, 0.01);

		Scope.Rifle->ZoomIn();
		Scope.Tick(0.1f);
		const float Raising = GetOpticAimAlpha(Scope.Player);
		// FInterpTo: the rest shrinks by (1 - speed * step) every frame.
		const float Expected = 1.f - FMath::Pow(1.f - 12.f * Case.AimSpeed * 0.02f, 5.f);
		TestNearlyEqual(Name + TEXT(": aim speed"), Raising, Expected, 0.03f);
		Scope.Tick(1.5f);
		const FVector Sight = GetSightInCamera(Scope.Rifle, Scope.Player);
		TestTrue(FString::Printf(TEXT("%s: the lens is on the centre of the screen (%s)"), *Name, *Sight.ToString()),
			FMath::Abs(Sight.Y) < 0.1 && FMath::Abs(Sight.Z) < 0.1 && FMath::Abs(Sight.X - Optic->EyeDistance) < 0.1);
		TestNearlyEqual(Name + TEXT(": look sensitivity"), Scope.Player->GetLookInputScale().X, static_cast<double>(ExpectedLook[Index]), 0.01);
		TestEqual(Name + TEXT(": picture"), Optic->IsShowingImage(), Case.Magnification > 1.f);
		const float ViewRatio = Scope.Player->GetPlayerCameraComponent()->GetZoomSensitivityRatio();
		if (Case.Magnification > 1.f)
		{
			TestNearlyEqual(Name + TEXT(": the view around the lens is not magnified"), ViewRatio, 1.f, 0.01f);
			const USceneCaptureComponent2D* Capture = Optic->GetImageCapture();
			TestTrue(Name + TEXT(": the picture looks where projectiles go"), Capture->GetComponentTransform().EqualsNoScale(Scope.Player->GetCameraComponent()->GetComponentTransform(), 0.01));
			TestTrue(Name + TEXT(": the gun is not in the picture"), Capture->HiddenActors.Contains(Scope.Rifle) && Capture->HiddenActors.Contains(Optic) && Capture->HiddenActors.Contains(Scope.Player));
			TestFalse(Name + TEXT(": no infrared light without night vision"), Capture->ViewLightingChannels.bViewChannel1);
		}
		else TestTrue(Name + TEXT(": normal zoom of the view"), ViewRatio < 0.7f);

		// Taking it off while aiming ends the aim.
		TestTrue(Name + TEXT(" comes off"), DetachOptic(Inventory, OpticPrimary, 0));
		TestFalse(Name + TEXT(": aim ended"), Scope.Rifle->IsAiming());
		TestFalse(Name + TEXT(": picture off"), Optic->IsShowingImage());
		Scope.Tick(1.5f);
		TestNearlyEqual(Name + TEXT(": view back to normal"), Scope.Player->GetPlayerCameraComponent()->GetZoomSensitivityRatio(), 1.f, 0.01f);
		++Index;
	}
	return true;
}

WEAPON_OPTIC_TEST(FWeaponOpticShotgunTest, "OpticShotgunInput")
bool FWeaponOpticShotgunTest::RunTest(const FString& Parameters)
{
	using namespace WeaponOpticTests;
	FOpticTestScope Scope;
	if (!TestTrue(TEXT("Three guns"), Scope.IsReady())) return false;
	const auto HasAction = [&Scope](const TCHAR* Name)
	{
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Scope.Input->GetActionEventBindings())
		{
			if (Binding->GetAction() && Binding->GetAction()->GetName() == Name && Binding->IsBoundToObject(Scope.Shotgun)) return true;
		}
		return false;
	};
	const auto CountActions = [&Scope]
	{
		int32 Count = 0;
		for (const TUniquePtr<FEnhancedInputActionEventBinding>& Binding : Scope.Input->GetActionEventBindings()) Count += Binding->IsBoundToObject(Scope.Shotgun);
		return Count;
	};
	Scope.Inventory->SelectQuickSlot(1);
	Scope.Tick(4.f);
	if (!TestTrue(TEXT("Shotgun in hand"), Scope.Inventory->GetHeldWeapon() == Scope.Shotgun)) return false;
	const int32 Before = CountActions();
	TestTrue(TEXT("Bound"), Before > 0);
	TestFalse(TEXT("The right mouse button does not aim"), HasAction(TEXT("IA_RightZoom")));
	StoreOptic(Scope.Player, TEXT("Scope2x"));
	TestTrue(TEXT("2x attached"), AttachOptic(Scope.Inventory, OpticPrimary, 1, TEXT("Scope2x")));
	TestTrue(TEXT("The right mouse button aims"), HasAction(TEXT("IA_RightZoom")));
	Scope.Shotgun->ZoomIn();
	Scope.Tick(1.5f);
	const FVector Sight = GetSightInCamera(Scope.Shotgun, Scope.Player);
	TestTrue(FString::Printf(TEXT("The lens is on the centre of the screen (%s)"), *Sight.ToString()), FMath::Abs(Sight.Y) < 0.1 && FMath::Abs(Sight.Z) < 0.1);
	TestTrue(TEXT("2x comes off"), DetachOptic(Scope.Inventory, OpticPrimary, 1));
	TestFalse(TEXT("Back to the alt fire"), HasAction(TEXT("IA_RightZoom")));
	TestEqual(TEXT("Same input as before"), CountActions(), Before);
	return true;
}

#undef WEAPON_OPTIC_TEST

namespace WeaponOpticTests
{
	ACharacterPlayer* GetOpticPlayer()
	{
		ULocalPlayer* LocalPlayer = GEngine && GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr;
		APlayerController* Controller = LocalPlayer ? LocalPlayer->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	}
	void OpticStep(TFunction<void()> Action, float Wait = 0.5f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}
	void OpticShot(const FString& Name, bool bShowUI = false)
	{
		OpticStep([Name, bShowUI]
		{
			FString Folder;
			if (FParse::Value(FCommandLine::Get(), TEXT("OpticShots="), Folder)) FScreenshotRequest::RequestScreenshot(Folder / Name + TEXT(".png"), bShowUI, false);
		}, 0.3f);
	}
	/** Logs the mean GPU time of the frames of one second. */
	void OpticGpuTime(const FString& Name)
	{
		const TSharedRef<TArray<double>> Times = MakeShared<TArray<double>>();
		const TSharedRef<double> End = MakeShared<double>(0.0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Name, Times, End]
		{
			if (*End == 0.0) *End = FPlatformTime::Seconds() + 1.0;
			Times->Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
			if (FPlatformTime::Seconds() < *End) return false;
			double Sum = 0.0;
			for (const double Time : *Times) Sum += Time;
			UE_LOG(LogTemp, Display, TEXT("Optic GPU time %s: %.2f ms (%d frames)"), *Name, Sum / Times->Num(), Times->Num());
			return true;
		}));
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FWeaponOpticLookTest, WeaponOpticTests::FOpticTestBase, "FPS.WeaponOpticRuntime.Aim",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FWeaponOpticLookTest::RunTest(const FString& Parameters)
{
	using namespace WeaponOpticTests;
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return GetOpticPlayer() != nullptr && GetOpticPlayer()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	OpticStep([this]
	{
		ACharacterPlayer* Player = GetOpticPlayer();
		float Yaw = 0.f;
		if (FParse::Value(FCommandLine::Get(), TEXT("OpticYaw="), Yaw)) Player->GetController()->SetControlRotation(FRotator(0.0, Yaw, 0.0));
		TestTrue(TEXT("Rifle"), StoreOpticGun(Player, TEXT("Rifle")));
		TestTrue(TEXT("Night vision"), StoreOptic(Player, TEXT("NightVision")));
		for (const FOpticCase& Case : OpticCases) TestTrue(Case.Name, StoreOptic(Player, Case.Name));
	}, 3.f);
	OpticShot(TEXT("0_hip"));
	OpticGpuTime(TEXT("at the hip"));
	for (const FOpticCase& Case : OpticCases)
	{
		const FString Name = Case.Name;
		OpticStep([this, Name]
		{
			ACharacterPlayer* Player = GetOpticPlayer();
			UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
			TestTrue(Name + TEXT(" attached"), AttachOptic(Inventory, OpticPrimary, 0, *Name));
			Inventory->GetHeldWeapon()->ZoomIn();
		}, 2.f);
		OpticStep([this, Name, bPicture = Case.Magnification > 1.f]
		{
			ACharacterPlayer* Player = GetOpticPlayer();
			const AWeapon* Rifle = Player->GetInventorySystemComponent()->GetHeldWeapon();
			TestTrue(Name + TEXT(": aiming"), Rifle->IsAiming() && GetOpticAimAlpha(Player) > 0.99f);
			TestEqual(Name + TEXT(": picture"), Rifle->GetMountedOptic()->IsShowingImage(), bPicture);
			if (bPicture) UE_LOG(LogTemp, Display, TEXT("Optic picture %s: %d px"), *Name, Rifle->GetMountedOptic()->GetImageCapture()->TextureTarget->SizeX);
		}, 0.1f);
		OpticShot(TEXT("1_") + Name);
		OpticGpuTime(Name);
	}
	OpticStep([this]
	{
		UInventorySystemComponent* Inventory = GetOpticPlayer()->GetInventorySystemComponent();
		const int32 Index = GetOpticSlots(Inventory, TEXT("ItemInventory")).IndexOfByPredicate([](const FInventorySlot& Entry) { return Cast<ANightVisionItem>(Entry.GetItem()) != nullptr; });
		if (Index != INDEX_NONE) TestTrue(TEXT("Night vision worn"), Inventory->TryEquipHeadgearFromItemInventory(Index));
		ANightVisionItem* NightVision = Cast<ANightVisionItem>(GetOpticSlots(Inventory, TEXT("HeadgearInventory"))[0].GetItem());
		if (TestNotNull(TEXT("Night vision"), NightVision)) TestTrue(TEXT("On"), NightVision->TogglePower());
		if (!Inventory->GetHeldWeapon()->IsAiming()) Inventory->GetHeldWeapon()->ZoomIn();
	}, 3.f);
	OpticStep([this]
	{
		const AWeaponOpticAttachmentItem* Optic = GetOpticPlayer()->GetInventorySystemComponent()->GetHeldWeapon()->GetMountedOptic();
		TestTrue(TEXT("Infrared light in the picture"), Optic->IsShowingImage() && Optic->GetImageCapture()->ViewLightingChannels.bViewChannel1);
	}, 0.1f);
	OpticShot(TEXT("2_NightVision_8x"));
	OpticStep([this]
	{
		UInventorySystemComponent* Inventory = GetOpticPlayer()->GetInventorySystemComponent();
		TestTrue(TEXT("4x attached"), AttachOptic(Inventory, OpticPrimary, 0, TEXT("Scope4x")));
		Inventory->GetHeldWeapon()->ZoomIn();
	}, 2.f);
	OpticShot(TEXT("2_NightVision_4x"));
	OpticStep([this]
	{
		UInventorySystemComponent* Inventory = GetOpticPlayer()->GetInventorySystemComponent();
		TestTrue(TEXT("8x attached again"), AttachOptic(Inventory, OpticPrimary, 0, TEXT("Scope8x")));
		Inventory->GetHeldWeapon()->ZoomIn();
	}, 2.f);
	OpticGpuTime(TEXT("Scope8x with night vision"));
	OpticStep([this]
	{
		UInventorySystemComponent* Inventory = GetOpticPlayer()->GetInventorySystemComponent();
		TestTrue(TEXT("2x attached"), AttachOptic(Inventory, OpticPrimary, 0, TEXT("Scope2x")));
		Inventory->GetHeldWeapon()->ZoomIn();
	}, 2.f);
	OpticShot(TEXT("3_NightVision_2x"));
	OpticStep([this]
	{
		ACharacterPlayer* Player = GetOpticPlayer();
		UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
		Inventory->GetHeldWeapon()->ZoomOut();
		for (const TCHAR* Gun : { TEXT("ShotGun"), TEXT("Pistol") }) TestTrue(Gun, StoreOpticGun(Player, Gun));
		TestTrue(TEXT("2x to the shotgun"), Inventory->TryMoveWeaponAttachment(OpticPrimary, 0, OpticSlot, OpticPrimary, 1, OpticSlot));
		TestTrue(TEXT("8x to the rifle"), AttachOptic(Inventory, OpticPrimary, 0, TEXT("Scope8x")));
		TestTrue(TEXT("Red dot to the pistol"), AttachOptic(Inventory, OpticSecondary, 0, TEXT("RedDotSight")));
		UPlayerUISubsystem* UI = CastChecked<APlayerController>(Player->GetController())->GetLocalPlayer()->GetSubsystem<UPlayerUISubsystem>();
		UI->OpenInventory();
		TestTrue(TEXT("Inventory open"), UI->IsInventoryOpen());
	}, 1.f);
	OpticShot(TEXT("4_inventory"), true);
	return true;
}

#endif
