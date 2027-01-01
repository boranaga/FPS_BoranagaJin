#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Characters/Player/BareHandSwingSettings.h"
#include "Characters/Player/LadderPoseSettings.h"
#include "Characters/Player/PickupMotionSettings.h"
#include "Characters/Player/PlayerBreathingSettings.h"
#include "Characters/Player/ProneCrawlSettings.h"
#include "Characters/Player/ThrowMotionSettings.h"
#include "Characters/Player/MeleeMotionSettings.h"
#include "Items/Weapons/WeaponSprintSettings.h"
#include "PlayerAnimationData.generated.h"

/**
 * Harries Technique: one-handed weapon in the right hand, flashlight in a reverse grip in the left hand, crossed under the
 * right wrist. The left hand pose itself is the socket HarriesLeftHand on hand_r. See Docs/HarriesTechnique_Design.md.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FHarriesSettings
{
	GENERATED_BODY()

	/** false: the left hand stays on the weapon and the flashlight is held next to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries")
	bool bEnable = true;

	/** Moves the weapon hand (cm) toward the crossed arms, camera axes (X forward, Y right, Z up). Fades out while aiming. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries")
	FVector RightHandOffset = { 5.f, -7.5f, 3.f };

	/** Point the left elbow is turned to, camera axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries")
	FVector LeftElbow = { 10.f, -40.f, -60.f };

	/** Time (s) to bring out the flashlight. It turns on at the end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries", meta = (ClampMin = "0.05"))
	float DrawTime = 0.45f;

	/** Time (s) to put it away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries", meta = (ClampMin = "0.05"))
	float StowTime = 0.35f;

	/** Detour (cm) of the left hand halfway between the weapon and the crossed pose, camera axes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries")
	FVector SwitchArc = { -5.f, -8.f, -18.f };

	/** Time (s) to close half of the way to the weapon when reloading starts, and back when it ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries", meta = (ClampMin = "0.01"))
	float ReloadHalfLife = 0.08f;

	/** Share of the weapon's sprint pose and sprint cycle. 1 = turns the beam as far as the weapon turns without a light. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries", meta = (ClampMin = "0", ClampMax = "1"))
	float SprintScale = 0.4f;

	/** Flashlight in the reverse grip, hand_l space. The beam is its -X axis. The scale is not used. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries")
	FTransform FlashlightInHand = FTransform(FQuat(0.7179, 0.4425, -0.4087, 0.3490), FVector(5.95, -8.35, 5.60));

	/** Size of the flashlight in the left hand, 1 = as in the right hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Harries", meta = (ClampMin = "0.1"))
	float FlashlightScale = 0.6f;

	void Sanitize()
	{
		DrawTime = FMath::Max(DrawTime, 0.05f);
		StowTime = FMath::Max(StowTime, 0.05f);
		SprintScale = FMath::Clamp(SprintScale, 0.f, 1.f);
		FlashlightScale = FMath::Max(FlashlightScale, 0.1f);
	}
};

/**
 * Row of DT_PlayerAnim: every animation parameter of UPlayerCharacterAnimInstance that does not depend on the held weapon.
 * Per-weapon values (hand sockets, arm recoil, ADS, sprint, walk, crouch) are in FWeaponData (DT_Weapon).
 *
 * The anim instance copies the whole row, so a new parameter only needs a field here. See Docs/PlayerAnimation_DataTable.md.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerAnimationData : public FTableRowBase
{
	GENERATED_BODY()

	//--------------------------------------------------------------
	// Spring damper: the hand trails its socket when the player starts, stops, jumps, lands or looks around.

	/** Share of the spring offset shown on screen, per actor axis (X forward, Y right, Z up). X is always ignored. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper")
	FVector DamperScale = { 0.01f, 0.01f, 0.03f };

	/** Only used when bUseDampingRatio is false. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "!bUseDampingRatio"))
	FVector Stiffness = { 100.f, 100.f, 100.f };

	/** Only used when bUseDampingRatio is false. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "!bUseDampingRatio"))
	FVector Damping = { 40.f, 40.f, 30.f };

	/** 1 = no overshoot, < 1 = swings past the goal before it settles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "bUseDampingRatio"))
	FVector DampingRatio = { 1.f, 1.f, 1.f };

	/** Time (s) to close half of the distance to the goal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "bUseDampingRatio"))
	FVector HalfLife = { 1.f, 1.f, 1.f };

	/** True = DampingRatio / HalfLife, false = Stiffness / Damping (old version). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper")
	bool bUseDampingRatio = true;

	/**
	 * true: UpdateSpringDamper_Relative (offset-only spring, stable at any fall speed / frame time).
	 * false: legacy UpdateSpringDamper_MLS / _Upgrade (world-space state). Only used when bUseDampingRatio is true.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "bUseDampingRatio"))
	bool bUseRelativeSpringDamper = true;

	/** Frames longer than this (hitch, load, teleport) reset the relative spring instead of integrating a huge step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (ClampMin = "0.02"))
	float SpringDamperResetDeltaTime = 0.25f;

	/** Smooths the vertical offset with a line fitted to the last MLSBufferSize frames. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper")
	bool bUseMLS = true;

	/** Number of frames. Larger = smoother but later. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper", meta = (EditCondition = "bUseMLS", ClampMin = "2", ClampMax = "120"))
	int32 MLSBufferSize = 10;

	/** Point the hand keeps pointing away from while the spring moves it: offset (cm) from the hand socket, ArmMesh space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper")
	FVector HandAimPivotOffset = { 0.f, -20.f, 0.f };

	/** Roll (rad) per cm of sideways spring offset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SpringDamper")
	float HandTiltScale = 0.3f;

	//--------------------------------------------------------------
	// Right hand socket: blend speed between standing, crouching and another item. 0 = instantly.

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RightHandSocket", meta = (ClampMin = "0"))
	float RightHandRotationInterpSpeed = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "RightHandSocket", meta = (ClampMin = "0"))
	float RightHandLocationInterpSpeed = 10.f;

	//--------------------------------------------------------------
	// Aim

	/** FABRIK tip bone driven by ConvertedCurrentRecoil_Rot/Vec in ABP_PlayerCharacter (RightArmIK). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FName AdsHandBoneName = FName(TEXT("hand_r"));

	/** Low-pass speed for the camera turn rate that feeds look sway (higher = snappier, noisier). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim", meta = (ClampMin = "0"))
	float AdsLookRateSmoothing = 20.f;

	/** The held weapon rises and falls with the breath. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	FPlayerBreathSwaySettings BreathSway;

	/** Distance (cm) in front of the camera of AimPointLocation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	float AimPointForwardOffset = 20.f;

	/** Same, for HandTargetRelativeLocation / Rotation (old aim path, the right arm IK does not use it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Aim")
	float HandTargetForwardOffset = 10.f;

	//--------------------------------------------------------------
	// Locomotion: shared by every weapon and the flashlight.

	/** Upper limit of the sprint pose weight. > 1 lets the spring overshoot the pose. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (ClampMin = "1"))
	float SprintAlphaMax = 1.25f;

	/** Blend speed of the sprint footstep cycle when leaving / touching the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (ClampMin = "0"))
	float SprintGroundBlendSpeed = 10.f;

	/** Blend speed into / out of FiringMotionScale when the weapon starts / stops firing, reloading or switching. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion", meta = (ClampMin = "0"))
	float WeaponBusyBlendSpeed = 15.f;

	//--------------------------------------------------------------
	// Flashlight held in the right hand.

	/** hand_r transform while standing, ArmMesh space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FTransform FlashlightHandSocketTransform = FTransform(FQuat(-0.087768, 0.182254, -0.676862, 0.707770), FVector(-17.0, 10.0, 140.0));

	/** hand_r transform while crouching, ArmMesh space. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FTransform FlashlightHandSocketTransform_Crouch = FTransform(FQuat(-0.400493, 0.503102, -0.554609, 0.528113), FVector(-14.0, 8.0, 152.0));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FWeaponSprintSettings FlashlightSprintSettings;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FWeaponGaitMotionSettings FlashlightWalkMotion;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FWeaponGaitMotionSettings FlashlightCrouchMotion = FWeaponGaitMotionSettings::MakeCrouchDefault();

	/**
	 * The empty left hand swings like a bare hand (BareHandSettings). This multiplies its FrontInward, so it does not go through
	 * the flashlight. 1 = same as bare hands, 0 = swings straight, < 0 = away from the flashlight.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	float FlashlightLeftHandInwardScale = -0.5f;

	//--------------------------------------------------------------
	// Flashlight held in the left hand next to a one-handed weapon.

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flashlight")
	FHarriesSettings HarriesSettings;

	//--------------------------------------------------------------
	// Bare hands

	/** Arm swing while nothing is held. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BareHand")
	FBareHandSwingSettings BareHandSettings;

	/** Blend out (s) of an unequip montage that holds its last frame, when nothing is equipped after it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BareHand", meta = (ClampMin = "0"))
	float UnequipMontageBlendOutTime = 0.2f;

	//--------------------------------------------------------------
	// Throwables

	/** Hold, aim and throw motion of every throwable. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throw")
	FThrowMotionSettings ThrowSettings;

	/** Hold, swing and block motion of every melee weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Melee")
	FMeleeMotionSettings MeleeSettings;

	//--------------------------------------------------------------
	// Item pick-up

	/** One hand reaches for the item and puts it away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pickup")
	FPickupMotionSettings PickupSettings;

	//--------------------------------------------------------------
	// Prone

	/** Arm crawl while prone, bare hands or with an item in the right hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone")
	FProneCrawlSettings ProneSettings;

	//--------------------------------------------------------------
	// Ladder

	/** Hands on the rungs and rails of a ladder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ladder")
	FLadderPoseSettings LadderSettings;

	//--------------------------------------------------------------
	// Not read by any code.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unused")
	FRotator RotationWhenCrouching_Hand_R = FRotator();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unused")
	FRotator RotationWhenCrouching_LowerArm_R = FRotator();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Unused")
	FRotator RotationWhenCrouching_UpperArm_R = FRotator();

	//--------------------------------------------------------------
	// Only used with a skill weapon, and no code assigns CurrentSkillWeapon at the moment.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillWeaponSocket")
	float ActiveRotationInterpSpeed_SkillWeapon = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillWeaponSocket")
	float ActiveLocationInterpSpeed_SkillWeapon = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillWeaponSocket")
	float InctiveRotationInterpSpeed_SkillWeapon = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "SkillWeaponSocket")
	float InctiveLocationInterpSpeed_SkillWeapon = 5.f;

	/** Editor limits do not cover CSV / JSON imports or old rows. A buffer below 2 asserts or divides by zero. */
	void Sanitize()
	{
		MLSBufferSize = FMath::Clamp(MLSBufferSize, 2, 120);
		SpringDamperResetDeltaTime = FMath::Max(SpringDamperResetDeltaTime, 0.02f);
		SprintAlphaMax = FMath::Max(SprintAlphaMax, 1.f);
		HarriesSettings.Sanitize();
		ThrowSettings.Sanitize();
		MeleeSettings.Sanitize();
		PickupSettings.Sanitize();
		ProneSettings.Sanitize();
		LadderSettings.Sanitize();
	}
};
