#pragma once

#include "CoreMinimal.h"
#include "Items/HeadgearItem.h"
#include "GasMaskItem.generated.h"

UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AGasMaskItem : public AHeadgearItem
{
    GENERATED_BODY()

public:
    AGasMaskItem();

    UFUNCTION(BlueprintPure, Category = "Gas Mask|Filter")
    float GetFilterDurability() const { return FilterDurability; }

    UFUNCTION(BlueprintPure, Category = "Gas Mask|Filter")
    float GetMaxFilterDurability() const;

    UFUNCTION(BlueprintPure, Category = "Gas Mask|Filter")
    bool IsFilterDepleted() const { return IsDepleted(); }

    virtual bool IsDepleted() const override { return FilterDurability <= 0.f; }
    virtual float ConsumeGasProtection(float ExposureSeconds) override;
    virtual void OnActivateFromPool() override;
    virtual void OnItemStateRestored() override;

private:
    UPROPERTY(EditDefaultsOnly, Category = "Gas Mask|Filter", meta = (ClampMin = "1.0"))
    float MaxFilterDurability = 100.f;

    UPROPERTY(EditDefaultsOnly, Category = "Gas Mask|Filter", meta = (ClampMin = "0.01"))
    float DurabilityLossPerSecond = 1.f;

    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Gas Mask|Filter")
    float FilterDurability = 100.f;
};
