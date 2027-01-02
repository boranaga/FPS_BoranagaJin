#include "Items/Weapons/Melee/MeleeWeapon.h"

#include "Camera/CameraComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerCameraComponent.h"
#include "Characters/Player/PlayerMeleeComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/StaminaComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "Interface/DamageInterface.h"
#include "Animations/PlayerCharacterAnimInstance.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Melee/MeleeHitTrace.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/Gas/GasImpactLibrary.h"
#include "Perception/AISense_Hearing.h"
#include "UI/MeleeAimWidget.h"

AMeleeWeapon::AMeleeWeapon()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bIsStackable = false;
	bIsWeapon = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(SceneRoot);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetGenerateOverlapEvents(false);
	WeaponMesh->SetCastShadow(false);
	WeaponMesh->SetCanEverAffectNavigation(false);
	WeaponMesh->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	WeaponMesh->SetVisibility(false);
}

#pragma region Item
void AMeleeWeapon::InitItem(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	if (!IsValid(NewCharacter)) { return; }
	Super::InitItem(NewCharacter, PickUpActor);
	if (!ItemPickUpClass && IsValid(PickUpActor)) { ItemPickUpClass = PickUpActor->GetClass(); }
	SetItemNum(1);
	bIsStackable = false;
	bIsWeapon = true;
	const APlayerController* Controller = Cast<APlayerController>(Character->GetController());
	if (!Controller || !InputMappingContext) { return; }
	if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer()))
	{
		Subsystem->AddMappingContext(InputMappingContext, 1);
	}
}

void AMeleeWeapon::InitItemPost(ACharacterPlayer* NewCharacter, AItemPickUp* PickUpActor)
{
	InitItem(NewCharacter, PickUpActor);
}

void AMeleeWeapon::LoadItemData()
{
	Super::LoadItemData();
	const UDataTable* Table = MeleeDataTable.LoadSynchronous();
	if (const FMeleeWeaponData* Row = Table ? Table->FindRow<FMeleeWeaponData>(ItemID, TEXT("MeleeWeapon")) : nullptr) { Data = *Row; }
	else { UE_LOG(LogTemp, Error, TEXT("%s has no row %s in its melee data table"), *GetName(), *ItemID.ToString()); }
	if (Data.Mesh) { WeaponMesh->SetStaticMesh(Data.Mesh); }
}

void AMeleeWeapon::OnActivateFromPool()
{
	Super::OnActivateFromPool();
	// The pool starts the tick. It is needed only in the hand.
	SetActorTickEnabled(false);
}

void AMeleeWeapon::OnDeactivateToPool()
{
	CancelQuickSwing();
	EndSwing();
	ResetInputActionBinding();
	HideFromHand();
	SetState(EMeleeWeaponState::Unequipped);
	Character = nullptr;
	ItemPickUp = nullptr;
	Super::OnDeactivateToPool();
}

void AMeleeWeapon::OnItemStateRestored()
{
	Super::OnItemStateRestored();
	SetItemNum(1);
	bIsWeapon = true;
	bIsStackable = false;
}

bool AMeleeWeapon::IsBusy() const
{
	return Swing.bActive || (State != EMeleeWeaponState::Idle && State != EMeleeWeaponState::Unequipped);
}

bool AMeleeWeapon::CanBeUnequipped() const
{
	// Lowering the guard takes no time. A swing is finished first, like a throw.
	return !Swing.bActive;
}

bool AMeleeWeapon::IsEquipFinished() const
{
	return State != EMeleeWeaponState::Unequipped && State != EMeleeWeaponState::Switching;
}

void AMeleeWeapon::Equip(ACharacterPlayer* TargetCharacter)
{
	if (!IsValid(TargetCharacter)) { return; }
	CancelQuickSwing();
	Character = TargetCharacter;
	AttachToHand(false);
	SetActorTickEnabled(true);
	bTakingOut = true;
	SetState(EMeleeWeaponState::Switching);
	PlaySound(Data.EquipSound, GetActorLocation());
}

void AMeleeWeapon::Unequip(ACharacterPlayer* TargetCharacter)
{
	if (!IsValid(TargetCharacter)) { return; }
	Character = TargetCharacter;
	EndSwing();
	ResetInputActionBinding();
	// Put away halfway through taking it out: back from where it is.
	const float Done = State == EMeleeWeaponState::Switching && bTakingOut ? SwitchTime - StateAge : 0.f;
	bTakingOut = false;
	SetState(EMeleeWeaponState::Switching);
	StateAge = FMath::Max(Done, 0.f);
	SetActorTickEnabled(true);
}

void AMeleeWeapon::SetInputActionBinding()
{
	const APlayerController* Controller = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr;
	if (!Input || !InputBindings.IsEmpty()) { return; }
	if (AttackAction) { InputBindings.Add(Input->BindAction(AttackAction, ETriggerEvent::Started, this, &AMeleeWeapon::PressAttack).GetHandle()); }
	if (GuardAction)
	{
		InputBindings.Add(Input->BindAction(GuardAction, ETriggerEvent::Started, this, &AMeleeWeapon::PressGuard).GetHandle());
		InputBindings.Add(Input->BindAction(GuardAction, ETriggerEvent::Completed, this, &AMeleeWeapon::ReleaseGuard).GetHandle());
		InputBindings.Add(Input->BindAction(GuardAction, ETriggerEvent::Canceled, this, &AMeleeWeapon::ReleaseGuard).GetHandle());
	}
}

void AMeleeWeapon::ResetInputActionBinding()
{
	const APlayerController* Controller = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (UEnhancedInputComponent* Input = Controller ? Cast<UEnhancedInputComponent>(Controller->InputComponent) : nullptr)
	{
		for (const uint32 Handle : InputBindings) { Input->RemoveBindingByHandle(Handle); }
	}
	InputBindings.Reset();
	bGuardHeld = false;
	bAttackBuffered = false;
}

void AMeleeWeapon::OnGameplayItemInputBlockChanged(bool bBlocked)
{
	// Nothing starts by itself when the menu is closed: the keys have to be pressed again.
	if (!bBlocked) { return; }
	bGuardHeld = false;
	bAttackBuffered = false;
	if (!IsQuickSwinging()) { EndSwing(); }
	if (State == EMeleeWeaponState::Swinging || State == EMeleeWeaponState::Guarding) { SetState(EMeleeWeaponState::Idle); }
}
#pragma endregion

#pragma region State
void AMeleeWeapon::SetState(EMeleeWeaponState NewState)
{
	State = NewState;
	StateAge = 0.f;
	SinceBlock = -1.f;
}

bool AMeleeWeapon::CanFight() const
{
	const UPlayerMovementComponent* Movement = IsValid(Character) ? Character->GetPlayerMovementComponent() : nullptr;
	return Movement && !Character->IsDead() && !Movement->IsProne() && !Movement->IsProneTransitioning() && !Movement->IsOnLadder();
}

UStaminaComponent* AMeleeWeapon::GetStamina() const
{
	return IsValid(Character) ? Character->GetStaminaComponent() : nullptr;
}

void AMeleeWeapon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	StateAge += DeltaTime;
	if (SinceBlock >= 0.f) { SinceBlock += DeltaTime; }

	if (Swing.bActive) { UpdateSwing(DeltaTime); }
	if (State == EMeleeWeaponState::Unequipped) { return; }

	if (State == EMeleeWeaponState::Switching)
	{
		if (StateAge < SwitchTime) { return; }
		if (bTakingOut)
		{
			SetState(EMeleeWeaponState::Idle);
			SetInputActionBinding();
		}
		else
		{
			HideFromHand();
			SetState(EMeleeWeaponState::Unequipped);
			SetActorTickEnabled(false);
			if (UInventorySystemComponent* Inventory = IsValid(Character) ? Character->GetInventorySystemComponent() : nullptr) { Inventory->HandleItemUnequipped(this); }
			return;
		}
	}
	if (State == EMeleeWeaponState::GuardBroken && StateAge >= GuardBreakTime) { SetState(EMeleeWeaponState::Idle); }

	const bool bCanFight = CanFight() && !IsGameplayItemInputBlocked();
	if (State == EMeleeWeaponState::Guarding && (!bGuardHeld || !bCanFight)) { SetState(EMeleeWeaponState::Idle); }
	else if (bGuardHeld && bCanFight)
	{
		// Also out of the recovery of a swing, but not out of its windup.
		const bool bRecovering = State == EMeleeWeaponState::Swinging && Swing.Age >= Swing.Timing.GetHitEnd() && Swing.BounceAt < 0.f;
		if (bRecovering) { EndSwing(); }
		if (State == EMeleeWeaponState::Idle || bRecovering) { SetState(EMeleeWeaponState::Guarding); }
	}
	UpdateAimWidget();
}

void AMeleeWeapon::PressAttack()
{
	if (IsGameplayItemInputBlocked() || !CanFight()) { return; }
	if (State == EMeleeWeaponState::Idle || State == EMeleeWeaponState::Guarding)
	{
		if (StartSwing(false)) { SetState(EMeleeWeaponState::Swinging); }
	}
	else if (State == EMeleeWeaponState::Swinging && Swing.GetEnd() - Swing.Age <= InputBufferTime) { bAttackBuffered = true; }
}

void AMeleeWeapon::PressGuard()
{
	if (!IsGameplayItemInputBlocked() && State != EMeleeWeaponState::GuardBroken) { bGuardHeld = true; }
}

void AMeleeWeapon::ReleaseGuard()
{
	bGuardHeld = false;
}

void AMeleeWeapon::NotifyBlocked()
{
	SinceBlock = 0.f;
	FVector View = GetActorLocation();
	FQuat Rotation;
	GetView(View, Rotation);
	const FVector Place = View + Rotation.GetForwardVector() * 50.f;
	PlaySound(Data.BlockSound, Place);
	MakeNoise(Place, BlockNoiseRange);
	if (Data.SparkEffect) { UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Data.SparkEffect, Place, (-Rotation.GetForwardVector()).Rotation()); }
}

void AMeleeWeapon::BreakGuard()
{
	// A new press is needed to block again.
	bGuardHeld = false;
	bAttackBuffered = false;
	SetState(EMeleeWeaponState::GuardBroken);
	PlaySound(Data.GuardBreakSound, GetActorLocation());
}
#pragma endregion

#pragma region Swing
bool AMeleeWeapon::StartQuickSwing()
{
	if (State != EMeleeWeaponState::Unequipped || !CanFight() || !StartSwing(true)) { return false; }
	AttachToHand(true);
	SetActorTickEnabled(true);
	return true;
}

void AMeleeWeapon::CancelQuickSwing()
{
	if (IsQuickSwinging()) { EndSwing(); }
}

bool AMeleeWeapon::StartSwing(bool bQuick)
{
	if (Swing.bActive) { return false; }
	const float Cost = Data.StaminaCost * (bQuick ? QuickStaminaScale : 1.f);
	UStaminaComponent* Stamina = GetStamina();
	if (Cost > 0.f && (!Stamina || !Stamina->ConsumeStamina(Cost))) { return false; }

	Swing = FSwing();
	Swing.bActive = true;
	Swing.bQuick = bQuick;
	// The left hand uses the mirrored poses, so it always swings from its own side.
	Swing.bFromRight = bQuick || SwingCount % 2 == 0;
	const float Scale = bQuick ? QuickTimeScale : 1.f;
	Swing.Timing = { Data.WindUpTime * Scale, Data.HitTime * Scale, Data.RecoveryTime * Scale };
	++SwingCount;
	bAttackBuffered = false;
	PlaySound(Data.SwingSound, GetActorLocation());
	return true;
}

void AMeleeWeapon::UpdateSwing(float DeltaTime)
{
	if (!CanFight())
	{
		EndSwing();
		return;
	}
	Swing.Age += DeltaTime;

	// Shown a little later after a hit, and in time again at the end.
	const float Paused = FMath::Min(Swing.PauseLeft, DeltaTime);
	Swing.PauseLeft -= Paused;
	const float Left = Swing.Timing.GetTotal() - Swing.PoseAge;
	const float TimeLeft = Swing.Timing.GetTotal() - Swing.Age + DeltaTime - Paused;
	Swing.PoseAge += (DeltaTime - Paused) * (TimeLeft > UE_KINDA_SMALL_NUMBER ? FMath::Max(Left / TimeLeft, 1.f) : 1.f);

	// In the order of their times, also when one frame covers all of them.
	while (Swing.bActive && Swing.BounceAt < 0.f && Swing.NextAngle < FMeleeHitTrace::NumAngles)
	{
		const float Part = static_cast<float>(Swing.NextAngle) / (FMeleeHitTrace::NumAngles - 1);
		if (!Swing.bObjectChecked && Part >= 0.5f)
		{
			if (Swing.Age < Swing.Timing.WindUp + Swing.Timing.Hit * 0.5f) { break; }
			Swing.bObjectChecked = true;
			CheckObject();
			continue;
		}
		if (Swing.Age < Swing.Timing.WindUp + Swing.Timing.Hit * Part) { break; }
		CheckEnemies(Swing.NextAngle++);
	}

	if (!Swing.bActive || Swing.Age < Swing.GetEnd()) { return; }
	const bool bAgain = bAttackBuffered && State == EMeleeWeaponState::Swinging;
	EndSwing();
	if (bAgain && !IsGameplayItemInputBlocked() && StartSwing(false)) { SetState(EMeleeWeaponState::Swinging); }
}

void AMeleeWeapon::EndSwing()
{
	if (!Swing.bActive) { return; }
	const bool bQuick = Swing.bQuick;
	Swing = FSwing();
	bAttackBuffered = false;
	if (State == EMeleeWeaponState::Swinging) { SetState(EMeleeWeaponState::Idle); }
	if (!bQuick) { return; }
	HideFromHand();
	SetActorTickEnabled(false);
	if (UPlayerMeleeComponent* Melee = IsValid(Character) ? Character->GetMeleeComponent() : nullptr) { Melee->HandleQuickSwingEnded(); }
}

bool AMeleeWeapon::GetView(FVector& OutLocation, FQuat& OutRotation) const
{
	const UCameraComponent* Camera = IsValid(Character) ? Character->GetCameraComponent() : nullptr;
	if (!Camera) { return false; }
	OutLocation = Camera->GetComponentLocation();
	OutRotation = Camera->GetComponentQuat();
	return true;
}

void AMeleeWeapon::CheckEnemies(int32 AngleIndex)
{
	FVector Start;
	FQuat View;
	if (Swing.Enemies.Num() >= MaxEnemiesPerSwing || !GetView(Start, View)) { return; }
	// The quick swing is shown with the left hand.
	const bool bFromRight = Swing.bFromRight && !Swing.bQuick;
	const float Angle = FMeleeHitTrace::GetAngle(AngleIndex) * (bFromRight ? 1.f : -1.f);
	TArray<FHitResult> Hits;
	FMeleeHitTrace::FindEnemies(*Character, Start, View.RotateVector(FRotator(0.f, Angle, 0.f).Vector()), Data.Reach, Hits);
	for (const FHitResult& Hit : Hits)
	{
		AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor());
		if (Swing.Enemies.Num() >= MaxEnemiesPerSwing) { return; }
		if (!Enemy || Swing.Enemies.Contains(Enemy)) { continue; }
		Swing.Enemies.Add(Enemy);
		HitEnemy(*Enemy, Hit);
		// Hurting it can have ended the swing.
		if (!Swing.bActive) { return; }
	}
}

void AMeleeWeapon::HitEnemy(AEnemyBase& Enemy, const FHitResult& Hit)
{
	const bool bImmune = Enemy.IsImmuneToMelee();
	FDamageParams Damage;
	Damage.DamageAmount = Data.EnemyDamage * (Swing.bQuick ? QuickDamageScale : 1.f);
	Damage.DamageType = EGameDamageType::Melee;
	Damage.DamageCauser = Character;
	Damage.InstigatorController = Character->GetController();
	Damage.HitBoneName = Hit.BoneName;
	Damage.ImpactPoint = Hit.ImpactPoint;
	Damage.HitDirection = (Hit.TraceEnd - Hit.TraceStart).GetSafeNormal();
	Damage.ImpulseDirection = (Enemy.GetActorLocation() - Character->GetActorLocation()).GetSafeNormal2D();
	Damage.ImpulseMagnitude = Data.PushSpeed;
	Damage.bMeleeWeapon = true;
	Damage.MeleeStaggerPower = Swing.bQuick ? FMath::Min(Data.StaggerPower, 1.f) : Data.StaggerPower;
	Enemy.ReceiveDamage(Damage);

	PlaySound(bImmune ? Data.ImmuneHitSound : Data.FleshHitSound, Hit.ImpactPoint);
	MakeNoise(Hit.ImpactPoint, bImmune ? HardNoiseRange : FleshNoiseRange);
	ShakeCamera();
	if (AimWidget) { AimWidget->ShowHit(!bImmune); }
	if (bImmune)
	{
		// One that feels it, in the same swing, takes the force out of it.
		if (!Swing.bHurtEnemy) { Bounce(ImmuneBounceTime, Hit); }
		return;
	}
	Swing.bHurtEnemy = true;
	Swing.PauseLeft = Data.HitPause;
}

void AMeleeWeapon::CheckObject()
{
	FVector Start;
	FQuat View;
	FHitResult Hit;
	if (!Swing.Enemies.IsEmpty() || !GetView(Start, View) || !FMeleeHitTrace::FindObject(*Character, Start, View.GetForwardVector(), Data.Reach, Hit)) { return; }
	// An Enemy in the rest of the swing counts more than the wall behind it.
	while (Swing.bActive && Swing.NextAngle < FMeleeHitTrace::NumAngles) { CheckEnemies(Swing.NextAngle++); }
	if (!Swing.bActive || !Swing.Enemies.IsEmpty()) { return; }

	AActor* Target = Hit.GetActor();
	PlaySound(Data.HardHitSound, Hit.ImpactPoint);
	MakeNoise(Hit.ImpactPoint, HardNoiseRange);
	ShakeCamera();
	if (!FMeleeHitTrace::IsBreakable(Target))
	{
		if (AimWidget) { AimWidget->ShowHit(false); }
		Bounce(WallBounceTime, Hit);
		return;
	}
	FDamageParams Damage;
	Damage.DamageAmount = Data.ObjectDamage * (Swing.bQuick ? QuickDamageScale : 1.f);
	Damage.DamageType = EGameDamageType::Melee;
	Damage.DamageCauser = Character;
	Damage.InstigatorController = Character->GetController();
	Damage.ImpactPoint = Hit.ImpactPoint;
	Damage.HitDirection = View.GetForwardVector();
	Damage.ImpulseDirection = Damage.HitDirection;
	Damage.bMeleeWeapon = true;
	if (AimWidget) { AimWidget->ShowHit(true); }
	if (ADestructibleWindow* Window = Cast<ADestructibleWindow>(Target)) { Window->ReceiveDamageAtHit(Damage, Hit); }
	else { FGasImpactLibrary::ApplyHitDamage(Target, Damage, Hit); }
}

void AMeleeWeapon::Bounce(float ExtraRecovery, const FHitResult& Hit)
{
	Swing.BounceAt = Swing.Age;
	Swing.ExtraRecovery = ExtraRecovery;
	if (Data.SparkEffect) { UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Data.SparkEffect, Hit.ImpactPoint, Hit.ImpactNormal.Rotation()); }
}
#pragma endregion

#pragma region Presentation
FThrowArmPose AMeleeWeapon::EvaluatePose(const FMeleeMotionSettings& Settings, int32& OutPoseId) const
{
	if (Swing.bActive)
	{
		const bool bBounced = Swing.BounceAt >= 0.f;
		OutPoseId = SwingCount * 2 + (bBounced ? 1 : 0) + 10;
		return bBounced ? Settings.EvaluateBounce(Swing.Age - Swing.BounceAt, Swing.GetEnd() - Swing.BounceAt)
			: Settings.EvaluateSwing(Swing.bFromRight, Swing.Timing, Swing.PoseAge);
	}
	OutPoseId = static_cast<int32>(State);
	switch (State)
	{
	case EMeleeWeaponState::Switching:
		if (!bTakingOut) { OutPoseId = 9; }
		return Settings.EvaluateSwitch(bTakingOut, StateAge, SwitchTime);
	case EMeleeWeaponState::Guarding:
		return Settings.EvaluateGuard(SinceBlock);
	case EMeleeWeaponState::GuardBroken:
		return Settings.EvaluateBounce(StateAge, GuardBreakTime);
	default:
		return FMeleeMotionSettings::ToPose(Settings.Ready);
	}
}

void AMeleeWeapon::AttachToHand(bool bLeft)
{
	USkeletalMeshComponent* Arms = IsValid(Character) ? Character->GetArmMesh() : nullptr;
	if (!Arms) { return; }
	AttachToComponent(Arms, FAttachmentTransformRules::SnapToTargetNotIncludingScale, bLeft ? TEXT("hand_l") : TEXT("hand_r"));
	// The axes of hand_l point the other way in all three directions. Turning the mesh around its Z axis mirrors the grip without mirroring the mesh.
	const FQuat Rotation = Data.GripRotation.Quaternion() * (bLeft ? FQuat(FVector::ZAxisVector, UE_PI) : FQuat::Identity);
	const FVector Palm = bLeft ? -Data.GripLocation : Data.GripLocation;
	WeaponMesh->SetRelativeLocationAndRotation(Palm - Rotation.RotateVector(Data.GripPoint), Rotation);
	WeaponMesh->SetVisibility(true);
}

void AMeleeWeapon::HideFromHand()
{
	WeaponMesh->SetVisibility(false);
	if (GetAttachParentActor()) { DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); }
	RemoveAimWidget();
}

void AMeleeWeapon::PlaySound(USoundBase* Sound, const FVector& Location) const
{
	if (Sound) { UGameplayStatics::PlaySoundAtLocation(this, Sound, Location); }
}

void AMeleeWeapon::MakeNoise(const FVector& Location, float Range) const
{
	// An ordinary noise: Enemies come to look. Not the tag of bullet impacts, which they take for a danger.
	if (Range > 0.f) { UAISense_Hearing::ReportNoiseEvent(GetWorld(), Location, 1.f, Character, Range, TEXT("MeleeImpact")); }
}

void AMeleeWeapon::ShakeCamera() const
{
	UPlayerCameraComponent* Camera = IsValid(Character) ? Character->GetPlayerCameraComponent() : nullptr;
	if (Camera && Data.HitCameraShake) { Camera->RequestCameraShake(Data.HitCameraShake, Data.HitCameraShakeScale); }
}

void AMeleeWeapon::UpdateAimWidget()
{
	APlayerController* Controller = IsValid(Character) ? Cast<APlayerController>(Character->GetController()) : nullptr;
	if (!AimWidget)
	{
		if (!Controller || !Controller->IsLocalController() || !Controller->GetLocalPlayer() || !Controller->GetLocalPlayer()->ViewportClient) { return; }
		AimWidget = CreateWidget<UMeleeAimWidget>(Controller, UMeleeAimWidget::StaticClass());
		if (!AimWidget) { return; }
		AimWidget->AddToViewport();
	}
	const bool bShow = State != EMeleeWeaponState::Switching && !IsGameplayItemInputBlocked();
	AimWidget->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
}

void AMeleeWeapon::RemoveAimWidget()
{
	if (AimWidget) { AimWidget->RemoveFromParent(); }
	AimWidget = nullptr;
}
#pragma endregion
