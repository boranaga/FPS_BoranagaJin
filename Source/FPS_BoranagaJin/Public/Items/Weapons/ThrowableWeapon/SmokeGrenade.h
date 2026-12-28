#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "SmokeGrenade.generated.h"

/** The smoke itself is the payload of AThrowableWeaponProjectile (EThrowableProjectileType::SmokeGrenade). */
UCLASS()
class FPS_BORANAGAJIN_API ASmokeGrenade : public AThrowableWeapon
{
	GENERATED_BODY()

public:
	ASmokeGrenade();
};
