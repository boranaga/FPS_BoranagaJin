#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TemperatureSettings.generated.h"

class UMaterialInterface;
class UNiagaraSystem;

/** Rules shared by every room temperature, in degrees Celsius. Project Settings > Game > Temperature. See Docs/RoomTemperature_Design.md. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Temperature"))
class FPS_BORANAGAJIN_API UTemperatureSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Off: every place is as warm as ComfortTemperature. */
	UPROPERTY(Config, EditAnywhere, Category = "Temperature")
	bool bEnableTemperature = true;
	/** Outside of every room. The walls of a heated up room also cool down to this. */
	UPROPERTY(Config, EditAnywhere, Category = "Temperature")
	float ComfortTemperature = 21.f;
	/** What a room without a working regulator or with a broken window drifts to. */
	UPROPERTY(Config, EditAnywhere, Category = "Temperature")
	float ExteriorTemperature = -60.f;
	UPROPERTY(Config, EditAnywhere, Category = "Temperature")
	float MaxTemperature = 120.f;

	/** Share per second by which a working regulator brings a room back to its set point. */
	UPROPERTY(Config, EditAnywhere, Category = "Rates", meta = (ClampMin = "0.0"))
	float RegulationRate = 0.01f;
	/** The same for the way to the exterior temperature while no regulator works. 0.001: 21 to 0 degrees in 5 minutes. */
	UPROPERTY(Config, EditAnywhere, Category = "Rates", meta = (ClampMin = "0.0"))
	float EnvelopeRate = 0.001f;
	/** Turns the air that leaks through a window (m^3/s) into heat loss. */
	UPROPERTY(Config, EditAnywhere, Category = "Rates", meta = (ClampMin = "0.0"))
	float WindowCoolingScale = 0.25f;
	/** Share per second by which two rooms with an open door even out. Much slower than their air. */
	UPROPERTY(Config, EditAnywhere, Category = "Rates", meta = (ClampMin = "0.0"))
	float RoomExchangeRate = 0.02f;

	/** Heat of one flame, in degrees * m^3 per second. */
	UPROPERTY(Config, EditAnywhere, Category = "Fire", meta = (ClampMin = "0.0"))
	float HeatPerFlame = 50.f;
	/** A burning object counts as this many flames. */
	UPROPERTY(Config, EditAnywhere, Category = "Fire", meta = (ClampMin = "0.0"))
	float FlamesPerObject = 4.f;
	/** A fire feels warm up to this distance. */
	UPROPERTY(Config, EditAnywhere, Category = "Fire", meta = (ClampMin = "1.0", Units = "cm"))
	float FireWarmthRadius = 400.f;
	/** Degrees a fire adds to what a body next to it feels. It never makes a cold room too hot. */
	UPROPERTY(Config, EditAnywhere, Category = "Fire", meta = (ClampMin = "0.0"))
	float FireWarmth = 25.f;

	/** Enemies do not mind the cold. Above this temperature a room starts to count as dangerous for them. */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy")
	float EnemyHeatStart = 40.f;
	UPROPERTY(Config, EditAnywhere, Category = "Enemy")
	float EnemyHeatFull = 60.f;
	/** Hazard at EnemyHeatFull. An Enemy keeps away from a room at its HazardAvoidThreshold (0.6). */
	UPROPERTY(Config, EditAnywhere, Category = "Enemy", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float EnemyHeatHazard = 0.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Player")
	TSoftObjectPtr<UMaterialInterface> FrostScreenMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/BORANAGA/Effect/Temperature/M_FrostScreen.M_FrostScreen")));
	/** One visible breath. */
	UPROPERTY(Config, EditAnywhere, Category = "Player")
	TSoftObjectPtr<UNiagaraSystem> BreathVapor = TSoftObjectPtr<UNiagaraSystem>(FSoftObjectPath(TEXT("/Game/BORANAGA/Effect/Temperature/NS_BreathVapor.NS_BreathVapor")));
};
