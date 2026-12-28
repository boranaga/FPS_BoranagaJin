// FPS.NightVision.*: temporary world.
// FPS.NightVisionRuntime.*: needs a real viewport. Run with -game on a map that has a player:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_5 -game -ExecCmds="Automation RunTests FPS.NightVisionRuntime; Quit" [-NightVisionShots=<folder>]

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/Enemies/EnemyLightSourceSubsystem.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/LightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/NightVisionCameraModifier.h"
#include "Items/NightVisionItem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "SaveSystem/SaveDataTypes.h"
#include "Settings/FPSGameUserSettings.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"

namespace NightVisionTests
{
	const TCHAR* PlayerPath = TEXT("/Game/BORANAGA/Character/BP_PlayerCharacter.BP_PlayerCharacter_C");
	const TCHAR* NightVisionPath = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_NightVision.BP_PickUp_NightVision_C");
	const TCHAR* GasMaskPath = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_GasMask.BP_PickUp_GasMask_C");
	const TCHAR* BatteryPath = TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_Battery.BP_PickUp_Battery_C");

	// Game code logs errors in its normal flow, so only the checks decide.
	class FTestBase : public FAutomationTestBase
	{
	public:
		using FAutomationTestBase::FAutomationTestBase;
		virtual bool SuppressLogErrors() override { return true; }
		virtual bool SuppressLogWarnings() override { return true; }
	};

	bool Store(ACharacterPlayer* Player, const TCHAR* Path)
	{
		AItemPickUp* PickUp = Player->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(
			LoadClass<AItemPickUp>(nullptr, Path), Player->GetActorLocation(), FRotator::ZeroRotator, true);
		return PickUp && Player->GetInventorySystemComponent()->TryStorePickup(PickUp) == EPickupResult::Stored;
	}

	ANightVisionItem* Worn(const ACharacterPlayer* Player)
	{
		return Player ? Cast<ANightVisionItem>(Player->GetInventorySystemComponent()->GetEquippedHeadgear()) : nullptr;
	}

	UNightVisionCameraModifier* FindModifier(const APlayerController* Controller)
	{
		return Cast<UNightVisionCameraModifier>(Controller->PlayerCameraManager->FindCameraModifierByClass(UNightVisionCameraModifier::StaticClass()));
	}

	/** A possessed player who wears charged goggles that are off. */
	struct FScope
	{
		UWorld* World = nullptr;
		ACharacterPlayer* Player = nullptr;
		APlayerController* Controller = nullptr;
		UInventorySystemComponent* Inventory = nullptr;
		ANightVisionItem* Item = nullptr;

		FScope()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			World->GetWorldSettings()->NotifyBeginPlay();
			Player = SpawnPlayer();
			Controller = World->SpawnActor<APlayerController>();
			if (!Player || !Controller) return;
			Controller->SetAsLocalPlayerController();
			Controller->Possess(Player);
			Inventory = Player->GetInventorySystemComponent();
			Store(Player, NightVisionPath);
			Tick(1.f);
			Item = Worn(Player);
		}

		~FScope()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		ACharacterPlayer* SpawnPlayer() const
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<ACharacterPlayer>(LoadClass<ACharacterPlayer>(nullptr, PlayerPath), FTransform::Identity, Params);
		}

		void Tick(float Seconds) const
		{
			for (float Time = 0.f; Time < Seconds - 0.001f; Time += 0.05f)
			{
				++GFrameCounter;
				World->Tick(LEVELTICK_All, 0.05f);
			}
		}

		/** Everything that has to be off together. */
		bool IsAllOff() const
		{
			const UNightVisionCameraModifier* Modifier = FindModifier(Controller);
			return !Item->IsPoweredOn() && !Item->GetIlluminator()->GetVisibleFlag() && (!Modifier || !Modifier->IsOn());
		}

		bool IsAllOn() const
		{
			const UNightVisionCameraModifier* Modifier = FindModifier(Controller);
			return Item->IsPoweredOn() && Item->GetIlluminator()->IsVisible() && Modifier && Modifier->IsOn()
				&& Item->GetIlluminator()->GetAttachParent() == Player->GetCameraComponent();
		}
	};
}

#define NIGHT_VISION_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, NightVisionTests::FTestBase, "FPS.NightVision." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
#define NIGHT_VISION_SCOPE() NightVisionTests::FScope Scope; \
	if (!TestNotNull(TEXT("Goggles worn after the pickup"), Scope.Item)) return false; \
	ANightVisionItem* Item = Scope.Item

NIGHT_VISION_TEST(FNightVisionPowerTest, "PowerNeedsEquipAndBattery")
bool FNightVisionPowerTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	TestTrue(TEXT("Starts off"), Scope.IsAllOff());
	TestTrue(TEXT("Turns on"), Item->TogglePower());
	TestTrue(TEXT("Power, light and picture on"), Scope.IsAllOn());
	TestTrue(TEXT("Turns off"), Item->TogglePower());
	TestTrue(TEXT("Power, light and picture off"), Scope.IsAllOff());

	TestTrue(TEXT("Taken off"), Scope.Inventory->TryUnequipHeadgearToItemInventory());
	TestFalse(TEXT("Not in the bag"), Item->TogglePower());
	TestTrue(TEXT("Still off"), Scope.IsAllOff());
	TestTrue(TEXT("Put on"), Scope.Inventory->TryEquipHeadgearFromItemInventory(0));

	Item->ReplaceBatteryByCharge(1.f);
	TestTrue(TEXT("Low"), Item->IsRunningLow());
	Item->TogglePower();
	Scope.Tick(1.7f);
	TestTrue(TEXT("On until the last charge"), Item->IsPoweredOn());
	Scope.Tick(0.2f);
	TestTrue(TEXT("Depleted"), Item->IsDepleted());
	TestTrue(TEXT("Off when depleted"), Scope.IsAllOff());
	TestFalse(TEXT("Does not turn on without charge"), Item->TogglePower());
	TestTrue(TEXT("Still off without charge"), Scope.IsAllOff());
	return true;
}

NIGHT_VISION_TEST(FNightVisionExitTest, "PowerOffOnEveryExit")
bool FNightVisionExitTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	Item->TogglePower();
	TestTrue(TEXT("Taken off"), Scope.Inventory->TryUnequipHeadgearToItemInventory());
	TestTrue(TEXT("Off after taking it off"), Scope.IsAllOff());
	TestTrue(TEXT("Light back on the item"), Item->GetIlluminator()->GetAttachParent() == Item->GetRootComponent());

	Scope.Inventory->TryEquipHeadgearFromItemInventory(0);
	Item->TogglePower();
	TestTrue(TEXT("On again"), Scope.IsAllOn());
	ACharacterPlayer* Stranger = Scope.SpawnPlayer();
	Scope.Controller->Possess(Scope.Player); // Every spawned player takes the controller.
	Item->Unequip(Stranger);
	TestTrue(TEXT("Another character cannot turn it off"), Scope.IsAllOn());
	Item->OnItemStateRestored();
	TestTrue(TEXT("Off after a restore"), Scope.IsAllOff());

	Item->Equip(Scope.Player);
	Item->TogglePower();
	TestTrue(TEXT("On before the drop"), Scope.IsAllOn());
	TestTrue(TEXT("Dropped"), Scope.Inventory->TryDropEquippedHeadgear());
	TestTrue(TEXT("Off after the drop"), Scope.IsAllOff());

	NightVisionTests::Store(Scope.Player, NightVisionTests::NightVisionPath);
	Scope.Tick(1.f);
	Scope.Item = Item = NightVisionTests::Worn(Scope.Player);
	if (!TestNotNull(TEXT("Second goggles"), Item)) return false;
	Item->TogglePower();
	TestTrue(TEXT("On before death"), Scope.IsAllOn());
	Scope.Player->GetHealthComponent()->OnDeath.Broadcast();
	TestTrue(TEXT("Off after death"), Scope.IsAllOff());

	NightVisionTests::FScope Other;
	if (!TestNotNull(TEXT("Third goggles"), Other.Item)) return false;
	Other.Item->TogglePower();
	TestTrue(TEXT("On before it is destroyed"), Other.IsAllOn());
	Other.Item->Destroy();
	TestFalse(TEXT("Picture off after it is destroyed"), NightVisionTests::FindModifier(Other.Controller)->IsOn());
	return true;
}

NIGHT_VISION_TEST(FNightVisionSwapTest, "SwapWithGasMask")
bool FNightVisionSwapTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	if (!TestTrue(TEXT("Gas mask in the bag"), NightVisionTests::Store(Scope.Player, NightVisionTests::GasMaskPath))) return false;
	Scope.Tick(1.f);
	AHeadgearItem* Mask = Cast<AHeadgearItem>((*Scope.Inventory->GetInventoryConst(EInventoryName::Item))[0].GetItem());
	if (!TestNotNull(TEXT("Gas mask"), Mask)) return false;

	// A mask that cannot be attached.
	FNameProperty* Socket = FindFProperty<FNameProperty>(AHeadgearItem::StaticClass(), TEXT("AttachmentSocketName"));
	const FName Original = Socket->GetPropertyValue_InContainer(Mask);
	Socket->SetPropertyValue_InContainer(Mask, TEXT("NoSuchSocket"));
	Item->TogglePower();
	TestFalse(TEXT("Swap fails"), Scope.Inventory->TryEquipHeadgearFromItemInventory(0));
	TestTrue(TEXT("Goggles worn again"), Scope.Inventory->GetEquippedHeadgear() == Item && Item->IsEquipped());
	TestTrue(TEXT("But off"), Scope.IsAllOff());

	Socket->SetPropertyValue_InContainer(Mask, Original);
	Item->TogglePower();
	TestTrue(TEXT("On again"), Scope.IsAllOn());
	TestTrue(TEXT("Swap"), Scope.Inventory->TryEquipHeadgearFromItemInventory(0));
	TestTrue(TEXT("Mask worn"), Scope.Inventory->GetEquippedHeadgear() == Mask);
	TestTrue(TEXT("Goggles off"), Scope.IsAllOff());
	return true;
}

NIGHT_VISION_TEST(FNightVisionDrainTest, "BatteryDrain")
bool FNightVisionDrainTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	const float Full = Item->GetCurrentBatteryCharge();
	TestEqual(TEXT("Full"), Item->GetBatteryPercent(), 1.f);
	Scope.Tick(4.f);
	TestEqual(TEXT("No drain while off"), Item->GetCurrentBatteryCharge(), Full);
	// 8 x 0.5 s = 4 s = 2 intervals of 1.8 s, although no single use is that long.
	for (int32 Index = 0; Index < 8; ++Index)
	{
		Item->TogglePower();
		Scope.Tick(0.5f);
		Item->TogglePower();
		Scope.Tick(0.3f);
	}
	TestEqual(TEXT("Short uses add up"), Item->GetCurrentBatteryCharge(), Full - 2.f);

	int32 Changes = 0;
	Scope.Inventory->OnHeadgearSlotChanged.AddLambda([&Changes](const FInventorySlot&) { ++Changes; });
	UTexture2D* Normal = Item->GetInventoryImage();
	Item->ReplaceBatteryByCharge(21.f);
	Changes = 0;
	Item->TogglePower();
	Scope.Tick(1.9f);
	TestTrue(TEXT("Low at 20%"), Item->IsRunningLow());
	TestEqual(TEXT("The slot is told once"), Changes, 1);
	UTexture2D* Low = Item->GetInventoryImage();
	Item->ReplaceBatteryByCharge(1.f);
	Scope.Tick(2.f);
	UTexture2D* Empty = Item->GetInventoryImage();
	TestTrue(TEXT("Three different icons"), Normal && Low && Empty && Normal != Low && Low != Empty && Normal != Empty);
	return true;
}

NIGHT_VISION_TEST(FNightVisionReplaceTest, "BatteryReplacement")
bool FNightVisionReplaceTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	for (int32 Index = 0; Index < 2; ++Index) NightVisionTests::Store(Scope.Player, NightVisionTests::BatteryPath);
	Scope.Tick(1.f);
	if (!TestTrue(TEXT("Batteries"), Scope.Inventory->HasFlashlightBattery())) return false;
	auto Replace = [&Scope](const TCHAR* Name, int32 Slot) { Scope.Player->OnInventoryBatteryReplaceRequestedDelegate.Broadcast(Name, Slot); };

	Item->ReplaceBatteryByCharge(50.f);
	Replace(TEXT("HeadgearInventory"), 0);
	TestEqual(TEXT("Refused while half full"), Item->GetCurrentBatteryCharge(), 50.f);

	Item->ReplaceBatteryByCharge(5.f);
	Item->TogglePower();
	Replace(TEXT("HeadgearInventory"), 0);
	TestFalse(TEXT("Replaced on the head"), Item->NeedsBatteryReplacement());
	TestTrue(TEXT("Stays on"), Scope.IsAllOn());
	TestTrue(TEXT("One battery left"), Scope.Inventory->HasFlashlightBattery());

	TestTrue(TEXT("Taken off"), Scope.Inventory->TryUnequipHeadgearToItemInventory());
	const int32 Slot = Scope.Inventory->GetInventoryConst(EInventoryName::Item)->IndexOfByPredicate([Item](const FInventorySlot& Entry) { return Entry.GetItem() == Item; });
	Item->ReplaceBatteryByCharge(5.f);
	Replace(TEXT("ItemInventory"), Slot);
	TestFalse(TEXT("Replaced in the bag"), Item->NeedsBatteryReplacement());
	TestFalse(TEXT("No battery left"), Scope.Inventory->HasFlashlightBattery());
	Item->ReplaceBatteryByCharge(5.f);
	Replace(TEXT("ItemInventory"), Slot);
	TestEqual(TEXT("Nothing without a battery"), Item->GetCurrentBatteryCharge(), 5.f);
	return true;
}

NIGHT_VISION_TEST(FNightVisionSaveTest, "BatterySurvivesSave")
bool FNightVisionSaveTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	Item->ReplaceBatteryByCharge(37.f);
	Item->TogglePower();
	FPlayerSaveData Data;
	Scope.Player->WritePlayerSaveData(Data);
	ACharacterPlayer* Loaded = Scope.SpawnPlayer();
	Loaded->LoadPlayerSaveData(Data);
	Scope.Tick(1.f);
	const ANightVisionItem* Copy = NightVisionTests::Worn(Loaded);
	if (!TestTrue(TEXT("Worn after loading"), Copy && Copy != Item && Copy->IsEquipped())) return false;
	TestEqual(TEXT("Charge"), Copy->GetCurrentBatteryCharge(), 37.f);
	TestFalse(TEXT("Off after loading"), Copy->IsPoweredOn());

	TestTrue(TEXT("Dropped"), Scope.Inventory->TryDropEquippedHeadgear());
	AItemPickUp* Dropped = nullptr;
	for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It) if (It->IsActiveInPool() && It->HasDroppedItemState()) Dropped = *It;
	if (!TestNotNull(TEXT("Dropped pickup"), Dropped)) return false;
	TestTrue(TEXT("Picked up again"), Scope.Inventory->TryStorePickup(Dropped) == EPickupResult::Stored);
	Scope.Tick(1.f);
	const ANightVisionItem* Again = NightVisionTests::Worn(Scope.Player);
	TestTrue(TEXT("Charge survives the drop"), Again && FMath::IsNearlyEqual(Again->GetCurrentBatteryCharge(), 37.f));
	return true;
}

NIGHT_VISION_TEST(FNightVisionEnemyTest, "NotSeenByEnemies")
bool FNightVisionEnemyTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	const UEnemyLightSourceSubsystem* Lights = Scope.World->GetSubsystem<UEnemyLightSourceSubsystem>();
	if (!TestNotNull(TEXT("Subsystem"), Lights)) return false;
	TArray<FEnemyRegisteredSpotLight> Before, After;
	Lights->GetActivePlayerSpotLights(Before);
	Item->TogglePower();
	Scope.Tick(0.5f);
	Lights->GetActivePlayerSpotLights(After);
	TestTrue(TEXT("On"), Scope.IsAllOn());
	TestEqual(TEXT("No new light for the enemies"), After.Num(), Before.Num());
	TestTrue(TEXT("Only in the infrared view channel"), !Item->GetIlluminator()->ViewLightingChannels.bViewChannel0 && Item->GetIlluminator()->ViewLightingChannels.bViewChannel1);
	return true;
}

NIGHT_VISION_TEST(FNightVisionFlashTest, "FlashBlindScale")
bool FNightVisionFlashTest::RunTest(const FString& Parameters)
{
	NIGHT_VISION_SCOPE();
	APlayerCameraManager* Camera = Scope.Controller->PlayerCameraManager;
	Scope.Player->ApplyFlashBlind(1.f, 4.f, false);
	const float Normal = Camera->FadeTime;
	TestTrue(TEXT("Blinded"), Normal > 0.f);
	Camera->StopCameraFade();
	Item->TogglePower();
	Scope.Player->ApplyFlashBlind(1.f, 4.f, false);
	TestEqual(TEXT("1.5 times while on"), Camera->FadeTime, Normal * 1.5f, 0.001f);
	Camera->StopCameraFade();
	Item->TogglePower();
	Scope.Player->ApplyFlashBlind(1.f, 4.f, false);
	TestEqual(TEXT("Normal while off"), Camera->FadeTime, Normal, 0.001f);
	return true;
}

NIGHT_VISION_TEST(FNightVisionShapeTest, "ShapeOption")
bool FNightVisionShapeTest::RunTest(const FString& Parameters)
{
	using EShape = ENightVisionViewShape;
	FNightVisionViewSettings View;
	TestTrue(TEXT("Item default"), View.ResolveShape(EShape::ItemDefault) == EShape::Panoramic);
	View.DefaultShape = EShape::Quad;
	TestTrue(TEXT("Blueprint default"), View.ResolveShape(EShape::ItemDefault) == EShape::Quad);
	TestTrue(TEXT("The player's choice wins"), View.ResolveShape(EShape::Binocular) == EShape::Binocular);
	View.DefaultShape = EShape::Custom;
	TestTrue(TEXT("Custom without a mask"), View.ResolveShape(EShape::ItemDefault) == EShape::Panoramic);

	NIGHT_VISION_SCOPE();
	TestNotNull(TEXT("Material in the Blueprint"), Item->GetViewSettings().Material.Get());
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!TestNotNull(TEXT("Settings"), Settings)) return false;
	TGuardValue<ENightVisionViewShape> ShapeGuard(Settings->NightVisionViewShape, EShape::ItemDefault);
	TGuardValue<bool> FlashGuard(Settings->bReduceFlashes, true);
	Item->ReplaceBatteryByCharge(50.f);
	Item->TogglePower();
	UNightVisionCameraModifier* Modifier = NightVisionTests::FindModifier(Scope.Controller);
	auto Update = [Modifier] { FPostProcessSettings Post; float Weight = 0.f; Modifier->ModifyPostProcess(0.02f, Weight, Post); };
	Update();
	TestTrue(TEXT("Draws the default of the item"), Modifier->GetCurrentShape() == Item->GetViewSettings().DefaultShape);
	Settings->NightVisionViewShape = EShape::Goggles;
	Update();
	TestTrue(TEXT("Changes while it is on"), Modifier->GetCurrentShape() == EShape::Goggles);

	TestEqual(TEXT("Full signal"), Modifier->GetSignal(), 1.f);
	Item->ReplaceBatteryByCharge(10.f);
	Update();
	TestEqual(TEXT("Steady dim picture instead of flicker"), Modifier->GetSignal(), Item->GetViewSettings().ReducedFlashBrightness);
	Settings->bReduceFlashes = false;
	int32 Dips = 0;
	float Last = 1.f;
	for (float Time = 0.f; Time < 60.f; Time += 0.02f)
	{
		Update();
		if (Modifier->GetSignal() < Last) ++Dips;
		Last = Modifier->GetSignal();
	}
	TestTrue(FString::Printf(TEXT("Short dips every 4 to 8 s (%d in 60 s)"), Dips), Dips >= 6 && Dips <= 15);
	return true;
}

// ---------------------------------------------------------------------------------------------------------------------

namespace NightVisionTests
{
	APlayerController* Controller()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
			if (Context.WorldType == EWorldType::Game && Context.GameViewport && Context.World()) return Context.World()->GetFirstPlayerController();
		return nullptr;
	}

	ACharacterPlayer* Player() { return Controller() ? Cast<ACharacterPlayer>(Controller()->GetPawn()) : nullptr; }

	void Shot(const FString& Name)
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("NightVisionShots="), Folder)) FScreenshotRequest::RequestScreenshot(Folder / Name, true, false);
	}

	void Step(TFunction<void()> Action, float Wait = 0.3f)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	}

	void PressB(bool bDown)
	{
		Controller()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
	}

	/** What a security camera at the player's eyes sees: mean of all pixels, 0 to 255. */
	double CaptureBrightness()
	{
		UWorld* World = Player()->GetWorld();
		UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>();
		Target->InitCustomFormat(256, 144, PF_B8G8R8A8, false);
		const UCameraComponent* Eyes = Player()->GetCameraComponent();
		ASceneCapture2D* Camera = World->SpawnActor<ASceneCapture2D>(Eyes->GetComponentLocation(), Eyes->GetComponentRotation());
		USceneCaptureComponent2D* Capture = Camera->GetCaptureComponent2D();
		Capture->TextureTarget = Target;
		Capture->CaptureSource = SCS_FinalColorLDR;
		Capture->bCaptureEveryFrame = Capture->bCaptureOnMovement = false;
		Capture->bAlwaysPersistRenderingState = true;
		Capture->HideActorComponents(Player());
		Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Capture->PostProcessSettings.AutoExposureMethod = AEM_Manual;
		Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
		Capture->PostProcessSettings.AutoExposureBias = 2.f;
		for (int32 Index = 0; Index < 4; ++Index) Capture->CaptureScene();
		TArray<FColor> Pixels;
		Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels);
		Camera->Destroy();
		double Sum = 0.0;
		for (const FColor& Pixel : Pixels) Sum += Pixel.R + Pixel.G + Pixel.B;
		return Pixels.IsEmpty() ? -1.0 : Sum / (3.0 * Pixels.Num());
	}
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FNightVisionLookTest, NightVisionTests::FTestBase, "FPS.NightVisionRuntime.Look",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FNightVisionLookTest::RunTest(const FString& Parameters)
{
	using namespace NightVisionTests;
	const TSharedRef<TArray<TWeakObjectPtr<ULightComponent>>> Lights = MakeShared<TArray<TWeakObjectPtr<ULightComponent>>>();

	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([] { return Player() != nullptr && Player()->HasActorBegunPlay(); },
		[this] { AddError(TEXT("Run on a map with a player.")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(2.f));
	Step([this] { TestTrue(TEXT("Stored"), Store(Player(), NightVisionPath)); }, 1.f);
	Step([] { Shot(TEXT("01_lit_off.png")); });
	Step([] { PressB(true); }, 0.1f);
	Step([this] { PressB(false); TestTrue(TEXT("B turns it on"), Worn(Player()) && Worn(Player())->IsPoweredOn()); }, 1.5f);
	Step([] { Shot(TEXT("02_lit_on.png")); });
	Step([this]
	{
		TestTrue(TEXT("Rifle stored"), Store(Player(), TEXT("/Game/BORANAGA/Weapons/PickUp/BP_PickUp_Rifle.BP_PickUp_Rifle_C")));
		Controller()->SetControlRotation(Controller()->GetControlRotation() + FRotator(0, 180, 0));
	}, 3.f);
	Step([] { Shot(TEXT("02_lit_on_turned.png")); });
	Step([] { PressB(true); }, 0.1f);
	Step([this] { PressB(false); TestTrue(TEXT("B turns it off"), Worn(Player()) && !Worn(Player())->IsPoweredOn()); });
	Step([Lights]
	{
		// Total darkness.
		for (TObjectIterator<ULightComponent> It; It; ++It)
		{
			if (It->GetWorld() != Player()->GetWorld() || !It->IsVisible() || It->GetOwner()->IsA<ANightVisionItem>()) continue;
			Lights->Add(*It);
			It->SetVisibility(false);
		}
	}, 3.f);
	Step([] { Shot(TEXT("03_dark_off.png")); });
	Step([this]
	{
		TestTrue(TEXT("On in the dark"), Worn(Player()) && Worn(Player())->TogglePower());
	}, 2.f);
	Step([] { Shot(TEXT("03_dark_on_turned.png")); });
	Step([] { Controller()->SetControlRotation(Controller()->GetControlRotation() + FRotator(0, 180, 0)); }, 1.5f);
	const TPair<ENightVisionViewShape, const TCHAR*> Shapes[] = {
		{ ENightVisionViewShape::Panoramic, TEXT("04_dark_panoramic.png") }, { ENightVisionViewShape::FullScreen, TEXT("05_dark_full.png") },
		{ ENightVisionViewShape::Monocular, TEXT("06_dark_monocular.png") }, { ENightVisionViewShape::Binocular, TEXT("07_dark_binocular.png") },
		{ ENightVisionViewShape::Quad, TEXT("08_dark_quad.png") }, { ENightVisionViewShape::Goggles, TEXT("09_dark_goggles.png") } };
	for (const TPair<ENightVisionViewShape, const TCHAR*>& Shape : Shapes)
	{
		Step([Shape] { UFPSGameUserSettings::Get()->NightVisionViewShape = Shape.Key; });
		Step([this, Shape]
		{
			TestTrue(Shape.Value, FindModifier(Controller())->GetCurrentShape() == Shape.Key);
			Shot(Shape.Value);
		});
	}
	Step([this]
	{
		UFPSGameUserSettings::Get()->NightVisionViewShape = ENightVisionViewShape::ItemDefault;
		// Control: the same light in the normal channel has to show up, or the measurement is worth nothing.
		USpotLightComponent* Light = const_cast<USpotLightComponent*>(Worn(Player())->GetIlluminator());
		// All three in one frame from the same place, so that only the light differs.
		Light->SetVisibility(false);
		Light->GetWorld()->SendAllEndOfFrameUpdates();
		const double Dark = CaptureBrightness();
		Light->SetVisibility(true);
		Light->GetWorld()->SendAllEndOfFrameUpdates();
		const double On = CaptureBrightness();
		Light->ViewLightingChannels.bViewChannel0 = true;
		Light->MarkRenderStateDirty();
		Light->GetWorld()->SendAllEndOfFrameUpdates();
		const double Control = CaptureBrightness();
		Light->ViewLightingChannels.bViewChannel0 = false;
		Light->MarkRenderStateDirty();
		AddInfo(FString::Printf(TEXT("Scene capture brightness: off %.3f, on %.3f, control %.3f"), Dark, On, Control));
		UE_LOG(LogTemp, Display, TEXT("NightVision scene capture brightness: off %.3f, on %.3f, control %.3f"), Dark, On, Control);
		TestTrue(TEXT("Security cameras do not see the infrared light"), FMath::Abs(On - Dark) < 0.5);
		TestTrue(TEXT("Control is visible"), Control > Dark + 2.0);
	});
	// Looking down: arms, body and a floor right in front of the eyes.
	Step([] { Controller()->SetControlRotation(Controller()->GetControlRotation() + FRotator(-50, 0, 0)); }, 1.5f);
	Step([] { Shot(TEXT("10_dark_down.png")); });
	Step([Lights]
	{
		Controller()->SetControlRotation(FRotator(0, Controller()->GetControlRotation().Yaw, 0));
		for (const TWeakObjectPtr<ULightComponent>& Light : *Lights) if (Light.IsValid()) Light->SetVisibility(true);
	}, 0.f);
	return true;
}

#endif
