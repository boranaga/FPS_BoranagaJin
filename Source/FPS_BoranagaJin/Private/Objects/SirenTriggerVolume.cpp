#include "Objects/SirenTriggerVolume.h"
#include "Objects/Siren.h"
#include "Characters/Player/CharacterPlayer.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "CollisionQueryParams.h"

ASirenTriggerVolume::ASirenTriggerVolume()
{
    PrimaryActorTick.bCanEverTick = false;
    TriggerBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("TriggerBounds"));
    SetRootComponent(TriggerBounds);
    TriggerBounds->InitBoxExtent(FVector(200.f, 200.f, 150.f));
    // Query explicitly; do not depend on reciprocal overlap responses or events.
    TriggerBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    TriggerBounds->SetGenerateOverlapEvents(false);
    TriggerBounds->SetCanEverAffectNavigation(false);
    TriggerBounds->SetHiddenInGame(true);
}

void ASirenTriggerVolume::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority()) { return; }

    CheckOccupancy(); // Includes players already inside at level start.
    const float Interval = FMath::IsFinite(CheckInterval) ? FMath::Max(0.02f, CheckInterval) : 0.1f;
    GetWorldTimerManager().SetTimer(OccupancyTimer, this,
        &ASirenTriggerVolume::CheckOccupancy, Interval, true);
}

void ASirenTriggerVolume::CheckOccupancy()
{
    if (!HasAuthority()) { return; }
    bool bOccupied = false;
    UWorld* World = GetWorld();
    if (IsValid(World) && IsValid(TriggerBounds))
    {
        const FVector Extent = TriggerBounds->GetScaledBoxExtent();
        if (!Extent.ContainsNaN() && Extent.GetMin() > UE_SMALL_NUMBER)
        {
            FCollisionQueryParams Params(SCENE_QUERY_STAT(SirenTriggerOccupancy), false, this);
            FCollisionObjectQueryParams Objects(ECC_Pawn);
            Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Project Player object channel.

            TArray<FOverlapResult> Hits;
            World->OverlapMultiByObjectType(Hits, TriggerBounds->GetComponentLocation(),
                TriggerBounds->GetComponentQuat(), Objects, FCollisionShape::MakeBox(Extent), Params);

            for (const FOverlapResult& Hit : Hits)
            {
                const ACharacterPlayer* Player = Cast<ACharacterPlayer>(Hit.GetActor());
                if (IsValid(Player) && Player->IsPlayerControlled() && !Player->IsDead())
                {
                    bOccupied = true;
                    break;
                }
            }
        }
    }

    bPlayerInside = bOccupied;
    UpdateSirenRequests(bOccupied);
}

void ASirenTriggerVolume::UpdateSirenRequests(bool bOccupied)
{
    TSet<TWeakObjectPtr<ASiren>> DesiredSirens;
    if (bOccupied)
    {
        for (ASiren* Siren : TargetSirens)
        {
            if (IsValid(Siren) && Siren->GetWorld() == GetWorld())
            {
                DesiredSirens.Add(TWeakObjectPtr<ASiren>(Siren));
            }
        }
    }

    // Send only transitions. Do not restart sounds while players remain inside.
    // Also release a previous target if the target list is modified at runtime.
    for (const TWeakObjectPtr<ASiren>& Entry : RequestedSirens)
    {
        if (!DesiredSirens.Contains(Entry))
        {
            if (ASiren* Siren = Entry.Get()) { Siren->SetTriggerActive(this, false); }
        }
    }
    for (const TWeakObjectPtr<ASiren>& Entry : DesiredSirens)
    {
        if (!RequestedSirens.Contains(Entry))
        {
            if (ASiren* Siren = Entry.Get()) { Siren->SetTriggerActive(this, true); }
        }
    }
    RequestedSirens = MoveTemp(DesiredSirens);
}

void ASirenTriggerVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(OccupancyTimer);
    bPlayerInside = false;
    UpdateSirenRequests(false);
    Super::EndPlay(EndPlayReason);
}
