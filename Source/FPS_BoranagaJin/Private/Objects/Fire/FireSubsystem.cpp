#include "Objects/Fire/FireSubsystem.h"

#include "Characters/Enemies/EnemyCombatNoiseLibrary.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationData.h"
#include "Objects/Fire/BlastLibrary.h"
#include "Objects/Fire/FireSettings.h"
#include "Objects/FireAreaComponent.h"
#include "Objects/FireVisualLibrary.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "Sound/SoundBase.h"

void UFireSubsystem::AddFire(UFireAreaComponent* Fire) { Fires.AddUnique(Fire); }
void UFireSubsystem::RemoveFire(UFireAreaComponent* Fire) { Fires.Remove(Fire); }

UFireAreaComponent* UFireSubsystem::FindFireAt(const FVector& Point, float Margin) const
{
	for (const TWeakObjectPtr<UFireAreaComponent>& Entry : Fires)
	{
		UFireAreaComponent* Fire = Entry.Get();
		if (Fire && Fire->IsFireActive() && Fire->ReachesFloorPoint(Point, Margin)) { return Fire; }
	}
	return nullptr;
}

bool UFireSubsystem::IsFireAhead(const FNavigationPath& Path, int32 NextIndex, const FVector& From, float Distance, float Margin) const
{
	const TArray<FNavPathPoint>& Points = Path.GetPathPoints();
	FVector Start = From;
	bool bOutside = false;
	const auto Enters = [&](const FVector& Point)
	{
		const bool bInside = FindFireAt(Point, Margin) != nullptr;
		bOutside |= !bInside;
		return bInside && bOutside;
	};
	for (int32 Index = FMath::Max(0, NextIndex); Index < Points.Num() && Distance > 0.f; ++Index)
	{
		const FVector End = Points[Index].Location;
		const float Length = FVector::Dist(Start, End);
		const FVector Direction = (End - Start).GetSafeNormal();
		for (float Along = 0.f; Along <= FMath::Min(Length, Distance); Along += 25.f)
		{
			if (Enters(Start + Direction * Along)) { return true; }
		}
		if (Length <= Distance && Enters(End)) { return true; }
		Distance -= Length;
		Start = End;
	}
	return false;
}

float UFireSubsystem::GetBurnRate(const UWorld* World, const FVector& Point)
{
	const UGasSystemSubsystem* Gas = World ? World->GetSubsystem<UGasSystemSubsystem>() : nullptr;
	const ARoom* Room = Gas ? Gas->FindRoomAt(Point) : nullptr;
	if (!Room || !Room->IsOxygenSimulationEnabled()) { return 1.f; }
	const UFireSettings* Settings = GetDefault<UFireSettings>();
	const float Oxygen = Room->GetOxygenConcentration(), Lowest = Room->GetSuffocationThreshold();
	if (Oxygen < Lowest) { return 0.f; }
	return FMath::GetMappedRangeValueClamped(FVector2f(Lowest, FMath::Max(Lowest + 0.001f, Settings->NormalOxygen)), FVector2f(FMath::Max(1.f, Settings->ThinAirBurnRate), 1.f), Oxygen);
}

void UFireSubsystem::IgniteGas(UFireAreaComponent* Fire)
{
	const UFireSettings* Settings = GetDefault<UFireSettings>();
	UGasSystemSubsystem* Gas = GetWorld()->GetSubsystem<UGasSystemSubsystem>();
	if (!Settings->bEnableGasExplosion || !Gas || !IsValid(Fire)) { return; }
	const FVector Center = Fire->GetFireCenter();
	AActor* Causer = Fire->GetOwner();

	ARoom* Room = Gas->FindRoomAt(Center);
	if (Room && !Room->IsGasExplosionAllowed()) { return; }
	if (Room && Room->GetGasConcentration() >= Settings->RoomGasThreshold)
	{
		const float Amount = Room->GetGasConcentration() * Room->GetRoomVolume();
		const float Smallest = FMath::Max(1.f, Settings->RoomBlastMinRadius);
		// First: the explosion must not find the same gas again.
		Room->PurgeGas();
		Explode(Causer, Center, FMath::Clamp(Settings->RoomBlastRadiusPerGas * FMath::Pow(Amount, 1.f / 3.f), Smallest, FMath::Max(Smallest, Settings->RoomBlastMaxRadius)),
			Settings->RoomBlastMaxDamage, Settings->RoomBlastMinDamage, true);
		return;
	}

	FVector Leak;
	if (Gas->TakeBurningLeak([Fire](const FVector& Point, float Radius) { return Fire->ContainsPoint(Point, Radius); }, Settings->LeakBlastCooldown, Leak))
	{
		Explode(Causer, Leak, Settings->LeakBlastRadius, Settings->LeakBlastMaxDamage, Settings->LeakBlastMinDamage, false);
	}
}

void UFireSubsystem::Explode(AActor* Causer, const FVector& Center, float Radius, float MaxDamage, float MinDamage, bool bLarge)
{
	UWorld* World = GetWorld();
	UFireVisualLibrary::Blast(World, Center, nullptr, bLarge ? EFireVisualPreset::TankBlast : EFireVisualPreset::GrenadeBlast);
	if (USoundBase* Sound = GetDefault<UFireSettings>()->GasExplosionSound.LoadSynchronous()) { UGameplayStatics::PlaySoundAtLocation(World, Sound, Center); }
	// The fire is the source, not the player who lit it.
	UEnemyCombatNoiseLibrary::ReportPayloadActivation(World, Center, Causer, 1.f, bLarge ? 6000.f : 4000.f);

	FBlastParams Params;
	Params.Center = Center;
	Params.Radius = Radius;
	Params.MaxDamage = MaxDamage;
	Params.MinDamage = MinDamage;
	Params.DamageCauser = Causer;
	Params.NotBlocking = { Causer };
	Blast::ApplyDamage(World, Params);
}
