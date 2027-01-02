#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "DestructibleWindow.generated.h"

class AOxygenVolume;
class UArrowComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;

/** Coordinates are relative to IntactMesh, so holes follow the pane. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FWindowHole
{
    GENERATED_BODY()

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame)
    FVector LocalPosition = FVector::ZeroVector;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame)
    float LocalRadius = 2.f;
};

/** A pressure boundary. The actor must survive the destruction of its pane. */
UCLASS()
class FPS_BORANAGAJIN_API ADestructibleWindow : public ADestructibleObject
{
    GENERATED_BODY()
public:
    ADestructibleWindow();

    virtual void PostActorCreated() override;
    virtual float ReceiveDamage(const FDamageParams& DamageData) override;
    float ReceiveDamageAtHit(const FDamageParams& DamageData, const FHitResult& Hit);
    virtual void RestoreDestructibleObject() override;
    virtual void OnAfterLoad() override;
    virtual FVector GetRepairPoint(const FVector& ViewLocation) const override;
    virtual float GetRepairViewRadius() const override;

    UFUNCTION(BlueprintPure, Category="Window|Damage")
    bool IsWindowBroken() const { return bDestroyed; }

    UFUNCTION(BlueprintPure, Category="Window|Damage")
    int32 GetHoleCount() const { return Holes.Num(); }

    UFUNCTION(BlueprintPure, Category="Window|Atmosphere")
    AOxygenVolume* GetTargetVolume() const { return TargetVolume.Get(); }

    UFUNCTION(BlueprintCallable, Category="Window|Atmosphere")
    void SetTargetVolume(AOxygenVolume* NewVolume);

    // Equivalent normal-air volume lost per second at full pressure (m^3/s).
    float GetLeakConductance() const;
    float GetExteriorQueryMargin() const;
    FVector GetPullAcceleration(const FVector& Position, const AActor* Victim,
        float PressureRatio, bool bInsideRoom) const;

protected:
    virtual bool HasRepairableDamage() const override;
    virtual void HandleDamageRepaired() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
    virtual bool ShouldSimulateBrokenStaticMesh() const override;

    /** Place at the center of the opening; +X MUST point toward space. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Window|Components")
    TObjectPtr<UArrowComponent> BreachPoint;

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Window|Atmosphere")
    TObjectPtr<AOxygenVolume> TargetVolume;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Atmosphere", meta=(ClampMin="0.0"))
    float HoleLeakConductance = 0.35f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Atmosphere", meta=(ClampMin="0.0"))
    float BrokenLeakConductance = 35.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Damage", meta=(ClampMin="1", ClampMax="16"))
    int32 MaxHoles = 16;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Damage", meta=(ClampMin="0.1"))
    float HoleRadius = 2.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Damage", meta=(ClampMin="0.0"))
    float HoleMergeDistance = 3.f;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, SaveGame, Category="Window|Damage")
    TArray<FWindowHole> Holes;

    /** Debris should not seal the opening against character capsules. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Damage")
    bool bIgnorePawnCollisionOnDebris = true;

    /** Optional: authored pane material consumes WindowHoleCount and WindowHole0..15. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual")
    bool bUseHoleMaterialParameters = false;

    UFUNCTION(BlueprintImplementableEvent, Category="Window|Visual")
    void BP_OnWindowDamageStateChanged();

    /** Air rushing out through each hole. Spawned per hole; +X of the effect points toward space (BreachPoint +X). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak")
    TObjectPtr<UNiagaraSystem> HoleLeakEffect;

    /** Particle speed (cm/s) at full room pressure. Scaled by sqrt(pressure ratio). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak", meta=(ClampMin="1.0"))
    float LeakJetSpeed = 900.f;

    /** Room-side intake reach (cm, 30-100% per particle); the space-side plume is 1.5x longer. Clamped to 150 in the effect. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak", meta=(ClampMin="1.0", ClampMax="150.0"))
    float LeakJetLength = 120.f;

    /** Half angle (deg) of the intake funnel and the outside plume. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak", meta=(ClampMin="1.0", ClampMax="80.0"))
    float LeakJetHalfAngle = 40.f;

    /** Below this room pressure ratio the leak effect stops (nothing left to vent). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak", meta=(ClampMin="0.0", ClampMax="1.0"))
    float LeakEffectMinPressure = 0.03f;

    /** Move the effect from the stored hole point onto the rendered pane along BreachPoint X (complex trace). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak")
    bool bSnapLeakEffectToPane = true;

    /** Search distance (cm) on each side of the stored hole point for bSnapLeakEffectToPane. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Visual|Leak", meta=(ClampMin="0.0"))
    float LeakEffectSnapDistance = 40.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull", meta=(ClampMin="1.0"))
    float PullRange = 1800.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull", meta=(ClampMin="0.0"))
    float MaxPullAcceleration = 3500.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull", meta=(ClampMin="1.0"))
    float FullStrengthDistance = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull", meta=(ClampMin="0.0"))
    float ExteriorPullDistance = 250.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull", meta=(ClampMin="1.0"))
    float OpeningRadius = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull")
    bool bCheckPullOcclusion = true;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Window|Pull")
    TEnumAsByte<ECollisionChannel> PullOcclusionChannel = ECC_Visibility;

private:
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> HoleMaterials;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UNiagaraComponent>> HoleLeakEffects;
    FTimerHandle LeakEffectTimer;
    TWeakObjectPtr<AOxygenVolume> RegisteredVolume;

    void RegisterWithVolume();
    void UnregisterFromVolume();
    float ReceiveDamageInternal(const FDamageParams& DamageData, const FHitResult* ExactHit);
    bool ResolvePuncture(const FDamageParams& DamageData, const FHitResult* ExactHit, FHitResult& OutHit) const;
    bool AddHole(const FVector& ImpactPoint);
    void RefreshHoleVisuals();
    void RefreshLeakEffects();
    void ClearLeakEffects();
    void UpdateLeakEffectIntensity();
    FVector ResolveLeakEffectLocation(const FVector& HoleWorld, const FVector& OutDirection) const;
    void ConfigurePersistentBoundary();
};
