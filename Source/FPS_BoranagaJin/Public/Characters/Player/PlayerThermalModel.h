#pragma once

#include "CoreMinimal.h"
#include "PlayerThermalModel.generated.h"

/**
 * How the player's body takes cold and heat. One number, the thermal load: -1 = freezing, 0 = comfortable, 1 = overheated.
 * It follows the temperature slowly, so a short way through a cold room is harmless. See Docs/RoomTemperature_Design.md.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerThermalSettings
{
	GENERATED_BODY()

	/** Temperatures (Celsius) where the body ends up at load -1, at load -0.5, and where the comfortable range starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal")
	FVector3f ColdTemperatures = FVector3f(-20.f, 0.f, 10.f);
	/** Where the comfortable range ends, and where the body ends up at load 1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal")
	FVector2f HeatTemperatures = FVector2f(35.f, 60.f);
	/** Time constant while it gets worse. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal", meta = (ClampMin = "0.1", Units = "s"))
	float WorsenTime = 90.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal", meta = (ClampMin = "0.1", Units = "s"))
	float RecoverTime = 30.f;

	/** Loads where the discomfort, the severe stage and the damage start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects")
	FVector3f Stages = FVector3f(0.25f, 0.5f, 0.9f);
	/** Stamina recovery in the worst case. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinStaminaRecovery = 0.4f;
	/** Movement speed in the worst cold. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float MinMoveSpeed = 0.85f;
	/** The weapon trembles by up to this many degrees in the worst cold. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ShiverDegrees = 0.35f;
	/** Damage per second where the damage starts (X) and at full load (Y). 0 = cold and heat never kill. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects")
	FVector2f DamagePerSecond = FVector2f(0.5f, 2.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Effects", meta = (ClampMin = "0.1", Units = "s"))
	float DamageInterval = 1.f;

	/** The breath can be seen below this temperature. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Look")
	float VaporTemperature = 10.f;
	/** Where the visible breath starts, in front of the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Thermal|Look")
	FVector VaporOffset = FVector(22.0, 0.0, -13.0);

	/** Load the body ends up with at this temperature. */
	float GetTarget(float Temperature) const;
	float Advance(float Load, float Temperature, float DeltaSeconds) const;

	float GetStaminaRecovery(float Load) const;
	float GetMoveSpeed(float Load) const;
	/** 0..1, only cold makes the player shiver. */
	float GetShiver01(float Load) const;
	/** 0..1 for the frost at the edge of the screen. */
	float GetFrost01(float Load) const;
	float GetDamagePerSecond(float Load) const;
	/** Degrees of pitch and yaw at a time in seconds. */
	FVector2f GetShiver(float Load, double Time) const;
};
