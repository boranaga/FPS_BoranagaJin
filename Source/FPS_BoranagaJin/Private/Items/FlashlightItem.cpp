#include "Items/FlashlightItem.h"
#include "Items/BatteryItem.h"
#include "Items/InventorySystemComponent.h"
#include "Data/PlayerAnimationData.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Enemies/EnemyLightSourceSubsystem.h"

#include "Components/SpotLightComponent.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"

AFlashlightItem::AFlashlightItem()
{
	PrimaryActorTick.bCanEverTick = false;

	ItemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ItemMesh"));
	ItemMesh->SetupAttachment(RootComponent, FName(TEXT("ItemMesh")));
	ItemMesh->SetVisibility(false);

	ItemMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ItemMesh->SetCollisionObjectType(ECC_GameTraceChannel5); //Weapon
	ItemMesh->SetCollisionResponseToAllChannels(ECR_Ignore);

	FlashlightLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("FlashlightLight"));

	ItemName = EItemName::ItemName_FlashLight;

	if (ItemMesh)
	{
		FlashlightLight->SetupAttachment(ItemMesh);
	}
	else
	{
		FlashlightLight->SetupAttachment(RootComponent);
	}

	FlashlightLight->SetVisibility(false);
	FlashlightLight->SetIntensity(5000.0f);
	FlashlightLight->SetAttenuationRadius(2000.0f);
	FlashlightLight->SetInnerConeAngle(12.0f);
	FlashlightLight->SetOuterConeAngle(25.0f);
	FlashlightLight->SetCastShadows(true);

	CurrentBatteryCharge = MaxBatteryCharge;
	CurrentDurability = MaxDurability;
}

void AFlashlightItem::BeginPlay()
{
	Super::BeginPlay();
	CurrentBatteryCharge = FMath::Clamp(CurrentBatteryCharge, 0.0f, MaxBatteryCharge);
	CurrentDurability = FMath::Clamp(CurrentDurability, 0.0f, MaxDurability);
	SetLightEnabled(false);
}

void AFlashlightItem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	UnregisterLightForEnemyAI();
	ResetInputActionBinding();
	StopZoom();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BatteryDrainTimerHandle);
		World->GetTimerManager().ClearTimer(FlickerTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void AFlashlightItem::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	//Super::InitItem(NewCharacter, PickUpActor);

	Character = NewCharacter;
	RegisterLightForEnemyAI();
	if (bWasInitialized) { return; }
	bWasInitialized = true;
	ItemPickUp = PickUpActor;
	LoadItemData();

	if (Character)
	{
		CharacterAnimInstance = Character->GetArmMesh()->GetAnimInstance();
	}

	//SetAimSocketRelativeTransform();
}

bool AFlashlightItem::UseItem(ACharacterPlayer* UsingCharacter)
{
	if (!IsValid(UsingCharacter))
	{
		return false;
	}

	// 손전등 전원 조작은 장착 상태에서만 허용한다.
	if (!bIsEquipped)
	{
		return false;
	}

	if (Character != UsingCharacter)
	{
		Character = UsingCharacter;
	}

	ToggleFlashlight();
	return true;
}

void AFlashlightItem::Equip(ACharacterPlayer* TargetCharacter)
{
	bIsOffHand = false;
	StartEquip(TargetCharacter, SwitchingRate);
	StartAnimation(AM_Equip_Character, nullptr, SwitchingRate);
}

void AFlashlightItem::EquipOffHand(ACharacterPlayer* TargetCharacter, FName SocketName, const FTransform& RelativeTransform, const FHarriesSettings& Settings)
{
	if (!IsValid(TargetCharacter)) { return; }

	const float Progress = GetOffHandProgress(); // Not 0 when it is still being put away.
	bIsOffHand = true;
	OffHandDrawTime = Settings.DrawTime;
	OffHandStowTime = Settings.StowTime;
	OffHandGripTransform = RelativeTransform;
	StartEquip(TargetCharacter, FMath::Max(OffHandDrawTime * (1.f - Progress), 0.01f));

	// The right hand socket carries the scale of the flashlight, the left hand bone does not: keep the world scale.
	AttachToComponent(TargetCharacter->GetArmMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, SocketName);
	GetRootComponent()->SetRelativeLocationAndRotation(RelativeTransform.GetLocation(), RelativeTransform.GetRotation());
	GetRootComponent()->SetRelativeScale3D(GetRootComponent()->GetRelativeScale3D() * Settings.FlashlightScale);
	ItemMesh->SetVisibility(Progress >= 0.5f);
}

float AFlashlightItem::GetOffHandProgress() const
{
	if (!bIsOffHand) { return 0.f; }
	if (bIsEquipped) { return 1.f; }

	const UWorld* World = GetWorld();
	const float Remaining = World ? FMath::Max(World->GetTimerManager().GetTimerRemaining(SwitchingTimer), 0.f) : 0.f;
	return FMath::Clamp(bIsEquipping ? 1.f - Remaining / OffHandDrawTime : Remaining / OffHandStowTime, 0.f, 1.f);
}

void AFlashlightItem::UpdateOffHandPose(const FTransform& InHand, float InHandAlpha)
{
	if (!bIsOffHand) { return; }

	const float Alpha = FMath::Clamp(InHandAlpha, 0.f, 1.f);
	GetRootComponent()->SetRelativeLocationAndRotation(
		FMath::Lerp(OffHandGripTransform.GetLocation(), InHand.GetLocation(), static_cast<double>(Alpha)),
		FQuat::Slerp(OffHandGripTransform.GetRotation(), InHand.GetRotation(), Alpha));
	ItemMesh->SetVisibility(GetOffHandProgress() >= 0.5f);
}

void AFlashlightItem::StartEquip(ACharacterPlayer* TargetCharacter, float Duration)
{
	AttachItemToPlayer(TargetCharacter);
	bIsEquipping = true;
	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis, TargetCharacter]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->OnEquipEnded(TargetCharacter);
			}

		}), Duration, false);
}

void AFlashlightItem::Unequip(ACharacterPlayer* TargetCharacter)
{
	// Unequip 시작과 동시에 손전등 전용 입력 및 Zoom을 해제한다.
	// 장착 중에 호출되면 아래의 SetTimer가 남아 있는 장착 타이머를 대체한다.
	const float OffHandProgress = GetOffHandProgress();
	bIsEquipping = false;
	bIsEquipped = false;
	UnregisterLightForEnemyAI();
	ResetInputActionBinding();
	StopZoom();

	// 전원 OFF 자체는 Unequip을 뜻하지 않지만,
	// 실제 Unequip 시에는 빛을 끄는 정책을 유지한다.
	TurnOffFlashlight();

	TWeakObjectPtr WeakThis = this;
	GetWorld()->GetTimerManager().SetTimer(SwitchingTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
		{
			if (auto* HardThis = WeakThis.Get())
			{
				HardThis->OnUnequipEnded();
			}

		}), bIsOffHand ? FMath::Max(OffHandStowTime * OffHandProgress, 0.01f) : SwitchingRate, false);

	// 왼손에서 내릴 때 몽타주를 재생하면 총을 든 팔까지 내려가고, 다음 장착이 없어 그대로 남는다.
	if (bIsOffHand) { return; }
	StartAnimation(AM_Unequip_Character, nullptr, SwitchingRate);
	HoldMontageAtEnd(CharacterAnimInstance, AM_Unequip_Character);
}

void AFlashlightItem::OnEquipEnded(ACharacterPlayer* UsingCharacter)
{
	if (!IsValid(UsingCharacter)) { return; }

	Character = UsingCharacter;
	bIsEquipping = false;
	bIsEquipped = true;
	RegisterLightForEnemyAI();

	// 장착과 전원 상태는 서로 독립적이다.
	// 장착 완료 시 자동으로 켜지 않고, 좌클릭에서만 ToggleFlashlight()를 호출한다.
	// 왼손에 들 때는 좌클릭이 총의 발사이므로 장착 완료와 함께 켠다.
	if (bIsOffHand)
	{
		ItemMesh->SetVisibility(true);
		TurnOnFlashlight();
	}
	SetInputActionBinding();
}

void AFlashlightItem::OnUnequipEnded()
{
	DetachFromPlayer();
	bIsOffHand = false;

	if (!IsValid(Character)) { return; }
	if (UInventorySystemComponent* WeaponSystem = Character->GetInventorySystemComponent())
	{
		WeaponSystem->HandleItemUnequipped(this);
	}
}

void AFlashlightItem::OnDeactivateToPool()
{
	// 버리거나 로드로 교체될 때 타이머, 입력, 줌, 조명이 남지 않도록 모두 정리한다.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SwitchingTimer);
	}
	bIsEquipping = false;
	bIsEquipped = false;
	bIsOffHand = false;
	ResetInputActionBinding();
	StopZoom();
	TurnOffFlashlight();
	UnregisterLightForEnemyAI();
	DetachFromPlayer();

	Super::OnDeactivateToPool();
}

void AFlashlightItem::OnItemStateRestored()
{
	Super::OnItemStateRestored();

	CurrentBatteryCharge = FMath::Clamp(CurrentBatteryCharge, 0.0f, MaxBatteryCharge);
	CurrentDurability = FMath::Clamp(CurrentDurability, 0.0f, MaxDurability);
	// 전원 상태는 저장하지 않는다. 복원된 손전등은 항상 꺼진 상태로 시작한다.
	TurnOffFlashlight();
}

bool AFlashlightItem::AttachItemToPlayer(ACharacterPlayer* TargetCharacter)
{
	Character = TargetCharacter;
	if (Character == nullptr) { return false; }

	FAttachmentTransformRules AttachmentRules(EAttachmentRule::SnapToTarget, true);

	AttachToComponent(Character->GetArmMesh(), AttachmentRules, FName(TEXT("FlashLight")));

	ItemMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
	TArray<USceneComponent*> AttachedChildren;
	ItemMesh->GetChildrenComponents(true, AttachedChildren);
	for (auto Child : AttachedChildren)
	{
		if (UPrimitiveComponent* PrimitiveChild = Cast<UPrimitiveComponent>(Child))
		{
			PrimitiveChild->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
		}
	}

	//---------------------------------------------
	//RightHandToAimSocketOffset = WeaponMesh->GetSocketLocation(FName(TEXT("Aim"))) - Character->GetArmMesh()->GetBoneLocation(FName(TEXT("hand_r")));
	//if (Character->GetInventorySystemComponent() && Character->GetInventorySystemComponent()->GetClass()->ImplementsInterface(UWeaponInterface::StaticClass()))
	//{
	//	Character->GetInventorySystemComponent()->SetRightHandToAimSocketOffset(RightHandToAimSocketOffset);
	//}

	ItemMesh->SetVisibility(true);

	// 장착만 수행한다. 전원 ON/OFF는 좌클릭 UseItem()에서 별도로 처리한다.
	SetLightEnabled(false);

	return true;
}

void AFlashlightItem::DetachFromPlayer()
{
	if (Character == nullptr)
	{
		return;
	}
	else
	{
		ItemMesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
		TArray<USceneComponent*> AttachedChildren;
		ItemMesh->GetChildrenComponents(true, AttachedChildren);
		for (auto Child : AttachedChildren)
		{
			if (UPrimitiveComponent* PrimitiveChild = Cast<UPrimitiveComponent>(Child))
			{
				PrimitiveChild->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::None;
			}
		}

		DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		ItemMesh->SetVisibility(false);
	}
}

void AFlashlightItem::StartAnimation(UAnimMontage* CharacterAnimation, UAnimMontage* WeaponAnimation, float CharacterAnimPlayRate, FName StartSection)
{
	if (CharacterAnimInstance != nullptr && CharacterAnimation != nullptr)
	{
		if (!CharacterAnimInstance->Montage_IsPlaying(CharacterAnimation))
		{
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



#pragma region Input
void AFlashlightItem::SetInputActionBinding()
{
	// 왼손에 들 때 마우스 입력은 총이 쓴다.
	if (!bIsEquipped || bIsOffHand || !IsValid(Character))
	{
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(Character->GetController());
	if (!IsValid(PlayerController))
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent);
	if (!IsValid(EnhancedInputComponent))
	{
		return;
	}

	// Equip이 반복되어도 동일 입력이 중복으로 바인딩되지 않도록 한다.
	ResetInputActionBinding();

	if (IsValid(LeftMouseAction))
	{
		FEnhancedInputActionEventBinding& Binding = EnhancedInputComponent->BindAction(
			LeftMouseAction,
			ETriggerEvent::Started,
			this,
			&AFlashlightItem::HandleLeftMouseInput
		);

		InputActionBindingHandles.Add(Binding.GetHandle());
	}

	if (IsValid(RightMouseAction))
	{
		FEnhancedInputActionEventBinding& Binding = EnhancedInputComponent->BindAction(
			RightMouseAction,
			ETriggerEvent::Started,
			this,
			&AFlashlightItem::HandleRightMouseInput
		);

		InputActionBindingHandles.Add(Binding.GetHandle());
	}
}

void AFlashlightItem::ResetInputActionBinding()
{
	if (InputActionBindingHandles.IsEmpty())
	{
		return;
	}

	if (!IsValid(Character))
	{
		InputActionBindingHandles.Empty();
		return;
	}

	APlayerController* PlayerController = Cast<APlayerController>(Character->GetController());
	if (!IsValid(PlayerController))
	{
		InputActionBindingHandles.Empty();
		return;
	}

	UEnhancedInputComponent* EnhancedInputComponent = Cast<UEnhancedInputComponent>(PlayerController->InputComponent);
	if (!IsValid(EnhancedInputComponent))
	{
		InputActionBindingHandles.Empty();
		return;
	}

	for (const uint32 BindingHandle : InputActionBindingHandles)
	{
		EnhancedInputComponent->RemoveBindingByHandle(BindingHandle);
	}

	InputActionBindingHandles.Empty();
}

void AFlashlightItem::HandleLeftMouseInput()
{
	if (IsGameplayItemInputBlocked()) return;
	if (!bIsEquipped || !IsValid(Character))
	{
		return;
	}

	// 좌클릭: 전원 ON/OFF만 변경.
	// OFF 상태가 되어도 bIsEquipped에는 영향을 주지 않는다.
	UseItem(Character);
}

void AFlashlightItem::HandleRightMouseInput()
{
	if (IsGameplayItemInputBlocked()) return;
	if (!bIsEquipped)
	{
		return;
	}

	// 우클릭: Zoom ON/OFF 토글.
	ToggleZoom();
}
#pragma endregion

#pragma region Zoom
void AFlashlightItem::ToggleZoom()
{
	if (IsGameplayItemInputBlocked()) return;
	if (!bIsEquipped)
	{
		return;
	}

	if (bIsZoomed)
	{
		StopZoom();
	}
	else
	{
		StartZoom();
	}
}

bool AFlashlightItem::StartZoom()
{
	if (IsGameplayItemInputBlocked()) return false;
	if (!bIsEquipped || !IsValid(Character))
	{
		return false;
	}

	if (bIsZoomed)
	{
		return true;
	}

	UPlayerCameraComponent* PlayerCameraComponent = GetPlayerCameraComponent();
	if (!IsValid(PlayerCameraComponent))
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: PlayerCameraComponent is invalid. Zoom request failed."), *GetName());
		return false;
	}

	FPlayerCameraZoomRequest ZoomRequest;
	ZoomRequest.TargetFOV = ZoomTargetFOV;
	ZoomRequest.BlendInSpeed = ZoomBlendInSpeed;
	ZoomRequest.BlendOutSpeed = ZoomBlendOutSpeed;
	ZoomRequest.Priority = ZoomPriority;

	ZoomRequestHandle = PlayerCameraComponent->RequestZoom(ZoomRequest);
	if (!ZoomRequestHandle.IsValid())
	{
		return false;
	}

	bIsZoomed = true;
	return true;
}

void AFlashlightItem::StopZoom()
{
	if (ZoomRequestHandle.IsValid())
	{
		if (UPlayerCameraComponent* PlayerCameraComponent = GetPlayerCameraComponent())
		{
			PlayerCameraComponent->ReleaseZoom(ZoomRequestHandle);
		}

		ZoomRequestHandle.Invalidate();
	}

	// 원래 손 위치 Getter로 복귀.
	bIsZoomed = false;
}

UPlayerCameraComponent* AFlashlightItem::GetPlayerCameraComponent() const
{
	if (!IsValid(Character))
	{
		return nullptr;
	}

	return Character->FindComponentByClass<UPlayerCameraComponent>();
}
#pragma endregion


void AFlashlightItem::ToggleFlashlight()
{
	if (bIsFlashlightOn)
	{
		TurnOffFlashlight();
		return;
	}
	TurnOnFlashlight();
}

bool AFlashlightItem::TurnOnFlashlight()
{
	if (bIsFlashlightOn) { return true; }
	if (!HasBatteryCharge())
	{
		SetLightEnabled(false);
		return false;
	}
	bIsFlashlightOn = true;
	RegisterLightForEnemyAI();
	StartBatteryDrain();

	if (bIsBroken)
	{
		StartFlickering();
	}
	else
	{
		SetLightEnabled(true);
	}
	return true;
}

void AFlashlightItem::TurnOffFlashlight()
{
	bIsFlashlightOn = false;
	StopBatteryDrain();
	StopFlickering();
	SetLightEnabled(false);
}

void AFlashlightItem::SetLightEnabled(bool bEnabled)
{
	if (!FlashlightLight) { return; }
	const bool bCanEnable = bEnabled && bIsFlashlightOn && HasBatteryCharge();
	FlashlightLight->SetVisibility(bCanEnable, true);
}

void AFlashlightItem::StartBatteryDrain()
{
	if (!GetWorld()) { return; }
	if (BatteryDrainAmount <= 0.0f || BatteryDrainInterval <= 0.0f)
	{
		return;
	}
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	if (TimerManager.IsTimerActive(BatteryDrainTimerHandle))
	{
		return;
	}

	TimerManager.SetTimer(
		BatteryDrainTimerHandle,
		this,
		&AFlashlightItem::DrainBattery,
		BatteryDrainInterval,
		true
	);
}

void AFlashlightItem::StopBatteryDrain()
{
	if (!GetWorld()) { return; }
	GetWorld()->GetTimerManager().ClearTimer(BatteryDrainTimerHandle);
}

void AFlashlightItem::DrainBattery()
{
	if (!bIsFlashlightOn)
	{
		StopBatteryDrain();
		return;
	}
	CurrentBatteryCharge = FMath::Max(0.0f, CurrentBatteryCharge - BatteryDrainAmount);
	if (!HasBatteryCharge())
	{
		HandleBatteryDepleted();
	}
}

void AFlashlightItem::HandleBatteryDepleted()
{
	CurrentBatteryCharge = 0.0f;
	bIsFlashlightOn = false;

	StopBatteryDrain();
	StopFlickering();
	SetLightEnabled(false);

	UE_LOG(LogTemp, Log, TEXT("%s: Flashlight battery depleted."), *GetName());
	NotifyDepletionChanged();
}

void AFlashlightItem::NotifyDepletionChanged() const
{
	if (!IsValid(Character)) { return; }
	if (UInventorySystemComponent* Inventory = Character->GetInventorySystemComponent())
	{
		Inventory->NotifyItemDepletionChanged(this);
	}
}

float AFlashlightItem::GetBatteryPercent() const
{
	if (MaxBatteryCharge <= UE_KINDA_SMALL_NUMBER)
	{
		return 0.0f;
	}

	return FMath::Clamp(CurrentBatteryCharge / MaxBatteryCharge, 0.0f, 1.0f);
}

bool AFlashlightItem::ReplaceBattery(ABatteryItem* BatteryItem)
{
	if (!IsValid(BatteryItem))
	{
		return false;
	}
	if (!BatteryItem->HasCharge())
	{
		return false;
	}
	const float NewCharge = BatteryItem->ConsumeBattery();

	return ReplaceBatteryByCharge(NewCharge);
}

bool AFlashlightItem::ReplaceBatteryByCharge(float NewBatteryCharge)
{
	if (NewBatteryCharge <= 0.0f)
	{
		return false;
	}

	const bool bWasTurnedOn = bIsFlashlightOn;
	const bool bWasDepleted = IsDepleted();

	/*
	 * 배터리 "교체"이므로 기존 잔량에 더하지 않고
	 * 새로운 배터리의 충전량으로 덮어쓴다.
	 */
	CurrentBatteryCharge = FMath::Clamp(
		NewBatteryCharge,
		0.0f,
		MaxBatteryCharge
	);
	if (bWasDepleted != IsDepleted()) { NotifyDepletionChanged(); }

	if (!HasBatteryCharge())
	{
		return false;
	}

	/*
	 * 배터리 고갈 시 bIsFlashlightOn이 false가 되므로,
	 * 기본적으로 새 배터리를 넣었다고 자동으로 켜지는 것은 아니다.
	 *
	 * 교체 전 켜져 있던 경우만 다시 켜는 정책이다.
	 * 왼손에 든 손전등은 켜는 입력이 따로 없으므로 바로 켠다.
	 */
	if (bWasTurnedOn || (bIsOffHand && bIsEquipped))
	{
		TurnOnFlashlight();
	}

	UE_LOG(
		LogTemp,
		Log,
		TEXT("%s: Battery replaced. Charge: %.1f / %.1f"),
		*GetName(),
		CurrentBatteryCharge,
		MaxBatteryCharge
	);

	return true;
}

void AFlashlightItem::ApplyFlashlightDamage(float DamageAmount)
{
	if (DamageAmount <= 0.0f || bIsBroken)
	{
		return;
	}

	CurrentDurability = FMath::Max(
		0.0f,
		CurrentDurability - DamageAmount
	);

	if (CurrentDurability <= UE_KINDA_SMALL_NUMBER)
	{
		BreakFlashlight();
	}
}

void AFlashlightItem::BreakFlashlight()
{
	if (bIsBroken)
	{
		return;
	}

	bIsBroken = true;
	CurrentDurability = 0.0f;

	if (bIsFlashlightOn && HasBatteryCharge())
	{
		StartFlickering();
	}

	UE_LOG(
		LogTemp,
		Warning,
		TEXT("%s: Flashlight has broken."),
		*GetName()
	);
}

void AFlashlightItem::RepairFlashlight()
{
	bIsBroken = false;
	CurrentDurability = MaxDurability;

	StopFlickering();

	if (bIsFlashlightOn && HasBatteryCharge())
	{
		SetLightEnabled(true);
	}
	else
	{
		SetLightEnabled(false);
	}
}

void AFlashlightItem::StartFlickering()
{
	if (!bIsBroken ||
		!bIsFlashlightOn ||
		!HasBatteryCharge())
	{
		return;
	}

	ScheduleNextFlicker();
}

void AFlashlightItem::StopFlickering()
{
	if (GetWorld())
	{
		GetWorld()->GetTimerManager().ClearTimer(FlickerTimerHandle);
	}

	/*
	 * 깜빡임이 끝났더라도 정상 상태이고 전원이 켜져 있다면
	 * 조명을 다시 켠다.
	 */
	if (!bIsBroken && bIsFlashlightOn && HasBatteryCharge())
	{
		SetLightEnabled(true);
	}
	else
	{
		SetLightEnabled(false);
	}
}

void AFlashlightItem::ScheduleNextFlicker()
{
	if (!GetWorld())
	{
		return;
	}

	const float SafeMinInterval =
		FMath::Max(0.01f, MinFlickerInterval);

	const float SafeMaxInterval =
		FMath::Max(SafeMinInterval, MaxFlickerInterval);

	const float NextInterval = FMath::FRandRange(
		SafeMinInterval,
		SafeMaxInterval
	);

	GetWorld()->GetTimerManager().SetTimer(
		FlickerTimerHandle,
		this,
		&AFlashlightItem::UpdateFlicker,
		NextInterval,
		false
	);
}

void AFlashlightItem::UpdateFlicker()
{
	if (!bIsBroken ||
		!bIsFlashlightOn ||
		!HasBatteryCharge())
	{
		StopFlickering();
		return;
	}

	const bool bShouldLightBeOn =
		FMath::FRand() <= FlickerOnProbability;

	SetLightEnabled(bShouldLightBeOn);

	ScheduleNextFlicker();
}
// ---- AI Light Perception: no additional Tick or fake sound -------------------
void AFlashlightItem::RegisterLightForEnemyAI()
{
	if (!IsValid(Character) || !IsValid(FlashlightLight)) return;
	if (UWorld* World = GetWorld())
	{
		if (UEnemyLightSourceSubsystem* Registry = World->GetSubsystem<UEnemyLightSourceSubsystem>())
		{
			Registry->RegisterPlayerSpotLight(FlashlightLight, this, Character);
		}
	}
}

void AFlashlightItem::UnregisterLightForEnemyAI()
{
	if (!IsValid(FlashlightLight)) return;
	if (UWorld* World = GetWorld())
	{
		if (UEnemyLightSourceSubsystem* Registry = World->GetSubsystem<UEnemyLightSourceSubsystem>())
		{
			Registry->UnregisterPlayerSpotLight(FlashlightLight);
		}
	}
}


void AFlashlightItem::OnGameplayItemInputBlockChanged(bool bBlocked)
{
	if (bBlocked && bIsZoomed) StopZoom();
	// Preserve existing light power, battery drain, and damage/flicker simulation.
}
