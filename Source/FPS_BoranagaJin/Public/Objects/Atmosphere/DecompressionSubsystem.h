#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DecompressionSubsystem.generated.h"

class AOxygenVolume;

/** World-local registry. No level-wide actor scan in player movement. */
UCLASS()
class FPS_BORANAGAJIN_API UDecompressionSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    void RegisterVolume(AOxygenVolume* Volume);
    void UnregisterVolume(AOxygenVolume* Volume);
    FVector GetPullAcceleration(const FVector& Position, const AActor* Victim) const;
    AOxygenVolume* FindVolumeAt(const FVector& Position) const;
    virtual void Deinitialize() override;
protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
private:
    TSet<TWeakObjectPtr<AOxygenVolume>> Volumes;
};
