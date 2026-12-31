#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnemyMovementComponent.generated.h"

class UEnemyTraversalComponent;

/** Custom modes of MOVE_Custom. */
enum class EEnemyCustomMovement : uint8 { None, Traversal };

/**
 * The movement of a character, plus MOVE_Custom while UEnemyTraversalComponent leads the body along a plan. Everything else is
 * the engine's code, unchanged (Docs/EnemyTraversal_Design.md 4.3).
 */
UCLASS()
class FPS_BORANAGAJIN_API UEnemyMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual void OnRegister() override;
	/** Crouched: the speed of the state, less under a low ceiling. */
	virtual float GetMaxSpeed() const override;

	bool IsTraversing() const;
	void StartTraversalMode();

	/** Moves the body with collision. True: it got there. */
	bool MoveBodyTo(const FVector& Target, float Yaw, float DeltaTime);

	/** Room for the body between two places? Without the Enemy itself and Ignored. HalfHeight: of another body than the present one. Margin: how much bigger. */
	bool IsWayClear(const FVector& Start, const FVector& End, const AActor* Ignored, bool bIgnorePawns, float HalfHeight = 0.f, float Margin = -1.f) const;
	/** How far the body gets from Start towards End, without people. */
	float GetFreeDistance(const FVector& Start, const FVector& End) const;
	/** The floor under Feet, up to Range above or below. */
	bool FindFloorAt(const FVector& Feet, float Range, const AActor* Ignored, FVector& OutFeet) const;

protected:
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;
	virtual void PhysicsRotation(float DeltaTime) override;
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UEnemyTraversalComponent> Traversal;
};
