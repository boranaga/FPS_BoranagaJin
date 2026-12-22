#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemySearchZone.generated.h"

class UBoxComponent;

/**
 * A corridor or hall that has no ARoom but should still be a node of the Enemy
 * room graph (EnemyAI_Design.md 2-2). It connects to rooms and zones it touches,
 * plus any listed in ManualNeighbors.
 */
UCLASS()
class FPS_BORANAGAJIN_API AEnemySearchZone : public AActor
{
	GENERATED_BODY()

public:
	AEnemySearchZone();

	FBox GetZoneBox() const;
	bool ContainsPoint(const FVector& WorldPoint) const;
	const TArray<TObjectPtr<AActor>>& GetManualNeighbors() const { return ManualNeighbors; }
	float GetAutoConnectDistance() const { return AutoConnectDistance; }
	bool ShouldAutoConnect() const { return bAutoConnectTouching; }
	UBoxComponent* GetZoneBounds() const { return ZoneBounds; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy Search Zone")
	TObjectPtr<UBoxComponent> ZoneBounds;

	/** Rooms (ARoom) or other search zones this zone always connects to. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Enemy Search Zone")
	TArray<TObjectPtr<AActor>> ManualNeighbors;

	/** Also connect to rooms and zones whose boxes touch this one. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Search Zone")
	bool bAutoConnectTouching = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Search Zone", meta = (ClampMin = "0.0", Units = "cm"))
	float AutoConnectDistance = 100.f;
};
