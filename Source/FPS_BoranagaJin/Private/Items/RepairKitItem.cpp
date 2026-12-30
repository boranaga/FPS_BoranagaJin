#include "Items/RepairKitItem.h"

ARepairKitItem::ARepairKitItem()
{
	PrimaryActorTick.bCanEverTick = false;
	ItemName = EItemName::ItemName_RepairKit;
	bIsStackable = true;
}

bool ARepairKitItem::UseItem(ACharacterPlayer* UsingCharacter)
{
	return false;
}
