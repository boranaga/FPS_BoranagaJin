#include "Items/NightVisionItem.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/HealthComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/SpotLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Items/NightVisionCameraModifier.h"
#include "SoundSystem/GameAudioSubsystem.h"
#include "SoundSystem/SoundID.h"
#include "TimerManager.h"

ANightVisionItem::ANightVisionItem()
{
	ItemName = EItemName::ItemName_NightVision;
	ItemID = TEXT("NightVision");
	Rarity = EItemRarity::Uncommon;

	IlluminatorLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("IlluminatorLight"));
	IlluminatorLight->SetupAttachment(SceneRoot.Get());
	IlluminatorLight->SetVisibility(false);
	IlluminatorLight->SetInnerConeAngle(40.f);
	IlluminatorLight->SetOuterConeAngle(60.f);
	IlluminatorLight->SetAttenuationRadius(2500.f);
	// Without the inverse square the arms right in front of the camera do not burn out. The intensity has no unit then.
	IlluminatorLight->SetUseInverseSquaredFalloff(false);
	IlluminatorLight->SetLightFalloffExponent(2.f);
	IlluminatorLight->SetIntensity(1.f);
	IlluminatorLight->SetSpecularScale(0.2f);
	// At the camera every visible surface is lit, so no shadow is needed. Nothing may carry the light through a wall.
	IlluminatorLight->SetCastShadows(false);
	IlluminatorLight->SetAffectGlobalIllumination(false);
	IlluminatorLight->SetAffectReflection(false);
	IlluminatorLight->SetVolumetricScatteringIntensity(0.f);
	IlluminatorLight->ViewLightingChannels.bViewChannel0 = false;
	IlluminatorLight->ViewLightingChannels.bViewChannel1 = true;
}

void ANightVisionItem::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	// The constructor does not know the maximum of the Blueprint. A saved charge is restored later.
	CurrentBatteryCharge = MaxBatteryCharge;
}

void ANightVisionItem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TurnOff(true);
	Super::EndPlay(EndPlayReason);
}

void ANightVisionItem::Unequip(ACharacterPlayer* TargetCharacter)
{
	Super::Unequip(TargetCharacter);
	// Super ignores a call from another character.
	if (!IsEquipped()) TurnOff(true);
}

void ANightVisionItem::OnActivateFromPool()
{
	TurnOff(true);
	Super::OnActivateFromPool();
	// Dropped pickups and inventory saves restore their own charge after activation.
	CurrentBatteryCharge = MaxBatteryCharge;
	BatteryDrainTimeLeft = 0.f;
}

void ANightVisionItem::OnDeactivateToPool()
{
	TurnOff(true); // Before Super clears Character.
	Super::OnDeactivateToPool();
}

void ANightVisionItem::OnItemStateRestored()
{
	TurnOff(true);
	Super::OnItemStateRestored();
	CurrentBatteryCharge = FMath::IsFinite(CurrentBatteryCharge) ? FMath::Clamp(CurrentBatteryCharge, 0.f, MaxBatteryCharge) : 0.f;
}

bool ANightVisionItem::TogglePower()
{
	if (bIsPoweredOn)
	{
		TurnOff(false);
		return true;
	}
	return TurnOn();
}

bool ANightVisionItem::TurnOn()
{
	if (bIsPoweredOn) return true;
	if (!IsEquipped() || Character->IsDead()) return false;
	if (IsDepleted())
	{
		PlayItemSound(ESoundID::NightVision_Empty);
		return false;
	}
	bIsPoweredOn = true;

	IlluminatorLight->AttachToComponent(Character->GetCameraComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	IlluminatorLight->SetVisibility(true);

	const APlayerController* PlayerController = Cast<APlayerController>(Character->GetController());
	if (APlayerCameraManager* Camera = PlayerController ? PlayerController->PlayerCameraManager.Get() : nullptr)
	{
		UCameraModifier* Modifier = Camera->FindCameraModifierByClass(UNightVisionCameraModifier::StaticClass());
		if (!Modifier) Modifier = Camera->AddNewCameraModifier(UNightVisionCameraModifier::StaticClass());
		CameraModifier = Cast<UNightVisionCameraModifier>(Modifier);
		if (CameraModifier.IsValid())
		{
			CameraModifier->TurnOn(ViewSettings);
			CameraModifier->SetLowBattery(IsRunningLow());
		}
	}

	BoundHealth = Character->GetHealthComponent();
	if (BoundHealth.IsValid()) BoundHealth->OnDeath.AddUObject(this, &ANightVisionItem::HandleOwnerDeath);

	if (BatteryDrainAmount > 0.f && BatteryDrainInterval > 0.f)
	{
		// Goes on from the last time, so switching it off and on again does not save charge.
		GetWorldTimerManager().SetTimer(BatteryDrainTimerHandle, this, &ANightVisionItem::DrainBattery, BatteryDrainInterval, true,
			BatteryDrainTimeLeft > 0.f ? FMath::Min(BatteryDrainTimeLeft, BatteryDrainInterval) : -1.f);
		BatteryDrainTimeLeft = 0.f;
	}
	PlayItemSound(ESoundID::NightVision_On);
	return true;
}

void ANightVisionItem::TurnOff(bool bImmediate)
{
	// Also ends a picture that is still fading out after a normal switch-off.
	if (CameraModifier.IsValid()) CameraModifier->DisableModifier(bImmediate);
	if (bImmediate) CameraModifier.Reset();
	if (!bIsPoweredOn) return;
	bIsPoweredOn = false;

	IlluminatorLight->SetVisibility(false);
	IlluminatorLight->AttachToComponent(SceneRoot.Get(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	if (BoundHealth.IsValid()) BoundHealth->OnDeath.RemoveAll(this);
	BoundHealth.Reset();

	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		if (Timers.IsTimerActive(BatteryDrainTimerHandle)) BatteryDrainTimeLeft = FMath::Max(Timers.GetTimerRemaining(BatteryDrainTimerHandle), 0.f);
		Timers.ClearTimer(BatteryDrainTimerHandle);
	}
	if (!bImmediate) PlayItemSound(ESoundID::NightVision_Off);
}

void ANightVisionItem::DrainBattery()
{
	const bool bWasLow = IsRunningLow();
	CurrentBatteryCharge = FMath::Max(0.f, CurrentBatteryCharge - BatteryDrainAmount);
	if (IsDepleted())
	{
		CurrentBatteryCharge = 0.f;
		TurnOff(false);
		BatteryDrainTimeLeft = 0.f;
		NotifyBatteryStateChanged();
	}
	else if (IsRunningLow() != bWasLow)
	{
		NotifyBatteryStateChanged();
	}
}

float ANightVisionItem::GetBatteryPercent() const
{
	return MaxBatteryCharge > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(CurrentBatteryCharge / MaxBatteryCharge, 0.f, 1.f) : 0.f;
}

bool ANightVisionItem::ReplaceBatteryByCharge(float NewBatteryCharge)
{
	if (!FMath::IsFinite(NewBatteryCharge) || NewBatteryCharge <= 0.f) return false;
	CurrentBatteryCharge = FMath::Min(NewBatteryCharge, MaxBatteryCharge);
	NotifyBatteryStateChanged();
	return true;
}

void ANightVisionItem::NotifyBatteryStateChanged()
{
	if (bIsPoweredOn && CameraModifier.IsValid()) CameraModifier->SetLowBattery(IsRunningLow());
	UInventorySystemComponent* Inventory = IsValid(Character) ? Character->GetInventorySystemComponent() : nullptr;
	if (IsValid(Inventory)) Inventory->NotifyItemDepletionChanged(this);
}

void ANightVisionItem::PlayItemSound(ESoundID SoundID) const
{
	const UGameInstance* GameInstance = GetGameInstance();
	if (UGameAudioSubsystem* Audio = GameInstance ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr) Audio->TryPlaySound2D(SoundID);
}
