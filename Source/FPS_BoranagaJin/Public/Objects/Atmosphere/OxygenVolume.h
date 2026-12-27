#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/SaveableActorInterface.h"
#include "OxygenVolume.generated.h"

class ADestructibleWindow;
class APawn;
class UBoxComponent;
class UPrimitiveComponent;

/** Well-mixed compartment. 1 = normal breathable air; 0 = vacuum.
 *  Oxygen availability and pressure are coupled (constant air composition).
 */
UCLASS()
class FPS_BORANAGAJIN_API AOxygenVolume : public AActor, public ISaveableActorInterface
{
    GENERATED_BODY()
public:
    AOxygenVolume();
    virtual void Tick(float DeltaSeconds) override;
    virtual void PostActorCreated() override;
    virtual FGuid GetInstanceID() const override { return InstanceID; }
    virtual bool IsRuntimeSpawned() const override { return bRuntimeSpawned; }
    virtual void SetRuntimeSpawned(bool bValue) override;
    virtual void OnAfterLoad() override;
#if WITH_EDITOR
    virtual void PostEditImport() override;
    virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
#endif

    UFUNCTION(BlueprintPure, Category="Atmosphere")
    float GetOxygenConcentration() const { return OxygenConcentration; }

    UFUNCTION(BlueprintPure, Category="Atmosphere")
    float GetPressureRatio() const { return OxygenConcentration; }

    /** Suffocation damage starts below this concentration. */
    UFUNCTION(BlueprintPure, Category="Atmosphere")
    float GetSuffocationThreshold() const { return SuffocationThreshold; }

    UFUNCTION(BlueprintPure, Category="Atmosphere")
    float GetVolumeM3() const;

    UFUNCTION(BlueprintPure, Category="Atmosphere")
    bool ContainsPoint(const FVector& Point) const;

    /** Manual life-support/repair/test operation; no automatic refill by default. */
    UFUNCTION(BlueprintCallable, Category="Atmosphere")
    void SetOxygenConcentration(float NewConcentration);

    UFUNCTION(BlueprintCallable, Category="Atmosphere|Physics")
    void RegisterPhysicsBody(UPrimitiveComponent* Component);

    UFUNCTION(BlueprintCallable, Category="Atmosphere|Physics")
    void UnregisterPhysicsBody(UPrimitiveComponent* Component);

    void RegisterWindow(ADestructibleWindow* Window);
    void UnregisterWindow(ADestructibleWindow* Window);
    bool IsOxygenSimulationEnabled() const { return bEnableOxygenSimulation; }
    FVector GetPullAccelerationAt(const FVector& Position, const AActor* Victim) const;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    double GetWindowLeakConductance() const;
    bool HasBrokenWindow() const;
    bool bEnableOxygenSimulation = true;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Atmosphere|Components")
    TObjectPtr<UBoxComponent> RoomBounds;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(ClampMin="0.0", ClampMax="1.0"))
    float InitialOxygenConcentration = 1.f;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category="Atmosphere")
    float OxygenConcentration = 1.f;

    // Optional normal-air inflow conductance, m^3/s. Zero disables replenishment.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere", meta=(ClampMin="0.0"))
    float LifeSupportConductance = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Damage", meta=(ClampMin="0.001", ClampMax="1.0"))
    float SuffocationThreshold = 0.3f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Damage", meta=(ClampMin="0.0"))
    float MinSuffocationDamagePerSecond = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Damage", meta=(ClampMin="0.0"))
    float MaxSuffocationDamagePerSecond = 18.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Damage", meta=(ClampMin="0.05"))
    float DamageInterval = 0.2f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Query", meta=(ClampMin="0.02"))
    float CandidateRefreshInterval = 0.1f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Physics")
    bool bSearchAllObjectChannelsForPhysics = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Physics", meta=(ClampMin="0.0"))
    float MaxPhysicsPullAcceleration = 5000.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Physics", meta=(ClampMin="0.0"))
    float MaxPhysicsOutflowSpeed = 1800.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Enemy", meta=(ClampMin="0.0"))
    float EnemyMaxPullSpeed = 850.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Enemy", meta=(ClampMin="0.1"))
    float EnemyPullDamping = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Atmosphere|Debug")
    bool bDrawDebugBounds = false;

private:
    UPROPERTY(EditInstanceOnly, Category="Save")
    FGuid InstanceID;
    UPROPERTY(Transient)
    bool bRuntimeSpawned = false;
    bool bRestoredAtmosphere = false;
    TSet<TWeakObjectPtr<ADestructibleWindow>> Windows;
    TSet<TWeakObjectPtr<APawn>> PawnCandidates;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> PhysicsCandidates;
    TSet<TWeakObjectPtr<UPrimitiveComponent>> ExplicitPhysicsBodies;
    TMap<TWeakObjectPtr<APawn>, FVector> EnemyDriftVelocities;
    float RefreshCountdown = 0.f;
    float DamageAccumulator = 0.f;
    bool bHadPull = false;
    bool bHadHypoxia = false;

    void RefreshCandidates(bool bHasPull, float ExteriorMargin);
    void ApplySuffocation(float Dt);
    void ApplyPull(float Dt, bool bHasPull);
    bool IsPrimaryVolume(const FVector& Position) const;
    void IntegrateAtmosphere(float Dt, double LeakConductance);
};
