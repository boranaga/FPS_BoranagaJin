#include "Characters/Enemies/Tactics/EnemySearchZone.h"

#include "Components/BoxComponent.h"

AEnemySearchZone::AEnemySearchZone()
{
	PrimaryActorTick.bCanEverTick = false;

	ZoneBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("ZoneBounds"));
	SetRootComponent(ZoneBounds);
	ZoneBounds->InitBoxExtent(FVector(400.f, 200.f, 150.f));
	ZoneBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ZoneBounds->SetGenerateOverlapEvents(false);
	ZoneBounds->SetCanEverAffectNavigation(false);
	ZoneBounds->ShapeColor = FColor(80, 200, 255);
	ZoneBounds->SetHiddenInGame(true);
}

FBox AEnemySearchZone::GetZoneBox() const
{
	return IsValid(ZoneBounds) ? ZoneBounds->Bounds.GetBox() : FBox(GetActorLocation(), GetActorLocation());
}

bool AEnemySearchZone::ContainsPoint(const FVector& WorldPoint) const
{
	if (!IsValid(ZoneBounds)) { return false; }
	const FVector Local = ZoneBounds->GetComponentTransform().InverseTransformPosition(WorldPoint);
	const FVector Extent = ZoneBounds->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}
