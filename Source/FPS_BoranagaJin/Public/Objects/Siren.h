#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "Siren.generated.h"

class USceneComponent;
class USpotLightComponent;
class UAudioComponent;

/** Destructible alarm with a shared rotating light pivot and spatial loop audio. */
UCLASS()
class FPS_BORANAGAJIN_API ASiren : public ADestructibleObject
{
    GENERATED_BODY()

public:
    ASiren();
    virtual void Tick(float DeltaSeconds) override;
    virtual void RestoreDestructibleObject() override;
    virtual void OnAfterLoad() override;

    /** Manual request. Trigger requests are independent and are combined with OR. */
    UFUNCTION(BlueprintCallable, Category = "Siren|Control")
    void SetSirenActive(bool bEnabled);

    UFUNCTION(BlueprintCallable, Category = "Siren|Control")
    void ActivateSiren();

    UFUNCTION(BlueprintCallable, Category = "Siren|Control")
    void DeactivateSiren();

    UFUNCTION(BlueprintPure, Category = "Siren|Control")
    bool IsSirenActive() const { return bSirenActive; }

    /** Each source owns exactly one request. Repeated calls are idempotent. */
    UFUNCTION(BlueprintCallable, Category = "Siren|Control")
    void SetTriggerActive(AActor* Source, bool bEnabled);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Siren|Components")
    TObjectPtr<USceneComponent> RotationPivot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Siren|Components")
    TObjectPtr<USpotLightComponent> SpotLightA;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Siren|Components")
    TObjectPtr<USpotLightComponent> SpotLightB;

    /** Assign a looping Sound Wave, Sound Cue or MetaSound to this component. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Siren|Components")
    TObjectPtr<UAudioComponent> SirenAudio;

    /** Axis in the pivot's initial local coordinate system. Zero disables rotation. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Siren|Rotation")
    FVector RotationAxis = FVector::UpVector;

    /** Degrees per second. Negative values reverse direction. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Siren|Rotation")
    float RotationSpeed = 180.f;

    /** Stop at the current angle when off; optionally return to the initial pose. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Siren|Rotation")
    bool bResetRotationOnDeactivate = false;

private:
    // Save intent, not transient trigger occupancy or duplicated parent health.
    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Siren|Control")
    bool bManualActive = false;

    UPROPERTY(VisibleInstanceOnly, Transient, Category = "Siren|Control")
    bool bSirenActive = false;

    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Siren|Rotation")
    float RotationPhaseDegrees = 0.f;

    UPROPERTY(Transient)
    TArray<TObjectPtr<USpotLightComponent>> ControlledLights;

    // Authored intensities, restored when the player turns flash reduction off.
    TArray<float> BaseIntensities;
    bool bFlashReduced = false;
    void RefreshFlashReduction();

    // Level trigger requests are reconstructed from current occupancy, never saved.
    TSet<TWeakObjectPtr<AActor>> ActiveTriggerSources;
    FQuat InitialPivotRotation = FQuat::Identity;
    bool bRuntimeReady = false;

    void InitializeLights();
    void RefreshSirenState(bool bForceRefresh = false);
    void ApplyOutputs(bool bEnabled);
    void ApplyRotationPhase();
    void PruneTriggerSources();
};
