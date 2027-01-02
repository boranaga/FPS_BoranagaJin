#pragma once

#include "CoreMinimal.h"
#include "RepairTypes.generated.h"

/** What there is to repair on a destructible object. */
UENUM(BlueprintType)
enum class EDestructibleRepairState : uint8
{
	None,
	/** Hurt, but still working or at least still standing. */
	Damaged,
	Destroyed
};

/** Cost and rules of a repair. Used only while bRepairable of the object is on. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FRepairSettings
{
	GENERATED_BODY()

	FRepairSettings() = default;
	FRepairSettings(float InDamagedTime, int32 InDamagedKits, float InDestroyedTime, int32 InDestroyedKits)
		: DamagedRepairTime(InDamagedTime), DamagedKitCount(InDamagedKits)
		, DestroyedRepairTime(InDestroyedTime), DestroyedKitCount(InDestroyedKits)
	{
	}

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair")
	bool bCanRepairDamaged = true;

	/** Has no effect on an object that removes itself after it broke (bDestroyActorAfterBreak). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair")
	bool bCanRepairDestroyed = true;

	/** Health ratio from which on the object counts as damaged. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bCanRepairDamaged"))
	float DamagedThreshold = 0.75f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0.1", Units = "s", EditCondition = "bCanRepairDamaged"))
	float DamagedRepairTime = 3.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0", EditCondition = "bCanRepairDamaged"))
	int32 DamagedKitCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0.1", Units = "s", EditCondition = "bCanRepairDestroyed"))
	float DestroyedRepairTime = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0", EditCondition = "bCanRepairDestroyed"))
	int32 DestroyedKitCount = 2;

	/** ItemID of the item that a repair uses up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair")
	FName RequiredItemID = TEXT("RepairKit");

	/** How far the player's eyes may be away from the place to repair. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "50.0", Units = "cm"))
	float Reach = 250.f;

	/** Moves the place to repair, in the space of the actor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair")
	FVector RepairPointOffset = FVector::ZeroVector;

	/** How far enemies hear the work. 0: silent. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Repair", meta = (ClampMin = "0.0", Units = "cm"))
	float NoiseRange = 1200.f;

	float GetTime(EDestructibleRepairState State) const
	{
		return FMath::Max(0.1f, State == EDestructibleRepairState::Destroyed ? DestroyedRepairTime : DamagedRepairTime);
	}
	int32 GetKitCount(EDestructibleRepairState State) const
	{
		return FMath::Max(0, State == EDestructibleRepairState::Destroyed ? DestroyedKitCount : DamagedKitCount);
	}
};
