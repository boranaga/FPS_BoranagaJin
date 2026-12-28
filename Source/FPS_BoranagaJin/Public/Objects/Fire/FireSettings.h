#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "FireSettings.generated.h"

class UMaterialInterface;
class USoundBase;

/** Rules shared by every fire: Molotov, burning objects and burning characters. Project Settings > Game > Fire. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Fire"))
class FPS_BORANAGAJIN_API UFireSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Fire that touches leaked gas explodes. A room can opt out with ARoom::bAllowGasExplosion. */
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion")
	bool bEnableGasExplosion = true;
	/** Gas concentration of a room (0..1) that a fire in it sets off. */
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.001", ClampMax = "1.0", EditCondition = "bEnableGasExplosion"))
	float RoomGasThreshold = 0.04f;
	/** Radius = this * cube root of the gas in the room (m^3), within the two limits. */
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bEnableGasExplosion"))
	float RoomBlastRadiusPerGas = 150.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "1.0", Units = "cm", EditCondition = "bEnableGasExplosion"))
	float RoomBlastMinRadius = 300.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "1.0", Units = "cm", EditCondition = "bEnableGasExplosion"))
	float RoomBlastMaxRadius = 900.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.0", EditCondition = "bEnableGasExplosion"))
	float RoomBlastMaxDamage = 120.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.0", EditCondition = "bEnableGasExplosion"))
	float RoomBlastMinDamage = 20.f;
	/** Fire in the jet of a leaking pipe. */
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "1.0", Units = "cm", EditCondition = "bEnableGasExplosion"))
	float LeakBlastRadius = 250.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.0", EditCondition = "bEnableGasExplosion"))
	float LeakBlastMaxDamage = 60.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.0", EditCondition = "bEnableGasExplosion"))
	float LeakBlastMinDamage = 10.f;
	/** The same pipe does not explode again for this long. */
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion", meta = (ClampMin = "0.1", Units = "s", EditCondition = "bEnableGasExplosion"))
	float LeakBlastCooldown = 8.f;
	UPROPERTY(Config, EditAnywhere, Category = "Gas Explosion")
	TSoftObjectPtr<USoundBase> GasExplosionSound;

	/** At this oxygen concentration and above a fire burns normally. Below the room's SuffocationThreshold it goes out. */
	UPROPERTY(Config, EditAnywhere, Category = "Oxygen", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float NormalOxygen = 0.8f;
	/** How much faster a fire burns down just above the SuffocationThreshold. */
	UPROPERTY(Config, EditAnywhere, Category = "Oxygen", meta = (ClampMin = "1.0"))
	float ThinAirBurnRate = 4.f;

	/** Burnt floor under a fire. */
	UPROPERTY(Config, EditAnywhere, Category = "Spread")
	TSoftObjectPtr<UMaterialInterface> ScorchDecal;
	/** An object catches fire after touching a fire for this long. */
	UPROPERTY(Config, EditAnywhere, Category = "Spread", meta = (ClampMin = "0.0", Units = "s"))
	float ObjectIgniteDelay = 1.5f;

	/** A character that left the fire keeps burning. Used by burning objects; a Molotov has its own values in the data table. */
	UPROPERTY(Config, EditAnywhere, Category = "Burning Character", meta = (ClampMin = "0.0", Units = "s"))
	float AfterburnDuration = 3.f;
	UPROPERTY(Config, EditAnywhere, Category = "Burning Character", meta = (ClampMin = "0.0"))
	float AfterburnDamagePerSecond = 5.f;
	UPROPERTY(Config, EditAnywhere, Category = "Burning Character")
	TSoftObjectPtr<UMaterialInterface> BurnScreenMaterial;
	UPROPERTY(Config, EditAnywhere, Category = "Burning Character")
	TSoftObjectPtr<USoundBase> BurnLoopSound;
};
