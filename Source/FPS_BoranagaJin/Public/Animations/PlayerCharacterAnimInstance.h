

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Items/Weapons/WeaponStateType.h"
#include "Items/Weapons/WeaponInterface.h"
#include "Items/Weapons/ArmRecoilParams.h"
#include "Data/PlayerAnimationData.h"
#include "PlayerCharacterAnimInstance.generated.h"

class ACharacterPlayer;
class UInventorySystemComponent;
class AItem;
class AWeapon;
struct FWeaponAdsSettings;

// Ring buffer for float with O(1) moving average

struct FPS_BORANAGAJIN_API FRingBufferFloat
{
public:
	int32   BufferSize = 0;
	TArray<float> Buffer;
	int32   Head = 0;     // write index
	int32   Count = 0;    // number of valid samples (<= BufferSize)
	double  Sum = 0.0;    // use double to reduce accumulation error

	FRingBufferFloat() = default;

	explicit FRingBufferFloat(int32 InSize)
	{
		Init(InSize);
	}

	void Init(int32 InSize)
	{
		check(InSize > 0);
		BufferSize = InSize;
		Buffer.SetNumZeroed(BufferSize); // or Buffer.Init(0.f, BufferSize);
		Head = 0;
		Count = 0;
		Sum = 0.0;
	}

	FORCEINLINE void Reset()
	{
		if (BufferSize > 0)
		{
			FMemory::Memzero(Buffer.GetData(), BufferSize * sizeof(float));
		}
		Head = 0;
		Count = 0;
		Sum = 0.0;
	}

	FORCEINLINE void Push(float NewValue, bool bMoveHead)
	{
		//// Remove the value being overwritten when full
		//if (Count == BufferSize)
		//{
		//	Sum -= Buffer[Head];
		//}
		//else
		//{
		//	++Count;
		//}

		//Buffer[Head] = NewValue;
		//Sum += NewValue;

		//// Wrap
		//Head = (Head + 1);
		//if (Head >= BufferSize) Head = 0;


		//----------------
		Buffer[Head] = NewValue;

		if (bMoveHead)
		{
			Head = (Head + 1) % BufferSize;
		}
	}

	FORCEINLINE float GetAverage() const
	{
		return (Count > 0) ? static_cast<float>(Sum / static_cast<double>(Count)) : 0.0f;
	}

	FORCEINLINE float GetApproximation() const
	{
		float a = 0;
		float b = 0;

		float sum_xy = 0;
		float sum_x = 0;
		float sum_y = 0;
		float sum_xx = 0;

		for (int32 i = 0; i < BufferSize; i++)
		{
			sum_xy += (i * Buffer[(Head + i) % BufferSize]);
			sum_x += i;
			sum_y += Buffer[(Head + i) % BufferSize];
			sum_xx += i * i;
		}

		a = ((BufferSize)*sum_xy - sum_x * sum_y) / ((BufferSize)*sum_xx - sum_x * sum_x);
		b = sum_y / (BufferSize)-(sum_x / (BufferSize)) * a;


		return a * (BufferSize - 1) + b;
	}



	FORCEINLINE bool IsFull() const { return Count == BufferSize; }
	FORCEINLINE int32 Num()   const { return Count; }
};

/**
 *
 */
UCLASS()
class FPS_BORANAGAJIN_API UPlayerCharacterAnimInstance : public UAnimInstance, public IWeaponInterface
{
	GENERATED_BODY()
public:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;
	virtual void NativeUpdateAnimation(float DeltaTime) override;

protected:
	// <Player Movement>
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<ACharacterPlayer> PlayerCharacter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UInventorySystemComponent> InventorySystemComponent;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	EMovementState MovementState;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bIsRunning = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bIsCrouching = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	bool bIsDashing = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector Velocity;

	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector2D MovementInputVector;

	//-------------------------------------------------
	// <Weapon system>

	/** Row of DT_PlayerAnim that holds every common animation parameter. See Docs/PlayerAnimation_DataTable.md. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Weapon, meta = (RowType = "/Script/FPS_BoranagaJin.PlayerAnimationData"))
	FDataTableRowHandle AnimationDataTableHandle;

	/** Copy of the row above. The C++ defaults of FPlayerAnimationData are used only while no row could be loaded. */
	UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category = Weapon)
	FPlayerAnimationData AnimSettings;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	EWeaponStateType CurrentWeaponStateType;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	bool bIsZoomIn = false;

	//TODO: ������ ��. �������
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector ScreenCenterWorldLocation;

	//TODO: ������ ��. �������
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector TargetRightHandWorldLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform AimSocketRelativeTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform AimPointRelativeTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform LeftHandTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform TargetLeftHandSocketTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector AimPointLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator AimPointRotation;

	UPROPERTY(BlueprintReadOnly, Category = "Item")
	AItem* CurrItem = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	AWeapon* CurrentWeapon = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	AWeapon* CurrentSkillWeapon = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	bool bHasWeapon = false;

	//--------------------------

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector AimPointRelativeLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator AimPointRelativeRotation;

	//---------------------------------------

	//UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	//FTransform DefalutCameraRelativeTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector HandTargetRelativeLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator HandTargetRelativeRotation;

public:
	/** Copies the DataTable row into AnimSettings. Keeps the current values when the row is missing. */
	void LoadAnimationData();

	void UpdateWeapon();

	const FPlayerAnimationData& GetAnimSettings() const { return AnimSettings; }

	void SetAimSocket();

	void SetAimPoint();

	//---------------------------

	void SetTargetRightHandTransform();

	void LogTransform(const FTransform& Transform, const FString& TransformName = TEXT("Transform"));

	//---------------------------
	FTransform GetLeftHandTransform();
	FTransform GetTargetLeftHandTransfrom();

#pragma region RightHandSocket
protected:
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform;
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Crouch;
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Targeting;
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Targeting_Crouch;

	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform CurrentRightHandSocketTransform;
public:
	void UpdateRightHandSocket(float DeltaTime);
#pragma endregion

#pragma region ArmRecoil
public:
	virtual void AddArmRecoil(FArmRecoilParams* armrecoil = nullptr, float AdditionalRecoilAmountX = 0.f, float AdditionalRecoilAmountY = 0.f, float AdditionalRecoilAmountZ = 0.f) override;
protected:
	bool bIsArmRecoiling = false;

	// <Old>
	UPROPERTY()
	FArmRecoilParams ArmRecoil_Hand;
	UPROPERTY()
	FArmRecoilParams ArmRecoil_UpperArm;
	UPROPERTY()
	FArmRecoilParams ArmRecoil_LowerArm;

	FRotator TotalTargetRecoil_Hand = { 0.f, 0.f, 0.f };
	FRotator TotalTargetRecoil_LowerArm = { 0.f, 0.f, 0.f };
	FRotator TotalTargetRecoil_UpperArm = { 0.f, 0.f, 0.f };

	FRotator CulmulatedRecoil_Hand = { 0.f, 0.f, 0.f };
	FRotator CulmulatedRecoil_LowerArm = { 0.f, 0.f, 0.f };
	FRotator CulmulatedRecoil_UpperArm = { 0.f, 0.f, 0.f };

	FRotator RecoveredRecoil_Hand = { 0.f, 0.f, 0.f };
	FRotator RecoveredRecoil_LowerArm = { 0.f, 0.f, 0.f };
	FRotator RecoveredRecoil_UpperArm = { 0.f, 0.f, 0.f };

	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentRecoil_Hand = { 0.f, 0.f, 0.f };
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentRecoil_LowerArm = { 0.f, 0.f, 0.f };
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentRecoil_UpperArm = { 0.f, 0.f, 0.f };

	//--------------------------
	// <New>
	UPROPERTY()
	FArmRecoilParams ArmRecoil;

	FRotator TotalTargetRecoil_Rot;
	FVector TotalTargetRecoil_Vec;

	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector CurrentRecoil_Vec;

	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator ConvertedCurrentRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector ConvertedCurrentRecoil_Vec;

public:
	void ApplyArmRecoil(float DeltaTime);
	void RecoverArmRecoil(float DeltaTime);
	void UpdateArmRecoil(float DeltaTime);
	void ConvertRecoilValueFrame();
#pragma endregion

#pragma region SkillWeaponRecoil
protected:
	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform SkillWeaponSocketTransform_Active;
	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform SkillWeaponSocketTransform_Inactive;

	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform CurrentSkillWeaponSocketTransform;

public:
	void UpdateSkillWeaponSocket(float DeltaTime);
public:
	virtual void AddSkillWeaponRecoil(FArmRecoilParams* armrecoil = nullptr, float AdditionalRecoilAmountX = 0.f, float AdditionalRecoilAmountY = 0.f, float AdditionalRecoilAmountZ = 0.f) override;
	void ApplySkillWeaponRecoil(float DeltaTime);
	void RecoverSkillWeaponRecoil(float DeltaTime);
	void UpdateSkillWeaponRecoil(float DeltaTime);
	void ConvertSkillWeaponRecoilValueFrame();
protected:
	bool bIsSkillWeaponRecoiling = false;

	UPROPERTY()
	FArmRecoilParams SkillWeaponRecoil;

	FRotator TotalTargetSkillWeaponRecoil_Rot;
	FVector TotalTargetSkillWeaponRecoil_Vec;

	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentSkillWeaponRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector CurrentSkillWeaponRecoil_Vec;

	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator ConvertedSkillWeaponCurrentRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector ConvertedSkillWeaponCurrentRecoil_Vec;

#pragma endregion

#pragma region Crouch
protected:
	FRotator RotationWhenCrouching_Hand_R;
	FRotator RotationWhenCrouching_LowerArm_R;
	FRotator RotationWhenCrouching_UpperArm_R;
#pragma endregion

#pragma region Spring Damper
protected:
	// Relative spring state (world axes, cm and cm/s): hand offset from its goal socket.
	FVector SpringRelOffset = FVector::ZeroVector;
	FVector SpringRelVelocity = FVector::ZeroVector;
	FVector SpringRelPrevGoalArm = FVector::ZeroVector;     // goal - actor location, world axes
	FVector SpringRelPrevActorVelocity = FVector::ZeroVector;
	bool bSpringRelValid = false;

	FVector CurrentComponentPos;
	FVector CurrentComponentVel;

	FVector PreviousComponentPos; //World Transform

	FTransform RightHandSocketSpringDamperTransform;

protected:
	float fast_negexp(float x);
	float halflife_to_damping(float halflife, float eps = 1e-5f) { return (4.0f * 0.69314718056f) / (halflife + eps); }
	float damping_to_halflife(float damping, float eps = 1e-5f) { return (4.0f * 0.69314718056f) / (damping + eps); }
	float frequency_to_stiffness(float frequency) { return FMath::Square(2.0f * UE_PI * frequency); }
	float stiffness_to_frequency(float stiffness) { return FMath::Sqrt(stiffness) / (2.0f * UE_PI); }
	float critical_halflife(float frequency) { return damping_to_halflife(FMath::Sqrt(frequency_to_stiffness(frequency) * 4.0f)); }
	float critical_frequency(float halflife) { return stiffness_to_frequency(FMath::Square(halflife_to_damping(halflife)) / 4.0f); }
	float damping_ratio_to_stiffness(float ratio, float damping) { return FMath::Square(damping / (ratio * 2.0f)); }
	float damping_ratio_to_damping(float ratio, float stiffness) { return ratio * 2.0f * FMath::Sqrt(stiffness); }
	void SpringDamper(FVector CurrPos, FVector CurrVel, FVector GoalPos, FVector GoalVel, FVector& OutPos, FVector& OutVel, FVector stiffness, FVector damping, float DeltaTime, float eps = 1e-6f);
	void SpringDamper_f(float CurrPos, float CurrVel, float GoalPos, float GoalVel, double& OutPos, double& OutVel, float damping_ratio, float halflife, float DeltaTime, float eps = 1e-8f);
	void UpdateSpringDamper(float DeltaTime);
	void UpdateSpringDamper_Upgrade(float DeltaTime);
	void UpdateSpringDamper_MLS(float DeltaTime);
	/** Goal-relative spring: simulates only the hand offset from its socket, driven by changes of actor velocity. */
	void UpdateSpringDamper_Relative(float DeltaTime);
	void ResetSpringDamperRelative();
#pragma endregion

#pragma region Tilt
protected:
	void UpdateRightHandTilt(float DeltaTime);
#pragma endregion

#pragma region ADS
protected:
	/** 0 = hip, 1 = fully aimed down sights. Smoothed; use it for any extra ADS blending in the AnimBP. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|ADS")
	float AdsAlpha = 0.f;

	/** ADS hand_r target in ArmMesh component space, before it is blended into ConvertedCurrentRecoil_Rot/Vec. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|ADS")
	FTransform AdsHandTargetTransform;

	/** Current spring offset (sway + ADS recoil kick) applied around the sight point, in camera axes. Hip and ADS. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|ADS")
	FRotator AdsSwayRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon|ADS")
	FVector AdsSwayLocation = FVector::ZeroVector;

	AWeapon* GetAdsWeapon() const;
	void UpdateAdsAim(float DeltaTime);
	/** Hand transform (component space) that puts the weapon's Aim socket on the screen-center ray, incl. sway/kick. */
	bool ComputeAdsHandTarget(AWeapon* Weapon, FTransform& OutHandRelative) const;
	/** Blends the ADS hand target into ConvertedCurrentRecoil_Rot/Vec (the FABRIK effector) by AdsAlpha. */
	void ApplyAdsToRightHand(AWeapon* Weapon, const FWeaponAdsSettings& Settings);
	/** Applies the sway/kick spring offset to ConvertedCurrentRecoil_Rot/Vec around the sight, hip and ADS alike. */
	void ApplySwayToRightHand(AWeapon* Weapon, const FWeaponAdsSettings& Settings);
	void UpdateAdsSway(float DeltaTime, const FWeaponAdsSettings& Settings);
	void AddAdsRecoilKick(const FWeaponAdsSettings& Settings);
	void ResetAdsSway();

private:
	// Spring state. Rotation is stored as (Pitch, Yaw, Roll).
	FVector AdsSwayRotationState = FVector::ZeroVector;
	FVector AdsSwayRotationVelocity = FVector::ZeroVector;
	FVector AdsSwayLocationVelocity = FVector::ZeroVector;
	FVector2D AdsSmoothedLookRate = FVector2D::ZeroVector;
	FRotator AdsLastControlRotation = FRotator::ZeroRotator;
	bool bHasAdsLastControlRotation = false;
#pragma endregion

#pragma region Sprint
protected:
	/** 0 = hip pose, 1 = sprint pose (spring; may overshoot slightly). Applied before ADS, so ADS always wins. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|Sprint")
	float SprintAlpha = 0.f;

	/** Footstep cycle weight actually applied (SprintAlpha x speed x grounded). */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|Sprint")
	float SprintCycleWeight = 0.f;

	/** Stride phase in [0, 1) from UPlayerCameraComponent (shared with the camera bob). 0 / 0.5 = the two foot plants. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|Sprint")
	float SprintPhase = 0.f;

	/** Walk / crouch cycle weights from UPlayerCameraComponent (gait blend x speed ratio). */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon|Locomotion")
	float WalkMotionWeight = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon|Locomotion")
	float CrouchMotionWeight = 0.f;

	const FWeaponGaitMotionSettings* GetGaitMotionSettings(bool bCrouch) const;

	/** Returns the settings of the held weapon / flashlight, or nullptr when nothing is held. */
	const FWeaponSprintSettings* GetSprintSettings() const;
	void UpdateSprintPose(float DeltaTime);
	void UpdateSprintAlpha(float DeltaTime, const FWeaponSprintSettings& Settings);
	void UpdateSprintCycle(float DeltaTime, const FWeaponSprintSettings& Settings);
	/** Offsets ConvertedCurrentRecoil_Rot/Vec (the FABRIK effector) around the weapon pivot, in camera axes. */
	void ApplySprintToRightHand(const FWeaponSprintSettings& Settings);
	void ResetSprintPose();
	/** After ADS: moves the hand with the camera sprint bob (FWeaponSprintSettings::CameraBobFollow). */
	void ApplyCameraBobToRightHand();

private:
	float SprintAlphaVelocity = 0.f;
	float SprintAirborneTimer = 0.f;
	float SprintFireBlockTimer = 0.f;
	float SprintGroundWeight = 0.f;
	float LocomotionBusyAlpha = 0.f;
	/** Sprint pose wanted this frame (SprintAlpha is its smoothed, overshooting version). */
	bool bWantSprintPose = false;
#pragma endregion

#pragma region OneHandedSprint
protected:
	// Sprinting with a one-handed weapon: the left hand lets go and swings like a bare hand, the right hand swings the weapon
	// a little (FOneHandedSprintSettings). The output drives the nodes in front of the bare hand layer in ABP_PlayerCharacter.

	/** 0 = both hands on the weapon (unchanged pose), 1 = one-handed sprint. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	float OffHandReleaseAlpha = 0.f;

	/** TwoBoneIK effectors and joint targets, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	FVector OneHandLeftLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	FVector OneHandLeftElbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	FVector OneHandRightLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	FVector OneHandRightElbow = FVector::ZeroVector;

	/** hand_r rotation, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "One Handed Sprint")
	FRotator OneHandRightRotation = FRotator::ZeroRotator;

	void UpdateOneHandedSprint(float DeltaTime);
	/** The held weapon when the left hand should let go of it this frame, otherwise nullptr. */
	const AWeapon* GetWeaponToRelease() const;

private:
	float OffHandReleaseVelocity = 0.f;
	// Kept from the last released frame, so the way back does not jump when the weapon changes meanwhile.
	FOneHandedSprintSettings OneHandedSettings;
	FQuat OneHandBaseRotation = FQuat::Identity;
#pragma endregion

#pragma region Harries
protected:
	// Harries Technique (AnimSettings.HarriesSettings): the output drives the two TwoBoneIK nodes right after the cached pose
	// "Firing" in ABP_PlayerCharacter. The left hand target is a socket on hand_r, so it follows every motion of the weapon.

	/** 0 = left hand on the weapon (unchanged pose), 1 = flashlight crossed under the right wrist. Stays in [0, 1]. */
	UPROPERTY(BlueprintReadOnly, Category = "Harries")
	float HarriesAlpha = 0.f;

	/** Detour of the left hand while the light is brought out or put away, HarriesLeftHand socket space. */
	UPROPERTY(BlueprintReadOnly, Category = "Harries")
	FVector HarriesLeftOffset = FVector::ZeroVector;

	/** Left elbow joint target, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Harries")
	FVector HarriesLeftElbow = FVector::ZeroVector;

	/** Offset of the weapon hand, hand_r space. */
	UPROPERTY(BlueprintReadOnly, Category = "Harries")
	FVector HarriesRightOffset = FVector::ZeroVector;

	/** Before the sprint pose, which is scaled by HarriesAlpha. */
	void UpdateHarriesAlpha(float DeltaTime);
	/** After ADS: node inputs in the spaces above, and the flashlight in the hand. */
	void UpdateHarriesTargets();

private:
	/** 0 = light put away, 1 = in position. Follows AFlashlightItem::GetOffHandProgress. */
	float HarriesProgress = 0.f;
	/** 1 = pose held, 0 = left hand back on the weapon for a reload. */
	float HarriesHoldAlpha = 1.f;
	float HarriesHoldVelocity = 0.f;
#pragma endregion

#pragma region BareHand
protected:
	// Arm swing while nothing is held (AnimSettings.BareHandSettings). The output below drives the bare hand layer in ABP_PlayerCharacter.

	/** 0 = weapon pose, 1 = bare hand layer. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	float BareHandAlpha = 0.f;

	/**
	 * Same for the left arm. Also 1 while the flashlight is alone in the right hand, otherwise equal to BareHandAlpha.
	 * Alpha of the left arm IK in the bare hand layer.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	float LeftArmSwingAlpha = 0.f;

	/** The part of LeftArmSwingAlpha that BareHandAlpha does not cover: weight of the relaxed left arm pose in front of the bare hand layer. */
	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	float FreeLeftArmAlpha = 0.f;

	/** TwoBoneIK effectors and joint targets, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FVector BareLeftHandLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FVector BareRightHandLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FVector BareLeftElbowTarget = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FVector BareRightElbowTarget = FVector::ZeroVector;

	/** Additive wrist rotation, hand bone space. Already scaled by the alphas: the ABP nodes always apply it. */
	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FRotator BareLeftWristRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Bare Hand")
	FRotator BareRightWristRotation = FRotator::ZeroRotator;

	void UpdateBareHandSwing(float DeltaTime);
	/** Critically damped 0..1 blend, safe to use as a node alpha. */
	void UpdateLayerAlpha(float& Alpha, float& AlphaVelocity, bool bWantLayer, float EnterHalfLife, float ExitHalfLife, float DeltaTime);
	/** Camera axes -> ArmMesh component space, with the given share of the view-only camera bob. */
	bool GetCameraToArmMesh(float BobFollow, FTransform& OutTransform) const;
	/** Item unequip montages hold their last frame until the next equip. With nothing to equip they would hide the arms. */
	void ReleaseHeldUnequipMontage();

private:
	float BareHandAlphaVelocity = 0.f;
	float LeftArmSwingVelocity = 0.f;
#pragma endregion

#pragma region Throw
protected:
	// Code-driven hold, aim and throw (AnimSettings.ThrowSettings). The output drives the throw layer in ABP_PlayerCharacter,
	// between the bare hand layer and ThrowingSlot.

	/** 0 = other poses, 1 = throw layer. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	float ThrowAlpha = 0.f;

	/** 1 = fingers closed around the throwable, 0 = open. */
	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	float ThrowGripAlpha = 1.f;

	/** TwoBoneIK effectors, hand rotations and joint targets, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FVector ThrowRightLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FRotator ThrowRightRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FVector ThrowRightElbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FVector ThrowLeftLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FRotator ThrowLeftRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FVector ThrowLeftElbow = FVector::ZeroVector;

	/** 0 = the left hand follows its forearm (sprint), 1 = ThrowLeftRotation. */
	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	float ThrowLeftRotationAlpha = 1.f;

	/** Moves the left shoulder out of view, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Throw")
	FVector ThrowLeftShoulderOffset = FVector::ZeroVector;

	void UpdateThrowPose(float DeltaTime);

private:
	/** What is left of the old pose after the target pose changed at once. Decays to zero, so the hand never jumps. */
	struct FThrowArmBlend
	{
		FThrowArmPose Shown; // last frame, camera axes
		FVector HandVelocity = FVector::ZeroVector;
		FVector HandOffset = FVector::ZeroVector, HandOffsetVelocity = FVector::ZeroVector;
		FVector TurnOffset = FVector::ZeroVector, TurnOffsetVelocity = FVector::ZeroVector; // rotation vector (rad)
		FVector ElbowOffset = FVector::ZeroVector, ElbowOffsetVelocity = FVector::ZeroVector;
	};
	void BlendThrowArm(FThrowArmBlend& Arm, const FThrowArmPose& Target, bool bTargetChanged, float DeltaTime);

	FThrowArmBlend ThrowRightArm;
	FThrowArmBlend ThrowLeftArm;
	FThrowArmPose ThrowRightTarget;
	FThrowArmPose ThrowLeftTarget;
	/** Which pose the arms are in: hold, aim or throw, and the throw mode. INDEX_NONE = the layer just started. */
	int32 ThrowPoseId = INDEX_NONE;
	float ThrowAlphaVelocity = 0.f;
	float ThrowSprintAlpha = 0.f;
	float ThrowSprintVelocity = 0.f;
	float ThrowBusyAlpha = 0.f;
#pragma endregion

#pragma region MLS
private:
	FRingBufferFloat SpringDamperPosBuffer;
#pragma endregion


};