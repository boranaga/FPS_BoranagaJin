#pragma once

#include "CoreMinimal.h"
#include "Items/Item.h"
#include "FlashlightItem.generated.h"

class USpotLightComponent;
class ABatteryItem;
class UInputAction;
class UPlayerCameraComponent;
struct FHarriesSettings;

UCLASS()
class FPS_BORANAGAJIN_API AFlashlightItem : public AItem
{
	GENERATED_BODY()
public:
	AFlashlightItem();
	virtual void OnGameplayItemInputBlockChanged(bool bBlocked) override;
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
	void HandleRightMouseInput();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> LeftMouseAction = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Input", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UInputAction> RightMouseAction = nullptr;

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

#pragma region Zoom
public:
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Zoom")
	void ToggleZoom();

	UFUNCTION(BlueprintCallable, Category = "Flashlight|Zoom")
	bool StartZoom();

	UFUNCTION(BlueprintCallable, Category = "Flashlight|Zoom")
	void StopZoom();

	UFUNCTION(BlueprintPure, Category = "Flashlight|Zoom")
	bool IsZoomed() const { return bIsZoomed; }

protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight|Zoom", meta = (ClampMin = "5.0", ClampMax = "170.0"))
	float ZoomTargetFOV = 65.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight|Zoom", meta = (ClampMin = "0.0"))
	float ZoomBlendInSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight|Zoom", meta = (ClampMin = "0.0"))
	float ZoomBlendOutSpeed = 12.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Flashlight|Zoom")
	int32 ZoomPriority = 10;

private:
	UPlayerCameraComponent* GetPlayerCameraComponent() const;

	UPROPERTY(VisibleInstanceOnly, Category = "Flashlight|Zoom")
	bool bIsZoomed = false;

	FGuid ZoomRequestHandle;
#pragma endregion

#pragma region Battery
public:
	/**
	 * 배터리 아이템을 사용하여 배터리를 교체한다.
	 * 성공하면 true를 반환한다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Flashlight|Battery")
	bool ReplaceBattery(ABatteryItem* BatteryItem);
	/**
	 * 인벤토리 시스템에서 배터리 액터를 직접 전달하기 어려울 때 사용한다.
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
	virtual bool IsDepleted() const override { return !HasBatteryCharge(); }
protected:
	void StartBatteryDrain();
	void StopBatteryDrain();
	UFUNCTION()
	void DrainBattery();
	UFUNCTION()
	void HandleBatteryDepleted();
	/** Lets the owning inventory refresh this item's slot icon. Call after IsDepleted() has changed. */
	void NotifyDepletionChanged() const;
protected:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float MaxBatteryCharge = 100.0f;
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float CurrentBatteryCharge = 100.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.0"))
	float BatteryDrainAmount = 1.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flashlight|Battery", meta = (ClampMin = "0.01"))
	float BatteryDrainInterval = 1.0f;
private:
	FTimerHandle BatteryDrainTimerHandle;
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

#pragma region Animation
protected:
	// The hip and crouch hand sockets are in DT_PlayerAnim (FPlayerAnimationData::FlashlightHandSocketTransform).
	// The zoom socket is not used by the animation yet.
	UPROPERTY(EditAnywhere, Category = "Socket")
	FTransform RightHandSocketTransform_Zoom;

public:
	FTransform GetRightHandSocketTransform_Zoom() const { return RightHandSocketTransform_Zoom; }
#pragma endregion
};