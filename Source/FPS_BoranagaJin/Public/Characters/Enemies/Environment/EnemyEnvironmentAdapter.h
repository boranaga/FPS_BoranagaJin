#pragma once

#include "CoreMinimal.h"
#include "Characters/Enemies/Environment/EnemyEnvironmentTypes.h"

class IEnemyTacticalInteractable;
class UControlPanelButtonComponent;

/**
 * One entry point for every object an Enemy may use (Step 5-1, 5-3, 5-4).
 * ADestructibleLight and ADestructibleDoor go through their public gameplay API;
 * anything else must implement IEnemyTacticalInteractable (actor or component).
 * Anything without either yields no offers.
 */
namespace EnemyEnvironment
{
	/** Could this actor ever offer something (registry filter)? */
	FPS_BORANAGAJIN_API bool IsCandidate(const AActor* Actor);

	/** Tag, interface or built-in rule (exit doors, emergency lights) forbids any use. */
	FPS_BORANAGAJIN_API bool IsBlocked(const AActor* Actor);

	FPS_BORANAGAJIN_API void QueryOffers(AActor* Target, const AActor* Requester, TArray<FEnemyEnvironmentOffer>& OutOffers);

	FPS_BORANAGAJIN_API bool TryExecute(AActor* Target, AActor* Requester, int32 PlanId, EEnemyEnvironmentAction Action);

	/** Is the object now in the state the action was meant to produce? */
	FPS_BORANAGAJIN_API bool IsActionDone(const AActor* Target, EEnemyEnvironmentAction Action);

	/** Fills the visible state (light on, door open/locked) of a look at the object. */
	FPS_BORANAGAJIN_API void ReadObservedState(const AActor* Target, FEnemyKnownObject& InOutKnown);

	FPS_BORANAGAJIN_API IEnemyTacticalInteractable* FindInterface(AActor* Actor);
	FPS_BORANAGAJIN_API const IEnemyTacticalInteractable* FindInterface(const AActor* Actor);

	/** The button an Enemy presses for TurnOnMachine or TurnOffMachine. Null when Target is no panel. */
	FPS_BORANAGAJIN_API UControlPanelButtonComponent* GetMachineButton(const AActor* Target, EEnemyEnvironmentAction Action);

	/** A player is in or on an elevator that this generator powers: it must not stop now. */
	FPS_BORANAGAJIN_API bool IsPlayerInPoweredElevator(const AActor* Generator);

	FPS_BORANAGAJIN_API FString ActionName(EEnemyEnvironmentAction Action);
}
