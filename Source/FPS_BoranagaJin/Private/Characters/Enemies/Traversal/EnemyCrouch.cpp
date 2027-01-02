// Crouching of an Enemy (Docs/EnemyTraversal_Design.md 5.4). The engine makes the capsule lower, this decides when.

#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"

#include "AIController.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalSettings.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	constexpr float CheckInterval = 0.05f;
	/** Stays down this long after the last low place. */
	constexpr float StandUpDelay = 0.3f;
	/** Looks this far ahead, and as far as it gets while it goes down. */
	constexpr float LookAhead = 80.f;
	constexpr float LookAheadTime = 0.3f;
	constexpr float SampleDistance = 30.f;
	/** Narrower than the NavMesh keeps away from walls (35 cm): a wall beside the way is no low ceiling. */
	constexpr float ProbeRadius = 30.f;
	/** The body steps over what is lower. */
	constexpr float ProbeBottom = 45.f;
	/** On stairs the body stands higher than the floor under its middle. */
	constexpr float HeadRoom = 10.f;
}

void UEnemyTraversalComponent::UpdateCrouch(bool bSneaks)
{
	UEnemyMovementComponent* Movement = GetMovement();
	const UWorld* World = GetWorld();
	if (!Movement || !World) { return; }
	// Came off a wall where there was no room for the whole body yet.
	if (!IsHanging() && !RestoreBody()) { return; }
	const FEnemyTraversalSettings& Settings = GetSettings();
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const float StandingHeight = Enemy->GetDefaultHalfHeight() * 2.f * Capsule->GetShapeScale();
	if (!Settings.bEnableCrouch || Enemy->IsDead() || IsHanging() || !Movement->IsMovingOnGround() || StandingHeight < Settings.CrouchHeight + 10.f)
	{
		bLowCeiling = false;
		if (Enemy->bIsCrouched || Movement->bWantsToCrouch) { Enemy->UnCrouch(); }
		return;
	}

	const float Now = World->GetTimeSeconds();
	if (Now - LastCeilingCheckAt >= CheckInterval)
	{
		LastCeilingCheckAt = Now;
		if (IsCeilingLowAhead()) { LowCeilingSeenAt = Now; }
	}
	bLowCeiling = Now - LowCeilingSeenAt < StandUpDelay;
	if (bLowCeiling || bSneaks)
	{
		Movement->SetCrouchedHalfHeight(Settings.CrouchHeight * 0.5f / Capsule->GetShapeScale());
		Enemy->Crouch();
	}
	else if (Enemy->bIsCrouched || Movement->bWantsToCrouch) { Enemy->UnCrouch(); } // The engine waits until there is room.
}

bool UEnemyTraversalComponent::StandUp()
{
	if (!RestoreBody()) { return false; }
	if (!Enemy->bIsCrouched) { return true; }
	Enemy->UnCrouch();
	GetMovement()->UnCrouch(false);
	return !Enemy->bIsCrouched;
}

bool UEnemyTraversalComponent::IsCeilingLowAhead() const
{
	const FVector Feet = Enemy->GetNavAgentLocation();
	if (IsCeilingLowAt(Feet)) { return true; }

	// The next bit of the path. Without one it may be pushed or pulled.
	TArray<FVector, TInlineAllocator<8>> Way;
	Way.Add(Feet);
	const float Reach = LookAhead + Enemy->GetVelocity().Size2D() * LookAheadTime;
	const AAIController* Controller = Cast<AAIController>(Enemy->GetController());
	const UPathFollowingComponent* Follower = Controller ? Controller->GetPathFollowingComponent() : nullptr;
	const FNavPathSharedPtr Path = Follower && Follower->GetStatus() == EPathFollowingStatus::Moving ? Follower->GetPath() : nullptr;
	if (Path.IsValid())
	{
		const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
		for (int32 Index = Follower->GetNextPathIndex(); Points.IsValidIndex(Index) && Way.Num() < 8; ++Index)
		{
			Way.Add(Points[Index].Location);
			// Behind it is a ladder, a jump or a door.
			if (Points[Index].CustomNavLinkId.IsValid()) { break; }
		}
	}
	else if (const FVector Direction = Enemy->GetVelocity().GetSafeNormal2D(); !Direction.IsZero()) { Way.Add(Feet + Direction * Reach); }

	float Left = Reach;
	for (int32 Index = 1; Index < Way.Num() && Left > 0.f; ++Index)
	{
		const float Length = FVector::Dist2D(Way[Index - 1], Way[Index]);
		const float Used = FMath::Min(Length, Left);
		const int32 Samples = FMath::CeilToInt(Used / SampleDistance);
		for (int32 Sample = 1; Sample <= Samples; ++Sample)
		{
			if (IsCeilingLowAt(FMath::Lerp(Way[Index - 1], Way[Index], Used * Sample / Samples / Length))) { return true; }
		}
		Left -= Length;
	}
	return false;
}

bool UEnemyTraversalComponent::IsCeilingLowAt(const FVector& Place) const
{
	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyCrouch), false, Enemy);
	FCollisionResponseParams Responses;
	GetMovement()->InitCollisionParams(Params, Responses);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);

	FHitResult Floor;
	const bool bFloor = GetWorld()->LineTraceSingleByChannel(Floor, Place + FVector::UpVector * 60.0, Place - FVector::UpVector * 60.0, Channel, Params, Responses) && !Floor.bStartPenetrating;
	const FVector Feet = bFloor ? Floor.ImpactPoint : Place;
	const auto Fits = [&](float Height)
	{
		const float Half = FMath::Max((Height - ProbeBottom) * 0.5f, ProbeRadius);
		return !GetWorld()->OverlapBlockingTestByChannel(Feet + FVector::UpVector * (Height - Half), FQuat::Identity, Channel, FCollisionShape::MakeCapsule(ProbeRadius, Half), Params, Responses);
	};
	return !Fits(Enemy->GetDefaultHalfHeight() * 2.f * Capsule->GetShapeScale() + HeadRoom) && Fits(GetSettings().CrouchHeight);
}
