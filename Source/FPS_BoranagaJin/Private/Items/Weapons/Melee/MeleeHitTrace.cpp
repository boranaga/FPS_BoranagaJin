#include "Items/Weapons/Melee/MeleeHitTrace.h"

#include "Characters/Enemies/EnemyBase.h"
#include "CollisionQueryParams.h"
#include "Components/ShapeComponent.h"
#include "Engine/World.h"
#include "Interface/DamageInterface.h"
#include "Items/Item.h"
#include "Items/ItemPickUp.h"

void FMeleeHitTrace::Sweep(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, TArray<FHitResult>& OutHits)
{
	OutHits.Reset();
	const UWorld* World = Attacker.GetWorld();
	if (!World || Direction.IsNearlyZero()) { return; }
	const FVector End = Start + Direction.GetSafeNormal() * FMath::Max(Reach - Radius, 1.f);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(MeleeSwing), false, &Attacker);
	Params.bReturnPhysicalMaterial = true;
	TArray<AActor*> Held;
	Attacker.GetAttachedActors(Held, true, true);
	Params.AddIgnoredActors(Held);
	// Like the bullets of the player: a body lets the sweep through, so that several Enemies and the wall behind them are found.
	FCollisionResponseParams Responses(ECR_Block);
	Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Overlap);
	Responses.CollisionResponse.SetResponse(ECC_GameTraceChannel6, ECR_Overlap); // Enemy

	// Items on the floor or on a shelf do not stop the weapon.
	for (int32 Try = 0; Try < 8; ++Try)
	{
		World->SweepMultiByChannel(OutHits, Start, End, FQuat::Identity, ECC_GameTraceChannel3, FCollisionShape::MakeSphere(Radius), Params, Responses);
		bool bAgain = false;
		for (const FHitResult& Hit : OutHits)
		{
			const AActor* Actor = Hit.GetActor();
			if (!Hit.bBlockingHit || !Actor || !(Actor->IsA<AItemPickUp>() || Actor->IsA<AItem>())) { continue; }
			Params.AddIgnoredActor(Actor);
			bAgain = true;
		}
		if (!bAgain) { break; }
	}
	OutHits.RemoveAll([](const FHitResult& Hit)
	{
		// Trigger volumes.
		return !Hit.GetActor() || (!Hit.bBlockingHit && !Hit.GetActor()->IsA<AEnemyBase>() && Hit.GetComponent() && Hit.GetComponent()->IsA<UShapeComponent>());
	});
}

void FMeleeHitTrace::FindEnemies(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, TArray<FHitResult>& OutHits)
{
	TArray<FHitResult> Hits;
	Sweep(Attacker, Start, Direction, Reach, Hits);
	OutHits.Reset();
	for (const FHitResult& Hit : Hits)
	{
		const AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor());
		if (!Enemy)
		{
			if (Hit.bBlockingHit) { return; }
			continue;
		}
		if (Enemy->IsDead() || OutHits.ContainsByPredicate([Enemy](const FHitResult& Other) { return Other.GetActor() == Enemy; })) { continue; }
		OutHits.Add(Hit);
	}
}

bool FMeleeHitTrace::FindObject(const AActor& Attacker, const FVector& Start, const FVector& Direction, float Reach, FHitResult& OutHit)
{
	TArray<FHitResult> Hits;
	Sweep(Attacker, Start, Direction, Reach, Hits);
	for (const FHitResult& Hit : Hits)
	{
		if (const AEnemyBase* Enemy = Cast<AEnemyBase>(Hit.GetActor()))
		{
			if (!Enemy->IsDead()) { return false; }
			continue;
		}
		if (!Hit.bBlockingHit && !IsBreakable(Hit.GetActor())) { continue; }
		OutHit = Hit;
		return true;
	}
	return false;
}

bool FMeleeHitTrace::IsBreakable(const AActor* Actor)
{
	const IDamageableInterface* Object = Cast<IDamageableInterface>(Actor);
	return Object && !Actor->IsA<APawn>() && !Object->IsDead();
}
