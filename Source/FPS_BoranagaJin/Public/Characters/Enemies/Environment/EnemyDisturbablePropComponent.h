#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Characters/Enemies/Environment/EnemyTacticalInteractable.h"
#include "EnemyDisturbablePropComponent.generated.h"

class UPrimitiveComponent;
class USoundBase;

/**
 * Put on a physics prop to let Enemies knock it (Step 5-5). The prop really moves
 * (impulse on its simulating primitive); the AI noise is reported where the prop is,
 * with the Enemy as instigator so Enemies filter their own sound.
 */
UCLASS(ClassGroup = (AI), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UEnemyDisturbablePropComponent : public UActorComponent, public IEnemyTacticalInteractable
{
	GENERATED_BODY()

public:
	UEnemyDisturbablePropComponent();

	virtual void QueryEnemyOffers(const AActor* Requester, TArray<FEnemyEnvironmentOffer>& OutOffers) const override;
	virtual bool TryExecuteEnemyAction(AActor* Requester, int32 PlanId, EEnemyEnvironmentAction Action) override;
	virtual bool IsEnemyInteractionBlocked() const override { return bBlocked; }

	/** Velocity change given to the prop (cm/s), independent of its mass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop", meta = (ClampMin = "0.0", Units = "cm/s"))
	float ImpulseSpeed = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop", meta = (ClampMin = "0.0"))
	float NoiseLoudness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop", meta = (ClampMin = "0.0", Units = "cm"))
	float NoiseRange = 1500.f;

	/** Noise follows the moving prop after this delay. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop", meta = (ClampMin = "0.0", Units = "s"))
	float NoiseDelay = 0.25f;

	/** Optional sound at the prop (the prop's own impact audio may already cover it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop")
	TObjectPtr<USoundBase> DisturbSound;

	/** No knocking before this many seconds pass again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop", meta = (ClampMin = "0.0", Units = "s"))
	float Cooldown = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Prop")
	bool bBlocked = false;

private:
	UPrimitiveComponent* FindSimulatingPrimitive() const;
	void ReportNoise();

	TWeakObjectPtr<AActor> LastRequester;
	FTimerHandle NoiseTimerHandle;
	float LastDisturbTime = -BIG_NUMBER;
};
