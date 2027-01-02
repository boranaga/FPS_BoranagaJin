#include "Items/CraftingMaterialItem.h"

ACraftingMaterialItem::ACraftingMaterialItem()
{
	PrimaryActorTick.bCanEverTick = false;
	bIsStackable = true;
	// Without recipes they would only take places away from useful items.
	bCanRandomSpawn = false;
}

bool ACraftingMaterialItem::UseItem(ACharacterPlayer* UsingCharacter)
{
	// Failing keeps the item in the inventory.
	return false;
}
