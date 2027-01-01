#pragma once

#include "CoreMinimal.h"
#include "Interface/PowerSwitchInterface.h"
#include "Objects/DestructibleObject.h"
#include "TemperatureRegulator.generated.h"

class ARoom;
class ATemperatureRegulator;
class UAudioComponent;
class UChildActorComponent;
class UMaterialInterface;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTemperatureRegulatorChanged,
	ATemperatureRegulator*, Regulator, bool, bOperating);

/**
 * Keeps every room in ControlledRooms at the room's own SetPoint while it is switched on, has power and is not broken.
 * Powered by an APowerGenerator (its PoweredTemperatureRegulators list). Without a generator it always has power.
 * The player switches it with the buttons of its ControlPanel (Docs/PowerSwitchPanel.md).
 * See Docs/TemperatureRegulator_Design.md.
 */
UCLASS()
class FPS_BORANAGAJIN_API ATemperatureRegulator : public ADestructibleObject, public IPowerSwitchInterface
{
	GENERATED_BODY()
public:
	ATemperatureRegulator();

	/** Called by APowerGenerator, like ADestructibleElevator::SetExternalPowerAvailable. */
	UFUNCTION(BlueprintCallable, Category = "Temperature|Power")
	void SetExternalPowerAvailable(bool bAvailable);

	UFUNCTION(BlueprintPure, Category = "Temperature|Power")
	bool HasExternalPower() const { return bHasExternalPower; }

	/** Is switched on, has power and is not broken. */
	UFUNCTION(BlueprintPure, Category = "Temperature")
	bool IsOperating() const { return bSwitchedOn && bHasExternalPower && !bDestroyed; }

#pragma region PowerSwitchInterface
	virtual EPowerSwitchState GetPowerSwitchState() const override;
	/** The machine's own switch. It stays as it is through an outage, so a machine turned off does not start when the power returns. */
	UFUNCTION(BlueprintCallable, Category = "Temperature|Power")
	virtual void SetSwitchedOn(bool bOn) override;
	virtual FSimpleMulticastDelegate& OnPowerSwitchStateChanged() override { return PowerSwitchStateChanged; }
#pragma endregion

	UFUNCTION(BlueprintPure, Category = "Temperature|Power")
	bool IsSwitchedOn() const { return bSwitchedOn; }

	const TArray<TObjectPtr<ARoom>>& GetControlledRooms() const { return ControlledRooms; }

	/** Not called while a save is loaded. */
	UPROPERTY(BlueprintAssignable, Category = "Temperature")
	FOnTemperatureRegulatorChanged OnOperatingChanged;

	virtual void OnAfterLoad() override;
	virtual void RestoreDestructibleObject() override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	/** Rooms whose temperature this machine keeps. They do not have to be near it. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Temperature")
	TArray<TObjectPtr<ARoom>> ControlledRooms;

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Temperature|Power")
	bool bHasExternalPower = true;

	/** The switch at level start. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Power")
	bool bStartsSwitchedOn = true;

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Temperature|Power")
	bool bSwitchedOn = true;

	/**
	 * The ON / OFF panel. Move this component to place the panel, in the Blueprint or on one placed machine.
	 * Child Actor Class: an APowerSwitchPanel Blueprint for another look, or None for a machine without a panel.
	 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UChildActorComponent> ControlPanel;

	/** Small lamp that shows whether the machine works. It gives no light, so it does not expose the player. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> StatusLamp;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Status")
	TObjectPtr<UMaterialInterface> LampOnMaterial;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Status")
	TObjectPtr<UMaterialInterface> LampOffMaterial;

	/** Loop while the machine works. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Sound")
	TObjectPtr<USoundBase> RunningLoopSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Sound")
	TObjectPtr<USoundBase> StartSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Temperature|Sound")
	TObjectPtr<USoundBase> StopSound;

private:
	/** Tells the rooms, and updates lamp and loop. Safe to repeat. */
	void ApplyOperatingState();
	/** After power, damage or repair: applies the state, and reports it if it is new. */
	void HandleStateChange(bool bWasOperating);
	void FinishStartup();
	void WarnAboutInvalidLinks() const;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> ActiveRunningSound;
	FTimerHandle StartupTimer;
	FSimpleMulticastDelegate PowerSwitchStateChanged;
};
