// The heartbeat math without world, actor or audio, so it can be tested. See Docs/PlayerHeartbeat_Design.md, chapter 3.

#pragma once

#include "CoreMinimal.h"
#include "Characters/Player/PlayerHeartbeatSettings.h"
#include "PlayerHeartbeatModel.generated.h"

/** Which recording fits the rate. Two sounds of one beat are closer together in a fast heart. */
UENUM(BlueprintType)
enum class EPlayerHeartPace : uint8
{
	Slow,
	Medium,
	Fast
};

/** All 0..1. Exertion, Injury and Hypoxia come from FPlayerBreathState. */
struct FPlayerHeartInputs
{
	float Exertion = 0.f;
	float Injury = 0.f;
	float Hypoxia = 0.f;
	/** Strongest fear of one Enemy, see GetFear. */
	float Fear = 0.f;
};

struct FPS_BORANAGAJIN_API FPlayerHeartState
{
	float Exertion = 0.f;
	float Fear = 0.f;
	float Shock = 0.f;
	float Injury = 0.f;
	float Hypoxia = 0.f;
	/** Sets the rate, 0..1. */
	float Load = 0.f;
	/** Sets the volume, 0..1. */
	float Danger = 0.f;
	/** Danger the player is used to. */
	float UsualDanger = 0.f;
	EPlayerHeartPace Pace = EPlayerHeartPace::Slow;
	/** 0..1, 0 = the beat. */
	float Phase = 0.f;

	/** Fear of one Enemy that the player has seen. */
	static float GetFear(const FPlayerHeartbeatSettings& Settings, float Distance, bool bHunting);

	/** DamagePercent: share of the maximum health that was lost, 0..1. */
	void AddHit(const FPlayerHeartbeatSettings& Settings, float DamagePercent);
	void Update(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs, float DeltaTime);
	/** Teleport, load: takes the state of the body from the inputs and forgets fear and shock. */
	void Reset(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs);
	/** True when the heart beats in this frame. A long frame that crosses several beats reports one. */
	bool AdvancePhase(const FPlayerHeartbeatSettings& Settings, float DeltaTime);

	float GetBeatsPerMinute(const FPlayerHeartbeatSettings& Settings) const;
	float GetVolume(const FPlayerHeartbeatSettings& Settings) const;

private:
	void Combine(const FPlayerHeartbeatSettings& Settings, const FPlayerHeartInputs& Inputs);
};
