#include "Items/GasMaskItem.h"

#include "Camera/PlayerCameraManager.h"
#include "Characters/Player/CharacterPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Items/GasMaskCameraModifier.h"

AGasMaskItem::AGasMaskItem()
{
    ItemName = EItemName::ItemName_GasMask;
    ItemID = TEXT("GasMask");
    PrimaryActorTick.bCanEverTick = true;
}

void AGasMaskItem::Equip(ACharacterPlayer* TargetCharacter)
{
    Super::Equip(TargetCharacter);
    SetActorTickEnabled(IsEquipped());
}

void AGasMaskItem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!IsEquipped())
    {
        SetActorTickEnabled(false);
        return;
    }

    // Not in Equip: a loaded mask can be worn before the player has a controller.
    const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
    APlayerCameraManager* Camera = Controller && Controller->IsLocalController() ? Controller->PlayerCameraManager.Get() : nullptr;
    if (!Camera)
    {
        return;
    }
    UCameraModifier* Modifier = Camera->FindCameraModifierByClass(UGasMaskCameraModifier::StaticClass());
    if (!Modifier)
    {
        Modifier = Camera->AddNewCameraModifier(UGasMaskCameraModifier::StaticClass());
    }
    if (UGasMaskCameraModifier* View = Cast<UGasMaskCameraModifier>(Modifier))
    {
        View->PutOn(this);
    }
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
