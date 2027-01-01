#pragma once

#include "CoreMinimal.h"
#include "EnemyCabinetSettings.generated.h"

/** Why an Enemy suspects that the player hides in a cabinet. The first two leave no doubt, the others are a matter of chance. */
enum class EEnemyCabinetClue : uint8
{
	Noise,
	SeenEntering,
	DoorSound,
	Blood,
	LostSight,
	Search
};

/** Part of FEnemyStateMachineSettings (DT_EnemyStateMachine). Docs/EnemyAI_Design.md 12.40. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyCabinetSettings
{
	GENERATED_BODY()

	/** Off: never looks into cabinets, like before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet")
	bool bEnable = true;

	/** Chance to open the cabinet whose door it heard. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float DoorSoundChance = 0.8f;
	/** Chance when a trail of blood ends in front of the cabinet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BloodChance = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "1000.0", Units = "cm"))
	float BloodRadius = 250.f;
	/** Chance when the player it chased disappeared near the cabinet. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LostSightChance = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "2000.0", Units = "cm"))
	float LostSightRadius = 450.f;
	/** Chance for each cabinet near a place it searches. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SearchChance = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "3000.0", Units = "cm"))
	float SearchRadius = 700.f;
	/** A shot out of a cabinet gives it away up to this distance. Farther away only the direction is heard. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "10000.0", Units = "cm"))
	float GunshotDistance = 1500.f;
	/** An empty cabinet is left alone this long, unless there is a newer clue. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "600.0", Units = "s"))
	float RecheckTime = 60.f;
	/** After it decided by chance not to look, it does not think about the cabinet again for this long. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Suspicion", meta = (ClampMin = "0.0", ClampMax = "600.0", Units = "s"))
	float SkipTime = 20.f;

	/** The last metres go at this speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Opening", meta = (ClampMin = "30.0", ClampMax = "600.0", Units = "cm/s"))
	float ApproachSpeed = 130.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Opening", meta = (ClampMin = "0.0", ClampMax = "2000.0", Units = "cm"))
	float SlowDistance = 400.f;
	/** Stands still in front of the door before it opens it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Opening", meta = (ClampMin = "0.0", ClampMax = "10.0", Units = "s"))
	float ListenTime = 1.f;

	/** Chance to pull the player out. Otherwise it attacks through the open door. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Player Found", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float PullChance = 0.7f;
	/** Its hands reach the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Player Found", meta = (ClampMin = "0.05", ClampMax = "2.0", Units = "s"))
	float GrabTime = 0.3f;
	/** Walks backward with the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Player Found", meta = (ClampMin = "50.0", ClampMax = "600.0", Units = "cm/s"))
	float PullSpeed = 260.f;
	/** Time for the player between being let go and the next attack. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Player Found", meta = (ClampMin = "0.0", ClampMax = "5.0", Units = "s"))
	float PullAttackDelay = 0.6f;

	/** Replaces values outside the editor ranges (or NaN) with the defaults. */
	void Validate();
};
