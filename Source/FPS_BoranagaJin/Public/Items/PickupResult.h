#pragma once

#include "CoreMinimal.h"
#include "PickupResult.generated.h"

/** Outcome of storing a world pickup. Only Stored consumes the pickup actor. */
UENUM(BlueprintType)
enum class EPickupResult : uint8
{
	Stored,
	/** Ammo was taken from a dropped gun of an owned type. The gun stays in the world. */
	AmmoRecovered,
	Failed,
	WeaponBusy,
	InventoryFull,
	WeaponSlotsFull,
	ThrowableSlotsFull,
	AmmoFull,
	NoMatchingWeapon,
	AlreadyOwnedWeapon,
	MeleeSlotFull
};
