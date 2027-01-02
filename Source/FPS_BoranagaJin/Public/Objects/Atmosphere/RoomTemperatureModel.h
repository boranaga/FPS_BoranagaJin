#pragma once

#include "CoreMinimal.h"

class UTemperatureSettings;

/** What acts on the temperature of one room during a step. */
struct FRoomTemperatureInputs
{
	/** A regulator works, or the room never had one. */
	bool bControlled = true;
	float SetPoint = 21.f;
	float HeatLossScale = 1.f;
	double VolumeM3 = 1.0;
	/** Air that leaves through windows, m^3/s. */
	double WindowLeak = 0.0;
	/** Number of flames in the room. */
	double Flames = 0.0;
};

/** The temperature of rooms as plain math, without a world. */
namespace RoomTemperature
{
	/** Exact for constant inputs, so the length of the step does not matter. */
	FPS_BORANAGAJIN_API float Integrate(float Temperature, const FRoomTemperatureInputs& Inputs, const UTemperatureSettings& Settings, float DeltaSeconds);

	/** Two rooms with an open door. The heat of both together stays the same. */
	FPS_BORANAGAJIN_API void Exchange(float& TemperatureA, float& TemperatureB, double VolumeA, double VolumeB, float Rate, float DeltaSeconds);

	/** Danger of a hot room for an Enemy, 0..1. Cold is none. */
	FPS_BORANAGAJIN_API float GetEnemyHazard01(float Temperature, const UTemperatureSettings& Settings);
}
