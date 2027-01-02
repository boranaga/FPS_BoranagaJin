#include "Objects/Fire/BlastLibrary.h"

#include "Characters/DamageParams.h"
#include "Components/ShapeComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interface/DamageInterface.h"
#include "Objects/DestructibleWindow.h"

void Blast::FindActors(const UWorld* World, const FVector& Center, float Radius, const TArray<const AActor*>& Ignored, TArray<AActor*>& OutActors)
{
	if (!World || Radius <= KINDA_SMALL_NUMBER) { return; }
	FCollisionObjectQueryParams Objects(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Player
	FCollisionQueryParams Query(SCENE_QUERY_STAT(BlastActors), false);
	Query.AddIgnoredActors(Ignored);
	TArray<FOverlapResult> Hits;
	World->OverlapMultiByObjectType(Hits, Center, FQuat::Identity, Objects, FCollisionShape::MakeSphere(Radius), Query);
	for (const FOverlapResult& Hit : Hits)
	{
		if (AActor* Actor = Hit.GetActor()) { OutActors.AddUnique(Actor); }
	}
}

FVector Blast::GetTargetPoint(const AActor* Target)
{
	if (Target->IsA<APawn>()) { return Target->GetActorLocation(); }
	const FBox Bounds = Target->GetComponentsBoundingBox(false);
	return Bounds.IsValid ? Bounds.GetCenter() : Target->GetActorLocation();
}

bool Blast::HasLineOfSight(const UWorld* World, const FVector& From, const AActor* Target, const TArray<const AActor*>& Ignored, bool bPawnsBlock)
{
	if (!IsValid(Target) || !World) { return false; }
	FVector Eyes;
	FRotator View;
	Target->GetActorEyesViewPoint(Eyes, View);

	// The middle or the eyes: a low cover does not protect a target that stands behind it.
	for (const FVector& Point : { GetTargetPoint(Target), Eyes })
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BlastLineOfSight), false);
		Params.AddIgnoredActors(Ignored);
		for (int32 Step = 0; Step < 8; ++Step)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, From, Point, ECC_Visibility, Params) || Hit.GetActor() == Target) { return true; }
			if (!bPawnsBlock && Hit.GetActor() && Hit.GetActor()->IsA<APawn>()) { Params.AddIgnoredActor(Hit.GetActor()); continue; }
			// Interaction boxes block this channel too, but nobody can hide behind one.
			if (!Hit.GetComponent() || !Hit.GetComponent()->IsA<UShapeComponent>()) { break; }
			Params.AddIgnoredComponent(Hit.GetComponent());
		}
	}
	return false;
}

int32 Blast::ApplyDamage(UWorld* World, const FBlastParams& Params)
{
	if (!World || Params.Radius <= KINDA_SMALL_NUMBER) { return 0; }
	TArray<AActor*> Found;
	FindActors(World, Params.Center, Params.Radius, Params.Ignored, Found);
	if (Params.bDamagesWindows)
	{
		// Windows are WorldStatic. The class filter keeps walls and floors out.
		TArray<FOverlapResult> Hits;
		World->OverlapMultiByObjectType(Hits, Params.Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Params.Radius));
		for (const FOverlapResult& Hit : Hits)
		{
			if (Hit.GetActor() && Hit.GetActor()->IsA<ADestructibleWindow>()) { Found.AddUnique(Hit.GetActor()); }
		}
	}

	TArray<const AActor*> NotBlocking = Params.Ignored;
	NotBlocking.Append(Params.NotBlocking);
	TArray<TWeakObjectPtr<AActor>> Targets;
	Targets.Append(Found);
	int32 Count = 0;
	for (const TWeakObjectPtr<AActor>& Entry : Targets)
	{
		// Damage can destroy other actors of the list.
		AActor* Target = Entry.Get();
		IDamageableInterface* Damageable = Cast<IDamageableInterface>(Target);
		if (!IsValid(Target) || (Params.bRequiresLineOfSight && !HasLineOfSight(World, Params.Center, Target, NotBlocking))) { continue; }

		const FVector Point = GetTargetPoint(Target);
		const float Near = 1.f - FMath::Clamp(static_cast<float>(FVector::Distance(Params.Center, Point)) / Params.Radius, 0.f, 1.f);
		const float Amount = FMath::Lerp(Params.MinDamage, Params.MaxDamage, FMath::Pow(Near, FMath::Max(Params.FalloffExponent, 0.01f))) *
			(Target == Params.ScaledActor ? FMath::Clamp(Params.ScaledActorDamage, 0.f, 1.f) : 1.f);
		if (Amount <= 0.f) { continue; }
		++Count;
		if (!Damageable) { continue; }

		FDamageParams Damage;
		Damage.DamageAmount = Amount;
		Damage.DamageType = EGameDamageType::Explosion;
		Damage.bCanForceDamage = true;
		Damage.ImpulseDirection = (Point - Params.Center).GetSafeNormal();
		Damage.ImpactPoint = Point;
		Damage.DamageCauser = Params.DamageCauser;
		Damageable->ReceiveDamage(Damage);
	}
	return Count;
}
