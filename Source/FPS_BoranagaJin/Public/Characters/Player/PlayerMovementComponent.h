

#pragma once

#include "CoreMinimal.h"
#include "Characters/DamageParams.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Characters/Player/LadderClimbState.h"
#include "Characters/Player/MovementTriggerEnums.h"
#include "Characters/Player/PlayerMovementData.h"
#include "PlayerMovementComponent.generated.h"

class UCurveVector;
class UCurveFloat;

class APlayerController;
class ACharacterPlayer;
class UStaminaComponent;
class ADestructibleLadder;

USTRUCT(BlueprintType)
struct FCachedInput
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere)
	FVector WorldInputDir = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere)
	FVector2D MovementInput2D = FVector2D::ZeroVector;
	UPROPERTY(VisibleAnywhere)
	bool bJumpPressed = false;
	UPROPERTY(VisibleAnywhere)
	bool bShiftPressed = false;
	UPROPERTY(VisibleAnywhere)
	bool bCrouchHeld = false;
	// Legacy Pressed fields above mirror these explicit held-state snapshots.
	UPROPERTY(VisibleAnywhere)
	bool bJumpHeld = false;
	UPROPERTY(VisibleAnywhere)
	bool bShiftHeld = false;
	UPROPERTY(VisibleAnywhere)
	bool bJumpJustPressed = false;
	UPROPERTY(VisibleAnywhere)
	bool bJumpJustReleased = false;
	UPROPERTY(VisibleAnywhere)
	bool bShiftJustPressed = false;
	UPROPERTY(VisibleAnywhere)
	bool bShiftJustReleased = false;
	UPROPERTY(VisibleAnywhere)
	bool bCrouchJustPressed = false;
	UPROPERTY(VisibleAnywhere)
	bool bCrouchJustReleased = false;
	UPROPERTY(VisibleAnywhere)
	float MoveMagnitude = 0.f;
};

UENUM(BlueprintType)
enum class EWallRunEnter : uint8
{
	EWRE_Upward,
	EWRE_Downward,
	EWRE_Neutral
};

UENUM(BlueprintType)
enum class EMovementState : uint8
{
	EMS_Move,
	EMS_Slide,
	EMS_Airborne,
	EMS_WallRun,
	EMS_Mantle,
	EMS_Downed,
	EMS_Dead,
	EMS_Ladder,
};

UENUM(BlueprintType)
enum class EPlayerLocomotionMode : uint8
{
	Grounded, Airborne, Slide, WallRun, Mantle, Ladder
};

UENUM(BlueprintType)
enum class EPlayerActionState : uint8
{
	Normal, Downed, Dead
};

UENUM(BlueprintType)
enum class EWallRunSide : uint8
{
	EWRS_None,
	EWRS_Left,
	EWRS_Right,
};

USTRUCT()
struct FWallInfo
{
	GENERATED_BODY()

	UPROPERTY()
	FHitResult Hit;

	UPROPERTY()
	double TimeStamp = 0;
};

/** Floor query for the current capsule pose. Distance is in world-space cm. */
USTRUCT(BlueprintType)
struct FPlayerGroundInfo
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement|Ground")
	bool bBlockingHit = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement|Ground")
	bool bWalkableFloor = false;

	// -1 means no usable distance (no hit or initial penetration).
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement|Ground")
	float FloorDistance = -1.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement|Ground")
	FHitResult Hit;
};

// Read-only presentation data, sampled by the camera after movement simulation.
// Legacy curve assets remain owned by movement settings for existing BP/DT compatibility.
struct FPlayerMovementCameraPresentation
{
	bool bWallTiltActive = false;
	float WallTargetRoll = 0.f;
	float WallTiltInterpSpeed = 5.f;
	float WallRecoveryAlpha = -1.f;
	float StateElapsed = 0.f;
	UCurveFloat* WallRecoveryCurve = nullptr;
	UCurveVector* PositionCurve = nullptr;
	UCurveVector* RotationCurve = nullptr;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMoveSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnAirborneSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnMantleSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDownedSignature);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWallRunSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWallRunEndSignature);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSlideSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnSlideEndSignature);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnLandSignature, float, ZSpeed);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnPrimaryJumpSignature);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnWallJumpSignature);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDashSignature, FVector2D, InputVector);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDashEndSignature);

/** Location: where it happens, world space. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnLadderEventSignature, ELadderEvent, const FVector&);

/** Where the climber is, for the hands, the camera and the breath. They only read it: the movement owns the progress. */
struct FPlayerLadderPose
{
	ELadderPhase Phase = ELadderPhase::None;
	/** Progress of a path phase (Mount, TopEntry, TopExit), 0..1. */
	float PhaseAlpha = 0.f;
	FLadderClimbState Climb;
	/** Speed of the steps, above 1 while sprinting. */
	float StepRate = 1.f;
	FLadderGeometry Geometry;
	/** Ladder space to world space. */
	FTransform Ladder = FTransform::Identity;
	/** World space, from the body now to the body at the asked time. */
	FVector BodyShift = FVector::ZeroVector;

	bool IsActive() const { return Phase != ELadderPhase::None; }
};

UCLASS()
class FPS_BORANAGAJIN_API UPlayerMovementComponent : public UPawnMovementComponent
{
	GENERATED_BODY()
public:
	UPlayerMovementComponent();
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, enum ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetMovementInputVector(const FVector2D& InMovementInputVector);
	void SetJumpPressed(bool bPressed);
	void SetShiftPressed(bool bPressed);
	void SetCrouchPressed(bool bPressed);
	void ClearMovementInput();
	void ResetInputState();

	void SetLeanLeftPressed(bool bPressed);
	void SetLeanRightPressed(bool bPressed);

	// 토글 입력이 현재 상태를 뒤집을 때 쓴다.
	bool IsShiftPressed() const { return bShiftPressed; }
	bool IsCrouchPressed() const { return bCrouchPressed; }
	bool IsLeanLeftHeld() const { return InputRuntime.bLeanLeftHeld; }
	bool IsLeanRightHeld() const { return InputRuntime.bLeanRightHeld; }
	void ResetLeanInput();
	// -1 = left, 0 = neutral, +1 = right. No locomotion velocity is modified.
	UFUNCTION(BlueprintPure, Category = "Movement|Lean")
	float GetLeanInputDirection() const;
	UFUNCTION(BlueprintPure, Category = "Movement|Lean")
	bool CanLean() const;
	/** From the DataTable row (FPlayerMovementRow::Lean), validated. Used by the camera. */
	const FPlayerLeanSettings& GetLeanSettings() const { return LeanSettings; }

	// ----------------------------------------------------------------
	// Prone (see Docs/Prone_System.md). A posture below the crouch inside EMS_Move, not a movement state.
	// ----------------------------------------------------------------
	/** Asks to lie down (true) or to get up (false). Lying down is refused when CanEnterProne() is false. Returns the new wish. */
	bool SetProneWanted(bool bWanted);
	/** The wish of the toggle input, also while the capsule is still on its way. */
	bool IsProneWanted() const { return bProneWanted; }
	/** Ground, EMS_Move, no dash, no gameplay block. */
	bool CanEnterProne() const;
	/** True while the capsule is lower than the crouch capsule or lying down was asked for. Crawl speed, no jump, sprint, dash or lean. */
	UFUNCTION(BlueprintPure, Category = "Movement|Prone")
	bool IsProne() const { return bIsProne; }
	/** 0 = crouch capsule (or higher), 1 = prone capsule. Follows the capsule while it changes. */
	UFUNCTION(BlueprintPure, Category = "Movement|Prone")
	float GetProneAlpha() const;
	/** True while the capsule is still going down to or up from the prone capsule. */
	bool IsProneTransitioning() const { return bProneTransition; }
	UFUNCTION(BlueprintCallable)
	float GetProneSpeed() const { return ProneSettings.ProneSpeed; }
	const FPlayerProneSettings& GetProneSettings() const { return ProneSettings; }

	// ----------------------------------------------------------------
	// Ladder (see Docs/Ladder_Design.md)
	// ----------------------------------------------------------------
	/** Standing on the ground within reach, looking at the ladder, hands not busy, and the way to the ladder is free. */
	bool CanGrabLadder(const ADestructibleLadder* Ladder) const;
	bool TryGrabLadder(ADestructibleLadder* Ladder);
	/** Lets go and drops. Only while hanging or climbing, not while getting on or off. */
	bool LetGoOfLadder();
	UFUNCTION(BlueprintPure, Category = "Movement|Ladder")
	bool IsOnLadder() const { return CurrentMovementState == EMovementState::EMS_Ladder; }
	ADestructibleLadder* GetLadder() const;
	/** The rung to come back to after a load. */
	int32 GetLadderRung() const { return LadderRuntime.Climb.Rung; }
	ELadderPhase GetLadderPhase() const { return LadderRuntime.Phase; }
	/** Climbs up or down with the sprint key held and stamina left. */
	UFUNCTION(BlueprintPure, Category = "Movement|Ladder")
	bool IsLadderSprinting() const { return IsOnLadder() && LadderRuntime.bSprinting; }
	/** The climber DeltaTime from now. Animation runs before the movement of the frame, so it asks for the coming state. */
	FPlayerLadderPose GetLadderPose(float DeltaTime = 0.f) const;
	/** Cuts a yaw input (deg) to the view range on the ladder. Unchanged when not on a ladder. */
	float LimitLadderYawInput(float YawDegrees) const;
	/** After a load: hang on this rung again as soon as the pending movement reset is done. */
	void RequestLadderRestore(const FGuid& LadderID, int32 Rung);
	const FPlayerLadderSettings& GetLadderSettings() const { return LadderSettings; }
	FOnLadderEventSignature OnLadderEvent;

	// Unscaled dimensions, matching UCapsuleComponent::SetCapsuleSize.
	void SetDefaultCapsuleValues(float Radius, float HalfHeight)
	{
		DefaultCapsuleRadius = Radius;
		DefaultCapsuleHalfHeight = HalfHeight;
	}

	bool FindGroundPoint(FVector& OutPoint); //MEMO: AI���� ����

	FVector2D GetMovementInputVector() const { return MovementInputVector; };

	UFUNCTION(BlueprintCallable)
	bool IsGrounded();

	// Cached for this frame and capsule pose; refreshed after movement.
	UFUNCTION(BlueprintCallable, Category = "Movement|Ground")
	FPlayerGroundInfo GetGroundInfo();

	// Velocity is still the simulation/locomotion velocity for existing callers.
	UFUNCTION(BlueprintPure, Category = "Movement|Velocity")
	FVector GetLocomotionVelocity() const { return Velocity; }

	// Measured displacement velocity, including airflow and successful steps.
	// Excludes posture changes, floor snap and penetration recovery.
	UFUNCTION(BlueprintPure, Category = "Movement|Velocity")
	FVector GetActualVelocity() const { return ActualVelocity; }

	// Call after a direct teleport/load. Full locomotion reset is a separate API.
	void ResetMovementObservation();

	UFUNCTION(BlueprintCallable)
	bool IsRunning() const { return bIsRunning; }
	virtual bool IsCrouching() const override { return bIsCrouching; }
	/** 0 = standing capsule, 1 = crouched capsule. Follows the capsule while it shrinks or grows. */
	float GetCrouchAlpha() const;
	UFUNCTION(BlueprintCallable)
	bool IsDashing() const { return bIsDashing; }

	// Compatibility read-only gauge (0..2) derived from the ONE StaminaComponent pool.
	// No independent DashGauge recharge or charges exist anymore.
	UFUNCTION(BlueprintCallable)
	float GetDashGauge() const;
	UFUNCTION(BlueprintCallable)
	float GetRunSpeed() const { return RunSpeed; }
	UFUNCTION(BlueprintCallable)
	float GetWalkSpeed() const { return WalkSpeed; }
	UFUNCTION(BlueprintCallable)
	float GetCrouchSpeed() const { return CrouchSpeed; }

	UFUNCTION(BlueprintCallable)
	EMovementState GetMovementState() const { return CurrentMovementState; }

	UFUNCTION(BlueprintPure, Category = "Movement|State")
	EPlayerLocomotionMode GetLocomotionMode() const { return LocomotionMode; }
	UFUNCTION(BlueprintPure, Category = "Movement|State")
	EPlayerActionState GetActionState() const { return ActionState; }
	UFUNCTION(BlueprintPure, Category = "Movement|Simulation")
	int32 GetLastSimulationStepCount() const { return LastSimulationStepCount; }

	bool GetIsInvincible() const;
	static bool IsEnvironmentalDamage(EGameDamageType Type);
	/** Slower in the cold. Set by UPlayerThermalComponent. */
	void SetThermalSpeedMultiplier(float Multiplier) { ThermalSpeedMultiplier = FMath::Clamp(Multiplier, 0.05f, 1.f); }
	bool CanReceiveDamage(const FDamageParams& DamageInfo) const;
	bool IsGameplayActionBlocked() const;
	// Dead, downed, or about to be. Unlike IsGameplayActionBlocked, excludes scripted movement.
	bool IsIncapacitated() const;

	// Scripted movement: Driver moves the pawn itself (e.g. a cabinet entry) while locomotion is suspended.
	// Item, weapon and lean input are blocked meanwhile. Any movement reset (teleport, load, unpossess) revokes it.
	bool BeginScriptedMovement(AActor* Driver);
	void EndScriptedMovement(const AActor* Driver);
	bool IsScriptedMovementActive() const { return ScriptedRuntime.Driver.IsValid(); }
	bool IsScriptedMovementDriver(const AActor* Driver) const { return Driver && ScriptedRuntime.Driver.Get() == Driver; }
	FPlayerMovementCameraPresentation GetCameraPresentation() const;

	// All quantities are world-space velocity changes (cm/s), not Newtons.
	UFUNCTION(BlueprintCallable, Category = "Movement|External")
	bool QueueMovementImpulse(FVector DeltaVelocity);
	UFUNCTION(BlueprintPure, Category = "Movement|External")
	FVector GetGroundImpulseVelocity() const { return ExternalRuntime.GroundImpulseVelocity; }
	UFUNCTION(BlueprintCallable, Category = "Movement|External")
	bool QueueLaunchVelocity(FVector LaunchVelocity, bool bOverrideXY = true, bool bOverrideZ = true);
	// Persistent named acceleration source in cm/s^2. Caller removes its source on end/exit.
	UFUNCTION(BlueprintCallable, Category = "Movement|External")
	bool SetExternalAcceleration(FName Source, FVector WorldAcceleration);
	UFUNCTION(BlueprintCallable, Category = "Movement|External")
	void ClearExternalAcceleration(FName Source);
	UFUNCTION(BlueprintPure, Category = "Movement|External")
	FVector GetExternalAccelerationVelocity() const { return ExternalRuntime.ExternalAccelerationVelocity; }

	// Full discontinuity reset: immediately invalidates an in-flight sweep; resolves state next tick.
	// Never changes HP or the stamina pool. For direct SetActorTransform callers, call after teleport.
	UFUNCTION(BlueprintCallable, Category = "Movement|Reset")
	void ResetMovementRuntime();
	uint32 GetMovementResetRevision() const { return ResetRuntime.MovementResetRevision; }
	UFUNCTION(BlueprintPure, Category = "Movement|Speed")
	float GetVoluntarySpeedMultiplier() const;

	void NotifyDamageData(const FDamageParams& DamageInfo);
	/** A jet of gas blows at the player. Does not replace the stronger slowdown of other hits. */
	void NotifyGasJet(const FVector& Push, float SpeedMultiplier, float SlowDuration);
	void NotifyGravityLaunchForce(const FVector& Direction, float ForceAmount);

	// External airflow is independent of the existing movement state velocity.
	UFUNCTION(BlueprintPure, Category = "Movement|Decompression")
	FVector GetDecompressionVelocity() const { return DecompressionVelocity; }

	void ResetDecompressionVelocity() { DecompressionVelocity = FVector::ZeroVector; }

	void NotifyJumpPadLaunchForce(float ForceAmount);


	// Compatibility no-op for the removed inactive trigger modifier system.
	void NotifyResetModification();

	void NotifyDeath();

	// Call only after health has been restored by an explicit load/respawn.
	// Does not resurrect the player or change health itself.
	void NotifyRespawned();

	FOnMoveSignature OnMoveDelegate;
	FOnWallRunSignature OnWallRunDelegate;
	FOnWallRunEndSignature OnWallRunEndDelegate;
	FOnAirborneSignature OnAirborneDelegate;
	FOnSlideSignature OnSlideDelegate;
	FOnSlideEndSignature OnSlideEndDelegate;

	FOnLandSignature OnLandDelegate;
	FOnPrimaryJumpSignature OnPrimaryJumpDelegate;
	FOnWallJumpSignature OnWallJumpDelegate;
	FOnMantleSignature OnMantleDelegate;
	FOnDashSignature OnDashDelegate;
	FOnDownedSignature OnDownedDelegate;
	FOnDashEndSignature OnDashEndDelegate;
private:

	// Non-reflected state grouped by lifetime/feature. Existing reflected debug properties remain at their original paths.
	struct FPlayerDashRuntime
	{
		double DashElapsedSeconds = 0.0;
		float DashCollisionScale = 1.f;
	};
	FPlayerDashRuntime DashRuntime;

	struct FPlayerJumpRuntime
	{
		float AirborneCarrySpeed = 0.f;
		bool bJumpBuffered = false;
		double JumpBufferExpiresAt = 0.0;
		double AirborneStartTime = 0.0;
		bool bCanExtendJump = false;
		float CurrJumpHoldTime = 0.f;
		float JumpBoostWindowRemaining = 0.f;
		bool bWallJumpAirBoost = false;
		bool bShouldKeepSlideSpeed = false;
	};
	FPlayerJumpRuntime JumpRuntime;

	struct FPlayerInputRuntime
	{
		bool bJumpPressPending = false;
		bool bJumpReleasePending = false;
		bool bShiftPressPending = false;
		bool bShiftReleasePending = false;
		bool bCrouchPressPending = false;
		bool bCrouchReleasePending = false;
		bool bLeanLeftHeld = false;
		bool bLeanRightHeld = false;
	};
	FPlayerInputRuntime InputRuntime;

	struct FPlayerGroundRuntime
	{
		bool bGroundCacheValid = false;
		uint64 GroundCacheFrame = 0;
		FVector GroundCacheLocation = FVector::ZeroVector;
		FQuat GroundCacheRotation = FQuat::Identity;
		float GroundCacheRadius = 0.f;
		float GroundCacheHalfHeight = 0.f;
	};
	FPlayerGroundRuntime GroundRuntime;

	struct FPlayerObservationRuntime
	{
		bool bMeasuringMovement = false;
		uint32 MovementObservationRevision = 0;
		FVector PenetrationCorrection = FVector::ZeroVector;
		FVector LastVelocityBeforeLand = FVector::ZeroVector;
	};
	FPlayerObservationRuntime ObservationRuntime;

	struct FPlayerWallRuntime
	{
		EWallRunEnter WallRunEnterMode = EWallRunEnter::EWRE_Neutral;
		bool bIsDeceleratingZ = false;
		float WallRunEnterSpeed2D = 0.f;
		double WallRunReentryTime = 0.0;
		float WallRunStepSeconds = 0.f;
		EWallRunSide CurrentWallRunSide = EWallRunSide::EWRS_None;
		FHitResult CurrentWallHit;
		float WallCameraTargetRoll = 0.f;
		TArray<FWallInfo> CooldownWalls;
	};
	FPlayerWallRuntime WallRuntime;

	struct FPlayerSlideRuntime
	{
		FVector SlideStartDirection = FVector::ZeroVector;
	};
	FPlayerSlideRuntime SlideRuntime;

	struct FPlayerMantleRuntime
	{

		FVector MantleWaypoints[3] = { FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector };
		int32 MantleWaypointIndex = INDEX_NONE;
		float MantleElapsedTime = 0.f;
		bool bMantleReachedTarget = false;
	};
	FPlayerMantleRuntime MantleRuntime;

	struct FPlayerLadderRuntime
	{
		TWeakObjectPtr<ADestructibleLadder> Ladder;
		ELadderPhase Phase = ELadderPhase::None;
		FLadderClimbState Climb;
		/** Path of the feet in ladder space, for the phases other than Climb. */
		TArray<FVector, TInlineAllocator<4>> Path;
		float PhaseTime = 0.f;
		float PhaseDuration = 0.f;
		/** View yaw from the front of the ladder at the start of the phase. */
		float StartYaw = 0.f;
		/** To turn the view with a turning ladder. */
		float LadderYaw = 0.f;
		/** A back key that was already down while getting on must not let go at once. Any step or release of the key clears it. */
		bool bNeedNewBackPress = false;
		/** Speed of the steps: 1 = normal, SprintRate = sprint, in between while it blends. */
		float StepRate = 1.f;
		/** Moves with the sprint key held: costs stamina like running. */
		bool bSprinting = false;
	};
	FPlayerLadderRuntime LadderRuntime;
	/** The capsule passes through this ladder until it is clear of it again. */
	TWeakObjectPtr<ADestructibleLadder> IgnoredLadder;
	double LadderReentryTime = 0.0;
	FGuid PendingLadderID;
	int32 PendingLadderRung = 0;
	int32 LadderRestoreAttempts = 0;

	enum class ELadderRequest : uint8 { None, TopExit, LetGo };
	/** Moves the runtime on in time. Without CanStep every rung is taken as free. Does not touch the world. */
	ELadderRequest AdvanceLadder(FPlayerLadderRuntime& Runtime, const FLadderGeometry& Geometry, float DeltaTime,
		TFunctionRef<bool(int32)> CanStep, TArray<ELadderEvent, TInlineAllocator<4>>* OutEvents) const;
	/** Feet in ladder space. */
	FVector GetLadderFeet(const FPlayerLadderRuntime& Runtime, const FLadderGeometry& Geometry) const;
	FVector GetFeetLocation() const;
	/** The standing capsule can follow these feet positions (ladder space), the ladder itself left out. */
	bool IsLadderPathClear(const ADestructibleLadder& Ladder, TConstArrayView<FVector> Feet) const;
	bool MakeLadderEntry(const ADestructibleLadder& Ladder, FPlayerLadderRuntime& OutRuntime) const;
	bool TryStartLadderExit();
	void StartLadder(ADestructibleLadder* Ladder, const FPlayerLadderRuntime& Runtime);
	void TickLadder(float DeltaTime);
	void MoveLadder(float DeltaTime);
	void LeaveLadder(const FVector& NewVelocity);
	void ResetLadder();
	void UpdateIgnoredLadder();
	void ConsumeLadderRestore();
	void SetLadderView(float YawFromFront);
	void BroadcastLadderEvent(ELadderEvent Event);

	struct FPlayerDamageRuntime
	{

		double DamageSlowUntil = 0.0;
		double GasSlowUntil = 0.0;
		float GasSlowMultiplier = 1.f;
		double InvincibleUntil = 0.0;

		bool bDownedDamage = false;
		double DownedStartTime = 0.0;
		double DeathStartTime = 0.0;
	};
	FPlayerDamageRuntime DamageRuntime;

	struct FPlayerExternalRuntime
	{
		FVector PendingLaunchVelocity = FVector::ZeroVector;
		FVector PendingMovementImpulse = FVector::ZeroVector;
		FVector GroundImpulseVelocity = FVector::ZeroVector;
		bool bPendingLaunchXY = false;
		bool bPendingLaunchZ = false;
		TMap<FName, FVector> ExternalAccelerationSources;
		FVector ExternalAccelerationVelocity = FVector::ZeroVector;
	};
	FPlayerExternalRuntime ExternalRuntime;

	struct FPlayerResetRuntime
	{
		bool bDeadRequested = false;
		bool bRespawnRequested = false;
		bool bRuntimeResetRequested = false;
		bool bResettingMovement = false;
		uint32 MovementResetRevision = 0;
	};
	FPlayerResetRuntime ResetRuntime;

	struct FPlayerScriptedRuntime
	{
		TWeakObjectPtr<AActor> Driver;
		FVector LastLocation = FVector::ZeroVector;
	};
	FPlayerScriptedRuntime ScriptedRuntime;
	void TickScriptedMovement(float DeltaTime);
	void ClearScriptedMovementState();


protected:

	UPROPERTY(EditAnywhere)
	bool bPrintMovementDebug = false;

	UPROPERTY(EditAnywhere, Category = "Movement")
	TObjectPtr<UDataTable> MovementDataTable;

	UPROPERTY(EditAnywhere, Category = "Movement|Capsule")
	float DefaultCapsuleRadius = 40.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Capsule")
	float DefaultCapsuleHalfHeight = 90.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Capsule")
	float CrouchCapsuleHalfHeight = 40.f;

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

	/** Camera-only lean. Overwritten by the DataTable row when MovementDataTable is set. */
	UPROPERTY(EditAnywhere, Category = "Movement|Lean")
	FPlayerLeanSettings LeanSettings;

	/** Prone and crawl. Overwritten by the DataTable row when MovementDataTable is set. */
	UPROPERTY(EditAnywhere, Category = "Movement|Prone")
	FPlayerProneSettings ProneSettings;

	/** Ladder climbing. Overwritten by the DataTable row when MovementDataTable is set. */
	UPROPERTY(EditAnywhere, Category = "Movement|Ladder")
	FPlayerLadderSettings LadderSettings;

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

	UPROPERTY(EditAnywhere, Category = "Movement")
	float Acceleration = 8000.f;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float Deceleration = 8000.f;

	// Interp speed when over MaxHorizontalSpeed in air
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
	TObjectPtr<UCurveFloat> WallRunTiltRecoverCurve;

	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	float SlideInitialWindow = 0.65f;

	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	float SlideMaxDuration = 1.f;

protected:

	UPROPERTY(VisibleAnywhere, Category = "Input")
	FCachedInput Input;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float GroundPointDetectionLength = 1000.f;

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	bool bControllerTilting = false;

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	bool bIsCrouching = false;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Prone")
	bool bProneWanted = false;
	UPROPERTY(VisibleAnywhere, Category = "Movement|Prone")
	bool bIsProne = false;
	/** The prone code drives the capsule until it reaches the prone, crouch or standing height. */
	UPROPERTY(VisibleAnywhere, Category = "Movement|Prone")
	bool bProneTransition = false;

	// The legacy hit is kept synchronized for existing state logic.
	FHitResult GroundHit;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|Ground")
	FPlayerGroundInfo GroundInfo;

	UPROPERTY(EditAnywhere, Category = "Movement|Ground", meta = (ClampMin = "0.1", Units = "cm"))
	float GroundContactTolerance = 2.5f;

	UPROPERTY(EditAnywhere, Category = "Movement|Ground", meta = (ClampMin = "0.1", Units = "cm"))
	float GroundSnapDistance = 8.f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|Velocity")
	FVector ActualVelocity = FVector::ZeroVector;

	bool IsWalkableFloorHit(const FHitResult& Hit) const;
	FPlayerGroundInfo QueryGround(const FVector& Location, float SearchDistance) const;
	void RefreshGroundInfo(bool bForce = false);
	void SnapToGround();
	void MoveWithCollisions(const FVector& Delta, bool bAllowStep);
	bool TryStepUp(const FHitResult& BarrierHit, const FVector& RemainingDelta);
	void FinishMovement(const FVector& PreMoveVelocity, const FVector& PreMoveTotalVelocity);
	void FinishLanding(const FVector& PreMoveVelocity, const FVector& PreMoveTotalVelocity);
	/** NewUnscaledRadius < 0 keeps the radius. The lower pole stays where it is. */
	bool ResizeCapsuleSafely(float NewUnscaledHalfHeight, float NewUnscaledRadius = -1.f);
	virtual bool ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit,
		const FQuat& NewRotation) override;

#pragma region Move

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Movement")
	bool bIsRunning = false;

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	bool bIsStepping = false;


#pragma endregion Move

#pragma region WallRun

	UPROPERTY(VisibleAnywhere, Category = "Movement|WallRun")
	float WallRunElapsedTime = 0.f;
	UPROPERTY(EditAnywhere, Category = "Movement|WallRun", meta = (ClampMin = "0.0", Units = "s"))
	float WallJumpBuffer = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Movement|WallRun", meta = (ClampMin = "0.0"))
	float WallRunMinEntrySpeed = 200.f;
	UPROPERTY(EditAnywhere, Category = "Movement|WallRun", meta = (ClampMin = "0.0"))
	float WallRunExitSpeed = 10.f;
	UPROPERTY(EditAnywhere, Category = "Movement|WallRun", meta = (ClampMin = "0.0", ClampMax = "0.9"))
	float WallRunMaxNormalZ = 0.35f;
	UPROPERTY(EditAnywhere, Category = "Movement|WallRun", meta = (ClampMin = "0.0", Units = "cm"))
	float WallRunContactGap = 20.f;
	bool IsRunnableWall(const FHitResult& Hit) const;
	void ExitWallRun(bool bPushAway);
	float WallRunCameraTiltInterpSpeed = 5.f;
	float WallRunCameraTiltAngle = 15.f;
	float PreWallRunDetectionRange = 200.f;
	float WallRunJumpNormalForce = 1800.f;

	float WallCooldown = 2.f;
#pragma endregion WallRun

#pragma region Dash

	UPROPERTY(VisibleAnywhere, Category = "Movement|Dash")
	bool bIsDashing = false;
	UPROPERTY(VisibleAnywhere, Category = "Movement|Dash")
	float ElapsedTimeFromDash = 0.f;
	bool TryStartDash();
	// Returns the difference between integrated displacement and end-speed * dt.
	FVector AdvanceDash(float DeltaTime, bool& bFinished);
	void FinishDashFrame(const FVector& PreMoveVelocity);

#pragma endregion Dash

#pragma region Jump

	float WallJumpZVelocity = 0.f;
	float PrimaryJumpZVelocity = 0.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Jump", meta = (ClampMin = "0.0", Units = "s"))
	float JumpBuffer = 0.1f;
	// Preserve the legacy 60 Hz jump impulse without multiplying by frame dt.
	UPROPERTY(EditAnywhere, Category = "Movement|Jump", meta = (ClampMin = "0.0", Units = "s"))
	float JumpBoostReferenceTime = 1.f / 60.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Air")
	bool bAirBrakeWithoutInput = false;
	bool HasBufferedJump() const;
	void ClearJumpBuffer();
	void BeginGroundFall();
	bool TryPrimaryJump();
	void StartJumpHold();
	void ApplyJumpHorizontalBoost();
	void UpdateAirControl(float DeltaTime);
	float GetAirControlSpeed() const;
	float GetGroundWishSpeed() const;
	double AdvanceAirVertical(float DeltaTime);
	bool ConsumePendingLaunch();
	UPROPERTY(VisibleAnywhere, Category = "Movement|Jump")
	float ElapsedTimeFromSurface = 0.f;
	int32 MaxJumpCount = 1;
	UPROPERTY(VisibleAnywhere, Category = "Movement|Jump")
	int32 CurrentJumpCount = 0;

	float CoyoteTime = 0.2f;
	UPROPERTY(VisibleAnywhere, Category = "Movement|Jump")
	bool bCoyoteTimeActivated = false;
	//-----------------------------
	float MaxJumpHoldTime = 1.f;
	float ExtraJumpZVel = 1000.f;
#pragma endregion Jump

#pragma region Slide

	// Used for determining when to lerp slide direction.
	// Reset to 0 whenever exiting slide state
	UPROPERTY(VisibleAnywhere, Category = "Movement|Slide")
	float SlideStateElapsedTime = 0.f;

	// Used for max slide time cap
	UPROPERTY(VisibleAnywhere, Category = "Movement|Slide")
	float SlideElapsedTime = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Slide")
	float SlideResetTimer = 0.f;

	float SlideBoostResetDelay = 0.35f;
	UPROPERTY(EditAnywhere, Category = "Movement|Slide")
	bool bAllowSustainedDownhillSlide = true;
	UPROPERTY(EditAnywhere, Category = "Movement|Slide", meta = (ClampMin = "0.0", ClampMax = "89.0"))
	float SlideDownhillMinAngle = 3.f;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Slide")
	float SlideDecelerationAmount = 1600.f;


	UPROPERTY(VisibleAnywhere, Category = "Movement|Slide")
	bool bHasRecentlySlid = false;

	float SlideAdditionalSpeed = 700.f;


#pragma endregion Slide

#pragma region Mantle

	UPROPERTY(EditAnywhere, Category = "Movement|Mantle", meta = (ClampMin = "0.0", Units = "cm"))
	float MantleMinHeight = 25.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Mantle", meta = (ClampMin = "0.0", Units = "cm"))
	float MantleMaxHeight = 200.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Mantle", meta = (ClampMin = "1.0", Units = "cm/s"))
	float MantleMoveSpeed = 800.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Mantle", meta = (ClampMin = "0.1", Units = "s"))
	float MantleTimeout = 1.f;

	bool TryStartMantle();
	void MoveMantle(float DeltaTime);
	void AbortMantle();
	void ResetMantlePath();


#pragma endregion Mantle

#pragma region Damage
	UPROPERTY(EditAnywhere, Category = "Movement|Damage")
	EGameDamageType ReceivedDamageType = EGameDamageType::None;
	float DamageSlowDebuffDuration = 1.f;
	float DamageSlowDebuffMultiplier = 0.3f;
#pragma endregion Damage

#pragma region Downed

	UPROPERTY(EditAnywhere, Category = "Movement|Damage", meta = (ClampMin = "0.0", Units = "cm/s"))
	float DefaultChargeKnockbackSpeed = 600.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Damage", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MaxDamageKnockbackSpeed = 3000.f;

	float DownedDuration = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UCurveVector> DownedPositionCurve;
	UPROPERTY(EditDefaultsOnly, Category = "Editor Assign")
	TObjectPtr<UCurveVector> DownedRotationCurve;

	float DownedInvincibleDuration = 1.f;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Downed")
	FVector ReceivedDamageDirection = FVector::ZeroVector;
	UPROPERTY(VisibleAnywhere, Category = "Movement|Downed")
	float ReceivedDamageForce = 0;

#pragma endregion Downed

#pragma region ExternalMovement
	UPROPERTY(EditAnywhere, Category = "Movement|External", meta = (ClampMin = "0.1"))
	float GroundImpulseDamping = 8.f;
	FVector AdvanceGroundImpulse(float DeltaTime);
	bool HasPendingLaunch() const { return ExternalRuntime.bPendingLaunchXY || ExternalRuntime.bPendingLaunchZ; }
	void ClearExternalMovementRequests();
	void ConsumePendingImpulse();
	bool CanQueueExternalMovement() const;
#pragma endregion ExternalMovement

#pragma region Dead

	void ClearDeathMovementState();
	void ConsumeRuntimeReset();
	void ConsumeDeadRequest();

	UPROPERTY(EditAnywhere)
	TObjectPtr<UCurveVector> DeathCameraLocationCurve;
	UPROPERTY(EditAnywhere)
	TObjectPtr<UCurveVector> DeathCameraRotationCurve;

	const float DeathCameraAnimDuration = 0.7667f;


#pragma endregion Dead

	UPROPERTY()
	TObjectPtr<ACharacterPlayer> CharacterPlayer = nullptr;

	UPROPERTY()
	TObjectPtr<APlayerController> PlayerController = nullptr;


	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.0"))
	float MaxDecompressionSpeed = 500.f;

	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.1"))
	float DecompressionDamping = 4.f;

	// Opposite movement input braces against airflow without cancelling it.
	UPROPERTY(EditAnywhere, Category = "Movement|Decompression", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CounterInputPullScale = 0.65f;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|Decompression")
	FVector DecompressionVelocity = FVector::ZeroVector;

	void UpdateDecompressionVelocity(float DeltaTime);
	// Separate from decompression so legacy GetDecompressionVelocity remains meaningful.
	UPROPERTY(EditAnywhere, Category = "Movement|External", meta = (ClampMin = "0.1"))
	float ExternalAccelerationDamping = 4.f;
	UPROPERTY(EditAnywhere, Category = "Movement|External", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MaxExternalAccelerationSpeed = 1000.f;
	void UpdateExternalAccelerationVelocity(float DeltaTime);
	FVector GetContinuousExternalVelocity() const { return DecompressionVelocity + ExternalRuntime.ExternalAccelerationVelocity; }
	static FVector IntegrateDampedVelocity(const FVector& InitialVelocity, const FVector& Acceleration,
		float Damping, float MaxSpeed, float DeltaTime);

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	EMovementState PreviousMovementState = EMovementState::EMS_Airborne;

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	EMovementState CurrentMovementState = EMovementState::EMS_Airborne;

	UPROPERTY(VisibleAnywhere, Category = "Movement")
	FVector2D MovementInputVector = FVector2D::ZeroVector;

	float MinWalkableFloorZ = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Jump")
	bool bJumpPressed = false;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Dash")
	bool bShiftPressed = false;

	UPROPERTY(VisibleAnywhere, Category = "Movement|Crouch")
	bool bCrouchPressed = false;


	void SetIsDashing(bool bNewIsDashing);

	void OnIsDashingChanged(bool bNewIsDashing);

	void ApplyMovementDataTable();
	void ValidateMovementData();

	void SetWallCameraTarget(const FVector& WallRunDirection, EWallRunSide WallRunSide);

	void SetMovementState(EMovementState NewState);

	void OnMovementStateChanged(EMovementState OldState, EMovementState NewState);

	// Action state takes precedence over locomotion; legacy EMovementState remains a compatibility projection.
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|State")
	EPlayerLocomotionMode LocomotionMode = EPlayerLocomotionMode::Airborne;
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|State")
	EPlayerActionState ActionState = EPlayerActionState::Normal;
	void UpdateIndependentStates(EMovementState State);
	void RefreshIncapacitatedLocomotionMode();

	UPROPERTY(EditAnywhere, Category = "Movement|Simulation")
	bool bEnableMovementSubstepping = true;
	UPROPERTY(EditAnywhere, Category = "Movement|Simulation", meta = (ClampMin = "0.001", ClampMax = "0.1", Units = "s"))
	float MaxSimulationStep = 1.f / 60.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Simulation", meta = (ClampMin = "1", ClampMax = "32"))
	int32 MaxSimulationIterations = 8;
	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Movement|Simulation")
	int32 LastSimulationStepCount = 0;
	bool bInsideSimulation = false;
	double SimulationTime = 0.0;
	double LastFrameWorldTime = -1.0;
	double GetMovementTime() const;
	bool SimulateMovementStep(float DeltaTime, FVector& OutDisplacement, bool& bOutDashFrame);
	void ClearInputEdges();

	void TickState(float DeltaTime);

	void CrouchCapsule(float DeltaTime);

	void UnCrouchCapsule(float DeltaTime);

	/** Moves the capsule towards prone (wished) or back to the crouch / standing height. Updates bIsProne and bIsCrouching. */
	void TickProneCapsule(float DeltaTime);
	/** Prone half height and radius, kept inside the crouch / standing capsule. */
	float GetProneHalfHeight() const;
	float GetProneRadius() const;
	/** Radius belonging to a half height: the standing radius from the crouch height up, the prone radius at the bottom. */
	float GetRadiusForHalfHeight(float HalfHeight) const;

private:
	struct FMovementSpeedBlend
	{
		float Update(float Target, float SlowdownTime, float RecoveryTime, float DeltaTime);

		float Value = 1.f;
		float Start = 1.f;
		float TargetValue = 1.f;
		float Elapsed = 0.f;
	};

	void UpdateWeaponMovementSpeedMultiplier(float DeltaTime);
	FMovementSpeedBlend ReloadSpeedBlend;
	FMovementSpeedBlend FiringSpeedBlend;
	float WeaponMovementSpeedMultiplier = 1.f;
	float ThermalSpeedMultiplier = 1.f;

protected:
	void TickMove(float DeltaTime);

	void TickSlide(float DeltaTime);

	bool CanWallRun();

	bool CheckWallCooldown(const FWallInfo& InWallInfo);

	void UpdateWallCooldowns();

	void TickAirborne(float DeltaTime);

	void TickWallRun(float DeltaTime);

	void TickMantle(float DeltaTime);

	void TickDowned(float DeltaTime);

	void TickDead(float DeltaTime);

	/** Sync movement activity with the owner UStaminaComponent (single source of truth). */
	void SyncStaminaActivity(bool bDashFrame);

	void CacheInput();
	bool CanAcceptLeanInput() const;


	void UpdateDependentMovementData();


#pragma region Stamina
protected:
	// The only live stamina values are in this component. No duplicate pool here.
	UPROPERTY(Transient)
	TObjectPtr<UStaminaComponent> StaminaComponent = nullptr;
#pragma endregion
};

