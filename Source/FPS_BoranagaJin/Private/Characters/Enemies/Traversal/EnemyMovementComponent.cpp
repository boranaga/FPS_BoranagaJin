#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

void UEnemyMovementComponent::OnRegister()
{
	Super::OnRegister();
	Traversal = GetOwner() ? GetOwner()->FindComponentByClass<UEnemyTraversalComponent>() : nullptr;
	NavAgentProps.bCanCrouch = true;
	// A crouched player stops at an edge. The path of an Enemy goes on.
	bCanWalkOffLedgesWhenCrouching = true;
}

float UEnemyMovementComponent::GetMaxSpeed() const
{
	if (!IsCrouching() || !IsMovingOnGround()) { return Super::GetMaxSpeed(); }
	const AEnemyBase* Enemy = Cast<AEnemyBase>(CharacterOwner);
	const bool bSlow = Traversal && Traversal->IsUnderLowCeiling() && Enemy && Enemy->GetStateMachineComponent();
	return MaxWalkSpeed * (bSlow ? Enemy->GetStateMachineComponent()->GetTraversalSettings().CrouchSpeedScale : 1.f);
}

bool UEnemyMovementComponent::IsTraversing() const
{
	return MovementMode == MOVE_Custom && CustomMovementMode == static_cast<uint8>(EEnemyCustomMovement::Traversal);
}

void UEnemyMovementComponent::StartTraversalMode()
{
	StopMovementImmediately();
	ClearAccumulatedForces();
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EEnemyCustomMovement::Traversal));
}

void UEnemyMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (!IsTraversing())
	{
		Super::PhysCustom(DeltaTime, Iterations);
		return;
	}
	if (DeltaTime < MIN_TICK_TIME) { return; }
	if (Traversal && Traversal->IsMoving()) { Traversal->MoveBody(DeltaTime); }
	else { SetMovementMode(MOVE_Falling); }
}

void UEnemyMovementComponent::PhysicsRotation(float DeltaTime)
{
	// The plan turns the body.
	if (!IsTraversing()) { Super::PhysicsRotation(DeltaTime); }
}

void UEnemyMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
	if (Traversal && PreviousMovementMode == MOVE_Custom && !IsTraversing()) { Traversal->NotifyMovementTakenOver(); }
}

bool UEnemyMovementComponent::MoveBodyTo(const FVector& Target, float Yaw, float DeltaTime)
{
	const FVector Before = UpdatedComponent->GetComponentLocation();
	FHitResult Hit;
	SafeMoveUpdatedComponent(Target - Before, FRotator(0.f, Yaw, 0.f).Quaternion(), true, Hit);
	const FVector After = UpdatedComponent->GetComponentLocation();
	Velocity = (After - Before) / DeltaTime;
	return After.Equals(Target, 0.5);
}

bool UEnemyMovementComponent::IsWayClear(const FVector& Start, const FVector& End, const AActor* Ignored, bool bIgnorePawns, float HalfHeight, float Margin) const
{
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	// Mostly slightly smaller: touching a wall beside the way is not a block.
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius() + Margin, (HalfHeight > 0.f ? HalfHeight : Capsule->GetScaledCapsuleHalfHeight()) + Margin);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyTraversalWay), false, CharacterOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	if (Ignored) { Params.AddIgnoredActor(Ignored); }
	for (int32 Try = 0; Try < 8; ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Params, Responses)) { return true; }
		// People move away again. Only what stays counts for a plan.
		if (!bIgnorePawns || !Cast<APawn>(Hit.GetActor())) { return false; }
		Params.AddIgnoredActor(Hit.GetActor());
	}
	return false;
}

float UEnemyMovementComponent::GetFreeDistance(const FVector& Start, const FVector& End) const
{
	// The way that is clear for certain, to within a centimetre. A body that already touches something gets nowhere.
	const float Whole = FVector::Dist(Start, End);
	if (IsWayClear(Start, End, nullptr, true)) { return Whole; }
	float Free = 0.f, Blocked = Whole;
	while (Blocked - Free > 1.f)
	{
		const float Middle = (Free + Blocked) * 0.5f;
		(IsWayClear(Start, FMath::Lerp(Start, End, Middle / Whole), nullptr, true) ? Free : Blocked) = Middle;
	}
	return Free;
}

bool UEnemyMovementComponent::FindFloorAt(const FVector& Feet, float Range, const AActor* Ignored, FVector& OutFeet) const
{
	const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
	const float Radius = Capsule->GetScaledCapsuleRadius() - 1.f;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyTraversalFloor), false, CharacterOwner);
	FCollisionResponseParams Responses;
	InitCollisionParams(Params, Responses);
	if (Ignored) { Params.AddIgnoredActor(Ignored); }
	for (int32 Try = 0; Try < 8; ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Feet + FVector::UpVector * (Radius + Range), Feet + FVector::UpVector * (Radius - Range), FQuat::Identity,
			Capsule->GetCollisionObjectType(), FCollisionShape::MakeSphere(Radius), Params, Responses)) { return false; }
		if (Cast<APawn>(Hit.GetActor()))
		{
			Params.AddIgnoredActor(Hit.GetActor());
			continue;
		}
		if (Hit.bStartPenetrating || !IsWalkable(Hit)) { return false; }
		OutFeet = Hit.Location - FVector::UpVector * Radius;
		return true;
	}
	return false;
}
