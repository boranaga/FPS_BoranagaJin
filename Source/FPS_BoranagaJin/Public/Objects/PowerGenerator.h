#pragma once

#include "CoreMinimal.h"
#include "Interface/PowerSwitchInterface.h"
#include "Objects/DestructibleObject.h"
#include "PowerGenerator.generated.h"

class APowerGenerator;
class ADestructibleLight;
class ADestructibleElevator;
class ADestructibleElectricWire;
class AEmergencyLight;
class ARoom;
class ATemperatureRegulator;
class UAudioComponent;
class UChildActorComponent;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnGeneratorPowerChanged,
	APowerGenerator*, Generator, bool, bPowered);

/**
 * Destructible power generator.
 *
 * Supplies power to the assigned ADestructibleLights. When the generator fails
 * (for now: only when it is destroyed), those lights lose external power and go
 * dark without being destroyed, and the assigned AEmergencyLights switch on
 * in the same call. The assigned ADestructibleElevators stop where they are, and
 * the assigned ATemperatureRegulators stop keeping their rooms warm. Cut ends of the
 * assigned ADestructibleElectricWires are harmless without power.
 *
 * Lights can also be assigned per room: every ARoom in PoweredRooms adds its
 * RoomLights to PoweredLights and its EmergencyLights to EmergencyLights.
 *
 * The player turns it on and off with the buttons of its ControlPanel (Docs/PowerSwitchPanel.md).
 */
UCLASS()
class FPS_BORANAGAJIN_API APowerGenerator : public ADestructibleObject, public IPowerSwitchInterface
{
	GENERATED_BODY()
public:
	APowerGenerator();

	/**
	 * Change the generator output. Powering on is refused while destroyed.
	 * Used by the control panel. Kept public so other failure causes (fuel, event) can reuse it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Generator")
	void SetGeneratorPowered(bool bPowered);

	UFUNCTION(BlueprintPure, Category = "Generator")
	bool IsGeneratorPowered() const { return bIsPowered; }

	const TArray<TObjectPtr<ARoom>>& GetPoweredRooms() const { return PoweredRooms; }
	const TArray<TObjectPtr<ADestructibleElevator>>& GetPoweredElevators() const { return PoweredElevators; }
	bool PowersTemperatureRegulator(const ATemperatureRegulator* Regulator) const;

	/** Re-send the current power state to every assigned actor. */
	UFUNCTION(BlueprintCallable, Category = "Generator")
	void ApplyPowerStateToLinkedActors();

	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnGeneratorPowerChanged OnPowerChanged;

	/**
	 * Editor button: copy the lights of every room in PoweredRooms into PoweredLights
	 * and EmergencyLights. Entries added by an earlier run are replaced, so removing a
	 * room also removes its lights. Entries added by hand are kept.
	 */
	UFUNCTION(CallInEditor, Category = "Generator|Links")
	void AssignLightsFromRooms();

#pragma region PowerSwitchInterface
	virtual EPowerSwitchState GetPowerSwitchState() const override;
	virtual void SetSwitchedOn(bool bOn) override { SetGeneratorPowered(bOn); }
	virtual FSimpleMulticastDelegate& OnPowerSwitchStateChanged() override { return PowerSwitchStateChanged; }
#pragma endregion

#pragma region SaveableActorInterface
	virtual void OnAfterLoad() override;
#pragma endregion

	virtual void RestoreDestructibleObject() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

	void UpdateRunningSound();
	void WarnAboutInvalidLinks() const;
	/** Adds the lights of PoweredRooms to the lists. Returns how many were added. */
	int32 AddLightsFromRooms(TArray<TObjectPtr<ADestructibleLight>>* OutAddedLights,
		TArray<TObjectPtr<AEmergencyLight>>* OutAddedEmergencyLights);
#if WITH_EDITOR
	void SyncLightsFromRooms();
#endif

protected:
	/**
	 * The ON / OFF panel. Move this component to place the panel, in the Blueprint or on one placed machine.
	 * Child Actor Class: an APowerSwitchPanel Blueprint for another look, or None for a machine without a panel.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UChildActorComponent> ControlPanel;

	/**
	 * Rooms powered by this generator. Their RoomLights go to PoweredLights and their
	 * EmergencyLights go to EmergencyLights, both when this list is edited and at BeginPlay.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ARoom>> PoweredRooms;

	/** Lights powered by this generator. They turn off (not break) on failure. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ADestructibleLight>> PoweredLights;

	/** Elevators powered by this generator. They stop where they are on failure. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ADestructibleElevator>> PoweredElevators;

	/**
	 * Temperature regulators powered by this generator. List each regulator in one generator only.
	 * PoweredRooms has no effect on temperature: a regulator has its own list of rooms.
	 */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ATemperatureRegulator>> PoweredTemperatureRegulators;

	/** Wires powered by this generator. Without power their cut ends neither spark nor shock. A wire in no list always has power. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ADestructibleElectricWire>> PoweredElectricWires;

	/** Emergency lights switched on when this generator fails. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<AEmergencyLight>> EmergencyLights;

#if WITH_EDITORONLY_DATA
	// Entries the last room sync added, so the next sync can take them out again.
	UPROPERTY()
	TArray<TObjectPtr<ADestructibleLight>> LightsAddedFromRooms;
	UPROPERTY()
	TArray<TObjectPtr<AEmergencyLight>> EmergencyLightsAddedFromRooms;
#endif

	/** Power state at level start (false = generator already dead). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Generator")
	bool bStartsPowered = true;

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Generator")
	bool bIsPowered = true;

	/** Loop played at the generator while it runs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Sound")
	TObjectPtr<USoundBase> RunningLoopSound;

	/** Played once when the generator loses power. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Sound")
	TObjectPtr<USoundBase> PowerLossSound;

	/** Played once when the generator powers back on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Generator|Sound")
	TObjectPtr<USoundBase> PowerOnSound;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveRunningSound;

	FTimerHandle DeferredSyncTimerHandle;

private:
	FSimpleMulticastDelegate PowerSwitchStateChanged;
};
