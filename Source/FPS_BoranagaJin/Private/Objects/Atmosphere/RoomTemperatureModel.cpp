#include "Objects/Atmosphere/RoomTemperatureModel.h"

#include "Objects/Atmosphere/TemperatureSettings.h"

float RoomTemperature::Integrate(float Temperature, const FRoomTemperatureInputs& Inputs, const UTemperatureSettings& Settings, float DeltaSeconds)
{
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) { return Temperature; }
	const double Volume = FMath::Max(0.01, Inputs.VolumeM3);
	double Rate = 0.0, Pull = 0.0;
	const auto PullTo = [&Rate, &Pull](double Target, double Share)
	{
		Share = FMath::Max(0.0, Share);
		Rate += Share;
		Pull += Share * Target;
	};

	if (Inputs.bControlled) { PullTo(Inputs.SetPoint, Settings.RegulationRate); }
	else
	{
		PullTo(Settings.ExteriorTemperature, Settings.EnvelopeRate * Inputs.HeatLossScale);
		// The walls soak up the heat of a fire. They never cool a room below normal: a cold store without power gets no colder by itself.
		const float Walls = FMath::Max(Inputs.SetPoint, Settings.ComfortTemperature);
		if (Temperature > Walls) { PullTo(Walls, Settings.RegulationRate); }
	}
	PullTo(Settings.ExteriorTemperature, Settings.WindowCoolingScale * Inputs.WindowLeak / Volume);

	const double Heating = FMath::Max(0.0, Inputs.Flames) * Settings.HeatPerFlame / Volume;
	double Next = Temperature + Heating * DeltaSeconds;
	if (Rate > 0.0)
	{
		const double Equilibrium = (Pull + Heating) / Rate;
		Next = Equilibrium + (Temperature - Equilibrium) * FMath::Exp(-Rate * DeltaSeconds);
	}
	return static_cast<float>(FMath::Clamp(Next, -273.0, static_cast<double>(Settings.MaxTemperature)));
}

void RoomTemperature::Exchange(float& TemperatureA, float& TemperatureB, double VolumeA, double VolumeB, float Rate, float DeltaSeconds)
{
	if (!(Rate > 0.f) || !(DeltaSeconds > 0.f) || !(VolumeA > 0.0) || !(VolumeB > 0.0)) { return; }
	const double Effective = VolumeA * VolumeB / (VolumeA + VolumeB);
	const double Heat = (static_cast<double>(TemperatureA) - TemperatureB) * Effective * (1.0 - FMath::Exp(-static_cast<double>(Rate) * DeltaSeconds));
	TemperatureA = static_cast<float>(TemperatureA - Heat / VolumeA);
	TemperatureB = static_cast<float>(TemperatureB + Heat / VolumeB);
}

float RoomTemperature::GetEnemyHazard01(float Temperature, const UTemperatureSettings& Settings)
{
	const float Span = FMath::Max(0.1f, Settings.EnemyHeatFull - Settings.EnemyHeatStart);
	return FMath::Clamp((Temperature - Settings.EnemyHeatStart) / Span, 0.f, 1.f) * FMath::Clamp(Settings.EnemyHeatHazard, 0.f, 1.f);
}
