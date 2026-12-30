#include "Items/Weapons/WeaponLightAttachmentItem.h"
#include "Characters/Enemies/EnemyLightSourceSubsystem.h"
#include "Items/Weapons/Weapon.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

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

    bLightOn = bLightOn && IsValid(Carrier);
    WeaponSpotLight->SetVisibility(bLightOn);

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
