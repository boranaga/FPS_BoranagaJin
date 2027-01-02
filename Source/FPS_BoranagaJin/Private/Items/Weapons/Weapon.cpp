// Fill out your copyright notice in the Description page of Project Settings.

#include "Items/Weapons/Weapon.h"

#include "Settings/FPSGameUserSettings.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Data/PlayerWeaponPrimaryDataAsset.h"
#include "Data/WeaponData.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "TimerManager.h"
#include "Items/Projectile/ProjectileShell.h"
#include "Items/Projectile/Projectile.h"
#include "ObjectPoolSubsystem.h"
#include "Items/Weapons/WeaponCamShakeBase.h"
#include "Items/Weapons/WeaponInterface.h"
#include "Items/Weapons/WeaponSuppressorAttachmentItem.h"
#include "Items/Weapons/WeaponOpticAttachmentItem.h"
#include "UI/AmmoCounterWidget.h"
#include "UI/WeaponAimUIWidget.h"
#include "PlayerUISubsystem.h"

#include "Animation/AnimInstance.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/WidgetComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/CanvasRenderTarget2D.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetMathLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Perception/AISense_Hearing.h"
#include "Characters/Enemies/EnemyCombatNoiseLibrary.h"

#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

#pragma region Construction And Initialization
AWeapon::AWeapon()
{
	PrimaryActorTick.bCanEverTick = true;

	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(GetRootComponent(), FName(TEXT("WeaponMesh")));
	WeaponMesh->SetVisibility(false);
	SetMeshVisibility(false);

	WeaponAnimInstance = WeaponMesh->GetAnimInstance();

	MuzzlePoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Muzzle"));
	MuzzlePoint->SetupAttachment(GetRootComponent(), FName(TEXT("Muzzle")));
	MuzzlePoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MuzzlePoint->SetCollisionObjectType(ECC_GameTraceChannel5); //Weapon
	MuzzlePoint->SetCollisionResponseToAllChannels(ECR_Ignore);

	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetCollisionObjectType(ECC_GameTraceChannel5); //Weapon
	WeaponMesh->SetCollisionResponseToAllChannels(ECR_Ignore);

	//---------------------------------------------------------------------------------
	LeftAmmoInCurrMag = MaxAmmoPerMag;

	static ConstructorHelpers::FObjectFinder<USoundBase> DryFireFinder(TEXT("/Game/BORANAGA/Sound/Weapon/SW_Weapon_DryFire.SW_Weapon_DryFire"));
	DryFireSound = DryFireFinder.Object;

	bIsWeapon = true;
	bIsStackable = false;
	SetItemNum(1);
}

void AWeapon::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	if (!IsValid(NewCharacter)) return;
	Character = NewCharacter;
	ItemPickUp = PickUpActor;
	if (!ItemPickUpClass && IsValid(PickUpActor)) ItemPickUpClass = PickUpActor->GetClass();
	SetItemNum(1);
	bIsStackable = false;
	bIsWeapon = true;
	CharacterAnimInstance = Character->GetArmMesh()->GetAnimInstance();
	CharacterController = Cast<APlayerController>(Character->GetController());
	if (bWasInitialized)
	{
		TotalAmmo = InitialReserveAmmo;
		LeftAmmoInCurrMag = InitialMagazineAmmo;
		RefreshAmmoUI();
		return;
	}
	bWasInitialized = true;
	LoadItemData();

	if (Character)
	{
		CharacterAnimInstance = Character->GetArmMesh()->GetAnimInstance();
		//InitializeCamera(Character);
		LoadWeaponData_Upgrade();
	}
	InitialReserveAmmo = FMath::Clamp(TotalAmmo, 0, FMath::Max(0, MaxTotalAmmo));
	InitialMagazineAmmo = FMath::Clamp(LeftAmmoInCurrMag, 0, FMath::Max(0, MaxAmmoPerMag));
	TotalAmmo = InitialReserveAmmo;
	LeftAmmoInCurrMag = InitialMagazineAmmo;
	InitializeUI();

	// Set up action bindings
	CharacterController = Cast<APlayerController>(Character->GetController());
	if (CharacterController)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(CharacterController->GetLocalPlayer()))
		{
			// Set the priority of the mapping to 1, so that it overrides the Jump action with the Fire action when using touch input
			Subsystem->AddMappingContext(FireMappingContext, 1);
		}
	}

	SetMeshVisibility(false);
	SetAimSocketRelativeTransform();

	InitProjectileShells();
	InitProjectiles(FireData_L.ProjectileClass, NumProjectile_L);
	InitProjectiles(FireData_R.ProjectileClass, NumProjectile_R);
	InitProjectiles(FireData_Skill.ProjectileClass, NumProjectile_Skill);
}

void AWeapon::InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	// Snapshot restoration runs after initialization in ItemPickUp/InventorySystem.
	AWeapon::InitItem(NewCharacter, PickUpActor);
}

void AWeapon::InitializeCamera(ACharacterPlayer* NewCharacter) //TODO: Need to integrate camera system with player system
{
	if (NewCharacter)
	{
		CamSetting_Default.CameraRelativeLocation = NewCharacter->GetCameraComponent()->GetRelativeLocation();
		CamSetting_Default.CameraRelativeRotation = NewCharacter->GetCameraComponent()->GetRelativeRotation();
		CamSetting_Default.FOV = NewCharacter->GetCameraComponent()->FieldOfView;
	}
}

void AWeapon::InitializeUI()
{
	APlayerController* PC = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!IsValid(PC) || !PC->IsLocalController()) return;
	if (AimUIWidgetClass && !IsValid(AimUIWidget))
	{
		AimUIWidget = CreateWidget<UWeaponAimUIWidget>(PC, AimUIWidgetClass);
	}
	if (AmmoCounterWidgetClass && !IsValid(AmmoCounterWidget))
	{
		AmmoCounterWidget = CreateWidget<UAmmoCounterWidget>(PC, AmmoCounterWidgetClass);
		if (AmmoCounterWidget)
		{
			AmmoCounterWidget->UpdateAmmoCount(LeftAmmoInCurrMag);
			AmmoCounterWidget->UpdateTotalAmmo(TotalAmmo);
		}
	}
	//if (TargetingSkillWidgetClass)
	//{
	//	TargetingSkillWidget = CreateWidget<UTargetingSkillWidget>(GetWorld(), TargetingSkillWidgetClass);
	//	if (TargetingSkillWidget)
	//	{
	//		TargetingSkillWidget->InitializeUI(TargetingSkillCoolDown, TargetingSkillCoolDown, ElapsedTimeAfterTargetingStarted, MaxTargetingTime);
	//		TargetingSkillWidget->SetDetectionTimeUIVisible(false);
	//	}
	//}
}

void AWeapon::LoadWeaponData()
{
	//if (WeaponDataTable.IsNull() || WeaponRowName.IsNone()) return;
	//LoadedWeaponTable = WeaponDataTable.LoadSynchronous();
	//if (!LoadedWeaponTable) return;

	//FWeaponData* WeaponData = LoadedWeaponTable->FindRow<FWeaponData>(WeaponRowName, TEXT("LoadWeaponData"));
	//if (!WeaponData) return;
	//if (!WeaponData->WeaponPDA.IsValid()) return;

	//UAssetManager& AM = UAssetManager::Get();

	//TSharedPtr<FStreamableHandle> H = AM.LoadPrimaryAsset(WeaponData->WeaponPDA, {}, FStreamableDelegate::CreateWeakLambda(this, [this, Id = WeaponData->WeaponPDA]()
	//	{
	//		auto* Obj = UAssetManager::Get().GetPrimaryAssetObject(Id);
	//		UPlayerWeaponPrimaryDataAsset* Def = Cast<UPlayerWeaponPrimaryDataAsset>(Obj);
	//		if (!Def) return;

	//		FireData_L.ProjectileClass = Def->LeftProjectileClass.LoadSynchronous();
	//		FireData_R.ProjectileClass = Def->RightProjectileClass.LoadSynchronous();
	//		FireData_Skill.ProjectileClass = Def->SkillProjectileClass.LoadSynchronous();

	//		TArray<FSoftObjectPath> Paths;
	//		auto Push = [&Paths](const FSoftObjectPath& P) {if (P.IsValid()) Paths.Add(P); };

	//		// <Effects>
	//		Push(Def->FireEffect_L.ToSoftObjectPath());
	//		Push(Def->FireEffect_R.ToSoftObjectPath());
	//		Push(Def->FireEffect_Skill.ToSoftObjectPath());
	//		Push(Def->ChargeEffect.ToSoftObjectPath());

	//		// <Sound>
	//		Push(Def->FireSound_L.ToSoftObjectPath());
	//		Push(Def->FireSound_R.ToSoftObjectPath());
	//		Push(Def->FireSound_Skill.ToSoftObjectPath());
	//		Push(Def->ChargeSound.ToSoftObjectPath());
	//		Push(Def->TargetSearchLoopSound.ToSoftObjectPath());
	//		Push(Def->TargetLockedSound.ToSoftObjectPath());

	//		if (Paths.Num() > 0)
	//		{
	//			auto& SM = UAssetManager::GetStreamableManager();
	//			TWeakObjectPtr<AWeapon> WeakThis(this);

	//			WeaponAssetsHandle = SM.RequestAsyncLoad(
	//				Paths,
	//				FStreamableDelegate::CreateWeakLambda(this, [this, WeakThis, Def]() {
	//					if (!WeakThis.IsValid()) return;

	//					FireData_L.MuzzleFireEffect = Def->FireEffect_L.Get();
	//					FireData_R.MuzzleFireEffect = Def->FireEffect_R.Get();
	//					FireData_Skill.MuzzleFireEffect = Def->FireEffect_Skill.Get();
	//					ChargeEffect = Def->ChargeEffect.Get();

	//					FireData_L.FireSound = Def->FireSound_L.Get();
	//					FireData_R.FireSound = Def->FireSound_R.Get();
	//					FireData_Skill.FireSound = Def->FireSound_Skill.Get();

	//					ChargeSound = Def->ChargeSound.Get();
	//					TargetSearchLoopSound = Def->TargetSearchLoopSound.Get();
	//					TargetLockedSound = Def->TargetLockedSound.Get();

	//					bWeaponAssetsReady = true;
	//					//UE_LOG(LogTemp, Warning, TEXT("AsyncLoad Weapon Data Complete!"));
	//					WeaponAssetsHandle.Reset();
	//					}));
	//		}
	//		else
	//		{
	//			bWeaponAssetsReady = true;
	//		}
	//	}));
	////-------------------------------------
	//if (H.IsValid()) { H->WaitUntilComplete(); }


	//// <WeaponSocket>
	//WeaponSocketName = WeaponData->WeaponSocket;

	//// <Skill>
	//bIsSkillWeapon = WeaponData->bIsSkillWeapon;
	//bAllowNormalFireForSkillWeapon = WeaponData->bAllowNormalFireForSkillWeapon;

	//// <Action>
	//LeftMouseAction = WeaponData->LeftMouseAction;
	//RightMouseAction = WeaponData->RightMouseAction;
	//SkillAction = WeaponData->SkillAction;

	//// <Effect>
	////ChargeEffect = WeaponData->ChargeEffect;
	//ChargeEffectLocation = WeaponData->ChargeEffectLocation;
	//ChargeEffectRotation = WeaponData->ChargeEffectRotation;
	//ChargeEffenctScale = WeaponData->ChargeEffenctScale;

	//// <Reload>
	//ReloadingTime = WeaponData->ReloadingTime;
	//PumpReloadingTime_Start = WeaponData->PumpReloadingTime_Start;
	//PumpReloadingTime_Loop = WeaponData->PumpReloadingTime_Loop;
	//PumpReloadingTime_End = WeaponData->PumpReloadingTime_End;
	//PumpReloadingTime_StartAndEnd = WeaponData->PumpReloadingTime_StartAndEnd;
	//PumpReloadingTime_LoopToFire = WeaponData->PumpReloadingTime_LoopToFire;
	//MaxTotalAmmo = WeaponData->MaxTotalAmmo;
	//TotalAmmo = MaxTotalAmmo;
	//MaxAmmoPerMag = WeaponData->MaxAmmoPerMag;
	//LeftAmmoInCurrentMag = MaxAmmoPerMag;
	//FireData_L.AmmoCost = WeaponData->AmmoConsumedPerShot_Left;
	//FireData_R.AmmoCost = WeaponData->AmmoConsumedPerShot_Right;
	//FireData_Skill.AmmoCost = WeaponData->AmmoCost_Skill;
	//FireData_L.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_L;
	//FireData_R.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_R;
	//FireData_Skill.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_Skill;
	//bActivePumpActionReload = WeaponData->bActivePumpActionReload;

	//// <HitScan>
	//bIsHitScan_L = WeaponData->bIsHitScan_Left;
	//bIsHitScan_R = WeaponData->bIsHitScan_Right;

	//// <SingleShot>
	//SingleShotDelay = WeaponData->SingleShotDelay;

	//// <BurstShot>
	//BurstShotDelay = WeaponData->BurstShotDelay;
	//BurstShotFireRate = WeaponData->BurstShotFireRate;
	//BurstShotCount = WeaponData->BurstShotCount;

	//// <FullAutoShot>
	//FullAutoShotFireRate = WeaponData->FullAutoShotFireRate;

	//// <ProjectileSpread>
	//DefaultSpread = WeaponData->DefaultSpread;
	//ZoomSpread = WeaponData->ZoomSpread;

	//// <MultiProjectileSpread>
	//bEnableMultiProjectile_L = WeaponData->bEnableMultiProjectile_Left;
	//bEnableMultiProjectile_R = WeaponData->bEnableMultiProjectile_Right;
	//FireData_L.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_L;
	//FireData_R.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_R;
	//FireData_L.PelletsNum = WeaponData->PelletsNum_L;
	//FireData_R.PelletsNum = WeaponData->PelletsNum_R;

	//// <Recoil>
	//ZoomRecoil = WeaponData->ZoomRecoil;

	//FireData_L.Recoil = WeaponData->DefaultRecoil_L;
	//FireData_R.Recoil = WeaponData->DefaultRecoil_R;
	//FireData_Skill.Recoil = WeaponData->DefaultRecoil_Skill;

	//// <ArmRecoil Animation>
	//FireData_L.Armrecoil = WeaponData->ArmRecoil_L;
	//FireData_R.Armrecoil = WeaponData->ArmRecoil_R;
	//FireData_Skill.Armrecoil = WeaponData->ArmRecoil_Skill;
	//ArmRecoil_Hand = WeaponData->ArmRecoil_Hand;
	//ArmRecoil_UpperArm = WeaponData->ArmRecoil_UpperArm;
	//ArmRecoil_LowerArm = WeaponData->ArmRecoil_LowerArm;

	//// <Animation>
	//RightHandSocketTransform = WeaponData->RightHandSocketTransform;
	//RightHandSocketTransform_Crouch = WeaponData->RightHandSocketTransform_Crouch;
	//RightHandSocketTransform_Targeting = WeaponData->RightHandSocketTransform_Targeting;
	//RightHandSocketTransform_Targeting_Crouch = WeaponData->RightHandSocketTransform_Targeting_Crouch;
	//SkillWeaponSocketTransform_Active = WeaponData->SkillWeaponSocketTransform_Active;
	//SkillWeaponSocketTransform_Inactive = WeaponData->SkillWeaponSocketTransform_Inactive;

	//// <Camera Shake>
	//ZoomCameraShakeClass = WeaponData->ZoomCameraShakeClass;
	//ChargingCameraShakeClass = WeaponData->ChargingCameraShakeClass;

	//FireData_L.CamShake = WeaponData->DefaultCameraShakeClass_L;
	//FireData_R.CamShake = WeaponData->DefaultCameraShakeClass_R;
	//FireData_Skill.CamShake = WeaponData->DefaultCameraShakeClass_Skill;

	//// <Targeting(Homing)>
	//MissileLaunchDelay = WeaponData->MissileLaunchDelay;
	//MaxTargetNum = WeaponData->MaxTargetNum;
	//MaxTargetDetectionRadius = WeaponData->MaxTargetDetectionRadius;
	//MaxTargetDetectionAngle = WeaponData->MaxTargetDetectionAngle;
	//MaxTargetDetectionTime = WeaponData->MaxTargetDetectionTime;
	//TimeToReachMaxTargetDetectionRange = WeaponData->TimeToReachMaxTargetDetectionRange;
	//TargetingGlobalTimeScale = WeaponData->TargetingGlobalTimeScale;
	//TargetingGlobalTimeDilationSpeed_In = WeaponData->TargetingGlobalTimeDilationSpeed_In;
	//TargetingGlobalTimeDilationSpeed_Out = WeaponData->TargetingGlobalTimeDilationSpeed_Out;
	//TargetingSkillCoolDown = WeaponData->TargetingSkillCoolDown;
	//MaxTargetingTime = WeaponData->MaxTargetingTime;

	//// <Charging>
	//bAutoFireAtMaxChargeTime = WeaponData->bAutoFireAtMaxChargeTime;
	//ChargeTimeThreshold = WeaponData->ChargeTimeThreshold;
	//MaxChargeTime = WeaponData->MaxChargeTime;
	//ChargingAdditionalDamageBase = WeaponData->ChargingAdditionalDamageBase;
	//ChargingAdditionalRecoilAmountPitchBase = WeaponData->ChargingAdditionalRecoilAmountPitchBase;
	//ChargingAdditionalRecoilAmountYawBase = WeaponData->ChargingAdditionalRecoilAmountYawBase;
	//ChargingAdditionalProjectileRadiusBase = WeaponData->ChargingAdditionalProjectileRadiusBase;
	//ChargingAdditionalPelletMaxNum = WeaponData->ChargingAdditionalPelletMaxNum;

	//// <Penetration>
	//MaxPenetrableObjectsNum_Left = WeaponData->MaxPenetrableObjectsNum_Left;
	//MaxPenetrableObjectsNum_Right = WeaponData->MaxPenetrableObjectsNum_Right;

	//// <IK>
	//RightHandOffset = WeaponData->RightHandOffset;

	//// <AutoAim>
	//bIsAirborneAutoAimActive = WeaponData->bIsAirborneAutoAimActive;
	//AutoAimRadius = WeaponData->AutoAimRadius;

}

void AWeapon::LoadWeaponData_Upgrade()
{
	if (WeaponDataTable.IsNull() || WeaponRowName.IsNone()) return;
	LoadedWeaponTable = WeaponDataTable.LoadSynchronous();
	if (!LoadedWeaponTable) return;

	FWeaponData* WeaponData = LoadedWeaponTable->FindRow<FWeaponData>(WeaponRowName, TEXT("LoadWeaponData"));
	if (!WeaponData) return;

	// Movement settings only depend on the table row.
	bSlowMovementWhileReloading = WeaponData->bSlowMovementWhileReloading;
	ReloadMovementSpeedMultiplier = WeaponData->ReloadMovementSpeedMultiplier;
	bSlowMovementWhileFiring = WeaponData->bSlowMovementWhileFiring;
	FiringMovementSpeedMultiplier = WeaponData->FiringMovementSpeedMultiplier;

	LoadWeaponAnimationData(*WeaponData);
#if WITH_EDITOR
	LoadedWeaponTable->OnDataTableChanged().RemoveAll(this);
	LoadedWeaponTable->OnDataTableChanged().AddUObject(this, &AWeapon::OnWeaponDataTableChanged);
#endif

	if (!WeaponData->WeaponPDA.IsValid()) return;

	UAssetManager& AM = UAssetManager::Get();

	TSharedPtr<FStreamableHandle> H = AM.LoadPrimaryAsset(WeaponData->WeaponPDA);
	if (H.IsValid()) { H->WaitUntilComplete(); }

	auto* Obj = UAssetManager::Get().GetPrimaryAssetObject(WeaponData->WeaponPDA);
	UPlayerWeaponPrimaryDataAsset* Def = Cast<UPlayerWeaponPrimaryDataAsset>(Obj);
	if (!Def) return;

	FireData_L.ProjectileClass = Def->LeftProjectileClass.LoadSynchronous();
	FireData_R.ProjectileClass = Def->RightProjectileClass.LoadSynchronous();
	FireData_Skill.ProjectileClass = Def->SkillProjectileClass.LoadSynchronous();

	TArray<FSoftObjectPath> Paths;
	auto Push = [&Paths](const FSoftObjectPath& P) {if (P.IsValid()) Paths.Add(P); };

	// <Effects>
	Push(Def->FireEffect_L.ToSoftObjectPath());
	Push(Def->FireEffect_R.ToSoftObjectPath());
	Push(Def->FireEffect_Skill.ToSoftObjectPath());
	Push(Def->ChargeEffect.ToSoftObjectPath());

	// <Sound>
	Push(Def->FireSound_L.ToSoftObjectPath());
	Push(Def->FireSound_R.ToSoftObjectPath());
	Push(Def->FireSound_Skill.ToSoftObjectPath());
	Push(Def->ChargeSound.ToSoftObjectPath());
	//Push(Def->TargetSearchLoopSound.ToSoftObjectPath());
	//Push(Def->TargetLockedSound.ToSoftObjectPath());

	if (Paths.Num() > 0)
	{
		auto& SM = UAssetManager::GetStreamableManager();
		TWeakObjectPtr<AWeapon> WeakThis(this);

		WeaponAssetsHandle = SM.RequestAsyncLoad(
			Paths,
			FStreamableDelegate::CreateWeakLambda(this, [this, WeakThis, Def]() {
				if (!WeakThis.IsValid()) return;

				FireData_L.MuzzleFireEffect = Def->FireEffect_L.Get();
				FireData_R.MuzzleFireEffect = Def->FireEffect_R.Get();
				FireData_Skill.MuzzleFireEffect = Def->FireEffect_Skill.Get();
				ChargeEffect = Def->ChargeEffect.Get();

				FireData_L.FireSound = Def->FireSound_L.Get();
				FireData_R.FireSound = Def->FireSound_R.Get();
				FireData_Skill.FireSound = Def->FireSound_Skill.Get();

				ChargeSound = Def->ChargeSound.Get();
				//TargetSearchLoopSound = Def->TargetSearchLoopSound.Get();
				//TargetLockedSound = Def->TargetLockedSound.Get();

				bWeaponAssetsReady = true;
				//UE_LOG(LogTemp, Warning, TEXT("AsyncLoad Weapon Data Complete!"));
				WeaponAssetsHandle.Reset();
				}));
	}
	else
	{
		bWeaponAssetsReady = true;
	}

	//-------------------------------------
	// <WeaponSocket>
	WeaponSocketName = WeaponData->WeaponSocket;
	bIsTwoHandedWeapon = WeaponData->bIsTwoHandedWeapon;

	// <Action>
	LeftMouseAction = WeaponData->LeftMouseAction;
	RightMouseAction = WeaponData->RightMouseAction;
	SkillAction = WeaponData->SkillAction;

	// <Effect>
	//ChargeEffect = WeaponData->ChargeEffect;
	ChargeEffectLocation = WeaponData->ChargeEffectLocation;
	ChargeEffectRotation = WeaponData->ChargeEffectRotation;
	ChargeEffenctScale = WeaponData->ChargeEffenctScale;

	// <Reload>
	ReloadingTime = WeaponData->ReloadingTime;
	PumpReloadingTime_Start = WeaponData->PumpReloadingTime_Start;
	PumpReloadingTime_Loop = WeaponData->PumpReloadingTime_Loop;
	PumpReloadingTime_End = WeaponData->PumpReloadingTime_End;
	PumpReloadingTime_StartAndEnd = WeaponData->PumpReloadingTime_StartAndEnd;
	PumpReloadingTime_LoopToFire = WeaponData->PumpReloadingTime_LoopToFire;
	MaxTotalAmmo = WeaponData->MaxTotalAmmo;
	TotalAmmo = MaxTotalAmmo;
	MaxAmmoPerMag = WeaponData->MaxAmmoPerMag;
	LeftAmmoInCurrMag = MaxAmmoPerMag;
	FireData_L.AmmoCost = WeaponData->AmmoConsumedPerShot_Left;
	FireData_R.AmmoCost = WeaponData->AmmoConsumedPerShot_Right;
	FireData_Skill.AmmoCost = WeaponData->AmmoCost_Skill;
	FireData_L.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_L;
	FireData_R.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_R;
	FireData_Skill.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_Skill;
	bActivePumpActionReload = WeaponData->bActivePumpActionReload;

	// <HitScan>
	bIsHitScan_L = WeaponData->bIsHitScan_Left;
	bIsHitScan_R = WeaponData->bIsHitScan_Right;

	// <SingleShot>
	SingleShotDelay = WeaponData->SingleShotDelay;

	// <BurstShot>
	BurstShotDelay = WeaponData->BurstShotDelay;
	BurstShotFireRate = WeaponData->BurstShotFireRate;
	BurstShotCount = WeaponData->BurstShotCount;

	// <FullAutoShot>
	FullAutoShotFireRate = WeaponData->FullAutoShotFireRate;

	// <ProjectileSpread>
	DefaultSpread = WeaponData->DefaultSpread;
	ZoomSpread = WeaponData->ZoomSpread;

	// <MultiProjectileSpread>
	bEnableMultiProjectile_L = WeaponData->bEnableMultiProjectile_Left;
	bEnableMultiProjectile_R = WeaponData->bEnableMultiProjectile_Right;
	FireData_L.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_L;
	FireData_R.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_R;
	FireData_L.PelletsNum = WeaponData->PelletsNum_L;
	FireData_R.PelletsNum = WeaponData->PelletsNum_R;

	// <Recoil>
	ZoomRecoil = WeaponData->ZoomRecoil;

	FireData_L.Recoil = WeaponData->DefaultRecoil_L;
	FireData_R.Recoil = WeaponData->DefaultRecoil_R;
	FireData_Skill.Recoil = WeaponData->DefaultRecoil_Skill;

	// <Camera Shake>
	ZoomCameraShakeClass = WeaponData->ZoomCameraShakeClass;
	ChargingCameraShakeClass = WeaponData->ChargingCameraShakeClass;

	FireData_L.CamShake = WeaponData->DefaultCameraShakeClass_L;
	FireData_R.CamShake = WeaponData->DefaultCameraShakeClass_R;
	FireData_Skill.CamShake = WeaponData->DefaultCameraShakeClass_Skill;

	//// <Targeting(Homing)>
	//MissileLaunchDelay = WeaponData->MissileLaunchDelay;
	//MaxTargetNum = WeaponData->MaxTargetNum;
	//MaxTargetDetectionRadius = WeaponData->MaxTargetDetectionRadius;
	//MaxTargetDetectionAngle = WeaponData->MaxTargetDetectionAngle;
	//MaxTargetDetectionTime = WeaponData->MaxTargetDetectionTime;
	//TimeToReachMaxTargetDetectionRange = WeaponData->TimeToReachMaxTargetDetectionRange;
	//TargetingGlobalTimeScale = WeaponData->TargetingGlobalTimeScale;
	//TargetingGlobalTimeDilationSpeed_In = WeaponData->TargetingGlobalTimeDilationSpeed_In;
	//TargetingGlobalTimeDilationSpeed_Out = WeaponData->TargetingGlobalTimeDilationSpeed_Out;
	//TargetingSkillCoolDown = WeaponData->TargetingSkillCoolDown;
	//MaxTargetingTime = WeaponData->MaxTargetingTime;

	// <Charging>
	bAutoFireAtMaxChargeTime = WeaponData->bAutoFireAtMaxChargeTime;
	ChargeTimeThreshold = WeaponData->ChargeTimeThreshold;
	MaxChargeTime = WeaponData->MaxChargeTime;
	ChargingAdditionalDamageBase = WeaponData->ChargingAdditionalDamageBase;
	ChargingAdditionalRecoilAmountPitchBase = WeaponData->ChargingAdditionalRecoilAmountPitchBase;
	ChargingAdditionalRecoilAmountYawBase = WeaponData->ChargingAdditionalRecoilAmountYawBase;
	ChargingAdditionalProjectileRadiusBase = WeaponData->ChargingAdditionalProjectileRadiusBase;
	ChargingAdditionalPelletMaxNum = WeaponData->ChargingAdditionalPelletMaxNum;

	// <Penetration>
	MaxPenetrableObjectsNum_Left = WeaponData->MaxPenetrableObjectsNum_Left;
	MaxPenetrableObjectsNum_Right = WeaponData->MaxPenetrableObjectsNum_Right;

	// <IK>
	RightHandOffset = WeaponData->RightHandOffset;

	// <AutoAim>
	bIsAirborneAutoAimActive = WeaponData->bIsAirborneAutoAimActive;
	AutoAimRadius = WeaponData->AutoAimRadius;

	ConfigureWeaponHandedness();
}

void AWeapon::LoadWeaponAnimationData(const FWeaponData& Data)
{
	// <Arm recoil>
	FireData_L.Armrecoil = Data.ArmRecoil_L;
	FireData_R.Armrecoil = Data.ArmRecoil_R;
	FireData_Skill.Armrecoil = Data.ArmRecoil_Skill;
	ArmRecoil_Hand = Data.ArmRecoil_Hand;
	ArmRecoil_UpperArm = Data.ArmRecoil_UpperArm;
	ArmRecoil_LowerArm = Data.ArmRecoil_LowerArm;

	// <Hand sockets>
	RightHandSocketTransform = Data.RightHandSocketTransform;
	RightHandSocketTransform_Crouch = Data.RightHandSocketTransform_Crouch;
	SkillWeaponSocketTransform_Active = Data.SkillWeaponSocketTransform_Active;
	SkillWeaponSocketTransform_Inactive = Data.SkillWeaponSocketTransform_Inactive;

	// <Procedural motion>
	AdsSettings = Data.AdsSettings;
	SprintSettings = Data.SprintSettings;
	OneHandedSprintSettings = Data.OneHandedSprintSettings;
	WalkMotion = Data.WalkMotion;
	CrouchMotion = Data.CrouchMotion;
}

#if WITH_EDITOR
void AWeapon::OnWeaponDataTableChanged()
{
	const FWeaponData* WeaponData = LoadedWeaponTable ? LoadedWeaponTable->FindRow<FWeaponData>(WeaponRowName, TEXT("OnWeaponDataTableChanged"), false) : nullptr;
	if (!WeaponData) return;

	LoadWeaponAnimationData(*WeaponData);
}
#endif

void AWeapon::LoadWeaponDataPost()
{
	if (WeaponDataTable.IsNull() || WeaponRowName.IsNone()) return;
	LoadedWeaponTable = WeaponDataTable.LoadSynchronous();
	if (!LoadedWeaponTable) return;

	FWeaponData* WeaponData = LoadedWeaponTable->FindRow<FWeaponData>(WeaponRowName, TEXT("LoadWeaponData"));
	if (!WeaponData) return;

	// Movement settings only depend on the table row.
	bSlowMovementWhileReloading = WeaponData->bSlowMovementWhileReloading;
	ReloadMovementSpeedMultiplier = WeaponData->ReloadMovementSpeedMultiplier;
	bSlowMovementWhileFiring = WeaponData->bSlowMovementWhileFiring;
	FiringMovementSpeedMultiplier = WeaponData->FiringMovementSpeedMultiplier;

	if (!WeaponData->WeaponPDA.IsValid()) return;

	UAssetManager& AM = UAssetManager::Get();

	TSharedPtr<FStreamableHandle> H = AM.LoadPrimaryAsset(WeaponData->WeaponPDA);
	if (H.IsValid()) { H->WaitUntilComplete(); }

	auto* Obj = UAssetManager::Get().GetPrimaryAssetObject(WeaponData->WeaponPDA);
	UPlayerWeaponPrimaryDataAsset* Def = Cast<UPlayerWeaponPrimaryDataAsset>(Obj);
	if (!Def) return;

	FireData_L.ProjectileClass = Def->LeftProjectileClass.LoadSynchronous();
	FireData_R.ProjectileClass = Def->RightProjectileClass.LoadSynchronous();
	FireData_Skill.ProjectileClass = Def->SkillProjectileClass.LoadSynchronous();

	TArray<FSoftObjectPath> Paths;
	auto Push = [&Paths](const FSoftObjectPath& P) {if (P.IsValid()) Paths.Add(P); };

	// <Effects>
	Push(Def->FireEffect_L.ToSoftObjectPath());
	Push(Def->FireEffect_R.ToSoftObjectPath());
	Push(Def->FireEffect_Skill.ToSoftObjectPath());
	Push(Def->ChargeEffect.ToSoftObjectPath());

	// <Sound>
	Push(Def->FireSound_L.ToSoftObjectPath());
	Push(Def->FireSound_R.ToSoftObjectPath());
	Push(Def->FireSound_Skill.ToSoftObjectPath());
	Push(Def->ChargeSound.ToSoftObjectPath());
	//Push(Def->TargetSearchLoopSound.ToSoftObjectPath());
	//Push(Def->TargetLockedSound.ToSoftObjectPath());

	if (Paths.Num() > 0)
	{
		auto& SM = UAssetManager::GetStreamableManager();
		TWeakObjectPtr<AWeapon> WeakThis(this);

		WeaponAssetsHandle = SM.RequestAsyncLoad(
			Paths,
			FStreamableDelegate::CreateWeakLambda(this, [this, WeakThis, Def]() {
				if (!WeakThis.IsValid()) return;

				FireData_L.MuzzleFireEffect = Def->FireEffect_L.Get();
				FireData_R.MuzzleFireEffect = Def->FireEffect_R.Get();
				FireData_Skill.MuzzleFireEffect = Def->FireEffect_Skill.Get();
				ChargeEffect = Def->ChargeEffect.Get();

				FireData_L.FireSound = Def->FireSound_L.Get();
				FireData_R.FireSound = Def->FireSound_R.Get();
				FireData_Skill.FireSound = Def->FireSound_Skill.Get();

				ChargeSound = Def->ChargeSound.Get();
				//TargetSearchLoopSound = Def->TargetSearchLoopSound.Get();
				//TargetLockedSound = Def->TargetLockedSound.Get();

				bWeaponAssetsReady = true;
				//UE_LOG(LogTemp, Warning, TEXT("AsyncLoad Weapon Data Complete!"));
				WeaponAssetsHandle.Reset();
				}));
	}
	else
	{
		bWeaponAssetsReady = true;
	}

	//-------------------------------------
	// <WeaponSocket>
	WeaponSocketName = WeaponData->WeaponSocket;
	bIsTwoHandedWeapon = WeaponData->bIsTwoHandedWeapon;

	// <Action>
	LeftMouseAction = WeaponData->LeftMouseAction;
	RightMouseAction = WeaponData->RightMouseAction;
	SkillAction = WeaponData->SkillAction;

	// <Effect>
	//ChargeEffect = WeaponData->ChargeEffect;
	ChargeEffectLocation = WeaponData->ChargeEffectLocation;
	ChargeEffectRotation = WeaponData->ChargeEffectRotation;
	ChargeEffenctScale = WeaponData->ChargeEffenctScale;

	// <Reload>
	ReloadingTime = WeaponData->ReloadingTime;
	PumpReloadingTime_Start = WeaponData->PumpReloadingTime_Start;
	PumpReloadingTime_Loop = WeaponData->PumpReloadingTime_Loop;
	PumpReloadingTime_End = WeaponData->PumpReloadingTime_End;
	PumpReloadingTime_StartAndEnd = WeaponData->PumpReloadingTime_StartAndEnd;
	PumpReloadingTime_LoopToFire = WeaponData->PumpReloadingTime_LoopToFire;
	MaxTotalAmmo = WeaponData->MaxTotalAmmo;

	MaxAmmoPerMag = WeaponData->MaxAmmoPerMag;

	FireData_L.AmmoCost = WeaponData->AmmoConsumedPerShot_Left;
	FireData_R.AmmoCost = WeaponData->AmmoConsumedPerShot_Right;
	FireData_Skill.AmmoCost = WeaponData->AmmoCost_Skill;
	FireData_L.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_L;
	FireData_R.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_R;
	FireData_Skill.bAllowFireWithInsufficientAmmo = WeaponData->bAllowFireWithInsufficientAmmo_Skill;
	bActivePumpActionReload = WeaponData->bActivePumpActionReload;

	// <HitScan>
	bIsHitScan_L = WeaponData->bIsHitScan_Left;
	bIsHitScan_R = WeaponData->bIsHitScan_Right;

	// <SingleShot>
	SingleShotDelay = WeaponData->SingleShotDelay;

	// <BurstShot>
	BurstShotDelay = WeaponData->BurstShotDelay;
	BurstShotFireRate = WeaponData->BurstShotFireRate;
	BurstShotCount = WeaponData->BurstShotCount;

	// <FullAutoShot>
	FullAutoShotFireRate = WeaponData->FullAutoShotFireRate;

	// <ProjectileSpread>
	DefaultSpread = WeaponData->DefaultSpread;
	ZoomSpread = WeaponData->ZoomSpread;

	// <MultiProjectileSpread>
	bEnableMultiProjectile_L = WeaponData->bEnableMultiProjectile_Left;
	bEnableMultiProjectile_R = WeaponData->bEnableMultiProjectile_Right;
	FireData_L.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_L;
	FireData_R.MaxAngleOfMultiProjectileSpread = WeaponData->MaxAngleOfMultiProjectileSpread_R;
	FireData_L.PelletsNum = WeaponData->PelletsNum_L;
	FireData_R.PelletsNum = WeaponData->PelletsNum_R;

	// <Recoil>
	ZoomRecoil = WeaponData->ZoomRecoil;

	FireData_L.Recoil = WeaponData->DefaultRecoil_L;
	FireData_R.Recoil = WeaponData->DefaultRecoil_R;
	FireData_Skill.Recoil = WeaponData->DefaultRecoil_Skill;

	// <ArmRecoil Animation>
	FireData_L.Armrecoil = WeaponData->ArmRecoil_L;
	FireData_R.Armrecoil = WeaponData->ArmRecoil_R;
	FireData_Skill.Armrecoil = WeaponData->ArmRecoil_Skill;
	ArmRecoil_Hand = WeaponData->ArmRecoil_Hand;
	ArmRecoil_UpperArm = WeaponData->ArmRecoil_UpperArm;
	ArmRecoil_LowerArm = WeaponData->ArmRecoil_LowerArm;

	// <Animation>
	RightHandSocketTransform = WeaponData->RightHandSocketTransform;
	RightHandSocketTransform_Crouch = WeaponData->RightHandSocketTransform_Crouch;
	SkillWeaponSocketTransform_Active = WeaponData->SkillWeaponSocketTransform_Active;
	SkillWeaponSocketTransform_Inactive = WeaponData->SkillWeaponSocketTransform_Inactive;

	// <Camera Shake>
	ZoomCameraShakeClass = WeaponData->ZoomCameraShakeClass;
	ChargingCameraShakeClass = WeaponData->ChargingCameraShakeClass;

	FireData_L.CamShake = WeaponData->DefaultCameraShakeClass_L;
	FireData_R.CamShake = WeaponData->DefaultCameraShakeClass_R;
	FireData_Skill.CamShake = WeaponData->DefaultCameraShakeClass_Skill;

	// <Charging>
	bAutoFireAtMaxChargeTime = WeaponData->bAutoFireAtMaxChargeTime;
	ChargeTimeThreshold = WeaponData->ChargeTimeThreshold;
	MaxChargeTime = WeaponData->MaxChargeTime;
	ChargingAdditionalDamageBase = WeaponData->ChargingAdditionalDamageBase;
	ChargingAdditionalRecoilAmountPitchBase = WeaponData->ChargingAdditionalRecoilAmountPitchBase;
	ChargingAdditionalRecoilAmountYawBase = WeaponData->ChargingAdditionalRecoilAmountYawBase;
	ChargingAdditionalProjectileRadiusBase = WeaponData->ChargingAdditionalProjectileRadiusBase;
	ChargingAdditionalPelletMaxNum = WeaponData->ChargingAdditionalPelletMaxNum;

	// <Penetration>
	MaxPenetrableObjectsNum_Left = WeaponData->MaxPenetrableObjectsNum_Left;
	MaxPenetrableObjectsNum_Right = WeaponData->MaxPenetrableObjectsNum_Right;

	// <IK>
	RightHandOffset = WeaponData->RightHandOffset;

	// <AutoAim>
	bIsAirborneAutoAimActive = WeaponData->bIsAirborneAutoAimActive;
	AutoAimRadius = WeaponData->AutoAimRadius;

	ConfigureWeaponHandedness();
}

void AWeapon::SetMeshVisibility(bool bflag)
{
	TInlineComponentArray<USceneComponent*> MeshComponents;
	GetComponents<USceneComponent>(MeshComponents);
	for (USceneComponent* MeshComp : MeshComponents)
	{
		if (MeshComp)
		{
			MeshComp->SetVisibility(bflag, true);
		}
	}
	RefreshAttachmentPresentation();
}

#pragma endregion

#pragma region Lifecycle
void AWeapon::BeginPlay()
{
	Super::BeginPlay();

	WeaponAnimInstance = WeaponMesh->GetAnimInstance();
	ConfigureWeaponHandedness();

	//CurrentState = UnequippedState;
	CurrentState = EWeaponStateType::WeaponStateType_Unequipped;
	SetActorTickEnabled(ShouldTickWhileStored());

	if (MuzzlePoint)
	{
		FAttachmentTransformRules AttachmentRules(EAttachmentRule::KeepRelative, true);
		MuzzlePoint->AttachToComponent(GetRootComponent(), AttachmentRules);
	}
}

void AWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UpdateState(DeltaTime);

	UpdateRecoil(DeltaTime);
	UpdateSpread(DeltaTime);
	//UpdateGlobalTimeDiation(DeltaTime); //TODO: If the player tries to switch weapons, reset the global time dilation to its default value
	//UpdateTargetingSkillUI(); //TODO: Should Update UI When even TargetingSkillTimer is not activated

	// UpdateOverheat(DeltaTime); //TODO: Deactivate
}

void AWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (EndPlayReason == EEndPlayReason::Destroyed) ReleaseAttachments();
	ReleaseAdsCameraZoom();
	Super::EndPlay(EndPlayReason);
}

#pragma endregion

#pragma region Attachment
bool AWeapon::AttachItemToPlayer(ACharacterPlayer* TargetCharacter)
{
	Character = TargetCharacter;
	if (Character == nullptr) { return false; }

	// Every newly equipped firearm defaults to two-hand grip.
	ConfigureWeaponHandedness();
	SetGripMode(EWeaponGripMode::TwoHanded);

	FAttachmentTransformRules AttachmentRules(EAttachmentRule::SnapToTarget, true);

	if (WeaponSocketName.IsNone())
	{
		AttachToComponent(Character->GetArmMesh(), AttachmentRules, FName(TEXT("Gun")));
	}
	else
	{
		AttachToComponent(Character->GetArmMesh(), AttachmentRules, WeaponSocketName);
	}

	WeaponMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	TArray<USceneComponent*> AttachedChildren;
	WeaponMesh->GetChildrenComponents(true, AttachedChildren);
	for (auto Child : AttachedChildren)
	{
		if (UPrimitiveComponent* PrimitiveChild = Cast<UPrimitiveComponent>(Child))
		{
			PrimitiveChild->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		}
	}


	//---------------------------------------------
	//RightHandToAimSocketOffset = this->GetSocketLocation(FName(TEXT("Aim"))) - Character->GetMesh()->GetSocketLocation(FName("Gun"));
	RightHandToAimSocketOffset = WeaponMesh->GetSocketLocation(FName(TEXT("Aim"))) - Character->GetArmMesh()->GetBoneLocation(FName(TEXT("hand_r")));
	if (Character->GetInventorySystemComponent() && Character->GetInventorySystemComponent()->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	{
		Character->GetInventorySystemComponent()->SetRightHandToAimSocketOffset(RightHandToAimSocketOffset);
	}

	// Set AimSocketTransform
	SetAimSocketTransform();

	// Set Up Widget UI Class
	ActivateAimUIWidget(true);
	ActivateAmmoCounterWidget(true);
	//ActivateTargetingSkillWidget(true);

	SetMeshVisibility(true);
	return true;
}

void AWeapon::DetachWeaponFromPlayer()
{
	if (Character == nullptr)
	{
		return;
	}
	else
	{
		//disable first person rendering
		WeaponMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
		TArray<USceneComponent*> AttachedChildren;
		WeaponMesh->GetChildrenComponents(true, AttachedChildren);
		for (auto Child : AttachedChildren)
		{
			if (UPrimitiveComponent* PrimitiveChild = Cast<UPrimitiveComponent>(Child))
			{
				PrimitiveChild->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
			}
		}

		//ActivateCrosshairWidget(false);
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		//WeaponMesh->SetVisibility(false);
		SetMeshVisibility(false);
	}
}

#pragma endregion

#pragma region Grip Mode
void AWeapon::ConfigureWeaponHandedness()
{
	// DT's legacy boolean is retained, but the explicit firearm kind is authoritative.
	// No existing rifle/shotgun/launcher Blueprint can become one-handed by mistake.
	switch (WeaponName)
	{
	case EWeaponName::WeaponName_Pistol:
	case EWeaponName::WeaponName_FlareGun:
		bIsTwoHandedWeapon = false;
		break;
	default:
		bIsTwoHandedWeapon = true;
		break;
	}

	if (bIsTwoHandedWeapon && CurrentGripMode != EWeaponGripMode::TwoHanded)
	{
		SetGripMode(EWeaponGripMode::TwoHanded);
	}
}

bool AWeapon::SetGripMode(EWeaponGripMode NewGripMode)
{
	if (NewGripMode == EWeaponGripMode::OneHanded && bIsTwoHandedWeapon)
	{
		return false;
	}

	if (CurrentGripMode == NewGripMode)
	{
		return true;
	}

	CurrentGripMode = NewGripMode;
	RefreshGripAttachment();
	OnWeaponGripModeChanged.Broadcast(CurrentGripMode);
	BP_OnGripModeChanged(CurrentGripMode);
	return true;
}

void AWeapon::RefreshGripAttachment()
{
	if (!IsValid(Character) || !IsValid(WeaponMesh) || !IsValid(Character->GetArmMesh()))
	{
		return;
	}

	// Never reattach an inventory/unequipped weapon just because grip data changed.
	if (!GetRootComponent() || GetRootComponent()->GetAttachParent() != Character->GetArmMesh())
	{
		return;
	}

	const FName TargetSocket = (CurrentGripMode == EWeaponGripMode::OneHanded)
		? OneHandedWeaponSocketName
		: (WeaponSocketName.IsNone() ? FName(TEXT("Gun")) : WeaponSocketName);

	AttachToComponent(Character->GetArmMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, TargetSocket);

	// Preserve the existing aiming/IK offset contract with InventorySystemComponent.
	RightHandToAimSocketOffset = WeaponMesh->GetSocketLocation(FName(TEXT("Aim")))
		- Character->GetArmMesh()->GetBoneLocation(FName(TEXT("hand_r")));

	if (UInventorySystemComponent* Inventory = Character->GetInventorySystemComponent())
	{
		Inventory->SetRightHandToAimSocketOffset(RightHandToAimSocketOffset);
	}
	SetAimSocketTransform();
}

bool AWeapon::IsOneHandedGripActive() const
{
	return !bIsTwoHandedWeapon && CurrentGripMode == EWeaponGripMode::OneHanded;
}

float AWeapon::GetGripSpreadAngle(float BaseAngle) const
{
	if (!IsOneHandedGripActive())
	{
		return BaseAngle;
	}
	return BaseAngle * FMath::Max(1.0f, OneHandedSpreadMultiplier)
		+ FMath::Max(0.0f, OneHandedBaseSpreadAngle);
}

void AWeapon::ApplyGripAdjustedFireCameraShake(TSubclassOf<UWeaponCamShakeBase> CamShakeClass)
{
	const float Scale = IsOneHandedGripActive()
		? FMath::Max(1.0f, OneHandedCameraShakeMultiplier)
		: 1.0f;
	ApplyCameraShake(CamShakeClass, Scale);
}
#pragma endregion

#pragma region Firing
void AWeapon::FireSingleProjectile(FWeaponFireParams* FireData, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius, bool bIsHoming, AActor* HomingTarget)
{
	if (IsGameplayItemInputBlocked()) return;
	//UE_LOG(LogTemp, Warning, TEXT("FireSingleProjectile_Pool"));

	if (CurrentState == EWeaponStateType::WeaponStateType_Unequipped) return;
	if (!FireData || !FireData->ProjectileClass || FireData->AmmoCost < 0 || !IsValid(WeaponMesh) || !IsValid(MuzzlePoint)) return;
	if (bIsHoming && (!IsValid(HomingTarget) || !HomingTarget->GetRootComponent())) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (FireData->AmmoCost > 0)
	{
		if (FireData->bAllowFireWithInsufficientAmmo)
		{
			if (LeftAmmoInCurrMag <= 0)
			{
				return;
			}
		}
		else
		{
			if (!HasAmmoInCurrentMag(FireData->AmmoCost))
			{
				return;
			}
		}
	}

	FVector ProjectileStartLocation = Cam->GetComponentLocation();
	FVector ProjectileDirection = Cam->GetForwardVector();

	if (bIsZoomIn)
	{
		if (ZoomSpread.bEnableProjectileSpread)
		{
			ProjectileDirection = GetRandomSpreadVector(ProjectileDirection);
		}
		if (ZoomSpread.bEnableProjectileSpread || ZoomSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&ZoomSpread);
		}
	}
	else
	{
		if (DefaultSpread.bEnableProjectileSpread)
		{
			ProjectileDirection = GetRandomSpreadVector(ProjectileDirection);
		}
		if (DefaultSpread.bEnableProjectileSpread || DefaultSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&DefaultSpread);
		}
	}

	if (FireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = ProjectileStartLocation;
		FVector MuzzleLocation;
		if (WeaponMesh->DoesSocketExist(FName(TEXT("Muzzle"))))
		{
			MuzzleLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));
		}
		else
		{
			MuzzleLocation = MuzzlePoint->GetComponentLocation();
		}

		const FRotator SpawnRotation = ProjectileDirection.Rotation();

		AProjectile* Projectile = GetProjectileFromPool(FireData->ProjectileClass, MuzzleLocation, ProjectileDirection.Rotation());
		if (!IsValid(Projectile)) return;
		ConsumeAmmo(FireData->AmmoCost, FireData->bAllowFireWithInsufficientAmmo);
		Projectile->InitProjectile(Character, this, AdditionalDamage, AdditionalProjectileRadius, NumPenetrable);
		SetUpAimUIDelegateBinding(Projectile);
		if (bIsHoming)
		{
			Projectile->SetHomingTarget(bIsHoming, HomingTarget);
			Projectile->LaunchProjectile(MuzzleLocation, MuzzlePoint->GetComponentRotation());
		}
		else
		{
			Projectile->InitProjectileMovement(ProjectileStartLocation, ProjectileDirection, MuzzleLocation);
		}

		if (bWeaponAssetsReady)
		{
			//TODO: SpawnRotation 정상화
			SpawnMuzzleFireEffect(FireData->MuzzleFireEffect, MuzzleLocation, SpawnRotation);
		}
	}

	ReportFiringSoundToAI();
	if (FireData->FireSound)
	{
		PlayFireSound(FireData->FireSound);
	}

	StartFireAnimation(AM_Fire_Character, AM_Fire_Weapon);

	// <Overheat> //TODO: Delete
	if (bIsOverheatMode)
	{
		AddOverheatValue();
	}

	// <Recoil & CamShake>
	if (bIsZoomIn)
	{
		AddRecoilValue(&ZoomRecoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(ZoomCameraShakeClass);
	}
	else
	{
		AddRecoilValue(&FireData->Recoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(FireData->CamShake);
	}

	// <ArmRecoil Animation>
	AddArmRecoil(&FireData->Armrecoil);
}

void AWeapon::FireMultiProjectile(FWeaponFireParams* FireData, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius, int32 AdditionalPellet, bool bIsHoming, AActor* HomingTarget)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Unequipped) return;
	if (!FireData || !FireData->ProjectileClass || FireData->AmmoCost < 0 || !IsValid(WeaponMesh) || !IsValid(MuzzlePoint)) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (FireData->AmmoCost > 0)
	{
		if (FireData->bAllowFireWithInsufficientAmmo)
		{
			if (LeftAmmoInCurrMag <= 0)
			{
				return;
			}
		}
		else
		{
			if (!HasAmmoInCurrentMag(FireData->AmmoCost))
			{
				return;
			}
		}
	}

	FVector ProjectileStartLocation = Cam->GetComponentLocation();
	FVector ProjectileDirection = Cam->GetForwardVector();

	//TODO: ProjectileDirection Spread
	if (bIsZoomIn)
	{
		if (ZoomSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&ZoomSpread);
		}
	}
	else
	{
		if (DefaultSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&DefaultSpread);
		}
	}

	if (FireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = ProjectileStartLocation;
		const FVector MuzzleLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));

		bool bShotCommitted = false;
		for (int pellet = 0; pellet < (FireData->PelletsNum + AdditionalPellet); pellet++)
		{
			const FVector RandomVec = UKismetMathLibrary::RandomUnitVectorInConeInDegrees(ProjectileDirection.GetSafeNormal(), GetGripSpreadAngle(FireData->MaxAngleOfMultiProjectileSpread));

			AProjectile* Projectile = GetProjectileFromPool(FireData->ProjectileClass, MuzzleLocation, RandomVec.Rotation());
			if (!IsValid(Projectile)) continue;
			if (!bShotCommitted)
			{
				ConsumeAmmo(FireData->AmmoCost, FireData->bAllowFireWithInsufficientAmmo);
				bShotCommitted = true;
			}
			Projectile->InitProjectile(Character, this, AdditionalDamage, AdditionalProjectileRadius, NumPenetrable);
			SetUpAimUIDelegateBinding(Projectile);

			Projectile->InitProjectileMovement(ProjectileStartLocation, RandomVec, MuzzleLocation);
		}

		if (!bShotCommitted) return;
		if (bWeaponAssetsReady)
		{
			//TODO: 방향 정상화
			if (FireData->MuzzleFireEffect)
			{
				SpawnMuzzleFireEffect(FireData->MuzzleFireEffect, SpawnLocation, ProjectileDirection.Rotation());
			}
		}
	}

	// <Sound>
	ReportFiringSoundToAI();
	if (bWeaponAssetsReady)
	{
		if (FireData != nullptr && FireData->FireSound != nullptr)
		{
			PlayFireSound(FireData->FireSound);
		}
	}

	if (AM_Fire_Character && AM_Fire_Weapon)
	{
		StartFireAnimation(AM_Fire_Character, AM_Fire_Weapon);
	}

	// <Overheat> //TODO: Delete
	if (bIsOverheatMode)
	{
		AddOverheatValue();
	}

	// <Recoil & CamShake>
	if (bIsZoomIn)
	{
		AddRecoilValue(&ZoomRecoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(ZoomCameraShakeClass);
	}
	else
	{
		AddRecoilValue(&FireData->Recoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(FireData->CamShake);
	}

	// <ArmRecoil Animation>
	AddArmRecoil(&FireData->Armrecoil);
}

#pragma endregion

#pragma region Save And Load
void AWeapon::OnItemStateRestored()
{
	Super::OnItemStateRestored();
	SetItemNum(1);
	bIsStackable = false;
	bIsWeapon = true;
	TotalAmmo = FMath::Clamp(TotalAmmo, 0, FMath::Max(0, MaxTotalAmmo));
	LeftAmmoInCurrMag = FMath::Clamp(LeftAmmoInCurrMag, 0, FMath::Max(0, MaxAmmoPerMag));
	RefreshAmmoUI();
}

void AWeapon::RefreshAmmoUI()
{
	if (IsValid(AmmoCounterWidget))
	{
		AmmoCounterWidget->UpdateAmmoCount(LeftAmmoInCurrMag);
		AmmoCounterWidget->UpdateTotalAmmo(TotalAmmo);
	}
}

void AWeapon::OnActivateFromPool()
{
	Super::OnActivateFromPool();
	// 풀은 꺼낸 액터의 Tick을 켠다. 손에 들기 전에는 필요하지 않다.
	SetActorTickEnabled(ShouldTickWhileStored());
}

void AWeapon::OnDeactivateToPool()
{
	ReleaseAttachments();
	if (UWorld* World = GetWorld())
	{
		auto& Timers = World->GetTimerManager();
		for (FTimerHandle* Handle : { &SwitchingTimer, &ReloadingTimer, &SingleShotTimer, &BurstShotTimer,
			&FullAutoShotTimer, &ChargingTimer, &RecoilRecoverTimer, &CamSettingTimer })
			Timers.ClearTimer(*Handle);
	}
	ResetInputActionBinding();
	ActivateAimUIWidget(false);
	ActivateAmmoCounterWidget(false);
	DestroyChargeEffect();
	StopWeaponSound();
	DetachWeaponFromPlayer();
	SetMeshVisibility(false);
	CurrentState = EWeaponStateType::WeaponStateType_Unequipped;
	BufferedFireRequest.Reset();
	bFireInputDuringReload = false;
	BurstShotFired = 0;
	ElapsedChargeTime = 0.f;
	if (bIsZoomIn) ZoomOut();
	ReleaseAdsCameraZoom();
	bIsZoomIn = false;
	bAimInputHeld = false;
	bIsUsingPlayerCamFov = false;
	ResetRecoilAndSpread();
	CharacterAnimInstance = nullptr;
	CharacterController = nullptr;
	Character = nullptr;
	ItemPickUp = nullptr;
	Super::OnDeactivateToPool();
}

#pragma endregion

#pragma region State
void AWeapon::SetState(EWeaponStateType NewState)
{
	if (IsGameplayItemInputBlocked() &&
		(NewState == EWeaponStateType::WeaponStateType_Firing ||
			NewState == EWeaponStateType::WeaponStateType_FullAutoFiring ||
			NewState == EWeaponStateType::WeaponStateType_Charging ||
			NewState == EWeaponStateType::WeaponStateType_Reloading ||
			NewState == EWeaponStateType::WeaponStateType_PumpActionReloading ||
			NewState == EWeaponStateType::WeaponStateType_Targeting)) return;
	if (CurrentState == NewState) { return; }
	ExitState(CurrentState);
	CurrentState = NewState;
	EnterState(CurrentState);
}

void AWeapon::EnterState(EWeaponStateType NewState)
{
	switch (NewState)
	{
	case EWeaponStateType::WeaponStateType_None:
		break;
	case EWeaponStateType::WeaponStateType_Idle:
		AutoReload();
		if (ShouldHoldToAim() && bAimInputHeld && !bIsZoomIn && CurrentState == EWeaponStateType::WeaponStateType_Idle && CanAim())
		{
			ZoomIn();
		}
		break;
	case EWeaponStateType::WeaponStateType_Firing:
		break;
	case EWeaponStateType::WeaponStateType_FullAutoFiring:
		break;
	case EWeaponStateType::WeaponStateType_Reloading:
		StartReload();
		break;
	case EWeaponStateType::WeaponStateType_PumpActionReloading:
		StartPumpActionReload();
		break;
	case EWeaponStateType::WeaponStateType_Unequipped:
		ForceStopCamModification();
		if (bIsZoomIn) ZoomOut();
		bAimInputHeld = false;
		ActivateAimUIWidget(false);
		ActivateAmmoCounterWidget(false);
		break;
	case EWeaponStateType::WeaponStateType_Switching:
		ZoomOut();
		bAimInputHeld = false;
		break;
	case EWeaponStateType::WeaponStateType_Targeting:
		break;
	case EWeaponStateType::WeaponStateType_Charging:
		break;
	case EWeaponStateType::WeaponStateType_Waiting:
		ActivateAimUIWidget(false);
		break;
	default:
		break;
	}
}

void AWeapon::ExitState(EWeaponStateType OldState)
{
	switch (OldState)
	{
	case EWeaponStateType::WeaponStateType_None:
		break;
	case EWeaponStateType::WeaponStateType_Idle:
		break;
	case EWeaponStateType::WeaponStateType_Firing:
		break;
	case EWeaponStateType::WeaponStateType_FullAutoFiring:
		break;
	case EWeaponStateType::WeaponStateType_Reloading:
		break;
	case EWeaponStateType::WeaponStateType_PumpActionReloading:
		break;
	case EWeaponStateType::WeaponStateType_Unequipped:
		break;
	case EWeaponStateType::WeaponStateType_Switching:
		break;
	case EWeaponStateType::WeaponStateType_Targeting:
		break;
	case EWeaponStateType::WeaponStateType_Charging:
		break;
	case EWeaponStateType::WeaponStateType_Waiting:
		break;
	default:
		break;
	}
}

void AWeapon::UpdateState(float DeltaTime)
{
	switch (CurrentState)
	{
	case EWeaponStateType::WeaponStateType_None:
		break;
	case EWeaponStateType::WeaponStateType_Idle:
		break;
	case EWeaponStateType::WeaponStateType_Firing:
		break;
	case EWeaponStateType::WeaponStateType_FullAutoFiring:
		break;
	case EWeaponStateType::WeaponStateType_Reloading:
		break;
	case EWeaponStateType::WeaponStateType_PumpActionReloading:
		break;
	case EWeaponStateType::WeaponStateType_Unequipped:
		break;
	case EWeaponStateType::WeaponStateType_Switching:
		break;
	case EWeaponStateType::WeaponStateType_Targeting:
		break;
	case EWeaponStateType::WeaponStateType_Charging:
		break;
	case EWeaponStateType::WeaponStateType_Waiting:
		break;
	default:
		break;
	}
}

#pragma endregion

#pragma region HitScan
void AWeapon::FireSingleHitScan(FWeaponFireParams* FireData, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Unequipped) return;
	if (!FireData || !FireData->ProjectileClass || FireData->AmmoCost < 0 || !IsValid(WeaponMesh) || !IsValid(MuzzlePoint)) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (FireData->AmmoCost > 0)
	{
		if (FireData->bAllowFireWithInsufficientAmmo)
		{
			if (LeftAmmoInCurrMag <= 0)
			{
				return;
			}
		}
		else
		{
			if (!HasAmmoInCurrentMag(FireData->AmmoCost))
			{
				return;
			}
		}
	}

	FVector ProjectileStartLocation = Cam->GetComponentLocation();
	FVector ProjectileDirection = Cam->GetForwardVector();

	if (bIsZoomIn)
	{
		if (ZoomSpread.bEnableProjectileSpread)
		{
			ProjectileDirection = GetRandomSpreadVector(Character->GetCameraComponent()->GetForwardVector());
		}

		if (ZoomSpread.bEnableProjectileSpread || ZoomSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&ZoomSpread);
		}
	}
	else
	{
		if (DefaultSpread.bEnableProjectileSpread)
		{
			ProjectileDirection = GetRandomSpreadVector(Character->GetCameraComponent()->GetForwardVector());
		}

		if (DefaultSpread.bEnableProjectileSpread || DefaultSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&DefaultSpread);
		}
	}

	if (FireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = ProjectileStartLocation;

		const FVector MuzzleLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));
		const FRotator SpawnRotation = ProjectileStartLocation.Rotation();

		AProjectile* Projectile = GetProjectileFromPool(FireData->ProjectileClass, MuzzleLocation, ProjectileDirection.Rotation());
		if (!IsValid(Projectile)) return;
		ConsumeAmmo(FireData->AmmoCost, FireData->bAllowFireWithInsufficientAmmo);
		Projectile->InitProjectile(Character, this, AdditionalDamage, AdditionalProjectileRadius, NumPenetrable, true);
		SetUpAimUIDelegateBinding(Projectile);

		Projectile->SetHomingTarget(false, nullptr);
		Projectile->LaunchHitScan(ProjectileStartLocation, ProjectileDirection, MuzzleLocation);

		if (bWeaponAssetsReady)
		{
			SpawnMuzzleFireEffect(FireData->MuzzleFireEffect, MuzzleLocation, SpawnRotation);
		}
	}

	ReportFiringSoundToAI();
	if (FireData != nullptr && FireData->FireSound != nullptr)
	{
		PlayFireSound(FireData->FireSound);
	}

	if (AM_Fire_Character && AM_Fire_Weapon)
	{
		StartFireAnimation(AM_Fire_Character, AM_Fire_Weapon);
	}

	// <Recoil & CamShake>
	if (bIsZoomIn)
	{
		AddRecoilValue(&ZoomRecoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(ZoomCameraShakeClass);
	}
	else
	{
		AddRecoilValue(&FireData->Recoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(FireData->CamShake);
	}

	// <ArmRecoil Animation>
	AddArmRecoil(&FireData->Armrecoil);
}

#pragma endregion

#pragma region Auto Aim
void AWeapon::FireSingleAutoAim(FWeaponFireParams* FireData, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Unequipped) return;
	if (!FireData || !FireData->ProjectileClass || FireData->AmmoCost < 0 || !IsValid(WeaponMesh) || !IsValid(MuzzlePoint)) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (FireData->AmmoCost > 0)
	{
		if (FireData->bAllowFireWithInsufficientAmmo)
		{
			if (LeftAmmoInCurrMag <= 0)
			{
				return;
			}
		}
		else
		{
			if (!HasAmmoInCurrentMag(FireData->AmmoCost))
			{
				return;
			}
		}
	}

	FVector StartLocation = Cam->GetComponentLocation();
	FVector AutoAimDirection = Cam->GetForwardVector();
	FVector SpreadedDirection = AutoAimDirection;

	if (bIsZoomIn)
	{
		if (ZoomSpread.bEnableProjectileSpread)
		{
			SpreadedDirection = GetRandomSpreadVector(AutoAimDirection);
		}
		if (ZoomSpread.bEnableProjectileSpread || ZoomSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&ZoomSpread);
		}
	}
	else
	{
		if (DefaultSpread.bEnableProjectileSpread)
		{
			SpreadedDirection = GetRandomSpreadVector(AutoAimDirection);
		}
		if (DefaultSpread.bEnableProjectileSpread || DefaultSpread.bEnableAimUISpread)
		{
			AddSpreadValue(&DefaultSpread);
		}
	}

	if (FireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));
		const FVector MuzzleLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));
		const FRotator SpawnRotation = SpreadedDirection.Rotation();

		AProjectile* Projectile = GetProjectileFromPool(FireData->ProjectileClass, MuzzleLocation, SpreadedDirection.Rotation());
		if (!IsValid(Projectile)) return;
		ConsumeAmmo(FireData->AmmoCost, FireData->bAllowFireWithInsufficientAmmo);

		Projectile->InitProjectile(Character, this, AdditionalDamage, AdditionalProjectileRadius, NumPenetrable, false, true);
		SetUpAimUIDelegateBinding(Projectile);
		Projectile->SetHomingTarget(false, nullptr);
		Projectile->LaunchAutoAim(StartLocation, SpreadedDirection, AutoAimDirection, MuzzleLocation, 50000.f, AutoAimRadius);

		if (bWeaponAssetsReady)
		{
			SpawnMuzzleFireEffect(FireData->MuzzleFireEffect, SpawnLocation, SpawnRotation);
		}
	}

	ReportFiringSoundToAI();
	if (bWeaponAssetsReady)
	{
		if (FireData->FireSound != nullptr)
		{
			PlayFireSound(FireData->FireSound);
		}
	}

	if (AM_Fire_Character && AM_Fire_Weapon)
	{
		StartFireAnimation(AM_Fire_Character, AM_Fire_Weapon);
	}

	// <Recoil & CamShake>
	if (bIsZoomIn)
	{
		AddRecoilValue(&ZoomRecoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(ZoomCameraShakeClass);
	}
	else
	{
		AddRecoilValue(&FireData->Recoil, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw);
		ApplyGripAdjustedFireCameraShake(FireData->CamShake);
	}

	// <ArmRecoil Animation>
	AddArmRecoil(&FireData->Armrecoil);
}
#pragma endregion

#pragma region Zoom
void AWeapon::ZoomToggle()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle || CurrentState == EWeaponStateType::WeaponStateType_Firing || CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Zoom!!!"));

		if (bIsZoomIn)
		{
			ZoomOut();
		}
		else
		{
			ZoomIn();
		}
	}
}

void AWeapon::ZoomIn()
{
	if (IsGameplayItemInputBlocked()) return;
	if (bIsZoomIn || !IsValid(Character)) return;
	bIsZoomIn = true;

	if (Character->GetInventorySystemComponent() && Character->GetInventorySystemComponent()->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	{
		// InventorySystem -> AnimInstance::bIsZoomIn -> AdsAlpha blends the right hand FABRIK effector to the sight pose.
		Character->GetInventorySystemComponent()->ZoomIn(true);
	}
	// FOV goes through the shared camera zoom stack (same API the flashlight uses).
	RequestAdsCameraZoom();
	ActivateAimUIWidget(false);
}

void AWeapon::ZoomOut()
{
	const bool bWasZoomIn = bIsZoomIn;
	bIsZoomIn = false;
	ReleaseAdsCameraZoom();

	if (!IsValid(Character)) return;

	if (Character->GetInventorySystemComponent() && Character->GetInventorySystemComponent()->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	{
		Character->GetInventorySystemComponent()->ZoomIn(false);
	}
	// Only restore the crosshair if this call actually left ADS (Switching/Unequipped hide it themselves).
	if (bWasZoomIn && (CurrentState == EWeaponStateType::WeaponStateType_Idle
		|| CurrentState == EWeaponStateType::WeaponStateType_Firing
		|| CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring
		|| CurrentState == EWeaponStateType::WeaponStateType_Reloading
		|| CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading
		|| CurrentState == EWeaponStateType::WeaponStateType_Charging))
	{
		ActivateAimUIWidget(true);
	}
}

bool AWeapon::CanAim() const
{
	if (!AdsSettings.bEnableADS || IsGameplayItemInputBlocked() || !IsValid(Character) || Character->IsDead()) return false;
	return CurrentState == EWeaponStateType::WeaponStateType_Idle
		|| CurrentState == EWeaponStateType::WeaponStateType_Firing
		|| CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring;
}

void AWeapon::OnAimInputStarted()
{
	bAimInputHeld = true;
	if (!ShouldHoldToAim())
	{
		ZoomToggle();
		return;
	}
	if (CanAim()) ZoomIn();
}

void AWeapon::OnAimInputReleased()
{
	bAimInputHeld = false;
	if (ShouldHoldToAim() && bIsZoomIn) ZoomOut();
}

bool AWeapon::ShouldHoldToAim() const
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	return Settings ? Settings->AimMode == EHoldToggleMode::Hold : AdsSettings.bHoldToAim;
}

bool AWeapon::ShouldBindRightMouseToAds() const
{
	if (!AdsSettings.bEnableADS) return false;
	// An optic is for aiming, so it replaces the alt fire of weapons like the shotgun.
	if (GetMountedOptic()) return true;
	return AdsSettings.bRightMouseOverridesAltFire || RightMouseAction == EWeaponAction::WeaponAction_Zoom;
}

UInputAction* AWeapon::ResolveAimInputAction()
{
	if (!RightZoomAction && !DefaultAimInputAction.IsNull())
	{
		RightZoomAction = DefaultAimInputAction.LoadSynchronous();
		if (!RightZoomAction)
		{
			UE_LOG(LogTemp, Warning, TEXT("%s: ADS input action could not be loaded (%s)."), *GetName(), *DefaultAimInputAction.ToString());
		}
	}
	return RightZoomAction;
}

void AWeapon::RequestAdsCameraZoom()
{
	if (!IsValid(Character)) return;
	UPlayerCameraComponent* CameraComponent = Character->GetPlayerCameraComponent();
	if (!IsValid(CameraComponent)) return;
	// A scope magnifies only inside its lens.
	const AWeaponOpticAttachmentItem* Optic = GetMountedOptic();
	if (Optic && Optic->IsMagnified())
	{
		ReleaseAdsCameraZoom();
		return;
	}

	if (AdsZoomRequestHandle.IsValid() && CameraComponent->UpdateZoomRequest(AdsZoomRequestHandle, AdsSettings.ZoomRequest))
	{
		return;
	}
	AdsZoomRequestHandle = CameraComponent->RequestZoom(AdsSettings.ZoomRequest);
}

void AWeapon::ReleaseAdsCameraZoom()
{
	if (!AdsZoomRequestHandle.IsValid()) return;
	if (IsValid(Character))
	{
		if (UPlayerCameraComponent* CameraComponent = Character->GetPlayerCameraComponent())
		{
			CameraComponent->ReleaseZoom(AdsZoomRequestHandle);
		}
	}
	AdsZoomRequestHandle.Invalidate();
}

//#pragma region WeaponState
//void AWeapon::ChangeState(UWeaponBaseState* NewState)
//{
//	if (!NewState || NewState == CurrentState) return;
//
//	if (CurrentState)
//	{
//		CurrentState->ExitState(this);
//	}
//	CurrentState = NewState;
//	CurrentState->EnterState(this);
//}
//#pragma endregion

#pragma endregion

#pragma region Animation
void AWeapon::StartFireAnimation(UAnimMontage* CharacterFireAnimation, UAnimMontage* WeaponFireAnimation)
{
	if (CharacterAnimInstance != nullptr)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Fire Character Animation!!!"));

		if (!CharacterAnimInstance->Montage_IsPlaying(CharacterFireAnimation))
		{
			CharacterAnimInstance->Montage_Play(CharacterFireAnimation, 0.5f);
		}
	}

	if (WeaponAnimInstance != nullptr)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Fire Weapon Animation!!!"));
		//WeaponAnimInstance->Montage_Play(WeaponFireAnimation, 1.f);
		if (!WeaponMesh->GetAnimInstance()->Montage_IsPlaying(WeaponFireAnimation))
		{
			WeaponMesh->GetAnimInstance()->Montage_Play(WeaponFireAnimation, 1.f);
		}
	}
}

void AWeapon::StartAnimation(UAnimMontage* CharacterAnimation, UAnimMontage* WeaponAnimation, float CharacterAnimPlayRate, float WeaponAnimPlayRate, FName StartSection)
{
	if (CharacterAnimInstance != nullptr && CharacterAnimation != nullptr)
	{
		if (!CharacterAnimInstance->Montage_IsPlaying(CharacterAnimation))
		{
			//TODO: Blend ���� ����� �ؾ���
			//FMontageBlendSettings BlendSettings;
			//BlendSettings.Blend.BlendTime = 0.1f;

			CharacterAnimation->BlendIn.SetBlendOption(EAlphaBlendOption::Linear);
			CharacterAnimation->BlendIn.SetAlpha(10.f);
			CharacterAnimation->BlendOut.SetBlendOption(EAlphaBlendOption::Linear);
			CharacterAnimation->BlendOut.SetAlpha(10.f);

			CharacterAnimInstance->Montage_Play(CharacterAnimation, CharacterAnimation->GetPlayLength() / CharacterAnimPlayRate);
			if (!StartSection.IsNone())
			{
				CharacterAnimInstance->Montage_JumpToSection(StartSection, CharacterAnimation);
			}
		}
	}

	if (WeaponAnimInstance != nullptr && WeaponAnimation != nullptr)
	{
		if (!WeaponMesh->GetAnimInstance()->Montage_IsPlaying(WeaponAnimation))
		{
			WeaponMesh->GetAnimInstance()->Montage_Play(WeaponAnimation, WeaponAnimation->GetPlayLength() / WeaponAnimPlayRate);
			if (!StartSection.IsNone())
			{
				WeaponMesh->GetAnimInstance()->Montage_JumpToSection(StartSection, WeaponAnimation);
			}
		}
	}
}

void AWeapon::CancelAnimation(UAnimMontage* CharacterAnimation, UAnimMontage* WeaponAnimation)
{
	if (CharacterAnimInstance != nullptr)
	{
		if (CharacterAnimInstance->Montage_IsPlaying(CharacterAnimation))
		{
			CharacterAnimInstance->Montage_Stop(0.f, CharacterAnimation);
		}
	}

	if (WeaponAnimInstance != nullptr)
	{
		if (WeaponMesh->GetAnimInstance()->Montage_IsPlaying(WeaponAnimation))
		{
			WeaponMesh->GetAnimInstance()->Montage_Stop(0.f, WeaponAnimation);
		}
	}
}
#pragma endregion


#pragma region Sound
void AWeapon::PlayWeaponSound(USoundBase* weaponsound)
{
	if (weaponsound)
	{
		WeaponAudioComponent = UGameplayStatics::SpawnSoundAttached(weaponsound, GetRootComponent(), FName(TEXT("Muzzle")), FVector(0, 0, 0), EAttachLocation::KeepRelativeOffset);
	}
}

void AWeapon::StopWeaponSound()
{
	if (WeaponAudioComponent)
	{
		WeaponAudioComponent->Stop();
	}
}

void AWeapon::ReportReloadingSoundToAI()
{
	UAISense_Hearing::ReportNoiseEvent(
		GetWorld(),
		GetActorLocation(),
		ReloadingSoundLoudness,
		this,
		ReloadingSoundRange,
		TEXT("Reloading")
	);
}

void AWeapon::ReportFiringSoundToAI()
{
	// All four successful fire modes already call this once per shot.
	// Never report from the pellet loop: a shotgun produces ONE gunshot.
	if (!GetWorld()) { return; }

	FVector SourceLocation = GetActorLocation();
	if (IsValid(WeaponMesh) && WeaponMesh->DoesSocketExist(FName(TEXT("Muzzle"))))
	{
		SourceLocation = WeaponMesh->GetSocketLocation(FName(TEXT("Muzzle")));
	}
	else if (IsValid(MuzzlePoint))
	{
		SourceLocation = MuzzlePoint->GetComponentLocation();
	}

	AActor* Shooter = IsValid(Character) ? static_cast<AActor*>(Character) : this;
	const AWeaponSuppressorAttachmentItem* Suppressor = GetMountedSuppressor();
	const float Loudness = FiringSoundLoudness * (Suppressor ? Suppressor->NoiseLoudnessMultiplier : 1.f);
	UEnemyCombatNoiseLibrary::ReportGunshot(
		this, SourceLocation, Shooter, Loudness, FiringSoundRange);

}

void AWeapon::PlayFireSound(USoundBase* FireSound)
{
	if (!FireSound || !IsValid(Character)) return;

	const AWeaponSuppressorAttachmentItem* Suppressor = GetMountedSuppressor();
	if (!Suppressor)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FireSound, Character->GetActorLocation());
		return;
	}

	UAudioComponent* Audio = UGameplayStatics::SpawnSoundAtLocation(
		this, FireSound, Character->GetActorLocation(), FRotator::ZeroRotator, Suppressor->FireSoundVolumeMultiplier);
	if (Audio && Suppressor->FireSoundLowPassFrequency > 0.f)
	{
		Audio->SetLowPassFilterEnabled(true);
		Audio->SetLowPassFilterFrequency(Suppressor->FireSoundLowPassFrequency);
	}
}

#pragma endregion

#pragma region Niagara
void AWeapon::SpawnMuzzleFireEffect(UNiagaraSystem* FireEffect, FVector SpawnLocation, FRotator SpawnRotation)
{
	float Scale = 1.f;
	if (const AWeaponSuppressorAttachmentItem* Suppressor = GetMountedSuppressor())
	{
		Scale = Suppressor->MuzzleFlashScale;
		SpawnLocation = Suppressor->GetMuzzleTipLocation();
	}

	if (FireEffect && Scale > 0.f)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			FireEffect,
			SpawnLocation,
			SpawnRotation,
			FVector(Scale),
			true, true, ENCPoolMethod::AutoRelease);
	}
}

void AWeapon::SpawnChargeEffect(FVector SpawnLocation, FRotator SpawnRotation, FVector EffectScale)
{
	if (ChargeEffect)
	{
		ChargeEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			ChargeEffect,
			WeaponMesh,
			FName(TEXT("Muzzle")),
			SpawnLocation,
			FRotator(0, 0, 0),
			EAttachLocation::KeepRelativeOffset,
			true);

		ChargeEffectComponent->SetRelativeScale3D(EffectScale);

		//TODO: We need to find a way to fix the speed. This method doesn't work.
		ChargeEffectComponent->SetSeekDelta(20.f / MaxChargeTime);
	}
}

void AWeapon::DestroyChargeEffect()
{
	if (ChargeEffectComponent)
	{
		ChargeEffectComponent->Deactivate();
		ChargeEffectComponent->DestroyComponent();
		ChargeEffectComponent = nullptr;
	}
}
#pragma endregion

#pragma region ProjectileShell
void AWeapon::InitProjectileShells()
{
	if (!ProjectileShellClass || MaxProjectileShellNum <= 0) return;
	if (UWorld* World = GetWorld())
	{
		if (UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>())
		{
			Pool->EnsurePoolCapacity(ProjectileShellClass, MaxProjectileShellNum);
		}
	}
}

void AWeapon::EjectProjectileShell()
{
	if (!ProjectileShellClass || CurrentState == EWeaponStateType::WeaponStateType_Unequipped) return;
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	if (!IsValid(Pool)) return;

	const FName ChamberSocket(TEXT("Chamber"));
	const bool bHasSocket = IsValid(WeaponMesh) && WeaponMesh->DoesSocketExist(ChamberSocket);
	const FVector EjectLocation = bHasSocket ? WeaponMesh->GetSocketLocation(ChamberSocket) : GetActorLocation();
	const FRotator EjectRotation = bHasSocket ? WeaponMesh->GetSocketRotation(ChamberSocket) : GetActorRotation();
	const FVector EjectDirection = EjectRotation.RotateVector(DefaultEjectImpulseVec).GetSafeNormal();
	const FVector EjectImpulse = EjectDirection.IsNearlyZero() ? FVector::ZeroVector :
		UKismetMathLibrary::RandomUnitVectorInConeInDegrees(EjectDirection, 5.f) * DefaultEjectImpulse;

	if (AProjectileShell* Shell = Pool->SpawnFromPool(ProjectileShellClass, EjectLocation, EjectRotation))
	{
		Shell->EjectShell(EjectLocation, EjectRotation, EjectImpulse);
	}
}
#pragma endregion

#pragma region Aim
FVector AWeapon::CalculateScreenCenterWorldPositionAndDirection(FVector& OutWorldPosition, FVector& OutWorldDirection) const
{
	if (!CharacterController || !CharacterController->PlayerCameraManager)
	{
		return FVector::ZeroVector;
	}

	// ȭ�� ũ�� ��������
	int32 ViewportX = 0, ViewportY = 0;
	CharacterController->GetViewportSize(ViewportX, ViewportY);
	if (ViewportX <= 0 || ViewportY <= 0) return FVector::ZeroVector;

	// ȭ�� �߾� ��ǥ ���
	FVector2D ScreenCenter(ViewportX / 2.0f, ViewportY / 2.0f);

	// ȭ�� �߽��� ���� ��ġ�� ���� ��������
	FVector WorldPosition, WorldDirection;
	if (CharacterController->DeprojectScreenPositionToWorld(ScreenCenter.X, ScreenCenter.Y, WorldPosition, WorldDirection))
	{
		OutWorldPosition = WorldPosition;
		OutWorldDirection = WorldDirection;
		return WorldPosition + (WorldDirection * 15.0f); // TODO: ���� �Ÿ��� �������. ��ġ ���� �����ϵ��� �����ϱ�
	}

	return FVector::ZeroVector;
}

void AWeapon::SetAimSocketTransform()
{
	FTransform AimSocketTransform = WeaponMesh->GetSocketTransform(FName(TEXT("Aim")));
	//FTransform IKHandGunTransform = Character->GetMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));
	FTransform IKHandGunTransform = Character->GetArmMesh()->GetSocketTransform(FName(TEXT("ik_hand_gun")));

	AimSocketRelativeTransform = AimSocketTransform.GetRelativeTransform(IKHandGunTransform);
}

void AWeapon::SetAimSocketRelativeTransform()
{
	AimSocketRelativeTransform = WeaponMesh->GetSocketTransform(FName(TEXT("Aim")), ERelativeTransformSpace::RTS_Component);
}

FTransform AWeapon::GetAimSocketRelativeTransform()
{
	return AimSocketRelativeTransform;
}

#pragma endregion

#pragma region Equip / Unequip
void AWeapon::Unequip(ACharacterPlayer* TargetCharacter)
{
	if (CurrentState == EWeaponStateType::WeaponStateType_Reloading || CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		CancelReload();
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_Firing)
	{
		BurstShotFired = 0;
		GetWorld()->GetTimerManager().ClearTimer(SingleShotTimer);
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring)
	{
		GetWorld()->GetTimerManager().ClearTimer(FullAutoShotTimer);
	}

	SetState(EWeaponStateType::WeaponStateType_Switching);

	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [this, TargetCharacter]()
		{
			OnUnequipEnded(TargetCharacter);
		}), WeaponSwitchingRate, false);
	StartAnimation(AM_Unequip_Character, nullptr, WeaponSwitchingRate, WeaponSwitchingRate);
	HoldMontageAtEnd(CharacterAnimInstance, AM_Unequip_Character);
}

void AWeapon::Equip(ACharacterPlayer* TargetCharacter)
{
	if (CurrentState == EWeaponStateType::WeaponStateType_Reloading || CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		CancelReload();
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_Firing)
	{
		BurstShotFired = 0;
		GetWorld()->GetTimerManager().ClearTimer(SingleShotTimer);
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring)
	{
		GetWorld()->GetTimerManager().ClearTimer(FullAutoShotTimer);
	}

	SetActorTickEnabled(true);
	SetState(EWeaponStateType::WeaponStateType_Switching);

	AttachItemToPlayer(TargetCharacter);
	//GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, [this, TargetCharacter, bEquip]() {EndWeaponSwitch(TargetCharacter, bEquip); }, WeaponSwitchingRate, false);
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, TargetCharacter]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->OnEquipEnded(TargetCharacter);
			}

		}), WeaponSwitchingRate, false);

	StartAnimation(AM_Equip_Character, nullptr, WeaponSwitchingRate, WeaponSwitchingRate);
}

void AWeapon::UnequipWeapon_Legacy(ACharacterPlayer* TargetCharacter)
{
	ResetInputActionBinding();
	DetachWeaponFromPlayer();
	SetState(EWeaponStateType::WeaponStateType_Unequipped);
	HandleStored();
}

void AWeapon::HandleStored()
{
	// Tick이 멈추면 남은 반동 회복이 다음 장착 때 이어지므로 여기서 끝낸다.
	ResetRecoilAndSpread();
	SetActorTickEnabled(ShouldTickWhileStored());
}

void AWeapon::ResetRecoilAndSpread()
{
	bIsRecoiling = false;
	bIsSpreading = false;
	TotalTargetRecoilValuePitch = TotalTargetRecoilValueYaw = 0.f;
	CulmulatedRecoilValuePitch = CulmulatedRecoilValueYaw = 0.f;
	RecoveredRecoilValuePitch = RecoveredRecoilValueYaw = 0.f;
	TotalTargetSpreadValue = CurrentSpreadVaule = SpreadRecoverTimer = 0.f;
}

bool AWeapon::IsBusy() const
{
	return CurrentState != EWeaponStateType::WeaponStateType_Idle && CurrentState != EWeaponStateType::WeaponStateType_Unequipped;
}

bool AWeapon::CanBeUnequipped() const
{
	// Switching here means that the weapon is still being equipped. Unequip replaces that timer.
	return CurrentState == EWeaponStateType::WeaponStateType_Idle || CurrentState == EWeaponStateType::WeaponStateType_Switching;
}

bool AWeapon::IsEquipFinished() const
{
	return CurrentState != EWeaponStateType::WeaponStateType_None && CurrentState != EWeaponStateType::WeaponStateType_Switching &&
		CurrentState != EWeaponStateType::WeaponStateType_Unequipped;
}

void AWeapon::OnUnequipEnded(ACharacterPlayer* TargetCharacter)
{
	if (!TargetCharacter) { return; }

	//UnequipWeapon(TargetCharacter);
	ResetInputActionBinding();
	DetachWeaponFromPlayer();
	SetState(EWeaponStateType::WeaponStateType_Unequipped);
	HandleStored();
	if (UInventorySystemComponent* InventorySystem = TargetCharacter->GetInventorySystemComponent())
	{
		InventorySystem->HandleItemUnequipped(this);
	}
}

void AWeapon::OnEquipEnded(ACharacterPlayer* TargetCharacter)
{
	if (!TargetCharacter) { return; }

	SetInputActionBinding();
	SetState(EWeaponStateType::WeaponStateType_Idle);

	//if (bActivateDirectly)
	//{
	//	AttachItemToPlayer(TargetCharacter);
	//	//SetMeshVisibility(true);
	//	//ActivateTargetingSkillWidget(true);
	//}
}

void AWeapon::SetInputActionBinding()
{
	if (Character)
	{
		if (APlayerController* PlayerController = Cast<APlayerController>(Character->GetController()))
		{
			if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent))
			{
				// <LeftMouseAction>
				if (LeftMouseAction == EWeaponAction::WeaponAction_SingleShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						LeftSingleShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							HandleSingleFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						true, !bEnableMultiProjectile_L, MaxPenetrableObjectsNum_Left
					));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_BurstShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						LeftBurstShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							HandleBurstFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						true, !bEnableMultiProjectile_L, MaxPenetrableObjectsNum_Left
					));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_FullAutoShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						LeftFullAutoShotAction,
						ETriggerEvent::Triggered,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							StartFullAutoShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						true, !bEnableMultiProjectile_L, MaxPenetrableObjectsNum_Left
					));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftFullAutoShotAction, ETriggerEvent::Completed, this, &AWeapon::StopFullAutoShot));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_Charge)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftChargeAction, ETriggerEvent::Triggered, this, &AWeapon::StartCharge));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftChargeAction, ETriggerEvent::Completed, this, &AWeapon::StopCharge));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_Zoom)
				{
					// No Left Zoom
				}

				// <RightMouseAction>
				if (ShouldBindRightMouseToAds())
				{
					// ADS owns the right mouse button. Hold: Started/Completed. Toggle: Started only.
					if (UInputAction* AimAction = ResolveAimInputAction())
					{
						InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Started, this, &AWeapon::OnAimInputStarted));
						InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Completed, this, &AWeapon::OnAimInputReleased));
						InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(AimAction, ETriggerEvent::Canceled, this, &AWeapon::OnAimInputReleased));
					}
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_SingleShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						RightSingleShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							HandleSingleFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						false, !bEnableMultiProjectile_R, MaxPenetrableObjectsNum_Right
					));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_BurstShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						RightBurstShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							HandleBurstFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						false, !bEnableMultiProjectile_R, MaxPenetrableObjectsNum_Right
					));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_FullAutoShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						RightFullAutoShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
						{
							StartFullAutoShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
						},
						false, !bEnableMultiProjectile_R, MaxPenetrableObjectsNum_Right
					));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightFullAutoShotAction, ETriggerEvent::Completed, this, &AWeapon::StopFullAutoShot));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_Charge)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightChargeAction, ETriggerEvent::Triggered, this, &AWeapon::StartCharge));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightChargeAction, ETriggerEvent::Completed, this, &AWeapon::StopCharge));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_Zoom)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightZoomAction, ETriggerEvent::Started, this, &AWeapon::ZoomToggle));
				}

				// <Reload>
				if (bActivePumpActionReload)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &AWeapon::HandlePumpActionReload));
				}
				else
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(ReloadAction, ETriggerEvent::Started, this, &AWeapon::HandleReload));
				}
			}
		}
	}
}

void AWeapon::ResetInputActionBinding()
{
	if (Character)
	{
		if (APlayerController* PlayerController = Cast<APlayerController>(Character->GetController()))
		{
			if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent))
			{
				for (FInputBindingHandle* bindinghandle : InputActionBindingHandles)
				{
					EnhancedInputComponent->RemoveBinding(*bindinghandle);
				}
				InputActionBindingHandles.Empty();
			}
		}
	}
}
#pragma endregion

#pragma region Reload
float AWeapon::GetReloadMovementSpeedMultiplier() const
{
	const bool bReloading = CurrentState == EWeaponStateType::WeaponStateType_Reloading ||
		CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading;
	return bReloading && bSlowMovementWhileReloading && FMath::IsFinite(ReloadMovementSpeedMultiplier)
		? FMath::Clamp(ReloadMovementSpeedMultiplier, 0.05f, 1.f) : 1.f;
}

void AWeapon::HandleReload()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		if (LeftAmmoInCurrMag < MaxAmmoPerMag && TotalAmmo > 0)
		{
			//TODO: ReloadingState�� EnterState���� StartReload �ص� �� ��
			SetState(EWeaponStateType::WeaponStateType_Reloading);
			//StartReload();

			ReportReloadingSoundToAI();
		}
	}
}

void AWeapon::HandlePumpActionReload()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		if (LeftAmmoInCurrMag < MaxAmmoPerMag && TotalAmmo > 0)
		{
			SetState(EWeaponStateType::WeaponStateType_PumpActionReloading);

			ReportReloadingSoundToAI();
		}
	}
}

void AWeapon::CancelReload()
{
	CancelAnimation(AM_Reload_Character, AM_Reload_Weapon);
	GetWorld()->GetTimerManager().ClearTimer(ReloadingTimer);
}

void AWeapon::StartReload()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	//UE_LOG(LogTemp, Warning, TEXT("Start Reload!!!"));

	if (bIsZoomIn)
	{
		ZoomOut();
	}

	// TODO: ���⼭ �Ϲ� Reloading���� OverHitting Recover���� �����ؼ� �ٸ� ó���� �������
	StartAnimation(AM_Reload_Character, AM_Reload_Weapon, ReloadingTime, ReloadingTime);
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->StopReload();
			}
		}), ReloadingTime, false);
}

void AWeapon::StartPumpActionReload(bool bStartFromMiddle)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (bIsZoomIn)
	{
		ZoomOut();
	}

	if (bStartFromMiddle)
	{
		if (LeftAmmoInCurrMag + 1 == MaxAmmoPerMag)
		{
			if (CharacterAnimInstance != nullptr && AM_Reload_Character != nullptr)
			{
				CurrPumpActionReloadSectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("LoopEnd")));
				float PumpRealodingTotalTime = CurrPumpActionReloadSectionTime;
				if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
				{
					PumpRealodingTotalTime += AM_Reload_Weapon->GetPlayLength();
				}

				//UE_LOG(LogTemp, Error, TEXT("SectionTime_End: %f"), SectionTime);
				//UE_LOG(LogTemp, Error, TEXT("PumpReloadingTime_End: %f"), PumpReloadingTime_End);

				CharacterAnimInstance->Montage_Play(AM_Reload_Character, PumpRealodingTotalTime / PumpReloadingTime_End);
				CharacterAnimInstance->Montage_JumpToSection(FName("LoopEnd"), AM_Reload_Character);
			}

			//if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
			//{
			//	WeaponMesh->GetAnimInstance()->Montage_Play(AM_Reload_Weapon, AM_Reload_Weapon->GetPlayLength() / PumpReloadingTime_End);
			//	WeaponMesh->GetAnimInstance()->Montage_JumpToSection(FName("LoopEnd"), AM_Reload_Weapon);
			//}

			CurrPumpActionReloadTime = PumpReloadingTime_End;
			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::StopPumpActionReload, PumpReloadingTime_End, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->StopPumpActionReload();
					}

				}), PumpReloadingTime_End, false);


		}
		else
		{
			if (CharacterAnimInstance != nullptr && AM_Reload_Character != nullptr)
			{
				float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("LoopStart")));

				//UE_LOG(LogTemp, Error, TEXT("SectionTime_Loop: %f"), SectionTime);
				//UE_LOG(LogTemp, Error, TEXT("PumpReloadingTime_Loop: %f"), PumpReloadingTime_Loop);

				CharacterAnimInstance->Montage_Play(AM_Reload_Character, SectionTime / PumpReloadingTime_Loop);
				CharacterAnimInstance->Montage_JumpToSection(FName("LoopStart"), AM_Reload_Character);

				AM_Reload_Character->BlendIn.SetBlendTime(0.f);
				AM_Reload_Character->bEnableAutoBlendOut = false;
			}

			if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
			{
				WeaponMesh->GetAnimInstance()->Montage_Play(AM_Reload_Weapon, AM_Reload_Weapon->GetPlayLength() / PumpReloadingTime_Loop);
				WeaponMesh->GetAnimInstance()->Montage_JumpToSection(FName("LoopStart"), AM_Reload_Weapon);
			}

			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::StopPumpActionReload, PumpReloadingTime_Loop, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->StopPumpActionReload();
					}

				}), PumpReloadingTime_Loop, false);
		}
	}
	else
	{
		if (CharacterAnimInstance->Montage_IsPlaying(AM_Reload_Character))
		{
			CharacterAnimInstance->Montage_Stop(0.f, AM_Reload_Character);
		}

		//-------------------------------------------------------
		if (LeftAmmoInCurrMag + 1 == MaxAmmoPerMag)
		{
			if (CharacterAnimInstance != nullptr && AM_Reload_Character != nullptr)
			{
				CurrPumpActionReloadSectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("StartAndEnd")));
				float PumpRealodingTotalTime = CurrPumpActionReloadSectionTime;
				if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
				{
					PumpRealodingTotalTime += AM_Reload_Weapon->GetPlayLength();
				}

				CharacterAnimInstance->Montage_Play(AM_Reload_Character, PumpRealodingTotalTime / PumpReloadingTime_StartAndEnd);
				CharacterAnimInstance->Montage_JumpToSection(FName("StartAndEnd"), AM_Reload_Character);
			}

			CurrPumpActionReloadTime = PumpReloadingTime_StartAndEnd;
			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::StopPumpActionReload, PumpReloadingTime_StartAndEnd, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->StopPumpActionReload();
					}

				}), PumpReloadingTime_StartAndEnd, false);
		}
		else
		{
			if (CharacterAnimInstance != nullptr && AM_Reload_Character != nullptr)
			{
				float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("Start")));

				//UE_LOG(LogTemp, Error, TEXT("SectionTime_Start: %f"), SectionTime);
				//UE_LOG(LogTemp, Error, TEXT("PumpReloadingTime_Start: %f"), PumpReloadingTime_Start);

				CharacterAnimInstance->Montage_Play(AM_Reload_Character, SectionTime / PumpReloadingTime_Start);
				CharacterAnimInstance->Montage_JumpToSection(FName("Start"), AM_Reload_Character);

				AM_Reload_Character->BlendOut.SetBlendTime(1000.f);
				AM_Reload_Character->bEnableAutoBlendOut = false;
			}

			if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
			{
				WeaponMesh->GetAnimInstance()->Montage_Play(AM_Reload_Weapon, AM_Reload_Weapon->GetPlayLength() / PumpReloadingTime_Start);
				WeaponMesh->GetAnimInstance()->Montage_JumpToSection(FName("Start"), AM_Reload_Weapon);
			}

			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::StopPumpActionReload, PumpReloadingTime_Start, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->StopPumpActionReload();
					}

				}), PumpReloadingTime_Start, false);

		}
	}
}

void AWeapon::StopReload()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	ReloadAmmo();
	SetState(EWeaponStateType::WeaponStateType_Idle);
}

void AWeapon::StopPumpActionReload()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	//ReloadAmmo(true);

	if (BufferedFireRequest.IsSet())
	{
		if (LeftAmmoInCurrMag >= MaxAmmoPerMag)
		{
			SetState(EWeaponStateType::WeaponStateType_Idle);

			const FBufferedFireRequest& Request = BufferedFireRequest.GetValue();
			if (Request.ActionName == EWeaponAction::WeaponAction_SingleShot)
			{
				HandleSingleFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
				BufferedFireRequest.Reset();
				//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
			}
			else
			{
				HandleBurstFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
				BufferedFireRequest.Reset();
				//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
			}
		}
		else
		{
			float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("End")));

			CharacterAnimInstance->Montage_Play(AM_Reload_Character, SectionTime / PumpReloadingTime_LoopToFire);
			CharacterAnimInstance->Montage_JumpToSection(FName("End"), AM_Reload_Character);

			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::InterruptReloadAndFire, PumpReloadingTime_LoopToFire, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->InterruptReloadAndFire();
					}

				}), PumpReloadingTime_LoopToFire, false);

		}

	}
	else if (bFireInputDuringReload)
	{
		if (LeftAmmoInCurrMag >= MaxAmmoPerMag)
		{
			bFireInputDuringReload = false;
			SetState(EWeaponStateType::WeaponStateType_Idle);
		}
		else
		{
			float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("End")));

			CharacterAnimInstance->Montage_Play(AM_Reload_Character, SectionTime / PumpReloadingTime_LoopToFire);
			CharacterAnimInstance->Montage_JumpToSection(FName("End"), AM_Reload_Character);

			//GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::InterruptReloadAndFire, PumpReloadingTime_LoopToFire, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->InterruptReloadAndFire();
					}

				}), PumpReloadingTime_LoopToFire, false);
		}
	}
	//if (BufferedFireRequest.IsSet() || bFireInputDuringReload)
	//{
	//	float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("End")));

	//	CharacterAnimInstance->Montage_Play(AM_Reload_Character, SectionTime / PumpReloadingTime_LoopToFire);
	//	CharacterAnimInstance->Montage_JumpToSection(FName("End"), AM_Reload_Character);

	//	GetWorld()->GetTimerManager().SetTimer(ReloadingTimer, this, &AWeapon::InterruptReloadAndFire, PumpReloadingTime_LoopToFire, false);
	//}
	else
	{
		if (LeftAmmoInCurrMag < MaxAmmoPerMag)
		{
			StartPumpActionReload(true);
		}
		else
		{
			SetState(EWeaponStateType::WeaponStateType_Idle);
		}
	}
}

void AWeapon::InterruptReloadAndFire()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (BufferedFireRequest.IsSet())
	{
		SetState(EWeaponStateType::WeaponStateType_Idle);

		const FBufferedFireRequest& Request = BufferedFireRequest.GetValue();
		if (Request.ActionName == EWeaponAction::WeaponAction_SingleShot)
		{
			HandleSingleFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
			BufferedFireRequest.Reset();
			//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
		}
		else
		{
			HandleBurstFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
			BufferedFireRequest.Reset();
			//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
		}
	}
	else if (bFireInputDuringReload)
	{
		//UE_LOG(LogTemp, Error, TEXT("Why1?"));
		bFireInputDuringReload = false;
		SetState(EWeaponStateType::WeaponStateType_Idle);
	}
}

void AWeapon::ConsumeAmmo(int32 AmmoCost, bool AllowFireWithInsufficientAmmo)
{
	if (AmmoCost <= 0 || LeftAmmoInCurrMag <= 0) return;
	if (!AllowFireWithInsufficientAmmo && AmmoCost > LeftAmmoInCurrMag) return;
	LeftAmmoInCurrMag -= FMath::Min(AmmoCost, LeftAmmoInCurrMag);
	RefreshAmmoUI();
}

void AWeapon::ReloadAmmo(bool bPumpAction)
{
	const int32 FreeSpace = FMath::Max(0, MaxAmmoPerMag - LeftAmmoInCurrMag);
	const int32 RequiredAmmo = bPumpAction ? FMath::Min(1, FreeSpace) : FreeSpace;
	const int32 AmmoToReload = FMath::Min(RequiredAmmo, FMath::Max(0, TotalAmmo));
	if (AmmoToReload <= 0) return;
	LeftAmmoInCurrMag += AmmoToReload;
	TotalAmmo -= AmmoToReload;
	RefreshAmmoUI();
}

bool AWeapon::HasAmmoInCurrentMag()
{
	return (LeftAmmoInCurrMag > 0);
}

bool AWeapon::HasAmmoInCurrentMag(int32 AmmoCost)
{
	return LeftAmmoInCurrMag >= AmmoCost;
}

bool AWeapon::AddAmmo(int32 NumAmmo)
{
	// A pickup transaction consumes the entire pickup on success. Reject partial additions.
	if (NumAmmo <= 0 || static_cast<int64>(TotalAmmo) + NumAmmo > FMath::Max(0, MaxTotalAmmo)) return false;
	TotalAmmo += NumAmmo;
	RefreshAmmoUI();
	return true;
}

int32 AWeapon::AddAmmoUpToMax(int32 NumAmmo)
{
	const int32 Added = FMath::Clamp(NumAmmo, 0, FMath::Max(0, MaxTotalAmmo - TotalAmmo));
	TotalAmmo += Added;
	RefreshAmmoUI();
	return Added;
}

void AWeapon::SetAmmo(int32 ReserveAmmo, int32 MagazineAmmo)
{
	TotalAmmo = FMath::Clamp(ReserveAmmo, 0, FMath::Max(0, MaxTotalAmmo));
	LeftAmmoInCurrMag = FMath::Clamp(MagazineAmmo, 0, FMath::Max(0, MaxAmmoPerMag));
	RefreshAmmoUI();
}

void AWeapon::AutoReload()
{
	if (IsGameplayItemInputBlocked()) return;
	if (bCanAutoReload)
	{
		if (!HasAmmoInCurrentMag() && TotalAmmo > 0)
		{
			if (bActivePumpActionReload)
			{
				SetState(EWeaponStateType::WeaponStateType_PumpActionReloading);
			}
			else
			{
				SetState(EWeaponStateType::WeaponStateType_Reloading);
			}
		}
	}
}

void AWeapon::ReloadingEnd()
{
	if (IsGameplayItemInputBlocked() ||
		(CurrentState != EWeaponStateType::WeaponStateType_Reloading &&
			CurrentState != EWeaponStateType::WeaponStateType_PumpActionReloading)) return;
	//UE_LOG(LogTemp, Warning, TEXT("Reloading End!!!"));

	if (LeftAmmoInCurrMag < MaxAmmoPerMag)
	{
		ReloadAmmo(true);
	}
	else
	{
		if (bActivePumpActionReload)
		{

			//UE_LOG(LogTemp, Error, TEXT("Pump Action Reload Sliding!!!!"));
			if (WeaponAnimInstance != nullptr && AM_Reload_Weapon != nullptr)
			{
				float PumpReloadingTotalTime = AM_Reload_Weapon->GetPlayLength();
				if (CharacterAnimInstance != nullptr && AM_Reload_Character != nullptr)
				{
					if (CharacterAnimInstance->Montage_IsPlaying(AM_Reload_Character))
					{
						CharacterAnimInstance->Montage_Stop(0.f, AM_Reload_Character);
						//UE_LOG(LogTemp, Error, TEXT("Stop Reloading Animation!!!!"));
					}

					CharacterAnimInstance->Montage_Stop(0.f, AM_Reload_Character);

					//UE_LOG(LogTemp, Error, TEXT("Stop Reloading Animation!!!!"));

					//float SectionTime = AM_Reload_Character->GetSectionLength(AM_Reload_Character->GetSectionIndex(FName("LoopEnd")));
					PumpReloadingTotalTime += CurrPumpActionReloadSectionTime;
				}
				WeaponMesh->GetAnimInstance()->Montage_Play(AM_Reload_Weapon, PumpReloadingTotalTime / CurrPumpActionReloadTime);
				//WeaponMesh->GetAnimInstance()->Montage_Play(AM_Reload_Weapon, 1.f);

				//UE_LOG(LogTemp, Error, TEXT("Pump Action Reload Sliding!!!!"));
			}
		}
	}
}
#pragma endregion

#pragma region UI
void AWeapon::ActivateAimUIWidget(bool bflag)
{
	if (bflag && !IsValid(AimUIWidget)) InitializeUI();
	if (!IsValid(AimUIWidget)) return;
	if (!bflag)
	{
		AimUIWidget->RemoveFromParent();
		return;
	}
	APlayerController* PC = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!IsValid(PC) || !PC->IsLocalController()) return;
	if (AimUIWidget->GetOwningPlayer() != PC)
	{
		AimUIWidget->RemoveFromParent();
		AimUIWidget->SetOwningPlayer(PC);
	}
	AimUIWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (!AimUIWidget->IsInViewport() && !AimUIWidget->AddToPlayerScreen(UPlayerUISubsystem::GetUIZOrder(EUIType::WeaponAim))) return;
	AimUIWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	AimUIWidget->ResetAimUISize();
}

void AWeapon::ActivateAmmoCounterWidget(bool bflag)
{
	if (bflag && !IsValid(AmmoCounterWidget)) InitializeUI();
	if (!IsValid(AmmoCounterWidget)) return;
	if (!bflag)
	{
		AmmoCounterWidget->RemoveFromParent();
		return;
	}
	APlayerController* PC = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!IsValid(PC) || !PC->IsLocalController()) return;
	if (AmmoCounterWidget->GetOwningPlayer() != PC)
	{
		AmmoCounterWidget->RemoveFromParent();
		AmmoCounterWidget->SetOwningPlayer(PC);
	}
	AmmoCounterWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	if (!AmmoCounterWidget->IsInViewport() && !AmmoCounterWidget->AddToPlayerScreen(UPlayerUISubsystem::GetUIZOrder(EUIType::AmmoCounter))) return;
	AmmoCounterWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
	RefreshAmmoUI();
}

void AWeapon::SetUpAimUIDelegateBinding(AProjectile* Projectile)
{
	if (IsValid(Projectile) && IsValid(AimUIWidget))
	{
		AimUIWidget->SetUpAimUIDelegateBinding(Projectile);
	}
}
#pragma endregion

#pragma region FireMode
float AWeapon::GetFiringMovementSpeedMultiplier() const
{
	const bool bFiring = CurrentState == EWeaponStateType::WeaponStateType_Firing ||
		CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring;
	return bFiring && bSlowMovementWhileFiring && FMath::IsFinite(FiringMovementSpeedMultiplier)
		? FMath::Clamp(FiringMovementSpeedMultiplier, 0.05f, 1.f) : 1.f;
}

void AWeapon::HandleSingleFire(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) return;
	if (TryDryFire(bIsLeftInput ? FireData_L : FireData_R)) return;
	//UE_LOG(LogTemp, Warning, TEXT("Handle Single Fire"));
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		SetState(EWeaponStateType::WeaponStateType_Firing);
		StartSingleShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring)
	{
		GetWorld()->GetTimerManager().ClearTimer(FullAutoShotTimer);
		SetState(EWeaponStateType::WeaponStateType_Firing);
		StartSingleShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		//UE_LOG(LogTemp, Error, TEXT("Fire input buffered during reload"));
		BufferedFireRequest = FBufferedFireRequest(EWeaponAction::WeaponAction_SingleShot, bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
}

void AWeapon::HandleBurstFire(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) return;
	if (TryDryFire(bIsLeftInput ? FireData_L : FireData_R)) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		SetState(EWeaponStateType::WeaponStateType_Firing);
		StartBurstFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		//UE_LOG(LogTemp, Error, TEXT("Fire input buffered during reload"));
		BufferedFireRequest = FBufferedFireRequest(EWeaponAction::WeaponAction_BurstShot, bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
}

void AWeapon::HandleFullAutoFire() //TODO: �Ⱦ���. ���� ���
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		SetState(EWeaponStateType::WeaponStateType_FullAutoFiring);
		StartSingleShot();
	}
}

bool AWeapon::TryDryFire(const FWeaponFireParams& FireData)
{
	if (CurrentState != EWeaponStateType::WeaponStateType_Idle || FireData.AmmoCost <= 0) return false;
	if (FireData.bAllowFireWithInsufficientAmmo ? LeftAmmoInCurrMag > 0 : HasAmmoInCurrentMag(FireData.AmmoCost)) return false;
	// The usual way through the firing state starts the automatic reload.
	if (bCanAutoReload && !HasAmmoInCurrentMag() && TotalAmmo > 0) return false;

	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < DryFireAllowedAt) return true;
	const bool bHeld = GFrameCounter <= LastDryFireFrame + 1;
	LastDryFireFrame = GFrameCounter;
	if (bHeld || !IsValid(Character)) return true;

	if (DryFireSound) { UGameplayStatics::PlaySoundAtLocation(this, DryFireSound, Character->GetActorLocation()); }
	Character->OnFireWithoutAmmo.Broadcast();
	return true;
}
#pragma endregion

#pragma region Fire Mode - Single Shot
void AWeapon::StartSingleShot(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius, int32 AdditionalPellet)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (bIsLeftInput)
	{
		if (bSingleProjectile)
		{
			if (bIsHitScan_L) { FireSingleHitScan(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius); }
			else { FireSingleProjectile(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius, false); }

		}
		else
		{
			FireMultiProjectile(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius, AdditionalPellet, false);
		}
	}
	else
	{
		if (bSingleProjectile)
		{
			if (bIsHitScan_R) { FireSingleHitScan(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius); }
			else { FireSingleProjectile(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius, false); }
		}
		else
		{
			FireMultiProjectile(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius, AdditionalPellet, false);
		}
	}

	//GetWorld()->GetTimerManager().SetTimer(SingleShotTimer, this, &AWeapon::StopSingleShot, SingleShotDelay, false);
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SingleShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->StopSingleShot();
			}

		}), SingleShotDelay, false);

}

void AWeapon::StopSingleShot()
{
	SetState(EWeaponStateType::WeaponStateType_Idle);
}
#pragma endregion

#pragma region Fire Mode - Burst Shot
void AWeapon::StartBurstFire(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable, float AdditionalDamage, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw, float AdditionalProjectileRadius)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (BurstShotFired < BurstShotCount)
	{
		if (bIsLeftInput)
		{
			if (bSingleProjectile)
			{
				if (bIsHitScan_L) { FireSingleHitScan(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw); }
				else { FireSingleProjectile(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, false); }
			}
			else
			{
				FireMultiProjectile(&FireData_L, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, 0, false);
			}
		}
		else
		{
			if (bSingleProjectile)
			{
				if (bIsHitScan_R) { FireSingleHitScan(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw); }
				else { FireSingleProjectile(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, false); }
			}
			else
			{
				FireMultiProjectile(&FireData_R, NumPenetrable, AdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, 0, false);
			}
		}
		BurstShotFired++;
		//GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, [this, bIsLeftInput, bSingleProjectile, NumPenetrable]() {StartBurstFire(bIsLeftInput, bSingleProjectile, NumPenetrable); }, BurstShotFireRate, true);		
		TWeakObjectPtr WeakThis = this;
		GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, bIsLeftInput, bSingleProjectile, NumPenetrable]()
			{
				if (auto* HardThis = WeakThis.Get())
				{
					HardThis->StartBurstFire(bIsLeftInput, bSingleProjectile, NumPenetrable);
				}

			}), BurstShotFireRate, true);
	}
	else
	{
		StopBurstFire();
	}
}

void AWeapon::StopBurstFire()
{
	BurstShotFired = 0;
	if (GetWorld()->GetTimerManager().IsTimerActive(BurstShotTimer))
	{
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}
	//GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, this, &AWeapon::EndBurstShot, BurstShotDelay, false);
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->EndBurstShot();
			}

		}), BurstShotDelay, false);
}

void AWeapon::EndBurstShot()
{
	SetState(EWeaponStateType::WeaponStateType_Idle);
}
#pragma endregion

#pragma region Fire Mode - Full Auto
void AWeapon::StartFullAutoShot(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) return;
	if (TryDryFire(bIsLeftInput ? FireData_L : FireData_R)) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		SetState(EWeaponStateType::WeaponStateType_FullAutoFiring);
		UpdateFullAutoShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		bFireInputDuringReload = true;
	}
}

void AWeapon::UpdateFullAutoShot(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (bSingleProjectile)
	{
		if (Character && Character->GetPlayerMovementComponent())
		{
			if (bIsAirborneAutoAimActive && Character->GetPlayerMovementComponent()->GetMovementState() == EMovementState::EMS_Airborne)
			{
				if (bIsLeftInput)
				{
					FireSingleAutoAim(&FireData_L, NumPenetrable);
				}
				else
				{
					FireSingleAutoAim(&FireData_R, NumPenetrable);
				}
			}
			else
			{
				if (bIsLeftInput)
				{
					if (bIsHitScan_L) { FireSingleHitScan(&FireData_L, NumPenetrable); }
					else { FireSingleProjectile(&FireData_L, NumPenetrable); }
				}
				else
				{
					if (bIsHitScan_R) { FireSingleHitScan(&FireData_R, NumPenetrable); }
					else { FireSingleProjectile(&FireData_R, NumPenetrable); }
				}
			}
		}
		else
		{
			if (bIsLeftInput)
			{
				if (bIsHitScan_L) { FireSingleHitScan(&FireData_L, NumPenetrable); }
				else { FireSingleProjectile(&FireData_L, NumPenetrable); }
			}
			else
			{
				if (bIsHitScan_R) { FireSingleHitScan(&FireData_R, NumPenetrable); }
				else { FireSingleProjectile(&FireData_R, NumPenetrable); }
			}
		}
	}
	else
	{
		if (bIsLeftInput)
		{
			FireMultiProjectile(&FireData_L, NumPenetrable);
		}
		else
		{
			FireMultiProjectile(&FireData_R, NumPenetrable);
		}
	}

	if (HasAmmoInCurrentMag())
	{
		TWeakObjectPtr WeakThis = this;
		//GetWorld()->GetTimerManager().SetTimer(FullAutoShotTimer, [this, bIsLeftInput, bSingleProjectile, NumPenetrable]() {UpdateFullAutoShot(bIsLeftInput, bSingleProjectile, NumPenetrable); }, FullAutoShotFireRate, false);
		GetWorld()->GetTimerManager().SetTimer(FullAutoShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, bIsLeftInput, bSingleProjectile, NumPenetrable]()
			{
				if (auto* HardThis = WeakThis.Get())
				{
					HardThis->UpdateFullAutoShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
				}

			}), FullAutoShotFireRate, false);
	}
	else
	{
		DryFireAllowedAt = GetWorld()->GetTimeSeconds() + FullAutoShotFireRate;
		StopFullAutoShot();
	}
}

void AWeapon::StopFullAutoShot()
{
	if (CurrentState == EWeaponStateType::WeaponStateType_FullAutoFiring)
	{
		//UE_LOG(LogTemp, Warning, TEXT("FullAutoShot Ended!!!"));
		GetWorld()->GetTimerManager().ClearTimer(FullAutoShotTimer);
		SetState(EWeaponStateType::WeaponStateType_Idle);
	}
	else if (CurrentState == EWeaponStateType::WeaponStateType_PumpActionReloading)
	{
		bFireInputDuringReload = false;
	}
}
#pragma endregion

#pragma region Fire Mode - Targeting (Legacy)
//void AWeapon::StartTargetDetection()
//{
//	if (CurrentState == IdleState)
//	{
//		//UE_LOG(LogTemp, Warning, TEXT("Start Target Detection!!!"));
//
//		ChangeState(TargetingState);
//		PlayWeaponSound(TargetSearchLoopSound);
//		UpdateTargetDetection(GetWorld()->GetDeltaSeconds());
//	}
//}
//void AWeapon::UpdateTargetDetection(float DeltaTime) //TODO: �ش� Ÿ�� Ȥ�� ���� Ÿ���� ���� ���ε� �Ǵ��ؼ� Update �ؾ���
//{
//	ElapsedTimeAfterTargetingStarted += DeltaTime;
//
//	TArray<AActor*> NewOverlappedActors;
//
//	CurrentTargetDetectionRadius = (FMath::Clamp(ElapsedTimeAfterTargetingStarted, 0.f, TimeToReachMaxTargetDetectionRange) / TimeToReachMaxTargetDetectionRange) * MaxTargetDetectionRadius;
//	CurrentTargetDetectionAngle = (FMath::Clamp(ElapsedTimeAfterTargetingStarted, 0.f, TimeToReachMaxTargetDetectionRange) / TimeToReachMaxTargetDetectionRange) * MaxTargetDetectionAngle;
//
//	SearchOverlappedActor(Character->GetActorLocation(), CurrentTargetDetectionRadius, NewOverlappedActors);
//
//
//	//TODO: Targets�� ���� Update�� �ʿ���. �׾����� Targets���� ���ܽ��Ѿ���
//	// TargetMarker�� ��쿡�� Visibility�� false�� �ٲ��ִ� ������ �����ϱ�
//
//	for (TSet<AActor*>::TIterator It = Targets.CreateIterator(); It; ++It)
//	{
//		AActor* PreviousTarget = *It;
//		if (IsValid(PreviousTarget) && CheckIfTargetIsBlockedByObstacle(PreviousTarget))
//		{
//			UTargetMarkerWidget** TargetMarkerPtr = MapTargetActorToWidget.Find(PreviousTarget);
//			(*TargetMarkerPtr)->RemoveFromViewport();
//			(*TargetMarkerPtr)->RemoveFromParent();
//			TargetMarkerWidgets.Remove(*TargetMarkerPtr);
//
//			It.RemoveCurrent();
//			MapTargetActorToWidget.Remove(PreviousTarget);
//		}
//	}
//
//	for (AActor* NewOverlappedActor : NewOverlappedActors)
//	{
//		if (Targets.Num() >= MaxTargetNum || ElapsedTimeAfterTargetingStarted > MaxTargetDetectionTime)
//		{
//			break;
//		}
//		if (!Targets.Contains(NewOverlappedActor))
//		{
//			if (IsInViewport(GetScreenPositionOfWorldLocation(NewOverlappedActor->GetActorLocation()).Get<0>(), 1.f, 1.f))
//			{
//				if (GetUnsignedAngleBetweenVectors(Character->GetActorForwardVector(), NewOverlappedActor->GetActorLocation() - Character->GetActorLocation(), FVector::ZAxisVector) < CurrentTargetDetectionAngle)
//				{
//					if (!CheckIfTargetIsBlockedByObstacle(NewOverlappedActor))
//					{
//						Targets.Add(NewOverlappedActor);
//						UTargetMarkerWidget* NewTargetMarker = CreateTargetMarkerWidget(NewOverlappedActor);
//						if (NewTargetMarker)
//						{
//							TargetMarkerWidgets.Add(NewTargetMarker);
//							NewTargetMarker->AddToViewport();
//							NewTargetMarker->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
//							NewTargetMarker->SetVisibility(ESlateVisibility::Hidden);
//						}
//
//						if (TargetLockedSound)
//						{
//							UGameplayStatics::PlaySoundAtLocation(this, TargetLockedSound, Character->GetActorLocation());
//						}
//					}
//				}
//			}
//		}
//	}
//
//
//	float DeltaSeconds = GetWorld()->GetDeltaSeconds();
//	//GetWorld()->GetTimerManager().SetTimer(TargetDetectionTimer, [this, DeltaSeconds]() {UpdateTargetDetection(DeltaSeconds); }, DeltaSeconds, false);
//	TWeakObjectPtr WeakThis = this;
//	GetWorld()->GetTimerManager().SetTimer(TargetDetectionTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, DeltaSeconds]()
//		{
//			if (auto* HardThis = WeakThis.Get())
//			{
//				HardThis->UpdateTargetDetection(DeltaSeconds);
//			}
//
//		}), DeltaSeconds, false);
//
//
//}
//void AWeapon::StopTargetDetection(FWeaponFireParams* FireData)
//{
//	if (CurrentState == TargetingState)
//	{
//		//UE_LOG(LogTemp, Warning, TEXT("Stop Target Detection!!!"));
//
//		GetWorld()->GetTimerManager().ClearTimer(TargetDetectionTimer);
//
//		ElapsedTimeAfterTargetingStarted = 0.f;
//		CurrentTargetDetectionRadius = 0.f;
//		CurrentTargetDetectionAngle = 0.f;
//
//		ResetTargetMarkers();
//
//		StopWeaponSound();
//
//		TArray<AActor*> TargetsArray = Targets.Array();
//		Targets.Empty();
//		StartMissileLaunch(TargetsArray, FireData);
//	}
//}
//
//bool AWeapon::SearchOverlappedActor(FVector CenterLocation, float SearchRadius, TArray<AActor*>& OverlappedActors)
//{
//	TArray<TEnumAsByte<EObjectTypeQuery>> traceObjectTypes;
//	traceObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_Pawn));
//	traceObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_GameTraceChannel6));
//	TArray<AActor*> ignoreActors;
//	ignoreActors.Init(Character, 1);
//	bool bIsAnyActorExist = UKismetSystemLibrary::SphereOverlapActors(GetWorld(), CenterLocation, SearchRadius, traceObjectTypes, nullptr, ignoreActors, OverlappedActors);
//
//	return bIsAnyActorExist;
//}
//TTuple<FVector2D, bool> AWeapon::GetScreenPositionOfWorldLocation(const FVector& SearchLocation) const
//{
//	FVector2D ScreenLocation = FVector2D::ZeroVector;
//	bool bResult = UGameplayStatics::ProjectWorldToScreen(CharacterController, SearchLocation, ScreenLocation);
//
//	return MakeTuple(ScreenLocation, bResult);
//}
//bool AWeapon::IsInViewport(FVector2D ActorScreenPosition, float ScreenRatio_Width, float ScreenRatio_Height) const
//{
//	FVector2D ViewportSize = GEngine->GameViewport->Viewport->GetSizeXY();
//
//	bool bIsInWidth = true;
//	bool bIsInHeight = true;
//
//	// Check Width
//	if (ScreenRatio_Width == 0.0f || UKismetMathLibrary::Abs(ScreenRatio_Width) > 1.0f || (ScreenRatio_Width == (1.0f - ScreenRatio_Width)))
//	{
//		if (ActorScreenPosition.X >= 0.0f && ActorScreenPosition.X <= ViewportSize.X)
//		{
//			bIsInWidth = true;
//		}
//		else
//		{
//			bIsInWidth = false;
//		}
//	}
//	else
//	{
//		float LargeScreenRatio_Width;
//		float SmallScreenRatio_Width;
//
//		if (ScreenRatio_Width < (1.0f - ScreenRatio_Width))
//		{
//			LargeScreenRatio_Width = 1.0f - ScreenRatio_Width;
//			SmallScreenRatio_Width = ScreenRatio_Width;
//		}
//		else
//		{
//			LargeScreenRatio_Width = ScreenRatio_Width;
//			SmallScreenRatio_Width = 1.0f - ScreenRatio_Width;
//		}
//
//		if (ActorScreenPosition.X >= ViewportSize.X * SmallScreenRatio_Width && ActorScreenPosition.X <= ViewportSize.X * LargeScreenRatio_Width)
//		{
//			bIsInWidth = true;
//		}
//		else
//		{
//			bIsInWidth = false;
//		}
//	}
//
//	// Check Height
//	if (ScreenRatio_Height == 0.0f || UKismetMathLibrary::Abs(ScreenRatio_Height) > 1.0f || (ScreenRatio_Height == (1.0f - ScreenRatio_Height)))
//	{
//		if (ActorScreenPosition.Y >= 0.0f && ActorScreenPosition.Y <= ViewportSize.Y)
//		{
//			bIsInHeight = true;
//		}
//		else
//		{
//			bIsInHeight = false;
//		}
//	}
//	else
//	{
//		float LargeScreenRatio_Height;
//		float SmallScreenRatio_Height;
//
//		if (ScreenRatio_Height < (1.0f - ScreenRatio_Height))
//		{
//			LargeScreenRatio_Height = 1.0f - ScreenRatio_Height;
//			SmallScreenRatio_Height = ScreenRatio_Height;
//		}
//		else
//		{
//			LargeScreenRatio_Height = ScreenRatio_Height;
//			SmallScreenRatio_Height = 1.0f - ScreenRatio_Height;
//		}
//
//		if (ActorScreenPosition.Y >= ViewportSize.Y * SmallScreenRatio_Height && ActorScreenPosition.Y <= ViewportSize.Y * LargeScreenRatio_Height)
//		{
//			bIsInHeight = true;
//		}
//		else
//		{
//			bIsInHeight = false;
//		}
//	}
//
//	// Return
//	if (bIsInWidth && bIsInHeight)
//	{
//		return true;
//	}
//	else
//	{
//		return false;
//	}
//}
//float AWeapon::GetUnsignedAngleBetweenVectors(const FVector& VectorA, const FVector& VectorB, const FVector& Axis)
//{
//	FVector NormalizedA = VectorA.GetSafeNormal();
//	FVector NormalizedB = VectorB.GetSafeNormal();
//
//	//�� ���� ������ ȸ���� ��Ÿ���� ���ʹϾ� ����
//	FQuat Quat = FQuat::FindBetweenNormals(NormalizedA, NormalizedB);
//
//	//ȸ�� �࿡ ���� ���⼺�� ����� ���� ���
//	float Angle = Quat.GetAngle();  // �⺻������ ���� ������ ������ ��ȯ
//
//	//���ʹϾ��� �࿡ �����Ͽ� ���� ����
//	FVector RotationAxis = Quat.GetAxisZ();  // ���ʹϾ��� ȸ�� ���� ���� (���� X, Y, Z �� �ϳ��� ���� ����)
//
//	float DotProduct = FVector::DotProduct(RotationAxis, Axis);
//
//	// DotProduct�� ����� ������ �״��, ������ �ݴ� �������� ���� ��ȣ�� ����
//	float SignedAngle = Angle * FMath::Sign(DotProduct);
//
//	//������ �� ������ ��ȯ
//	return FMath::RadiansToDegrees(Angle);
//}
//bool AWeapon::CheckIfTargetIsBlockedByObstacle(AActor* target)
//{
//	float Radius = 10.f;
//
//	FVector StartPoint = Character->GetActorLocation();
//	FVector EndPoint = target->GetActorLocation();
//
//	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
//	ObjectTypes.Add(UEngineTypes::ConvertToObjectType(ECollisionChannel::ECC_WorldStatic));
//
//	TArray<FHitResult> HitResults;
//	FCollisionQueryParams QueryParams;
//	QueryParams.bTraceComplex = false;
//	QueryParams.bReturnPhysicalMaterial = false;
//	QueryParams.AddIgnoredActor(Character);
//
//	bool bHit = GetWorld()->SweepMultiByObjectType(
//		HitResults,
//		StartPoint,
//		EndPoint,
//		FQuat::Identity,
//		FCollisionObjectQueryParams(ObjectTypes),
//		FCollisionShape::MakeSphere(Radius),
//		QueryParams
//	);
//	return bHit;
//}
//
//UTargetMarkerWidget* AWeapon::CreateTargetMarkerWidget(AActor* TargetActor)
//{
//	if (TargetMarkerWidgetClass)
//	{
//		UTargetMarkerWidget* NewTargetMarkerWidget = CreateWidget<UTargetMarkerWidget>(GetWorld(), TargetMarkerWidgetClass);
//		MapTargetActorToWidget.Add(TargetActor, NewTargetMarkerWidget);
//
//		return NewTargetMarkerWidget;
//	}
//	return nullptr;
//}
//void AWeapon::UpdateTargetMarkers()
//{
//	for (AActor* Target : Targets)
//	{
//		FVector TargetLocation = Target->GetActorLocation();
//		//FVector TargetOffset(0.f, 0.f, 50.f);
//
//		UTargetMarkerWidget** TargetMarkerPtr = MapTargetActorToWidget.Find(Target);
//
//		USkeletalMeshComponent* TargetSkeletalMesh = Target->GetComponentByClass<USkeletalMeshComponent>();
//		if (TargetSkeletalMesh && TargetSkeletalMesh->DoesSocketExist(FName(TEXT("spine_03"))))
//		{
//			TargetLocation = TargetSkeletalMesh->GetBoneLocation(FName(TEXT("spine_03")));
//		}
//
//		FVector2D TargetScreenPosition = GetScreenPositionOfWorldLocation(TargetLocation).Get<0>();
//
//		if (IsInViewport(TargetScreenPosition, 1.f, 1.f))
//		{
//			(*TargetMarkerPtr)->SetPositionInViewport(TargetScreenPosition);
//
//			if ((*TargetMarkerPtr)->Visibility == ESlateVisibility::Hidden)
//			{
//				(*TargetMarkerPtr)->SetVisibility(ESlateVisibility::Visible);
//			}
//		}
//		else
//		{
//			if ((*TargetMarkerPtr)->Visibility == ESlateVisibility::Visible)
//			{
//				(*TargetMarkerPtr)->SetVisibility(ESlateVisibility::Hidden);
//			}
//		}
//	}
//}
//void AWeapon::ResetTargetMarkers()
//{
//	for (AActor* Target : Targets)
//	{
//		UTargetMarkerWidget** TargetMarkerPtr = MapTargetActorToWidget.Find(Target);
//
//		(*TargetMarkerPtr)->RemoveFromViewport();
//		(*TargetMarkerPtr)->RemoveFromParent();
//	}
//	TargetMarkerWidgets.Empty();
//	MapTargetActorToWidget.Empty();
//}
//
//void AWeapon::StartMissileLaunch(TArray<AActor*> TargetActors, FWeaponFireParams* FireData)
//{
//	ConfirmedTargets = TargetActors;
//	CurrentTargetIndex = 0;
//	if (ConfirmedTargets.Num() == 0)
//	{
//		StopMissileLaunch();
//	}
//	else
//	{
//		ChangeState(FiringState);
//		UpdateMissileLaunch(FireData);
//	}
//}
//void AWeapon::UpdateMissileLaunch(FWeaponFireParams* FireData)
//{
//	//FireSingleProjectile(FireData, 0, 0.f, 0.f, 0.f, 0.f, true, ConfirmedTargets[CurrentTargetIndex]);
//	FireSingleProjectile(FireData, 0, 0.f, 0.f, 0.f, 0.f, true, ConfirmedTargets[CurrentTargetIndex]);
//	CurrentTargetIndex++;
//	if (ConfirmedTargets.Num() <= CurrentTargetIndex)
//	{
//		StopMissileLaunch();
//	}
//	else
//	{
//		//GetWorld()->GetTimerManager().SetTimer(MissileLaunchTimer, [this, FireData] {UpdateMissileLaunch(FireData); }, MissileLaunchDelay, false);
//		TWeakObjectPtr WeakThis = this;
//		GetWorld()->GetTimerManager().SetTimer(MissileLaunchTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, FireData]()
//			{
//				if (auto* HardThis = WeakThis.Get())
//				{
//					HardThis->UpdateMissileLaunch(FireData);
//				}
//
//			}), MissileLaunchDelay, false);
//	}
//}
//void AWeapon::StopMissileLaunch()
//{
//	ConfirmedTargets.Empty();
//	CurrentTargetIndex = 0;
//
//	ReleaseControl();
//	ChangeState(IdleState);
//}
#pragma endregion

#pragma region Fire Mode - Charging
void AWeapon::StartCharge()
{
	if (IsGameplayItemInputBlocked()) return;
	if (TryDryFire(LeftMouseAction == EWeaponAction::WeaponAction_Charge ? FireData_L : FireData_R)) return;
	if (CurrentState == EWeaponStateType::WeaponStateType_Idle)
	{
		SetState(EWeaponStateType::WeaponStateType_Charging);

		SpawnChargeEffect(ChargeEffectLocation, ChargeEffectRotation, ChargeEffenctScale);
		PlayWeaponSound(ChargeSound);

		UpdateCharge();
	}
}

void AWeapon::UpdateCharge()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	ElapsedChargeTime += DeltaSeconds;

	float ChargingCamShakeScale = FMath::Clamp((ElapsedChargeTime / MaxChargeTime), 0.1f, 3.f); //TODO: Max�� ��������� �����ϴ��� �ؾ���
	ApplyCameraShake(ChargingCameraShakeClass, ChargingCamShakeScale);

	if (bAutoFireAtMaxChargeTime)
	{
		if (ElapsedChargeTime > MaxChargeTime)
		{
			//TODO: Timer�� ����� �ð��̶� ���� �ð��̶� �ٸ� �� ����. Log�� Ȯ���غ����� -> Tick ���� ����� �ð��̶� ���⼭ ����� �ð��̶� ���غ�����
			StopCharge();
		}
		else
		{
			//GetWorld()->GetTimerManager().SetTimer(ChargingTimer, this, &AWeapon::UpdateCharge, DeltaSeconds, false);
			TWeakObjectPtr WeakThis = this;
			GetWorld()->GetTimerManager().SetTimer(ChargingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
				{
					if (auto* HardThis = WeakThis.Get())
					{
						HardThis->UpdateCharge();
					}

				}), DeltaSeconds, false);
		}
	}
	else
	{
		//GetWorld()->GetTimerManager().SetTimer(ChargingTimer, this, &AWeapon::UpdateCharge, DeltaSeconds, false);
		TWeakObjectPtr WeakThis = this;
		GetWorld()->GetTimerManager().SetTimer(ChargingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
			{
				if (auto* HardThis = WeakThis.Get())
				{
					HardThis->UpdateCharge();
				}

			}), DeltaSeconds, false);
	}
}

void AWeapon::StopCharge()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState == EWeaponStateType::WeaponStateType_Charging)
	{
		GetWorld()->GetTimerManager().ClearTimer(ChargingTimer);

		DestroyChargeEffect();
		StopWeaponSound();

		SetState(EWeaponStateType::WeaponStateType_Firing);

		float ChargingAdditionalDamage = 0.f;
		float AdditionalRecoilAmountPitch = 0.f;
		float AdditionalRecoilAmountYaw = 0.f;
		float AdditionalProjectileRadius = 0.f;
		int32 PenetrableObjectsNum = 0;
		int32 AdditionalPelletNum = 0;
		if (ElapsedChargeTime > ChargeTimeThreshold)
		{
			// TODO: Clamp �������...(���ص� �ɵ�?)
			ChargingAdditionalDamage = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalDamageBase;
			AdditionalRecoilAmountPitch = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalRecoilAmountPitchBase;
			AdditionalRecoilAmountYaw = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalRecoilAmountYawBase;
			AdditionalProjectileRadius = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalProjectileRadiusBase;
			PenetrableObjectsNum = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * MaxPenetrableObjectsNum_Left; //TODO: ������ ���� �޸� �ؾ���
			AdditionalPelletNum = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalPelletMaxNum;
			//UE_LOG(LogTemp, Error, TEXT("Penetrable Num: %d"), PenetrableObjectsNum);
			//UE_LOG(LogTemp, Error, TEXT("Pellet Num: %d"), AdditionalPelletNum);
		}

		if (AdditionalPelletNum == 0 || ChargingAdditionalPelletMaxNum == 0)
		{
			//TODO: Charge�� Ŀ����ȭ �ϴϱ� �� �ڵ嵵 �޸� ǥ���ؾ���
			StartSingleShot(true, true, PenetrableObjectsNum, ChargingAdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius);
		}
		else
		{
			//TODO: �¿� �����ؾ���
			StartSingleShot(false, false, PenetrableObjectsNum, ChargingAdditionalDamage, AdditionalRecoilAmountPitch, AdditionalRecoilAmountYaw, AdditionalProjectileRadius, AdditionalPelletNum);
		}


		ElapsedChargeTime = 0.f;
	}
}
#pragma endregion

#pragma region Skill - Targeting (Legacy)
//void AWeapon::HandleTargetDetectionSkill()
//{
//	if (CurrentState == IdleState && bCanUseTargetingSkill)
//	{
//		if (!TryTakeControl()) { return; };
//		ChangeState(TargetingState);
//		PlayWeaponSound(TargetSearchLoopSound);
//		if (TargetingSkillWidget) { TargetingSkillWidget->SetDetectionTimeUIVisible(true); }
//		UpdateTargetDetectionSkill(GetWorld()->GetDeltaSeconds());
//
//		//suhyeon
//		//UE_LOG(LogTemp, Warning, TEXT("RocketLauncherSkillActivated 델리게이트 호출됨"));
//		OnRocketLauncherSkillActivated.Broadcast();
//
//	}
//	else if (CurrentState == TargetingState)
//	{
//		CancelTargetingSkill();
//	}
//}
//void AWeapon::UpdateTargetDetectionSkill(float DeltaTime)
//{
//	ElapsedTimeAfterTargetingStarted += DeltaTime;
//	TArray<AActor*> NewOverlappedActors;
//	CurrentTargetDetectionRadius = (FMath::Clamp(ElapsedTimeAfterTargetingStarted, 0.f, TimeToReachMaxTargetDetectionRange) / TimeToReachMaxTargetDetectionRange) * MaxTargetDetectionRadius;
//	CurrentTargetDetectionAngle = (FMath::Clamp(ElapsedTimeAfterTargetingStarted, 0.f, TimeToReachMaxTargetDetectionRange) / TimeToReachMaxTargetDetectionRange) * MaxTargetDetectionAngle;
//	SearchOverlappedActor(Character->GetActorLocation(), CurrentTargetDetectionRadius, NewOverlappedActors);
//
//	//TODO: Targets�� ���� Update�� �ʿ���. �׾����� Targets���� ���ܽ��Ѿ���
//	// TargetMarker�� ��쿡�� Visibility�� false�� �ٲ��ִ� ������ �����ϱ�
//
//	for (TSet<AActor*>::TIterator It = Targets.CreateIterator(); It; ++It)
//	{
//		AActor* PreviousTarget = *It;
//		if (IsValid(PreviousTarget) && CheckIfTargetIsBlockedByObstacle(PreviousTarget))
//		{
//			UTargetMarkerWidget** TargetMarkerPtr = MapTargetActorToWidget.Find(PreviousTarget);
//			(*TargetMarkerPtr)->RemoveFromViewport();
//			(*TargetMarkerPtr)->RemoveFromParent();
//			TargetMarkerWidgets.Remove(*TargetMarkerPtr);
//
//			It.RemoveCurrent();
//			MapTargetActorToWidget.Remove(PreviousTarget);
//		}
//	}
//
//	for (AActor* NewOverlappedActor : NewOverlappedActors)
//	{
//		if (Targets.Num() >= MaxTargetNum || ElapsedTimeAfterTargetingStarted > MaxTargetDetectionTime)
//		{
//			break;
//		}
//		if (!Targets.Contains(NewOverlappedActor))
//		{
//			if (IsInViewport(GetScreenPositionOfWorldLocation(NewOverlappedActor->GetActorLocation()).Get<0>(), 1.f, 1.f))
//			{
//				if (GetUnsignedAngleBetweenVectors(Character->GetActorForwardVector(), NewOverlappedActor->GetActorLocation() - Character->GetActorLocation(), FVector::ZAxisVector) < CurrentTargetDetectionAngle)
//				{
//					if (!CheckIfTargetIsBlockedByObstacle(NewOverlappedActor))
//					{
//						Targets.Add(NewOverlappedActor);
//						UTargetMarkerWidget* NewTargetMarker = Cast<UTargetMarkerWidget>(CreateTargetMarkerWidget(NewOverlappedActor));
//						if (NewTargetMarker)
//						{
//							float TargetingReadyDuration = 0.3f; // default
//							float TargetingSuccessDuration = 0.3f; // default
//							if (Character)
//							{
//								UACUIMangerComponent* UIManager = Character->GetUIManager();
//								if (UIManager)
//								{
//									UDataTable* UIDataTable = UIManager->GetUIDataTable();
//									if (UIDataTable)
//									{
//										if (const FUIData* Row = UIDataTable->FindRow<FUIData>(TEXT("TargetingReady"), TEXT("")))
//										{
//											TargetingReadyDuration = Row->AnimDuration;
//										}
//
//										if (const FUIData* Row = UIDataTable->FindRow<FUIData>(TEXT("TargetingSuccess"), TEXT("")))
//										{
//											TargetingSuccessDuration = Row->AnimDuration;
//										}
//									}
//								}
//							}
//							NewTargetMarker->StartLockOnProcess(TargetingReadyDuration, TargetingSuccessDuration);
//
//							MapTargetActorToWidget.Add(NewOverlappedActor, NewTargetMarker);
//							TargetMarkerWidgets.Add(NewTargetMarker);
//							NewTargetMarker->AddToViewport();
//							NewTargetMarker->SetAlignmentInViewport(FVector2D(0.5f, 0.5f));
//							NewTargetMarker->SetVisibility(ESlateVisibility::Hidden);
//						}
//
//						if (TargetLockedSound)
//						{
//							UGameplayStatics::PlaySoundAtLocation(this, TargetLockedSound, Character->GetActorLocation());
//						}
//					}
//				}
//			}
//		}
//	}
//
//	if (TargetingSkillWidget)
//	{
//		TargetingSkillWidget->SetTargetingTimeUI(FMath::Clamp(ElapsedTimeAfterTargetingStarted, 0.f, MaxTargetingTime));
//	}
//
//	if (ElapsedTimeAfterTargetingStarted >= MaxTargetingTime)
//	{
//		CancelTargetingSkill();
//	}
//	else
//	{
//		float DeltaSeconds = GetWorld()->GetDeltaSeconds();
//		//GetWorld()->GetTimerManager().SetTimer(TargetDetectionTimer, [this, DeltaSeconds]() {UpdateTargetDetectionSkill(DeltaSeconds); }, DeltaSeconds, false);
//		TWeakObjectPtr WeakThis = this;
//		GetWorld()->GetTimerManager().SetTimer(TargetDetectionTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, DeltaSeconds]()
//			{
//				if (auto* HardThis = WeakThis.Get())
//				{
//					HardThis->UpdateTargetDetectionSkill(DeltaSeconds);
//				}
//
//			}), DeltaSeconds, false);
//	}
//}
//void AWeapon::HandleTargetingSkillFire(bool bIsLeftInput, bool bSingleProjectile, int32 NumPenetrable)
//{
//	if (CurrentState == TargetingState)
//	{
//		GetWorld()->GetTimerManager().ClearTimer(TargetDetectionTimer);
//
//		ElapsedTimeAfterTargetingStarted = 0.f;
//		CurrentTargetDetectionRadius = 0.f;
//		CurrentTargetDetectionAngle = 0.f;
//
//		//ResetTargetMarkers();
//		StopWeaponSound();
//
//		if (TargetingSkillWidget) { TargetingSkillWidget->SetDetectionTimeUIVisible(false); }
//
//		//TArray<AActor*> TargetsArray = Targets.Array();
//
//		// 락온이 완료된 타겟만 저장할 새로운 배열 선언
//		TArray<AActor*> LockedOnTargets;
//
//		// 모든 타겟을 순회하면 락온된 타겟만 선별
//		for (AActor* Target : Targets)
//		{
//			UTargetMarkerWidget** TargetMarkerPtr = MapTargetActorToWidget.Find(Target);
//			if (TargetMarkerPtr && *TargetMarkerPtr)
//			{
//				UTargetMarkerWidget* TargetMarker = Cast<UTargetMarkerWidget>(*TargetMarkerPtr);
//
//				if (TargetMarker && TargetMarker->bIsLockedOn)
//				{
//					LockedOnTargets.Add(Target);
//				}
//			}
//		}
//		ResetTargetMarkers();
//		Targets.Empty();
//
//		bCanUseTargetingSkill = false;
//		bool bflag = true;
//
//		TWeakObjectPtr WeakThis = this;
//		GetWorld()->GetTimerManager().SetTimer(TargetingSkillTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, bflag]()
//			{
//				if (auto* HardThis = WeakThis.Get())
//				{
//					HardThis->EnableTargetingSkill(bflag);
//				}
//			}), TargetingSkillCoolDown, false);
//
//		if (LockedOnTargets.Num() == 0)
//		{
//			StartMissileLaunch(LockedOnTargets, &FireData_Skill);
//			if (CurrentState == IdleState)
//			{
//				ChangeState(FiringState);
//				StartSingleShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
//			}
//		}
//		else
//		{
//			StartMissileLaunch(LockedOnTargets, &FireData_Skill);
//		}
//	}
//	else if (CurrentState == IdleState)
//	{
//		if (!bAllowNormalFireForSkillWeapon) { return; }
//		ChangeState(FiringState);
//		StartSingleShot(bIsLeftInput, bSingleProjectile, NumPenetrable);
//	}
//	else if (CurrentState == PumpActionReloadingState)
//	{
//		if (!bAllowNormalFireForSkillWeapon) { return; }
//		BufferedFireRequest = FBufferedFireRequest(EWeaponAction::WeaponAction_SingleShot, bIsLeftInput, bSingleProjectile, NumPenetrable);
//	}
//	//suhyeon
//	// 스킬 취소 시 델리게이트를 브로드캐스트하여 위젯에 알림
//	OnRocketLauncherSkillOvered.Broadcast();
//}
//void AWeapon::CancelTargetingSkill()
//{
//	GetWorld()->GetTimerManager().ClearTimer(TargetDetectionTimer);
//
//	ElapsedTimeAfterTargetingStarted = 0.f;
//	CurrentTargetDetectionRadius = 0.f;
//	CurrentTargetDetectionAngle = 0.f;
//
//	ResetTargetMarkers();
//	StopWeaponSound();
//
//	Targets.Empty();
//
//	ConfirmedTargets.Empty();
//	CurrentTargetIndex = 0;
//
//	if (TargetingSkillWidget) { TargetingSkillWidget->SetDetectionTimeUIVisible(false); }
//
//	ReleaseControl();
//	ChangeState(IdleState);
//
//	//suhyeon
//	// 스킬 취소 시 델리게이트를 브로드캐스트하여 위젯에 알림
//	OnRocketLauncherSkillOvered.Broadcast();
//}
//void AWeapon::EnableTargetingSkill(bool bflag)
//{
//	bCanUseTargetingSkill = bflag;
//
//	if (TargetingSkillWidget && IsValid(TargetingSkillWidget))
//	{
//		TargetingSkillWidget->SetTargetingSkillCoolDown(TargetingSkillCoolDown);
//	}
//}
//void AWeapon::UpdateTargetingSkillUI()
//{
//	if (GetWorld()->GetTimerManager().IsTimerActive(TargetingSkillTimer))
//	{
//		float ElapsedTime = GetWorld()->GetTimerManager().GetTimerElapsed(TargetingSkillTimer);
//		ElapsedTime = FMath::Clamp(ElapsedTime, 0.f, TargetingSkillCoolDown);
//
//		if (TargetingSkillWidget && IsValid(TargetingSkillWidget))
//		{
//			TargetingSkillWidget->SetTargetingSkillCoolDown(ElapsedTime);
//		}
//	}
//}
//bool AWeapon::TryTakeControl()
//{
//	if (!Character) { return false; }
//	UWeaponSystemComponent* WSC = Character->GetWeaponSystemComponent();
//	if (!WSC) { return false; }
//	return WSC->TryTakeControl(this);
//}
//void AWeapon::ReleaseControl()
//{
//	if (!Character) { return; }
//	UWeaponSystemComponent* WSC = Character->GetWeaponSystemComponent();
//	if (!WSC) { return; }
//	WSC->ReleaseControl();
//}
//void AWeapon::SetGlobalTimeDilation(float targettimescale)
//{
//	TargetGlobalTimeScale = targettimescale;
//	bIsGlobalTimeScaleChanging = true;
//}
//void AWeapon::UpdateGlobalTimeDiation(float DeltaTime)
//{
//	if (bIsGlobalTimeScaleChanging)
//	{
//		float Current = GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation();
//		float New;
//		if (TargetGlobalTimeScale <= Current)
//		{
//			New = FMath::FInterpTo(Current, TargetGlobalTimeScale, DeltaTime, TargetingGlobalTimeDilationSpeed_In);
//		}
//		else
//		{
//			New = FMath::FInterpTo(Current, TargetGlobalTimeScale, DeltaTime, TargetingGlobalTimeDilationSpeed_Out);
//		}
//
//		UGameplayStatics::SetGlobalTimeDilation(GetWorld(), New);
//
//		if (FMath::IsNearlyEqual(New, TargetGlobalTimeScale, 0.1f))
//		{
//			//UE_LOG(LogTemp, Warning, TEXT("Global Time Scale is Stabilized!!!"));
//			bIsGlobalTimeScaleChanging = false;
//			UGameplayStatics::SetGlobalTimeDilation(GetWorld(), TargetGlobalTimeScale);
//		}
//	}
//}
#pragma endregion

#pragma region Recoil - Aim
void AWeapon::AddRecoilValue(FWeaponRecoilParams* RecoilStruct, float AdditionalRecoilAmountPitch, float AdditionalRecoilAmountYaw)
{
	bIsRecoiling = true;

	if (RecoilStruct)
	{
		CurrentRecoil = RecoilStruct;

		const float GripMultiplier = IsOneHandedGripActive() ? FMath::Max(1.0f, OneHandedRecoilMultiplier) : 1.0f;
		float RandRecoilPitch = FMath::RandRange((RecoilStruct->RecoilAmountPitch + AdditionalRecoilAmountPitch) * RecoilStruct->RecoilRangeMinPitch, (RecoilStruct->RecoilAmountPitch + AdditionalRecoilAmountPitch) * RecoilStruct->RecoilRangeMaxPitch) * (-1) * GripMultiplier;
		float RandRecoilYaw = FMath::RandRange((RecoilStruct->RecoilAmountYaw + AdditionalRecoilAmountYaw) * RecoilStruct->RecoilRangeMinYaw, (RecoilStruct->RecoilAmountYaw + AdditionalRecoilAmountYaw) * RecoilStruct->RecoilRangeMaxYaw) * GripMultiplier;

		TotalTargetRecoilValuePitch += RandRecoilPitch;
		TotalTargetRecoilValueYaw += RandRecoilYaw;
	}
}

void AWeapon::ApplyRecoil(float DeltaTime, FWeaponRecoilParams* RecoilStruct)
{
	if (Character && RecoilStruct)
	{
		APlayerController* PlayerController = Cast<APlayerController>(Character->GetController());
		if (!PlayerController) return;

		float InterpRecoilTargetValue_Pitch = FMath::FInterpTo(0.f, TotalTargetRecoilValuePitch - CulmulatedRecoilValuePitch, DeltaTime, RecoilStruct->RecoilSpeed);
		float InterpRecoilTargetValue_Yaw = FMath::FInterpTo(0.f, TotalTargetRecoilValueYaw - CulmulatedRecoilValueYaw, DeltaTime, RecoilStruct->RecoilSpeed);;

		PlayerController->AddPitchInput(InterpRecoilTargetValue_Pitch);
		PlayerController->AddYawInput(InterpRecoilTargetValue_Yaw);

		CulmulatedRecoilValuePitch += InterpRecoilTargetValue_Pitch;
		CulmulatedRecoilValueYaw += InterpRecoilTargetValue_Yaw;
	}
}

void AWeapon::RecoverRecoil(float DeltaTime, FWeaponRecoilParams* RecoilStruct)
{
	APlayerController* PlayerController = Cast<APlayerController>(Character->GetController());
	if (!PlayerController) return;

	if (!RecoilStruct) return;

	if (RecoilStruct->bIsRecoilRecoverAffectedByPlayerInput)
	{
		FVector2D PlayerLookInputVector2D = Character->GetPlayerLookInputVector();

		if (FMath::Sign(PlayerLookInputVector2D.Y) == FMath::Sign((CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch) * (-1)))
		{
			if (PlayerLookInputVector2D.Y >= 0)
			{
				RecoveredRecoilValuePitch += (-1) * FMath::Clamp(PlayerLookInputVector2D.Y, 0.f, (CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch) * (-1));
			}
			else
			{
				RecoveredRecoilValuePitch += (-1) * FMath::Clamp(PlayerLookInputVector2D.Y, (CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch) * (-1), 0.f);
			}
		}

		if (FMath::Sign(PlayerLookInputVector2D.X) == FMath::Sign((CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw) * (-1)))
		{
			if (PlayerLookInputVector2D.X >= 0)
			{
				RecoveredRecoilValueYaw += (-1) * FMath::Clamp(PlayerLookInputVector2D.X, 0.f, (CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw) * (-1));
			}
			else
			{
				RecoveredRecoilValueYaw += (-1) * FMath::Clamp(PlayerLookInputVector2D.X, (CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw) * (-1), 0.f);
			}
		}

		float InterpRecoilRecoverTargetValue_Pitch = FMath::FInterpTo(0.f, CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch, DeltaTime, RecoilStruct->RecoilRecoverSpeed);
		float InterpRecoilRecoverTargetValue_Yaw = FMath::FInterpTo(0.f, CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw, DeltaTime, RecoilStruct->RecoilRecoverSpeed);;

		PlayerController->AddPitchInput(-InterpRecoilRecoverTargetValue_Pitch);
		PlayerController->AddYawInput(-InterpRecoilRecoverTargetValue_Yaw);

		RecoveredRecoilValuePitch += InterpRecoilRecoverTargetValue_Pitch;
		RecoveredRecoilValueYaw += InterpRecoilRecoverTargetValue_Yaw;
	}
	else
	{
		float InterpRecoilRecoverTargetValue_Pitch = FMath::FInterpTo(0.f, CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch, DeltaTime, RecoilStruct->RecoilRecoverSpeed);
		float InterpRecoilRecoverTargetValue_Yaw = FMath::FInterpTo(0.f, CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw, DeltaTime, RecoilStruct->RecoilRecoverSpeed);

		PlayerController->AddPitchInput(-InterpRecoilRecoverTargetValue_Pitch);
		PlayerController->AddYawInput(-InterpRecoilRecoverTargetValue_Yaw);

		RecoveredRecoilValuePitch += InterpRecoilRecoverTargetValue_Pitch;
		RecoveredRecoilValueYaw += InterpRecoilRecoverTargetValue_Yaw;
	}

	if (FMath::Abs(CulmulatedRecoilValuePitch - RecoveredRecoilValuePitch) < KINDA_SMALL_NUMBER
		&& FMath::Abs(CulmulatedRecoilValueYaw - RecoveredRecoilValueYaw) < KINDA_SMALL_NUMBER)
	{
		//UE_LOG(LogTemp, Warning, TEXT("Recoil has been perfectly Recovered!!!"));

		TotalTargetRecoilValuePitch = 0.f;
		TotalTargetRecoilValueYaw = 0.f;

		CulmulatedRecoilValuePitch = 0.f;
		CulmulatedRecoilValueYaw = 0.f;

		RecoveredRecoilValuePitch = 0.f;
		RecoveredRecoilValueYaw = 0.f;

		bIsRecoiling = false;
	}
}

void AWeapon::UpdateRecoil(float DeltaTime)
{
	if (Character)
	{
		if (bIsRecoiling)
		{
			if (bIsZoomIn)
			{
				ApplyRecoil(DeltaTime, &ZoomRecoil);
				RecoverRecoil(DeltaTime, &ZoomRecoil);
			}
			else
			{
				ApplyRecoil(DeltaTime, CurrentRecoil);
				RecoverRecoil(DeltaTime, CurrentRecoil);
			}
		}
	}
}
#pragma endregion

#pragma region Recoil - Arm Animation
void AWeapon::AddArmRecoil(FArmRecoilParams* armrecoil)
{
	if (armrecoil != nullptr && CharacterAnimInstance && CharacterAnimInstance->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	{
		// Keep the source/DT struct untouched and give the animation interface a
		// persistent address even if the AnimBP stores the argument pointer.
		AdjustedArmRecoilForGrip = *armrecoil;
		if (IsOneHandedGripActive())
		{
			const float Multiplier = FMath::Max(1.0f, OneHandedArmRecoilMultiplier);
			AdjustedArmRecoilForGrip.Recoil_Rot *= Multiplier;
			AdjustedArmRecoilForGrip.Recoil_Vec *= Multiplier;
		}
		Cast<IWeaponInterface>(CharacterAnimInstance)->AddArmRecoil(&AdjustedArmRecoilForGrip);
	}
}

FArmRecoilParams* AWeapon::GetArmRecoilInfo()
{
	return &ArmRecoil_L;
}

FArmRecoilParams* AWeapon::GetArmRecoilInfo_Hand()
{
	return &ArmRecoil_Hand;
}

FArmRecoilParams* AWeapon::GetArmRecoilInfo_UpperArm()
{
	return &ArmRecoil_UpperArm;
}

FArmRecoilParams* AWeapon::GetArmRecoilInfo_LowerArm()
{
	return &ArmRecoil_LowerArm;
}
#pragma endregion

#pragma region Recoil - Skill Weapon
void AWeapon::AddSkillWeaponRecoil(FArmRecoilParams* armrecoil)
{
	if (armrecoil != nullptr && CharacterAnimInstance->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	{
		Cast<IWeaponInterface>(CharacterAnimInstance)->AddSkillWeaponRecoil(armrecoil);
	}
}
#pragma endregion

#pragma region Overheat
void AWeapon::AddOverheatValue()
{
	bIsOverheating = true;
	OverheatRecoverTimer = 0.f;

	TotalTargetOverheatValue += OverheatBaseIncrement; // TODO: �ѱ� �ɷ� ��� �ð� ��ŭ ����������
	TotalTargetOverheatValue = FMath::Clamp(TotalTargetOverheatValue, 0.f, MaxOverheatValue);
}

void AWeapon::ApplyOverheat(float DeltaTime)
{
	float InterpOverheatTargetValue = FMath::FInterpConstantTo(CurrentOverheatVaule, TotalTargetOverheatValue, DeltaTime, OverheatSpeed);
	CurrentOverheatVaule = InterpOverheatTargetValue;

	OverheatRecoverTimer += DeltaTime;
}

void AWeapon::RecoverOverheat(float DeltaTime)
{
	float InterpOverheatRecoverTargetValue = FMath::FInterpConstantTo(CurrentOverheatVaule, 0.f, DeltaTime, OverheatRecoverSpeed);
	CurrentOverheatVaule = InterpOverheatRecoverTargetValue;

	if (FMath::Abs(CurrentOverheatVaule) < 0.1f)
	{
		//UE_LOG(LogTemp, Error, TEXT("Overheat has been perfectly Recovered!!!"));

		TotalTargetOverheatValue = 0.f;
		CurrentOverheatVaule = 0.f;

		bIsOverheating = false;

		//TODO: Overheat UI ������Ʈ �ؾ���
	}
}

void AWeapon::UpdateOverheat(float DeltaTime)
{
	if (Character)
	{
		if (bIsOverheating)
		{
			if (DefaultSpread.SpreadRecoveryStartTime > SpreadRecoverTimer)
			{
				ApplyOverheat(DeltaTime);
			}
			else
			{
				RecoverOverheat(DeltaTime);
			}

			//TODO: Overheat UI Update
		}
	}
}
#pragma endregion


#pragma region Projectile Pool
void AWeapon::InitProjectiles(TSubclassOf<AProjectile> ProjectileClass, int32 NumObject)
{
	if (!ProjectileClass || NumObject <= 0) return;
	if (UWorld* World = GetWorld())
	{
		if (UObjectPoolSubsystem* Pool = World->GetSubsystem<UObjectPoolSubsystem>())
		{
			Pool->EnsurePoolCapacity(ProjectileClass, NumObject);
		}
	}
}

AProjectile* AWeapon::GetProjectileFromPool(TSubclassOf<AProjectile> ProjectileClass)
{
	return GetProjectileFromPool(ProjectileClass, GetActorLocation(), GetActorRotation());
}

AProjectile* AWeapon::GetProjectileFromPool(TSubclassOf<AProjectile> ProjectileClass, const FVector& Location, const FRotator& Rotation)
{
	UWorld* World = GetWorld();
	UObjectPoolSubsystem* Pool = World ? World->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	if (!IsValid(Pool) || !ProjectileClass) return nullptr;

	AProjectile* Projectile = Pool->SpawnFromPool(ProjectileClass, Location, Rotation);
	if (IsValid(Projectile))
	{
		Projectile->SetWeapon(this);
	}
	return Projectile;
}

void AWeapon::ReturnProjectile(AProjectile* Projectile)
{
	// Legacy callers can still return their own projectile; never return another weapon's lease.
	if (IsValid(Projectile) && Projectile->IsActiveInPool() && Projectile->IsOwnedByWeapon(this))
	{
		Projectile->DeactiveProjectile();
	}
}
#pragma endregion

#pragma region Projectile - Single Projectile Spread
void AWeapon::AddSpreadValue(FProjectileSpreadConfig* SpreadValue)
{
	if (!SpreadValue) return;

	bIsSpreading = true;
	SpreadRecoverTimer = 0.f;

	float RandSpreadValue = FMath::RandRange((SpreadValue->SpreadAmountBase) * SpreadValue->SpreadRangeMin, (SpreadValue->SpreadAmountBase) * SpreadValue->SpreadRangeMax);

	TotalTargetSpreadValue += RandSpreadValue;
	TotalTargetSpreadValue = FMath::Clamp(TotalTargetSpreadValue, 0.f, SpreadValue->MaxSpreadValue);
}

void AWeapon::ApplySpread(float DeltaTime, FProjectileSpreadConfig* SpreadValue)
{
	if (!SpreadValue) return;

	float InterpSpreadTargetValue = FMath::FInterpConstantTo(CurrentSpreadVaule, TotalTargetSpreadValue, DeltaTime, SpreadValue->SpreadSpeed);
	CurrentSpreadVaule = InterpSpreadTargetValue;

	SpreadRecoverTimer += DeltaTime;
}

void AWeapon::RecoverSpread(float DeltaTime, FProjectileSpreadConfig* SpreadValue)
{
	if (!SpreadValue) return;

	float InterpSpreadRecoverTargetValue = FMath::FInterpConstantTo(CurrentSpreadVaule, 0.f, DeltaTime, SpreadValue->SpreadRecoverSpeed);
	CurrentSpreadVaule = InterpSpreadRecoverTargetValue;

	if (FMath::Abs(CurrentSpreadVaule) < 0.1f)
	{
		//UE_LOG(LogTemp, Error, TEXT("Spread has been perfectly Recovered!!!"));

		TotalTargetSpreadValue = 0.f;
		CurrentSpreadVaule = 0.f;

		bIsSpreading = false;

		if (AimUIWidget)
		{
			AimUIWidget->ResetAimUISize();
		}
	}
}

void AWeapon::UpdateSpread(float DeltaTime)
{
	if (Character)
	{
		if (bIsSpreading)
		{
			if (bIsZoomIn)
			{
				if (ZoomSpread.SpreadRecoveryStartTime > SpreadRecoverTimer)
				{
					ApplySpread(DeltaTime, &ZoomSpread);
				}
				else
				{
					RecoverSpread(DeltaTime, &ZoomSpread);
				}
			}
			else
			{
				if (DefaultSpread.SpreadRecoveryStartTime > SpreadRecoverTimer)
				{
					ApplySpread(DeltaTime, &DefaultSpread);
				}
				else
				{
					RecoverSpread(DeltaTime, &DefaultSpread);
				}

				if (DefaultSpread.bEnableProjectileSpread || DefaultSpread.bEnableAimUISpread)
				{
					if (AimUIWidget)
					{
						AimUIWidget->ApplyAimUISpread(GetGripSpreadAngle(CurrentSpreadVaule));
					}
				}
			}
		}
	}
}

FVector AWeapon::GetRandomSpreadVector(FVector BaseDir)
{
	const FVector SpreadVector = UKismetMathLibrary::RandomUnitVectorInConeInDegrees(BaseDir.GetSafeNormal(), GetGripSpreadAngle(CurrentSpreadVaule));

	return SpreadVector;
}
#pragma endregion

#pragma region Camera
void AWeapon::StartCameraSettingChange(FWeaponCamConfig* CamSetting)
{
	bIsUsingPlayerCamFov = true;

	if (GetWorld()->GetTimerManager().IsTimerActive(CamSettingTimer))
	{
		GetWorld()->GetTimerManager().ClearTimer(CamSettingTimer);
	}

	//UpdateCameraSetting(GetWorld()->GetDeltaSeconds(), CamSetting);
}

void AWeapon::UpdateCameraSetting(float DeltaTime, FWeaponCamConfig* CamSetting)
{
	if (Character)
	{
		UCameraComponent* Camera = Character->GetCameraComponent();
		if (Camera)
		{
			FRotator NewCamRotation = FMath::RInterpTo(Camera->GetRelativeRotation(), CamSetting->CameraRelativeRotation, DeltaTime, CamSetting->CameraRelativeRotation_InterpSpeed_ToThisState);
			FVector NewCamLocation = FMath::VInterpTo(Camera->GetRelativeLocation(), CamSetting->CameraRelativeLocation, DeltaTime, CamSetting->CameraRelativeLocation_InterpSpeed_ToThisState);
			float NewCamFOV = FMath::FInterpTo(Camera->FieldOfView, CamSetting->FOV, DeltaTime, CamSetting->FOV_InterpSpeed_ToThisState);

			Camera->SetRelativeRotation(NewCamRotation);
			Camera->SetRelativeLocation(NewCamLocation);
			Camera->SetFieldOfView(NewCamFOV);

			FRotator CameraRelativeRotation_Error = CamSetting->CameraRelativeRotation - Camera->GetRelativeRotation();
			CameraRelativeRotation_Error.Normalize();

			//if (CameraRelativeRotation_Error.IsNearlyZero()
			//	&& FVector::Dist(CamSetting->CameraRelativeLocation, Camera->GetRelativeLocation()) < 0.01
			//	//&& FMath::Abs(CamSetting->FOV - Camera->FieldOfView) < KINDA_SMALL_NUMBER
			//	&& FMath::Abs(CamSetting->FOV - Camera->FieldOfView) < 0.05)
			//{
			//	StopCameraSettingChange();
			//}
			if (FVector::Dist(CamSetting->CameraRelativeLocation, Camera->GetRelativeLocation()) < 0.01
				&& FMath::Abs(CamSetting->FOV - Camera->FieldOfView) < 0.01)
			{
				StopCameraSettingChange();
			}
			else
			{
				float DeltaSecond = GetWorld()->GetDeltaSeconds();
				GetWorld()->GetTimerManager().SetTimer(CamSettingTimer, FTimerDelegate::CreateWeakLambda(this, [this, DeltaSecond, CamSetting]() {UpdateCameraSetting(DeltaSecond, CamSetting); }), DeltaSecond, false);
			}
		}
	}
}

void AWeapon::StopCameraSettingChange()
{
	bIsUsingPlayerCamFov = false;
	//UE_LOG(LogTemp, Error, TEXT("Modifying Cam Setting is Completed!!!"));
}

void AWeapon::ForceStopCamModification()
{
	bIsUsingPlayerCamFov = false;

	if (GetWorld()->GetTimerManager().IsTimerActive(CamSettingTimer))
	{
		GetWorld()->GetTimerManager().ClearTimer(CamSettingTimer);
	}
}
#pragma endregion

#pragma region CameraShake
void AWeapon::ApplyCameraShake(TSubclassOf<UWeaponCamShakeBase> CamShakeClass, float Scale)
{
	if (!IsValid(Character) || Character->IsDead() || !CamShakeClass) return;
	if (UPlayerCameraComponent* CameraController = Character->GetPlayerCameraComponent(); IsValid(CameraController))
		CameraController->RequestCameraShake(TSubclassOf<UCameraShakeBase>(CamShakeClass.Get()), Scale);
}

#pragma endregion


void AWeapon::OnGameplayItemInputBlockChanged(bool bBlocked)
{
	using EState = EWeaponStateType;
	if (!bBlocked)
	{
		if (CurrentState == EState::WeaponStateType_Idle && IsValid(Character)) AutoReload();
		return;
	}

	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		for (FTimerHandle* Handle : { &SingleShotTimer, &BurstShotTimer, &FullAutoShotTimer, &ChargingTimer, &ReloadingTimer })
			Timers.ClearTimer(*Handle);
	}
	BufferedFireRequest.Reset();
	bFireInputDuringReload = false;
	BurstShotFired = 0;
	ElapsedChargeTime = 0.f;
	if (CurrentState == EState::WeaponStateType_Charging)
	{
		DestroyChargeEffect();
		StopWeaponSound();
	}
	if (CurrentState == EState::WeaponStateType_Reloading || CurrentState == EState::WeaponStateType_PumpActionReloading)
	{
		// Stop only this weapon's reload montages; rounds already committed stay committed.
		if (IsValid(CharacterAnimInstance) && IsValid(AM_Reload_Character))
			CharacterAnimInstance->Montage_Stop(0.f, AM_Reload_Character);
		if (IsValid(WeaponAnimInstance) && IsValid(AM_Reload_Weapon))
			WeaponAnimInstance->Montage_Stop(0.f, AM_Reload_Weapon);
	}
	if (bIsZoomIn && IsValid(Character)) ZoomOut();
	if (CurrentState == EState::WeaponStateType_Firing ||
		CurrentState == EState::WeaponStateType_FullAutoFiring ||
		CurrentState == EState::WeaponStateType_Charging ||
		CurrentState == EState::WeaponStateType_Reloading ||
		CurrentState == EState::WeaponStateType_PumpActionReloading)
	{
		// Do NOT call StopCharge: it actually fires. AutoReload is gated while the UI is open.
		SetState(EState::WeaponStateType_Idle);
	}
}
