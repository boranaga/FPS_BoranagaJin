

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "PlayerMovementData.generated.h"

class UCurveFloat;

USTRUCT(BlueprintType)
struct FPlayerMovementGroundSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Ground")
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float RunSpeed = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float CrouchSpeed = 400.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float Acceleration = 8000.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float Deceleration = 8000.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float MaxWalkableFloorAngle = 50.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float MaxStepHeight = 30.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float GroundPointDetectionLength = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float GroundContactTolerance = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float GroundSnapDistance = 8.f;

	UPROPERTY(EditAnywhere, Category = "Ground")
	float CrouchCapsuleHalfHeight = 40.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementAirSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Air")
	float GravityScale = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Air")
	float AirDirectionInterpSpeed = 10.f;

	UPROPERTY(EditAnywhere, Category = "Air")
	float AirAcceleration = 5000.f;

	UPROPERTY(EditAnywhere, Category = "Air")
	float AirDeceleration = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Air")
	float MaxFallVerticalSpeed = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Air")
	bool bAirBrakeWithoutInput = false;
};

USTRUCT(BlueprintType)
struct FPlayerMovementJumpSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Jump")
	float PrimaryJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float ExtraJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float WallJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float JumpHorizontalBoost = 20000.f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float JumpBoostInputWindow = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float MaxJumpHoldTime = 1.f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float CoyoteTime = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float JumpBuffer = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Jump")
	float JumpBoostReferenceTime = 1.f / 60.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementDashSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Dash")
	float DashStartSpeed = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Dash")
	float DashEndSpeed = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Dash")
	float DashDecelerationTime = 0.4f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementSlideSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Slide")
	float SlideInitialWindow = 0.65f;

	UPROPERTY(EditAnywhere, Category = "Slide")
	float SlideMaxDuration = 1.25f;

	UPROPERTY(EditAnywhere, Category = "Slide")
	float SlideAdditionalSpeed = 700.f;

	UPROPERTY(EditAnywhere, Category = "Slide")
	bool bAllowSustainedDownhillSlide = true;

	UPROPERTY(EditAnywhere, Category = "Slide")
	float SlideDownhillMinAngle = 3.f;

	UPROPERTY(EditAnywhere, Category = "Slide")
	float SlideBoostResetDelay = 0.35f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementWallRunSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunMaxDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunAcceleration = 4000.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunDeceleration = 2000.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunMaxSpeed = 1200.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunBackwardMaxSpeed = 100.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunJumpAirSpeed2D = 1400.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunJumpNormalForce = 1800.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunCameraTiltAngle = 15.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float PreWallRunDetectionRange = 200.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunCameraTiltInterpSpeed = 5.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	TObjectPtr<UCurveFloat> WallRunTiltRecoverCurve;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallJumpBuffer = 0.5f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunMinEntrySpeed = 200.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunExitSpeed = 10.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunMaxNormalZ = 0.35f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallRunContactGap = 20.f;

	UPROPERTY(EditAnywhere, Category = "WallRun")
	float WallCooldown = 2.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementMantleSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Mantle")
	float MantleMinHeight = 25.f;

	UPROPERTY(EditAnywhere, Category = "Mantle")
	float MantleMaxHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Mantle")
	float MantleMoveSpeed = 800.f;

	UPROPERTY(EditAnywhere, Category = "Mantle")
	float MantleTimeout = 1.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementDamageSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Damage")
	float DamageSlowDebuffMultiplier = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Damage")
	float DamageSlowDebuffDuration = 1.f;

	UPROPERTY(EditAnywhere, Category = "Damage")
	float DownedDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Damage")
	float DownedInvincibleDuration = 1.f;

	UPROPERTY(EditAnywhere, Category = "Damage")
	float DefaultChargeKnockbackSpeed = 600.f;

	UPROPERTY(EditAnywhere, Category = "Damage")
	float MaxDamageKnockbackSpeed = 3000.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementWeaponSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Weapon")
	float ReloadSlowdownBlendTime = 0.20f;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	float ReloadRecoveryBlendTime = 0.30f;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	float FiringSlowdownBlendTime = 0.12f;

	UPROPERTY(EditAnywhere, Category = "Weapon")
	float FiringRecoveryBlendTime = 0.20f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementExternalSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "External")
	float MaxDecompressionSpeed = 500.f;

	UPROPERTY(EditAnywhere, Category = "External")
	float DecompressionDamping = 4.f;

	UPROPERTY(EditAnywhere, Category = "External")
	float CounterInputPullScale = 0.65f;

	UPROPERTY(EditAnywhere, Category = "External")
	float GroundImpulseDamping = 8.f;

	UPROPERTY(EditAnywhere, Category = "External")
	float ExternalAccelerationDamping = 4.f;

	UPROPERTY(EditAnywhere, Category = "External")
	float MaxExternalAccelerationSpeed = 1000.f;
};

USTRUCT(BlueprintType)
struct FPlayerMovementSimulationSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Simulation")
	bool bEnableMovementSubstepping = true;

	UPROPERTY(EditAnywhere, Category = "Simulation")
	float MaxSimulationStep = 1.f / 60.f;

	UPROPERTY(EditAnywhere, Category = "Simulation")
	int32 MaxSimulationIterations = 8;
};

/** Camera-only peek (Lean). Read by UPlayerCameraComponent. See Docs/Lean_System.md. Distances are cm, angles degrees. */
USTRUCT(BlueprintType)
struct FPlayerLeanSettings
{
	GENERATED_BODY()

	/** False = the lean input does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	bool bEnableLean = true;

	/** Sideways camera move at full lean. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean", meta = (ClampMin = "0.0", ClampMax = "100.0", Units = "cm"))
	float LeanDistance = 45.f;

	/** Camera roll at full lean. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float LeanRollAngle = 15.f;

	/** Camera drop at full lean, like bending the upper body sideways. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean", meta = (ClampMin = "0.0", ClampMax = "30.0", Units = "cm"))
	float LeanDownOffset = 4.f;

	/** Time from upright to full lean. Also used when switching sides. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean", meta = (ClampMin = "0.01", ClampMax = "2.0", Units = "s"))
	float LeanInTime = 0.18f;

	/** Time from full lean back to upright. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean", meta = (ClampMin = "0.01", ClampMax = "2.0", Units = "s"))
	float LeanOutTime = 0.15f;

	/** True = the lean speeds up and slows down at both ends (SmoothStep). False = constant speed. The time stays LeanInTime / LeanOutTime. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	bool bSmoothLean = true;

	/** False = the camera leans through walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean|Collision")
	bool bCheckLeanCollision = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean|Collision", meta = (ClampMin = "1.0", ClampMax = "40.0", Units = "cm"))
	float LeanCollisionRadius = 10.f;

	/** Gap kept between the camera sphere and the wall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean|Collision", meta = (ClampMin = "0.0", ClampMax = "10.0", Units = "cm"))
	float LeanCollisionPadding = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean|Collision")
	TEnumAsByte<ECollisionChannel> LeanCollisionChannel = ECC_Camera;

	/** Replaces values outside the editor ranges (or NaN) with the defaults. */
	void Validate()
	{
		auto Fix = [](float& Value, float Fallback, float Min, float Max)
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max) Value = Fallback;
		};
		Fix(LeanDistance, 45.f, 0.f, 100.f);
		Fix(LeanRollAngle, 15.f, 0.f, 45.f);
		Fix(LeanDownOffset, 4.f, 0.f, 30.f);
		Fix(LeanInTime, 0.18f, 0.01f, 2.f);
		Fix(LeanOutTime, 0.15f, 0.01f, 2.f);
		Fix(LeanCollisionRadius, 10.f, 1.f, 40.f);
		Fix(LeanCollisionPadding, 2.f, 0.f, 10.f);
	}
};

/** Prone and crawl (see Docs/Prone_System.md). A low posture inside EMS_Move, below the crouch. Distances are cm. */
USTRUCT(BlueprintType)
struct FPlayerProneSettings
{
	GENERATED_BODY()

	/** False = the prone input does nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone")
	bool bEnableProne = true;

	/** Crawl speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone", meta = (ClampMin = "10.0", ClampMax = "600.0", Units = "cm/s"))
	float ProneSpeed = 90.f;

	/** Half height of the capsule while prone. The capsule is 2x this tall. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Capsule", meta = (ClampMin = "10.0", ClampMax = "40.0", Units = "cm"))
	float ProneCapsuleHalfHeight = 30.f;

	/** Radius while prone. It returns to the standing radius on the way up to the crouch height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Capsule", meta = (ClampMin = "10.0", ClampMax = "40.0", Units = "cm"))
	float ProneCapsuleRadius = 30.f;

	/** Speed of the capsule going down. Standing to prone (90 -> 30) takes about 0.55 s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Transition", meta = (ClampMin = "10.0", ClampMax = "1000.0", Units = "cm/s"))
	float GoDownSpeed = 110.f;

	/** Speed of the capsule going up. Prone to standing (30 -> 90) takes about 0.7 s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Transition", meta = (ClampMin = "10.0", ClampMax = "1000.0", Units = "cm/s"))
	float GetUpSpeed = 90.f;

	/** The capsule slows down over this last part of the change, so the camera does not stop with a jolt. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Transition", meta = (ClampMin = "0.0", ClampMax = "40.0", Units = "cm"))
	float EaseDistance = 12.f;

	/** Crawl speed share while the capsule is still going down or up (0 = no movement during the change). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Prone|Transition", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TransitionMoveScale = 0.5f;

	/** Replaces values outside the editor ranges (or NaN) with the defaults. */
	void Validate()
	{
		auto Fix = [](float& Value, float Fallback, float Min, float Max)
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max) Value = Fallback;
		};
		Fix(ProneSpeed, 90.f, 10.f, 600.f);
		Fix(ProneCapsuleHalfHeight, 30.f, 10.f, 40.f);
		Fix(ProneCapsuleRadius, 30.f, 10.f, 40.f);
		ProneCapsuleRadius = FMath::Min(ProneCapsuleRadius, ProneCapsuleHalfHeight);
		Fix(GoDownSpeed, 110.f, 10.f, 1000.f);
		Fix(GetUpSpeed, 90.f, 10.f, 1000.f);
		Fix(EaseDistance, 12.f, 0.f, 40.f);
		Fix(TransitionMoveScale, 0.5f, 0.f, 1.f);
	}
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerMovementRow : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Movement|Gravity")
	float GravityScale = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Walk")
	float WalkSpeed = 600.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Dash")
	float DashStartSpeed = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Dash")
	float DashEndSpeed = 1500.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Dash")
	float DashDecelerationTime = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Movement|Dash")
	float DashCooldown = 5.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Run")
	float RunSpeed = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Crouch")
	float CrouchSpeed = 400.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Reload", meta = (ClampMin = "0.0", Units = "s"))
	float ReloadSlowdownBlendTime = 0.20f;

	UPROPERTY(EditAnywhere, Category = "Movement|Reload", meta = (ClampMin = "0.0", Units = "s"))
	float ReloadRecoveryBlendTime = 0.30f;

	UPROPERTY(EditAnywhere, Category = "Movement|Firing", meta = (ClampMin = "0.0", Units = "s"))
	float FiringSlowdownBlendTime = 0.12f;

	UPROPERTY(EditAnywhere, Category = "Movement|Firing", meta = (ClampMin = "0.0", Units = "s"))
	float FiringRecoveryBlendTime = 0.20f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float PrimaryJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float ExtraJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float WallJumpHeight = 200.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float JumpHorizontalBoost = 20000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float JumpBoostInputWindow = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Movement|Jump")
	float MaxJumpHoldTime = 1.f;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float Acceleration = 8000.f;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float Deceleration = 8000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Air")
	float AirDirectionInterpSpeed = 10.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Air")
	float AirAcceleration = 5000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Air")
	float AirDeceleration = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Air")
	float MaxFallVerticalSpeed = 3000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Walk")
	float MaxWalkableFloorAngle = 50.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Walk")
	float MaxStepHeight = 30.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunMaxDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunAcceleration = 4000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunDeceleration = 2000.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunMaxSpeed = 1200.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunBackwardMaxSpeed = 100.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunJumpAirSpeed2D = 1400.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunJumpNormalForce = 1800.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunCameraTiltAngle = 15.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float PreWallRunDetectionRange = 200.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	float WallRunCameraTiltInterpSpeed = 5.f;

	UPROPERTY(EditAnywhere, Category = "Movement|WallRun")
	TObjectPtr<UCurveFloat> WallRunTiltRecoverCurve;

	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	float SlideInitialWindow = 0.65f;

	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	float SlideMaxDuration = 1.25f;

	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	float SlideAdditionalSpeed = 700.f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0))
	float GroundPointDetectionLength = 1000.f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0))
	float CoyoteTime = 0.2f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0, ClampMax = 1))
	float DamageSlowDebuffMultiplier = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0))
	float DamageSlowDebuffDuration = 1.f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0))
	float DownedDuration = 2.f;

	UPROPERTY(EditAnywhere, Category = "Movement", meta = (ClampMin = 0))
	float DownedInvincibleDuration = 1.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.0"))
	float MaxDecompressionSpeed = 500.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.1"))
	float DecompressionDamping = 4.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CounterInputPullScale = 0.65f;

	// Opt in only after migrating legacy values into these groups. Existing assets keep flat settings.
	UPROPERTY(EditAnywhere, Category = "Grouped Settings")
	bool bUseGroupedSettings = false;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementGroundSettings Ground;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementAirSettings Air;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementJumpSettings Jump;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementDashSettings Dash;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementSlideSettings Slide;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementWallRunSettings WallRun;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementMantleSettings Mantle;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementDamageSettings Damage;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementWeaponSettings Weapon;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementExternalSettings External;

	UPROPERTY(EditAnywhere, Category = "Grouped Settings", meta = (EditCondition = "bUseGroupedSettings"))
	FPlayerMovementSimulationSettings Simulation;

	// Always applied, with or without bUseGroupedSettings: there is no legacy copy of these.
	UPROPERTY(EditAnywhere, Category = "Lean")
	FPlayerLeanSettings Lean;

	// Always applied, like Lean.
	UPROPERTY(EditAnywhere, Category = "Prone")
	FPlayerProneSettings Prone;

	// Explicit migration helper for editor tooling. Does not enable grouped settings automatically.
	// Phase 2-4 component-only values must be copied from the actual BP instance separately.
	void CopyLegacySettingsToGroups()
	{
		Ground.WalkSpeed = WalkSpeed;
		Ground.RunSpeed = RunSpeed;
		Ground.CrouchSpeed = CrouchSpeed;
		Ground.Acceleration = Acceleration;
		Ground.Deceleration = Deceleration;
		Ground.MaxWalkableFloorAngle = MaxWalkableFloorAngle;
		Ground.MaxStepHeight = MaxStepHeight;
		Ground.GroundPointDetectionLength = GroundPointDetectionLength;
		Air.GravityScale = GravityScale;
		Air.AirDirectionInterpSpeed = AirDirectionInterpSpeed;
		Air.AirAcceleration = AirAcceleration;
		Air.AirDeceleration = AirDeceleration;
		Air.MaxFallVerticalSpeed = MaxFallVerticalSpeed;
		Jump.PrimaryJumpHeight = PrimaryJumpHeight;
		Jump.ExtraJumpHeight = ExtraJumpHeight;
		Jump.WallJumpHeight = WallJumpHeight;
		Jump.JumpHorizontalBoost = JumpHorizontalBoost;
		Jump.JumpBoostInputWindow = JumpBoostInputWindow;
		Jump.MaxJumpHoldTime = MaxJumpHoldTime;
		Jump.CoyoteTime = CoyoteTime;
		Dash.DashStartSpeed = DashStartSpeed;
		Dash.DashEndSpeed = DashEndSpeed;
		Dash.DashDecelerationTime = DashDecelerationTime;
		Slide.SlideInitialWindow = SlideInitialWindow;
		Slide.SlideMaxDuration = SlideMaxDuration;
		Slide.SlideAdditionalSpeed = SlideAdditionalSpeed;
		WallRun.WallRunMaxDuration = WallRunMaxDuration;
		WallRun.WallRunAcceleration = WallRunAcceleration;
		WallRun.WallRunDeceleration = WallRunDeceleration;
		WallRun.WallRunMaxSpeed = WallRunMaxSpeed;
		WallRun.WallRunBackwardMaxSpeed = WallRunBackwardMaxSpeed;
		WallRun.WallRunJumpAirSpeed2D = WallRunJumpAirSpeed2D;
		WallRun.WallRunJumpNormalForce = WallRunJumpNormalForce;
		WallRun.WallRunCameraTiltAngle = WallRunCameraTiltAngle;
		WallRun.PreWallRunDetectionRange = PreWallRunDetectionRange;
		WallRun.WallRunCameraTiltInterpSpeed = WallRunCameraTiltInterpSpeed;
		WallRun.WallRunTiltRecoverCurve = WallRunTiltRecoverCurve;
		Damage.DamageSlowDebuffMultiplier = DamageSlowDebuffMultiplier;
		Damage.DamageSlowDebuffDuration = DamageSlowDebuffDuration;
		Damage.DownedDuration = DownedDuration;
		Damage.DownedInvincibleDuration = DownedInvincibleDuration;
		Weapon.ReloadSlowdownBlendTime = ReloadSlowdownBlendTime;
		Weapon.ReloadRecoveryBlendTime = ReloadRecoveryBlendTime;
		Weapon.FiringSlowdownBlendTime = FiringSlowdownBlendTime;
		Weapon.FiringRecoveryBlendTime = FiringRecoveryBlendTime;
		External.MaxDecompressionSpeed = MaxDecompressionSpeed;
		External.DecompressionDamping = DecompressionDamping;
		External.CounterInputPullScale = CounterInputPullScale;
	}
};