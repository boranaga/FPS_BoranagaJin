#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "ChemLight.generated.h"

/** A glow stick to mark a place. It glows once it is thrown, and lies there as an AChemLightMarker. */
UCLASS()
class FPS_BORANAGAJIN_API AChemLight : public AThrowableWeapon
{
	GENERATED_BODY()

public:
	AChemLight();
};
