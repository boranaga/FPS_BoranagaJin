#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "BatteryItem.generated.h"

UCLASS()
class FPS_BORANAGAJIN_API ABatteryItem : public AItem
{
	GENERATED_BODY()

public:
	ABatteryItem();

public:
	virtual bool UseItem(ACharacterPlayer* UsingCharacter) override;

	UFUNCTION(BlueprintPure, Category = "Battery")
	bool HasCharge() const
	{
		return BatteryCharge > 0.0f;
	}

	UFUNCTION(BlueprintPure, Category = "Battery")
	float GetBatteryCharge() const
	{
		return BatteryCharge;
	}

protected:
	/** 이 배터리를 장착했을 때 제공되는 충전량 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Battery",
		meta = (ClampMin = "0.0"))
	float BatteryCharge = 100.0f;
};