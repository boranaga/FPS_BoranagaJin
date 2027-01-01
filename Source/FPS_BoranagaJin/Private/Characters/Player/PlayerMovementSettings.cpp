#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Characters/Player/PlayerMovementData.h"
#include "Items/InventorySystemComponent.h"
#include "Curves/CurveFloat.h"

void UPlayerMovementComponent::ApplyMovementDataTable()
{
	if (!IsValid(MovementDataTable))
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement: MovementDataTable missing; using component defaults."));
		return;
	}
	const FPlayerMovementRow* Row = MovementDataTable->FindRow<FPlayerMovementRow>("Player", "");
	if (!Row)
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerMovement: Player row missing; using component defaults."));
		return;
	}
	GravityScale = Row->GravityScale;
	WalkSpeed = Row->WalkSpeed;
	DashStartSpeed = Row->DashStartSpeed;
	DashEndSpeed = Row->DashEndSpeed;
	DashDecelerationTime = Row->DashDecelerationTime;
	// FPlayerMovementRow::DashCooldown is legacy gauge data. Dash recovery is now
	// fully owned by the character's UStaminaComponent DataTable settings.
	RunSpeed = Row->RunSpeed;
	CrouchSpeed = Row->CrouchSpeed;
	ReloadSlowdownBlendTime = Row->ReloadSlowdownBlendTime;
	ReloadRecoveryBlendTime = Row->ReloadRecoveryBlendTime;
	FiringSlowdownBlendTime = Row->FiringSlowdownBlendTime;
	FiringRecoveryBlendTime = Row->FiringRecoveryBlendTime;
	PrimaryJumpHeight = Row->PrimaryJumpHeight;
	ExtraJumpHeight = Row->ExtraJumpHeight;
	WallJumpHeight = Row->WallJumpHeight;
	JumpHorizontalBoost = Row->JumpHorizontalBoost;
	JumpBoostInputWindow = Row->JumpBoostInputWindow;
	MaxJumpHoldTime = Row->MaxJumpHoldTime;
	Acceleration = Row->Acceleration;
	Deceleration = Row->Deceleration;
	AirDirectionInterpSpeed = Row->AirDirectionInterpSpeed;
	AirAcceleration = Row->AirAcceleration;
	AirDeceleration = Row->AirDeceleration;
	MaxFallVerticalSpeed = Row->MaxFallVerticalSpeed;
	MaxWalkableFloorAngle = Row->MaxWalkableFloorAngle;
	MaxStepHeight = Row->MaxStepHeight;
	WallRunMaxDuration = Row->WallRunMaxDuration;
	WallRunAcceleration = Row->WallRunAcceleration;
	WallRunDeceleration = Row->WallRunDeceleration;
	WallRunMaxSpeed = Row->WallRunMaxSpeed;
	WallRunBackwardMaxSpeed = Row->WallRunBackwardMaxSpeed;
	WallRunJumpAirSpeed2D = Row->WallRunJumpAirSpeed2D;
	WallRunJumpNormalForce = Row->WallRunJumpNormalForce;
	WallRunCameraTiltAngle = Row->WallRunCameraTiltAngle;
	PreWallRunDetectionRange = Row->PreWallRunDetectionRange;
	WallRunCameraTiltInterpSpeed = Row->WallRunCameraTiltInterpSpeed;
	WallRunTiltRecoverCurve = Row->WallRunTiltRecoverCurve;
	SlideInitialWindow = Row->SlideInitialWindow;
	SlideMaxDuration = Row->SlideMaxDuration;
	SlideAdditionalSpeed = Row->SlideAdditionalSpeed;
	GroundPointDetectionLength = Row->GroundPointDetectionLength;
	CoyoteTime = Row->CoyoteTime;
	DamageSlowDebuffMultiplier = Row->DamageSlowDebuffMultiplier;
	DamageSlowDebuffDuration = Row->DamageSlowDebuffDuration;
	DownedDuration = Row->DownedDuration;
	DownedInvincibleDuration = Row->DownedInvincibleDuration;
	MaxDecompressionSpeed = FMath::Max(0.f, Row->MaxDecompressionSpeed);
	DecompressionDamping = FMath::Max(0.1f, Row->DecompressionDamping);
	CounterInputPullScale = FMath::Clamp(Row->CounterInputPullScale, 0.f, 1.f);


	LeanSettings = Row->Lean;
	ProneSettings = Row->Prone;
	LadderSettings = Row->Ladder;
	if (Row->bUseGroupedSettings)
	{
		WalkSpeed = Row->Ground.WalkSpeed;
		RunSpeed = Row->Ground.RunSpeed;
		CrouchSpeed = Row->Ground.CrouchSpeed;
		Acceleration = Row->Ground.Acceleration;
		Deceleration = Row->Ground.Deceleration;
		MaxWalkableFloorAngle = Row->Ground.MaxWalkableFloorAngle;
		MaxStepHeight = Row->Ground.MaxStepHeight;
		GroundPointDetectionLength = Row->Ground.GroundPointDetectionLength;
		GroundContactTolerance = Row->Ground.GroundContactTolerance;
		GroundSnapDistance = Row->Ground.GroundSnapDistance;
		CrouchCapsuleHalfHeight = Row->Ground.CrouchCapsuleHalfHeight;
		GravityScale = Row->Air.GravityScale;
		AirDirectionInterpSpeed = Row->Air.AirDirectionInterpSpeed;
		AirAcceleration = Row->Air.AirAcceleration;
		AirDeceleration = Row->Air.AirDeceleration;
		MaxFallVerticalSpeed = Row->Air.MaxFallVerticalSpeed;
		bAirBrakeWithoutInput = Row->Air.bAirBrakeWithoutInput;
		PrimaryJumpHeight = Row->Jump.PrimaryJumpHeight;
		ExtraJumpHeight = Row->Jump.ExtraJumpHeight;
		WallJumpHeight = Row->Jump.WallJumpHeight;
		JumpHorizontalBoost = Row->Jump.JumpHorizontalBoost;
		JumpBoostInputWindow = Row->Jump.JumpBoostInputWindow;
		MaxJumpHoldTime = Row->Jump.MaxJumpHoldTime;
		CoyoteTime = Row->Jump.CoyoteTime;
		JumpBuffer = Row->Jump.JumpBuffer;
		JumpBoostReferenceTime = Row->Jump.JumpBoostReferenceTime;
		DashStartSpeed = Row->Dash.DashStartSpeed;
		DashEndSpeed = Row->Dash.DashEndSpeed;
		DashDecelerationTime = Row->Dash.DashDecelerationTime;
		SlideInitialWindow = Row->Slide.SlideInitialWindow;
		SlideMaxDuration = Row->Slide.SlideMaxDuration;
		SlideAdditionalSpeed = Row->Slide.SlideAdditionalSpeed;
		bAllowSustainedDownhillSlide = Row->Slide.bAllowSustainedDownhillSlide;
		SlideDownhillMinAngle = Row->Slide.SlideDownhillMinAngle;
		SlideBoostResetDelay = Row->Slide.SlideBoostResetDelay;
		WallRunMaxDuration = Row->WallRun.WallRunMaxDuration;
		WallRunAcceleration = Row->WallRun.WallRunAcceleration;
		WallRunDeceleration = Row->WallRun.WallRunDeceleration;
		WallRunMaxSpeed = Row->WallRun.WallRunMaxSpeed;
		WallRunBackwardMaxSpeed = Row->WallRun.WallRunBackwardMaxSpeed;
		WallRunJumpAirSpeed2D = Row->WallRun.WallRunJumpAirSpeed2D;
		WallRunJumpNormalForce = Row->WallRun.WallRunJumpNormalForce;
		WallRunCameraTiltAngle = Row->WallRun.WallRunCameraTiltAngle;
		PreWallRunDetectionRange = Row->WallRun.PreWallRunDetectionRange;
		WallRunCameraTiltInterpSpeed = Row->WallRun.WallRunCameraTiltInterpSpeed;
		WallRunTiltRecoverCurve = Row->WallRun.WallRunTiltRecoverCurve;
		WallJumpBuffer = Row->WallRun.WallJumpBuffer;
		WallRunMinEntrySpeed = Row->WallRun.WallRunMinEntrySpeed;
		WallRunExitSpeed = Row->WallRun.WallRunExitSpeed;
		WallRunMaxNormalZ = Row->WallRun.WallRunMaxNormalZ;
		WallRunContactGap = Row->WallRun.WallRunContactGap;
		WallCooldown = Row->WallRun.WallCooldown;
		MantleMinHeight = Row->Mantle.MantleMinHeight;
		MantleMaxHeight = Row->Mantle.MantleMaxHeight;
		MantleMoveSpeed = Row->Mantle.MantleMoveSpeed;
		MantleTimeout = Row->Mantle.MantleTimeout;
		DamageSlowDebuffMultiplier = Row->Damage.DamageSlowDebuffMultiplier;
		DamageSlowDebuffDuration = Row->Damage.DamageSlowDebuffDuration;
		DownedDuration = Row->Damage.DownedDuration;
		DownedInvincibleDuration = Row->Damage.DownedInvincibleDuration;
		DefaultChargeKnockbackSpeed = Row->Damage.DefaultChargeKnockbackSpeed;
		MaxDamageKnockbackSpeed = Row->Damage.MaxDamageKnockbackSpeed;
		ReloadSlowdownBlendTime = Row->Weapon.ReloadSlowdownBlendTime;
		ReloadRecoveryBlendTime = Row->Weapon.ReloadRecoveryBlendTime;
		FiringSlowdownBlendTime = Row->Weapon.FiringSlowdownBlendTime;
		FiringRecoveryBlendTime = Row->Weapon.FiringRecoveryBlendTime;
		MaxDecompressionSpeed = Row->External.MaxDecompressionSpeed;
		DecompressionDamping = Row->External.DecompressionDamping;
		CounterInputPullScale = Row->External.CounterInputPullScale;
		GroundImpulseDamping = Row->External.GroundImpulseDamping;
		ExternalAccelerationDamping = Row->External.ExternalAccelerationDamping;
		MaxExternalAccelerationSpeed = Row->External.MaxExternalAccelerationSpeed;
		bEnableMovementSubstepping = Row->Simulation.bEnableMovementSubstepping;
		MaxSimulationStep = Row->Simulation.MaxSimulationStep;
		MaxSimulationIterations = Row->Simulation.MaxSimulationIterations;
	}
}

void UPlayerMovementComponent::ValidateMovementData()
{
	// Keep valid Blueprint/DataTable tuning; replace only invalid values.
	auto Validate = [](float& Value, float Fallback, float Min, float Max)
		{
			if (!FMath::IsFinite(Value) || Value < Min || Value > Max)
			{
				Value = Fallback;
			}
		};
	Validate(GravityScale, 1500.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(DashDecelerationTime, 0.4f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(WallRunMaxDuration, 2.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(SlideMaxDuration, 1.f, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(WalkSpeed, 600.f, 0.f, TNumericLimits<float>::Max());
	Validate(RunSpeed, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(CrouchSpeed, 400.f, 0.f, TNumericLimits<float>::Max());
	Validate(DashStartSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(DashEndSpeed, 1500.f, 0.f, TNumericLimits<float>::Max());
	Validate(PrimaryJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(ExtraJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallJumpHeight, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpHorizontalBoost, 20000.f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpBoostInputWindow, 0.1f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxJumpHoldTime, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(Acceleration, 8000.f, 0.f, TNumericLimits<float>::Max());
	Validate(Deceleration, 8000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirAcceleration, 5000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirDeceleration, 2000.f, 0.f, TNumericLimits<float>::Max());
	Validate(AirDirectionInterpSpeed, 10.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxFallVerticalSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxStepHeight, 30.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundContactTolerance, 2.5f, 0.1f, 20.f);
	Validate(GroundSnapDistance, 8.f, GroundContactTolerance, 100.f);
	GroundSnapDistance = FMath::Max(GroundSnapDistance, GroundContactTolerance);
	Validate(MantleMinHeight, 25.f, 0.f, 1000.f);
	Validate(MantleMaxHeight, 200.f, MantleMinHeight, 1000.f);
	MantleMaxHeight = FMath::Max(MantleMaxHeight, MantleMinHeight);
	Validate(MantleMoveSpeed, 800.f, 1.f, 10000.f);
	Validate(MantleTimeout, 1.f, 0.1f, 30.f);
	Validate(WallRunAcceleration, 4000.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunDeceleration, 2000.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunMaxSpeed, 1200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunBackwardMaxSpeed, 100.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunJumpAirSpeed2D, 1400.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunJumpNormalForce, 1800.f, 0.f, TNumericLimits<float>::Max());
	Validate(PreWallRunDetectionRange, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunCameraTiltInterpSpeed, 5.f, 0.f, TNumericLimits<float>::Max());
	Validate(SlideInitialWindow, 0.65f, 0.f, TNumericLimits<float>::Max());
	Validate(SlideAdditionalSpeed, 700.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundPointDetectionLength, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(CoyoteTime, 0.2f, 0.f, TNumericLimits<float>::Max());
	Validate(JumpBuffer, 0.1f, 0.f, 2.f);
	Validate(JumpBoostReferenceTime, 1.f / 60.f, 0.f, 1.f);
	Validate(WallJumpBuffer, 0.5f, 0.f, 10.f);
	Validate(WallRunMinEntrySpeed, 200.f, 0.f, TNumericLimits<float>::Max());
	Validate(WallRunExitSpeed, 10.f, 0.f, TNumericLimits<float>::Max());
	WallRunExitSpeed = FMath::Min(WallRunExitSpeed, WallRunMinEntrySpeed);
	Validate(WallRunMaxNormalZ, 0.35f, 0.f, 0.9f);
	Validate(WallRunContactGap, 20.f, 0.f, 200.f);
	Validate(SlideDownhillMinAngle, 3.f, 0.f, 89.f);
	Validate(DefaultChargeKnockbackSpeed, 600.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxDamageKnockbackSpeed, 3000.f, 0.f, TNumericLimits<float>::Max());
	Validate(GroundImpulseDamping, 8.f, 0.1f, TNumericLimits<float>::Max());
	Validate(ExternalAccelerationDamping, 4.f, 0.1f, TNumericLimits<float>::Max());
	Validate(MaxExternalAccelerationSpeed, 1000.f, 0.f, TNumericLimits<float>::Max());
	Validate(DamageSlowDebuffDuration, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(DownedDuration, 2.f, 0.f, TNumericLimits<float>::Max());
	Validate(DownedInvincibleDuration, 1.f, 0.f, TNumericLimits<float>::Max());
	Validate(ReloadSlowdownBlendTime, 0.20f, 0.f, TNumericLimits<float>::Max());
	Validate(ReloadRecoveryBlendTime, 0.30f, 0.f, TNumericLimits<float>::Max());
	Validate(FiringSlowdownBlendTime, 0.12f, 0.f, TNumericLimits<float>::Max());
	Validate(FiringRecoveryBlendTime, 0.20f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxDecompressionSpeed, 500.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxWalkableFloorAngle, 50.f, 0.f, 89.9f);
	Validate(DamageSlowDebuffMultiplier, 0.3f, 0.f, 1.f);
	Validate(CounterInputPullScale, 0.65f, 0.f, 1.f);
	Validate(DecompressionDamping, 4.f, 0.1f, TNumericLimits<float>::Max());
	Validate(WallRunCameraTiltAngle, 15.f, 0.f, TNumericLimits<float>::Max());
	LeanSettings.Validate();
	ProneSettings.Validate();
	LadderSettings.Validate();
	const UCapsuleComponent* Capsule = IsValid(CharacterPlayer) ? CharacterPlayer->GetCapsuleComponent() : nullptr;
	const float FallbackRadius = IsValid(Capsule) ? Capsule->GetUnscaledCapsuleRadius() : 40.f;
	const float FallbackHalfHeight = IsValid(Capsule) ? Capsule->GetUnscaledCapsuleHalfHeight() : 90.f;
	Validate(DefaultCapsuleRadius, FallbackRadius, KINDA_SMALL_NUMBER, TNumericLimits<float>::Max());
	Validate(DefaultCapsuleHalfHeight, FallbackHalfHeight, DefaultCapsuleRadius, TNumericLimits<float>::Max());
	DefaultCapsuleHalfHeight = FMath::Max(DefaultCapsuleHalfHeight, DefaultCapsuleRadius);
	Validate(CrouchCapsuleHalfHeight, FMath::Clamp(40.f, DefaultCapsuleRadius, DefaultCapsuleHalfHeight),
		DefaultCapsuleRadius, DefaultCapsuleHalfHeight);
	Validate(SlideBoostResetDelay, 0.35f, 0.f, TNumericLimits<float>::Max());
	Validate(WallCooldown, 2.f, 0.f, TNumericLimits<float>::Max());
	Validate(MaxSimulationStep, 1.f / 60.f, 0.001f, 0.1f);
	MaxSimulationIterations = FMath::Clamp(MaxSimulationIterations, 1, 32);
}

void UPlayerMovementComponent::UpdateDependentMovementData()
{
	MinWalkableFloorZ = FMath::Cos(FMath::DegreesToRadians(MaxWalkableFloorAngle));

	PrimaryJumpZVelocity = FMath::Sqrt(2 * GravityScale * PrimaryJumpHeight);
	ExtraJumpZVel = FMath::Sqrt(2 * GravityScale * ExtraJumpHeight);
	//DoubleJumpZVelocity = FMath::Sqrt(2 * GravityScale * DoubleJumpHeight);
	WallJumpZVelocity = FMath::Sqrt(2 * GravityScale * WallJumpHeight);
}

float UPlayerMovementComponent::FMovementSpeedBlend::Update(float Target, float SlowdownTime, float RecoveryTime, float DeltaTime)
{
	if (Target != TargetValue)
	{
		Start = Value;
		TargetValue = Target;
		Elapsed = 0.f;
	}
	if (Value == Target) return Value;

	const float BlendTime = Target < Start ? SlowdownTime : RecoveryTime;
	Elapsed += DeltaTime;
	const float Alpha = FMath::IsFinite(BlendTime) && BlendTime > 0.f
		? FMath::Clamp(Elapsed / BlendTime, 0.f, 1.f) : 1.f;
	Value = Alpha >= 1.f ? Target
		: FMath::Lerp(Start, Target, FMath::SmoothStep(0.f, 1.f, Alpha));
	return Value;
}

void UPlayerMovementComponent::UpdateWeaponMovementSpeedMultiplier(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_UpdateWeaponMovementSpeedMultiplier);
	const UInventorySystemComponent* Inventory = IsValid(CharacterPlayer) && !CharacterPlayer->IsDead()
		? CharacterPlayer->GetInventorySystemComponent() : nullptr;
	const auto SafeMultiplier = [](float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.05f, 1.f) : 1.f; };
	const float ReloadTarget = SafeMultiplier(IsValid(Inventory) ? Inventory->GetReloadMovementSpeedMultiplier() : 1.f);
	const float FiringTarget = SafeMultiplier(IsValid(Inventory) ? Inventory->GetFiringMovementSpeedMultiplier() : 1.f);
	const float ReloadMultiplier = ReloadSpeedBlend.Update(ReloadTarget, ReloadSlowdownBlendTime, ReloadRecoveryBlendTime, DeltaTime);
	const float FiringMultiplier = FiringSpeedBlend.Update(FiringTarget, FiringSlowdownBlendTime, FiringRecoveryBlendTime, DeltaTime);
	// Use the stronger slowdown when firing and reload transitions overlap.
	WeaponMovementSpeedMultiplier = FMath::Min(ReloadMultiplier, FiringMultiplier);
}

float UPlayerMovementComponent::GetVoluntarySpeedMultiplier() const
{
	// Strongest weapon effect, multiplied by independent injury and cold penalties.
	const bool bSlow = GetWorld() && GetMovementTime() < DamageRuntime.DamageSlowUntil;
	const bool bGasSlow = GetWorld() && GetMovementTime() < DamageRuntime.GasSlowUntil;
	const float HitMultiplier = FMath::Min(bSlow ? DamageSlowDebuffMultiplier : 1.f, bGasSlow ? DamageRuntime.GasSlowMultiplier : 1.f);
	return WeaponMovementSpeedMultiplier * ThermalSpeedMultiplier * HitMultiplier;
}
