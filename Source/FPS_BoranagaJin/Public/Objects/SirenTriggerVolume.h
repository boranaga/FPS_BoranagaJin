#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "SirenTriggerVolume.generated.h"

class ASiren;
class UBoxComponent;

/** Test trigger. Any living player inside the box keeps its sirens active. */
UCLASS()
class FPS_BORANAGAJIN_API ASirenTriggerVolume : public AActor
{
    GENERATED_BODY()

public:
    ASirenTriggerVolume();

    UFUNCTION(BlueprintPure, Category = "Siren Trigger")
    bool IsPlayerInside() const { return bPlayerInside; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Siren Trigger|Components")
    TObjectPtr<UBoxComponent> TriggerBounds;

    /** Assign one or more siren actors on the placed level instance. */
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Siren Trigger")
    TArray<TObjectPtr<ASiren>> TargetSirens;

    /** Explicit occupancy query period, not an every-frame actor tick. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Siren Trigger", meta = (ClampMin = "0.02", Units = "s"))
    float CheckInterval = 0.1f;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Siren Trigger")
    bool bPlayerInside = false;

private:
    FTimerHandle OccupancyTimer;
    TSet<TWeakObjectPtr<ASiren>> RequestedSirens;

    void CheckOccupancy();
    void UpdateSirenRequests(bool bOccupied);
};
