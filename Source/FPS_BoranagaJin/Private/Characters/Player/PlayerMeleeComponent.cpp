#include "Characters/Player/PlayerMeleeComponent.h"

#include "Camera/CameraComponent.h"
#include "Characters/DamageParams.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/StaminaComponent.h"
#include "Items/InventorySystemComponent.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Items/Weapons/Weapon.h"

UPlayerMeleeComponent::UPlayerMeleeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

ACharacterPlayer* UPlayerMeleeComponent::GetPlayer() const
{
	return Cast<ACharacterPlayer>(GetOwner());
}

void UPlayerMeleeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelQuickMelee();
	Super::EndPlay(EndPlayReason);
}

#pragma region Quick melee
void UPlayerMeleeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const ACharacterPlayer* Player = GetPlayer();
	const UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
	// A menu, a ladder, a knock down, death, or the weapon was dropped.
	const bool bGoesOn = Inventory && GetQuickWeapon() && !Inventory->IsInputBlockedBesidesQuickMelee() && Inventory->GetOwnedMeleeWeapon() == GetQuickWeapon();
	if (!bGoesOn) { CancelQuickMelee(); }
}

AMeleeWeapon* UPlayerMeleeComponent::GetQuickWeapon() const
{
	AMeleeWeapon* Weapon = QuickWeapon.Get();
	return IsValid(Weapon) && Weapon->IsQuickSwinging() ? Weapon : nullptr;
}

void UPlayerMeleeComponent::HandleQuickMeleePressed()
{
	const ACharacterPlayer* Player = GetPlayer();
	UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
	if (!Inventory || Inventory->IsGameplayItemInputBlocked()) { return; }
	if (AMeleeWeapon* Held = Inventory->GetHeldMeleeWeapon())
	{
		Held->PressAttack();
		return;
	}
	if (!Inventory->GetOwnedMeleeWeapon() || Inventory->IsSwitchingItem()) { return; }
	// The left hand holds the flashlight, or there is no gun that stays in the right one.
	if (!Inventory->GetHeldWeapon() || Inventory->IsOffHandFlashlightActive()) { Inventory->SelectQuickSlot(UInventorySystemComponent::MeleeQuickSlotIndex); }
	else { TryQuickMelee(); }
}

bool UPlayerMeleeComponent::TryQuickMelee()
{
	const ACharacterPlayer* Player = GetPlayer();
	UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
	if (!Inventory || GetQuickWeapon() || Inventory->IsGameplayItemInputBlocked() || Inventory->IsSwitchingItem() || Inventory->IsOffHandFlashlightActive()) { return false; }
	const AWeapon* Gun = Inventory->GetHeldWeapon();
	AMeleeWeapon* Weapon = Inventory->GetOwnedMeleeWeapon();
	const UPickupMotionComponent* Pickup = Player->GetPickupMotionComponent();
	if (!Gun || !Gun->IsEquipFinished() || !Weapon || (Pickup && Pickup->IsPlaying()) || !Weapon->StartQuickSwing()) { return false; }
	QuickWeapon = Weapon;
	// Stops firing, aiming and reloading.
	Inventory->SetGameplayItemInputBlockedByQuickMelee(true);
	SetComponentTickEnabled(true);
	return true;
}

void UPlayerMeleeComponent::CancelQuickMelee()
{
	if (AMeleeWeapon* Weapon = GetQuickWeapon()) { Weapon->CancelQuickSwing(); }
	HandleQuickSwingEnded();
}

void UPlayerMeleeComponent::HandleQuickSwingEnded()
{
	QuickWeapon.Reset();
	SetComponentTickEnabled(false);
	const ACharacterPlayer* Player = GetPlayer();
	if (UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr) { Inventory->SetGameplayItemInputBlockedByQuickMelee(false); }
}
#pragma endregion

#pragma region Block
bool UPlayerMeleeComponent::IsGuarding() const
{
	const ACharacterPlayer* Player = GetPlayer();
	const UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
	const AMeleeWeapon* Weapon = Inventory ? Inventory->GetHeldMeleeWeapon() : nullptr;
	return Weapon && Weapon->GetState() == EMeleeWeaponState::Guarding;
}

bool UPlayerMeleeComponent::ResolveGuard(FDamageParams& Damage)
{
	const ACharacterPlayer* Player = GetPlayer();
	const UInventorySystemComponent* Inventory = Player ? Player->GetInventorySystemComponent() : nullptr;
	AMeleeWeapon* Weapon = Inventory ? Inventory->GetHeldMeleeWeapon() : nullptr;
	if (!Weapon || !Weapon->IsGuardActive() || Damage.DamageType != EGameDamageType::Melee) { return false; }
	// Bullets have the type Melee, too, but never come from an Enemy itself.
	AEnemyBase* Enemy = Cast<AEnemyBase>(Damage.DamageCauser);
	if (!Enemy || !Enemy->CanAttackBeBlocked()) { return false; }

	const UCameraComponent* Camera = Player->GetCameraComponent();
	const FVector Forward = FRotator(0.f, Camera ? Camera->GetComponentRotation().Yaw : Player->GetActorRotation().Yaw, 0.f).Vector();
	const FVector ToEnemy = (Enemy->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
	// Right above the player it has no direction: it is not in front.
	if ((Forward | ToEnemy) < FMath::Cos(FMath::DegreesToRadians(GuardHalfAngle))) { return false; }

	const FMeleeWeaponData& Data = Weapon->GetData();
	UStaminaComponent* Stamina = Player->GetStaminaComponent();
	if (Data.BlockStaminaCost > 0.f && (!Stamina || !Stamina->ConsumeStamina(Data.BlockStaminaCost)))
	{
		Weapon->BreakGuard();
		return false;
	}
	// Never all of it: breathing, heartbeat and the health display follow the damage.
	Damage.DamageAmount *= 1.f - FMath::Clamp(Data.BlockDamageReduction, 0.f, MaxDamageReduction);
	Damage.bBlocked = true;
	Weapon->NotifyBlocked();
	if (UEnemyStateMachineComponent* State = Enemy->GetStateMachineComponent()) { State->NotifyAttackBlocked(); }
	return true;
}
#pragma endregion
