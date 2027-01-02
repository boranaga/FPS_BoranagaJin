#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Characters/StaminaComponent.h"
#include "Objects/Atmosphere/DecompressionSubsystem.h"

void UPlayerMovementComponent::NotifyDamageData(const FDamageParams& DamageInfo)
{
	// CharacterPlayer supplies actual applied HP loss, after mitigation and critical damage.
	if (ResetRuntime.bDeadRequested || ActionState == EPlayerActionState::Dead ||
		!IsValid(CharacterPlayer) || CharacterPlayer->IsDead() || !GetWorld() ||
		!FMath::IsFinite(DamageInfo.DamageAmount) || DamageInfo.DamageAmount <= 0.f) return;
	const bool bEnvironmental = IsEnvironmentalDamage(DamageInfo.DamageType);
	if (bEnvironmental && (!FMath::IsFinite(DamageInfo.ImpulseMagnitude) || DamageInfo.ImpulseMagnitude <= 0.f)) return;
	ReceivedDamageType = DamageInfo.DamageType;
	const bool bCharge = DamageInfo.DamageType == EGameDamageType::Charge;
	const double Now = GetWorld()->GetTimeSeconds();
	if (bCharge && ActionState != EPlayerActionState::Downed && !DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = true;
		DamageRuntime.InvincibleUntil = Now + DownedInvincibleDuration;

	}
	else if (!bCharge && !bEnvironmental && !DamageInfo.bBlocked)
	{
		DamageRuntime.DamageSlowUntil = Now + DamageSlowDebuffDuration;

	}

	// HitDirection is the travel direction; ImpulseDirection is explicit only when
	// an impulse magnitude is supplied (projectiles otherwise store surface normal).
	const bool bExplicitImpulse = FMath::IsFinite(DamageInfo.ImpulseMagnitude) && DamageInfo.ImpulseMagnitude > 0.f;
	FVector Direction = bExplicitImpulse ? DamageInfo.ImpulseDirection : DamageInfo.HitDirection;
	if (Direction.ContainsNaN() || Direction.IsNearlyZero()) Direction = DamageInfo.HitDirection;
	if (Direction.ContainsNaN() || Direction.IsNearlyZero())
	{
		if (IsValid(DamageInfo.DamageCauser)) Direction = CharacterPlayer->GetActorLocation() - DamageInfo.DamageCauser->GetActorLocation();
	}
	Direction = Direction.ContainsNaN() ? FVector::ZeroVector : Direction.GetSafeNormal();
	const float RequestedSpeed = bExplicitImpulse ? DamageInfo.ImpulseMagnitude : (bCharge ? DefaultChargeKnockbackSpeed : 0.f);
	ReceivedDamageDirection = Direction;
	ReceivedDamageForce = FMath::Clamp(RequestedSpeed, 0.f, FMath::Max(0.f, MaxDamageKnockbackSpeed));
	if (ReceivedDamageForce > 0.f && !Direction.IsNearlyZero()) QueueMovementImpulse(Direction * ReceivedDamageForce);
}

void UPlayerMovementComponent::NotifyGasJet(const FVector& Push, float SpeedMultiplier, float SlowDuration)
{
	if (!GetWorld()) return;
	if (SlowDuration > 0.f)
	{
		DamageRuntime.GasSlowUntil = GetWorld()->GetTimeSeconds() + SlowDuration;
		DamageRuntime.GasSlowMultiplier = FMath::Clamp(SpeedMultiplier, 0.05f, 1.f);
	}
	QueueMovementImpulse(Push.GetClampedToMaxSize(FMath::Max(0.f, MaxDamageKnockbackSpeed)));
}

void UPlayerMovementComponent::NotifyGravityLaunchForce(const FVector& Direction, float ForceAmount)
{
	// Preserve the legacy direction * amount convention.
	if (!Direction.ContainsNaN() && FMath::IsFinite(ForceAmount)) QueueLaunchVelocity(Direction * ForceAmount, true, true);
}

void UPlayerMovementComponent::NotifyJumpPadLaunchForce(float ForceAmount)
{
	if (FMath::IsFinite(ForceAmount)) QueueLaunchVelocity(FVector(0.0, 0.0, ForceAmount), false, true);
}

void UPlayerMovementComponent::UpdateDecompressionVelocity(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_UpdateDecompressionVelocity);
	if (!IsValid(CharacterPlayer) || CharacterPlayer->IsDead() || !PawnOwner->HasAuthority() ||
		!GetWorld() || DeltaTime <= 0.f)
	{
		ResetDecompressionVelocity();
		return;
	}
	FVector Pull = FVector::ZeroVector;
	if (const UDecompressionSubsystem* System = GetWorld()->GetSubsystem<UDecompressionSubsystem>())
		Pull = System->GetPullAcceleration(UpdatedComponent->GetComponentLocation(), PawnOwner);

	if (Pull.ContainsNaN()) Pull = FVector::ZeroVector;
	const FVector InputDirection = Input.WorldInputDir.GetSafeNormal2D();
	const FVector PullDirection = Pull.GetSafeNormal2D();
	const double Opposition = FMath::Clamp(-FVector::DotProduct(InputDirection, PullDirection), 0.0, 1.0);
	Pull *= FMath::Lerp(1.0, static_cast<double>(FMath::Clamp(CounterInputPullScale, 0.f, 1.f)), Opposition);

	DecompressionVelocity = IntegrateDampedVelocity(DecompressionVelocity, Pull, DecompressionDamping, MaxDecompressionSpeed, DeltaTime);
	if (DecompressionVelocity.IsNearlyZero(0.5) && Pull.IsNearlyZero(0.5)) ResetDecompressionVelocity();
}

bool UPlayerMovementComponent::IsEnvironmentalDamage(EGameDamageType Type)
{
	return Type == EGameDamageType::Gas || Type == EGameDamageType::Suffocation ||
		Type == EGameDamageType::Fire || Type == EGameDamageType::Poison ||
		Type == EGameDamageType::Cold || Type == EGameDamageType::Heat;
}

bool UPlayerMovementComponent::GetIsInvincible() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < DamageRuntime.InvincibleUntil;
}

bool UPlayerMovementComponent::CanReceiveDamage(const FDamageParams& DamageInfo) const
{
	// Downed grace protects combat hits, not environmental hazards or force-damage requests.
	return DamageInfo.bCanForceDamage || IsEnvironmentalDamage(DamageInfo.DamageType) || !GetIsInvincible();
}

bool UPlayerMovementComponent::CanQueueExternalMovement() const
{
	return !IsScriptedMovementActive() && !ResetRuntime.bRuntimeResetRequested && !ResetRuntime.bDeadRequested && ActionState != EPlayerActionState::Dead &&
		IsValid(CharacterPlayer) && !CharacterPlayer->IsDead();
}

bool UPlayerMovementComponent::QueueMovementImpulse(FVector DeltaVelocity)
{
	if (!CanQueueExternalMovement() || DeltaVelocity.ContainsNaN() || DeltaVelocity.IsNearlyZero()) return false;
	const FVector Combined = ExternalRuntime.PendingMovementImpulse + DeltaVelocity;
	if (Combined.ContainsNaN()) return false;
	ExternalRuntime.PendingMovementImpulse = Combined;
	return true;
}

bool UPlayerMovementComponent::QueueLaunchVelocity(FVector LaunchVelocity, bool bOverrideXY, bool bOverrideZ)
{
	if (!CanQueueExternalMovement() || DamageRuntime.bDownedDamage || ActionState == EPlayerActionState::Downed ||
		LaunchVelocity.ContainsNaN() || (!bOverrideXY && !bOverrideZ)) return false;
	if (bOverrideXY) { ExternalRuntime.PendingLaunchVelocity.X = LaunchVelocity.X; ExternalRuntime.PendingLaunchVelocity.Y = LaunchVelocity.Y; ExternalRuntime.bPendingLaunchXY = true; }
	if (bOverrideZ) { ExternalRuntime.PendingLaunchVelocity.Z = LaunchVelocity.Z; ExternalRuntime.bPendingLaunchZ = true; }
	return true;
}

bool UPlayerMovementComponent::BeginScriptedMovement(AActor* Driver)
{
	if (!IsValid(Driver) || IsScriptedMovementActive() || bInsideSimulation || ResetRuntime.bRuntimeResetRequested ||
		IsIncapacitated() || !IsValid(UpdatedComponent) ||
		CurrentMovementState != EMovementState::EMS_Move || !IsGrounded()) return false;
	ClearScriptedMovementState();
	ScriptedRuntime.Driver = Driver;
	ScriptedRuntime.LastLocation = UpdatedComponent->GetComponentLocation();
	return true;
}

void UPlayerMovementComponent::EndScriptedMovement(const AActor* Driver)
{
	if (!IsScriptedMovementDriver(Driver)) return;
	ScriptedRuntime = {};
	ClearScriptedMovementState();
}

void UPlayerMovementComponent::ClearScriptedMovementState()
{
	Velocity = FVector::ZeroVector;
	ResetDecompressionVelocity();
	// Keep persistent acceleration sources: their owners will not register them again.
	TMap<FName, FVector> Sources = MoveTemp(ExternalRuntime.ExternalAccelerationSources);
	ExternalRuntime = {};
	ExternalRuntime.ExternalAccelerationSources = MoveTemp(Sources);
	SetIsDashing(false);
	bIsRunning = false;
	ClearMovementInput();
	ResetLeanInput();
	ClearJumpBuffer();
	// Jump and dash presses made meanwhile must not fire afterwards. Held keys, including crouch, stay held.
	InputRuntime.bJumpPressPending = InputRuntime.bShiftPressPending = false;
	Input.bJumpPressed = bJumpPressed;
	Input.bShiftPressed = bShiftPressed;
	ResetMovementObservation();
}

void UPlayerMovementComponent::TickScriptedMovement(float DeltaTime)
{
	ConsumeInputVector();
	// The driver owns the location; only publish the observed velocity for footsteps and camera bob.
	const FVector Location = UpdatedComponent->GetComponentLocation();
	ActualVelocity = (Location - ScriptedRuntime.LastLocation) / DeltaTime;
	ScriptedRuntime.LastLocation = Location;
	UpdatedComponent->ComponentVelocity = ActualVelocity;
	RefreshGroundInfo(true);
	if (IsValid(StaminaComponent)) StaminaComponent->SetMovementActivity(false, false);
}

void UPlayerMovementComponent::ClearExternalMovementRequests()
{
	ExternalRuntime.PendingLaunchVelocity = ExternalRuntime.PendingMovementImpulse = ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
	ExternalRuntime.ExternalAccelerationSources.Reset();
	ExternalRuntime.ExternalAccelerationVelocity = FVector::ZeroVector;
	ExternalRuntime.bPendingLaunchXY = ExternalRuntime.bPendingLaunchZ = false;
}

void UPlayerMovementComponent::ConsumePendingImpulse()
{
	const FVector Delta = ExternalRuntime.PendingMovementImpulse;
	ExternalRuntime.PendingMovementImpulse = FVector::ZeroVector;
	if (Delta.IsNearlyZero() || ActionState == EPlayerActionState::Dead) return;
	// A climber holds on against a weak push.
	if (CurrentMovementState == EMovementState::EMS_Ladder)
	{
		if (Delta.SizeSquared() >= FMath::Square(static_cast<double>(LadderSettings.FallImpulse))) LeaveLadder(Delta);
		return;
	}
	SetIsDashing(false);
	const bool bGroundedMotion = (CurrentMovementState == EMovementState::EMS_Move || CurrentMovementState == EMovementState::EMS_Slide) && IsGrounded();
	// A horizontal kick on ground must not be discarded by next frame's wish-speed cap.
	if (bGroundedMotion && Delta.Z <= 0.0)
	{
		const FVector Combined = ExternalRuntime.GroundImpulseVelocity + FVector(Delta.X, Delta.Y, 0.0);
		if (!Combined.ContainsNaN()) ExternalRuntime.GroundImpulseVelocity = Combined;
		return;
	}
	const FVector Combined = Velocity + Delta + ExternalRuntime.GroundImpulseVelocity;
	if (Combined.ContainsNaN()) return;
	ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
	Velocity = Combined;
	if (ActionState != EPlayerActionState::Downed &&
		(CurrentMovementState == EMovementState::EMS_Mantle || CurrentMovementState == EMovementState::EMS_WallRun || Delta.Z > 0.0))
	{
		bCoyoteTimeActivated = false;
		JumpRuntime.bCanExtendJump = false;
		ClearJumpBuffer();
		SetMovementState(EMovementState::EMS_Airborne);
	}
	if (CurrentMovementState == EMovementState::EMS_Airborne)
		JumpRuntime.AirborneCarrySpeed = FMath::Max(JumpRuntime.AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
}

bool UPlayerMovementComponent::ConsumePendingLaunch()
{
	if (!HasPendingLaunch() || DamageRuntime.bDownedDamage || ActionState == EPlayerActionState::Downed ||
		ActionState == EPlayerActionState::Dead) return false;
	if (ExternalRuntime.bPendingLaunchXY) { Velocity.X = ExternalRuntime.PendingLaunchVelocity.X; Velocity.Y = ExternalRuntime.PendingLaunchVelocity.Y; ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector; }
	else { Velocity += ExternalRuntime.GroundImpulseVelocity; ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector; }
	if (ExternalRuntime.bPendingLaunchZ) Velocity.Z = ExternalRuntime.PendingLaunchVelocity.Z;
	ExternalRuntime.bPendingLaunchXY = ExternalRuntime.bPendingLaunchZ = false;
	ExternalRuntime.PendingLaunchVelocity = FVector::ZeroVector;
	bCoyoteTimeActivated = false;
	JumpRuntime.bCanExtendJump = false;
	JumpRuntime.JumpBoostWindowRemaining = 0.f;
	CurrentJumpCount = MaxJumpCount;
	ClearJumpBuffer();
	SetIsDashing(false);
	SetMovementState(EMovementState::EMS_Airborne);
	JumpRuntime.AirborneCarrySpeed = static_cast<float>(Velocity.Size2D());
	return true;
}

FVector UPlayerMovementComponent::AdvanceGroundImpulse(float DeltaTime)
{
	if (ExternalRuntime.GroundImpulseVelocity.IsNearlyZero(0.01)) { ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector; return FVector::ZeroVector; }
	if (CurrentMovementState == EMovementState::EMS_Airborne || ActionState == EPlayerActionState::Downed)
	{
		SetIsDashing(false);
		Velocity += ExternalRuntime.GroundImpulseVelocity;
		ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
		if (CurrentMovementState == EMovementState::EMS_Airborne)
			JumpRuntime.AirborneCarrySpeed = FMath::Max(JumpRuntime.AirborneCarrySpeed, static_cast<float>(Velocity.Size2D()));
		return FVector::ZeroVector;
	}
	if (ActionState == EPlayerActionState::Dead || CurrentMovementState == EMovementState::EMS_Mantle || CurrentMovementState == EMovementState::EMS_WallRun ||
		CurrentMovementState == EMovementState::EMS_Ladder)
	{
		ExternalRuntime.GroundImpulseVelocity = FVector::ZeroVector;
		return FVector::ZeroVector;
	}
	const double K = FMath::Max(0.1, static_cast<double>(GroundImpulseDamping));
	const double Decay = FMath::Exp(-K * DeltaTime);
	const FVector Distance = ExternalRuntime.GroundImpulseVelocity * ((1.0 - Decay) / K);
	ExternalRuntime.GroundImpulseVelocity *= Decay;
	return Distance - ExternalRuntime.GroundImpulseVelocity * DeltaTime;
}

bool UPlayerMovementComponent::SetExternalAcceleration(FName Source, FVector WorldAcceleration)
{
	if (Source.IsNone() || WorldAcceleration.ContainsNaN() || !CanQueueExternalMovement()) return false;
	if (WorldAcceleration.IsNearlyZero()) ExternalRuntime.ExternalAccelerationSources.Remove(Source);
	else ExternalRuntime.ExternalAccelerationSources.Add(Source, WorldAcceleration);
	return true;
}

void UPlayerMovementComponent::ClearExternalAcceleration(FName Source)
{
	ExternalRuntime.ExternalAccelerationSources.Remove(Source);
}

FVector UPlayerMovementComponent::IntegrateDampedVelocity(const FVector& InitialVelocity, const FVector& Acceleration,
	float Damping, float MaxSpeed, float DeltaTime)
{
	if (InitialVelocity.ContainsNaN() || Acceleration.ContainsNaN() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f)
		return FVector::ZeroVector;
	const double K = FMath::Max(0.1, static_cast<double>(Damping));
	const double Decay = FMath::Exp(-K * DeltaTime);
	const FVector Result = InitialVelocity * Decay + Acceleration * ((1.0 - Decay) / K);
	return Result.ContainsNaN() ? FVector::ZeroVector : Result.GetClampedToMaxSize(FMath::Max(0.f, MaxSpeed));
}

void UPlayerMovementComponent::UpdateExternalAccelerationVelocity(float DeltaTime)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(PlayerMovement_UpdateExternalAccelerationVelocity);
	if (ActionState == EPlayerActionState::Dead || CharacterPlayer->IsDead())
	{
		ExternalRuntime.ExternalAccelerationSources.Reset();
		ExternalRuntime.ExternalAccelerationVelocity = FVector::ZeroVector;
		return;
	}
	FVector acceleration = FVector::ZeroVector;
	for (const TPair<FName, FVector>& Pair : ExternalRuntime.ExternalAccelerationSources)
	{
		const FVector Sum = acceleration + Pair.Value;
		if (!Sum.ContainsNaN()) acceleration = Sum;
	}
	ExternalRuntime.ExternalAccelerationVelocity = IntegrateDampedVelocity(ExternalRuntime.ExternalAccelerationVelocity, acceleration,
		ExternalAccelerationDamping, MaxExternalAccelerationSpeed, DeltaTime);
	if (acceleration.IsNearlyZero() && ExternalRuntime.ExternalAccelerationVelocity.IsNearlyZero(0.5))
		ExternalRuntime.ExternalAccelerationVelocity = FVector::ZeroVector;
}
