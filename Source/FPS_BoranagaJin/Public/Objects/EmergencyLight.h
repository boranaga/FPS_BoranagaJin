#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleLight.h"
#include "EmergencyLight.generated.h"

class USoundBase;

/**
 * Battery-backed emergency light.
 *
 * Reuses every ADestructibleLight feature (light types, emissive material,
 * damage malfunction flicker, destruction, save/load). It starts switched off
 * and is switched on by an APowerGenerator when that generator loses power.
 * It ignores external power: it runs on its own battery.
 */
UCLASS()
class FPS_BORANAGAJIN_API AEmergencyLight : public ADestructibleLight
{
	GENERATED_BODY()
public:
	AEmergencyLight();

	virtual void Tick(float DeltaSeconds) override;

	/** Switch the emergency light on (called by the generator on power loss). */
	UFUNCTION(BlueprintCallable, Category = "Emergency Light")
	void ActivateEmergencyLight();

	/** Switch the emergency light off again (called when main power returns). */
	UFUNCTION(BlueprintCallable, Category = "Emergency Light")
	void DeactivateEmergencyLight();

	UFUNCTION(BlueprintPure, Category = "Emergency Light")
	bool IsEmergencyActive() const { return bEmergencyActive; }

#pragma region SaveableActorInterface
	virtual void OnAfterLoad() override;
#pragma endregion

	virtual void RestoreDestructibleObject() override;

protected:
	virtual void BeginPlay() override;
	/** It runs on its own battery while the emergency lasts. A destroyed one ignores its switch, so the request counts. */
	virtual bool HasCurrentForSparks() const override { return bEmergencyActive || Super::HasCurrentForSparks(); }
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	/** Starts/stops the beacon rotation tick to match the current state. */
	void RefreshBeaconTick();

protected:
	/** Played once at the light when it is activated. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Emergency Light")
	TObjectPtr<USoundBase> ActivateSound;

	/** Rotate LightRoot (around its local Z) while active, like a beacon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Emergency Light|Beacon")
	bool bRotateLightWhenActive = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Emergency Light|Beacon",
		meta = (EditCondition = "bRotateLightWhenActive", Units = "deg"))
	float BeaconRotationSpeed = 180.f;

	/** True while the emergency mode is requested; the light switch follows it. */
	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Emergency Light")
	bool bEmergencyActive = false;
};
