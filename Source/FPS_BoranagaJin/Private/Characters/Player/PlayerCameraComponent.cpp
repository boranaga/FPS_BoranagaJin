


#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerCameraMovementData.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/CrouchCameraShake.h"
#include "SoundSystem/FootstepComponent.h"
#include "Components/CapsuleComponent.h"
#include "Settings/FPSGameUserSettings.h"
//#include "ActorComponents/DamageComponent/ACDamageSystem.h"

#include "Subsystems/WorldSubsystem.h"
#include "CameraAnimationCameraModifier.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Math/RotationMatrix.h"

#include "Camera/CameraComponent.h"
#include "Camera/CameraShakeBase.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "Curves/CurveFloat.h"
#include "Curves/CurveVector.h"
#include "TimerManager.h"


UPlayerCameraComponent::UPlayerCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;

	CrouchStartCameraShake = UCrouchStartCameraShake::StaticClass();
	CrouchEndCameraShake = UCrouchEndCameraShake::StaticClass();
	StandStartCameraShake = UStandStartCameraShake::StaticClass();
	StandEndCameraShake = UStandEndCameraShake::StaticClass();
}

void UPlayerCameraComponent::BeginPlay()
{
	Super::BeginPlay();

	PlayerRef = GetOwner<ACharacterPlayer>();

	if (!IsValid(PlayerRef))
	{
		UE_LOG(LogTemp, Error, TEXT("PlayerCameraComponent: PlayerRef is invalid."));
		return;
	}

	MovementComponent = PlayerRef->GetPlayerMovementComponent();
	PlayerCamera = PlayerRef->GetCameraComponent();
	PlayerController = PlayerRef->GetController<APlayerController>();

	InitCameraShakes();

	if (IsValid(MovementComponent))
	{
		AddTickPrerequisiteComponent(MovementComponent);

		MovementComponent->OnLandDelegate.AddDynamic(this, &UPlayerCameraComponent::OnLand);
		MovementComponent->OnPrimaryJumpDelegate.AddDynamic(this, &UPlayerCameraComponent::OnPrimaryJump);
		MovementComponent->OnWallJumpDelegate.AddDynamic(this, &UPlayerCameraComponent::OnWallJump);
		MovementComponent->OnMantleDelegate.AddDynamic(this, &UPlayerCameraComponent::OnMantle);
		MovementComponent->OnLadderEvent.AddUObject(this, &UPlayerCameraComponent::HandleLadderEvent);
		MovementComponent->OnDashDelegate.AddDynamic(this, &UPlayerCameraComponent::OnDash);
		// Downed/death presentation is entered once from the post-movement state snapshot.
	}

	DownedFloorImpactDelegate.BindWeakLambda(this, [this]()
		{
			if (!IsValid(MovementComponent) || MovementComponent->GetMovementState() != EMovementState::EMS_Downed) return;
			PlayReactionShake(DownedFloorImpactShake);
			PlayReactionShake(DownedFloorIdleShake);
		});

	DownedGoingUpShakeDelegate.BindWeakLambda(this, [this]()
		{
			if (!IsValid(MovementComponent) || MovementComponent->GetMovementState() != EMovementState::EMS_Downed) return;
			PlayReactionShake(DownedGoingUpShake);
		});
}

void UPlayerCameraComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	APlayerCameraManager* Manager = nullptr;
	if (IsValid(PlayerController)) Manager = PlayerController->PlayerCameraManager;
	ResetPresentationForDiscontinuity(Manager, false);
	ResetExternalCameraRequests(true);
	if (IsValid(MovementComponent))
	{
		MovementComponent->OnLandDelegate.RemoveDynamic(this, &UPlayerCameraComponent::OnLand);
		MovementComponent->OnPrimaryJumpDelegate.RemoveDynamic(this, &UPlayerCameraComponent::OnPrimaryJump);
		MovementComponent->OnWallJumpDelegate.RemoveDynamic(this, &UPlayerCameraComponent::OnWallJump);
		MovementComponent->OnMantleDelegate.RemoveDynamic(this, &UPlayerCameraComponent::OnMantle);
		MovementComponent->OnLadderEvent.RemoveAll(this);
		MovementComponent->OnDashDelegate.RemoveDynamic(this, &UPlayerCameraComponent::OnDash);
		RemoveTickPrerequisiteComponent(MovementComponent);
	}
	Super::EndPlay(EndPlayReason);
}


FGuid UPlayerCameraComponent::RequestZoom(const FPlayerCameraZoomRequest& Request)
{
	const FGuid Handle = FGuid::NewGuid();
	FActiveCameraZoomRequest ActiveRequest;
	ActiveRequest.Data = Request;
	ActiveRequest.RequestOrder = ++NextZoomRequestOrder;

	ActiveZoomRequests.Add(Handle, MoveTemp(ActiveRequest));

	return Handle;
}

bool UPlayerCameraComponent::UpdateZoomRequest(const FGuid& Handle, const FPlayerCameraZoomRequest& Request)
{
	FActiveCameraZoomRequest* ActiveRequest = ActiveZoomRequests.Find(Handle);
	if (!ActiveRequest) { return false; }
	ActiveRequest->Data = Request;
	ActiveRequest->RequestOrder = ++NextZoomRequestOrder;
	return true;
}

void UPlayerCameraComponent::ReleaseZoom(const FGuid& Handle)
{
	FActiveCameraZoomRequest* Request = ActiveZoomRequests.Find(Handle);
	if (!Request) { return; }
	if (Handle == CurrentResolvedZoomHandle)
	{
		LastZoomBlendOutSpeed = Request->Data.BlendOutSpeed;
	}
	ActiveZoomRequests.Remove(Handle);
}

FGuid UPlayerCameraComponent::RequestCameraMovement(const FPlayerCameraMovementRequest& Request)
{
	const FGuid Handle = FGuid::NewGuid();
	FActiveCameraMovementRequest ActiveRequest;
	ActiveRequest.Data = Request;
	ActiveCameraMovementRequests.Add(Handle, MoveTemp(ActiveRequest));
	return Handle;
}

bool UPlayerCameraComponent::UpdateCameraMovementRequest(const FGuid& Handle, const FPlayerCameraMovementRequest& Request)
{
	FActiveCameraMovementRequest* ActiveRequest = ActiveCameraMovementRequests.Find(Handle);
	if (!ActiveRequest) { return false; }
	ActiveRequest->Data = Request;
	ActiveRequest->bReleasing = false;
	return true;
}

void UPlayerCameraComponent::ReleaseCameraMovement(const FGuid& Handle)
{
	FActiveCameraMovementRequest* Request = ActiveCameraMovementRequests.Find(Handle);
	if (!Request) { return; }
	Request->bReleasing = true;
}

APlayerCameraManager* UPlayerCameraComponent::GetPlayerCameraManager()
{
	APlayerController* NewController = IsValid(PlayerRef) ? PlayerRef->GetController<APlayerController>() : nullptr;
	if (PlayerController != NewController)
	{
		APlayerCameraManager* OldManager = nullptr;
		if (IsValid(PlayerController)) OldManager = PlayerController->PlayerCameraManager;
		ResetPresentationForDiscontinuity(OldManager, false);
		PlayerController = NewController;
	}
	if (!IsValid(PlayerController) || !IsValid(PlayerController->PlayerCameraManager)) return nullptr;
	return PlayerController->PlayerCameraManager;
}


const FActiveCameraZoomRequest* UPlayerCameraComponent::FindHighestPriorityZoomRequest(FGuid& OutHandle) const
{
	const FActiveCameraZoomRequest* BestRequest = nullptr;
	int32 BestPriority = TNumericLimits<int32>::Lowest();
	uint64 BestOrder = 0;

	for (const TPair<FGuid, FActiveCameraZoomRequest>& Pair : ActiveZoomRequests)
	{
		const FActiveCameraZoomRequest& Request = Pair.Value;
		const int32 Priority = Request.Data.Priority;

		if (!BestRequest || Priority > BestPriority || (Priority == BestPriority && Request.RequestOrder > BestOrder))
		{
			BestRequest = &Request;

			BestPriority = Priority;
			BestOrder = Request.RequestOrder;

			OutHandle = Pair.Key;
		}
	}

	return BestRequest;
}

void UPlayerCameraComponent::TickExternalCameraRequests(float DeltaTime)
{
	TickZoomRequests(DeltaTime);
	TickCameraMovementRequests(DeltaTime);

	ApplyExternalCameraOffset();
}

#pragma region Player Settings
namespace
{
	float GetPlayerShakeScale()
	{
		const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		return Settings ? Settings->CameraShakeScale : 1.f;
	}
}

float UPlayerCameraComponent::GetPlayerFOVOffset() const
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	return Settings ? Settings->FieldOfView - IdleCameraData.TargetFOV : 0.f;
}

float UPlayerCameraComponent::GetZoomSensitivityRatio() const
{
	if (!IsValid(PlayerCamera)) { return 1.f; }
	return UFPSGameUserSettings::GetZoomRatio(PlayerCamera->FieldOfView, PlayerCamera->FieldOfView + CurrentZoomFOVOffset);
}

float UPlayerCameraComponent::GetZoomAlpha() const
{
	// 화면을 확대하지 않는 조준도 조준 감도는 적용한다.
	if (FMath::IsNearlyZero(LastZoomTargetOffset)) { return CurrentResolvedZoomHandle.IsValid() ? 1.f : 0.f; }
	return FMath::Clamp(CurrentZoomFOVOffset / LastZoomTargetOffset, 0.f, 1.f);
}
#pragma endregion

void UPlayerCameraComponent::TickZoomRequests(float DeltaTime)
{
	if (!IsValid(PlayerCamera)) { return; }
	FGuid BestHandle;
	const FActiveCameraZoomRequest* Request = FindHighestPriorityZoomRequest(BestHandle);
	float TargetFOVOffset = 0.f;
	float InterpSpeed = LastZoomBlendOutSpeed;
	if (Request)
	{
		const float TargetFOV = FMath::Clamp(Request->Data.TargetFOV, 5.f, 170.f);
		TargetFOVOffset = TargetFOV - PlayerCamera->FieldOfView;
		LastZoomTargetOffset = TargetFOVOffset;
		InterpSpeed = Request->Data.BlendInSpeed;
		CurrentResolvedZoomHandle = BestHandle;
	}
	else
	{
		CurrentResolvedZoomHandle.Invalidate();
	}

	//MEMO: �̷����ϸ� ���������� Interp �Ǵ� ���� �ƴ϶�, ���������� Interp�Ǵ� �� �ƴѰ�? Interp �Լ� ���� ���캸�ƾ���.
	CurrentZoomFOVOffset = FMath::FInterpTo(CurrentZoomFOVOffset, TargetFOVOffset, DeltaTime, InterpSpeed);

	if (!Request && FMath::IsNearlyZero(CurrentZoomFOVOffset, 0.01f))
	{
		CurrentZoomFOVOffset = 0.f;
	}
}

void UPlayerCameraComponent::TickCameraMovementRequests(float DeltaTime)
{
	CurrentExternalLocationOffset = FVector::ZeroVector;
	CurrentExternalRotationOffset = FRotator::ZeroRotator;
	TArray<FGuid> RemoveRequests;

	for (TPair<FGuid, FActiveCameraMovementRequest>& Pair : ActiveCameraMovementRequests)
	{
		FActiveCameraMovementRequest& Request = Pair.Value;
		const float Weight = FMath::Max(Request.Data.Weight, 0.f);

		FVector TargetLocation = FVector::ZeroVector;
		FRotator TargetRotation = FRotator::ZeroRotator;

		float InterpSpeed = Request.Data.BlendOutSpeed;

		if (!Request.bReleasing)
		{
			TargetLocation = Request.Data.LocationOffset * Weight;
			TargetRotation = FRotator(
				Request.Data.RotationOffset.Pitch * Weight,
				Request.Data.RotationOffset.Yaw * Weight,
				Request.Data.RotationOffset.Roll * Weight
			);
			InterpSpeed = Request.Data.BlendInSpeed;
		}

		Request.CurrentLocationOffset =
			FMath::VInterpTo(
				Request.CurrentLocationOffset,
				TargetLocation,
				DeltaTime,
				InterpSpeed
			);

		Request.CurrentRotationOffset =
			FMath::RInterpTo(
				Request.CurrentRotationOffset,
				TargetRotation,
				DeltaTime,
				InterpSpeed
			);

		CurrentExternalLocationOffset += Request.CurrentLocationOffset;
		CurrentExternalRotationOffset += Request.CurrentRotationOffset;

		if (Request.bReleasing &&
			Request.CurrentLocationOffset.IsNearlyZero(0.01f) &&
			Request.CurrentRotationOffset.IsNearlyZero(0.01f))
		{
			RemoveRequests.Add(Pair.Key);
		}
	}

	for (const FGuid& Handle : RemoveRequests)
	{
		ActiveCameraMovementRequests.Remove(Handle);
	}
}

void UPlayerCameraComponent::ApplyExternalCameraOffset()
{
	if (!IsValid(PlayerCamera)) { return; }
	// ���� �������� External Layer ����
	PlayerCamera->ClearAdditiveOffset();

	const FTransform CameraOffset(
		FQuat(CurrentExternalRotationOffset),
		CurrentExternalLocationOffset,
		FVector::OneVector
	);

	// Sprint bob is applied on top of the external layer, in camera-local space (view only: aim and the
	// camera component transform are untouched; the weapon follows it in UPlayerCharacterAnimInstance).
	UpdateLocomotionBob();
	const FTransform FinalOffset = LocomotionBobOffset * CameraOffset;

	PlayerCamera->AddAdditiveOffset(FinalOffset, CurrentZoomFOVOffset);
}

void UPlayerCameraComponent::ChangeCameraLoopShake(const TSubclassOf<UCameraShakeBase>& InShake)
{
	APlayerCameraManager* Manager = GetPlayerCameraManager();
	if (!IsValid(Manager)) return;
	const float Scale = GetPlayerShakeScale();
	if (CurrentLoopShake == InShake && LoopShakeScale == Scale && (!InShake || Scale <= 0.f || MovementLoopShakeInstance.IsValid())) return;
	if (UCameraShakeBase* Instance = MovementLoopShakeInstance.Get()) Manager->StopCameraShake(Instance, false);
	MovementLoopShakeInstance.Reset();
	CurrentLoopShake = InShake;
	LoopShakeScale = Scale;
	if (InShake && Scale > 0.f) MovementLoopShakeInstance = Manager->StartCameraShake(InShake, Scale);
}


UCameraShakeBase* UPlayerCameraComponent::RequestCameraShake(TSubclassOf<UCameraShakeBase> ShakeClass, float Scale)
{
	Scale *= GetPlayerShakeScale();
	if (!ShakeClass || !FMath::IsFinite(Scale) || Scale <= 0.f) { return nullptr; }
	APlayerCameraManager* CameraManager = GetPlayerCameraManager();
	if (!IsValid(CameraManager)) { return nullptr; }
	return CameraManager->StartCameraShake(ShakeClass, Scale);
}

void UPlayerCameraComponent::StopCameraShake(UCameraShakeBase* ShakeInstance, bool bImmediately)
{
	if (!IsValid(ShakeInstance)) { return; }
	APlayerCameraManager* CameraManager = GetPlayerCameraManager();
	if (!IsValid(CameraManager)) { return; }
	CameraManager->StopCameraShake(ShakeInstance, bImmediately);
}


void UPlayerCameraComponent::PlayOneShotCameraShake(const TSubclassOf<UCameraShakeBase>& InShake)
{
	RequestCameraShake(InShake, 1.f);
}

void UPlayerCameraComponent::ResetExternalCameraRequests(bool bImmediate)
{
	ActiveZoomRequests.Empty();
	CurrentResolvedZoomHandle.Invalidate();

	if (bImmediate)
	{
		ActiveCameraMovementRequests.Empty();
		CurrentZoomFOVOffset = 0.f;
		CurrentExternalLocationOffset = FVector::ZeroVector;
		CurrentExternalRotationOffset = FRotator::ZeroRotator;
		if (IsValid(PlayerCamera))
		{
			PlayerCamera->ClearAdditiveOffset();
		}
		return;
	}

	for (TPair<FGuid, FActiveCameraMovementRequest>& Pair : ActiveCameraMovementRequests)
	{
		Pair.Value.bReleasing = true;
	}
}

void UPlayerCameraComponent::OnDamaged(float ShakeScale)
{
	RequestCameraShake(HitCameraShake, ShakeScale);
}


void UPlayerCameraComponent::TickMoveStateCamera(float DeltaTime)
{
	if (MovementComponent->GetMovementState() == EMovementState::EMS_Move)
	{
		if (MovementComponent->IsCrouching())
		{
			if (MovementComponent->GetActualVelocity().IsNearlyZero(0.5))
			{
				ChangeCameraLoopShake(CrouchIdleCameraShake);
			}
			else
			{
				ChangeCameraLoopShake((bGaitBobReplacesMoveShakes && CrouchBob.bEnable) ? nullptr : CrouchMoveCameraShake);
			}

			// The camera height follows the capsule, so standing up raises both together in one motion.
			// Prone continues below the crouch on the same capsule, so stand, crouch and prone blend in one line.
			FMovementCameraData Data = CrouchCameraData;
			Data.TargetCameraPosition = FMath::Lerp(IdleCameraData.TargetCameraPosition, CrouchCameraData.TargetCameraPosition,
				MovementComponent->GetCrouchAlpha());
			Data.TargetCameraPosition = FMath::Lerp(Data.TargetCameraPosition, ProneCameraPosition, MovementComponent->GetProneAlpha());
			if (MovementComponent->IsProne() && !MovementComponent->GetActualVelocity().IsNearlyZero(0.5))
			{
				// The crawl bob replaces the crouch walk shake, like the walk / crouch bobs do.
				ChangeCameraLoopShake((bGaitBobReplacesMoveShakes && ProneBob.bEnable) ? nullptr : CrouchMoveCameraShake);
			}
			InterpCameraData(Data, DeltaTime);
		}
		else
		{
			if (MovementComponent->GetActualVelocity().IsNearlyZero(0.5))
			{
				ChangeCameraLoopShake(IdleCameraShake);

				InterpCameraData(IdleCameraData, DeltaTime);
			}
			else if (MovementComponent->IsRunning())
			{
				ChangeCameraLoopShake((bEnableSprintBob && bSprintBobReplacesRunShake) ? nullptr : RunCameraShake);

				InterpCameraData(RunCameraData, DeltaTime);
			}
			else
			{
				ChangeCameraLoopShake((bGaitBobReplacesMoveShakes && WalkBob.bEnable) ? nullptr : WalkCameraShake);

				if (MovementComponent->GetMovementInputVector().Y < 0.f)
				{
					InterpCameraData(WalkBackwardCameraData, DeltaTime);
				}
				else if (MovementComponent->GetMovementInputVector().IsZero())
				{
					InterpCameraData(IdleCameraData, DeltaTime);
				}
				else
				{
					InterpCameraData(WalkHorizontalCameraData, DeltaTime);
				}
			}
		}
	}
}

void UPlayerCameraComponent::TickCrouchTransitionShakes()
{
	// Prone: one shake when the body touches the ground, one when pushing off it. The crouch shakes stay out of it.
	const bool bProneWanted = MovementComponent->IsProneWanted();
	const bool bProneOnGround = MovementComponent->GetMovementState() == EMovementState::EMS_Move;
	if (bProneWanted != bWasProneWanted)
	{
		bWasProneWanted = bProneWanted;
		bProneDownShakePlayed = !bProneWanted;
		// Getting up from the ground, not from halfway down.
		if (!bProneWanted && bProneOnGround && MovementComponent->GetProneAlpha() >= 1.f - CrouchShakeEndMargin) PlayOneShotCameraShake(ProneUpCameraShake);
	}
	if (!bProneDownShakePlayed && MovementComponent->GetProneAlpha() >= 1.f - CrouchShakeEndMargin)
	{
		bProneDownShakePlayed = true;
		if (bProneOnGround) PlayOneShotCameraShake(ProneDownCameraShake);
	}
	if (bProneWanted || MovementComponent->IsProneTransitioning())
	{
		// The crouch logic restarts from wherever the capsule is when prone lets go of it, without a start shake.
		LastCrouchAlpha = MovementComponent->GetCrouchAlpha();
		CrouchTransitionDirection = 0;
		bCrouchTransitionEnded = true;
		return;
	}

	const float Alpha = MovementComponent->GetCrouchAlpha();
	if (LastCrouchAlpha < 0.f)
	{
		LastCrouchAlpha = Alpha;
		return;
	}
	const float Delta = Alpha - LastCrouchAlpha;
	LastCrouchAlpha = Alpha;

	// Only standing on the ground: the slide and the tuck in the air have their own camera.
	const EMovementState State = MovementComponent->GetMovementState();
	const bool bOnGround = State == EMovementState::EMS_Move;
	const float Margin = FMath::Clamp(CrouchShakeEndMargin, 0.f, 0.5f);
	const int32 Direction = Delta > KINDA_SMALL_NUMBER ? 1 : (Delta < -KINDA_SMALL_NUMBER ? -1 : 0);

	// A start is a change of direction, so a stand-up blocked by a ceiling that resumes later plays no second start.
	if (Direction != 0 && Direction != CrouchTransitionDirection)
	{
		CrouchTransitionDirection = Direction;
		// Turning back right at the end is too small a move for a start and an end.
		const bool bFarFromEnd = Direction > 0 ? Alpha < 1.f - Margin : Alpha > Margin;
		bCrouchTransitionEnded = !bFarFromEnd;
		if (bOnGround && bFarFromEnd)
		{
			PlayOneShotCameraShake(Direction > 0 ? CrouchStartCameraShake : StandStartCameraShake);
		}
	}

	if (bCrouchTransitionEnded) return;
	const bool bReachedEnd = CrouchTransitionDirection > 0 ? Alpha >= 1.f - Margin : Alpha <= Margin;
	if (CrouchTransitionDirection != 0 && bReachedEnd)
	{
		bCrouchTransitionEnded = true;
		if (bOnGround) PlayOneShotCameraShake(CrouchTransitionDirection > 0 ? CrouchEndCameraShake : StandEndCameraShake);
	}
}

void UPlayerCameraComponent::TickWallRunStateCamera(float DeltaTime)
{
	if (MovementComponent->GetMovementState() == EMovementState::EMS_WallRun)
	{
		InterpCameraData(WallRunCameraData, DeltaTime);
	}
}

void UPlayerCameraComponent::TickSlideStateCamera(float DeltaTime)
{
	if (MovementComponent->GetMovementState() == EMovementState::EMS_Slide)
	{
		InterpCameraData(SlideCameraData, DeltaTime);
	}
}

void UPlayerCameraComponent::TickAirborneStateCamera(float DeltaTime)
{
	if (MovementComponent->GetMovementState() == EMovementState::EMS_Airborne)
	{
		InterpCameraData(FallCameraData, DeltaTime);
	}
}

void UPlayerCameraComponent::InterpCameraData(const FMovementCameraData& InData, float DeltaTime)
{
	if (!IsValid(PlayerCamera) || !IsValid(MovementComponent) || !IsValid(PlayerController)) return;
	const float TargetFOV = FMath::Clamp(InData.TargetFOV + GetPlayerFOVOffset(), 5.f, 170.f);
	PlayerCamera->SetFieldOfView(FMath::FInterpTo(PlayerCamera->FieldOfView, TargetFOV, DeltaTime, InData.FOVInterpSpeed));
	PlayerCamera->PostProcessSettings.DepthOfFieldFocalDistance = FMath::FInterpTo(
		PlayerCamera->PostProcessSettings.DepthOfFieldFocalDistance, InData.TargetFocalDistance, DeltaTime, InData.FocalDistanceInterpSpeed);
	PlayerCamera->SetRelativeLocation(FMath::VInterpTo(PlayerCamera->GetRelativeLocation(),
		InData.TargetCameraPosition, DeltaTime, InData.CameraPositionInterpSpeed));
	// Only TickMovementPresentation writes the final control rotation.
	BaseTargetRoll = FMath::IsFinite(InData.TargetCameraRoll) ? InData.TargetCameraRoll : 0.f;
	BaseRollInterpSpeed = FMath::IsFinite(InData.CameraRotationInterpSpeed) ? FMath::Max(0.f, InData.CameraRotationInterpSpeed) : 7.f;
}


// Called every frame
void UPlayerCameraComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!IsValid(PlayerRef) || !IsValid(MovementComponent) || !IsValid(PlayerCamera))
	{
		ResetLeanPresentation();
		return;
	}
	APlayerCameraManager* Manager = GetPlayerCameraManager();
	if (!IsValid(PlayerController) || !IsValid(Manager))
	{
		ResetLeanPresentation();
		return;
	}
	// 흔들림 설정이 바뀌면 재생 중인 루프 흔들림을 새 배율로 다시 시작한다.
	if (LoopShakeScale != GetPlayerShakeScale()) { ChangeCameraLoopShake(TSubclassOf<UCameraShakeBase>(CurrentLoopShake)); }
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) return;

	// Existing camera transitions must always interpolate from the neutral base.
	RemoveLeanLocationOffset();

	const EMovementState State = MovementComponent->GetMovementState();
	const bool bReaction = State == EMovementState::EMS_Downed || State == EMovementState::EMS_Dead;
	const uint32 Revision = MovementComponent->GetMovementResetRevision();
	if (ObservedMovementResetRevision != Revision)
	{
		ResetPresentationForDiscontinuity(Manager, State != EMovementState::EMS_Dead);
		ObservedMovementResetRevision = Revision;
	}
	if (!bHasObservedMovementState || State != ObservedMovementState)
	{
		const bool bWasDowned = bHasObservedMovementState && ObservedMovementState == EMovementState::EMS_Downed;
		const bool bWasDead = bHasObservedMovementState && ObservedMovementState == EMovementState::EMS_Dead;
		ClearReactionPresentation(Manager, bWasDead && State != EMovementState::EMS_Dead);
		// A normal recovery from downed restores the pre-fall view. A teleport reset
		// instead uses the new controller rotation and never restores the old view.
		if (bWasDowned && !bReaction) PlayerController->SetControlRotation(ReactionStartRotation);
		bHasObservedMovementState = true;
		ObservedMovementState = State;
		if (State == EMovementState::EMS_WallRun) OnWallRun();
		if (bReaction)
		{
			ResetLeanPresentation();
			MovementComponent->ResetLeanInput();
			ReactionStartRotation = PlayerController->GetControlRotation();
			ChangeCameraLoopShake(nullptr);
			ClearExternalCameraBlend();
			if (State == EMovementState::EMS_Downed) OnDowned();
			else OnDeath();
		}
	}

	BaseTargetRoll = 0.f;
	BaseRollInterpSpeed = 7.f;
	if (!bReaction)
	{
		TickMoveStateCamera(DeltaTime);
		TickWallRunStateCamera(DeltaTime);
		TickSlideStateCamera(DeltaTime);
		TickAirborneStateCamera(DeltaTime);
		TickCrouchTransitionShakes();
		// State may be unchanged after a reset, so don't rely solely on entry delegates.
		if (State == EMovementState::EMS_Airborne) ChangeCameraLoopShake(AirborneCameraShake);
		else if (State == EMovementState::EMS_WallRun) ChangeCameraLoopShake(WallRunCameraShake);
		else if (State == EMovementState::EMS_Slide) ChangeCameraLoopShake(SlideCameraShake);
		else if (State == EMovementState::EMS_Mantle) ChangeCameraLoopShake(nullptr);
		else if (State == EMovementState::EMS_Ladder)
		{
			ChangeCameraLoopShake(nullptr);
			InterpCameraData(IdleCameraData, DeltaTime);
		}
	}
	TickMovementPresentation(DeltaTime);
	if (!bReaction)
	{
		TickLeanPresentation(DeltaTime);
		TickExternalCameraRequests(DeltaTime);
	}
	else
	{
		ResetLocomotionBob();
		if (IsValid(PlayerCamera)) PlayerCamera->ClearAdditiveOffset();
	}
}


void UPlayerCameraComponent::RemoveLeanLocationOffset()
{
	if (IsValid(PlayerCamera) && !AppliedLeanRelativeOffset.IsZero())
	{
		PlayerCamera->SetRelativeLocation(PlayerCamera->GetRelativeLocation() - AppliedLeanRelativeOffset);
	}
	AppliedLeanRelativeOffset = FVector::ZeroVector;
}

void UPlayerCameraComponent::RestoreLeanViewRotation()
{
	if (bOwnsLeanRotation && IsValid(PlayerCamera))
	{
		PlayerCamera->bUsePawnControlRotation = bSavedUsePawnControlRotation;
		if (bSavedUsePawnControlRotation && IsValid(PlayerRef) && IsValid(PlayerRef->GetController()))
			PlayerCamera->SetWorldRotation(PlayerRef->GetViewRotation());
		else
			PlayerCamera->SetRelativeRotation(SavedLeanRelativeRotation);
	}
	bOwnsLeanRotation = false;
	AppliedLeanRoll = 0.f;
}

void UPlayerCameraComponent::ResetLeanPresentation()
{
	RemoveLeanLocationOffset();
	RestoreLeanViewRotation();
	CurrentLeanAlpha = 0.f;
	LeanProgress = 0.f;
}

void UPlayerCameraComponent::RefreshLeanViewRotation()
{
	if (!bOwnsLeanRotation || !IsValid(PlayerCamera) || !IsValid(PlayerRef)) return;
	if (!IsValid(PlayerRef->GetController()))
	{
		ResetLeanPresentation();
		return;
	}
	// Positive FRotator roll tilts the camera to the right. Compose in camera-local X,
	// rather than writing lean into the controller's existing WallRun/base roll.
	const FQuat LeanRotation = FRotator(0.f, 0.f, AppliedLeanRoll).Quaternion();
	if (bSavedUsePawnControlRotation)
	{
		const FRotator ViewRotation = PlayerRef->GetViewRotation();
		if (!ViewRotation.ContainsNaN())
			PlayerCamera->SetWorldRotation(ViewRotation.Quaternion() * LeanRotation);
	}
	else
	{
		PlayerCamera->SetRelativeRotation(SavedLeanRelativeRotation.Quaternion() * LeanRotation);
	}
}

float UPlayerCameraComponent::GetSafeLeanFraction(const FVector& Start, const FVector& Delta) const
{
	if (!IsValid(MovementComponent)) return 0.f;
	const FPlayerLeanSettings& Lean = MovementComponent->GetLeanSettings();
	if (!Lean.bCheckLeanCollision || Delta.IsNearlyZero()) return 1.f;
	UWorld* World = GetWorld();
	if (!IsValid(World) || !IsValid(PlayerRef)) return 0.f;
	const float Radius = Lean.LeanCollisionRadius;
	const float Padding = Lean.LeanCollisionPadding;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PlayerLean), false, PlayerRef.Get());
	// Ignore the player's attached equipment as well as the owning pawn.
	TArray<AActor*> AttachedActors;
	PlayerRef->GetAttachedActors(AttachedActors, true, true);
	Params.AddIgnoredActors(AttachedActors);
	// Sweep a little beyond the requested center so the clearance is enforced even
	// when a single frame advances less than Padding (prevents jitter at high FPS).
	const float Distance = static_cast<float>(Delta.Size());
	const FVector SweepDelta = Delta * (1.f + Padding / Distance);
	FHitResult Hit;
	if (!World->SweepSingleByChannel(Hit, Start, Start + SweepDelta, FQuat::Identity,
		Lean.LeanCollisionChannel.GetValue(), FCollisionShape::MakeSphere(Radius), Params)) return 1.f;
	if (Hit.bStartPenetrating) return 0.f;
	return FMath::Clamp((Hit.Time * (Distance + Padding) - Padding) / Distance, 0.f, 1.f);
}

void UPlayerCameraComponent::TickLeanPresentation(float DeltaTime)
{
	if (!IsValid(PlayerCamera) || !IsValid(MovementComponent) || !IsValid(PlayerController))
	{
		ResetLeanPresentation();
		return;
	}
	// Validated when the movement component applies its DataTable row.
	const FPlayerLeanSettings& Lean = MovementComponent->GetLeanSettings();
	const float Target = Lean.bEnableLean ? MovementComponent->GetLeanInputDirection() : 0.f;
	const float Duration = FMath::IsNearlyZero(Target) ? Lean.LeanOutTime : Lean.LeanInTime;
	const float SafeDuration = FMath::IsFinite(Duration) ? FMath::Clamp(Duration, 0.01f, 2.f) : 0.18f;
	// Constant-rate signed progress gives a predictable full lean/return duration.
	// Switching direction passes through zero, without accumulating transforms.
	LeanProgress = FMath::FInterpConstantTo(LeanProgress, Target, DeltaTime, 1.f / SafeDuration);
	// Easing works on the distance from upright, so a switch of side eases out, passes through zero and eases in.
	float Candidate = Lean.bSmoothLean ? FMath::Sign(LeanProgress) * FMath::SmoothStep(0.f, 1.f, FMath::Abs(LeanProgress)) : LeanProgress;
	// Test the progress, not the eased value: at a high frame rate the first eased step can be below the threshold.
	if (FMath::IsNearlyZero(LeanProgress, 0.0001f))
	{
		ResetLeanPresentation();
		return;
	}
	const float Distance = Lean.LeanDistance;
	const float Drop = Lean.LeanDownOffset;
	const float RollAngle = Lean.LeanRollAngle;
	const FRotator ViewRotation = PlayerController->GetControlRotation();
	if (ViewRotation.ContainsNaN()) { ResetLeanPresentation(); return; }
	const FVector Right = FRotationMatrix(FRotator(0.f, ViewRotation.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	const FVector BaseWorldLocation = PlayerCamera->GetComponentLocation();
	const FVector BaseRelativeLocation = PlayerCamera->GetRelativeLocation();
	const FVector RequestedDelta = Right * (Distance * Candidate) - FVector::UpVector * (Drop * FMath::Abs(Candidate));
	const float SafeFraction = GetSafeLeanFraction(BaseWorldLocation, RequestedDelta);
	// Collision clamps the same alpha used for translation AND roll. Retraction is
	// immediate if a moving obstacle would otherwise leave the camera inside a wall.
	if (SafeFraction < 1.f)
	{
		Candidate *= SafeFraction;
		// Keep the progress where the wall stopped the camera, so the lean carries on smoothly once the wall is gone.
		const float Shown = FMath::Clamp(FMath::Abs(Candidate), 0.f, 1.f);
		const float Progress = Lean.bSmoothLean ? 0.5f - FMath::Sin(FMath::Asin(1.f - 2.f * Shown) / 3.f) : Shown;
		LeanProgress = FMath::Sign(Candidate) * Progress;
	}
	CurrentLeanAlpha = Candidate;
	if (FMath::IsNearlyZero(LeanProgress, 0.0001f)) { ResetLeanPresentation(); return; }

	PlayerCamera->SetWorldLocation(BaseWorldLocation + RequestedDelta * SafeFraction);
	AppliedLeanRelativeOffset = PlayerCamera->GetRelativeLocation() - BaseRelativeLocation;
	AppliedLeanRoll = RollAngle * CurrentLeanAlpha;
	if (!bOwnsLeanRotation)
	{
		bSavedUsePawnControlRotation = PlayerCamera->bUsePawnControlRotation;
		SavedLeanRelativeRotation = PlayerCamera->GetRelativeRotation();
		bOwnsLeanRotation = true;
	}
	// UCameraComponent::GetCameraView would otherwise overwrite the component's roll.
	PlayerCamera->bUsePawnControlRotation = false;
	RefreshLeanViewRotation();
}

void UPlayerCameraComponent::OnAirborne()
{
	ChangeCameraLoopShake(AirborneCameraShake);
}

void UPlayerCameraComponent::OnMove()
{

}

void UPlayerCameraComponent::OnWallRun()
{
	PlayOneShotCameraShake(WallLandCameraShake);

}

void UPlayerCameraComponent::OnSlide()
{
	ChangeCameraLoopShake(SlideCameraShake);
}

void UPlayerCameraComponent::OnMantle()
{
	PlayOneShotCameraShake(MantleCameraShake);
}


void UPlayerCameraComponent::OnPrimaryJump()
{
	PlayOneShotCameraShake(PrimaryJumpCameraShake);
}

void UPlayerCameraComponent::OnDoubleJump()
{
	PlayOneShotCameraShake(DoubleJumpCameraShake);
}

void UPlayerCameraComponent::OnWallJump()
{
	PlayOneShotCameraShake(WallJumpCameraShake);
}

void UPlayerCameraComponent::OnLand(float ZVelocity)
{
	const float FallSpeed = FMath::IsFinite(ZVelocity) ? -ZVelocity : 0.f;
	PlayPlayerLanding(FallSpeed);

	if (ZVelocity < -2800.f)
	{
		PlayOneShotCameraShake(StrongLandCameraShake);
	}
	else if (ZVelocity < -1800.f)
	{
		PlayOneShotCameraShake(MediumLandCameraShake);
	}
	else if (ZVelocity <= -800.f)
	{
		PlayOneShotCameraShake(LightLandCameraShake);
	}
}

void UPlayerCameraComponent::OnDash(FVector2D MovementInput)
{
	if (MovementInput.IsNearlyZero(0.001))
	{
		PlayOneShotCameraShake(ForwardDashCameraShake);
	}
	else if (MovementInput.Y > 0.f)
	{
		if (MovementInput.X > 0.f)
		{
			PlayOneShotCameraShake(ForwardRightDashCameraShake);
		}
		else if (MovementInput.X < 0.f)
		{
			PlayOneShotCameraShake(ForwardLeftDashCameraShake);
		}
		else
		{
			PlayOneShotCameraShake(ForwardDashCameraShake);
		}
	}
	else if (MovementInput.Y < 0.f)
	{
		if (MovementInput.X > 0.f)
		{
			PlayOneShotCameraShake(BackwardRightDashCameraShake);
		}
		else if (MovementInput.X < 0.f)
		{
			PlayOneShotCameraShake(BackwardLeftDashCameraShake);
		}
		else
		{
			PlayOneShotCameraShake(BackwardDashCameraShake);
		}
	}
	else
	{
		if (MovementInput.X > 0.f)
		{
			PlayOneShotCameraShake(RightDashCameraShake);
		}
		else if (MovementInput.X < 0.f)
		{
			PlayOneShotCameraShake(LeftDashCameraShake);
		}
		else
		{
			PlayOneShotCameraShake(ForwardDashCameraShake);
		}
	}

}

void UPlayerCameraComponent::OnDowned()
{
	if (!GetWorld()) return;
	PlayReactionShake(DownedImpactShake);

	GetWorld()->GetTimerManager().SetTimer(DownFloorImpactTimerHandle, DownedFloorImpactDelegate, 0.4f, false);
	GetWorld()->GetTimerManager().SetTimer(DownGoingUpTimerHandle, DownedGoingUpShakeDelegate, 1.2f, false);

}

void UPlayerCameraComponent::OnDeath()
{
	// Death timing is sampled from the movement state, not from untracked timers.
	PlayReactionShake(DeathStartCameraShake);
}


void UPlayerCameraComponent::InitCameraShakes()
{
	if (!IsValid(CameraDataTable))
	{
		UE_LOG(LogTemp, Warning, TEXT("PlayerCamera: CameraDataTable missing; using component defaults."));
		return;
	}
	const FPlayerCameraMovementRow* Row = CameraDataTable->FindRow<FPlayerCameraMovementRow>("Player", "");
	if (!Row) return;

	IdleCameraData = Row->IdleCameraData;
	WalkHorizontalCameraData = Row->WalkHorizontalCameraData;
	WalkBackwardCameraData = Row->WalkBackwardCameraData;
	RunCameraData = Row->RunCameraData;
	WallRunCameraData = Row->WallRunCameraData;
	SlideCameraData = Row->SlideCameraData;
	FallCameraData = Row->FallCameraData;
	CrouchCameraData = Row->CrouchCameraData;
	IdleCameraShake = Row->IdleCameraShake;
	WalkCameraShake = Row->WalkCameraShake;
	RunCameraShake = Row->RunCameraShake;
	CrouchIdleCameraShake = Row->CrouchIdleCameraShake;
	CrouchMoveCameraShake = Row->CrouchMoveCameraShake;
	AirborneCameraShake = Row->AirborneCameraShake;
	WallRunCameraShake = Row->WallRunCameraShake;
	SlideCameraShake = Row->SlideCameraShake;
	PrimaryJumpCameraShake = Row->PrimaryJumpCameraShake;
	DoubleJumpCameraShake = Row->DoubleJumpCameraShake;
	WallJumpCameraShake = Row->WallJumpCameraShake;
	LightLandCameraShake = Row->LightLandCameraShake;
	MediumLandCameraShake = Row->MediumLandCameraShake;
	StrongLandCameraShake = Row->StrongLandCameraShake;
	WallLandCameraShake = Row->WallLandCameraShake;
	MantleCameraShake = Row->MantleCameraShake;
	ForwardDashCameraShake = Row->ForwardDashCameraShake;
	ForwardRightDashCameraShake = Row->ForwardRightDashCameraShake;
	ForwardLeftDashCameraShake = Row->ForwardLeftDashCameraShake;
	LeftDashCameraShake = Row->LeftDashCameraShake;
	RightDashCameraShake = Row->RightDashCameraShake;
	BackwardDashCameraShake = Row->BackwardDashCameraShake;
	BackwardRightDashCameraShake = Row->BackwardRightDashCameraShake;
	BackwardLeftDashCameraShake = Row->BackwardLeftDashCameraShake;
	HitCameraShake = Row->HitCameraShake;
}


void UPlayerCameraComponent::PlayReactionShake(const TSubclassOf<UCameraShakeBase>& Shake)
{
	if (UCameraShakeBase* Instance = RequestCameraShake(Shake, 1.f)) ReactionShakeInstances.Add(Instance);
}

void UPlayerCameraComponent::ClearReactionPresentation(APlayerCameraManager* Manager, bool bFadeBackIn)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(DownFloorImpactTimerHandle);
		World->GetTimerManager().ClearTimer(DownGoingUpTimerHandle);
	}
	if (IsValid(Manager))
	{
		for (const TWeakObjectPtr<UCameraShakeBase>& WeakShake : ReactionShakeInstances)
			if (UCameraShakeBase* Shake = WeakShake.Get()) Manager->StopCameraShake(Shake, true);
		if (bDeathFadeStarted)
		{
			Manager->StopCameraFade();
			if (bFadeBackIn) Manager->StartCameraFade(1.f, 0.f, 1.f, FLinearColor::Black, true, false);
		}
	}
	ReactionShakeInstances.Reset();
	bDeathFloorShakePlayed = false;
	bDeathFadeStarted = false;
	bWallRollRecovering = false;
	WallRecoveryStartRoll = 0.f;
}

void UPlayerCameraComponent::ClearExternalCameraBlend()
{
	// Keep live owner handles. For example, a restored/equipped flashlight may
	// still own its zoom request; zero only the cached presentation offsets.
	CurrentResolvedZoomHandle.Invalidate();
	CurrentZoomFOVOffset = 0.f;
	CurrentExternalLocationOffset = FVector::ZeroVector;
	CurrentExternalRotationOffset = FRotator::ZeroRotator;
	for (auto It = ActiveCameraMovementRequests.CreateIterator(); It; ++It)
	{
		if (It.Value().bReleasing) { It.RemoveCurrent(); continue; }
		It.Value().CurrentLocationOffset = FVector::ZeroVector;
		It.Value().CurrentRotationOffset = FRotator::ZeroRotator;
	}
	if (IsValid(PlayerCamera)) PlayerCamera->ClearAdditiveOffset();
}

void UPlayerCameraComponent::ResetPresentationForDiscontinuity(APlayerCameraManager* Manager, bool bFadeBackIn)
{
	ResetLeanPresentation();
	ClearReactionPresentation(Manager, bFadeBackIn);
	if (IsValid(Manager))
		if (UCameraShakeBase* Shake = MovementLoopShakeInstance.Get()) Manager->StopCameraShake(Shake, true);
	MovementLoopShakeInstance.Reset();
	CurrentLoopShake = nullptr;
	bHasObservedMovementState = false;
	ResetLocomotionBob();
	ClearExternalCameraBlend();
	if (IsValid(PlayerCamera) && IsValid(PlayerRef))
	{
		PlayerCamera->SetRelativeLocation(PlayerRef->GetDefaultCameraRelativeLocation());
		PlayerCamera->SetFieldOfView(IdleCameraData.TargetFOV + GetPlayerFOVOffset());
	}
}

void UPlayerCameraComponent::TickMovementPresentation(float DeltaTime)
{
	const EMovementState State = MovementComponent->GetMovementState();
	const FPlayerMovementCameraPresentation Data = MovementComponent->GetCameraPresentation();
	FRotator Rotation = PlayerController->GetControlRotation();
	if (State == EMovementState::EMS_Downed || State == EMovementState::EMS_Dead)
	{
		const FVector Offset = IsValid(Data.PositionCurve) ? Data.PositionCurve->GetVectorValue(Data.StateElapsed) : FVector::ZeroVector;
		if (!Offset.ContainsNaN()) PlayerCamera->SetRelativeLocation(PlayerRef->GetDefaultCameraRelativeLocation() + Offset);
		const FVector Angles = IsValid(Data.RotationCurve) ? Data.RotationCurve->GetVectorValue(Data.StateElapsed) : FVector::ZeroVector;
		if (!Angles.ContainsNaN())
		{
			Rotation = ReactionStartRotation + FRotator(Angles.Y, Angles.Z, Angles.X);
			Rotation.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Rotation.Pitch), -90.0, 90.0);
			PlayerController->SetControlRotation(Rotation);
		}
		if (State == EMovementState::EMS_Dead)
		{
			if (!bDeathFloorShakePlayed && Data.StateElapsed >= 0.5f)
			{
				bDeathFloorShakePlayed = true;
				PlayReactionShake(DeathFloorHitCameraShake);
			}
			if (bFadeOnDeath && !bDeathFadeStarted && Data.StateElapsed >= 0.7f)
			{
				if (APlayerCameraManager* Manager = GetPlayerCameraManager())
				{
					bDeathFadeStarted = true;
					Manager->StartCameraFade(0.f, 1.f, 0.5f, FLinearColor::Black, true, true);
				}
			}
		}
		return;
	}

	const float CurrentRoll = static_cast<float>(FMath::UnwindDegrees(Rotation.Roll));
	float NewRoll = CurrentRoll;
	if (State == EMovementState::EMS_WallRun && Data.WallRecoveryAlpha >= 0.f)
	{
		if (!bWallRollRecovering) { bWallRollRecovering = true; WallRecoveryStartRoll = CurrentRoll; }
		float Weight = IsValid(Data.WallRecoveryCurve) ? Data.WallRecoveryCurve->GetFloatValue(Data.WallRecoveryAlpha) : 1.f - Data.WallRecoveryAlpha;
		if (!FMath::IsFinite(Weight)) Weight = 1.f - Data.WallRecoveryAlpha;
		NewRoll = WallRecoveryStartRoll * FMath::Clamp(Weight, 0.f, 1.f);
	}
	else
	{
		bWallRollRecovering = false;
		const bool bTilt = Data.bWallTiltActive && (State == EMovementState::EMS_WallRun || State == EMovementState::EMS_Airborne);
		NewRoll = FMath::FInterpTo(CurrentRoll, bTilt ? Data.WallTargetRoll : BaseTargetRoll,
			DeltaTime, bTilt ? Data.WallTiltInterpSpeed : BaseRollInterpSpeed);
	}
	Rotation.Roll = NewRoll;
	if (!Rotation.ContainsNaN()) PlayerController->SetControlRotation(Rotation);
}

#pragma region Footstep
void UPlayerCameraComponent::TickFootsteps(float PreviousPhase, float Advance, int32 ActiveGait, float Speed, float ReferenceSpeed)
{
	const FPlayerFootstepSettings& Steps = FootstepSettings;
	if (!Steps.bEnable || ActiveGait == INDEX_NONE || Speed < Steps.MinSpeed) return;

	bool bRightFoot = false;
	if (Steps.CountFootPlants(PreviousPhase, Advance, bRightFoot) <= 0) return;

	// One step per frame at most: at a very low frame rate the sound keeps the latest foot instead of a burst.
	const UWorld* World = GetWorld();
	const double Now = IsValid(World) ? World->GetTimeSeconds() : 0.0;
	if (Now - LastFootstepTime < Steps.MinInterval) return;

	const FPlayerFootstepGaitSettings& Gait = ActiveGait == GaitIndex_Crouch ? Steps.Crouch
		: (ActiveGait == GaitIndex_Sprint ? Steps.Sprint : (ActiveGait == GaitIndex_Prone ? Steps.Prone : Steps.Walk));
	// Slower than the gait speed = softer steps (e.g. a light analog stick push).
	const float SpeedRatio = ReferenceSpeed > KINDA_SMALL_NUMBER ? FMath::Clamp(Speed / ReferenceSpeed, 0.f, 1.f) : 1.f;

	FPlayerFootstepEvent Event;
	Event.bRightFoot = bRightFoot;
	Event.Gait = ActiveGait;
	Event.Speed = Speed;
	Event.StridePhase = FMath::Fmod(FMath::Fmod(PreviousPhase + Advance, 1.f) + 1.f, 1.f);
	Event.Volume = Gait.Volume * FMath::Lerp(FMath::Clamp(Steps.SlowVolumeScale, 0.f, 1.f), 1.f, SpeedRatio);
	Event.Pitch = Gait.Pitch;
	Event.NoiseLoudness = Gait.NoiseLoudness * SpeedRatio;
	PlayPlayerFootstep(Event, bRightFoot ? 1.f : -1.f);
}

void UPlayerCameraComponent::PlayPlayerLanding(float FallSpeed)
{
	const FPlayerFootstepSettings& Steps = FootstepSettings;
	// A soft landing (a stair, a small ledge) is just the next step of the walk.
	if (!Steps.bEnable || !FMath::IsFinite(FallSpeed) || FallSpeed < Steps.LandMinFallSpeed) return;

	// The landing is the plant of both feet: the stride restarts from a plant, so the next footstep follows after
	// half a stride and walking on after a jump sounds like land, step, step.
	if (Steps.bAlignStrideOnLand)
	{
		PendingLandPhaseAlignment = Steps.GetPlantAlignment(GetStridePhase());
		const float AlignTime = FMath::Clamp(Steps.LandAlignTime, 0.f, 0.5f);
		LandPhaseAlignmentRate = AlignTime > KINDA_SMALL_NUMBER ? FMath::Abs(PendingLandPhaseAlignment) / AlignTime : 0.f;
		if (LandPhaseAlignmentRate <= 0.f)
		{
			SprintStridePhase = FMath::Fmod(SprintStridePhase + PendingLandPhaseAlignment + 1.f, 1.f);
			PendingLandPhaseAlignment = 0.f;
		}
	}

	// No stride step right on top of the landing, whether or not this component plays the landing sound.
	const UWorld* World = GetWorld();
	LastFootstepTime = IsValid(World) ? World->GetTimeSeconds() : LastFootstepTime;
	if (!Steps.bPlayOnLand) return;

	const float Range = FMath::Max(Steps.LandFullFallSpeed - Steps.LandMinFallSpeed, 1.f);
	const float Hardness = FMath::Clamp((FallSpeed - Steps.LandMinFallSpeed) / Range, 0.f, 1.f);
	FPlayerFootstepEvent Event;
	Event.bLanding = true;
	Event.Speed = FallSpeed;
	Event.StridePhase = GetStridePhase();
	Event.Volume = Steps.Land.Volume * FMath::Lerp(FMath::Clamp(Steps.LandSoftVolumeScale, 0.f, 1.f), 1.f, Hardness);
	Event.Pitch = FMath::Lerp(Steps.LandSoftPitch, Steps.Land.Pitch, Hardness);
	Event.NoiseLoudness = Steps.Land.NoiseLoudness * FMath::Lerp(0.5f, 1.f, Hardness);
	PlayPlayerFootstep(Event, 0.f);
}

void UPlayerCameraComponent::PlayPlayerFootstep(FPlayerFootstepEvent& Event, float SideSign)
{
	if (!IsValid(PlayerRef)) return;
	const UCapsuleComponent* Capsule = PlayerRef->GetCapsuleComponent();
	if (!IsValid(Capsule)) return;

	const UWorld* World = GetWorld();
	Event.Time = IsValid(World) ? World->GetTimeSeconds() : 0.0;
	LastFootstepTime = Event.Time;

	// The player has no leg mesh: the foot sits at the bottom of the capsule, to the side of the planted foot.
	const float Yaw = IsValid(PlayerController) ? PlayerController->GetControlRotation().Yaw : PlayerRef->GetActorRotation().Yaw;
	const FVector Right = FRotationMatrix(FRotator(0.f, Yaw, 0.f)).GetUnitAxis(EAxis::Y);
	const float Spacing = FMath::Clamp(FootstepSettings.FootSpacing, 0.f, 40.f);
	Event.FootLocation = Capsule->GetComponentLocation() - FVector::UpVector * Capsule->GetScaledCapsuleHalfHeight()
		+ Right * (Spacing * SideSign);
	if (Event.Gait == GaitIndex_Prone)
	{
		// Crawling: the plant is a hand in front of the head, a shoulder width apart.
		const FVector Forward = FRotationMatrix(FRotator(0.f, Yaw, 0.f)).GetUnitAxis(EAxis::X);
		Event.FootLocation += Forward * 35.f + Right * ((25.f - Spacing) * SideSign);
	}

	UFootstepComponent* Footstep = PlayerRef->GetFootstepComponent();
	Event.bPlayed = IsValid(Footstep) && (Event.bLanding
		? Footstep->PlayLandingAtLocation(Event.FootLocation, ESoundID::Player_Land, Event.Volume, Event.Pitch, Event.NoiseLoudness)
		: Footstep->PlayFootstepAtLocation(Event.FootLocation, Event.Volume, Event.Pitch, Event.NoiseLoudness));
	OnFootstep.Broadcast(Event);
}
#pragma endregion

#pragma region LocomotionBob
float UPlayerCameraComponent::GetStridePhase()
{
	UpdateLocomotionBob();
	return FMath::Fmod(SprintStridePhase + FMath::Clamp(SprintStridePhaseOffset, 0.f, 1.f) + 1.f, 1.f);
}

const FTransform& UPlayerCameraComponent::GetLocomotionBobOffset()
{
	UpdateLocomotionBob();
	return LocomotionBobOffset;
}

float UPlayerCameraComponent::GetSprintBobWeight()
{
	UpdateLocomotionBob();
	return GaitBobWeight[GaitIndex_Sprint];
}

float UPlayerCameraComponent::GetProneMotionWeight()
{
	UpdateLocomotionBob();
	return GaitMotionWeight[GaitIndex_Prone];
}

float UPlayerCameraComponent::GetProneBobWeight()
{
	UpdateLocomotionBob();
	return GaitBobWeight[GaitIndex_Prone];
}

void UPlayerCameraComponent::GetGaitMotionWeights(float& OutWalk, float& OutCrouch, float& OutSprint)
{
	UpdateLocomotionBob();
	OutWalk = GaitMotionWeight[GaitIndex_Walk];
	OutCrouch = GaitMotionWeight[GaitIndex_Crouch];
	OutSprint = GaitMotionWeight[GaitIndex_Sprint];
}

FPlayerGaitBobSettings UPlayerCameraComponent::MakeSprintGaitBobSettings() const
{
	// Sprint keeps its original (already tuned) properties; wrap them in the common gait struct.
	FPlayerGaitBobSettings Sprint;
	Sprint.bEnable = bEnableSprintBob;
	Sprint.StrideLength = SprintStrideLength;
	Sprint.MinSpeed = SprintBobMinSpeed;
	Sprint.BlendInSpeed = SprintBobBlendInSpeed;
	Sprint.BlendOutSpeed = SprintBobBlendOutSpeed;
	Sprint.BobLocation = SprintBobLocation;
	Sprint.BobRotation = SprintBobRotation;
	Sprint.StepCurve = SprintBobStepCurve;
	Sprint.StrideCurve = SprintBobStrideCurve;
	return Sprint;
}

void UPlayerCameraComponent::ResetLocomotionBob()
{
	for (int32 Index = 0; Index < GaitIndex_Num; ++Index)
	{
		GaitBobWeight[Index] = 0.f;
		GaitMotionWeight[Index] = 0.f;
	}
	SprintBobZoomWeight = 0.f;
	LocomotionBobOffset = FTransform::Identity;
	LadderBobLocation = FVector::ZeroVector;
	LadderBobRotation = FRotator::ZeroRotator;
	PendingLandPhaseAlignment = 0.f;
	// The stride phase is kept: resuming a walk / sprint never jumps.
}

void UPlayerCameraComponent::UpdateLadderBob(float DeltaTime)
{
	// Usually asked for by the anim instance, before the movement of this frame.
	const FPlayerLadderPose Pose = MovementComponent->GetLadderPose(DeltaTime);
	if (!Pose.IsActive())
	{
		// Let go in the middle of a step: fade out.
		LadderBobLocation = FMath::VInterpTo(LadderBobLocation, FVector::ZeroVector, DeltaTime, 10.f);
		LadderBobRotation = FMath::RInterpTo(LadderBobRotation, FRotator::ZeroRotator, DeltaTime, 10.f);
		return;
	}
	const auto Bump = [](float Value, float Start, float End)
	{
		const float Alpha = FMath::Clamp((Value - Start) / (End - Start), 0.f, 1.f);
		return FMath::Square(FMath::Sin(UE_PI * Alpha));
	};
	float Lean = 0.f;
	float Dip = 0.f;
	if (Pose.Phase == ELadderPhase::Climb)
	{
		if (Pose.Climb.Direction != 0)
		{
			// The weight goes over to the hand that keeps its hold.
			const float Side = Pose.Climb.IsRightHandMoving() ? -1.f : 1.f;
			const float Scale = Pose.Climb.Direction > 0 ? 1.f : LadderBob.DownScale;
			Lean = Side * Scale * Bump(Pose.Climb.Progress, 0.f, 0.95f);
			Dip = Scale * Bump(Pose.Climb.Progress, 0.68f, 1.f);
		}
	}
	else if (Pose.Phase == ELadderPhase::TopExit)
	{
		Lean = 0.6f * Bump(Pose.PhaseAlpha, 0.1f, 0.7f);
		Dip = LadderBob.ExitDip * Bump(Pose.PhaseAlpha, 0.55f, 1.f);
	}
	else
	{
		Dip = LadderBob.ExitDip * Bump(Pose.PhaseAlpha, 0.35f, 0.9f);
	}
	LadderBobLocation = FVector(0.0, LadderBob.Sway * Lean, -LadderBob.Dip * Dip);
	LadderBobRotation = FRotator(-LadderBob.DipPitch * Dip, LadderBob.Yaw * Lean, LadderBob.Roll * Lean);
}

void UPlayerCameraComponent::HandleLadderEvent(ELadderEvent Event, const FVector& Location)
{
	UFootstepComponent* Footstep = IsValid(PlayerRef) ? PlayerRef->GetFootstepComponent() : nullptr;
	if (!IsValid(Footstep)) return;
	const float Noise = MovementComponent->GetLadderSettings().NoiseScale;
	const float Pitch = FMath::FRandRange(0.95f, 1.05f);
	switch (Event)
	{
	case ELadderEvent::Grab: Footstep->PlayLadderSound(ESoundID::Ladder_Grab, Location, 1.f, Pitch, Noise); break;
	// The hand is quiet for the ears of an enemy: one noise for each rung, from the foot.
	case ELadderEvent::HandPlant: Footstep->PlayLadderSound(ESoundID::Ladder_Grab, Location, 0.6f, Pitch, 0.f); break;
	case ELadderEvent::FootStep: Footstep->PlayLadderSound(ESoundID::Ladder_Step, Location, 0.8f, Pitch, Noise); break;
	case ELadderEvent::Release: Footstep->PlayLadderSound(ESoundID::Ladder_Release, Location, 0.8f, Pitch, 0.f); break;
	default: break;
	}
}

void UPlayerCameraComponent::UpdateLocomotionBob()
{
	// Once per frame, whoever asks first (camera tick or the anim instance) advances it.
	if (LocomotionBobFrame == GFrameCounter) { return; }
	LocomotionBobFrame = GFrameCounter;

	const UWorld* World = GetWorld();
	const float DeltaTime = IsValid(World) ? World->GetDeltaSeconds() : 0.f;
	if (!IsValid(MovementComponent) || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return; }

	const EMovementState State = MovementComponent->GetMovementState();
	if (State == EMovementState::EMS_Downed || State == EMovementState::EMS_Dead)
	{
		ResetLocomotionBob();
		return;
	}

	const bool bGrounded = State == EMovementState::EMS_Move;
	const FVector Velocity = MovementComponent->GetActualVelocity();
	const float HorizontalSpeed = static_cast<float>(FVector(Velocity.X, Velocity.Y, 0.f).Size());

	const FPlayerGaitBobSettings SprintSettings = MakeSprintGaitBobSettings();
	const FPlayerGaitBobSettings* Gaits[GaitIndex_Num] = { &WalkBob, &CrouchBob, &SprintSettings, &ProneBob };
	const float ReferenceSpeeds[GaitIndex_Num] = {
		MovementComponent->GetWalkSpeed(), MovementComponent->GetCrouchSpeed(), MovementComponent->GetRunSpeed(), MovementComponent->GetProneSpeed() };

	int32 ActiveGait = INDEX_NONE;
	if (bGrounded)
	{
		ActiveGait = MovementComponent->IsProne() ? GaitIndex_Prone
			: (MovementComponent->IsCrouching() ? GaitIndex_Crouch
			: (MovementComponent->IsRunning() ? GaitIndex_Sprint : GaitIndex_Walk));
	}

	// --- Gait weights. Exactly one gait is targeted, the others fade out, so transitions cross-blend.
	float StrideWeightSum = 0.f;
	float StrideLengthSum = 0.f;
	for (int32 Index = 0; Index < GaitIndex_Num; ++Index)
	{
		const FPlayerGaitBobSettings& Gait = *Gaits[Index];
		const bool bWant = Index == ActiveGait && Gait.bEnable && HorizontalSpeed >= Gait.MinSpeed;
		GaitBobWeight[Index] = FMath::FInterpTo(GaitBobWeight[Index], bWant ? 1.f : 0.f, DeltaTime, bWant ? Gait.BlendInSpeed : Gait.BlendOutSpeed);
		if (!bWant && GaitBobWeight[Index] < 1e-3f) { GaitBobWeight[Index] = 0.f; }

		const float SpeedScale = ReferenceSpeeds[Index] > KINDA_SMALL_NUMBER ? FMath::Clamp(HorizontalSpeed / ReferenceSpeeds[Index], 0.f, 1.f) : 1.f;
		GaitMotionWeight[Index] = GaitBobWeight[Index] * SpeedScale;

		StrideWeightSum += GaitBobWeight[Index];
		StrideLengthSum += GaitBobWeight[Index] * FMath::Max(Gait.StrideLength, 10.f);
	}

	// --- One shared, distance-driven phase. The stride length follows the blended gait, so the cadence changes
	// smoothly between walk / crouch / sprint and the phase itself never jumps.
	const FPlayerGaitBobSettings& StrideSource = *Gaits[ActiveGait != INDEX_NONE ? ActiveGait : GaitIndex_Walk];
	const float StrideLength = StrideWeightSum > 1e-3f ? StrideLengthSum / StrideWeightSum : FMath::Max(StrideSource.StrideLength, 10.f);
	if (bGrounded)
	{
		// The visible phase (with the sprint offset) is what the bob and the hands use, so the footsteps use it too.
		// Landing alignment first: it moves the phase onto the landing's plant and never plays a step itself.
		if (PendingLandPhaseAlignment != 0.f)
		{
			const float Step = FMath::Min(FMath::Abs(PendingLandPhaseAlignment), LandPhaseAlignmentRate * DeltaTime);
			const float Signed = FMath::Sign(PendingLandPhaseAlignment) * Step;
			SprintStridePhase = FMath::Fmod(SprintStridePhase + Signed + 1.f, 1.f);
			PendingLandPhaseAlignment = FMath::Abs(PendingLandPhaseAlignment) - Step <= KINDA_SMALL_NUMBER ? 0.f : PendingLandPhaseAlignment - Signed;
		}
		const float VisiblePhase = SprintStridePhase + FMath::Clamp(SprintStridePhaseOffset, 0.f, 1.f);
		const float Advance = HorizontalSpeed * DeltaTime / StrideLength;
		SprintStridePhase = FMath::Fmod(SprintStridePhase + Advance, 1.f);
		TickFootsteps(VisiblePhase, Advance, ActiveGait, HorizontalSpeed, ActiveGait != INDEX_NONE ? ReferenceSpeeds[ActiveGait] : 0.f);
	}

	SprintBobZoomWeight = FMath::FInterpTo(SprintBobZoomWeight, CurrentResolvedZoomHandle.IsValid() ? 1.f : 0.f, DeltaTime, 10.f);
	const float ZoomScale = FMath::Lerp(1.f, FMath::Clamp(SprintBobZoomScale, 0.f, 1.f), SprintBobZoomWeight);

	// --- Waveforms. Step = 1 on each foot plant, Stride = +-1 between the left and the right plant.
	// On a plant the view dips, is pushed back slightly and nods down; lateral sway / roll follow the planted foot.
	const float Phase = FMath::Fmod(SprintStridePhase + FMath::Clamp(SprintStridePhaseOffset, 0.f, 1.f) + 1.f, 1.f);
	const float StepTime = FMath::Fmod(Phase * 2.f, 1.f);
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	for (int32 Index = 0; Index < GaitIndex_Num; ++Index)
	{
		const float Weight = GaitMotionWeight[Index] * ZoomScale;
		if (Weight <= 0.f) { continue; }
		const FPlayerGaitBobSettings& Gait = *Gaits[Index];
		const float Step = Gait.StepCurve ? Gait.StepCurve->GetFloatValue(StepTime) : FMath::Cos(UE_TWO_PI * StepTime);
		const float Stride = Gait.StrideCurve ? Gait.StrideCurve->GetFloatValue(Phase) : FMath::Sin(UE_TWO_PI * Phase);

		Location += FVector(-Gait.BobLocation.X * Step, Gait.BobLocation.Y * Stride, -Gait.BobLocation.Z * Step) * Weight;
		Rotation += FRotator(-Gait.BobRotation.Pitch * Step, Gait.BobRotation.Yaw * Stride, Gait.BobRotation.Roll * Stride) * Weight;
	}

	UpdateLadderBob(DeltaTime);
	Location += LadderBobLocation;
	Rotation += LadderBobRotation;

	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	const float BobScale = Settings ? Settings->HeadBobScale : 1.f;
	LocomotionBobOffset = FTransform((Rotation * BobScale).Quaternion(), Location * BobScale);
}
#pragma endregion
