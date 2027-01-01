#pragma once

#include "CoreMinimal.h"
#include "Engine/TimerHandle.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "WeaponLightAttachmentItem.generated.h"

class USpotLightComponent;

/** Weapon light. Uses up its battery while it is on, like AFlashlightItem. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AWeaponLightAttachmentItem : public AWeaponAttachmentItem
{
    GENERATED_BODY()

public:
    AWeaponLightAttachmentItem();
    virtual void PostInitializeComponents() override;
    virtual void OnActivateFromPool() override;
    virtual void OnItemStateRestored() override;

    /** Stays off with an empty battery. */
    void ToggleLight();

    /** Switched on. Also true in the short dark moments of the low battery flicker. */
    UFUNCTION(BlueprintPure, Category = "Weapon Attachment|Light")
    bool IsLightOn() const { return bLightOn; }

    /** Shines from this component while the weapon is put away (both hands on a ladder). nullptr = from the weapon again. */
    void SetCarrier(USceneComponent* NewCarrier);

#pragma region Battery
public:
    UFUNCTION(BlueprintPure, Category = "Weapon Attachment|Battery")
    float GetCurrentBatteryCharge() const { return CurrentBatteryCharge; }
    UFUNCTION(BlueprintPure, Category = "Weapon Attachment|Battery")
    float GetBatteryPercent() const;

    virtual bool IsDepleted() const override { return CurrentBatteryCharge <= UE_KINDA_SMALL_NUMBER; }
    virtual bool IsRunningLow() const override { return !IsDepleted() && GetBatteryPercent() <= LowBatteryPercent; }
    virtual bool NeedsBatteryReplacement() const override { return IsDepleted() || IsRunningLow(); }
    /** A light that is on stays on. One that went out with the empty battery has to be switched on again. */
    virtual bool ReplaceBatteryByCharge(float NewBatteryCharge) override;

protected:
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery", meta = (ClampMin = "1.0"))
    float MaxBatteryCharge = 200.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery", meta = (ClampMin = "0.0"))
    float BatteryDrainAmount = 1.f;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery", meta = (ClampMin = "0.01"))
    float BatteryDrainInterval = 1.f;
    /** At or below this share of MaxBatteryCharge: orange icon, short flickers now and then. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery", meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float LowBatteryPercent = 0.2f;
    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Weapon Attachment|Battery")
    float CurrentBatteryCharge = 200.f;

    /** Steady light (s) between two flickers, random from X to Y. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery")
    FVector2D LowBatteryFlickerPause = FVector2D(4.0, 8.0);
    /** How often the light goes out in one flicker, random from X to Y. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery")
    FIntPoint LowBatteryBlinks = FIntPoint(2, 4);
    /** Length (s) of each dark and each lit part within one flicker, random from X to Y. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon Attachment|Battery")
    FVector2D LowBatteryBlinkTime = FVector2D(0.04, 0.14);

private:
    /** Starts or stops the drain and the flicker to match bLightOn and the charge. */
    void RefreshBatteryTimers();
    void DrainBattery();
    void UpdateFlicker();
    void ScheduleFlicker(const FVector2D& Delay);
    /** The inventory refreshes the icon and the battery button. */
    void NotifyBatteryStateChanged() const;

    FTimerHandle BatteryDrainTimerHandle;
    FTimerHandle FlickerTimerHandle;
    /** Time (s) left to the next drain when the light went off. 0 = start a full interval. */
    float BatteryDrainTimeLeft = 0.f;
    /** Light changes left in the running flicker, 0 = waiting for the next one. Odd = dark. */
    int32 FlickerStepsLeft = 0;
#pragma endregion

protected:
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void OnMountPresentationChanged() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Weapon Attachment|Light")
    TObjectPtr<USpotLightComponent> WeaponSpotLight;

private:
    bool bLightOn = false;
    TWeakObjectPtr<USceneComponent> CarrierComponent;
    FTransform LightOnWeapon;
};
