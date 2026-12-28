#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Radial damage shared by grenades and gas explosions. */
struct FPS_BORANAGAJIN_API FBlastParams
{
	FVector Center = FVector::ZeroVector;
	float Radius = 300.f;
	float MaxDamage = 100.f;
	float MinDamage = 10.f;
	float FalloffExponent = 1.f;
	bool bRequiresLineOfSight = true;
	bool bDamagesWindows = true;
	AActor* DamageCauser = nullptr;
	/** Actors that are neither hit nor in the way. */
	TArray<const AActor*> Ignored;
	/** Actors that are hit but do not block the line to others. */
	TArray<const AActor*> NotBlocking;
	/** Damage scale for one actor, usually the thrower. */
	const AActor* ScaledActor = nullptr;
	float ScaledActorDamage = 1.f;
};

namespace Blast
{
	/** Returns the number of damaged actors. */
	FPS_BORANAGAJIN_API int32 ApplyDamage(UWorld* World, const FBlastParams& Params);
	/** Characters and movable objects within the radius, the player included. */
	FPS_BORANAGAJIN_API void FindActors(const UWorld* World, const FVector& Center, float Radius, const TArray<const AActor*>& Ignored, TArray<AActor*>& OutActors);
	/** Where an effect reaches the target: the middle of an object, not its pivot on the floor. */
	FPS_BORANAGAJIN_API FVector GetTargetPoint(const AActor* Target);
	FPS_BORANAGAJIN_API bool HasLineOfSight(const UWorld* World, const FVector& From, const AActor* Target, const TArray<const AActor*>& Ignored, bool bPawnsBlock = true);
}
