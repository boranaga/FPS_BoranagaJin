#pragma once

#include "CoreMinimal.h"
#include "EnemyAttackSettings.generated.h"

/** How the arms strike. UEnemyAnimInstance computes the pose, there are no clips. Docs/EnemyAI_Design.md 12.42. */
enum class EEnemyAttackMotion : uint8
{
	/** From high on one side down to the other one. */
	RakeRight,
	RakeLeft,
	/** Both hands from above. */
	Smash,
	/** The right hand straight ahead. */
	Stab,
	/** Both hands from the sides. */
	Pincer,
	Count
};

/** Part of FEnemyStateMachineSettings (DT_EnemyStateMachine). */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyAttackSettings
{
	GENERATED_BODY()

	/** Off: damage at once and no motion, like before. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion")
	bool bEnable = true;
	/** From the start of the attack to the blow, when the damage is done. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "0.0", ClampMax = "3.0", Units = "s"))
	float WindupTime = 0.5f;
	/** The blow swings on. The Enemy stands still meanwhile. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "0.0", ClampMax = "2.0", Units = "s"))
	float FollowTime = 0.2f;
	/** The arms go back. The Enemy may already walk. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "0.01", ClampMax = "2.0", Units = "s"))
	float ReturnTime = 0.35f;
	/** It turns after the player during this part of the windup. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TrackingPortion = 0.7f;
	/** The blow still hits this much farther away than AttackRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "0.0", ClampMax = "300.0", Units = "cm"))
	float HitTolerance = 40.f;
	/** The blow misses a player farther to the side than this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion", meta = (ClampMin = "5.0", ClampMax = "180.0", Units = "deg"))
	float HitAngle = 35.f;

	/** May step forward with the blow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion|Lunge")
	bool bEnableLunge = true;
	/** It expects the player this far away at the time of the blow: never steps up to the first distance, always from the second. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion|Lunge", meta = (ClampMin = "0.0", ClampMax = "1000.0", Units = "cm"))
	float LungeNearDistance = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion|Lunge", meta = (ClampMin = "0.0", ClampMax = "1000.0", Units = "cm"))
	float LungeFarDistance = 190.f;
	/** Longest step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion|Lunge", meta = (ClampMin = "0.0", ClampMax = "400.0", Units = "cm"))
	float LungeDistance = 130.f;
	/** Stops this far in front of the player. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Attack Motion|Lunge", meta = (ClampMin = "50.0", ClampMax = "300.0", Units = "cm"))
	float LungeStopDistance = 110.f;

	/** Replaces values outside the editor ranges (or NaN) with the defaults. */
	void Validate();
};

/** The blow that is being struck. Read by UEnemyAnimInstance. */
struct FEnemyAttackAction
{
	TWeakObjectPtr<AActor> Target;
	EEnemyAttackMotion Motion = EEnemyAttackMotion::RakeRight;
	/** Until the arms are back or the blow is cancelled. */
	bool bActive = false;
	bool bDoor = false;
	bool bLunge = false;
	bool bStruck = false;
	bool bHit = false;
	float Age = 0.f;
	/** Times of this blow (seconds). */
	float Windup = 0.f;
	float Follow = 0.f;
	float Return = 0.f;
	/** Door: how far it may be away. */
	float Reach = 0.f;
	/** Where the hands go (world space). */
	FVector AimPoint = FVector::ZeroVector;
	/** Length of the step, known when it begins. Negative: not yet. */
	float LungeLength = -1.f;
	FVector LungeDirection = FVector::ForwardVector;

	/** The step begins at this part of the windup and ends with the blow. */
	static constexpr float LungeStart = 0.35f;
	/** 0..1 during the step. */
	float GetLungeAlpha() const { return bLunge && Windup > 0.f ? FMath::Clamp((Age / Windup - LungeStart) / (1.f - LungeStart), 0.f, 1.f) : 0.f; }
};
