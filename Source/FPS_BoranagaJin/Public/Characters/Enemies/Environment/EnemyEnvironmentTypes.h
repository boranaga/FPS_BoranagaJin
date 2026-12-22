#pragma once

#include "CoreMinimal.h"
#include "EnemyEnvironmentTypes.generated.h"

/** What an Enemy can do to a world object (EnemyAI_Design.md 8.1, Step 5-1). */
UENUM(BlueprintType)
enum class EEnemyEnvironmentAction : uint8
{
	DisturbProp,
	DamageLight,
	TurnOffLight,
	OpenDoor,
	CloseDoor
};

/** One thing an object lets this Enemy do right now. */
struct FEnemyEnvironmentOffer
{
	TWeakObjectPtr<AActor> Target;
	EEnemyEnvironmentAction Action = EEnemyEnvironmentAction::DisturbProp;
	/** Where the Enemy stands to do it. */
	FVector InteractionLocation = FVector::ZeroVector;
	/** The object's own estimate; the Decision adds what it knows of the player. */
	float BaseBenefit01 = 0.5f;
	/** Cannot be undone by the Enemy (a broken light). */
	bool bIrreversible = false;
};

/** What the Enemy last saw of an object. Never refreshed without a look. */
struct FEnemyKnownObject
{
	TWeakObjectPtr<AActor> Actor;
	FVector Location = FVector::ZeroVector;
	FName NodeId = NAME_None;
	float LastSeenTime = -BIG_NUMBER;
	bool bLightOn = false;
	bool bDoorOpen = false;
	bool bDoorLocked = false;
	bool bIsLight = false;
	bool bIsDoor = false;
	/** A request failed (locked, refused): do not ask again before this time (P03). */
	float FailedUntil = -BIG_NUMBER;
	/** This Enemy changed it itself: the change is no clue about the player. */
	float SelfChangedUntil = -BIG_NUMBER;
};

/** Danger the Enemy saw or felt in one node (Step 5-6). */
struct FEnemyNodeHazard
{
	float Hazard01 = 0.f;
	float ObservedTime = -BIG_NUMBER;
};

namespace EnemyEnvironment
{
	/** Policy tag: designers put this on progression or safety objects (8.2). */
	inline const FName BlockedTag = TEXT("AI.Interaction.Blocked");
}
