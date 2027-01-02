#include "Objects/Gas/GasSystemSubsystem.h"

#include "Components/BoxComponent.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/Atmosphere/RoomTemperatureModel.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Objects/Room.h"

namespace
{
    bool AreBoundsAdjacent(const FBox& A, const FBox& B, double Distance)
    {
        int32 OverlappingAxes = 0;
        for (int32 Axis = 0; Axis < 3; ++Axis)
        {
            const double Overlap = FMath::Min(A.Max[Axis], B.Max[Axis]) - FMath::Max(A.Min[Axis], B.Min[Axis]);
            if (Overlap < -Distance) return false;
            if (Overlap > 0.0) ++OverlappingAxes;
        }
        return OverlappingAxes >= 2;
    }

    double ExchangeFraction(float RateA, float RateB, float Dt)
    {
        const float Rate = FMath::Min(RateA, RateB);
        return FMath::IsFinite(Rate) && Rate > 0.f ? 1.0 - FMath::Exp(-static_cast<double>(Rate) * Dt) : 0.0;
    }
}

void UGasSystemSubsystem::RebuildRoomLinks()
{
    bRoomLinksDirty = false;
    RoomLinks.Reset();

    struct FRoomBounds
    {
        ARoom* Room;
        FBox Bounds;
    };
    TArray<FRoomBounds> CompartmentBounds;
    double MaxSearchDistance = 0.0;
    for (const auto& Entry : Rooms)
    {
        ARoom* Room = Entry.Get();
        if (!Room || !Room->bEnableRoomPropagation || !IsValid(Room->RoomBounds)) continue;
        CompartmentBounds.Add({ Room, Room->RoomBounds->Bounds.GetBox() });
        MaxSearchDistance = FMath::Max(MaxSearchDistance, static_cast<double>(Room->AutomaticNeighborDistance));
    }
    CompartmentBounds.Sort([](const FRoomBounds& A, const FRoomBounds& B)
    {
        return A.Bounds.Min.X == B.Bounds.Min.X
            ? A.Room->GetPathName().Compare(B.Room->GetPathName()) < 0
            : A.Bounds.Min.X < B.Bounds.Min.X;
    });

    TMap<const ARoom*, int32> RoomIndices;
    for (int32 Index = 0; Index < CompartmentBounds.Num(); ++Index)
        RoomIndices.Add(CompartmentBounds[Index].Room, Index);

    const auto UsesManualNeighbors = [](const ARoom& Room)
    {
        return Room.bUseManualNeighbors || !Room.ManualNeighbors.IsEmpty();
    };
    TSet<uint64> AddedPairs;
    const auto AddLink = [&](int32 IndexA, int32 IndexB)
    {
        if (IndexA == IndexB) return;
        const uint64 PairKey = (static_cast<uint64>(FMath::Min(IndexA, IndexB)) << 32) | FMath::Max(IndexA, IndexB);
        if (AddedPairs.Contains(PairKey)) return;
        AddedPairs.Add(PairKey);

        ARoom* A = CompartmentBounds[IndexA].Room;
        ARoom* B = CompartmentBounds[IndexB].Room;
        FRoomLink& Link = RoomLinks.AddDefaulted_GetRef();
        Link.First = A;
        Link.Second = B;
        for (ADestructibleDoor* Door : A->Doors)
            if (IsValid(Door) && Door->GetWorld() == GetWorld() && B->Doors.Contains(Door)) Link.SharedDoors.AddUnique(Door);
    };

    // Manual lists can connect distant rooms. A second manual list must allow the reverse link.
    for (int32 Index = 0; Index < CompartmentBounds.Num(); ++Index)
    {
        const ARoom* Room = CompartmentBounds[Index].Room;
        if (!UsesManualNeighbors(*Room)) continue;
        for (ARoom* Neighbor : Room->ManualNeighbors)
        {
            const int32* OtherIndex = RoomIndices.Find(Neighbor);
            if (OtherIndex && (!UsesManualNeighbors(*Neighbor) || Neighbor->ManualNeighbors.Contains(Room)))
                AddLink(Index, *OtherIndex);
        }
    }

    // Sweep along X, then test the other axes only for nearby candidates.
    for (int32 Index = 0; Index < CompartmentBounds.Num(); ++Index)
    {
        const FRoomBounds& A = CompartmentBounds[Index];
        if (UsesManualNeighbors(*A.Room)) continue;
        for (int32 Other = Index + 1; Other < CompartmentBounds.Num(); ++Other)
        {
            const FRoomBounds& B = CompartmentBounds[Other];
            if (B.Bounds.Min.X > A.Bounds.Max.X + MaxSearchDistance) break;
            if (UsesManualNeighbors(*B.Room)) continue;
            const double Distance = FMath::Max(0.f, FMath::Min(A.Room->AutomaticNeighborDistance, B.Room->AutomaticNeighborDistance));
            if (AreBoundsAdjacent(A.Bounds, B.Bounds, Distance)) AddLink(Index, Other);
        }
    }
}

void UGasSystemSubsystem::PropagateBetweenRooms(float Dt)
{
    if (bRoomLinksDirty) RebuildRoomLinks();
    const float HeatExchangeRate = GetDefault<UTemperatureSettings>()->RoomExchangeRate;

    for (const FRoomLink& Link : RoomLinks)
    {
        ARoom* A = Link.First.Get();
        ARoom* B = Link.Second.Get();
        if (!A || !B) continue;
        if (!Link.SharedDoors.IsEmpty() && !Link.SharedDoors.ContainsByPredicate([](const auto& Entry)
        {
            const ADestructibleDoor* Door = Entry.Get();
            return !Door || Door->IsDead() || Door->IsDoorOpen() || Door->IsDoorMoving();
        })) continue;

        const double VolumeA = A->GetRoomVolume();
        const double VolumeB = B->GetRoomVolume();
        const double EffectiveVolume = VolumeA * VolumeB / (VolumeA + VolumeB);

        if (A->IsOxygenSimulationEnabled() && B->IsOxygenSimulationEnabled())
        {
            const double OxygenA = A->GetOxygenConcentration();
            const double OxygenB = B->GetOxygenConcentration();
            const double Exchange = (OxygenA - OxygenB) * EffectiveVolume * ExchangeFraction(A->OxygenExchangeRate, B->OxygenExchangeRate, Dt);
            A->SetOxygenConcentration(static_cast<float>(OxygenA - Exchange / VolumeA));
            B->SetOxygenConcentration(static_cast<float>(OxygenB + Exchange / VolumeB));
        }

        if (A->IsTemperatureEnabled() && B->IsTemperatureEnabled())
            RoomTemperature::Exchange(A->Temperature, B->Temperature, VolumeA, VolumeB, HeatExchangeRate, Dt);

        const double GasFraction = ExchangeFraction(A->GasExchangeRate, B->GasExchangeRate, Dt);
        if (GasFraction <= 0.0) continue;

        const auto TransferGas = [&](ARoom& Source, ARoom& Target, double SourceVolume, double TargetVolume)
        {
            if (!Source.bGasReadyToSpread) return;
            const double Overflow = FMath::Min(Source.GasOverflow, (1.0 - Target.Concentration) * TargetVolume);
            Source.GasOverflow -= Overflow;
            Target.Concentration = static_cast<float>(FMath::Min(1.0, Target.Concentration + Overflow / TargetVolume));

            const double Difference = Source.Concentration - Target.Concentration;
            if (Difference <= 0.0) return;
            const double Exchange = Difference * EffectiveVolume * GasFraction;
            Source.Concentration = static_cast<float>(Source.Concentration - Exchange / SourceVolume);
            Target.Concentration = static_cast<float>(Target.Concentration + Exchange / TargetVolume);
        };
        TransferGas(*A, *B, VolumeA, VolumeB);
        TransferGas(*B, *A, VolumeB, VolumeA);
    }
}
