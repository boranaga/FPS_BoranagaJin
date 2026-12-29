#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ThrowableWeaponName.generated.h"

UENUM(BlueprintType)
enum class EThrowableWeaponName : uint8
{

	ThrowableWeaponName_Base UMETA(DisplayName = "Base"),
	ThrowableWeaponName_Grenade UMETA(DisplayName = "Grenade"),
	ThrowableWeaponName_SmokeGrenade UMETA(DisplayName = "SmokeGrenade"),
	ThrowableWeaponName_Flashbang UMETA(DisplayName = "Flashbang"),
	ThrowableWeaponName_Molotov UMETA(DisplayName = "Molotov"),
	ThrowableWeaponName_Flare UMETA(DisplayName = "Flare"),
	ThrowableWeaponName_ChemLight UMETA(DisplayName = "ChemLight")

};
ENUM_RANGE_BY_FIRST_AND_LAST(EThrowableWeaponName, EThrowableWeaponName::ThrowableWeaponName_Base, EThrowableWeaponName::ThrowableWeaponName_ChemLight);

UCLASS()
class FPS_BORANAGAJIN_API AThrowableWeaponName : public AActor
{
	GENERATED_BODY()
public:
	AThrowableWeaponName();
};