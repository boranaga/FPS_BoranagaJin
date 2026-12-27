#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Items/Weapons/WeaponCamShakeBase.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableTrajectoryIndicator.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Animations/PlayerCharacterAnimInstance.h"
#include "TimerManager.h"
#include "Engine/LocalPlayer.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "PlayerUISubsystem.h"
#include "ObjectPoolSubsystem.h"

#include "UI/AmmoCounterWidget.h"
#include "UI/WeaponAimUIWidget.h"

#include "Data/ThrowableWeaponPrimaryDataAsset.h"
#include "Data/ThrowableWeaponData.h"

#include "Engine/StreamableManager.h"
#include "Engine/AssetManager.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Camera/CameraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraComponent.h"
#include "Perception/AISense_Hearing.h"
#include "Kismet/GameplayStatics.h"
#include "Components/SphereComponent.h"
#include "CollisionQueryParams.h"

AThrowableWeapon::AThrowableWeapon()
{
	PrimaryActorTick.bCanEverTick = true;

	MuzzlePoint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Muzzle"));
	MuzzlePoint->SetupAttachment(GetRootComponent(), FName(TEXT("Muzzle")));
	MuzzlePoint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MuzzlePoint->SetCollisionObjectType(ECC_GameTraceChannel5); //Weapon
	MuzzlePoint->SetCollisionResponseToAllChannels(ECR_Ignore);

	HandMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HandMesh"));
	HandMesh->SetupAttachment(MuzzlePoint);
	HandMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HandMesh->SetCastShadow(false);
	HandMesh->SetVisibility(false);

	//---------------------------------------------------------------------------------

	bIsWeapon = true;
	bIsStackable = false;
	SetItemNum(1);
}

void AThrowableWeapon::BeginPlay()
{
	Super::BeginPlay();

	SetState(EThrowableWeaponStateType::Idle);
	SetActorTickEnabled(false);

	if (MuzzlePoint)
	{
		FAttachmentTransformRules AttachmentRules(EAttachmentRule::KeepRelative, true);
		MuzzlePoint->AttachToComponent(GetRootComponent(), AttachmentRules);
	}
}

void AThrowableWeapon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Defensive fallback if an active item was changed during UI activation.
	if ((IsAiming() || IsFiring() || CurrentState == EThrowableWeaponStateType::Charging ||
		CurrentState == EThrowableWeaponStateType::Reloading) && IsGameplayItemInputBlocked())
	{
		OnGameplayItemInputBlockChanged(true);
	}
	UpdateState(DeltaSeconds);
	UpdateHandMesh();
}

void AThrowableWeapon::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTrajectoryPreview();

	if (IsValid(TrajectoryIndicator))
	{
		TrajectoryIndicator->Destroy();
		TrajectoryIndicator = nullptr;
	}
	if (EndPlayReason == EEndPlayReason::Destroyed) ReleaseUI();

	Super::EndPlay(EndPlayReason);
}

void AThrowableWeapon::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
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
	TotalAmmo = FMath::Clamp(GetClass()->GetDefaultObject<AThrowableWeapon>()->TotalAmmo, 0, FMath::Max(0, MaxAmmo)); // Pickup/save may override.
	if (bWasInitialized)
	{
		InitUI();
		RefreshAmmoUI(false);
		return;
	}
	bWasInitialized = true;
	LoadItemData();

	if (Character)
	{
		CharacterAnimInstance = Character->GetArmMesh()->GetAnimInstance();
		//InitializeCamera(Character);
		LoadData();
	}

	CharacterController = Cast<APlayerController>(Character->GetController());
	if (CharacterController)
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(CharacterController->GetLocalPlayer()))
		{
			// Set the priority of the mapping to 1, so that it overrides the Jump action with the Fire action when using touch input
			Subsystem->AddMappingContext(InputMappingContext, 1);
		}
	}

	if (MuzzlePoint)
	{
		FAttachmentTransformRules AttachmentRules(EAttachmentRule::KeepRelative, true);
		MuzzlePoint->AttachToComponent(GetRootComponent(), AttachmentRules);
	}

	TotalAmmo = FMath::Clamp(TotalAmmo, 0, MaxAmmo);
	InitUI();

	InitProjectiles(FireData.ProjectileClass, 5);
}

void AThrowableWeapon::InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	AThrowableWeapon::InitItem(NewCharacter, PickUpActor);
}

void AThrowableWeapon::InitCam(ACharacterPlayer* TargetCharacter)
{
}

void AThrowableWeapon::InitUI()
{
	if (!IsValid(Character)) return;
	CharacterController = Cast<APlayerController>(Character->GetController());
	if (!IsValid(CharacterController) || !CharacterController->GetLocalPlayer()) return;
	UPlayerUISubsystem* UISubsystem = CharacterController->GetLocalPlayer()->GetSubsystem<UPlayerUISubsystem>();
	if (!IsValid(UISubsystem)) { return; }

	if (AimUIWidgetClass && !IsValid(AimUIWidget))
	{
		AimUIWidget = UISubsystem->CreateAndRegisterWidget(AimUIWidgetClass);
		if (IsValid(AimUIWidget)) AimUIWidget->SetVisibility(ESlateVisibility::Hidden);
	}

	if (IsValid(AimUIWidget) && !AimUIWidget->IsInViewport())
		UISubsystem->RegisterUIWidget(AimUIWidget);

	if (AmmoCounterWidgetClass && !IsValid(AmmoCounterWidget))
	{
		AmmoCounterWidget = UISubsystem->CreateAndRegisterWidget(AmmoCounterWidgetClass);
		if (AmmoCounterWidget)
		{
			//TODO: ThrowableWeapon ���� AmmoCounter Widget �����
			AmmoCounterWidget->UpdateTotalAmmo(TotalAmmo);
			AmmoCounterWidget->SetVisibility(ESlateVisibility::Hidden);
		}
	}
	if (IsValid(AmmoCounterWidget) && !AmmoCounterWidget->IsInViewport())
		UISubsystem->RegisterUIWidget(AmmoCounterWidget);
}

void AThrowableWeapon::ReleaseUI()
{
	// UI 서브시스템이 위젯을 보관하므로, 무기가 제거될 때 함께 해제하지 않으면 계속 쌓인다.
	for (UBaseUIWidget* Widget : { static_cast<UBaseUIWidget*>(AimUIWidget), static_cast<UBaseUIWidget*>(AmmoCounterWidget) })
	{
		const ULocalPlayer* LocalPlayer = IsValid(Widget) ? Widget->GetOwningLocalPlayer() : nullptr;
		if (UPlayerUISubsystem* UISubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr)
			UISubsystem->UnregisterUIWidget(Widget);
	}
	AimUIWidget = nullptr;
	AmmoCounterWidget = nullptr;
}

void AThrowableWeapon::LoadData()
{
	if (WeaponDataTable.IsNull() || WeaponRowName.IsNone()) return;
	LoadedWeaponTable = WeaponDataTable.LoadSynchronous();
	if (!LoadedWeaponTable) return;

	FThrowableWeaponData* WeaponData = LoadedWeaponTable->FindRow<FThrowableWeaponData>(WeaponRowName, TEXT("LoadWeaponData"));
	if (!WeaponData) return;
	if (!WeaponData->ThrowableWeaponPDA.IsValid()) return;

	UAssetManager& AM = UAssetManager::Get();

	TSharedPtr<FStreamableHandle> H = AM.LoadPrimaryAsset(WeaponData->ThrowableWeaponPDA);
	if (H.IsValid()) { H->WaitUntilComplete(); }

	auto* Obj = UAssetManager::Get().GetPrimaryAssetObject(WeaponData->ThrowableWeaponPDA);
	UThrowableWeaponPrimaryDataAsset* Def = Cast<UThrowableWeaponPrimaryDataAsset>(Obj);
	if (!Def) return;

	FireData.ProjectileClass = Def->ProjectileClass.LoadSynchronous();

	TArray<FSoftObjectPath> Paths;
	auto Push = [&Paths](const FSoftObjectPath& P) {if (P.IsValid()) Paths.Add(P); };

	// <Effects>
	Push(Def->FireEffect.ToSoftObjectPath());
	Push(Def->ChargeEffect.ToSoftObjectPath());

	// <Sound>
	Push(Def->FireSound.ToSoftObjectPath());
	Push(Def->ChargeSound.ToSoftObjectPath());

	if (Paths.Num() > 0)
	{
		auto& SM = UAssetManager::GetStreamableManager();
		TWeakObjectPtr <AThrowableWeapon > WeakThis(this);

		WeaponAssetsHandle = SM.RequestAsyncLoad(
			Paths,
			FStreamableDelegate::CreateWeakLambda(this, [this, WeakThis, Def]() {
				if (!WeakThis.IsValid()) return;

				FireData.MuzzleFireEffect = Def->FireEffect.Get();
				ChargeEffect = Def->ChargeEffect.Get();
				FireData.FireSound = Def->FireSound.Get();
				ChargeSound = Def->ChargeSound.Get();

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

	// <Effect>
	ChargeEffectLocation = WeaponData->ChargeEffectLocation;
	ChargeEffectRotation = WeaponData->ChargeEffectRotation;
	ChargeEffenctScale = WeaponData->ChargeEffenctScale;

	// <Reload>
	ReloadingTime = WeaponData->ReloadingTime;
	MaxAmmo = FMath::Max(0, WeaponData->MaxAmmo);
	FireData.AmmoCost = WeaponData->AmmoConsumedPerShot;

	// <HitScan>
	bIsHitScan = WeaponData->bIsHitScan;

	// <SingleShot>
	SingleShotDelay = WeaponData->SingleShotDelay;

	// <BurstShot>
	BurstShotDelay = WeaponData->BurstShotDelay;
	BurstShotFireRate = WeaponData->BurstShotFireRate;
	BurstShotCount = WeaponData->BurstShotCount;

	// <Animation>
	RightHandSocketTransform_Default = WeaponData->RightHandSocketTransform_Idle;
	RightHandSocketTransform_Crouch = WeaponData->RightHandSocketTransform_Crouch;
	RightHandSocketTransform_Aim_Default = WeaponData->RightHandSocketTransform_Aim_Idle;
	RightHandSocketTransform_Aim_Crouch = WeaponData->RightHandSocketTransform_Aim_Crouch;

	// <Camera Shake>
	ChargingCameraShakeClass = WeaponData->ChargingCameraShakeClass;

	FireData.CamShake = WeaponData->FiringCameraShakeClass;

	// <Charging>
	bAutoFireAtMaxChargeTime = WeaponData->bAutoFireAtMaxChargeTime;
	ChargeTimeThreshold = WeaponData->ChargeTimeThreshold;
	MaxChargeTime = WeaponData->MaxChargeTime;
	ChargingAdditionalDamageBase = WeaponData->ChargingAdditionalDamageBase;

	// <Penetration>
	MaxPenetrableObjectsNum = WeaponData->MaxPenetrableObjectsNum;

	// <Throw>
	ThrowReleaseDelay = WeaponData->ThrowReleaseDelay;
	ThrowAnimationDuration = WeaponData->ThrowAnimationDuration;
	UpwardThrowStrength = WeaponData->UpwardThrowStrength;
	UpwardPitchOffset = WeaponData->UpwardPitchOffset;
	DownwardThrowStrength = WeaponData->DownwardThrowStrength;
	DownwardPitchOffset = WeaponData->DownwardPitchOffset;
}

void AThrowableWeapon::LoadDataPost()
{
	if (WeaponDataTable.IsNull() || WeaponRowName.IsNone()) return;
	LoadedWeaponTable = WeaponDataTable.LoadSynchronous();
	if (!LoadedWeaponTable) return;

	FThrowableWeaponData* WeaponData = LoadedWeaponTable->FindRow<FThrowableWeaponData>(WeaponRowName, TEXT("LoadWeaponData"));
	if (!WeaponData) return;
	if (!WeaponData->ThrowableWeaponPDA.IsValid()) return;

	UAssetManager& AM = UAssetManager::Get();

	TSharedPtr<FStreamableHandle> H = AM.LoadPrimaryAsset(WeaponData->ThrowableWeaponPDA);
	if (H.IsValid()) { H->WaitUntilComplete(); }

	auto* Obj = UAssetManager::Get().GetPrimaryAssetObject(WeaponData->ThrowableWeaponPDA);
	UThrowableWeaponPrimaryDataAsset* Def = Cast<UThrowableWeaponPrimaryDataAsset>(Obj);
	if (!Def) return;

	FireData.ProjectileClass = Def->ProjectileClass.LoadSynchronous();

	TArray<FSoftObjectPath> Paths;
	auto Push = [&Paths](const FSoftObjectPath& P) {if (P.IsValid()) Paths.Add(P); };

	// <Effects>
	Push(Def->FireEffect.ToSoftObjectPath());
	Push(Def->ChargeEffect.ToSoftObjectPath());

	// <Sound>
	Push(Def->FireSound.ToSoftObjectPath());
	Push(Def->ChargeSound.ToSoftObjectPath());

	if (Paths.Num() > 0)
	{
		auto& SM = UAssetManager::GetStreamableManager();
		TWeakObjectPtr <AThrowableWeapon > WeakThis(this);

		WeaponAssetsHandle = SM.RequestAsyncLoad(
			Paths,
			FStreamableDelegate::CreateWeakLambda(this, [this, WeakThis, Def]() {
				if (!WeakThis.IsValid()) return;

				FireData.MuzzleFireEffect = Def->FireEffect.Get();
				ChargeEffect = Def->ChargeEffect.Get();
				FireData.FireSound = Def->FireSound.Get();
				ChargeSound = Def->ChargeSound.Get();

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

	// <Effect>
	ChargeEffectLocation = WeaponData->ChargeEffectLocation;
	ChargeEffectRotation = WeaponData->ChargeEffectRotation;
	ChargeEffenctScale = WeaponData->ChargeEffenctScale;

	// <Reload>
	ReloadingTime = WeaponData->ReloadingTime;
	MaxAmmo = FMath::Max(0, WeaponData->MaxAmmo);
	FireData.AmmoCost = WeaponData->AmmoConsumedPerShot;

	// <HitScan>
	bIsHitScan = WeaponData->bIsHitScan;

	// <SingleShot>
	SingleShotDelay = WeaponData->SingleShotDelay;

	// <BurstShot>
	BurstShotDelay = WeaponData->BurstShotDelay;
	BurstShotFireRate = WeaponData->BurstShotFireRate;
	BurstShotCount = WeaponData->BurstShotCount;

	// <Animation>
	RightHandSocketTransform_Default = WeaponData->RightHandSocketTransform_Idle;
	RightHandSocketTransform_Crouch = WeaponData->RightHandSocketTransform_Crouch;
	RightHandSocketTransform_Aim_Default = WeaponData->RightHandSocketTransform_Aim_Idle;
	RightHandSocketTransform_Aim_Crouch = WeaponData->RightHandSocketTransform_Aim_Crouch;

	// <Camera Shake>
	ChargingCameraShakeClass = WeaponData->ChargingCameraShakeClass;

	FireData.CamShake = WeaponData->FiringCameraShakeClass;

	// <Charging>
	bAutoFireAtMaxChargeTime = WeaponData->bAutoFireAtMaxChargeTime;
	ChargeTimeThreshold = WeaponData->ChargeTimeThreshold;
	MaxChargeTime = WeaponData->MaxChargeTime;
	ChargingAdditionalDamageBase = WeaponData->ChargingAdditionalDamageBase;

	// <Penetration>
	MaxPenetrableObjectsNum = WeaponData->MaxPenetrableObjectsNum;


	// <Throw>
	ThrowReleaseDelay = WeaponData->ThrowReleaseDelay;
	ThrowAnimationDuration = WeaponData->ThrowAnimationDuration;
	UpwardThrowStrength = WeaponData->UpwardThrowStrength;
	UpwardPitchOffset = WeaponData->UpwardPitchOffset;
	DownwardThrowStrength = WeaponData->DownwardThrowStrength;
	DownwardPitchOffset = WeaponData->DownwardPitchOffset;
}

void AThrowableWeapon::OnActivateFromPool()
{
	Super::OnActivateFromPool();
	// 풀은 꺼낸 액터의 Tick을 켠다. 손에 들기 전에는 필요하지 않다.
	SetActorTickEnabled(false);
}

bool AThrowableWeapon::IsBusy() const
{
	return CurrentState != EThrowableWeaponStateType::Idle && CurrentState != EThrowableWeaponStateType::Unequiped;
}

bool AThrowableWeapon::CanBeUnequipped() const
{
	// 던지는 동작이 시작되면 끝날 때까지 교체하지 않는다.
	return CurrentState != EThrowableWeaponStateType::Firing && CurrentState != EThrowableWeaponStateType::Charging;
}

bool AThrowableWeapon::IsEquipFinished() const
{
	return CurrentState != EThrowableWeaponStateType::None && CurrentState != EThrowableWeaponStateType::Switching &&
		CurrentState != EThrowableWeaponStateType::Unequiped;
}

void AThrowableWeapon::OnDeactivateToPool()
{
	CancelPendingThrow(); // Always clear pending release/sequence state before pool reuse.
	if (UWorld* World = GetWorld())
	{
		auto& Timers = World->GetTimerManager();
		for (FTimerHandle* Handle : { &SwitchingTimer, &ReloadingTimer, &SingleShotTimer, &BurstShotTimer, &ChargingTimer, &FuseTimerHandle })
			Timers.ClearTimer(*Handle);
	}
	ResetInputActionBinding();
	StopTrajectoryPreview();
	ActivateAimUIWidget(false);
	ActivateAmmoCounterWidget(false);
	DestroyChargeEffect();
	DetachItemFromPlayer();
	CurrentState = EThrowableWeaponStateType::Unequiped;
	UpdateHandMesh();
	BurstShotFired = 0;
	ElapsedChargeTime = 0.f;
	CharacterAnimInstance = nullptr;
	CharacterController = nullptr;
	Character = nullptr;
	ItemPickUp = nullptr;
	Super::OnDeactivateToPool();
}

void AThrowableWeapon::OnItemStateRestored()
{
	Super::OnItemStateRestored();
	SetItemNum(1);
	bIsWeapon = true;
	bIsStackable = false;
	TotalAmmo = FMath::Clamp(TotalAmmo, 0, FMath::Max(0, MaxAmmo));
	// The inventory may still be staging this item. Do not broadcast before commit.
	RefreshAmmoUI(false);
}

bool AThrowableWeapon::AttachItemToPlayer(ACharacterPlayer* TargetCharacter)
{
	Character = TargetCharacter;
	if (Character == nullptr) { return false; }

	FAttachmentTransformRules AttachmentRules(EAttachmentRule::SnapToTarget, true);

	if (WeaponSocketName.IsNone())
	{
		AttachToComponent(Character->GetArmMesh(), AttachmentRules, FName(TEXT("Gun")));
	}
	else
	{
		AttachToComponent(Character->GetArmMesh(), AttachmentRules, WeaponSocketName);
	}

	return true;
}

void AThrowableWeapon::DetachItemFromPlayer()
{
	if (Character == nullptr) { return; }
	else
	{
		//ActivateCrosshairWidget(false);
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
}

void AThrowableWeapon::Equip(ACharacterPlayer* TargetCharacter)
{
	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::Equip(ACharacterPlayer* TargetCharacter)"));

	if (CurrentState == EThrowableWeaponStateType::Reloading)
	{
		CancelReload();
	}
	else if (CurrentState == EThrowableWeaponStateType::Firing)
	{
		BurstShotFired = 0;
		GetWorld()->GetTimerManager().ClearTimer(SingleShotTimer);
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}

	SetActorTickEnabled(true);
	SetState(EThrowableWeaponStateType::Switching);

	AttachItemToPlayer(TargetCharacter);
	InitHandMesh();

	//---------------------------------------------
	// Set Up Widget UI Class
	ActivateAimUIWidget(false);
	ActivateAmmoCounterWidget(true);

	//GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, [this, TargetCharacter, bEquip]() {EndWeaponSwitch(TargetCharacter, bEquip); }, WeaponSwitchingRate, false);
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, TargetCharacter]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->OnEquipEnded(TargetCharacter);
			}

		}), WeaponSwitchingRate, false);

	StartAnimation(AM_Equip_Character, WeaponSwitchingRate);
}

void AThrowableWeapon::Unequip(ACharacterPlayer* TargetCharacter)
{
	//if (bThrowInProgress)
	//{
	//	CancelPendingThrow();
	//}

	//---------------------------------

	if (CurrentState == EThrowableWeaponStateType::Reloading)
	{
		CancelReload();
	}
	else if (CurrentState == EThrowableWeaponStateType::Firing)
	{
		CancelPendingThrow();

		BurstShotFired = 0;
		GetWorld()->GetTimerManager().ClearTimer(SingleShotTimer);
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}

	SetState(EThrowableWeaponStateType::Switching);

	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [this, TargetCharacter]()
		{
			OnUnequipEnded(TargetCharacter);
		}), WeaponSwitchingRate, false);
	StartAnimation(AM_Unequip_Character, WeaponSwitchingRate);
	HoldMontageAtEnd(CharacterAnimInstance, AM_Unequip_Character);
}

void AThrowableWeapon::OnEquipEnded(ACharacterPlayer* TargetCharacter)
{
	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::OnEquipEnded(ACharacterPlayer* TargetCharacter) 1"));

	if (!TargetCharacter) { return; }

	SetInputActionBinding();
	SetState(EThrowableWeaponStateType::Idle);

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::OnEquipEnded(ACharacterPlayer* TargetCharacter) 2"));
}

void AThrowableWeapon::OnUnequipEnded(ACharacterPlayer* TargetCharacter)
{
	if (!TargetCharacter) { return; }

	ResetInputActionBinding();
	DetachWeaponFromPlayer();
	SetState(EThrowableWeaponStateType::Unequiped);
	SetActorTickEnabled(false);
	if (UInventorySystemComponent* InventorySystem = TargetCharacter->GetInventorySystemComponent())
	{
		InventorySystem->HandleItemUnequipped(this);
	}
}

void AThrowableWeapon::DetachWeaponFromPlayer()
{
	if (Character == nullptr)
	{
		return;
	}
	else
	{
		//ActivateCrosshairWidget(false);
		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	}
}

void AThrowableWeapon::SetState(EThrowableWeaponStateType NewState)
{
	if (IsGameplayItemInputBlocked() &&
		(NewState == EThrowableWeaponStateType::Aiming ||
			NewState == EThrowableWeaponStateType::Firing ||
			NewState == EThrowableWeaponStateType::Charging ||
			NewState == EThrowableWeaponStateType::Reloading)) return;
	if (CurrentState == NewState) { return; }
	ExitState(CurrentState);
	CurrentState = NewState;
	EnterState(CurrentState);
	UpdateHandMesh();
}

void AThrowableWeapon::StartAim()
{
	if (IsGameplayItemInputBlocked()) return;
	//TODO: Def
}

void AThrowableWeapon::StopAim()
{
	//TODO: Def
}

void AThrowableWeapon::Throw(const FVector& BaseThrowDirection)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState != EThrowableWeaponStateType::Firing) return;
	//if (CurrentState == EThrowableWeaponStateType::Firing)
	//{
	//	return;
	//}


	if (!HasAmmo(FireData.AmmoCost) || BaseThrowDirection.ContainsNaN() || BaseThrowDirection.IsNearlyZero())
	{
		SetState(EThrowableWeaponStateType::Idle);
		return;
	}

	UWorld* World = GetWorld();

	if (!IsValid(World))
	{
		SetState(EThrowableWeaponStateType::Idle);
		return;
	}

	PendingFireMode = CurrentFireMode;
	PendingThrowDirection = CalculateThrowDirection(BaseThrowDirection, PendingFireMode);

	// Preserve the same origin used by the aiming trajectory, even though the hand
	// moves while the delayed throw montage is being played.
	bPendingThrowStartLocationValid = IsValid(MuzzlePoint);
	PendingThrowStartLocation = bPendingThrowStartLocationValid
		? MuzzlePoint->GetComponentLocation()
		: FVector::ZeroVector;

	PlayThrowAnimation();
	if (IsGameplayItemInputBlocked() || CurrentState != EThrowableWeaponStateType::Firing) return;

	const float ActualReleaseDelay = FMath::Clamp(ThrowReleaseDelay, 0.f, ThrowAnimationDuration);

	if (ActualReleaseDelay <= KINDA_SMALL_NUMBER)
	{
		ExecuteThrow();
		if (IsGameplayItemInputBlocked() || CurrentState != EThrowableWeaponStateType::Firing) return;
	}
	else
	{
		World->GetTimerManager().SetTimer(
			ThrowReleaseTimerHandle,
			this,
			&AThrowableWeapon::ExecuteThrow,
			ActualReleaseDelay,
			false
		);
	}

	if (ThrowAnimationDuration <= KINDA_SMALL_NUMBER)
	{
		FinishThrowSequence();
	}
	else
	{
		World->GetTimerManager().SetTimer(
			ThrowSequenceTimerHandle,
			this,
			&AThrowableWeapon::FinishThrowSequence,
			ThrowAnimationDuration,
			false
		);
	}

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::Throw(const FVector& BaseThrowDirection)"));
}

void AThrowableWeapon::ToggleFireMode()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Firing)
	{
		return;
	}

	if (CurrentState == EThrowableWeaponStateType::Switching ||
		CurrentState == EThrowableWeaponStateType::Reloading ||
		CurrentState == EThrowableWeaponStateType::Unequiped)
	{
		return;
	}

	switch (CurrentFireMode)
	{
	case EThrowableWeaponFireMode::Upward:
		SetFireMode(EThrowableWeaponFireMode::Downward);

		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::ToggleFireMode() -> Downward"));
		break;

	case EThrowableWeaponFireMode::Downward:
		SetFireMode(EThrowableWeaponFireMode::Upward);

		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::ToggleFireMode() -> Upward"));
		break;

	default:
		SetFireMode(EThrowableWeaponFireMode::Upward);
		break;
	}
}

void AThrowableWeapon::SetFireMode(EThrowableWeaponFireMode NewFireMode)
{
	if (IsGameplayItemInputBlocked()) return;
	if (NewFireMode == EThrowableWeaponFireMode::None)
	{
		return;
	}

	if (CurrentFireMode == NewFireMode)
	{
		return;
	}

	CurrentFireMode = NewFireMode;

	if (CurrentState == EThrowableWeaponStateType::Aiming)
	{
		UpdateTrajectoryPreview();
		TrajectoryRefreshAccumulator = 0.f;
	}

	if (AimUIWidget)
	{
		AimUIWidget->SetThrowableFireMode(CurrentFireMode);
	}


	UE_LOG(LogTemp, Log, TEXT("Throwable FireMode changed: %s"), *UEnum::GetValueAsString(CurrentFireMode));
}

void AThrowableWeapon::ExecuteThrow()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState != EThrowableWeaponStateType::Firing || PendingFireMode == EThrowableWeaponFireMode::None)
	{
		return;
	}

	const float ThrowSpeed = GetThrowStrength(PendingFireMode);

	// The throw goes where the player looks now and starts where the hand opens, as the trajectory preview shows it.
	const UCameraComponent* Camera = IsValid(Character) ? Character->GetCameraComponent() : nullptr;
	const AThrowableWeaponProjectile* ProjectileCDO = FireData.ProjectileClass ? FireData.ProjectileClass.GetDefaultObject() : nullptr;
	if (GetThrowMotion() && IsValid(Camera) && IsValid(ProjectileCDO))
	{
		FThrowableProjectileTrajectoryPhysics Physics;
		ProjectileCDO->GetTrajectoryPhysics(Physics);
		PendingThrowDirection = CalculateThrowDirection(Camera->GetForwardVector(), PendingFireMode);
		PendingThrowStartLocation = GetLaunchLocation(Physics);
		bPendingThrowStartLocationValid = true;
	}

	PendingFireMode = EThrowableWeaponFireMode::None; // Commit this release only once.

	FireSingleProjectile(&FireData, PendingThrowDirection, ThrowSpeed);
	UpdateHandMesh();

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::ExecuteThrow()"));
}

void AThrowableWeapon::FinishThrowSequence()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(
			ThrowReleaseTimerHandle
		);

		World->GetTimerManager().ClearTimer(
			ThrowSequenceTimerHandle
		);
	}

	PendingThrowDirection = FVector::ForwardVector;
	PendingFireMode = EThrowableWeaponFireMode::None;
	bPendingThrowStartLocationValid = false;
	ActiveThrowMontage = nullptr;

	if (CurrentState == EThrowableWeaponStateType::Firing)
	{
		SetState(EThrowableWeaponStateType::Idle);
	}

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::FinishThrowSequence()"));
}

void AThrowableWeapon::PlayThrowAnimation()
{
	if (GetThrowMotion()) return; // UPlayerCharacterAnimInstance::UpdateThrowPose moves the arms.

	if (!IsValid(CharacterAnimInstance))
	{
		return;
	}

	UAnimMontage* ThrowMontage =
		GetThrowMontage();

	if (!IsValid(ThrowMontage))
	{
		return;
	}

	const float PlayRate =
		CalculateThrowAnimationPlayRate(
			ThrowMontage
		);

	ActiveThrowMontage = ThrowMontage;
	CharacterAnimInstance->Montage_Play(
		ThrowMontage,
		PlayRate
	);
}

void AThrowableWeapon::CancelPendingThrow()
{
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		Timers.ClearTimer(ThrowReleaseTimerHandle);
		Timers.ClearTimer(ThrowSequenceTimerHandle);
	}

	// PendingFireMode is None after a committed release, but its montage can still be playing.
	UAnimMontage* ThrowMontage = ActiveThrowMontage.Get();
	if (!IsValid(ThrowMontage)) ThrowMontage = GetThrowMontage();
	ActiveThrowMontage = nullptr;
	PendingThrowDirection = FVector::ForwardVector;
	PendingFireMode = EThrowableWeaponFireMode::None;
	PendingThrowStartLocation = FVector::ZeroVector;
	bPendingThrowStartLocationValid = false;

	if (IsValid(CharacterAnimInstance) && IsValid(ThrowMontage))
	{
		CharacterAnimInstance->Montage_Stop(0.1f, ThrowMontage);
	}
}

UAnimMontage* AThrowableWeapon::GetThrowMontage() const
{
	switch (PendingFireMode)
	{
	case EThrowableWeaponFireMode::Upward:
		return AM_Throw_Up_Character;

	case EThrowableWeaponFireMode::Downward:
		return AM_Throw_Down_Character;

	default:
		return nullptr;
	}
}

float AThrowableWeapon::CalculateThrowAnimationPlayRate(
	UAnimMontage* Montage) const
{
	if (!IsValid(Montage))
	{
		return 1.f;
	}

	if (ThrowAnimationDuration <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	const float OriginalDuration =
		Montage->GetPlayLength();

	if (OriginalDuration <= KINDA_SMALL_NUMBER)
	{
		return 1.f;
	}

	return
		OriginalDuration /
		ThrowAnimationDuration;
}

FVector AThrowableWeapon::CalculateThrowDirection(const FVector& BaseDirection, EThrowableWeaponFireMode FireMode) const
{
	if (BaseDirection.IsNearlyZero())
	{
		return FVector::ForwardVector;
	}

	FRotator ThrowRotation =
		BaseDirection.GetSafeNormal().Rotation();

	switch (FireMode)
	{
	case EThrowableWeaponFireMode::Upward:

		ThrowRotation.Pitch += UpwardPitchOffset;
		break;

	case EThrowableWeaponFireMode::Downward:

		ThrowRotation.Pitch += DownwardPitchOffset;
		break;

	default:

		break;
	}

	return ThrowRotation.Vector().GetSafeNormal();
}

float AThrowableWeapon::GetThrowStrength(EThrowableWeaponFireMode FireMode) const
{
	switch (FireMode)
	{
	case EThrowableWeaponFireMode::Upward:
		return UpwardThrowStrength;

	case EThrowableWeaponFireMode::Downward:
		return DownwardThrowStrength;

	default:
		return UpwardThrowStrength;
	}
}


#pragma region ThrowMotion
const FThrowMotionSettings* AThrowableWeapon::GetThrowMotion() const
{
	const UPlayerCharacterAnimInstance* Arms = Cast<UPlayerCharacterAnimInstance>(CharacterAnimInstance);
	return IsValid(Arms) && Arms->GetAnimSettings().ThrowSettings.bEnable ? &Arms->GetAnimSettings().ThrowSettings : nullptr;
}

float AThrowableWeapon::GetThrowKeyTime() const
{
	const UWorld* World = GetWorld();
	if (!IsFiring() || !IsValid(World)) return 0.f;
	const float Elapsed = World->GetTimerManager().GetTimerElapsed(ThrowSequenceTimerHandle);
	if (Elapsed < 0.f) return 0.f;
	if (const FThrowMotionSettings* Motion = GetThrowMotion())
	{
		return Motion->GetKeyTime(IsOverhand(), Elapsed, ThrowReleaseDelay, ThrowAnimationDuration);
	}
	return ThrowAnimationDuration > KINDA_SMALL_NUMBER ? FMath::Min(1.f, Elapsed / ThrowAnimationDuration) : 1.f;
}

FVector AThrowableWeapon::GetThrowDirectionInCamera() const
{
	return FRotator(IsOverhand() ? UpwardPitchOffset : DownwardPitchOffset, 0.f, 0.f).Vector();
}

bool AThrowableWeapon::IsHandOpen() const
{
	// PendingFireMode is cleared at the launch.
	if (!IsFiring() || PendingFireMode != EThrowableWeaponFireMode::None) return false;
	const FThrowMotionSettings* Motion = GetThrowMotion();
	const float KeyTime = GetThrowKeyTime();
	// Key time 0: the click, before Throw() started the timers.
	return KeyTime > 0.f && KeyTime < (Motion ? Motion->GetRightTrack(IsOverhand()).Lower.Time : 1.f);
}

bool AThrowableWeapon::IsHandMeshShown() const
{
	return CurrentState != EThrowableWeaponStateType::None && CurrentState != EThrowableWeaponStateType::Unequiped
		&& TotalAmmo > 0 && !IsHandOpen();
}

bool AThrowableWeapon::IsHandEmpty() const
{
	return TotalAmmo <= 0 && !IsHandOpen();
}

FVector AThrowableWeapon::GetLaunchLocation(const FThrowableProjectileTrajectoryPhysics& Physics) const
{
	const UWorld* World = GetWorld();
	const FThrowMotionSettings* Motion = GetThrowMotion();
	const UCameraComponent* Camera = IsValid(Character) ? Character->GetCameraComponent() : nullptr;
	if (!Motion || !IsValid(Camera) || !IsValid(World)) return GetMuzzlePointTransform().GetLocation();

	const FVector Eye = Camera->GetComponentLocation();
	const FVector Point = Camera->GetComponentTransform().TransformPosition(Motion->GetReleasePoint(IsOverhand()));

	// The hand reaches about 50 cm ahead and can be inside a wall the player stands at.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ThrowableLaunchPoint), false);
	QueryParams.AddIgnoredActor(this);
	QueryParams.AddIgnoredActor(Character);
	FHitResult Hit;
	if (!World->SweepSingleByChannel(Hit, Eye, Point, FQuat::Identity, Physics.ObjectChannel,
		FCollisionShape::MakeSphere(Physics.Radius), QueryParams, FCollisionResponseParams(Physics.CollisionResponses))) return Point;
	return Hit.bStartPenetrating ? Eye : Hit.Location;
}

void AThrowableWeapon::InitHandMesh()
{
	if (!HandMesh || HandMesh->GetStaticMesh() || !FireData.ProjectileClass) return;
	const UStaticMeshComponent* Source = FireData.ProjectileClass.GetDefaultObject()->GetProjectileMesh();
	const FThrowMotionSettings* Motion = GetThrowMotion();
	if (!Source || !Motion) return;

	HandMesh->SetStaticMesh(Source->GetStaticMesh());
	for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index)
	{
		HandMesh->SetMaterial(Index, Source->GetMaterial(Index));
	}
	FTransform InHand = Motion->GrenadeInHand;
	InHand.SetScale3D(InHand.GetScale3D() * Source->GetRelativeScale3D());
	HandMesh->SetRelativeTransform(InHand);
}

void AThrowableWeapon::UpdateHandMesh()
{
	if (HandMesh) HandMesh->SetVisibility(IsHandMeshShown());
}
#pragma endregion

#pragma region TrajectoryPreview

void AThrowableWeapon::StartTrajectoryPreview()
{
	if (IsGameplayItemInputBlocked()) return;
	if (!IsValid(Character) || !Character->IsLocallyControlled())
	{
		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::StartTrajectoryPreview() 1"));
		return;
	}

	UWorld* World = GetWorld();
	if (!IsValid(World))
	{
		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::StartTrajectoryPreview() 2"));
		return;
	}

	if (!IsValid(TrajectoryIndicator))
	{
		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::StartTrajectoryPreview() 3"));
		UClass* IndicatorClass = TrajectoryIndicatorClass ? TrajectoryIndicatorClass.Get() : AThrowableTrajectoryIndicator::StaticClass();

		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = this;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.ObjectFlags |= RF_Transient;

		TrajectoryIndicator = World->SpawnActor<AThrowableTrajectoryIndicator>(IndicatorClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	}

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::StartTrajectoryPreview() 4"));

	TrajectoryRefreshAccumulator = 0.f;
	UpdateTrajectoryPreview();
}

void AThrowableWeapon::StopTrajectoryPreview()
{
	TrajectoryRefreshAccumulator = 0.f;

	if (IsValid(TrajectoryIndicator))
	{
		TrajectoryIndicator->HideTrajectory();
	}

	UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::StopTrajectoryPreview()"));
}

void AThrowableWeapon::UpdateTrajectoryPreview()
{
	if (IsGameplayItemInputBlocked() || CurrentState != EThrowableWeaponStateType::Aiming ||
		!IsValid(TrajectoryIndicator) || !IsValid(MuzzlePoint) ||
		!IsValid(Character) || !FireData.ProjectileClass)
	{
		StopTrajectoryPreview();
		return;
	}

	UWorld* World = GetWorld();
	const UCameraComponent* Camera = Character->GetCameraComponent();
	if (!IsValid(World) || !IsValid(Camera))
	{
		StopTrajectoryPreview();
		return;
	}

	// Never take an active projectile out of the pool just to predict its path.
	// This reads the exact DT/BP values that InitProjectile/ApplyProjectileData use.
	const AThrowableWeaponProjectile* ProjectileCDO = FireData.ProjectileClass.GetDefaultObject();
	FThrowableProjectileTrajectoryPhysics Physics;
	if (!IsValid(ProjectileCDO) || !ProjectileCDO->GetTrajectoryPhysics(Physics))
	{
		StopTrajectoryPreview();
		return;
	}
	// -> TODO: DT를 Tick으로 계속 접근하는 것은 좋지 않은듯함. 최초 발생시 값 복사해놓고 사용하는 것이 좋을 것 같음


	const FVector StartLocation = GetLaunchLocation(Physics);
	const FVector AimDirection = Camera->GetForwardVector();
	const FVector ThrowDirection = CalculateThrowDirection(AimDirection, CurrentFireMode);
	const float LaunchSpeed = GetThrowStrength(CurrentFireMode);

	if (ThrowDirection.IsNearlyZero() || LaunchSpeed <= KINDA_SMALL_NUMBER)
	{
		StopTrajectoryPreview();
		return;
	}

	// ProjectileMovement::LimitVelocity is also used in LaunchProjectile().
	FVector Velocity = ThrowDirection * LaunchSpeed;
	if (Physics.MaxSpeed > 0.f)
	{
		Velocity = Velocity.GetClampedToMaxSize(Physics.MaxSpeed);
	}

	const FVector Gravity(0.f, 0.f, World->GetGravityZ() * Physics.GravityScale);
	const float Step = 1.f / FMath::Max(10.f, TrajectorySimulationFrequency);
	float Duration = FMath::Max(Step, TrajectoryPredictionDuration);
	if (Physics.MaxFlightTime > 0.f)
	{
		Duration = FMath::Min(Duration, Physics.MaxFlightTime);
	}
	const int32 Steps = FMath::CeilToInt(Duration / Step);

	TArray<FVector> Positions;
	Positions.Reserve(Steps + 1);
	Positions.Add(StartLocation);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ThrowableTrajectoryPreview), false);
	QueryParams.AddIgnoredActor(this);
	QueryParams.AddIgnoredActor(Character);
	QueryParams.bFindInitialOverlaps = true;

	const FCollisionResponseParams ResponseParams(Physics.CollisionResponses);
	const FCollisionShape Shape = FCollisionShape::MakeSphere(Physics.Radius);

	FVector CurrentPosition = StartLocation;
	FVector ImpactPoint = FVector::ZeroVector;
	FVector ImpactNormal = FVector::UpVector;
	bool bHasHit = false;

	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const float Elapsed = Index * Step;
		const float Dt = FMath::Min(Step, Duration - Elapsed);
		if (Dt <= KINDA_SMALL_NUMBER)
		{
			break;
		}

		// Exact constant-gravity integration for an unobstructed projectile step.
		// A sweep between each pair of positions checks the first real blocking hit.
		const FVector NextPosition = CurrentPosition + Velocity * Dt + 0.5f * Gravity * Dt * Dt;
		FHitResult HitResult;
		bHasHit = World->SweepSingleByChannel(
			HitResult,
			CurrentPosition,
			NextPosition,
			FQuat::Identity,
			Physics.ObjectChannel,
			Shape,
			QueryParams,
			ResponseParams);

		if (bHasHit)
		{
			Positions.Add(HitResult.Location); // projectile center at first contact
			ImpactPoint = HitResult.ImpactPoint; // surface contact point
			ImpactNormal = HitResult.ImpactNormal;
			break;
		}

		Positions.Add(NextPosition);
		CurrentPosition = NextPosition;
		Velocity += Gravity * Dt;

		if (Physics.MaxSpeed > 0.f)
		{
			Velocity = Velocity.GetClampedToMaxSize(Physics.MaxSpeed);
		}
	}

	// The collision sweeps use all samples; the spline needs only every Nth point.
	TArray<FVector> RenderPoints;
	const int32 Stride = FMath::Max(1, TrajectoryRenderPointStride);
	RenderPoints.Reserve(Positions.Num() / Stride + 2);
	for (int32 Index = 0; Index < Positions.Num(); Index += Stride)
	{
		RenderPoints.Add(Positions[Index]);
	}
	if (RenderPoints.Num() == 0 || !RenderPoints.Last().Equals(Positions.Last(), KINDA_SMALL_NUMBER))
	{
		RenderPoints.Add(Positions.Last());
	}

	TrajectoryIndicator->SetTrajectory(RenderPoints, bHasHit, ImpactPoint, ImpactNormal);
}

#pragma endregion

void AThrowableWeapon::SetInputActionBinding()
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
						[this](const FInputActionValue& InputActionValue, int32 NumPenetrable)
						{
							HandleSingleFire(NumPenetrable);
						},
						MaxPenetrableObjectsNum
					));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_BurstShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						LeftBurstShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, int32 NumPenetrable)
						{
							HandleBurstFire(NumPenetrable);
						},
						MaxPenetrableObjectsNum
					));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_Charge)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftChargeAction, ETriggerEvent::Triggered, this, &AThrowableWeapon::StartCharge));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftChargeAction, ETriggerEvent::Completed, this, &AThrowableWeapon::StopCharge));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_Hold)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftHoldAction, ETriggerEvent::Started, this, &AThrowableWeapon::PrepareToFire));
				}
				else if (LeftMouseAction == EWeaponAction::WeaponAction_SwitchFireMode)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(LeftSwitchFireModeAction, ETriggerEvent::Started, this, &AThrowableWeapon::ToggleFireMode));
				}

				// <RightMouseAction>
				if (RightMouseAction == EWeaponAction::WeaponAction_SingleShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						RightSingleShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, int32 NumPenetrable)
						{
							HandleSingleFire(NumPenetrable);
						},
						MaxPenetrableObjectsNum
					));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_BurstShot)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindActionValueLambda(
						RightBurstShotAction,
						ETriggerEvent::Started,
						[this](const FInputActionValue& InputActionValue, int32 NumPenetrable)
						{
							HandleBurstFire(NumPenetrable);
						},
						MaxPenetrableObjectsNum
					));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_Charge)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightChargeAction, ETriggerEvent::Triggered, this, &AThrowableWeapon::StartCharge));
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightChargeAction, ETriggerEvent::Completed, this, &AThrowableWeapon::StopCharge));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_Hold)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightHoldAction, ETriggerEvent::Started, this, &AThrowableWeapon::PrepareToFire));
				}
				else if (RightMouseAction == EWeaponAction::WeaponAction_SwitchFireMode)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(RightSwitchFireModeAction, ETriggerEvent::Started, this, &AThrowableWeapon::ToggleFireMode));
				}

				// <R_SwitchFireModeAction>
				if (R_SwitchFireModeAction == EWeaponAction::WeaponAction_SwitchFireMode)
				{
					InputActionBindingHandles.Add(&EnhancedInputComponent->BindAction(SwitchFireModeAction, ETriggerEvent::Started, this, &AThrowableWeapon::ToggleFireMode));
				}
			}
		}
	}
}

void AThrowableWeapon::ResetInputActionBinding()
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

void AThrowableWeapon::StartSingleShot(int32 NumPenetrable, float AdditionalDamage)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState != EThrowableWeaponStateType::Firing) return;
	if (bIsHitScan) { FireSingleHitScan(&FireData, NumPenetrable, AdditionalDamage); }
	else { FireSingleProjectile(&FireData, NumPenetrable, AdditionalDamage); }
	if (IsGameplayItemInputBlocked() || CurrentState != EThrowableWeaponStateType::Firing) return;

	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SingleShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->StopSingleShot();
			}

		}), SingleShotDelay, false);

}

void AThrowableWeapon::StopSingleShot()
{
	ActiveThrowMontage = nullptr;
	SetState(EThrowableWeaponStateType::Idle);
}

void AThrowableWeapon::StartReload()
{
	// Legacy reload state is unsupported for throwables.
	if (CurrentState == EThrowableWeaponStateType::Reloading) SetState(EThrowableWeaponStateType::Idle);
}

bool AThrowableWeapon::AddAmmo(int32 NumAmmo)
{
	return TryAddAmmo(NumAmmo, true);
}

bool AThrowableWeapon::AddAmmoFromPickup(int32 NumAmmo)
{
	return TryAddAmmo(NumAmmo, false);
}

bool AThrowableWeapon::TryAddAmmo(int32 NumAmmo, bool bNotifyInventory)
{
	if (NumAmmo <= 0 || static_cast<int64>(TotalAmmo) + NumAmmo > FMath::Max(0, MaxAmmo)) return false;
	TotalAmmo += NumAmmo;
	RefreshAmmoUI(bNotifyInventory);
	return true;
}

bool AThrowableWeapon::SetAmmoForPickup(int32 NewAmmo)
{
	if (NewAmmo < 0 || NewAmmo > FMath::Max(0, MaxAmmo)) return false;
	TotalAmmo = NewAmmo;
	RefreshAmmoUI(false);
	return true;
}

void AThrowableWeapon::RefreshAmmoUI(bool bNotifyInventory)
{
	if (IsValid(AmmoCounterWidget)) AmmoCounterWidget->UpdateTotalAmmo(TotalAmmo);
	if (bNotifyInventory && IsValid(Character))
		Character->OnThrowableWeaponInventoryUpdateRequestedDelegate.Broadcast();
}

void AThrowableWeapon::AutoReload()
{
	// No magazine: all throwable charges are immediately available.
}

void AThrowableWeapon::ReloadingEnd()
{
	// Legacy animation notify: never consume a throwable on reload.
}

void AThrowableWeapon::InitProjectiles(TSubclassOf<AThrowableWeaponProjectile> ProjectileClass, int32 NumObject)
{
	if (ProjectileClass == nullptr) { return; }
	if (NumObject < 0) { return; }
	UObjectPoolSubsystem* PoolSubsystem = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (PoolSubsystem == nullptr) { return; }
	PoolSubsystem->PrewarmPool(ProjectileClass, NumObject);
}

//AThrowableWeaponProjectile* AThrowableWeapon::GetProjectileFromPool(TSubclassOf<AThrowableWeaponProjectile> ProjectileClass)
//{
//	//TODO: Def
//}

void AThrowableWeapon::ReturnProjectile(AThrowableWeaponProjectile* Projectile)
{
	//TODO: ���⼭ �̰� ����? 
}

void AThrowableWeapon::ActivateAimUIWidget(bool bFlag)
{
	bFlag = bFlag && !IsGameplayItemInputBlocked();
	//TODO: UISubSystem�� ����
	if (bFlag)
	{
		if (AimUIWidget)
		{
			UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::ActivateAimUIWidget(bool bFlag): AimUIWidget"));

			AimUIWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
			AimUIWidget->ResetAimUISize();
			AimUIWidget->SetThrowableFireMode(CurrentFireMode);
			AimUIWidget->SetThrowableFireModeUIEnabled(true);
		}
	}
	else
	{
		if (AimUIWidget)
		{
			AimUIWidget->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void AThrowableWeapon::ActivateAmmoCounterWidget(bool bFlag)
{
	//TODO: UISubSystem�� ����
	if (bFlag)
	{
		if (AmmoCounterWidget)
		{
			RefreshAmmoUI(false);
			AmmoCounterWidget->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
	else
	{
		if (AmmoCounterWidget)
		{
			AmmoCounterWidget->SetVisibility(ESlateVisibility::Hidden);
		}
	}
}

void AThrowableWeapon::ApplyCameraShake(TSubclassOf<UWeaponCamShakeBase> CamShakeClass, float Scale)
{
	if (!IsValid(Character) || Character->IsDead() || !CamShakeClass) return;
	if (UPlayerCameraComponent* CameraController = Character->GetPlayerCameraComponent(); IsValid(CameraController))
		CameraController->RequestCameraShake(TSubclassOf<UCameraShakeBase>(CamShakeClass.Get()), Scale);
}


FTransform AThrowableWeapon::GetMuzzlePointTransform() const
{
	if (MuzzlePoint)
	{
		return MuzzlePoint->GetComponentTransform();
	}
	return FTransform();
}

void AThrowableWeapon::EnterState(EThrowableWeaponStateType NewState)
{
	switch (NewState)
	{
	case EThrowableWeaponStateType::Idle:
		if (AimUIWidget)
		{
			AimUIWidget->SetVisibility(ESlateVisibility::Hidden);
		}
		AutoReload();
		break;
	case EThrowableWeaponStateType::Aiming:
		ActivateAimUIWidget(true);
		StartTrajectoryPreview();
		break;
	case EThrowableWeaponStateType::Firing:
		break;
	case EThrowableWeaponStateType::Switching:
		// ZoomOut();
		break;
	case EThrowableWeaponStateType::Reloading:
		StartReload();
		break;
	case EThrowableWeaponStateType::Charging:
		break;
	case EThrowableWeaponStateType::Unequiped:
		//ForceStopCamModification();
		ActivateAimUIWidget(false);
		ActivateAmmoCounterWidget(false);
		break;
	default:
		break;
	}
}

void AThrowableWeapon::ExitState(EThrowableWeaponStateType OldState)
{
	switch (OldState)
	{
	case EThrowableWeaponStateType::Idle:
		break;
	case EThrowableWeaponStateType::Aiming:
		StopTrajectoryPreview();
		break;
	case EThrowableWeaponStateType::Firing:
		break;
	case EThrowableWeaponStateType::Switching:
		break;
	case EThrowableWeaponStateType::Reloading:
		break;
	case EThrowableWeaponStateType::Charging:
		break;
	case EThrowableWeaponStateType::Unequiped:
		break;
	default:
		break;
	}
}

void AThrowableWeapon::UpdateState(float DeltaTime)
{
	switch (CurrentState)
	{
	case EThrowableWeaponStateType::Idle:
		break;
	case EThrowableWeaponStateType::Aiming:
		TrajectoryRefreshAccumulator += DeltaTime;
		if (TrajectoryRefreshAccumulator >= TrajectoryRefreshInterval)
		{
			TrajectoryRefreshAccumulator = 0.f;
			UpdateTrajectoryPreview();
		}
		break;
	case EThrowableWeaponStateType::Firing:
		break;
	case EThrowableWeaponStateType::Switching:
		break;
	case EThrowableWeaponStateType::Reloading:
		break;
	case EThrowableWeaponStateType::Charging:
		break;
	case EThrowableWeaponStateType::Unequiped:
		break;
	default:
		break;
	}
}

void AThrowableWeapon::UpdateIdle(float DeltaTime)
{
}

void AThrowableWeapon::UpdateAiming(float DeltaTime)
{
}

void AThrowableWeapon::UpdateThrown(float DeltaTime)
{
}

void AThrowableWeapon::UpdateSwitching(float DeltaTime)
{
}

void AThrowableWeapon::OnEnterIdle()
{
}

void AThrowableWeapon::OnEnterAiming()
{
}

void AThrowableWeapon::OnEnterThrown()
{
}

void AThrowableWeapon::StartFuse()
{
}

void AThrowableWeapon::OnFuseExpired()
{
}

void AThrowableWeapon::ActivateThrowable()
{
}

void AThrowableWeapon::ResetThrowable()
{
}

void AThrowableWeapon::FireSingleProjectile(FThrowableWeaponFireParams* InFireData, int32 NumPenetrable, float AdditionalDamage)
{
	if (IsGameplayItemInputBlocked()) return;
	// <New>

	if (CurrentState == EThrowableWeaponStateType::Unequiped) return;
	if (!InFireData) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (!HasAmmo(InFireData->AmmoCost) || !InFireData->ProjectileClass || !IsValid(MuzzlePoint) || !IsValid(GetWorld())) return;

	FVector ProjectileStartLocation = Cam->GetComponentLocation();
	FVector ProjectileDirection = Cam->GetForwardVector();

	if (InFireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = ProjectileStartLocation;
		FVector MuzzleLocation;
		if (MuzzlePoint)
		{
			MuzzleLocation = MuzzlePoint->GetComponentLocation();
		}
		else
		{
			return;
		}

		const FRotator SpawnRotation = ProjectileDirection.Rotation();

		UObjectPoolSubsystem* PoolSubsystem = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
		if (PoolSubsystem == nullptr) { return; }
		AThrowableWeaponProjectile* NewProjectile = nullptr;
		NewProjectile = PoolSubsystem->SpawnFromPool(InFireData->ProjectileClass, SpawnLocation, SpawnRotation);
		if (!IsValid(NewProjectile)) return;
		NewProjectile->InitProjectile(Character, this, AdditionalDamage, NumPenetrable, false);
		ConsumeAmmo(InFireData->AmmoCost);

		NewProjectile->InitProjectileMovement(ProjectileStartLocation, ProjectileDirection, MuzzleLocation);


		if (bWeaponAssetsReady)
		{
			//TODO: SpawnRotation ����ȭ
			if (InFireData->MuzzleFireEffect)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					GetWorld(),
					InFireData->MuzzleFireEffect,
					MuzzleLocation,
					SpawnRotation,
					FVector(1.0f),
					true, true, ENCPoolMethod::AutoRelease);
			}
		}
	}

	ReportFiringSoundToAI();
	if (InFireData->FireSound) //TODO: SoundSystem�� ���ս�Ű��
	{
		UGameplayStatics::PlaySoundAtLocation(this, InFireData->FireSound, Character->GetActorLocation());
	}

	StartFireAnimation(AM_Throw_Up_Character);

	// <CamShake>
	ApplyCameraShake(InFireData->CamShake);
}

void AThrowableWeapon::FireSingleProjectile(FThrowableWeaponFireParams* InFireData, const FVector& ThrowDirection, float ThrowSpeed, int32 NumPenetrable, float AdditionalDamage)
{
	if (IsGameplayItemInputBlocked()) return;
	if (!InFireData)
	{
		return;
	}

	if (!IsValid(Character))
	{
		return;
	}

	if (!InFireData->ProjectileClass)
	{
		return;
	}

	if (!IsValid(MuzzlePoint))
	{
		return;
	}

	if (!HasAmmo(InFireData->AmmoCost) || ThrowDirection.ContainsNaN() ||
		ThrowDirection.IsNearlyZero() || !FMath::IsFinite(ThrowSpeed) || ThrowSpeed <= 0.f) return;

	UWorld* World = GetWorld();
	if (!IsValid(World)) { return; }

	UObjectPoolSubsystem* PoolSubsystem = World->GetSubsystem<UObjectPoolSubsystem>();
	if (!IsValid(PoolSubsystem)) { return; }

	const FVector SpawnLocation = bPendingThrowStartLocationValid
		? PendingThrowStartLocation
		: MuzzlePoint->GetComponentLocation();

	const FVector NormalizedDirection = ThrowDirection.GetSafeNormal();

	const FRotator SpawnRotation = NormalizedDirection.Rotation();

	AThrowableWeaponProjectile* NewProjectile =
		PoolSubsystem->SpawnFromPool(
			InFireData->ProjectileClass,
			SpawnLocation,
			SpawnRotation
		);

	if (!IsValid(NewProjectile)) { return; }

	NewProjectile->InitProjectile(Character, this, AdditionalDamage, NumPenetrable, false);
	if (!NewProjectile->LaunchProjectile(SpawnLocation, NormalizedDirection, ThrowSpeed))
	{
		NewProjectile->DeactivateProjectile();
		return;
	}
	ConsumeAmmo(InFireData->AmmoCost);

	//NewProjectile->InitProjectileMovement(SpawnLocation, NormalizedDirection, SpawnLocation);

	// ---------------------------------------------------------
	// Effect
	// ---------------------------------------------------------

	if (bWeaponAssetsReady &&
		InFireData->MuzzleFireEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			InFireData->MuzzleFireEffect,
			SpawnLocation,
			SpawnRotation,
			FVector::OneVector,
			true,
			true,
			ENCPoolMethod::AutoRelease
		);
	}

	// ---------------------------------------------------------
	// Sound
	// ---------------------------------------------------------

	ReportFiringSoundToAI();

	if (InFireData->FireSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			InFireData->FireSound,
			SpawnLocation
		);
	}

	// ---------------------------------------------------------
	// Camera
	// ---------------------------------------------------------

	ApplyCameraShake(InFireData->CamShake);
}

void AThrowableWeapon::FireSingleHitScan(FThrowableWeaponFireParams* InFireData, int32 NumPenetrable, float AdditionalDamage)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Unequiped) return;
	if (!InFireData) return;
	if (!Character) return;
	if (Character->GetController() == nullptr) return;

	const auto* Cam = Character->GetCameraComponent();
	if (!Cam) return;

	if (!HasAmmo(InFireData->AmmoCost) || !InFireData->ProjectileClass || !IsValid(MuzzlePoint) || !IsValid(GetWorld())) return;

	FVector ProjectileStartLocation = Cam->GetComponentLocation();
	FVector ProjectileDirection = Cam->GetForwardVector();

	if (InFireData->ProjectileClass != nullptr)
	{
		const FVector SpawnLocation = ProjectileStartLocation;
		FVector MuzzleLocation;
		if (MuzzlePoint)
		{
			MuzzleLocation = MuzzlePoint->GetComponentLocation();
		}
		else
		{
			return;
		}
		const FRotator SpawnRotation = ProjectileStartLocation.Rotation();


		UObjectPoolSubsystem* PoolSubsystem = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
		if (PoolSubsystem == nullptr) { return; }
		AThrowableWeaponProjectile* NewProjectile = nullptr;
		NewProjectile = PoolSubsystem->SpawnFromPool(InFireData->ProjectileClass, SpawnLocation, SpawnRotation);
		if (!IsValid(NewProjectile)) return;
		NewProjectile->InitProjectile(Character, this, AdditionalDamage, NumPenetrable, true);
		ConsumeAmmo(InFireData->AmmoCost);

		NewProjectile->LaunchHitScan(ProjectileStartLocation, ProjectileDirection, MuzzleLocation);

		if (bWeaponAssetsReady)
		{
			//TODO: SpawnRotation ����ȭ
			if (InFireData->MuzzleFireEffect)
			{
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(
					GetWorld(),
					InFireData->MuzzleFireEffect,
					MuzzleLocation,
					SpawnRotation,
					FVector(1.0f),
					true, true, ENCPoolMethod::AutoRelease);
			}
		}
	}

	ReportFiringSoundToAI();
	if (InFireData != nullptr && InFireData->FireSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, InFireData->FireSound, Character->GetActorLocation());
	}

	if (AM_Throw_Up_Character)
	{
		StartFireAnimation(AM_Throw_Up_Character);
	}

	// <CamShake>
	ApplyCameraShake(InFireData->CamShake);
}

void AThrowableWeapon::HandleSingleFire(int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Aiming)
	{
		// <Old>
		//SetState(EThrowableWeaponStateType::Firing);
		//StartSingleShot(NumPenetrable);


		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::HandleSingleFire(int32 NumPenetrable)"));

		if (!IsValid(Character)) { return; }

		if (!HasAmmo(FireData.AmmoCost))
		{
			return;
		}

		UCameraComponent* Camera = Character->GetCameraComponent();
		if (!IsValid(Camera)) { return; }

		SetState(EThrowableWeaponStateType::Firing);

		const FVector BaseThrowDirection = Camera->GetForwardVector();

		Throw(BaseThrowDirection);
	}
}

void AThrowableWeapon::HandleBurstFire(int32 NumPenetrable)
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Idle)
	{
		SetState(EThrowableWeaponStateType::Firing);
		StartBurstFire(NumPenetrable);
	}
}

void AThrowableWeapon::StartBurstFire(int32 NumPenetrable, float AdditionalDamage)
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState != EThrowableWeaponStateType::Firing) return;
	if (BurstShotFired < BurstShotCount)
	{
		if (bIsHitScan) { FireSingleHitScan(&FireData, NumPenetrable, AdditionalDamage); }
		else { FireSingleProjectile(&FireData, NumPenetrable, AdditionalDamage); }
		if (IsGameplayItemInputBlocked() || CurrentState != EThrowableWeaponStateType::Firing) return;

		BurstShotFired++;
		TWeakObjectPtr WeakThis = this;
		GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, NumPenetrable]()
			{
				if (auto* HardThis = WeakThis.Get())
				{
					HardThis->StartBurstFire(NumPenetrable);
				}

			}), BurstShotFireRate, true);
	}
	else
	{
		StopBurstFire();
	}
}

void AThrowableWeapon::StopBurstFire()
{
	BurstShotFired = 0;
	if (GetWorld()->GetTimerManager().IsTimerActive(BurstShotTimer))
	{
		GetWorld()->GetTimerManager().ClearTimer(BurstShotTimer);
	}
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(BurstShotTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->EndBurstShot();
			}

		}), BurstShotDelay, false);
}

void AThrowableWeapon::EndBurstShot()
{
	ActiveThrowMontage = nullptr;
	SetState(EThrowableWeaponStateType::Idle);
}

void AThrowableWeapon::PrepareToFire()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Idle && HasAmmo(FireData.AmmoCost))
	{
		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::PrepareToFire() -> Aim"));

		SetState(EThrowableWeaponStateType::Aiming);
	}
	else if (CurrentState == EThrowableWeaponStateType::Aiming)
	{
		UE_LOG(LogTemp, Error, TEXT("void AThrowableWeapon::PrepareToFire() -> Idle"));

		SetState(EThrowableWeaponStateType::Idle);
	}
}

void AThrowableWeapon::StartCharge()
{
	if (IsGameplayItemInputBlocked()) return;
	if (CurrentState == EThrowableWeaponStateType::Idle)
	{
		SetState(EThrowableWeaponStateType::Charging);

		SpawnChargeEffect(ChargeEffectLocation, ChargeEffectRotation, ChargeEffenctScale);
		//PlayWeaponSound(ChargeSound); //TODO: SoundSystem�� ����

		UpdateCharge();
	}
}

void AThrowableWeapon::UpdateCharge()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState != EThrowableWeaponStateType::Charging) return;
	float DeltaSeconds = GetWorld()->GetDeltaSeconds();
	ElapsedChargeTime += DeltaSeconds;

	float ChargingCamShakeScale = FMath::Clamp((ElapsedChargeTime / MaxChargeTime), 0.1f, 3.f); //TODO: magic number ����ȭ
	ApplyCameraShake(ChargingCameraShakeClass, ChargingCamShakeScale);

	if (bAutoFireAtMaxChargeTime)
	{
		if (ElapsedChargeTime > MaxChargeTime)
		{
			StopCharge();
		}
		else
		{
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

void AThrowableWeapon::StopCharge()
{
	if (IsGameplayItemInputBlocked()) { OnGameplayItemInputBlockChanged(true); return; }
	if (CurrentState == EThrowableWeaponStateType::Charging)
	{
		GetWorld()->GetTimerManager().ClearTimer(ChargingTimer);

		DestroyChargeEffect();
		//StopWeaponSound();

		SetState(EThrowableWeaponStateType::Firing);

		float ChargingAdditionalDamage = 0.f;
		int32 PenetrableObjectsNum = 0;

		if (ElapsedChargeTime > ChargeTimeThreshold)
		{
			ChargingAdditionalDamage = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * ChargingAdditionalDamageBase;
			PenetrableObjectsNum = ((ElapsedChargeTime - ChargeTimeThreshold) / (MaxChargeTime - ChargeTimeThreshold)) * MaxPenetrableObjectsNum;
		}

		StartSingleShot(PenetrableObjectsNum, ChargingAdditionalDamage);

		ElapsedChargeTime = 0.f;
	}
}

void AThrowableWeapon::HandleReload()
{
	if (IsGameplayItemInputBlocked()) return;
	// No separate magazine to reload.
}

void AThrowableWeapon::CancelReload()
{
	CancelAnimation(AM_Reload_Character);
	GetWorld()->GetTimerManager().ClearTimer(ReloadingTimer);
}

void AThrowableWeapon::StopReload()
{
	ReloadAmmo();
	SetState(EThrowableWeaponStateType::Idle);
}

void AThrowableWeapon::InterruptReloadAndFire() //TODO: �ѹ� ���캸��
{
	//if (BufferedFireRequest.IsSet())
	//{
	//	SetState(EThrowableWeaponStateType::Idle);

	//	const FBufferedFireRequest& Request = BufferedFireRequest.GetValue();
	//	if (Request.ActionName == EWeaponAction::WeaponAction_SingleShot)
	//	{
	//		HandleSingleFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
	//		BufferedFireRequest.Reset();
	//		//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
	//	}
	//	else
	//	{
	//		HandleBurstFire(Request.bIsLeftInput, Request.bSingleProjectile, Request.NumPenetrable);
	//		BufferedFireRequest.Reset();
	//		//UE_LOG(LogTemp, Log, TEXT("Buffered fire executed after reload"));
	//	}
	//}
	//else if (bFireInputDuringReload)
	//{
	//	bFireInputDuringReload = false;
	//	SetState(IdleState);
	//}
}

void AThrowableWeapon::ConsumeAmmo(int32 AmmoCost)
{
	if (AmmoCost <= 0 || AmmoCost > TotalAmmo) return;
	TotalAmmo -= AmmoCost;
	RefreshAmmoUI(true);
}

void AThrowableWeapon::ReloadAmmo()
{
	// No separate magazine to reload.
}

bool AThrowableWeapon::HasAmmo()
{
	return TotalAmmo > 0;
}

bool AThrowableWeapon::HasAmmo(int32 AmmoCost)
{
	return AmmoCost > 0 && TotalAmmo >= AmmoCost;
}

void AThrowableWeapon::StartFireAnimation(UAnimMontage* CharacterFireAnimation)
{
	if (IsGameplayItemInputBlocked() || !IsValid(CharacterFireAnimation)) return;
	if (CharacterAnimInstance != nullptr)
	{
		if (!CharacterAnimInstance->Montage_IsPlaying(CharacterFireAnimation))
		{
			ActiveThrowMontage = CharacterFireAnimation;
			CharacterAnimInstance->Montage_Play(CharacterFireAnimation, 0.5f);
		}
	}
}

void AThrowableWeapon::StartAnimation(UAnimMontage* CharacterAnimation, float CharacterAnimPlayRate, FName StartSection)
{
	if (CharacterAnimInstance != nullptr && CharacterAnimation != nullptr)
	{
		if (!CharacterAnimInstance->Montage_IsPlaying(CharacterAnimation))
		{
			//TODO: Blend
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
}

void AThrowableWeapon::CancelAnimation(UAnimMontage* CharacterAnimation)
{
	if (CharacterAnimInstance != nullptr)
	{
		if (CharacterAnimInstance->Montage_IsPlaying(CharacterAnimation))
		{
			CharacterAnimInstance->Montage_Stop(0.f, CharacterAnimation);
		}
	}
}

void AThrowableWeapon::SpawnChargeEffect(FVector SpawnLocation, FRotator SpawnRotation, FVector EffectScale)
{
	if (ChargeEffect)
	{
		ChargeEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			ChargeEffect,
			MuzzlePoint,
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
void AThrowableWeapon::DestroyChargeEffect()
{
	if (ChargeEffectComponent)
	{
		ChargeEffectComponent->Deactivate();
		ChargeEffectComponent->DestroyComponent();
		ChargeEffectComponent = nullptr;
	}
}

void AThrowableWeapon::ReportFiringSoundToAI()
{
	//UAISense_Hearing::ReportNoiseEvent(
	//	GetWorld(),
	//	GetActorLocation(),
	//	FiringSoundLoudness,
	//	this,
	//	FiringSoundRange,
	//	TEXT("Firing")
	//);
}


void AThrowableWeapon::ReportReloadingSoundToAI()
{
	//UAISense_Hearing::ReportNoiseEvent(
	//	GetWorld(),
	//	GetActorLocation(),
	//	ReloadingSoundLoudness,
	//	this,
	//	ReloadingSoundRange,
	//	TEXT("Reloading")
	//);
}

void AThrowableWeapon::OnGameplayItemInputBlockChanged(bool bBlocked)
{
	if (!bBlocked) return; // No auto-fire, auto-aim or auto-reload on menu close.

	using EState = EThrowableWeaponStateType;
	const EState PreviousState = CurrentState;
	if (UWorld* World = GetWorld())
	{
		FTimerManager& Timers = World->GetTimerManager();
		for (FTimerHandle* Handle : { &SingleShotTimer, &BurstShotTimer, &ChargingTimer, &ReloadingTimer })
			Timers.ClearTimer(*Handle);
	}
	BurstShotFired = 0;
	ElapsedChargeTime = 0.f;
	DestroyChargeEffect();
	CancelPendingThrow();
	if (PreviousState == EState::Reloading && IsValid(CharacterAnimInstance) && IsValid(AM_Reload_Character))
		CharacterAnimInstance->Montage_Stop(0.f, AM_Reload_Character);

	// Switching/Unequiped are deliberately not interrupted: inventory UI may equip an item.
	if (CurrentState == EState::Aiming || CurrentState == EState::Firing ||
		CurrentState == EState::Charging || CurrentState == EState::Reloading)
	{
		SetState(EState::Idle); // ExitState(Aiming) hides the trajectory; Idle hides the Aim UI.
	}
	ActivateAimUIWidget(false);
}
