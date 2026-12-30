#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FireSubsystem.generated.h"

class UFireAreaComponent;
struct FNavigationPath;

/** The fires that burn now, and what oxygen and leaked gas do to them. */
UCLASS()
class FPS_BORANAGAJIN_API UFireSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void AddFire(UFireAreaComponent* Fire);
	void RemoveFire(UFireAreaComponent* Fire);
	bool HasFires() const { return !Fires.IsEmpty(); }
	void ForEachFire(TFunctionRef<void(const UFireAreaComponent&)> Do) const;
	/** 1 next to a fire, 0 from Radius on or behind a wall. The nearest fire counts. */
	float GetWarmth01(const FVector& Point, float Radius) const;

	/** The fire at this point on the floor, if any. */
	UFireAreaComponent* FindFireAt(const FVector& Point, float Margin = 0.f) const;
	/** true if the way from From along the path (from the point NextIndex) enters a fire within Distance. Leaving one does not count. */
	bool IsFireAhead(const FNavigationPath& Path, int32 NextIndex, const FVector& From, float Distance, float Margin) const;
	/** The same for any area. Looks at the way every Step cm. */
	static bool DoesPathEnter(const FNavigationPath& Path, int32 NextIndex, const FVector& From, float Distance, float Step, TFunctionRef<bool(const FVector&)> IsInside);

	/** How fast a fire at this point burns down: 1 in normal air, more in thin air, 0 where nothing can burn. */
	static float GetBurnRate(const UWorld* World, const FVector& Point);
	static bool CanBurnAt(const UWorld* World, const FVector& Point) { return GetBurnRate(World, Point) > 0.f; }

	/** Explodes the gas this fire touches, if the settings and the room allow it. */
	void IgniteGas(UFireAreaComponent* Fire);
	/** The same for any flame. Touches tells whether the flame reaches a ball of leaked gas. */
	void IgniteGas(AActor* Causer, const FVector& Center, TFunctionRef<bool(const FVector& Point, float Radius)> Touches);

private:
	void Explode(AActor* Causer, const FVector& Center, float Radius, float MaxDamage, float MinDamage, bool bLarge);

	TArray<TWeakObjectPtr<UFireAreaComponent>> Fires;
};
