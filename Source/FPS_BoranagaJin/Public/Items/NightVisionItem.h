#pragma once

#include "CoreMinimal.h"
#include "Items/HeadgearItem.h"
#include "Items/NightVisionViewSettings.h"
#include "NightVisionItem.generated.h"

class UHealthComponent;
class UNightVisionCameraModifier;
class USpotLightComponent;
enum class ESoundID : uint8;

/** Night vision goggles: power, battery and the infrared light. The picture is UNightVisionCameraModifier. See Docs/NightVision_Design.md. */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ANightVisionItem : public AHeadgearItem
{
	GENERATED_BODY()

public:
	ANightVisionItem();

	virtual void PostInitializeComponents() override;
	virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
	virtual void OnActivateFromPool() override;
	virtual void OnDeactivateToPool() override;
	virtual void OnItemStateRestored() override;

	/** Player input. False if it is not worn or has no charge. */
	UFUNCTION(BlueprintCallable, Category = "Night Vision")
	bool TogglePower();
	UFUNCTION(BlueprintPure, Category = "Night Vision")
	bool IsPoweredOn() const { return bIsPoweredOn; }

	UFUNCTION(BlueprintPure, Category = "Night Vision|Battery")
	float GetBatteryPercent() const;
	UFUNCTION(BlueprintPure, Category = "Night Vision|Battery")
	float GetCurrentBatteryCharge() const { return CurrentBatteryCharge; }
	virtual bool IsDepleted() const override { return CurrentBatteryCharge <= UE_KINDA_SMALL_NUMBER; }
	virtual bool IsRunningLow() const override { return !IsDepleted() && GetBatteryPercent() <= LowBatteryPercent; }
	virtual bool NeedsBatteryReplacement() const override { return IsDepleted() || IsRunningLow(); }
	virtual bool ReplaceBatteryByCharge(float NewBatteryCharge) override;

	virtual float GetFlashBlindDurationScale() const override { return bIsPoweredOn ? PoweredFlashBlindScale : 1.f; }

	const FNightVisionViewSettings& GetViewSettings() const { return ViewSettings; }
	const USpotLightComponent* GetIlluminator() const { return IlluminatorLight; }

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Infrared light at the player's camera. Not registered in UEnemyLightSourceSubsystem, so enemies do not see it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Night Vision")
	TObjectPtr<USpotLightComponent> IlluminatorLight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision")
	FNightVisionViewSettings ViewSettings;
	/** A flashbang blinds the player this much longer while the goggles are on. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "1.0"))
	float PoweredFlashBlindScale = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision|Battery", meta = (ClampMin = "1.0"))
	float MaxBatteryCharge = 100.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision|Battery", meta = (ClampMin = "0.0"))
	float BatteryDrainAmount = 1.f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision|Battery", meta = (ClampMin = "0.01"))
	float BatteryDrainInterval = 1.8f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Night Vision|Battery", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LowBatteryPercent = 0.2f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Night Vision|Battery")
	float CurrentBatteryCharge = 100.f;

private:
	bool TurnOn();
	/** Safe to call at any time, also when it is already off. */
	void TurnOff(bool bImmediate);
	void DrainBattery();
	void HandleOwnerDeath() { TurnOff(false); }
	void NotifyBatteryStateChanged();
	void PlayItemSound(ESoundID SoundID) const;

	/** Not saved: a loaded game starts with the goggles off. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Night Vision")
	bool bIsPoweredOn = false;
	FTimerHandle BatteryDrainTimerHandle;
	/** Time (s) left to the next drain when it was turned off. 0 = start a full interval. */
	float BatteryDrainTimeLeft = 0.f;
	TWeakObjectPtr<UNightVisionCameraModifier> CameraModifier;
	TWeakObjectPtr<UHealthComponent> BoundHealth;
};
