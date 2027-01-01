#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemName.h"
#include "InventoryName.h"
#include "Items/InventorySlot.h"
#include "Items/QuickSlot.h"
#include "Items/PickupResult.h"
#include "Items/Weapons/WeaponName.h"
#include "Items/Weapons/WeaponAttachmentSlot.h"
#include "Items/Weapons/WeaponStateType.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponStateType.h"
#include "Items/Weapons/WeaponInterface.h"
#include "SaveSystem/InventorySaveData.h"
#include "InventorySystemComponent.generated.h"

//MEMO: �ٸ� ���?
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnWeaponPickedUp, EWeaponName, WeaponName);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnWeaponSwitched, int32, PrevIndex, int32, NewIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnSkillWeaponEquipped, class AWeapon*, NewSkillWeapon);
//DECLARE_MULTICAST_DELEGATE_OneParam(FOnWeaponCategoryInventoryUpdated, const TArray<FInventorySlot>&);

//DECLARE_MULTICAST_DELEGATE(FOnQuickSlotInventoryChanged);
//DECLARE_MULTICAST_DELEGATE_TwoParams(FOnQuickSlotSelectionChanged, int32, int32);

class ACharacterPlayer;
class AItem;
class AFlashlightItem;
class AHeadgearItem;
class AWeapon;
class AThrowableWeapon;
class AMeleeWeapon;
class AItemPickUp;
class AWeaponPickUp;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHeadgearInventoryChanged, AHeadgearItem*, Headgear);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeadgearSlotChanged, const FInventorySlot&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemDepletionChanged, const TArray<FInventorySlot>&);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnMeleeWeaponInventoryChanged, const TArray<FInventorySlot>&);

struct FInputActionValue;
struct FInventorySlot;
struct FInventorySlotSaveData;
struct FQuickSlotSaveData;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UInventorySystemComponent : public UActorComponent, public IWeaponInterface
{
	GENERATED_BODY()
public:
	UInventorySystemComponent();

	UFUNCTION(BlueprintPure, Category = "Inventory|Input")
	bool IsGameplayItemInputBlocked() const;
	void SetGameplayItemInputBlockedByUI(bool bBlocked);
	/** While a pickup is moved by hand: no firing, reloading or switching. Held movement keys keep working. */
	void SetGameplayItemInputBlockedByCarry(bool bBlocked);
	/** UPlayerMeleeComponent while the left hand strikes: the gun in the right hand does nothing. */
	void SetGameplayItemInputBlockedByQuickMelee(bool bBlocked);
	/** Like IsGameplayItemInputBlocked, without the block of the quick melee attack itself. */
	bool IsInputBlockedBesidesQuickMelee() const;
	/** Call right after a UI that takes no keyboard input is closed: keys that are still held, such as movement, keep working. */
	void KeepPressedKeysAfterUI();
	void RefreshMovementInputBlock();
	bool TryTransferWeaponAttachment(FName WeaponInventoryName, int32 WeaponIndex,
		EWeaponAttachmentSlot SlotType, int32 ItemIndex, bool bAttach);
	/** Moves an attachment straight to the same slot of another weapon. A mounted one there comes back in exchange. */
	bool TryMoveWeaponAttachment(FName FromInventoryName, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
		FName ToInventoryName, int32 ToIndex, EWeaponAttachmentSlot ToSlot);
	/** Takes an attachment off a weapon and drops it as a pickup, without the bag. */
	bool TryDropWeaponAttachment(FName WeaponInventoryName, int32 WeaponIndex, EWeaponAttachmentSlot SlotType);

private:
	/** nullptr unless the name is a weapon inventory and the index holds a weapon. */
	AWeapon* FindWeaponInSlot(FName WeaponInventoryName, int32 WeaponIndex);
	bool bGameplayItemInputBlockedByUI = false;
	bool bGameplayItemInputBlockedByMovement = false;
	bool bGameplayItemInputBlockedByCarry = false;
	bool bGameplayItemInputBlockedByQuickMelee = false;
	bool IsMovementInputBlockedNow() const;
	void HandleCombinedInputBlockChange(bool bWasBlocked);
	bool bWaitingForGameplayInputRelease = false;
	bool bGameplayInputFlushed = false;
	bool bKeepPressedKeys = false;
	uint64 GameplayInputTransitionFrame = 0;
	void UpdateGameplayItemInputRelease();
	void NotifyEquippedItemInputBlockChanged(bool bBlocked);

#pragma region LadderHands
public:
	/** Both hands are on a ladder: the held item is put away and comes back after the climb. */
	bool AreHandsStowed() const { return bHandsStowed; }
	/** The item that comes back into the hand after the climb. */
	AItem* GetStowedItem() const { return StowedItem; }
private:
	void UpdateLadderHands(float DeltaTime);
	void StowHeldItems();
	void TakeOutStowedItem();
	/** A light that was on keeps shining from the camera. */
	void StartCarriedLights();
	void StopCarriedLights();
	UPROPERTY(Transient)
	TObjectPtr<AItem> StowedItem = nullptr;
	/** Unequip was called for this item and its callback is still to come. */
	TWeakObjectPtr<AItem> ItemBeingStowed;
	TWeakObjectPtr<AFlashlightItem> CarriedFlashlight;
	TWeakObjectPtr<class AWeaponLightAttachmentItem> CarriedWeaponLight;
	bool bHandsStowed = false;
	/** Time left to bring the off-hand flashlight back, once the weapon is ready. */
	float OffHandReturnTime = 0.f;
	bool bStowedOffHandFlashlight = false;
#pragma endregion

public:

	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponPickedUp OnWeaponPickedUp;
	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnWeaponSwitched OnWeaponSwitched;
	UPROPERTY(BlueprintAssignable, Category = "Weapon")
	FOnSkillWeaponEquipped OnSkillWeaponEquipped;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#pragma region PlayerReference
public:
	// 빙의와 빙의 해제 시점에 ACharacterPlayer가 호출한다. 이미 연결된 컨트롤러면 아무것도 하지 않는다.
	void BindPlayerInput(APlayerController* NewController);
	void HandleUnpossessed();
private:
	void UnbindPlayerInput();
	// Main hand item, plus the off-hand flashlight.
	TArray<AItem*> GetHeldItems() const;
	TWeakObjectPtr<class UEnhancedInputComponent> BoundInputComponent;
	TArray<uint32> InputBindingHandles;
#pragma endregion
#pragma region SaveAndLoad
public:
	bool WriteInventorySaveData(TArray<FInventorySlotSaveData>& OutSaveData, EInventoryName inventoryname) const;
	bool RestoreInventoryFromSaveData(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName inventoryname);
	// Checks the saved data without changing anything, so a load can be refused before it starts.
	bool CanRestoreInventory(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName InventoryName) const;
	//TODO: EquipdedFlashLight�� ���� ó��
	void RestoreEquippedQuickSlot(int32 QuickSlotIndex);
	// OutSelectedIndex is the quick slot of the held item, or of the pending item during a switch.
	void WriteQuickSlotSaveData(TArray<FQuickSlotSaveData>& OutQuickSlots, int32& OutSelectedIndex) const;
	// Replaces the automatic registration. Call after every inventory has been restored.
	void RestoreQuickSlots(const TArray<FQuickSlotSaveData>& SavedQuickSlots);
	void ResetInventoryRestoreStatus() { bInventoryRestoreSucceeded = true; }
	bool WasInventoryRestoreSuccessful() const { return bInventoryRestoreSucceeded; }
private:
	friend class AWeapon;
	bool ResolveInventorySaveData(const TArray<FInventorySlotSaveData>& SaveData, EInventoryName InventoryName, TArray<FItemInstanceSaveData>& OutItems) const;
	AItem* CreateRuntimeItemFromSaveData(const FItemInstanceSaveData& SaveData);
	void ClearInventoryForRestore(TArray<FInventorySlot>& TargetInventory);
	void ReleaseItemReferences(AItem* Item, bool bUnequip);
	bool bInventoryRestoreSucceeded = true;
	void NotifyInventoryRestored();
	//bool RestoreLegacyWeaponInventory(const TArray<FInventorySlotSaveData>& SaveData);
	//void RefreshLegacyWeaponInventoryView();
	void NotifyWeaponInventoriesChanged();
	TArray<FInventorySlot>* GetWeaponInventoryForType(EQuickSlotType SlotType);
	const TArray<FInventorySlot>* GetWeaponInventoryForType(EQuickSlotType SlotType) const;
	bool FindOwnedWeapon(const AItemPickUp& Pickup, AWeapon*& OutWeapon, EInventoryName& OutInventory, int32& OutIndex) const;

	//bool ResolveLegacyWeaponIndex(int32 LegacyIndex, EInventoryName& OutInventory, int32& OutLocalIndex) const;

	void RefreshCurrentWeaponIndex();
	bool ResolveInventoryName(FName Name, EInventoryName& OutType) const;

#pragma endregion
#pragma region InputAction 
private:
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "WeaponSystem|PlayerReference", Meta = (AllowPrivateAccess = "true"))
	ACharacterPlayer* PlayerOwner;
	UPROPERTY(VisibleAnywhere, BlueprintReadWrite, Category = "WeaponSystem|PlayerReference", Meta = (AllowPrivateAccess = "true"))
	class APlayerController* PlayerController;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputMappingContext* WeaponSystemMappingContext;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwitchWeaponUpAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwitchWeaponDownAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwitchWeapon1Action;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwitchWeapon2Action;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* SwitchWeapon3Action;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* LeftMouseButtonAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* RightMouseButtonAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* FlashLightAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	class UInputAction* NightVisionAction;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Input, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<class UInputAction> QuickMeleeAction;
#pragma endregion
#pragma region ItemInventory
protected:
	UPROPERTY(EditAnywhere)
	int32 MaxItemSlotsCount = 15;
	// Distinct weapon inventories: two primary firearms and one sidearm.
	UPROPERTY(EditAnywhere, Category = "Inventory|Weapons", meta = (ClampMin = "2"))
	int32 MaxPrimaryWeaponSlotsCount = 2;

	UPROPERTY(EditAnywhere, Category = "Inventory|Weapons", meta = (ClampMin = "1"))
	int32 MaxSecondaryWeaponSlotsCount = 1;
	UPROPERTY(EditAnywhere)
	int32 MaxThrowableWeaponSlotsCount = 6;

	UPROPERTY()
	TArray<FInventorySlot> ItemInventory;
	UPROPERTY()
	TArray<FInventorySlot> PrimaryWeaponInventory;

	UPROPERTY()
	TArray<FInventorySlot> SecondaryWeaponInventory;

	UPROPERTY()
	TArray<FInventorySlot> ThrowableWeaponInventory;

	UPROPERTY()
	TArray<FInventorySlot> MeleeWeaponInventory;

	// Exactly one owning slot. Never resize or write it through generic inventory APIs.
	UPROPERTY(Transient)
	TArray<FInventorySlot> HeadgearInventory;


	FTimerHandle InitInventoryUITimerHandle;
public:
	const TArray<FInventorySlot>* GetInventoryConst(EInventoryName InventoryName) const;
	// Do not mutate Headgear through this legacy accessor; use the dedicated equipment APIs.
	TArray<FInventorySlot>* GetInventory(EInventoryName InventoryName);

	/** Actual stack quantity of an ItemID across the ordinary ItemInventory. */
	int32 GetItemNumByID(FName ItemID) const;

	/**
	 * Consume exactly one item without executing AItem::UseItem().
	 * If bNotifyInventory is false, the caller must call NotifyItemInventoryChanged()
	 * once after committing its own related state (e.g. an exit requirement).
	 */
	bool TryConsumeOneItemByID(FName ItemID, bool bNotifyInventory = true);

	/** Publish the current ordinary inventory and QuickSlot snapshots. */
	void NotifyItemInventoryChanged();
protected:
	void InitInventory();
	bool AddItem(TArray<FInventorySlot>& TargetInventory, AItem* NewItem, bool bIsStackable = true, int32 AddCount = 1);
	EPickupResult AddItemFromPickUp(AItemPickUp* NewItemPickUp, int32 AddCount = 1);
	EPickupResult AddWeaponFromPickUp(AItemPickUp* NewItemPickUp, int32 AddCount = 1);
	EPickupResult AddThrowableWeaponFromPickUp(AItemPickUp* NewItemPickUp, int32 AddCount = 1);
	EPickupResult AddMeleeWeaponFromPickUp(AItemPickUp* NewItemPickUp, int32 AddCount = 1);
	bool RemoveItem(TArray<FInventorySlot>& TargetInventory, EItemName ItemName, int32 RemoveCount = 1);
	bool RemoveItemAtSlot(TArray<FInventorySlot>& TargetInventory, int32 SlotIndex, int32 RemoveCount = 1, bool bNotifyQuickSlot = true);
	bool SwapSlots(TArray<FInventorySlot>& TargetInventory, int32 FromIndex, int32 ToIndex);
	bool IsValidSlotIndex(TArray<FInventorySlot>& TargetInventory, int32 SlotIndex) const;
	int32 FindItemSlot(const TArray<FInventorySlot>& TargetInventory, EItemName ItemName) const;
	int32 FindMatchingSlot(const TArray<FInventorySlot>& TargetInventory, const AItemPickUp& Pickup) const;
	int32 FindEmptySlot(const TArray<FInventorySlot>& TargetInventory) const;
	int32 GetOccupiedSlotCount(const TArray<FInventorySlot>& TargetInventory) const;
	const TArray<FInventorySlot>& GetInventorySlots() const;
protected:
	void InitInventoryUI();

public:
	UFUNCTION()
	void SwapItemInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex);
	UFUNCTION()
	void DropItemInventorySlot(FName InventoryName, int32 SlotIndex);
	void UseItemInventorySlot(FName InventoryName, int32 SlotIndex);
	/** Uses up one battery from ItemInventory for the item in the given slot: flashlight, night vision, weapon light, or a weapon with a light on it.
	 * Only a low or depleted item takes one. */
	void ReplaceFlashlightBattery(FName InventoryName, int32 SlotIndex);
	bool HasFlashlightBattery() const { return FindFlashlightBatterySlot() != INDEX_NONE; }
	// Synchronous operation result, independent of presentation/audio.
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnInventoryOperationResolved, bool);
	FOnInventoryOperationResolved OnInventoryOperationResolved;
	// An item in ItemInventory became depleted, low or usable again. The slot contents themselves did not change.
	// Worn headgear uses OnHeadgearSlotChanged instead, a light on a weapon the updates of the weapon inventories.
	FOnItemDepletionChanged OnItemDepletionChanged;
	/** Sent together with the updates of the gun inventories. */
	FOnMeleeWeaponInventoryChanged OnMeleeWeaponInventoryChanged;
	/** Called by an item whose IsDepleted() or IsRunningLow() changed. Ignored unless it is in ItemInventory, worn on the head or mounted on a carried weapon. */
	void NotifyItemDepletionChanged(const AItem* Item);
private:
	bool TrySwapItemInventorySlots(FName InventoryName, int32 FromIndex, int32 ToIndex);
	bool TryDropItemInventorySlot(FName InventoryName, int32 SlotIndex);
	bool TryUseItemInventorySlot(FName InventoryName, int32 SlotIndex);
	bool TryReplaceFlashlightBattery(FName InventoryName, int32 SlotIndex);
	int32 FindFlashlightBatterySlot() const;
public:
#pragma endregion
#pragma region HeadgearInventory
public:
	static constexpr int32 HeadgearSlotCount = 1;

	UPROPERTY(BlueprintAssignable, Category = "Inventory|Headgear")
	FOnHeadgearInventoryChanged OnHeadgearInventoryChanged;
	FOnHeadgearSlotChanged OnHeadgearSlotChanged;

	UFUNCTION(BlueprintPure, Category = "Inventory|Headgear")
	AHeadgearItem* GetEquippedHeadgear() const; // Owning slot occupant; may be detached if rollback failed.

	UFUNCTION(BlueprintPure, Category = "Inventory|Headgear")
	bool IsHeadgearActuallyEquipped() const;

	/** Return the time the equipped headgear can protect during this exposure. */
	float FilterGasExposure(float ExposureSeconds);

	UFUNCTION(BlueprintPure, Category = "Inventory|Headgear")
	bool IsHeadgearSlotOccupied() const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Headgear")
	FInventorySlot GetHeadgearSlot() const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Headgear")
	bool IsAutoEquipHeadgearOnPickupEnabled() const { return bAutoEquipHeadgearOnPickup; }

	UFUNCTION(BlueprintCallable, Category = "Inventory|Headgear")
	void SetAutoEquipHeadgearOnPickup(bool bEnabled) { bAutoEquipHeadgearOnPickup = bEnabled; }

	// Move from ItemInventory to the head slot. If occupied, exchange the two items.
	UFUNCTION(BlueprintCallable, Category = "Inventory|Headgear")
	bool TryEquipHeadgearFromItemInventory(int32 ItemSlotIndex);

	// INDEX_NONE finds the first empty ItemInventory slot. An explicit slot must be empty.
	UFUNCTION(BlueprintCallable, Category = "Inventory|Headgear")
	bool TryUnequipHeadgearToItemInventory(int32 TargetItemSlotIndex = -1);

	UFUNCTION(BlueprintCallable, Category = "Inventory|Headgear")
	bool TryDropEquippedHeadgear();

	// Shared ownership query for pickup/pool code (includes every owning inventory).
	bool OwnsInventoryItem(const AItem* Item) const;

private:
	UPROPERTY(EditAnywhere, Category = "Inventory|Headgear")
	bool bAutoEquipHeadgearOnPickup = true;

	bool bEquipmentTransactionInProgress = false;
	EPickupResult AddHeadgearFromPickUp(AItemPickUp* Pickup, int32 AddCount);
	bool TryAttachHeadgear(AHeadgearItem* Item);
	void NotifyHeadgearInventoryChanged();
	void HandleNightVisionAction();
	void RestorePreviousHeadgear(AHeadgearItem* Previous);
#pragma endregion

#pragma region PickupInventoryTransactions
public:
	/**
	 * Commits an item/weapon/throwable/headgear pickup to the appropriate inventory.
	 * Does NOT search the world, handle input, show UI, or deactivate the pickup actor.
	 * UInteractionComponent finalizes a successful world pickup.
	 */
	/** @param AutoEquipDelay	with empty hands a weapon, throwable or first flashlight is equipped this many seconds later */
	EPickupResult TryStorePickup(AItemPickUp* Pickup, float AutoEquipDelay = 0.f);

	/** A picked up item is about to be equipped. It already is in the inventory and in a quick slot. */
	bool IsPickupEquipPending() const { return PendingPickupEquip.IsValid(); }

private:
	void AutoEquipPickup(int32 QuickSlotIndex);
	void EquipPendingPickup();
	void ClearPendingPickupEquip();

	TWeakObjectPtr<AItem> PendingPickupEquip;
	FTimerHandle PendingPickupEquipTimer;
	float PickupAutoEquipDelay = 0.f;

public:

	/** Commits ammunition to an owned weapon without deactivating the world pickup. */
	EPickupResult TryStoreMagazineAmmo(AItemPickUp* MagazinePickup);
#pragma endregion

#pragma region WeaponOwnership
protected:
	UPROPERTY(VisibleAnywhere)
	TMap<EWeaponName, bool> OwnedWeapons;
public:
	TMap<EWeaponName, bool> GetOwnerShipMap() const { return OwnedWeapons; }
#pragma endregion
#pragma region Zoom
protected:
	bool bIsZoomIn = false;
public:
	bool IsZoomIn() const { return bIsZoomIn; }
	virtual void ZoomIn(bool bZoomIn) override;
	bool IsWeaponModifyingCamFov();
#pragma endregion
#pragma region Aiming
protected:
	FVector ScreenCenterWorldLocation;

	FVector ScreenCenterWorldDirection;

	FVector RightHandToAimSocketOffset;

	FVector TargetRightHandWorldLocation;
public:
	virtual void SetRightHandToAimSocketOffset(FVector offset) override;

	FVector GetScreenCenterWorldPosition() const { return ScreenCenterWorldLocation; }

	FVector GetScreenCenterWorldDirection() const { return ScreenCenterWorldDirection; }

	FVector CalculateScreenCenterWorldPositionAndDirection(FVector& OutWorldPosition, FVector& OutWorldDirection) const;

	FVector GetTargetRightHandWorldLocation() const { return TargetRightHandWorldLocation; }

	FVector CalculateTargetRightHandPosition();

	FTransform GetWeaponAimSocketRelativeTransform();
#pragma endregion
#pragma region WeaponInventory
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	AWeapon* CurrWeapon = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	AItem* CurrItem = nullptr; //���� ĳ���� �տ� �����ϰ� �ִ� �������� �ǹ���
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item")
	AItem* NextItem = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 CurrWeaponIdx = INDEX_NONE;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	EInventoryName CurrWeaponInventory = EInventoryName::PrimaryWeapon;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon")
	int32 CurrItemIdx = 0;
public:
	// 마지막으로 든 총. 투척 무기나 손전등을 든 동안에도 유지되며 팔 자세와 원래 총으로 돌아가는 데 쓴다.
	AWeapon* GetCurrentWeapon() { return CurrWeapon; }
	// 지금 손에 든 총. 총을 들고 있지 않으면 nullptr. 게임플레이 판단에는 이 함수를 쓴다.
	AWeapon* GetHeldWeapon() const;
	// Throwable in the hand, otherwise nullptr.
	AThrowableWeapon* GetHeldThrowableWeapon() const;
	// Melee weapon in the right hand, otherwise nullptr.
	AMeleeWeapon* GetHeldMeleeWeapon() const;
	// Held or not.
	AMeleeWeapon* GetOwnedMeleeWeapon() const;
	// An item switch is in progress.
	bool IsSwitchingItem() const { return IsValid(NextItem); }
	// Item in the main hand. An off-hand flashlight is not included.
	AItem* GetCurrentItem() const { return CurrItem; }
	// True only when both hands are empty and nothing is about to be equipped. Owning a holstered weapon does not matter.
	bool IsBareHanded() const { return !IsValid(NextItem) && GetHeldItems().IsEmpty(); }
	// The left hand has nothing of its own to hold: no off-hand flashlight and no item switch in progress.
	bool IsOffHandFree() const { return !IsValid(NextItem) && !bOffHandFlashlightActive; }
	// Backward compatible flattened index (primary 0..N-1, secondary N..).
	int32 GetCurrentWeaponIndex() const;
	int32 GetCurrentWeaponLocalIndex() const { return CurrWeaponIdx; }
	EInventoryName GetCurrentWeaponInventoryName() const { return CurrWeaponInventory; }

	int32 GetWeaponNum() const { return PrimaryWeaponInventory.Num() + SecondaryWeaponInventory.Num(); }
	int32 GetPrimaryWeaponNum() const { return PrimaryWeaponInventory.Num(); }
	int32 GetSecondaryWeaponNum() const { return SecondaryWeaponInventory.Num(); }
	bool IsCurrentSkillWeaponTargeting();
	EWeaponStateType GetCurrWeaponStateType() const;
	float GetReloadMovementSpeedMultiplier() const;
	float GetFiringMovementSpeedMultiplier() const;

	// Called by an item when its unequip finishes.
	void HandleItemUnequipped(AItem* Item);
private:
	void SwitchToNextItem();
	// 퀵슬롯에 있던 투척 무기나 손전등을 버린 뒤 가지고 있는 다른 것을 등록한다.
	void RegisterRemainingItem(EInventoryName InventoryName);
public:
#pragma endregion
#pragma region ThrowableWeaponInventory
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ThrowableWeapon")
	AThrowableWeapon* CurrThrowableWeapon = nullptr;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "ThrowableWeapon")
	int32 CurrThrowableWeaponIdx = 0;
public:
	AThrowableWeapon* GetCurrentThrowableWeapon() { return CurrThrowableWeapon; }
	int32 GetThrowableWeaponNum() { return ThrowableWeaponInventory.Num(); }
	EThrowableWeaponStateType GetCurrThrowableWeaponStateType() const;

	void SwitchToPreviousThrowableWeapon();
	void SwitchToNextThrowableWeapon();
	void SwitchToIndexThrowableWeapon(int32 idx);

	//virtual void SwitchToOtherThrowableWeapon() override;
	void ChangeThrowableWeapon(int32 WeaponIndex);

	void EquipThrowableWeapon(int32 WeaponIdx);

	void UpdateThrowableWeaponInventorySlots();
#pragma endregion

#pragma region QuickSlotInventory
public:
	static constexpr int32 QuickSlotCount = 6;
	static constexpr int32 MeleeQuickSlotIndex = 5;
	static constexpr int32 MeleeWeaponSlotCount = 1;

	// Native notifications for per-category UI widgets. Existing PlayerOwner
	// OnWeaponInventoryUpdatedDelegate still receives the flattened legacy view.
	//FOnWeaponCategoryInventoryUpdated OnPrimaryWeaponInventoryUpdated;
	//FOnWeaponCategoryInventoryUpdated OnSecondaryWeaponInventoryUpdated;

	//FOnQuickSlotInventoryChanged OnQuickSlotInventoryChanged;
	//FOnQuickSlotSelectionChanged OnQuickSlotSelectionChanged;
protected:
	UPROPERTY(VisibleAnywhere, Category = "Inventory|QuickSlot")
	TArray<FQuickSlot> QuickSlotInventory;

	// Desired/selected quick slot.
	UPROPERTY(VisibleAnywhere, Category = "Inventory|QuickSlot")
	int32 CurrentQuickSlotIndex = INDEX_NONE;

	// Source item of the last committed quick-slot equip.
	UPROPERTY(Transient)
	TWeakObjectPtr<AItem> EquippedQuickSlotItem;

	UPROPERTY(EditAnywhere, Category = "Inventory|QuickSlot")
	bool bSkipEmptyQuickSlots = true;

	// Input actions.
	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot1Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot2Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot3Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot4Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot5Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlot6Action;

	UPROPERTY(EditAnywhere, Category = "Input|QuickSlot")
	TObjectPtr<UInputAction> QuickSlotScrollAction;

public:
	const TArray<FQuickSlot>& GetQuickSlotInventory() const
	{
		return QuickSlotInventory;
	}

	int32 GetCurrentQuickSlotIndex() const
	{
		return CurrentQuickSlotIndex;
	}

	AItem* GetCurrentQuickSlotItem() const;

	int32 FindEmptyQuickSlot(EQuickSlotType InQuickSlotType);

	bool RegisterQuickSlot(int32 QuickSlotIndex, EInventoryName SourceInventory, int32 SourceSlotIndex);

	bool ClearQuickSlot(int32 QuickSlotIndex);

	bool SelectQuickSlot(int32 QuickSlotIndex);

	void SwapQuickSlots(int32 FromIndex, int32 ToIndex);

	void SelectNextQuickSlot();
	void SelectPreviousQuickSlot();

	// Updates references after inventory mutations.
	void SynchronizeQuickSlots();
private:
	void SynchronizeQuickSlotsInternal(bool bNotifyQuickSlot);
protected:
	void InitQuickSlotInventory();
	const TArray<FInventorySlot>* GetQuickSlotSourceInventory(EInventoryName InventoryName) const;
	bool IsItemInSourceInventory(EInventoryName InventoryName, const AItem* Item, int32& OutSlotIndex) const;
	bool IsItemInQuickSlots(const AItem* Item, int32& OutSlotIndex) const;

	bool IsQuickSlotCompatible(int32 QuickSlotIndex, EInventoryName SourceInventory, AItem* Item) const;
	bool IsQuickSlotSelectable(int32 QuickSlotIndex) const;
	// Selecting this slot toggles the off-hand flashlight instead of changing the held item.
	bool IsOffHandToggleSlot(int32 QuickSlotIndex) const;

	bool RequestQuickSlotEquip(AItem* Item);

	void HandleQuickSlotScroll(const FInputActionValue& Value);

#pragma endregion



#pragma region Control
protected:
	UPROPERTY()
	AWeapon* ControllingWeapon = nullptr;
public:
	bool TryTakeControl(AWeapon* NewWeapon);
	void ReleaseControl();
#pragma endregion
#pragma region FlashLight
protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<AFlashlightItem> CurrFlashLightItem = nullptr;

	/** Off-hand light does not replace CurrItem / CurrentQuickSlotIndex. */
	UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category = "Inventory|Flashlight")
	bool bOffHandFlashlightActive = false;

	/** Socket (or bone) on the first-person arms skeletal mesh: LEFT HAND only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Flashlight")
	FName OffHandFlashlightSocketName = FName(TEXT("hand_l"));

	/** Flashlight while the left hand is on the weapon (reload, or Harries pose disabled), relative to the socket above.
	 * The beam is the -X axis. The scale is not used. The normal grip is FHarriesSettings::FlashlightInHand. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Inventory|Flashlight")
	FTransform OffHandFlashlightRelativeTransform = FTransform(FQuat(-0.06895, 0.97374, -0.09233, -0.19633), FVector(7.67, 5.57, -3.84));

protected:
	void HandleFlashLightAction();
	void ToggleFlashLight();
	bool FindFlashLightInInventory();
	bool TryEnableOffHandFlashlight();
	void DisableOffHandFlashlight();
	void ValidateOffHandFlashlight();

public:
	AFlashlightItem* GetCurrFlashLightItem() { return CurrFlashLightItem; }
	// The flashlight is the main hand item. False for the off-hand flashlight: the weapon stays the main hand item.
	bool IsUsingFlashLight() const;

	UFUNCTION(BlueprintPure, Category = "Inventory|Flashlight")
	bool IsOffHandFlashlightActive() const { return bOffHandFlashlightActive; }
#pragma endregion
};

