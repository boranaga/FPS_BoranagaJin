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

/**
 * Ring buffer of the last BufferSize samples. GetApproximation smooths them with a straight line fit.
 * Push does not update Count and Sum, so GetAverage, IsFull and Num are not usable at the moment (nothing calls them).
 */
struct FPS_BORANAGAJIN_API FRingBufferFloat
{
public:
	int32   BufferSize = 0;
	TArray<float> Buffer;
	int32   Head = 0;     // write index, also the oldest sample once the buffer is full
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
		Buffer.SetNumZeroed(BufferSize);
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

	/** bMoveHead = false: the next Push overwrites this sample. */
	FORCEINLINE void Push(float NewValue, bool bMoveHead)
	{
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

	/** Least squares line y = a * i + b through the samples (i = 0 is the oldest), read at the newest one. */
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
 * Computes every arm target of the first person arms in C++. ABP_PlayerCharacter only feeds the results into its IK nodes.
 *
 * Right hand: one transform (ConvertedCurrentRecoil_Rot/Vec, ArmMesh component space) goes through these steps every frame:
 *   RightHandSocket -> Spring Damper -> ArmRecoil -> Sprint (gait motion) -> ADS -> camera bob
 * Other layers (OneHandedSprint, Harries, BareHand, Throw, Pickup) write only their own outputs, for their own ABP nodes.
 *
 * The regions below and in the .cpp file have the same order. Tuning values are in DT_PlayerAnim and DT_Weapon.
 */
UCLASS()
class FPS_BORANAGAJIN_API UPlayerCharacterAnimInstance : public UAnimInstance, public IWeaponInterface
{
	GENERATED_BODY()

#pragma region Update
public:
	virtual void NativeInitializeAnimation() override;
	/** Runs on a worker thread: only copies the movement state. */
	virtual void NativeThreadSafeUpdateAnimation(float DeltaSeconds) override;
	/** Game thread: runs every region below. The order of the calls matters, see the comments in the function. */
	virtual void NativeUpdateAnimation(float DeltaTime) override;
#pragma endregion

#pragma region AnimationData
protected:
	/** Row of DT_PlayerAnim that holds every common animation parameter. See Docs/PlayerAnimation_DataTable.md. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = Weapon, meta = (RowType = "/Script/FPS_BoranagaJin.PlayerAnimationData"))
	FDataTableRowHandle AnimationDataTableHandle;

	/** Copy of the row above. The C++ defaults of FPlayerAnimationData are used only while no row could be loaded. */
	UPROPERTY(Transient, VisibleInstanceOnly, BlueprintReadOnly, Category = Weapon)
	FPlayerAnimationData AnimSettings;

public:
	/** Copies the DataTable row into AnimSettings. Keeps the current values when the row is missing. */
	void LoadAnimationData();

	const FPlayerAnimationData& GetAnimSettings() const { return AnimSettings; }
#pragma endregion

#pragma region CharacterState
protected:
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<ACharacterPlayer> PlayerCharacter;
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	TObjectPtr<UInventorySystemComponent> InventorySystemComponent;

	// Copied from UPlayerMovementComponent every frame.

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

	/** X = right, Y = forward. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly)
	FVector2D MovementInputVector;
#pragma endregion

#pragma region WeaponState
protected:
	/** True while the player owns a gun or holds the flashlight. A gun does not have to be in the hand. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	bool bHasWeapon = false;

	/** Set only while the flashlight is in the right hand, and keeps that value afterwards. */
	UPROPERTY(BlueprintReadOnly, Category = "Item")
	AItem* CurrItem = nullptr;

	/** Last selected gun, also while a throwable or the flashlight is in the hand. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	AWeapon* CurrentWeapon = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	EWeaponStateType CurrentWeaponStateType;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	bool bIsZoomIn = false;

public:
	/** Reads the hand sockets, weapon state and recoil settings of the current item. */
	void UpdateWeapon();
#pragma endregion

#pragma region RightHandSocket
protected:
	// Where the right hand rests, ArmMesh component space. The first step of the right hand.

	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform;
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Crouch;

	// Used while the weapon waits (WeaponStateType_Waiting). Nothing assigns these two at the moment.
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Targeting;
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform RightHandSocketTransform_Targeting_Crouch;

	/** Follows one of the sockets above smoothly. */
	UPROPERTY(BlueprintReadOnly, Category = "RightHandSocket")
	FTransform CurrentRightHandSocketTransform;

public:
	void UpdateRightHandSocket(float DeltaTime);
#pragma endregion

#pragma region Spring Damper
protected:
	// The hand trails CurrentRightHandSocketTransform when the player starts, stops, jumps, lands or looks around.
	// AnimSettings selects one of four versions. UpdateSpringDamper_Relative is the current one, see Docs/SpringDamper_FallJitter.md.

	/** Result: hand socket with the spring offset, ArmMesh component space. */
	FTransform RightHandSocketSpringDamperTransform;

	/** Goal-relative spring: simulates only the hand offset from its socket, driven by changes of actor velocity. */
	void UpdateSpringDamper_Relative(float DeltaTime);
	void ResetSpringDamperRelative();

	// Old versions: the spring state is the hand in world space.

	/** Stiffness / Damping. */
	void UpdateSpringDamper(float DeltaTime);
	/** DampingRatio / HalfLife. */
	void UpdateSpringDamper_Upgrade(float DeltaTime);
	/** Same, with the height smoothed by SpringDamperPosBuffer. */
	void UpdateSpringDamper_MLS(float DeltaTime);

	// --- Spring math. Damping here is d in x'' = s * (goal - x) - d * x', so a critically damped spring decays with exp(-d / 2 * t).

	/** Vector spring with stiffness / damping per axis. */
	void SpringDamper(FVector CurrPos, FVector CurrVel, FVector GoalPos, FVector GoalVel, FVector& OutPos, FVector& OutVel, FVector stiffness, FVector damping, float DeltaTime, float eps = 1e-6f);
	/** Exact spring step with damping ratio (1 = no overshoot) and half life (s). Used by every layer of this class. */
	void SpringDamper_f(float CurrPos, float CurrVel, float GoalPos, float GoalVel, double& OutPos, double& OutVel, float damping_ratio, float halflife, float DeltaTime, float eps = 1e-8f);
	/** Approximation of exp(-x) for x >= 0. */
	float fast_negexp(float x);
	float halflife_to_damping(float halflife, float eps = 1e-5f) { return (4.0f * 0.69314718056f) / (halflife + eps); }
	float damping_to_halflife(float damping, float eps = 1e-5f) { return (4.0f * 0.69314718056f) / (damping + eps); }
	float frequency_to_stiffness(float frequency) { return FMath::Square(2.0f * UE_PI * frequency); }
	float stiffness_to_frequency(float stiffness) { return FMath::Sqrt(stiffness) / (2.0f * UE_PI); }
	float critical_halflife(float frequency) { return damping_to_halflife(FMath::Sqrt(frequency_to_stiffness(frequency) * 4.0f)); }
	float critical_frequency(float halflife) { return stiffness_to_frequency(FMath::Square(halflife_to_damping(halflife)) / 4.0f); }
	float damping_ratio_to_stiffness(float ratio, float damping) { return FMath::Square(damping / (ratio * 2.0f)); }
	float damping_ratio_to_damping(float ratio, float stiffness) { return ratio * 2.0f * FMath::Sqrt(stiffness); }

	// --- State of UpdateSpringDamper_Relative (world axes, cm and cm/s): hand offset from its goal socket.
	FVector SpringRelOffset = FVector::ZeroVector;
	FVector SpringRelVelocity = FVector::ZeroVector;
	FVector SpringRelPrevGoalArm = FVector::ZeroVector;     // goal - actor location, world axes
	FVector SpringRelPrevActorVelocity = FVector::ZeroVector;
	bool bSpringRelValid = false;

	// --- State of the old versions, world space.
	FVector CurrentComponentPos;
	FVector CurrentComponentVel;
	FVector PreviousComponentPos; // not used

private:
	/** Last heights of the spring output, smoothed when AnimSettings.bUseMLS is set. */
	FRingBufferFloat SpringDamperPosBuffer;
#pragma endregion

#pragma region ArmRecoil
protected:
	// Every shot adds a random kick to the target. The current value chases the target while the target returns to zero.

	bool bIsArmRecoiling = false;

	UPROPERTY()
	FArmRecoilParams ArmRecoil;

	FRotator TotalTargetRecoil_Rot;
	FVector TotalTargetRecoil_Vec;

	/** Recoil offset in the frame of the hand. */
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator CurrentRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector CurrentRecoil_Vec;

	/**
	 * Final hand_r transform, ArmMesh component space: effector of the FABRIK node in ABP_PlayerCharacter (RightArmIK).
	 * ConvertRecoilValueFrame starts it from the spring damper and recoil, the Sprint and ADS regions then change it in place.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FRotator ConvertedCurrentRecoil_Rot;
	UPROPERTY(BlueprintReadOnly, Category = "ArmRecoil")
	FVector ConvertedCurrentRecoil_Vec;

public:
	/** Called by the weapon for every shot. */
	virtual void AddArmRecoil(FArmRecoilParams* armrecoil = nullptr, float AdditionalRecoilAmountX = 0.f, float AdditionalRecoilAmountY = 0.f, float AdditionalRecoilAmountZ = 0.f) override;
	void UpdateArmRecoil(float DeltaTime);
	/** Moves the current recoil toward the target. */
	void ApplyArmRecoil(float DeltaTime);
	/** Moves the target back to zero. */
	void RecoverArmRecoil(float DeltaTime);
	/** Hand frame -> ArmMesh component space, on top of RightHandSocketSpringDamperTransform. */
	void ConvertRecoilValueFrame();
#pragma endregion

#pragma region Sprint
protected:
	// Right hand while walking, crouch walking and sprinting: low-ready sprint pose + footstep cycles, for guns and the flashlight.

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

	/** Returns the settings of the held weapon / flashlight, or nullptr when nothing is held. */
	const FWeaponSprintSettings* GetSprintSettings() const;
	/** Same for the walk / crouch walk cycle. */
	const FWeaponGaitMotionSettings* GetGaitMotionSettings(bool bCrouch) const;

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

#pragma region ADS
public:
	/** 0 = hip, 1 = fully aimed down sights. */
	float GetAdsAlpha() const { return AdsAlpha; }
protected:
	// Aiming down sights (right mouse): puts the weapon's sight on the screen center, plus look / move sway and recoil kick.
	// See Docs/ADS_AimSystem.md.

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
	/** Pitch (deg) of the held weapon from the breath of UPlayerBreathingComponent. */
	float GetBreathSwayPitch(const FWeaponAdsSettings& Settings) const;
	/** Applies the breath and the sway/kick spring offset to ConvertedCurrentRecoil_Rot/Vec around the sight, hip and ADS alike. */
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

#pragma region LeftHand
protected:
	// Left hand on the gun, world space. ABP_PlayerCharacter reads TargetLeftHandSocketTransform for the left hand IK.

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform LeftHandTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform TargetLeftHandSocketTransform;

public:
	FTransform GetLeftHandTransform();
	/** LeftHand socket of the current gun. Also updates CurrentWeapon. */
	FTransform GetTargetLeftHandTransfrom();
#pragma endregion

#pragma region LayerHelpers
protected:
	// Shared by the layers below (OneHandedSprint, Harries, BareHand, Throw, Pickup).

	/** Critically damped 0..1 blend, safe to use as a node alpha. */
	void UpdateLayerAlpha(float& Alpha, float& AlphaVelocity, bool bWantLayer, float EnterHalfLife, float ExitHalfLife, float DeltaTime);
	/** Camera axes -> ArmMesh component space, with the given share of the view-only camera bob. */
	bool GetCameraToArmMesh(float BobFollow, FTransform& OutTransform) const;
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
	/** Also used by the pick-up layer. */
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
	/** Keeps the poses of melee weapons apart from those of throwables. */
	static constexpr int32 MeleePoseIdOffset = 100;
#pragma endregion

#pragma region Pickup
protected:
	// One hand takes an item from the world or a door handle (AnimSettings.PickupSettings). The time comes from UPickupMotionComponent. The output
	// drives the pick-up layer in ABP_PlayerCharacter, between the throw layer and ThrowingSlot. At most one arm is in use,
	// the other one only fades out.

	/** 0 = other poses, 1 = pick-up layer. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	float PickupLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	float PickupRightAlpha = 0.f;

	/** 1 = fingers closed around the item. */
	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	float PickupLeftGripAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	float PickupRightGripAlpha = 0.f;

	/** Hand bones, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FVector PickupLeftLocation = FVector::ZeroVector;

	/** 0 = the hand keeps its rotation, because it holds the flashlight. */
	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	float PickupLeftRotationAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FRotator PickupLeftRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FVector PickupLeftElbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FVector PickupRightLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FRotator PickupRightRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Pickup")
	FVector PickupRightElbow = FVector::ZeroVector;

	void UpdatePickupPose(float DeltaTime);

private:
	struct FPickupArmState
	{
		FThrowArmBlend Blend;
		FThrowArmPose Target;
		float Alpha = 0.f;
		float AlphaVelocity = 0.f;
		float Grip = 0.f;
		/** Alpha at the start of the motion, not 0 when the last one was still running. */
		float StartAlpha = 0.f;
	};
	FPickupArmState PickupLeftArm;
	FPickupArmState PickupRightArm;

	/** The left hand strikes with the melee weapon while the right one holds a gun. Uses the outputs of the pick-up layer. */
	void UpdateQuickMeleeArm(float DeltaTime);
	FPickupArmState QuickMeleeArm;
	int32 QuickMeleePoseId = 0;
	int32 PickupPlayId = 0;
	/** Camera axes. Follows the view until the item is in the hand. */
	FVector PickupItem = FVector::ForwardVector;
	bool bPickupWithFlashlight = false;
	/** The last motion was a door handle. It is let go more slowly than an interrupted pick-up. */
	bool bPickupHandle = false;
#pragma endregion

#pragma region Prone
protected:
	// Arm crawl while prone (AnimSettings.ProneSettings, Docs/Prone_System.md). With bare hands both arms crawl and rest flat
	// in front when the player stops. With an item in the right hand only the left arm crawls, and only while moving; the
	// item is carried low on its side. The output drives the prone layer in ABP_PlayerCharacter, between the pick-up layer
	// and ThrowingSlot.

	/** 0 = other poses, 1 = prone layer. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	float ProneLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	float ProneRightAlpha = 0.f;

	/** TwoBoneIK effectors, hand rotations and joint targets, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FVector ProneLeftLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FRotator ProneLeftRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FVector ProneLeftElbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FVector ProneRightLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FRotator ProneRightRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	FVector ProneRightElbow = FVector::ZeroVector;

	/** Weight of the low carry pose of the item in the right hand. Applied to ConvertedCurrentRecoil or the throw outputs. */
	UPROPERTY(BlueprintReadOnly, Category = "Prone")
	float ProneCarryAlpha = 0.f;

	/** Last of the arm regions: reads the shoulders of the last pose, and moves the right hand item of this frame. */
	void UpdateProneCrawl(float DeltaTime);

private:
	/** Moves a hand transform (ArmMesh component space) by an offset in camera axes around a pivot in hand space. */
	FTransform OffsetHandInCameraAxes(const FTransform& Hand, const FVector& PivotOffset, const FVector& OffsetLocation, const FRotator& OffsetRotation) const;

	float ProneLayerAlpha = 0.f;
	float ProneLayerVelocity = 0.f;
	/** 1 = the item allows the crawl (not firing, aiming, reloading or throwing). */
	float ProneFreeAlpha = 0.f;
	float ProneFreeVelocity = 0.f;
	/** 1 = both arms crawl (bare hands), 0 = only the left one. Blends when an item is taken out or put away while prone. */
	float ProneBareAlpha = 0.f;
	float ProneBareVelocity = 0.f;
#pragma endregion

#pragma region Ladder
protected:
	// Hands on the rungs (AnimSettings.LadderSettings, Docs/Ladder_Design.md). The targets are fixed to the ladder, so the
	// hands stay on their rungs while the body and the view move. The output drives the ladder layer in ABP_PlayerCharacter,
	// the last one in front of the output pose. The fingers use the grip of the pick-up layer.

	/** 0 = other poses, 1 = on the ladder. Never leaves [0, 1], so it can be used as a node alpha. */
	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	float LadderLeftAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	float LadderRightAlpha = 0.f;

	/** TwoBoneIK effectors, hand rotations and joint targets, ArmMesh component space. */
	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FVector LadderLeftLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FRotator LadderLeftRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FVector LadderLeftElbow = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FVector LadderRightLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FRotator LadderRightRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "Ladder")
	FVector LadderRightElbow = FVector::ZeroVector;

	/** After the pick-up pose: it takes over its finger alphas. */
	void UpdateLadderPose(float DeltaTime);

private:
	/** 1 = the item is put away and the hands are free for the ladder. */
	float LadderFreeAlpha = 0.f;
	float LadderFreeVelocity = 0.f;
	float LadderLeftVelocity = 0.f;
	float LadderRightVelocity = 0.f;
#pragma endregion

#pragma region SkillWeapon
protected:
	// Socket and recoil of a skill weapon, the same way as the right hand and its recoil.
	// Nothing assigns CurrentSkillWeapon at the moment, so this region has no visible effect.

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	AWeapon* CurrentSkillWeapon = nullptr;

	// --- Socket
	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform SkillWeaponSocketTransform_Active;
	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform SkillWeaponSocketTransform_Inactive;

	UPROPERTY(BlueprintReadOnly, Category = "SkillWeaponSocket")
	FTransform CurrentSkillWeaponSocketTransform;

	// --- Recoil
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

public:
	void UpdateSkillWeaponSocket(float DeltaTime);

	virtual void AddSkillWeaponRecoil(FArmRecoilParams* armrecoil = nullptr, float AdditionalRecoilAmountX = 0.f, float AdditionalRecoilAmountY = 0.f, float AdditionalRecoilAmountZ = 0.f) override;
	void UpdateSkillWeaponRecoil(float DeltaTime);
	void ApplySkillWeaponRecoil(float DeltaTime);
	void RecoverSkillWeaponRecoil(float DeltaTime);
	/** Socket + recoil, applied to the mesh of the skill weapon. */
	void ConvertSkillWeaponRecoilValueFrame();
#pragma endregion

#pragma region LegacyAim
protected:
	// Aim values from before the ADS region. The right arm IK does not use them, but ABP_PlayerCharacter still has nodes
	// that read some of them: check the ABP before removing anything here. ArmMesh component space unless noted.

	/** Point in front of the camera (AnimSettings.AimPointForwardOffset). */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector AimPointLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator AimPointRotation;

	/** Same with AnimSettings.HandTargetForwardOffset, input of the hand target below. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector AimPointRelativeLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator AimPointRelativeRotation;

	/** hand_r target that would put the Aim socket of the gun on the aim point. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector HandTargetRelativeLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FRotator HandTargetRelativeRotation;

	/** Aim socket offset of the current gun. */
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform AimSocketRelativeTransform;

	// Not written by any code.
	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FTransform AimPointRelativeTransform;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector ScreenCenterWorldLocation;

	UPROPERTY(BlueprintReadOnly, Category = "Weapon")
	FVector TargetRightHandWorldLocation;

public:
	void SetAimPoint();
	void SetTargetRightHandTransform();
	/** Not called: UpdateWeapon reads AimSocketRelativeTransform from the gun instead. */
	void SetAimSocket();
#pragma endregion

#pragma region LegacyArmRecoil
protected:
	// Recoil per arm bone, replaced by the ArmRecoil region. UpdateWeapon still fills the three structs, nothing reads them,
	// and the rotators stay zero. ABP_PlayerCharacter still has nodes that read CurrentRecoil_Hand / LowerArm / UpperArm.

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
#pragma endregion

#pragma region Unused
protected:
	// Not used by any code.
	FRotator RotationWhenCrouching_Hand_R;
	FRotator RotationWhenCrouching_LowerArm_R;
	FRotator RotationWhenCrouching_UpperArm_R;

	/** Empty. The tilt is part of the spring damper (AnimSettings.HandTiltScale). */
	void UpdateRightHandTilt(float DeltaTime);

public:
	/** Debug helper, see the function body. */
	void LogTransform(const FTransform& Transform, const FString& TransformName = TEXT("Transform"));
#pragma endregion
};
