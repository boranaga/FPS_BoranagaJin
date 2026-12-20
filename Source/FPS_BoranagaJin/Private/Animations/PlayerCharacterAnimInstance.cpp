


#include "Animations/PlayerCharacterAnimInstance.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"

#include "Items/InventorySystemComponent.h"
#include "Items/FlashlightItem.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
//#include "Items/WeaponState/WeaponBaseState.h"

#include "KismetAnimationLibrary.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Curves/CurveFloat.h"


void UPlayerCharacterAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	PlayerCharacter = Cast<ACharacterPlayer>(TryGetPawnOwner());

	if (PlayerCharacter)
	{
		// <Character Movement>
		MovementState = PlayerCharacter->GetPlayerMovementComponent()->GetMovementState();
		bIsRunning = PlayerCharacter->GetPlayerMovementComponent()->IsRunning();
		bIsCrouching = PlayerCharacter->GetPlayerMovementComponent()->IsCrouching();
		bIsDashing = PlayerCharacter->GetPlayerMovementComponent()->IsDashing();
		Velocity = PlayerCharacter->GetPlayerMovementComponent()->Velocity;
		MovementInputVector = PlayerCharacter->GetPlayerMovementComponent()->GetMovementInputVector();

		// <InventorySystem>
		InventorySystemComponent = PlayerCharacter->GetInventorySystemComponent();

		//-------------------------------------------
		// <weapon System>
		LoadAnimationData();

		SetAimPoint();
		CurrentWeaponStateType = EWeaponStateType::WeaponStateType_None;

		if (PlayerCharacter->GetInventorySystemComponent())
		{
			//SetAimSocket();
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
		// <Character Movement>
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
		// <Weapon System>
		bIsZoomIn = PlayerCharacter->GetInventorySystemComponent()->IsZoomIn();
		//ScreenCenterWorldLocation = Character->GetWeaponSystem()->GetScreenCenterWorldPosition();
		//TargetRightHandWorldLocation = Character->GetWeaponSystem()->GetTargetRightHandWorldLocation();
		SetTargetRightHandTransform();


		//TODO: Update 말고 트리거로 작동하게 해야함
		//SetAimSocket();
		//SetAimPoint();
		if (PlayerCharacter->GetInventorySystemComponent())
		{
			//SetAimSocket();
			UpdateRightHandSocket(DeltaTime);
			UpdateSkillWeaponSocket(DeltaTime);
			SetAimPoint();
			UpdateWeapon();

			if (AnimSettings.bUseDampingRatio)
			{
				//UpdateSpringDamper_Upgrade_2(DeltaTime);
				//UpdateSpringDamper_Upgrade(DeltaTime);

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
			//UpdateSpringDamper(DeltaTime);
			//UpdateSpringDamper_Upgrade(DeltaTime);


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
		}

		// DefalutCameraRelativeTransform = Character->GetCamera()->GetRelativeTransform();
		// LogTransform(AimSocketRelativeTransform);
	}
}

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

				if (CurrentWeapon != PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon())
				{
					// <Recoil>
					ArmRecoil = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo(); //TODO: 이제 AddArmRecoil에서 struct 정보 가져오기 때문에 이 줄은 없어도 될듯
					ArmRecoil_Hand = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_Hand();
					ArmRecoil_UpperArm = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_UpperArm();
					ArmRecoil_LowerArm = *PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetArmRecoilInfo_LowerArm();
				}

				//if (CurrentSkillWeapon != PlayerCharacter->GetWeaponSystemComponent()->GetCurrentSkillWeapon())
				//{
				//	// <SkillWeaponSocket>
				//	SkillWeaponSocketTransform_Active = PlayerCharacter->GetWeaponSystemComponent()->GetCurrentSkillWeapon()->GetSkillWeaponSocketTransform_Active();
				//	SkillWeaponSocketTransform_Inactive = PlayerCharacter->GetWeaponSystemComponent()->GetCurrentSkillWeapon()->GetSkillWeaponSocketTransform_Inactive();
				//}
			}
			else
			{
				bHasWeapon = false;
			}
		}

		//if (CurrentWeapon != Character->GetWeaponSystem()->GetCurrentWeapon())
		//{
		//	CurrentWeapon = Character->GetWeaponSystem()->GetCurrentWeapon();

		//	//SetAimSocket();
		//	UE_LOG(LogTemp, Warning, TEXT("Weapon Updated!!!"));
		//}

		//if (Character->GetWeaponSystem()->IsZoomIn())
		//{
		//	SetAimSocket();
		//}
	}
}

void UPlayerCharacterAnimInstance::SetAimSocket()
{
	//TODO: Logic 손봐야함
	//if (IsValid(Character->GetWeaponSystem())
	//	&& Character->GetWeaponSystem() != nullptr)
	//{
	//	if (Character->GetWeaponSystem()->GetWeaponNum() != 0
	//		&& IsValid(Character->GetWeaponSystem()->GetCurrentWeapon())
	//		&& Character->GetWeaponSystem()->GetCurrentWeapon() != nullptr)
	//	{
	//		FTransform AimSocketTransform = Character->GetWeaponSystem()->GetCurrentWeapon()->GetSocketTransform(FName(TEXT("Aim")));
	//		FTransform RightHandTransform = Character->GetMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

	//		AimSocketRelativeTransform = AimSocketTransform.GetRelativeTransform(RightHandTransform);
	//	}
	//}
	//else
	//{
	//	FTransform AimSocketTransform = Character->GetMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));
	//	FTransform RightHandTransform = Character->GetMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

	//	AimSocketRelativeTransform = AimSocketTransform.GetRelativeTransform(RightHandTransform);
	//}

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
			//AimSocketRelativeTransform = IKHandGunTransform.GetRelativeTransform(AimSocketTransform);
		}
	}
	else
	{
		FTransform AimSocketTransform = PlayerCharacter->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));
		FTransform IKHandGunTransform = PlayerCharacter->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

		//AimSocketRelativeTransform = AimSocketTransform.GetRelativeTransform(IKHandGunTransform);
		AimSocketRelativeTransform = IKHandGunTransform.GetRelativeTransform(AimSocketTransform);
	}
}

void UPlayerCharacterAnimInstance::SetAimPoint()
{
	FTransform CameraTransform = PlayerCharacter->GetCameraComponent()->GetComponentTransform();
	//FTransform HandRootTransform = Character->GetMesh()->GetSocketTransform(FName(TEXT("ik_hand_root")));
	//FTransform HandRootTransform = Character->GetMesh()->GetBoneTransform(FName(TEXT("ik_hand_root")), ERelativeTransformSpace::RTS_World);
	FTransform HandRootTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();

	FTransform CameraRelativeTransform = CameraTransform.GetRelativeTransform(HandRootTransform);
	//FTransform CameraRelativeTransform = HandRootTransform.GetRelativeTransform(CameraTransform);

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
			//FTransform RootTransform = Character->GetMesh()->GetBoneTransform(FName(TEXT("ik_hand_root")), ERelativeTransformSpace::RTS_World);
			FTransform RootTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
			
			FTransform CameraTransform = PlayerCharacter->GetCameraComponent()->GetComponentTransform();
			FTransform WeaponAimSocketTransform = PlayerCharacter->GetInventorySystemComponent()->GetCurrentWeapon()->GetWeaponMesh()->GetSocketTransform(FName(TEXT("Aim")));
			FTransform RightHandTransform = PlayerCharacter->GetArmMesh()->GetBoneTransform(FName(TEXT("hand_r")));

			FTransform CameraRelativeTransform = CameraTransform.GetRelativeTransform(RootTransform);
			FTransform WeaponAimSocketRelativeTransform = WeaponAimSocketTransform.GetRelativeTransform(RootTransform);
			FTransform RightHandRelativeTransform = RightHandTransform.GetRelativeTransform(RootTransform);

			const float CamOffset = AnimSettings.HandTargetForwardOffset;

			AimPointRelativeLocation = CameraRelativeTransform.GetLocation() + CameraRelativeTransform.GetRotation().GetForwardVector() * CamOffset;
			AimPointRelativeRotation = CameraRelativeTransform.GetRotation().Rotator();

			HandTargetRelativeLocation = AimPointRelativeLocation + (RightHandRelativeTransform.GetLocation() - WeaponAimSocketRelativeTransform.GetLocation());
			HandTargetRelativeRotation = AimPointRelativeRotation + (RightHandRelativeTransform.GetRotation().Rotator() - WeaponAimSocketRelativeTransform.GetRotation().Rotator());
		}
	}
}

bool UPlayerCharacterAnimInstance::ComputeAdsHandTarget(AWeapon* Weapon, FTransform& OutHandRelative) const
{
	if (!PlayerCharacter || !IsValid(Weapon) || !IsValid(Weapon->GetWeaponMesh())) { return false; }

	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return false; }

	const FWeaponAdsSettings& Ads = Weapon->GetAdsSettings();
	const FName AimSocketName = Ads.AimSocketName.IsNone() ? FName(TEXT("Aim")) : Ads.AimSocketName;
	const int32 HandBoneIndex = ArmMesh->GetBoneIndex(AnimSettings.AdsHandBoneName);
	if (HandBoneIndex == INDEX_NONE || !Weapon->GetWeaponMesh()->DoesSocketExist(AimSocketName)) { return false; }

	const FTransform RootTransform = ArmMesh->GetComponentTransform();
	const FTransform CameraTransform = Camera->GetComponentTransform();
	const FTransform AimSocketTransform = Weapon->GetWeaponMesh()->GetSocketTransform(AimSocketName);
	const FTransform HandTransform = ArmMesh->GetBoneTransform(HandBoneIndex);

	// 1) hand_r expressed in sight space. The weapon is attached to the hand, so this is rigid and the
	//    pose we feed back through FABRIK does not change it.
	const FTransform HandInSight = HandTransform.GetRelativeTransform(AimSocketTransform);

	// 2) Desired sight transform (world): SightDistance in front of the camera on its forward axis = screen center.
	const FTransform SightOnCenterRay(Ads.SightRotationOffset, FVector(Ads.SightDistance, 0.f, 0.f) + Ads.SightLocationOffset);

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
	AdsAlpha = FMath::FInterpTo(AdsAlpha, TargetAlpha, DeltaTime, Settings.AdsAlphaInterpSpeed);
	if (FMath::IsNearlyEqual(AdsAlpha, TargetAlpha, 0.001f)) { AdsAlpha = TargetAlpha; }

	UpdateAdsSway(DeltaTime, Settings);
	ApplyAdsToRightHand(Weapon, Settings);
	ApplySwayToRightHand(Weapon, Settings);
}

void UPlayerCharacterAnimInstance::ApplySwayToRightHand(AWeapon* Weapon, const FWeaponAdsSettings& Settings)
{
	if (AdsSwayRotation.IsNearlyZero(KINDA_SMALL_NUMBER) && AdsSwayLocation.IsNearlyZero(KINDA_SMALL_NUMBER)) { return; }
	if (!PlayerCharacter || !IsValid(Weapon) || !IsValid(Weapon->GetWeaponMesh())) { return; }

	USkeletalMeshComponent* ArmMesh = PlayerCharacter->GetArmMesh();
	UCameraComponent* Camera = PlayerCharacter->GetCameraComponent();
	if (!IsValid(ArmMesh) || !IsValid(Camera)) { return; }

	const FName AimSocketName = Settings.AimSocketName.IsNone() ? FName(TEXT("Aim")) : Settings.AimSocketName;
	const int32 HandBoneIndex = ArmMesh->GetBoneIndex(AnimSettings.AdsHandBoneName);
	if (HandBoneIndex == INDEX_NONE || !Weapon->GetWeaponMesh()->DoesSocketExist(AimSocketName)) { return; }

	const FTransform RootTransform = ArmMesh->GetComponentTransform();
	const FTransform AimSocketTransform = Weapon->GetWeaponMesh()->GetSocketTransform(AimSocketName);
	const FTransform HandTransform = ArmMesh->GetBoneTransform(HandBoneIndex);

	// Final hand_r effector (hip socket + crouch + spring damper + arm recoil, already blended to ADS by AdsAlpha).
	const FTransform FinalHand(ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec);

	// Sight location for that final hand: the sight is rigid relative to hand_r.
	const FTransform SightInHand = AimSocketTransform.GetRelativeTransform(HandTransform);
	const FVector SightLocation = (SightInHand * FinalHand).GetLocation();

	// Pivot = sight point with camera axes, so pitch/yaw sway always reads as up/down/left/right on screen.
	const FQuat CameraRotation = Camera->GetComponentTransform().GetRelativeTransform(RootTransform).GetRotation();
	const FTransform Pivot(CameraRotation, SightLocation);

	const FTransform SpringOffset(AdsSwayRotation, AdsSwayLocation);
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
#pragma endregion

#pragma region OneHandedSprint
const AWeapon* UPlayerCharacterAnimInstance::GetWeaponToRelease() const
{
	const UInventorySystemComponent* Inventory = PlayerCharacter ? PlayerCharacter->GetInventorySystemComponent() : nullptr;
	if (!bWantSprintPose || !IsValid(Inventory) || !Inventory->IsOffHandFree()) { return nullptr; }

	// Not GetAdsWeapon: that is the last gun even while a throwable is in the hand.
	const AWeapon* Weapon = Inventory->GetHeldWeapon();
	return Weapon && !Weapon->IsTwoHandedWeapon() && Weapon->GetOneHandedSprintSettings().bEnable ? Weapon : nullptr;
}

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
	const bool bWantThrow = Settings.bEnable && Throwable && !Throwable->IsHandEmpty()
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
		Right.Rotation = FQuat::Slerp(Right.Rotation, SprintRight.Wrist.Quaternion() * Settings.RightHold.Rotation.Quaternion(), ThrowSprintAlpha);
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


void UPlayerCharacterAnimInstance::LogTransform(const FTransform& Transform, const FString& TransformName)
{
	FVector Location = Transform.GetLocation();
	FRotator Rotation = Transform.Rotator();
	FVector Scale = Transform.GetScale3D();

	//UE_LOG(LogTemp, Log, TEXT("%s: Location: X=%.2f, Y=%.2f, Z=%.2f | Rotation: Pitch=%.2f, Yaw=%.2f, Roll=%.2f | Scale: X=%.2f, Y=%.2f, Z=%.2f"),
		//*TransformName,
		//Location.X, Location.Y, Location.Z,
		//Rotation.Pitch, Rotation.Yaw, Rotation.Roll,
		//Scale.X, Scale.Y, Scale.Z);
}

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

#pragma region RightHandSocket
void UPlayerCharacterAnimInstance::UpdateRightHandSocket(float DeltaTime)
{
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

#pragma region ArmRecoil
void UPlayerCharacterAnimInstance::AddArmRecoil(FArmRecoilParams* armrecoil, float AdditionalRecoilAmountX, float AdditionalRecoilAmountY, float AdditionalRecoilAmountZ)
{
	if (armrecoil)
	{
		bIsArmRecoiling = true;
		ArmRecoil = *armrecoil;
		//UE_LOG(LogTemp, Warning, TEXT("Arm Recoil Added!!!"));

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

void UPlayerCharacterAnimInstance::ApplyArmRecoil(float DeltaTime)
{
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
		//UE_LOG(LogTemp, Warning, TEXT("Arm Recoil has been perfectly Recovered!!!"));

		TotalTargetRecoil_Rot = FRotator::ZeroRotator;
		CurrentRecoil_Rot = FRotator::ZeroRotator;

		TotalTargetRecoil_Vec = FVector::ZeroVector;
		CurrentRecoil_Vec = FVector::ZeroVector;

		bIsArmRecoiling = false;
	}
}

void UPlayerCharacterAnimInstance::UpdateArmRecoil(float DeltaTime)
{
	if (bIsArmRecoiling)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Updating Arm Recoil"));

		ApplyArmRecoil(DeltaTime);
		RecoverArmRecoil(DeltaTime);
	}
}

void UPlayerCharacterAnimInstance::ConvertRecoilValueFrame()
{
	ConvertedCurrentRecoil_Rot = (RightHandSocketSpringDamperTransform.GetRotation() * CurrentRecoil_Rot.Quaternion()).Rotator();
	ConvertedCurrentRecoil_Vec = RightHandSocketSpringDamperTransform.GetRotation().RotateVector(CurrentRecoil_Vec) + RightHandSocketSpringDamperTransform.GetTranslation();
}
#pragma endregion

#pragma region SkillWeaponRecoil
void UPlayerCharacterAnimInstance::UpdateSkillWeaponSocket(float DeltaTime)
{
	//UE_LOG(LogTemp, Error, TEXT("No SkillWeapon!!!"));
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
		//UE_LOG(LogTemp, Warning, TEXT("Arm Recoil Added!!!"));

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
void UPlayerCharacterAnimInstance::ApplySkillWeaponRecoil(float DeltaTime)
{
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
		//UE_LOG(LogTemp, Warning, TEXT("SkillWeapon Recoil has been perfectly Recovered!!!"));

		TotalTargetSkillWeaponRecoil_Rot = FRotator::ZeroRotator;
		CurrentSkillWeaponRecoil_Rot = FRotator::ZeroRotator;

		TotalTargetSkillWeaponRecoil_Vec = FVector::ZeroVector;
		CurrentSkillWeaponRecoil_Vec = FVector::ZeroVector;

		bIsSkillWeaponRecoiling = false;
	}
}
void UPlayerCharacterAnimInstance::UpdateSkillWeaponRecoil(float DeltaTime)
{
	if (bIsSkillWeaponRecoiling)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Updating Arm Recoil"));
		ApplySkillWeaponRecoil(DeltaTime);
		RecoverSkillWeaponRecoil(DeltaTime);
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

#pragma region Spring Damper
float UPlayerCharacterAnimInstance::fast_negexp(float x)
{
	return 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
}
void UPlayerCharacterAnimInstance::SpringDamper(FVector CurrPos, FVector CurrVel, FVector GoalPos, FVector GoalVel, FVector& OutPos, FVector& OutVel, FVector stiffness, FVector damping, float DeltaTime, float eps)
{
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
	//// <Old Version>

	//float x = CurrPos;
	//float v = CurrVel;
	//float dt = DeltaTime;

	//float g = GoalPos;
	//float q = GoalVel;
	//float d = halflife_to_damping(halflife);
	//float s = damping_ratio_to_stiffness(damping_ratio, d);
	//float c = g + (d * q) / (s + eps);
	//float y = d / 2.0f;

	//if (fabs(s - (d * d) / 4.0f) < eps) // Critically Damped
	//{
	//	float j0 = x - c;
	//	float j1 = v + j0 * y;

	//	float eydt = fast_negexp(y * dt);

	//	x = j0 * eydt + dt * j1 * eydt + c;
	//	v = -y * j0 * eydt - y * dt * j1 * eydt + j1 * eydt;
	//}
	//else if (s - (d * d) / 4.0f > 0.0) // Under Damped
	//{
	//	float w = FMath::Sqrt(s - (d * d) / 4.0f);
	//	float j = FMath::Sqrt(FMath::Square(v + y * (x - c)) / (w * w + eps) + FMath::Square(x - c));
	//	float p = FMath::Atan((v + (x - c) * y) / (-(x - c) * w + eps)); //TODO: Atan or Atan2 ???

	//	j = (x - c) > 0.0f ? j : -j;

	//	float eydt = fast_negexp(y * dt);

	//	x = j * eydt * FMath::Cos(w * dt + p) + c;
	//	v = -y * j * eydt * FMath::Cos(w * dt + p) - w * j * eydt * FMath::Sin(w * dt + p);
	//}
	//else if (s - (d * d) / 4.0f < 0.0) // Over Damped
	//{
	//	float y0 = (d + FMath::Sqrt(d * d - 4 * s)) / 2.0f;
	//	float y1 = (d - FMath::Sqrt(d * d - 4 * s)) / 2.0f;
	//	float j1 = (c * y0 - x * y0 - v) / (y1 - y0);
	//	float j0 = x - j1 - c;

	//	float ey0dt = fast_negexp(y0 * dt);
	//	float ey1dt = fast_negexp(y1 * dt);

	//	x = j0 * ey0dt + j1 * ey1dt + c;
	//	v = -y0 * j0 * ey0dt - y1 * j1 * ey1dt;
	//}

	//OutPos = x;
	//OutVel = v;

	//--------------------------
	// <New Version> //fast negexp 대신 exp
	// Evaluated in double. The critical branch is chosen with a tolerance RELATIVE to the stiffness:
	// in float, s - d*d/4 for damping_ratio = 1 is a rounding residue (~1e-7..1e-5), never < 1e-8, so the old code took the
	// under/over-damped branch with w ~ 0 (or y0 ~ y1) and divided by it. That blew up the amplitude terms (j, j0, j1) and
	// the result lost almost all precision, worst when |v| is large (e.g. falling at 3000 cm/s).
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
void UPlayerCharacterAnimInstance::UpdateSpringDamper(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); //Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); //Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); //Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); //Actor
	//FVector GoalVel = ActorToWorldTransform.InverseTransformVector(Velocity); //Actor

	FVector OutPos; //Actor
	FVector OutVel; //Actor

	SpringDamper(CurrPos, CurrVel, GoalPos, GoalVel, OutPos, OutVel, AnimSettings.Stiffness, AnimSettings.Damping, DeltaTime); //Local 기준 계산

	//UE_LOG(LogTemp, Warning, TEXT("GoalVel: %s"), *GoalVel.ToString());
	//UE_LOG(LogTemp, Warning, TEXT("GoalPos: %s"), *GoalPos.ToString());
	//UE_LOG(LogTemp, Warning, TEXT("CurrVel: %s"), *CurrVel.ToString());
	//UE_LOG(LogTemp, Warning, TEXT("CurrPos: %s"), *CurrPos.ToString());

	//UE_LOG(LogTemp, Warning, TEXT("Velocity: %s"), *Velocity.ToString());
	//UE_LOG(LogTemp, Warning, TEXT("Player->GetVelocity(): %s"), *SuraPlayer->GetVelocity().ToString());

	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); //World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); //World

	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	//Tilt
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale); //Test


	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	//RightHandSocketSpringDamperTransform.SetRotation(RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation()); //Test

}
void UPlayerCharacterAnimInstance::UpdateSpringDamper_Upgrade(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); //Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); //Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); //Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); //Actor
	//FVector GoalVel = ActorToWorldTransform.InverseTransformVector(Velocity); //Actor

	FVector OutPos; //Actor
	FVector OutVel; //Actor

	//SpringDamper(CurrPos, CurrVel, GoalPos, GoalVel, OutPos, OutVel, Stiffness, Damping, DeltaTime); //Local 기준 계산
	SpringDamper_f(CurrPos.X, CurrVel.X, GoalPos.X, GoalVel.X, OutPos.X, OutVel.X, AnimSettings.DampingRatio.X, AnimSettings.HalfLife.X, DeltaTime);
	SpringDamper_f(CurrPos.Y, CurrVel.Y, GoalPos.Y, GoalVel.Y, OutPos.Y, OutVel.Y, AnimSettings.DampingRatio.Y, AnimSettings.HalfLife.Y, DeltaTime);
	SpringDamper_f(CurrPos.Z, CurrVel.Z, GoalPos.Z, GoalVel.Z, OutPos.Z, OutVel.Z, AnimSettings.DampingRatio.Z, AnimSettings.HalfLife.Z, DeltaTime);

	//UE_LOG(LogTemp, Error, TEXT("OutPos Z: %f"), OutPos.Z);


	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); //World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); //World

	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	//Tilt
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale); //Test


	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	//RightHandSocketSpringDamperTransform.SetRotation(RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation()); //Test
}
void UPlayerCharacterAnimInstance::ResetSpringDamperRelative()
{
	SpringRelOffset = FVector::ZeroVector;
	SpringRelVelocity = FVector::ZeroVector;
	bSpringRelValid = false;
	SpringDamperPosBuffer.Reset();
}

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

	const FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(GoalWorld); //Actor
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

void UPlayerCharacterAnimInstance::UpdateSpringDamper_MLS(float DeltaTime)
{
	FTransform MeshToWorldTransform = PlayerCharacter->GetArmMesh()->GetComponentTransform();
	FTransform ActorToWorldTransform = PlayerCharacter->GetTransform();

	FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(CurrentComponentPos); //Actor
	FVector CurrVel = ActorToWorldTransform.InverseTransformVector(CurrentComponentVel); //Actor

	FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(CurrentRightHandSocketTransform.GetLocation())); //Actor
	FVector GoalVel = ActorToWorldTransform.InverseTransformVector(PlayerCharacter->GetVelocity()); //Actor


	FVector OutPos; //Actor
	FVector OutVel; //Actor

	//Local 기준 계산
	SpringDamper_f(CurrPos.X, CurrVel.X, GoalPos.X, GoalVel.X, OutPos.X, OutVel.X, AnimSettings.DampingRatio.X, AnimSettings.HalfLife.X, DeltaTime);
	SpringDamper_f(CurrPos.Y, CurrVel.Y, GoalPos.Y, GoalVel.Y, OutPos.Y, OutVel.Y, AnimSettings.DampingRatio.Y, AnimSettings.HalfLife.Y, DeltaTime);
	SpringDamper_f(CurrPos.Z, CurrVel.Z, GoalPos.Z, GoalVel.Z, OutPos.Z, OutVel.Z, AnimSettings.DampingRatio.Z, AnimSettings.HalfLife.Z, DeltaTime);

	//UE_LOG(LogTemp, Error, TEXT("OutPos Z: %f"), OutPos.Z);

	//SpringDamperPosBuffer.Push(OutPos.Z, false);
	SpringDamperPosBuffer.Push(OutPos.Z, true);
	float MLS_Z = SpringDamperPosBuffer.GetApproximation();
	//SpringDamperPosBuffer.Push(MLS_Z, true);


	//if (Player->GetVelocity().Z != 0)
	//{
	//	UE_LOG(LogTemp, Error, TEXT("OutPos Z: %f"), OutPos.Z);
	//	UE_LOG(LogTemp, Error, TEXT("MLS_Z: %f"), MLS_Z);
	//}

	OutPos.Z = MLS_Z;


	//UE_LOG(LogTemp, Error, TEXT("MLS_Z: %f"), MLS_Z);

	FVector ConvertedPos = (GoalPos + (OutPos - GoalPos) * AnimSettings.DamperScale);
	ConvertedPos.X = GoalPos.X;

	ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));

	CurrentComponentPos = ActorToWorldTransform.TransformPosition(OutPos); //World
	CurrentComponentVel = ActorToWorldTransform.TransformVector(OutVel); //World

	FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	//Tilt
	FQuat RotByY = FQuat(FVector::YAxisVector, (CurrentRightHandSocketTransform.GetLocation().X - ConvertedPos.X) * AnimSettings.HandTiltScale); //Test


	RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	//RightHandSocketSpringDamperTransform.SetRotation(RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
	RightHandSocketSpringDamperTransform.SetRotation(RotByY * RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation()); //Test
}
#pragma endregion

#pragma region Tilt
void UPlayerCharacterAnimInstance::UpdateRightHandTilt(float DeltaTime)
{
	//FTransform MeshToWorldTransform = Player->GetArmMesh()->GetComponentTransform();
	//FTransform ActorToWorldTransform = Player->GetTransform();

	//FVector CurrPos = ActorToWorldTransform.InverseTransformPosition(Player->GetActorLocation()); //Actor
	//FVector GoalPos = ActorToWorldTransform.InverseTransformPosition(MeshToWorldTransform.TransformPosition(RightHandSocketSpringDamperTransform.GetLocation())); //Actor


	//ConvertedPos = MeshToWorldTransform.InverseTransformPosition(ActorToWorldTransform.TransformPosition(ConvertedPos));


	//FVector DirectionVec = ConvertedPos - (CurrentRightHandSocketTransform.GetLocation() + AnimSettings.HandAimPivotOffset);
	//FQuat RotByZ = FQuat(FVector::ZAxisVector, -FMath::Atan(DirectionVec.X / DirectionVec.Y));
	//FQuat RotByX = FQuat(FVector::XAxisVector, FMath::Atan(DirectionVec.Z / FMath::Sqrt(DirectionVec.X * DirectionVec.X + DirectionVec.Y * DirectionVec.Y)));

	//RightHandSocketSpringDamperTransform.SetLocation(ConvertedPos);
	//RightHandSocketSpringDamperTransform.SetRotation(RotByX * RotByZ * CurrentRightHandSocketTransform.GetRotation());
}
#pragma endregion