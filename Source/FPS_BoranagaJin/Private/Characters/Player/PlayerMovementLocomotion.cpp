#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Characters/StaminaComponent.h"

void UPlayerMovementComponent::TickMove(float DeltaTime)
{
	if (DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (!IsGrounded())
	{
		BeginGroundFall();
		TryPrimaryJump();
		return;
	}
	if (bProneWanted || bProneTransition)
	{
		// Prone owns the capsule until it is down, or back at the crouch / standing height. No slide from it.
		bIsRunning = false;
		TickProneCapsule(DeltaTime);
	}
	else if (Input.bCrouchHeld)
	{
		bIsCrouching = true;
		bIsRunning = false;
		if (!bIsDashing && Velocity.Size() >= RunSpeed - 50.f && Velocity.Size() > CrouchSpeed &&
			GroundHit.ImpactNormal.Z >= MinWalkableFloorZ)
		{
			SlideRuntime.SlideStartDirection = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal();
			Velocity = SlideRuntime.SlideStartDirection * (Velocity.Size() + (bHasRecentlySlid ? 0.f : SlideAdditionalSpeed * GetVoluntarySpeedMultiplier()));
			SetMovementState(EMovementState::EMS_Slide);
			TickSlide(DeltaTime);
			return;
		}
		CrouchCapsule(DeltaTime);
	}
	else UnCrouchCapsule(DeltaTime);
	RefreshGroundInfo();
	if (!IsGrounded()) { BeginGroundFall(); TryPrimaryJump(); return; }
	if (bHasRecentlySlid)
	{
		SlideResetTimer += DeltaTime;
		if (SlideResetTimer >= SlideBoostResetDelay)
		{
			bHasRecentlySlid = false;
			SlideResetTimer = 0.f;
		}
	}
	if (bIsDashing && FVector::DotProduct(Input.WorldInputDir, Velocity.GetSafeNormal2D()) < 0.0)
	{
		SetIsDashing(false);
		Velocity = FVector::ZeroVector;
	}
	if (!bIsDashing)
	{
		const float WishSpeed = GetGroundWishSpeed() * Input.MoveMagnitude;
		if (Input.MoveMagnitude <= KINDA_SMALL_NUMBER)
		{
			const double Speed = FMath::Max(0.0, Velocity.Size() - Deceleration * DeltaTime);
			Velocity = Velocity.GetSafeNormal() * Speed;
		}
		else
		{
			Velocity = (Velocity + Input.WorldInputDir * (Acceleration * Input.MoveMagnitude * DeltaTime))
				.GetClampedToMaxSize(WishSpeed);
		}
		Velocity = FVector::VectorPlaneProject(Velocity, GroundHit.ImpactNormal).GetSafeNormal() * Velocity.Size();
	}
	if (TryPrimaryJump()) return;
	TryStartDash();
}

void UPlayerMovementComponent::TickAirborne(float DeltaTime)
{
	ElapsedTimeFromSurface += DeltaTime;
	if (DamageRuntime.bDownedDamage)
	{
		DamageRuntime.bDownedDamage = false;
		SetMovementState(EMovementState::EMS_Downed);
		return;
	}
	if (bProneWanted || bProneTransition) TickProneCapsule(DeltaTime);
	else if (Input.bCrouchHeld) CrouchCapsule(DeltaTime);
	else UnCrouchCapsule(DeltaTime);
	if (bCoyoteTimeActivated && GetMovementTime() - JumpRuntime.AirborneStartTime > CoyoteTime)
	{
		bCoyoteTimeActivated = false;
		CurrentJumpCount = MaxJumpCount;
	}
	// A real coyote jump takes precedence over wall/mantle acquisition.
	if (TryPrimaryJump()) return;
	if (IsGrounded() && Velocity.Z + GetContinuousExternalVelocity().Z <= 0.0) return;
	FHitResult PreWallRightHit;
	FHitResult PreWallLeftHit;
	FCollisionQueryParams PreWallParams;
	PreWallParams.AddIgnoredActor(CharacterPlayer);
	FVector TraceStart = CharacterPlayer->GetActorLocation();
	FVector TraceRightEnd = TraceStart + CharacterPlayer->GetActorRightVector() * PreWallRunDetectionRange;
	FVector TraceLeftEnd = TraceStart + CharacterPlayer->GetActorRightVector() * (-PreWallRunDetectionRange);
	bool bPreWallRightHit = GetWorld()->SweepSingleByChannel(PreWallRightHit, TraceStart, TraceRightEnd, CharacterPlayer->GetActorQuat(),
		ECC_GameTraceChannel7, FCollisionShape::MakeSphere(40.f), PreWallParams);

	bool bPreWallLeftHit = GetWorld()->SweepSingleByChannel(PreWallLeftHit, TraceStart, TraceLeftEnd, CharacterPlayer->GetActorQuat(),
		ECC_GameTraceChannel7, FCollisionShape::MakeSphere(40.f), PreWallParams);

	if (bPreWallRightHit && IsRunnableWall(PreWallRightHit) && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallRightHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallRightHit.ImpactNormal, FVector::DownVector).GetSafeNormal();
		SetWallCameraTarget(WallRunDirection, EWallRunSide::EWRS_Right);
	}
	else if (bPreWallLeftHit && IsRunnableWall(PreWallLeftHit) && FVector::DotProduct(Velocity.GetSafeNormal2D(), PreWallLeftHit.ImpactNormal) < 0.f)
	{
		bControllerTilting = true;
		FVector WallRunDirection = FVector::CrossProduct(PreWallLeftHit.ImpactNormal, FVector::UpVector).GetSafeNormal();
		SetWallCameraTarget(WallRunDirection, EWallRunSide::EWRS_Left);
	}
	else
	{
		bControllerTilting = false;
	}

	if (GetMovementTime() >= WallRuntime.WallRunReentryTime && CanWallRun())
	{
		WallRuntime.WallRunEnterMode = Velocity.Z >= 0.0 ? EWallRunEnter::EWRE_Upward :
			(Velocity.Z < -800.0 ? EWallRunEnter::EWRE_Downward : EWallRunEnter::EWRE_Neutral);
		SetIsDashing(false);
		SetMovementState(EMovementState::EMS_WallRun);
		TickWallRun(DeltaTime);
		return;
	}
	if (TryStartMantle()) return;
	if (!bIsDashing) UpdateAirControl(DeltaTime);
	ApplyJumpHorizontalBoost();
}

void UPlayerMovementComponent::TickDowned(float DeltaTime)
{
	const float ElapsedTime = GetMovementTime() - DamageRuntime.DownedStartTime;

	if (ElapsedTime >= DownedDuration)
	{
		SetMovementState(IsGrounded() ? EMovementState::EMS_Move : EMovementState::EMS_Airborne);
		return;
	}


	if (!IsGrounded())
	{
		const float MaxHorizontalSpeed = DashEndSpeed;

		if (Velocity.Size2D() > MaxHorizontalSpeed)
		{
			const FVector Horizontal = Velocity.GetSafeNormal2D() * MaxHorizontalSpeed;
			Velocity.X = Horizontal.X;
			Velocity.Y = Horizontal.Y;
		}

		Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, -MaxFallVerticalSpeed);
	}
	else
	{
		Velocity = FMath::VInterpTo(Velocity, FVector::ZeroVector, DeltaTime, 3.f);
	}
}

void UPlayerMovementComponent::TickDead(float DeltaTime)
{
	// Death presentation is owned by UPlayerCameraComponent.
	// Preserve gravity for an airborne death, but never accept locomotion input.
	Velocity.X = 0.f;
	Velocity.Y = 0.f;
	if (!IsGrounded())
	{
		Velocity.Z = FMath::Max(Velocity.Z - GravityScale * DeltaTime, -MaxFallVerticalSpeed);
	}
	else
	{
		Velocity = FVector::ZeroVector;
	}
}

void UPlayerMovementComponent::CrouchCapsule(float DeltaTime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Current = Capsule->GetUnscaledCapsuleHalfHeight();
	const float Target = FMath::Max(Capsule->GetUnscaledCapsuleRadius(), CrouchCapsuleHalfHeight);
	bIsCrouching = true;
	if (Current <= Target + 0.01f) return;
	float Next = FMath::FInterpTo(Current, Target, DeltaTime, 7.f);
	if (FMath::Abs(Next - Target) <= 0.1f) Next = Target;
	ResizeCapsuleSafely(Next);
}

void UPlayerMovementComponent::UnCrouchCapsule(float DeltaTime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Current = Capsule->GetUnscaledCapsuleHalfHeight();
	const float Target = FMath::Max(Capsule->GetUnscaledCapsuleRadius(), DefaultCapsuleHalfHeight);
	if (Current < Target - 0.01f)
	{
		float Next = FMath::FInterpTo(Current, Target, DeltaTime, 7.f);
		if (FMath::Abs(Next - Target) <= 0.1f) Next = Target;
		ResizeCapsuleSafely(Next);
	}
	// Remain crouched while expanding or blocked, not just while Ctrl is held.
	bIsCrouching = Capsule->GetUnscaledCapsuleHalfHeight() < Target - 0.01f;
}

float UPlayerMovementComponent::GetCrouchAlpha() const
{
	const UCapsuleComponent* Capsule = IsValid(CharacterPlayer) ? CharacterPlayer->GetCapsuleComponent() : nullptr;
	if (!IsValid(Capsule)) return bIsCrouching ? 1.f : 0.f;
	const float Crouched = FMath::Max(Capsule->GetUnscaledCapsuleRadius(), CrouchCapsuleHalfHeight);
	const float Range = DefaultCapsuleHalfHeight - Crouched;
	if (Range <= KINDA_SMALL_NUMBER) return bIsCrouching ? 1.f : 0.f;
	return FMath::Clamp((DefaultCapsuleHalfHeight - Capsule->GetUnscaledCapsuleHalfHeight()) / Range, 0.f, 1.f);
}

float UPlayerMovementComponent::GetProneHalfHeight() const
{
	return FMath::Clamp(ProneSettings.ProneCapsuleHalfHeight, 1.f, CrouchCapsuleHalfHeight);
}

float UPlayerMovementComponent::GetProneRadius() const
{
	return FMath::Clamp(ProneSettings.ProneCapsuleRadius, 1.f, FMath::Min(DefaultCapsuleRadius, GetProneHalfHeight()));
}

float UPlayerMovementComponent::GetRadiusForHalfHeight(float HalfHeight) const
{
	// Linear between (prone height, prone radius) and (crouch height, standing radius): the half height never gets
	// below the radius on the way, and from the crouch height up the radius is the standing one again.
	const float Low = GetProneHalfHeight();
	const float High = FMath::Max(CrouchCapsuleHalfHeight, Low);
	if (High - Low <= KINDA_SMALL_NUMBER) return HalfHeight < High ? GetProneRadius() : DefaultCapsuleRadius;
	return FMath::Lerp(GetProneRadius(), DefaultCapsuleRadius, FMath::Clamp((HalfHeight - Low) / (High - Low), 0.f, 1.f));
}

void UPlayerMovementComponent::TickProneCapsule(float DeltaTime)
{
	UCapsuleComponent* Capsule = CharacterPlayer->GetCapsuleComponent();
	const float Current = Capsule->GetUnscaledCapsuleHalfHeight();
	// Getting up ends in the crouch while the crouch input is held (or toggled), else standing.
	const float Target = bProneWanted ? GetProneHalfHeight() : (Input.bCrouchHeld ? CrouchCapsuleHalfHeight : DefaultCapsuleHalfHeight);
	const float Remaining = FMath::Abs(Target - Current);
	if (Remaining > 0.01f && DeltaTime > 0.f)
	{
		const float Speed = Current > Target ? ProneSettings.GoDownSpeed : ProneSettings.GetUpSpeed;
		// Constant speed, slower over the last EaseDistance so the view settles instead of stopping dead.
		const float Ease = ProneSettings.EaseDistance > KINDA_SMALL_NUMBER ? FMath::Clamp(Remaining / ProneSettings.EaseDistance, 0.25f, 1.f) : 1.f;
		float Next = FMath::FInterpConstantTo(Current, Target, DeltaTime, Speed * Ease);
		if (FMath::Abs(Next - Target) <= 0.1f) Next = Target;
		// Blocked above: stay at this height and try again next tick, like the crouch.
		ResizeCapsuleSafely(Next, GetRadiusForHalfHeight(Next));
	}
	const float Now = Capsule->GetUnscaledCapsuleHalfHeight();
	bIsProne = bProneWanted || Now < CrouchCapsuleHalfHeight - 0.01f;
	bIsCrouching = Now < DefaultCapsuleHalfHeight - 0.01f;
	bProneTransition = FMath::Abs(Now - Target) > 0.01f;
}

float UPlayerMovementComponent::GetProneAlpha() const
{
	const UCapsuleComponent* Capsule = IsValid(CharacterPlayer) ? CharacterPlayer->GetCapsuleComponent() : nullptr;
	const float Low = GetProneHalfHeight();
	const float Range = CrouchCapsuleHalfHeight - Low;
	if (!IsValid(Capsule) || Range <= KINDA_SMALL_NUMBER) return bIsProne ? 1.f : 0.f;
	return FMath::Clamp((CrouchCapsuleHalfHeight - Capsule->GetUnscaledCapsuleHalfHeight()) / Range, 0.f, 1.f);
}

float UPlayerMovementComponent::GetGroundWishSpeed() const
{
	if (bIsProne)
	{
		// Lying down or getting up is slow, like a real body.
		const float Scale = bProneTransition ? ProneSettings.TransitionMoveScale : 1.f;
		return ProneSettings.ProneSpeed * Scale * GetVoluntarySpeedMultiplier();
	}
	const float Gait = bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed);
	return Gait * GetVoluntarySpeedMultiplier();
}

float UPlayerMovementComponent::GetAirControlSpeed() const
{
	const float Gait = bIsProne ? ProneSettings.ProneSpeed : (bIsCrouching ? CrouchSpeed : (bIsRunning ? RunSpeed : WalkSpeed));
	const float ControlSpeed = JumpRuntime.bWallJumpAirBoost ? FMath::Max(Gait, WallRunJumpAirSpeed2D) : Gait;
	return ControlSpeed * GetVoluntarySpeedMultiplier();
}

void UPlayerMovementComponent::BeginGroundFall()
{
	if (CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Slide) return;
	if (CurrentMovementState == EMovementState::EMS_Slide)
	{
		JumpRuntime.bShouldKeepSlideSpeed = true;

	}
	// Crawling over an edge gets the player up: the capsule grows back on the way down.
	if (bProneWanted) { bProneWanted = false; bProneTransition = true; }
	// Coyote time is available only after losing actual ground support, not after a jump or wall exit.
	JumpRuntime.AirborneStartTime = GetMovementTime();
	bCoyoteTimeActivated = CoyoteTime > 0.f && CurrentJumpCount == 0;
	JumpRuntime.bCanExtendJump = false;
	JumpRuntime.JumpBoostWindowRemaining = 0.f;
	SetMovementState(EMovementState::EMS_Airborne);
}

bool UPlayerMovementComponent::TryPrimaryJump()
{
	if (!HasBufferedJump() || CurrentJumpCount >= MaxJumpCount || DamageRuntime.bDownedDamage || bIsProne) return false;
	const bool bSlide = CurrentMovementState == EMovementState::EMS_Slide;
	const bool bGround = (CurrentMovementState == EMovementState::EMS_Move || bSlide) && IsGrounded();
	const bool bCoyote = CurrentMovementState == EMovementState::EMS_Airborne && bCoyoteTimeActivated &&
		GetMovementTime() - JumpRuntime.AirborneStartTime <= CoyoteTime;
	if (!bGround && !bCoyote) return false;
	ClearJumpBuffer();
	CurrentJumpCount = MaxJumpCount;
	bCoyoteTimeActivated = false;
	if (bSlide)
	{
		JumpRuntime.bShouldKeepSlideSpeed = true;

	}
	StartJumpHold();
	Velocity.Z = PrimaryJumpZVelocity;
	JumpRuntime.JumpBoostWindowRemaining = JumpBoostInputWindow;
	// Immediate directional jump boost also works if the late-input window is zero.
	if (!Input.WorldInputDir.IsNearlyZero())
	{
		if (!bSlide && !bIsDashing)
		{
			const FVector XY(Velocity.X, Velocity.Y, 0.0);
			const double Cap = FMath::Max(XY.Size(), static_cast<double>(GetGroundWishSpeed()));
			const FVector Boosted = (XY + Input.WorldInputDir * (JumpHorizontalBoost * JumpBoostReferenceTime * Input.MoveMagnitude)).GetClampedToMaxSize(Cap);
			Velocity.X = Boosted.X;
			Velocity.Y = Boosted.Y;
		}
		JumpRuntime.JumpBoostWindowRemaining = 0.f;
	}
	SetMovementState(EMovementState::EMS_Airborne);
	OnPrimaryJumpDelegate.Broadcast();
	return true;
}

void UPlayerMovementComponent::StartJumpHold()
{
	JumpRuntime.CurrJumpHoldTime = 0.f;
	JumpRuntime.bCanExtendJump = Input.bJumpHeld && MaxJumpHoldTime > 0.f;
}

void UPlayerMovementComponent::ApplyJumpHorizontalBoost()
{
	if (JumpRuntime.JumpBoostWindowRemaining <= 0.f || Input.WorldInputDir.IsNearlyZero()) return;
	JumpRuntime.JumpBoostWindowRemaining = 0.f;
	if (bIsDashing || JumpRuntime.bShouldKeepSlideSpeed) return;
	const FVector XY(Velocity.X, Velocity.Y, 0.0);
	const double Cap = FMath::Max(XY.Size(), static_cast<double>(FMath::Max(GetAirControlSpeed(), JumpRuntime.AirborneCarrySpeed)));
	const FVector Boosted = (XY + Input.WorldInputDir * (JumpHorizontalBoost * JumpBoostReferenceTime * Input.MoveMagnitude)).GetClampedToMaxSize(Cap);
	Velocity.X = Boosted.X;
	Velocity.Y = Boosted.Y;
}

void UPlayerMovementComponent::UpdateAirControl(float DeltaTime)
{
	FVector XY(Velocity.X, Velocity.Y, 0.0);
	const double Speed = XY.Size();
	if (Input.MoveMagnitude <= KINDA_SMALL_NUMBER)
	{
		if (bAirBrakeWithoutInput)
			XY = XY.GetSafeNormal() * FMath::Max(0.0, Speed - AirDeceleration * DeltaTime);
	}
	else
	{
		const double BaseCap = GetAirControlSpeed() * Input.MoveMagnitude;
		const double Cap = FMath::Max(BaseCap, static_cast<double>(JumpRuntime.AirborneCarrySpeed));
		const double Dot = FVector::DotProduct(XY.GetSafeNormal(), Input.WorldInputDir);
		const double Rate = Dot < 0.0 ? AirDeceleration : AirAcceleration;
		// Steer high momentum without an instantaneous normalization or direction flip.
		if (Speed > BaseCap && Dot >= 0.0 && AirDirectionInterpSpeed > 0.f)
		{
			const double Alpha = 1.0 - FMath::Exp(-static_cast<double>(AirDirectionInterpSpeed) * DeltaTime);
			const FVector Desired = Input.WorldInputDir * Speed;
			XY = FMath::Lerp(XY, Desired, Alpha);
		}
		XY += Input.WorldInputDir * (Rate * Input.MoveMagnitude * DeltaTime);
		// Never instantly discard inherited excess speed. Input can brake it down.
		XY = XY.GetClampedToMaxSize(FMath::Max(Cap, Speed));
	}
	Velocity.X = XY.X;
	Velocity.Y = XY.Y;
}

double UPlayerMovementComponent::AdvanceAirVertical(float DeltaTime)
{
	if (IsGrounded() && Velocity.Z <= 0.0 && GetContinuousExternalVelocity().Z <= 0.0) return 0.0;
	double Remaining = DeltaTime;
	double Z = Velocity.Z;
	double Distance = 0.0;
	const auto Integrate = [&](double Time, double AccelerationZ)
		{
			Distance += Z * Time + 0.5 * AccelerationZ * Time * Time;
			Z += AccelerationZ * Time;
		};
	if (JumpRuntime.bCanExtendJump && Input.bJumpHeld && Z > 0.0)
	{
		const double NetAcceleration = static_cast<double>(ExtraJumpZVel) - GravityScale;
		double Hold = FMath::Min(Remaining, static_cast<double>(FMath::Max(0.f, MaxJumpHoldTime - JumpRuntime.CurrJumpHoldTime)));
		if (NetAcceleration < 0.0) Hold = FMath::Min(Hold, Z / -NetAcceleration);
		Integrate(Hold, NetAcceleration);
		Remaining -= Hold;
		JumpRuntime.CurrJumpHoldTime += static_cast<float>(Hold);
		if (JumpRuntime.CurrJumpHoldTime >= MaxJumpHoldTime - KINDA_SMALL_NUMBER || Z <= KINDA_SMALL_NUMBER) JumpRuntime.bCanExtendJump = false;
	}
	else JumpRuntime.bCanExtendJump = false;
	// Integrate the acceleration interval and the terminal-speed tail separately.
	const double Terminal = -static_cast<double>(MaxFallVerticalSpeed);
	Z = FMath::Max(Z, Terminal);
	const double GravityTime = FMath::Min(Remaining, FMath::Max(0.0, (Z - Terminal) / GravityScale));
	Integrate(GravityTime, -static_cast<double>(GravityScale));
	Remaining -= GravityTime;
	Z = FMath::Max(Z, Terminal);
	Distance += Z * Remaining;
	Velocity.Z = Z;
	return Distance - Z * DeltaTime;
}

bool UPlayerMovementComponent::TryStartDash()
{
	if (!Input.bShiftJustPressed || bIsDashing || DamageRuntime.bDownedDamage ||
		(CurrentMovementState != EMovementState::EMS_Move && CurrentMovementState != EMovementState::EMS_Slide) ||
		(CurrentMovementState == EMovementState::EMS_Move && bIsCrouching) || !IsGrounded() ||
		!IsValid(StaminaComponent) || DashStartSpeed * GetVoluntarySpeedMultiplier() <= KINDA_SMALL_NUMBER) return false;
	FVector Direction = Input.WorldInputDir.IsNearlyZero() ? PawnOwner->GetActorForwardVector().GetSafeNormal2D() : Input.WorldInputDir;
	Direction = FVector::VectorPlaneProject(Direction, GroundHit.ImpactNormal).GetSafeNormal();
	if (Direction.IsNearlyZero() || !StaminaComponent->TryConsumeDashStamina()) return false;
	Velocity = Direction * (DashStartSpeed * GetVoluntarySpeedMultiplier());
	SetIsDashing(true);
	return true;
}

FVector UPlayerMovementComponent::AdvanceDash(float DeltaTime, bool& bFinished)
{
	bFinished = false;
	if (!bIsDashing) return FVector::ZeroVector;
	const bool bAir = CurrentMovementState == EMovementState::EMS_Airborne;
	FVector Direction = bAir ? Velocity.GetSafeNormal2D() : Velocity.GetSafeNormal();
	if (!bAir && IsGrounded()) Direction = FVector::VectorPlaneProject(Direction, GroundHit.ImpactNormal).GetSafeNormal();
	if (Direction.IsNearlyZero()) { SetIsDashing(false); return FVector::ZeroVector; }
	const double Duration = DashDecelerationTime;
	const double T0 = FMath::Clamp(DashRuntime.DashElapsedSeconds, 0.0, Duration);
	double T1 = FMath::Min(T0 + DeltaTime, Duration);
	// Float frame deltas can leave a sub-microsecond remainder at an exact endpoint.
	if (Duration - T1 <= 1.e-6) T1 = Duration;
	const double A = DashStartSpeed;
	const double B = DashEndSpeed - A;
	// Integral of A + B*(t/T)^2; the remainder uses end speed.
	const double Distance = A * (T1 - T0) + B * (T1 * T1 * T1 - T0 * T0 * T0) / (3.0 * Duration * Duration)
		+ DashEndSpeed * FMath::Max(0.0, DeltaTime - (T1 - T0));
	const double EndSpeed = A + B * (T1 / Duration) * (T1 / Duration);
	const double Scale = GetVoluntarySpeedMultiplier() * DashRuntime.DashCollisionScale;
	const double Z = Velocity.Z;
	Velocity = Direction * (EndSpeed * Scale);
	if (bAir) Velocity.Z = Z;
	DashRuntime.DashElapsedSeconds = T1;
	ElapsedTimeFromDash = static_cast<float>(T1);
	bFinished = T1 >= Duration;
	return Direction * ((Distance - EndSpeed * DeltaTime) * Scale);
}

void UPlayerMovementComponent::FinishDashFrame(const FVector& PreMoveVelocity)
{
	if (!bIsDashing) return;
	const bool bAir = CurrentMovementState == EMovementState::EMS_Airborne;
	const double Before = bAir ? PreMoveVelocity.Size2D() : PreMoveVelocity.Size();
	const double After = bAir ? Velocity.Size2D() : Velocity.Size();
	if (Before > KINDA_SMALL_NUMBER)
		DashRuntime.DashCollisionScale *= static_cast<float>(FMath::Clamp(After / Before, 0.0, 1.0));
	if (bAir) JumpRuntime.AirborneCarrySpeed = FMath::Max(JumpRuntime.AirborneCarrySpeed, static_cast<float>(After));
	if (After <= KINDA_SMALL_NUMBER) SetIsDashing(false);
}

void UPlayerMovementComponent::SetIsDashing(bool bNewIsDashing)
{
	if (bIsDashing == bNewIsDashing) return;
	bIsDashing = bNewIsDashing;
	OnIsDashingChanged(bNewIsDashing);
}

void UPlayerMovementComponent::OnIsDashingChanged(bool bNewIsDashing)
{
	ElapsedTimeFromDash = 0.f;
	DashRuntime.DashElapsedSeconds = 0.0;
	DashRuntime.DashCollisionScale = 1.f;
	if (bNewIsDashing)
	{
		OnDashDelegate.Broadcast(MovementInputVector);
	}
	else
	{
		OnDashEndDelegate.Broadcast();
	}
}

float UPlayerMovementComponent::GetDashGauge() const
{
	// Compatibility only: an old 0..2 gauge read from the current unified pool.
	// If you need exact dash availability, call UStaminaComponent::CanDash().
	if (!StaminaComponent) return 0.f;
	const float Cost = StaminaComponent->GetDashStaminaCost();
	return Cost <= KINDA_SMALL_NUMBER ? 2.f :
		FMath::Clamp(StaminaComponent->GetCurrentStamina() / Cost, 0.f, 2.f);
}

void UPlayerMovementComponent::SyncStaminaActivity(bool bDashFrame)
{
	if (!IsValid(StaminaComponent)) return;
	const bool bActive = ActionState == EPlayerActionState::Normal && !CharacterPlayer->IsDead();
	if (!bIsDashing && bIsRunning && !StaminaComponent->CanRun()) bIsRunning = false;
	const bool bDashActive = bDashFrame || bIsDashing;
	const bool bRunDrain = CurrentMovementState == EMovementState::EMS_Move &&
		bIsRunning && !bDashActive && Input.MovementInput2D.Y > 0.f &&
		FVector::DotProduct(ActualVelocity, Input.WorldInputDir) > 1.0 && Velocity.Size2D() > 1.0;
	// A sprint on a ladder costs the same per second as running.
	const bool bDrain = bActive && (bRunDrain || IsLadderSprinting());
	// Recovery and running drain are mutually exclusive. No recovery during dash, downed or dead.
	// Climbing at normal speed costs nothing, but only a climber who hangs still recovers.
	const bool bClimbing = CurrentMovementState == EMovementState::EMS_Ladder &&
		(LadderRuntime.Phase != ELadderPhase::Climb || LadderRuntime.Climb.Direction != 0);
	StaminaComponent->SetMovementActivity(bDrain, bActive && !bDashActive && !bDrain && !bClimbing);
}
