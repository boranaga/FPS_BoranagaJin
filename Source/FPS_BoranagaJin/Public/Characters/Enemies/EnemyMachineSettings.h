#pragma once

#include "CoreMinimal.h"
#include "EnemyMachineSettings.generated.h"

/**
 * When an Enemy presses the ON / OFF panel of an APowerGenerator or an ATemperatureRegulator (Docs/EnemyAI_Design.md 12.44).
 * Independent of bEnableEnvironmentalActions, which is for lights, doors and props.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyMachineSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines")
	bool bEnable = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines")
	bool bTurnOffGenerators = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines")
	bool bTurnOffRegulators = true;
	/** Turns on again what the player or an Enemy turned off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines")
	bool bTurnOn = true;

	/** It does not go to a panel farther away than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "100.0", Units = "cm"))
	float MaxDistance = 3000.f;
	/** Highest button it reaches, above the floor in front of the panel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "cm"))
	float ReachHeight = 285.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "1.0", Units = "s"))
	float ApproachTimeout = 20.f;

	/** Chance that the player is or soon will be in a room of the machine, less the distance. Below this it is left alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinimumScore = 0.25f;
	/** A panel this close to where the player was just seen is not turned off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "cm"))
	float MinPlayerDistance = 600.f;

	/** A generator turned off by an Enemy stays off at least this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float DarkHoldTime = 45.f;
	/** The same for a temperature regulator: a room needs minutes to get cold. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float ColdHoldTime = 300.f;

	/** From one machine to the next, for each Enemy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float EnemyCooldown = 60.f;
	/** Until Enemies turn the same machine off again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float TurnOffCooldown = 180.f;
	/** Until Enemies turn the same machine on again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float TurnOnCooldown = 60.f;
	/** A machine the player turned on or repaired is left alone this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Machines", meta = (ClampMin = "0.0", Units = "s"))
	float PlayerRestoredProtection = 120.f;
};
