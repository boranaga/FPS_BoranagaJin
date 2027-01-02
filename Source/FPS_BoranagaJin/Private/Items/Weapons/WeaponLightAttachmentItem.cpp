#include "Items/Weapons/WeaponLightAttachmentItem.h"
#include "Characters/Enemies/EnemyLightSourceSubsystem.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Weapons/Weapon.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

AWeaponLightAttachmentItem::AWeaponLightAttachmentItem()
{
    SlotType = EWeaponAttachmentSlot::Light;
    ItemID = TEXT("WeaponLight");

    WeaponSpotLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("WeaponSpotLight"));
    WeaponSpotLight->SetupAttachment(AttachmentMesh);
    WeaponSpotLight->SetMobility(EComponentMobility::Movable);
    WeaponSpotLight->SetIntensity(5000.f);
    WeaponSpotLight->SetAttenuationRadius(2000.f);
    WeaponSpotLight->SetInnerConeAngle(12.f);
    WeaponSpotLight->SetOuterConeAngle(30.f);
    WeaponSpotLight->SetVisibility(false);
}

void AWeaponLightAttachmentItem::PostInitializeComponents()
{
    Super::PostInitializeComponents();
    // The constructor does not know the maximum of the Blueprint. A saved charge is restored later.
    CurrentBatteryCharge = MaxBatteryCharge;
}

void AWeaponLightAttachmentItem::OnActivateFromPool()
{
    Super::OnActivateFromPool();
    // Dropped pickups and saves restore their own charge after activation.
    CurrentBatteryCharge = MaxBatteryCharge;
    BatteryDrainTimeLeft = 0.f;
}

void AWeaponLightAttachmentItem::OnItemStateRestored()
{
    Super::OnItemStateRestored();
    CurrentBatteryCharge = FMath::IsFinite(CurrentBatteryCharge) ? FMath::Clamp(CurrentBatteryCharge, 0.f, MaxBatteryCharge) : 0.f;
    OnMountPresentationChanged();
}

void AWeaponLightAttachmentItem::ToggleLight()
{
    bLightOn = !bLightOn;
    OnMountPresentationChanged();
}

void AWeaponLightAttachmentItem::SetCarrier(USceneComponent* NewCarrier)
{
    if (CarrierComponent.Get() == NewCarrier) return;
    if (!CarrierComponent.IsValid()) LightOnWeapon = WeaponSpotLight->GetRelativeTransform();
    CarrierComponent = NewCarrier;
    if (NewCarrier)
    {
        WeaponSpotLight->AttachToComponent(NewCarrier, FAttachmentTransformRules::KeepWorldTransform);
        // A little above the camera, so the hands do not cover the light.
        WeaponSpotLight->SetRelativeLocationAndRotation(FVector(10.0, 0.0, 8.0), FRotator::ZeroRotator);
    }
    else
    {
        WeaponSpotLight->AttachToComponent(AttachmentMesh, FAttachmentTransformRules::KeepRelativeTransform);
        WeaponSpotLight->SetRelativeTransform(LightOnWeapon);
    }
    OnMountPresentationChanged();
}

void AWeaponLightAttachmentItem::OnMountPresentationChanged()
{
    AWeapon* Weapon = GetMountedWeapon();
    AActor* Carrier = nullptr;
    if (IsValid(Weapon) && !Weapon->IsHidden() && IsValid(Weapon->GetWeaponMesh()) && Weapon->GetWeaponMesh()->IsVisible())
    {
        Carrier = Weapon->GetAttachParentActor();
    }
    // Taken off the weapon it goes out, also while it is carried.
    if (const USceneComponent* CarriedBy = CarrierComponent.Get(); CarriedBy && IsValid(Weapon)) Carrier = CarriedBy->GetOwner();

    bLightOn = bLightOn && IsValid(Carrier) && !IsDepleted();
    RefreshBatteryTimers();
    WeaponSpotLight->SetVisibility(bLightOn && FlickerStepsLeft % 2 == 0);

    UWorld* World = GetWorld();
    UEnemyLightSourceSubsystem* Registry = World ? World->GetSubsystem<UEnemyLightSourceSubsystem>() : nullptr;
    if (!Registry) return;

    if (bLightOn)
    {
        Registry->RegisterPlayerSpotLight(WeaponSpotLight, this, Carrier);
    }
    else
    {
        Registry->UnregisterPlayerSpotLight(WeaponSpotLight);
    }
}

void AWeaponLightAttachmentItem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bLightOn = false;
    OnMountPresentationChanged();
    Super::EndPlay(EndPlayReason);
}

#pragma region Battery
float AWeaponLightAttachmentItem::GetBatteryPercent() const
{
    return MaxBatteryCharge > UE_KINDA_SMALL_NUMBER ? FMath::Clamp(CurrentBatteryCharge / MaxBatteryCharge, 0.f, 1.f) : 0.f;
}

bool AWeaponLightAttachmentItem::ReplaceBatteryByCharge(float NewBatteryCharge)
{
    if (!FMath::IsFinite(NewBatteryCharge) || NewBatteryCharge <= 0.f) return false;
    CurrentBatteryCharge = FMath::Min(NewBatteryCharge, MaxBatteryCharge);
    OnMountPresentationChanged();
    NotifyBatteryStateChanged();
    return true;
}

void AWeaponLightAttachmentItem::RefreshBatteryTimers()
{
    UWorld* World = GetWorld();
    if (!World) return;
    FTimerManager& Timers = World->GetTimerManager();

    if (!bLightOn)
    {
        // Remembered, so switching it off and on again does not save charge.
        if (Timers.IsTimerActive(BatteryDrainTimerHandle)) BatteryDrainTimeLeft = FMath::Max(Timers.GetTimerRemaining(BatteryDrainTimerHandle), 0.f);
        Timers.ClearTimer(BatteryDrainTimerHandle);
    }
    else if (!Timers.IsTimerActive(BatteryDrainTimerHandle) && BatteryDrainAmount > 0.f && BatteryDrainInterval > 0.f)
    {
        Timers.SetTimer(BatteryDrainTimerHandle, this, &AWeaponLightAttachmentItem::DrainBattery, BatteryDrainInterval, true,
            BatteryDrainTimeLeft > 0.f ? FMath::Min(BatteryDrainTimeLeft, BatteryDrainInterval) : -1.f);
        BatteryDrainTimeLeft = 0.f;
    }

    if (!bLightOn || !IsRunningLow())
    {
        FlickerStepsLeft = 0;
        Timers.ClearTimer(FlickerTimerHandle);
    }
    else if (!Timers.TimerExists(FlickerTimerHandle))
    {
        ScheduleFlicker(LowBatteryFlickerPause);
    }
}

void AWeaponLightAttachmentItem::DrainBattery()
{
    const bool bWasLow = IsRunningLow();
    CurrentBatteryCharge = FMath::Max(0.f, CurrentBatteryCharge - BatteryDrainAmount);
    if (!IsDepleted() && IsRunningLow() == bWasLow) return;

    OnMountPresentationChanged(); // Goes out when empty, starts to flicker when low.
    if (IsDepleted()) BatteryDrainTimeLeft = 0.f;
    NotifyBatteryStateChanged();
}

void AWeaponLightAttachmentItem::UpdateFlicker()
{
    if (FlickerStepsLeft <= 0)
    {
        const int32 MinBlinks = FMath::Max(1, LowBatteryBlinks.X);
        FlickerStepsLeft = 2 * FMath::RandRange(MinBlinks, FMath::Max(MinBlinks, LowBatteryBlinks.Y));
    }
    // From an even number: dark, lit, dark ... and always lit at the end.
    --FlickerStepsLeft;
    WeaponSpotLight->SetVisibility(bLightOn && FlickerStepsLeft % 2 == 0);
    ScheduleFlicker(FlickerStepsLeft > 0 ? LowBatteryBlinkTime : LowBatteryFlickerPause);
}

void AWeaponLightAttachmentItem::ScheduleFlicker(const FVector2D& Delay)
{
    const float MinDelay = FMath::Max(0.01f, static_cast<float>(Delay.X));
    GetWorldTimerManager().SetTimer(FlickerTimerHandle, this, &AWeaponLightAttachmentItem::UpdateFlicker,
        FMath::FRandRange(MinDelay, FMath::Max(MinDelay, static_cast<float>(Delay.Y))), false);
}

void AWeaponLightAttachmentItem::NotifyBatteryStateChanged() const
{
    UInventorySystemComponent* Inventory = IsValid(Character) ? Character->GetInventorySystemComponent() : nullptr;
    if (IsValid(Inventory)) Inventory->NotifyItemDepletionChanged(this);
}
#pragma endregion
