#include "Characters/Player/PlayerBreathingModel.h"

namespace
{
	float BreathFinite(float Value, float Fallback)
	{
		return FMath::IsFinite(Value) ? Value : Fallback;
	}

	float BreathClamp01(float Value)
	{
		return FMath::Clamp(BreathFinite(Value, 0.f), 0.f, 1.f);
	}

	/** Exact for any frame rate. */
	float BreathApproach(float Current, float Target, float DeltaTime, float HalfLife)
	{
		return Current + (Target - Current) * (1.f - FMath::Pow(2.f, -DeltaTime / HalfLife));
	}
}

float FPlayerBreathBurstSettings::GetLanding(float FallSpeed) const
{
	if (!FMath::IsFinite(FallSpeed) || FallSpeed < LandFallSpeed.X) { return 0.f; }
	const float Range = LandFallSpeed.Y - LandFallSpeed.X;
	return FMath::Lerp(Land.X, Land.Y, Range > KINDA_SMALL_NUMBER ? FMath::Clamp((FallSpeed - LandFallSpeed.X) / Range, 0.f, 1.f) : 1.f);
}

void FPlayerBreathingSettings::Sanitize()
{
	Volume = FMath::Clamp(BreathFinite(Volume, 1.f), 0.f, 4.f);
	CabinetNoiseRange = FMath::Clamp(BreathFinite(CabinetNoiseRange, 400.f), 0.f, 2000.f);
	FatigueExponent = FMath::Clamp(BreathFinite(FatigueExponent, 1.2f), 0.1f, 5.f);
	RiseHalfLife = FMath::Max(BreathFinite(RiseHalfLife, 1.2f), 0.01f);
	FallHalfLife = FMath::Max(BreathFinite(FallHalfLife, 4.f), 0.01f);
	BurstHalfLife = FMath::Max(BreathFinite(BurstHalfLife, 3.f), 0.01f);
	InjuryHalfLife = FMath::Max(BreathFinite(InjuryHalfLife, 1.f), 0.01f);
	HypoxiaHalfLife = FMath::Max(BreathFinite(HypoxiaHalfLife, 1.5f), 0.01f);
	InjuryWeight = BreathClamp01(InjuryWeight);
	HypoxiaWeight = BreathClamp01(HypoxiaWeight);
	Burst.Max = BreathClamp01(Burst.Max);
	Activity.LadderAlign = FMath::Clamp(BreathFinite(Activity.LadderAlign, 0.15f), 0.f, 0.3f);
	BreathsPerMinute.X = FMath::Clamp(BreathFinite(BreathsPerMinute.X, 14.f), 1.f, 120.f);
	BreathsPerMinute.Y = FMath::Clamp(BreathFinite(BreathsPerMinute.Y, 46.f), 1.f, 120.f);
	InhaleRatio.X = FMath::Clamp(BreathFinite(InhaleRatio.X, 0.4f), 0.1f, 0.9f);
	InhaleRatio.Y = FMath::Clamp(BreathFinite(InhaleRatio.Y, 0.5f), 0.1f, 0.9f);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		TierEnter[Index] = BreathClamp01(TierEnter[Index]);
		// An exit above the entry would switch the tier every frame.
		TierExit[Index] = FMath::Min(BreathClamp01(TierExit[Index]), TierEnter[Index]);
	}
	MaskPitch.X = FMath::Clamp(BreathFinite(MaskPitch.X, 1.f), 0.25f, 4.f);
	MaskPitch.Y = FMath::Clamp(BreathFinite(MaskPitch.Y, 1.f), 0.25f, 4.f);
	FadeOutTime = FMath::Clamp(BreathFinite(FadeOutTime, 0.08f), 0.f, 1.f);
	CoughInterval.X = FMath::Max(BreathFinite(CoughInterval.X, 2.5f), 0.f);
	CoughInterval.Y = FMath::Max(BreathFinite(CoughInterval.Y, 4.f), CoughInterval.X);
}

float FPlayerBreathSwaySettings::GetPitch(float Load, float Wave, float AdsAlpha) const
{
	const float Result = bEnable
		? FMath::Lerp(Pitch.X, Pitch.Y, BreathClamp01(Load)) * FMath::Clamp(Wave, -1.f, 1.f) * FMath::Lerp(HipScale, 1.f, BreathClamp01(AdsAlpha))
		: 0.f;
	return BreathFinite(Result, 0.f);
}

float FPlayerBreathState::GetFatigue(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs)
{
	const float Range = 1.f - BreathClamp01(Inputs.MinRunStaminaPercent);
	const float Used = 1.f - FMath::Clamp(BreathFinite(Inputs.StaminaPercent, 1.f), 0.f, 1.f);
	return FMath::Pow(Range > KINDA_SMALL_NUMBER ? FMath::Min(Used / Range, 1.f) : 0.f, Settings.FatigueExponent);
}

float FPlayerBreathState::GetInjury(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs)
{
	const float Range = FMath::Max(Settings.InjuryStartHealth - Settings.InjuryFullHealth, KINDA_SMALL_NUMBER);
	const float Injury = BreathClamp01((Settings.InjuryStartHealth - BreathFinite(Inputs.HealthPercent, 1.f)) / Range);
	return BreathClamp01(Injury + (Inputs.bBleeding ? Settings.BleedingInjury : 0.f));
}

float FPlayerBreathState::GetHypoxia(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs)
{
	const float Range = FMath::Max(Settings.HypoxiaStartOxygen - BreathClamp01(Inputs.SuffocationThreshold), KINDA_SMALL_NUMBER);
	return BreathClamp01((Settings.HypoxiaStartOxygen - BreathFinite(Inputs.Oxygen, 1.f)) / Range);
}

void FPlayerBreathState::AddBurst(const FPlayerBreathingSettings& Settings, float Amount)
{
	Burst = FMath::Clamp(Burst + FMath::Max(BreathFinite(Amount, 0.f), 0.f), 0.f, Settings.Burst.Max);
}

void FPlayerBreathState::UpdateLoad(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs, float DeltaTime)
{
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return; }

	Burst = BreathApproach(Burst, 0.f, DeltaTime, Settings.BurstHalfLife);
	const float Target = BreathClamp01(FMath::Max(GetFatigue(Settings, Inputs), BreathClamp01(Inputs.Activity)) + Burst);
	Exertion = BreathApproach(Exertion, Target, DeltaTime, Target > Exertion ? Settings.RiseHalfLife : Settings.FallHalfLife);
	Injury = BreathApproach(Injury, GetInjury(Settings, Inputs), DeltaTime, Settings.InjuryHalfLife);
	Hypoxia = BreathApproach(Hypoxia, GetHypoxia(Settings, Inputs), DeltaTime, Settings.HypoxiaHalfLife);
	CombineLoad(Settings);
	UpdateTier(Settings);
}

void FPlayerBreathState::Reset(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs)
{
	Burst = 0.f;
	Exertion = GetFatigue(Settings, Inputs);
	Injury = GetInjury(Settings, Inputs);
	Hypoxia = GetHypoxia(Settings, Inputs);
	CombineLoad(Settings);
	Tier = EPlayerBreathTier::Calm;
	UpdateTier(Settings);
}

void FPlayerBreathState::CombineLoad(const FPlayerBreathingSettings& Settings)
{
	Load = BreathClamp01(1.f - (1.f - Exertion) * (1.f - Settings.InjuryWeight * Injury) * (1.f - Settings.HypoxiaWeight * Hypoxia));
}

void FPlayerBreathState::UpdateTier(const FPlayerBreathingSettings& Settings)
{
	int32 Index = static_cast<int32>(Tier);
	while (Index < 3 && Load >= Settings.TierEnter[Index]) { ++Index; }
	while (Index > 0 && Load < Settings.TierExit[Index - 1]) { --Index; }
	Tier = static_cast<EPlayerBreathTier>(Index);
}

float FPlayerBreathState::GetAlignRate(float TimeToExhale, float NextEffort, float EffortPeriod, float MaxChange)
{
	if (TimeToExhale <= KINDA_SMALL_NUMBER || EffortPeriod <= KINDA_SMALL_NUMBER || MaxChange <= 0.f) { return 1.f; }
	// The effort closest to where the exhale would start by itself.
	const float Steps = FMath::Max(FMath::RoundToFloat((TimeToExhale - NextEffort) / EffortPeriod), 0.f);
	const float Effort = NextEffort + Steps * EffortPeriod;
	return FMath::Clamp(TimeToExhale / FMath::Max(Effort, KINDA_SMALL_NUMBER), 1.f - MaxChange, 1.f + MaxChange);
}

EPlayerBreathStep FPlayerBreathState::AdvancePhase(const FPlayerBreathingSettings& Settings, float DeltaTime, bool bHold, float RateScale)
{
	EPlayerBreathStep Step = EPlayerBreathStep::None;
	if (!FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return Step; }

	float Advance = FMath::Min(DeltaTime * RateScale * GetBreathsPerMinute(Settings) / 60.f, 2.f);
	while (Advance > 0.f)
	{
		const bool bInhaling = Phase < InhaleRatio;
		const float Next = bInhaling ? InhaleRatio : 1.f;
		if (Phase + Advance < Next)
		{
			Phase += Advance;
			break;
		}
		if (!bInhaling && bHold)
		{
			Phase = 1.f;
			break;
		}
		Advance -= Next - Phase;
		if (bInhaling)
		{
			Phase = InhaleRatio;
			Step = EPlayerBreathStep::Exhale;
		}
		else
		{
			Phase = 0.f;
			InhaleRatio = FMath::Lerp(Settings.InhaleRatio.X, Settings.InhaleRatio.Y, Load);
			Step = EPlayerBreathStep::Inhale;
		}
	}
	return Step;
}

float FPlayerBreathState::GetBreathsPerMinute(const FPlayerBreathingSettings& Settings) const
{
	return FMath::Lerp(Settings.BreathsPerMinute.X, Settings.BreathsPerMinute.Y, Load);
}

float FPlayerBreathState::GetWave() const
{
	return Phase < InhaleRatio
		? -FMath::Cos(UE_PI * Phase / InhaleRatio)
		: FMath::Cos(UE_PI * (Phase - InhaleRatio) / (1.f - InhaleRatio));
}

float FPlayerBreathState::GetVolume(const FPlayerBreathingSettings& Settings, float StealthScale) const
{
	const float Base = FMath::SmoothStep(Settings.VolumeLoadRange.X, Settings.VolumeLoadRange.Y, Load);
	return FMath::Max(0.f, Base * FMath::Lerp(StealthScale, 1.f, Exertion * Exertion) * Settings.Volume);
}
