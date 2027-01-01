// Fill out your copyright notice in the Description page of Project Settings.

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/FPSPlayerController.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerRepairComponent.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Characters/HealthComponent.h"
#include "Characters/StaminaComponent.h"
#include "Characters/BloodTrailComponent.h"
#include "SaveSystem/SaveDataTypes.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Characters/BurnStatusComponent.h"
#include "Characters/Player/PlayerHeartbeatComponent.h"
#include "Characters/Player/PlayerThermalComponent.h"
#include "Characters/InteractionComponent.h"
#include "Objects/Monitor.h"
#include "Characters/Enemies/EnemyBase.h"
#include "SoundSystem/FootstepComponent.h"
#include "PlayerUISubsystem.h"
#include "Items/HeadgearItem.h"
#include "Items/Weapons/ThrowableWeapon/FlashAfterimageCameraModifier.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/WeaponOpticAttachmentItem.h"
#include "Animations/PlayerCharacterAnimInstance.h"
#include "GameModes/DefaultGameMode.h"
#include "Instance/DefaultGameInstance.h"
#include "Data/PlayerSoundData.h"
#include "Settings/FPSGameUserSettings.h"

#include "Objects/DestructibleLadder.h"
#include "Objects/DestructibleObject.h"
#include "GameFramework/InputSettings.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "NiagaraComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ActorComponent.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"

ACharacterPlayer::ACharacterPlayer()
{
	PrimaryActorTick.bCanEverTick = true;

	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	CapsuleComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule Component"));
	RootComponent = CapsuleComponent;
	CapsuleComponent->SetSimulatePhysics(false);
	CapsuleComponent->InitCapsuleSize(40.f, 90.f);
	//CapsuleComponent->SetCollisionProfileName(TEXT("Pawn"));
	CapsuleComponent->SetCollisionProfileName(TEXT("Player"));
	CapsuleComponent->SetNotifyRigidBodyCollision(true);

	// The capsule must still block actors and the world, but must not
	// carve/rebuild the NavMesh as the player moves.
	CapsuleComponent->SetCanEverAffectNavigation(false);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(CapsuleComponent);
	Camera->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	Camera->bUsePawnControlRotation = true;
	Camera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
	DefaultCameraRelativeLocation = Camera->GetRelativeLocation();

	ArmMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Arm Mesh"));
	ArmMesh->SetupAttachment(Camera);

	HandsMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Hands Mesh"));
	HandsMesh->SetupAttachment(ArmMesh);
	HandsMesh->SetLeaderPoseComponent(ArmMesh);
	// Its own bounds do not follow the arms: a hand reaching forward would be culled.
	HandsMesh->bUseAttachParentBound = true;

	// Rendering meshes must not contribute navigation geometry either.
	ArmMesh->SetCanEverAffectNavigation(false);
	HandsMesh->SetCanEverAffectNavigation(false);

	// The arms are first-person view geometry like the equipped weapon (AWeapon marks its meshes FirstPerson on equip).
	// As non-FirstPerson primitives they cast world shadows, and in the ADS pose they sit between the weapon-mounted
	// spot light and the scene, fully shadowing it. FirstPerson primitives cast no world shadows (self-shadow is screen space).
	ArmMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	HandsMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;

	MovementComponent = CreateDefaultSubobject<UPlayerMovementComponent>(TEXT("Movement Component"));
	MovementComponent->UpdatedComponent = RootComponent;
	MovementComponent->SetDefaultCapsuleValues(CapsuleComponent->GetUnscaledCapsuleRadius(), CapsuleComponent->GetUnscaledCapsuleHalfHeight());

	CameraMovementComponent = CreateDefaultSubobject<UPlayerCameraComponent>(TEXT("CameraMovement Component"));

	AutoPossessPlayer = EAutoReceiveInput::Player0;

	// <HealthComponent>
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	// Unified StaminaComponent: movement no longer keeps a second stamina pool.
	StaminaComponent = CreateDefaultSubobject<UStaminaComponent>(TEXT("StaminaComponent"));

	// <InventorySystem>
	InventorySystem = CreateDefaultSubobject<UInventorySystemComponent>(TEXT("InventorySystem"));
	CapsuleComponent->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Ignore); //PlayerProjectile
	CapsuleComponent->SetCollisionResponseToChannel(ECC_GameTraceChannel8, ECR_Ignore);
	ArmMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// <BloodTrailComponent>
	BloodTrailComponent = CreateDefaultSubobject<UBloodTrailComponent>(TEXT("BloodTrailComponent"));

	// <FootstepComponent>
	FootstepComponent = CreateDefaultSubobject<UFootstepComponent>(TEXT("FootstepComponent"));
	// The player profile has no surface set yet: play the generic player footstep.
	FootstepComponent->SetFallbackSoundID(ESoundID::Player_Footstep);

	BreathingComponent = CreateDefaultSubobject<UPlayerBreathingComponent>(TEXT("BreathingComponent"));
	HeartbeatComponent = CreateDefaultSubobject<UPlayerHeartbeatComponent>(TEXT("HeartbeatComponent"));
	BurnStatusComponent = CreateDefaultSubobject<UBurnStatusComponent>(TEXT("BurnStatusComponent"));
	ThermalComponent = CreateDefaultSubobject<UPlayerThermalComponent>(TEXT("ThermalComponent"));

	// <InteractionComponent>
	InteractionComponent = CreateDefaultSubobject<UInteractionComponent>(TEXT("InteractionComponent"));
	PickupMotionComponent = CreateDefaultSubobject<UPickupMotionComponent>(TEXT("PickupMotionComponent"));
	RepairComponent = CreateDefaultSubobject<UPlayerRepairComponent>(TEXT("RepairComponent"));
	MeleeComponent = CreateDefaultSubobject<UPlayerMeleeComponent>(TEXT("MeleeComponent"));
	// for damage interactions with enemies
	//AttackTokensComponent = CreateDefaultSubobject<UACPlayerAttackTokens>(TEXT("Attack Tokens Component"));
	//DamageSystemComponent = CreateDefaultSubobject<UACDamageSystem>(TEXT("Damage System Component"));

	// UIManager actor components
	//UIManager = CreateDefaultSubobject<UACUIMangerComponent>(TEXT("UI Manager Component"));
	//HitScreenManager = CreateDefaultSubobject<UACHitScreenManager>(TEXT("HitScreen Manager Component"));

	ForwardDashEffectComponent = CreateDefaultSubobject<UNiagaraComponent>("Forward Dash Effect Component");
	ForwardDashEffectComponent->SetupAttachment(Camera);
	ForwardDashEffectComponent->SetAutoActivate(false);

	BackwardDashEffectComponent = CreateDefaultSubobject<UNiagaraComponent>("Backward Dash Effect Component");
	BackwardDashEffectComponent->SetupAttachment(Camera);
	BackwardDashEffectComponent->SetAutoActivate(false);

	LeftDashEffectComponent = CreateDefaultSubobject<UNiagaraComponent>("Left Dash Effect Component");
	LeftDashEffectComponent->SetupAttachment(Camera);
	LeftDashEffectComponent->SetAutoActivate(false);

	RightDashEffectComponent = CreateDefaultSubobject<UNiagaraComponent>("Right Dash Effect Component");
	RightDashEffectComponent->SetupAttachment(Camera);
	RightDashEffectComponent->SetAutoActivate(false);

	WallRunAudioComponent = CreateDefaultSubobject<UAudioComponent>("WallRunAudioComponent");
	WallRunAudioComponent->SetupAttachment(RootComponent);
	WallRunAudioComponent->bAutoActivate = false;

	SlideAudioComponent = CreateDefaultSubobject<UAudioComponent>("SlideAudioComponent");
	SlideAudioComponent->SetupAttachment(RootComponent);
	SlideAudioComponent->bAutoActivate = false;

	// Explicitly opt the Pawn itself out of navigation generation.
	// Components require their own SetCanEverAffectNavigation(false),
	// which is enforced for Blueprint components in lifecycle callbacks.
	SetCanAffectNavigationGeneration(false, false);

	Tags.AddUnique(TEXT("Player"));
}

void ACharacterPlayer::DisablePlayerNavigationInfluence()
{
	// APawn's navigation generation switch alone is not sufficient:
	// individual components can still be navigation-relevant.
	SetCanAffectNavigationGeneration(false, false);

	TArray<UActorComponent*> ownedComponents;
	GetComponents(ownedComponents);

	int32 DisabledCount = 0;
	for (UActorComponent* Component : ownedComponents)
	{
		if (IsValid(Component) && Component->CanEverAffectNavigation())
		{
			// This updates the navigation octree when required.
			// Does not touch collision profile, overlaps or movement.
			Component->SetCanEverAffectNavigation(false);
			++DisabledCount;
		}
	}

	if (DisabledCount > 0)
	{
		UE_LOG(LogTemp, Log,
			TEXT("[PlayerNavigation] Disabled nav influence on %d components of %s"),
			DisabledCount, *GetName());
	}
}

void ACharacterPlayer::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Includes components added by the Blueprint construction script.
	DisablePlayerNavigationInfluence();
}

void ACharacterPlayer::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	// Ensures components registered in editor / PIE are nav-neutral.
	DisablePlayerNavigationInfluence();
}

void ACharacterPlayer::BeginPlay()
{
	Super::BeginPlay();

	// Final runtime pass in case a derived BP adjusted component settings.
	DisablePlayerNavigationInfluence();

	UE_LOG(LogTemp, Error, TEXT("void ACharacterPlayer::BeginPlay()"));


	Camera->SetRelativeLocation(DefaultCameraRelativeLocation);

	// Crash the game if there is no data asset assigned
	checkf(PlayerSound_DataAsset, TEXT("Player sound data asset is not assigned"));

	WallRunAudioComponent->SetSound(PlayerSound_DataAsset->WallRunSound.Sound);
	WallRunAudioComponent->OnAudioPlaybackPercent.AddDynamic(this, &ACharacterPlayer::HandleWallRunAudioPlayback);
	SlideAudioComponent->SetSound(PlayerSound_DataAsset->SlideSound.Sound);
	SlideAudioComponent->OnAudioPlaybackPercent.AddDynamic(this, &ACharacterPlayer::HandleSlideAudioPlayback);

	if (HealthComponent)
	{
		HealthComponent->OnDeath.RemoveAll(this);
		HealthComponent->OnDeath.AddUObject(this, &ACharacterPlayer::OnDeath);
		// A save restored before component BeginPlay may already be at zero health.
		if (HealthComponent->IsDead()) { OnDeath(); }
	}

	if (StaminaComponent)
	{
		StaminaComponent->OnStaminaChanged.RemoveAll(this);
		StaminaComponent->OnStaminaChanged.AddUObject(
			this, &ACharacterPlayer::HandleStaminaChanged);
	}

	if (IsValid(FootstepComponent))
	{
		FootstepComponent->SetFootstepMesh(HandsMesh); //TODO: �߹ٴ��� �ִ� Mesh�� �����ϱ�
	}

	//GetDamageSystemComponent()->OnDamaged.AddUObject(CameraMovementComponent, &UPlayerCameraComponent::OnDamaged);
	//GetDamageSystemComponent()->OnDeath.AddUObject(this, &ACharacterPlayer::OnDeath);

	GetPlayerMovementComponent()->OnPrimaryJumpDelegate.AddDynamic(this, &ACharacterPlayer::OnJump);
	GetPlayerMovementComponent()->OnWallJumpDelegate.AddDynamic(this, &ACharacterPlayer::OnWallJump);
	GetPlayerMovementComponent()->OnWallRunDelegate.AddDynamic(this, &ACharacterPlayer::OnWallRun);
	GetPlayerMovementComponent()->OnWallRunEndDelegate.AddDynamic(this, &ACharacterPlayer::OnWallRunEnd);
	GetPlayerMovementComponent()->OnSlideDelegate.AddDynamic(this, &ACharacterPlayer::OnSlide);
	GetPlayerMovementComponent()->OnSlideEndDelegate.AddDynamic(this, &ACharacterPlayer::OnSlideEnd);
	GetPlayerMovementComponent()->OnLandDelegate.AddDynamic(this, &ACharacterPlayer::OnLand);
	GetPlayerMovementComponent()->OnDashDelegate.AddDynamic(this, &ACharacterPlayer::OnDash);
	GetPlayerMovementComponent()->OnDashEndDelegate.AddDynamic(this, &ACharacterPlayer::OnDashEnd);


	//if (AGameModeBase* GameMode = Cast<AGameModeBase>(GetWorld()->GetAuthGameMode()))
	//{
	//	UCheckpointSubsystem* Subsystem = GetGameInstance()->GetSubsystem<UCheckpointSubsystem>();
	//	if (Subsystem && Subsystem->HasSavedCheckpoint())
	//	{
	//		FName CurrentMapName = FName(*UGameplayStatics::GetCurrentLevelName(this, true));
	//		if (CurrentMapName == Subsystem->GetCurrentSave()->MapName)
	//		{
	//			GameMode->TeleportToLastCheckpoint();
	//		}
	//	}
	//}	


	//-----------------------

	//InitUIManager();
	InitPlayerUISubsystem();

	// Initial notification for legacy subscribers only. The HUD reads its own snapshot.
	if (StaminaComponent)
	{
		HandleStaminaChanged(StaminaComponent->GetCurrentStamina(),
			StaminaComponent->GetMaxStamina());
	}
}

void ACharacterPlayer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AFPSPlayerController* PC = Cast<AFPSPlayerController>(GetController()))
	{
		PC->ReleasePlayerUISubsystem(this);
	}
	if (IsValid(HealthComponent)) { HealthComponent->OnDeath.RemoveAll(this); }
	if (StaminaComponent)
	{
		StaminaComponent->OnStaminaChanged.RemoveAll(this);
	}
	Super::EndPlay(EndPlayReason);

	//GetDamageSystemComponent()->OnDeath.RemoveAll(this);
}

UPawnMovementComponent* ACharacterPlayer::GetMovementComponent() const
{
	return MovementComponent.Get();
}

FVector ACharacterPlayer::GetVelocity() const
{
	return IsValid(MovementComponent) ? MovementComponent->GetActualVelocity() : Super::GetVelocity();
}

UCapsuleComponent* ACharacterPlayer::GetCapsuleComponent()
{
	return CapsuleComponent;
}

bool ACharacterPlayer::HasWeapon() const
{
	if (InventorySystem)
	{
		return InventorySystem->GetHeldWeapon() != nullptr;
	}
	return false;
}
EWeaponStateType ACharacterPlayer::GetWeaponStateType() const
{
	if (InventorySystem)
	{
		return InventorySystem->GetCurrWeaponStateType();
	}
	else
	{
		return EWeaponStateType::WeaponStateType_None;
	}
}

void ACharacterPlayer::UpdateLookInputVector2D(const FInputActionValue& InputValue)
{
	PlayerLookInputVector2D = IsThrowableWheelOpen() ? FVector2D::ZeroVector : InputValue.Get<FVector2D>() * GetLookInputScale();
}

void ACharacterPlayer::SetLookInputVector2DZero()
{
	PlayerLookInputVector2D = FVector2D::ZeroVector;
}

float ACharacterPlayer::FilterDamageExposure(const FDamageParams& DamageData, float ExposureSeconds)
{
	if (DamageData.DamageType != EGameDamageType::Gas || !HasAuthority() || !IsValid(InventorySystem))
	{
		return 0.f;
	}
	return InventorySystem->FilterGasExposure(ExposureSeconds);
}

void ACharacterPlayer::ReactToGasJet(const FDamageParams& AppliedDamage)
{
	// The damage comes in small steps all the time, the reaction does not.
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bFirst = Now - LastGasJetTime > GasJetReaction.FirstTouchPause;
	LastGasJetTime = Now;
	if (!bFirst && Now < NextGasJetReaction) return;
	NextGasJetReaction = Now + GasJetReaction.Interval;

	// Whoever repairs the leak has to stand in the jet.
	const float Speed = IsValid(RepairComponent) && RepairComponent->IsRepairing() ? 0.f : bFirst ? GasJetReaction.PushSpeed.X : GasJetReaction.PushSpeed.Y;
	if (IsValid(MovementComponent)) MovementComponent->NotifyGasJet(AppliedDamage.ImpulseDirection.GetSafeNormal() * Speed, GasJetReaction.SlowMultiplier, bFirst ? GasJetReaction.SlowDuration : 0.f);
	if (IsValid(CameraMovementComponent)) CameraMovementComponent->OnDamaged(bFirst ? GasJetReaction.ShakeScale.X : GasJetReaction.ShakeScale.Y);
	if (!bFirst) return;
	if (IsValid(BreathingComponent)) BreathingComponent->NotifyGasJet();
	if (IsValid(HeartbeatComponent)) HeartbeatComponent->NotifyShock(AppliedDamage.DamageAmount);
}

float ACharacterPlayer::ReceiveDamage(const FDamageParams& IncomingDamage)
{
	if (!IsValid(HealthComponent) || HealthComponent->IsDead() ||
		!FMath::IsFinite(IncomingDamage.DamageAmount) || IncomingDamage.DamageAmount <= 0.f) return 0.f;
	if (IsValid(MovementComponent) && !MovementComponent->CanReceiveDamage(IncomingDamage)) return 0.f;
	FDamageParams DamageInfo = IncomingDamage;
	if (IsValid(MeleeComponent)) MeleeComponent->ResolveGuard(DamageInfo);
	const float RequestedDamage = DamageInfo.DamageAmount * (DamageInfo.bIsCritical ? 2.f : 1.f);
	if (!FMath::IsFinite(RequestedDamage)) return 0.f;
	const float AppliedDamage = HealthComponent->ApplyDamage(RequestedDamage);
	if (AppliedDamage <= 0.f || HealthComponent->IsDead()) return AppliedDamage;
	FDamageParams AppliedInfo = DamageInfo;
	AppliedInfo.DamageAmount = AppliedDamage;
	if (AppliedInfo.DamageType == EGameDamageType::Gas && !AppliedInfo.ImpulseDirection.IsNearlyZero()) ReactToGasJet(AppliedInfo);
	if (IsValid(MovementComponent)) MovementComponent->NotifyDamageData(AppliedInfo);
	if (IsValid(BreathingComponent)) BreathingComponent->NotifyDamage(AppliedInfo);
	if (IsValid(HeartbeatComponent)) HeartbeatComponent->NotifyDamage(AppliedInfo);
	if (IsValid(RepairComponent)) RepairComponent->NotifyDamage(AppliedInfo);
	if (IsValid(InventorySystem)) InventorySystem->RefreshMovementInputBlock();
	if (IsValid(CameraMovementComponent) && DamageInfo.DamageType != EGameDamageType::Charge &&
		!UPlayerMovementComponent::IsEnvironmentalDamage(DamageInfo.DamageType))
		CameraMovementComponent->OnDamaged(DamageInfo.bBlocked && IsValid(MeleeComponent) ? MeleeComponent->GetBlockShakeScale() : 1.f);
	return AppliedDamage;
}


bool ACharacterPlayer::IsDead() const
{
	if (HealthComponent)
	{
		return HealthComponent->IsDead();
	}
	return false;
}

float ACharacterPlayer::GetCurrentHealth() const
{
	return HealthComponent ? HealthComponent->GetCurrentHealth() : 0.f;
}

float ACharacterPlayer::GetMaxHealth() const
{
	return HealthComponent ? HealthComponent->GetMaxHealth() : 0.f;
}

float ACharacterPlayer::ApplyFlashBlind(float Intensity, float Duration, bool bFadeAudio)
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	APlayerCameraManager* CameraManager = PlayerController && PlayerController->IsLocalController() ? PlayerController->PlayerCameraManager.Get() : nullptr;
	if (!CameraManager || IsDead() || !(Duration > 0.f)) return 0.f;
	Intensity = FMath::Clamp(Intensity, 0.f, 1.f);
	const UInventorySystemComponent* Inventory = GetInventorySystemComponent();
	if (IsValid(Inventory) && Inventory->IsHeadgearActuallyEquipped()) Duration *= Inventory->GetEquippedHeadgear()->GetFlashBlindDurationScale();
	// A weak flash must not cut a strong one short.
	if (CameraManager->bEnableFading && CameraManager->FadeAmount > Intensity) return 0.f;

	const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
	const FLinearColor Color = UserSettings && UserSettings->bReduceFlashes ? FLinearColor(0.02f, 0.02f, 0.02f) : FLinearColor::White;
	const float HoldTime = FMath::Max(0.01f, Duration * 0.4f * Intensity);
	CameraManager->StartCameraFade(Intensity, Intensity, HoldTime, Color, bFadeAudio, true);
	GetWorldTimerManager().SetTimer(FlashBlindTimer, FTimerDelegate::CreateWeakLambda(this,
		[this, WeakCamera = TWeakObjectPtr<APlayerCameraManager>(CameraManager), Intensity, Color, bFadeAudio, ClearTime = Duration - HoldTime]()
		{
			// The death fade has taken over the screen by then.
			if (WeakCamera.IsValid() && !IsDead()) WeakCamera->StartCameraFade(Intensity, 0.f, ClearTime, Color, bFadeAudio, false);
		}), HoldTime, false);
	return Duration;
}

void ACharacterPlayer::ApplyFlashAfterimage(const FFlashAfterimageSettings& Settings, const FVector& FlashLocation, float Intensity, float Duration)
{
	const APlayerController* PlayerController = Cast<APlayerController>(GetController());
	APlayerCameraManager* CameraManager = PlayerController && PlayerController->IsLocalController() ? PlayerController->PlayerCameraManager.Get() : nullptr;
	if (!CameraManager || IsDead() || !Settings.Material || !(Duration > 0.f)) return;
	FVector Eyes;
	FRotator View;
	GetActorEyesViewPoint(Eyes, View);
	const double Facing = FVector::DotProduct(View.Vector(), (FlashLocation - Eyes).GetSafeNormal());
	if (Facing < FMath::Cos(FMath::DegreesToRadians(Settings.MaxViewAngle))) return;

	UCameraModifier* Modifier = CameraManager->FindCameraModifierByClass(UFlashAfterimageCameraModifier::StaticClass());
	if (!Modifier) Modifier = CameraManager->AddNewCameraModifier(UFlashAfterimageCameraModifier::StaticClass());
	if (UFlashAfterimageCameraModifier* Afterimage = Cast<UFlashAfterimageCameraModifier>(Modifier)) Afterimage->Start(Settings, FlashLocation, Intensity, Duration);
}

void ACharacterPlayer::NotifyThrowableWeaponRelease()
{
	OnThrowableWeaponReleaseNotify.Broadcast();
}

void ACharacterPlayer::WritePlayerSaveData(FPlayerSaveData& OutSaveData) const
{
	// Never retain a previous equipment snapshot when writing into reused save data.
	OutSaveData.HeadgearInventorySlots.Reset();
	OutSaveData.PlayerTransform = GetActorTransform();
	OutSaveData.ThermalLoad = IsValid(ThermalComponent) ? ThermalComponent->GetThermalLoad() : 0.f;
	OutSaveData.LadderID.Invalidate();
	OutSaveData.LadderRung = 0;
	if (IsValid(MovementComponent) && MovementComponent->IsOnLadder() && IsValid(MovementComponent->GetLadder()))
	{
		OutSaveData.LadderID = MovementComponent->GetLadder()->GetInstanceID();
		OutSaveData.LadderRung = MovementComponent->GetLadderRung();
	}

	if (HealthComponent)
	{
		OutSaveData.CurrentHealth = HealthComponent->WriteHealthSaveData();
	}

	OutSaveData.BloodTrailData = FBloodTrailComponentSaveData();
	if (IsValid(BloodTrailComponent))
	{
		BloodTrailComponent->WriteBloodTrailSaveData(OutSaveData.BloodTrailData);
	}

	//-------------------
	//TODO: �̹� WirteInventorySaveData�� const�� const_cast�� �ʿ� ���� �� ��

	// <const Version>
	if (InventorySystem)
	{
		/*
		 * WriteInventorySaveData�� ��-const�� ������
		 * �� AItem::Serialize()�� ��-const�̱� �����Դϴ�.
		 */
		const_cast<UInventorySystemComponent*>(InventorySystem.Get())->WriteInventorySaveData(OutSaveData.ItemInventorySlots, EInventoryName::Item);
		//const_cast<UInventorySystemComponent*>(InventorySystem.Get())->WriteInventorySaveData(OutSaveData.WeaponInventorySlots, EInventoryName::Weapon);
		const_cast<UInventorySystemComponent*>(InventorySystem.Get())->WriteInventorySaveData(OutSaveData.PrimaryWeaponInventorySlots, EInventoryName::PrimaryWeapon);
		const_cast<UInventorySystemComponent*>(InventorySystem.Get())->WriteInventorySaveData(OutSaveData.SecondaryWeaponInventorySlots, EInventoryName::SecondaryWeapon);
		const_cast<UInventorySystemComponent*>(InventorySystem.Get())->WriteInventorySaveData(OutSaveData.ThrowableWeaponInventorySlots, EInventoryName::ThrowableWeapon);
		InventorySystem->WriteInventorySaveData(OutSaveData.MeleeWeaponInventorySlots, EInventoryName::MeleeWeapon);
		if (!InventorySystem->WriteInventorySaveData(OutSaveData.HeadgearInventorySlots, EInventoryName::Headgear))
		{
			// The v5 snapshot validator rejects a missing Headgear array, even if the slot is empty.
			OutSaveData.HeadgearInventorySlots.Reset();
			UE_LOG(LogTemp, Error, TEXT("Failed to capture Headgear inventory."));
		}
		InventorySystem->WriteQuickSlotSaveData(OutSaveData.QuickSlots, OutSaveData.EquippedQuickSlotIndex);
		OutSaveData.bHasQuickSlotData = true;

		//OutSaveData.EquippedWeaponID = InventorySystem->GetCurrentWeaponID();
	}
}

void ACharacterPlayer::LoadPlayerSaveData(const FPlayerSaveData& SaveData)
{
	UE_LOG(LogTemp, Error, TEXT("void ACharacterPlayer::LoadPlayerSaveData(const FPlayerSaveData& SaveData)"));

	SetActorTransform(SaveData.PlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
	ResetPlayerMovementAfterTeleport();
	if (IsValid(ThermalComponent)) ThermalComponent->SetThermalLoad(SaveData.ThermalLoad);
	// An invalid id also cancels a restore that is still waiting.
	if (IsValid(MovementComponent)) MovementComponent->RequestLadderRestore(SaveData.LadderID, SaveData.LadderRung);
	if (InventorySystem)
	{
		UE_LOG(LogTemp, Error, TEXT("void ACharacterPlayer::LoadPlayerSaveData(const FPlayerSaveData& SaveData 2)"));
		InventorySystem->RestoreInventoryFromSaveData(SaveData.ItemInventorySlots, EInventoryName::Item);
		//InventorySystem->RestoreInventoryFromSaveData(SaveData.WeaponInventorySlots, EInventoryName::Weapon);
		InventorySystem->RestoreInventoryFromSaveData(SaveData.PrimaryWeaponInventorySlots, EInventoryName::PrimaryWeapon);
		InventorySystem->RestoreInventoryFromSaveData(SaveData.SecondaryWeaponInventorySlots, EInventoryName::SecondaryWeapon);
		InventorySystem->RestoreInventoryFromSaveData(SaveData.ThrowableWeaponInventorySlots, EInventoryName::ThrowableWeapon);
		InventorySystem->RestoreInventoryFromSaveData(SaveData.MeleeWeaponInventorySlots, EInventoryName::MeleeWeapon);

		if (!InventorySystem->WasInventoryRestoreSuccessful()) return;

		// An absent pre-v5 array restores one empty slot. Do not use pickup auto-equip policy.
		if (!InventorySystem->RestoreInventoryFromSaveData(SaveData.HeadgearInventorySlots, EInventoryName::Headgear))
		{
			UE_LOG(LogTemp, Error, TEXT("Failed to restore Headgear inventory."));
			return; // RestoreInventoryFromSaveData sets the shared failure status.
		}

		// Older saves keep the automatic quick slot registration done by the inventory restore.
		if (SaveData.bHasQuickSlotData) InventorySystem->RestoreQuickSlots(SaveData.QuickSlots);
		InventorySystem->RestoreEquippedQuickSlot(SaveData.EquippedQuickSlotIndex);
		if (!InventorySystem->WasInventoryRestoreSuccessful()) return;
	}
	// Transform is already restored. Apply bleeding before notifying health listeners.
	if (IsValid(BloodTrailComponent))
		BloodTrailComponent->LoadBloodTrailSaveData(SaveData.BloodTrailData);
	if (IsValid(HealthComponent))
	{
		HealthComponent->LoadHealthSaveData(SaveData.CurrentHealth);
		// The queued movement reset resolves against restored health on the next movement tick.
	}
}

void ACharacterPlayer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	if (bDurabilityDebugEnabled)
	{
		UpdateDurabilityDebug(DeltaTime);
	}
#endif
}

void ACharacterPlayer::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	if (UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerInputComponent))
	{
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Triggered, this, &ACharacterPlayer::HandleMoveInput);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Completed, this, &ACharacterPlayer::ClearMoveInput);
		EnhancedInputComponent->BindAction(MoveAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::ClearMoveInput);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ACharacterPlayer::HandleLookInput);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartJumpInput);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Completed, this, &ACharacterPlayer::StopJumpInput);
		EnhancedInputComponent->BindAction(JumpAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::StopJumpInput);
		EnhancedInputComponent->BindAction(ShiftAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartShiftInput);
		EnhancedInputComponent->BindAction(ShiftAction, ETriggerEvent::Completed, this, &ACharacterPlayer::StopShiftInput);
		EnhancedInputComponent->BindAction(ShiftAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::StopShiftInput);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartCrouchInput);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Completed, this, &ACharacterPlayer::StopCrouchInput);
		EnhancedInputComponent->BindAction(CrouchAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::StopCrouchInput);
		if (IsValid(ProneAction))
		{
			// Toggle on every press, there is no hold mode.
			EnhancedInputComponent->BindAction(ProneAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartProneInput);
		}


		if (IsValid(LeanLeftAction))
		{
			UE_LOG(LogTemp, Error, TEXT("void ACharacterPlayer::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)"));

			EnhancedInputComponent->BindAction(LeanLeftAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartLeanLeftInput);
			EnhancedInputComponent->BindAction(LeanLeftAction, ETriggerEvent::Completed, this, &ACharacterPlayer::StopLeanLeftInput);
			EnhancedInputComponent->BindAction(LeanLeftAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::StopLeanLeftInput);
		}
		if (IsValid(LeanRightAction))
		{
			EnhancedInputComponent->BindAction(LeanRightAction, ETriggerEvent::Started, this, &ACharacterPlayer::StartLeanRightInput);
			EnhancedInputComponent->BindAction(LeanRightAction, ETriggerEvent::Completed, this, &ACharacterPlayer::StopLeanRightInput);
			EnhancedInputComponent->BindAction(LeanRightAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::StopLeanRightInput);
		}

		// Developer-only durability overlay. Never bind in a packaged game.
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
		if (GetWorld() && GetWorld()->WorldType == EWorldType::PIE)
		{
			if (ToggleDurabilityDebugAction)
			{
				EnhancedInputComponent->BindAction(ToggleDurabilityDebugAction,
					ETriggerEvent::Started, this, &ACharacterPlayer::ToggleDurabilityDebug);
			}
			else
			{
				// F7 works without adding an Input Action or editing the IMC.
				EnhancedInputComponent->BindDebugKey(FInputChord(EKeys::F7), IE_Pressed,
					this, &ACharacterPlayer::HandleDurabilityDebugKey, false);
			}
		}
#endif

		// Developer Action
		//EnhancedInputComponent->BindAction(TeleportToLastCheckpointAction, ETriggerEvent::Started, this, &ThisClass::StartTeleportToLastCheckpointInput);

		// <WeaponSystem>
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::Triggered, this, &ACharacterPlayer::UpdateLookInputVector2D);
		EnhancedInputComponent->BindAction(LookAction, ETriggerEvent::None, this, &ACharacterPlayer::SetLookInputVector2DZero);

		if (InteractInputAction)
		{
			EnhancedInputComponent->BindAction(
				InteractInputAction,
				ETriggerEvent::Started,
				this,
				&ACharacterPlayer::InputInteract
			);
			// A held key repairs, so the release counts as well.
			EnhancedInputComponent->BindAction(InteractInputAction, ETriggerEvent::Completed, this, &ACharacterPlayer::InputInteractEnd);
			EnhancedInputComponent->BindAction(InteractInputAction, ETriggerEvent::Canceled, this, &ACharacterPlayer::InputInteractEnd);
		}
		if (InteractionComponent) { InteractionComponent->SetupControlPanelInput(EnhancedInputComponent); }

		if (EscapeInputAction)
		{
			EnhancedInputComponent->BindAction(
				EscapeInputAction,
				ETriggerEvent::Started,
				this,
				&ACharacterPlayer::InputEscape
			);
		}
	}
}

void ACharacterPlayer::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	// Keep the actual camera (and its attached arms) in sync with the latest view
	// rotation before UCameraComponent produces the final camera view.
	if (IsValid(CameraMovementComponent)) CameraMovementComponent->RefreshLeanViewRotation();
	Super::CalcCamera(DeltaTime, OutResult);
	// A monitor in use takes over only the final view. The camera component and the control rotation keep their state.
	if (const AMonitor* Monitor = IsValid(InteractionComponent) ? InteractionComponent->GetFocusedMonitor() : nullptr)
	{
		Monitor->ApplyFocusView(OutResult);
	}
	else if (IsValid(RepairComponent)) { RepairComponent->ApplyFocusView(OutResult); }
}

void ACharacterPlayer::PossessedBy(AController* NewController)
{
	if (IsValid(CameraMovementComponent)) CameraMovementComponent->ResetLeanPresentation();
	Super::PossessedBy(NewController);
	if (IsValid(MovementComponent)) MovementComponent->ResetMovementRuntime();

	if (APlayerController* PlayerController = Cast<APlayerController>(GetController()))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(DefaultMappingContext, 0);


			//UE_LOG(LogTemp, Error, TEXT("Player input mapping!"));
		}
		if (IsValid(InventorySystem)) InventorySystem->BindPlayerInput(PlayerController);
	}
}

void ACharacterPlayer::UnPossessed()
{
	if (IsValid(CameraMovementComponent)) CameraMovementComponent->ResetLeanPresentation();
	if (IsValid(MovementComponent)) MovementComponent->ResetMovementRuntime();
	if (IsValid(InventorySystem)) InventorySystem->HandleUnpossessed(); // Needs the controller, so call it before Super.
	Super::UnPossessed();
}

void ACharacterPlayer::OnJump()
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->PrimaryJumpSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->Velocity.Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	UGameplayStatics::SpawnSoundAttached(Data.Sound, GetRootComponent(), NAME_None,
		FVector(ForceInit), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset,
		false, VolumeMultiplier, PitchMultiplier);

	if (Data.bDebug)
	{
		GEngine->AddOnScreenDebugMessage(1256, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Primary Jump Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}
}

void ACharacterPlayer::OnWallJump()
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->PrimaryJumpSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->Velocity.Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	UGameplayStatics::SpawnSoundAttached(Data.Sound, GetRootComponent(), NAME_None,
		FVector(ForceInit), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset,
		false, VolumeMultiplier, PitchMultiplier);

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1258, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Primary Jump Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}
}

void ACharacterPlayer::OnSlide()
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->SlideSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->Velocity.Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	SlideAudioComponent->VolumeMultiplier = VolumeMultiplier;
	SlideAudioComponent->PitchMultiplier = PitchMultiplier;

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1259, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Slide Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}

	float TimeSinceSlideEnd = GetWorld()->GetTimeSeconds() - SlideEndTime;
	if (TimeSinceSlideEnd > 0.75f)
	{
		SlideAudioComponent->SetBoolParameter("SkipStart", false);
		SlideAudioComponent->Play();
	}
	else
	{
		SlideAudioComponent->SetBoolParameter("SkipStart", true);
		SlideAudioComponent->Play();
	}

}

void ACharacterPlayer::OnSlideEnd()
{
	SlideAudioComponent->FadeOut(0.4f, 0.f);
	SlideEndTime = GetWorld()->GetTimeSeconds();
}

void ACharacterPlayer::OnWallRun()
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->WallRunSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->Velocity.Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	WallRunAudioComponent->VolumeMultiplier = VolumeMultiplier;
	WallRunAudioComponent->PitchMultiplier = PitchMultiplier;

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1260, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Wall Run Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}

	WallRunAudioComponent->Play();
}

void ACharacterPlayer::OnWallRunEnd()
{
	WallRunAudioComponent->FadeOut(0.4f, 0.f);
}

void ACharacterPlayer::OnLand(float ZSpeed)
{
	// The camera's footstep system plays the landing sound in step with the stride (Docs/PlayerFootstep_System.md).
	if (IsValid(CameraMovementComponent) && CameraMovementComponent->HandlesLandingSound()) return;

	const FPlayerSoundData& Data = PlayerSound_DataAsset->LandSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = FMath::Abs(ZSpeed);
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	UGameplayStatics::SpawnSoundAttached(Data.Sound, GetRootComponent(), NAME_None,
		FVector(ForceInit), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset,
		false, VolumeMultiplier, PitchMultiplier);

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1261, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Land Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}
}

void ACharacterPlayer::HandleWallRunAudioPlayback(const USoundWave* PlayingSoundWave, const float PlaybackPercent)
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->WallRunSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->GetActualVelocity().Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	WallRunAudioComponent->VolumeMultiplier = VolumeMultiplier;
	WallRunAudioComponent->PitchMultiplier = PitchMultiplier;

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1262, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Wall Run Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}
}

void ACharacterPlayer::HandleSlideAudioPlayback(const USoundWave* PlayingSoundWave, const float PlaybackPercent)
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->SlideSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->GetActualVelocity().Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	SlideAudioComponent->VolumeMultiplier = VolumeMultiplier;
	SlideAudioComponent->PitchMultiplier = PitchMultiplier;

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(1263, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Slide Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}
}

void ACharacterPlayer::HandleMoveInput(const FInputActionValue& Value)
{
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}

	FVector2D InputVector = Value.Get<FVector2D>();

	const FRotator YawRotation = FRotator(0, GetControlRotation().Yaw, 0);
	const FVector ForwardDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X);
	const FVector RightDirection = FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y);

	MovementComponent->AddInputVector(ForwardDirection * InputVector.Y);
	MovementComponent->AddInputVector(RightDirection * InputVector.X);
	MovementComponent->SetMovementInputVector(InputVector);
}

namespace
{
	bool IsToggleMode(EHoldToggleMode UFPSGameUserSettings::* Mode)
	{
		const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		return Settings && Settings->*Mode == EHoldToggleMode::Toggle;
	}
}

void ACharacterPlayer::ClearMoveInput()
{
	if (!IsValid(MovementComponent)) { return; }
	MovementComponent->ClearMovementInput();
	// 달리기 토글은 이동을 멈추면 풀린다.
	if (IsToggleMode(&UFPSGameUserSettings::SprintMode)) { MovementComponent->SetShiftPressed(false); }
}

float ACharacterPlayer::LimitLadderLook(float YawInput) const
{
	if (!MovementComponent->IsOnLadder()) { return YawInput; }
	// The limit is in degrees, the input still gets the scale of APlayerController::AddYawInput.
	float Scale = 1.f;
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (GetDefault<UInputSettings>()->bEnableLegacyInputScales && IsValid(PC))
	{
		PRAGMA_DISABLE_DEPRECATION_WARNINGS
		Scale = PC->GetDeprecatedInputYawScale();
		PRAGMA_ENABLE_DEPRECATION_WARNINGS
	}
	return FMath::IsNearlyZero(Scale) ? YawInput : MovementComponent->LimitLadderYawInput(YawInput * Scale) / Scale;
}

void ACharacterPlayer::HandleLookInput(const FInputActionValue& Value)
{
	//UE_LOG(LogTemp, Error, TEXT("Player Mouse Input!"));

	if (!IsValid(MovementComponent) || IsDead() || MovementComponent->GetMovementState() == EMovementState::EMS_Downed ||
		MovementComponent->GetMovementState() == EMovementState::EMS_Dead)
	{
		return;
	}

	// 투척 무기 휠은 마우스 이동으로 무기를 고른다.
	if (IsThrowableWheelOpen()) { return; }
	// The mouse works the inventory while it is open.
	if (IsInventoryOpen()) { return; }

	const FVector2D InputVector = Value.Get<FVector2D>() * GetLookInputScale() * UFPSGameUserSettings::BaseLookRate;
	if (IsValid(InteractionComponent) && InteractionComponent->GetFocusedMonitor())
	{
		// On a monitor the mouse moves a cursor, so an inverted view axis does not apply.
		const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		const double Sensitivity = Settings ? Settings->MonitorSensitivityMultiplier : UFPSGameUserSettings::DefaultMonitorSensitivity;
		InteractionComponent->HandleMonitorLookInput(
			FVector2D(InputVector.X, Settings && Settings->bInvertY ? -InputVector.Y : InputVector.Y) * Sensitivity);
		return;
	}
	// The view is held on the object.
	if (IsValid(RepairComponent) && RepairComponent->IsRepairing()) { return; }
	AddControllerYawInput(LimitLadderLook(InputVector.X));
	AddControllerPitchInput(InputVector.Y);
}

bool ACharacterPlayer::IsInventoryOpen() const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const UPlayerUISubsystem* UI = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr;
	return UI && UI->IsInventoryOpen();
}

bool ACharacterPlayer::IsThrowableWheelOpen() const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const UPlayerUISubsystem* UI = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr;
	return UI && UI->IsThrowableWeaponInventoryOpen();
}

FVector2D ACharacterPlayer::GetLookInputScale()
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings || !IsValid(CameraMovementComponent)) { return FVector2D::UnitVector; }

	const AWeapon* Weapon = IsValid(InventorySystem) ? InventorySystem->GetHeldWeapon() : nullptr;
	const AWeaponOpticAttachmentItem* Optic = Weapon ? Weapon->GetMountedOptic() : nullptr;
	if (Optic && Optic->IsMagnified())
	{
		// The view itself keeps its field of view, so the camera knows nothing about this zoom.
		const UPlayerCharacterAnimInstance* Anim = Cast<UPlayerCharacterAnimInstance>(ArmMesh->GetAnimInstance());
		return Settings->GetLookScale(CameraMovementComponent->GetZoomSensitivityRatio(), Anim ? Anim->GetAdsAlpha() : 0.f, Optic->Magnification);
	}

	const float ZoomAlpha = CameraMovementComponent->GetZoomAlpha();
	if (IsValid(InventorySystem) && InventorySystem->IsZoomIn()) { bAimingZoom = true; }
	else if (ZoomAlpha <= 0.f) { bAimingZoom = false; }
	return Settings->GetLookScale(CameraMovementComponent->GetZoomSensitivityRatio(), bAimingZoom ? ZoomAlpha : 0.f);
}

void ACharacterPlayer::ReleaseHeldMovementInputs()
{
	if (!IsValid(MovementComponent)) { return; }
	MovementComponent->SetShiftPressed(false);
	MovementComponent->SetCrouchPressed(false);
	MovementComponent->SetLeanLeftPressed(false);
	MovementComponent->SetLeanRightPressed(false);
}

void ACharacterPlayer::StartJumpInput()
{
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	// 점프하거나 달리면 앉기 토글을 푼다.
	if (IsToggleMode(&UFPSGameUserSettings::CrouchMode)) { MovementComponent->SetCrouchPressed(false); }
	// 엎드린 상태의 점프는 일어서기만 한다.
	if (MovementComponent->IsProneWanted())
	{
		MovementComponent->SetProneWanted(false);
		return;
	}
	MovementComponent->SetJumpPressed(true);
}

void ACharacterPlayer::StopJumpInput()
{
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	MovementComponent->SetJumpPressed(false);
}

void ACharacterPlayer::StartShiftInput()
{
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	// No running or dashing with an item in hand.
	if (IsValid(InteractionComponent) && InteractionComponent->GetCarriedPickup()) { return; }
	if (IsToggleMode(&UFPSGameUserSettings::CrouchMode)) { MovementComponent->SetCrouchPressed(false); }
	// 엎드린 상태에서 달리기를 누르면 일어선다. 대시는 일어선 뒤부터 된다.
	MovementComponent->SetProneWanted(false);
	MovementComponent->SetShiftPressed(!IsToggleMode(&UFPSGameUserSettings::SprintMode) || !MovementComponent->IsShiftPressed());
}

void ACharacterPlayer::StopShiftInput()
{
	if (IsToggleMode(&UFPSGameUserSettings::SprintMode)) { return; }
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	MovementComponent->SetShiftPressed(false);
}

void ACharacterPlayer::StartCrouchInput()
{
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	// 엎드린 상태의 앉기 키는 앉은 자세까지만 일어선다.
	if (MovementComponent->IsProneWanted())
	{
		MovementComponent->SetProneWanted(false);
		MovementComponent->SetCrouchPressed(true);
		return;
	}
	MovementComponent->SetCrouchPressed(!IsToggleMode(&UFPSGameUserSettings::CrouchMode) || !MovementComponent->IsCrouchPressed());
}

void ACharacterPlayer::StartProneInput()
{
	if (!IsValid(MovementComponent) || MovementComponent->IsOnLadder()) { return; }
	// 엎드리면 앉기 토글을 풀어, 다시 Z로 일어설 때 선 자세까지 일어선다.
	if (MovementComponent->SetProneWanted(!MovementComponent->IsProneWanted()) && IsToggleMode(&UFPSGameUserSettings::CrouchMode))
	{
		MovementComponent->SetCrouchPressed(false);
	}
}

void ACharacterPlayer::StopCrouchInput()
{
	if (IsToggleMode(&UFPSGameUserSettings::CrouchMode)) { return; }
	if (!MovementComponent)
	{
		//UE_LOG(LogTemp, Error, TEXT("Player movement component is not valid!"));
		return;
	}
	MovementComponent->SetCrouchPressed(false);
}

void ACharacterPlayer::StartLeanLeftInput()
{
	if (!IsValid(MovementComponent)) { return; }
	const bool bToggle = IsToggleMode(&UFPSGameUserSettings::LeanMode);
	MovementComponent->SetLeanLeftPressed(!bToggle || !MovementComponent->IsLeanLeftHeld());
	if (bToggle) { MovementComponent->SetLeanRightPressed(false); }
}

void ACharacterPlayer::StopLeanLeftInput()
{
	if (IsToggleMode(&UFPSGameUserSettings::LeanMode)) { return; }
	if (IsValid(MovementComponent)) MovementComponent->SetLeanLeftPressed(false);
}

void ACharacterPlayer::StartLeanRightInput()
{
	if (!IsValid(MovementComponent)) { return; }
	const bool bToggle = IsToggleMode(&UFPSGameUserSettings::LeanMode);
	MovementComponent->SetLeanRightPressed(!bToggle || !MovementComponent->IsLeanRightHeld());
	if (bToggle) { MovementComponent->SetLeanLeftPressed(false); }
}

void ACharacterPlayer::StopLeanRightInput()
{
	if (IsToggleMode(&UFPSGameUserSettings::LeanMode)) { return; }
	if (IsValid(MovementComponent)) MovementComponent->SetLeanRightPressed(false);
}

void ACharacterPlayer::StartTeleportToLastCheckpointInput()
{
	//if (AGameModeBase* LevelGameMode = Cast<AGameModeBase>(GetWorld()->GetAuthGameMode()))
	//{
	//	LevelGameMode->TeleportToLastCheckpoint();
	//}
}

void ACharacterPlayer::CalculateMappedSoundValue(const FPlayerSoundData& Data, float Speed,
	float& OutVolumeMultiplier, float& OutPitchMultiplier)
{
	if (Data.bMapVolume)
	{
		TRange<float> VolumeSpeedRange = TRange<float>(Data.VolumeSpeedRange.Min, Data.VolumeSpeedRange.Max);
		TRange<float> VolumeRange = TRange<float>(Data.VolumeRange.Min, Data.VolumeRange.Max);
		OutVolumeMultiplier = FMath::GetMappedRangeValueClamped(VolumeSpeedRange, VolumeRange, Speed);
	}
	else
	{
		OutVolumeMultiplier = 1.f;
	}

	if (Data.bMapPitch)
	{
		TRange<float> PitchSpeedRange = TRange<float>(Data.PitchSpeedRange.Min, Data.PitchSpeedRange.Max);
		TRange<float> PitchRange = TRange<float>(Data.PitchRange.Min, Data.PitchRange.Max);
		OutPitchMultiplier = FMath::GetMappedRangeValueClamped(PitchSpeedRange, PitchRange, Speed);
	}
	else
	{
		OutPitchMultiplier = 1.f;
	}
}

void ACharacterPlayer::OnDamaged()
{
	//TODO: Damage ������ ó�� �ʿ�
	// �Ͻ������� �ӵ� �������� ���� ȿ�� �ʿ�
	// Damage Type�� ���� ���� �ٸ� reaction �ʿ�
}

//bool ACharacterPlayer::TakeDamage(const FDamageParams& DamageData, AActor* DamageCauser)
//{
//	//if (MovementComponent->GetIsInvincible())
//	//{
//	//	return false;
//	//}
//
//	//if (UIManager)
//	//{
//	//	UIManager->ShowDamageIndicator(DamageCauser);
//	//}
//
//	//GetPlayerMovementComponent()->NotifyDamageData(DamageData.DamageType, DamageData.ImpulseDirection, DamageData.ImpulseMagnitude);
//
//	//if (DamageCauser)
//	//{
//	//	USoundBase* HitSound = nullptr;
//	//	if (AEnemyBase* Enemy = Cast<AEnemyBase>(DamageCauser))
//	//	{
//	//		FName EnemyType = Enemy->GetEnemyType();
//	//		if (EnemyType == "Melee")
//	//		{
//	//			HitSound = PlayerSound_DataAsset->MeleeEnemyHitSound;
//	//		}
//	//		else if (EnemyType == "Rifle")
//	//		{
//	//			HitSound = PlayerSound_DataAsset->RifleEnemyHitSound;
//	//		}
//	//		else if (EnemyType == "Charger")
//	//		{
//	//			HitSound = PlayerSound_DataAsset->ChargerEnemyHitSound;
//	//		}
//	//		else if (EnemyType == "Turret")
//	//		{
//	//			HitSound = PlayerSound_DataAsset->TurretEnemyHitSound;
//	//		}
//	//	}
//	//	else if (ACharacterBossProto* Boss = Cast<ACharacterBossProto>(DamageCauser))
//	//	{
//	//		switch (DamageData.DamageType)
//	//		{
//	//		case EDamageType::Charge:
//	//			HitSound = PlayerSound_DataAsset->BossDownedHitSound;
//	//			break;
//	//		default:
//	//			HitSound = PlayerSound_DataAsset->BossNormalHitSound;
//	//			break;
//	//		}
//	//	}
//
//	//	if (HitSound)
//	//	{
//	//		UGameplayStatics::PlaySoundAtLocation(GetWorld(), HitSound, GetActorLocation());
//	//	}
//	//}
//
//
//
//	//return GetDamageSystemComponent()->TakeDamage(DamageData, DamageCauser);
//	//------------------------------------
//	return false;
//}

//void ACharacterPlayer::GravityLaunchPlayer(const FVector& Direction, float ForceAmount)
//{
//	GetPlayerMovementComponent()->NotifyGravityLaunchForce(Direction, ForceAmount);
//}
//
//void ACharacterPlayer::JumpPadLaunchPlayer(float ForceAmount)
//{
//	GetPlayerMovementComponent()->NotifyJumpPadLaunchForce(ForceAmount);
//}
//
//void ACharacterPlayer::RequestMovementDataModification(const TArray<FPlayerMovementDataModifier>& Modifiers)
//{
//	GetPlayerMovementComponent()->NotifyMovementDataModification(Modifiers);
//}
//
//void ACharacterPlayer::RequestMovementKeyHoldModification(const TArray<FPlayerKeyHoldModifier>& Modifiers)
//{
//	GetPlayerMovementComponent()->NotifyMovementKeyHoldModification(Modifiers);
//}
//
//void ACharacterPlayer::RequestResetModification()
//{
//	GetPlayerMovementComponent()->NotifyResetModification();
//}


void ACharacterPlayer::HandleStaminaChanged(float CurrentStamina, float MaxStamina)
{
	OnStaminaUpdated.Broadcast(MaxStamina, CurrentStamina);
}

void ACharacterPlayer::OnDeath()
{
	if (GEngine) { GEngine->AddOnScreenDebugMessage(10, 15.0f, FColor::Yellow, TEXT("Player Dead")); }
	if (IsValid(MovementComponent)) { MovementComponent->NotifyDeath(); }
	if (IsValid(InventorySystem)) InventorySystem->RefreshMovementInputBlock();
}

void ACharacterPlayer::OnDash(FVector2D MovementInput)
{
	const FPlayerSoundData& Data = PlayerSound_DataAsset->DashSound;
	float VolumeMultiplier, PitchMultiplier;
	float Speed = GetPlayerMovementComponent()->Velocity.Size();
	CalculateMappedSoundValue(Data, Speed, VolumeMultiplier, PitchMultiplier);

	UGameplayStatics::SpawnSoundAttached(Data.Sound, GetRootComponent(), NAME_None,
		FVector(ForceInit), FRotator::ZeroRotator, EAttachLocation::KeepRelativeOffset,
		false, VolumeMultiplier, PitchMultiplier);

	if (Data.bDebug)
	{
		if (!GEngine) return;
		GEngine->AddOnScreenDebugMessage(77777, Data.DebugDisplayDuration, FColor::Green,
			FString::Printf(TEXT("Dash Sound Evaluation Speed: %.0f, "
				"Mapped Volume Multiplier: %.3f, Mapped Pitch Multiplier: %.3f"), Speed, VolumeMultiplier, PitchMultiplier));
	}

	if (MovementInput.IsZero())
	{
		ForwardDashEffectComponent->Activate();

		if (BackwardDashEffectComponent->IsActive())
			BackwardDashEffectComponent->Deactivate();
		if (LeftDashEffectComponent->IsActive())
			LeftDashEffectComponent->Deactivate();
		if (RightDashEffectComponent->IsActive())
			RightDashEffectComponent->Deactivate();
	}
	else
	{
		if (MovementInput.Y > 0)
		{
			ForwardDashEffectComponent->Activate();

			if (BackwardDashEffectComponent->IsActive())
				BackwardDashEffectComponent->Deactivate();
			if (LeftDashEffectComponent->IsActive())
				LeftDashEffectComponent->Deactivate();
			if (RightDashEffectComponent->IsActive())
				RightDashEffectComponent->Deactivate();
		}
		else if (MovementInput.Y < 0)
		{
			BackwardDashEffectComponent->Activate();

			if (ForwardDashEffectComponent->IsActive())
				ForwardDashEffectComponent->Deactivate();
			if (LeftDashEffectComponent->IsActive())
				LeftDashEffectComponent->Deactivate();
			if (RightDashEffectComponent->IsActive())
				RightDashEffectComponent->Deactivate();
		}
		else
		{
			if (MovementInput.X < 0)
			{
				LeftDashEffectComponent->Activate();
				if (ForwardDashEffectComponent->IsActive())
					ForwardDashEffectComponent->Deactivate();
				if (BackwardDashEffectComponent->IsActive())
					BackwardDashEffectComponent->Deactivate();
				if (RightDashEffectComponent->IsActive())
					RightDashEffectComponent->Deactivate();
			}
			else if (MovementInput.X > 0)
			{
				RightDashEffectComponent->Activate();

				if (ForwardDashEffectComponent->IsActive())
					ForwardDashEffectComponent->Deactivate();
				if (BackwardDashEffectComponent->IsActive())
					BackwardDashEffectComponent->Deactivate();
				if (LeftDashEffectComponent->IsActive())
					LeftDashEffectComponent->Deactivate();
			}
		}
	}

}

void ACharacterPlayer::OnDashEnd()
{
	ForwardDashEffectComponent->Deactivate();
	BackwardDashEffectComponent->Deactivate();
	LeftDashEffectComponent->Deactivate();
	RightDashEffectComponent->Deactivate();
}

//void ACharacterPlayer::InitUIManager()
//{
//	if (GetController())
//	{
//		AFPSPlayerController* PlayerController = Cast<AFPSPlayerController>(GetOwner());
//		if (PlayerController)
//		{
//			PlayerController->InitUIManager();
//		}
//	}
//}

void ACharacterPlayer::InitPlayerUISubsystem()
{
	if (AFPSPlayerController* PlayerController = Cast<AFPSPlayerController>(GetController()))
	{
		if (PlayerController->IsLocalPlayerController() && PlayerController->GetPawn() == this)
		{
			PlayerController->InitPlayerUISubsystem();
		}
	}
}


void ACharacterPlayer::InputInteract(const FInputActionValue& InputActionValue)
{
	if (!InteractionComponent)
	{
		return;
	}

	if (IsValid(RepairComponent)) { RepairComponent->HandleInteractPressed(); }
	else { InteractionComponent->TryInteract(); }
}

void ACharacterPlayer::InputInteractEnd(const FInputActionValue& InputActionValue)
{
	if (IsValid(RepairComponent)) { RepairComponent->HandleInteractReleased(); }
}

void ACharacterPlayer::InputEscape(const FInputActionValue& InputActionValue)
{
	// The Pawn owns input bindings but knows nothing about UI subsystem state.
	if (IsValid(InteractionComponent))
	{
		InteractionComponent->HandleEscapeInput();
	}
}


void ACharacterPlayer::HandleDurabilityDebugKey(FKey Key, FInputActionValue Value)
{
	ToggleDurabilityDebug();
}

void ACharacterPlayer::ToggleDurabilityDebug()
{
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::PIE || !IsLocallyControlled())
	{
		return;
	}

	bDurabilityDebugEnabled = !bDurabilityDebugEnabled;
	DurabilityDebugObjects.Reset();
	DurabilityDebugRefreshCountdown = 0.f;

	if (bDurabilityDebugEnabled)
	{
		RefreshDurabilityDebugObjects();
		const APlayerController* PC = Cast<APlayerController>(GetController());
		if (PC && !PC->GetHUD())
		{
			UE_LOG(LogTemp, Warning, TEXT("Durability debug: DrawDebugString requires an AHUD. Check GameMode HUDClass."));
		}
	}

	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(INDEX_NONE, 2.f,
			bDurabilityDebugEnabled ? FColor::Green : FColor::Silver,
			bDurabilityDebugEnabled ? TEXT("Durability Debug: ON") : TEXT("Durability Debug: OFF"));
	}
#endif
}

void ACharacterPlayer::RefreshDurabilityDebugObjects()
{
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	DurabilityDebugObjects.Reset();
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::PIE || !bDurabilityDebugEnabled)
	{
		return;
	}

	// Includes derived classes and newly loaded/spawned actors in this World only.
	for (TActorIterator<ADestructibleObject> It(World); It; ++It)
	{
		if (IsValid(*It))
		{
			DurabilityDebugObjects.Emplace(*It);
		}
	}
	DurabilityDebugRefreshCountdown = 0.5f;
#endif
}

void ACharacterPlayer::UpdateDurabilityDebug(float DeltaTime)
{
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!bDurabilityDebugEnabled || !World || World->WorldType != EWorldType::PIE || !IsLocallyControlled())
	{
		bDurabilityDebugEnabled = false;
		DurabilityDebugObjects.Reset();
		DurabilityDebugRefreshCountdown = 0.f;
		return;
	}

	DurabilityDebugRefreshCountdown -= DeltaTime;
	if (DurabilityDebugRefreshCountdown <= 0.f)
	{
		RefreshDurabilityDebugObjects();
	}

	const FVector ViewerLocation = IsValid(Camera.Get())
		? Camera->GetComponentLocation() : GetActorLocation();
	for (const TWeakObjectPtr<ADestructibleObject>& Entry : DurabilityDebugObjects)
	{
		if (ADestructibleObject* Object = Entry.Get())
		{
			Object->DrawDurabilityDebug(ViewerLocation, DurabilityDebugMaxDistance,
				DurabilityDebugHeightOffset, DurabilityDebugFontScale);
		}
	}
#endif
}


bool ACharacterPlayer::TeleportTo(const FVector& DestLocation, const FRotator& DestRotation, bool bIsATest, bool bNoCheck)
{
	const bool bSucceeded = Super::TeleportTo(DestLocation, DestRotation, bIsATest, bNoCheck);
	if (bSucceeded && !bIsATest) ResetPlayerMovementAfterTeleport();
	return bSucceeded;
}

void ACharacterPlayer::ResetPlayerMovementAfterTeleport()
{
	if (IsValid(CameraMovementComponent)) CameraMovementComponent->ResetLeanPresentation();
	if (IsValid(MovementComponent)) MovementComponent->ResetMovementRuntime();
	PlayerLookInputVector2D = FVector2D::ZeroVector;
	if (AController* PC = GetController()) PC->SetControlRotation(GetActorRotation());
}
