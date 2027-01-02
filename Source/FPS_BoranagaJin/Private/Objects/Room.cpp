#include "Objects/Room.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/Gas/GasPipe.h"
#include "Objects/DestructibleDoor.h"
#include "Objects/DestructibleCabinet.h"
#include "Objects/DestructibleWindow.h"
#include "Objects/DestructibleLight.h"
#include "Objects/EmergencyLight.h"
#include "Objects/Siren.h"
#include "Objects/TemperatureRegulator.h"
#include "Objects/Atmosphere/RoomTemperatureModel.h"
#include "Objects/Atmosphere/TemperatureSettings.h"
#include "Components/BoxComponent.h"
#include "Components/PostProcessComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Interface/DamageInterface.h"

ARoom::ARoom()
{
    RoomObjectBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomObjectBounds"));
    RoomObjectBounds->SetupAttachment(RoomBounds);
    RoomObjectBounds->InitBoxExtent(FVector(300.0, 300.0, 200.0));
    RoomObjectBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RoomObjectBounds->SetGenerateOverlapEvents(false);
    RoomObjectBounds->SetCanEverAffectNavigation(false);

    RoomFog = CreateDefaultSubobject<UNiagaraComponent>(TEXT("RoomFog"));
    RoomFog->SetupAttachment(RoomBounds);
    RoomFog->SetAbsolute(false,false,true);
    RoomFog->SetWorldScale3D(FVector::OneVector);
    RoomFog->SetAutoActivate(false);
    GasPostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("GasPostProcess"));
    GasPostProcess->SetupAttachment(RoomBounds);
    GasPostProcess->bUnbound = false;
    GasPostProcess->BlendRadius = 0.f;
    GasPostProcess->BlendWeight = 0.f;
    GasPostProcess->Settings.bOverride_ColorSaturation = true;
    GasPostProcess->Settings.ColorSaturation = FVector4(0.75,0.75,0.75,1.0);
    GasPostProcess->Settings.bOverride_ColorContrast = true;
    GasPostProcess->Settings.ColorContrast = FVector4(0.85,0.85,0.85,1.0);
}
void ARoom::BeginPlay()
{
    Super::BeginPlay();
    if (!bRestoredTemperature) SetTemperature(InitialTemperature);
    if (HasAuthority())
    {
        for (ADestructibleDoor* Door : Doors)
        {
            if (IsValid(Door) && Door->GetWorld() == GetWorld()) RegisteredDoors.AddUnique(Door);
        }
        for (ADestructibleWindow* Window : RoomWindows)
        {
            if (!IsValid(Window)) continue;
            const ARoom* AssignedRoom = Cast<ARoom>(Window->GetTargetVolume());
            if (!IsValid(AssignedRoom) || AssignedRoom == this)
                Window->SetTargetVolume(this);
            else
                UE_LOG(LogTemp, Warning, TEXT("[Room] %s is already assigned to %s."), *GetNameSafe(Window), *GetNameSafe(AssignedRoom));
        }
        for (AGasPipe* Pipe : GasPipes)
        {
            if (IsValid(Pipe) && !Pipe->AssignToRoom(this))
                UE_LOG(LogTemp, Warning, TEXT("[Room] %s is unavailable for assignment to %s."), *GetNameSafe(Pipe), *GetName());
        }
    }
    if (RoomFogSystem) RoomFog->SetAsset(RoomFogSystem);
    if (auto* S = GetWorld()->GetSubsystem<UGasSystemSubsystem>()) S->RegisterRoom(this);
    UpdateVisuals();
}
void ARoom::EndPlay(const EEndPlayReason::Type Reason)
{
    SetSirenRequests(false);
    for (AGasPipe* Pipe : GasPipes)
        if (IsValid(Pipe)) Pipe->ReleaseRoomAssignment(this);
    if (GetWorld()) if (auto* S = GetWorld()->GetSubsystem<UGasSystemSubsystem>()) S->UnregisterRoom(this);
    Super::EndPlay(Reason);
}
void ARoom::OnBeforeSave()
{
    Super::OnBeforeSave();
    bHasTemperatureData = true;
    // Flush pending input without advancing damage or time.
    Concentration = FMath::Clamp(Concentration + PendingGas / GetRoomVolume(), 0.f, 1.f);
    PendingGas = 0.f;
}
void ARoom::OnAfterLoad()
{
    Super::OnAfterLoad();
    GasOverflow = 0.0;
    bGasReadyToSpread = false;
    SetTemperature(bHasTemperatureData ? Temperature : InitialTemperature);
    bRestoredTemperature = true;
    SetSirenRequests(false);
    PendingGas = 0.f;
    Concentration = FMath::Clamp(Concentration, 0.f, 1.f);
    VentilationRate = FMath::Max(0.f, VentilationRate);
    UpdateVisuals();
    EmergencyPhaseChanged.Broadcast(this);
}

FBox ARoom::GetRoomBox() const
{
    return IsValid(RoomBounds) ? RoomBounds->Bounds.GetBox() : FBox(GetActorLocation(), GetActorLocation());
}

bool ARoom::ContainsObjectPoint(const FVector& WorldPoint) const
{
    const FVector Local = RoomObjectBounds->GetComponentTransform().InverseTransformPosition(WorldPoint);
    const FVector Extent = RoomObjectBounds->GetUnscaledBoxExtent();
    return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y
        && FMath::Abs(Local.Z) <= Extent.Z;
}
void ARoom::AutoAssignRoomObjects()
{
#if WITH_EDITOR
    UWorld* World = GetWorld();
    ULevel* Level = GetLevel();
    if (!World || !Level || World->IsGameWorld() || !RoomObjectBounds)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Room] %s: Auto Assign works only on a placed room in the editor."), *GetName());
        return;
    }

    const FTransform BoxTransform = RoomObjectBounds->GetComponentTransform();
    const FVector Scale = BoxTransform.GetScale3D().GetAbs();
    const FVector Extent = RoomObjectBounds->GetUnscaledBoxExtent() * Scale;
    // Tolerance is in world cm, so compare in scaled local space.
    auto IsInside = [&](const AActor* Actor, float Tolerance)
    {
        // A GeometryCollection without a RestCollection reports bounds at the world origin,
        // which would drag the center far outside every room, so leave those out.
        FBox Box(ForceInit);
        Actor->ForEachComponent<UPrimitiveComponent>(false, [&Box](const UPrimitiveComponent* Prim)
        {
            if (!Prim->IsRegistered()) return;
            if (const auto* GC = Cast<UGeometryCollectionComponent>(Prim); GC && !GC->GetRestCollection()) return;
            Box += Prim->Bounds.GetBox();
        });
        const FVector Point = Box.IsValid ? Box.GetCenter() : Actor->GetActorLocation();
        const FVector Local = BoxTransform.InverseTransformPosition(Point) * Scale;
        return FMath::Abs(Local.X) <= Extent.X + Tolerance && FMath::Abs(Local.Y) <= Extent.Y + Tolerance
            && FMath::Abs(Local.Z) <= Extent.Z + Tolerance;
    };
    // Only actors of this room's own level: cross-level hard references are not saved.
    auto IsCandidate = [&](const AActor* Actor)
    {
        return IsValid(Actor) && Actor->GetLevel() == Level && !Actor->IsTemplate();
    };

    TArray<ARoom*> OtherRooms;
    for (TActorIterator<ARoom> It(World); It; ++It)
        if (*It != this && IsCandidate(*It)) OtherRooms.Add(*It);
    auto FindWindowOwner = [&](const ADestructibleWindow* Window) -> const ARoom*
    {
        if (const ARoom* Target = Cast<ARoom>(Window->GetTargetVolume()); Target && Target != this) return Target;
        for (const ARoom* Room : OtherRooms)
            if (Room->RoomWindows.Contains(Window)) return Room;
        return nullptr;
    };
    auto FindPipeOwner = [&](const AGasPipe* Pipe) -> const ARoom*
    {
        for (const ARoom* Room : OtherRooms)
            if (Room->GasPipes.Contains(Pipe)) return Room;
        return nullptr;
    };
    auto FindLightOwner = [&](const ADestructibleLight* Light) -> const ARoom*
    {
        for (const ARoom* Room : OtherRooms)
            if (Room->RoomLights.Contains(Light) || Room->EmergencyLights.Contains(Light)) return Room;
        return nullptr;
    };

    Modify();
    if (bAutoAssignReplacesExisting)
    {
        Sirens.Reset(); Doors.Reset(); RoomWindows.Reset(); GasPipes.Reset();
        RoomLights.Reset(); EmergencyLights.Reset();
    }
    else
    {
        Sirens.RemoveAll([](const TObjectPtr<ASiren>& E) { return !IsValid(E); });
        Doors.RemoveAll([](const TObjectPtr<ADestructibleDoor>& E) { return !IsValid(E); });
        RoomWindows.RemoveAll([](const TObjectPtr<ADestructibleWindow>& E) { return !IsValid(E); });
        GasPipes.RemoveAll([](const TObjectPtr<AGasPipe>& E) { return !IsValid(E); });
        EmergencyLights.RemoveAll([](const TObjectPtr<AEmergencyLight>& E) { return !IsValid(E); });
        // An emergency light put into RoomLights by hand moves to EmergencyLights.
        RoomLights.RemoveAll([this](const TObjectPtr<ADestructibleLight>& E)
        {
            if (!IsValid(E)) return true;
            AEmergencyLight* Emergency = Cast<AEmergencyLight>(E.Get());
            if (Emergency) EmergencyLights.AddUnique(Emergency);
            return Emergency != nullptr;
        });
    }

    int32 AddedSirens = 0, AddedDoors = 0, AddedWindows = 0, AddedPipes = 0, AddedLights = 0, AddedEmergencyLights = 0, Skipped = 0;
    for (TActorIterator<ASiren> It(World); It; ++It)
        if (IsCandidate(*It) && IsInside(*It, 0.f) && !Sirens.Contains(*It)) { Sirens.Add(*It); ++AddedSirens; }
    // Doors may be shared by both rooms of a wall; the propagation code links rooms through them.
    // Cabinets are ADestructibleDoor subclasses but are furniture, not room doors.
    for (TActorIterator<ADestructibleDoor> It(World); It; ++It)
        if (IsCandidate(*It) && !It->IsA<ADestructibleCabinet>() && IsInside(*It, FMath::Max(0.f, AutoAssignDoorTolerance)) && !Doors.Contains(*It))
        { Doors.Add(*It); ++AddedDoors; }
    for (TActorIterator<ADestructibleWindow> It(World); It; ++It)
    {
        if (!IsCandidate(*It) || !IsInside(*It, 0.f) || RoomWindows.Contains(*It)) continue;
        if (const ARoom* OwnerRoom = FindWindowOwner(*It))
        {
            UE_LOG(LogTemp, Warning, TEXT("[Room] %s: skipped %s, already assigned to %s."), *GetName(), *It->GetName(), *OwnerRoom->GetName());
            ++Skipped; continue;
        }
        RoomWindows.Add(*It); ++AddedWindows;
    }
    for (TActorIterator<AGasPipe> It(World); It; ++It)
    {
        if (!IsCandidate(*It) || !IsInside(*It, 0.f) || GasPipes.Contains(*It)) continue;
        if (const ARoom* OwnerRoom = FindPipeOwner(*It))
        {
            UE_LOG(LogTemp, Warning, TEXT("[Room] %s: skipped %s, already assigned to %s."), *GetName(), *It->GetName(), *OwnerRoom->GetName());
            ++Skipped; continue;
        }
        GasPipes.Add(*It); ++AddedPipes;
    }
    // Emergency lights are ADestructibleLight subclasses but get their own list.
    for (TActorIterator<ADestructibleLight> It(World); It; ++It)
    {
        AEmergencyLight* Emergency = Cast<AEmergencyLight>(*It);
        if (!IsCandidate(*It) || !IsInside(*It, 0.f)) continue;
        if (Emergency ? EmergencyLights.Contains(Emergency) : RoomLights.Contains(*It)) continue;
        if (const ARoom* OwnerRoom = FindLightOwner(*It))
        {
            UE_LOG(LogTemp, Warning, TEXT("[Room] %s: skipped %s, already assigned to %s."), *GetName(), *It->GetName(), *OwnerRoom->GetName());
            ++Skipped; continue;
        }
        if (Emergency) { EmergencyLights.Add(Emergency); ++AddedEmergencyLights; }
        else { RoomLights.Add(*It); ++AddedLights; }
    }

    UE_LOG(LogTemp, Log, TEXT("[Room] %s Auto Assign: +%d sirens, +%d doors, +%d windows, +%d gas pipes, +%d lights, +%d emergency lights, %d skipped (total %d/%d/%d/%d/%d/%d)."),
        *GetName(), AddedSirens, AddedDoors, AddedWindows, AddedPipes, AddedLights, AddedEmergencyLights, Skipped,
        Sirens.Num(), Doors.Num(), RoomWindows.Num(), GasPipes.Num(), RoomLights.Num(), EmergencyLights.Num());
    PostEditChange();
    MarkPackageDirty();
    if (auto* System = World->GetSubsystem<UGasSystemSubsystem>()) System->InvalidateRoomLinks();
#endif
}
void ARoom::SetVentilationRate(float NewRate) { if (HasAuthority() && FMath::IsFinite(NewRate)) VentilationRate = FMath::Max(0.f, NewRate); }
void ARoom::PurgeGas() { if (HasAuthority()) { Concentration=0.f; PendingGas=0.f; ExposureSeconds.Reset(); UpdateVisuals(); } }
void ARoom::AddGas(float Amount) { if (HasAuthority() && FMath::IsFinite(Amount) && Amount > 0.f) PendingGas += Amount; }
float ARoom::GetRoomVolume() const
{
    return GetVolumeM3();
}
float ARoom::GetOpticalDepth(const FVector& Start, const FVector& End) const
{
    if (Concentration <= KINDA_SMALL_NUMBER) return 0.f;
    // Segment vs oriented box in local space; t is unchanged by transforms.
    const FTransform& T = RoomBounds->GetComponentTransform();
    const FVector A = T.InverseTransformPosition(Start);
    const FVector D = T.InverseTransformPosition(End) - A;
    const FVector E = RoomBounds->GetUnscaledBoxExtent();
    double Enter = 0.0, Exit = 1.0;
    for (int32 Axis=0; Axis<3; ++Axis)
    {
        if (FMath::IsNearlyZero(D[Axis])) { if (FMath::Abs(A[Axis]) > E[Axis]) return 0.f; continue; }
        double T0=(-E[Axis]-A[Axis])/D[Axis], T1=(E[Axis]-A[Axis])/D[Axis];
        if (T0>T1) Swap(T0,T1);
        Enter=FMath::Max(Enter,T0); Exit=FMath::Min(Exit,T1);
        if (Exit<=Enter) return 0.f;
    }
    return static_cast<float>(FVector::Distance(Start,End)*(Exit-Enter)/100.0) * Concentration * FMath::Max(0.f,ExtinctionPerMeter);
}
void ARoom::IntegrateGas(float Dt)
{
    bHadGasBeforeStep = Concentration > 0.f;
    GasOverflow = 0.0;
    bGasReadyToSpread = false;
    if (!bHadGasBeforeStep && PendingGas <= 0.f) return;

    const float PropagationThreshold = FMath::Clamp(GasPropagationThreshold, 0.f, 1.f);
    const bool bWasReadyToSpread = bHadGasBeforeStep && Concentration >= PropagationThreshold;
    const double Volume = GetRoomVolume();
    const double Input = PendingGas / Volume;
    PendingGas = 0.f;
    // Leaking air carries suspended gas out of the compartment.
    const double Rate = FMath::Max(0.f, VentilationRate) +
        GetWindowLeakConductance() / Volume * FMath::Max(0.f, BreachGasClearanceMultiplier);
    const double StepRate = Rate * Dt;
    const double Decay = FMath::Exp(-StepRate);
    const double Added = StepRate > 0.0001 ? Input * (1.0 - Decay) / StepRate : Input;
    const double Next = Concentration * Decay + Added;
    GasOverflow = FMath::Max(0.0, Next - 1.0) * Volume;
    Concentration = static_cast<float>(FMath::Clamp(Next, 0.0, 1.0));
    if (Concentration < 0.0001f && Input <= 0.0) Concentration = 0.f;
    bGasReadyToSpread = Concentration > 0.f &&
        (bWasReadyToSpread || Concentration >= PropagationThreshold || GasOverflow > 0.0);
}

void ARoom::SetTemperature(float NewTemperature)
{
    if (FMath::IsFinite(NewTemperature)) Temperature = FMath::Clamp(NewTemperature, -273.f, GetDefault<UTemperatureSettings>()->MaxTemperature);
}

bool ARoom::IsTemperatureEnabled() const
{
    return bEnableTemperature && GetDefault<UTemperatureSettings>()->bEnableTemperature;
}

bool ARoom::IsTemperatureControlled() const
{
    if (!bHasRegulator) return true;
    for (const auto& Entry : TemperatureControls)
        if (Entry.Value && Entry.Key.IsValid()) return true;
    return false;
}

void ARoom::SetTemperatureControl(ATemperatureRegulator* Source, bool bOperating)
{
    if (!IsValid(Source)) return;
    bHasRegulator = true;
    TemperatureControls.Add(Source, bOperating);
}

void ARoom::RemoveTemperatureControl(const ATemperatureRegulator* Source)
{
    TemperatureControls.Remove(Source);
}

void ARoom::IntegrateTemperature(float Dt, double Flames)
{
    FRoomTemperatureInputs Inputs;
    Inputs.bControlled = IsTemperatureControlled();
    Inputs.SetPoint = SetPoint;
    Inputs.HeatLossScale = HeatLossScale;
    Inputs.VolumeM3 = GetRoomVolume();
    Inputs.WindowLeak = GetWindowLeakConductance();
    Inputs.Flames = Flames;
    Temperature = RoomTemperature::Integrate(Temperature, Inputs, *GetDefault<UTemperatureSettings>(), Dt);
}

void ARoom::FinishGasStep(float Dt)
{
    if (Concentration <= 0.f && !bHadGasBeforeStep && ExposureSeconds.IsEmpty()) return;
    UpdateVisuals();
    UpdateExposure(Dt);
}

void ARoom::SetManualNeighbors(const TArray<ARoom*>& Neighbors)
{
    if (!HasAuthority()) return;
    bUseManualNeighbors = true;
    ManualNeighbors.Reset();
    for (ARoom* Neighbor : Neighbors)
        if (IsValid(Neighbor) && Neighbor != this && Neighbor->GetWorld() == GetWorld())
            ManualNeighbors.AddUnique(Neighbor);
    if (UWorld* World = GetWorld())
        if (auto* System = World->GetSubsystem<UGasSystemSubsystem>()) System->InvalidateRoomLinks();
}

void ARoom::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (HasAuthority() && bEnableEmergencyResponse)
    {
        const ERoomEmergencyPhase PreviousPhase = EmergencyPhase;
        UpdateEmergency(DeltaSeconds);
        if (PreviousPhase != EmergencyPhase)
        {
            EmergencyPhaseChanged.Broadcast(this);
        }
    }
}

void ARoom::SetSirenRequests(bool bEnabled)
{
    if (bSirenRequestActive == bEnabled) return;
    bSirenRequestActive = bEnabled;
    for (ASiren* Siren : Sirens)
        if (IsValid(Siren) && Siren->GetWorld() == GetWorld()) Siren->SetTriggerActive(this, bEnabled);
}

void ARoom::UpdateEmergency(float DeltaSeconds)
{
    const bool bUnsafe = (Concentration > 0.f && Concentration >= EmergencyGasThreshold) ||
        (IsOxygenSimulationEnabled() && GetOxygenConcentration() < EmergencyOxygenThreshold) || HasBrokenWindow();
    if (RegisteredDoors.IsEmpty())
    {
        EmergencyPhase = bUnsafe ? ERoomEmergencyPhase::AlarmOnly : ERoomEmergencyPhase::Idle;
        SetSirenRequests(bUnsafe);
        return;
    }
    if (EmergencyPhase == ERoomEmergencyPhase::AlarmOnly) EmergencyPhase = ERoomEmergencyPhase::Idle;
    bool bAllDoorsSealed = true;
    for (const auto& Entry : RegisteredDoors)
    {
        const ADestructibleDoor* Door = Entry.Get();
        if (!Door || Door->IsDead() || Door->IsDoorOpen() || Door->IsDoorMoving())
        {
            bAllDoorsSealed = false;
            break;
        }
    }

    if ((EmergencyPhase == ERoomEmergencyPhase::Idle && bUnsafe) ||
        (EmergencyPhase == ERoomEmergencyPhase::Secured && !bAllDoorsSealed))
    {
        EmergencyPhase = ERoomEmergencyPhase::Countdown;
        EmergencyCountdownRemaining = FMath::Max(0.f, EmergencyDoorCloseDelay);
    }
    if (EmergencyPhase == ERoomEmergencyPhase::Countdown)
    {
        EmergencyCountdownRemaining -= DeltaSeconds;
        if (EmergencyCountdownRemaining <= 0.f) EmergencyPhase = ERoomEmergencyPhase::ClosingDoors;
    }
    if (EmergencyPhase == ERoomEmergencyPhase::ClosingDoors)
    {
        for (const auto& Entry : RegisteredDoors)
            if (ADestructibleDoor* Door = Entry.Get()) Door->RequestEmergencyClosure(bPermanentlyLockEmergencyDoors);
        if (bAllDoorsSealed) EmergencyPhase = ERoomEmergencyPhase::Secured;
    }
    SetSirenRequests(EmergencyPhase == ERoomEmergencyPhase::Countdown ||
        EmergencyPhase == ERoomEmergencyPhase::ClosingDoors);
}

FString ARoom::GetVictimKey(const APawn* Pawn) const
{
    if (const auto* Save = Cast<ISaveableActorInterface>(Pawn))
        if (Save->GetInstanceID().IsValid()) return Save->GetInstanceID().ToString();
    if (const auto* PC = Cast<APlayerController>(Pawn->GetController()))
        if (PC->IsLocalController()) return TEXT("LocalPlayer0"); // Single-player project.
    // Placed enemies have stable names within the same map; runtime-only enemies may reset grace on load.
    return Pawn->GetName();
}
void ARoom::UpdateExposure(float Dt)
{
    if (Concentration <= 0.f) { ExposureSeconds.Reset(); return; }
    const bool bIsToxic = Concentration > ToxicThreshold;
    if (!bIsToxic) ExposureSeconds.Reset();
    TArray<FOverlapResult> Hits;
    FCollisionObjectQueryParams Objects(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Existing project PawnEnemy channel.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(GasRoomPawns),false,this);
    GetWorld()->OverlapMultiByObjectType(Hits, RoomBounds->GetComponentLocation(), RoomBounds->GetComponentQuat(), Objects,
        FCollisionShape::MakeBox(RoomBounds->GetScaledBoxExtent()), Params);
    TSet<FString> Present;
    auto* System = GetWorld()->GetSubsystem<UGasSystemSubsystem>();
    if (!System) return;
    const float Strength = FMath::Clamp((Concentration-ToxicThreshold)/FMath::Max(0.001f,1.f-ToxicThreshold),0.f,1.f);
    for (const FOverlapResult& Hit : Hits)
    {
        APawn* Pawn = Cast<APawn>(Hit.GetActor());
        auto* Damageable = IsValid(Pawn) ? Cast<IDamageableInterface>(Pawn) : nullptr;
        if (!Damageable || Damageable->IsDead()) continue;
        FVector Eye; FRotator Rot; Pawn->GetActorEyesViewPoint(Eye,Rot);
        if (!ContainsPoint(Eye) || System->FindRoomAt(Eye)!=this) continue;
        const FString Key = GetVictimKey(Pawn);
        if (Present.Contains(Key)) continue;
        Present.Add(Key);
        float HarmTime = 0.f;
        if (bIsToxic)
        {
            float& Seconds = ExposureSeconds.FindOrAdd(Key);
            const float Grace = FMath::Max(0.f, ExposureGraceSeconds);
            HarmTime = FMath::Clamp(Seconds + Dt - Grace, 0.f, Dt);
            Seconds = FMath::Min(Seconds + Dt, Grace + Dt);
        }
        System->ApplyGasExposure(Pawn, Dt, HarmTime, MaxDamagePerSecond * Strength, this, Eye);
    }
    for (auto It=ExposureSeconds.CreateIterator(); It; ++It) if (!Present.Contains(It.Key())) It.RemoveCurrent();
}
bool ARoom::IsRoomFogVisible() const { return RoomFog->IsActive(); }
void ARoom::UpdateVisuals()
{
    if (GetNetMode()==NM_DedicatedServer) return;
    GasPostProcess->BlendWeight = FMath::Clamp(Concentration*MaxPostProcessWeight,0.f,1.f);
    if (!RoomFogSystem) return;
    RoomFog->SetVariableFloat(TEXT("User.GasConcentration"),Concentration);
    const FVector HalfExtent = RoomBounds->GetScaledBoxExtent();
    RoomFog->SetVariableVec3(TEXT("User.RoomHalfExtent"),HalfExtent);
    if (Concentration > 0.001f)
    {
        if (!RoomFog->IsActive())
        {
            // Number of puffs: the same formula is in ROOM_UPDATE of Tools/Gas/create_gas_jet.py. They live 9.5 seconds on average.
            RoomFog->SetVariableFloat(TEXT("User.FogSpawnRate"),FMath::Clamp(GetRoomVolume()*0.12f,18.f,170.f)/9.5f);
            // The bounds in the asset fit only a small room; the haze would vanish while its center is off screen.
            RoomFog->SetSystemFixedBounds(FBox(-HalfExtent,HalfExtent));
            RoomFog->Activate();
            // A leak fills the room slowly, but after loading, or when gas pours in, the haze must be there at once.
            // Niagara takes at most 0.125 seconds per step.
            if (Concentration > 0.02f) RoomFog->AdvanceSimulation(96,0.125f);
        }
    }
    // At once: a haze this thin is invisible, and a system that is still fading out would not spawn again at the next leak.
    else if (RoomFog->IsActive()) RoomFog->DeactivateImmediate();
}
