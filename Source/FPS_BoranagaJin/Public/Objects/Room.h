#pragma once

#include "CoreMinimal.h"
#include "Objects/Atmosphere/OxygenVolume.h"
#include "Room.generated.h"

class ADestructibleDoor;
class ADestructibleWindow;
class ADestructibleLight;
class AEmergencyLight;
class AGasPipe;
class ASiren;
class ATemperatureRegulator;
class UGasSystemSubsystem;
class UBoxComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPostProcessComponent;
class APawn;

UENUM(BlueprintType)
enum class ERoomEmergencyPhase : uint8
{
    Idle,
    Countdown,
    ClosingDoors,
    Secured,
    AlarmOnly
};

/** A compartment sharing one boundary for atmosphere, gas, and emergency control. */
UCLASS()
class FPS_BORANAGAJIN_API ARoom : public AOxygenVolume
{
    GENERATED_BODY()
public:
    ARoom();
    virtual void Tick(float DeltaSeconds) override;
    virtual bool ShouldSaveTransform() const override { return true; }
    virtual void OnBeforeSave() override;
    virtual void OnAfterLoad() override;

    UFUNCTION(BlueprintPure, Category="Room|Emergency")
    ERoomEmergencyPhase GetEmergencyPhase() const { return EmergencyPhase; }

    UFUNCTION(BlueprintPure, Category="Room|Emergency")
    bool IsInEmergency() const { return EmergencyPhase != ERoomEmergencyPhase::Idle; }

    DECLARE_EVENT_OneParam(ARoom, FOnEmergencyPhaseChanged, ARoom*);
    FOnEmergencyPhaseChanged& OnEmergencyPhaseChanged() { return EmergencyPhaseChanged; }

    UFUNCTION(BlueprintPure, Category="Room|Objects")
    bool ContainsObjectPoint(const FVector& WorldPoint) const;

    const UBoxComponent* GetRoomObjectBounds() const { return RoomObjectBounds; }

    // Read-only views for the Enemy room graph (UEnemyTacticalSubsystem). No gas logic.
    const TArray<TObjectPtr<ADestructibleDoor>>& GetDoors() const { return Doors; }
    const TArray<TObjectPtr<ADestructibleLight>>& GetRoomLights() const { return RoomLights; }
    const TArray<TObjectPtr<AEmergencyLight>>& GetEmergencyLights() const { return EmergencyLights; }
    const TArray<TObjectPtr<ARoom>>& GetManualNeighbors() const { return ManualNeighbors; }
    bool UsesManualNeighbors() const { return bUseManualNeighbors || !ManualNeighbors.IsEmpty(); }
    float GetAutomaticNeighborDistance() const { return AutomaticNeighborDistance; }
    /** World-space box of the room volume. */
    FBox GetRoomBox() const;

    /**
     * Editor only: finds ASiren, ADestructibleDoor, ADestructibleWindow, AGasPipe, ADestructibleLight and
     * AEmergencyLight actors in this room's level whose bounds center lies inside RoomObjectBounds, and adds
     * them to Sirens, Doors, RoomWindows, GasPipes, RoomLights and EmergencyLights. Windows, pipes and lights
     * already claimed by another room are skipped.
     */
    UFUNCTION(CallInEditor, Category="Room|Equipment")
    void AutoAssignRoomObjects();

    UFUNCTION(BlueprintCallable, Category="Room|Propagation")
    void SetManualNeighbors(const TArray<ARoom*>& Neighbors);
    UFUNCTION(BlueprintPure, Category="Gas|Room")
    float GetGasConcentration() const { return Concentration; }
    UFUNCTION(BlueprintPure, Category="Gas|Room")
    bool IsGasExplosionAllowed() const { return bAllowGasExplosion; }
    bool IsRoomFogVisible() const;
    void SetGasExplosionAllowed(bool bAllowed) { bAllowGasExplosion = bAllowed; }
    UFUNCTION(BlueprintCallable, Category="Gas|Room")
    void SetVentilationRate(float NewRate);
    UFUNCTION(BlueprintCallable, Category="Gas|Room")
    void PurgeGas();
    // Amount is in abstract gameplay volume units (m^3 equivalent).
    void AddGas(float Amount);
    float GetRoomVolume() const;
    float GetOpticalDepth(const FVector& Start, const FVector& End) const;

    /** Degrees Celsius, the same everywhere in the room. See Docs/RoomTemperature_Design.md. */
    UFUNCTION(BlueprintPure, Category="Room|Temperature")
    float GetTemperature() const { return Temperature; }
    UFUNCTION(BlueprintCallable, Category="Room|Temperature")
    void SetTemperature(float NewTemperature);
    UFUNCTION(BlueprintPure, Category="Room|Temperature")
    bool IsTemperatureEnabled() const;
    /** A regulator works, or the room never had one. */
    UFUNCTION(BlueprintPure, Category="Room|Temperature")
    bool IsTemperatureControlled() const;
    /** Called by ATemperatureRegulator for each of its rooms. */
    void SetTemperatureControl(ATemperatureRegulator* Source, bool bOperating);
    void RemoveTemperatureControl(const ATemperatureRegulator* Source);
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** Independent region for map structures and hologram hits. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Room|Objects")
    TObjectPtr<UBoxComponent> RoomObjectBounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Gas|Components")
    TObjectPtr<UNiagaraComponent> RoomFog;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Gas|Components")
    TObjectPtr<UPostProcessComponent> GasPostProcess;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual")
    TObjectPtr<UNiagaraSystem> RoomFogSystem;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Visual", meta=(ClampMin="0.0", ClampMax="1.0"))
    float MaxPostProcessWeight = 0.65f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Vision", meta=(ClampMin="0.0"))
    float ExtinctionPerMeter = 2.5f;
    UPROPERTY(EditAnywhere, SaveGame, BlueprintReadOnly, Category="Gas|Room", meta=(ClampMin="0.0"))
    float VentilationRate = 0.015f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Damage", meta=(ClampMin="0.0", ClampMax="1.0"))
    float ToxicThreshold = 0.15f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Damage", meta=(ClampMin="0.0"))
    float ExposureGraceSeconds = 2.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Damage", meta=(ClampMin="0.0"))
    float MaxDamagePerSecond = 12.f;
    /** Fire sets off leaked gas in this room. Also needs Project Settings > Game > Fire > Enable Gas Explosion. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Gas|Explosion")
    bool bAllowGasExplosion = true;
    UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category="Gas|Room")
    float Concentration = 0.f;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment")
    TArray<TObjectPtr<ADestructibleDoor>> Doors;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment")
    TArray<TObjectPtr<ASiren>> Sirens;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment")
    TArray<TObjectPtr<ADestructibleWindow>> RoomWindows;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment")
    TArray<TObjectPtr<AGasPipe>> GasPipes;
    // Ordinary lights of this room. Emergency lights go in EmergencyLights instead.
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment", meta=(DisallowedClasses="/Script/FPS_BoranagaJin.EmergencyLight"))
    TArray<TObjectPtr<ADestructibleLight>> RoomLights;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Equipment")
    TArray<TObjectPtr<AEmergencyLight>> EmergencyLights;
#if WITH_EDITORONLY_DATA
    // Auto Assign clears all equipment lists first instead of only adding new entries.
    UPROPERTY(EditInstanceOnly, Category="Room|Equipment|Auto Assign")
    bool bAutoAssignReplacesExisting = false;
    // Doors sit on the wall between rooms, so they may lie this far outside RoomObjectBounds.
    UPROPERTY(EditInstanceOnly, Category="Room|Equipment|Auto Assign", meta=(ClampMin="0.0", Units="cm"))
    float AutoAssignDoorTolerance = 50.f;
#endif

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Emergency")
    bool bEnableEmergencyResponse = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Emergency", meta=(ClampMin="0.0", ClampMax="1.0"))
    float EmergencyGasThreshold = 0.35f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Emergency", meta=(ClampMin="0.0", ClampMax="1.0"))
    float EmergencyOxygenThreshold = 0.55f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Emergency", meta=(ClampMin="0.0", Units="s"))
    float EmergencyDoorCloseDelay = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Emergency")
    bool bPermanentlyLockEmergencyDoors = false;

    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Propagation")
    bool bUseManualNeighbors = false;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category="Room|Propagation")
    TArray<TObjectPtr<ARoom>> ManualNeighbors;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Propagation", meta=(ClampMin="0.0", Units="cm"))
    float AutomaticNeighborDistance = 100.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Propagation")
    bool bEnableRoomPropagation = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Propagation", meta=(ClampMin="0.0", ClampMax="1.0"))
    float GasPropagationThreshold = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Propagation", meta=(ClampMin="0.0"))
    float GasExchangeRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Propagation", meta=(ClampMin="0.0"))
    float OxygenExchangeRate = 1.f;
    // Converts open-window outflow into room gas clearance.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Atmosphere", meta=(ClampMin="0.0"))
    float BreachGasClearanceMultiplier = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Temperature")
    bool bEnableTemperature = true;
    /** What a working temperature regulator keeps, in degrees Celsius. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Temperature", meta=(EditCondition="bEnableTemperature"))
    float SetPoint = 21.f;
    /** Start below SetPoint for a room whose regulator stopped long ago. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Temperature", meta=(EditCondition="bEnableTemperature"))
    float InitialTemperature = 21.f;
    /** Above 1 the room loses heat faster while no regulator works. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Room|Temperature", meta=(ClampMin="0.0", EditCondition="bEnableTemperature"))
    float HeatLossScale = 1.f;
    UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category="Room|Temperature")
    float Temperature = 21.f;

private:
    friend class UGasSystemSubsystem;
    UPROPERTY(SaveGame)
    ERoomEmergencyPhase EmergencyPhase = ERoomEmergencyPhase::Idle;
    FOnEmergencyPhaseChanged EmergencyPhaseChanged;
    UPROPERTY(SaveGame)
    float EmergencyCountdownRemaining = 0.f;
    TArray<TWeakObjectPtr<ADestructibleDoor>> RegisteredDoors;
    bool bSirenRequestActive = false;
    void UpdateEmergency(float DeltaSeconds);
    void SetSirenRequests(bool bEnabled);
    void IntegrateGas(float DeltaSeconds);
    void FinishGasStep(float DeltaSeconds);
    double GasOverflow = 0.0;
    bool bGasReadyToSpread = false;
    bool bHadGasBeforeStep = false;
    // Save only stable victim keys; transient references never enter the archive.
    UPROPERTY(SaveGame)
    TMap<FString, float> ExposureSeconds;
    float PendingGas = 0.f;
    /** False in saves from before rooms had a temperature. */
    UPROPERTY(SaveGame)
    bool bHasTemperatureData = false;
    /** Stays true when the regulator is gone, or the room would count as one that never had any. */
    UPROPERTY(SaveGame)
    bool bHasRegulator = false;
    bool bRestoredTemperature = false;
    TMap<TWeakObjectPtr<const ATemperatureRegulator>, bool> TemperatureControls;
    void IntegrateTemperature(float DeltaSeconds, double Flames);
    void UpdateVisuals();
    void UpdateExposure(float DeltaSeconds);
    FString GetVictimKey(const APawn* Pawn) const;
};
