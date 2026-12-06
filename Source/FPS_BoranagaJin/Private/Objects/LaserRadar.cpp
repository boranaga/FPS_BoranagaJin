#include "Objects/LaserRadar.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Objects/Siren.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "CollisionQueryParams.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"
#include "DrawDebugHelpers.h"

namespace
{
    constexpr int32 HardRayLimit = 512;
    constexpr float MaxAngle = 80.f;

    double FiniteOr(double Value, double Fallback)
    {
        return FMath::IsFinite(Value) ? Value : Fallback;
    }

    double NonNegative(double Value, double Fallback = 0.0)
    {
        return FMath::Max(0.0, FiniteOr(Value, Fallback));
    }

    FVector2D SanitizeUV(const FVector2D& UV)
    {
        return FVector2D(FMath::Clamp(FiniteOr(UV.X, 0.0), -1.0, 1.0),
            FMath::Clamp(FiniteOr(UV.Y, 0.0), -1.0, 1.0));
    }

    void ConfigureInstances(UInstancedStaticMeshComponent* Component, USceneComponent* Parent)
    {
        Component->SetupAttachment(Parent);
        Component->SetMobility(EComponentMobility::Movable);
        // World-space instances should not inherit the housing's non-uniform scale.
        Component->SetAbsolute(true, true, true);
        Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Component->SetGenerateOverlapEvents(false);
        Component->SetCanEverAffectNavigation(false);
        Component->SetCastShadow(false);
        Component->SetVisibility(false);
    }

    void ApplyInstanceTransforms(UInstancedStaticMeshComponent* Component,
        const TArray<FTransform>& Transforms, bool bVisible)
    {
        if (!IsValid(Component)) { return; }
        if (!bVisible || !Component->GetStaticMesh() || Transforms.IsEmpty())
        {
            Component->SetVisibility(false);
            return;
        }
        // Allocate only when the pattern changes, not for every trace result.
        if (Component->GetInstanceCount() != Transforms.Num())
        {
            Component->ClearInstances();
            for (const FTransform& Transform : Transforms)
            {
                Component->AddInstance(Transform, true);
            }
        }
        else
        {
            Component->BatchUpdateInstancesTransforms(0, Transforms, true, true, true);
        }
        Component->SetVisibility(true);
    }

    // Native engine Cylinder/Sphere meshes are centered and aligned along local Z.
    FVector GetMeshHalfExtent(const UInstancedStaticMeshComponent* Component)
    {
        if (Component && Component->GetStaticMesh())
        {
            const FVector E = Component->GetStaticMesh()->GetBounds().BoxExtent;
            return FVector(FMath::Max(E.X, 0.01), FMath::Max(E.Y, 0.01), FMath::Max(E.Z, 0.01));
        }
        return FVector(50.0);
    }

    bool IsLivingPlayer(ACharacterPlayer* Player)
    {
        return IsValid(Player) && Player->IsPlayerControlled() && !Player->IsDead() &&
            IsValid(Player->GetCapsuleComponent());
    }
}

ALaserRadar::ALaserRadar()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.TickGroup = TG_PostPhysics;

    AimBase = CreateDefaultSubobject<USceneComponent>(TEXT("AimBase"));
    AimBase->SetupAttachment(IntactMesh);
    AimBase->SetMobility(EComponentMobility::Movable);
    // A downward-facing installation by default; change in the BP viewport.
    AimBase->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));
    AimBase->SetRelativeLocation(FVector(0.f, 0.f, -10.f));

    LaserPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LaserPivot"));
    LaserPivot->SetupAttachment(AimBase);
    LaserPivot->SetMobility(EComponentMobility::Movable);

    BeamInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("BeamInstances"));
    SurfaceInstances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("SurfaceInstances"));
    ConfigureInstances(BeamInstances.Get(), SceneRoot);
    ConfigureInstances(SurfaceInstances.Get(), SceneRoot);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    if (Cylinder.Succeeded()) { BeamInstances->SetStaticMesh(Cylinder.Object); }
    if (Sphere.Succeeded()) { SurfaceInstances->SetStaticMesh(Sphere.Object); }
}

void ALaserRadar::BeginPlay()
{
    Super::BeginPlay();
    bRuntimeReady = true;
    BuildPattern();
    SetupVisualMaterial();
    ResetRuntime(false);
    SetActorTickEnabled(HasAuthority() && IsRadarEnabled());
}

void ALaserRadar::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bRuntimeReady = false;
    bStopping = true;
    SetActorTickEnabled(false);
    SetFocus(nullptr, false);
    HideVisuals();
    Super::EndPlay(EndPlayReason);
}

void ALaserRadar::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
    Super::BreakObject(HitLocation, HitDirection);
    if (bDestroyed)
    {
        SetActorTickEnabled(false);
        ResetRuntime(false);
    }
}

void ALaserRadar::RestoreDestructibleObject()
{
    Super::RestoreDestructibleObject();
    if (bRuntimeReady)
    {
        ResetRuntime(true);
        SetActorTickEnabled(HasAuthority() && IsRadarEnabled());
    }
}

void ALaserRadar::OnAfterLoad()
{
    Super::OnAfterLoad();
    if (bRuntimeReady)
    {
        // The parent restores durability and destroyed meshes. Reacquire a player
        // from the live world, never deserialize a stale player/siren reference.
        ResetRuntime(false);
        SetActorTickEnabled(HasAuthority() && IsRadarEnabled());
    }
}

ACharacterPlayer* ALaserRadar::GetFocusedPlayer() const
{
    return HasPlayerFocus() ? FocusedPlayer.Get() : nullptr;
}

void ALaserRadar::SetRadarEnabled(bool bEnabled)
{
    if (!HasAuthority() || bStopping) { return; }
    if (bRadarEnabled == bEnabled) { return; }
    bRadarEnabled = bEnabled;
    if (!bRuntimeReady) { return; }
    ResetRuntime(false);
    SetActorTickEnabled(IsRadarEnabled());
}

void ALaserRadar::RefreshRadarConfiguration()
{
    if (!HasAuthority() || !bRuntimeReady || bStopping) { return; }
    BuildPattern();
    SetupVisualMaterial();
    ResetRuntime(true);
    SetActorTickEnabled(IsRadarEnabled());
}

void ALaserRadar::ResetRuntime(bool bResetScan)
{
    TGuardValue<bool> Guard(bStopping, true);
    SetFocus(nullptr);
    UpdateAccumulator = 0.f;
    LostSightTime = 0.f;
    bReturningToScan = false;
    if (bResetScan || !FMath::IsFinite(ScanElapsed) || ScanElapsed < 0.f) { ScanElapsed = 0.f; }
    CurrentAim = EvaluateScan(0.f);
    ApplyAim();
    HideVisuals();
    RayResults.Reset();
}

void ALaserRadar::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bRuntimeReady || !HasAuthority() || !IsRadarEnabled())
    {
        SetActorTickEnabled(false);
        ResetRuntime(false);
        return;
    }
    if (!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) { return; }
    UpdateAccumulator += DeltaSeconds;
    const float Interval = static_cast<float>(FMath::Clamp(NonNegative(UpdateInterval), 0.0, 0.25));
    if (UpdateAccumulator < Interval) { return; }
    const float Dt = UpdateAccumulator;
    UpdateAccumulator = 0.f;
    UpdateRadar(Dt);
}

void ALaserRadar::BuildPattern()
{
    PatternDirections.Reset();
    TArray<FLaserRadarStroke> Strokes;
    TArray<FVector2D> Points;
    const int32 TotalBudget = FMath::Clamp(MaxRays, 1, HardRayLimit);
    const int32 Budget = FMath::Max(1, TotalBudget - (bShowCenterBeamWhenFocused ? 1 : 0));
    const int32 Samples = FMath::Clamp(SamplesPerStroke, 2, 256);
    auto AddStroke = [&Strokes](double X0, double Y0, double X1, double Y1)
    {
        FLaserRadarStroke& Stroke = Strokes.AddDefaulted_GetRef();
        Stroke.Start = FVector2D(X0, Y0);
        Stroke.End = FVector2D(X1, Y1);
    };
    auto AddRect = [&AddStroke]()
    {
        AddStroke(-1,-1,1,-1); AddStroke(1,-1,1,1);
        AddStroke(1,1,-1,1); AddStroke(-1,1,-1,-1);
    };

    switch (Pattern)
    {
        case ELaserRadarPattern::SingleBeam:
            Points.Add(FVector2D::ZeroVector);
            break;
        case ELaserRadarPattern::HorizontalLine:
            AddStroke(-1,0,1,0);
            break;
        case ELaserRadarPattern::VerticalLine:
            AddStroke(0,-1,0,1);
            break;
        case ELaserRadarPattern::Cross:
            AddStroke(-1,0,1,0); AddStroke(0,-1,0,1);
            break;
        case ELaserRadarPattern::Grid:
        {
            const int32 Lines = FMath::Clamp(GridLinesPerAxis, 2, 16);
            for (int32 I = 0; I < Lines; ++I)
            {
                const double T = -1.0 + 2.0 * I / (Lines - 1);
                AddStroke(-1,T,1,T); AddStroke(T,-1,T,1);
            }
            break;
        }
        case ELaserRadarPattern::Circle:
        {
            const int32 Count = FMath::Min(Budget, FMath::Max(12, Samples * 2));
            for (int32 I = 0; I < Count; ++I)
            {
                const double A = 2.0 * PI * I / Count;
                Points.Emplace(FMath::Cos(A), FMath::Sin(A));
            }
            break;
        }
        case ELaserRadarPattern::Rectangle:
            AddRect();
            break;
        case ELaserRadarPattern::FilledCircle:
        case ELaserRadarPattern::FilledRectangle:
        {
            const int32 Rows = FMath::Clamp(FillRows, 2, 32);
            for (int32 I = 0; I < Rows; ++I)
            {
                const double Y = -1.0 + 2.0 * I / (Rows - 1);
                const double X = Pattern == ELaserRadarPattern::FilledCircle
                    ? FMath::Sqrt(FMath::Max(0.0, 1.0 - Y*Y)) : 1.0;
                AddStroke(-X,Y,X,Y);
            }
            break;
        }
        case ELaserRadarPattern::Custom:
            Points = CustomPoints;
            Strokes = CustomStrokes;
            break;
        default:
            Points.Add(FVector2D::ZeroVector);
            break;
    }

    // Distribute the ray budget across the whole shape, instead of truncating
    // the final lines of a grid. If both are supplied, custom points take priority.
    TArray<FVector2D> UVs;
    UVs.Reserve(Budget);
    const int32 PointCount = FMath::Min(Budget, Points.Num());
    for (int32 I = 0; I < PointCount; ++I)
    {
        const int32 Index = PointCount == 1 ? Points.Num()/2 :
            static_cast<int32>(static_cast<int64>(I) * (Points.Num()-1) / (PointCount-1));
        UVs.Add(SanitizeUV(Points[Index]));
    }
    const int32 Remaining = Budget - UVs.Num();
    const int32 StrokeCount = FMath::Min(Strokes.Num(), Remaining);
    for (int32 I = 0; I < StrokeCount; ++I)
    {
        const int32 Index = StrokeCount == 1 ? Strokes.Num()/2 :
            static_cast<int32>(static_cast<int64>(I) * (Strokes.Num()-1) / (StrokeCount-1));
        const int32 Count = FMath::Min(Samples, Remaining / StrokeCount + (I < Remaining % StrokeCount ? 1 : 0));
        const FVector2D A = SanitizeUV(Strokes[Index].Start);
        const FVector2D B = SanitizeUV(Strokes[Index].End);
        for (int32 J = 0; J < Count; ++J)
        {
            const double T = Count == 1 ? 0.5 : static_cast<double>(J)/(Count-1);
            UVs.Add(FMath::Lerp(A,B,T));
        }
    }
    if (UVs.IsEmpty()) { UVs.Add(FVector2D::ZeroVector); }

    const double H = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FiniteOr(HorizontalHalfAngle,15.0),0.0,static_cast<double>(MaxAngle))));
    const double V = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FiniteOr(VerticalHalfAngle,10.0),0.0,static_cast<double>(MaxAngle))));
    const double R = FMath::DegreesToRadians(FMath::Fmod(FiniteOr(PatternRotationDegrees,0.0),360.0));
    const double C = FMath::Cos(R), S = FMath::Sin(R);
    for (const FVector2D& UV : UVs)
    {
        const double Y = H * UV.X, Z = V * UV.Y;
        // Rotate on the projection plane, then construct the ray (+X forward).
        PatternDirections.AddUnique(FVector(1.0, C*Y-S*Z, S*Y+C*Z).GetSafeNormal());
    }
    RayResults.Reserve(TotalBudget);
    BeamTransforms.Reserve(TotalBudget);
    SurfaceTransforms.Reserve(TotalBudget);
}

FVector2D ALaserRadar::ClampAim(const FVector2D& Angles) const
{
    const double A = FMath::Clamp(FiniteOr(MinAimAngles.X,-75.0),-180.0,180.0);
    const double B = FMath::Clamp(FiniteOr(MaxAimAngles.X,75.0),-180.0,180.0);
    const double C = FMath::Clamp(FiniteOr(MinAimAngles.Y,-45.0),-89.0,89.0);
    const double D = FMath::Clamp(FiniteOr(MaxAimAngles.Y,45.0),-89.0,89.0);
    return FVector2D(FMath::Clamp(FiniteOr(Angles.X,0.0), FMath::Min(A,B), FMath::Max(A,B)),
        FMath::Clamp(FiniteOr(Angles.Y,0.0), FMath::Min(C,D), FMath::Max(C,D)));
}

FVector2D ALaserRadar::EvaluateScan(float Dt)
{
    const FVector2D A = ClampAim(ScanStartAngles);
    const FVector2D B = ClampAim(ScanEndAngles);
    const double Length = (B-A).Size();
    const double Speed = NonNegative(ScanSpeed);
    if (Motion == ELaserRadarMotion::Fixed || Length <= UE_SMALL_NUMBER || Speed <= UE_SMALL_NUMBER)
    {
        ScanElapsed = 0.f;
        return A;
    }
    const double Travel = Length/Speed;
    const double HoldA = NonNegative(StartHoldSeconds);
    const double HoldB = NonNegative(EndHoldSeconds);
    const double Cycle = HoldA + Travel + HoldB + (Motion == ELaserRadarMotion::PingPong ? Travel : 0.0);
    double T = FMath::Fmod(NonNegative(ScanElapsed) + NonNegative(Dt), Cycle);
    ScanElapsed = static_cast<float>(T);
    if (T <= HoldA) { return A; }
    T -= HoldA;
    if (T < Travel) { return FMath::Lerp(A,B,T/Travel); }
    T -= Travel;
    if (T <= HoldB || Motion == ELaserRadarMotion::Loop) { return B; }
    return FMath::Lerp(B,A,FMath::Clamp((T-HoldB)/Travel,0.0,1.0));
}

FVector2D ALaserRadar::StepAim(const FVector2D& From, const FVector2D& To, float MaxDelta) const
{
    FVector2D Delta = To - From;
    const bool bFullYaw = ClampAim(FVector2D(-180.0,0.0)).X <= -180.0 &&
        ClampAim(FVector2D(180.0,0.0)).X >= 180.0;
    if (bFullYaw) { Delta.X = FRotator::NormalizeAxis(Delta.X); }
    const double Length = Delta.Size();
    const double Step = NonNegative(MaxDelta);
    if (Length <= Step || Length <= UE_SMALL_NUMBER) { return To; }
    FVector2D Next = From + Delta * (Step/Length);
    if (bFullYaw) { Next.X = FRotator::NormalizeAxis(Next.X); }
    return ClampAim(Next);
}

void ALaserRadar::UpdateScanAim(float Dt)
{
    if (bReturningToScan)
    {
        const FVector2D Goal = EvaluateScan(0.f);
        const double ReturnSpeed = FMath::Max(1.0, NonNegative(ScanSpeed,35.0));
        CurrentAim = StepAim(CurrentAim, Goal, static_cast<float>(ReturnSpeed * Dt));
        if (CurrentAim.Equals(Goal, 0.001)) { bReturningToScan = false; }
    }
    else
    {
        CurrentAim = EvaluateScan(Dt);
    }
}

void ALaserRadar::ApplyAim()
{
    if (IsValid(LaserPivot))
    {
        const FVector2D Angles = ClampAim(CurrentAim);
        LaserPivot->SetRelativeRotation(FRotator(Angles.Y, Angles.X, 0.0));
    }
}

void ALaserRadar::GatherPlayers(TArray<ACharacterPlayer*>& OutPlayers, FCollisionQueryParams& Query) const
{
    UWorld* World = GetWorld();
    if (!World) { return; }
    for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
    {
        APlayerController* PC = It->Get();
        ACharacterPlayer* Player = IsValid(PC) ? Cast<ACharacterPlayer>(PC->GetPawn()) : nullptr;
        if (!IsLivingPlayer(Player)) { continue; }
        OutPlayers.AddUnique(Player);
        // Trace the world independently of the player's collision channel.
        // Keep projection marks on walls/floors even when the player crosses a ray.
        Query.AddIgnoredActor(Player);
        TArray<AActor*> Attached;
        Player->GetAttachedActors(Attached, true, true);
        Query.AddIgnoredActors(Attached);
    }
    for (AActor* Actor : IgnoredOccluders)
    {
        if (IsValid(Actor)) { Query.AddIgnoredActor(Actor); }
    }
}

bool ALaserRadar::GetTrackingAim(ACharacterPlayer* Player, FVector2D& OutAim, FVector& OutPoint) const
{
    if (!IsLivingPlayer(Player) || !IsValid(AimBase) || !IsValid(LaserPivot)) { return false; }
    OutPoint = Player->GetCapsuleComponent()->GetComponentLocation();
    const FVector Delta = OutPoint - LaserPivot->GetComponentLocation();
    const double Range = FMath::Max(1.0, FiniteOr(LaserRange,1800.0));
    if (Delta.ContainsNaN() || Delta.IsNearlyZero() || Delta.SizeSquared() > FMath::Square(Range)) { return false; }
    const FVector Local = AimBase->GetComponentQuat().UnrotateVector(Delta);
    const FRotator Rot = Local.Rotation();
    OutAim = FVector2D(Rot.Yaw, Rot.Pitch);
    // Do not keep a lock by simply clamping an unreachable player to a limit.
    const FVector2D Clamped = ClampAim(OutAim);
    return Clamped.Equals(OutAim, 0.001);
}

bool ALaserRadar::HasClearSight(const FVector& Point, const FCollisionQueryParams& Query) const
{
    UWorld* World = GetWorld();
    if (!World || !IsValid(LaserPivot)) { return false; }
    FHitResult Hit;
    return !World->LineTraceSingleByChannel(Hit, LaserPivot->GetComponentLocation(), Point, OcclusionChannel.GetValue(), Query);
}

void ALaserRadar::TracePattern(const FCollisionQueryParams& Query)
{
    RayResults.Reset();
    UWorld* World = GetWorld();
    if (!World || !IsValid(LaserPivot)) { return; }
    const FVector Origin = LaserPivot->GetComponentLocation();
    const FQuat Rotation = LaserPivot->GetComponentQuat();
    const double Range = FMath::Max(1.0, FiniteOr(LaserRange,1800.0));
    const int32 Budget = FMath::Clamp(MaxRays, 1, HardRayLimit);
    auto Trace = [&](const FVector& LocalDirection)
    {
        if (RayResults.Num() >= Budget) { return; }
        FRayResult& Ray = RayResults.AddDefaulted_GetRef();
        Ray.End = Origin + Rotation.RotateVector(LocalDirection) * Range;
        FHitResult Hit;
        if (World->LineTraceSingleByChannel(Hit, Origin, Ray.End, OcclusionChannel.GetValue(), Query))
        {
            Ray.bHit = true;
            Ray.End = Hit.ImpactPoint;
            Ray.Normal = Hit.ImpactNormal.GetSafeNormal();
            if (Hit.bStartPenetrating || Ray.Normal.IsNearlyZero()) { Ray.End = Origin; Ray.bHit = false; }
        }
    };
    // Center beam first, so it is never dropped when MaxRays == 1.
    const bool bCenter = HasPlayerFocus() && bShowCenterBeamWhenFocused;
    if (bCenter) { Trace(FVector::ForwardVector); }
    for (const FVector& Direction : PatternDirections)
    {
        if (bCenter && Direction.Equals(FVector::ForwardVector, 0.00001)) { continue; }
        Trace(Direction);
    }
}

ACharacterPlayer* ALaserRadar::FindDetectedPlayer(const TArray<ACharacterPlayer*>& Players,
    const FCollisionQueryParams& Query) const
{
    if (!IsValid(LaserPivot)) { return nullptr; }
    const FVector Origin = LaserPivot->GetComponentLocation();
    ACharacterPlayer* Best = nullptr;
    double BestDistSq = TNumericLimits<double>::Max();
    for (ACharacterPlayer* Player : Players)
    {
        FVector2D Aim;
        FVector Point;
        if (!GetTrackingAim(Player, Aim, Point)) { continue; }
        const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
        const double Radius = Capsule->GetScaledCapsuleRadius();
        const double HalfSegment = FMath::Max(0.0, static_cast<double>(Capsule->GetScaledCapsuleHalfHeight()) - Radius);
        const FVector Axis = Capsule->GetUpVector() * HalfSegment;
        const double MaxDistSq = FMath::Square(Radius + NonNegative(DetectionRadius));
        const double CandidateDistSq = FVector::DistSquared(Origin, Point);
        if (CandidateDistSq >= BestDistSq) { continue; }
        bool bIntersects = false;
        for (const FRayResult& Ray : RayResults)
        {
            if (Ray.End.Equals(Origin, 0.01)) { continue; }
            FVector OnRay, OnCapsuleAxis;
            FMath::SegmentDistToSegmentSafe(Origin, Ray.End, Point-Axis, Point+Axis, OnRay, OnCapsuleAxis);
            if (FVector::DistSquared(OnRay, OnCapsuleAxis) <= MaxDistSq)
            {
                bIntersects = true;
                break;
            }
        }
        // A final unobstructed center sight check prevents near-wall false positives
        // from the capsule's radius extending beyond a blocked ray endpoint.
        if (bIntersects && HasClearSight(Point, Query))
        {
            Best = Player;
            BestDistSq = CandidateDistSq;
        }
    }
    return Best;
}

void ALaserRadar::UpdateRadar(float Dt)
{
    if (!GetWorld() || !IsValid(AimBase) || !IsValid(LaserPivot)) { ResetRuntime(false); return; }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LaserRadarWorld), bTraceComplex, this);
    TArray<ACharacterPlayer*> Players;
    GatherPlayers(Players, Query);

    if (bHasFocus)
    {
        FVector2D Aim;
        FVector Point;
        if (!GetTrackingAim(FocusedPlayer.Get(), Aim, Point))
        {
            SetFocus(nullptr); // range/limit/death: release immediately
        }
        else if (HasClearSight(Point, Query))
        {
            LostSightTime = 0.f;
            CurrentAim = StepAim(CurrentAim, Aim, static_cast<float>(NonNegative(TrackingSpeed) * Dt));
        }
        else
        {
            LostSightTime += Dt;
            // Hold the last visible pose; do not track the hidden player's movement.
            if (LostSightTime >= NonNegative(LostSightGraceSeconds)) { SetFocus(nullptr); }
        }
    }
    if (!IsRadarEnabled() || !bRuntimeReady || bStopping) { return; }
    if (!bHasFocus) { UpdateScanAim(Dt); }
    ApplyAim();
    TracePattern(Query);

    if (!bHasFocus)
    {
        if (ACharacterPlayer* Detected = FindDetectedPlayer(Players, Query))
        {
            SetFocus(Detected);
            if (!IsRadarEnabled() || !bRuntimeReady || bStopping) { return; }
            if (HasPlayerFocus() && bShowCenterBeamWhenFocused) { TracePattern(Query); }
        }
    }
    if (bHasFocus) { SyncSirenRequests(); }
    UpdateVisuals(LaserPivot->GetComponentLocation());
}

void ALaserRadar::SetFocus(ACharacterPlayer* Player, bool bNotify)
{
    if (Player && (bStopping || !IsRadarEnabled() || !IsLivingPlayer(Player))) { return; }
    const bool bNewFocus = IsValid(Player);
    if (bHasFocus == bNewFocus && FocusedPlayer.Get() == Player)
    {
        if (!bNewFocus) { ReleaseSirenRequests(); }
        return;
    }
    ACharacterPlayer* Previous = FocusedPlayer.Get();
    const bool bWasFocused = bHasFocus;
    bHasFocus = bNewFocus;
    FocusedPlayer = Player;
    LostSightTime = 0.f;
    bReturningToScan = !bHasFocus && bWasFocused;
    UpdateVisualColor();
    if (bHasFocus) { SyncSirenRequests(); }
    else { ReleaseSirenRequests(); }
    if (bNotify && bRuntimeReady)
    {
        OnFocusChanged.Broadcast(bHasFocus ? Player : Previous, bHasFocus);
    }
}

void ALaserRadar::SyncSirenRequests()
{
    if (!HasAuthority() || !HasPlayerFocus() || !IsRadarEnabled()) { ReleaseSirenRequests(); return; }
    TSet<TWeakObjectPtr<ASiren>> Desired;
    for (ASiren* Siren : TargetSirens)
    {
        if (IsValid(Siren) && Siren->GetWorld() == GetWorld()) { Desired.Add(TWeakObjectPtr<ASiren>(Siren)); }
    }
    for (auto It = RequestedSirens.CreateIterator(); It; ++It)
    {
        if (!Desired.Contains(*It))
        {
            if (ASiren* Siren = It->Get()) { Siren->SetTriggerActive(this, false); }
            It.RemoveCurrent();
        }
    }
    for (const TWeakObjectPtr<ASiren>& Entry : Desired)
    {
        if (!RequestedSirens.Contains(Entry))
        {
            if (ASiren* Siren = Entry.Get())
            {
                Siren->SetTriggerActive(this, true);
                RequestedSirens.Add(Entry);
            }
        }
    }
}

void ALaserRadar::ReleaseSirenRequests()
{
    for (const TWeakObjectPtr<ASiren>& Entry : RequestedSirens)
    {
        if (ASiren* Siren = Entry.Get()) { Siren->SetTriggerActive(this, false); }
    }
    RequestedSirens.Reset();
}

void ALaserRadar::SetupVisualMaterial()
{
    if (GetNetMode() == NM_DedicatedServer) { return; }
    LaserMID = nullptr;
    UMaterialInterface* Parent = LaserMaterial.Get();
    if (!IsValid(Parent))
    {
        // Diagnostic fallback only: the engine's lit basic material may not expose
        // LaserColor/EmissiveStrength. Assign the supplied emissive material.
        if (BeamInstances->GetStaticMesh()) { Parent = BeamInstances->GetStaticMesh()->GetMaterial(0); }
        UE_LOG(LogTemp, Warning, TEXT("[LaserRadar] %s: assign M_LaserRadar to LaserMaterial for emissive colored beams."), *GetName());
    }
    if (IsValid(Parent))
    {
        LaserMID = UMaterialInstanceDynamic::Create(Parent, this);
        BeamInstances->SetMaterial(0, LaserMID.Get());
        SurfaceInstances->SetMaterial(0, LaserMID.Get());
    }
    else
    {
        BeamInstances->SetMaterial(0, nullptr);
        SurfaceInstances->SetMaterial(0, nullptr);
    }
    UpdateVisualColor();
}

void ALaserRadar::UpdateVisualColor()
{
    if (!IsValid(LaserMID)) { return; }
    const FLinearColor Color = bHasFocus ? FocusColor : ScanColor;
    LaserMID->SetVectorParameterValue(TEXT("LaserColor"), Color);
    LaserMID->SetScalarParameterValue(TEXT("EmissiveStrength"), static_cast<float>(NonNegative(EmissiveStrength,12.0)));
    // A convenience for basic-shape/material-instance alternatives.
    LaserMID->SetVectorParameterValue(TEXT("Color"), Color);
}

void ALaserRadar::HideVisuals()
{
    if (IsValid(BeamInstances)) { BeamInstances->SetVisibility(false); }
    if (IsValid(SurfaceInstances)) { SurfaceInstances->SetVisibility(false); }
}

void ALaserRadar::UpdateVisuals(const FVector& Origin)
{
    if (GetNetMode() == NM_DedicatedServer) { return; }
    BeamTransforms.Reset();
    SurfaceTransforms.Reset();
    const FVector BeamExtent = GetMeshHalfExtent(BeamInstances.Get());
    const FVector SurfaceExtent = GetMeshHalfExtent(SurfaceInstances.Get());
    const double BR = FMath::Max(0.1, FiniteOr(BeamRadius,3.0));
    const double SR = FMath::Max(0.1, FiniteOr(SurfaceMarkRadius,7.0));
    const double ST = FMath::Max(0.1, FiniteOr(SurfaceMarkThickness,0.6));
    const double Offset = NonNegative(SurfaceOffset,0.6);
    bool bAnyBeam = false, bAnySurface = false;
    const FTransform Hidden(FQuat::Identity, Origin, FVector::ZeroVector);
    for (const FRayResult& Ray : RayResults)
    {
        const FVector Delta = Ray.End - Origin;
        const double Length = Delta.Size();
        if (bShowBeams && Length > 0.01)
        {
            const FQuat Q = FRotationMatrix::MakeFromZ(Delta/Length).ToQuat();
            BeamTransforms.Emplace(Q, Origin + Delta*0.5,
                FVector(BR/BeamExtent.X, BR/BeamExtent.Y, Length/(2.0*BeamExtent.Z)));
            bAnyBeam = true;
        }
        else { BeamTransforms.Add(Hidden); }

        if (bShowSurfaceMarks && Ray.bHit && !Ray.Normal.IsNearlyZero())
        {
            // A thin emissive disc sits on the first blocking collision surface.
            const FQuat Q = FRotationMatrix::MakeFromZ(Ray.Normal).ToQuat();
            SurfaceTransforms.Emplace(Q, Ray.End + Ray.Normal * (Offset + ST*0.5),
                FVector(SR/SurfaceExtent.X, SR/SurfaceExtent.Y, ST/(2.0*SurfaceExtent.Z)));
            bAnySurface = true;
        }
        else { SurfaceTransforms.Add(Hidden); }

#if ENABLE_DRAW_DEBUG
        if (bDrawDebugRays)
        {
            DrawDebugLine(GetWorld(), Origin, Ray.End,
                (bHasFocus ? FocusColor : ScanColor).ToFColor(true), false,
                static_cast<float>(FMath::Max(0.0, NonNegative(UpdateInterval))), 0, 1.f);
        }
#endif
    }
    ApplyInstanceTransforms(BeamInstances.Get(), BeamTransforms, bAnyBeam);
    ApplyInstanceTransforms(SurfaceInstances.Get(), SurfaceTransforms, bAnySurface);
}
