#include "Characters/Player/PlayerHeartbeatModel.h"

namespace
{
	float HeartFinite(float Value, float Fallback)
	{
		return FMath::IsFinite(Value) ? Value : Fallback;
	}

	float HeartClamp01(float Value)
	{
		return FMath::Clamp(HeartFinite(Value, 0.f), 0.f, 1.f);
	}

	/** Exact for any frame rate. HalfLife: X up, Y down. */
	float HeartApproach(float Current, float Target, float DeltaTime, const FVector2f& HalfLife)
	{
		return Current + (Target - Current) * (1.f - FMath::Pow(2.f, -DeltaTime / (Target > Current ? HalfLife.X : HalfLife.Y)));
	}

	void SanitizeHalfLife(FVector2f& HalfLife, const FVector2f& Fallback)
	{
		HalfLife.X = FMath::Max(HeartFinite(HalfLife.X, Fallback.X), 0.01f);
		HalfLife.Y = FMath::Max(HeartFinite(HalfLife.Y, Fallback.Y), 0.01f);
	}
}

void FPlayerHeartbeatSettings::Sanitize()
{
	const FPlayerHeartbeatSettings Default;
	Volume = FMath::Clamp(HeartFinite(Volume, 1.f), 0.f, 4.f);
	BeatsPerMinute.X = FMath::Clamp(HeartFinite(BeatsPerMinute.X, Default.BeatsPerMinute.X), 20.f, 300.f);
	BeatsPerMinute.Y = FMath::Clamp(HeartFinite(BeatsPerMinute.Y, Default.BeatsPerMinute.Y), 20.f, 300.f);
	for (float* Weight : { &ExertionRate, &FearRate, &InjuryRate, &HypoxiaRate, &ShockRate, &FearDanger, &HypoxiaDanger, &ShockDanger,
		&ExertionVolume, &MinVolume, &HabituatedVolume, &HuntingFear, &SeenFear, &HitShock, &MaxShock }) { *Weight = HeartClamp01(*Weight); }
	SanitizeHalfLife(ExertionHalfLife, Default.ExertionHalfLife);
	SanitizeHalfLife(HabituationHalfLife, Default.HabituationHalfLife);
	SanitizeHalfLife(FearHalfLife, Default.FearHalfLife);
	ShockHalfLife = FMath::Max(HeartFinite(ShockHalfLife, Default.ShockHalfLife), 0.01f);
	PaceEnter.X = HeartFinite(PaceEnter.X, Default.PaceEnter.X);
	PaceEnter.Y = FMath::Max(HeartFinite(PaceEnter.Y, Default.PaceEnter.Y), PaceEnter.X);
	PaceHysteresis = FMath::Max(HeartFinite(PaceHysteresis, Default.PaceHysteresis), 0.f);
	HabituationRange = FMath::Clamp(HeartFinite(HabituationRange, Default.HabituationRange), 0.01f, 1.f);
	FearDistance.X = FMath::Max(HeartFinite(FearDistance.X, Default.FearDistance.X), 0.f);
	FearDistance.Y = FMath::Max(HeartFinite(FearDistance.Y, Default.FearDistance.Y), FearDistance.X + 1.f);
	FearExponent = FMath::Clamp(HeartFinite(FearExponent, Default.FearExponent), 0.1f, 5.f);
	SightMemory = FMath::Max(HeartFinite(SightMemory, Default.SightMemory), 0.f);
	SightInterval = FMath::Max(HeartFinite(SightInterval, Default.SightInterval), 0.05f);
	GasSightOpticalDepth = FMath::Max(HeartFinite(GasSightOpticalDepth, Default.GasSightOpticalDepth), 0.01f);
	FadeOutTime = FMath::Clamp(HeartFinite(FadeOutTime, Default.FadeOutTime), 0.f, 1.f);
}

float FPlayerHeartState::GetFear(const FPlayerHeartbeatSettings& Settings, float Distance, bool bHunting)
{
	if (!FMath::IsFinite(Distance)) { return 0.f; }
	const float Range = FMath::Max(Settings.FearDistance.Y - Settings.FearDistance.X, 1.f);
	const float Nearness = HeartClamp01((Settings.FearDistance.Y - Distance) / Range);
	return (bHunting ? Settings.HuntingFear : Settings.SeenFear) * FMath::Pow(Nearness, Settings.FearExponent);
}

void FPlayerHeartState::AddHit(const FPlayerHeartbeatSettings& Settings, float DamagePercent)
{
	Shock = FMath::Min(Shock + Settings.HitShock + HeartClamp01(DamagePercent), Settings.MaxShock);
}

void FPlayerHeartState::Update(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs, float DeltaTime)
{
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return; }

	Exertion = HeartApproach(Exertion, HeartClamp01(Inputs.Exertion), DeltaTime, Settings.ExertionHalfLife);
	Fear = HeartApproach(Fear, HeartClamp01(Inputs.Fear), DeltaTime, Settings.FearHalfLife);
	Shock = HeartApproach(Shock, 0.f, DeltaTime, FVector2f(Settings.ShockHalfLife));
	Combine(Settings, Inputs);
	UsualDanger = HeartApproach(UsualDanger, Danger, DeltaTime, Settings.HabituationHalfLife);
}

void FPlayerHeartState::Reset(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs)
{
	Exertion = HeartClamp01(Inputs.Exertion);
	Fear = 0.f;
	Shock = 0.f;
	Pace = EPlayerHeartPace::Slow;
	Combine(Settings, Inputs);
	// An injury in a loaded game is heard again.
	UsualDanger = 0.f;
}

void FPlayerHeartState::Combine(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs)
{
	Injury = HeartClamp01(Inputs.Injury);
	Hypoxia = HeartClamp01(Inputs.Hypoxia);
	Load = HeartClamp01(1.f - (1.f - Settings.ExertionRate * Exertion) * (1.f - Settings.FearRate * Fear) * (1.f - Settings.InjuryRate * Injury)
		* (1.f - Settings.HypoxiaRate * Hypoxia) * (1.f - Settings.ShockRate * Shock));
	Danger = HeartClamp01(1.f - (1.f - Injury) * (1.f - Settings.FearDanger * Fear) * (1.f - Settings.HypoxiaDanger * Hypoxia)
		* (1.f - Settings.ShockDanger * Shock));

	const float Rate = GetBeatsPerMinute(Settings);
	const float Enter[] = { Settings.PaceEnter.X, Settings.PaceEnter.Y };
	int32 Index = static_cast<int32>(Pace);
	while (Index < 2 && Rate >= Enter[Index]) { ++Index; }
	while (Index > 0 && Rate < Enter[Index - 1] - Settings.PaceHysteresis) { --Index; }
	Pace = static_cast<EPlayerHeartPace>(Index);
}

bool FPlayerHeartState::AdvancePhase(const FPlayerHeartbeatSettings& Settings, float DeltaTime)
{
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return false; }
	Phase += DeltaTime * GetBeatsPerMinute(Settings) / 60.f;
	if (Phase < 1.f) { return false; }
	Phase = FMath::Frac(Phase);
	return true;
}

float FPlayerHeartState::GetBeatsPerMinute(const FPlayerHeartbeatSettings& Settings) const
{
	return FMath::Lerp(Settings.BeatsPerMinute.X, Settings.BeatsPerMinute.Y, Load);
}

float FPlayerHeartState::GetVolume(const FPlayerHeartbeatSettings& Settings) const
{
	const float Floor = FMath::Lerp(Settings.HabituatedVolume, 1.f, Fear);
	const float Habituation = FMath::Lerp(Floor, 1.f, HeartClamp01((Danger - UsualDanger) / Settings.HabituationRange));
	const float DangerVolume = FMath::SmoothStep(Settings.VolumeDangerRange.X, Settings.VolumeDangerRange.Y, Danger) * Habituation;
	const float ExertionVolume = Settings.ExertionVolume * FMath::SmoothStep(Settings.VolumeExertionRange.X, Settings.VolumeExertionRange.Y, Exertion);
	return FMath::Max(DangerVolume, ExertionVolume) * Settings.Volume;
}
