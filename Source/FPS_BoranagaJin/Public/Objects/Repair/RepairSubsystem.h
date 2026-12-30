#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RepairSubsystem.generated.h"

class ADestructibleObject;

/** The repairable objects of the world. A broken object has no collision any more, so it cannot be found with a trace. */
UCLASS()
class FPS_BORANAGAJIN_API URepairSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()
public:
	void Register(ADestructibleObject* Object) { Objects.AddUnique(Object); }
	void Unregister(ADestructibleObject* Object) { Objects.RemoveSwap(Object); }

	/** What the player looks at and can reach. ViewDirection has to be normalized. */
	ADestructibleObject* FindTarget(const FVector& ViewLocation, const FVector& ViewDirection, const AActor* Viewer) const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override
	{
		return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
	}

private:
	TArray<TWeakObjectPtr<ADestructibleObject>> Objects;
};
