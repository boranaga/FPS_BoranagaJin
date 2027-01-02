// Fill out your copyright notice in the Description page of Project Settings.


#include "Items/InventorySystemComponent.h"
#include "Items/Item.h"
#include "Items/InventorySlot.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Items/Weapons/WeaponLightAttachmentItem.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Items/BatteryItem.h"
#include "Items/FlashlightItem.h"
#include "Animations/PlayerCharacterAnimInstance.h"
#include "Items/HeadgearItem.h"
#include "Items/NightVisionItem.h"
#include "SaveSystem/QuickSlotSaveData.h"
#include "Misc/EnumRange.h"
#include "Templates/UnrealTemplate.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"

#include "Items/Weapons/WeaponName.h"

#include "ObjectPoolSubsystem.h"


#include "Kismet/GameplayStatics.h"

#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputActionValue.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"

UInventorySystemComponent::UInventorySystemComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UInventorySystemComponent::BeginPlay()
{
	Super::BeginPlay();
	PlayerOwner = Cast<ACharacterPlayer>(GetOwner());

	InitInventory();

	if (!IsValid(PlayerOwner))
	{
		UE_LOG(LogTemp, Error, TEXT("UInventorySystemComponent must be owned by ACharacterPlayer. Owner: %s"), *GetNameSafe(GetOwner()));
		return;
	}
	// 빙의가 BeginPlay보다 늦으면 ACharacterPlayer::PossessedBy가 연결한다.
	BindPlayerInput(Cast<APlayerController>(PlayerOwner->GetController()));

	PlayerOwner->OnInventorySwapRequestedDelegate.AddUObject(this, &UInventorySystemComponent::SwapItemInventorySlots);
	PlayerOwner->OnInventorySlotDropRequestedDelegate.AddUObject(this, &UInventorySystemComponent::DropItemInventorySlot);
	PlayerOwner->OnInventorySlotUseRequestedDelegate.AddUObject(this, &UInventorySystemComponent::UseItemInventorySlot);
	PlayerOwner->OnInventoryBatteryReplaceRequestedDelegate.AddUObject(this, &UInventorySystemComponent::ReplaceFlashlightBattery);

	PlayerOwner->OnThrowableWeaponEquipRequestedDelegate.AddUObject(this, &UInventorySystemComponent::EquipThrowableWeapon);
	PlayerOwner->OnThrowableWeaponInventoryUpdateRequestedDelegate.AddUObject(this, &UInventorySystemComponent::UpdateThrowableWeaponInventorySlots);
	//PlayerOwner->OnThrowableWeaponReleaseNotify.AddUObject(this, &UInventorySystemComponent::HandleThrowableWeaponReleaseNotify);
}

void UInventorySystemComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnbindPlayerInput();
	ClearPendingPickupEquip();
	Super::EndPlay(EndPlayReason);
}

void UInventorySystemComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	RefreshMovementInputBlock();
	UpdateGameplayItemInputRelease();
	UpdateLadderHands(DeltaTime);
	//CalculateScreenCenterWorldPositionAndDirection(ScreenCenterWorldLocation, ScreenCenterWorldDirection);
	CalculateTargetRightHandPosition();
	ValidateOffHandFlashlight();
}

#pragma region PlayerReference
void UInventorySystemComponent::BindPlayerInput(APlayerController* NewController)
{
	if (!IsValid(PlayerOwner) || !IsValid(NewController)) return;
	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(NewController->InputComponent);
	if (IsValid(Input) && BoundInputComponent.Get() == Input) return;
	UnbindPlayerInput();

	PlayerController = NewController;
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(NewController->GetLocalPlayer()))
	{
		// Set the priority of the mapping to 1, so that it overrides the Jump action with the Fire action when using touch input
		if (WeaponSystemMappingContext) Subsystem->AddMappingContext(WeaponSystemMappingContext, 1);
	}
	if (!IsValid(Input)) return;
	BoundInputComponent = Input;

	InputBindingHandles.Add(Input->BindActionValueLambda(FlashLightAction, ETriggerEvent::Started,
		[this](const FInputActionValue&) { HandleFlashLightAction(); }).GetHandle());
	if (NightVisionAction)
	{
		InputBindingHandles.Add(Input->BindActionValueLambda(NightVisionAction, ETriggerEvent::Started,
			[this](const FInputActionValue&) { HandleNightVisionAction(); }).GetHandle());
	}
	if (QuickMeleeAction)
	{
		InputBindingHandles.Add(Input->BindActionValueLambda(QuickMeleeAction, ETriggerEvent::Started, [this](const FInputActionValue&)
			{
				if (UPlayerMeleeComponent* Melee = IsValid(PlayerOwner) ? PlayerOwner->GetMeleeComponent() : nullptr) Melee->HandleQuickMeleePressed();
			}).GetHandle());
	}
	const UInputAction* SlotActions[] = { QuickSlot1Action, QuickSlot2Action, QuickSlot3Action, QuickSlot4Action, QuickSlot5Action, QuickSlot6Action };
	static_assert(UE_ARRAY_COUNT(SlotActions) == QuickSlotCount);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(SlotActions); ++Index)
	{
		if (!SlotActions[Index]) continue;
		InputBindingHandles.Add(Input->BindActionValueLambda(SlotActions[Index], ETriggerEvent::Started,
			[this, Index](const FInputActionValue&)
			{
				if (!IsGameplayItemInputBlocked()) SelectQuickSlot(Index);
			}).GetHandle());
	}
	InputBindingHandles.Add(Input->BindAction(QuickSlotScrollAction, ETriggerEvent::Triggered, this,
		&UInventorySystemComponent::HandleQuickSlotScroll).GetHandle());

	// 다시 빙의했을 때 이미 들고 있는 아이템의 입력을 연결한다. 장착 중이면 장착이 끝날 때 연결된다.
	for (AItem* Item : GetHeldItems())
	{
		if (!Item->IsEquipFinished()) continue;
		Item->ResetInputActionBinding();
		Item->SetInputActionBinding();
	}
}

void UInventorySystemComponent::UnbindPlayerInput()
{
	if (UEnhancedInputComponent* Input = BoundInputComponent.Get())
	{
		for (const uint32 Handle : InputBindingHandles) Input->RemoveBindingByHandle(Handle);
		for (AItem* Item : GetHeldItems()) Item->ResetInputActionBinding();
	}
	InputBindingHandles.Reset();
	BoundInputComponent.Reset();

	if (IsValid(PlayerController))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			if (WeaponSystemMappingContext) Subsystem->RemoveMappingContext(WeaponSystemMappingContext);
		}
	}
	PlayerController = nullptr;
}

void UInventorySystemComponent::HandleUnpossessed()
{
	// 누르고 있던 입력의 해제 이벤트를 받을 수 없으므로 진행 중인 동작을 먼저 멈춘다.
	NotifyEquippedItemInputBlockChanged(true);
	UnbindPlayerInput();
}

TArray<AItem*> UInventorySystemComponent::GetHeldItems() const
{
	TArray<AItem*> Items;
	if (IsValid(CurrItem)) Items.Add(CurrItem);
	if (bOffHandFlashlightActive && IsValid(CurrFlashLightItem)) Items.AddUnique(CurrFlashLightItem);
	return Items;
}

bool UInventorySystemComponent::WriteInventorySaveData(TArray<FInventorySlotSaveData>& OutSaveData, EInventoryName InventoryName) const
{
	const TArray<FInventorySlot>* Inventory = GetInventoryConst(InventoryName);
	if (!Inventory) return false;
	OutSaveData.Reset();
	if (InventoryName == EInventoryName::Headgear && Inventory->Num() != HeadgearSlotCount) return false;
	OutSaveData.Reserve(Inventory->Num());
	bool bAllSaved = true;
	for (const FInventorySlot& RuntimeSlot : *Inventory)
	{
		FInventorySlotSaveData& SavedSlot = OutSaveData.AddDefaulted_GetRef();
		SavedSlot.MaxStackCount = RuntimeSlot.MaxStackCount;
		if (RuntimeSlot.IsEmpty())
		{
			if (RuntimeSlot.ItemNum != 0 || RuntimeSlot.Item.Get() != nullptr)
			{
				bAllSaved = false;
				SavedSlot.Count = -1; // Invalid marker: prevents a silent successful save.
			}
			continue;
		}
		AItem* Item = RuntimeSlot.GetItem();
		const bool bInvalidHeadgear = InventoryName == EInventoryName::Headgear &&
			(!IsValid(Item) || !Item->IsA(AHeadgearItem::StaticClass()) || RuntimeSlot.GetStackItemNum() != 1);
		if (bInvalidHeadgear || !IsValid(Item) || !Item->WriteItemSaveData(SavedSlot.Item))
		{
			SavedSlot.Item.Reset();
			bAllSaved = false;
			UE_LOG(LogTemp, Error, TEXT("Failed to save inventory item."));
			continue;
		}
		SavedSlot.Item.ItemNum = RuntimeSlot.GetStackItemNum();
	}
	return bAllSaved;
}

bool UInventorySystemComponent::CanRestoreInventory(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName InventoryName) const
{
	TArray<FItemInstanceSaveData> ResolvedItems;
	return ResolveInventorySaveData(SaveData, InventoryName, ResolvedItems);
}

bool UInventorySystemComponent::ResolveInventorySaveData(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName InventoryName,
	TArray<FItemInstanceSaveData>& OutItems) const
{
	const bool bHeadgearCategory = InventoryName == EInventoryName::Headgear;
	if (bHeadgearCategory && SaveData.Num() > HeadgearSlotCount) return false;
	OutItems.Reset();
	OutItems.SetNum(SaveData.Num());
	for (int32 Index = 0; Index < SaveData.Num(); ++Index)
	{
		if (SaveData[Index].IsEmpty()) continue;
		FItemInstanceSaveData& ItemData = OutItems[Index];
		if (!SaveData[Index].ResolveItem(ItemData))
		{
			UE_LOG(LogTemp, Error, TEXT("Invalid or heterogeneous saved stack at slot %d"), Index);
			return false;
		}
		UClass* Class = ItemData.ItemClass.LoadSynchronous();
		const AItem* Defaults = Class ? Cast<AItem>(Class->GetDefaultObject()) : nullptr;
		if (!IsValid(Defaults))
		{
			UE_LOG(LogTemp, Error, TEXT("Saved item class could not be loaded: %s"), *ItemData.ItemClass.ToString());
			return false;
		}
		const bool bThrowable = Defaults->IsA(AThrowableWeapon::StaticClass());
		const bool bMelee = Defaults->IsA(AMeleeWeapon::StaticClass());
		const AWeapon* Weapon = Cast<AWeapon>(Defaults);
		bool bCategoryMatches = false;
		switch (InventoryName)
		{
		case EInventoryName::PrimaryWeapon:   bCategoryMatches = Weapon && Weapon->GetQuickSlotType() == EQuickSlotType::PrimaryWeapon; break;
		case EInventoryName::SecondaryWeapon: bCategoryMatches = Weapon && Weapon->GetQuickSlotType() == EQuickSlotType::SecondaryWeapon; break;
		case EInventoryName::ThrowableWeapon: bCategoryMatches = bThrowable; break;
		case EInventoryName::MeleeWeapon:     bCategoryMatches = bMelee; break;
		case EInventoryName::Headgear:        bCategoryMatches = Defaults->IsA(AHeadgearItem::StaticClass()) && ItemData.ItemNum == 1; break;
		default:                              bCategoryMatches = !Weapon && !bThrowable && !bMelee; break;
		}
		if (!bCategoryMatches)
		{
			UE_LOG(LogTemp, Error, TEXT("Saved item %s does not belong to its inventory"), *GetNameSafe(Class));
			return false;
		}
		// Old throwable arrays could contain the same launcher many times. Ammo is in its serialized state.
		if (bThrowable && !SaveData[Index].Item.IsValid()) ItemData.ItemNum = 1;
		const int32 Limit = !bHeadgearCategory && FInventorySlot::CanRepresentStack(Defaults)
			? FMath::Max(FInventorySlot().MaxStackCount, SaveData[Index].MaxStackCount) : 1;
		if (ItemData.ItemNum <= 0 || ItemData.ItemNum > Limit)
		{
			UE_LOG(LogTemp, Error, TEXT("Saved stack exceeds capacity at slot %d"), Index);
			return false;
		}
	}
	return true;
}

bool UInventorySystemComponent::RestoreInventoryFromSaveData(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName InventoryName)
{
	const auto Fail = [this]() { bInventoryRestoreSucceeded = false; return false; };
	TArray<FInventorySlot>* Inventory = GetInventory(InventoryName);
	if (!Inventory || !IsValid(PlayerOwner)) return Fail();
	const bool bHeadgearCategory = InventoryName == EInventoryName::Headgear;
	if (bEquipmentTransactionInProgress) return Fail();
	TGuardValue<bool> HeadgearGuard(bEquipmentTransactionInProgress, bHeadgearCategory);

	// Validate the serialized shape before discarding the current inventory.
	TArray<FItemInstanceSaveData> ResolvedItems;
	if (!ResolveInventorySaveData(SaveData, InventoryName, ResolvedItems)) return Fail();
	const int32 StackLimit = FInventorySlot().MaxStackCount;

	const int32 RequiredSlots = InventoryName == EInventoryName::PrimaryWeapon
		? FMath::Max(MaxPrimaryWeaponSlotsCount, 2)
		: InventoryName == EInventoryName::SecondaryWeapon ? FMath::Max(MaxSecondaryWeaponSlotsCount, 1)
		: InventoryName == EInventoryName::Item ? FMath::Max(MaxItemSlotsCount, 0)
		: InventoryName == EInventoryName::MeleeWeapon ? MeleeWeaponSlotCount
		: bHeadgearCategory ? HeadgearSlotCount : FMath::Max(MaxThrowableWeaponSlotsCount, 0);
	TArray<FInventorySlot> StagedInventory;
	StagedInventory.SetNum(FMath::Max(SaveData.Num(), RequiredSlots));
	if (bHeadgearCategory) StagedInventory[0].MaxStackCount = 1;
	bool bAllRestored = true;
	for (int32 Index = 0; Index < SaveData.Num(); ++Index)
	{
		FInventorySlot& Slot = StagedInventory[Index];
		const FItemInstanceSaveData& SavedItem = ResolvedItems[Index];
		// 저장된 최대치 대신 현재 최대치를 쓴다. 최대치가 줄었더라도 이미 가지고 있던 수량은 유지한다.
		Slot.MaxStackCount = bHeadgearCategory ? 1 : FMath::Max(StackLimit, SavedItem.ItemNum);
		if (!SavedItem.IsValid()) continue;
		AItem* Item = CreateRuntimeItemFromSaveData(SavedItem);
		const bool bFirearmCategory = InventoryName == EInventoryName::PrimaryWeapon || InventoryName == EInventoryName::SecondaryWeapon;
		AWeapon* Weapon = Cast<AWeapon>(Item);
		const bool bWrongCategory = bFirearmCategory && (!IsValid(Weapon) ||
			Weapon->GetQuickSlotType() != (InventoryName == EInventoryName::PrimaryWeapon ? EQuickSlotType::PrimaryWeapon : EQuickSlotType::SecondaryWeapon));
		if (!IsValid(Item) || bWrongCategory || (bHeadgearCategory && !Item->IsA(AHeadgearItem::StaticClass())) || !Slot.AddItem(Item, SavedItem.ItemNum))
		{
			if (IsValid(Item)) Item->DeactivateItem();
			bAllRestored = false;
		}
	}

	// Attachment is part of the headgear restore transaction. Preserve the old slot on failure.
	if (bAllRestored && bHeadgearCategory)
	{
		AHeadgearItem* Previous = GetEquippedHeadgear();
		AHeadgearItem* Incoming = Cast<AHeadgearItem>(StagedInventory[0].GetItem());
		if (Incoming)
		{
			if (IsValid(Previous)) Previous->Unequip(PlayerOwner);
			if (!TryAttachHeadgear(Incoming))
			{
				RestorePreviousHeadgear(Previous);
				bAllRestored = false;
			}
		}
	}

	if (!bAllRestored)
	{
		for (FInventorySlot& Slot : StagedInventory)
		{
			if (AItem* Item = Slot.GetItem()) Item->DeactivateItem();
			Slot.ClearSlot();
		}
		UE_LOG(LogTemp, Error, TEXT("Inventory restore aborted; existing category preserved."));
		if (bHeadgearCategory) NotifyHeadgearInventoryChanged();
		return Fail();
	}
	ClearInventoryForRestore(*Inventory);
	*Inventory = MoveTemp(StagedInventory);
	if (bHeadgearCategory)
	{
		NotifyHeadgearInventoryChanged();
		return true;
	}
	switch (InventoryName)
	{
	case EInventoryName::Item: PlayerOwner->OnInventoryCreatedDelegate.Broadcast(Inventory->Num()); break;
	case EInventoryName::PrimaryWeapon: PlayerOwner->OnPrimaryWeaponInventoryCreatedDelegate.Broadcast(Inventory->Num()); break;
	case EInventoryName::SecondaryWeapon: PlayerOwner->OnSecondaryWeaponInventoryCreatedDelegate.Broadcast(Inventory->Num()); break;
	case EInventoryName::ThrowableWeapon: PlayerOwner->OnThrowableWeaponInventoryCreatedDelegate.Broadcast(Inventory->Num()); break;
	default: break;
	}

	// Rebuild quick-slot references to the new representatives.
	for (int32 Index = 0; Index < Inventory->Num(); ++Index)
	{
		AItem* Item = (*Inventory)[Index].GetItem();
		if (!IsValid(Item)) continue;
		EQuickSlotType SlotType;
		if (InventoryName == EInventoryName::PrimaryWeapon) SlotType = EQuickSlotType::PrimaryWeapon;
		else if (InventoryName == EInventoryName::SecondaryWeapon) SlotType = EQuickSlotType::SecondaryWeapon;
		else if (InventoryName == EInventoryName::ThrowableWeapon) SlotType = EQuickSlotType::ThrowableWeapon;
		else if (InventoryName == EInventoryName::MeleeWeapon) SlotType = EQuickSlotType::MeleeWeapon;
		else if (AFlashlightItem* Light = Cast<AFlashlightItem>(Item))
		{
			if (IsValid(CurrFlashLightItem)) continue;
			CurrFlashLightItem = Light;
			SlotType = EQuickSlotType::Flashlight;
		}
		else continue;
		const int32 QuickIndex = FindEmptyQuickSlot(SlotType);
		if (QuickIndex != INDEX_NONE) RegisterQuickSlot(QuickIndex, InventoryName, Index);
	}
	NotifyInventoryRestored();
	return bAllRestored;
}

AItem* UInventorySystemComponent::CreateRuntimeItemFromSaveData(const FItemInstanceSaveData& SaveData)
{
	if (!SaveData.IsValid() || !IsValid(PlayerOwner) || !IsValid(GetWorld())) return nullptr;
	TSubclassOf<AItem> ItemClass = SaveData.ItemClass.LoadSynchronous();
	if (!ItemClass) return nullptr;
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (!IsValid(Pool)) return nullptr;
	AItem* Item = nullptr;
	AItem* Existing = SaveData.InstanceID.IsValid() ? Cast<AItem>(Pool->FindActorByInstanceIDFromPool(SaveData.InstanceID, ItemClass)) : nullptr;
	const bool bAlreadyOwned = OwnsInventoryItem(Existing);
	if (IsValid(Existing) && !Existing->IsActiveInPool() && !bAlreadyOwned)
		Item = Cast<AItem>(Pool->GetActorFromAvailablePool(Existing, PlayerOwner->GetActorLocation(), PlayerOwner->GetActorRotation()));
	if (!IsValid(Item))
		Item = Pool->SpawnFromPool(ItemClass, PlayerOwner->GetActorLocation(), PlayerOwner->GetActorRotation(), true);
	if (!IsValid(Item)) return nullptr;
	Item->InitItem(PlayerOwner, nullptr);
	FItemInstanceSaveData State = SaveData;
	if (IsValid(Existing) && Existing != Item) State.InstanceID = FGuid::NewGuid();
	if (!Item->LoadItemSaveData(State))
	{
		Item->DeactivateItem();
		return nullptr;
	}
	return Item;
}

void UInventorySystemComponent::ClearInventoryForRestore(TArray<FInventorySlot>& TargetInventory)
{
	TSet<AItem*> UniqueItems;
	for (FInventorySlot& Slot : TargetInventory)
	{
		if (IsValid(Slot.Item.Get())) UniqueItems.Add(Slot.Item.Get());
		Slot.ClearSlot();
	}
	TargetInventory.Reset();
	for (AItem* Item : UniqueItems) ReleaseItemReferences(Item, false);
	SynchronizeQuickSlots();
	for (AItem* Item : UniqueItems)
		if (IsValid(Item)) Item->DeactivateItem();
}

void UInventorySystemComponent::ReleaseItemReferences(AItem* Item, bool bUnequip)
{
	if (!IsValid(Item)) return;
	if (AHeadgearItem* Headgear = Cast<AHeadgearItem>(Item))
	{
		// ClearInventoryForRestore has already detached the owning slot reference.
		if (Headgear->IsEquipped()) Headgear->Unequip(PlayerOwner);
	}
	const bool bWasCurrent = CurrItem == Item;
	if (NextItem == Item) NextItem = nullptr;
	if (StowedItem == Item) StowedItem = nullptr;
	if (CarriedFlashlight.Get() == Item || CarriedWeaponLight.IsValid()) StopCarriedLights();
	if (EquippedQuickSlotItem.Get() == Item) EquippedQuickSlotItem.Reset();
	if (CurrWeapon == Item || CurrFlashLightItem.Get() == Item)
		if (bOffHandFlashlightActive) DisableOffHandFlashlight();
	if (bWasCurrent) CurrItem = nullptr;
	if (CurrWeapon == Item)
	{
		if (bUnequip && bWasCurrent && IsValid(PlayerOwner)) CurrWeapon->UnequipWeapon_Legacy(PlayerOwner);
		if (CurrWeapon == Item) { CurrWeapon = nullptr; CurrWeaponIdx = INDEX_NONE; }
	}
	else if (CurrFlashLightItem.Get() == Item)
	{
		if (bUnequip && (CurrFlashLightItem->IsEquipped() || CurrFlashLightItem->IsEquipping()) && IsValid(PlayerOwner))
			CurrFlashLightItem->Unequip(PlayerOwner);
		if (CurrFlashLightItem.Get() == Item) CurrFlashLightItem = nullptr;
		// 풀로 돌아가면 해제 타이머가 취소되므로 예약된 전환을 여기서 이어 간다.
		if (bUnequip && bWasCurrent) SwitchToNextItem();
	}
	else if (bUnequip && bWasCurrent && IsValid(PlayerOwner)) Item->Unequip(PlayerOwner);
	if (CurrThrowableWeapon == Item)
	{
		CurrThrowableWeapon = nullptr;
		CurrThrowableWeaponIdx = INDEX_NONE;
	}
	if (ControllingWeapon == Item) ControllingWeapon = nullptr;
}

void UInventorySystemComponent::NotifyInventoryRestored()
{
	//RefreshLegacyWeaponInventoryView();
	SynchronizeQuickSlots();
	if (!IsValid(PlayerOwner)) { return; }
	PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	NotifyWeaponInventoriesChanged();
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	// Do not re-equip here: callers may still be restoring another inventory.
}


void UInventorySystemComponent::RestoreEquippedQuickSlot(int32 QuickSlotIndex)
{
	if (!bInventoryRestoreSucceeded) return;
	if (!IsQuickSlotSelectable(QuickSlotIndex))
	{
		CurrentQuickSlotIndex = INDEX_NONE;
	}
	else
	{
		SelectQuickSlot(QuickSlotIndex);
	}
}

void UInventorySystemComponent::WriteQuickSlotSaveData(TArray<FQuickSlotSaveData>& OutQuickSlots, int32& OutSelectedIndex) const
{
	OutQuickSlots.Reset();
	for (int32 Index = 0; Index < QuickSlotInventory.Num(); ++Index)
	{
		const FQuickSlot& Slot = QuickSlotInventory[Index];
		int32 SourceIndex = INDEX_NONE;
		if (!IsItemInSourceInventory(Slot.SourceInventory, Slot.GetItem(), SourceIndex)) continue;

		FQuickSlotSaveData& Saved = OutQuickSlots.AddDefaulted_GetRef();
		Saved.QuickSlotIndex = Index;
		Saved.SourceInventory = Slot.SourceInventory;
		Saved.SourceSlotIndex = SourceIndex;
	}

	const AItem* HeldItem = IsValid(NextItem) ? NextItem : CurrItem;
	if (bHandsStowed && IsValid(StowedItem)) HeldItem = StowedItem;
	if (!IsValid(HeldItem)) HeldItem = PendingPickupEquip.Get();
	if (!IsItemInQuickSlots(HeldItem, OutSelectedIndex)) OutSelectedIndex = CurrentQuickSlotIndex;
}

void UInventorySystemComponent::RestoreQuickSlots(const TArray<FQuickSlotSaveData>& SavedQuickSlots)
{
	if (!bInventoryRestoreSucceeded || !IsValid(PlayerOwner)) return;

	ClearPendingPickupEquip();
	for (FQuickSlot& Slot : QuickSlotInventory) { Slot.Clear(); }
	CurrentQuickSlotIndex = INDEX_NONE;

	for (const FQuickSlotSaveData& Saved : SavedQuickSlots)
	{
		if (!RegisterQuickSlot(Saved.QuickSlotIndex, Saved.SourceInventory, Saved.SourceSlotIndex))
		{
			UE_LOG(LogTemp, Warning, TEXT("Saved quick slot %d could not be restored."), Saved.QuickSlotIndex);
			continue;
		}
		if (AFlashlightItem* Light = Cast<AFlashlightItem>(QuickSlotInventory[Saved.QuickSlotIndex].GetItem()))
		{
			CurrFlashLightItem = Light;
		}
	}
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
}

// -------- Split firearm inventory helpers --------
TArray<FInventorySlot>* UInventorySystemComponent::GetWeaponInventoryForType(EQuickSlotType SlotType)
{
	if (SlotType == EQuickSlotType::PrimaryWeapon) { return &PrimaryWeaponInventory; }
	if (SlotType == EQuickSlotType::SecondaryWeapon) { return &SecondaryWeaponInventory; }
	return nullptr;
}

const TArray<FInventorySlot>* UInventorySystemComponent::GetWeaponInventoryForType(EQuickSlotType SlotType) const
{
	if (SlotType == EQuickSlotType::PrimaryWeapon) { return &PrimaryWeaponInventory; }
	if (SlotType == EQuickSlotType::SecondaryWeapon) { return &SecondaryWeaponInventory; }
	return nullptr;
}

void UInventorySystemComponent::NotifyWeaponInventoriesChanged()
{
	if (IsValid(PlayerOwner))
	{
		PlayerOwner->OnPrimaryWeaponInventoryUpdated.Broadcast(PrimaryWeaponInventory);
		PlayerOwner->OnSecondaryWeaponInventoryUpdated.Broadcast(SecondaryWeaponInventory);
	}
	OnMeleeWeaponInventoryChanged.Broadcast(MeleeWeaponInventory);
}

bool UInventorySystemComponent::FindOwnedWeapon(
	const AItemPickUp& Pickup, AWeapon*& OutWeapon, EInventoryName& OutInventory, int32& OutIndex) const
{
	OutWeapon = nullptr;
	OutIndex = INDEX_NONE;
	const EInventoryName Types[] = { EInventoryName::PrimaryWeapon, EInventoryName::SecondaryWeapon };
	for (const EInventoryName Type : Types)
	{
		const TArray<FInventorySlot>* Inventory = GetInventoryConst(Type);
		if (!Inventory) { continue; }
		const int32 Index = FindMatchingSlot(*Inventory, Pickup);
		if (Inventory->IsValidIndex(Index))
		{
			AWeapon* Found = Cast<AWeapon>((*Inventory)[Index].GetItem());
			if (IsValid(Found))
			{
				OutWeapon = Found;
				OutInventory = Type;
				OutIndex = Index;
				return true;
			}
		}
	}
	return false;
}

bool UInventorySystemComponent::ResolveInventoryName(FName Name, EInventoryName& OutType) const
{
	if (Name == TEXT("ItemInventory")) { OutType = EInventoryName::Item; return true; }
	if (Name == TEXT("PrimaryWeaponInventory")) { OutType = EInventoryName::PrimaryWeapon; return true; }
	if (Name == TEXT("SecondaryWeaponInventory")) { OutType = EInventoryName::SecondaryWeapon; return true; }
	if (Name == TEXT("ThrowableWeaponInventory")) { OutType = EInventoryName::ThrowableWeapon; return true; }
	if (Name == TEXT("MeleeWeaponInventory")) { OutType = EInventoryName::MeleeWeapon; return true; }
	if (Name == TEXT("HeadgearInventory")) { OutType = EInventoryName::Headgear; return true; }
	return false;
}

void UInventorySystemComponent::RefreshCurrentWeaponIndex()
{
	CurrWeaponIdx = INDEX_NONE;
	if (!IsValid(CurrWeapon)) { return; }
	for (EInventoryName Type : { EInventoryName::PrimaryWeapon, EInventoryName::SecondaryWeapon })
	{
		int32 FoundIndex = INDEX_NONE;
		if (IsItemInSourceInventory(Type, CurrWeapon, FoundIndex))
		{
			CurrWeaponInventory = Type;
			CurrWeaponIdx = FoundIndex;
			return;
		}
	}
}

int32 UInventorySystemComponent::GetCurrentWeaponIndex() const
{
	if (CurrWeaponIdx == INDEX_NONE) { return INDEX_NONE; }
	return CurrWeaponInventory == EInventoryName::SecondaryWeapon
		? PrimaryWeaponInventory.Num() + CurrWeaponIdx : CurrWeaponIdx;
}

const TArray<FInventorySlot>* UInventorySystemComponent::GetInventoryConst(EInventoryName InventoryName) const
{
	switch (InventoryName)
	{
	case EInventoryName::MeleeWeapon:     return &MeleeWeaponInventory;
	case EInventoryName::Item:            return &ItemInventory;
	case EInventoryName::PrimaryWeapon:   return &PrimaryWeaponInventory;
	case EInventoryName::SecondaryWeapon: return &SecondaryWeaponInventory;
	case EInventoryName::ThrowableWeapon: return &ThrowableWeaponInventory;
	case EInventoryName::Headgear:        return &HeadgearInventory;
	default:                             return nullptr;
	}
}


TArray<FInventorySlot>* UInventorySystemComponent::GetInventory(EInventoryName InventoryName)
{
	switch (InventoryName)
	{
	case EInventoryName::MeleeWeapon:     return &MeleeWeaponInventory;
	case EInventoryName::Item:            return &ItemInventory;
	case EInventoryName::PrimaryWeapon:   return &PrimaryWeaponInventory;
	case EInventoryName::SecondaryWeapon: return &SecondaryWeaponInventory;
	case EInventoryName::ThrowableWeapon: return &ThrowableWeaponInventory;
	case EInventoryName::Headgear:        return &HeadgearInventory;
	default:                             return nullptr;
	}
}

int32 UInventorySystemComponent::GetItemNumByID(FName ItemID) const
{
	if (ItemID.IsNone()) return 0;

	int64 TotalItemNum = 0;
	for (const FInventorySlot& Slot : ItemInventory)
	{
		if (!Slot.IsEmpty() && Slot.ItemID == ItemID)
		{
			// Num() is a display quantity; use the actual base stack quantity.
			TotalItemNum += Slot.GetStackItemNum();
			if (TotalItemNum >= MAX_int32) return MAX_int32;
		}
	}
	return static_cast<int32>(TotalItemNum);
}

bool UInventorySystemComponent::TryConsumeOneItemByID(FName ItemID, bool bNotifyInventory)
{
	if (bEquipmentTransactionInProgress) return false;
	if (!IsValid(PlayerOwner) || ItemID.IsNone()) return false;

	for (int32 SlotIndex = 0; SlotIndex < ItemInventory.Num(); ++SlotIndex)
	{
		const FInventorySlot& Slot = ItemInventory[SlotIndex];
		if (Slot.IsEmpty() || Slot.ItemID != ItemID) continue;

		// This is a quest-item transfer, not UseItem or Drop.
		// Reuse the existing stack removal, equipment cleanup and pool return.
		// Publish QuickSlot changes together with the inventory, not mid-transaction.
		if (!RemoveItemAtSlot(ItemInventory, SlotIndex, 1, false)) return false;

		if (bNotifyInventory) NotifyItemInventoryChanged();
		return true;
	}
	return false;
}

void UInventorySystemComponent::NotifyItemInventoryChanged()
{
	if (!IsValid(PlayerOwner)) return;
	PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	if (IsValid(PlayerOwner))
	{
		PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	}
}

void UInventorySystemComponent::InitInventory()
{
	ItemInventory.SetNum(FMath::Max(MaxItemSlotsCount, 0));
	PrimaryWeaponInventory.SetNum(FMath::Max(MaxPrimaryWeaponSlotsCount, 2));
	SecondaryWeaponInventory.SetNum(FMath::Max(MaxSecondaryWeaponSlotsCount, 1));
	ThrowableWeaponInventory.SetNum(FMath::Max(MaxThrowableWeaponSlotsCount, 0));
	MeleeWeaponInventory.SetNum(MeleeWeaponSlotCount);
	HeadgearInventory.SetNum(HeadgearSlotCount);
	HeadgearInventory[0].ClearSlot();
	HeadgearInventory[0].MaxStackCount = 1;

	for (FInventorySlot& Slot : ItemInventory) { Slot.ClearSlot(); }
	for (FInventorySlot& Slot : PrimaryWeaponInventory) { Slot.ClearSlot(); }
	for (FInventorySlot& Slot : SecondaryWeaponInventory) { Slot.ClearSlot(); }
	for (FInventorySlot& Slot : ThrowableWeaponInventory) { Slot.ClearSlot(); }
	for (FInventorySlot& Slot : MeleeWeaponInventory) { Slot.ClearSlot(); }

	CurrWeaponIdx = INDEX_NONE;
	CurrWeaponInventory = EInventoryName::PrimaryWeapon;
	InitQuickSlotInventory();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			InitInventoryUITimerHandle, this,
			&UInventorySystemComponent::InitInventoryUI, 1.0f, false);
	}
}

bool UInventorySystemComponent::AddItem(TArray<FInventorySlot>& TargetInventory, AItem* NewItem, bool bIsStackable, int32 AddCount)
{
	if (bEquipmentTransactionInProgress) return false;
	if (&TargetInventory == &HeadgearInventory) return false; // Use the equipment transaction API.
	if (!IsValid(NewItem) || NewItem->GetItemName() == EItemName::ItemName_None || AddCount <= 0) return false;
	for (FInventorySlot& Slot : TargetInventory)
		if (Slot.GetItem() == NewItem) return bIsStackable && Slot.AddStack(AddCount);
	// Do not transfer an actor already owned by another inventory.
	if (OwnsInventoryItem(NewItem)) return false;
	if (bIsStackable)
	{
		for (FInventorySlot& Slot : TargetInventory)
		{
			if (Slot.CanStackWith(NewItem, AddCount) && Slot.AddStack(AddCount))
			{
				// Ownership of a redundant incoming runtime actor is transferred on success.
				NewItem->DeactivateItem();
				return true;
			}
		}
	}
	for (FInventorySlot& Slot : TargetInventory)
		if (Slot.IsEmpty() && Slot.AddItem(NewItem, AddCount)) return true;
	return false;
}

EPickupResult UInventorySystemComponent::AddItemFromPickUp(AItemPickUp* Pickup, int32 AddCount)
{
	if (!IsValid(Pickup) || !IsValid(PlayerOwner) || Pickup->GetItemName() == EItemName::ItemName_None || AddCount <= 0) return EPickupResult::Failed;
	const TSubclassOf<AItem> ItemClass = Pickup->GetItemClass();
	const AItem* Defaults = ItemClass ? ItemClass.GetDefaultObject() : nullptr;
	if (!IsValid(Defaults) || Defaults->IsA(AWeapon::StaticClass()) || Defaults->IsA(AThrowableWeapon::StaticClass()) || Defaults->IsA(AMeleeWeapon::StaticClass())) return EPickupResult::Failed;
	const bool bStackable = Pickup->IsStackable();
	if (bStackable)
	{
		for (FInventorySlot& Slot : ItemInventory)
		{
			// Check the entire quantity before committing. No spawn for an existing stack.
			if (Slot.CanStack(Pickup->GetItemName(), AddCount) && Slot.Item->GetClass() == ItemClass.Get() &&
				Slot.ItemID == Pickup->GetItemID())
			{
				if (!Slot.AddStack(AddCount)) return EPickupResult::Failed;
				Pickup->ClearItemLink();
				return EPickupResult::Stored;
			}
		}
	}
	else if (AddCount != 1) return EPickupResult::Failed;

	int32 FreeIndex = INDEX_NONE;
	for (int32 Index = 0; Index < ItemInventory.Num(); ++Index)
	{
		if (ItemInventory[Index].IsEmpty() && AddCount <= FMath::Max(1, ItemInventory[Index].MaxStackCount))
		{
			FreeIndex = Index; break;
		}
	}
	if (FreeIndex == INDEX_NONE) return EPickupResult::InventoryFull;
	AItem* NewItem = Pickup->SpawnItem(PlayerOwner);
	if (!IsValid(NewItem)) return EPickupResult::Failed;
	if (NewItem->GetItemName() != Pickup->GetItemName() || !ItemInventory[FreeIndex].AddItem(NewItem, AddCount))
	{
		NewItem->DeactivateItem();
		return EPickupResult::Failed;
	}
	if (AFlashlightItem* Light = Cast<AFlashlightItem>(NewItem))
	{
		if (!IsValid(CurrFlashLightItem))
		{
			CurrFlashLightItem = Light;
			const int32 QuickIndex = FindEmptyQuickSlot(EQuickSlotType::Flashlight);
			if (QuickIndex != INDEX_NONE && RegisterQuickSlot(QuickIndex, EInventoryName::Item, FreeIndex))
				AutoEquipPickup(QuickIndex);
		}
	}
	return EPickupResult::Stored;
}

EPickupResult UInventorySystemComponent::AddWeaponFromPickUp(AItemPickUp* NewItemPickUp, int32 AddCount)
{
	if (!IsValid(NewItemPickUp) || !IsValid(PlayerOwner) ||
		NewItemPickUp->GetItemName() == EItemName::ItemName_None || AddCount != 1)
	{
		return EPickupResult::Failed;
	}

	// Duplicate weapon pickups replenish ammo in either category; they do not
	// occupy an additional slot (matches the original implementation).
	AWeapon* ExistingWeapon = nullptr;
	EInventoryName ExistingInventory = EInventoryName::PrimaryWeapon;
	int32 ExistingIndex = INDEX_NONE;
	if (FindOwnedWeapon(*NewItemPickUp, ExistingWeapon, ExistingInventory, ExistingIndex))
	{
		// A dropped gun stays in the world; only the ammo that fits is moved to the owned gun.
		if (NewItemPickUp->HasDroppedItemState())
		{
			const int32 Available = NewItemPickUp->GetRecoverableAmmo();
			if (Available <= 0) return EPickupResult::AlreadyOwnedWeapon;
			const int32 Added = ExistingWeapon->AddAmmoUpToMax(Available);
			if (Added <= 0) return EPickupResult::AmmoFull;
			NewItemPickUp->TakeRecoverableAmmo(Added);
			return EPickupResult::AmmoRecovered;
		}
		return ExistingWeapon->AddAmmo(NewItemPickUp->GetAmmo()) ? EPickupResult::Stored : EPickupResult::AmmoFull;
	}

	// Classify from the class defaults so that a full inventory is rejected before
	// spawning an actor. QuickSlotType is only configured in Blueprint defaults.
	const TSubclassOf<AItem> WeaponClass = NewItemPickUp->GetItemClass();
	const AWeapon* WeaponDefaults = WeaponClass ? Cast<AWeapon>(WeaponClass.GetDefaultObject()) : nullptr;
	if (!IsValid(WeaponDefaults)) { return EPickupResult::Failed; }

	const EQuickSlotType WeaponType = WeaponDefaults->GetQuickSlotType();
	TArray<FInventorySlot>* Target = GetWeaponInventoryForType(WeaponType);
	if (!Target)
	{
		UE_LOG(LogTemp, Warning, TEXT("Pickup rejected: weapon has neither Primary nor Secondary QuickSlotType"));
		return EPickupResult::Failed;
	}

	const int32 FreeIndex = FindEmptySlot(*Target);
	if (FreeIndex == INDEX_NONE) { return EPickupResult::WeaponSlotsFull; }

	AItem* SpawnedItem = NewItemPickUp->SpawnItem(PlayerOwner);
	AWeapon* NewWeapon = Cast<AWeapon>(SpawnedItem);
	if (!IsValid(NewWeapon) || NewWeapon->GetQuickSlotType() != WeaponType ||
		!(*Target)[FreeIndex].AddItem(NewWeapon, 1))
	{
		if (IsValid(SpawnedItem)) SpawnedItem->DeactivateItem();
		return EPickupResult::Failed;
	}

	const EInventoryName SourceName = (WeaponType == EQuickSlotType::PrimaryWeapon)
		? EInventoryName::PrimaryWeapon : EInventoryName::SecondaryWeapon;
	const int32 QuickIndex = FindEmptyQuickSlot(WeaponType);
	if (QuickIndex != INDEX_NONE && RegisterQuickSlot(QuickIndex, SourceName, FreeIndex))
	{
		AutoEquipPickup(QuickIndex);
	}

	// The pickup inventory transaction publishes the updated inventory snapshots.
	return EPickupResult::Stored;
}


EPickupResult UInventorySystemComponent::AddThrowableWeaponFromPickUp(AItemPickUp* Pickup, int32 AddCount)
{
	if (!IsValid(Pickup) || !IsValid(PlayerOwner) || Pickup->GetItemName() == EItemName::ItemName_None || AddCount != 1) return EPickupResult::Failed;
	const int32 ExistingIndex = FindMatchingSlot(ThrowableWeaponInventory, *Pickup);
	if (ThrowableWeaponInventory.IsValidIndex(ExistingIndex))
	{
		FInventorySlot& Slot = ThrowableWeaponInventory[ExistingIndex];
		AThrowableWeapon* Launcher = Cast<AThrowableWeapon>(Slot.GetItem());
		if (!IsValid(Launcher) || Launcher->GetClass() != Pickup->GetItemClass().Get()) return EPickupResult::Failed;
		// The launcher is a single item; throwable projectiles are its ammunition.
		// Never add a second stack count on top of AddAmmo.
		if (!Launcher->AddAmmoFromPickup(Pickup->GetAmmo())) return EPickupResult::AmmoFull;
		Slot.SynchronizeItemNum();
		Pickup->ClearItemLink();
		return EPickupResult::Stored;
	}
	const int32 FreeIndex = FindEmptySlot(ThrowableWeaponInventory);
	if (FreeIndex == INDEX_NONE) return EPickupResult::ThrowableSlotsFull;
	AItem* SpawnedItem = Pickup->SpawnItem(PlayerOwner);
	AThrowableWeapon* Launcher = Cast<AThrowableWeapon>(SpawnedItem);
	if (!IsValid(Launcher) ||
		(!Pickup->HasDroppedItemState() && (Pickup->GetAmmo() <= 0 || !Launcher->SetAmmoForPickup(Pickup->GetAmmo()))) ||
		!ThrowableWeaponInventory[FreeIndex].AddItem(Launcher, 1))
	{
		if (IsValid(SpawnedItem)) SpawnedItem->DeactivateItem();
		return EPickupResult::Failed;
	}
	const int32 QuickIndex = FindEmptyQuickSlot(EQuickSlotType::ThrowableWeapon);
	if (QuickIndex != INDEX_NONE && RegisterQuickSlot(QuickIndex, EInventoryName::ThrowableWeapon, FreeIndex))
		AutoEquipPickup(QuickIndex);
	return EPickupResult::Stored;
}

EPickupResult UInventorySystemComponent::AddMeleeWeaponFromPickUp(AItemPickUp* Pickup, int32 AddCount)
{
	if (!IsValid(Pickup) || !IsValid(PlayerOwner) || Pickup->GetItemName() == EItemName::ItemName_None || AddCount != 1) return EPickupResult::Failed;
	if (FindMatchingSlot(MeleeWeaponInventory, *Pickup) != INDEX_NONE) return EPickupResult::AlreadyOwnedWeapon;
	const int32 FreeIndex = FindEmptySlot(MeleeWeaponInventory);
	if (FreeIndex == INDEX_NONE) return EPickupResult::MeleeSlotFull;
	AItem* SpawnedItem = Pickup->SpawnItem(PlayerOwner);
	if (!IsValid(SpawnedItem) || !SpawnedItem->IsA(AMeleeWeapon::StaticClass()) || !MeleeWeaponInventory[FreeIndex].AddItem(SpawnedItem, 1))
	{
		if (IsValid(SpawnedItem)) SpawnedItem->DeactivateItem();
		return EPickupResult::Failed;
	}
	const int32 QuickIndex = FindEmptyQuickSlot(EQuickSlotType::MeleeWeapon);
	if (QuickIndex != INDEX_NONE && RegisterQuickSlot(QuickIndex, EInventoryName::MeleeWeapon, FreeIndex)) AutoEquipPickup(QuickIndex);
	return EPickupResult::Stored;
}

bool UInventorySystemComponent::RemoveItem(TArray<FInventorySlot>& TargetInventory, EItemName ItemName, int32 RemoveCount)
{
	if (ItemName == EItemName::ItemName_None || RemoveCount <= 0)
	{
		return false;
	}

	const int32 SlotIndex = FindItemSlot(TargetInventory, ItemName);

	if (SlotIndex == INDEX_NONE)
	{
		return false;
	}

	return RemoveItemAtSlot(TargetInventory, SlotIndex, RemoveCount);
}

bool UInventorySystemComponent::RemoveItemAtSlot(TArray<FInventorySlot>& TargetInventory, int32 SlotIndex, int32 RemoveCount, bool bNotifyQuickSlot)
{
	if (bEquipmentTransactionInProgress) return false;
	if (&TargetInventory == &HeadgearInventory) return false; // Never consume equipped headgear.
	if (!TargetInventory.IsValidIndex(SlotIndex) || RemoveCount <= 0) return false;
	FInventorySlot& Slot = TargetInventory[SlotIndex];
	AItem* Item = Slot.GetItem();
	if (!IsValid(Item) || !Slot.RemoveItems(RemoveCount)) return false;
	if (Slot.IsEmpty())
	{
		ReleaseItemReferences(Item, true);
		SynchronizeQuickSlotsInternal(bNotifyQuickSlot);
		if (IsValid(Item)) Item->DeactivateItem();
	}
	return true;
}

bool UInventorySystemComponent::SwapSlots(TArray<FInventorySlot>& TargetInventory, int32 FromIndex, int32 ToIndex)
{
	if (&TargetInventory == &HeadgearInventory) return false;
	if (!IsValidSlotIndex(TargetInventory, FromIndex) || !IsValidSlotIndex(TargetInventory, ToIndex))
	{
		return false;
	}

	if (FromIndex == ToIndex)
	{
		return false;
	}

	TargetInventory.Swap(FromIndex, ToIndex);
	return true;
}

bool UInventorySystemComponent::IsValidSlotIndex(TArray<FInventorySlot>& TargetInventory, int32 SlotIndex) const
{
	return TargetInventory.IsValidIndex(SlotIndex);
}

int32 UInventorySystemComponent::FindItemSlot(const TArray<FInventorySlot>& TargetInventory, EItemName ItemName) const
{
	for (int32 i = 0; i < TargetInventory.Num(); ++i)
	{
		if (TargetInventory[i].IsSameItem(ItemName))
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 UInventorySystemComponent::FindMatchingSlot(const TArray<FInventorySlot>& TargetInventory, const AItemPickUp& Pickup) const
{
	// EItemName은 다른 클래스가 함께 쓸 수 있으므로 ItemID로 비교한다.
	const FName ItemID = Pickup.GetItemID();
	if (ItemID.IsNone()) return FindItemSlot(TargetInventory, Pickup.GetItemName());
	return TargetInventory.IndexOfByPredicate([ItemID](const FInventorySlot& Slot) { return !Slot.IsEmpty() && Slot.ItemID == ItemID; });
}

int32 UInventorySystemComponent::FindEmptySlot(const TArray<FInventorySlot>& TargetInventory) const
{
	for (int32 i = 0; i < TargetInventory.Num(); ++i)
	{
		if (TargetInventory[i].IsEmpty())
		{
			return i;
		}
	}
	return INDEX_NONE;
}

int32 UInventorySystemComponent::GetOccupiedSlotCount(const TArray<FInventorySlot>& TargetInventory) const
{
	int32 OccupiedCount = 0;
	for (const FInventorySlot& Slot : TargetInventory)
	{
		if (!Slot.IsEmpty())
		{
			++OccupiedCount;
		}
	}
	return OccupiedCount;
}

const TArray<FInventorySlot>& UInventorySystemComponent::GetInventorySlots() const
{
	return ItemInventory;
}

void UInventorySystemComponent::InitInventoryUI()
{
	if (!IsValid(PlayerOwner)) { return; }
	PlayerOwner->OnInventoryCreatedDelegate.Broadcast(ItemInventory.Num());
	PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	PlayerOwner->OnThrowableWeaponInventoryCreatedDelegate.Broadcast(ThrowableWeaponInventory.Num());
	PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	PlayerOwner->OnPrimaryWeaponInventoryCreatedDelegate.Broadcast(PrimaryWeaponInventory.Num());
	PlayerOwner->OnPrimaryWeaponInventoryUpdated.Broadcast(PrimaryWeaponInventory);
	PlayerOwner->OnSecondaryWeaponInventoryCreatedDelegate.Broadcast(SecondaryWeaponInventory.Num());
	PlayerOwner->OnSecondaryWeaponInventoryUpdated.Broadcast(SecondaryWeaponInventory);

	NotifyWeaponInventoriesChanged();
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	NotifyHeadgearInventoryChanged();
}


void UInventorySystemComponent::SwapItemInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex)
{
	const bool bSucceeded = TrySwapItemInventorySlots(InventoryName, FromIndex, ToIndex);
	OnInventoryOperationResolved.Broadcast(bSucceeded);
}

bool UInventorySystemComponent::TrySwapItemInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex)
{
	if (bEquipmentTransactionInProgress) return false;
	if (FromIndex == ToIndex)
	{
		return false;
	}

	EInventoryName Type = EInventoryName::Item;
	if (!ResolveInventoryName(InventoryName, Type))
	{
		return false;
	}

	int32 LocalFrom = FromIndex;
	int32 LocalTo = ToIndex;
	EInventoryName ResolvedType = Type;

	TArray<FInventorySlot>* Inventory = GetInventory(ResolvedType);
	if (!Inventory ||
		!Inventory->IsValidIndex(LocalFrom) ||
		!Inventory->IsValidIndex(LocalTo))
	{
		return false;
	}

	// Capture bindings before swapping. The primary inventory's two slots
	// have corresponding QuickSlots (0 and 1). Keep their fixed slot metadata.
	struct FPrimaryBinding
	{
		TWeakObjectPtr<AItem> Item;
		int32 SourceIndex = INDEX_NONE;
	};

	FPrimaryBinding Before[2];

	bool bRemapPrimaryQuickSlots =
		ResolvedType == EInventoryName::PrimaryWeapon &&
		LocalFrom >= 0 && LocalFrom < 2 &&
		LocalTo >= 0 && LocalTo < 2 &&
		QuickSlotInventory.IsValidIndex(0) &&
		QuickSlotInventory.IsValidIndex(1) &&
		QuickSlotInventory[0].SlotType == EQuickSlotType::PrimaryWeapon &&
		QuickSlotInventory[1].SlotType == EQuickSlotType::PrimaryWeapon &&
		QuickSlotInventory[0].SourceInventory == EInventoryName::PrimaryWeapon &&
		QuickSlotInventory[1].SourceInventory == EInventoryName::PrimaryWeapon;

	if (bRemapPrimaryQuickSlots)
	{
		for (int32 QuickIndex = 0; QuickIndex < 2; ++QuickIndex)
		{
			AItem* RegisteredItem = QuickSlotInventory[QuickIndex].GetItem();
			if (!IsValid(RegisteredItem))
			{
				continue;
			}

			int32 SourceIndex = INDEX_NONE;
			if (!IsItemInSourceInventory(
				EInventoryName::PrimaryWeapon, RegisteredItem, SourceIndex) ||
				SourceIndex < 0 || SourceIndex >= 2)
			{
				// If a registration does not refer to either mirrored source
				// slot, leave all registrations in actor-following mode.
				bRemapPrimaryQuickSlots = false;
				break;
			}

			Before[QuickIndex].Item = RegisteredItem;
			Before[QuickIndex].SourceIndex = SourceIndex;
		}
	}

	const int32 PreviousSelectedIndex = CurrentQuickSlotIndex;
	TWeakObjectPtr<AItem> PreviouslySelectedItem;
	if (QuickSlotInventory.IsValidIndex(PreviousSelectedIndex))
	{
		PreviouslySelectedItem = QuickSlotInventory[PreviousSelectedIndex].GetItem();
	}

	if (!SwapSlots(*Inventory, LocalFrom, LocalTo))
	{
		return false;
	}

	if (bRemapPrimaryQuickSlots)
	{
		// Do NOT call ClearQuickSlot() or RegisterQuickSlot() here: those
		// helpers alter selection and may broadcast intermediate UI states.
		// Clear() preserves SlotType and SourceInventory.
		QuickSlotInventory[0].Clear();
		QuickSlotInventory[1].Clear();

		for (const FPrimaryBinding& OldBinding : Before)
		{
			AItem* RegisteredItem = OldBinding.Item.Get();
			if (!IsValid(RegisteredItem))
			{
				continue;
			}

			const int32 NewSourceIndex =
				OldBinding.SourceIndex == LocalFrom ? LocalTo :
				OldBinding.SourceIndex == LocalTo ? LocalFrom :
				OldBinding.SourceIndex;

			// Primary source index 0 -> QuickSlot 0; index 1 -> QuickSlot 1.
			const int32 NewQuickIndex = NewSourceIndex;
			if (!QuickSlotInventory.IsValidIndex(NewQuickIndex) ||
				!IsQuickSlotCompatible(
					NewQuickIndex, EInventoryName::PrimaryWeapon, RegisteredItem))
			{
				continue;
			}

			FQuickSlot& Destination = QuickSlotInventory[NewQuickIndex];
			Destination.Item = RegisteredItem;
			Destination.SourceSlotIndex = NewSourceIndex;
			// Destination.SlotType / SourceInventory remain fixed.
		}

		// The highlight moves with the selected item, but neither Equip nor
		// Unequip is requested. Other categories' selections stay unchanged.
		if (PreviousSelectedIndex == 0 || PreviousSelectedIndex == 1)
		{
			CurrentQuickSlotIndex = INDEX_NONE;
			for (int32 QuickIndex = 0; QuickIndex < 2; ++QuickIndex)
			{
				if (PreviouslySelectedItem.IsValid() &&
					QuickSlotInventory[QuickIndex].GetItem() ==
					PreviouslySelectedItem.Get())
				{
					CurrentQuickSlotIndex = QuickIndex;
					break;
				}
			}
		}
	}

	// For Item/Throwable/Secondary (and non-mirrored primary slots), follow
	// the same actor and update its cached source index as before.
	SynchronizeQuickSlots();
	RefreshCurrentWeaponIndex();

	if (IsValid(CurrThrowableWeapon))
	{
		int32 FoundIndex = INDEX_NONE;
		if (IsItemInSourceInventory(EInventoryName::ThrowableWeapon, CurrThrowableWeapon, FoundIndex))
		{
			CurrThrowableWeaponIdx = FoundIndex;
		}
		else
		{
			CurrThrowableWeaponIdx = INDEX_NONE;
		}
	}

	if (!IsValid(PlayerOwner))
	{
		return true;
	}

	if (ResolvedType == EInventoryName::Item)
	{
		PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	}
	else if (ResolvedType == EInventoryName::ThrowableWeapon)
	{
		PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	}
	else
	{
		NotifyWeaponInventoriesChanged();
	}

	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	return true;
}


void UInventorySystemComponent::DropItemInventorySlot(FName InventoryName, int32 SlotIndex)
{
	const bool bSucceeded = TryDropItemInventorySlot(InventoryName, SlotIndex);
	OnInventoryOperationResolved.Broadcast(bSucceeded);
}

bool UInventorySystemComponent::TryDropItemInventorySlot(FName InventoryName, int32 SlotIndex)
{
	if (bEquipmentTransactionInProgress) return false;
	if (!IsValid(PlayerOwner)) { return false; }

	EInventoryName Type = EInventoryName::Item;
	if (!ResolveInventoryName(InventoryName, Type)) { return false; }
	if (Type == EInventoryName::Headgear)
	{
		return SlotIndex == 0 && TryDropEquippedHeadgear();
	}
	int32 LocalIndex = SlotIndex;

	TArray<FInventorySlot>* Inventory = GetInventory(Type);
	if (!Inventory || !Inventory->IsValidIndex(LocalIndex) ||
		(*Inventory)[LocalIndex].IsEmpty())
	{
		return false;
	}

	FInventorySlot& Slot = (*Inventory)[LocalIndex];
	AItem* Item = Slot.GetItem();
	if (!IsValid(Item)) return false;
	// A busy held item cannot be dropped, and no firearm can be dropped while the held firearm is busy.
	if (IsValid(CurrItem) && CurrItem->IsBusy() && (CurrItem == Item || (GetHeldWeapon() && Item->IsA(AWeapon::StaticClass())))) return false;
	// World creation must succeed before changing inventory ownership or quantity.
	if (!Item->CreateDroppedItemPickUp()) return false;
	Slot.ClearSlot();
	ReleaseItemReferences(Item, true);
	SynchronizeQuickSlots();
	Item->DeactivateItem();
	RegisterRemainingItem(Type);

	if (Type == EInventoryName::Item)
	{
		PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	}
	else if (Type == EInventoryName::ThrowableWeapon)
	{
		PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	}
	else
	{
		NotifyWeaponInventoriesChanged();
	}
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	return true;
}


void UInventorySystemComponent::RegisterRemainingItem(EInventoryName InventoryName)
{
	if (InventoryName == EInventoryName::Item)
	{
		if (!IsValid(CurrFlashLightItem)) FindFlashLightInInventory();
		return;
	}
	if (InventoryName != EInventoryName::ThrowableWeapon) return;
	const int32 QuickIndex = FindEmptyQuickSlot(EQuickSlotType::ThrowableWeapon);
	const int32 SourceIndex = ThrowableWeaponInventory.IndexOfByPredicate([](const FInventorySlot& Slot) { return !Slot.IsEmpty(); });
	if (QuickIndex != INDEX_NONE && SourceIndex != INDEX_NONE) RegisterQuickSlot(QuickIndex, InventoryName, SourceIndex);
}

void UInventorySystemComponent::NotifyItemDepletionChanged(const AItem* Item)
{
	if (!IsValid(Item)) return;
	if (ItemInventory.ContainsByPredicate([Item](const FInventorySlot& Slot) { return Slot.Item.Get() == Item; }))
	{
		OnItemDepletionChanged.Broadcast(ItemInventory);
	}
	else if (Item == GetEquippedHeadgear())
	{
		OnHeadgearSlotChanged.Broadcast(GetHeadgearSlot());
	}
	else if (const AWeaponAttachmentItem* Attachment = Cast<AWeaponAttachmentItem>(Item); Attachment && OwnsInventoryItem(Attachment->GetMountedWeapon()))
	{
		NotifyWeaponInventoriesChanged();
	}
}

int32 UInventorySystemComponent::FindFlashlightBatterySlot() const
{
	return ItemInventory.IndexOfByPredicate([](const FInventorySlot& Slot)
	{
		const ABatteryItem* Battery = Slot.IsEmpty() ? nullptr : Cast<ABatteryItem>(Slot.GetItem());
		return IsValid(Battery) && Battery->HasCharge();
	});
}

void UInventorySystemComponent::ReplaceFlashlightBattery(FName InventoryName, int32 SlotIndex)
{
	const bool bSucceeded = TryReplaceFlashlightBattery(InventoryName, SlotIndex);
	OnInventoryOperationResolved.Broadcast(bSucceeded);
}

bool UInventorySystemComponent::TryReplaceFlashlightBattery(FName InventoryName, int32 SlotIndex)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner)) return false;
	EInventoryName Type = EInventoryName::Item;
	if (!ResolveInventoryName(InventoryName, Type) || Type == EInventoryName::ThrowableWeapon) return false;
	const TArray<FInventorySlot>& Slots = *GetInventoryConst(Type);
	AItem* Item = Slots.IsValidIndex(SlotIndex) ? Slots[SlotIndex].GetItem() : nullptr;
	if (!IsValid(Item) || !Item->NeedsBatteryReplacement()) return false;

	const int32 BatterySlot = FindFlashlightBatterySlot();
	if (BatterySlot == INDEX_NONE) return false;
	// 마지막 한 개를 소모하면 배터리 액터가 풀로 돌아가므로 충전량을 먼저 읽는다.
	const float Charge = CastChecked<ABatteryItem>(ItemInventory[BatterySlot].GetItem())->GetBatteryCharge();
	if (!RemoveItemAtSlot(ItemInventory, BatterySlot, 1, false)) return false;

	const bool bReplaced = Item->ReplaceBatteryByCharge(Charge);
	NotifyItemInventoryChanged();
	return bReplaced;
}

void UInventorySystemComponent::UseItemInventorySlot(FName InventoryName, int32 SlotIndex)
{
	const bool bSucceeded = TryUseItemInventorySlot(InventoryName, SlotIndex);
	OnInventoryOperationResolved.Broadcast(bSucceeded);
}

bool UInventorySystemComponent::TryUseItemInventorySlot(FName InventoryName, int32 SlotIndex)
{
	if (bEquipmentTransactionInProgress) return false;
	UE_LOG(LogTemp, Error, TEXT("void UInventorySystemComponent::UseItemInventorySlot(FName InventoryName, int32 SlotIndex)"));

	if (!IsValid(PlayerOwner)) { return false; }

	// 현재는 일반 아이템 인벤토리만 Use 처리
	if (InventoryName == FName(TEXT("HeadgearInventory")))
	{
		return SlotIndex == 0 && TryUnequipHeadgearToItemInventory();
	}
	if (InventoryName != FName(TEXT("ItemInventory")))
	{
		UE_LOG(LogTemp, Warning, TEXT("UseItemInventorySlot: Unsupported inventory: %s"), *InventoryName.ToString());
		return false;
	}

	if (!ItemInventory.IsValidIndex(SlotIndex))
	{
		UE_LOG(LogTemp, Warning, TEXT("UseItemInventorySlot: Invalid slot index: %d"), SlotIndex);
		return false;
	}

	FInventorySlot& TargetSlot = ItemInventory[SlotIndex];
	if (TargetSlot.IsEmpty()) { return false; }
	AItem* ItemToUse = TargetSlot.GetItem();

	if (!IsValid(ItemToUse))
	{
		UE_LOG(LogTemp, Warning, TEXT("UseItemInventorySlot: Item is invalid. SlotIndex: %d"), SlotIndex);
		return false;
	}

	// Headgear is equipment, not a consumable.
	if (ItemToUse->IsA(AHeadgearItem::StaticClass()))
	{
		return TryEquipHeadgearFromItemInventory(SlotIndex);
	}

	// 사용할 수 없는 상황이면 수량을 차감하지 않음
	const bool bUseSucceeded = ItemToUse->UseItem(PlayerOwner);
	if (!bUseSucceeded)
	{
		UE_LOG(LogTemp, Error, TEXT("UseItemInventorySlot: Use Item Failed!!!"));

		return false;
	}

	// 손전등처럼 계속 보유하는 아이템은 사용해도 수량이 줄지 않는다.
	if (!ItemToUse->IsConsumable()) { return true; }

	// 사용에 성공한 경우 한 개 제거
	if (!RemoveItemAtSlot(ItemInventory, SlotIndex, 1))
	{
		UE_LOG(LogTemp, Warning, TEXT("UseItemInventorySlot: Failed to remove item. SlotIndex: %d"), SlotIndex);
		return false;
	}

	// 인벤토리 UI 갱신
	PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);

	// 필요하다면 ToolWidget을 닫는 Delegate도 Broadcast
	// PlayerOwner->OnItemToolWidgetCloseRequestedDelegate.Broadcast();
	return true;
}

void UInventorySystemComponent::AutoEquipPickup(int32 QuickSlotIndex)
{
	// 먼저 주운 아이템의 장착이 예약되어 있으면 그대로 둔다.
	if (IsValid(CurrItem) || IsPickupEquipPending()) return;
	if (PickupAutoEquipDelay <= 0.f || !GetWorld())
	{
		SelectQuickSlot(QuickSlotIndex);
		return;
	}
	PendingPickupEquip = QuickSlotInventory[QuickSlotIndex].GetItem();
	GetWorld()->GetTimerManager().SetTimer(PendingPickupEquipTimer, this, &UInventorySystemComponent::EquipPendingPickup, PickupAutoEquipDelay, false);
}

void UInventorySystemComponent::EquipPendingPickup()
{
	if ((IsMovementInputBlockedNow() || bHandsStowed) && GetWorld())
	{
		// 다운이나 강제 이동이 끝날 때까지 기다린다.
		GetWorld()->GetTimerManager().SetTimer(PendingPickupEquipTimer, this, &UInventorySystemComponent::EquipPendingPickup, 0.1f, false);
		return;
	}
	const AItem* Item = PendingPickupEquip.Get();
	ClearPendingPickupEquip();
	int32 QuickSlotIndex = INDEX_NONE;
	if (!IsValid(CurrItem) && IsValid(Item) && IsItemInQuickSlots(Item, QuickSlotIndex)) SelectQuickSlot(QuickSlotIndex);
}

void UInventorySystemComponent::ClearPendingPickupEquip()
{
	PendingPickupEquip.Reset();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PendingPickupEquipTimer);
}

EPickupResult UInventorySystemComponent::TryStorePickup(AItemPickUp* Pickup, float AutoEquipDelay)
{
	TGuardValue<float> DelayGuard(PickupAutoEquipDelay, AutoEquipDelay);
	if (bEquipmentTransactionInProgress) return EPickupResult::Failed;
	// Only inventory mutations belong here. Detection/input/world actor lifetime
	// are handled by UInteractionComponent.
	if (!IsValid(Pickup) || !IsValid(PlayerOwner) || Pickup->IsDead() ||
		Pickup->GetItemName() == EItemName::ItemName_None)
	{
		return EPickupResult::Failed;
	}
	// ItemID가 없는 아이템은 저장할 수 없어, 하나만 있어도 게임 전체의 저장이 실패한다.
	if (!Pickup->IsMagazine() && Pickup->GetItemID().IsNone())
	{
		UE_LOG(LogTemp, Error, TEXT("Pickup rejected: %s has no ItemID"), *GetNameSafe(Pickup->GetItemClass()));
		return EPickupResult::Failed;
	}

	// Runtime class identifies headgear subclasses.
	const TSubclassOf<AItem> PickupClass = Pickup->GetItemClass();
	if (PickupClass && PickupClass->IsChildOf(AHeadgearItem::StaticClass()))
	{
		return AddHeadgearFromPickUp(Pickup, Pickup->GetItemNum());
	}

	if (PickupClass && PickupClass->IsChildOf(AWeaponAttachmentItem::StaticClass()))
	{
		const EPickupResult Result = AddItemFromPickUp(Pickup, Pickup->GetItemNum());
		if (Result != EPickupResult::Stored) return Result;
		NotifyItemInventoryChanged();
		return EPickupResult::Stored;
	}

	if (Pickup->IsMagazine())
	{
		return TryStoreMagazineAmmo(Pickup);
	}

	EPickupResult Result = EPickupResult::Failed;
	if (Pickup->IsWeapon())
	{
		Result = AddWeaponFromPickUp(Pickup, Pickup->GetItemNum());
		if (Result != EPickupResult::Stored && Result != EPickupResult::AmmoRecovered) { return Result; }
		SynchronizeQuickSlots();
		NotifyWeaponInventoriesChanged();
	}
	else if (Pickup->IsThrowableWeapon())
	{
		Result = AddThrowableWeaponFromPickUp(Pickup, Pickup->GetItemNum());
		if (Result != EPickupResult::Stored) { return Result; }
		SynchronizeQuickSlots();
		PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	}
	else if (Pickup->IsMeleeWeapon())
	{
		Result = AddMeleeWeaponFromPickUp(Pickup, Pickup->GetItemNum());
		if (Result != EPickupResult::Stored) { return Result; }
		SynchronizeQuickSlots();
		NotifyWeaponInventoriesChanged();
	}
	else
	{
		Result = AddItemFromPickUp(Pickup, Pickup->GetItemNum());
		if (Result != EPickupResult::Stored) { return Result; }
		SynchronizeQuickSlots();
		PlayerOwner->OnInventoryUpdatedDelegate.Broadcast(ItemInventory);
	}

	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	return Result;
}

EPickupResult UInventorySystemComponent::TryStoreMagazineAmmo(AItemPickUp* MagazinePickup)
{
	if (bEquipmentTransactionInProgress) return EPickupResult::Failed;
	if (!IsValid(MagazinePickup) || MagazinePickup->IsDead() ||
		!MagazinePickup->IsMagazine())
	{
		return EPickupResult::Failed;
	}

	AWeapon* Weapon = nullptr;
	EInventoryName FoundInventory = EInventoryName::PrimaryWeapon;
	int32 FoundIndex = INDEX_NONE;
	if (!FindOwnedWeapon(*MagazinePickup, Weapon, FoundInventory, FoundIndex))
	{
		return EPickupResult::NoMatchingWeapon;
	}

	if (!IsValid(Weapon) || !Weapon->AddAmmo(MagazinePickup->GetAmmo()))
	{
		return EPickupResult::AmmoFull;
	}

	NotifyWeaponInventoriesChanged();
	return EPickupResult::Stored;
}

void UInventorySystemComponent::ZoomIn(bool bZoomIn)
{
	bIsZoomIn = bZoomIn;
}

bool UInventorySystemComponent::IsWeaponModifyingCamFov()
{
	const AWeapon* Weapon = GetHeldWeapon();
	return Weapon && (Weapon->IsModifyingPlayerCamFov() || bIsZoomIn);
}

AWeapon* UInventorySystemComponent::GetHeldWeapon() const
{
	return IsValid(CurrWeapon) && CurrItem == CurrWeapon ? CurrWeapon : nullptr;
}

AThrowableWeapon* UInventorySystemComponent::GetHeldThrowableWeapon() const
{
	return IsValid(CurrThrowableWeapon) && CurrItem == CurrThrowableWeapon ? CurrThrowableWeapon : nullptr;
}

AMeleeWeapon* UInventorySystemComponent::GetHeldMeleeWeapon() const
{
	return IsValid(CurrItem) ? Cast<AMeleeWeapon>(CurrItem) : nullptr;
}

AMeleeWeapon* UInventorySystemComponent::GetOwnedMeleeWeapon() const
{
	return MeleeWeaponInventory.IsEmpty() ? nullptr : Cast<AMeleeWeapon>(MeleeWeaponInventory[0].GetItem());
}

#pragma region Aiming

void UInventorySystemComponent::SetRightHandToAimSocketOffset(FVector offset)
{
	RightHandToAimSocketOffset = offset;
}

FVector UInventorySystemComponent::CalculateScreenCenterWorldPositionAndDirection(FVector& OutWorldPosition, FVector& OutWorldDirection) const
{
	//APlayerController* PlayerController = GetWorld()->GetFirstPlayerController();
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return FVector::ZeroVector;
	}

	int32 ViewportX = 0, ViewportY = 0;
	PlayerController->GetViewportSize(ViewportX, ViewportY);
	if (ViewportX <= 0 || ViewportY <= 0) return FVector::ZeroVector;
	FVector2D ScreenCenter(ViewportX / 2.0f, ViewportY / 2.0f);
	FVector WorldPosition, WorldDirection;
	if (PlayerController->DeprojectScreenPositionToWorld(ScreenCenter.X, ScreenCenter.Y, WorldPosition, WorldDirection))
	{
		OutWorldPosition = WorldPosition;
		OutWorldDirection = WorldDirection;
		return WorldPosition + (WorldDirection * 15.0f); // TODO: 
	}

	return FVector::ZeroVector;
}

FVector UInventorySystemComponent::CalculateTargetRightHandPosition()
{
	if (!IsValid(PlayerOwner) || !IsValid(PlayerOwner->GetArmMesh())) return TargetRightHandWorldLocation;
	const FVector AimLocation = CalculateScreenCenterWorldPositionAndDirection(ScreenCenterWorldLocation, ScreenCenterWorldDirection);

	const FRotator MeshRotation = PlayerOwner->GetArmMesh()->GetComponentRotation();

	const FVector TargetRightHandLocation = AimLocation - MeshRotation.RotateVector(RightHandToAimSocketOffset);

	TargetRightHandWorldLocation = TargetRightHandLocation;

	return TargetRightHandLocation;
}

FTransform UInventorySystemComponent::GetWeaponAimSocketRelativeTransform()
{
	return FTransform();
}
#pragma endregion


#pragma region SwitchWeapon
bool UInventorySystemComponent::IsCurrentSkillWeaponTargeting()
{
	return GetCurrWeaponStateType() == EWeaponStateType::WeaponStateType_Waiting;
}
EWeaponStateType UInventorySystemComponent::GetCurrWeaponStateType() const
{
	const AWeapon* Weapon = GetHeldWeapon();
	return Weapon ? Weapon->GetCurrentState() : EWeaponStateType::WeaponStateType_None;
}

float UInventorySystemComponent::GetReloadMovementSpeedMultiplier() const
{
	const AWeapon* Weapon = GetHeldWeapon();
	return Weapon ? Weapon->GetReloadMovementSpeedMultiplier() : 1.f;
}

float UInventorySystemComponent::GetFiringMovementSpeedMultiplier() const
{
	const AWeapon* Weapon = GetHeldWeapon();
	if (Weapon) return Weapon->GetFiringMovementSpeedMultiplier();
	const AMeleeWeapon* Melee = GetHeldMeleeWeapon();
	return Melee ? Melee->GetMovementSpeedMultiplier() : 1.f;
}

void UInventorySystemComponent::HandleItemUnequipped(AItem* Item)
{
	// 왼손 손전등처럼 손에 든 아이템이 아니면 전환하지 않는다. 손에 든 아이템의 콜백이 전환한다.
	if (IsValid(CurrItem) && CurrItem != Item) return;
	if (ItemBeingStowed.Get() == Item) ItemBeingStowed.Reset();
	if (bHandsStowed)
	{
		// 사다리에 있는 동안에는 두 손을 비워 둔다. 내려오면 TakeOutStowedItem이 다시 꺼낸다.
		CurrItem = nullptr;
		NextItem = nullptr;
		return;
	}
	// 교체하는 동안 다음 아이템을 버렸다면 원래 들던 아이템을 다시 든다.
	if (!IsValid(NextItem) && CurrItem == Item && OwnsInventoryItem(Item))
	{
		NextItem = Item;
		IsItemInQuickSlots(Item, CurrentQuickSlotIndex);
	}
	SwitchToNextItem();
}

void UInventorySystemComponent::SwitchToNextItem()
{
	if (!IsValid(NextItem) || !IsValid(PlayerOwner)) { return; }
	AItem* ItemToEquip = NextItem;
	NextItem = nullptr;

	if (AWeapon* Weapon = Cast<AWeapon>(ItemToEquip))
	{
		CurrWeapon = Weapon;
		CurrThrowableWeapon = nullptr;
		CurrItem = Weapon;
		RefreshCurrentWeaponIndex();
	}
	else if (AThrowableWeapon* ThrowableWeapon = Cast<AThrowableWeapon>(ItemToEquip))
	{
		CurrThrowableWeapon = ThrowableWeapon;
		CurrItem = ThrowableWeapon;
		int32 Index = INDEX_NONE;
		CurrThrowableWeaponIdx = IsItemInSourceInventory(
			EInventoryName::ThrowableWeapon, ThrowableWeapon, Index) ? Index : INDEX_NONE;
	}
	else if (AFlashlightItem* Flashlight = Cast<AFlashlightItem>(ItemToEquip))
	{
		CurrFlashLightItem = Flashlight;
		CurrItem = Flashlight;
	}
	else
	{
		CurrItem = ItemToEquip;
	}
	ItemToEquip->Equip(PlayerOwner);
	EquippedQuickSlotItem = ItemToEquip;
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
}

EThrowableWeaponStateType UInventorySystemComponent::GetCurrThrowableWeaponStateType() const
{
	if (CurrThrowableWeapon) return CurrThrowableWeapon->GetCurrentState();
	else return EThrowableWeaponStateType::Idle;
}
void UInventorySystemComponent::SwitchToPreviousThrowableWeapon()
{
	if (!IsValid(CurrThrowableWeapon) || CurrThrowableWeapon->GetCurrentState() == EThrowableWeaponStateType::Switching
		|| CurrThrowableWeapon->GetCurrentState() == EThrowableWeaponStateType::Unequiped) {
		return;
	}
	if (ThrowableWeaponInventory.Num() > 1)
	{
		const int32 PrevIndex = CurrThrowableWeaponIdx;

		CurrThrowableWeaponIdx--;
		if (CurrThrowableWeaponIdx < 0)
		{
			CurrThrowableWeaponIdx = ThrowableWeaponInventory.Num() + CurrThrowableWeaponIdx;
		}
		ChangeThrowableWeapon(CurrThrowableWeaponIdx);

		//UE_LOG(LogTemp, Warning, TEXT("Broadcasting weapon switch: %d -> %d"), PrevIndex, CurrentThrowableWeaponIndex);
		//OnWeaponSwitched.Broadcast(PrevIndex, CurrentThrowableWeaponIndex);
	}
}
void UInventorySystemComponent::SwitchToNextThrowableWeapon()
{
	if (!IsValid(CurrThrowableWeapon) || CurrThrowableWeapon->GetCurrentState() == EThrowableWeaponStateType::Switching
		|| CurrThrowableWeapon->GetCurrentState() == EThrowableWeaponStateType::Unequiped) {
		return;
	}
	if (ThrowableWeaponInventory.Num() > 1)
	{
		const int32 PrevIndex = CurrThrowableWeaponIdx;

		CurrThrowableWeaponIdx = (CurrThrowableWeaponIdx + 1) % ThrowableWeaponInventory.Num();
		ChangeThrowableWeapon(CurrThrowableWeaponIdx);

		//UE_LOG(LogTemp, Warning, TEXT("Broadcasting weapon switch: %d -> %d"), PrevIndex, CurrentThrowableWeaponIndex);
		OnWeaponSwitched.Broadcast(PrevIndex, CurrThrowableWeaponIdx);
	}
}
void UInventorySystemComponent::SwitchToIndexThrowableWeapon(int32 idx)
{
	//if (CurrThrowableWeapon->GetCurrentState()->GetWeaponStateType() == EWeaponStateType::WeaponStateType_Switching
	//	|| CurrThrowableWeapon->GetCurrentState()->GetWeaponStateType() == EWeaponStateType::WeaponStateType_Unequipped) {
	//	return;
	//}
	//if (ThrowableWeaponInventory.IsValidIndex(idx) && CurrThrowableWeaponIdx != idx)
	//{
	//	const int32 PrevIndex = CurrThrowableWeaponIdx;
	//	CurrThrowableWeaponIdx = idx;
	//	ChangeWeapon(CurrThrowableWeaponIdx);

	//	UE_LOG(LogTemp, Warning, TEXT("Broadcasting weapon switch: %d -> %d"), PrevIndex, CurrThrowableWeaponIdx);
	//	OnWeaponSwitched.Broadcast(PrevIndex, CurrThrowableWeaponIdx);
	//}
}
//void UInventorySystemComponent::SwitchToOtherThrowableWeapon()
//{
//	//ThrowableWeaponInventory[CurrThrowableWeaponIdx]->SwitchWeapon(PlayerOwner, true);
//	//CurrThrowableWeapon = ThrowableWeaponInventory[CurrThrowableWeaponIdx];
//}
void UInventorySystemComponent::ChangeThrowableWeapon(int32 WeaponIndex)
{
	if (ThrowableWeaponInventory.IsValidIndex(WeaponIndex))
	{
		if (IsValid(CurrThrowableWeapon))
		{
			//CurrThrowableWeapon->SwitchWeapon(PlayerOwner, false);
			CurrThrowableWeapon->Unequip(PlayerOwner);
		}
	}
}
void UInventorySystemComponent::EquipThrowableWeapon(int32 WeaponIdx)
{
	UE_LOG(LogTemp, Error, TEXT("void UInventorySystemComponent::EquipThrowableWeapon(int32 WeaponIdx)"));

	if (!ThrowableWeaponInventory.IsValidIndex(WeaponIdx)) return;
	if (ThrowableWeaponInventory[WeaponIdx].IsEmpty()) return;
	// 교체가 거부될 상황이면 퀵슬롯 등록도 바꾸지 않는다.
	if (IsValid(CurrItem) && !IsValid(NextItem) && !CurrItem->CanBeUnequipped()) return;

	if (bOffHandFlashlightActive)
	{
		DisableOffHandFlashlight();
	}

	//-------------------------------

	//NextItem = ThrowableWeaponInventory[WeaponIdx].GetItem();

	//if (CurrItem)
	//{
	//	CurrItem->Unequip(PlayerOwner);
	//}
	//else
	//{
	//	NextItem->Equip(PlayerOwner);
	//}

	//-------------------------------
	ClearQuickSlot(3);
	RegisterQuickSlot(3, EInventoryName::ThrowableWeapon, WeaponIdx);
	SelectQuickSlot(3);
}

void UInventorySystemComponent::UpdateThrowableWeaponInventorySlots()
{
	if (!IsValid(PlayerOwner)) return;
	for (FInventorySlot& Slot : ThrowableWeaponInventory) Slot.SynchronizeItemNum();
	SynchronizeQuickSlots();
	PlayerOwner->OnThrowableWeaponInventoryUpdatedDelegate.Broadcast(ThrowableWeaponInventory);
	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
}
#pragma endregion

#pragma region Control
bool UInventorySystemComponent::TryTakeControl(AWeapon* NewWeapon)
{
	if (IsGameplayItemInputBlocked()) return false;
	AWeapon* HeldWeapon = GetHeldWeapon();
	if (!HeldWeapon)
	{
		ControllingWeapon = NewWeapon;
		return true;
	}
	else
	{
		EWeaponStateType CurrWeaponStateType = HeldWeapon->GetCurrentState();
		if (CurrWeaponStateType == EWeaponStateType::WeaponStateType_Idle) //TODO: 다른 state일 때 스킬 어떻게 작동해야 하는지
		{
			HeldWeapon->SetState(EWeaponStateType::WeaponStateType_Waiting);
			ControllingWeapon = NewWeapon;
			return true;
		}
		else
		{
			return false;
		}
	}
}
void UInventorySystemComponent::ReleaseControl()
{
	AWeapon* HeldWeapon = GetHeldWeapon();
	if (!HeldWeapon)
	{
		ControllingWeapon = nullptr;
	}
	else
	{
		EWeaponStateType CurrWeaponStateType = HeldWeapon->GetCurrentState();
		if (CurrWeaponStateType == EWeaponStateType::WeaponStateType_Waiting)
		{
			HeldWeapon->SetState(EWeaponStateType::WeaponStateType_Idle);
			ControllingWeapon = HeldWeapon;
		}
		else
		{
		}
	}
}
#pragma endregion

#pragma region FlashLight
void UInventorySystemComponent::HandleFlashLightAction()
{
	if (IsGameplayItemInputBlocked()) return;
	if (AWeapon* Weapon = Cast<AWeapon>(CurrItem); IsValid(Weapon) && Weapon->TryToggleMountedLight()) return;
	ToggleFlashLight();
}

void UInventorySystemComponent::ToggleFlashLight()
{
	UE_LOG(LogTemp, Warning, TEXT("void UInventorySystemComponent::ToggleFlashLight()"));

	if (!CurrFlashLightItem)
	{
		if (!FindFlashLightInInventory())
		{
			return;
		}
	}

	if (bOffHandFlashlightActive)
	{
		DisableOffHandFlashlight();
		return;
	}

	if (IsValid(CurrWeapon) && CurrItem == CurrWeapon && !CurrWeapon->IsTwoHandedWeapon())
	{
		// Do not fall through to the legacy QuickSlot replacement path for pistols.
		// A reload or weapon switch is not a valid time to enter dual-wield stance.
		TryEnableOffHandFlashlight();
		return;
	}

	if (CurrFlashLightItem->IsEquipped())
	{
		if (CurrWeapon)
		{
			int32 WeaponQuickSlotIdx = -1;
			if (IsItemInQuickSlots(CurrWeapon, WeaponQuickSlotIdx))
			{
				SelectQuickSlot(WeaponQuickSlotIdx);
			}
		}
		else
		{
			//TODO: 아무것도 장착하지 않은 상태가 필요한가?
		}
	}
	else
	{
		SelectQuickSlot(4);
	}
}
bool UInventorySystemComponent::FindFlashLightInInventory()
{
	int32 idx = FindItemSlot(ItemInventory, EItemName::ItemName_FlashLight);
	if (idx != INDEX_NONE)
	{
		if (AFlashlightItem* flashlight = Cast<AFlashlightItem>(ItemInventory[idx].GetItem()))
		{
			CurrFlashLightItem = Cast<AFlashlightItem>(flashlight);

			int32 QuickSlotIdx = FindEmptyQuickSlot(EQuickSlotType::Flashlight);
			RegisterQuickSlot(QuickSlotIdx, EInventoryName::Item, idx);

			return true;
		}
	}
	return false;
}

bool UInventorySystemComponent::TryEnableOffHandFlashlight()
{
	if (!IsValid(PlayerOwner) || !IsValid(CurrWeapon) || !IsValid(CurrFlashLightItem))
	{
		return false;
	}

	if (CurrItem != CurrWeapon
		|| CurrWeapon->IsTwoHandedWeapon()
		|| CurrWeapon->GetCurrentState() != EWeaponStateType::WeaponStateType_Idle)
	{
		return false;
	}

	// Change the gun first; an animation notify can now release the left hand.
	if (!CurrWeapon->SetGripMode(EWeaponGripMode::OneHanded))
	{
		return false;
	}

	bOffHandFlashlightActive = true;
	const UPlayerCharacterAnimInstance* PlayerAnim = Cast<UPlayerCharacterAnimInstance>(PlayerOwner->GetArmMesh()->GetAnimInstance());
	CurrFlashLightItem->EquipOffHand(PlayerOwner, OffHandFlashlightSocketName, OffHandFlashlightRelativeTransform,
		PlayerAnim ? PlayerAnim->GetAnimSettings().HarriesSettings : FHarriesSettings());
	return true;
}

void UInventorySystemComponent::DisableOffHandFlashlight()
{
	if (!bOffHandFlashlightActive)
	{
		return;
	}

	bOffHandFlashlightActive = false;

	// 장착이 끝나기 전에 취소해도 Unequip을 호출해야 남은 장착 타이머가 대체된다.
	if (IsValid(CurrFlashLightItem) && (CurrFlashLightItem->IsEquipped() || CurrFlashLightItem->IsEquipping()))
	{
		CurrFlashLightItem->Unequip(PlayerOwner);
	}

	if (IsValid(CurrWeapon))
	{
		CurrWeapon->SetGripMode(EWeaponGripMode::TwoHanded);
	}
}

void UInventorySystemComponent::ValidateOffHandFlashlight()
{
	if (!bOffHandFlashlightActive) { return; }

	// The light is only valid next to the one-handed weapon it was brought out with.
	if (!IsValid(PlayerOwner) || !IsValid(CurrWeapon) || CurrItem != CurrWeapon
		|| CurrWeapon->IsTwoHandedWeapon() || !IsValid(CurrFlashLightItem))
	{
		DisableOffHandFlashlight();
	}
}

bool UInventorySystemComponent::IsUsingFlashLight() const
{
	return IsValid(CurrFlashLightItem) && CurrItem == CurrFlashLightItem;
}
#pragma endregion

void UInventorySystemComponent::SynchronizeQuickSlots()
{
	SynchronizeQuickSlotsInternal(true);
}

void UInventorySystemComponent::SynchronizeQuickSlotsInternal(bool bNotifyQuickSlot)
{
	bool bChanged = false;
	const int32 BeforeSelection = CurrentQuickSlotIndex;

	for (int32 Index = 0; Index < QuickSlotInventory.Num(); ++Index)
	{
		FQuickSlot& Slot = QuickSlotInventory[Index];
		AItem* ReferencedItem = Slot.GetItem();
		int32 SourceIndex = INDEX_NONE;

		if (!IsValid(ReferencedItem) ||
			!IsQuickSlotCompatible(Index, Slot.SourceInventory, ReferencedItem) ||
			!IsItemInSourceInventory(Slot.SourceInventory, ReferencedItem, SourceIndex))
		{
			if (Slot.SourceSlotIndex != INDEX_NONE || IsValid(ReferencedItem))
			{
				Slot.Clear();
				bChanged = true;
			}
			if (CurrentQuickSlotIndex == Index && !IsValid(ReferencedItem))
			{
				CurrentQuickSlotIndex = INDEX_NONE;
			}
			else if (CurrentQuickSlotIndex == Index && SourceIndex == INDEX_NONE)
			{
				CurrentQuickSlotIndex = INDEX_NONE;
			}
			continue;
		}

		if (Slot.SourceSlotIndex != SourceIndex)
		{
			Slot.SourceSlotIndex = SourceIndex;
			bChanged = true;
		}
	}
	if (bNotifyQuickSlot && IsValid(PlayerOwner) && (bChanged || BeforeSelection != CurrentQuickSlotIndex))
	{
		PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);
	}
}


void UInventorySystemComponent::InitQuickSlotInventory()
{
	QuickSlotInventory.SetNum(QuickSlotCount);
	QuickSlotInventory[0].SlotType = EQuickSlotType::PrimaryWeapon;
	QuickSlotInventory[0].SourceInventory = EInventoryName::PrimaryWeapon;
	QuickSlotInventory[1].SlotType = EQuickSlotType::PrimaryWeapon;
	QuickSlotInventory[1].SourceInventory = EInventoryName::PrimaryWeapon;
	QuickSlotInventory[2].SlotType = EQuickSlotType::SecondaryWeapon;
	QuickSlotInventory[2].SourceInventory = EInventoryName::SecondaryWeapon;
	QuickSlotInventory[3].SlotType = EQuickSlotType::ThrowableWeapon;
	QuickSlotInventory[3].SourceInventory = EInventoryName::ThrowableWeapon;
	QuickSlotInventory[4].SlotType = EQuickSlotType::Flashlight;
	QuickSlotInventory[4].SourceInventory = EInventoryName::Item;
	QuickSlotInventory[MeleeQuickSlotIndex].SlotType = EQuickSlotType::MeleeWeapon;
	QuickSlotInventory[MeleeQuickSlotIndex].SourceInventory = EInventoryName::MeleeWeapon;

	for (FQuickSlot& Slot : QuickSlotInventory) { Slot.Clear(); }
	CurrentQuickSlotIndex = INDEX_NONE;
	EquippedQuickSlotItem.Reset();
}


const TArray<FInventorySlot>* UInventorySystemComponent::GetQuickSlotSourceInventory(EInventoryName InventoryName) const
{
	return InventoryName == EInventoryName::Headgear ? nullptr : GetInventoryConst(InventoryName);
}

bool UInventorySystemComponent::IsItemInSourceInventory(EInventoryName InventoryName, const AItem* Item, int32& OutSlotIndex) const
{
	OutSlotIndex = INDEX_NONE;
	if (!IsValid(Item)) { return false; }
	const TArray<FInventorySlot>* Inventory = GetQuickSlotSourceInventory(InventoryName);
	if (!Inventory) { return false; }

	for (int32 SlotIndex = 0; SlotIndex < Inventory->Num(); ++SlotIndex)
	{
		const FInventorySlot& Slot = (*Inventory)[SlotIndex];

		if (Slot.GetItem() == Item)
		{
			OutSlotIndex = SlotIndex;
			return true;
		}
	}

	return false;
}

bool UInventorySystemComponent::IsItemInQuickSlots(const AItem* Item, int32& OutSlotIndex) const
{
	OutSlotIndex = INDEX_NONE;
	if (!IsValid(Item)) { return false; }

	for (int32 SlotIndex = 0; SlotIndex < QuickSlotInventory.Num(); ++SlotIndex)
	{
		const FQuickSlot& Slot = QuickSlotInventory[SlotIndex];
		if (Slot.GetItem() == Item)
		{
			OutSlotIndex = SlotIndex;
			return true;
		}
	}
	return false;
}

bool UInventorySystemComponent::IsQuickSlotCompatible(
	int32 QuickSlotIndex, EInventoryName SourceInventory, AItem* Item) const
{
	if (!QuickSlotInventory.IsValidIndex(QuickSlotIndex) || !IsValid(Item))
	{
		return false;
	}

	switch (QuickSlotInventory[QuickSlotIndex].SlotType)
	{
	case EQuickSlotType::PrimaryWeapon:
	{
		AWeapon* Weapon = Cast<AWeapon>(Item);
		return SourceInventory == EInventoryName::PrimaryWeapon &&
			IsValid(Weapon) && Weapon->GetQuickSlotType() == EQuickSlotType::PrimaryWeapon;
	}
	case EQuickSlotType::SecondaryWeapon:
	{
		AWeapon* Weapon = Cast<AWeapon>(Item);
		return SourceInventory == EInventoryName::SecondaryWeapon &&
			IsValid(Weapon) && Weapon->GetQuickSlotType() == EQuickSlotType::SecondaryWeapon;
	}
	case EQuickSlotType::ThrowableWeapon:
		return SourceInventory == EInventoryName::ThrowableWeapon && Item->IsA(AThrowableWeapon::StaticClass());
	case EQuickSlotType::Flashlight:
		return SourceInventory == EInventoryName::Item && Item->IsA(AFlashlightItem::StaticClass());
	case EQuickSlotType::MeleeWeapon:
		return SourceInventory == EInventoryName::MeleeWeapon && Item->IsA(AMeleeWeapon::StaticClass());
	default:
		return false;
	}
}


bool UInventorySystemComponent::IsQuickSlotSelectable(int32 QuickSlotIndex) const
{
	if (!QuickSlotInventory.IsValidIndex(QuickSlotIndex))
	{
		UE_LOG(LogTemp, Error, TEXT("bool UInventorySystemComponent::IsQuickSlotSelectable(int32 QuickSlotIndex) const 1"));

		return false;
	}

	const FQuickSlot& Slot = QuickSlotInventory[QuickSlotIndex];

	int32 SourceIndex = INDEX_NONE;

	return IsItemInSourceInventory(Slot.SourceInventory, Slot.GetItem(), SourceIndex);
}

bool UInventorySystemComponent::IsOffHandToggleSlot(int32 QuickSlotIndex) const
{
	return QuickSlotInventory.IsValidIndex(QuickSlotIndex)
		&& IsQuickSlotSelectable(QuickSlotIndex)
		&& QuickSlotInventory[QuickSlotIndex].GetItem() == CurrFlashLightItem
		&& IsValid(CurrWeapon)
		&& CurrItem == CurrWeapon
		&& !IsValid(NextItem) // The weapon is being put away, so the light becomes the next main-hand item.
		&& !CurrWeapon->IsTwoHandedWeapon();
}

//TODO: 기존 Equip 요청 함수와 비교
bool UInventorySystemComponent::RequestQuickSlotEquip(AItem* Item)
{
	if (!IsValid(Item) || !IsValid(PlayerOwner)) { return false; }
	// 플레이어가 고른 아이템이 주운 아이템의 자동 장착보다 우선한다.
	ClearPendingPickupEquip();
	if (bHandsStowed)
	{
		// 사다리에 있는 동안 고른 아이템은 내려온 다음에 꺼낸다.
		StowedItem = Item;
		return true;
	}

	// 들고 있던 아이템을 내리는 중이면 마지막 요청으로 다음 아이템만 바꾼다.
	// 해제가 끝나면 SwitchToNextItem이 이 아이템을 장착한다. 원래 들던 아이템도 다시 선택할 수 있다.
	if (IsValid(CurrItem) && IsValid(NextItem))
	{
		NextItem = Item;
		return true;
	}

	if (CurrItem == Item)
	{
		return true;
	}

	// Prevent changing the held item during an incompatible state (firing, reloading, throwing).
	if (IsValid(CurrItem) && !CurrItem->CanBeUnequipped()) return false;

	// Off-hand flashlight is an additional equipped item, not the selected quick slot.
	// Any switch away from the current pistol ends the dual-wield stance first.
	if (bOffHandFlashlightActive)
	{
		DisableOffHandFlashlight();
	}

	NextItem = Item;

	if (IsValid(CurrItem))
	{
		// Existing unequip flow calls SwitchToNextItem.
		CurrItem->Unequip(PlayerOwner);
	}
	else
	{
		SwitchToNextItem();
	}

	return true;
}

void UInventorySystemComponent::HandleQuickSlotScroll(const FInputActionValue& Value)
{
	if (IsGameplayItemInputBlocked()) return;
	// 휠을 위로 굴리면 이전 칸, 아래로 굴리면 다음 칸이다.
	const float ScrollValue = Value.Get<float>();
	if (ScrollValue > 0.0f)
	{
		SelectPreviousQuickSlot();
	}
	else if (ScrollValue < 0.0f)
	{
		SelectNextQuickSlot();
	}
}

AItem* UInventorySystemComponent::GetCurrentQuickSlotItem() const
{
	if (!QuickSlotInventory.IsValidIndex(CurrentQuickSlotIndex))
	{
		return nullptr;
	}

	const FQuickSlot& Slot = QuickSlotInventory[CurrentQuickSlotIndex];

	int32 FoundSlotIndex = INDEX_NONE;

	if (!IsItemInSourceInventory(
		Slot.SourceInventory,
		Slot.GetItem(),
		FoundSlotIndex))
	{
		return nullptr;
	}

	return Slot.GetItem();
}

int32 UInventorySystemComponent::FindEmptyQuickSlot(EQuickSlotType InQuickSlotType)
{
	for (int32 QuickSlotIdx = 0; QuickSlotIdx < QuickSlotInventory.Num(); QuickSlotIdx++)
	{
		if (QuickSlotInventory[QuickSlotIdx].SlotType == InQuickSlotType)
		{
			if (QuickSlotInventory[QuickSlotIdx].IsEmpty())
			{
				return QuickSlotIdx;
			}
		}
	}
	return -1;
}

bool UInventorySystemComponent::RegisterQuickSlot(int32 QuickSlotIndex, EInventoryName SourceInventory, int32 SourceSlotIndex)
{
	if (!QuickSlotInventory.IsValidIndex(QuickSlotIndex)) { return false; }
	const TArray<FInventorySlot>* Inventory = GetQuickSlotSourceInventory(SourceInventory);

	if (!Inventory || !Inventory->IsValidIndex(SourceSlotIndex)) { return false; }
	const FInventorySlot& SourceSlot = (*Inventory)[SourceSlotIndex];
	if (SourceSlot.IsEmpty()) { return false; }

	AItem* Item = SourceSlot.GetItem();

	if (!IsQuickSlotCompatible(QuickSlotIndex, SourceInventory, Item)) { return false; }

	// Prevent one item instance being assigned to multiple quick slots.
	for (int32 Index = 0; Index < QuickSlotInventory.Num(); ++Index)
	{
		if (Index == QuickSlotIndex)
		{
			continue;
		}

		if (QuickSlotInventory[Index].GetItem() == Item)
		{
			ClearQuickSlot(Index);
		}
	}

	FQuickSlot& QuickSlot = QuickSlotInventory[QuickSlotIndex];

	QuickSlot.SourceInventory = SourceInventory;
	QuickSlot.SourceSlotIndex = SourceSlotIndex;
	QuickSlot.Item = Item;

	// Count display is derived by the UI from the owning FInventorySlot, not cached here.

	//OnQuickSlotInventoryChanged.Broadcast();

	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);

	return true;
}

bool UInventorySystemComponent::ClearQuickSlot(int32 QuickSlotIndex)
{
	if (!QuickSlotInventory.IsValidIndex(QuickSlotIndex)) { return false; }
	FQuickSlot& Slot = QuickSlotInventory[QuickSlotIndex];

	if (Slot.IsEmpty())
	{
		return false;
	}

	Slot.Clear();

	if (CurrentQuickSlotIndex == QuickSlotIndex)
	{
		const int32 PreviousIndex = CurrentQuickSlotIndex;
		CurrentQuickSlotIndex = INDEX_NONE;
		//OnQuickSlotSelectionChanged.Broadcast(PreviousIndex, INDEX_NONE);
	}

	//OnQuickSlotInventoryChanged.Broadcast();

	return true;
}

bool UInventorySystemComponent::SelectQuickSlot(int32 QuickSlotIndex)
{
	if (IsOffHandToggleSlot(QuickSlotIndex))
	{
		// Keep the selected weapon slot highlighted.  This is an off-hand toggle.
		const bool bWasActive = bOffHandFlashlightActive;
		ToggleFlashLight();
		return bWasActive || bOffHandFlashlightActive;
	}

	if (!IsQuickSlotSelectable(QuickSlotIndex))
	{
		UE_LOG(LogTemp, Error, TEXT("bool UInventorySystemComponent::SelectQuickSlot(int32 QuickSlotIndex) 1"));

		return false;
	}

	if (CurrentQuickSlotIndex == QuickSlotIndex)
	{
		UE_LOG(LogTemp, Error, TEXT("bool UInventorySystemComponent::SelectQuickSlot(int32 QuickSlotIndex) 2"));

		return true;
	}

	AItem* TargetItem = QuickSlotInventory[QuickSlotIndex].GetItem();

	if (!RequestQuickSlotEquip(TargetItem))
	{
		UE_LOG(LogTemp, Error, TEXT("bool UInventorySystemComponent::SelectQuickSlot(int32 QuickSlotIndex) 3"));

		return false;
	}

	const int32 PreviousIndex = CurrentQuickSlotIndex;

	CurrentQuickSlotIndex = QuickSlotIndex;

	//OnQuickSlotSelectionChanged.Broadcast(
	//	PreviousIndex,
	//	CurrentQuickSlotIndex
	//);

	PlayerOwner->OnQuickSlotUpdatedDelegate.Broadcast(QuickSlotInventory, CurrentQuickSlotIndex);

	UE_LOG(LogTemp, Error, TEXT("bool UInventorySystemComponent::SelectQuickSlot(int32 QuickSlotIndex) 4"));

	return true;
}

void UInventorySystemComponent::SwapQuickSlots(int32 FromIndex, int32 ToIndex)
{
	//TODO: 구현 고려


	return;
}

void UInventorySystemComponent::SelectNextQuickSlot()
{
	const int32 NumSlots = QuickSlotInventory.Num();
	if (NumSlots == 0) { return; }

	const int32 StartIndex = CurrentQuickSlotIndex == INDEX_NONE ? NumSlots - 1 : CurrentQuickSlotIndex;

	for (int32 Step = 1; Step <= NumSlots; ++Step)
	{
		const int32 NextIndex = (StartIndex + Step) % NumSlots;

		if (bSkipEmptyQuickSlots && !IsQuickSlotSelectable(NextIndex))
		{
			continue;
		}
		// 왼손 손전등 토글은 선택 번호를 바꾸지 않으므로 휠에서는 건너뛴다.
		if (IsOffHandToggleSlot(NextIndex)) { continue; }

		if (SelectQuickSlot(NextIndex))
		{
			return;
		}
	}
}

void UInventorySystemComponent::SelectPreviousQuickSlot()
{
	const int32 NumSlots = QuickSlotInventory.Num();
	if (NumSlots == 0) { return; }
	const int32 StartIndex = CurrentQuickSlotIndex == INDEX_NONE ? 0 : CurrentQuickSlotIndex;

	for (int32 Step = 1; Step <= NumSlots; ++Step)
	{
		const int32 PreviousIndex = (StartIndex - Step + NumSlots * 2) % NumSlots;

		if (bSkipEmptyQuickSlots && !IsQuickSlotSelectable(PreviousIndex))
		{
			continue;
		}
		if (IsOffHandToggleSlot(PreviousIndex)) { continue; }

		if (SelectQuickSlot(PreviousIndex))
		{
			return;
		}
	}
}


#pragma region HeadgearInventory
AHeadgearItem* UInventorySystemComponent::GetEquippedHeadgear() const
{
	return HeadgearInventory.IsValidIndex(0) ? Cast<AHeadgearItem>(HeadgearInventory[0].GetItem()) : nullptr;
}

bool UInventorySystemComponent::IsHeadgearActuallyEquipped() const
{
	const AHeadgearItem* Item = GetEquippedHeadgear();
	return IsValid(Item) && Item->IsEquipped() && Item->GetAttachParentActor() == PlayerOwner;
}

float UInventorySystemComponent::FilterGasExposure(float ExposureSeconds)
{
	if (bEquipmentTransactionInProgress || !IsHeadgearActuallyEquipped()) return 0.f;

	AHeadgearItem* Headgear = GetEquippedHeadgear();
	const bool bWasDepleted = Headgear->IsDepleted();
	const float ProtectedSeconds = Headgear->ConsumeGasProtection(ExposureSeconds);
	if (bWasDepleted != Headgear->IsDepleted())
	{
		OnHeadgearSlotChanged.Broadcast(GetHeadgearSlot());
	}
	return ProtectedSeconds;
}

bool UInventorySystemComponent::IsHeadgearSlotOccupied() const
{
	return HeadgearInventory.IsValidIndex(0) && !HeadgearInventory[0].IsEmpty();
}

FInventorySlot UInventorySystemComponent::GetHeadgearSlot() const
{
	if (HeadgearInventory.IsValidIndex(0)) return HeadgearInventory[0];
	FInventorySlot EmptySlot;
	EmptySlot.MaxStackCount = 1;
	return EmptySlot;
}

bool UInventorySystemComponent::OwnsInventoryItem(const AItem* Item) const
{
	if (!IsValid(Item)) return false;
	const AWeaponAttachmentItem* Attachment = Cast<AWeaponAttachmentItem>(Item);
	const AWeapon* MountedWeapon = Attachment ? Attachment->GetMountedWeapon() : nullptr;
	for (EInventoryName Type : TEnumRange<EInventoryName>())
	{
		if (const TArray<FInventorySlot>* Inventory = GetInventoryConst(Type))
		{
			for (const FInventorySlot& Slot : *Inventory)
				if (Slot.Item.Get() == Item || (MountedWeapon && Slot.Item.Get() == MountedWeapon)) return true;
		}
	}
	return false;
}

AWeapon* UInventorySystemComponent::FindWeaponInSlot(FName WeaponInventoryName, int32 WeaponIndex)
{
	EInventoryName InventoryType;
	if (!ResolveInventoryName(WeaponInventoryName, InventoryType) ||
		(InventoryType != EInventoryName::PrimaryWeapon && InventoryType != EInventoryName::SecondaryWeapon))
	{
		return nullptr;
	}
	const TArray<FInventorySlot>* Weapons = GetInventoryConst(InventoryType);
	AWeapon* Weapon = Weapons && Weapons->IsValidIndex(WeaponIndex) ? Cast<AWeapon>((*Weapons)[WeaponIndex].GetItem()) : nullptr;
	return IsValid(Weapon) ? Weapon : nullptr;
}

bool UInventorySystemComponent::TryMoveWeaponAttachment(FName FromInventoryName, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
	FName ToInventoryName, int32 ToIndex, EWeaponAttachmentSlot ToSlot)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || !PlayerOwner->HasAuthority() || FromSlot != ToSlot) return false;

	AWeapon* From = FindWeaponInSlot(FromInventoryName, FromIndex);
	AWeapon* To = FindWeaponInSlot(ToInventoryName, ToIndex);
	if (!From || !To || From == To) return false;

	AWeaponAttachmentItem* Moved = From->GetMountedAttachment(FromSlot);
	AWeaponAttachmentItem* Previous = To->GetMountedAttachment(ToSlot);
	// Checked before anything comes off, so a refused move changes nothing.
	if (!To->CanMountAttachment(ToSlot, Moved) || (Previous && !From->CanMountAttachment(FromSlot, Previous))) return false;

	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);
	From->RemoveAttachment(FromSlot);
	To->RemoveAttachment(ToSlot);
	const bool bMoved = To->TryMountAttachment(ToSlot, Moved) && (!Previous || From->TryMountAttachment(FromSlot, Previous));
	if (!bMoved)
	{
		To->RemoveAttachment(ToSlot);
		From->TryMountAttachment(FromSlot, Moved);
		if (Previous) To->TryMountAttachment(ToSlot, Previous);
	}
	NotifyWeaponInventoriesChanged();
	return bMoved;
}

bool UInventorySystemComponent::TryDropWeaponAttachment(FName WeaponInventoryName, int32 WeaponIndex, EWeaponAttachmentSlot SlotType)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || !PlayerOwner->HasAuthority()) return false;

	AWeapon* Weapon = FindWeaponInSlot(WeaponInventoryName, WeaponIndex);
	AWeaponAttachmentItem* Item = Weapon ? Weapon->GetMountedAttachment(SlotType) : nullptr;
	if (!Item) return false;

	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);
	// The pickup must exist before the attachment comes off, so a failed drop changes nothing.
	if (!Item->CreateDroppedItemPickUp()) return false;
	Weapon->RemoveAttachment(SlotType);
	Item->DeactivateItem();
	NotifyWeaponInventoriesChanged();
	return true;
}

bool UInventorySystemComponent::TryTransferWeaponAttachment(FName WeaponInventoryName, int32 WeaponIndex,
	EWeaponAttachmentSlot SlotType, int32 ItemIndex, bool bAttach)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || !PlayerOwner->HasAuthority() ||
		!ItemInventory.IsValidIndex(ItemIndex)) return false;

	AWeapon* Weapon = FindWeaponInSlot(WeaponInventoryName, WeaponIndex);
	if (!Weapon || !Weapon->IsAttachmentSlotEnabled(SlotType)) return false;

	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);
	FInventorySlot& BagSlot = ItemInventory[ItemIndex];
	AWeaponAttachmentItem* Previous = Weapon->GetMountedAttachment(SlotType);
	FInventorySlot StagedBagSlot;
	StagedBagSlot.MaxStackCount = BagSlot.MaxStackCount;
	if (bAttach)
	{
		AWeaponAttachmentItem* Incoming = Cast<AWeaponAttachmentItem>(BagSlot.GetItem());
		if (!IsValid(Incoming) || BagSlot.GetStackItemNum() != 1 ||
			(Previous && !StagedBagSlot.AddItem(Previous, 1)) ||
			!Weapon->TryMountAttachment(SlotType, Incoming)) return false;
	}
	else
	{
		if (!BagSlot.IsEmpty() || !Previous || !StagedBagSlot.AddItem(Previous, 1)) return false;
		Weapon->RemoveAttachment(SlotType);
	}

	BagSlot = MoveTemp(StagedBagSlot);
	NotifyItemInventoryChanged();
	NotifyWeaponInventoriesChanged();
	return true;
}

void UInventorySystemComponent::HandleNightVisionAction()
{
	if (IsGameplayItemInputBlocked() || !IsHeadgearActuallyEquipped()) return;
	if (ANightVisionItem* NightVision = Cast<ANightVisionItem>(GetEquippedHeadgear())) NightVision->TogglePower();
}

bool UInventorySystemComponent::TryAttachHeadgear(AHeadgearItem* Item)
{
	if (!IsValid(PlayerOwner) || !IsValid(Item)) return false;
	Item->Equip(PlayerOwner);
	if (IsValid(Item) && Item->IsEquipped() && Item->GetAttachParentActor() == PlayerOwner) return true;
	if (IsValid(Item)) Item->Unequip(PlayerOwner);
	return false;
}

void UInventorySystemComponent::RestorePreviousHeadgear(AHeadgearItem* Previous)
{
	if (IsValid(Previous) && !TryAttachHeadgear(Previous))
	{
		// Ownership remains intact even if its attachment configuration became invalid.
		UE_LOG(LogTemp, Error, TEXT("Headgear rollback could not reattach %s; item remains in the headgear slot."), *GetNameSafe(Previous));
	}
}

void UInventorySystemComponent::NotifyHeadgearInventoryChanged()
{
	OnHeadgearSlotChanged.Broadcast(GetHeadgearSlot());
	OnHeadgearInventoryChanged.Broadcast(GetEquippedHeadgear());
}

EPickupResult UInventorySystemComponent::AddHeadgearFromPickUp(AItemPickUp* Pickup, int32 AddCount)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || !IsValid(Pickup) ||
		AddCount != 1 || HeadgearInventory.Num() != HeadgearSlotCount) return EPickupResult::Failed;
	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);

	const bool bTryAutoEquip = bAutoEquipHeadgearOnPickup && !IsHeadgearSlotOccupied();
	const int32 FreeIndex = FindEmptySlot(ItemInventory);
	if (!bTryAutoEquip && FreeIndex == INDEX_NONE) return EPickupResult::InventoryFull;

	AItem* Spawned = Pickup->SpawnItem(PlayerOwner);
	AHeadgearItem* Incoming = Cast<AHeadgearItem>(Spawned);
	// Do not release an actor already owned by an inventory, even on failure.
	if (OwnsInventoryItem(Spawned)) return EPickupResult::Failed;
	if (!IsValid(Incoming) || Incoming->GetItemName() != Pickup->GetItemName() || Incoming->GetItemID().IsNone() || Incoming->IsStackable())
	{
		if (IsValid(Spawned)) Spawned->DeactivateItem();
		return EPickupResult::Failed;
	}

	if (bTryAutoEquip)
	{
		FInventorySlot StagedSlot;
		StagedSlot.MaxStackCount = 1;
		if (StagedSlot.AddItem(Incoming, 1) && TryAttachHeadgear(Incoming))
		{
			HeadgearInventory[0] = MoveTemp(StagedSlot);
			NotifyHeadgearInventoryChanged();
			return EPickupResult::Stored;
		}
		// A missing socket/component must not cause the pickup to disappear.
	}

	if (ItemInventory.IsValidIndex(FreeIndex) && ItemInventory[FreeIndex].IsEmpty() &&
		ItemInventory[FreeIndex].AddItem(Incoming, 1))
	{
		NotifyItemInventoryChanged();
		return EPickupResult::Stored;
	}
	if (IsValid(Incoming)) Incoming->DeactivateItem();
	return EPickupResult::Failed;
}

bool UInventorySystemComponent::TryEquipHeadgearFromItemInventory(int32 ItemSlotIndex)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) ||
		HeadgearInventory.Num() != HeadgearSlotCount || !ItemInventory.IsValidIndex(ItemSlotIndex)) return false;
	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);

	FInventorySlot& Source = ItemInventory[ItemSlotIndex];
	FInventorySlot& Destination = HeadgearInventory[0];
	AHeadgearItem* Incoming = Cast<AHeadgearItem>(Source.GetItem());
	AHeadgearItem* Previous = Cast<AHeadgearItem>(Destination.GetItem());
	if (!IsValid(Incoming) || Incoming->IsStackable() || Source.GetStackItemNum() != 1 ||
		(!Destination.IsEmpty() && (!IsValid(Previous) || Destination.GetStackItemNum() != 1)) || Incoming == Previous) return false;

	// Stage both slots before changing the actual ownership. Preserve slot capacities.
	FInventorySlot NewHeadSlot;
	NewHeadSlot.MaxStackCount = 1;
	FInventorySlot NewBagSlot;
	NewBagSlot.MaxStackCount = Source.MaxStackCount;
	if (!NewHeadSlot.AddItem(Incoming, 1) ||
		(IsValid(Previous) && !NewBagSlot.AddItem(Previous, 1))) return false;

	if (IsValid(Previous)) Previous->Unequip(PlayerOwner);
	if (!TryAttachHeadgear(Incoming))
	{
		RestorePreviousHeadgear(Previous);
		NotifyHeadgearInventoryChanged();
		return false;
	}

	Source = MoveTemp(NewBagSlot);
	Destination = MoveTemp(NewHeadSlot);
	NotifyItemInventoryChanged();
	NotifyHeadgearInventoryChanged();
	return true;
}

bool UInventorySystemComponent::TryUnequipHeadgearToItemInventory(int32 TargetItemSlotIndex)
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || HeadgearInventory.Num() != HeadgearSlotCount) return false;
	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);
	AHeadgearItem* Item = GetEquippedHeadgear();
	if (!IsValid(Item)) return false;
	const int32 Index = TargetItemSlotIndex == INDEX_NONE ? FindEmptySlot(ItemInventory) : TargetItemSlotIndex;
	if (!ItemInventory.IsValidIndex(Index) || !ItemInventory[Index].IsEmpty()) return false;

	FInventorySlot StagedSlot;
	StagedSlot.MaxStackCount = ItemInventory[Index].MaxStackCount;
	if (!StagedSlot.AddItem(Item, 1)) return false;
	Item->Unequip(PlayerOwner);
	ItemInventory[Index] = MoveTemp(StagedSlot);
	HeadgearInventory[0].ClearSlot();
	NotifyItemInventoryChanged();
	NotifyHeadgearInventoryChanged();
	return true;
}

bool UInventorySystemComponent::TryDropEquippedHeadgear()
{
	if (bEquipmentTransactionInProgress || !IsValid(PlayerOwner) || HeadgearInventory.Num() != HeadgearSlotCount) return false;
	TGuardValue<bool> Guard(bEquipmentTransactionInProgress, true);
	AHeadgearItem* Item = GetEquippedHeadgear();
	if (!IsValid(Item) || !Item->CreateDroppedItemPickUp()) return false;
	Item->Unequip(PlayerOwner);
	HeadgearInventory[0].ClearSlot();
	Item->DeactivateItem();
	NotifyHeadgearInventoryChanged();
	return true;
}
#pragma endregion


bool UInventorySystemComponent::IsGameplayItemInputBlocked() const
{
	return bGameplayItemInputBlockedByQuickMelee || IsInputBlockedBesidesQuickMelee();
}

bool UInventorySystemComponent::IsInputBlockedBesidesQuickMelee() const
{
	return bGameplayItemInputBlockedByUI || bGameplayItemInputBlockedByMovement ||
		IsMovementInputBlockedNow() || bWaitingForGameplayInputRelease || bHandsStowed || bGameplayItemInputBlockedByCarry;
}

void UInventorySystemComponent::SetGameplayItemInputBlockedByQuickMelee(bool bBlocked)
{
	if (bGameplayItemInputBlockedByQuickMelee == bBlocked) return;
	bGameplayItemInputBlockedByQuickMelee = bBlocked;
	if (bBlocked || !IsGameplayItemInputBlocked()) NotifyEquippedItemInputBlockChanged(bBlocked);
}

void UInventorySystemComponent::SetGameplayItemInputBlockedByCarry(bool bBlocked)
{
	if (bGameplayItemInputBlockedByCarry == bBlocked) return;
	bGameplayItemInputBlockedByCarry = bBlocked;
	// Unlike a menu, carrying takes no input away, so the pressed keys are not flushed: that would stop a walking player.
	if (bBlocked || !IsGameplayItemInputBlocked()) NotifyEquippedItemInputBlockChanged(bBlocked);
}

#pragma region LadderHands
void UInventorySystemComponent::UpdateLadderHands(float DeltaTime)
{
	const UPlayerMovementComponent* Movement = IsValid(PlayerOwner) ? PlayerOwner->GetPlayerMovementComponent() : nullptr;
	if (!IsValid(Movement)) return;
	if (Movement->IsOnLadder())
	{
		StowHeldItems();
		return;
	}
	// 떨어지면서 다운된 경우에는 일어난 다음에 꺼낸다.
	if (bHandsStowed && !IsMovementInputBlockedNow()) TakeOutStowedItem();

	// 손에 다시 들 때까지 카메라에서 비추다가 끝낸다.
	if (AFlashlightItem* Flashlight = CarriedFlashlight.Get(); Flashlight && !Flashlight->IsLightCarried()) CarriedFlashlight.Reset();
	const bool bReturning = bHandsStowed || OffHandReturnTime > 0.f || (IsValid(CurrItem) && !CurrItem->IsEquipFinished());
	if ((CarriedFlashlight.IsValid() || CarriedWeaponLight.IsValid()) && !bReturning) StopCarriedLights();

	if (OffHandReturnTime <= 0.f || bHandsStowed) return;
	OffHandReturnTime -= DeltaTime;
	if (bOffHandFlashlightActive || TryEnableOffHandFlashlight()) OffHandReturnTime = 0.f;
}

void UInventorySystemComponent::StowHeldItems()
{
	if (!bHandsStowed)
	{
		bHandsStowed = true;
		// Back on the ladder before the off-hand light has returned: it is still due.
		bStowedOffHandFlashlight = OffHandReturnTime > 0.f || bOffHandFlashlightActive;
		OffHandReturnTime = 0.f;
		StowedItem = IsValid(NextItem) ? NextItem : CurrItem;
		// With a next item the current one is already being put away.
		if (IsValid(NextItem) && IsValid(CurrItem)) ItemBeingStowed = CurrItem;
		NextItem = nullptr;
		NotifyEquippedItemInputBlockChanged(true);
		StartCarriedLights();
	}
	if (bOffHandFlashlightActive)
	{
		DisableOffHandFlashlight();
		if (AFlashlightItem* Flashlight = CarriedFlashlight.Get()) Flashlight->StartCarriedLight(PlayerOwner);
	}
	if (!IsValid(CurrItem) || ItemBeingStowed.Get() == CurrItem || !CurrItem->CanBeUnequipped()) return;

	AItem* Item = CurrItem;
	ItemBeingStowed = Item;
	Item->Unequip(PlayerOwner);
	// Unequip turned the lights off. In the same frame, so nothing blinks.
	if (AFlashlightItem* Flashlight = CarriedFlashlight.Get()) Flashlight->StartCarriedLight(PlayerOwner);
}

void UInventorySystemComponent::TakeOutStowedItem()
{
	bHandsStowed = false;
	AItem* Item = OwnsInventoryItem(StowedItem) ? StowedItem.Get() : nullptr;
	StowedItem = nullptr;
	OffHandReturnTime = bStowedOffHandFlashlight ? 5.f : 0.f;
	bStowedOffHandFlashlight = false;
	if (!Item) return;
	if (IsValid(CurrItem))
	{
		// Still on its way down: HandleItemUnequipped goes on with the next item.
		if (ItemBeingStowed.Get() == CurrItem) NextItem = Item;
		return;
	}
	NextItem = Item;
	SwitchToNextItem();
}

void UInventorySystemComponent::StartCarriedLights()
{
	if (!IsValid(PlayerOwner)) return;
	if (IsValid(CurrFlashLightItem) && CurrFlashLightItem->IsFlashlightOn() && (CurrItem == CurrFlashLightItem || bOffHandFlashlightActive))
	{
		CarriedFlashlight = CurrFlashLightItem.Get();
	}
	if (const AWeapon* Weapon = GetHeldWeapon())
	{
		AWeaponLightAttachmentItem* Light = Cast<AWeaponLightAttachmentItem>(Weapon->GetMountedAttachment(EWeaponAttachmentSlot::Light));
		if (IsValid(Light) && Light->IsLightOn())
		{
			CarriedWeaponLight = Light;
			Light->SetCarrier(PlayerOwner->GetCameraComponent());
		}
	}
}

void UInventorySystemComponent::StopCarriedLights()
{
	if (AFlashlightItem* Flashlight = CarriedFlashlight.Get()) Flashlight->StopCarriedLight();
	if (AWeaponLightAttachmentItem* Light = CarriedWeaponLight.Get()) Light->SetCarrier(nullptr);
	CarriedFlashlight.Reset();
	CarriedWeaponLight.Reset();
}
#pragma endregion


void UInventorySystemComponent::SetGameplayItemInputBlockedByUI(bool bBlocked)
{
	if (bGameplayItemInputBlockedByUI == bBlocked) return;
	const bool bWasBlocked = bGameplayItemInputBlockedByUI || bGameplayItemInputBlockedByMovement;
	bGameplayItemInputBlockedByUI = bBlocked;
	// UI-only input can consume the key release while the movement tick is paused.
	if (bBlocked && IsValid(PlayerOwner))
	{
		if (UPlayerMovementComponent* Movement = PlayerOwner->GetPlayerMovementComponent())
			Movement->ResetLeanInput();
	}
	bGameplayItemInputBlockedByMovement = IsMovementInputBlockedNow();
	HandleCombinedInputBlockChange(bWasBlocked);
}


void UInventorySystemComponent::KeepPressedKeysAfterUI()
{
	// Still waits for the mouse buttons, so a click in the UI cannot fire or throw. The next block resets this.
	bKeepPressedKeys = bWaitingForGameplayInputRelease;
}

void UInventorySystemComponent::UpdateGameplayItemInputRelease()
{
	if (bGameplayItemInputBlockedByUI || bGameplayItemInputBlockedByMovement || IsMovementInputBlockedNow() || !bWaitingForGameplayInputRelease ||
		GameplayInputTransitionFrame == GFrameCounter) return;

	// Slate tracks pointer state even when a widget consumes the mouse release.
	if (FSlateApplication::IsInitialized())
	{
		const TSet<FKey>& Pressed = FSlateApplication::Get().GetPressedMouseButtons();
		if (Pressed.Contains(EKeys::LeftMouseButton) || Pressed.Contains(EKeys::RightMouseButton))
		{
			bGameplayInputFlushed = false;
			return;
		}
	}

	if (!bGameplayInputFlushed)
	{
		// Clear stale Enhanced Input state while the action gate is still closed.
		APlayerController* PC = IsValid(PlayerOwner) ? Cast<APlayerController>(PlayerOwner->GetController()) : nullptr;
		if (!bKeepPressedKeys && IsValid(PC) && PC->IsLocalController()) PC->FlushPressedKeys();
		bGameplayInputFlushed = true;
		GameplayInputTransitionFrame = GFrameCounter;
		return;
	}

	bWaitingForGameplayInputRelease = false;
	NotifyEquippedItemInputBlockChanged(false);
}

void UInventorySystemComponent::NotifyEquippedItemInputBlockChanged(bool bBlocked)
{
	TSet<AItem*> Items;
	if (IsValid(CurrItem)) Items.Add(CurrItem);
	if (IsValid(ControllingWeapon)) Items.Add(ControllingWeapon);
	if (bOffHandFlashlightActive && IsValid(CurrFlashLightItem.Get())) Items.Add(CurrFlashLightItem.Get());
	for (AItem* Item : Items)
	{
		if (IsValid(Item)) Item->OnGameplayItemInputBlockChanged(bBlocked);
	}
}


bool UInventorySystemComponent::IsMovementInputBlockedNow() const
{
	if (!IsValid(PlayerOwner)) return false;
	if (PlayerOwner->IsDead()) return true;
	const UPlayerMovementComponent* Movement = PlayerOwner->GetPlayerMovementComponent();
	return IsValid(Movement) && Movement->IsGameplayActionBlocked();
}

void UInventorySystemComponent::RefreshMovementInputBlock()
{
	const bool bNewBlocked = IsMovementInputBlockedNow();
	if (bGameplayItemInputBlockedByMovement == bNewBlocked) return;
	const bool bWasBlocked = bGameplayItemInputBlockedByUI || bGameplayItemInputBlockedByMovement;
	bGameplayItemInputBlockedByMovement = bNewBlocked;
	HandleCombinedInputBlockChange(bWasBlocked);
}

void UInventorySystemComponent::HandleCombinedInputBlockChange(bool bWasBlocked)
{
	const bool bBlocked = bGameplayItemInputBlockedByUI || bGameplayItemInputBlockedByMovement;
	if (bBlocked == bWasBlocked) return;
	GameplayInputTransitionFrame = GFrameCounter;
	bGameplayInputFlushed = false;
	bKeepPressedKeys = false;
	bWaitingForGameplayInputRelease = !bBlocked;
	if (bBlocked) NotifyEquippedItemInputBlockChanged(true);
}
