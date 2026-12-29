#include "Items/Weapons/ThrowableWeapon/ChemLightSubsystem.h"

#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"

void UChemLightSubsystem::FindWithin(const FVector& Center, float Radius, TArray<AChemLightMarker*>& OutSticks) const
{
	OutSticks.Reset();
	for (const TWeakObjectPtr<AChemLightMarker>& Entry : Sticks)
	{
		AChemLightMarker* Stick = Entry.Get();
		if (Stick && FVector::DistSquared(Stick->GetActorLocation(), Center) <= FMath::Square(Radius)) { OutSticks.Add(Stick); }
	}
	OutSticks.Sort([&Center](const AChemLightMarker& A, const AChemLightMarker& B)
		{ return FVector::DistSquared(A.GetActorLocation(), Center) < FVector::DistSquared(B.GetActorLocation(), Center); });
}
