#include "Characters/Player/PlayerThermalModel.h"

namespace
{
	/** Value from From to To while X goes from Start to End. */
	float Ramp(float X, float Start, float End, float From, float To)
	{
		return End > Start ? FMath::Lerp(From, To, FMath::Clamp((X - Start) / (End - Start), 0.f, 1.f)) : (X >= End ? To : From);
	}
}

float FPlayerThermalSettings::GetTarget(float Temperature) const
{
	if (Temperature < ColdTemperatures.Z)
	{
		return Temperature < ColdTemperatures.Y ? Ramp(Temperature, ColdTemperatures.X, ColdTemperatures.Y, -1.f, -0.5f)
			: Ramp(Temperature, ColdTemperatures.Y, ColdTemperatures.Z, -0.5f, 0.f);
	}
	return Temperature > HeatTemperatures.X ? Ramp(Temperature, HeatTemperatures.X, HeatTemperatures.Y, 0.f, 1.f) : 0.f;
}

float FPlayerThermalSettings::Advance(float Load, float Temperature, float DeltaSeconds) const
{
	if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) { return Load; }
	const float Target = GetTarget(Temperature);
	const bool bWorse = Target * Load >= 0.f && FMath::Abs(Target) > FMath::Abs(Load);
	const float Next = Target + (Load - Target) * FMath::Exp(-DeltaSeconds / FMath::Max(0.1f, bWorse ? WorsenTime : RecoverTime));
	return FMath::Clamp(Next, -1.f, 1.f);
}

float FPlayerThermalSettings::GetStaminaRecovery(float Load) const { return Ramp(FMath::Abs(Load), Stages.X, Stages.Z, 1.f, MinStaminaRecovery); }
float FPlayerThermalSettings::GetMoveSpeed(float Load) const { return Ramp(-Load, Stages.Y, Stages.Z, 1.f, MinMoveSpeed); }
float FPlayerThermalSettings::GetShiver01(float Load) const { return Ramp(-Load, Stages.Y, Stages.Z, 0.f, 1.f); }
float FPlayerThermalSettings::GetFrost01(float Load) const { return Ramp(-Load, Stages.X, 1.f, 0.f, 1.f); }

float FPlayerThermalSettings::GetDamagePerSecond(float Load) const
{
	const float Amount = FMath::Abs(Load);
	return Amount < Stages.Z ? 0.f : FMath::Max(0.f, Ramp(Amount, Stages.Z, 1.f, DamagePerSecond.X, DamagePerSecond.Y));
}

FVector2f FPlayerThermalSettings::GetShiver(float Load, double Time) const
{
	const float Degrees = ShiverDegrees * GetShiver01(Load);
	if (Degrees <= 0.f) { return FVector2f::ZeroVector; }
	// Fast trembling that comes in bursts, like a real shiver.
	const float Burst = 0.55f + 0.45f * static_cast<float>(FMath::Sin(Time * 2.3) * FMath::Sin(Time * 1.1 + 0.7));
	const float Pitch = static_cast<float>(0.7 * FMath::Sin(Time * 54.0) + 0.3 * FMath::Sin(Time * 83.0 + 1.3));
	const float Yaw = static_cast<float>(0.6 * FMath::Sin(Time * 47.0 + 0.5) + 0.4 * FMath::Sin(Time * 71.0));
	return FVector2f(Pitch, 0.6f * Yaw) * (Degrees * Burst);
}
