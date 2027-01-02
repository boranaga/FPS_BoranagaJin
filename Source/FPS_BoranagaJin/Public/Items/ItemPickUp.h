

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PoolableActorInterface.h"
#include "Objects/DestructibleObject.h"
#include "ItemName.h"
#include "SaveSystem/InventorySaveData.h"
#include "ItemPickUp.generated.h"

class AItem;
class ACharacterPlayer;
class UPickUpComponent;
class UInteractionPointComponent;
class UItemCarryBodyComponent;

UCLASS()
class FPS_BORANAGAJIN_API AItemPickUp : public ADestructibleObject, public IPoolableActorInterface
{
	GENERATED_BODY()
public:
	AItemPickUp();
protected:
	virtual void BeginPlay() override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
public:
	UFUNCTION()
	AItem* SpawnItem(ACharacterPlayer* Character);
	void DeactivateItemPickUp();
	void ActivateItemPickUp(FVector location);
	void DestroyItemPickUp();
	void SetItemPtr(TObjectPtr<AItem> NewItem);
	void SetDroppedItemState(const FItemInstanceSaveData& State, int32 InAmmo = INDEX_NONE);
	// Quantity chosen by the random spawn system. Weapons and magazines receive it as ammo.
	void ApplySpawnQuantity(int32 Quantity);
	// Ammo of a dropped firearm, kept outside DroppedItemState so it can be taken without the gun.
	void SetDroppedWeaponAmmo(int32 ReserveAmmo, int32 MagazineAmmo);
	int32 GetRecoverableAmmo() const;
	void TakeRecoverableAmmo(int32 Amount);
	TSubclassOf<AItem> GetItemClass() const;
	FName GetItemID() const;
	int32 GetItemNum() const { return ItemNum; }
	void ClearItemLink();
	bool HasDroppedItemState() const { return DroppedItemState.IsValid(); }
	FGuid GetLegacyItemInstanceID() const { return ItemInstanceID; }
#pragma region SaveableActorInterface
	virtual bool ShouldSaveTransform() const override { return true; }
	virtual void OnBeforeSave() override;
	virtual void OnAfterLoad() override;
#pragma endregion
#pragma region Carry
	/** Box around the visible meshes in actor space, without the actor's rotation. */
	FBox GetItemBox() const;
	/** Whether this item at Location, with its current rotation, would lie in or directly on Other. */
	bool WouldOverlapPickup(const FVector& Location, const AItemPickUp& Other) const;
	/** The physics body, only while the item is carried or falls. */
	UItemCarryBodyComponent* GetCarryBody() const;
private:
	/** Saved in someone's hand or in the air: it has to fall after loading. */
	UPROPERTY(SaveGame)
	bool bSavedWhileMoving = false;
#pragma endregion
#pragma region PoolableActorInterface
public:
	virtual void SetOwningPool(UObjectPoolSubsystem* NewPool) override;
	virtual void OnActivateFromPool() override;
	virtual void OnDeactivateToPool() override;
	virtual bool IsActiveInPool() const override;
	virtual bool ShouldDestroyOnReturn() const override { return IsRuntimeSpawned(); }
	void DeactivateItemPickUp_Pool();
private:
	UPROPERTY()
	TObjectPtr<UObjectPoolSubsystem> OwningPool;
	UPROPERTY(SaveGame)
	bool bIsActiveInPool = false;
#pragma endregion
protected:
	UPROPERTY(EditDefaultsOnly, Category = Item)
	TSubclassOf<AItem> ItemClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EItemName ItemName;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = Item, meta = (AllowPrivateAccess = "true"))
	UPickUpComponent* PickUpComponent = nullptr;

	/** Default HUD anchor; extra UInteractionPointComponents can be added in BP. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Item|Interaction")
	TObjectPtr<UInteractionPointComponent> DefaultPickupInteractionPoint;
	UPROPERTY()
	TObjectPtr<AItem> ItemPtr = nullptr;
	UPROPERTY(SaveGame)
	FGuid ItemInstanceID;
protected:
	// 무기 여부와 스택 여부는 ItemClass에서 읽는다. 탄창만 ItemClass가 총을 가리키므로 따로 지정한다.
	UPROPERTY(EditAnywhere)
	bool bIsMagazine = false;
	UPROPERTY(EditAnywhere, SaveGame)
	int32 NumAmmo = 10;
	UPROPERTY(EditAnywhere, SaveGame, Category = "Item", meta = (ClampMin = "1"))
	int32 ItemNum = 1;
	UPROPERTY(SaveGame)
	FItemInstanceSaveData DroppedItemState;
	// True when the spawn system chose NumAmmo, so a newly acquired firearm uses it as reserve ammo.
	UPROPERTY(SaveGame)
	bool bHasSpawnQuantity = false;
	// INDEX_NONE: not a dropped firearm, or dropped before these values existed.
	UPROPERTY(SaveGame)
	int32 DroppedReserveAmmo = INDEX_NONE;
	UPROPERTY(SaveGame)
	int32 DroppedMagazineAmmo = INDEX_NONE;
	UPROPERTY(EditAnywhere)
	FVector PoolLocation = FVector(0.f, 0.f, 0.f);
public:
	EItemName GetItemName() const { return DroppedItemState.IsValid() ? DroppedItemState.ItemName : ItemName; }
	bool IsWeapon() const; // Firearms only.
	bool IsThrowableWeapon() const;
	bool IsMeleeWeapon() const;
	bool IsMagazine() const { return bIsMagazine; }
	bool IsStackable() const;
	int32 GetAmmo() const { return NumAmmo; }
};
