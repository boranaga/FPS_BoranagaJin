#include "Items/Weapons/ThrowableWeapon/Flare.h"

#include "Camera/CameraComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/StaticMeshComponent.h"
#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h"
#include "ObjectPoolSubsystem.h"

AFlare::AFlare()
{
	ItemName = EItemName::ItemName_Flare;
	Burn = CreateDefaultSubobject<UFlareBurnComponent>(TEXT("Burn"));
	Burn->SetupAttachment(HandMesh, UFlareBurnComponent::TipSocket);
}

void AFlare::BeginPlay()
{
	Super::BeginPlay();
	Burn->SetHeld(true);
	Burn->OnBurntOut.AddUObject(this, &AFlare::HandleBurntOut);
}

bool AFlare::IsLit() const { return Burn && Burn->IsBurning(); }

void AFlare::OnAimStarted()
{
	const AThrowableWeaponProjectile* Projectile = FireData.ProjectileClass ? FireData.ProjectileClass.GetDefaultObject() : nullptr;
	const FThrowableWeaponProjectileData* Data = Projectile ? Projectile->FindProjectileData() : nullptr;
	if (IsLit() || !Data || !IsValid(Character)) { return; }
	Burn->SetAnchor(Character->GetCameraComponent());
	Burn->Ignite(Data->Flare, Data->TrailEffect);
	if (IsLit()) { ConsumeAmmo(FireData.AmmoCost); }
}

void AFlare::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsLit()) { return; }
	if (!IsValid(Character) || Character->IsDead()) { DropLit(); return; }
	// Once the arm swings, the flare still leaves the hand burning.
	Burn->SetMinimumSecondsLeft(IsFiring() ? 1.f : 0.f);
}

void AFlare::OnProjectileLaunched(AThrowableWeaponProjectile* Projectile)
{
	Projectile->LightFlare(Burn);
}

void AFlare::HandleBurntOut()
{
	if (IsAiming()) { SetState(EThrowableWeaponStateType::Idle); }
	UpdateHandMesh();
}

void AFlare::Unequip(ACharacterPlayer* TargetCharacter)
{
	DropLit();
	Super::Unequip(TargetCharacter);
}

void AFlare::OnDeactivateToPool()
{
	DropLit();
	Super::OnDeactivateToPool();
}

void AFlare::DropLit()
{
	if (!IsLit()) { return; }
	UObjectPoolSubsystem* Pool = GetWorld() ? GetWorld()->GetSubsystem<UObjectPoolSubsystem>() : nullptr;
	const AThrowableWeaponProjectile* Default = FireData.ProjectileClass ? FireData.ProjectileClass.GetDefaultObject() : nullptr;
	FThrowableProjectileTrajectoryPhysics Physics;
	if (Pool && Default && IsValid(Character) && Default->GetTrajectoryPhysics(Physics))
	{
		const FVector Location = GetLaunchLocation(Physics);
		if (AThrowableWeaponProjectile* Projectile = Pool->SpawnFromPool<AThrowableWeaponProjectile>(FireData.ProjectileClass, Location, Character->GetActorRotation()))
		{
			Projectile->InitProjectile(Character, this);
			if (Projectile->LaunchProjectile(Location, Character->GetActorForwardVector() - FVector::UpVector, 100.f)) { Projectile->LightFlare(Burn); }
			else { Projectile->DeactivateProjectile(); }
		}
	}
	Burn->Extinguish();
	UpdateHandMesh();
}
