#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/SaveableActorInterface.h"
#include "ItemSpawnPoint.generated.h"

class AItem;
class UArrowComponent;
class UBillboardComponent;
class UTextRenderComponent;

/** 아이템 랜덤 생성 박스. 배치 위치와 조건만 가지며, 무엇을 생성할지는 UItemSpawnSubsystem이 결정한다. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AItemSpawnPoint : public AActor, public ISaveableActorInterface
{
	GENERATED_BODY()

public:
	AItemSpawnPoint();

	/** None이면 Config의 비중에 따라 카테고리가 정해진다. 지정하면 이 클래스의 하위 아이템만 생성된다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item Spawn", meta = (AllowAbstract = "true"))
	TSubclassOf<AItem> CategoryClass;

	/** 필수 아이템의 RequiredPointTag와 비교하는 태그. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item Spawn")
	TArray<FName> SpawnPointTags;

	/** false이면 필수 아이템을 이 박스에 배치하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item Spawn")
	bool bAllowGuaranteedItems = true;

	/** 박스를 기준으로 한 생성 위치와 회전. Scale은 사용하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item Spawn")
	FTransform SpawnOffset;

	/** 아래쪽 5m 안의 바닥에 맞춘 뒤 SpawnOffset을 적용한다. 바닥이 없으면 박스 위치를 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item Spawn")
	bool bSnapToGround = false;

	FTransform GetSpawnTransform() const;

	UFUNCTION(BlueprintPure, Category = "Item Spawn")
	bool IsResolved() const { return bResolved; }
	const TSoftClassPtr<AItem>& GetResolvedItemClass() const { return ResolvedItemClass; }
	bool WasResolvedAsGuaranteed() const { return bResolvedAsGuaranteed; }

	/** ItemClass가 null이면 생성할 후보가 없어 비워 둔 박스로 기록한다. */
	void MarkResolved(TSubclassOf<AItem> ItemClass, bool bGuaranteed);
	void ResetResolved();

	virtual FGuid GetInstanceID() const override { return InstanceID; }
	virtual bool ShouldSaveTransform() const override { return false; }

	virtual void PostActorCreated() override;
	virtual void OnConstruction(const FTransform& Transform) override;
#if WITH_EDITOR
	virtual void PostEditImport() override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
	virtual void CheckForErrors() override;
#endif

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** 세이브에서 이 박스를 찾는 ID. 레벨에 저장되며 복제하면 새로 발급된다. */
	UPROPERTY(VisibleInstanceOnly, Category = "Save")
	FGuid InstanceID;

	/** 이미 생성을 마친 박스는 로드 후 다시 생성하지 않는다. */
	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
	bool bResolved = false;

	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
	TSoftClassPtr<AItem> ResolvedItemClass;

	UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
	bool bResolvedAsGuaranteed = false;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UBillboardComponent> SpriteComponent;
	UPROPERTY()
	TObjectPtr<UArrowComponent> ArrowComponent;
	UPROPERTY()
	TObjectPtr<UTextRenderComponent> LabelComponent;
#endif
};
