#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "CraftingMaterialItem.generated.h"

/**
 * Ingredient for the crafting system (Docs/ItemCraftingSystem.md), which does not exist yet. It has no use of its own.
 * Each material is a Blueprint of this class with its own ItemID, which recipes refer to.
 */
UCLASS(Abstract)
class FPS_BORANAGAJIN_API ACraftingMaterialItem : public AItem
{
	GENERATED_BODY()
public:
	ACraftingMaterialItem();
	virtual bool UseItem(ACharacterPlayer* UsingCharacter) override;
};
