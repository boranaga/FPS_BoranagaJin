#include "Items/GasMaskItem.h"

AGasMaskItem::AGasMaskItem()
{
    ItemName = EItemName::ItemName_GasMask;
    ItemID = TEXT("GasMask");
    ItemRowName = ItemID;
}

float AGasMaskItem::GetMaxFilterDurability() const
{
    return FMath::IsFinite(MaxFilterDurability) ? FMath::Max(1.f, MaxFilterDurability) : 100.f;
}

float AGasMaskItem::ConsumeGasProtection(float ExposureSeconds)
{
    if (!HasAuthority() || !IsEquipped() || IsDepleted() ||
        !FMath::IsFinite(ExposureSeconds) || ExposureSeconds <= 0.f)
    {
        return 0.f;
    }

    const float LossRate = FMath::IsFinite(DurabilityLossPerSecond)
        ? FMath::Max(0.01f, DurabilityLossPerSecond)
        : 1.f;
    const float SecondsUntilDepleted = FilterDurability / LossRate;
    if (SecondsUntilDepleted <= ExposureSeconds)
    {
        FilterDurability = 0.f;
        return SecondsUntilDepleted;
    }

    FilterDurability = FMath::Max(0.f, FilterDurability - LossRate * ExposureSeconds);
    return ExposureSeconds;
}

void AGasMaskItem::OnActivateFromPool()
{
    Super::OnActivateFromPool();
    // Dropped pickups and inventory saves deserialize their snapshot after activation.
    FilterDurability = GetMaxFilterDurability();
}

void AGasMaskItem::OnItemStateRestored()
{
    Super::OnItemStateRestored();
    FilterDurability = FMath::IsFinite(FilterDurability)
        ? FMath::Clamp(FilterDurability, 0.f, GetMaxFilterDurability())
        : 0.f;
}
