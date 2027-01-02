// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
//#include "GameFramework/Character.h" //TODO: Pawn vs Character which one?
#include "GameFramework/Pawn.h"
#include "Interface/DamageInterface.h"
#include "Characters/CharacterComponentSettingsSource.h"
#include "Interface/SaveablePlayerInterface.h"
#include "Items/Weapons/WeaponStateType.h"
#include "CharacterPlayer.generated.h"

struct FFlashAfterimageSettings;
class ADestructibleObject;
class UCameraComponent;
class UCapsuleComponent;
struct FInputActionValue;
struct FMinimalViewInfo;
class UInputAction;
class UInputMappingContext;
class UNiagaraComponent;

class UFootstepComponent; //TODO: ����

class UPlayerMovementComponent;
class UPawnMovementComponent;
class UHealthComponent;
class UStaminaComponent;
class UBloodTrailComponent;
class UPlayerCameraComponent;
class UInventorySystemComponent;
class UInteractionComponent;
class UPlayerRepairComponent;
class UPlayerMeleeComponent;
class UPickupMotionComponent;
class UPlayerBreathingComponent;
class UPlayerHeartbeatComponent;
class UBurnStatusComponent;
class UPlayerThermalComponent;
class UPlayerSound_DataAsset;
class UCustomGameInstance;
struct FPlayerSoundData;
struct FInventorySlot;
struct FQuickSlot;



//DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStaminaInit, float, MaxStamina);
//DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnStaminaUpdated, float, NewStaminaVal);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnStaminaUpdated, float MaxVal, float CurrVal);
//DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHealthChanged, float currenthealth, float maxhealth);


DECLARE_MULTICAST_DELEGATE(FOnInteractionUIPopUp);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInteractionUIUpdated, bool bFlag, FVector NewLocation);

DECLARE_MULTICAST_DELEGATE_OneParam(FOnInventoryCreated, int32 SlotNum);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnInventoryUpdated, const TArray<FInventorySlot>& InventorySlots);

DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnInventorySwapRequested, FName InventoryName, int32 FromIndex, int32 ToIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInventorySlotDropRequested, FName InventoryName, int32 SlotIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInventorySlotUseRequested, FName InventoryName, int32 SlotIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnInventoryBatteryReplaceRequested, FName InventoryName, int32 SlotIndex);

DECLARE_MULTICAST_DELEGATE_OneParam(FOnWeaponInventoryCreated, int32 SlotNum);
//DECLARE_MULTICAST_DELEGATE_OneParam(FOnWeaponInventoryUpdated, const TArray<FInventorySlot>& InventorySlots);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnWeaponCategoryInventoryUpdated, const TArray<FInventorySlot>&);

DECLARE_MULTICAST_DELEGATE(FOnThrowableWeaponInventoryUpdateRequested);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnThrowableWeaponInventoryCreated, int32 SlotNum);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnThrowableWeaponInventoryUpdated, const TArray<FInventorySlot>& InventorySlots);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnThrowableWeaponEquipRequested, int32 SlotIdx);

DECLARE_MULTICAST_DELEGATE(FOnQuickSlotInventoryChanged);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnQuickSlotUpdated, const TArray<FQuickSlot>& QuickSlots, int32 CurrIdx);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnQuickSlotSelectionChanged, int32, int32);
/** The fire input of a gun or throwable that has no ammo left. */
DECLARE_MULTICAST_DELEGATE(FOnFireWithoutAmmo);

DECLARE_MULTICAST_DELEGATE(FOnThrowableWeaponReleaseNotify);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPlayerHealthHalved);

/** Reaction to the jet of a leaking gas pipe. Only when it hurts: a working gas mask stops the damage and the reaction. */
USTRUCT(BlueprintType)
struct FGasJetReactionSettings
{
	GENERATED_BODY()

	/** Time between two reactions while the player stays in the jet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet", meta = (ClampMin = "0.1", Units = "s"))
	float Interval = 1.f;
	/** After this time outside of any jet the next touch counts as the first one again, with the full reaction. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet", meta = (ClampMin = "0.3", Units = "s"))
	float FirstTouchPause = 1.f;
	/** Speed of the push: first touch, then the repeated reactions. No push during a repair. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet", meta = (Units = "cm/s"))
	FVector2f PushSpeed = FVector2f(200.f, 80.f);
	/** Strength of the hit camera shake: first touch, then the repeated reactions. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet")
	FVector2f ShakeScale = FVector2f(1.f, 0.4f);
	/** Walking speed after the first touch. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float SlowMultiplier = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet", meta = (ClampMin = "0.0", Units = "s"))
	float SlowDuration = 0.5f;
};

UCLASS()
class FPS_BORANAGAJIN_API ACharacterPlayer : public APawn, public IDamageableInterface, public ISaveablePlayerInterface, public ICharacterComponentSettingsSource
{
	GENERATED_BODY()
public:
	ACharacterPlayer();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Player - Component Settings",
		meta = (RowType = "/Script/FPS_BORANAGAJIN.CharacterComponentSettingsRow"))
	FDataTableRowHandle CharacterComponentSettingsRow;

	virtual FDataTableRowHandle GetCharacterComponentSettingsRow() const override
	{
		return CharacterComponentSettingsRow;
	}
	// Disable this Pawn and ALL its owned components (including BP components)
	// from contributing obstacles/modifiers to NavMesh generation.
	// This does NOT disable collision or physics.
	UFUNCTION(BlueprintCallable, Category = "Player|Navigation")
	void DisablePlayerNavigationInfluence();

	// Apply in the editor and after Blueprint-created components register.
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostRegisterAllComponents() override;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual bool TeleportTo(const FVector& DestLocation, const FRotator& DestRotation,
		bool bIsATest = false, bool bNoCheck = false) override;
	UFUNCTION(BlueprintCallable, Category = "Player|Movement")
	void ResetPlayerMovementAfterTeleport();

	UCapsuleComponent* GetCapsuleComponent();
	UCameraComponent* GetCameraComponent() const { return Camera; };
	UPlayerCameraComponent* GetPlayerCameraComponent() const { return CameraMovementComponent; }
	FVector GetDefaultCameraRelativeLocation() const { return DefaultCameraRelativeLocation; };

	UInventorySystemComponent* GetInventorySystemComponent() const { return InventorySystem; }


	USkeletalMeshComponent* GetArmMesh() { return ArmMesh; }
	USkeletalMeshComponent* GetHandsMesh() { return HandsMesh; }

	//UACUIMangerComponent* GetUIManager() const { return UIManager; }
	//UACHitScreenManager* GetHitScreenManager() const { return HitScreenManager; }

	bool HasWeapon() const;
	EWeaponStateType GetWeaponStateType() const;

	void UpdateLookInputVector2D(const FInputActionValue& InputValue);
	void SetLookInputVector2DZero();
	FVector2D GetPlayerLookInputVector() const { return PlayerLookInputVector2D; }
	/** 토글로 유지 중인 앉기·달리기·기울이기를 푼다. 설정에서 조작 방식을 바꾼 뒤 부른다. */
	void ReleaseHeldMovementInputs();
	virtual UPawnMovementComponent* GetMovementComponent() const override;
	virtual FVector GetVelocity() const override;
	UPlayerMovementComponent* GetPlayerMovementComponent() { return MovementComponent; }
	UHealthComponent* GetHealthComponent() { return HealthComponent; }
	UStaminaComponent* GetStaminaComponent() const { return StaminaComponent; }


	UFootstepComponent* GetFootstepComponent() const { return FootstepComponent; }
	UPlayerBreathingComponent* GetBreathingComponent() const { return BreathingComponent; }
	UPlayerHeartbeatComponent* GetHeartbeatComponent() const { return HeartbeatComponent; }
	UBurnStatusComponent* GetBurnStatusComponent() const { return BurnStatusComponent; }
	UPlayerThermalComponent* GetThermalComponent() const { return ThermalComponent; }

	// for damage system comp and interactions with enemies
	//UACDamageSystem* GetDamageSystemComponent() const { return DamageSystemComponent; }
	//UACPlayerAttackTokens* GetAttackTokensComponent() const { return AttackTokensComponent; }

	virtual float ReceiveDamage(const FDamageParams& DamageInfo) override;

private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Jet Reaction", meta = (AllowPrivateAccess = "true", ShowOnlyInnerProperties))
	FGasJetReactionSettings GasJetReaction;
	double LastGasJetTime = -1000.0;
	double NextGasJetReaction = 0.0;
	void ReactToGasJet(const FDamageParams& AppliedDamage);

public:
	virtual float FilterDamageExposure(const FDamageParams& DamageData, float ExposureSeconds) override;
	virtual bool IsDead() const override;
	float GetCurrentHealth() const;
	float GetMaxHealth() const;

	void NotifyThrowableWeaponRelease();

	/** Flashbang: the screen turns white, holds and clears within Duration. Dark instead of white with bReduceFlashes.
	 *  Returns the real duration (headgear changes it), 0 if the flash had no effect. */
	float ApplyFlashBlind(float Intensity, float Duration, bool bFadeAudio);
	/** The frame of the flash stays on the screen for Duration, only if the player looked towards FlashLocation. */
	void ApplyFlashAfterimage(const FFlashAfterimageSettings& Settings, const FVector& FlashLocation, float Intensity, float Duration);

#pragma region SaveablePlayerInterface
public:
	virtual void WritePlayerSaveData(FPlayerSaveData& OutSaveData) const override;
	virtual void LoadPlayerSaveData(const FPlayerSaveData& SaveData) override;
#pragma endregion

public:
	// Legacy external subscriber API (Max, Current). HUD subscribes to the component directly.
	FOnStaminaUpdated OnStaminaUpdated;

	FOnPlayerHealthHalved OnPlayerHealthHalved;
	FOnInteractionUIPopUp OnInteractionUIPopUpDelegate;
	FOnInteractionUIUpdated OnInteractionUIUpdatedDelegate;

	FOnInventoryCreated OnInventoryCreatedDelegate;
	FOnInventoryUpdated OnInventoryUpdatedDelegate;
	FOnInventorySwapRequested OnInventorySwapRequestedDelegate;
	FOnInventorySlotDropRequested OnInventorySlotDropRequestedDelegate;
	FOnInventorySlotUseRequested OnInventorySlotUseRequestedDelegate;
	FOnInventoryBatteryReplaceRequested OnInventoryBatteryReplaceRequestedDelegate;

	FOnWeaponInventoryCreated OnPrimaryWeaponInventoryCreatedDelegate;
	FOnWeaponInventoryCreated OnSecondaryWeaponInventoryCreatedDelegate;

	FOnWeaponCategoryInventoryUpdated OnPrimaryWeaponInventoryUpdated;
	FOnWeaponCategoryInventoryUpdated OnSecondaryWeaponInventoryUpdated;

	FOnThrowableWeaponInventoryUpdateRequested OnThrowableWeaponInventoryUpdateRequestedDelegate;
	FOnThrowableWeaponInventoryCreated OnThrowableWeaponInventoryCreatedDelegate;
	FOnThrowableWeaponInventoryUpdated OnThrowableWeaponInventoryUpdatedDelegate;
	FOnThrowableWeaponEquipRequested OnThrowableWeaponEquipRequestedDelegate;

	FOnQuickSlotInventoryChanged OnQuickSlotInventoryChanged;
	FOnQuickSlotUpdated OnQuickSlotUpdatedDelegate;
	FOnQuickSlotSelectionChanged OnQuickSlotSelectionChanged;
	FOnFireWithoutAmmo OnFireWithoutAmmo;

	FOnThrowableWeaponReleaseNotify OnThrowableWeaponReleaseNotify;

	//virtual void GravityLaunchPlayer(const FVector& Direction, float ForceAmount) override;

	//virtual void JumpPadLaunchPlayer(float ForceAmount) override;

	//virtual void RequestMovementDataModification(const TArray<FPlayerMovementDataModifier>& Modifiers) override;

	//virtual void RequestMovementKeyHoldModification(const TArray<FPlayerKeyHoldModifier>& Modifiers) override;

	//virtual void RequestResetModification() override;

	//UAudioComponent* GetWallRunAudioComponent() const { return WallRunAudioComponent; }
	UAudioComponent* GetSlideAudioComponent() const { return SlideAudioComponent; }

protected:
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAudioComponent> WallRunAudioComponent;
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UAudioComponent> SlideAudioComponent;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UPlayerSound_DataAsset> PlayerSound_DataAsset;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UCapsuleComponent> CapsuleComponent;

	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<USkeletalMeshComponent> ArmMesh;

	UPROPERTY(EditAnywhere, Category = "Blueprint Assign")
	TObjectPtr<USkeletalMeshComponent> HandsMesh;

	UPROPERTY(EditAnywhere)
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(EditAnywhere, Category = "MovementComponent")
	TObjectPtr<UPlayerMovementComponent> MovementComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HealthComponent")
	TObjectPtr<UHealthComponent> HealthComponent;
	// The only gameplay stamina pool for this pawn.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "StaminaComponent")
	TObjectPtr<UStaminaComponent> StaminaComponent;
	UPROPERTY(EditAnywhere, Category = "InventorySystemComponent")
	TObjectPtr<UInventorySystemComponent> InventorySystem;
	UPROPERTY(VisibleAnywhere, Category = "BloodTrailComponent")
	TObjectPtr<UBloodTrailComponent> BloodTrailComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFootstepComponent> FootstepComponent;

	FTimerHandle FlashBlindTimer;

	/** Breathing sounds and the rhythm of the breath sway (Docs/PlayerBreathing_Design.md). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerBreathingComponent> BreathingComponent;

	/** Heartbeat: how much danger the player is in (Docs/PlayerHeartbeat_Design.md). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerHeartbeatComponent> HeartbeatComponent;

	UPROPERTY(VisibleAnywhere, Category = "Components")
	TObjectPtr<UBurnStatusComponent> BurnStatusComponent;

	/** Cold and heat of the body (Docs/RoomTemperature_Design.md). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UPlayerThermalComponent> ThermalComponent;


	// This actor component is for handling camera shakes and state-based movement
	// IT IS NOT THE CAMERA!!
	UPROPERTY(EditAnywhere)
	TObjectPtr<UPlayerCameraComponent> CameraMovementComponent;

	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UNiagaraComponent> ForwardDashEffectComponent;
	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UNiagaraComponent> BackwardDashEffectComponent;
	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UNiagaraComponent> LeftDashEffectComponent;
	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UNiagaraComponent> RightDashEffectComponent;

	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> JumpAction;
	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> ShiftAction;
	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> CrouchAction;
	// Digital Enhanced Input action: Z lies down or gets up (toggle). See Docs/Prone_System.md.
	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> ProneAction;

	// Digital Enhanced Input actions: hold Q/E to peek left/right.
	UPROPERTY(EditAnywhere, Category = "Editor Assign|Lean")
	TObjectPtr<UInputAction> LeanLeftAction;
	UPROPERTY(EditAnywhere, Category = "Editor Assign|Lean")
	TObjectPtr<UInputAction> LeanRightAction;

	UPROPERTY(EditAnywhere, Category = "Editor Assign")
	TObjectPtr<UInputAction> TeleportToLastCheckpointAction;

	FVector2D PlayerLookInputVector2D;
	/** 지금의 화면 확대가 무기 조준 때문인지. 조준을 풀고 화면이 돌아오는 동안에도 유지된다. */
	bool bAimingZoom = false;

	FVector DefaultCameraRelativeLocation;

	UFUNCTION()
	void OnJump();
	UFUNCTION()
	void OnWallJump();
	UFUNCTION()
	void OnSlide();
	UFUNCTION()
	void OnSlideEnd();
	UFUNCTION()
	void OnWallRun();
	UFUNCTION()
	void OnWallRunEnd();
	UFUNCTION()
	void OnLand(float ZSpeed);

	UFUNCTION()
	void HandleWallRunAudioPlayback(const USoundWave* PlayingSoundWave, const float PlaybackPercent);

	UFUNCTION()
	void HandleSlideAudioPlayback(const USoundWave* PlayingSoundWave, const float PlaybackPercent);


	void HandleMoveInput(const FInputActionValue& Value);
	void ClearMoveInput();
	void HandleLookInput(const FInputActionValue& Value);
	/** Cuts the yaw input to the view range on a ladder. */
	float LimitLadderLook(float YawInput) const;
public:
	/** 플레이어 감도·반전·조준 배율. 시점 회전과 반동 회복이 같은 값을 쓴다. */
	FVector2D GetLookInputScale();
	bool IsThrowableWheelOpen() const;
	bool IsInventoryOpen() const;
protected:
	void StartJumpInput();
	void StopJumpInput();
	void StartShiftInput();
	void StopShiftInput();
	void StartCrouchInput();
	void StopCrouchInput();
	void StartProneInput();
	void StartLeanLeftInput();
	void StopLeanLeftInput();
	void StartLeanRightInput();
	void StopLeanRightInput();
	void StartTeleportToLastCheckpointInput();

#pragma region DurabilityDebug
protected:
	// Optional: assign a Digital Input Action and map it in DefaultMappingContext.
	// If unassigned, SetupPlayerInputComponent binds F7 directly in PIE.
	UPROPERTY(EditDefaultsOnly, Category = "Debug|Durability")
	TObjectPtr<UInputAction> ToggleDurabilityDebugAction;

	// 3000 cm = 30 m. Zero shows all loaded destructible objects.
	UPROPERTY(EditAnywhere, Category = "Debug|Durability", meta = (ClampMin = "0.0", Units = "cm"))
	float DurabilityDebugMaxDistance = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Debug|Durability", meta = (Units = "cm"))
	float DurabilityDebugHeightOffset = 30.f;

	UPROPERTY(EditAnywhere, Category = "Debug|Durability", meta = (ClampMin = "0.1"))
	float DurabilityDebugFontScale = 1.2f;

private:
	bool bDurabilityDebugEnabled = false;
	float DurabilityDebugRefreshCountdown = 0.f;
	TArray<TWeakObjectPtr<ADestructibleObject>> DurabilityDebugObjects;

	void ToggleDurabilityDebug();
	void HandleDurabilityDebugKey(FKey Key, FInputActionValue Value);
	void RefreshDurabilityDebugObjects();
	void UpdateDurabilityDebug(float DeltaTime);
#pragma endregion

protected:
	void CalculateMappedSoundValue(const FPlayerSoundData& Data, float Speed, float& OutVolumeMultiplier,
		float& OutPitchMultiplier);

	// Compatibility relay for external subscribers (not the Health/Stamina HUD).
	void HandleStaminaChanged(float CurrentStamina, float MaxStamina);

	// Damage Comp Event Delegate Functions
	void OnDamaged();
	void OnDeath();

	UFUNCTION()
	void OnDash(FVector2D MovementInput);
	UFUNCTION()
	void OnDashEnd();



	float SlideEndTime = 0.f;

	//---------------
public:
	//void InitUIManager();
	void InitPlayerUISubsystem();


#pragma region InteractionComponent
protected:
	UPROPERTY(
		VisibleAnywhere,
		BlueprintReadOnly,
		Category = "Component"
	)
	TObjectPtr<UInteractionComponent> InteractionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPickupMotionComponent> PickupMotionComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPlayerRepairComponent> RepairComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UPlayerMeleeComponent> MeleeComponent;

	UPROPERTY(
		EditDefaultsOnly,
		BlueprintReadOnly,
		Category = "Input"
	)
	TObjectPtr<UInputAction> InteractInputAction;

	// Enhanced Input: IA_Escape (Digital / bool), mapped to Escape in IMC.
	// UI routing belongs to InteractionComponent, not CharacterPlayer.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Input")
	TObjectPtr<UInputAction> EscapeInputAction;

protected:
	void InputInteract(
		const FInputActionValue& InputActionValue
	);

	void InputInteractEnd(const FInputActionValue& InputActionValue);

	void InputEscape(const FInputActionValue& InputActionValue);

public:
	UFUNCTION(BlueprintPure, Category = "Component")
	UInteractionComponent* GetInteractionComponent() const
	{
		return InteractionComponent;
	}

	UPickupMotionComponent* GetPickupMotionComponent() const { return PickupMotionComponent; }
	UPlayerRepairComponent* GetRepairComponent() const { return RepairComponent; }
	UPlayerMeleeComponent* GetMeleeComponent() const { return MeleeComponent; }
#pragma endregion
};
