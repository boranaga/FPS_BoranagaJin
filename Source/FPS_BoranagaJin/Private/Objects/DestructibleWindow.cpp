#include "Objects/DestructibleWindow.h"
#include "Objects/Atmosphere/OxygenVolume.h"
#include "Characters/DamageParams.h"
#include "Components/ArrowComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

ADestructibleWindow::ADestructibleWindow()
{
    bRepairable = true;
    RepairSettings = FRepairSettings(4.f, 1, 8.f, 2);
    // A pane that is gone cannot be put back. Holes can be sealed.
    RepairSettings.bCanRepairDestroyed = false;
    MaxHealth = 100.f;
    CurrentHealth = MaxHealth;
    bCanBurn = false;
    bCanIgniteFromDamage = false;
    bDestroyActorAfterBreak = false;
    bSynchronizeMeshTransforms = true;
    BrokenMeshLifeTime = 1.5f;
    bHideBrokenMeshAfterDelay = true;
    bFreezeFragmentsAfterSpread = false;
    bUseZeroGravityFracture = false;

    BreachPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("BreachPoint"));
    BreachPoint->SetupAttachment(RootComponent);
    BreachPoint->SetHiddenInGame(true);
    BreachPoint->SetCanEverAffectNavigation(false);
    IntactMesh->SetCollisionObjectType(ECC_WorldStatic);
    IntactMesh->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Block);
    IntactMesh->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Block);
    IntactMesh->SetCollisionResponseToChannel(ECC_GameTraceChannel6, ECR_Block);

    static ConstructorHelpers::FObjectFinder<UNiagaraSystem> LeakEffectFinder(
        TEXT("/Game/BORANAGA/Effect/Window/NS_WindowAirLeak.NS_WindowAirLeak"));
    if (LeakEffectFinder.Succeeded()) HoleLeakEffect = LeakEffectFinder.Object;
}

void ADestructibleWindow::PostActorCreated()
{
    Super::PostActorCreated();
    // The base constructor may assign a GUID to a class default object. New
    // placed/spawned instances must never inherit that same identity.
    if (!IsTemplate()) InstanceID = FGuid::NewGuid();
}

bool ADestructibleWindow::ShouldSimulateBrokenStaticMesh() const
{
    return IsValid(BrokenMesh) && BrokenMesh->GetStaticMesh() != nullptr;
}

void ADestructibleWindow::ConfigurePersistentBoundary()
{
    // Destruction removes the pane, never the ongoing leak source.
    bDestroyActorAfterBreak = false;
    SetLifeSpan(0.f);
    if (bIgnorePawnCollisionOnDebris)
    {
        const auto ConfigureDebris = [](UPrimitiveComponent* Debris)
        {
            if (!IsValid(Debris)) return;
            Debris->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
            Debris->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
            Debris->SetCollisionResponseToChannel(ECC_GameTraceChannel6, ECR_Ignore);
        };
        ConfigureDebris(BrokenMesh);
        ConfigureDebris(FracturedMesh.Get());
    }
}

void ADestructibleWindow::BeginPlay()
{
    ConfigurePersistentBoundary();
    Super::BeginPlay();
    RegisterWithVolume();
    RefreshHoleVisuals();
    if (HasAuthority() && IsValid(IntactMesh) &&
        IntactMesh->GetCollisionResponseToChannel(ECC_GameTraceChannel3) != ECR_Block)
        UE_LOG(LogTemp, Warning, TEXT("[Window] %s pane should block the PlayerProjectile channel (GameTraceChannel3)."), *GetName());
}

void ADestructibleWindow::EndPlay(const EEndPlayReason::Type Reason)
{
    ClearLeakEffects();
    UnregisterFromVolume();
    Super::EndPlay(Reason);
}

void ADestructibleWindow::SetTargetVolume(AOxygenVolume* NewVolume)
{
    if (!HasAuthority() || (IsValid(NewVolume) && NewVolume->GetWorld() != GetWorld())) return;
    UnregisterFromVolume();
    TargetVolume = NewVolume;
    if (HasActorBegunPlay()) RegisterWithVolume();
}

void ADestructibleWindow::RegisterWithVolume()
{
    if (!HasAuthority() || !IsValid(TargetVolume) || TargetVolume->GetWorld() != GetWorld()) return;
    TargetVolume->RegisterWindow(this);
    RegisteredVolume = TargetVolume.Get();
}

void ADestructibleWindow::UnregisterFromVolume()
{
    if (AOxygenVolume* Volume = RegisteredVolume.Get()) Volume->UnregisterWindow(this);
    RegisteredVolume.Reset();
}

float ADestructibleWindow::ReceiveDamage(const FDamageParams& DamageData)
{
    return ReceiveDamageInternal(DamageData, nullptr);
}

float ADestructibleWindow::ReceiveDamageAtHit(const FDamageParams& DamageData, const FHitResult& Hit)
{
    // A hit on the frame/debris must never fabricate a hole in the intact pane.
    if (!IsValid(IntactMesh) || Hit.GetComponent() != IntactMesh) return 0.f;
    return ReceiveDamageInternal(DamageData, &Hit);
}

bool ADestructibleWindow::ResolvePuncture(const FDamageParams& DamageData, const FHitResult* ExactHit, FHitResult& OutHit) const
{
    if (!IsValid(IntactMesh)) return false;
    const auto IsValidPaneHit = [this](const FHitResult& Hit)
    {
        return Hit.GetComponent() == IntactMesh && !Hit.bStartPenetrating &&
            !Hit.ImpactPoint.ContainsNaN() && !Hit.ImpactNormal.ContainsNaN() && !Hit.ImpactNormal.IsNearlyZero();
    };
    if (ExactHit && IsValidPaneHit(*ExactHit))
    {
        OutHit = *ExactHit;
        return true;
    }
    // Legacy damage callers may provide only ImpactPoint and direction. Recover
    // a real pane hit by tracing the component, not by assuming its actor origin.
    const FVector Point = DamageData.ImpactPoint;
    if (Point.ContainsNaN() || !IntactMesh->Bounds.GetBox().ExpandBy(5.0).IsInsideOrOn(Point)) return false;
    FVector Direction = DamageData.HitDirection.GetSafeNormal();
    if (Direction.IsNearlyZero()) Direction = DamageData.ImpulseDirection.GetSafeNormal();
    if (Direction.IsNearlyZero() && IsValid(DamageData.DamageCauser))
        Direction = (Point - DamageData.DamageCauser->GetActorLocation()).GetSafeNormal();
    if (Direction.IsNearlyZero() || Direction.ContainsNaN()) return false;
    const FVector A = Point - Direction * 15.0;
    const FVector B = Point + Direction * 15.0;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WindowPuncture), true);
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        Query.bTraceComplex = Pass == 0;
        if ((IntactMesh->LineTraceComponent(OutHit, A, B, Query) && IsValidPaneHit(OutHit) &&
             FVector::DistSquared(OutHit.ImpactPoint, Point) <= 25.0) ||
            (IntactMesh->LineTraceComponent(OutHit, B, A, Query) && IsValidPaneHit(OutHit) &&
             FVector::DistSquared(OutHit.ImpactPoint, Point) <= 25.0)) return true;
    }
    return false;
}

float ADestructibleWindow::ReceiveDamageInternal(const FDamageParams& DamageData, const FHitResult* ExactHit)
{
    UE_LOG(LogTemp, Error, TEXT("float ADestructibleWindow::ReceiveDamageInternal(const FDamageParams& DamageData, const FHitResult* ExactHit)"));

    if (!HasAuthority() || !CanBeDamagedByAI() || !FMath::IsFinite(DamageData.DamageAmount) || DamageData.DamageAmount <= 0.f)
        return 0.f;
    FDamageParams Actual = DamageData;
    FHitResult Puncture;
    const bool bPunctureType = Actual.DamageType == EGameDamageType::Bullet || Actual.DamageType == EGameDamageType::Melee;
    const bool bHasPuncture = bPunctureType && ResolvePuncture(DamageData, ExactHit, Puncture);
    if (bHasPuncture)
    {
        Actual.ImpactPoint = Puncture.ImpactPoint;
        if (Actual.HitDirection.IsNearlyZero()) Actual.HitDirection = -Puncture.ImpactNormal;
    }
    const float Applied = Super::ReceiveDamage(Actual); // parent durability reduction exactly once
    if (Applied > 0.f && !bDestroyed && bHasPuncture)
    {
        if (AddHole(Puncture.ImpactPoint)) RefreshHoleVisuals();
    }
    return Applied;
}

bool ADestructibleWindow::AddHole(const FVector& ImpactPoint)
{
    if (!IsValid(IntactMesh) || Holes.Num() >= FMath::Clamp(MaxHoles, 1, 16)) return false;
    const FVector LocalPoint = IntactMesh->GetComponentTransform().InverseTransformPosition(ImpactPoint);
    if (LocalPoint.ContainsNaN()) return false;
    for (const FWindowHole& Hole : Holes)
        if (FVector::DistSquared(Hole.LocalPosition, LocalPoint) <= FMath::Square(FMath::Max(0.f, HoleMergeDistance))) return false;
    FWindowHole& Hole = Holes.AddDefaulted_GetRef();
    Hole.LocalPosition = LocalPoint;
    Hole.LocalRadius = FMath::Max(0.1f, HoleRadius);
    return true;
}

void ADestructibleWindow::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
    if (!HasAuthority() || bDestroyed || !bIsDestructible) return;
    ConfigurePersistentBoundary();
    Super::BreakObject(HitLocation, HitDirection);
    // Do not keep a full-pane blocker when the glass is gone.
    if (IsValid(IntactMesh)) IntactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RefreshHoleVisuals();
}

void ADestructibleWindow::RestoreDestructibleObject()
{
    if (!HasAuthority()) return;
    ConfigurePersistentBoundary();
    Super::RestoreDestructibleObject();
    Holes.Reset();
    RefreshHoleVisuals();
    // Repair closes this leak; it does not magically refill the compartment.
}

bool ADestructibleWindow::HasRepairableDamage() const
{
    return !Holes.IsEmpty() || Super::HasRepairableDamage();
}

void ADestructibleWindow::HandleDamageRepaired()
{
    Super::HandleDamageRepaired();
    Holes.Reset();
    RefreshHoleVisuals();
}

FVector ADestructibleWindow::GetRepairPoint(const FVector& ViewLocation) const
{
    if (bDestroyed || Holes.IsEmpty() || !IsValid(IntactMesh)) return Super::GetRepairPoint(ViewLocation);
    FVector Best = FVector::ZeroVector;
    double BestDistance = MAX_dbl;
    for (const FWindowHole& Hole : Holes)
    {
        const FVector Point = IntactMesh->GetComponentTransform().TransformPosition(Hole.LocalPosition);
        const double Distance = FVector::DistSquared(Point, ViewLocation);
        if (Distance < BestDistance) { Best = Point; BestDistance = Distance; }
    }
    return Best;
}

float ADestructibleWindow::GetRepairViewRadius() const
{
    return FMath::Min(Super::GetRepairViewRadius(), 60.f);
}

void ADestructibleWindow::OnAfterLoad()
{
    ConfigurePersistentBoundary();
    Super::OnAfterLoad();
    Holes.RemoveAll([](const FWindowHole& Hole)
    {
        return Hole.LocalPosition.ContainsNaN() || !FMath::IsFinite(Hole.LocalRadius) || Hole.LocalRadius <= 0.f;
    });
    if (Holes.Num() > 16) Holes.SetNum(16);
    UnregisterFromVolume();
    RegisterWithVolume();
    RefreshHoleVisuals();
}

void ADestructibleWindow::RefreshHoleVisuals()
{
    if (GetNetMode() == NM_DedicatedServer) return;
    if (bUseHoleMaterialParameters && IsValid(IntactMesh))
    {
        if (HoleMaterials.Num() != IntactMesh->GetNumMaterials()) HoleMaterials.SetNum(IntactMesh->GetNumMaterials());
        for (int32 Slot = 0; Slot < HoleMaterials.Num(); ++Slot)
        {
            if (!IsValid(HoleMaterials[Slot]) || IntactMesh->GetMaterial(Slot) != HoleMaterials[Slot].Get())
                HoleMaterials[Slot] = IntactMesh->CreateDynamicMaterialInstance(Slot);
            UMaterialInstanceDynamic* MID = HoleMaterials[Slot].Get();
            if (!MID) continue;
            const int32 Count = bDestroyed ? 0 : FMath::Min(Holes.Num(), 16);
            MID->SetScalarParameterValue(TEXT("WindowHoleCount"), static_cast<float>(Count));
            for (int32 I = 0; I < 16; ++I)
            {
                const FLinearColor Value = I < Count
                    ? FLinearColor(Holes[I].LocalPosition.X, Holes[I].LocalPosition.Y, Holes[I].LocalPosition.Z, Holes[I].LocalRadius)
                    : FLinearColor(0.f, 0.f, 0.f, 0.f);
                MID->SetVectorParameterValue(FName(*FString::Printf(TEXT("WindowHole%d"), I)), Value);
            }
        }
    }
    RefreshLeakEffects();
    BP_OnWindowDamageStateChanged();
}

void ADestructibleWindow::RefreshLeakEffects()
{
    UWorld* World = GetWorld();
    const bool bWanted = World && World->IsGameWorld() && GetNetMode() != NM_DedicatedServer &&
        !bDestroyed && HoleLeakEffect && IsValid(IntactMesh) && IsValid(BreachPoint);
    const int32 Wanted = bWanted ? FMath::Min(Holes.Num(), 16) : 0;

    // Holes only append or reset, so existing effects keep their index and keep emitting without a restart.
    while (HoleLeakEffects.Num() > Wanted)
    {
        if (UNiagaraComponent* Old = HoleLeakEffects.Pop().Get()) Old->DestroyComponent();
    }
    if (Wanted == 0)
    {
        ClearLeakEffects();
        return;
    }

    const FTransform& MeshTransform = IntactMesh->GetComponentTransform();
    const FVector Out = BreachPoint->GetForwardVector();
    for (int32 I = 0; I < Wanted; ++I)
    {
        UNiagaraComponent* Effect = HoleLeakEffects.IsValidIndex(I) ? HoleLeakEffects[I].Get() : nullptr;
        if (!IsValid(Effect))
        {
            Effect = NewObject<UNiagaraComponent>(this);
            Effect->SetupAttachment(IntactMesh);
            Effect->SetAutoActivate(false);
            Effect->SetAsset(HoleLeakEffect);
            // Intake reaches ~-150 cm (room) and the plume ~+225 cm (space) in effect space.
            Effect->SetSystemFixedBounds(FBox(FVector(-170.0, -250.0, -250.0), FVector(400.0, 250.0, 250.0)));
            Effect->RegisterComponent();
            if (HoleLeakEffects.IsValidIndex(I)) HoleLeakEffects[I] = Effect;
            else HoleLeakEffects.Add(Effect);
        }
        const FVector HoleWorld = MeshTransform.TransformPosition(Holes[I].LocalPosition);
        Effect->SetWorldLocationAndRotation(ResolveLeakEffectLocation(HoleWorld, Out), Out.Rotation());
        Effect->SetVariableFloat(TEXT("User.HoleRadius"), Holes[I].LocalRadius * MeshTransform.GetMaximumAxisScale());
        Effect->SetVariableFloat(TEXT("User.JetHalfAngle"), LeakJetHalfAngle);
    }

    UpdateLeakEffectIntensity();
    if (!World->GetTimerManager().IsTimerActive(LeakEffectTimer))
    {
        World->GetTimerManager().SetTimer(LeakEffectTimer, this, &ADestructibleWindow::UpdateLeakEffectIntensity, 0.25f, true);
    }
}

void ADestructibleWindow::ClearLeakEffects()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(LeakEffectTimer);
    for (const TObjectPtr<UNiagaraComponent>& Effect : HoleLeakEffects)
    {
        if (IsValid(Effect)) Effect->DestroyComponent();
    }
    HoleLeakEffects.Reset();
}

void ADestructibleWindow::UpdateLeakEffectIntensity()
{
    // Without a volume nothing is simulated; still show the leak so a misconfigured window is visible.
    const AOxygenVolume* Volume = TargetVolume.Get();
    const float Pressure = IsValid(Volume) ? FMath::Clamp(Volume->GetPressureRatio(), 0.f, 1.f) : 1.f;
    const bool bVenting = Pressure > LeakEffectMinPressure;
    const float Speed = LeakJetSpeed * FMath::Sqrt(FMath::Max(Pressure, 0.f));
    const float Length = FMath::Clamp(LeakJetLength * (0.4f + 0.6f * Pressure), 1.f, 150.f);
    for (const TObjectPtr<UNiagaraComponent>& Effect : HoleLeakEffects)
    {
        if (!IsValid(Effect)) continue;
        if (!bVenting)
        {
            if (Effect->IsActive()) Effect->Deactivate(); // let the last streaks finish
            continue;
        }
        Effect->SetVariableFloat(TEXT("User.JetSpeed"), FMath::Max(1.f, Speed));
        Effect->SetVariableFloat(TEXT("User.JetLength"), Length);
        if (!Effect->IsActive()) Effect->Activate(true);
    }
}

FVector ADestructibleWindow::ResolveLeakEffectLocation(const FVector& HoleWorld, const FVector& OutDirection) const
{
    // Projectile sweeps hit the simple collision, which can sit well off the rendered glass
    // (SM_Win_Frame_A: 15 cm). Trace the render triangles along the breach axis and take the
    // closest surface so the streaks pass through the visible hole.
    if (!bSnapLeakEffectToPane || LeakEffectSnapDistance <= 0.f || !IsValid(IntactMesh)) return HoleWorld;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WindowLeakEffect), true);
    FVector Best = HoleWorld;
    double BestDistSq = TNumericLimits<double>::Max();
    const FVector Ends[2] = { HoleWorld - OutDirection * LeakEffectSnapDistance, HoleWorld + OutDirection * LeakEffectSnapDistance };
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        FHitResult Hit;
        if (IntactMesh->LineTraceComponent(Hit, Ends[Pass], Ends[1 - Pass], Query))
        {
            const double DistSq = FVector::DistSquared(Hit.ImpactPoint, HoleWorld);
            if (DistSq < BestDistSq)
            {
                BestDistSq = DistSq;
                Best = Hit.ImpactPoint;
            }
        }
    }
    return Best;
}

float ADestructibleWindow::GetLeakConductance() const
{
    if (bDestroyed) return FMath::Max(0.f, BrokenLeakConductance);
    return FMath::Max(0.f, HoleLeakConductance) * Holes.Num();
}

float ADestructibleWindow::GetExteriorQueryMargin() const
{
    return bDestroyed ? FMath::Max(0.f, ExteriorPullDistance) + FMath::Max(0.f, OpeningRadius) : 0.f;
}

FVector ADestructibleWindow::GetPullAcceleration(const FVector& Position, const AActor* Victim,
    float PressureRatio, bool bInsideRoom) const
{
    if (!bDestroyed || !IsValid(BreachPoint) || !GetWorld() || PressureRatio <= 0.f ||
        Position.ContainsNaN() || !IsValid(Victim)) return FVector::ZeroVector;
    const FVector Origin = BreachPoint->GetComponentLocation();
    const FVector Outward = BreachPoint->GetForwardVector();
    const FVector Offset = Position - Origin;
    const double Axial = FVector::DotProduct(Offset, Outward);
    const FVector Radial = Offset - Outward * Axial;
    const double Distance = Offset.Size();
    const double Range = FMath::Max(1.f, PullRange);
    if (Distance >= Range) return FVector::ZeroVector;

    // Only affect the assigned compartment and a short exit corridor.
    // On the outside, never attract a body BACK to the opening.
    if (Axial > 0.0)
    {
        if (ExteriorPullDistance <= 0.f || Axial >= ExteriorPullDistance || Radial.Size() > FMath::Max(1.f, OpeningRadius))
            return FVector::ZeroVector;
    }
    else if (!bInsideRoom) return FVector::ZeroVector;

    if (bCheckPullOcclusion)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(WindowPullOcclusion), false, this);
        Query.AddIgnoredActor(Victim);
        FHitResult Hit;
        // Aim at the center of the opening; the window's own debris is ignored.
        if (GetWorld()->LineTraceSingleByChannel(Hit, Position, Origin, PullOcclusionChannel, Query))
            return FVector::ZeroVector;
    }
    const double Near = FMath::Clamp(static_cast<double>(FullStrengthDistance), 1.0, Range);
    const double T = FMath::Clamp((Range - Distance) / FMath::Max(1.0, Range - Near), 0.0, 1.0);
    const double Falloff = T * T;
    const double ExitFade = Axial > 0.0 ? 1.0 - Axial / FMath::Max(1.f, ExteriorPullDistance) : 1.0;
    const FVector Direction = Axial > 0.0 ? Outward : (Origin + Outward * 75.0 - Position).GetSafeNormal();
    return Direction * (FMath::Max(0.f, MaxPullAcceleration) * FMath::Clamp(PressureRatio, 0.f, 1.f) * Falloff * ExitFade);
}
