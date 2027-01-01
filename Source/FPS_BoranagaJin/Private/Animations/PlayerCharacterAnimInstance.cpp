#include "Animations/PlayerCharacterAnimInstance.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerThermalComponent.h"

#include "Items/InventorySystemComponent.h"
#include "Items/FlashlightItem.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponOpticAttachmentItem.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"

#include "KismetAnimationLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Curves/CurveFloat.h"

#pragma region Update
void UPlayerCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	PlayerCharacter = Cast<ACharacterPlayer>(TryGetPawnOwner());

	if (PlayerCharacter)
	{
		MovementState = PlayerCharacter->GetPlayerMovementComponent()->GetMovementState();
		bIsRunning = PlayerCharacter->GetPlayerMovementComponent()->IsRunning();
		bIsCrouching = PlayerCharacter->GetPlayerMovementComponent()->IsCrouching();
		bIsDashing = PlayerCharacter->GetPlayerMovementComponent()->IsDashing();
		Velocity = PlayerCharacter->GetPlayerMovementComponent()->Velocity;
		MovementInputVector = PlayerCharacter->GetPlayerMovementComponent()->GetMovementInputVector();

		InventorySystemComponent = PlayerCharacter->GetInventorySystemComponent();

		LoadAnimationData();

		SetAimPoint();
		CurrentWeaponStateType = EWeaponStateType::WeaponStateType_None;

		if (PlayerCharacter->GetInventorySystemComponent())
		{
			// Nothing to do at the moment.
		}

		SpringDamperPosBuffer.Reset();

#if WITH_EDITOR
		// Tuning: a row edited while playing is applied at once.
		if (UDataTable* Table = const_cast<UDataTable*>(AnimationDataTableHandle.DataTable.Get()))
		{
			Table->OnDataTableChanged().RemoveAll(this);
			Table->OnDataTableChanged().AddUObject(this, &UPlayerCharacterAnimInstance::LoadAnimationData);
		}
#endif
	}
}

void UPlayerCharacterAnimInstance::NativeThreadSafeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeThreadSafeUpdateAnimation(DeltaSeconds);

	if (PlayerCharacter)
	{
		MovementState = PlayerCharacter->GetPlayerMovementComponent()->GetMovementState();
		bIsRunning = PlayerCharacter->GetPlayerMovementComponent()->IsRunning();
		bIsCrouching = PlayerCharacter->GetPlayerMovementComponent()->IsCrouching();
		bIsDashing = PlayerCharacter->GetPlayerMovementComponent()->IsDashing();
		Velocity = PlayerCharacter->GetPlayerMovementComponent()->Velocity;
		MovementInputVector = PlayerCharacter->GetPlayerMovementComponent()->GetMovementInputVector();
	}
}

void UPlayerCharacterAnimInstance::NativeUpdateAnimation(float DeltaTime)
{
	Super::NativeUpdateAnimation(DeltaTime);

	if (PlayerCharacter)
	{
		bIsZoomIn = PlayerCharacter->GetInventorySystemComponent()->IsZoomIn();
		SetTargetRightHandTransform();

		if (PlayerCharacter->GetInventorySystemComponent())
		{
			// <Right hand> base pose. UpdateWeapon runs after the sockets: a new item moves the hand from the next frame on.
			UpdateRightHandSocket(DeltaTime);
			UpdateSkillWeaponSocket(DeltaTime);
			SetAimPoint(); //TODO: Update 말고 트리거로 작동하게 해야함
			UpdateWeapon();

			// <Spring damper> the version is selected in DT_PlayerAnim.
			if (AnimSettings.bUseDampingRatio)
			{
				if (AnimSettings.bUseRelativeSpringDamper)
				{
					// MLS (bUseMLS) is applied inside as an output-only filter.
					UpdateSpringDamper_Relative(DeltaTime);
				}
				else if (AnimSettings.bUseMLS)
				{
					UpdateSpringDamper_MLS(DeltaTime);
				}
				else
				{
					UpdateSpringDamper_Upgrade(DeltaTime);
				}
			}
			else
			{
				UpdateSpringDamper(DeltaTime);
			}

			// <Recoil> ConvertRecoilValueFrame overwrites ConvertedCurrentRecoil_Rot/Vec. Everything below adds to that value.
			UpdateArmRecoil(DeltaTime);
			ConvertRecoilValueFrame();

			UpdateSkillWeaponRecoil(DeltaTime);
			ConvertSkillWeaponRecoilValueFrame();

			// <Harries> before the sprint pose, which it scales down.
			UpdateHarriesAlpha(DeltaTime);

			// <Sprint> low-ready pose + footstep cycle on the final hand. Before ADS so ADS overrides it.
			UpdateSprintPose(DeltaTime);

			// <ADS> alpha, sway/kick spring, then blend ConvertedCurrentRecoil_Rot/Vec (FABRIK effector) to the sight pose
			UpdateAdsAim(DeltaTime);

			// <Sprint> the weapon follows the camera sprint bob (view-only offset), so hand and view stay in step.
			ApplyCameraBobToRightHand();

			// <Left hand>
			LeftHandTransform = GetLeftHandTransform();
			TargetLeftHandSocketTransform = GetTargetLeftHandTransfrom();

			// <Harries> inputs of its own ABP nodes, and the flashlight in the left hand.
			UpdateHarriesTargets();

			// <One Handed Sprint> writes only its own outputs, for the nodes in front of the bare hand layer.
			UpdateOneHandedSprint(DeltaTime);

			// <Bare Hand> independent of the weapon pipeline: writes only its own outputs for the bare hand ABP layer.
			UpdateBareHandSwing(DeltaTime);

			// <Throw> same: only its own outputs, for the throw layer.
			UpdateThrowPose(DeltaTime);

			// <Pickup> same, for the pick-up layer. Reads the shoulders of the last pose.
			UpdatePickupPose(DeltaTime);

			// <Prone> last: its own outputs for the prone layer, plus the low carry of the right hand item, which it
			// applies to the final right hand of this frame (after ADS, camera bob and the throw pose).
			UpdateProneCrawl(DeltaTime);

			// <Ladder> its own outputs for the ladder layer, and the fingers.
			UpdateLadderPose(DeltaTime);
		}
	}
}
#pragma endregion

#pragma region AnimationData
void UPlayerCharacterAnimInstance::LoadAnimationData()
{
	// The row is copied as a whole, so a new field in FPlayerAnimationData needs no extra code here.
	// The row pointer is not kept: it dangles as soon as the table is edited or reimported.
	const UDataTable* Table = AnimationDataTableHandle.DataTable;
	const FPlayerAnimationData* Row = Table ? Table->FindRow<FPlayerAnimationData>(AnimationDataTableHandle.RowName, TEXT("UPlayerCharacterAnimInstance::LoadAnimationData"), false) : nullptr;
	if (Row)
	{
		AnimSettings = *Row;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: player animation row '%s' not found in '%s'. Current values are kept (C++ defaults on the first load)."),
			*GetNameSafe(GetClass()), *AnimationDataTableHandle.RowName.ToString(), *GetNameSafe(Table));
	}
	AnimSettings.Sanitize();

	if (SpringDamperPosBuffer.BufferSize != AnimSettings.MLSBufferSize)
	{
		SpringDamperPosBuffer.Init(AnimSettings.MLSBufferSize);
	}
}
#pragma endregion

#pragma region WeaponState
void UPlayerCharacterAnimInstance::UpdateWeapon()
{
	if (IsValid(InventorySystemComponent) && InventorySystemComponent != nullptr)
	{
		if (InventorySystemComponent->IsUsingFlashLight())
		{
			//TODO: rename bHasWeapon
			bHasWeapon = true;
			CurrItem = InventorySystemComponent->GetCurrFlashLightItem();

			// Every frame: going back and forth between a gun and the flashlight must not keep the other one's sockets.
			RightHandSocketTransform = AnimSettings.FlashlightHandSocketTransform;
			RightHandSocketTransform_Crouch = AnimSettings.FlashlightHandSocketTransform_Crouch;
		}
		else
		{
			if (InventorySystemComponent->GetWeaponNum() != 0
				&& IsValid(InventorySystemComponent->GetCurrentWeapon())
				&& InventorySystemComponent->GetCurrentWeapon() != nullptr)
			{
				bHasWeapon = true;

				AimSocketRelativeTransform = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetAimSocketRelativeTransform();

				CurrentWeaponStateType = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetCurrentState();

				// <RightHandSocket> every frame, see the flashlight above.
				RightHandSocketTransform = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetRightHandSocketTransform();
				RightHandSocketTransform_Crouch = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetRightHandSocketTransform_Crouch();

				// CurrentWeapon still holds the weapon of the last frame here, GetTargetLeftHandTransfrom updates it later.
				if (CurrentWeapon != PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon())
				{
					ArmRecoil = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo(); //TODO: 이제 AddArmRecoil에서 struct 정보 가져오기 때문에 이 줄은 없어도 될듯
					ArmRecoil_Hand = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_Hand();
					ArmRecoil_UpperArm = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_UpperArm();
					ArmRecoil_LowerArm = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_LowerArm();
				}
			}
			else
			{
				bHasWeapon = false;
			}
		}
	}
}
#pragma endregion

#pragma region RightHandSocket
void UPlayerCharacterAnimInstance::UpdateRightHandSocket(float DeltaTime)
{
	// Four targets: waiting or not, crouching or standing.
	if (CurrentWeapon && CurrentWeapon->GetCurrentState() == EWeaponStateType::WeaponStateType_Waiting)
	{
		if (bIsCrouching)
		{
			CurrentRightHandSocketTransform.SetRotation((FMath::RInterpTo(CurrentRightHandSocketTransform.GetRotation().Rotator(), RightHandSocketTransform_Targeting_Crouch.GetRotation().Rotator(), DeltaTime, AnimSettings.RightHandRotationInterpSpeed)).Quaternion());
			CurrentRightHandSocketTransform.SetTranslation(FMath::VInterpTo(CurrentRightHandSocketTransform.GetTranslation(), RightHandSocketTransform_Targeting_Crouch.GetTranslation(), DeltaTime, AnimSettings.RightHandLocationInterpSpeed));
		}
		else
		{
			CurrentRightHandSocketTransform.SetRotation((FMath::RInterpTo(CurrentRightHandSocketTransform.GetRotation().Rotator(), RightHandSocketTransform_Targeting.GetRotation().Rotator(), DeltaTime, AnimSettings.RightHandRotationInterpSpeed)).Quaternion());
			CurrentRightHandSocketTransform.SetTranslation(FMath::VInterpTo(CurrentRightHandSocketTransform.GetTranslation(), RightHandSocketTransform_Targeting.GetTranslation(), DeltaTime, AnimSettings.RightHandLocationInterpSpeed));
		}
	}
	else
	{
		if (bIsCrouching)
		{
			CurrentRightHandSocketTransform.SetRotation((FMath::RInterpTo(CurrentRightHandSocketTransform.GetRotation().Rotator(), RightHandSocketTransform_Crouch.GetRotation().Rotator(), DeltaTime, AnimSettings.RightHandRotationInterpSpeed)).Quaternion());
			CurrentRightHandSocketTransform.SetTranslation(FMath::VInterpTo(CurrentRightHandSocketTransform.GetTranslation(), RightHandSocketTransform_Crouch.GetTranslation(), DeltaTime, AnimSettings.RightHandLocationInterpSpeed));
		}
		else
		{
			CurrentRightHandSocketTransform.SetRotation((FMath::RInterpTo(CurrentRightHandSocketTransform.GetRotation().Rotator(), RightHandSocketTransform.GetRotation().Rotator(), DeltaTime, AnimSettings.RightHandRotationInterpSpeed)).Quaternion());
			CurrentRightHandSocketTransform.SetTranslation(FMath::VInterpTo(CurrentRightHandSocketTransform.GetTranslation(), RightHandSocketTransform.GetTranslation(), DeltaTime, AnimSettings.RightHandLocationInterpSpeed));
		}
	}
}
#pragma endregion

#pragma region Spring Damper
void UPlayerCharacterAnimInstance::UpdateSpringDamper_Relative(float DeltaTime)
{
	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	if (!IsValid(ArmMesh)) { return; }

	const FTransform MeshToWorldTransform = ArmMesh->GetComponentTransform();
	const FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	const FVector GoalWorld = MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation());
	const FVector GoalArm = GoalWorld - ActorToWorldTransform.GetLocation(); // world axes, small numbers
	const FVector ActorVelocity = PlayerCharacter->GetVelocity();             // movement's ActualVelocity

	if (!bSpringRelValid || !FMath::IsFinite(DeltaTime) || DeltaTime > AnimSettings.SpringDamperResetDeltaTime)
	{
		ResetSpringDamperRelative();
		bSpringRelValid = true;
	}
	else
	{
		// Same physics as a world-space hand chasing its socket, but only the DIFFERENCE is simulated:
		//  - The socket moved relative to the actor (camera pitch, yaw, socket interp): the hand stays where it was.
		//  - The actor's velocity changed (jump, gravity, landing, start/stop): the hand keeps its old velocity.
		// Constant velocity (also a terminal-velocity fall) injects nothing, so the hand rests on its socket, and the
		// result no longer depends on whether this anim update ran before or after the movement tick of this frame.
		SpringRelOffset -= GoalArm - SpringRelPrevGoalArm;
		SpringRelVelocity -= ActorVelocity - SpringRelPrevActorVelocity;
	}
	SpringRelPrevGoalArm = GoalArm;
	SpringRelPrevActorVelocity = ActorVelocity;

	// Spring the offset back to zero per actor-local axis (DampingRatio / HalfLife are authored per local axis).
	FVector LocalOffset = ActorToWorldTransform.InverseTransformVectorNoScale(SpringRelOffset);
	FVector LocalVelocity = ActorToWorldTransform.InverseTransformVectorNoScale(SpringRelVelocity);
	if (DeltaTime > 0.f)
	{
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			double OutPos = 0.0;
			double OutVel = 0.0;
			SpringDamper_f(static_cast<float>(LocalOffset[Axis]), static_cast<float>(LocalVelocity[Axis]), 0.f, 0.f, OutPos, OutVel,
				static_cast<float>(AnimSettings.DampingRatio[Axis]), static_cast<float>(AnimSettings.HalfLife[Axis]), DeltaTime);
			LocalOffset[Axis] = OutPos;
			LocalVelocity[Axis] = OutVel;
		}
	}
	SpringRelOffset = ActorToWorldTransform.TransformVectorNoScale(LocalOffset);
	SpringRelVelocity = ActorToWorldTransform.TransformVectorNoScale(LocalVelocity);

	// Optional smoothing of the OUTPUT only. It is never written back into the spring state
	// (the old MLS path overwrote the position but kept the velocity, which made the state inconsistent).
	FVector OutputOffset = LocalOffset;
	if (AnimSettings.bUseMLS)
	{
		SpringDamperPosBuffer.Push(static_cast<float>(OutputOffset.Z), true);
		OutputOffset.Z = SpringDamperPosBuffer.GetApproximation();
	}

	// Kept up to date for debugging / switching back to the legacy path.
	CurrentComponentPos = GoalWorld + SpringRelOffset;
	CurrentComponentVel = ActorVelocity + SpringRelVelocity;

	const FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(GoalWorld); // Actor
	FVector ConvertedPos = GoalPos + OutputOffset * AnimSettings.DamperScale;
	ConvertedPos.X = GoalPos.X;
	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	// Same hand orientation logic as UpdateSpringDamper_MLS.
	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale);

	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
}

void UPlayerCharacterAnimInstance::ResetSpringDamperRelative()
{
	SpringRelOffset = FVector::ZeroVector;
	SpringRelVelocity = FVector::ZeroVector;
	bSpringRelValid = false;
	SpringDamperPosBuffer.Reset();
}

void UPlayerCharacterAnimInstance::UpdateSpringDamper(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); // Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); // Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); // Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); // Actor

	FVector OutPos; // Actor
	FVector OutVel; // Actor

	SpringDamper(CurrPos, CurrVel, GoalPos, GoalVel, OutPos, OutVel, AnimSettings.Stiffness, AnimSettings.Damping, DeltaTime); // Local 기준 계산

	// Scaled offset from the goal. X (forward) does not lag.
	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); // World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); // World

	// Turn the hand with its displacement: direction from the pivot (socket + HandAimPivotOffset) to the new position.
	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	// Roll with the sideways displacement.
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale);

	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
}

void UPlayerCharacterAnimInstance::UpdateSpringDamper_Upgrade(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); // Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); // Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); // Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); // Actor

	FVector OutPos; // Actor
	FVector OutVel; // Actor

	SpringDamper_f(CurrPos.X, CurrVel.X, GoalPos.X, GoalVel.X, OutPos.X, OutVel.X, AnimSettings.DampingRatio.X, AnimSettings.HalfLife.X, DeltaTime);
	SpringDamper_f(CurrPos.Y, CurrVel.Y, GoalPos.Y, GoalVel.Y, OutPos.Y, OutVel.Y, AnimSettings.DampingRatio.Y, AnimSettings.HalfLife.Y, DeltaTime);
	SpringDamper_f(CurrPos.Z, CurrVel.Z, GoalPos.Z, GoalVel.Z, OutPos.Z, OutVel.Z, AnimSettings.DampingRatio.Z, AnimSettings.HalfLife.Z, DeltaTime);

	// Scaled offset from the goal. X (forward) does not lag.
	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); // World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); // World

	// Turn the hand with its displacement: direction from the pivot (socket + HandAimPivotOffset) to the new position.
	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	// Roll with the sideways displacement.
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale);

	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
}

void UPlayerCharacterAnimInstance::UpdateSpringDamper_MLS(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); // Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); // Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); // Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); // Actor

	FVector OutPos; // Actor
	FVector OutVel; // Actor

	// Local 기준 계산
	SpringDamper_f(CurrPos.X, CurrVel.X, GoalPos.X, GoalVel.X, OutPos.X, OutVel.X, AnimSettings.DampingRatio.X, AnimSettings.HalfLife.X, DeltaTime);
	SpringDamper_f(CurrPos.Y, CurrVel.Y, GoalPos.Y, GoalVel.Y, OutPos.Y, OutVel.Y, AnimSettings.DampingRatio.Y, AnimSettings.HalfLife.Y, DeltaTime);
	SpringDamper_f(CurrPos.Z, CurrVel.Z, GoalPos.Z, GoalVel.Z, OutPos.Z, OutVel.Z, AnimSettings.DampingRatio.Z, AnimSettings.HalfLife.Z, DeltaTime);

	// Smooth the height with the line fit over the last samples. The result also goes back into the spring state.
	SpringDamperPosBuffer.Push(OutPos.Z, true);
	float MLS_Z = SpringDamperPosBuffer.GetApproximation();

	OutPos.Z = MLS_Z;

	// Scaled offset from the goal. X (forward) does not lag.
	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); // World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); // World

	// Turn the hand with its displacement: direction from the pivot (socket + HandAimPivotOffset) to the new position.
	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	// Roll with the sideways displacement.
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale);

	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
}

void UPlayerCharacterAnimInstance::SpringDamper(FVector CurrPos, FVector CurrVel, FVector GoalPos, FVector GoalVel, FVector& OutPos, FVector& OutVel, FVector stiffness, FVector damping, float DeltaTime, float eps)
{
	// Same equation as SpringDamper_f, per axis with stiffness / damping instead of damping ratio / half life.
	// c = rest position (goal, shifted by the goal velocity), y = decay rate. The sign of s - d*d/4 selects the solution.
	FVector x = CurrPos;
	FVector v = CurrVel;

	FVector g = GoalPos;
	FVector q = GoalVel;
	FVector s = stiffness;
	FVector d = damping;
	FVector c = g + (d * q) / (s + eps);
	FVector y = d / 2.0f;

	// <X>
	if (fabs(s.X - (d.X * d.X) / 4.0f) < eps) // Critically Damped
	{
		float j0 = x.X - c.X;
		float j1 = v.X + j0 * y.X;

		float eydt = fast_negexp(y.X * DeltaTime);

		x.X = j0 * eydt + DeltaTime * j1 * eydt + c.X;
		v.X = -y.X * j0 * eydt - y.X * DeltaTime * j1 * eydt + j1 * eydt;
	}
	else if (s.X - (d.X * d.X) / 4.0f > 0.0) // Under Damped
	{
		float w = sqrtf(s.X - (d.X * d.X) / 4.0f);
		float j = sqrtf(FMath::Square(v.X + y.X * (x.X - c.X)) / (w * w + eps) + FMath::Square(x.X - c.X));
		float p = FMath::Atan((v.X + (x.X - c.X) * y.X) / (-(x.X - c.X) * w + eps));

		j = (x.X - c.X) > 0.0f ? j : -j;

		float eydt = fast_negexp(y.X * DeltaTime);

		x.X = j * eydt * cosf(w * DeltaTime + p) + c.X;
		v.X = -y.X * j * eydt * cosf(w * DeltaTime + p) - w * j * eydt * sinf(w * DeltaTime + p);
	}
	else if (s.X - (d.X * d.X) / 4.0f < 0.0) // Over Damped
	{
		float y0 = (d.X + sqrtf(d.X * d.X - 4 * s.X)) / 2.0f;
		float y1 = (d.X - sqrtf(d.X * d.X - 4 * s.X)) / 2.0f;

		float j1 = (c.X * y0 - x.X * y0 - v.X) / (y1 - y0);
		float j0 = x.X - j1 - c.X;

		float ey0dt = fast_negexp(y0 * DeltaTime);
		float ey1dt = fast_negexp(y1 * DeltaTime);

		x.X = j0 * ey0dt + j1 * ey1dt + c.X;
		v.X = -y0 * j0 * ey0dt - y1 * j1 * ey1dt;
	}

	// <Y>
	if (fabs(s.Y - (d.Y * d.Y) / 4.0f) < eps) // Critically Damped
	{
		float j0 = x.Y - c.Y;
		float j1 = v.Y + j0 * y.Y;

		float eydt = fast_negexp(y.Y * DeltaTime);

		x.Y = j0 * eydt + DeltaTime * j1 * eydt + c.Y;
		v.Y = -y.Y * j0 * eydt - y.Y * DeltaTime * j1 * eydt + j1 * eydt;
	}
	else if (s.Y - (d.Y * d.Y) / 4.0f > 0.0) // Under Damped
	{
		float w = sqrtf(s.Y - (d.Y * d.Y) / 4.0f);
		float j = sqrtf(FMath::Square(v.Y + y.Y * (x.Y - c.Y)) / (w * w + eps) + FMath::Square(x.Y - c.Y));
		float p = FMath::Atan((v.Y + (x.Y - c.Y) * y.Y) / (-(x.Y - c.Y) * w + eps));

		j = (x.Y - c.Y) > 0.0f ? j : -j;

		float eydt = fast_negexp(y.Y * DeltaTime);

		x.Y = j * eydt * cosf(w * DeltaTime + p) + c.Y;
		v.Y = -y.Y * j * eydt * cosf(w * DeltaTime + p) - w * j * eydt * sinf(w * DeltaTime + p);
	}
	else if (s.Y - (d.Y * d.Y) / 4.0f < 0.0) // Over Damped
	{
		float y0 = (d.Y + sqrtf(d.Y * d.Y - 4 * s.Y)) / 2.0f;
		float y1 = (d.Y - sqrtf(d.Y * d.Y - 4 * s.Y)) / 2.0f;

		float j1 = (c.Y * y0 - x.Y * y0 - v.Y) / (y1 - y0);
		float j0 = x.Y - j1 - c.Y;

		float ey0dt = fast_negexp(y0 * DeltaTime);
		float ey1dt = fast_negexp(y1 * DeltaTime);

		x.Y = j0 * ey0dt + j1 * ey1dt + c.Y;
		v.Y = -y0 * j0 * ey0dt - y1 * j1 * ey1dt;
	}

	// <Z>
	if (fabs(s.Z - (d.Z * d.Z) / 4.0f) < eps) // Critically Damped
	{
		float j0 = x.Z - c.Z;
		float j1 = v.Z + j0 * y.Z;

		float eydt = fast_negexp(y.Z * DeltaTime);

		x.Z = j0 * eydt + DeltaTime * j1 * eydt + c.Z;
		v.Z = -y.Z * j0 * eydt - y.Z * DeltaTime * j1 * eydt + j1 * eydt;
	}
	else if (s.Z - (d.Z * d.Z) / 4.0f > 0.0) // Under Damped
	{
		float w = sqrtf(s.Z - (d.Z * d.Z) / 4.0f);
		float j = sqrtf(FMath::Square(v.Z + y.Z * (x.Z - c.Z)) / (w * w + eps) + FMath::Square(x.Z - c.Z));
		float p = FMath::Atan((v.Z + (x.Z - c.Z) * y.Z) / (-(x.Z - c.Z) * w + eps));

		j = (x.Z - c.Z) > 0.0f ? j : -j;

		float eydt = fast_negexp(y.Z * DeltaTime);

		x.Z = j * eydt * cosf(w * DeltaTime + p) + c.Z;
		v.Z = -y.Z * j * eydt * cosf(w * DeltaTime + p) - w * j * eydt * sinf(w * DeltaTime + p);
	}
	else if (s.Z - (d.Z * d.Z) / 4.0f < 0.0) // Over Damped
	{
		float y0 = (d.Z + sqrtf(d.Z * d.Z - 4 * s.Z)) / 2.0f;
		float y1 = (d.Z - sqrtf(d.Z * d.Z - 4 * s.Z)) / 2.0f;

		float j1 = (c.Z * y0 - x.Z * y0 - v.Z) / (y1 - y0);
		float j0 = x.Z - j1 - c.Z;

		float ey0dt = fast_negexp(y0 * DeltaTime);
		float ey1dt = fast_negexp(y1 * DeltaTime);

		x.Z = j0 * ey0dt + j1 * ey1dt + c.Z;
		v.Z = -y0 * j0 * ey0dt - y1 * j1 * ey1dt;
	}

	OutPos = x;
	OutVel = v;
}

void UPlayerCharacterAnimInstance::SpringDamper_f(float CurrPos, float CurrVel, float GoalPos, float GoalVel, double& OutPos, double& OutVel, float damping_ratio, float halflife, float DeltaTime, float eps)
{
	// Exact solution of x'' = s * (c - x) - d * x' for one step, so it is stable for any DeltaTime.
	// Evaluated in double, and the critical branch uses a tolerance RELATIVE to the stiffness: for damping_ratio = 1 the value
	// s - d*d/4 is only a rounding residue. With a fixed tolerance the other branches would divide by w ~ 0 (or y1 - y0 ~ 0)
	// and lose almost all precision, worst when the velocity is large (falling).
	// d is halflife_to_damping and s is damping_ratio_to_stiffness, in double. eps is not used.
	const double x0 = CurrPos;
	const double v0 = CurrVel;
	const double dt = DeltaTime;
	const double g = GoalPos;
	const double q = GoalVel;
	const double ratio = FMath::Max(static_cast<double>(damping_ratio), 1e-4);
	const double d = (4.0 * 0.69314718056) / (static_cast<double>(halflife) + 1e-5);
	const double s = FMath::Square(d / (ratio * 2.0));
	const double c = g + (d * q) / s;
	const double y = d / 2.0;
	const double disc = s - (d * d) / 4.0;

	double x = x0;
	double v = v0;

	if (FMath::Abs(disc) <= 1e-4 * s) // Critically Damped
	{
		const double j0 = x0 - c;
		const double j1 = v0 + j0 * y;
		const double eydt = FMath::Exp(-y * dt);

		x = j0 * eydt + dt * j1 * eydt + c;
		v = -y * j0 * eydt - y * dt * j1 * eydt + j1 * eydt;
	}
	else if (disc > 0.0) // Under Damped (cos/sin form: no atan, no division by a near-zero w)
	{
		const double w = FMath::Sqrt(disc);
		const double j0 = x0 - c;
		const double j1 = (v0 + y * j0) / w;
		const double eydt = FMath::Exp(-y * dt);
		const double cs = FMath::Cos(w * dt);
		const double sn = FMath::Sin(w * dt);

		x = eydt * (j0 * cs + j1 * sn) + c;
		v = eydt * ((-y * j0 + w * j1) * cs - (w * j0 + y * j1) * sn);
	}
	else // Over Damped
	{
		const double root = FMath::Sqrt(d * d - 4.0 * s);
		const double y0 = (d + root) / 2.0;
		const double y1 = (d - root) / 2.0;
		const double j1 = (c * y0 - x0 * y0 - v0) / (y1 - y0);
		const double j0 = x0 - j1 - c;
		const double ey0dt = FMath::Exp(-y0 * dt);
		const double ey1dt = FMath::Exp(-y1 * dt);

		x = j0 * ey0dt + j1 * ey1dt + c;
		v = -y0 * j0 * ey0dt - y1 * j1 * ey1dt;
	}

	OutPos = x;
	OutVel = v;
}

float UPlayerCharacterAnimInstance::fast_negexp(float x)
{
	// 1 / (series of exp(x)): cheaper than exp and never negative.
	return 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
}
#pragma endregion

#pragma region ArmRecoil
void UPlayerCharacterAnimInstance::AddArmRecoil(FArmRecoilParams* armrecoil, float AdditionalRecoilAmountX, float AdditionalRecoilAmountY, float AdditionalRecoilAmountZ)
{
	if (armrecoil)
	{
		bIsArmRecoiling = true;
		ArmRecoil = *armrecoil;

		// Per axis: random value between (base + additional) x RangeMin and (base + additional) x RangeMax.
		FRotator RandRecoil_Rot;
		FVector RandRecoil_Vec;

		RandRecoil_Rot.Roll = FMath::RandRange((ArmRecoil.Recoil_Rot.Roll + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMin_Rot.Roll, (ArmRecoil.Recoil_Rot.Roll + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMax_Rot.Roll);
		RandRecoil_Rot.Pitch = FMath::RandRange((ArmRecoil.Recoil_Rot.Pitch + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMin_Rot.Pitch, (ArmRecoil.Recoil_Rot.Pitch + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMax_Rot.Pitch);
		RandRecoil_Rot.Yaw = FMath::RandRange((ArmRecoil.Recoil_Rot.Yaw + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMin_Rot.Yaw, (ArmRecoil.Recoil_Rot.Yaw + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMax_Rot.Yaw);

		RandRecoil_Vec.X = FMath::RandRange((ArmRecoil.Recoil_Vec.X + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMin_Vec.X, (ArmRecoil.Recoil_Vec.X + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMax_Vec.X);
		RandRecoil_Vec.Y = FMath::RandRange((ArmRecoil.Recoil_Vec.Y + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMin_Vec.Y, (ArmRecoil.Recoil_Vec.Y + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMax_Vec.Y);
		RandRecoil_Vec.Z = FMath::RandRange((ArmRecoil.Recoil_Vec.Z + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMin_Vec.Z, (ArmRecoil.Recoil_Vec.Z + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMax_Vec.Z);

		TotalTargetRecoil_Rot += RandRecoil_Rot;
		TotalTargetRecoil_Vec += RandRecoil_Vec;

		// <ADS> while aimed, the same shot also kicks the sight spring (visual), camera recoil stays in AWeapon.
		if (bIsZoomIn)
		{
			if (AWeapon* AdsWeapon = GetAdsWeapon())
			{
				AddAdsRecoilKick(AdsWeapon->GetAdsSettings());
			}
		}
	}
}

void UPlayerCharacterAnimInstance::UpdateArmRecoil(float DeltaTime)
{
	if (bIsArmRecoiling)
	{
		ApplyArmRecoil(DeltaTime);
		RecoverArmRecoil(DeltaTime);
	}
}

void UPlayerCharacterAnimInstance::ApplyArmRecoil(float DeltaTime)
{
	// The address of a member is never null, so this is always true.
	if (&ArmRecoil)
	{
		FRotator InterpRecoilTarget_Rot = FMath::RInterpTo(CurrentRecoil_Rot, TotalTargetRecoil_Rot, DeltaTime, ArmRecoil.RecoilSpeed);
		CurrentRecoil_Rot = InterpRecoilTarget_Rot;

		FVector InterpRecoilTarget_Vec = FMath::VInterpTo(CurrentRecoil_Vec, TotalTargetRecoil_Vec, DeltaTime, ArmRecoil.RecoilSpeed);
		CurrentRecoil_Vec = InterpRecoilTarget_Vec;
	}
}

void UPlayerCharacterAnimInstance::RecoverArmRecoil(float DeltaTime)
{
	FRotator InterpRecoilRecoverTarget_Rot = FMath::RInterpTo(TotalTargetRecoil_Rot, FRotator::ZeroRotator, DeltaTime, ArmRecoil.RecoilRecoverSpeed);
	TotalTargetRecoil_Rot = InterpRecoilRecoverTarget_Rot;

	FVector InterpRecoilRecoverTarget_Vec = FMath::VInterpTo(TotalTargetRecoil_Vec, FVector::ZeroVector, DeltaTime, ArmRecoil.RecoilRecoverSpeed);
	TotalTargetRecoil_Vec = InterpRecoilRecoverTarget_Vec;

	if (CurrentRecoil_Rot.IsNearlyZero()
		&& CurrentRecoil_Vec.IsNearlyZero())
	{
		TotalTargetRecoil_Rot = FRotator::ZeroRotator;
		CurrentRecoil_Rot = FRotator::ZeroRotator;

		TotalTargetRecoil_Vec = FVector::ZeroVector;
		CurrentRecoil_Vec = FVector::ZeroVector;

		bIsArmRecoiling = false;
	}
}

void UPlayerCharacterAnimInstance::ConvertRecoilValueFrame()
{
	// Recoil is relative to the hand: rotate it into the frame of the spring damper result, then add it.
	ConvertedCurrentRecoil_Rot = (RightHandSocketSpringDamperTransform.GetRotation() * CurrentRecoil_Rot.Quaternion()).Rotator();
	ConvertedCurrentRecoil_Vec = RightHandSocketSpringDamperTransform.GetRotation().RotateVector(CurrentRecoil_Vec) + RightHandSocketSpringDamperTransform.GetTranslation();
}
#pragma endregion

#pragma region Sprint
const FWeaponSprintSettings* UPlayerCharacterAnimInstance::GetSprintSettings() const
{
	if (!PlayerCharacter) { return nullptr; }
	UInventorySystemComponent* Inventory = PlayerCharacter->GetInventorySystemComponent();
	if (!IsValid(Inventory)) { return nullptr; }
	if (Inventory->IsUsingFlashLight())
	{
		return IsValid(Inventory->GetCurrFlashLightItem()) ? &AnimSettings.FlashlightSprintSettings : nullptr;
	}
	if (AWeapon* Weapon = GetAdsWeapon()) { return &Weapon->GetSprintSettings(); }
	return nullptr;
}

const FWeaponGaitMotionSettings* UPlayerCharacterAnimInstance::GetGaitMotionSettings(bool bCrouch) const
{
	if (!PlayerCharacter) { return nullptr; }
	UInventorySystemComponent* Inventory = PlayerCharacter->GetInventorySystemComponent();
	if (!IsValid(Inventory)) { return nullptr; }
	if (Inventory->IsUsingFlashLight())
	{
		if (!IsValid(Inventory->GetCurrFlashLightItem())) { return nullptr; }
		return bCrouch ? &AnimSettings.FlashlightCrouchMotion : &AnimSettings.FlashlightWalkMotion;
	}
	if (AWeapon* Weapon = GetAdsWeapon()) { return bCrouch ? &Weapon->GetCrouchMotion() : &Weapon->GetWalkMotion(); }
	return nullptr;
}

void UPlayerCharacterAnimInstance::UpdateSprintPose(float DeltaTime)
{
	// Locomotion motion of the right hand: sprint pose + sprint / walk / crouch footstep cycles.
	bWantSprintPose = false; // Set again by UpdateSprintAlpha.
	const FWeaponSprintSettings* Settings = GetSprintSettings();
	if (!Settings || !PlayerCharacter)
	{
		ResetSprintPose();
		return;
	}

	if (DeltaTime > 0.f && FMath::IsFinite(DeltaTime))
	{
		if (Settings->bEnableSprintPose)
		{
			UpdateSprintAlpha(DeltaTime, *Settings);
		}
		else
		{
			SprintAlpha = 0.f;
			SprintAlphaVelocity = 0.f;
		}
		UpdateSprintCycle(DeltaTime, *Settings);
	}
	ApplySprintToRightHand(*Settings);
}

void UPlayerCharacterAnimInstance::UpdateSprintAlpha(float DeltaTime, const FWeaponSprintSettings& Settings)
{
	const float HorizontalSpeed = FVector(Velocity.X, Velocity.Y, 0.f).Size();

	// --- Locomotion: sprinting on the ground, with a short hold through a sprint jump.
	bool bWantPose = bIsRunning && MovementState == EMovementState::EMS_Move && HorizontalSpeed >= Settings.SprintMinSpeed;
	if (bWantPose)
	{
		SprintAirborneTimer = Settings.AirborneHoldTime;
	}
	else if (MovementState == EMovementState::EMS_Airborne && SprintAirborneTimer > 0.f)
	{
		SprintAirborneTimer = FMath::Max(0.f, SprintAirborneTimer - DeltaTime);
		bWantPose = true;
	}
	else
	{
		SprintAirborneTimer = 0.f;
	}

	// --- Weapon busy (fire / reload / switch ...): release the pose, keep it released for FireRecoverDelay
	// so it does not pop back in between semi-auto shots. Sprint speed itself is untouched (option A).
	if (AWeapon* Weapon = GetAdsWeapon())
	{
		const EWeaponStateType State = Weapon->GetCurrentState();
		if (State != EWeaponStateType::WeaponStateType_Idle && State != EWeaponStateType::WeaponStateType_None)
		{
			SprintFireBlockTimer = Settings.FireRecoverDelay;
		}
	}
	if (SprintFireBlockTimer > 0.f)
	{
		SprintFireBlockTimer = FMath::Max(0.f, SprintFireBlockTimer - DeltaTime);
		bWantPose = false;
	}

	// --- ADS always wins over the sprint pose.
	if (bIsZoomIn || AdsAlpha > 0.f) { bWantPose = false; }
	bWantSprintPose = bWantPose;

	// --- Spring. Enter may overshoot (weight); exit is critically damped so firing never overshoots past the hip pose.
	const float Target = bWantPose ? 1.f : 0.f;
	const float HalfLifeValue = bWantPose ? Settings.EnterHalfLife : Settings.ExitHalfLife;
	const float Ratio = bWantPose ? Settings.AlphaDampingRatio : FMath::Max(1.f, Settings.AlphaDampingRatio);
	double OutPos = 0.0, OutVel = 0.0;
	SpringDamper_f(SprintAlpha, SprintAlphaVelocity, Target, 0.f, OutPos, OutVel, Ratio, HalfLifeValue, DeltaTime);

	SprintAlpha = static_cast<float>(OutPos);
	SprintAlphaVelocity = static_cast<float>(OutVel);
	if (SprintAlpha <= 0.f || (!bWantPose && SprintAlpha < 1e-3f && FMath::Abs(SprintAlphaVelocity) < 1e-2f))
	{
		SprintAlpha = 0.f;
		SprintAlphaVelocity = 0.f;
	}
	SprintAlpha = FMath::Min(SprintAlpha, AnimSettings.SprintAlphaMax);
}

void UPlayerCharacterAnimInstance::UpdateSprintCycle(float DeltaTime, const FWeaponSprintSettings& Settings)
{
	const bool bGrounded = MovementState == EMovementState::EMS_Move;
	const float HorizontalSpeed = FVector(Velocity.X, Velocity.Y, 0.f).Size();

	// The stride phase and the gait weights are owned by the camera component (distance-driven, updated once per
	// frame), so the weapon cycles and the camera bob share the exact same phase and fade in/out together.
	WalkMotionWeight = 0.f;
	CrouchMotionWeight = 0.f;
	if (UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent())
	{
		SprintPhase = CameraMovement->GetStridePhase();
		float CameraSprintWeight = 0.f;
		CameraMovement->GetGaitMotionWeights(WalkMotionWeight, CrouchMotionWeight, CameraSprintWeight);
	}
	SprintGroundWeight = FMath::FInterpTo(SprintGroundWeight, bGrounded ? 1.f : 0.f, DeltaTime, AnimSettings.SprintGroundBlendSpeed);

	const float RunSpeed = PlayerCharacter->GetPlayerMovementComponent()->GetRunSpeed();
	const float SpeedWeight = RunSpeed > KINDA_SMALL_NUMBER ? FMath::Clamp(HorizontalSpeed / RunSpeed, 0.f, 1.f) : 1.f;
	SprintCycleWeight = FMath::Clamp(SprintAlpha, 0.f, 1.f) * SpeedWeight * SprintGroundWeight;

	// Weapon busy (fire / reload / switch): walk / crouch motion is scaled down by FiringMotionScale.
	bool bBusy = false;
	if (AWeapon* Weapon = GetAdsWeapon())
	{
		const EWeaponStateType State = Weapon->GetCurrentState();
		bBusy = State != EWeaponStateType::WeaponStateType_Idle && State != EWeaponStateType::WeaponStateType_None;
	}
	LocomotionBusyAlpha = FMath::FInterpTo(LocomotionBusyAlpha, bBusy ? 1.f : 0.f, DeltaTime, AnimSettings.WeaponBusyBlendSpeed);
}

void UPlayerCharacterAnimInstance::ApplySprintToRightHand(const FWeaponSprintSettings& Settings)
{
	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

	// Accumulate every gait's offset in camera axes (X forward, Y right, Z up), then apply once around the pivot.
	FVector OffsetLocation = FVector::ZeroVector;
	FRotator OffsetRotation = FRotator::ZeroRotator;

	auto AddCycle = [this, &OffsetLocation, &OffsetRotation](const FVector& BobLocation, const FRotator& BobRotation,
		const UCurveFloat* StepCurve, const UCurveFloat* StrideCurve, float HandPhaseLag, float Weight)
	{
		FWeaponGaitMotionSettings::AddCycle(OffsetLocation, OffsetRotation, BobLocation, BobRotation, StepCurve, StrideCurve, SprintPhase, HandPhaseLag, Weight);
	};

	// Sprint: low-ready pose (SprintAlpha) + cycle (SprintCycleWeight).
	if (Settings.bEnableSprintPose)
	{
		// The flashlight follows the weapon: a smaller pose keeps the beam ahead.
		const float Share = FMath::Lerp(1.f, AnimSettings.HarriesSettings.SprintScale, HarriesAlpha);
		OffsetLocation += Settings.PoseLocation * (SprintAlpha * Share);
		OffsetRotation += Settings.PoseRotation * (SprintAlpha * Share);
		AddCycle(Settings.BobLocation, Settings.BobRotation, Settings.StepCurve, Settings.StrideCurve, Settings.HandPhaseLag, SprintCycleWeight * Share);
	}

	// Walk / crouch walk: weight = the camera's gait weight x speed ratio, reduced while the weapon is busy.
	auto AddGait = [this, &OffsetLocation, &OffsetRotation](const FWeaponGaitMotionSettings* Motion, float GaitWeight)
	{
		if (!Motion) { return; }
		const float Weight = GaitWeight * FMath::Lerp(1.f, FMath::Clamp(Motion->FiringMotionScale, 0.f, 1.f), LocomotionBusyAlpha);
		Motion->AddMotion(OffsetLocation, OffsetRotation, SprintPhase, Weight);
	};
	AddGait(GetGaitMotionSettings(false), WalkMotionWeight);
	AddGait(GetGaitMotionSettings(true), CrouchMotionWeight);

	if (OffsetLocation.IsNearlyZero(1e-4) && OffsetRotation.IsNearlyZero(1e-4f)) { return; }

	// Same pivot technique as ApplySwayToRightHand: rotate around the weapon's center with camera axes.
	const FTransform RootTransform = ArmMesh->GetComponentTransform();
	const FQuat CameraRotation = Camera->GetComponentTransform().GetRelativeTransform(RootTransform).GetRotation();
	const FTransform FinalHand(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec);
	const FTransform Pivot(CameraRotation, FinalHand.TransformPosition(Settings.PivotOffset));
	const FTransform Offset(OffsetRotation, OffsetLocation);
	const FTransform MovedHand = FinalHand.GetRelativeTransform(Pivot) * Offset * Pivot;

	ConvertedCurrentRecoil_Rot = MovedHand.Rotator();
	ConvertedCurrentRecoil_Vec = MovedHand.GetLocation();
}

void UPlayerCharacterAnimInstance::ResetSprintPose()
{
	SprintAlpha = 0.f;
	SprintAlphaVelocity = 0.f;
	SprintCycleWeight = 0.f;
	SprintAirborneTimer = 0.f;
	SprintFireBlockTimer = 0.f;
	SprintGroundWeight = 0.f;
	WalkMotionWeight = 0.f;
	CrouchMotionWeight = 0.f;
	LocomotionBusyAlpha = 0.f;
}

void UPlayerCharacterAnimInstance::ApplyCameraBobToRightHand()
{
	if (!PlayerCharacter) { return; }
	const FWeaponSprintSettings* Settings = GetSprintSettings();
	UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent();
	if (!Settings || !IsValid(CameraMovement)) { return; }

	const float Follow = FMath::Clamp(Settings->CameraBobFollow, 0.f, 1.f);
	if (Follow <= 0.f) { return; }

	const FTransform& Bob = CameraMovement->GetLocomotionBobOffset();
	if (Bob.GetLocation().IsNearlyZero(1e-4) && Bob.GetRotation().IsIdentity(1e-6)) { return; }

	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

	// The bob is a view-only additive offset in camera space. The arms are attached to the camera component, so
	// without this they would appear to move against the view. Apply the same offset in camera space to the hand:
	// at Follow = 1 the weapon (and the ADS sight) stays locked to the bobbing view.
	const FTransform CameraInComponent = Camera->GetComponentTransform().GetRelativeTransform(ArmMesh->GetComponentTransform());
	const FTransform ScaledBob(FQuat::Slerp(FQuat::Identity, Bob.GetRotation(), Follow), Bob.GetLocation() * Follow);
	const FTransform FinalHand(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec);
	const FTransform BobbedHand = FinalHand.GetRelativeTransform(CameraInComponent) * ScaledBob * CameraInComponent;

	ConvertedCurrentRecoil_Rot = BobbedHand.Rotator();
	ConvertedCurrentRecoil_Vec = BobbedHand.GetLocation();
}
#pragma endregion

#pragma region ADS
AWeapon* UPlayerCharacterAnimInstance::GetAdsWeapon() const
{
	if (!PlayerCharacter) { return nullptr; }
	UInventorySystemComponent* Inventory = PlayerCharacter->GetInventorySystemComponent();
	if (!IsValid(Inventory) || Inventory->IsUsingFlashLight() || Inventory->GetWeaponNum() == 0) { return nullptr; }
	AWeapon* Weapon = Inventory->GetCurrentWeapon();
	return IsValid(Weapon) ? Weapon : nullptr;
}

void UPlayerCharacterAnimInstance::UpdateAdsAim(float DeltaTime)
{
	AWeapon* Weapon = GetAdsWeapon();
	if (!Weapon)
	{
		AdsAlpha = 0.f;
		ResetAdsSway();
		return;
	}

	const FWeaponAdsSettings& Settings = Weapon->GetAdsSettings();
	const float TargetAlpha = bIsZoomIn ? 1.f : 0.f;
	const AWeaponOpticAttachmentItem* Optic = Weapon->GetMountedOptic();
	AdsAlpha = FMath::FInterpTo(AdsAlpha, TargetAlpha, DeltaTime, Settings.AdsAlphaInterpSpeed * (Optic ? Optic->AimSpeedMultiplier : 1.f));
	if (FMath::IsNearlyEqual(AdsAlpha, TargetAlpha, 0.001f)) { AdsAlpha = TargetAlpha; }

	UpdateAdsSway(DeltaTime, Settings);
	ApplyAdsToRightHand(Weapon, Settings);
	ApplySwayToRightHand(Weapon, Settings);
}

bool UPlayerCharacterAnimInstance::ComputeAdsHandTarget(AWeapon* Weapon, FTransform& OutHandRelative) const
{
	if (!PlayerCharacter || !IsValid(Weapon) || !IsValid(Weapon->GetWeaponMesh())) { return false; }

	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return false; }

	const FWeaponAdsSettings& Ads = Weapon->GetAdsSettings();
	const int32 HandBoneIndex = ArmMesh->GetBoneIndex(AnimSettings.AdsHandBoneName);
	FTransform AimSocketTransform;
	if (HandBoneIndex == INDEX_NONE || !Weapon->GetSightTransform(AimSocketTransform)) { return false; }

	const FTransform RootTransform = ArmMesh->GetComponentTransform();
	const FTransform CameraTransform = Camera->GetComponentTransform();
	const FTransform HandTransform = ArmMesh->GetBoneTransform(HandBoneIndex);

	// 1) hand_r expressed in sight space. The weapon is attached to the hand, so this is rigid and the
	//    pose we feed back through FABRIK does not change it.
	const FTransform HandInSight = HandTransform.GetRelativeTransform(AimSocketTransform);

	// 2) Desired sight transform (world): SightDistance in front of the camera on its forward axis = screen center.
	//    The offsets of the settings belong to the iron sight.
	const AWeaponOpticAttachmentItem* Optic = Weapon->GetMountedOptic();
	const FTransform SightOnCenterRay = Optic ? FTransform(FVector(Optic->EyeDistance, 0.f, 0.f))
		: FTransform(Ads.SightRotationOffset, FVector(Ads.SightDistance, 0.f, 0.f) + Ads.SightLocationOffset);

	// 3) Sway / ADS kick are NOT added here; ApplySwayToRightHand adds them to the final (hip or ADS) hand.
	FTransform DesiredSightWorld = SightOnCenterRay * FTransform(CameraTransform.GetRotation(), CameraTransform.GetLocation());
	DesiredSightWorld.SetScale3D(AimSocketTransform.GetScale3D());

	// 4) hand_r transform that puts the sight there, in ArmMesh component space (= FABRIK Component Space).
	const FTransform DesiredHandWorld = HandInSight * DesiredSightWorld;
	OutHandRelative = DesiredHandWorld.GetRelativeTransform(RootTransform);
	OutHandRelative.SetScale3D(FVector::OneVector);
	return true;
}

void UPlayerCharacterAnimInstance::ApplyAdsToRightHand(AWeapon* Weapon, const FWeaponAdsSettings& Settings)
{
	if (AdsAlpha <= 0.f) { return; }

	FTransform AdsHand;
	if (!ComputeAdsHandTarget(Weapon, AdsHand)) { return; }

	// Keep a share of the existing arm recoil, applied in the hand frame exactly like ConvertRecoilValueFrame.
	const FTransform ArmRecoilInHand(
		(CurrentRecoil_Rot * Settings.ArmRecoilRotationScaleInAds).Quaternion(),
		CurrentRecoil_Vec * Settings.ArmRecoilLocationScaleInAds);
	AdsHand = ArmRecoilInHand * AdsHand;
	AdsHandTargetTransform = AdsHand;

	// ConvertedCurrentRecoil_Rot/Vec already contain hip socket + crouch + spring damper + arm recoil.
	// Blend that final hip result toward the sight-aligned pose; FABRIK (RightArmIK) consumes the result.
	const FQuat BlendedRotation = FQuat::Slerp(ConvertedCurrentRecoil_Rot.Quaternion(), AdsHand.GetRotation(), AdsAlpha);
	ConvertedCurrentRecoil_Rot = BlendedRotation.GetNormalized().Rotator();
	ConvertedCurrentRecoil_Vec = FMath::Lerp(ConvertedCurrentRecoil_Vec, AdsHand.GetLocation(), static_cast<double>(AdsAlpha));
}

float UPlayerCharacterAnimInstance::GetBreathSwayPitch(const FWeaponAdsSettings& Settings) const
{
	const UPlayerBreathingComponent* Breathing = PlayerCharacter ? PlayerCharacter->GetBreathingComponent() : nullptr;
	if (!Settings.bEnableSway || !IsValid(Breathing)) { return 0.f; }
	return AnimSettings.BreathSway.GetPitch(Breathing->GetBreathLoad(), Breathing->GetBreathWave(), AdsAlpha);
}

void UPlayerCharacterAnimInstance::ApplySwayToRightHand(AWeapon* Weapon, const FWeaponAdsSettings& Settings)
{
	FRotator SwayRotation = AdsSwayRotation;
	SwayRotation.Pitch += GetBreathSwayPitch(Settings);
	const UPlayerThermalComponent* Thermal = PlayerCharacter ? PlayerCharacter->GetThermalComponent() : nullptr;
	if (Settings.bEnableSway && IsValid(Thermal))
	{
		const FVector2f Shiver = Thermal->GetWeaponShiver();
		SwayRotation.Pitch += Shiver.X;
		SwayRotation.Yaw += Shiver.Y;
	}
	if (SwayRotation.IsNearlyZero(KINDA_SMALL_NUMBER) && AdsSwayLocation.IsNearlyZero(KINDA_SMALL_NUMBER)) { return; }
	if (!PlayerCharacter || !IsValid(Weapon) || !IsValid(Weapon->GetWeaponMesh())) { return; }

	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

	const int32 HandBoneIndex = ArmMesh->GetBoneIndex(AnimSettings.AdsHandBoneName);
	FTransform AimSocketTransform;
	if (HandBoneIndex == INDEX_NONE || !Weapon->GetSightTransform(AimSocketTransform)) { return; }

	const FTransform RootTransform = ArmMesh->GetComponentTransform();
	const FTransform HandTransform = ArmMesh->GetBoneTransform(HandBoneIndex);

	// Final hand_r effector (hip socket + crouch + spring damper + arm recoil, already blended to ADS by AdsAlpha).
	const FTransform FinalHand(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec);

	// Sight location for that final hand: the sight is rigid relative to hand_r.
	const FTransform SightInHand = AimSocketTransform.GetRelativeTransform(HandTransform);
	const FVector SightLocation = (SightInHand * FinalHand).GetLocation();

	// Pivot = sight point with camera axes, so pitch/yaw sway always reads as up/down/left/right on screen.
	const FQuat CameraRotation = Camera->GetComponentTransform().GetRelativeTransform(RootTransform).GetRotation();
	const FTransform Pivot(CameraRotation, SightLocation);

	const FTransform SpringOffset(SwayRotation, AdsSwayLocation);
	const FTransform SwayedHand = FinalHand.GetRelativeTransform(Pivot) * SpringOffset * Pivot;

	ConvertedCurrentRecoil_Rot = SwayedHand.Rotator();
	ConvertedCurrentRecoil_Vec = SwayedHand.GetLocation();
}

void UPlayerCharacterAnimInstance::UpdateAdsSway(float DeltaTime, const FWeaponAdsSettings& Settings)
{
	if (DeltaTime <= KINDA_SMALL_NUMBER || !PlayerCharacter) { return; }

	// --- Look rate (deg/s) measured on the control rotation, so input scale/invert settings do not matter.
	// Only axes the player is actively moving count: camera recoil from AWeapon::ApplyRecoil is not sway.
	const FRotator ControlRotation = PlayerCharacter->GetControlRotation();
	FVector2D LookRate = FVector2D::ZeroVector; // X = pitch rate, Y = yaw rate
	if (bHasAdsLastControlRotation)
	{
		const FRotator Delta = (ControlRotation - AdsLastControlRotation).GetNormalized();
		const FVector2D LookInput = PlayerCharacter->GetPlayerLookInputVector();
		if (!FMath::IsNearlyZero(LookInput.Y)) { LookRate.X = Delta.Pitch / DeltaTime; }
		if (!FMath::IsNearlyZero(LookInput.X)) { LookRate.Y = Delta.Yaw / DeltaTime; }
	}
	AdsLastControlRotation = ControlRotation;
	bHasAdsLastControlRotation = true;
	AdsSmoothedLookRate = FMath::Vector2DInterpTo(AdsSmoothedLookRate, LookRate, DeltaTime, AnimSettings.AdsLookRateSmoothing);

	// --- Spring targets in sight space (X forward, Y right, Z up). The weapon lags behind the view.
	FVector TargetRotation = FVector::ZeroVector; // Pitch, Yaw, Roll
	FVector TargetLocation = FVector::ZeroVector;
	const float HipWeight = Settings.bEnableHipSway ? Settings.HipSwayScale : 0.f;
	const float SwayWeight = FMath::Lerp(HipWeight, 1.f, AdsAlpha);
	if (Settings.bEnableSway && SwayWeight > 0.f)
	{
		const FVector2D MoveInput = MovementInputVector; // X = right, Y = forward

		TargetRotation.X = -AdsSmoothedLookRate.X * Settings.LookSwayRotationScale.X;
		TargetRotation.Y = -AdsSmoothedLookRate.Y * Settings.LookSwayRotationScale.Y;
		TargetRotation.Z = -AdsSmoothedLookRate.Y * Settings.LookSwayRollScale + MoveInput.X * Settings.MoveSwayRoll;

		TargetLocation.X = -MoveInput.Y * Settings.MoveSwayForward;
		TargetLocation.Y = -AdsSmoothedLookRate.Y * Settings.LookSwayLocationScale.Y - MoveInput.X * Settings.MoveSwayLateral;
		TargetLocation.Z = -AdsSmoothedLookRate.X * Settings.LookSwayLocationScale.X;

		TargetRotation = TargetRotation.BoundToBox(-Settings.MaxSwayRotation, Settings.MaxSwayRotation) * SwayWeight;
		TargetLocation = TargetLocation.BoundToBox(-Settings.MaxSwayLocation, Settings.MaxSwayLocation) * SwayWeight;
	}

	// --- Spring toward the target. When input stops the target is zero and the sight returns to center.
	const float Ratio = Settings.SpringDampingRatio;
	const float HalfLifeValue = Settings.SpringHalfLife;
	for (int32 Axis = 0; Axis < 3; ++Axis)
	{
		double OutPos = 0.0, OutVel = 0.0;
		SpringDamper_f(static_cast<float>(AdsSwayRotationState[Axis]), static_cast<float>(AdsSwayRotationVelocity[Axis]), static_cast<float>(TargetRotation[Axis]), 0.f, OutPos, OutVel, Ratio, HalfLifeValue, DeltaTime);
		AdsSwayRotationState[Axis] = OutPos;
		AdsSwayRotationVelocity[Axis] = OutVel;

		SpringDamper_f(static_cast<float>(AdsSwayLocation[Axis]), static_cast<float>(AdsSwayLocationVelocity[Axis]), static_cast<float>(TargetLocation[Axis]), 0.f, OutPos, OutVel, Ratio, HalfLifeValue, DeltaTime);
		AdsSwayLocation[Axis] = OutPos;
		AdsSwayLocationVelocity[Axis] = OutVel;
	}
	AdsSwayRotation = FRotator(AdsSwayRotationState.X, AdsSwayRotationState.Y, AdsSwayRotationState.Z);
}

void UPlayerCharacterAnimInstance::AddAdsRecoilKick(const FWeaponAdsSettings& Settings)
{
	if (!Settings.bEnableAdsRecoilKick) { return; }

	// Kick values are approximate peak offsets. Convert them to a velocity impulse on the same spring
	// (critically damped peak = v0 / (e * y)), so the kick recovers exactly like the sway does.
	const float Y = halflife_to_damping(Settings.SpringHalfLife) * 0.5f;
	const float ImpulseScale = UE_EULERS_NUMBER * Y;

	AdsSwayLocationVelocity.X += -Settings.KickBack * ImpulseScale;
	AdsSwayRotationVelocity.X += Settings.KickPitch * ImpulseScale;
	AdsSwayRotationVelocity.Y += FMath::FRandRange(-Settings.KickYawRandom, Settings.KickYawRandom) * ImpulseScale;
	AdsSwayRotationVelocity.Z += FMath::FRandRange(-Settings.KickRollRandom, Settings.KickRollRandom) * ImpulseScale;
}

void UPlayerCharacterAnimInstance::ResetAdsSway()
{
	AdsSwayRotationState = FVector::ZeroVector;
	AdsSwayRotationVelocity = FVector::ZeroVector;
	AdsSwayLocationVelocity = FVector::ZeroVector;
	AdsSwayLocation = FVector::ZeroVector;
	AdsSwayRotation = FRotator::ZeroRotator;
	AdsSmoothedLookRate = FVector2D::ZeroVector;
	bHasAdsLastControlRotation = false;
}
#pragma endregion

#pragma region LeftHand
FTransform UPlayerCharacterAnimInstance::GetLeftHandTransform()
{
	return PlayerCharacter->GetArmMesh()->GetSocketTransform(FName("hand_l"));
}

FTransform UPlayerCharacterAnimInstance::GetTargetLeftHandTransfrom() //TODO: 수정
{
	if (PlayerCharacter)
	{
		CurrentWeapon = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon();

		if (CurrentWeapon)
		{
			return CurrentWeapon->GetWeaponMesh()->GetSocketTransform(FName("LeftHand"));
		}
	}

	return FTransform();
}
#pragma endregion

#pragma region LayerHelpers
void UPlayerCharacterAnimInstance::UpdateLayerAlpha(float& Alpha, float& AlphaVelocity, bool bWantLayer, float EnterHalfLife, float ExitHalfLife, float DeltaTime)
{
	if (DeltaTime <= 0.f || !FMath::IsFinite(DeltaTime)) { return; }

	// Critically damped: the alpha drives ABP node alphas, so it must not overshoot.
	const float Target = bWantLayer ? 1.f : 0.f;
	const float HalfLifeValue = FMath::Max(bWantLayer ? EnterHalfLife : ExitHalfLife, 0.01f);
	double OutPos = 0.0, OutVel = 0.0;
	SpringDamper_f(Alpha, AlphaVelocity, Target, 0.f, OutPos, OutVel, 1.f, HalfLifeValue, DeltaTime);

	Alpha = FMath::Clamp(static_cast<float>(OutPos), 0.f, 1.f);
	AlphaVelocity = static_cast<float>(OutVel);
	if (FMath::Abs(Alpha - Target) < 1e-3f && FMath::Abs(AlphaVelocity) < 1e-2f)
	{
		Alpha = Target;
		AlphaVelocity = 0.f;
	}
}

bool UPlayerCharacterAnimInstance::GetCameraToArmMesh(float BobFollow, FTransform& OutTransform) const
{
	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera) || !IsValid(CameraMovement)) { return false; }

	// Camera axes -> (view-only bob, see ApplyCameraBobToRightHand) -> ArmMesh component space.
	const float Follow = FMath::Clamp(BobFollow, 0.f, 1.f);
	const FTransform& Bob = CameraMovement->GetLocomotionBobOffset();
	const FTransform ScaledBob(FQuat::Slerp(FQuat::Identity, Bob.GetRotation(), Follow), Bob.GetLocation() * Follow);
	OutTransform = ScaledBob * Camera->GetComponentTransform().GetRelativeTransform(ArmMesh->GetComponentTransform());
	return true;
}
#pragma endregion

#pragma region OneHandedSprint
void UPlayerCharacterAnimInstance::UpdateOneHandedSprint(float DeltaTime)
{
	if (!PlayerCharacter) { return; }

	const AWeapon* Weapon = GetWeaponToRelease();
	if (Weapon)
	{
		OneHandedSettings = Weapon->GetOneHandedSprintSettings();
		OneHandBaseRotation = RightHandSocketTransform.GetRotation();
	}
	UpdateLayerAlpha(OffHandReleaseAlpha, OffHandReleaseVelocity, Weapon != nullptr, OneHandedSettings.ReleaseHalfLife, OneHandedSettings.RegripHalfLife, DeltaTime);
	if (OffHandReleaseAlpha <= 0.f) { return; }

	const FBareHandSwingSettings& Arms = AnimSettings.BareHandSettings;
	FTransform NoBob, ToComponent;
	UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent();
	if (!GetCameraToArmMesh(0.f, NoBob) || !GetCameraToArmMesh(Arms.CameraBobFollow, ToComponent)) { return; }

	const float Phase = CameraMovement->GetStridePhase();
	float WalkWeight = 0.f, CrouchWeight = 0.f, SprintWeight = 0.f;
	CameraMovement->GetGaitMotionWeights(WalkWeight, CrouchWeight, SprintWeight);

	// The left arm is exactly the bare hand one. The right arm carries the weapon.
	const FBareHandArmPose Left = Arms.EvaluateArm(-1.f, Phase, FVector(WalkWeight, CrouchWeight, SprintWeight));
	const FBareHandArmPose Right = OneHandedSettings.EvaluateRightArm(Arms, Phase, SprintWeight);

	OneHandLeftLocation = ToComponent.TransformPosition(Left.Hand);
	OneHandLeftElbow = ToComponent.TransformPosition(Left.ElbowTarget);
	OneHandRightLocation = ToComponent.TransformPosition(Right.Hand);
	OneHandRightElbow = ToComponent.TransformPosition(Right.ElbowTarget);

	// Hip hand rotation seen from the camera, turned in camera axes, then back with the bob.
	const FQuat BaseInCamera = NoBob.GetRotation().Inverse() * OneHandBaseRotation;
	OneHandRightRotation = (ToComponent.GetRotation() * Right.Wrist.Quaternion() * BaseInCamera).Rotator();
}

const AWeapon* UPlayerCharacterAnimInstance::GetWeaponToRelease() const
{
	const UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!bWantSprintPose || !IsValid(Inventory) || !Inventory->IsOffHandFree()) { return nullptr; }

	// Not GetAdsWeapon: that is the last gun even while a throwable is in the hand.
	const AWeapon* Weapon = Inventory->GetHeldWeapon();
	return Weapon && !Weapon->IsTwoHandedWeapon() && Weapon->GetOneHandedSprintSettings().bEnable ? Weapon : nullptr;
}
#pragma endregion

#pragma region Harries
void UPlayerCharacterAnimInstance::UpdateHarriesAlpha(float DeltaTime)
{
	UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!IsValid(Inventory)) { return; }
	const FHarriesSettings& Settings = AnimSettings.HarriesSettings;

	const AFlashlightItem* Light = Inventory->GetCurrFlashLightItem();
	if (IsValid(Light) && Light->IsOffHand())
	{
		HarriesProgress = Light->GetOffHandProgress();
	}
	else if (DeltaTime > 0.f)
	{
		// The light can disappear at once (dropped, loaded game). The hand still needs its time to come back.
		HarriesProgress = FMath::Max(0.f, HarriesProgress - DeltaTime / Settings.StowTime);
	}

	const AWeapon* Weapon = Inventory->GetHeldWeapon();
	const EWeaponStateType State = Weapon ? Weapon->GetCurrentState() : EWeaponStateType::WeaponStateType_None;
	const bool bReloading = State == EWeaponStateType::WeaponStateType_Reloading || State == EWeaponStateType::WeaponStateType_PumpActionReloading;
	UpdateLayerAlpha(HarriesHoldAlpha, HarriesHoldVelocity, !bReloading, Settings.ReloadHalfLife, Settings.ReloadHalfLife, DeltaTime);

	HarriesAlpha = Settings.bEnable ? FMath::SmoothStep(0.f, 1.f, HarriesProgress) * HarriesHoldAlpha : 0.f;
}

void UPlayerCharacterAnimInstance::UpdateHarriesTargets()
{
	UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!IsValid(Inventory)) { return; }
	const FHarriesSettings& Settings = AnimSettings.HarriesSettings;

	AFlashlightItem* Light = Inventory->GetCurrFlashLightItem();
	if (IsValid(Light) && Light->IsOffHand())
	{
		// Only a reload moves the light in the hand. While it is brought out it already sits in the reverse grip.
		Light->UpdateOffHandPose(Settings.FlashlightInHand, Settings.bEnable ? HarriesHoldAlpha : 0.f);
	}

	FTransform ToComponent;
	if (HarriesAlpha <= 0.f || !GetCameraToArmMesh(1.f, ToComponent)) { return; }
	HarriesLeftElbow = ToComponent.TransformPosition(Settings.LeftElbow);

	// Camera axes -> bone axes with the hand of the last frame. Only directions are converted, so one frame does not matter.
	static const FName LeftHandSocketName(TEXT("HarriesLeftHand"));
	const USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	const auto ToSocket = [&](FName SocketName, const FVector& CameraVector)
	{
		return ArmMesh->GetSocketTransform(SocketName, RTS_Component).GetRotation().UnrotateVector(ToComponent.GetRotation().RotateVector(CameraVector));
	};
	HarriesLeftOffset = ToSocket(LeftHandSocketName, Settings.SwitchArc * FMath::Sin(UE_PI * HarriesProgress));
	HarriesRightOffset = ToSocket(AnimSettings.AdsHandBoneName, Settings.RightHandOffset * (1.f - AdsAlpha));
}
#pragma endregion

#pragma region BareHand
void UPlayerCharacterAnimInstance::UpdateBareHandSwing(float DeltaTime)
{
	if (!PlayerCharacter) { return; }
	const UInventorySystemComponent* Inventory = PlayerCharacter->GetInventorySystemComponent();
	// After the last throw the weapon stays selected, but nothing is in the hand.
	const AThrowableWeapon* Throwable = IsValid(Inventory) ? Inventory->GetHeldThrowableWeapon() : nullptr;
	const bool bThrewLast = Throwable && AnimSettings.ThrowSettings.bEnable && Throwable->IsHandEmpty();
	const bool bCanSwing = AnimSettings.BareHandSettings.bEnable && IsValid(Inventory)
		&& MovementState != EMovementState::EMS_Downed && MovementState != EMovementState::EMS_Dead;
	const bool bWantBareHand = bCanSwing && (Inventory->IsBareHanded() || bThrewLast);
	// The flashlight is held in the right hand only. Next to a one-handed weapon it is in the left hand, and this is false.
	const bool bWantLeftArm = bWantBareHand || (bCanSwing && Inventory->IsUsingFlashLight());

	if (bWantBareHand) { ReleaseHeldUnequipMontage(); }
	UpdateLayerAlpha(BareHandAlpha, BareHandAlphaVelocity, bWantBareHand, AnimSettings.BareHandSettings.EnterHalfLife, AnimSettings.BareHandSettings.ExitHalfLife, DeltaTime);
	UpdateLayerAlpha(LeftArmSwingAlpha, LeftArmSwingVelocity, bWantLeftArm, AnimSettings.BareHandSettings.EnterHalfLife, AnimSettings.BareHandSettings.ExitHalfLife, DeltaTime);

	// The bare hand blend comes after the left arm blend in the ABP and covers it. Ask the left arm blend only for what is
	// missing, so the left arm keeps swinging when the flashlight is dropped or taken out with bare hands.
	FreeLeftArmAlpha = BareHandAlpha < 1.f ? FMath::Clamp((LeftArmSwingAlpha - BareHandAlpha) / (1.f - BareHandAlpha), 0.f, 1.f) : 0.f;
	if (BareHandAlpha <= 0.f && LeftArmSwingAlpha <= 0.f)
	{
		BareLeftWristRotation = BareRightWristRotation = FRotator::ZeroRotator;
		return;
	}

	FTransform ToComponent;
	UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent();
	if (!GetCameraToArmMesh(AnimSettings.BareHandSettings.CameraBobFollow, ToComponent)) { return; }

	// Same phase and gait weights as the camera bob and the weapon motion. Standing, airborne, sliding, etc. have no
	// gait weight, which leaves the rest pose.
	const float Phase = CameraMovement->GetStridePhase();
	float WalkWeight = 0.f, CrouchWeight = 0.f, SprintWeight = 0.f;
	CameraMovement->GetGaitMotionWeights(WalkWeight, CrouchWeight, SprintWeight);
	const FVector GaitWeights(WalkWeight, CrouchWeight, SprintWeight);
	// The flashlight is where the bare left hand would go at the front end of the swing.
	const float LeftInward = FMath::Lerp(1.f, AnimSettings.FlashlightLeftHandInwardScale, FMath::Clamp(LeftArmSwingAlpha - BareHandAlpha, 0.f, 1.f));
	const FBareHandArmPose Left = AnimSettings.BareHandSettings.EvaluateArm(-1.f, Phase, GaitWeights, LeftInward);
	const FBareHandArmPose Right = AnimSettings.BareHandSettings.EvaluateArm(1.f, Phase, GaitWeights);

	BareLeftHandLocation = ToComponent.TransformPosition(Left.Hand);
	BareRightHandLocation = ToComponent.TransformPosition(Right.Hand);
	BareLeftElbowTarget = ToComponent.TransformPosition(Left.ElbowTarget);
	BareRightElbowTarget = ToComponent.TransformPosition(Right.ElbowTarget);
	BareLeftWristRotation = Left.Wrist * LeftArmSwingAlpha;
	BareRightWristRotation = Right.Wrist * BareHandAlpha;
}

void UPlayerCharacterAnimInstance::ReleaseHeldUnequipMontage()
{
	static const FName SwitchingSlotName(TEXT("SwitchingSlot"));
	for (FAnimMontageInstance* Instance : MontageInstances)
	{
		// Finished (no longer playing) but kept active by AItem::HoldMontageAtEnd. A montage still playing is left alone.
		if (Instance && Instance->IsActive() && !Instance->IsPlaying() && !Instance->bEnableAutoBlendOut
			&& Instance->Montage->IsValidSlot(SwitchingSlotName))
		{
			Instance->Stop(FAlphaBlend(AnimSettings.UnequipMontageBlendOutTime));
		}
	}
}
#pragma endregion

#pragma region Throw
void UPlayerCharacterAnimInstance::UpdateThrowPose(float DeltaTime)
{
	const UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!IsValid(Inventory) || DeltaTime <= 0.f || !FMath::IsFinite(DeltaTime)) { return; }
	const FThrowMotionSettings& Settings = AnimSettings.ThrowSettings;

	const AThrowableWeapon* Throwable = Inventory->GetHeldThrowableWeapon();
	// A melee weapon is held with the same layer. It has no montages to fall back to.
	const AMeleeWeapon* Melee = Inventory->GetHeldMeleeWeapon();
	if (Melee && Melee->GetState() == EMeleeWeaponState::Unequipped) { Melee = nullptr; }
	if (Melee) { ReleaseHeldUnequipMontage(); }
	const bool bWantThrow = (Melee || (Settings.bEnable && Throwable && !Throwable->IsHandEmpty()))
		&& MovementState != EMovementState::EMS_Downed && MovementState != EMovementState::EMS_Dead;
	if (ThrowAlpha <= 0.f) { ThrowPoseId = INDEX_NONE; }
	UpdateLayerAlpha(ThrowAlpha, ThrowAlphaVelocity, bWantThrow, Settings.EnterHalfLife, Settings.ExitHalfLife, DeltaTime);
	if (ThrowAlpha <= 0.f) { return; }

	// --- Target pose. Once the throwable is gone the last one stays while the layer fades out.
	bool bFree = false, bThrowing = false;
	int32 PoseId = ThrowPoseId;
	if (Throwable)
	{
		const bool bOverhand = Throwable->IsOverhand();
		bThrowing = Throwable->IsFiring();
		bFree = !bThrowing && !Throwable->IsAiming();
		const float KeyTime = bFree ? 1.f : Throwable->GetThrowKeyTime(); // 0 = aim, 1 = hold
		PoseId = bFree ? 0 : (bThrowing ? 3 : 1) + (bOverhand ? 1 : 0);
		ThrowRightTarget = Settings.EvaluateRight(bOverhand, KeyTime, Throwable->GetThrowDirectionInCamera());
		ThrowLeftTarget = Settings.EvaluateLeft(KeyTime);
		ThrowGripAlpha = ThrowPoseId == INDEX_NONE ? 1.f
			: FMath::FInterpConstantTo(ThrowGripAlpha, Throwable->IsHandMeshShown() ? 1.f : 0.f, DeltaTime, 1.f / Settings.GripOpenTime);
	}
	else if (Melee)
	{
		bFree = Melee->IsPoseFree();
		bThrowing = Melee->IsPoseFixed();
		ThrowRightTarget = Melee->EvaluatePose(AnimSettings.MeleeSettings, PoseId);
		PoseId += MeleePoseIdOffset;
		ThrowLeftTarget = Settings.EvaluateLeft(1.f);
		ThrowGripAlpha = 1.f;
	}
	if (ThrowPoseId == INDEX_NONE)
	{
		ThrowRightArm = FThrowArmBlend();
		ThrowLeftArm = FThrowArmBlend();
		ThrowRightArm.Shown = ThrowRightTarget;
		ThrowLeftArm.Shown = ThrowLeftTarget;
		ThrowSprintAlpha = ThrowSprintVelocity = ThrowBusyAlpha = 0.f;
	}
	const bool bTargetChanged = ThrowPoseId != INDEX_NONE && PoseId != ThrowPoseId;
	ThrowPoseId = PoseId;
	BlendThrowArm(ThrowRightArm, ThrowRightTarget, bTargetChanged, DeltaTime);
	BlendThrowArm(ThrowLeftArm, ThrowLeftTarget, bTargetChanged, DeltaTime);
	FThrowArmPose Right = ThrowRightArm.Shown, Left = ThrowLeftArm.Shown;

	FTransform ToComponent;
	const FBareHandSwingSettings& Arms = AnimSettings.BareHandSettings;
	if (!GetCameraToArmMesh(Arms.CameraBobFollow, ToComponent)) { return; }

	// --- Locomotion, with the phase and weights shared with the camera bob.
	UPlayerCameraComponent* CameraMovement = PlayerCharacter->GetPlayerCameraComponent();
	const float Phase = CameraMovement->GetStridePhase();
	float WalkWeight = 0.f, CrouchWeight = 0.f, SprintWeight = 0.f;
	CameraMovement->GetGaitMotionWeights(WalkWeight, CrouchWeight, SprintWeight);

	const bool bWantSprint = bFree && Settings.SprintMotion.bEnable && bIsRunning && MovementState == EMovementState::EMS_Move
		&& Velocity.Size2D() >= AnimSettings.FlashlightSprintSettings.SprintMinSpeed;
	UpdateLayerAlpha(ThrowSprintAlpha, ThrowSprintVelocity, bWantSprint, Settings.SprintMotion.ReleaseHalfLife, Settings.SprintMotion.RegripHalfLife, DeltaTime);
	if (ThrowSprintAlpha > 0.f)
	{
		const FBareHandArmPose SprintLeft = Arms.EvaluateArm(-1.f, Phase, FVector(WalkWeight, CrouchWeight, SprintWeight));
		const FBareHandArmPose SprintRight = Settings.SprintMotion.EvaluateRightArm(Arms, Phase, SprintWeight);
		Right.Hand = FMath::Lerp(Right.Hand, SprintRight.Hand, ThrowSprintAlpha);
		Right.Elbow = FMath::Lerp(Right.Elbow, SprintRight.ElbowTarget, ThrowSprintAlpha);
		Right.Rotation = FQuat::Slerp(Right.Rotation, SprintRight.Wrist.Quaternion() * (Melee ? AnimSettings.MeleeSettings.Ready : Settings.RightHold).Rotation.Quaternion(), ThrowSprintAlpha);
		Left.Hand = FMath::Lerp(Left.Hand, SprintLeft.Hand, ThrowSprintAlpha);
		Left.Elbow = FMath::Lerp(Left.Elbow, SprintLeft.ElbowTarget, ThrowSprintAlpha);
	}
	ThrowLeftRotationAlpha = 1.f - ThrowSprintAlpha;

	ThrowBusyAlpha = FMath::FInterpTo(ThrowBusyAlpha, bThrowing ? 1.f : 0.f, DeltaTime, AnimSettings.WeaponBusyBlendSpeed);
	FVector BobLocation = FVector::ZeroVector;
	FRotator BobRotation = FRotator::ZeroRotator;
	Settings.WalkMotion.AddMotion(BobLocation, BobRotation, Phase, WalkWeight * FMath::Lerp(1.f, Settings.WalkMotion.FiringMotionScale, ThrowBusyAlpha));
	Settings.CrouchMotion.AddMotion(BobLocation, BobRotation, Phase, CrouchWeight * FMath::Lerp(1.f, Settings.CrouchMotion.FiringMotionScale, ThrowBusyAlpha));
	Right.Hand += BobLocation;
	Right.Rotation = BobRotation.Quaternion() * Right.Rotation;

	// --- ABP inputs.
	ThrowRightLocation = ToComponent.TransformPosition(Right.Hand);
	ThrowRightElbow = ToComponent.TransformPosition(Right.Elbow);
	ThrowRightRotation = (ToComponent.GetRotation() * Right.Rotation).Rotator();
	ThrowLeftLocation = ToComponent.TransformPosition(Left.Hand);
	ThrowLeftElbow = ToComponent.TransformPosition(Left.Elbow);
	ThrowLeftRotation = (ToComponent.GetRotation() * Left.Rotation).Rotator();
	ThrowLeftShoulderOffset = ToComponent.TransformVector(Settings.LeftShoulderOffset);
}

void UPlayerCharacterAnimInstance::BlendThrowArm(FThrowArmBlend& Arm, const FThrowArmPose& Target, bool bTargetChanged, float DeltaTime)
{
	if (bTargetChanged)
	{
		Arm.HandOffset = Arm.Shown.Hand - Target.Hand;
		Arm.HandOffsetVelocity = Arm.HandVelocity; // A cancelled swing runs out instead of stopping dead.
		FQuat Turn = Arm.Shown.Rotation * Target.Rotation.Inverse();
		Turn.EnforceShortestArcWith(FQuat::Identity);
		Arm.TurnOffset = Turn.ToRotationVector();
		Arm.TurnOffsetVelocity = FVector::ZeroVector;
		Arm.ElbowOffset = Arm.Shown.Elbow - Target.Elbow;
		Arm.ElbowOffsetVelocity = FVector::ZeroVector;
	}

	// Critically damped spring towards zero, same half life convention as SpringDamper_f.
	const double Damping = halflife_to_damping(AnimSettings.ThrowSettings.TransitionHalfLife) * 0.5;
	const double Fade = FMath::Exp(-Damping * DeltaTime);
	const auto Decay = [Damping, Fade, DeltaTime](FVector& Offset, FVector& OffsetVelocity)
	{
		const FVector Slope = OffsetVelocity + Offset * Damping;
		Offset = (Offset + Slope * DeltaTime) * Fade;
		OffsetVelocity = (OffsetVelocity - Slope * (Damping * DeltaTime)) * Fade;
	};
	Decay(Arm.HandOffset, Arm.HandOffsetVelocity);
	Decay(Arm.TurnOffset, Arm.TurnOffsetVelocity);
	Decay(Arm.ElbowOffset, Arm.ElbowOffsetVelocity);

	const FVector LastHand = Arm.Shown.Hand;
	Arm.Shown.Hand = Target.Hand + Arm.HandOffset;
	Arm.Shown.Rotation = FQuat::MakeFromRotationVector(Arm.TurnOffset) * Target.Rotation;
	Arm.Shown.Elbow = Target.Elbow + Arm.ElbowOffset;
	Arm.HandVelocity = (Arm.Shown.Hand - LastHand) / FMath::Max(DeltaTime, 0.001f);
}
#pragma endregion

#pragma region Pickup
void UPlayerCharacterAnimInstance::UpdatePickupPose(float DeltaTime)
{
	const UPickupMotionComponent* Motion = PlayerCharacter ? PlayerCharacter->GetPickupMotionComponent() : nullptr;
	if (!IsValid(Motion) || DeltaTime <= 0.f || !FMath::IsFinite(DeltaTime)) { return; }
	const FPickupMotionSettings& Settings = AnimSettings.PickupSettings;

	const bool bPlaying = Motion->IsPlaying();
	if (bPlaying)
	{
		const USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
		const UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
		if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

		const bool bRight = Motion->IsRightHand();
		const float Time = Motion->GetTime();
		FPickupArmState& Arm = bRight ? PickupRightArm : PickupLeftArm;
		const bool bStarted = PickupPlayId != Motion->GetPlayId();
		if (bStarted)
		{
			PickupPlayId = Motion->GetPlayId();
			bPickupWithFlashlight = Motion->IsHandOccupied();
			bPickupHandle = Motion->IsHoldingHandle();
			Arm.StartAlpha = Arm.Alpha;
		}

		const FTransform& View = Camera->GetComponentTransform();
		const FVector Item = View.InverseTransformPosition(Motion->GetItemLocation());
		// An item that went behind the player keeps its last direction.
		if (bStarted || bPickupHandle || (Time < Settings.GrabTime && Item.X > Settings.MinForward)) { PickupItem = Item; }
		const FVector Shoulder = View.InverseTransformPosition(ArmMesh->GetSocketLocation(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l")));
		Arm.Target = bPickupHandle ? Settings.EvaluateHandle(bRight, Shoulder, PickupItem, bPickupWithFlashlight)
			: Settings.Evaluate(bRight, Time, Shoulder, PickupItem);

		const bool bFromOldMotion = bStarted && Arm.Alpha > 0.f;
		if (bStarted && !bFromOldMotion)
		{
			Arm.Blend = FThrowArmBlend();
			Arm.Blend.Shown = Arm.Target;
		}
		BlendThrowArm(Arm.Blend, Arm.Target, bFromOldMotion, DeltaTime);
		const float ReachTime = bPickupHandle ? Settings.HandleReachTime : Settings.ReachTime;
		const float Alpha = bPickupHandle ? FMath::SmoothStep(0.f, ReachTime, Time) : Settings.GetAlpha(Time);
		Arm.Alpha = Time < ReachTime ? FMath::Lerp(Arm.StartAlpha, 1.f, Alpha) : Alpha;
		Arm.AlphaVelocity = 0.f;
		Arm.Grip = bPickupHandle ? FMath::SmoothStep(ReachTime, ReachTime + Settings.HandleGripTime, Time) : Settings.GetGrip(Time);
	}

	// Interrupted, or the other hand took over: the arm stays at its last target while it fades out.
	const float FadeHalfLife = bPickupHandle ? Settings.HandleReleaseHalfLife : Settings.CancelHalfLife;
	for (FPickupArmState* Arm : { &PickupLeftArm, &PickupRightArm })
	{
		const bool bInUse = bPlaying && (Arm == &PickupRightArm) == Motion->IsRightHand();
		if (bInUse || Arm->Alpha <= 0.f) { continue; }
		UpdateLayerAlpha(Arm->Alpha, Arm->AlphaVelocity, false, FadeHalfLife, FadeHalfLife, DeltaTime);
		BlendThrowArm(Arm->Blend, Arm->Target, false, DeltaTime);
	}

	// --- ABP inputs.
	PickupLeftAlpha = PickupLeftArm.Alpha;
	PickupRightAlpha = PickupRightArm.Alpha;
	PickupLeftGripAlpha = bPickupWithFlashlight ? 0.f : PickupLeftArm.Alpha * PickupLeftArm.Grip;
	PickupRightGripAlpha = PickupRightArm.Alpha * PickupRightArm.Grip;
	PickupLeftRotationAlpha = bPickupWithFlashlight ? 0.f : PickupLeftAlpha;
	UpdateQuickMeleeArm(DeltaTime);
	if (PickupLeftAlpha <= 0.f && PickupRightAlpha <= 0.f) { return; }

	FTransform ToComponent;
	if (!GetCameraToArmMesh(AnimSettings.BareHandSettings.CameraBobFollow, ToComponent)) { return; }
	const FThrowArmPose& LeftShown = QuickMeleeArm.Alpha > 0.f ? QuickMeleeArm.Blend.Shown : PickupLeftArm.Blend.Shown;
	PickupLeftLocation = ToComponent.TransformPosition(LeftShown.Hand);
	PickupLeftRotation = (ToComponent.GetRotation() * LeftShown.Rotation).Rotator();
	PickupLeftElbow = ToComponent.TransformPosition(LeftShown.Elbow);
	PickupRightLocation = ToComponent.TransformPosition(PickupRightArm.Blend.Shown.Hand);
	PickupRightRotation = (ToComponent.GetRotation() * PickupRightArm.Blend.Shown.Rotation).Rotator();
	PickupRightElbow = ToComponent.TransformPosition(PickupRightArm.Blend.Shown.Elbow);
}

void UPlayerCharacterAnimInstance::UpdateQuickMeleeArm(float DeltaTime)
{
	const UPlayerMeleeComponent* Component = PlayerCharacter->GetMeleeComponent();
	const AMeleeWeapon* Weapon = Component ? Component->GetQuickWeapon() : nullptr;
	const FMeleeMotionSettings& Settings = AnimSettings.MeleeSettings;
	if (Weapon)
	{
		int32 PoseId = 0;
		QuickMeleeArm.Target = FMeleeMotionSettings::Mirror(Weapon->EvaluatePose(Settings, PoseId));
		if (QuickMeleeArm.Alpha <= 0.f)
		{
			QuickMeleeArm.Blend = FThrowArmBlend();
			QuickMeleeArm.Blend.Shown = QuickMeleeArm.Target;
			QuickMeleePoseId = PoseId;
		}
		BlendThrowArm(QuickMeleeArm.Blend, QuickMeleeArm.Target, PoseId != QuickMeleePoseId, DeltaTime);
		QuickMeleePoseId = PoseId;
	}
	else if (QuickMeleeArm.Alpha > 0.f) { BlendThrowArm(QuickMeleeArm.Blend, QuickMeleeArm.Target, false, DeltaTime); }
	UpdateLayerAlpha(QuickMeleeArm.Alpha, QuickMeleeArm.AlphaVelocity, Weapon != nullptr, Settings.QuickHalfLife, Settings.QuickHalfLife, DeltaTime);
	if (QuickMeleeArm.Alpha <= 0.f) { return; }

	PickupLeftAlpha = FMath::Max(PickupLeftAlpha, QuickMeleeArm.Alpha);
	PickupLeftRotationAlpha = PickupLeftAlpha;
	PickupLeftGripAlpha = PickupLeftAlpha;
	// The gun makes room. It is the last one to move the right hand, so this adds to everything else.
	if (const FWeaponSprintSettings* Sprint = GetSprintSettings())
	{
		const FTransform Moved = OffsetHandInCameraAxes(FTransform(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec), Sprint->PivotOffset,
			Settings.GunLowerLocation * QuickMeleeArm.Alpha, Settings.GunLowerRotation * QuickMeleeArm.Alpha);
		ConvertedCurrentRecoil_Rot = Moved.Rotator();
		ConvertedCurrentRecoil_Vec = Moved.GetLocation();
	}
}
#pragma endregion

#pragma region Prone
void UPlayerCharacterAnimInstance::UpdateProneCrawl(float DeltaTime)
{
	const UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	UPlayerCameraComponent* CameraMovement = PlayerCharacter ? PlayerCharacter->GetPlayerCameraComponent() : nullptr;
	const UPlayerMovementComponent* Movement = PlayerCharacter ? PlayerCharacter->GetPlayerMovementComponent() : nullptr;
	if (!IsValid(Inventory) || !IsValid(CameraMovement) || !IsValid(Movement) || DeltaTime <= 0.f || !FMath::IsFinite(DeltaTime)) { return; }
	const FProneCrawlSettings& Settings = AnimSettings.ProneSettings;

	// --- What is in the hands. After the last throw the weapon stays selected, but the hand is empty.
	const AThrowableWeapon* Throwable = Inventory->GetHeldThrowableWeapon();
	const bool bThrewLast = Throwable && AnimSettings.ThrowSettings.bEnable && Throwable->IsHandEmpty();
	const bool bBare = Inventory->IsBareHanded() || bThrewLast;
	// The throw layer drives the right arm while a throwable is in the hand. Without it the throwable has its montages.
	const AMeleeWeapon* Melee = Inventory->GetHeldMeleeWeapon();
	const bool bThrowableArm = Melee || (Throwable && !bThrewLast && AnimSettings.ThrowSettings.bEnable);
	bool bBusy = false;
	if (bThrowableArm)
	{
		bBusy = Melee ? !Melee->IsPoseFree() : Throwable->IsAiming() || Throwable->IsFiring();
	}
	else if (!bBare)
	{
		// Firing, reloading or switching: both hands go back to the item. ADS always wins.
		if (const AWeapon* Weapon = GetAdsWeapon())
		{
			const EWeaponStateType State = Weapon->GetCurrentState();
			bBusy = State != EWeaponStateType::WeaponStateType_Idle && State != EWeaponStateType::WeaponStateType_None;
		}
		bBusy = bBusy || bIsZoomIn || AdsAlpha > 0.f;
	}

	const bool bWantLayer = Settings.bEnable && Movement->IsProne() && MovementState == EMovementState::EMS_Move;
	UpdateLayerAlpha(ProneLayerAlpha, ProneLayerVelocity, bWantLayer, Settings.EnterHalfLife, Settings.ExitHalfLife, DeltaTime);
	UpdateLayerAlpha(ProneFreeAlpha, ProneFreeVelocity, !bBusy, Settings.BusyHalfLife, Settings.BusyHalfLife, DeltaTime);
	UpdateLayerAlpha(ProneBareAlpha, ProneBareVelocity, bBare, Settings.EnterHalfLife, Settings.EnterHalfLife, DeltaTime);
	if (ProneLayerAlpha <= 0.f)
	{
		ProneLeftAlpha = ProneRightAlpha = ProneCarryAlpha = 0.f;
		return;
	}

	// --- Same phase as the camera crawl bob and the hand plant sounds. The crawl weight is the camera's crawl gait weight
	// without the speed ratio: a slow crawl is still a full crawl, only slower, and a stop blends to the rest pose.
	const float Phase = CameraMovement->GetStridePhase();
	const float Stride = CameraMovement->GetProneStrideLength();
	const float Crawl = CameraMovement->GetProneBobWeight();

	// Bare hands: both arms, rest pose when stopped. Item in the right hand: the left arm crawls only while moving and free.
	const float ItemLeft = Crawl * ProneFreeAlpha;
	ProneLeftAlpha = ProneLayerAlpha * FMath::Lerp(ItemLeft, 1.f, ProneBareAlpha) * (1.f - PickupLeftAlpha);
	ProneRightAlpha = ProneLayerAlpha * ProneBareAlpha * (1.f - PickupRightAlpha);
	ProneCarryAlpha = ProneLayerAlpha * (1.f - ProneBareAlpha) * ItemLeft * (1.f - PickupRightAlpha);

	const USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	const UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	FTransform ToComponent;
	if (!IsValid(ArmMesh) || !IsValid(Camera) || !GetCameraToArmMesh(Settings.CameraBobFollow, ToComponent)) { return; }

	// --- Crawl frame: the view yaw and part of its pitch, so the hands stay near the ground when looking up or down.
	const FRotator View = Camera->GetComponentRotation();
	const FRotator CrawlRotation(View.Pitch * Settings.ViewPitchFollow, View.Yaw, 0.f);
	const FTransform CrawlInWorld(CrawlRotation, Camera->GetComponentLocation());
	const FTransform CrawlToComponent = FTransform(View.Quaternion().Inverse() * CrawlRotation.Quaternion()) * ToComponent;

	const auto Solve = [&](float Side, float CrawlWeight, FVector& OutLocation, FRotator& OutRotation, FVector& OutElbow)
	{
		FThrowArmPose Pose = Settings.Evaluate(Side, Phase, Stride, CrawlWeight);
		// The shoulders turn with the view: keep the hand within reach of the real shoulder.
		const FVector Shoulder = CrawlInWorld.InverseTransformPosition(ArmMesh->GetSocketLocation(Side > 0.f ? TEXT("upperarm_r") : TEXT("upperarm_l")));
		Pose.Hand = Shoulder + (Pose.Hand - Shoulder).GetClampedToMaxSize(Settings.MaxReach);
		OutLocation = CrawlToComponent.TransformPosition(Pose.Hand);
		OutRotation = (CrawlToComponent.GetRotation() * Pose.Rotation).Rotator();
		OutElbow = CrawlToComponent.TransformPosition(Pose.Elbow);
	};
	if (ProneLeftAlpha > 0.f) { Solve(-1.f, ProneBareAlpha > 0.f ? FMath::Lerp(1.f, Crawl, ProneBareAlpha) : 1.f, ProneLeftLocation, ProneLeftRotation, ProneLeftElbow); }
	if (ProneRightAlpha > 0.f) { Solve(1.f, Crawl, ProneRightLocation, ProneRightRotation, ProneRightElbow); }

	// --- Item in the right hand: carried low on its side, moving with the right arm.
	if (ProneCarryAlpha <= 0.f) { return; }
	FVector CarryLocation;
	FRotator CarryRotation;
	Settings.EvaluateCarry(Phase, Stride, ProneCarryAlpha, CarryLocation, CarryRotation);
	if (bThrowableArm)
	{
		const FTransform Moved = OffsetHandInCameraAxes(FTransform(ThrowRightRotation, ThrowRightLocation), FVector::ZeroVector, CarryLocation, CarryRotation);
		ThrowRightLocation = Moved.GetLocation();
		ThrowRightRotation = Moved.Rotator();
	}
	else if (const FWeaponSprintSettings* Sprint = GetSprintSettings())
	{
		const FTransform Moved = OffsetHandInCameraAxes(FTransform(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec), Sprint->PivotOffset, CarryLocation, CarryRotation);
		ConvertedCurrentRecoil_Rot = Moved.Rotator();
		ConvertedCurrentRecoil_Vec = Moved.GetLocation();
	}
}

FTransform UPlayerCharacterAnimInstance::OffsetHandInCameraAxes(const FTransform& Hand, const FVector& PivotOffset, const FVector& OffsetLocation, const FRotator& OffsetRotation) const
{
	const USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	const UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return Hand; }
	// Same pivot technique as ApplySprintToRightHand: turn around the item's center with camera axes.
	const FQuat CameraRotation = Camera->GetComponentTransform().GetRelativeTransform(ArmMesh->GetComponentTransform()).GetRotation();
	const FTransform Pivot(CameraRotation, Hand.TransformPosition(PivotOffset));
	return Hand.GetRelativeTransform(Pivot) * FTransform(OffsetRotation, OffsetLocation) * Pivot;
}
#pragma endregion

#pragma region Ladder
void UPlayerCharacterAnimInstance::UpdateLadderPose(float DeltaTime)
{
	const UPlayerMovementComponent* Movement = PlayerCharacter ? PlayerCharacter->GetPlayerMovementComponent() : nullptr;
	const UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!IsValid(Movement) || !IsValid(Inventory) || DeltaTime <= 0.f || !FMath::IsFinite(DeltaTime)) { return; }
	const FLadderPoseSettings& Settings = AnimSettings.LadderSettings;

	// The movement of this frame comes after the animation: ask for the state it will have then.
	const FPlayerLadderPose Pose = Movement->GetLadderPose(DeltaTime);
	if (!Pose.IsActive() || !Settings.bEnable)
	{
		// Let go: the hands stay where they are relative to the view and fade out.
		UpdateLayerAlpha(LadderLeftAlpha, LadderLeftVelocity, false, Settings.ReleaseHalfLife, Settings.ReleaseHalfLife, DeltaTime);
		UpdateLayerAlpha(LadderRightAlpha, LadderRightVelocity, false, Settings.ReleaseHalfLife, Settings.ReleaseHalfLife, DeltaTime);
		LadderFreeAlpha = LadderFreeVelocity = 0.f;
		return;
	}
	const USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	const UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

	// An item on its way down keeps the arms until it is gone.
	UpdateLayerAlpha(LadderFreeAlpha, LadderFreeVelocity, !IsValid(Inventory->GetCurrentItem()), 0.05f, 0.05f, DeltaTime);

	// --- Ladder space -> ArmMesh component space, with the camera where it will be when this pose is drawn. The camera
	// component takes over the control rotation only at the end of the frame. The view bob is not part of it: it moves the
	// view, not the hands on the ladder.
	const FTransform& ArmTransform = ArmMesh->GetComponentTransform();
	const FTransform& CameraNow = Camera->GetComponentTransform();
	const FTransform CameraThen(PlayerCharacter->GetControlRotation().Quaternion(), CameraNow.GetLocation() + Pose.BodyShift);
	const FTransform ArmThen = ArmTransform.GetRelativeTransform(CameraNow) * CameraThen;
	const FTransform ToComponent = Pose.Ladder.GetRelativeTransform(ArmThen);

	const auto Solve = [&](bool bRight, float& Alpha, FVector& OutLocation, FRotator& OutRotation, FVector& OutElbow)
	{
		const FLadderHandPose Hand = Settings.Evaluate(bRight, Pose, Movement->GetLadderSettings());
		// The rise is limited for a climb that starts on the ladder (load).
		const float Wanted = Hand.Weight * LadderFreeAlpha;
		Alpha = Wanted > Alpha ? FMath::Min(Wanted, Alpha + 8.f * DeltaTime) : Wanted;
		const FVector Shoulder = ArmTransform.InverseTransformPosition(ArmMesh->GetSocketLocation(bRight ? TEXT("upperarm_r") : TEXT("upperarm_l")));
		OutLocation = Shoulder + (ToComponent.TransformPosition(Hand.Arm.Hand) - Shoulder).GetClampedToMaxSize(Settings.MaxReach);
		OutRotation = (ToComponent.GetRotation() * Hand.Arm.Rotation).Rotator();
		OutElbow = Shoulder + ToComponent.TransformVectorNoScale(FVector(Settings.Elbow.X, (bRight ? 1.0 : -1.0) * Settings.Elbow.Y, Settings.Elbow.Z));
		return Alpha * Hand.Grip;
	};
	LadderLeftVelocity = LadderRightVelocity = 0.f;
	PickupLeftGripAlpha = FMath::Max(PickupLeftGripAlpha, Solve(false, LadderLeftAlpha, LadderLeftLocation, LadderLeftRotation, LadderLeftElbow));
	PickupRightGripAlpha = FMath::Max(PickupRightGripAlpha, Solve(true, LadderRightAlpha, LadderRightLocation, LadderRightRotation, LadderRightElbow));
}
#pragma endregion

#pragma region SkillWeapon
void UPlayerCharacterAnimInstance::UpdateSkillWeaponSocket(float DeltaTime)
{
	if (!CurrentSkillWeapon) { return; }

	if (CurrentSkillWeapon->GetCurrentState() == EWeaponStateType::WeaponStateType_Targeting || CurrentSkillWeapon->GetCurrentState() == EWeaponStateType::WeaponStateType_Firing)
	{
		CurrentSkillWeaponSocketTransform.SetRotation((FMath::RInterpTo(CurrentSkillWeaponSocketTransform.GetRotation().Rotator(), SkillWeaponSocketTransform_Active.GetRotation().Rotator(), DeltaTime, AnimSettings.ActiveRotationInterpSpeed_SkillWeapon)).Quaternion());
		CurrentSkillWeaponSocketTransform.SetTranslation(FMath::VInterpTo(CurrentSkillWeaponSocketTransform.GetTranslation(), SkillWeaponSocketTransform_Active.GetTranslation(), DeltaTime, AnimSettings.ActiveLocationInterpSpeed_SkillWeapon));
	}
	else
	{
		CurrentSkillWeaponSocketTransform.SetRotation((FMath::RInterpTo(CurrentSkillWeaponSocketTransform.GetRotation().Rotator(), SkillWeaponSocketTransform_Inactive.GetRotation().Rotator(), DeltaTime, AnimSettings.InctiveRotationInterpSpeed_SkillWeapon)).Quaternion());
		CurrentSkillWeaponSocketTransform.SetTranslation(FMath::VInterpTo(CurrentSkillWeaponSocketTransform.GetTranslation(), SkillWeaponSocketTransform_Inactive.GetTranslation(), DeltaTime, AnimSettings.InctiveLocationInterpSpeed_SkillWeapon));
	}
}

void UPlayerCharacterAnimInstance::AddSkillWeaponRecoil(FArmRecoilParams* armrecoil, float AdditionalRecoilAmountX, float AdditionalRecoilAmountY, float AdditionalRecoilAmountZ)
{
	if (armrecoil)
	{
		bIsSkillWeaponRecoiling = true;
		SkillWeaponRecoil = *armrecoil;

		// NOTE: the amounts below come from ArmRecoil (the gun), not from SkillWeaponRecoil that was set above.
		FRotator RandRecoil_Rot;
		FVector RandRecoil_Vec;

		RandRecoil_Rot.Roll = FMath::RandRange((ArmRecoil.Recoil_Rot.Roll + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMin_Rot.Roll, (ArmRecoil.Recoil_Rot.Roll + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMax_Rot.Roll);
		RandRecoil_Rot.Pitch = FMath::RandRange((ArmRecoil.Recoil_Rot.Pitch + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMin_Rot.Pitch, (ArmRecoil.Recoil_Rot.Pitch + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMax_Rot.Pitch);
		RandRecoil_Rot.Yaw = FMath::RandRange((ArmRecoil.Recoil_Rot.Yaw + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMin_Rot.Yaw, (ArmRecoil.Recoil_Rot.Yaw + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMax_Rot.Yaw);

		RandRecoil_Vec.X = FMath::RandRange((ArmRecoil.Recoil_Vec.X + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMin_Vec.X, (ArmRecoil.Recoil_Vec.X + AdditionalRecoilAmountX) * ArmRecoil.RecoilRangeMax_Vec.X);
		RandRecoil_Vec.Y = FMath::RandRange((ArmRecoil.Recoil_Vec.Y + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMin_Vec.Y, (ArmRecoil.Recoil_Vec.Y + AdditionalRecoilAmountY) * ArmRecoil.RecoilRangeMax_Vec.Y);
		RandRecoil_Vec.Z = FMath::RandRange((ArmRecoil.Recoil_Vec.Z + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMin_Vec.Z, (ArmRecoil.Recoil_Vec.Z + AdditionalRecoilAmountZ) * ArmRecoil.RecoilRangeMax_Vec.Z);

		TotalTargetSkillWeaponRecoil_Rot += RandRecoil_Rot;
		TotalTargetSkillWeaponRecoil_Vec += RandRecoil_Vec;
	}
}

void UPlayerCharacterAnimInstance::UpdateSkillWeaponRecoil(float DeltaTime)
{
	if (bIsSkillWeaponRecoiling)
	{
		ApplySkillWeaponRecoil(DeltaTime);
		RecoverSkillWeaponRecoil(DeltaTime);
	}
}

void UPlayerCharacterAnimInstance::ApplySkillWeaponRecoil(float DeltaTime)
{
	// Always true, as in ApplyArmRecoil.
	if (&SkillWeaponRecoil)
	{
		FRotator InterpRecoilTarget_Rot = FMath::RInterpTo(CurrentSkillWeaponRecoil_Rot, TotalTargetSkillWeaponRecoil_Rot, DeltaTime, SkillWeaponRecoil.RecoilSpeed);
		CurrentSkillWeaponRecoil_Rot = InterpRecoilTarget_Rot;

		FVector InterpRecoilTarget_Vec = FMath::VInterpTo(CurrentSkillWeaponRecoil_Vec, TotalTargetSkillWeaponRecoil_Vec, DeltaTime, SkillWeaponRecoil.RecoilSpeed);
		CurrentSkillWeaponRecoil_Vec = InterpRecoilTarget_Vec;
	}
}

void UPlayerCharacterAnimInstance::RecoverSkillWeaponRecoil(float DeltaTime)
{
	FRotator InterpRecoilRecoverTarget_Rot = FMath::RInterpTo(TotalTargetSkillWeaponRecoil_Rot, FRotator::ZeroRotator, DeltaTime, SkillWeaponRecoil.RecoilRecoverSpeed);
	TotalTargetSkillWeaponRecoil_Rot = InterpRecoilRecoverTarget_Rot;

	FVector InterpRecoilRecoverTarget_Vec = FMath::VInterpTo(TotalTargetSkillWeaponRecoil_Vec, FVector::ZeroVector, DeltaTime, SkillWeaponRecoil.RecoilRecoverSpeed);
	TotalTargetSkillWeaponRecoil_Vec = InterpRecoilRecoverTarget_Vec;

	if (CurrentSkillWeaponRecoil_Rot.IsNearlyZero()
		&& CurrentSkillWeaponRecoil_Vec.IsNearlyZero())
	{
		TotalTargetSkillWeaponRecoil_Rot = FRotator::ZeroRotator;
		CurrentSkillWeaponRecoil_Rot = FRotator::ZeroRotator;

		TotalTargetSkillWeaponRecoil_Vec = FVector::ZeroVector;
		CurrentSkillWeaponRecoil_Vec = FVector::ZeroVector;

		bIsSkillWeaponRecoiling = false;
	}
}

void UPlayerCharacterAnimInstance::ConvertSkillWeaponRecoilValueFrame()
{
	//TODO: 스피링 댐퍼 적용
	ConvertedSkillWeaponCurrentRecoil_Rot = (CurrentSkillWeaponSocketTransform.GetRotation() * CurrentSkillWeaponRecoil_Rot.Quaternion()).Rotator();
	ConvertedSkillWeaponCurrentRecoil_Vec = CurrentSkillWeaponSocketTransform.GetRotation().RotateVector(CurrentSkillWeaponRecoil_Vec) + CurrentSkillWeaponSocketTransform.GetTranslation();

	if (CurrentSkillWeapon)
	{
		CurrentSkillWeapon->GetWeaponMesh()->SetRelativeRotation(ConvertedSkillWeaponCurrentRecoil_Rot);
		CurrentSkillWeapon->GetWeaponMesh()->SetRelativeLocation(ConvertedSkillWeaponCurrentRecoil_Vec);
	}
}
#pragma endregion

#pragma region LegacyAim
void UPlayerCharacterAnimInstance::SetAimPoint()
{
	FTransform CameraTransform = PlayerCharacter->GetCameraComponent()->GetComponentTransform();
	FTransform HandRootTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();

	FTransform CameraRelativeTransform = CameraTransform.GetRelativeTransform(HandRootTransform);

	// Camera in ArmMesh component space, moved along its forward axis.
	const float CamOffset = AnimSettings.AimPointForwardOffset;

	AimPointLocation = CameraRelativeTransform.GetLocation() + CameraRelativeTransform.GetRotation().GetForwardVector() * CamOffset;
	AimPointRotation = CameraRelativeTransform.GetRotation().Rotator();
}

void UPlayerCharacterAnimInstance::SetTargetRightHandTransform()
{
	if (IsValid(PlayerCharacter->GetInventorySystemComponent())
		&& PlayerCharacter->GetInventorySystemComponent() != nullptr)
	{
		if (PlayerCharacter->GetInventorySystemComponent()->GetWeaponNum() != 0
			&& IsValid(PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon())
			&& PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon() != nullptr)
		{
			FTransform RootTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();

			FTransform CameraTransform = PlayerCharacter->GetCameraComponent()->GetComponentTransform();
			FTransform WeaponAimSocketTransform = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetWeaponMesh()->GetSocketTransform(FName(TEXT("Aim")));
			FTransform RightHandTransform = PlayerCharacter->GetArmMesh()->GetBoneTransform(FName(TEXT("hand_r")));

			// Everything in ArmMesh component space.
			FTransform CameraRelativeTransform = CameraTransform.GetRelativeTransform(RootTransform);
			FTransform WeaponAimSocketRelativeTransform = WeaponAimSocketTransform.GetRelativeTransform(RootTransform);
			FTransform RightHandRelativeTransform = RightHandTransform.GetRelativeTransform(RootTransform);

			const float CamOffset = AnimSettings.HandTargetForwardOffset;

			AimPointRelativeLocation = CameraRelativeTransform.GetLocation() + CameraRelativeTransform.GetRotation().GetForwardVector() * CamOffset;
			AimPointRelativeRotation = CameraRelativeTransform.GetRotation().Rotator();

			// Aim point + offset from the Aim socket to the hand.
			HandTargetRelativeLocation = AimPointRelativeLocation + (RightHandRelativeTransform.GetLocation() - WeaponAimSocketRelativeTransform.GetLocation());
			HandTargetRelativeRotation = AimPointRelativeRotation + (RightHandRelativeTransform.GetRotation().Rotator() - WeaponAimSocketRelativeTransform.GetRotation().Rotator());
		}
	}
}

void UPlayerCharacterAnimInstance::SetAimSocket()
{
	//TODO: Logic 손봐야함

	if (IsValid(PlayerCharacter->GetInventorySystemComponent())
		&& PlayerCharacter->GetInventorySystemComponent() != nullptr)
	{
		if (PlayerCharacter->GetInventorySystemComponent()->GetWeaponNum() != 0
			&& IsValid(PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon())
			&& PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon() != nullptr)
		{
			FTransform AimSocketTransform = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetWeaponMesh()->GetSocketTransform(FName(TEXT("Aim")));
			FTransform IKHandGunTransform = PlayerCharacter->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

			AimSocketRelativeTransform = AimSocketTransform.GetRelativeTransform(IKHandGunTransform);
		}
	}
	else
	{
		FTransform AimSocketTransform = PlayerCharacter->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));
		FTransform IKHandGunTransform = PlayerCharacter->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

		AimSocketRelativeTransform = IKHandGunTransform.GetRelativeTransform(AimSocketTransform);
	}
}
#pragma endregion

#pragma region Unused
void UPlayerCharacterAnimInstance::UpdateRightHandTilt(float DeltaTime)
{
}

void UPlayerCharacterAnimInstance::LogTransform(const FTransform& Transform, const FString& TransformName)
{
	FVector Location = Transform.GetLocation();
	FRotator Rotation = Transform.Rotator();
	FVector Scale = Transform.GetScale3D();

	// Uncomment to log.
	//UE_LOG(LogTemp, Log, TEXT("%s: Location: X=%.2f, Y=%.2f, Z=%.2f | Rotation: Pitch=%.2f, Yaw=%.2f, Roll=%.2f | Scale: X=%.2f, Y=%.2f, Z=%.2f"),
		//*TransformName,
		//Location.X, Location.Y, Location.Z,
		//Rotation.Pitch, Rotation.Yaw, Rotation.Roll,
		//Scale.X, Scale.Y, Scale.Z);
}
#pragma endregion
