// Breathing of an Enemy, driven by state, speed, stamina and health. See Docs/EnemyBreathing_System.md.

#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/EnemyStateType.h"
#include "Characters/Player/PlayerBreathingSettings.h"
#include "EnemyBreathingSettings.generated.h"

/** Load (0..1) that a state asks for at least. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyBreathStateLoads
{
	GENERATED_BODY()

	/** Idle and Observe. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Rest = 0.f;
	/** Patrol, Hide, Recover and InteractEnvironment. The exertion from before fades away here. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Calm = 0.1f;
	/** Investigate, Search, TrackBlood, Relocate and Deceive. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Alert = 0.3f;
	/** Chase, EvadeImpact and BreachDoor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Hunt = 0.55f;
	/** Attack and Flee. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Fight = 0.8f;

	float Get(EEnemyStateType State) const;
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyBreathingSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing")
	bool bEnable = true;

	//-------------------------------------------------------------- Volume

	/** Volume of every breath, on top of the volumes in GameSoundDataAsset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float Volume = 1.f;
	/** Share of the volume at rest. 0 = only heard when out of breath. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RestVolume = 0.35f;
	/** Share of the volume in Stalk and AmbushWait. 0 = the Enemy holds its breath and does not give itself away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SneakVolume = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float InhaleVolume = 0.75f;
	/** Pitch of every breath. Lower = bigger creature. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.25", ClampMax = "4.0"))
	float Pitch = 1.f;
	/** A new sound fades out the one before in this time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Volume", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.1f;

	//-------------------------------------------------------------- Exertion

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	FEnemyBreathStateLoads StateLoads;
	/** Load of running at RunSpeed. It is less at a lower speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RunLoad = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "1.0", Units = "cm/s"))
	float RunSpeed = 600.f;
	/** false: stamina and wounds do not change the breath. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	bool bUseStamina = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	bool bUseInjury = true;
	/** Load added at once by a hit. It fades within seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion", meta = (ClampMin = "0.0", ClampMax = "0.4"))
	float HurtBurst = 0.15f;
	/** Time (s) to close half of the way to a higher (X) / lower (Y) exertion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Exertion")
	FVector2f HalfLife = FVector2f(1.f, 4.f);

	//-------------------------------------------------------------- Rhythm

	/** Breaths per minute at load 0 (X) and 1 (Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector2f BreathsPerMinute = FVector2f(11.f, 36.f);
	/** Load where Medium and Heavy start (X, Y), and where they end again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector2f TierEnter = FVector2f(0.4f, 0.7f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Breathing|Rhythm")
	FVector2f TierExit = FVector2f(0.3f, 0.58f);

	/** The settings in the form of the shared breathing math (FPlayerBreathState), with every value in its range. */
	FPlayerBreathingSettings MakeModel() const;
	/** Volume before the inhale scale. */
	float GetVolume(float Load, EEnemyStateType State) const;
	static bool IsSneaking(EEnemyStateType State) { return State == EEnemyStateType::Stalk || State == EEnemyStateType::AmbushWait; }
};
