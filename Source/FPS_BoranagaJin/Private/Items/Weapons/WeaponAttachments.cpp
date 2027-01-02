#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Items/Weapons/WeaponLightAttachmentItem.h"
#include "Items/Weapons/WeaponOpticAttachmentItem.h"
#include "Items/Weapons/WeaponSuppressorAttachmentItem.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/SkeletalMeshComponent.h"
#include "Items/InventorySystemComponent.h"
#include "UI/WeaponInventorySlotWidget.h"

bool AWeapon::IsAttachmentSlotEnabled(EWeaponAttachmentSlot SlotType) const
{
    return SlotType != EWeaponAttachmentSlot::None && AttachmentSockets.Contains(SlotType);
}

bool AWeapon::TryToggleMountedLight()
{
    AWeaponLightAttachmentItem* Light = Cast<AWeaponLightAttachmentItem>(GetMountedAttachment(EWeaponAttachmentSlot::Light));
    if (!IsValid(Light)) return false;
    Light->ToggleLight();
    return true;
}

bool AWeapon::NeedsBatteryReplacement() const
{
    const AWeaponAttachmentItem* Light = GetMountedAttachment(EWeaponAttachmentSlot::Light);
    return Light && Light->NeedsBatteryReplacement();
}

bool AWeapon::ReplaceBatteryByCharge(float NewBatteryCharge)
{
    AWeaponAttachmentItem* Light = GetMountedAttachment(EWeaponAttachmentSlot::Light);
    return Light && Light->ReplaceBatteryByCharge(NewBatteryCharge);
}

void AWeapon::RefreshAttachmentPresentation()
{
    for (const auto& Entry : MountedAttachments)
    {
        if (IsValid(Entry.Value))
        {
            Entry.Value->OnMountPresentationChanged();
        }
    }
}

AWeaponAttachmentItem* AWeapon::GetMountedAttachment(EWeaponAttachmentSlot SlotType) const
{
    const TObjectPtr<AWeaponAttachmentItem>* Item = MountedAttachments.Find(SlotType);
    return Item && IsValid(Item->Get()) ? Item->Get() : nullptr;
}

const AWeaponSuppressorAttachmentItem* AWeapon::GetMountedSuppressor() const
{
    return Cast<AWeaponSuppressorAttachmentItem>(GetMountedAttachment(EWeaponAttachmentSlot::Muzzle));
}

const AWeaponOpticAttachmentItem* AWeapon::GetMountedOptic() const
{
    return Cast<AWeaponOpticAttachmentItem>(GetMountedAttachment(EWeaponAttachmentSlot::Optic));
}

bool AWeapon::GetSightTransform(FTransform& OutTransform) const
{
    if (const AWeaponOpticAttachmentItem* Optic = GetMountedOptic())
    {
        OutTransform = Optic->GetSightTransform();
        return true;
    }
    const FName SocketName = AdsSettings.AimSocketName.IsNone() ? FName(TEXT("Aim")) : AdsSettings.AimSocketName;
    if (!IsValid(WeaponMesh) || !WeaponMesh->DoesSocketExist(SocketName)) return false;
    OutTransform = WeaponMesh->GetSocketTransform(SocketName);
    return true;
}

void AWeapon::RefreshBuiltInSight()
{
    if (ComponentsHiddenByOptic.IsEmpty()) return;
    const bool bHide = GetMountedOptic() != nullptr;
    TInlineComponentArray<USceneComponent*> Components(this);
    for (USceneComponent* Component : Components)
    {
        // Not SetVisibility: that belongs to equipping and storing the weapon.
        if (ComponentsHiddenByOptic.Contains(Component->GetFName())) Component->SetHiddenInGame(bHide);
    }
}

void AWeapon::HandleOpticChanged()
{
    RefreshBuiltInSight();
    if (bIsZoomIn) ZoomOut();
    if (InputActionBindingHandles.IsEmpty()) return;
    ResetInputActionBinding();
    SetInputActionBinding();
}

TSubclassOf<UWeaponInventorySlotWidget> AWeapon::GetInventorySlotWidgetOverride() const
{
    return InventorySlotWidgetOverride;
}

bool AWeapon::CanMountAttachment(EWeaponAttachmentSlot SlotType, const AWeaponAttachmentItem* Item) const
{
    if (!IsAttachmentSlotEnabled(SlotType) || !IsValid(Item) || Item->GetAttachmentSlotType() != SlotType) return false;
    const AWeaponOpticAttachmentItem* Optic = Cast<AWeaponOpticAttachmentItem>(Item);
    if (Optic && Optic->Magnification > MaxOpticMagnification + KINDA_SMALL_NUMBER) return false;
    const USkeletalMeshComponent* Mesh = WeaponMesh;
    const FName SocketName = AttachmentSockets.FindChecked(SlotType);
    return IsValid(Mesh) && Mesh->IsRegistered() && (SocketName.IsNone() || Mesh->DoesSocketExist(SocketName));
}

bool AWeapon::TryMountAttachment(EWeaponAttachmentSlot SlotType, AWeaponAttachmentItem* Item)
{
    if (!CanMountAttachment(SlotType, Item) || !Item->MountToWeapon(this, AttachmentSockets.FindChecked(SlotType))) return false;

    RemoveAttachment(SlotType);
    MountedAttachments.Add(SlotType, Item);
    if (SlotType == EWeaponAttachmentSlot::Optic) HandleOpticChanged();
    return true;
}

AWeaponAttachmentItem* AWeapon::RemoveAttachment(EWeaponAttachmentSlot SlotType)
{
    AWeaponAttachmentItem* Item = GetMountedAttachment(SlotType);
    MountedAttachments.Remove(SlotType);
    if (Item) Item->DetachFromWeapon();
    if (Item && SlotType == EWeaponAttachmentSlot::Optic) HandleOpticChanged();
    return Item;
}

void AWeapon::ReleaseAttachments()
{
    TMap<EWeaponAttachmentSlot, TObjectPtr<AWeaponAttachmentItem>> Released = MoveTemp(MountedAttachments);
    MountedAttachments.Reset();
    RefreshBuiltInSight();
    for (const auto& Entry : Released)
    {
        if (AWeaponAttachmentItem* Item = Entry.Value.Get(); IsValid(Item))
        {
            Item->DetachFromWeapon();
            Item->DeactivateItem();
        }
    }
}

bool AWeapon::WriteItemSaveData(FItemInstanceSaveData& OutSaveData)
{
    SavedAttachments.Reset();
    for (const auto& Mounted : MountedAttachments)
    {
        FWeaponAttachmentSaveEntry& Entry = SavedAttachments.AddDefaulted_GetRef();
        Entry.SlotType = Mounted.Key;
        if (!IsValid(Mounted.Value) || !Mounted.Value->WriteItemSaveData(Entry.Item))
        {
            SavedAttachments.Reset();
            OutSaveData.Reset();
            return false;
        }
    }
    const bool bSaved = Super::WriteItemSaveData(OutSaveData);
    SavedAttachments.Reset();
    return bSaved;
}

bool AWeapon::LoadItemSaveData(const FItemInstanceSaveData& SaveData)
{
    SavedAttachments.Reset();
    // The inventory and pickup paths restore snapshots into newly activated weapon actors.
    if (!MountedAttachments.IsEmpty() || !Super::LoadItemSaveData(SaveData))
    {
        SavedAttachments.Reset();
        return false;
    }
    TArray<FWeaponAttachmentSaveEntry> Entries = MoveTemp(SavedAttachments);
    SavedAttachments.Reset();
    if (Entries.IsEmpty()) return true;

    UInventorySystemComponent* Inventory = IsValid(Character) ? Character->GetInventorySystemComponent() : nullptr;
    if (!IsValid(Inventory)) return false;

    TSet<FGuid> RestoredIDs;
    for (const FWeaponAttachmentSaveEntry& Entry : Entries)
    {
        const TSubclassOf<AItem> ItemClass = Entry.Item.ItemClass.LoadSynchronous();
        if (!IsAttachmentSlotEnabled(Entry.SlotType) || MountedAttachments.Contains(Entry.SlotType) ||
            !ItemClass || !ItemClass->IsChildOf(AWeaponAttachmentItem::StaticClass()) || Entry.Item.ItemNum != 1 ||
            !Entry.Item.InstanceID.IsValid() || RestoredIDs.Contains(Entry.Item.InstanceID))
        {
            ReleaseAttachments();
            return false;
        }

        AItem* Restored = Inventory->CreateRuntimeItemFromSaveData(Entry.Item);
        if (!TryMountAttachment(Entry.SlotType, Cast<AWeaponAttachmentItem>(Restored)))
        {
            if (IsValid(Restored)) Restored->DeactivateItem();
            ReleaseAttachments();
            return false;
        }
        RestoredIDs.Add(Entry.Item.InstanceID);
    }
    return true;
}
