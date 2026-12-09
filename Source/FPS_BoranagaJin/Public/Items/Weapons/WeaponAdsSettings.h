#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/PlayerCameraMovementData.h"
#include "WeaponAdsSettings.generated.h"

/**
 * Per-weapon Aim Down Sights (ADS) tuning.
 *
 * Runtime flow (see Docs/ADS_AimSystem.md):
 *  - AWeapon owns the ADS state (bIsZoomIn), the right mouse binding and the camera FOV request.
 *  - UPlayerCharacterAnimInstance reads these values every frame, computes the hand_r transform that puts
 *    the weapon's "Aim" socket on the screen-center ray (plus spring sway / ADS recoil kick) and blends it
 *    into ConvertedCurrentRecoil_Rot/Vec, the right hand FABRIK effector used by ABP_PlayerCharacter.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FWeaponAdsSettings
{
	GENERATED_BODY()

	// ---------------------------------------------------------------------
	// Input
	// ---------------------------------------------------------------------

	/** Master switch. False = this weapon keeps its legacy RightMouseAction behaviour. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Input")
	bool bEnableADS = true;

	/**
	 * True = right mouse is always ADS for this weapon and RightMouseAction (alt fire) is not bound.
	 * False = ADS is only bound when RightMouseAction is Zoom (legacy behaviour).
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Input", meta = (EditCondition = "bEnableADS"))
	bool bRightMouseOverridesAltFire = true;

	/** True = hold right mouse to aim. False = press to toggle (legacy ZoomToggle). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Input", meta = (EditCondition = "bEnableADS"))
	bool bHoldToAim = true;

	// ---------------------------------------------------------------------
	// Sight alignment
	// ---------------------------------------------------------------------

	/** Weapon mesh socket that marks the rear sight / optic eye point. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sight")
	FName AimSocketName = FName(TEXT("Aim"));

	/** Distance (cm) from the camera along the screen-center ray where the Aim socket is placed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sight", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float SightDistance = 10.f;

	/** Fine tuning in camera space (X forward, Y right, Z up). Keep Y/Z at 0 for a perfectly centered sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sight")
	FVector SightLocationOffset = FVector::ZeroVector;

	/** Use when the Aim socket axes do not match the camera axes (socket X must point down the barrel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sight")
	FRotator SightRotationOffset = FRotator::ZeroRotator;

	/** Speed of the ADS alpha (0 = hip, 1 = fully aimed). Fades sway/kick in and out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sight", meta = (ClampMin = "0.1"))
	float AdsAlphaInterpSpeed = 12.f;

	// ---------------------------------------------------------------------
	// Camera zoom (routed through UPlayerCameraComponent::RequestZoom)
	// ---------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Zoom")
	FPlayerCameraZoomRequest ZoomRequest = MakeDefaultZoomRequest();

	// ---------------------------------------------------------------------
	// Sway (spring offset around the sight, camera axes; springs back to center when input stops).
	// Used both while aimed and at the hip (see bEnableHipSway / HipSwayScale).
	// ---------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway")
	bool bEnableSway = true;

	/** Also sway while NOT aimed (hip). The sway is applied to the final right hand transform in both modes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway", meta = (EditCondition = "bEnableSway"))
	bool bEnableHipSway = true;

	/** Sway strength multiplier while not aimed. Blends to 1.0 as AdsAlpha goes to 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway", meta = (EditCondition = "bEnableSway && bEnableHipSway", ClampMin = "0.0", ClampMax = "5.0"))
	float HipSwayScale = 1.5f;

	/** Degrees of weapon lag per (degrees per second) of camera rotation. Pitch, Yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Look", meta = (EditCondition = "bEnableSway"))
	FVector2D LookSwayRotationScale = FVector2D(0.012f, 0.012f);

	/** Centimeters of weapon lag per (degrees per second) of camera rotation. (Up/Down, Left/Right) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Look", meta = (EditCondition = "bEnableSway"))
	FVector2D LookSwayLocationScale = FVector2D(0.0025f, 0.0025f);

	/** Roll (deg) added while turning left/right, per (degrees per second) of yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Look", meta = (EditCondition = "bEnableSway"))
	float LookSwayRollScale = 0.006f;

	/** Sideways weapon offset (cm) at full strafe input. Weapon drifts opposite to the strafe. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Move", meta = (EditCondition = "bEnableSway"))
	float MoveSwayLateral = 0.35f;

	/** Back/forward weapon offset (cm) at full forward input. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Move", meta = (EditCondition = "bEnableSway"))
	float MoveSwayForward = 0.4f;

	/** Roll (deg) at full strafe input. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Move", meta = (EditCondition = "bEnableSway"))
	float MoveSwayRoll = 1.5f;

	/** Clamp of the sway rotation target (deg) per axis: Pitch, Yaw, Roll. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Limits", meta = (EditCondition = "bEnableSway"))
	FVector MaxSwayRotation = FVector(2.5f, 2.5f, 4.f);

	/** Clamp of the sway location target (cm) per axis: X, Y, Z (camera space). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Limits", meta = (EditCondition = "bEnableSway"))
	FVector MaxSwayLocation = FVector(1.f, 0.8f, 0.8f);

	/** < 1 overshoots slightly before settling, 1 = critically damped (no overshoot). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Spring", meta = (ClampMin = "0.05", ClampMax = "2.0"))
	float SpringDampingRatio = 0.65f;

	/** Time (s) for the spring to close half of the remaining distance to its target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Sway|Spring", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float SpringHalfLife = 0.09f;

	// ---------------------------------------------------------------------
	// ADS recoil kick (visual only; camera recoil still comes from AWeapon::ZoomRecoil)
	// ---------------------------------------------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil")
	bool bEnableAdsRecoilKick = true;

	/** Approximate peak weapon push-back (cm) per shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (EditCondition = "bEnableAdsRecoilKick"))
	float KickBack = 1.8f;

	/** Approximate peak muzzle climb (deg) per shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (EditCondition = "bEnableAdsRecoilKick"))
	float KickPitch = 1.2f;

	/** Random +/- yaw (deg) per shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (EditCondition = "bEnableAdsRecoilKick"))
	float KickYawRandom = 0.35f;

	/** Random +/- roll (deg) per shot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (EditCondition = "bEnableAdsRecoilKick"))
	float KickRollRandom = 0.8f;

	/**
	 * Share of the existing hip arm recoil (CurrentRecoil_Rot, FArmRecoilParams) that is kept while aimed.
	 * Applied in the hand frame exactly like ConvertRecoilValueFrame does. 0 = ADS uses only the kick above.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ArmRecoilRotationScaleInAds = 0.1f;

	/** Share of the existing hip arm recoil (CurrentRecoil_Vec) that is kept while aimed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ADS|Recoil", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ArmRecoilLocationScaleInAds = 0.15f;

	static FPlayerCameraZoomRequest MakeDefaultZoomRequest()
	{
		FPlayerCameraZoomRequest Request;
		Request.TargetFOV = 60.f;
		Request.BlendInSpeed = 14.f;
		Request.BlendOutSpeed = 12.f;
		Request.Priority = 20; // Above the flashlight zoom (10).
		return Request;
	}
};
