


#include "Items/ItemPickUp.h"
#include "Items/Item.h"
#include "Items/PickUpComponent.h"
#include "Items/ItemCarryBodyComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Objects/FireAreaComponent.h"
#include "ObjectPoolSubsystem.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Items/InventorySystemComponent.h"
#include "Items/InventorySlot.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

AItemPickUp::AItemPickUp()
{
    PrimaryActorTick.bCanEverTick = false;
    ItemName = EItemName::ItemName_Base;
    //IntactMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("ItemMesh"));
    //IntactMesh->SetupAttachment(RootComponent);

    if (IntactMesh)
    {
        IntactMesh->SetCollisionProfileName(FName("ItemPickUp"));
    }

    FireAreaComponent->SetVisibility(false);


    PickUpComponent = CreateDefaultSubobject<UPickUpComponent>(TEXT("PickUpComponent"));
    PickUpComponent->SetupAttachment(SceneRoot);
    PickUpComponent->SetCollisionProfileName(FName("ItemPickUp"));

    DefaultPickupInteractionPoint = CreateDefaultSubobject<UInteractionPointComponent>(
        TEXT("DefaultPickupInteractionPoint"));
    DefaultPickupInteractionPoint->SetupAttachment(IntactMesh);
    DefaultPickupInteractionPoint->SetRelativeLocation(FVector(0.f, 0.f, 0.f));

    // A fire must not destroy key cards and other loot.
    bCanBurn = false;
    bDestroyActorAfterBreak = false;
    bHideBrokenMeshAfterDelay = false;
}

void AItemPickUp::BeginPlay()
{
    Super::BeginPlay();

    if (UObjectPoolSubsystem* PoolSubsystem = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
    {
        const bool bRegistered = PoolSubsystem->RegisterActor(this, true);
    }
}

#if WITH_EDITOR
EDataValidationResult AItemPickUp::IsDataValid(FDataValidationContext& Context) const
{
    const EDataValidationResult Result = Super::IsDataValid(Context);
    const AItem* Defaults = ItemClass ? ItemClass.GetDefaultObject() : nullptr;
    if (!IsValid(Defaults))
    {
        Context.AddError(NSLOCTEXT("ItemPickUp", "MissingItemClass", "ItemClass가 비어 있어 주울 수 없습니다."));
        return EDataValidationResult::Invalid;
    }
    if (Defaults->GetItemName() != ItemName)
    {
        Context.AddError(NSLOCTEXT("ItemPickUp", "NameMismatch", "픽업의 ItemName이 ItemClass의 ItemName과 다릅니다."));
        return EDataValidationResult::Invalid;
    }
    if (bIsMagazine && !ItemClass->IsChildOf(AWeapon::StaticClass()))
    {
        Context.AddError(NSLOCTEXT("ItemPickUp", "MagazineClass", "탄창의 ItemClass는 탄약을 사용할 총이어야 합니다."));
        return EDataValidationResult::Invalid;
    }
    const int32 Limit = IsStackable() ? FInventorySlot().MaxStackCount : 1;
    if (!bIsMagazine && ItemNum > Limit)
    {
        Context.AddError(FText::Format(NSLOCTEXT("ItemPickUp", "TooMany", "ItemNum이 한 슬롯의 최대치 {0}개를 넘어 주울 수 없습니다."), Limit));
        return EDataValidationResult::Invalid;
    }
    return Result;
}
#endif

bool AItemPickUp::IsWeapon() const
{
    const TSubclassOf<AItem> Class = GetItemClass();
    return !bIsMagazine && Class && Class->IsChildOf(AWeapon::StaticClass());
}

bool AItemPickUp::IsThrowableWeapon() const
{
    const TSubclassOf<AItem> Class = GetItemClass();
    return !bIsMagazine && Class && Class->IsChildOf(AThrowableWeapon::StaticClass());
}

bool AItemPickUp::IsMeleeWeapon() const
{
    const TSubclassOf<AItem> Class = GetItemClass();
    return !bIsMagazine && Class && Class->IsChildOf(AMeleeWeapon::StaticClass());
}

bool AItemPickUp::IsStackable() const
{
    const TSubclassOf<AItem> Class = GetItemClass();
    return !bIsMagazine && Class && FInventorySlot::CanRepresentStack(Class.GetDefaultObject());
}

AItem* AItemPickUp::SpawnItem(ACharacterPlayer* Character)
{
    UWorld* World = GetWorld();
    if (!IsValid(World) || !IsValid(Character)) return nullptr;
    const TSubclassOf<AItem> RuntimeClass = GetItemClass();
    if (!RuntimeClass) return nullptr;
    UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>();
    if (!IsValid(Pool)) return nullptr;

    AItem* NewItem = nullptr;
    {
        // Reuse a matching dormant instance when available; never take an active one.
        const FGuid RequestedID = DroppedItemState.IsValid() ? DroppedItemState.InstanceID : ItemInstanceID;
        AItem* LegacyItem = ItemPtr.Get();
        if (!IsValid(LegacyItem) || LegacyItem->GetInstanceID() != RequestedID)
            LegacyItem = RequestedID.IsValid() ? Cast<AItem>(Pool->FindActorByInstanceIDFromPool(RequestedID, RuntimeClass)) : nullptr;
        bool bAlreadyOwned = false;
        if (IsValid(LegacyItem))
        {
            if (UInventorySystemComponent* Inventory = Character->GetInventorySystemComponent())
            {
                bAlreadyOwned = Inventory->OwnsInventoryItem(LegacyItem);
            }
        }
        if (IsValid(LegacyItem) && !bAlreadyOwned && !LegacyItem->IsActiveInPool() && LegacyItem->GetClass() == RuntimeClass.Get())
        {
            NewItem = Cast<AItem>(Pool->GetActorFromAvailablePool(LegacyItem, GetActorLocation(), GetActorRotation()));
            if (IsValid(NewItem)) NewItem->InitItemPost(Character, this);
        }
    }
    if (!IsValid(NewItem))
    {
        NewItem = Pool->SpawnFromPool(RuntimeClass, GetActorLocation(), GetActorRotation(), true);
        if (!IsValid(NewItem)) return nullptr;
        NewItem->InitItem(Character, this);
    }
    if (DroppedItemState.IsValid())
    {
        FItemInstanceSaveData State = DroppedItemState;
        // A pooled actor may have been reused since this pickup was dropped.
        if (State.InstanceID.IsValid())
        {
            AItem* Existing = Cast<AItem>(Pool->FindActorByInstanceIDFromPool(State.InstanceID, RuntimeClass));
            if (IsValid(Existing) && Existing != NewItem) State.InstanceID = FGuid::NewGuid();
        }
        if (!NewItem->LoadItemSaveData(State))
        {
            NewItem->DeactivateItem();
            return nullptr;
        }
    }
    NewItem->SetItemNum(DroppedItemState.IsValid() ? FMath::Max(1, DroppedItemState.ItemNum) : FMath::Max(1, ItemNum));
    if (AWeapon* Weapon = Cast<AWeapon>(NewItem))
    {
        if (DroppedItemState.IsValid())
        {
            if (DroppedReserveAmmo != INDEX_NONE) Weapon->SetAmmo(DroppedReserveAmmo, DroppedMagazineAmmo);
        }
        else if (bHasSpawnQuantity) Weapon->SetAmmo(NumAmmo, Weapon->GetLeftAmmoInCurrentMag());
    }
    // UInteractionComponent returns the pickup to the pool only after commit.
    return NewItem;
}

void AItemPickUp::DeactivateItemPickUp()
{
    //// <Old Version>
    //SetActorLocation(PoolLocation);
    //ItemMesh->SetVisibility(false);

    //---------------------------------------------
    // <Object Pooling Version>
    DeactivateItemPickUp_Pool();
}

void AItemPickUp::ActivateItemPickUp(FVector location)
{
    SetActorLocation(location);
    IntactMesh->SetVisibility(true);
}

void AItemPickUp::DestroyItemPickUp()
{
    Destroy();
}

void AItemPickUp::SetItemPtr(TObjectPtr<AItem> NewItem)
{
    ClearItemLink();
    if (IsValid(NewItem.Get()))
    {
        ItemPtr = NewItem;
        ItemInstanceID = NewItem->GetInstanceID();
    }
}

void AItemPickUp::ClearItemLink()
{
    ItemPtr = nullptr;
    ItemInstanceID.Invalidate();
}

TSubclassOf<AItem> AItemPickUp::GetItemClass() const
{
    return DroppedItemState.IsValid() ? TSubclassOf<AItem>(DroppedItemState.ItemClass.LoadSynchronous()) : ItemClass;
}

FName AItemPickUp::GetItemID() const
{
    if (DroppedItemState.IsValid()) return DroppedItemState.ItemID;
    const TSubclassOf<AItem> Class = GetItemClass();
    const AItem* Defaults = Class ? Class.GetDefaultObject() : nullptr;
    return IsValid(Defaults) ? Defaults->GetItemID() : NAME_None;
}

void AItemPickUp::SetDroppedItemState(const FItemInstanceSaveData& State, int32 InAmmo)
{
    ClearItemLink();
    DroppedItemState = State;
    ItemNum = FMath::Max(1, State.ItemNum);
    if (InAmmo != INDEX_NONE) NumAmmo = FMath::Max(0, InAmmo);
}

void AItemPickUp::ApplySpawnQuantity(int32 Quantity)
{
    if (Quantity <= 0) return;
    if (IsWeapon() || IsThrowableWeapon() || bIsMagazine)
    {
        NumAmmo = Quantity;
        bHasSpawnQuantity = true;
    }
    else if (IsStackable()) ItemNum = Quantity;
}

void AItemPickUp::SetDroppedWeaponAmmo(int32 ReserveAmmo, int32 MagazineAmmo)
{
    DroppedReserveAmmo = FMath::Max(0, ReserveAmmo);
    DroppedMagazineAmmo = FMath::Max(0, MagazineAmmo);
}

int32 AItemPickUp::GetRecoverableAmmo() const
{
    return FMath::Max(0, DroppedReserveAmmo) + FMath::Max(0, DroppedMagazineAmmo);
}

void AItemPickUp::TakeRecoverableAmmo(int32 Amount)
{
    Amount = FMath::Clamp(Amount, 0, GetRecoverableAmmo());
    const int32 FromReserve = FMath::Min(Amount, FMath::Max(0, DroppedReserveAmmo));
    DroppedReserveAmmo -= FromReserve;
    DroppedMagazineAmmo -= Amount - FromReserve;
}

FBox AItemPickUp::GetItemBox() const
{
    const FTransform ActorTransform(GetActorQuat(), GetActorLocation());
    FBox Box(ForceInit);
    ForEachComponent<UStaticMeshComponent>(false, [&](const UStaticMeshComponent* Mesh)
    {
        if (!Mesh->GetStaticMesh() || !Mesh->IsVisible()) return;
        Box += Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform().GetRelativeTransform(ActorTransform));
    });
    // Some pickups have no mesh yet.
    return Box.IsValid ? Box : FBox(FVector(-8.0), FVector(8.0));
}

bool AItemPickUp::WouldOverlapPickup(const FVector& Location, const AItemPickUp& Other) const
{
    // Flat items lie a little higher or lower than others on the same floor.
    const FVector Margin(1.0, 1.0, 5.0);
    const FBox Boxes[2] = { GetItemBox().ExpandBy(Margin), Other.GetItemBox().ExpandBy(Margin) };
    const FQuat Rotations[2] = { GetActorQuat(), Other.GetActorQuat() };
    const FVector Offset = Other.GetActorLocation() + Rotations[1].RotateVector(Boxes[1].GetCenter()) - Location - Rotations[0].RotateVector(Boxes[0].GetCenter());

    FVector Axes[2][3];
    for (int32 Box = 0; Box < 2; ++Box)
    {
        Axes[Box][0] = Rotations[Box].GetAxisX();
        Axes[Box][1] = Rotations[Box].GetAxisY();
        Axes[Box][2] = Rotations[Box].GetAxisZ();
    }
    // Two boxes are apart if an axis separates them.
    const auto Separates = [&](const FVector& Axis)
    {
        if (Axis.SizeSquared() < UE_KINDA_SMALL_NUMBER) return false;
        double Reach = 0.0;
        for (int32 Box = 0; Box < 2; ++Box)
            for (int32 Side = 0; Side < 3; ++Side) Reach += FMath::Abs(Axis | Axes[Box][Side]) * Boxes[Box].GetExtent()[Side];
        return FMath::Abs(Axis | Offset) >= Reach;
    };
    for (int32 A = 0; A < 3; ++A)
    {
        if (Separates(Axes[0][A]) || Separates(Axes[1][A])) return false;
        for (int32 B = 0; B < 3; ++B)
            if (Separates(Axes[0][A] ^ Axes[1][B])) return false;
    }
    return true;
}

UItemCarryBodyComponent* AItemPickUp::GetCarryBody() const
{
    UItemCarryBodyComponent* Body = FindComponentByClass<UItemCarryBodyComponent>();
    return IsValid(Body) && !Body->IsBeingDestroyed() ? Body : nullptr;
}

void AItemPickUp::OnBeforeSave()
{
    Super::OnBeforeSave();
    bSavedWhileMoving = GetCarryBody() != nullptr;
}

void AItemPickUp::OnAfterLoad()
{
    // The saved place counts, not the movement at the time of loading.
    if (UItemCarryBodyComponent* Body = GetCarryBody()) Body->Finish();
    Super::OnAfterLoad();

    if (bIsActiveInPool)
    {
        OnActivateFromPool();
        if (bSavedWhileMoving)
        {
            if (UItemCarryBodyComponent* Body = UItemCarryBodyComponent::Start(*this, FItemCarrySettings(), nullptr)) Body->Release();
        }
    }
    else
    {
        DeactivateItemPickUp_Pool();
    }
}

void AItemPickUp::SetOwningPool(UObjectPoolSubsystem* NewPool)
{
    OwningPool = NewPool;
}

void AItemPickUp::OnActivateFromPool()
{
    bIsActiveInPool = true;

    SetActorHiddenInGame(false);

    SetActorEnableCollision(true);
    SetActorTickEnabled(true);
}

void AItemPickUp::OnDeactivateToPool()
{
    bIsActiveInPool = false;
    if (UItemCarryBodyComponent* Body = GetCarryBody()) Body->Finish();
    ClearItemLink();
    DroppedItemState.Reset();
    bHasSpawnQuantity = false;
    DroppedReserveAmmo = INDEX_NONE;
    DroppedMagazineAmmo = INDEX_NONE;
    const AItemPickUp* Defaults = GetClass()->GetDefaultObject<AItemPickUp>();
    ItemNum = Defaults ? FMath::Max(1, Defaults->ItemNum) : 1;
    NumAmmo = Defaults ? Defaults->NumAmmo : 10;

    SetActorHiddenInGame(true);
    SetActorEnableCollision(false);
    SetActorTickEnabled(false);
}

bool AItemPickUp::IsActiveInPool() const
{
    return bIsActiveInPool;
}

void AItemPickUp::DeactivateItemPickUp_Pool()
{
    if (OwningPool)
    {
        OwningPool->ReturnToPool(this);
    }
}
