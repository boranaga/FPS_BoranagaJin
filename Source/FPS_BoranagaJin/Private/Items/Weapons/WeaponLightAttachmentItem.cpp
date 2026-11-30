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
    ItemRowName = ItemID;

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

void AWeaponLightAttachmentItem::OnMountPresentationChanged()
{
    AWeapon* Weapon = GetMountedWeapon();
    AActor* Carrier = nullptr;
    if (IsValid(Weapon) && !Weapon->IsHidden() && IsValid(Weapon->GetWeaponMesh()) && Weapon->GetWeaponMesh()->IsVisible())
    {
        Carrier = Weapon->GetAttachParentActor();
    }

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
