#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FlareSubsystem.generated.h"

class UFlareBurnComponent;
struct FNavigationPath;

/** The flares that burn now, held ones included, and where Enemies do not want to go because of them. */
UCLASS()
class FPS_BORANAGAJIN_API UFlareSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** One more makes the flare on the floor that has burnt longest go out. */
	static constexpr int32 MaxBurning = 4;
	static constexpr float ReplacedFadeTime = 1.5f;

	void AddFlare(UFlareBurnComponent* Flare);
	void RemoveFlare(UFlareBurnComponent* Flare);
	bool HasFlares() const { return !Flares.IsEmpty(); }
	int32 GetBurningCount() const { return Flares.Num(); }

	/** A character standing at this point of the floor is in the light of a flare. */
	bool IsLitAt(const FVector& Point, float Margin = 0.f) const { return FindFlareAt(Point, Margin) != nullptr; }
	const UFlareBurnComponent* FindFlareAt(const FVector& Point, float Margin = 0.f) const;
	/** true if the way from From along the path (from the point NextIndex) enters the light within Distance. Leaving it does not count. */
	bool IsLightAhead(const FNavigationPath& Path, int32 NextIndex, const FVector& From, float Distance, float Margin = 0.f) const;

private:
	TArray<TWeakObjectPtr<UFlareBurnComponent>> Flares;
};
