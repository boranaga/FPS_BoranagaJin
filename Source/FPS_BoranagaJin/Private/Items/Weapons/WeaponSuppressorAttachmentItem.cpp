#include "Items/Weapons/WeaponSuppressorAttachmentItem.h"
#include "Components/StaticMeshComponent.h"

AWeaponSuppressorAttachmentItem::AWeaponSuppressorAttachmentItem()
{
    SlotType = EWeaponAttachmentSlot::Muzzle;
    ItemID = TEXT("Suppressor");
    Rarity = EItemRarity::Uncommon;
}

FVector AWeaponSuppressorAttachmentItem::GetMuzzleTipLocation() const
{
    return AttachmentMesh->GetComponentTransform().TransformPosition(MuzzleTipOffset);
}
