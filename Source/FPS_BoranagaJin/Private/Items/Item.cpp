


#include "Items/Item.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Data/ItemData.h"
#include "Characters/Player/CharacterPlayer.h"
#include "ObjectPoolSubsystem.h"
#include "SaveSystem/InventorySaveData.h"
#include "SaveSystem/SaveGameArchive.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"
#include "Engine/World.h"


// Sets default values
AItem::AItem()
{
	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = true;

	// <Save>
	if (!InstanceID.IsValid())
	{
		InstanceID = FGuid::NewGuid();
	}
}

// Called when the game starts or when spawned
void AItem::BeginPlay()
{
	Super::BeginPlay();

	if (UObjectPoolSubsystem* PoolSubsystem = GetWorld()->GetSubsystem<UObjectPoolSubsystem>())
	{
		const bool bRegistered = PoolSubsystem->RegisterActor(this, true);

		if (!bRegistered)
		{
			UE_LOG(LogTemp, Warning, TEXT("AItemPickUp Pool 등록 실패 또는 이미 등록됨: %s"), *GetName());
		}
	}
}

// Called every frame
void AItem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

void AItem::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	Character = NewCharacter;
	ItemPickUp = PickUpActor;

	if (!bWasInitialized)
	{
		bWasInitialized = true;
		LoadItemData();
	}
}

void AItem::InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	Character = NewCharacter;

	bWasInitialized = true;
	ItemPickUp = PickUpActor;
}

bool AItem::UseItem(ACharacterPlayer* UsingCharacter)
{
	return false;
}

void AItem::Equip(ACharacterPlayer* TargetCharacter)
{

}

void AItem::Unequip(ACharacterPlayer* TargetCharacter)
{
	UE_LOG(LogTemp, Error, TEXT("void AItem::Unequip(ACharacterPlayer* TargetCharacter)"));
}

void AItem::LoadItemData()
{
	if (ItemDataTable.IsNull() || ItemID.IsNone()) return;
	LoadedItemTable = ItemDataTable.LoadSynchronous();
	if (!LoadedItemTable) return;

	FItemData* ItemData = LoadedItemTable->FindRow<FItemData>(ItemID, TEXT("LoadItemData"));
	if (!ItemData) return;

	ItemImage = ItemData->ItemImage;
	DepletedItemImage = ItemData->DepletedItemImage;
}

UTexture2D* AItem::GetInventoryImage() const
{
	return IsDepleted() ? DepletedItemImage.Get() : ItemImage;
}

bool AItem::AttachItemToPlayer(ACharacterPlayer* TargetCharacter)
{
	return false;
}

#if WITH_EDITOR
void AItem::PostEditImport()
{
	Super::PostEditImport();

	// 에디터에서 복사된 Actor가 기존 Actor와 같은 ID를 가지지 않도록 합니다.
	InstanceID = FGuid::NewGuid();
}

void AItem::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);

	if (DuplicateMode == EDuplicateMode::Normal)
	{
		InstanceID = FGuid::NewGuid();
	}
}
#endif

void AItem::OnAfterLoad()
{
}

void AItem::SetRuntimeSpawned(bool bIsRuntimeSpawned)
{
	bRuntimeSpawned = bIsRuntimeSpawned;
}

void AItem::SetOwningPool(UObjectPoolSubsystem* NewPool)
{
	OwningPool = NewPool;
}

void AItem::OnActivateFromPool()
{
	bIsActiveInPool = true;
}

void AItem::OnDeactivateToPool()
{
	bIsActiveInPool = false;
}

bool AItem::IsActiveInPool() const
{
	return bIsActiveInPool;
}

void AItem::DeactivateItemAndGetItemPickUp()
{
	if (CreateDroppedItemPickUp()) DeactivateItem();
}

void AItem::SetItemNum(int32 NewItemNum)
{
	ItemNum = FMath::Max(0, NewItemNum);
}

bool AItem::CreateDroppedItemPickUp()
{
	if (!IsValid(OwningPool.Get()) || !IsValid(Character) || ItemNum <= 0) return false;
	TSubclassOf<AItemPickUp> PickupClass = ItemPickUpClass;
	if (!PickupClass && IsValid(ItemPickUp.Get())) PickupClass = ItemPickUp->GetClass();
	if (!PickupClass) return false;

	FItemInstanceSaveData Snapshot;
	if (!WriteItemSaveData(Snapshot)) return false;
	const FVector Location = Character->GetActorLocation() + Character->GetActorForwardVector() * 100.f;
	AItemPickUp* Pickup = OwningPool->SpawnFromPool(PickupClass, Location, Character->GetActorRotation(), true);
	if (!IsValid(Pickup)) return false;

	// The pickup owns a snapshot, never a live inventory actor or a stale pooled pointer.
	const int32 ThrowableAmmo = IsA(AThrowableWeapon::StaticClass()) ? GetItemNum() : INDEX_NONE;
	Pickup->SetDroppedItemState(Snapshot, ThrowableAmmo);
	if (const AWeapon* Weapon = Cast<AWeapon>(this)) Pickup->SetDroppedWeaponAmmo(Weapon->GetTotalAmmo(), Weapon->GetLeftAmmoInCurrentMag());
	return true;
}

void AItem::DeactivateItem()
{
	if (!OwningPool) { return; }
	OwningPool->ReturnToPool(this);
}

bool AItem::WriteItemSaveData(FItemInstanceSaveData& OutSaveData)
{
	OutSaveData.Reset();
	if (ItemID.IsNone() || ItemName == EItemName::ItemName_None)
	{
		return false;
	}

	if (!InstanceID.IsValid())
	{
		InstanceID = FGuid::NewGuid();
	}

	OutSaveData.ItemClass = GetClass();
	OutSaveData.InstanceID = InstanceID;
	OutSaveData.ItemID = ItemID;
	OutSaveData.ItemName = ItemName;
	OutSaveData.ItemNum = GetStackItemNum();
	if (ItemPickUpClass) OutSaveData.PickupClass = ItemPickUpClass.Get();
	else if (IsValid(ItemPickUp.Get())) OutSaveData.PickupClass = ItemPickUp->GetClass();

	FMemoryWriter MemoryWriter(OutSaveData.SerializedState, true);
	FSaveGameArchive Archive(MemoryWriter);

	Serialize(Archive);

	MemoryWriter.Close();

	return !MemoryWriter.IsError() && !Archive.IsError();
}

bool AItem::LoadItemSaveData(const FItemInstanceSaveData& SaveData)
{
	if (!SaveData.IsValid()) { return false; }

	const FName PreviousItemID = ItemID;
	InstanceID = SaveData.InstanceID;
	ItemID = SaveData.ItemID;
	ItemName = SaveData.ItemName;

	if (!SaveData.SerializedState.IsEmpty())
	{
		FMemoryReader MemoryReader(SaveData.SerializedState, true);
		FSaveGameArchive Archive(MemoryReader);
		Serialize(Archive);
		MemoryReader.Close();
		if (MemoryReader.IsError() || Archive.IsError()) return false;
	}

	InstanceID = SaveData.InstanceID.IsValid() ? SaveData.InstanceID : FGuid::NewGuid();
	SetItemNum(FMath::Max(1, SaveData.ItemNum));
	if (!SaveData.PickupClass.IsNull())
	{
		if (UClass* LoadedPickupClass = SaveData.PickupClass.LoadSynchronous())
			ItemPickUpClass = LoadedPickupClass;
	}
	if (ItemID != PreviousItemID)
	{
		// Initialization may already have loaded icons for the previous item ID.
		ItemImage = GetClass()->GetDefaultObject<AItem>()->ItemImage;
		DepletedItemImage = nullptr;
		LoadItemData();
	}
	OnItemStateRestored();

	return true;
}

void AItem::OnItemStateRestored()
{
	// BaseItem의 경우 후처리 안함
	// Child Class에서 Override 예정
}





bool AItem::IsGameplayItemInputBlocked() const
{
	if (!IsValid(Character)) return true;
	const UInventorySystemComponent* Inventory = Character->GetInventorySystemComponent();
	return !IsValid(Inventory) || Inventory->IsGameplayItemInputBlocked();
}

void AItem::OnGameplayItemInputBlockChanged(bool bBlocked)
{
	// Derived held items may cancel an active action, but must never fire on block.
}
