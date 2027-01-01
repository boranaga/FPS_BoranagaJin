

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemName.h"
#include "PoolableActorInterface.h"
#include "Interface/SaveableActorInterface.h"
#include "Items/Spawn/ItemRarity.h"
#include "Item.generated.h"

class ACharacterPlayer;
class AItemPickUp;
class UDataTable;
class UAnimInstance;
class UAnimMontage;

struct FItemInstanceSaveData;

UCLASS()
class FPS_BORANAGAJIN_API AItem : public AActor, public IPoolableActorInterface, public ISaveableActorInterface
{
	GENERATED_BODY()

public:
	AItem();
protected:
	virtual void BeginPlay() override;
public:
	virtual void Tick(float DeltaTime) override;
	virtual void InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr);
	virtual void InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr);
	virtual bool UseItem(ACharacterPlayer* UsingCharacter);
	// 사용에 성공했을 때 인벤토리에서 한 개를 소모하는 아이템인지 여부
	virtual bool IsConsumable() const { return true; }

	// Shared input gate for player-driven item actions. Do not use for passive effects
	// or explicit inventory UI transactions (e.g. consuming a battery).
	UFUNCTION(BlueprintPure, Category = "Item|Input")
	bool IsGameplayItemInputBlocked() const;
	virtual void OnGameplayItemInputBlockChanged(bool bBlocked);

	virtual void Equip(ACharacterPlayer* TargetCharacter);
	virtual void Unequip(ACharacterPlayer* TargetCharacter);

	// 발사, 투척, 재장전, 교체 등이 진행 중인 상태. 이 동안에는 버리거나 다른 아이템을 주울 수 없다.
	virtual bool IsBusy() const { return false; }
	// 다른 아이템으로 교체를 시작할 수 있는 상태. 장착하는 도중의 교체는 허용한다.
	virtual bool CanBeUnequipped() const { return true; }
	virtual bool IsEquipFinished() const { return false; }
	virtual void SetInputActionBinding() {}
	virtual void ResetInputActionBinding() {}
protected:
	// 해제 몽타주가 끝나도 마지막 자세를 유지한다. 공유 에셋이 아닌 재생 중인 인스턴스에만 적용한다.
	static void HoldMontageAtEnd(UAnimInstance* AnimInstance, const UAnimMontage* Montage);
	UPROPERTY(EditAnywhere, Category = Weapon)
	TSoftObjectPtr<UDataTable> ItemDataTable;
	UPROPERTY() UDataTable* LoadedItemTable = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EItemName ItemName = EItemName::ItemName_Base;
	// Stable inventory and save identifier. Also the row name in ItemDataTable.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName ItemID;
	UPROPERTY(VisibleAnywhere)
	int32 ItemNum = 1;
	UPROPERTY()
	ACharacterPlayer* Character = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsStackable = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bIsWeapon = false;
	UPROPERTY(VisibleAnywhere)
	bool bWasInitialized = false;

	UPROPERTY(EditAnywhere, Category = "ItemPickUp")
	TSubclassOf<AItemPickUp> ItemPickUpClass;
	UPROPERTY()
	TObjectPtr<AItemPickUp> ItemPickUp = nullptr;
	//UPROPERTY()
	//AItemPickUp* ItemPickUp = nullptr;
public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ItemImage")
	UTexture2D* ItemImage;

	virtual bool IsDepleted() const { return false; }
	/** Nearly used up, but not depleted yet. */
	virtual bool IsRunningLow() const { return false; }
	/** Battery powered and low or depleted: the inventory offers the battery replacement. */
	virtual bool NeedsBatteryReplacement() const { return false; }
	/** Puts in a new battery with this charge. The old charge is lost. The inventory uses up the battery item itself. */
	virtual bool ReplaceBatteryByCharge(float NewBatteryCharge) { return false; }
	/** True if the owning inventory holds a battery to swap in. */
	bool HasSpareBattery() const;
	UTexture2D* GetInventoryImage() const;
protected:
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DepletedItemImage;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> LowItemImage;
public:
	EItemName GetItemName() const { return ItemName; }
	FName GetItemID() const { return ItemID; }
	/** Name shown to the player in the inventory. */
	virtual FText GetItemDisplayName() const;
	virtual int32 GetItemNum() const { return ItemNum; }
	// GetItemNum may be overridden by a weapon to expose ammunition.
	int32 GetStackItemNum() const { return ItemNum; }
	void SetItemNum(int32 NewItemNum);
	bool IsStackable() const { return bIsStackable; }
	bool IsWeapon() const { return bIsWeapon; }
protected:
	virtual void LoadItemData();
	virtual bool AttachItemToPlayer(ACharacterPlayer* TargetCharacter);
#pragma region RandomSpawn
public:
	TSubclassOf<AItemPickUp> GetItemPickUpClass() const { return ItemPickUpClass; }
	EItemRarity GetRarity() const { return Rarity; }
	float GetSpawnWeightOverride() const { return SpawnWeightOverride; }
	bool CanRandomSpawn() const { return bCanRandomSpawn; }
protected:
	// Chance tier within the item's category. UItemSpawnConfig::RarityWeights maps it to a weight.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn")
	EItemRarity Rarity = EItemRarity::Common;
	// Replaces the rarity weight when greater than zero.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn", meta = (ClampMin = "0"))
	float SpawnWeightOverride = 0.f;
	// Disable for quest items. They can still be listed in UItemSpawnConfig::GuaranteedItems.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn")
	bool bCanRandomSpawn = true;
#pragma endregion
#pragma region SaveableActorInterface
#if WITH_EDITOR
	virtual void PostEditImport() override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
public:
	virtual FGuid GetInstanceID() const override
	{
		return InstanceID;
	}
	virtual bool IsRuntimeSpawned() const override
	{
		return bRuntimeSpawned;
	}
	virtual bool ShouldSaveTransform() const override
	{
		return false;
	}
	virtual void OnAfterLoad() override;
	virtual void SetRuntimeSpawned(bool bIsRuntimeSpawned) override;
protected:
	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item|Save")
	FGuid InstanceID;
	UPROPERTY(Transient)
	bool bRuntimeSpawned = false;
#pragma endregion
#pragma region PoolableActorInterface
public:
	virtual void SetOwningPool(UObjectPoolSubsystem* NewPool) override;
	virtual void OnActivateFromPool() override;
	virtual void OnDeactivateToPool() override;
	virtual bool IsActiveInPool() const override;
	// 런타임에 만든 아이템은 주울 때마다 새로 생성되므로 남겨 두지 않는다. 레벨에 배치된 아이템만 풀에 남는다.
	virtual bool ShouldDestroyOnReturn() const override { return bRuntimeSpawned; }
	void DeactivateItemAndGetItemPickUp(); // Legacy wrapper.
	// Create the world pickup first; the inventory clears references before returning this actor.
	bool CreateDroppedItemPickUp();
	void DeactivateItem();
private:
	FVector FindDropLocation() const;

	/** Closest place around DropLocation where the pickup lies next to the others. Returns DropLocation if there is none. */
	FVector FindFreeDropLocation(const AItemPickUp& Pickup, const FVector& DropLocation) const;
	UPROPERTY()
	TObjectPtr<UObjectPoolSubsystem> OwningPool;
	bool bIsActiveInPool = false;
#pragma endregion
#pragma region SaveAndLoad
public:
	// WriteItemSaveData()를 const 함수로 만들지 않은 이유는 Unreal의 Serialize()가 일반적으로 비-const 함수이기 때문임
	// 억지로 const_cast를 사용하는 것보다 저장 함수 자체를 비-const로 두는 것이 나음
	virtual bool WriteItemSaveData(FItemInstanceSaveData& OutSaveData);
	virtual bool LoadItemSaveData(const FItemInstanceSaveData& SaveData);
	//직렬화된 프로퍼티 복원 이후 실행되는 후처리 함수
	virtual void OnItemStateRestored();
#pragma endregion
};
