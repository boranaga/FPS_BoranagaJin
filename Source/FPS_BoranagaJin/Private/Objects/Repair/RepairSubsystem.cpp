#include "Objects/Repair/RepairSubsystem.h"

#include "Engine/World.h"
#include "Objects/DestructibleObject.h"

ADestructibleObject* URepairSubsystem::FindTarget(const FVector& ViewLocation, const FVector& ViewDirection, const AActor* Viewer) const
{
	// Half angle around the middle of the view, in degrees, for a place that is not under the aim.
	constexpr double MaxRepairAngle = 12.0;
	// The place to repair may lie a little inside the wall that the object hangs on.
	constexpr double MaxSunk = 35.0;

	ADestructibleObject* Best = nullptr;
	double BestScore = MAX_dbl;
	for (const TWeakObjectPtr<ADestructibleObject>& Entry : Objects)
	{
		ADestructibleObject* Object = Entry.Get();
		if (!IsValid(Object) || !Object->IsNearForRepair(ViewLocation) || Object->GetRepairState() == EDestructibleRepairState::None) { continue; }

		const FVector Point = Object->GetRepairPoint(ViewLocation);
		const FVector ToPoint = Point - ViewLocation;
		const double Distance = ToPoint.Size();
		if (Distance > Object->GetRepairSettings().Reach || Distance < UE_KINDA_SMALL_NUMBER) { continue; }
		const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(ToPoint / Distance, ViewDirection), -1.0, 1.0)));
		const bool bUnderAim = Object->IsRepairBodyHit(ViewLocation, ViewLocation + ViewDirection * Object->GetRepairSettings().Reach);
		if (!bUnderAim && Angle > MaxRepairAngle) { continue; }
		// Something under the aim wins. Among those the middle of the view decides.
		const double Score = Angle + (bUnderAim ? 0.0 : 180.0) + Distance * 0.01;
		if (Score >= BestScore) { continue; }

		FCollisionQueryParams Params(SCENE_QUERY_STAT(RepairSight), false, Viewer);
		TArray<AActor*> Attached;
		Object->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		Params.AddIgnoredActor(Object);
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, Point, ECC_Visibility, Params) && Distance - Hit.Distance > MaxSunk) { continue; }
		Best = Object;
		BestScore = Score;
	}
	return Best;
}
