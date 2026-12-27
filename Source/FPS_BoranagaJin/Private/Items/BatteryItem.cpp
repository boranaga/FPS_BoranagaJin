#include "Items/BatteryItem.h"

ABatteryItem::ABatteryItem()
{
	PrimaryActorTick.bCanEverTick = false;

	ItemName = EItemName::ItemName_Battery;

	bIsStackable = true;
}

bool ABatteryItem::UseItem(ACharacterPlayer* UsingCharacter)
{
	/*
	 * 배터리는 직접 사용하지 않는다. 손전등 슬롯의 배터리 교체 버튼이
	 * UInventorySystemComponent::ReplaceFlashlightBattery()로 하나를 소모한다.
	 */
	return false;
}
