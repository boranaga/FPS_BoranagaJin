#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "FlashlightItem.generated.h"

class USpotLightComponent;
class UInputAction;
struct FHarriesSettings;

UENUM(BlueprintType)
enum class EFlashlightBatteryState : uint8
{
	Normal,
	/** At or below LowBatteryPercent, but not empty. */
	Low,
	Depleted
};

UCLASS()
class FPS_BORANAGAJIN_API AFlashlightItem : public AItem
{
	GENERATED_BODY()
public:
	AFlashlightItem();
	virtual void PostInitializeComponents() override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
public:
	virtual void InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr) override;
	/**
	 * 손전등 사용.
	 * 현재 구현에서는 UseItem 호출 시 전원을 토글한다.
	 */
	virtual bool UseItem(ACharacterPlayer* UsingCharacter) override;
	virtual bool IsConsumable() const override { return false; }

	virtual void OnDeactivateToPool() override;
	virtual void OnItemStateRestored() override;

	virtual void Equip(ACharacterPlayer* TargetCharacter) override;
	/**
	 * Equip in the left hand while the right hand keeps its weapon: no arm montage (it would move the weapon arm too),
	 * no mouse input (it belongs to the weapon), and the light turns on by itself. Unequip() undoes either kind.
	 */
	void EquipOffHand(ACharacterPlayer* TargetCharacter, FName SocketName, const FTransform& RelativeTransform, const FHarriesSettings& Settings);
	/** True from EquipOffHand() until the light is put away completely. */
	bool IsOffHand() const { return bIsOffHand; }
	/** 0 = put away, 1 = in position. Turning back halfway continues from the same value. */
	float GetOffHandProgress() const;
	/** Places the light in the left hand: 0 = next to the weapon grip (EquipOffHand), 1 = InHand. Hides it for the first half of the way. */
	void UpdateOffHandPose(const FTransform& InHand, float InHandAlpha);
	virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
	virtual bool IsEquipFinished() const override { return bIsEquipped; }
	/**
	 * The light shines from the camera of the player while the item is put away (both hands on a ladder). It keeps using the
	 * battery and enemies keep seeing it. Equipping the flashlight again moves the light back into the hand.
	 */
	void StartCarriedLight(ACharacterPlayer* Carrier);
	void StopCarriedLight();
	bool IsLightCarried() const { return bIsLightCarried; }
private:
	void ReturnLightToItem();
	bool bIsLightCarried = false;
	FTransform LightOnItem;
protected:
	void StartEquip(ACharacterPlayer* TargetCharacter, float Duration);
	void OnEquipEnded(ACharacterPlayer* UsingCharacter);
	void OnUnequipEnded();
	virtual bool AttachItemToPlayer(ACharacterPlayer* TargetCharacter) override;
	void DetachFromPlayer();
	void StartAnimation(UAnimMontage* CharacterAnimation, UAnimMontage* WeaponAnimation, float CharacterAnimPlayRate, FName StartSection = FName());

#pragma region Input
protected:
	virtual void SetInputActionBinding() override;
	virtual void ResetInputActionBinding() override;
	void HandleLeftMouseInput();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> LeftMouseAction = nullptr;

	TArray<uint32> InputActionBindingHandles;
#pragma endregion

protected:
	UPROPERTY()
	UAnimInstance* CharacterAnimInstance = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation|Character")
	UAnimMontage* AM_Equip_Character = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation|Character")
	UAnimMontage* AM_Unequip_Character = nullptr;
	UPROPERTY(EditAnywhere)
	float SwitchingRate = 1.f;
	FTimerHandle SwitchingTimer;
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	UStaticMeshComponent* ItemMesh;
#pragma region FlashlightPower
public:
	UFUNCTION(BlueprintCallable, Category = "Flashlight")
	void ToggleFlashlight();
	UFUNCTION(BlueprintCallable, Category = "Flashlight")
	bool TurnOnFlashlight();
	UFUNCTION(BlueprintCallable, Category = "Flashlight")
	void TurnOffFlashlight();
	UFUNCTION(BlueprintPure, Category = "Flashlight")
	bool IsFlashlightOn() const { return bIsFlashlightOn; }

	UFUNCTION(BlueprintPure, Category = "Flashlight")
	bool IsEquipped() const { return bIsEquipped; }
	/** 장착 애니메이션이 진행 중이고 아직 완료되지 않은 상태. */
	bool IsEquipping() const { return bIsEquipping; }

private:
	void SetLightEnabled(bool bEnabled);

	// Registers the actual SpotLightComponent, not a fake hearing cue.
	void RegisterLightForEnemyAI();
	void UnregisterLightForEnemyAI();
#pragma endregion

#pragma region Battery
public:
	/**
	 * 배터리를 교체한다. 기존 잔량에 더하지 않고 새 충전량으로 덮어쓴다.
	 * 인벤토리의 배터리를 소모하는 것은 UInventorySystemComponent::ReplaceFlashlightBattery()가 처리한다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Battery")
	bool ReplaceBatteryByCharge(float NewBatteryCharge);
	UFUNCTION(BlueprintPure, Category = "Flashlight|Battery")
	float GetCurrentBatteryCharge() const { return CurrentBatteryCharge; }
	UFUNCTION(BlueprintPure, Category = "Flashlight|Battery")
	float GetMaxBatteryCharge() const { return MaxBatteryCharge; }
	UFUNCTION(BlueprintPure, Category = "Flashlight|Battery")
	float GetBatteryPercent() const;
	UFUNCTION(BlueprintPure, Category = "Flashlight|Battery")
	bool HasBatteryCharge() const { return CurrentBatteryCharge > UE_KINDA_SMALL_NUMBER; }
	UFUNCTION(BlueprintPure, Category = "Flashlight|Battery")
	EFlashlightBatteryState GetBatteryState() const;
	virtual bool IsDepleted() const override { return !HasBatteryCharge(); }
	virtual bool IsRunningLow() const override { return GetBatteryState() == EFlashlightBatteryState::Low; }
	/** Low or depleted: the inventory offers the battery replacement. */
	bool NeedsBatteryReplacement() const { return GetBatteryState() != EFlashlightBatteryState::Normal; }
	/** True if the owning inventory holds a battery to swap in. */
	bool HasSpareBattery() const;
protected:
	void StartBatteryDrain();
	void StopBatteryDrain();
	UFUNCTION()
	void DrainBattery();
	UFUNCTION()
	void HandleBatteryDepleted();
	/** Lets the owning inventory refresh this item's slot icon. Call after GetBatteryState() has changed. */
	void NotifyBatteryStateChanged() const;
protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float MaxBatteryCharge = 100.0f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float CurrentBatteryCharge = 100.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float BatteryDrainAmount = 1.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.01"))
	float BatteryDrainInterval = 1.0f;
	/** At or below this share of MaxBatteryCharge the battery counts as low: orange slot icon, short flickers now and then. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LowBatteryPercent = 0.2f;
private:
	FTimerHandle BatteryDrainTimerHandle;
	/** Time (s) left to the next drain when the light was turned off. 0 = start a full interval. */
	float BatteryDrainTimeLeft = 0.0f;
#pragma endregion
#pragma region LowBatteryFlicker
protected:
	/** Starts or stops the flicker to match the current state. Does nothing if it already matches. */
	void RefreshLowBatteryFlicker();
	void UpdateLowBatteryFlicker();
	/** Steady light (s) between two flickers. A random value in between is used each time. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "0.1"))
	float MinLowBatteryFlickerPause = 4.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "0.1"))
	float MaxLowBatteryFlickerPause = 8.0f;
	/** How often the light goes out in one flicker. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "1"))
	int32 MinLowBatteryBlinks = 2;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "1"))
	int32 MaxLowBatteryBlinks = 4;
	/** Length (s) of each dark and each lit part within one flicker. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "0.01"))
	float MinLowBatteryBlinkTime = 0.04f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery|Flicker", meta = (ClampMin = "0.01"))
	float MaxLowBatteryBlinkTime = 0.14f;
private:
	void ScheduleLowBatteryFlicker(float MinDelay, float MaxDelay);
	void StopLowBatteryFlicker();
	FTimerHandle LowBatteryFlickerTimerHandle;
	/** Light changes left in the running flicker, 0 = waiting for the next one. Odd = the light is out. */
	int32 LowBatteryBlinkSteps = 0;
#pragma endregion
#pragma region DamageAndFlicker
public:
	/**
	 * 손전등에 피해를 적용한다.
	 * 프로젝트의 DamageInterface에서 이 함수를 호출하도록 연결할 수 있다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Damage")
	void ApplyFlashlightDamage(float DamageAmount);
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Damage")
	void BreakFlashlight();
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Damage")
	void RepairFlashlight();
	UFUNCTION(BlueprintPure, Category = "Flashlight|Damage")
	bool IsBroken() const { return bIsBroken; }
protected:
	void StartFlickering();
	void StopFlickering();
	UFUNCTION()
	void UpdateFlicker();
protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Damage", meta = (ClampMin = "0.0"))
	float MaxDurability = 100.0f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Flashlight|Damage", meta = (ClampMin = "0.0"))
	float CurrentDurability = 100.0f;
	/**
	 * 고장 상태에서 깜빡임 상태를 다시 계산하는 최소 간격.
	 * 실제 다음 간격은 Min~Max 사이에서 무작위로 결정된다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Damage", meta = (ClampMin = "0.01"))
	float MinFlickerInterval = 0.05f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Damage", meta = (ClampMin = "0.01"))
	float MaxFlickerInterval = 0.25f;
	/**
	 * 깜빡임 갱신 시 불빛이 켜질 확률.
	 * 예: 0.65면 약 65% 확률로 켜진 상태가 된다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Damage", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlickerOnProbability = 0.65f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Flashlight|Damage")
	bool bIsBroken = false;
private:
	void ScheduleNextFlicker();
	FTimerHandle FlickerTimerHandle;
#pragma endregion

#pragma region Components
protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flashlight")
	TObjectPtr<USpotLightComponent> FlashlightLight;
#pragma endregion
private:
	/**
	 * 플레이어가 손전등 전원을 켜 놓았는지를 나타낸다.
	 * 고장으로 실제 조명이 잠시 꺼져도 이 값은 true일 수 있다.
	 */
	UPROPERTY(VisibleInstanceOnly, Category = "Flashlight")
	bool bIsFlashlightOn = false;

	UPROPERTY(VisibleInstanceOnly, Category = "Flashlight")
	bool bIsEquipped = false;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Flashlight")
	bool bIsEquipping = false;

	/** Held in the left hand next to a one-handed weapon. Stays set until the unequip ends. */
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Flashlight")
	bool bIsOffHand = false;

	// Copied from FHarriesSettings (DT_PlayerAnim) by EquipOffHand.
	float OffHandDrawTime = 0.45f;
	float OffHandStowTime = 0.35f;
	FTransform OffHandGripTransform = FTransform::Identity;

};