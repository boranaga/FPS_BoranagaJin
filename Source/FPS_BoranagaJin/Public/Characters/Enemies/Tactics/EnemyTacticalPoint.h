#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "EnemyTacticalPoint.generated.h"

class UArrowComponent;
class USceneComponent;

/** What a tactical point may be used for (bit flags). */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EEnemyTacticalPointType : uint8
{
	None = 0 UMETA(Hidden),
	Observe = 1 << 0,
	Ambush = 1 << 1,
	Search = 1 << 2,
	Hide = 1 << 3,
	Retreat = 1 << 4,
	/** An ambush from the ceiling above the point. Without a way up it waits on the floor. */
	CeilingAmbush = 1 << 5
};
ENUM_CLASS_FLAGS(EEnemyTacticalPointType);

/**
 * A designer-placed spot the strategy layer may use (EnemyAI_Design.md 2-4).
 * The arrow is the facing to hold there. One Enemy at a time may reserve it.
 */
UCLASS()
class FPS_BORANAGAJIN_API AEnemyTacticalPoint : public AActor
{
	GENERATED_BODY()

public:
	AEnemyTacticalPoint();

	bool HasType(EEnemyTacticalPointType Type) const
	{
		return (PointTypes & static_cast<int32>(Type)) != 0;
	}
	FVector GetFacingDirection() const;
	float GetMaxWaitSeconds() const { return MaxWaitSeconds; }
	bool IsAllowedForStrategies() const { return bAllowForStrategies; }

	/** Graph node this point belongs to (set when it registers). */
	FName GetNodeId() const { return NodeId; }
	void SetNodeId(FName InNodeId) { NodeId = InNodeId; }

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Tactical Point",
		meta = (Bitmask, BitmaskEnum = "/Script/FPS_BORANAGAJIN.EEnemyTacticalPointType"))
	int32 PointTypes = static_cast<int32>(EEnemyTacticalPointType::Search);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, Category = "Enemy Tactical Point")
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere, Category = "Enemy Tactical Point")
	TObjectPtr<UArrowComponent> FacingArrow;

	/** Longest an Enemy should hold this point. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Tactical Point", meta = (ClampMin = "0.0", Units = "s"))
	float MaxWaitSeconds = 20.f;

	/** Off = keep the point placed but unused. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy Tactical Point")
	bool bAllowForStrategies = true;

private:
	FName NodeId = NAME_None;
};
