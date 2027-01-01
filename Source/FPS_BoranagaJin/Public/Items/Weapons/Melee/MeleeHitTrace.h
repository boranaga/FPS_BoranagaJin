#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"

class AEnemyBase;

/** What a melee swing meets. Reads the world only, so it knows nothing about the state of the weapon. */
struct FPS_BORANAGAJIN_API FMeleeHitTrace
{
	static constexpr float Radius = 12.f;
	/** The swing is checked at fixed angles, so the result does not depend on the frame rate. */
	static constexpr int32 NumAngles = 8;
	/** 35 to -35 degrees. Positive: to the right of the view. */
	static constexpr float GetAngle(int32 Index) { return 35.f - 10.f * Index; }

	/** Enemies along one direction, near to far, up to the first wall. Each Enemy is there once. */
	static void FindEnemies(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, TArray<FHitResult>& OutHits);

	/** The wall or object along the direction. Nothing when an Enemy stands in front of it. */
	static bool FindObject(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, FHitResult& OutHit);

	/** An object that takes damage and is not destroyed yet. */
	static bool IsBreakable(const AActor* Actor);

private:
	static void Sweep(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, TArray<FHitResult>& OutHits);
};
