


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
#include "EngineUtils.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/CapsuleComponent.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif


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

void AItem::HoldMontageAtEnd(UAnimInstance* AnimInstance, const UAnimMontage* Montage)
{
	if (!IsValid(AnimInstance) || !IsValid(Montage)) return;
	if (FAnimMontageInstance* Instance = AnimInstance->GetActiveInstanceForMontage(Montage)) Instance->bEnableAutoBlendOut = false;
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
	LowItemImage = ItemData->LowItemImage;
}

FText AItem::GetItemDisplayName() const
{
	const FText Name = StaticEnum<EItemName>()->GetDisplayNameTextByValue(static_cast<int64>(ItemName));
	// Packaged builds have no DisplayName metadata and return the raw value name, such as ItemName_GasMask.
	FString RawName = Name.ToString();
	return RawName.RemoveFromStart(TEXT("ItemName_")) ? FText::FromString(FName::NameToDisplayString(RawName, false)) : Name;
}

UTexture2D* AItem::GetInventoryImage() const
{
	if (IsDepleted()) return DepletedItemImage.Get();
	return IsRunningLow() && LowItemImage ? LowItemImage.Get() : ItemImage;
}

bool AItem::HasSpareBattery() const
{
	const UInventorySystemComponent* Inventory = IsValid(Character) ? Character->GetInventorySystemComponent() : nullptr;
	return IsValid(Inventory) && Inventory->HasFlashlightBattery();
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

EDataValidationResult AItem::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult Result = Super::IsDataValid(Context);
	if (!ItemID.IsNone() && ItemName != EItemName::ItemName_None) return Result;
	Context.AddError(NSLOCTEXT("Item", "MissingIdentity", "ItemID 또는 ItemName이 비어 있어 줍거나 저장할 수 없습니다."));
	return EDataValidationResult::Invalid;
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
	AItemPickUp* Pickup = OwningPool->SpawnFromPool(PickupClass, FindDropLocation(), Character->GetActorRotation(), true);
	if (!IsValid(Pickup)) return false;
	// The size is known only now.
	Pickup->SetActorLocation(FindFreeDropLocation(*Pickup, Pickup->GetActorLocation()), false, nullptr, ETeleportType::TeleportPhysics);

	// The pickup owns a snapshot, never a live inventory actor or a stale pooled pointer.
	const int32 ThrowableAmmo = IsA(AThrowableWeapon::StaticClass()) ? GetItemNum() : INDEX_NONE;
	Pickup->SetDroppedItemState(Snapshot, ThrowableAmmo);
	if (const AWeapon* Weapon = Cast<AWeapon>(this)) Pickup->SetDroppedWeaponAmmo(Weapon->GetTotalAmmo(), Weapon->GetLeftAmmoInCurrentMag());
	return true;
}

FVector AItem::FindDropLocation() const
{
	constexpr float DropDistance = 100.f;
	constexpr float SweepRadius = 15.f;
	constexpr float GroundTraceDepth = 500.f;

	// 플레이어가 지나갈 수 없는 곳에는 놓지 않도록 플레이어와 같은 채널로 검사한다.
	const FVector Origin = Character->GetActorLocation();
	const ECollisionChannel Channel = Character->GetCapsuleComponent()->GetCollisionObjectType();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ItemDropLocation), false, this);
	Params.AddIgnoredActor(Character);
	UWorld* World = GetWorld();
	// 다른 픽업의 감지 영역이 검사를 막지 않게 한다.
	for (TActorIterator<AItemPickUp> It(World); It; ++It) Params.AddIgnoredActor(*It);

	FVector Location = Origin + Character->GetActorForwardVector() * DropDistance;
	FHitResult Hit;
	if (World->SweepSingleByChannel(Hit, Origin, Location, FQuat::Identity, Channel, FCollisionShape::MakeSphere(SweepRadius), Params))
		Location = Hit.bStartPenetrating ? Origin : Hit.Location;

	// 앞쪽에 바닥이 없으면 발밑에 놓고, 발밑에도 없으면(무중력, 공중) 높이를 유지한다.
	const FVector Down(0.f, 0.f, -GroundTraceDepth);
	for (const FVector& Start : { Location, Origin })
	{
		if (World->LineTraceSingleByChannel(Hit, Start, Start + Down, Channel, Params) && !Hit.bStartPenetrating) return Hit.ImpactPoint;
	}
	return Location;
}

FVector AItem::FindFreeDropLocation(const AItemPickUp& Pickup, const FVector& DropLocation) const
{
	constexpr double Reach = 150.0;       // From the player, so that dropped items stay close.
	constexpr double Step = 10.0;
	constexpr double MaxHeightStep = 30.0; // Not down a ledge or onto a table.
	constexpr double SweepRadius = 15.0;

	TArray<const AItemPickUp*> Others;
	for (TActorIterator<AItemPickUp> It(GetWorld()); It; ++It)
	{
		if (*It != &Pickup && !It->IsHidden() && !It->IsDead() && FVector::DistSquared(It->GetActorLocation(), DropLocation) < FMath::Square(1000.0)) Others.Add(*It);
	}
	const auto IsFree = [&](const FVector& Location)
	{
		return !Others.ContainsByPredicate([&](const AItemPickUp* Other) { return Pickup.WouldOverlapPickup(Location, *Other); });
	};
	if (IsFree(DropLocation)) return DropLocation;

	const FVector Origin = Character->GetActorLocation();
	const ECollisionChannel Channel = Character->GetCapsuleComponent()->GetCollisionObjectType();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ItemDropLocation), false, this);
	Params.AddIgnoredActor(Character);
	for (TActorIterator<AItemPickUp> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);

	const auto FindFloor = [&](const FVector& Location, FVector& OutFloor)
	{
		FHitResult Hit;
		const FVector Start(Location.X, Location.Y, FMath::Max(Origin.Z, DropLocation.Z));
		const FVector End(Location.X, Location.Y, DropLocation.Z - MaxHeightStep);
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, Channel, Params) || Hit.bStartPenetrating) return false;
		OutFloor = Hit.ImpactPoint;
		return FMath::Abs(OutFloor.Z - DropLocation.Z) <= MaxHeightStep;
	};
	// Without a floor below the first place (zero gravity, in the air) the height is kept.
	FVector Floor;
	const bool bOnFloor = FindFloor(DropLocation, Floor);

	TArray<FVector> Places;
	const int32 Count = FMath::CeilToInt32(2.0 * Reach / Step);
	for (int32 X = -Count; X <= Count; ++X)
	{
		for (int32 Y = -Count; Y <= Count; ++Y)
		{
			const FVector Place = DropLocation + FVector(X * Step, Y * Step, 0.0);
			if (FVector::DistSquared2D(Place, Origin) <= FMath::Square(Reach)) Places.Add(Place);
		}
	}
	Places.Sort([&](const FVector& A, const FVector& B) { return FVector::DistSquared2D(A, DropLocation) < FVector::DistSquared2D(B, DropLocation); });

	const FBox ItemBox = Pickup.GetItemBox();
	for (const FVector& Place : Places)
	{
		// The height changes little, so most places are ruled out without a trace.
		if (!IsFree(Place)) continue;
		FHitResult Hit;
		const FVector Above(Place.X, Place.Y, Origin.Z);
		if (GetWorld()->SweepSingleByChannel(Hit, Origin, Above, FQuat::Identity, Channel, FCollisionShape::MakeSphere(SweepRadius), Params)) continue;
		FVector Location = Place;
		if (bOnFloor && (!FindFloor(Place, Location) || !IsFree(Location))) continue;

		// Not into a wall or furniture beside it. Starts above the floor, which may be uneven.
		FBox Body = ItemBox;
		Body.Min.Z = FMath::Max(Body.Min.Z, 5.0);
		Body.Max.Z = FMath::Max(Body.Max.Z, Body.Min.Z + 2.0);
		const FQuat Rotation = Pickup.GetActorQuat();
		if (GetWorld()->OverlapBlockingTestByChannel(Location + Rotation.RotateVector(Body.GetCenter()), Rotation, Channel, FCollisionShape::MakeBox(Body.GetExtent()), Params)) continue;
		return Location;
	}
	return DropLocation;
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
		LowItemImage = nullptr;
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
