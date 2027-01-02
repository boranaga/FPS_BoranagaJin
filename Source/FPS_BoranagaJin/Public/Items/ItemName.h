#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemName.generated.h"

UENUM(BlueprintType)
enum class EItemName : uint8
{
	ItemName_Base UMETA(DisplayName = "BaseItem"),
	ItemName_Rifle UMETA(DisplayName = "Rifle"),
	ItemName_ShotGun UMETA(DisplayName = "ShotGun"),
	ItemName_RocketLauncher UMETA(DisplayName = "RocketLauncher"),
	ItemName_Pistol UMETA(DisplayName = "Pistol"),
	ItemName_FlareGun UMETA(DisplayName = "FlareGun"),
	ItemName_Grenade UMETA(DisplayName = "Grenade"),
	ItemName_SmokeGrenade UMETA(DisplayName = "SmokeGrenade"),
	ItemName_Bandage UMETA(DisplayName = "Bandage"),
	ItemName_FlashLight UMETA(DisplayName = "FlashLight"),
	ItemName_Battery UMETA(DisplayName = "Battery"),
	ItemName_Dummy UMETA(DisplayName = "DummyItem"),
	ItemName_ExitDoor_KeyCard UMETA(DisplayName = "KeyCard"),
	ItemName_ExitDoor_Fuse UMETA(DisplayName = "Fuse"),
	ItemName_ExitDoor_Chip UMETA(DisplayName = "Chip"),
	ItemName_None UMETA(DisplayName = "None"),
	ItemName_Headgear UMETA(DisplayName = "Headgear"),
	ItemName_GasMask UMETA(DisplayName = "Gas Mask"),
	ItemName_WeaponAttachment UMETA(DisplayName = "Weapon Attachment"),
	// Needed to unlock an exit. ItemName_Battery is the flashlight battery.
	ItemName_ExitDoor_Battery UMETA(DisplayName = "Exit Battery"),
	ItemName_Flashbang UMETA(DisplayName = "Flashbang"),
	ItemName_NightVision UMETA(DisplayName = "Night Vision"),
	ItemName_Molotov UMETA(DisplayName = "Molotov"),
	ItemName_Flare UMETA(DisplayName = "Flare"),
	ItemName_ChemLight UMETA(DisplayName = "ChemLight"),
	ItemName_RepairKit UMETA(DisplayName = "Repair Kit"),
	ItemName_SniperRifle UMETA(DisplayName = "SniperRifle"),
	ItemName_Flamethrower UMETA(DisplayName = "Flamethrower"),
	ItemName_Crowbar UMETA(DisplayName = "Crowbar"),
	ItemName_PipeWrench UMETA(DisplayName = "Pipe Wrench"),
	// Crafting materials (ACraftingMaterialItem)
	ItemName_Sensor UMETA(DisplayName = "Sensor"),
	ItemName_Adhesive UMETA(DisplayName = "Adhesive"),
	ItemName_Ethanol UMETA(DisplayName = "Ethanol"),
	ItemName_Metal UMETA(DisplayName = "Metal"),
	ItemName_Plastic UMETA(DisplayName = "Plastic"),
	ItemName_Oil UMETA(DisplayName = "Oil")
};
ENUM_RANGE_BY_FIRST_AND_LAST(EItemName, EItemName::ItemName_Base, EItemName::ItemName_Oil);

UCLASS()
class FPS_BORANAGAJIN_API AItemName : public AActor
{
	GENERATED_BODY()
public:
	AItemName();
};
