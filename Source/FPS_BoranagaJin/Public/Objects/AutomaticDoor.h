#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleDoor.h"
#include "AutomaticDoor.generated.h"

/**
 * A door that opens for every living character in front of its sensor, player or Enemy, and closes by itself some time
 * after the last one has left (Docs/AutomaticDoor.md).
 *
 * It has no prompt and no buttons. Movement, sounds, destruction, saving and the emergency lock are those of
 * ADestructibleDoor. Nothing runs while nobody is near.
 */
UCLASS(HideCategories = ("Door|Control Panel", "Door|Interaction"))
class FPS_BORANAGAJIN_API AAutomaticDoor : public ADestructibleDoor
{
	GENERATED_BODY()
public:
	AAutomaticDoor();

	/** Off: the door stays as it is, open or closed, and moves only for OpenDoor and CloseDoor. */
	UFUNCTION(BlueprintCallable, Category = "Door|Sensor")
	void SetSensorEnabled(bool bEnabled);
	UFUNCTION(BlueprintPure, Category = "Door|Sensor")
	bool IsSensorEnabled() const { return bSensorEnabled; }

	UBoxComponent* GetSensor() const { return Sensor; }

	virtual bool SupportsControlPanel() const override { return false; }
	virtual bool IsAutomatic() const override { return true; }
	virtual bool OpensByItselfFor(const AActor* Actor) const override;

	virtual void SetDoorOpen(bool bOpen) override;
	virtual void RequestEmergencyClosure(bool bLockPermanently) override;
	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override { return false; }

	/** Without the sensor: fire and blasts measure the door with this. */
	virtual FBox GetComponentsBoundingBox(bool bNonColliding = false, bool bIncludeFromChildActors = false) const override;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	/** Someone who comes back while the door closes does not have to wait for it. */
	virtual bool CanReverseMovement(bool bOpen) const override { return bOpen; }

	/** The area in which characters are noticed. Does not move with the door. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Door|Sensor")
	TObjectPtr<UBoxComponent> Sensor;

	UPROPERTY(EditAnywhere, SaveGame, BlueprintReadOnly, Category = "Door|Sensor")
	bool bSensorEnabled = true;

	/** Seconds from the moment the sensor area is empty until the door closes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door|Sensor", meta = (ClampMin = "0.0", Units = "s"))
	float AutoCloseDelay = 2.f;

	/** Fit the sensor area to the door mesh. Off: place and size the Sensor component by hand. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Sensor")
	bool bAutoFitSensor = true;

	/** How far the sensor reaches in front of the door and behind it. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Sensor", meta = (EditCondition = "bAutoFitSensor", ClampMin = "50.0", Units = "cm"))
	float SensorDistance = 250.f;

	/** How far the sensor reaches past both sides of the door. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door|Sensor", meta = (EditCondition = "bAutoFitSensor", ClampMin = "0.0", Units = "cm"))
	float SensorSideMargin = 30.f;

private:
	/** Expects the door in its closed pose. */
	void FitSensor();
	/** Look at the sensor regularly until the door is closed and nobody is near. */
	void StartSensing();
	void UpdateSensor();
	AActor* FindSensedActor() const;
	static bool CanBeSensed(const AActor* Actor);

	UFUNCTION()
	void HandleSensorBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	FTimerHandle SensorTimer;
	double LastSensedTime = 0.0;
};
