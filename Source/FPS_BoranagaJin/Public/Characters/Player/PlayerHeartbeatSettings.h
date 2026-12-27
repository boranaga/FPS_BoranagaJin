// Heartbeat of the player, driven by exertion, fear, injury, oxygen and hits. See Docs/PlayerHeartbeat_Design.md.

#pragma once

#include "CoreMinimal.h"
#include "PlayerHeartbeatSettings.generated.h"

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerHeartbeatSettings
{
	GENERATED_BODY()

	/** false: no heartbeat sounds. The heart still beats for OnHeartbeat. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat")
	bool bEnableSound = true;

	/** Volume of every beat, on top of the volumes in GameSoundDataAsset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float Volume = 1.f;

	//-------------------------------------------------------------- Rate

	/** Beats per minute at load 0 (X) and 1 (Y). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate")
	FVector2f BeatsPerMinute = FVector2f(65.f, 170.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ExertionRate = 0.75f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FearRate = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float InjuryRate = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HypoxiaRate = 0.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShockRate = 0.6f;
	/** The heart follows the exertion of the breath. Time (s) to close half of the way to a higher (X) / lower (Y) value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate")
	FVector2f ExertionHalfLife = FVector2f(2.5f, 8.f);
	/** Beats per minute where the Medium (X) and the Fast (Y) sound start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate")
	FVector2f PaceEnter = FVector2f(90.f, 130.f);
	/** A slower sound starts this much below PaceEnter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Rate", meta = (ClampMin = "0.0"))
	float PaceHysteresis = 5.f;

	//-------------------------------------------------------------- Danger and volume

	/** Injury counts fully. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FearDanger = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HypoxiaDanger = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ShockDanger = 0.5f;
	/** Silent up to danger X, full volume from danger Y. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume")
	FVector2f VolumeDangerRange = FVector2f(0.15f, 0.8f);
	/** Exertion alone is only heard from X on, and never louder than ExertionVolume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume")
	FVector2f VolumeExertionRange = FVector2f(0.6f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float ExertionVolume = 0.35f;
	/** Quieter beats are not played. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Volume", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MinVolume = 0.02f;

	/** A danger that does not change fades to this share of its volume. 1 = never fades. Fear keeps it up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Habituation", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HabituatedVolume = 0.45f;
	/** Time (s) to get half used to a higher (X) / lower (Y) danger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Habituation")
	FVector2f HabituationHalfLife = FVector2f(12.f, 3.f);
	/** Danger above the usual one that is heard at full volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Habituation", meta = (ClampMin = "0.01", ClampMax = "1.0"))
	float HabituationRange = 0.2f;

	//-------------------------------------------------------------- Fear

	/** Fear of an Enemy that hunts the player. Only Enemies the player has seen count: the heart must not reveal an ambush. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HuntingFear = 1.f;
	/** Fear of any other Enemy in sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SeenFear = 0.6f;
	/** Full fear up to distance X, none from distance Y on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear")
	FVector2f FearDistance = FVector2f(400.f, 2000.f);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float FearExponent = 0.7f;
	/** Time (s) to close half of the way to a higher (X) / lower (Y) fear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear")
	FVector2f FearHalfLife = FVector2f(0.5f, 6.f);
	/** An Enemy still counts as seen for this time after it left the view, or after it hit the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.0", Units = "s"))
	float SightMemory = 5.f;
	/** Time between two searches for Enemies in sight. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.05", Units = "s"))
	float SightInterval = 0.2f;
	/** Gas at least this thick hides an Enemy (GasSightOpticalDepthThreshold of the Enemies). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Fear", meta = (ClampMin = "0.01"))
	float GasSightOpticalDepth = 1.6f;

	//-------------------------------------------------------------- Shock

	/** Shock of any hit. The share of the maximum health that was lost is added. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Shock", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HitShock = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Shock", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float MaxShock = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat|Shock", meta = (ClampMin = "0.01", Units = "s"))
	float ShockHalfLife = 4.f;

	/** Fade of the last beat when the player dies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heartbeat", meta = (ClampMin = "0.0", Units = "s"))
	float FadeOutTime = 0.1f;

	/** Editor limits do not cover old or hand-edited data. */
	void Sanitize();
};
