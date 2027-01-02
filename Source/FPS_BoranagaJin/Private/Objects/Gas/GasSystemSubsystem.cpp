#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Room.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/FireAreaComponent.h"
#include "Interface/DamageInterface.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarTemperatureDebug(TEXT("fps.Temperature.Debug"), 0,
    TEXT("1: temperature around the player and of the body on the screen. 2: also the temperature of every room."), ECVF_Cheat);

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
    Rooms.Reset(); Pipes.Reset(); SmokeVolumes.Reset(); Accumulator = 0.f;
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
    if (!GetWorld() || !GetWorld()->HasBegunPlay()) return;
    // Every frame, so that the steam moves again at once when the player turns to it.
    for (const auto& Entry : Pipes) if (AGasPipe* Pipe = Entry.Get()) { Pipe->UpdateUnseenLeaks(); Pipe->UpdateFlowSound(); }
    if (GetWorld()->GetNetMode() == NM_Client) return;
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
        UpdateTemperatures(RoomSnapshot);
        PropagateBetweenRooms(Step);
        for (const auto& Entry : RoomSnapshot) if (ARoom* Room = Entry.Get()) Room->FinishGasStep(Step);
    }
}
void UGasSystemSubsystem::UpdateTemperatures(const TArray<TWeakObjectPtr<ARoom>>& RoomSnapshot)
{
    TMap<const ARoom*, double> Flames;
    if (const UFireSubsystem* Fires = GetWorld()->GetSubsystem<UFireSubsystem>())
        Fires->ForEachFire([&](const UFireAreaComponent& Fire)
        {
            if (const ARoom* Room = FindTemperatureRoomAt(Fire.GetFireCenter())) Flames.FindOrAdd(Room) += Fire.GetHeatInFlames();
        });
    for (const auto& Entry : RoomSnapshot)
    {
        ARoom* Room = Entry.Get();
        if (!Room || !Room->IsTemperatureEnabled()) continue;
        Room->IntegrateTemperature(Step, Flames.FindRef(Room));
#if ENABLE_DRAW_DEBUG
        if (CVarTemperatureDebug.GetValueOnGameThread() >= 2)
            DrawDebugString(GetWorld(), Room->GetRoomBox().GetCenter(), FString::Printf(TEXT("%s  %.1f C%s"), *Room->GetName(),
                Room->GetTemperature(), Room->IsTemperatureControlled() ? TEXT("") : TEXT("  no regulator")), nullptr, FColor::Cyan, Step * 1.5f);
#endif
    }
}
ARoom* UGasSystemSubsystem::FindRoomAt(const FVector& Point) const { return FindRoom(Point, false); }
ARoom* UGasSystemSubsystem::FindTemperatureRoomAt(const FVector& Point) const { return FindRoom(Point, true); }
ARoom* UGasSystemSubsystem::FindRoom(const FVector& Point, bool bWithTemperature) const
{
    ARoom* Best = nullptr;
    float BestSize = TNumericLimits<float>::Max();
    for (const auto& Entry : Rooms)
    {
        ARoom* Room = Entry.Get();
        if (IsValid(Room) && (!bWithTemperature || Room->IsTemperatureEnabled()) && Room->ContainsPoint(Point) &&
            (!Best || Room->GetRoomVolume() < BestSize ||
                (Room->GetRoomVolume() == BestSize && Room->GetPathName().Compare(Best->GetPathName()) < 0)))
        { Best = Room; BestSize = Room->GetRoomVolume(); }
    }
    return Best;
}
bool UGasSystemSubsystem::TakeBurningLeak(TFunctionRef<bool(const FVector&, float)> Burns, float CooldownSeconds, FVector& OutPoint)
{
    for (const auto& Entry : Pipes)
    {
        AGasPipe* Pipe = Entry.Get();
        if (Pipe && Pipe->TakeBurningLeak(Burns, CooldownSeconds, OutPoint)) return true;
    }
    return false;
}
float UGasSystemSubsystem::GetOpticalDepth(const FVector& Start, const FVector& End) const
{
    float Depth = 0.f;
    for (const auto& Entry : Rooms) if (const ARoom* Room = Entry.Get()) Depth += Room->GetOpticalDepth(Start, End);
    return Depth + GetSmokeOpticalDepth(Start, End);
}
void UGasSystemSubsystem::AddSmoke(const FVector& Center, float Radius, float ExtinctionPerMeter, float GrowTime, float Duration, float FadeTime)
{
    if (!GetWorld() || Center.ContainsNaN() || !(Radius > 0.f) || !(ExtinctionPerMeter > 0.f) || !(Duration > 0.f)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    SmokeVolumes.RemoveAllSwap([Now](const FSmokeVolume& Smoke) { return Now - Smoke.StartTime >= Smoke.Duration + Smoke.FadeTime; });
    // The grenade lies on the floor. From a little higher, low furniture does not count as a wall.
    FHitResult Hit;
    FVector Middle = Center + FVector(0.f, 0.f, FMath::Min(120.f, 0.5f * Radius));
    if (GetWorld()->LineTraceSingleByObjectType(Hit, Center, Middle, FCollisionObjectQueryParams(ECC_WorldStatic))) Middle = (Center + Hit.Location) * 0.5f;
    SmokeVolumes.Add({ Middle, Radius, ExtinctionPerMeter, FMath::Max(0.f, GrowTime), Duration, FMath::Max(0.f, FadeTime), Now });
}
float UGasSystemSubsystem::GetSmokeOpticalDepth(const FVector& Start, const FVector& End) const
{
    const FVector Line = End - Start;
    const double Length = Line.Size();
    if (SmokeVolumes.IsEmpty() || Length <= KINDA_SMALL_NUMBER) return 0.f;
    const FVector Direction = Line / Length;
    const double Now = GetWorld()->GetTimeSeconds();
    float Depth = 0.f;
    for (const FSmokeVolume& Smoke : SmokeVolumes)
    {
        const double Age = Now - Smoke.StartTime;
        if (Age >= Smoke.Duration + Smoke.FadeTime) continue;
        const double Grown = Smoke.GrowTime > 0.f ? FMath::Min(1.0, Age / Smoke.GrowTime) : 1.0;
        const double Density = Age <= Smoke.Duration ? 1.0 : 1.0 - (Age - Smoke.Duration) / Smoke.FadeTime;
        const double Radius = Smoke.Radius * FMath::Lerp(0.2, 1.0, Grown);

        // Part of the line inside the sphere.
        const double Middle = FVector::DotProduct(Smoke.Center - Start, Direction);
        const double HalfSquared = Radius * Radius - FVector::DistSquared(Start + Direction * Middle, Smoke.Center);
        if (HalfSquared <= 0.0) continue;
        const double Half = FMath::Sqrt(HalfSquared);
        const double Enter = FMath::Max(0.0, Middle - Half);
        const double Exit = FMath::Min(Length, Middle + Half);
        if (Exit <= Enter) continue;

        // Smoke does not pass a wall: skip a line that runs through the sphere on the other side of one.
        FHitResult Hit;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(SmokeWall), false);
        const FVector Inside = Start + Direction * (0.5 * (Enter + Exit));
        if (GetWorld()->LineTraceSingleByObjectType(Hit, Smoke.Center, Inside, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) continue;

        Depth += static_cast<float>((Exit - Enter) / 100.0 * Smoke.Extinction * Density);
    }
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
    float DamagePerSecond, AActor* Source, const FVector& Point, const FVector& JetPush)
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
    // Without a magnitude this pushes nobody by itself: the player decides how to react to a jet.
    Params.ImpulseDirection = JetPush;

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
