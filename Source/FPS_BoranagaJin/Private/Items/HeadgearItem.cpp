#include "Items/HeadgearItem.h"
#include "Items/ItemPickUp.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/SceneComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"

AHeadgearItem::AHeadgearItem()
{
    PrimaryActorTick.bCanEverTick = false;
    PrimaryActorTick.bStartWithTickEnabled = false;

    ItemName = EItemName::ItemName_Headgear;
    ItemID = TEXT("Headgear");
    ItemNum = 1;
    ApplyItemRestrictions();

    SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
    SetRootComponent(SceneRoot.Get());

    HeadgearMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadgearMesh"));
    HeadgearMesh->SetupAttachment(SceneRoot.Get());
    HeadgearMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeadgearMesh->SetGenerateOverlapEvents(false);
    HeadgearMesh->SetSimulatePhysics(false);
    HeadgearMesh->SetVisibility(false);

    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
}

void AHeadgearItem::ApplyItemRestrictions()
{
    bIsStackable = false;
    bIsWeapon = false;
}

void AHeadgearItem::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
    Super::InitItem(NewCharacter, PickUpActor);
    ApplyItemRestrictions();
    ResetEquipmentState();
}

void AHeadgearItem::InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
    Super::InitItemPost(NewCharacter, PickUpActor);
    ApplyItemRestrictions();
    ResetEquipmentState();
}

void AHeadgearItem::Equip(ACharacterPlayer* TargetCharacter)
{
    if (!IsValid(TargetCharacter) ||
        (IsValid(Character) && Character != TargetCharacter))
    {
        return;
    }

    if (IsEquipped() && GetAttachParentActor() == TargetCharacter)
    {
        return;
    }

    if (!AttachItemToPlayer(TargetCharacter))
    {
        return;
    }

    Character = TargetCharacter;
    bIsEquipped = true;
    SetActorEnableCollision(false);
    SetActorHiddenInGame(false);
    HeadgearMesh->SetVisibility(true);
}

void AHeadgearItem::Unequip(ACharacterPlayer* TargetCharacter)
{
    if (TargetCharacter && IsValid(Character) && Character != TargetCharacter)
    {
        return;
    }

    // Keep Character: an unequipped item can still belong to the inventory.
    ResetEquipmentState();
}

bool AHeadgearItem::IsEquipped() const
{
    return bIsEquipped && IsValid(Character) && GetAttachParentActor() == Character;
}

USceneComponent* AHeadgearItem::ResolveAttachmentComponent(ACharacterPlayer* TargetCharacter) const
{
    if (!IsValid(TargetCharacter))
    {
        return nullptr;
    }

    if (AttachmentComponentName.IsNone())
    {
        if (AttachmentSocketName.IsNone())
        {
            return TargetCharacter->GetCameraComponent();
        }
        return TargetCharacter->GetArmMesh();
    }

    TArray<USceneComponent*> Components;
    TargetCharacter->GetComponents<USceneComponent>(Components);

    for (USceneComponent* Component : Components)
    {
        if (IsValid(Component) && Component->GetFName() == AttachmentComponentName)
        {
            return Component;
        }
    }

    return nullptr;
}

bool AHeadgearItem::AttachItemToPlayer(ACharacterPlayer* TargetCharacter)
{
    USceneComponent* parentComponent = ResolveAttachmentComponent(TargetCharacter);
    if (!IsValid(parentComponent) || !parentComponent->IsRegistered())
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: Headgear attachment component not found or not registered."), *GetName());
        return false;
    }

    if (!AttachmentSocketName.IsNone() && !parentComponent->DoesSocketExist(AttachmentSocketName))
    {
        UE_LOG(LogTemp, Warning, TEXT("%s: Headgear socket '%s' not found on '%s'."),
            *GetName(), *AttachmentSocketName.ToString(), *parentComponent->GetName());
        return false;
    }

    if (!AttachToComponent(parentComponent, FAttachmentTransformRules::SnapToTargetIncludingScale, AttachmentSocketName))
    {
        return false;
    }

    SetActorRelativeTransform(AttachmentRelativeTransform);
    return true;
}

void AHeadgearItem::ResetEquipmentState()
{
    if (GetRootComponent() && GetRootComponent()->GetAttachParent())
    {
        DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    }

    bIsEquipped = false;
    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);

    if (IsValid(HeadgearMesh.Get()))
    {
        HeadgearMesh->SetVisibility(false);
    }
}

void AHeadgearItem::OnActivateFromPool()
{
    Super::OnActivateFromPool();
    ApplyItemRestrictions();
    ResetEquipmentState();
}

void AHeadgearItem::OnDeactivateToPool()
{
    // Detach before the actor is reused. Do not keep references to its old owner.
    ResetEquipmentState();
    Character = nullptr;
    ItemPickUp = nullptr;
    Super::OnDeactivateToPool();
}

void AHeadgearItem::OnItemStateRestored()
{
    Super::OnItemStateRestored();
    ApplyItemRestrictions();
    // The future equipment system is responsible for restoring equipped items.
    ResetEquipmentState();
}
