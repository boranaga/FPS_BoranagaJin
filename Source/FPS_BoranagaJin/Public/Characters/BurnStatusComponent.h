#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Objects/FireAreaComponent.h"
#include "BurnStatusComponent.generated.h"

class UAudioComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FOnCaughtFire, AActor* /*Fire*/);

/**
 * Fire on the body of the player or an Enemy. Fires only report contact here, and this component deals the damage:
 * full damage inside a fire, less for a few seconds after leaving it. Several fires do not add up, the strongest counts.
 */
UCLASS(ClassGroup = (Custom))
class FPS_BORANAGAJIN_API UBurnStatusComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBurnStatusComponent();

	/** The owner touches this fire now. It counts for HoldSeconds, until the next report. */
	void Expose(const FFireDamageProfile& Profile, AActor* Fire, float HoldSeconds);
	/** Sets the owner alight without a fire around it, e.g. by a bottle that hits it. */
	void Ignite(const FFireDamageProfile& Profile, AActor* Fire);
	void Extinguish();

	bool IsBurning() const { return bBurning; }
	bool IsInFire() const;
	AActor* GetFire() const { return LastFire.Get(); }
	/** The body catches fire. Not called again while it burns. */
	FOnCaughtFire OnCaughtFire;

protected:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FExposure
	{
		TWeakObjectPtr<AActor> Fire;
		float DamagePerSecond = 0.f;
		float SecondsLeft = 0.f;
	};

	bool Start(const FFireDamageProfile& Profile, AActor* Fire);
	void DealDamage(float DamagePerSecond, float Seconds);
	void StartEffects();
	void UpdateEffects(float DeltaTime);

	static constexpr float DamageInterval = 0.25f;

	TArray<FExposure> Exposures;
	TWeakObjectPtr<AActor> LastFire;
	bool bBurning = false;
	float AfterburnLeft = 0.f;
	float AfterburnDamagePerSecond = 0.f;
	float SinceDamage = 0.f;
	float ScreenAmount = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> Flames;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoopSound;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> ScreenMaterial;
};
