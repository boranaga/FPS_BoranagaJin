#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "GasPipe.generated.h"

class ARoom;
class UDecalComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UNiagaraComponent;
class UNiagaraSystem;
class UAudioComponent;
class USoundBase;

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FGasPipeHole
{
    GENERATED_BODY()
    // Store only mesh-local state; world coordinates are reconstructed on load.
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame, Category="Gas")
    FVector LocalPoint = FVector::ZeroVector;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, SaveGame, Category="Gas")
    FVector LocalNormal = FVector::ForwardVector;
    // World time of the hit. Not saved: a leak from a loaded game surprises nobody.
    float OpenedAt = -BIG_NUMBER;
};

/** Destructible pressurized environmental pipe, independent from the room gas. */
UCLASS()
class FPS_BORANAGAJIN_API AGasPipe : public ADestructibleObject
{
    GENERATED_BODY()
public:
    AGasPipe();
    virtual float ReceiveDamage(const FDamageParams& DamageData) override;
    virtual void RestoreDestructibleObject() override;
    virtual bool CanRepairNow(FText& OutReason) const override;
    virtual FVector GetRepairPoint(const FVector& ViewLocation) const override;
    virtual float GetRepairViewRadius() const override;
    virtual void OnBeforeSave() override;
    virtual void OnAfterLoad() override;
    UFUNCTION(BlueprintCallable, Category="Gas|Supply")
    void SetGasSupplyEnabled(bool bEnabled);
    UFUNCTION(BlueprintPure, Category="Gas|Supply")
    bool IsGasSupplyEnabled() const { return bGasSupplyEnabled; }
    UFUNCTION(BlueprintPure, Category="Gas|Holes")
    int32 GetHoleCount() const { return Holes.Num(); }
    /** Turns the shared steam cloud of this pipe on or off while the game runs. */
    UFUNCTION(BlueprintCallable, Category="Gas|Visual")
    void SetShareCloud(bool bShare);
    UFUNCTION(BlueprintPure, Category="Gas|Visual")
    bool IsSharingCloud() const { return bShareCloud; }
    /** Turns the pausing of leaks that nobody sees on or off while the game runs. */
    UFUNCTION(BlueprintCallable, Category="Gas|Visual")
    void SetPauseUnseenLeaks(bool bPause);
    UFUNCTION(BlueprintPure, Category="Gas|Visual")
    bool IsPausingUnseenLeaks() const { return bPauseUnseenLeaks; }
    /** Pauses the steam of this pipe when no camera has drawn it for a while, and lets it go on as soon as one does. Called every frame. */
    void UpdateUnseenLeaks();
    /** Starts, moves and ends the sound of the gas inside the pipe as the listener comes and goes. Called every frame. */
    void UpdateFlowSound();
    // Use for callers with a genuine FHitResult. Does not apply damage a second time.
    float ReceiveDamageAtHit(const FDamageParams& DamageData, const FHitResult& Hit);
    void Simulate(float DeltaSeconds);
    /** Finds a jet of gas that Burns(point, radius) reports as burning. The pipe then ignores fire for CooldownSeconds. */
    bool TakeBurningLeak(TFunctionRef<bool(const FVector&, float)> Burns, float CooldownSeconds, FVector& OutPoint);
    bool AssignToRoom(ARoom* Room);
    void ReleaseRoomAssignment(const ARoom* Room);
protected:
    virtual bool HasRepairableDamage() const override;
    virtual void HandleDamageRepaired() override;
    /** The player has to close the valve before the pipe can be repaired. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Repair", meta=(EditCondition="bRepairable"))
    bool bRepairNeedsSupplyOff = false;
#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Gas|Room")
    TObjectPtr<ARoom> TargetRoom;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Holes", meta=(ClampMin="1", ClampMax="32"))
    int32 MaxHoles = 8;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Holes", meta=(ClampMin="0.0"))
    float HoleMergeDistance = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Holes", meta=(ClampMin="0.0"))
    float MinimumPunctureDamage = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Holes", meta=(ClampMin="0.1"))
    float HoleRadius = 3.f;
    UPROPERTY(EditAnywhere, SaveGame, BlueprintReadOnly, Category="Gas|Supply")
    bool bGasSupplyEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Supply", meta=(ClampMin="0.0"))
    float GasFlowPerHole = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Jet", meta=(ClampMin="1.0"))
    float JetLength = 250.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Jet", meta=(ClampMin="1.0", ClampMax="85.0"))
    float JetHalfAngle = 13.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Jet", meta=(ClampMin="0.0"))
    float JetSpeed = 1800.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Jet", meta=(ClampMin="0.0"))
    float JetDamagePerSecond = 25.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Jet")
    TEnumAsByte<ECollisionChannel> JetOcclusionChannel = ECC_Visibility;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    TObjectPtr<UNiagaraSystem> JetEffect;
    /** Jets that end close together make one cloud of fewer, thicker puffs instead of a full cloud each. Looks only; saves GPU time. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    bool bShareCloud = true;
    /** Jets share a cloud when their ends are at most this far apart. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual", meta=(ClampMin="0.0", Units="cm", EditCondition="bShareCloud"))
    float CloudShareDistance = 150.f;
    /** How many more puffs each further hole adds to the shared cloud. 1 costs as much as separate clouds. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual", meta=(ClampMin="0.0", ClampMax="1.0", EditCondition="bShareCloud"))
    float CloudPerExtraHole = 0.25f;
    /** Stops calculating the steam of leaks that no camera draws, CCTV and scopes included. Looks only: gas, damage and sound go on. Saves CPU time. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    bool bPauseUnseenLeaks = true;
    /** A leak pauses when it has not been drawn for this long. A new leak first fills its cloud. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual", meta=(ClampMin="0.2", Units="s", EditCondition="bPauseUnseenLeaks"))
    float UnseenPauseDelay = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    TObjectPtr<UMaterialInterface> HoleDecalMaterial;
    // Optional masked pipe material: clips the rendered surface around each impact.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    bool bUseMaskedHoleMaterial = false;
    /** Gas inside the undamaged pipe, heard at the nearest part of the pipe. Plays only while the supply is on and the listener is in reach. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Audio")
    TObjectPtr<USoundBase> FlowLoopSound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Audio", meta=(ClampMin="0.0"))
    float FlowVolume = 1.f;
    /** Gas that shoots out of a hole, one sound for each hole. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Audio")
    TObjectPtr<USoundBase> LeakLoopSound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Audio", meta=(ClampMin="0.0"))
    float LeakVolume = 1.f;
    UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category="Gas|Holes")
    TArray<FGasPipeHole> Holes;
private:
    TWeakObjectPtr<ARoom> AssignedRoom;
    float NextLeakBlastTime = 0.f;
    float JetsStartedAt = 0.f;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UMaterialInstanceDynamic>> HoleMaterials;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UNiagaraComponent>> Jets;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY(Transient)
    TArray<TObjectPtr<UAudioComponent>> LeakSounds;
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> FlowSound;
    /** Points on the surface of the pipe, in the space of the mesh. Found when the listener first comes near. */
    TArray<FVector> SurfacePoints;
    float ReceiveDamageInternal(const FDamageParams& Data, const FHitResult* ExactHit);
    bool ResolvePuncture(const FDamageParams& Data, FVector& Point, FVector& Normal) const;
    bool AddHole(const FVector& Point, const FVector& Normal);
    void GetWorldHole(const FGasPipeHole& Hole, FVector& Point, FVector& Normal) const;
    /** Distance from the hole to the first thing in the way of the jet, at most JetLength. Characters do not count. */
    float GetJetReach(const FVector& Point, const FVector& Normal) const;
    /** Puffs per second of one hole whose jet ends at End, when Ends are the ends of all jets of the pipe. */
    float GetCloudRate(const FVector& End, const TArray<FVector>& Ends) const;
    /** Moves the jet with the pipe and lets it end at the first thing in its way. */
    void UpdateJet(int32 Index);
    void UpdateHoleMaterial();
    /** One playing sound for each hole. Sounds of holes that stay go on without a break. */
    void UpdateLeakSounds();
    UAudioComponent* StartLoop(USoundBase* Sound, const FVector& Location, float Volume, float Pitch, float FadeSeconds);
    static void EndLoop(UAudioComponent* Loop, float FadeSeconds);
    void FindSurfacePoints();
    void RebuildEffects();
    void ClearEffects();
};
