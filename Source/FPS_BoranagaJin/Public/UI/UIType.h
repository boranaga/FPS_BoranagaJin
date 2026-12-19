#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "UIType.generated.h"


//MEMO: Deprecated
UENUM(BlueprintType)
enum class EUIZOrder : uint8
{
	Stamina = 0,
	Interaction = 1,
	WeaponAim = 2,
	Inventory = 100,
	ItemTool = 101,
	ThrowableWeaponInventory = 102,
};

UENUM(BlueprintType)
enum class EUIType : uint8
{
	Base UMETA(DisplayName = "BaseUIWidget"),
	MainMenu UMETA(DisplayName = "MainMenu"),
	MapSelectMenu UMETA(DisplayName = "MapSelectMenu"),
	MapSelectEntry UMETA(DisplayName = "MapSelectEntry"),
	SaveFileSlotMenu UMETA(DisplayName = "SaveFileSlotMenu"),
	SaveFileSlotEntry UMETA(DisplayName = "SaveFileSlotEntry"),
	PauseMenu UMETA(DisplayName = "PauseMenu"),
	GameOver UMETA(DisplayName = "GameOver"),
	GameResultLog UMETA(DisplayName = "GameResultLog"),
	GameResultEntry UMETA(DisplayName = "GameResultEntry"),
	WeaponAim UMETA(DisplayName = "WeaponAimUIWidget"),
	AmmoCounter UMETA(DisplayName = "AmmoCounterWidget"),
	Stamina UMETA(DisplayName = "StaminaWidget"),
	Health UMETA(DisplayName = "HealthWidget"),
	Inventory UMETA(DisplayName = "InventoryWidget"),
	ThrowableWeaponInventory UMETA(DisplayName = "ThrowableWeaponInventoryWidget"),
	QuickSlot UMETA(DisplayName = "QuickSlotWidget"),
	Interaction UMETA(DisplayName = "InteractionWidget"),
	ExitDoor UMETA(DisplayName = "ExitDoor"),
	SettingsMenu UMETA(DisplayName = "SettingsMenu")
};
ENUM_RANGE_BY_FIRST_AND_LAST(EUIType, EUIType::Base, EUIType::SettingsMenu);

UCLASS()
class FPS_BORANAGAJIN_API AUIType : public AActor
{
	GENERATED_BODY()
public:
	AUIType();
};