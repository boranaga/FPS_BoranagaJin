// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InventoryName.generated.h"

UENUM(BlueprintType)
enum class EInventoryName : uint8
{
	Item UMETA(DisplayName = "Itme"),
	//Weapon UMETA(DisplayName = "Weapon"),
	PrimaryWeapon UMETA(DisplayName = "Primary Weapon"),
	SecondaryWeapon UMETA(DisplayName = "Secondary Weapon"),
	ThrowableWeapon UMETA(DisplayName = "ThrowableWeapon"),
	Headgear UMETA(DisplayName = "Headgear"),
	MeleeWeapon UMETA(DisplayName = "Melee Weapon")
};
ENUM_RANGE_BY_FIRST_AND_LAST(EInventoryName, EInventoryName::Item, EInventoryName::MeleeWeapon);