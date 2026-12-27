// Footsteps of the player, driven by the shared stride phase of the camera bob and the arm motion.
// See Docs/PlayerFootstep_Design.md.

#pragma once

#include "CoreMinimal.h"
#include "PlayerFootstepSettings.generated.h"

/** One player footstep, as broadcast by UPlayerCameraComponent::OnFootstep. */
struct FPlayerFootstepEvent
{
	bool bRightFoot = false;
	/** True = the landing step (both feet), Gait is then INDEX_NONE. */
	bool bLanding = false;
	/** 0 walk, 1 crouch walk, 2 sprint (UPlayerCameraComponent::EGaitIndex). */
	int32 Gait = INDEX_NONE;
	/** Stride phase (0..1, incl. the sprint phase offset) of the frame the step played. */
	float StridePhase = 0.f;
	float Speed = 0.f;
	float Volume = 1.f;
	float Pitch = 1.f;
	float NoiseLoudness = 1.f;
	FVector FootLocation = FVector::ZeroVector;
	/** False = no ground under the foot, nothing played. */
	bool bPlayed = false;
	double Time = 0.0;
};

/** How loud one footstep of a gait is. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerFootstepGaitSettings
{
	GENERATED_BODY()

	/** Volume multiplier on top of the sound's own volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float Volume = 1.f;

	/** Pitch multiplier on top of the sound's own pitch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float Pitch = 1.f;

	/** AI hearing loudness multiplier (only when the footstep component reports noise). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float NoiseLoudness = 1.f;

	static FPlayerFootstepGaitSettings Make(float InVolume, float InPitch, float InNoise)
	{
		FPlayerFootstepGaitSettings S;
		S.Volume = InVolume;
		S.Pitch = InPitch;
		S.NoiseLoudness = InNoise;
		return S;
	}
};

/**
 * One footstep plays on each foot plant of the stride phase (phase 0 = right foot, 0.5 = left foot), the same
 * moments where the camera bob dips and the arm swing turns. So sound, view and hands always agree.
 */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerFootstepSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep")
	bool bEnable = true;

	/** Moves the sound against the foot plant, in strides (0.05 = 5% of a stride later). Tune by ear if the sound feels early or late. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "-0.25", ClampMax = "0.25"))
	float PhaseOffset = 0.f;

	/** No footsteps below this horizontal speed (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinSpeed = 60.f;

	/** Two footsteps are never closer than this (s). Also keeps a step right after a landing from doubling it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "1.0", Units = "s"))
	float MinInterval = 0.15f;

	/** Sideways distance of each foot from the capsule center (cm). The ground is traced under that foot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "40.0", Units = "cm"))
	float FootSpacing = 12.f;

	/** Volume at very low speed, as a fraction of the gait volume. Reaches the full gait volume at the gait speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SlowVolumeScale = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Gait")
	FPlayerFootstepGaitSettings Walk = FPlayerFootstepGaitSettings::Make(0.8f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Gait")
	FPlayerFootstepGaitSettings Crouch = FPlayerFootstepGaitSettings::Make(0.35f, 0.95f, 0.3f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Gait")
	FPlayerFootstepGaitSettings Sprint = FPlayerFootstepGaitSettings::Make(1.f, 1.05f, 1.6f);

	/** Crawl: played on each hand plant, under that hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Gait")
	FPlayerFootstepGaitSettings Prone = FPlayerFootstepGaitSettings::Make(0.25f, 0.85f, 0.2f);

	/**
	 * Landing sound (Player_Land, through the SoundSystem) on a landing harder than LandMinFallSpeed. It replaces
	 * ACharacterPlayer::OnLand's PlayerSound_DataAsset->LandSound while on. Without a Player_Land sound the
	 * footstep sound plays instead.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land")
	bool bPlayOnLand = true;

	/** Landings below this fall speed (cm/s) count as a normal step: no landing sound, the stride goes on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land", meta = (ClampMin = "0.0", Units = "cm/s"))
	float LandMinFallSpeed = 250.f;

	/** Fall speed (cm/s) at which the landing sound reaches its full volume (Land.Volume) and its lowest pitch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land", meta = (ClampMin = "1.0", Units = "cm/s"))
	float LandFullFallSpeed = 1200.f;

	/** Volume of the softest landing (at LandMinFallSpeed), as a fraction of Land.Volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LandSoftVolumeScale = 0.6f;

	/** Pitch of the softest landing. The hardest one uses Land.Pitch. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float LandSoftPitch = 1.f;

	/**
	 * The landing is a foot plant: the stride phase is moved to the nearest plant (at most a quarter stride), so the
	 * next footstep follows the landing after half a stride, like a normal step. Camera bob and arms move with it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land")
	bool bAlignStrideOnLand = true;

	/** Time (s) the stride phase takes to reach the plant, so the bob and the arms do not jump. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s", EditCondition = "bAlignStrideOnLand"))
	float LandAlignTime = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Footstep|Land")
	FPlayerFootstepGaitSettings Land = FPlayerFootstepGaitSettings::Make(1.f, 0.92f, 2.f);

	/**
	 * Stride crossings in (PreviousPhase, PreviousPhase + Advance]. Returns the number of foot plants crossed and
	 * which foot the last one was (phase 0 = right, 0.5 = left), after PhaseOffset.
	 */
	/** Phase change (-0.25..0.25) that brings Phase onto the nearest foot plant (0 or 0.5, after PhaseOffset). */
	float GetPlantAlignment(float Phase) const
	{
		if (!FMath::IsFinite(Phase)) return 0.f;
		const float Offset = FMath::IsFinite(PhaseOffset) ? FMath::Clamp(PhaseOffset, -0.25f, 0.25f) : 0.f;
		const float Half = FMath::Fmod(FMath::Fmod(Phase - Offset, 0.5f) + 0.5f, 0.5f);
		return Half <= 0.25f ? -Half : 0.5f - Half;
	}

	int32 CountFootPlants(float PreviousPhase, float Advance, bool& bOutLastRightFoot) const
	{
		bOutLastRightFoot = false;
		if (!(Advance > 0.f) || !FMath::IsFinite(PreviousPhase) || !FMath::IsFinite(Advance)) return 0;
		const float Offset = FMath::IsFinite(PhaseOffset) ? FMath::Clamp(PhaseOffset, -0.25f, 0.25f) : 0.f;
		const float Start = FMath::Fmod(FMath::Fmod(PreviousPhase - Offset, 1.f) + 1.f, 1.f);
		const int32 Before = FMath::FloorToInt(Start * 2.f);
		const int32 After = FMath::FloorToInt((Start + Advance) * 2.f);
		const int32 Count = After - Before;
		// After counts half strides: even = phase 0 (right foot), odd = phase 0.5 (left foot).
		if (Count > 0) bOutLastRightFoot = (After % 2) == 0;
		return Count;
	}
};
