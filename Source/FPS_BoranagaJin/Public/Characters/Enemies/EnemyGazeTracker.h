#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Decision/EnemyStrategySettings.h"

/** Where the player looks, as far as this Enemy can see it (EnemyAI_Design.md 12.29). Angles in degrees from above: 0 = straight at the Enemy. */
struct FEnemyGazeTracker
{
	float Angle = 180.f;
	/** The Enemy could be on the screen of the player. */
	bool bWatched = false;
	float WatchedSeconds = 0.f;
	/** Looked straight at, without a break. */
	float StaredSeconds = 0.f;
	/** The back turned to the Enemy, without a break. */
	float AwaySeconds = 0.f;

	/** Every frame in which the Enemy sees the player. */
	void Update(float NewAngle, float DeltaTime, float Now, const FEnemyStrategySettings& Settings)
	{
		Angle = NewAngle;
		const bool bStares = Angle <= Settings.CreepLookAngle;
		if (Now - LastLookTime > Settings.CreepContactMemory) { LookSeconds = 0.f; }
		if (bStares)
		{
			LookSeconds += DeltaTime;
			LastLookTime = Now;
		}
		StaredSeconds = bStares ? StaredSeconds + DeltaTime : 0.f;
		AwaySeconds = Angle >= Settings.CreepTurnAngle ? AwaySeconds + DeltaTime : 0.f;
		bWatched = Angle <= (bWatched ? Settings.CreepResumeAngle : Settings.CreepFreezeAngle);
		WatchedSeconds = bWatched ? WatchedSeconds + DeltaTime : 0.f;
	}

	/** The Enemy does not see the player: it knows nothing of the look now, but remembers the encounter. */
	void Lose()
	{
		Angle = 180.f;
		bWatched = false;
		WatchedSeconds = StaredSeconds = AwaySeconds = 0.f;
	}

	/** The player looked at the Enemy, then turned the back. */
	bool HasTurnedAway(float Now, const FEnemyStrategySettings& Settings) const
	{
		return LookSeconds >= Settings.CreepContactSeconds && Now - LastLookTime <= Settings.CreepContactMemory && AwaySeconds >= Settings.CreepTurnSeconds;
	}

	void ForgetContact() { LookSeconds = 0.f; }

private:
	float LookSeconds = 0.f;
	float LastLookTime = -BIG_NUMBER;
};
