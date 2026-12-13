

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
protected:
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
	UTexture2D* GetInventoryImage() const;
protected:
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DepletedItemImage;
public:
	EItemName GetItemName() const { return ItemName; }
	FName GetItemID() const { return ItemID; }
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
	void DeactivateItemAndGetItemPickUp(); // Legacy wrapper.
	// Create the world pickup first; the inventory clears references before returning this actor.
	bool CreateDroppedItemPickUp();
	void DeactivateItem();
private:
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
