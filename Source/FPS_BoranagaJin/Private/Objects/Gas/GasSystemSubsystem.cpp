#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "Objects/Gas/GasPipe.h"
#include "Interface/DamageInterface.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"

bool UGasSystemSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type == EWorldType::Game || Type == EWorldType::PIE || Type == EWorldType::GamePreview;
}
TStatId UGasSystemSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UGasSystemSubsystem, STATGROUP_Tickables);
}
void UGasSystemSubsystem::Deinitialize()
{
    Rooms.Reset(); Pipes.Reset(); Accumulator = 0.f;
    ProtectedSecondsThisStep.Reset();
    RoomLinks.Reset();
    InvalidateRoomLinks();
    Super::Deinitialize();
}
void UGasSystemSubsystem::RegisterRoom(ARoom* Room)
{
    if (!IsValid(Room)) return;
    Rooms.Add(Room);
    InvalidateRoomLinks();
}

void UGasSystemSubsystem::UnregisterRoom(ARoom* Room)
{
    Rooms.Remove(Room);
    InvalidateRoomLinks();
}
void UGasSystemSubsystem::RegisterPipe(AGasPipe* Pipe) { if (IsValid(Pipe)) Pipes.Add(Pipe); }
void UGasSystemSubsystem::UnregisterPipe(AGasPipe* Pipe) { Pipes.Remove(Pipe); }
void UGasSystemSubsystem::Tick(float DeltaTime)
{
    if (!GetWorld() || !GetWorld()->HasBegunPlay() || GetWorld()->GetNetMode() == NM_Client) return;
    if (Rooms.IsEmpty() && Pipes.IsEmpty()) { Accumulator = 0.f; return; }
    Accumulator = FMath::Min(Accumulator + FMath::Max(0.f, DeltaTime), 1.f);
    while (Accumulator + KINDA_SMALL_NUMBER >= Step)
    {
        Accumulator = FMath::Max(0.f, Accumulator - Step);
        ProtectedSecondsThisStep.Reset();
        // Snapshots tolerate actors being destroyed/unregistered during damage callbacks.
        const auto PipeSnapshot = Pipes.Array();
        for (const auto& Entry : PipeSnapshot) if (AGasPipe* Pipe = Entry.Get()) Pipe->Simulate(Step);
        const auto RoomSnapshot = Rooms.Array();
        for (const auto& Entry : RoomSnapshot) if (ARoom* Room = Entry.Get()) Room->IntegrateGas(Step);
        PropagateBetweenRooms(Step);
        for (const auto& Entry : RoomSnapshot) if (ARoom* Room = Entry.Get()) Room->FinishGasStep(Step);
    }
}
ARoom* UGasSystemSubsystem::FindRoomAt(const FVector& Point) const
{
    ARoom* Best = nullptr;
    float BestSize = TNumericLimits<float>::Max();
    for (const auto& Entry : Rooms)
    {
        ARoom* Room = Entry.Get();
        if (IsValid(Room) && Room->ContainsPoint(Point) &&
            (!Best || Room->GetRoomVolume() < BestSize ||
                (Room->GetRoomVolume() == BestSize && Room->GetPathName().Compare(Best->GetPathName()) < 0)))
        { Best = Room; BestSize = Room->GetRoomVolume(); }
    }
    return Best;
}
float UGasSystemSubsystem::GetOpticalDepth(const FVector& Start, const FVector& End) const
{
    float Depth = 0.f;
    for (const auto& Entry : Rooms) if (const ARoom* Room = Entry.Get()) Depth += Room->GetOpticalDepth(Start, End);
    return Depth;
}
bool UGasSystemSubsystem::BlocksSight(const UWorld* World, const FVector& Start, const FVector& End, float Threshold)
{
    const UGasSystemSubsystem* System = World ? World->GetSubsystem<UGasSystemSubsystem>() : nullptr;
    return System && System->GetOpticalDepth(Start, End) >= FMath::Max(0.01f, Threshold);
}
bool UGasSystemSubsystem::BlocksActorSight(const APawn* Observer, const AActor* Target, float Threshold)
{
    if (!IsValid(Observer) || !IsValid(Target)) return false;
    FVector Start, End; FRotator Rotation;
    Observer->GetActorEyesViewPoint(Start, Rotation);
    Target->GetActorEyesViewPoint(End, Rotation);
    return BlocksSight(Observer->GetWorld(), Start, End, Threshold);
}
void UGasSystemSubsystem::ApplyGasExposure(APawn* Target, float ExposureSeconds, float HarmSeconds,
    float DamagePerSecond, AActor* Source, const FVector& Point)
{
    if (!IsValid(Target) || !Target->HasAuthority() ||
        !FMath::IsFinite(ExposureSeconds) || ExposureSeconds <= 0.f) return;
    IDamageableInterface* Damageable = Cast<IDamageableInterface>(Target);
    if (!Damageable || Damageable->IsDead()) return;

    FDamageParams Params;
    Params.DamageType = EGameDamageType::Gas;
    Params.DamageAmount = DamagePerSecond * FMath::Clamp(HarmSeconds, 0.f, ExposureSeconds);
    // Leave the causer empty for AI so environmental gas does not become a chase target.
    Params.DamageCauser = Target->IsPlayerControlled() ? Source : nullptr;
    Params.ImpactPoint = Point;

    const TWeakObjectPtr<APawn> TargetKey(Target);
    float ProtectedSeconds;
    if (const float* CachedProtection = ProtectedSecondsThisStep.Find(TargetKey))
    {
        ProtectedSeconds = *CachedProtection;
    }
    else
    {
        // All sources in this step share one protection calculation per pawn.
        const float FilteredSeconds = Damageable->FilterDamageExposure(Params, ExposureSeconds);
        ProtectedSeconds = FMath::IsFinite(FilteredSeconds) ? FMath::Clamp(FilteredSeconds, 0.f, ExposureSeconds) : 0.f;
        ProtectedSecondsThisStep.Add(TargetKey, ProtectedSeconds);
    }

    // Protection covers the start of the step. Harm starts after the room's grace period.
    const float UnprotectedSeconds = FMath::Max(0.f, ExposureSeconds - ProtectedSeconds);
    Params.DamageAmount = DamagePerSecond * FMath::Clamp(HarmSeconds, 0.f, UnprotectedSeconds);
    if (!FMath::IsFinite(Params.DamageAmount) || Params.DamageAmount <= 0.f ||
        !IsValid(Target) || Damageable->IsDead()) return;
    Damageable->ReceiveDamage(Params);
}
