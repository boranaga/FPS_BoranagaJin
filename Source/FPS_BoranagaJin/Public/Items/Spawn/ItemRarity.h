#pragma once

#include "CoreMinimal.h"
#include "ItemRarity.generated.h"

/** 같은 카테고리 안에서의 생성 확률 등급. 실제 가중치는 UItemSpawnConfig::RarityWeights가 결정한다. */
UENUM(BlueprintType)
enum class EItemRarity : uint8
{
	Common,
	Uncommon,
	Rare,
	Epic,
	Legendary
};
