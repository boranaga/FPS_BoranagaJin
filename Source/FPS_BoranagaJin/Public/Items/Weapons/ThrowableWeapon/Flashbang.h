#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Flashbang.generated.h"

/** The flash itself is the payload of AThrowableWeaponProjectile (EThrowableProjectileType::Flashbang). */
UCLASS()
class FPS_BORANAGAJIN_API AFlashbang : public AThrowableWeapon
{
	GENERATED_BODY()

public:
	AFlashbang();
};
