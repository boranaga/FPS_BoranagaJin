#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ChemLightSubsystem.generated.h"

class AChemLightMarker;

/** The glow sticks that lie in the level. */
UCLASS()
class FPS_BORANAGAJIN_API UChemLightSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Add(AChemLightMarker* Stick) { Sticks.AddUnique(Stick); }
	void Remove(AChemLightMarker* Stick) { Sticks.Remove(Stick); }
	int32 GetCount() const { return Sticks.Num(); }
	/** The nearest one first. */
	void FindWithin(const FVector& Center, float Radius, TArray<AChemLightMarker*>& OutSticks) const;

private:
	TArray<TWeakObjectPtr<AChemLightMarker>> Sticks;
};
