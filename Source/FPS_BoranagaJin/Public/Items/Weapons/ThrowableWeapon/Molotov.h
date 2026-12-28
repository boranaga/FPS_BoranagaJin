#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Molotov.generated.h"

/** The fire itself is the payload of AThrowableWeaponProjectile (EThrowableProjectileType::Molotov). */
UCLASS()
class FPS_BORANAGAJIN_API AMolotov : public AThrowableWeapon
{
	GENERATED_BODY()

public:
	AMolotov();
};
