#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemyStateType.generated.h"

UENUM(BlueprintType)
enum class EEnemyStateType : uint8
{
	Idle	UMETA(DisplayName = "Idle"),
	Patrol	UMETA(DisplayName = "Patrol"),
	Chase	UMETA(DisplayName = "Chase"),
	Attack	UMETA(DisplayName = "Attack"),
	Investigate UMETA(DisplayName = "Investigate"),
	TrackBlood UMETA(DisplayName = "TrackBlood"),
	Flee UMETA(DisplayName = "Flee"),
	Hide UMETA(DisplayName = "Hide"),
	Recover UMETA(DisplayName = "Recover"),
	Dead	UMETA(DisplayName = "Dead"),
	EvadeImpact UMETA(DisplayName = "EvadeImpact"),
	BreachDoor UMETA(DisplayName = "BreachDoor"),
	// Strategy-layer states (EnemyAI_Design.md 2.5.5). Append only; never reorder.
	Search UMETA(DisplayName = "Search"),
	Observe UMETA(DisplayName = "Observe"),
	Stalk UMETA(DisplayName = "Stalk"),
	Relocate UMETA(DisplayName = "Relocate"),
	AmbushWait UMETA(DisplayName = "AmbushWait"),
	Deceive UMETA(DisplayName = "Deceive"),
	InteractEnvironment UMETA(DisplayName = "InteractEnvironment"),
	// Looks into a cabinet (EnemyAI_Design.md 12.40). Also without the strategy layer.
	CabinetSearch UMETA(DisplayName = "CabinetSearch")
};

UCLASS()
class FPS_BORANAGAJIN_API AEnemyStateType : public AActor
{
	GENERATED_BODY()
public:
	AEnemyStateType();
};
