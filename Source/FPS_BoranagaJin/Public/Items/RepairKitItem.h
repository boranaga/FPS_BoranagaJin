#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "RepairKitItem.generated.h"

/** Used up by repairs (UPlayerRepairComponent). It has no use of its own. */
UCLASS()
class FPS_BORANAGAJIN_API ARepairKitItem : public AItem
{
	GENERATED_BODY()
public:
	ARepairKitItem();
	virtual bool UseItem(ACharacterPlayer* UsingCharacter) override;
};
