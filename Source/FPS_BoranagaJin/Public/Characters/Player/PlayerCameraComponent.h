#pragma once

#include "CoreMinimal.h"
#include "PlayerCameraMovementData.h"
#include "PlayerGaitBobSettings.h"
#include "PlayerFootstepSettings.h"
#include "PlayerLadderBobSettings.h"
#include "Components/ActorComponent.h"
#include "Engine/EngineTypes.h"
#include "PlayerCameraComponent.generated.h"

class ACharacterPlayer;
class APlayerController;
class APlayerCameraManager;
class UCameraComponent;
class UCameraShakeBase;
class UCurveFloat;
class UPlayerMovementComponent;
enum class EMovementState : uint8;
enum class ELadderEvent : uint8;

struct FActiveCameraZoomRequest
{
	FPlayerCameraZoomRequest Data;
	uint64 RequestOrder = 0;
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UPlayerCameraComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerCameraComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;


#pragma region ExternalCameraAPI
public:
	// ----------------------------------------------------------------
	// Zoom
	// ----------------------------------------------------------------
	FGuid RequestZoom(const FPlayerCameraZoomRequest& Request);
	bool UpdateZoomRequest(const FGuid& Handle, const FPlayerCameraZoomRequest& Request);
	void ReleaseZoom(const FGuid& Handle);
	// ----------------------------------------------------------------
	// Camera Movement
	// ----------------------------------------------------------------
	FGuid RequestCameraMovement(const FPlayerCameraMovementRequest& Request);
	bool UpdateCameraMovementRequest(const FGuid& Handle, const FPlayerCameraMovementRequest& Request);
	void ReleaseCameraMovement(const FGuid& Handle);

	// ----------------------------------------------------------------
	// Camera Shake
	// ----------------------------------------------------------------
	UCameraShakeBase* RequestCameraShake(TSubclassOf<UCameraShakeBase> ShakeClass, float Scale = 1.f);
	void StopCameraShake(UCameraShakeBase* ShakeInstance, bool bImmediately = false);

	// ----------------------------------------------------------------
	// Player Settings
	// ----------------------------------------------------------------
	/** 확대 전 화면 대비 마우스 감도 비율. 확대가 없으면 1. */
	float GetZoomSensitivityRatio() const;
	/** 확대 진행도 0~1 */
	float GetZoomAlpha() const;

	// ���� �ڵ���� ȣȯ�� ����
	void PlayOneShotCameraShake(const TSubclassOf<UCameraShakeBase>& InShake);
	// ----------------------------------------------------------------
	// Reset
	// ----------------------------------------------------------------
	void ResetExternalCameraRequests(bool bImmediate = false);
#pragma endregion

public:
	void OnDamaged(float ShakeScale = 1.f);

	UFUNCTION(BlueprintPure, Category = "Camera|Lean")
	float GetCurrentLeanAlpha() const { return CurrentLeanAlpha; }

	// ----------------------------------------------------------------
	// Locomotion bob: walk / crouch walk / sprint (see Docs/SprintWeaponPose_Design.md)
	// Updated lazily once per frame, so the camera and the right hand cycle in
	// UPlayerCharacterAnimInstance read the exact same phase / offset whichever ticks first.
	// ----------------------------------------------------------------
	/** Shared stride phase in [0, 1) (incl. SprintStridePhaseOffset). 0 and 0.5 are the two foot plants. */
	float GetStridePhase();
	float GetSprintStridePhase() { return GetStridePhase(); }
	/** Camera-local additive offset applied to the view this frame (all gaits, already weighted). */
	const FTransform& GetLocomotionBobOffset();
	const FTransform& GetSprintBobOffset() { return GetLocomotionBobOffset(); }
	/** 0..1 blend of the sprint bob (before speed / zoom scaling). */
	float GetSprintBobWeight();
	/** Per-gait weight x speed ratio (no zoom scaling). The weapon uses the same weights for its own cycle. */
	void GetGaitMotionWeights(float& OutWalk, float& OutCrouch, float& OutSprint);
	/** Crawl weight x speed ratio, like GetGaitMotionWeights. */
	float GetProneMotionWeight();
	/** Crawl gait weight without the speed ratio (0..1), so a stop keeps the hands planted. */
	float GetProneBobWeight();
	/** Distance of one crawl cycle (one pull of each arm), cm. */
	float GetProneStrideLength() const { return FMath::Max(ProneBob.StrideLength, 10.f); }

	/** Every player footstep (stride plants and landings), also when no sound is registered. */
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlayerFootstep, const FPlayerFootstepEvent&);
	FOnPlayerFootstep OnFootstep;
	const FPlayerFootstepSettings& GetFootstepSettings() const { return FootstepSettings; }

	// Called before CalcCamera and on discontinuities, respectively.
	void RefreshLeanViewRotation();
	void ResetLeanPresentation();
protected:
	// =========================================================================
	// References
	// =========================================================================
	UPROPERTY(VisibleDefaultsOnly)
	TObjectPtr<ACharacterPlayer> PlayerRef;
	UPROPERTY(VisibleDefaultsOnly)
	TObjectPtr<UPlayerMovementComponent> MovementComponent;
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UCameraComponent> PlayerCamera;
	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<APlayerController> PlayerController;

	// =========================================================================
	// Existing Movement Camera
	// =========================================================================

	bool bIsMoveState = false;

	// Lean settings live in the movement DataTable row (FPlayerMovementRow::Lean), see UPlayerMovementComponent::GetLeanSettings.

	UPROPERTY(EditDefaultsOnly)
	TObjectPtr<UDataTable> CameraDataTable;

	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData IdleCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData WalkHorizontalCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData WalkBackwardCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData RunCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData WallRunCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData SlideCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData FallCameraData;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition")
	FMovementCameraData CrouchCameraData;
	/** Camera position (relative to the capsule center) while prone. The other prone camera values come from CrouchCameraData. Eye height = prone half height + Z. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition|Prone")
	FVector ProneCameraPosition = FVector(0.f, 0.f, 14.f);

	// =========================================================================
	// Sprint Bob (procedural, synced with the weapon sprint cycle)
	// =========================================================================

	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob")
	bool bEnableSprintBob = true;
	/** True = RunCameraShake is not played while the sprint bob is enabled (avoids two unsynced bobs). */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (EditCondition = "bEnableSprintBob"))
	bool bSprintBobReplacesRunShake = true;
	/** Distance (cm) of one full stride = two footsteps. Shared by the camera bob and the weapon sprint cycle. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "10.0"))
	float SprintStrideLength = 600.f;
	/** Shifts where the foot plants fall in the cycle (fraction of a stride), e.g. to match footstep sounds. Shared by all gaits. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SprintStridePhaseOffset = 0.f;
	/** Horizontal speed (cm/s) below which the bob fades out even if sprint is held. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "0.0"))
	float SprintBobMinSpeed = 300.f;
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "0.1"))
	float SprintBobBlendInSpeed = 6.f;
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "0.1"))
	float SprintBobBlendOutSpeed = 10.f;
	/** Camera-local amplitude (cm). X = forward push (per step), Y = lateral sway (per stride), Z = vertical dip (per step). */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob")
	FVector SprintBobLocation = FVector(0.3f, 0.8f, 1.0f);
	/** Amplitude (deg). Pitch nod per step, Yaw / Roll per stride (roll toward the planted foot). */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob")
	FRotator SprintBobRotation = FRotator(0.5f, 0.3f, 0.8f);
	/** Bob scale while zoomed (ADS / flashlight zoom). Applies to all gaits. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SprintBobZoomScale = 0.25f;
	/** Optional waveforms (time 0..1, value -1..1). Step = one footstep, Stride = two. Empty = cosine / sine. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob")
	TObjectPtr<UCurveFloat> SprintBobStepCurve;
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Sprint Bob")
	TObjectPtr<UCurveFloat> SprintBobStrideCurve;

	/** Shared stride phase of all gaits (raw, without SprintStridePhaseOffset). */
	float SprintStridePhase = 0.f;
	float SprintBobZoomWeight = 0.f;

	// =========================================================================
	// Walk / Crouch Bob (same system as the sprint bob, shares its phase and zoom scale)
	// =========================================================================

	/** True = WalkCameraShake / CrouchMoveCameraShake are not played while the matching gait bob is enabled. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Gait Bob")
	bool bGaitBobReplacesMoveShakes = true;
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Gait Bob")
	FPlayerGaitBobSettings WalkBob;
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Gait Bob")
	FPlayerGaitBobSettings CrouchBob = FPlayerGaitBobSettings::MakeCrouchDefault();
	/** Crawl: one stride = one pull of each arm. The phase drives the arm crawl in UPlayerCharacterAnimInstance too. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera|Gait Bob")
	FPlayerGaitBobSettings ProneBob = FPlayerGaitBobSettings::MakeProneDefault();

	enum EGaitIndex : int32 { GaitIndex_Walk = 0, GaitIndex_Crouch, GaitIndex_Sprint, GaitIndex_Prone, GaitIndex_Num };

	// =========================================================================
	// Footsteps: played on the foot plants of the same stride phase (see Docs/PlayerFootstep_Design.md)
	// =========================================================================

	UPROPERTY(EditDefaultsOnly, Category = "Footstep")
	FPlayerFootstepSettings FootstepSettings;

	/** View movement of one rung on a ladder (Docs/Ladder_Design.md). Scaled by the head bob setting of the player. */
	UPROPERTY(EditDefaultsOnly, Category = "Ladder")
	FPlayerLadderBobSettings LadderBob;
	void HandleLadderEvent(ELadderEvent Event, const FVector& Location);
	void UpdateLadderBob(float DeltaTime);
	FVector LadderBobLocation = FVector::ZeroVector;
	FRotator LadderBobRotation = FRotator::ZeroRotator;

	/** Called by UpdateLocomotionBob with the phase before this frame's advance. */
	void TickFootsteps(float PreviousPhase, float Advance, int32 ActiveGait, float Speed, float ReferenceSpeed);
	/** Traces under the foot and plays through UFootstepComponent, then broadcasts OnFootstep. */
	void PlayPlayerFootstep(FPlayerFootstepEvent& Event, float SideSign);
	double LastFootstepTime = -1.0e9;
	/** Stride phase still to be added after a landing (see FPlayerFootstepSettings::bAlignStrideOnLand). */
	float PendingLandPhaseAlignment = 0.f;
	float LandPhaseAlignmentRate = 0.f;
	void PlayPlayerLanding(float FallSpeed);
public:
	/** True when this component plays the landing sound (ACharacterPlayer then skips its own). */
	bool HandlesLandingSound() const { return FootstepSettings.bEnable && FootstepSettings.bPlayOnLand; }
private:

	FPlayerGaitBobSettings MakeSprintGaitBobSettings() const;
	void UpdateLocomotionBob();
	void ResetLocomotionBob();

	uint64 LocomotionBobFrame = MAX_uint64;
	float GaitBobWeight[GaitIndex_Num] = { 0.f, 0.f, 0.f, 0.f };
	float GaitMotionWeight[GaitIndex_Num] = { 0.f, 0.f, 0.f, 0.f };
	FTransform LocomotionBobOffset = FTransform::Identity;


	// =========================================================================
	// Loop Camera Shakes
	// =========================================================================

	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> IdleCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> WalkCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> RunCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> CrouchIdleCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> CrouchMoveCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> AirborneCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> WallRunCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Loop")
	TSubclassOf<UCameraShakeBase> SlideCameraShake;

	// =========================================================================
	// One Shot Camera Shakes
	// =========================================================================

	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> PrimaryJumpCameraShake;

	/** Crouch and stand-up transitions, on the ground only. Empty = no shake for that moment. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Crouch")
	TSubclassOf<UCameraShakeBase> CrouchStartCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Crouch")
	TSubclassOf<UCameraShakeBase> CrouchEndCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Crouch")
	TSubclassOf<UCameraShakeBase> StandStartCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Crouch")
	TSubclassOf<UCameraShakeBase> StandEndCameraShake;
	/** The crouch or stand-up counts as finished this close to the end (0..1 of the capsule change). The capsule eases in, so the exact end comes late. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Crouch", meta = (ClampMin = "0", ClampMax = "0.5"))
	float CrouchShakeEndMargin = 0.05f;
	/** The body touches the ground (prone capsule reached). Empty = none. The crouch shakes do not play while going prone or getting up from it. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Prone")
	TSubclassOf<UCameraShakeBase> ProneDownCameraShake;
	/** Pushing off the ground to get up. Empty = none. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|Prone")
	TSubclassOf<UCameraShakeBase> ProneUpCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> DoubleJumpCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> WallJumpCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> LightLandCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> MediumLandCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> StrongLandCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> WallLandCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> MantleCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> ForwardDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> ForwardRightDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> ForwardLeftDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> RightDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> LeftDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> BackwardDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> BackwardRightDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> BackwardLeftDashCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Camera Shake|One Shot")
	TSubclassOf<UCameraShakeBase> HitCameraShake;
	UPROPERTY(VisibleAnywhere, Category = "Camera Shake")
	TSubclassOf<UCameraShakeBase> CurrentLoopShake;

	// =========================================================================
	// Downed
	// =========================================================================

	UPROPERTY(EditDefaultsOnly, Category = "Downed")
	TSubclassOf<UCameraShakeBase> DownedImpactShake;
	UPROPERTY(EditDefaultsOnly, Category = "Downed")
	TSubclassOf<UCameraShakeBase> DownedFallShake;
	UPROPERTY(EditDefaultsOnly, Category = "Downed")
	TSubclassOf<UCameraShakeBase> DownedFloorImpactShake;
	UPROPERTY(EditDefaultsOnly, Category = "Downed")
	TSubclassOf<UCameraShakeBase> DownedFloorIdleShake;
	UPROPERTY(EditDefaultsOnly, Category = "Downed")
	TSubclassOf<UCameraShakeBase> DownedGoingUpShake;

	FTimerHandle DownFloorImpactTimerHandle;
	FTimerHandle DownGoingUpTimerHandle;

	FTimerDelegate DownedFloorImpactDelegate;
	FTimerDelegate DownedGoingUpShakeDelegate;


	// =========================================================================
	// Death
	// =========================================================================
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	TSubclassOf<UCameraShakeBase> DeathStartCameraShake;
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	TSubclassOf<UCameraShakeBase> DeathFloorHitCameraShake;

private:
	// =========================================================================
	// External Zoom Request
	// =========================================================================
	TMap<FGuid, FActiveCameraZoomRequest> ActiveZoomRequests;

	uint64 NextZoomRequestOrder = 0;

	FGuid CurrentResolvedZoomHandle;

	float CurrentZoomFOVOffset = 0.f;

	float LastZoomBlendOutSpeed = 10.f;

	// =========================================================================
	// External Camera Movement Request
	// =========================================================================
	struct FActiveCameraMovementRequest
	{
		FPlayerCameraMovementRequest Data;
		FVector CurrentLocationOffset = FVector::ZeroVector;
		FRotator CurrentRotationOffset = FRotator::ZeroRotator;
		bool bReleasing = false;
	};

	TMap<FGuid, FActiveCameraMovementRequest> ActiveCameraMovementRequests;

	FVector CurrentExternalLocationOffset = FVector::ZeroVector;

	FRotator CurrentExternalRotationOffset = FRotator::ZeroRotator;

private:
	APlayerCameraManager* GetPlayerCameraManager();
	const FActiveCameraZoomRequest* FindHighestPriorityZoomRequest(FGuid& OutHandle) const;

	void TickExternalCameraRequests(float DeltaTime);
	void TickZoomRequests(float DeltaTime);
	void TickCameraMovementRequests(float DeltaTime);
	void ApplyExternalCameraOffset();
	void TickLeanPresentation(float DeltaTime);
	void RemoveLeanLocationOffset();
	float GetSafeLeanFraction(const FVector& Start, const FVector& Delta) const;
	void RestoreLeanViewRotation();

	float CurrentLeanAlpha = 0.f;
	/** Linear progress toward the lean target, -1..1. CurrentLeanAlpha is this after easing and the wall clamp. */
	float LeanProgress = 0.f;
	float AppliedLeanRoll = 0.f;
	FVector AppliedLeanRelativeOffset = FVector::ZeroVector;
	bool bOwnsLeanRotation = false;
	bool bSavedUsePawnControlRotation = false;
	FRotator SavedLeanRelativeRotation = FRotator::ZeroRotator;
protected:

	void ChangeCameraLoopShake(const TSubclassOf<UCameraShakeBase>& InShake);

	void TickMoveStateCamera(float DeltaTime);
	void TickWallRunStateCamera(float DeltaTime);
	void TickSlideStateCamera(float DeltaTime);
	void TickAirborneStateCamera(float DeltaTime);
	/** Plays the crouch shakes when the capsule starts or finishes going down or up. */
	void TickCrouchTransitionShakes();
	float LastCrouchAlpha = -1.f;
	/** +1 going down, -1 going up, 0 not moved yet. Kept after the end so the eased tail does not count as a new start. */
	int32 CrouchTransitionDirection = 0;
	bool bCrouchTransitionEnded = true;
	bool bWasProneWanted = false;
	bool bProneDownShakePlayed = true;

	void InterpCameraData(const FMovementCameraData& InData, float DeltaTime);

	UFUNCTION()
	void OnAirborne();
	UFUNCTION()
	void OnMove();
	UFUNCTION()
	void OnWallRun();
	UFUNCTION()
	void OnSlide();
	UFUNCTION()
	void OnLand(float ZVelocity);
	UFUNCTION()
	void OnPrimaryJump();
	UFUNCTION()
	void OnDoubleJump();
	UFUNCTION()
	void OnWallJump();
	UFUNCTION()
	void OnMantle();
	UFUNCTION()
	void OnDash(FVector2D MovementInput);
	UFUNCTION()
	void OnDowned();
	void OnDeath();
	void TickMovementPresentation(float DeltaTime);
	void ClearReactionPresentation(APlayerCameraManager* Manager, bool bFadeBackIn);
	void ResetPresentationForDiscontinuity(APlayerCameraManager* Manager, bool bFadeBackIn);
	void ClearExternalCameraBlend();
	void PlayReactionShake(const TSubclassOf<UCameraShakeBase>& Shake);
	bool bHasObservedMovementState = false;
	EMovementState ObservedMovementState{};
	uint32 ObservedMovementResetRevision = 0;
	FRotator ReactionStartRotation = FRotator::ZeroRotator;
	float BaseTargetRoll = 0.f;
	float BaseRollInterpSpeed = 7.f;
	bool bWallRollRecovering = false;
	float WallRecoveryStartRoll = 0.f;
	bool bDeathFloorShakePlayed = false;
	bool bDeathFadeStarted = false;
	TWeakObjectPtr<UCameraShakeBase> MovementLoopShakeInstance;
	/** 재생 중인 루프 흔들림에 적용한 플레이어 설정 배율 */
	float LoopShakeScale = 1.f;
	/** 마지막 확대 요청의 FOV 차이. 확대 진행도를 계산한다. */
	float LastZoomTargetOffset = 0.f;
	/** 플레이어 시야각과 기준 시야각(Idle)의 차이. 이동 상태별 FOV 연출에 똑같이 더한다. */
	float GetPlayerFOVOffset() const;
	TArray<TWeakObjectPtr<UCameraShakeBase>> ReactionShakeInstances;

	UPROPERTY(EditDefaultsOnly, Category = "Camera Transition|Death")
	bool bFadeOnDeath = false;

	void InitCameraShakes();
};