

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
//#include "Items/Weapons/WeaponName.h"
#include "PlayableMapInfo.h"

#include "DefaultGameInstance.generated.h"

class UItemSpawnConfig;

/**
 *
 */
UCLASS()
class FPS_BORANAGAJIN_API UCustomGameInstance : public UGameInstance
{
	GENERATED_BODY()
public:
	const TSoftObjectPtr<UWorld>& GetMainMenuLevel() const
	{
		return MainMenuLevel;
	}
	const TArray<FPlayableMapInfo>& GetPlayableMaps() const { return PlayableMaps; }
	const TSoftObjectPtr<UItemSpawnConfig>& GetDefaultItemSpawnConfig() const { return DefaultItemSpawnConfig; }

	const TSoftObjectPtr<UWorld>& GetFirstGameLevel() const
	{
		return FirstGameLevel;
	}
	const TSoftObjectPtr<UWorld>& GetSecondGameLevel() const
	{
		return SecondGameLevel;
	}

private:
	UPROPERTY(EditDefaultsOnly, Category = "Game Flow|Levels")
	TSoftObjectPtr<UWorld> MainMenuLevel;

	UPROPERTY(EditDefaultsOnly, Category = "Level")
	TArray<FPlayableMapInfo> PlayableMaps;

	// Used by maps that are not listed above or have no ItemSpawnConfig of their own.
	UPROPERTY(EditDefaultsOnly, Category = "Item Spawn")
	TSoftObjectPtr<UItemSpawnConfig> DefaultItemSpawnConfig;

	UPROPERTY(EditDefaultsOnly, Category = "Game Flow|Levels")
	TSoftObjectPtr<UWorld> FirstGameLevel;
	UPROPERTY(EditDefaultsOnly, Category = "Game Flow|Levels")
	TSoftObjectPtr<UWorld> SecondGameLevel;
};
