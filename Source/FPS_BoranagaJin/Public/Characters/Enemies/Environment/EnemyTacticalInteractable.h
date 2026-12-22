#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"
#include "EnemyTacticalInteractable.generated.h"

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UEnemyTacticalInteractable : public UInterface
{
	GENERATED_BODY()
};

/**
 * An object an Enemy may use (EnemyAI_Design.md 8.1, Step 5-1). Implemented by an actor
 * or by one of its components. Lights and doors use built-in adapters instead
 * (EnemyEnvironmentAdapter), so their classes stay untouched.
 */
class FPS_BORANAGAJIN_API IEnemyTacticalInteractable
{
	GENERATED_BODY()

public:
	/** Offers for this Enemy now. Leave OutOffers alone when nothing is allowed. */
	virtual void QueryEnemyOffers(const AActor* Requester, TArray<FEnemyEnvironmentOffer>& OutOffers) const = 0;

	/** Do it through the object's normal gameplay path. False = refused, nothing changed. */
	virtual bool TryExecuteEnemyAction(AActor* Requester, int32 PlanId, EEnemyEnvironmentAction Action) = 0;

	/** Policy block on top of the actor tag. */
	virtual bool IsEnemyInteractionBlocked() const { return false; }
};
