// The breathing math without world, actor or audio, so it can be tested. See Docs/PlayerBreathing_Design.md, chapter 3.

#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/PlayerBreathingSettings.h"

struct FPlayerBreathInputs
{
	float StaminaPercent = 1.f;
	/** Running stops here (MinimumRunStamina), so this counts as fully exhausted. */
	float MinRunStaminaPercent = 0.05f;
	float HealthPercent = 1.f;
	bool bBleeding = false;
	/** Load of the current movement, 0..1. */
	float Activity = 0.f;
	float Oxygen = 1.f;
	float SuffocationThreshold = 0.3f;
};

/** What the breath did in one frame. Only the last inhale / exhale counts when a long frame crosses several. */
enum class EPlayerBreathStep : uint8
{
	None,
	Inhale,
	Exhale
};

struct FPS_BORANAGAJIN_API FPlayerBreathState
{
	float Exertion = 0.f;
	float Burst = 0.f;
	float Injury = 0.f;
	float Hypoxia = 0.f;
	/** All of the above in one value, 0..1. */
	float Load = 0.f;
	EPlayerBreathTier Tier = EPlayerBreathTier::Calm;

	/** 0..1, 0 = the inhale starts, InhaleRatio = the exhale starts. */
	float Phase = 0.f;
	/** Fixed for one breath. */
	float InhaleRatio = 0.4f;

	static float GetFatigue(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs);
	static float GetInjury(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs);
	static float GetHypoxia(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs);

	void AddBurst(const FPlayerBreathingSettings& Settings, float Amount);
	/** Load and tier. */
	void UpdateLoad(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs, float DeltaTime);
	/** Jumps to the values the inputs ask for (teleport, load, possession). The phase stays, so the weapon does not jump. */
	void Reset(const FPlayerBreathingSettings& Settings, const FPlayerBreathInputs& Inputs);
	/** bHold: the breath waits, with empty lungs, before the next inhale (cough, pain, knockdown). */
	EPlayerBreathStep AdvancePhase(const FPlayerBreathingSettings& Settings, float DeltaTime, bool bHold = false, float RateScale = 1.f);
	/** Rate of the inhale that lets the exhale start together with a repeated effort (the pull on a ladder). 1 +- MaxChange. */
	static float GetAlignRate(float TimeToExhale, float NextEffort, float EffortPeriod, float MaxChange);

	float GetBreathsPerMinute(const FPlayerBreathingSettings& Settings) const;
	/** Fill of the lungs, -1..1. */
	float GetWave() const;
	/** StealthScale: crouch, prone and aim volume. */
	float GetVolume(const FPlayerBreathingSettings& Settings, float StealthScale) const;

private:
	void CombineLoad(const FPlayerBreathingSettings& Settings);
	void UpdateTier(const FPlayerBreathingSettings& Settings);
};
