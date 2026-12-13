#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Items/Spawn/ItemRarity.h"
#include "ItemSpawnConfig.generated.h"

class AItem;

/** 카테고리 하나의 비중과 분산 규칙. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FItemSpawnCategoryRule
{
	GENERATED_BODY()

	/** 카테고리를 대표하는 기반 클래스. 아이템은 조건을 만족하는 규칙 중 가장 구체적인 규칙에 속한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (AllowAbstract = "true"))
	TSubclassOf<AItem> BaseClass;

	/** 전체 박스에서 차지할 상대 비중. 합이 100이 아니어도 내부에서 정규화한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (ClampMin = "0"))
	float Ratio = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (ClampMin = "0"))
	int32 MinCount = 0;

	/** -1이면 제한하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (ClampMin = "-1"))
	int32 MaxCount = -1;

	/** 같은 카테고리 사이의 목표 간격(cm). 0이면 Dispersion.DefaultSpacing을 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Category", meta = (ClampMin = "0"))
	float PreferredSpacing = 0.f;
};

/** 일반 랜덤 생성의 후보 아이템. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FItemSpawnPoolEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	TSoftClassPtr<AItem> ItemClass;

	/** 0보다 크면 아이템의 희귀도와 SpawnWeightOverride 대신 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "0"))
	float WeightOverride = 0.f;

	/** 생성 수량 범위. Min이 0이면 픽업 BP의 기본값을 사용한다. 무기와 투척 무기는 탄약 수로 적용된다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item")
	FInt32Interval Quantity = FInt32Interval(0, 0);

	/** 필수 생성까지 포함한 맵 전체의 최대 개수. -1이면 제한하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Item", meta = (ClampMin = "-1"))
	int32 MaxPerMap = -1;
};

/** 한 게임에 반드시 생성되어야 하는 아이템. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FItemSpawnGuaranteedEntry
{
	GENERATED_BODY()

	/** ItemPool에 없거나 bCanRandomSpawn이 false인 아이템도 지정할 수 있다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed")
	TSoftClassPtr<AItem> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed", meta = (ClampMin = "1"))
	int32 MinCount = 1;

	/** MinCount보다 크면 새 게임마다 [MinCount, MaxCount]에서 정한다. 그 외에는 MinCount로 고정된다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed", meta = (ClampMin = "0"))
	int32 MaxCount = 0;

	/** 필수 개수를 채운 뒤 일반 랜덤 생성에서도 나올 수 있는지 여부. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed")
	bool bAllowExtraRandomSpawns = true;

	/** None이 아니면 이 태그를 가진 박스에만 배치한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed")
	FName RequiredPointTag = NAME_None;

	/** 같은 필수 아이템 사이의 목표 간격(cm). 0이면 카테고리 간격을 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed", meta = (ClampMin = "0"))
	float PreferredSpacing = 0.f;

	/** 0이면 픽업 BP의 기본 수량을 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Guaranteed", meta = (ClampMin = "0"))
	int32 Quantity = 0;
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FItemSpawnDispersionSettings
{
	GENERATED_BODY()

	/** 같은 카테고리 사이의 기본 목표 간격(cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dispersion", meta = (ClampMin = "1"))
	float DefaultSpacing = 1500.f;

	/** 높이 차이에 곱하는 배율. 크게 할수록 다른 층을 멀리 떨어진 것으로 본다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dispersion", meta = (ClampMin = "0"))
	float VerticalDistanceScale = 3.f;

	/** 같은 ARoom 안의 거리를 (1 + 이 값)으로 나눈다. 0이면 방을 고려하지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dispersion", meta = (ClampMin = "0"))
	float SameRoomPenalty = 1.f;

	/** 분산을 개선하는 교환 시도 횟수 = 자유 박스 수 * 이 값. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dispersion", meta = (ClampMin = "0", ClampMax = "1000"))
	int32 SwapIterationsPerPoint = 30;

	/** 간격의 절반 안에 같은 아이템이 있을 때 곱하는 가중치. 1이면 희귀도 가중치만 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dispersion", meta = (ClampMin = "0.01", ClampMax = "1"))
	float NearbyDuplicateWeightScale = 0.3f;
};

/** 맵별 아이템 랜덤 생성 정책. */
UCLASS(BlueprintType)
class FPS_BORANAGAJIN_API UItemSpawnConfig : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UItemSpawnConfig();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Categories", meta = (TitleProperty = "BaseClass"))
	TArray<FItemSpawnCategoryRule> Categories;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Items", meta = (TitleProperty = "ItemClass"))
	TArray<FItemSpawnPoolEntry> ItemPool;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Guaranteed", meta = (TitleProperty = "ItemClass"))
	TArray<FItemSpawnGuaranteedEntry> GuaranteedItems;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rarity")
	TMap<EItemRarity, float> RarityWeights;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Distribution")
	FItemSpawnDispersionSettings Dispersion;

	/** 0이면 새 게임마다 다른 시드를 사용한다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Debug")
	int32 FixedSeed = 0;

	/** ItemClass가 속하는 가장 구체적인 카테고리의 인덱스. 없으면 INDEX_NONE. */
	int32 FindCategoryIndex(const UClass* ItemClass) const;

	/** 맵 오버라이드 > 아이템 오버라이드 > 희귀도 순으로 가중치를 결정한다. */
	float GetItemWeight(const FItemSpawnPoolEntry& Entry, const AItem& ItemDefaults) const;

	/** ItemPickUpClass가 지정되어 있고, 그 픽업을 주웠을 때 실제로 ItemClass를 얻는지 확인한다. */
	static bool HasValidPickUp(const UClass& ItemClass);

#if WITH_EDITOR
	/** AItem 파생 Blueprint를 찾아 ItemPool에 없는 항목만 추가한다. 기존 항목은 유지한다. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Items")
	void RefreshItemPoolFromAssetRegistry();

	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
