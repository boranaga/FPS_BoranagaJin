

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameDamageType.h"
#include "DamageParams.generated.h"

USTRUCT(Atomic, BlueprintType)
struct FDamageParams
{
	GENERATED_USTRUCT_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float DamageAmount = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EGameDamageType DamageType = EGameDamageType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	AActor* DamageCauser = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	AController* InstigatorController = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bCanForceDamage = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName HitBoneName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector ImpulseDirection = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	float ImpulseMagnitude = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TEnumAsByte<EPhysicalSurface> SurfaceType = SurfaceType1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector ImpactPoint = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FVector HitDirection = FVector::ZeroVector;

	UPROPERTY()
	bool bIsCritical = false;

	/** A melee weapon of the player. The type alone does not tell: bullets use Melee, too. ImpulseMagnitude is the push speed (cm/s). */
	UPROPERTY()
	bool bMeleeWeapon = false;

	/** Adds up on the Enemy until it staggers. Only with bMeleeWeapon. */
	UPROPERTY()
	float MeleeStaggerPower = 0.f;

	/** The player blocked the blow. DamageAmount is what got through. */
	UPROPERTY()
	bool bBlocked = false;
};

UCLASS()
class FPS_BORANAGAJIN_API ADamageParamsStruct : public AActor
{
	GENERATED_BODY()
public:
	ADamageParamsStruct();
};