#include "Objects/Atmosphere/DecompressionSubsystem.h"
#include "Objects/Atmosphere/OxygenVolume.h"
#include "Engine/World.h"

bool UDecompressionSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::GamePreview;
}

void UDecompressionSubsystem::RegisterVolume(AOxygenVolume* Volume)
{
    if (IsValid(Volume) && Volume->GetWorld() == GetWorld()) Volumes.Add(Volume);
}

void UDecompressionSubsystem::UnregisterVolume(AOxygenVolume* Volume)
{
    Volumes.Remove(Volume);
}

void UDecompressionSubsystem::Deinitialize()
{
    Volumes.Reset();
    Super::Deinitialize();
}

AOxygenVolume* UDecompressionSubsystem::FindVolumeAt(const FVector& Position) const
{
    AOxygenVolume* Best = nullptr;
    double BestSize = TNumericLimits<double>::Max();
    for (const auto& Entry : Volumes)
    {
        AOxygenVolume* Volume = Entry.Get();
        if (!IsValid(Volume) || !Volume->ContainsPoint(Position)) continue;
        const double Size = Volume->GetVolumeM3();
        if (!Best || Size < BestSize || (Size == BestSize && Volume->GetPathName().Compare(Best->GetPathName()) < 0))
        {
            Best = Volume;
            BestSize = Size;
        }
    }
    return Best;
}

FVector UDecompressionSubsystem::GetPullAcceleration(const FVector& Position, const AActor* Victim) const
{
    FVector Sum = FVector::ZeroVector;
    const AOxygenVolume* Interior = FindVolumeAt(Position);
    for (const auto& Entry : Volumes)
    {
        const AOxygenVolume* Volume = Entry.Get();
        if (!IsValid(Volume) || (Interior && Interior != Volume)) continue;
        Sum += Volume->GetPullAccelerationAt(Position, Victim);
    }
    return Sum;
}
