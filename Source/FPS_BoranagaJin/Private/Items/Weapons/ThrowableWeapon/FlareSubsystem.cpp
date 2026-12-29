#include "Items/Weapons/ThrowableWeapon/FlareSubsystem.h"

#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"
#include "Objects/Fire/FireSubsystem.h"

void UFlareSubsystem::AddFlare(UFlareBurnComponent* Flare)
{
	Flares.AddUnique(Flare);
	int32 Count = 0;
	UFlareBurnComponent* Oldest = nullptr;
	for (const TWeakObjectPtr<UFlareBurnComponent>& Entry : Flares)
	{
		UFlareBurnComponent* Other = Entry.Get();
		if (!Other || Other->IsFading()) { continue; }
		++Count;
		if (Other != Flare && !Other->IsHeld() && (!Oldest || Other->GetSecondsLeft() < Oldest->GetSecondsLeft())) { Oldest = Other; }
	}
	if (Count > MaxBurning && Oldest) { Oldest->FadeOut(ReplacedFadeTime); }
}

void UFlareSubsystem::RemoveFlare(UFlareBurnComponent* Flare) { Flares.Remove(Flare); }

const UFlareBurnComponent* UFlareSubsystem::FindFlareAt(const FVector& Point, float Margin) const
{
	for (const TWeakObjectPtr<UFlareBurnComponent>& Entry : Flares)
	{
		const UFlareBurnComponent* Flare = Entry.Get();
		if (Flare && Flare->ReachesFloorPoint(Point, Margin)) { return Flare; }
	}
	return nullptr;
}

bool UFlareSubsystem::IsLightAhead(const FNavigationPath& Path, int32 NextIndex, const FVector& From, float Distance, float Margin) const
{
	return HasFlares() && UFireSubsystem::DoesPathEnter(Path, NextIndex, From, Distance, 50.f, [this, Margin](const FVector& Point) { return IsLitAt(Point, Margin); });
}
