#include "Objects/Atmosphere/OxygenVolume.h"
#include "Objects/Atmosphere/DecompressionSubsystem.h"
#include "Objects/DestructibleWindow.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/DamageParams.h"
#include "Interface/DamageInterface.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "DrawDebugHelpers.h"

AOxygenVolume::AOxygenVolume()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
    RoomBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("RoomBounds"));
    SetRootComponent(RoomBounds);
    RoomBounds->InitBoxExtent(FVector(250.f, 250.f, 150.f));
    RoomBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RoomBounds->SetGenerateOverlapEvents(false);
    RoomBounds->SetCanEverAffectNavigation(false);
}

void AOxygenVolume::PostActorCreated()
{
    Super::PostActorCreated();
    if (!HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject) && !InstanceID.IsValid()) InstanceID = FGuid::NewGuid();
}

#if WITH_EDITOR
void AOxygenVolume::PostEditImport()
{
    Super::PostEditImport();
    InstanceID = FGuid::NewGuid();
}

void AOxygenVolume::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
    Super::PostDuplicate(DuplicateMode);
    if (DuplicateMode == EDuplicateMode::Normal && !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject)) InstanceID = FGuid::NewGuid();
}
#endif

void AOxygenVolume::SetRuntimeSpawned(bool bValue)
{
    bRuntimeSpawned = bValue;
    if (bValue && !InstanceID.IsValid()) InstanceID = FGuid::NewGuid();
}

void AOxygenVolume::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority()) { SetActorTickEnabled(false); return; }
    if (!InstanceID.IsValid()) UE_LOG(LogTemp, Warning, TEXT("[Oxygen] Missing persistent GUID: %s. Recreate the level instance and save the map."), *GetName());
    if (!bRestoredAtmosphere) SetOxygenConcentration(InitialOxygenConcentration);
    if (bEnableOxygenSimulation)
        if (UDecompressionSubsystem* System = GetWorld()->GetSubsystem<UDecompressionSubsystem>()) System->RegisterVolume(this);
}

void AOxygenVolume::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UWorld* World = GetWorld())
        if (UDecompressionSubsystem* System = World->GetSubsystem<UDecompressionSubsystem>()) System->UnregisterVolume(this);
    Windows.Reset();
    PawnCandidates.Reset();
    PhysicsCandidates.Reset();
    ExplicitPhysicsBodies.Reset();
    EnemyDriftVelocities.Reset();
    Super::EndPlay(Reason);
}

void AOxygenVolume::OnAfterLoad()
{
    bRestoredAtmosphere = true;
    SetOxygenConcentration(OxygenConcentration);
    PawnCandidates.Reset();
    PhysicsCandidates.Reset();
    EnemyDriftVelocities.Reset();
    RefreshCountdown = DamageAccumulator = 0.f;
    bHadPull = bHadHypoxia = false;
    // Window registrations are level references and are not serialized.
}

void AOxygenVolume::SetOxygenConcentration(float NewConcentration)
{
    if (HasAuthority() && FMath::IsFinite(NewConcentration))
        OxygenConcentration = FMath::Clamp(NewConcentration, 0.f, 1.f);
}

float AOxygenVolume::GetVolumeM3() const
{
    if (!IsValid(RoomBounds)) return 1.f;
    const FVector E = RoomBounds->GetScaledBoxExtent();
    return static_cast<float>(FMath::Max(0.01, 8.0 * E.X * E.Y * E.Z / 1000000.0));
}

bool AOxygenVolume::ContainsPoint(const FVector& Point) const
{
    if (!IsValid(RoomBounds) || Point.ContainsNaN()) return false;
    const FVector Local = RoomBounds->GetComponentTransform().InverseTransformPosition(Point);
    const FVector E = RoomBounds->GetUnscaledBoxExtent();
    return FMath::Abs(Local.X) <= E.X && FMath::Abs(Local.Y) <= E.Y && FMath::Abs(Local.Z) <= E.Z;
}

void AOxygenVolume::RegisterWindow(ADestructibleWindow* Window)
{
    if (HasAuthority() && IsValid(Window) && Window->GetWorld() == GetWorld())
    {
        Windows.Add(Window);
        RefreshCountdown = 0.f;
    }
}

void AOxygenVolume::UnregisterWindow(ADestructibleWindow* Window)
{
    Windows.Remove(Window);
    RefreshCountdown = 0.f;
}

double AOxygenVolume::GetWindowLeakConductance() const
{
    double Conductance = 0.0;
    for (const auto& Entry : Windows)
        if (const ADestructibleWindow* Window = Entry.Get()) Conductance += Window->GetLeakConductance();
    return Conductance;
}

bool AOxygenVolume::HasBrokenWindow() const
{
    for (const auto& Entry : Windows)
        if (const ADestructibleWindow* Window = Entry.Get(); Window && Window->IsWindowBroken()) return true;
    return false;
}

void AOxygenVolume::RegisterPhysicsBody(UPrimitiveComponent* Component)
{
    if (HasAuthority() && IsValid(Component) && Component->GetWorld() == GetWorld())
    {
        ExplicitPhysicsBodies.Add(Component);
        RefreshCountdown = 0.f;
    }
}

void AOxygenVolume::UnregisterPhysicsBody(UPrimitiveComponent* Component)
{
    ExplicitPhysicsBodies.Remove(Component);
    PhysicsCandidates.Remove(Component);
    RefreshCountdown = 0.f;
}

bool AOxygenVolume::IsPrimaryVolume(const FVector& Position) const
{
    const UDecompressionSubsystem* System = GetWorld()->GetSubsystem<UDecompressionSubsystem>();
    if (!System) return ContainsPoint(Position);
    const AOxygenVolume* Primary = System->FindVolumeAt(Position);
    return !Primary || Primary == this;
}

FVector AOxygenVolume::GetPullAccelerationAt(const FVector& Position, const AActor* Victim) const
{
    if (!HasAuthority() || OxygenConcentration <= 0.001f) return FVector::ZeroVector;
    const bool bInside = ContainsPoint(Position);
    FVector Sum = FVector::ZeroVector;
    for (const auto& Entry : Windows)
        if (const ADestructibleWindow* Window = Entry.Get())
            Sum += Window->GetPullAcceleration(Position, Victim, OxygenConcentration, bInside);
    return Sum;
}

void AOxygenVolume::IntegrateAtmosphere(float Dt, double LeakConductance)
{
    // dP/dt = [Supply*(1-P) - Leak*P]/V. P also represents normalized oxygen availability.
    // Exact integration for constant conductances is stable for variable frame rates.
    const double Supply = FMath::Max(0.f, LifeSupportConductance);
    const double Total = LeakConductance + Supply;
    if (Total <= 0.0) return;
    const double Equilibrium = Supply / Total;
    const double Rate = Total / GetVolumeM3();
    const double Next = Equilibrium + (OxygenConcentration - Equilibrium) * FMath::Exp(-Rate * Dt);
    OxygenConcentration = static_cast<float>(FMath::Clamp(Next, 0.0, 1.0));
    if (Supply <= 0.0 && OxygenConcentration < 0.0001f) OxygenConcentration = 0.f;
}

void AOxygenVolume::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bEnableOxygenSimulation || !HasAuthority() || !IsValid(RoomBounds) ||
        !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) return;
    double Leak = 0.0;
    float ExteriorMargin = 0.f;
    bool bHasBrokenWindow = false;
    for (auto It = Windows.CreateIterator(); It; ++It)
    {
        const ADestructibleWindow* Window = It->Get();
        if (!IsValid(Window)) { It.RemoveCurrent(); continue; }
        Leak += Window->GetLeakConductance();
        if (Window->IsWindowBroken())
        {
            bHasBrokenWindow = true;
            ExteriorMargin = FMath::Max(ExteriorMargin, Window->GetExteriorQueryMargin());
        }
    }
    IntegrateAtmosphere(DeltaSeconds, Leak);
    const bool bHasPull = bHasBrokenWindow && OxygenConcentration > 0.001f;
    const bool bHypoxia = OxygenConcentration < FMath::Clamp(SuffocationThreshold, 0.001f, 1.f);

#if ENABLE_DRAW_DEBUG
    if (bDrawDebugBounds)
    {
        DrawDebugBox(GetWorld(), RoomBounds->GetComponentLocation(), RoomBounds->GetScaledBoxExtent(),
            RoomBounds->GetComponentQuat(), bHypoxia ? FColor::Red : FColor::Green, false, 0.f, 0, 2.f);
        DrawDebugString(GetWorld(), RoomBounds->GetComponentLocation(),
            FString::Printf(TEXT("O2 %.1f%% | Leak %.2f m3/s"), OxygenConcentration * 100.f, Leak), nullptr, FColor::White, 0.f);
    }
#endif

    if (bHasPull || bHypoxia)
    {
        RefreshCountdown -= DeltaSeconds;
        if (RefreshCountdown <= 0.f || bHasPull != bHadPull || bHypoxia != bHadHypoxia)
        {
            RefreshCandidates(bHasPull, ExteriorMargin);
            RefreshCountdown = FMath::Max(0.02f, CandidateRefreshInterval);
        }
    }
    else
    {
        PawnCandidates.Reset();
        PhysicsCandidates.Reset();
        RefreshCountdown = 0.f;
    }
    bHadPull = bHasPull;
    bHadHypoxia = bHypoxia;

    // Physics force is applied every frame, not just once per overlap refresh.
    ApplyPull(DeltaSeconds, bHasPull);
    if (bHypoxia)
    {
        DamageAccumulator += DeltaSeconds;
        if (DamageAccumulator >= FMath::Max(0.05f, DamageInterval))
        {
            const float Dt = DamageAccumulator;
            DamageAccumulator = 0.f;
            ApplySuffocation(Dt);
        }
    }
    else DamageAccumulator = 0.f;
}

void AOxygenVolume::RefreshCandidates(bool bHasPull, float ExteriorMargin)
{
    PawnCandidates.Reset();
    PhysicsCandidates.Reset();
    FCollisionObjectQueryParams Objects;
    if (bHasPull && bSearchAllObjectChannelsForPhysics)
        Objects = FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects);
    else
    {
        Objects.AddObjectTypesToQuery(ECC_Pawn);
        Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Player (project-specific object channel)
        Objects.AddObjectTypesToQuery(ECC_GameTraceChannel6); // Enemy
        if (bHasPull)
        {
            Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
            Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        }
    }
    const FVector E = RoomBounds->GetScaledBoxExtent() + FVector(bHasPull ? ExteriorMargin : 0.f);
    const FVector Extent(FMath::Max(1.0, E.X), FMath::Max(1.0, E.Y), FMath::Max(1.0, E.Z));
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OxygenVolumeCandidates), false, this);
    TArray<FOverlapResult> Hits;
    GetWorld()->OverlapMultiByObjectType(Hits, RoomBounds->GetComponentLocation(), RoomBounds->GetComponentQuat(),
        Objects, FCollisionShape::MakeBox(Extent), Query);
    for (const FOverlapResult& Hit : Hits)
    {
        APawn* Pawn = Cast<APawn>(Hit.GetActor());
        if (IsValid(Pawn)) PawnCandidates.Add(Pawn);
        UPrimitiveComponent* Component = Hit.GetComponent();
        if (bHasPull && IsValid(Component) && Component->IsAnySimulatingPhysics()) PhysicsCandidates.Add(Component);
    }
    if (bHasPull)
        for (auto It = ExplicitPhysicsBodies.CreateIterator(); It; ++It)
        {
            UPrimitiveComponent* Component = It->Get();
            if (!IsValid(Component)) { It.RemoveCurrent(); continue; }
            if (Component->IsAnySimulatingPhysics()) PhysicsCandidates.Add(Component);
        }
}

void AOxygenVolume::ApplySuffocation(float Dt)
{
    const float Threshold = FMath::Clamp(SuffocationThreshold, 0.001f, 1.f);
    const float Severity = FMath::Clamp((Threshold - OxygenConcentration) / Threshold, 0.f, 1.f);
    const float MinDPS = FMath::Max(0.f, MinSuffocationDamagePerSecond);
    const float DPS = FMath::Lerp(MinDPS, FMath::Max(MinDPS, MaxSuffocationDamagePerSecond), Severity);
    if (DPS <= 0.f) return;
    // Snapshot because damage callbacks can kill or destroy a Pawn.
    const auto Candidates = PawnCandidates.Array();
    for (const auto& Entry : Candidates)
    {
        APawn* Pawn = Entry.Get();
        if (!IsValid(Pawn) || !Pawn->HasAuthority()) continue;
        IDamageableInterface* Receiver = Cast<IDamageableInterface>(Pawn);
        if (!Receiver || Receiver->IsDead()) continue;
        FVector Eye; FRotator ViewRotation;
        Pawn->GetActorEyesViewPoint(Eye, ViewRotation);
        if (const ACharacterPlayer* Player = Cast<ACharacterPlayer>(Pawn))
        {
            // The custom APawn may not report the actual first-person camera as its eyes.
            if (IsValid(Player->GetCameraComponent())) Eye = Player->GetCameraComponent()->GetComponentLocation();
        }
        if (!ContainsPoint(Eye) || !IsPrimaryVolume(Eye)) continue;
        FDamageParams Damage{};
        Damage.DamageAmount = DPS * Dt;
        Damage.DamageType = EGameDamageType::Suffocation;
        Damage.bIsCritical = false;
        Damage.bCanForceDamage = false;
        Damage.DamageCauser = Cast<ACharacterPlayer>(Pawn) ? this : nullptr;
        Damage.InstigatorController = nullptr;
        Damage.ImpactPoint = Eye;
        Damage.HitDirection = FVector::ZeroVector;
        Damage.ImpulseDirection = FVector::ZeroVector;
        Receiver->ReceiveDamage(Damage);
    }
}

void AOxygenVolume::ApplyPull(float Dt, bool bHasPull)
{
    // Player handles its own drift in UPlayerMovementComponent. AI uses an
    // independent, swept movement channel, so walking braking cannot erase it.
    if (bHasPull)
        for (const auto& Entry : PawnCandidates)
        {
            APawn* Pawn = Entry.Get();
            if (!IsValid(Pawn) || !Pawn->HasAuthority() || Cast<ACharacterPlayer>(Pawn)) continue;
            ACharacter* Character = Cast<ACharacter>(Pawn);
            IDamageableInterface* Receiver = Cast<IDamageableInterface>(Pawn);
            if (!Character || (Receiver && Receiver->IsDead())) continue;
            if (!IsPrimaryVolume(Character->GetActorLocation())) continue;
            EnemyDriftVelocities.FindOrAdd(Pawn);
        }
    const double Damping = FMath::Max(0.1f, EnemyPullDamping);
    const double Decay = FMath::Exp(-Damping * Dt);
    for (auto It = EnemyDriftVelocities.CreateIterator(); It; ++It)
    {
        APawn* Pawn = It.Key().Get();
        ACharacter* Character = Cast<ACharacter>(Pawn);
        IDamageableInterface* Receiver = Cast<IDamageableInterface>(Pawn);
        if (!IsValid(Character) || (Receiver && Receiver->IsDead()) || !IsPrimaryVolume(Character->GetActorLocation()))
        { It.RemoveCurrent(); continue; }
        UCharacterMovementComponent* CMC = Character->GetCharacterMovement();
        UMovementComponent* Move = CMC;
        if (!IsValid(CMC) || !IsValid(Move->UpdatedComponent) || CMC->MovementMode == MOVE_None ||
            Character->GetCapsuleComponent()->IsSimulatingPhysics()) { It.RemoveCurrent(); continue; }
        const FVector Accel = bHasPull ? GetPullAccelerationAt(Character->GetActorLocation(), Character) : FVector::ZeroVector;
        FVector& Drift = It.Value();
        Drift = (Drift * Decay + Accel * ((1.0 - Decay) / Damping)).GetClampedToMaxSize(FMath::Max(0.f, EnemyMaxPullSpeed));
        if (Drift.IsNearlyZero(0.5) && Accel.IsNearlyZero(0.5)) { It.RemoveCurrent(); continue; }
        const FVector Delta = Drift * Dt;
        FHitResult Hit;
        Move->SafeMoveUpdatedComponent(Delta, Move->UpdatedComponent->GetComponentQuat(), true, Hit);
        if (Hit.IsValidBlockingHit() && IsValid(Move->UpdatedComponent))
        {
            Move->SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, false);
            const double Into = FVector::DotProduct(Drift, Hit.Normal);
            if (Into < 0.0) Drift -= Hit.Normal * Into;
        }
    }
    if (!bHasPull) return;

    const auto Bodies = PhysicsCandidates.Array();
    for (const auto& Entry : Bodies)
    {
        UPrimitiveComponent* Body = Entry.Get();
        if (!IsValid(Body) || !Body->IsAnySimulatingPhysics() || !IsValid(Body->GetOwner()) || !Body->GetOwner()->HasAuthority()) continue;
        const FVector Position = Body->IsSimulatingPhysics() ? Body->GetCenterOfMass() : Body->Bounds.Origin;
        if (!IsPrimaryVolume(Position)) continue;
        FVector Accel = GetPullAccelerationAt(Position, Body->GetOwner()).GetClampedToMaxSize(FMath::Max(0.f, MaxPhysicsPullAcceleration));
        if (Accel.IsNearlyZero()) continue;
        const FVector Direction = Accel.GetSafeNormal();
        const double AlongSpeed = FVector::DotProduct(Body->GetPhysicsLinearVelocity(), Direction);
        // Stop adding acceleration when the outward speed cap is reached; never
        // forcibly remove existing momentum from other gameplay systems.
        if (MaxPhysicsOutflowSpeed > 0.f)
            Accel = Accel.GetClampedToMaxSize(FMath::Max(0.0, (MaxPhysicsOutflowSpeed - AlongSpeed) / Dt));
        if (Accel.IsNearlyZero()) continue;
        if (USkeletalMeshComponent* Skeletal = Cast<USkeletalMeshComponent>(Body))
        {
            if (Skeletal->GetNumBones() > 0)
                Skeletal->AddForceToAllBodiesBelow(Accel, Skeletal->GetBoneName(0), true, true);
        }
        else if (Body->IsSimulatingPhysics())
            Body->AddForce(Accel, NAME_None, true); // acceleration change; no extra * Dt
    }
}
