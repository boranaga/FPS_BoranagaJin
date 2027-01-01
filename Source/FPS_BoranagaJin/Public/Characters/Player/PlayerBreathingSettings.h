// Breathing of the player, driven by stamina, movement, health and oxygen. See Docs/PlayerBreathing_Design.md.

#pragma once

#include "CoreMinimal.h"
#include "PlayerBreathingSettings.generated.h"

UENUM(BlueprintType)
enum class EPlayerBreathTier : uint8
{
	Calm,
	Light,
	Medium,
	Heavy
};

/** Load (0..1) that the current movement asks for at least. Ground movement is scaled by speed / gait speed. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerBreathActivitySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CrouchWalk = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Walk = 0.10f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Crawl = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Airborne = 0.20f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Slide = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Run = 0.45f;
	/** Wall run and mantle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Climb = 0.50f;
	/** On a ladder: climbing up, climbing down, hanging still. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LadderUp = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LadderDown = 0.18f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LadderHang = 0.08f;
	/** The breath goes at most this much faster or slower, so that the exhale falls on the pull. 0 = off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "0.3"))
	float LadderAlign = 0.15f;
	/** Knocked down. Keeps the breath audible at full stamina. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Downed = 0.70f;
};

/** Load added at once by a short action. It fades with BurstHalfLife. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerBreathBurstSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Jump = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WallJump = 0.08f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Dash = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Mantle = 0.10f;
	/** Getting on a ladder and climbing over its upper end. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LadderGrab = 0.06f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LadderTop = 0.10f;
	/** Softest (X) and hardest (Y) landing, at the fall speeds LandFallSpeed. Softer landings add nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing")
	FVector2f Land = FVector2f(0.05f, 0.12f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing")
	FVector2f LandFallSpeed = FVector2f(400.f, 1200.f);
	/** Bursts never add up to more than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Max = 0.4f;

	float GetLanding(float FallSpeed) const;
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerBreathingSettings
{
	GENERATED_BODY()

	/** false: no breathing sounds. The breath still runs for the weapon sway. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing")
	bool bEnableSound = true;

	/** Volume of every breath, on top of the volumes in GameSoundDataAsset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float Volume = 1.f;

	//-------------------------------------------------------------- Exertion

	/** > 1: the breath gets heavy late, near the end of the stamina. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float FatigueExponent = 1.2f;
	/** Time (s) to close half of the way to a higher / lower exertion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.01", Units = "s"))
	float RiseHalfLife = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.01", Units = "s"))
	float FallHalfLife = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.01", Units = "s"))
	float BurstHalfLife = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	FPlayerBreathActivitySettings Activity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	FPlayerBreathBurstSettings Burst;

	//-------------------------------------------------------------- Injury and oxygen

	/** Health percent where the injury starts / is at its maximum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InjuryStartHealth = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InjuryFullHealth = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BleedingInjury = 0.15f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InjuryWeight = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.01", Units = "s"))
	float InjuryHalfLife = 1.f;
	/** From this injury on the breath sounds shaky, unless it is Heavy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Injury", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InjuredTimbreThreshold = 0.5f;
	/** Oxygen where the breath starts to speed up. It is at its maximum where suffocation damage starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Oxygen", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HypoxiaStartOxygen = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Oxygen", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HypoxiaWeight = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Oxygen", meta = (ClampMin = "0.01", Units = "s"))
	float HypoxiaHalfLife = 1.5f;

	//-------------------------------------------------------------- Rhythm

	/** Breaths per minute at load 0 (X) and 1 (Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector2f BreathsPerMinute = FVector2f(14.f, 46.f);
	/** Share of the inhale in one breath at load 0 (X) and 1 (Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector2f InhaleRatio = FVector2f(0.4f, 0.5f);
	/** Load where Light, Medium, Heavy start (X, Y, Z), and where they end again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector3f TierEnter = FVector3f(0.20f, 0.45f, 0.75f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector3f TierExit = FVector3f(0.12f, 0.35f, 0.62f);

	//-------------------------------------------------------------- Volume

	/** Silent up to load X, full volume from load Y. Lower X for an audible breath at rest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume")
	FVector2f VolumeLoadRange = FVector2f(0.15f, 0.85f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float InhaleVolume = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float ExhaleVolume = 1.f;
	/** The player holds the breath back while sneaking or aiming. Exertion overrides it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CrouchVolume = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ProneVolume = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float AdsVolume = 0.7f;
	/** Enemies hear a panting or shaky breath out of a cabinet from this far. 0: never. Elsewhere they do not hear the breath. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "2000.0", Units = "cm"))
	float CabinetNoiseRange = 400.f;
	/** Volume of the shivering breath in the worst cold, also at rest. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ColdVolume = 0.5f;
	/** Pitch of the gas mask breath at load 0 (X) and 1 (Y). It has no tiers of its own. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume")
	FVector2f MaskPitch = FVector2f(0.95f, 1.12f);
	/** A new sound fades out the one before in this time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.08f;

	//-------------------------------------------------------------- Cough, gasp, hurt

	/** Random time (s) between two coughs in gas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Voice")
	FVector2f CoughInterval = FVector2f(2.5f, 4.f);
	/** The cry at the first touch of a jet of gas is not cut off by a cough for this time (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Voice", meta = (ClampMin = "0.0", Units = "s"))
	float CoughAfterGasJet = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Voice", meta = (ClampMin = "0.0", Units = "s"))
	float HurtInterval = 0.4f;
	/** Gasp for air when the lack of oxygen falls from X or more to Y or less. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Voice")
	FVector2f GaspHypoxia = FVector2f(0.7f, 0.3f);
	/** No breath for this time (s) after a knockdown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Voice", meta = (ClampMin = "0.0", Units = "s"))
	float DownedHoldTime = 0.4f;

	/** Editor limits do not cover old or hand-edited data. */
	void Sanitize();
};

/** Weapon motion of the breath. The rhythm comes from UPlayerBreathingComponent, so sound and sight move together. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerBreathSwaySettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreathSway")
	bool bEnable = true;

	/** Largest pitch (deg) of the weapon around its sight, calm (X) and out of breath (Y). View only, shots do not change. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreathSway")
	FVector2f Pitch = FVector2f(0.1f, 0.5f);

	/** Share of the motion while not aiming down the sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "BreathSway", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float HipScale = 0.4f;

	/** Pitch (deg). Wave is -1 (empty lungs) .. 1 (full lungs). */
	float GetPitch(float Load, float Wave, float AdsAlpha) const;
};
