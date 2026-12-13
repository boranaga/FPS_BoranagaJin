#pragma once

#include "CoreMinimal.h"
#include "PlayableMapInfo.generated.h"

class UItemSpawnConfig;

USTRUCT(BlueprintType)
struct FPlayableMapInfo
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UWorld> LevelAsset;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UTexture2D> Thumbnail;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FText Description;

	/** Random item spawn policy for this map. Empty uses the game instance default. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TSoftObjectPtr<UItemSpawnConfig> ItemSpawnConfig;

	bool IsValid() const
	{
		return !LevelAsset.IsNull();
	}
};