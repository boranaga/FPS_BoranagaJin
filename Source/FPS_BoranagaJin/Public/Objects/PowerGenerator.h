#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "PowerGenerator.generated.h"

class APowerGenerator;
class ADestructibleLight;
class ADestructibleElevator;
class AEmergencyLight;
class UAudioComponent;
class USoundBase;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnGeneratorPowerChanged,
	APowerGenerator*, Generator, bool, bPowered);

/**
 * Destructible power generator.
 *
 * Supplies power to the assigned ADestructibleLights. When the generator fails
 * (for now: only when it is destroyed), those lights lose external power and go
 * dark without being destroyed, and the assigned AEmergencyLights switch on
 * in the same call. The assigned ADestructibleElevators stop where they are.
 */
UCLASS()
class FPS_BORANAGAJIN_API APowerGenerator : public ADestructibleObject
{
	GENERATED_BODY()
public:
	APowerGenerator();

	/**
	 * Change the generator output. Powering on is refused while destroyed.
	 * Kept public so other failure causes (switch, fuel, event) can reuse it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Generator")
	void SetGeneratorPowered(bool bPowered);

	UFUNCTION(BlueprintPure, Category = "Generator")
	bool IsGeneratorPowered() const { return bIsPowered; }

	/** Re-send the current power state to every assigned light and elevator. */
	UFUNCTION(BlueprintCallable, Category = "Generator")
	void ApplyPowerStateToLinkedActors();

	UPROPERTY(BlueprintAssignable, Category = "Generator")
	FOnGeneratorPowerChanged OnPowerChanged;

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

protected:
	/** Lights powered by this generator. They turn off (not break) on failure. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ADestructibleLight>> PoweredLights;

	/** Elevators powered by this generator. They stop where they are on failure. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<ADestructibleElevator>> PoweredElevators;

	/** Emergency lights switched on when this generator fails. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
	TArray<TObjectPtr<AEmergencyLight>> EmergencyLights;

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
};
