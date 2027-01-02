#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Items/Weapons/Weapon.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"

AWeaponAttachmentItem::AWeaponAttachmentItem()
{
    PrimaryActorTick.bCanEverTick = false;
    ItemName = EItemName::ItemName_WeaponAttachment;
    bIsStackable = false;

    AttachmentMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AttachmentMesh"));
    SetRootComponent(AttachmentMesh);
    AttachmentMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
}

AWeapon* AWeaponAttachmentItem::GetMountedWeapon() const
{
    return MountedWeapon.Get();
}

bool AWeaponAttachmentItem::MountToWeapon(AWeapon* Weapon, FName SocketName)
{
    USkeletalMeshComponent* Mesh = IsValid(Weapon) ? Weapon->GetWeaponMesh() : nullptr;
    if (MountedWeapon.IsValid() || !IsValid(Mesh) || !Mesh->IsRegistered() ||
        (!SocketName.IsNone() && !Mesh->DoesSocketExist(SocketName))) return false;
    if (!AttachToComponent(Mesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName)) return false;

    MountedWeapon = Weapon;
    SetActorRelativeTransform(MountTransform);
    AttachmentMesh->FirstPersonPrimitiveType = Mesh->FirstPersonPrimitiveType;
    AttachmentMesh->SetVisibility(Mesh->IsVisible(), true);
    SetActorHiddenInGame(false);
    OnMountPresentationChanged();
    return true;
}

void AWeaponAttachmentItem::DetachFromWeapon()
{
    DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    MountedWeapon.Reset();
    SetActorHiddenInGame(true);
    OnMountPresentationChanged();
}

FText AWeaponAttachmentItem::GetItemDisplayName() const
{
    return ItemID.IsNone() ? Super::GetItemDisplayName() : FText::FromString(FName::NameToDisplayString(ItemID.ToString(), false));
}

void AWeaponAttachmentItem::OnActivateFromPool()
{
    Super::OnActivateFromPool();
    DetachFromWeapon();
    SetActorEnableCollision(false);
    bIsStackable = false;
    bIsWeapon = false;
}

void AWeaponAttachmentItem::OnDeactivateToPool()
{
    DetachFromWeapon();
    Character = nullptr;
    ItemPickUp = nullptr;
    Super::OnDeactivateToPool();
}
