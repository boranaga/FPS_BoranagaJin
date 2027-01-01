#pragma once

// Crowbar, pipe wrench (Docs/MeleeWeapon_Design.md).

#include "CoreMinimal.h"
#include "Characters/Player/MeleeMotionSettings.h"
#include "Data/MeleeWeaponData.h"
#include "Items/Item.h"
#include "MeleeWeapon.generated.h"

class AEnemyBase;
class UInputAction;
class UInputMappingContext;
class UMeleeAimWidget;
class UStaticMeshComponent;
class UStaminaComponent;

UENUM(BlueprintType)
enum class EMeleeWeaponState : uint8
{
	Unequipped,
	Switching,
	Idle,
	Swinging,
	Guarding,
	GuardBroken
};

/**
 * A melee weapon in the hand: left mouse button strikes, holding the right one blocks. With a gun in the hand UPlayerMeleeComponent
 * strikes once with the left hand (quick swing). The state stays Unequipped then, but the swing itself is the same.
 */
UCLASS(Abstract)
class FPS_BORANAGAJIN_API AMeleeWeapon : public AItem
{
	GENERATED_BODY()
public:
	AMeleeWeapon();

	virtual void Tick(float DeltaTime) override;
	virtual void InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr) override;
	virtual void InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor = nullptr) override;
	virtual bool IsConsumable() const override { return false; }
	virtual void OnGameplayItemInputBlockChanged(bool bBlocked) override;
	virtual void Equip(ACharacterPlayer* TargetCharacter) override;
	virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
	virtual bool IsBusy() const override;
	virtual bool CanBeUnequipped() const override;
	virtual bool IsEquipFinished() const override;
	virtual void SetInputActionBinding() override;
	virtual void ResetInputActionBinding() override;
	virtual void OnActivateFromPool() override;
	virtual void OnDeactivateToPool() override;
	virtual void OnItemStateRestored() override;

	UFUNCTION(BlueprintPure, Category = "Melee")
	EMeleeWeaponState GetState() const { return State; }
	const FMeleeWeaponData& GetData() const { return Data; }

	// --- Player actions. The input actions call these.
	void PressAttack();
	void PressGuard();
	void ReleaseGuard();

	// --- Quick swing, for UPlayerMeleeComponent
	/** false: not enough stamina, or the weapon is in use. */
	bool StartQuickSwing();
	void CancelQuickSwing();
	bool IsQuickSwinging() const { return Swing.bActive && Swing.bQuick; }

	// --- Guard, for UPlayerMeleeComponent
	/** The weapon is up long enough to stop a blow. */
	bool IsGuardActive() const { return State == EMeleeWeaponState::Guarding && StateAge >= GuardRaiseTime; }
	void NotifyBlocked();
	void BreakGuard();

	float GetMovementSpeedMultiplier() const { return State == EMeleeWeaponState::Guarding ? Data.GuardMoveSpeed : 1.f; }

	// --- For the animation instance
	/** Pose of the right arm. The id changes when the pose jumps to another motion. */
	FThrowArmPose EvaluatePose(const FMeleeMotionSettings& Settings, int32& OutPoseId) const;
	bool IsPoseFree() const { return State == EMeleeWeaponState::Idle && !Swing.bActive; }
	/** The walk motion is small meanwhile. */
	bool IsPoseFixed() const { return Swing.bActive || State == EMeleeWeaponState::Guarding; }

	static constexpr float QuickTimeScale = 1.15f;
	static constexpr float QuickDamageScale = 0.7f;
	static constexpr float QuickStaminaScale = 1.2f;
	static constexpr int32 MaxEnemiesPerSwing = 2;

protected:
	virtual void LoadItemData() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Melee")
	TObjectPtr<USceneComponent> SceneRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Melee")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	/** FMeleeWeaponData. The row name is ItemID. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee")
	TSoftObjectPtr<UDataTable> MeleeDataTable;

	UPROPERTY(EditDefaultsOnly, Category = "Melee|Input")
	TObjectPtr<UInputMappingContext> InputMappingContext;
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Input")
	TObjectPtr<UInputAction> AttackAction;
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Input")
	TObjectPtr<UInputAction> GuardAction;

	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.05", Units = "s"))
	float SwitchTime = 0.4f;
	/** Attacking this long before the end of a swing starts the next one right after it. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.0", Units = "s"))
	float InputBufferTime = 0.2f;
	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.0", Units = "s"))
	float GuardRaiseTime = 0.12f;
	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.0", Units = "s"))
	float GuardBreakTime = 1.f;
	/** Longer recovery after hitting a wall, and an Enemy that does not feel it. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.0", Units = "s"))
	float WallBounceTime = 0.15f;
	UPROPERTY(EditDefaultsOnly, Category = "Melee", meta = (ClampMin = "0.0", Units = "s"))
	float ImmuneBounceTime = 0.35f;

	/** How far Enemies hear it. */
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Noise", meta = (ClampMin = "0.0", Units = "cm"))
	float FleshNoiseRange = 1200.f;
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Noise", meta = (ClampMin = "0.0", Units = "cm"))
	float BlockNoiseRange = 1500.f;
	UPROPERTY(EditDefaultsOnly, Category = "Melee|Noise", meta = (ClampMin = "0.0", Units = "cm"))
	float HardNoiseRange = 2500.f;

private:
	struct FSwing
	{
		bool bActive = false;
		bool bQuick = false;
		bool bFromRight = true;
		FMeleeSwingTiming Timing;
		float Age = 0.f;
		/** What is shown. Stops for a moment when an Enemy is hit. */
		float PoseAge = 0.f;
		float PauseLeft = 0.f;
		int32 NextAngle = 0;
		bool bObjectChecked = false;
		TArray<TWeakObjectPtr<AEnemyBase>, TInlineAllocator<MaxEnemiesPerSwing>> Enemies;
		/** At least one Enemy felt it. */
		bool bHurtEnemy = false;
		float ExtraRecovery = 0.f;
		/** Negative: did not bounce. */
		float BounceAt = -1.f;
		float GetEnd() const { return Timing.GetTotal() + ExtraRecovery; }
	};

	void SetState(EMeleeWeaponState NewState);
	bool StartSwing(bool bQuick);
	void UpdateSwing(float DeltaTime);
	/** Ends or cancels it. */
	void EndSwing();
	void CheckEnemies(int32 AngleIndex);
	void CheckObject();
	void HitEnemy(AEnemyBase& Enemy, const FHitResult& Hit);
	void Bounce(float ExtraRecovery, const FHitResult& Hit);
	bool GetView(FVector& OutLocation, FQuat& OutRotation) const;
	void AttachToHand(bool bLeft);
	void HideFromHand();
	/** Alive, standing or crouched. */
	bool CanFight() const;
	UStaminaComponent* GetStamina() const;
	void PlaySound(USoundBase* Sound, const FVector& Location) const;
	void MakeNoise(const FVector& Location, float Range) const;
	void ShakeCamera() const;
	void UpdateAimWidget();
	void RemoveAimWidget();

	UPROPERTY(Transient)
	FMeleeWeaponData Data;
	UPROPERTY(Transient)
	TObjectPtr<UMeleeAimWidget> AimWidget;
	TArray<uint32> InputBindings;
	EMeleeWeaponState State = EMeleeWeaponState::Unequipped;
	float StateAge = 0.f;
	bool bTakingOut = false;
	bool bGuardHeld = false;
	bool bAttackBuffered = false;
	/** Negative: nothing blocked in this guard. */
	float SinceBlock = -1.f;
	FSwing Swing;
	int32 SwingCount = 0;
};
