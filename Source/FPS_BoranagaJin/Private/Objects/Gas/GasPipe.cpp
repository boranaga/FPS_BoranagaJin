#include "Objects/Gas/GasPipe.h"
#include "Objects/Room.h"
#include "Objects/Gas/GasJet.h"
#include "Objects/Gas/GasSystemSubsystem.h"
#include "Objects/FireAreaComponent.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Components/AudioComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AGasPipe::AGasPipe()
{
    bRepairable = true;
    RepairSettings = FRepairSettings(4.f, 1, 8.f, 2);
    MaxHealth = 300.f;
    CurrentHealth = MaxHealth;
    bCanBurn = false;
    bCanIgniteFromDamage = false;
    // The fixed pipe outlet remains alive even when the inherited mesh breaks.
    bDestroyActorAfterBreak = false;

    FireAreaComponent->SetVisibility(false);

    // Made by Tools/Gas/make_gas_sounds.py. Set here, so that every pipe Blueprint has them.
    static ConstructorHelpers::FObjectFinder<USoundBase> Flow(TEXT("/Game/BORANAGA/Sound/Gas/SW_Gas_Flow.SW_Gas_Flow"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Leak(TEXT("/Game/BORANAGA/Sound/Gas/SW_Gas_Leak.SW_Gas_Leak"));
    FlowLoopSound = Flow.Object;
    LeakLoopSound = Leak.Object;
}
void AGasPipe::BeginPlay()
{
    bDestroyActorAfterBreak = false;
    Super::BeginPlay();
    if (auto* S = GetWorld()->GetSubsystem<UGasSystemSubsystem>()) S->RegisterPipe(this);
    RebuildEffects();
}
void AGasPipe::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetWorld()) if (auto* S = GetWorld()->GetSubsystem<UGasSystemSubsystem>()) S->UnregisterPipe(this);
    ClearEffects();
    for (UAudioComponent* Loop : LeakSounds) EndLoop(Loop, 0.f);
    LeakSounds.Reset();
    EndLoop(FlowSound, 0.f);
    FlowSound = nullptr;
    Super::EndPlay(Reason);
}
void AGasPipe::OnBeforeSave() { Super::OnBeforeSave(); }
void AGasPipe::OnAfterLoad()
{
    bDestroyActorAfterBreak = false;
    Super::OnAfterLoad();
    SetLifeSpan(0.f);
    // Never serialize Niagara/audio/decal components or duplicate base health.
    Holes.RemoveAll([](const FGasPipeHole& H){return H.LocalPoint.ContainsNaN() || H.LocalNormal.ContainsNaN() || H.LocalNormal.IsNearlyZero();});
    RebuildEffects();
}
void AGasPipe::RestoreDestructibleObject()
{
    Super::RestoreDestructibleObject();
    Holes.Reset();
    RebuildEffects();
    // Existing room gas and valve state deliberately remain independent.
}
bool AGasPipe::HasRepairableDamage() const { return !Holes.IsEmpty() || Super::HasRepairableDamage(); }
void AGasPipe::HandleDamageRepaired()
{
    Super::HandleDamageRepaired();
    Holes.Reset();
    RebuildEffects();
}
bool AGasPipe::CanRepairNow(FText& OutReason) const
{
    if (bRepairNeedsSupplyOff && bGasSupplyEnabled)
    {
        OutReason = FText::FromString(TEXT("\uAC00\uC2A4 \uACF5\uAE09\uC744 \uBA3C\uC800 \uAEBC\uC57C \uD569\uB2C8\uB2E4"));
        return false;
    }
    return Super::CanRepairNow(OutReason);
}
FVector AGasPipe::GetRepairPoint(const FVector& ViewLocation) const
{
    if (bDestroyed || Holes.IsEmpty()) return Super::GetRepairPoint(ViewLocation);
    FVector Best = FVector::ZeroVector;
    double BestDistance = MAX_dbl;
    for (const FGasPipeHole& Hole : Holes)
    {
        FVector Point, Normal;
        GetWorldHole(Hole, Point, Normal);
        const double Distance = FVector::DistSquared(Point, ViewLocation);
        if (Distance < BestDistance) { Best = Point; BestDistance = Distance; }
    }
    return Best;
}
float AGasPipe::GetRepairViewRadius() const { return FMath::Min(Super::GetRepairViewRadius(), 60.f); }
void AGasPipe::SetGasSupplyEnabled(bool bEnabled)
{
    if (!HasAuthority() || bEnabled==bGasSupplyEnabled) return;
    bGasSupplyEnabled=bEnabled;
    RebuildEffects();
}
float AGasPipe::ReceiveDamage(const FDamageParams& Data) { return ReceiveDamageInternal(Data,nullptr); }
float AGasPipe::ReceiveDamageAtHit(const FDamageParams& Data, const FHitResult& Hit) { return ReceiveDamageInternal(Data,&Hit); }
float AGasPipe::ReceiveDamageInternal(const FDamageParams& Data, const FHitResult* ExactHit)
{
    if (!HasAuthority() || !CanBeDamagedByAI() || !FMath::IsFinite(Data.DamageAmount) || Data.DamageAmount<=0.f) return 0.f;
    FDamageParams Resolved=Data;
    FVector Point, Normal;
    const bool bPunctureType = Data.DamageType==EGameDamageType::Bullet || Data.DamageType==EGameDamageType::Melee;
    if (bPunctureType)
    {
        bool bValid = false;
        if (ExactHit && !ExactHit->bStartPenetrating && ExactHit->GetComponent()==IntactMesh && !ExactHit->ImpactPoint.ContainsNaN())
        {
            Point=ExactHit->ImpactPoint; Normal=ExactHit->ImpactNormal.GetSafeNormal(); bValid=!Normal.IsNearlyZero() && !Normal.ContainsNaN();
        }
        if (!bValid) bValid=ResolvePuncture(Data,Point,Normal);
        if (bValid)
        {
            Resolved.ImpactPoint=Point;
            if (Resolved.HitDirection.IsNearlyZero()) Resolved.HitDirection=-Normal;
            if (Data.DamageAmount>=MinimumPunctureDamage) AddHole(Point,Normal);
        }
    }
    const float Applied=Super::ReceiveDamage(Resolved);
    return Applied;
}
bool AGasPipe::ResolvePuncture(const FDamageParams& Data, FVector& Point, FVector& Normal) const
{
    if (!IsValid(IntactMesh) || Data.ImpactPoint.ContainsNaN()) return false;
    const FBox Bounds = IntactMesh->Bounds.GetBox().ExpandBy(5.f);
    FVector Direction=Data.HitDirection.GetSafeNormal();
    // Some existing projectile paths store the *outward normal* in ImpulseDirection.
    // Orient the probe toward the surface using the source position when available.
    if (Direction.IsNearlyZero()) Direction=Data.ImpulseDirection.GetSafeNormal();
    if (IsValid(Data.DamageCauser))
    {
        const FVector Incoming=(Data.ImpactPoint-Data.DamageCauser->GetActorLocation()).GetSafeNormal();
        if (Direction.IsNearlyZero()) Direction=Incoming;
        else if (FVector::DotProduct(Direction,Incoming)<0.f) Direction=-Direction;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(GasPipeImpact),true);
    FHitResult Hit;
    if (Bounds.IsInsideOrOn(Data.ImpactPoint) && !Direction.IsNearlyZero())
    {
        // Keep the incoming impact point exactly; trace only to recover the normal.
        const float Probe=12.f;
        if ((IntactMesh->LineTraceComponent(Hit,Data.ImpactPoint-Direction*Probe,Data.ImpactPoint+Direction*Probe,Params)
            && FVector::DistSquared(Hit.ImpactPoint,Data.ImpactPoint)<=FMath::Square(5.f)) ||
            (IntactMesh->LineTraceComponent(Hit,Data.ImpactPoint+Direction*Probe,Data.ImpactPoint-Direction*Probe,Params)
            && FVector::DistSquared(Hit.ImpactPoint,Data.ImpactPoint)<=FMath::Square(5.f)))
        { Point=Data.ImpactPoint; Normal=Hit.ImpactNormal.GetSafeNormal(); return !Normal.IsNearlyZero(); }
    }
    // Legacy melee callers often omit ImpactPoint entirely. Trace from attacker
    // toward the pipe; do not use the mesh center as the wound position.
    if (Data.DamageType==EGameDamageType::Melee && IsValid(Data.DamageCauser))
    {
        FVector Start=Data.DamageCauser->GetActorLocation();
        FRotator Rot; Data.DamageCauser->GetActorEyesViewPoint(Start,Rot);
        if (IntactMesh->LineTraceComponent(Hit,Start,IntactMesh->Bounds.Origin,Params))
        { Point=Hit.ImpactPoint; Normal=Hit.ImpactNormal.GetSafeNormal(); return !Normal.IsNearlyZero(); }
        Start=Data.DamageCauser->GetActorLocation();
        if (IntactMesh->LineTraceComponent(Hit,Start,IntactMesh->Bounds.Origin,Params))
        { Point=Hit.ImpactPoint; Normal=Hit.ImpactNormal.GetSafeNormal(); return !Normal.IsNearlyZero(); }
    }
    // Legacy projectile hits may use simple collision rather than complex collision.
    if (Bounds.IsInsideOrOn(Data.ImpactPoint) && !Direction.IsNearlyZero() && !Data.ImpactPoint.IsNearlyZero())
    { Point=Data.ImpactPoint; Normal=-Direction; return true; }
    return false;
}
void AGasPipe::GetWorldHole(const FGasPipeHole& Hole, FVector& Point, FVector& Normal) const
{
    const FTransform& T=IntactMesh->GetComponentTransform();
    Point=T.TransformPosition(Hole.LocalPoint);
    const FVector Scale=T.GetScale3D();
    const FVector SafeScale(FMath::IsNearlyZero(Scale.X)?1.0:Scale.X,FMath::IsNearlyZero(Scale.Y)?1.0:Scale.Y,FMath::IsNearlyZero(Scale.Z)?1.0:Scale.Z);
    Normal=T.TransformVectorNoScale(Hole.LocalNormal/SafeScale).GetSafeNormal();
}
bool AGasPipe::AddHole(const FVector& Point, const FVector& Normal)
{
    if (!IntactMesh || Point.ContainsNaN() || Normal.ContainsNaN() || Normal.IsNearlyZero()) return false;
    for (const auto& H : Holes)
    {
        FVector P,N; GetWorldHole(H,P,N);
        if (FVector::DistSquared(P,Point)<=FMath::Square(FMath::Max(0.f,HoleMergeDistance))) return false;
    }
    if (Holes.Num()>=FMath::Clamp(MaxHoles,1,32)) return false;
    const FTransform& T=IntactMesh->GetComponentTransform();
    FGasPipeHole H;
    H.LocalPoint=T.InverseTransformPosition(Point);
    H.LocalNormal=(T.InverseTransformVectorNoScale(Normal)*T.GetScale3D()).GetSafeNormal();
    H.OpenedAt=GetWorld()?GetWorld()->GetTimeSeconds():-BIG_NUMBER;
    Holes.Add(H);
    RebuildEffects();
    return true;
}
void AGasPipe::BreakObject(const FVector& Point, const FVector& Direction)
{
    if (bDestroyed) return;
    // For non-puncture destruction, create a stationary outlet on the pipe.
    if (Holes.IsEmpty() && IntactMesh)
    {
        FVector D=Direction.GetSafeNormal(); if (D.IsNearlyZero()) D=GetActorForwardVector();
        const FBox B=IntactMesh->Bounds.GetBox();
        const FVector Center=B.GetCenter();
        FHitResult Hit; FCollisionQueryParams Params(SCENE_QUERY_STAT(GasPipeBreak),true);
        if (IntactMesh->LineTraceComponent(Hit,Center-D*(B.GetExtent().Size()+20.f),Center,Params)) AddHole(Hit.ImpactPoint,Hit.ImpactNormal);
        else AddHole(B.IsInsideOrOn(Point)?Point:Center,-D);
    }
    bDestroyActorAfterBreak=false;
    Super::BreakObject(Point,Direction);
    SetLifeSpan(0.f);
    RebuildEffects();
}
void AGasPipe::ClearEffects()
{
    // Gas that is already out drifts away by itself. At EndPlay it goes with the actor.
    for (auto& C:Jets) if (IsValid(C)) { C->SetAutoDestroy(true); C->Deactivate(); }
    for (auto& C:Decals) if (IsValid(C)) C->DestroyComponent();
    Jets.Reset(); Decals.Reset();
}
UAudioComponent* AGasPipe::StartLoop(USoundBase* Sound, const FVector& Location, float Volume, float Pitch, float FadeSeconds)
{
    auto* Loop=NewObject<UAudioComponent>(this);
    Loop->SetupAttachment(SceneRoot); Loop->bAutoActivate=false; Loop->SetSound(Sound);
    Loop->SetPitchMultiplier(Pitch);
    Loop->RegisterComponent(); Loop->SetWorldLocation(Location);
    // Every loop starts somewhere else. Equal loops in step would add up to one loud, hollow sound.
    Loop->FadeIn(FadeSeconds,Volume,FMath::FRand()*9.f);
    return Loop;
}
void AGasPipe::EndLoop(UAudioComponent* Loop, float FadeSeconds)
{
    if (!IsValid(Loop)) return;
    if (FadeSeconds>0.f && Loop->IsPlaying()) { Loop->bAutoDestroy=true; Loop->FadeOut(FadeSeconds,0.f); }
    else { Loop->Stop(); Loop->DestroyComponent(); }
}
void AGasPipe::UpdateLeakSounds()
{
    const bool bAudible=GetWorld() && HasActorBegunPlay() && GetNetMode()!=NM_DedicatedServer && IntactMesh && SceneRoot && bGasSupplyEnabled && LeakLoopSound;
    const int32 Wanted=bAudible?Holes.Num():0;
    while (LeakSounds.Num()>Wanted) EndLoop(LeakSounds.Pop(),0.4f);
    for (int32 I=0; I<Wanted; ++I)
    {
        FVector P,N; GetWorldHole(Holes[I],P,N);
        P+=N*10.f; // Out of the pipe and of a wall close behind it
        if (LeakSounds.IsValidIndex(I)) { if (IsValid(LeakSounds[I])) LeakSounds[I]->SetWorldLocation(P); }
        // No two neighbouring holes hiss at the same pitch.
        else LeakSounds.Add(StartLoop(LeakLoopSound,P,LeakVolume,1.f+0.05f*((I*3)%5-2)*0.5f,0.06f));
    }
}
void AGasPipe::UpdateFlowSound()
{
    const APlayerController* Listener=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    bool bAudible=Listener && Listener->IsLocalController() && GetNetMode()!=NM_DedicatedServer && FlowLoopSound && IntactMesh && SceneRoot
        && bGasSupplyEnabled && !bDestroyed && Holes.IsEmpty();
    FVector Ear=FVector::ZeroVector;
    if (bAudible)
    {
        FVector Front,Right;
        Listener->GetAudioListenerPosition(Ear,Front,Right);
        const float Reach=FlowLoopSound->GetMaxDistance()*(FlowSound?1.1f:1.f);
        bAudible=IntactMesh->Bounds.GetBox().ComputeSquaredDistanceToPoint(Ear)<=FMath::Square(Reach);
    }
    if (!bAudible)
    {
        if (FlowSound) EndLoop(FlowSound,0.5f);
        FlowSound=nullptr;
        return;
    }
    if (SurfacePoints.IsEmpty()) FindSurfacePoints();
    const FTransform& T=IntactMesh->GetComponentTransform();
    FVector Nearest=IntactMesh->Bounds.Origin;
    double Best=MAX_dbl;
    for (const FVector& Local : SurfacePoints)
    {
        const FVector Point=T.TransformPosition(Local);
        const double Distance=FVector::DistSquared(Point,Ear);
        if (Distance<Best) { Best=Distance; Nearest=Point; }
    }
    // A little in front of the surface, so that a wall the pipe lies on does not count as in the way.
    Nearest+=(Ear-Nearest).GetClampedToMaxSize(10.0);
    // Slides along the pipe beside a walking listener instead of jumping from point to point.
    if (IsValid(FlowSound)) FlowSound->SetWorldLocation(FMath::VInterpTo(FlowSound->GetComponentLocation(),Nearest,GetWorld()->GetDeltaSeconds(),6.f));
    else FlowSound=StartLoop(FlowLoopSound,Nearest,FlowVolume,1.f,1.f);
}
void AGasPipe::FindSurfacePoints()
{
    // The mesh can be a whole group of bent pipes, far from filling its box. Balls rolled through the box from six sides find the pipes.
    const FBox Box=IntactMesh->Bounds.GetBox();
    const FVector Size=Box.GetSize();
    const double Spacing=FMath::Max(40.0,Size.GetMax()/10.0);
    const FCollisionShape Ball=FCollisionShape::MakeSphere(static_cast<float>(Spacing*0.5));
    const FTransform& T=IntactMesh->GetComponentTransform();
    for (int32 Axis=0; Axis<3; ++Axis)
    {
        const int32 U=(Axis+1)%3, V=(Axis+2)%3;
        const int32 CountU=FMath::Max(1,FMath::CeilToInt32(Size[U]/Spacing)), CountV=FMath::Max(1,FMath::CeilToInt32(Size[V]/Spacing));
        for (int32 Cell=0; Cell<CountU*CountV; ++Cell)
        {
            FVector Start, End;
            Start[U]=End[U]=Box.Min[U]+Size[U]*(Cell%CountU+0.5)/CountU;
            Start[V]=End[V]=Box.Min[V]+Size[V]*(Cell/CountU+0.5)/CountV;
            Start[Axis]=Box.Min[Axis]-Spacing;
            End[Axis]=Box.Max[Axis]+Spacing;
            FHitResult Hit;
            if (IntactMesh->SweepComponent(Hit,Start,End,FQuat::Identity,Ball,true)) SurfacePoints.Add(T.InverseTransformPosition(Hit.ImpactPoint));
            if (IntactMesh->SweepComponent(Hit,End,Start,FQuat::Identity,Ball,true)) SurfacePoints.Add(T.InverseTransformPosition(Hit.ImpactPoint));
        }
    }
    if (!SurfacePoints.IsEmpty() || !IntactMesh->GetStaticMesh()) return;
    // No collision: the edges of the box of the mesh. Pipes around a doorway run along them, its middle is where people walk.
    const FBox Mesh=IntactMesh->GetStaticMesh()->GetBoundingBox();
    for (int32 Edge=0; Edge<12; ++Edge)
    {
        const int32 Axis=Edge/4;
        for (int32 Step=0; Step<=10; ++Step)
        {
            FVector Point;
            Point[Axis]=FMath::Lerp(Mesh.Min[Axis],Mesh.Max[Axis],Step/10.0);
            Point[(Axis+1)%3]=(Edge&1)?Mesh.Max[(Axis+1)%3]:Mesh.Min[(Axis+1)%3];
            Point[(Axis+2)%3]=(Edge&2)?Mesh.Max[(Axis+2)%3]:Mesh.Min[(Axis+2)%3];
            SurfacePoints.Add(Point);
        }
    }
}
void AGasPipe::SetShareCloud(bool bShare)
{
    if (bShare == bShareCloud) return;
    bShareCloud = bShare;
    RebuildEffects();
}
void AGasPipe::SetPauseUnseenLeaks(bool bPause)
{
    bPauseUnseenLeaks = bPause;
    UpdateUnseenLeaks();
}
void AGasPipe::UpdateUnseenLeaks()
{
    if (Jets.IsEmpty() || !GetWorld()) return;
    // The longest puff of NS_GasJet lives 4 s. A cloud paused before that would look half empty when somebody turns to it.
    constexpr float FillTime = 4.5f;
    const bool bFilled = GetWorld()->TimeSince(JetsStartedAt) >= FillTime;
    for (int32 I=0; I<Jets.Num(); ++I)
    {
        UNiagaraComponent* Jet = Jets[I];
        if (!IsValid(Jet)) continue;
        // Ray tracing counts everything within 50 m as drawn, also behind walls and the camera.
        Jet->SetVisibleInRayTracing(!bPauseUnseenLeaks);
        // Not WasRecentlyRendered: that one also counts the shadow pass of a light, which reaches around corners.
        const bool bUnseen = GetWorld()->TimeSince(Jet->GetLastRenderTimeOnScreen()) > FMath::Max3(0.2f, UnseenPauseDelay, GetWorld()->GetDeltaSeconds() * 2.f);
        const bool bPause = bPauseUnseenLeaks && bFilled && bUnseen;
        if (bPause == Jet->IsPaused()) continue;
        if (!bPause) UpdateJet(I); // A door may have moved meanwhile.
        Jet->SetPaused(bPause);
    }
}
#if WITH_EDITOR
void AGasPipe::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
    Super::PostEditChangeProperty(Event);
    const FName Name = Event.GetPropertyName();
    // Shows a change in the details panel at once while playing.
    if (HasActorBegunPlay() && (Name == GET_MEMBER_NAME_CHECKED(AGasPipe, bShareCloud) || Name == GET_MEMBER_NAME_CHECKED(AGasPipe, CloudShareDistance)
        || Name == GET_MEMBER_NAME_CHECKED(AGasPipe, CloudPerExtraHole))) RebuildEffects();
}
#endif
float AGasPipe::GetCloudRate(const FVector& End, const TArray<FVector>& Ends) const
{
    constexpr float FullRate = 15.f; // Default of User.CloudRate; CLOUD_UPDATE in Tools/Gas/create_gas_jet.py uses it too.
    if (!bShareCloud) return FullRate;
    int32 Sharing = 0; // With the hole itself
    for (const FVector& Other : Ends) if (FVector::DistSquared(End, Other) <= FMath::Square(CloudShareDistance)) ++Sharing;
    Sharing = FMath::Max(1, Sharing);
    return FullRate * (1.f + CloudPerExtraHole * (Sharing - 1)) / Sharing;
}
void AGasPipe::RebuildEffects()
{
    ClearEffects();
    UpdateLeakSounds();
    JetsStartedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
    if (!GetWorld() || !HasActorBegunPlay() || GetNetMode()==NM_DedicatedServer || !IntactMesh || !SceneRoot) return;
    UpdateHoleMaterial();
    TArray<float> Reaches;
    TArray<FVector> Ends;
    for (const auto& H : Holes)
    {
        FVector P,N; GetWorldHole(H,P,N);
        Reaches.Add(GetJetReach(P,N));
        Ends.Add(P+N*Reaches.Last());
    }
    for (int32 I=0; I<Holes.Num(); ++I)
    {
        FVector P,N; GetWorldHole(Holes[I],P,N);
        if (HoleDecalMaterial && !bDestroyed)
        {
            auto* D=NewObject<UDecalComponent>(this);
            D->SetupAttachment(IntactMesh); D->SetAbsolute(false,false,true); D->SetDecalMaterial(HoleDecalMaterial);
            D->DecalSize=FVector(2.f,HoleRadius,HoleRadius);
            D->RegisterComponent(); D->SetWorldLocationAndRotation(P+N*0.1f,(-N).Rotation()); Decals.Add(D);
        }
        if (!bGasSupplyEnabled) continue;
        if (JetEffect)
        {
            auto* J=NewObject<UNiagaraComponent>(this);
            J->SetupAttachment(SceneRoot); J->SetAbsolute(false,false,true); J->SetAutoActivate(false); J->SetAsset(JetEffect);
            J->SetVisibleInRayTracing(!bPauseUnseenLeaks); // See UpdateUnseenLeaks
            J->RegisterComponent(); J->SetWorldLocationAndRotation(P,N.Rotation());
            J->SetVariableFloat(TEXT("User.JetSpeed"),JetSpeed);
            J->SetVariableFloat(TEXT("User.JetLength"),Reaches[I]);
            J->SetVariableFloat(TEXT("User.CloudRate"),GetCloudRate(Ends[I],Ends));
            J->SetVariableFloat(TEXT("User.JetHalfAngle"),JetHalfAngle);
            J->SetVariableFloat(TEXT("User.HoleRadius"),HoleRadius);
            J->Activate(true); Jets.Add(J);
        }
    }
}
bool AGasPipe::AssignToRoom(ARoom* Room)
{
    if (!HasAuthority() || !IsValid(Room) || Room->GetWorld() != GetWorld() ||
        (AssignedRoom.IsValid() && AssignedRoom.Get() != Room)) return false;
    AssignedRoom = Room;
    return true;
}

void AGasPipe::ReleaseRoomAssignment(const ARoom* Room)
{
    if (AssignedRoom.Get() == Room) AssignedRoom.Reset();
}

void AGasPipe::Simulate(float Dt)
{
    if (!HasAuthority() || Holes.IsEmpty() || !IntactMesh) return;
    if (!bDestroyed) UpdateHoleMaterial();
    if (!bGasSupplyEnabled) return;
    auto* System=GetWorld()->GetSubsystem<UGasSystemSubsystem>();
    const float Length=FMath::Max(1.f,JetLength);
    const float Tan=FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(JetHalfAngle,1.f,85.f)));
    const float BroadRadius=FMath::Sqrt(FMath::Square(Length*0.5f)+FMath::Square(HoleRadius+Length*Tan));
    struct FJetHit { float DamageRate=0.f; FVector Push=FVector::ZeroVector; };
    TMap<TWeakObjectPtr<APawn>,FJetHit> StrongestHits;
    for (int32 I=0; I<Holes.Num(); ++I)
    {
        FVector P,N; GetWorldHole(Holes[I],P,N);
        if (Jets.IsValidIndex(I) && IsValid(Jets[I]) && !Jets[I]->IsPaused()) UpdateJet(I);
        if (LeakSounds.IsValidIndex(I) && IsValid(LeakSounds[I])) LeakSounds[I]->SetWorldLocation(P+N*10.f);
        const FVector Start=P+N*2.f;
        ARoom* Room = AssignedRoom.Get();
        if (!Room) Room = IsValid(TargetRoom) ? TargetRoom.Get() : (System ? System->FindRoomAt(Start) : nullptr);
        if (Room) Room->AddGas(FMath::Max(0.f,GasFlowPerHole)*Dt);
        TArray<FOverlapResult> Hits;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(GasJet),false,this);
        FCollisionObjectQueryParams Objects(ECC_Pawn);
        Objects.AddObjectTypesToQuery(ECC_GameTraceChannel2); // Project PawnEnemy channel.
        GetWorld()->OverlapMultiByObjectType(Hits,P+N*Length*0.5f,FQuat::Identity,Objects,FCollisionShape::MakeSphere(BroadRadius),Params);
        TSet<TWeakObjectPtr<APawn>> Seen;
        for (const FOverlapResult& H:Hits)
        {
            APawn* Pawn=Cast<APawn>(H.GetActor());
            if (!IsValid(Pawn) || Seen.Contains(Pawn)) continue;
            Seen.Add(Pawn);
            if (const AEnemyBase* Enemy=Cast<AEnemyBase>(Pawn))
            {
                // Any part of the body counts here, not only the two damage samples below.
                UEnemyStateMachineComponent* SM=Enemy->GetStateMachineComponent();
                const UCapsuleComponent* Body=Enemy->GetCapsuleComponent();
                const float Age=GetWorld()->GetTimeSeconds()-Holes[I].OpenedAt;
                const FGasJet Jet{P,N,Length,HoleRadius,Tan};
                FVector Touched; FHitResult Wall;
                if (SM && SM->CanBeSurprisedByGas(Age)
                    && Jet.Touches(Body->GetComponentLocation(),Body->GetScaledCapsuleHalfHeight(),Body->GetScaledCapsuleRadius(),&Touched)
                    && (!GetWorld()->LineTraceSingleByChannel(Wall,Start,Touched,JetOcclusionChannel,Params) || Wall.GetActor()==Pawn))
                    SM->ApplyGasBurst(Jet,Age);
            }
            FVector Eye; FRotator Rot; Pawn->GetActorEyesViewPoint(Eye,Rot);
            const FVector Samples[]={Pawn->GetActorLocation(),Eye};
            for (const FVector& Sample:Samples)
            {
                const FVector V=Sample-P; const double Along=FVector::DotProduct(V,N);
                if (Along<0.0 || Along>Length || (V-N*Along).SizeSquared()>FMath::Square(HoleRadius+Along*Tan)) continue;
                FHitResult Block;
                if (GetWorld()->LineTraceSingleByChannel(Block,Start,Sample,JetOcclusionChannel,Params) && Block.GetActor()!=Pawn) continue;
                const float Falloff=FMath::Lerp(1.f,0.35f,static_cast<float>(Along/Length));
                const float DamageRate=FMath::Max(0.f,JetDamagePerSecond)*Falloff;
                FJetHit& Strongest=StrongestHits.FindOrAdd(Pawn);
                if (DamageRate<=Strongest.DamageRate) continue;
                Strongest.DamageRate=DamageRate;
                // Level, along the jet. Gas from the ceiling or the floor spreads to the sides, so it pushes away from its middle.
                const FVector Along2D(N.X,N.Y,0.0);
                const FVector Aside=(Pawn->GetActorLocation()-P-N*FVector::DotProduct(Pawn->GetActorLocation()-P,N)).GetSafeNormal2D(UE_SMALL_NUMBER,-Pawn->GetActorForwardVector().GetSafeNormal2D());
                Strongest.Push=(Along2D+Aside*(1.0-Along2D.Size())).GetSafeNormal2D();
            }
        }
    }
    // Multiple nearby holes in the same pipe do not multiply direct damage.
    if (!System) return;
    for (const auto& Pair : StrongestHits)
    {
        if (APawn* Pawn = Pair.Key.Get())
        {
            System->ApplyGasExposure(Pawn, Dt, Dt, Pair.Value.DamageRate, this, Pawn->GetActorLocation(), Pair.Value.Push);
        }
    }
}

void AGasPipe::UpdateJet(int32 Index)
{
    if (!Holes.IsValidIndex(Index) || !IntactMesh) return;
    FVector P,N; GetWorldHole(Holes[Index],P,N);
    Jets[Index]->SetWorldLocationAndRotation(P,N.Rotation());
    // The steam piles up where the jet hits something, also when a door closes in front of it.
    Jets[Index]->SetVariableFloat(TEXT("User.JetLength"),GetJetReach(P,N));
}

float AGasPipe::GetJetReach(const FVector& Point, const FVector& Normal) const
{
    const float Length=FMath::Max(1.f,JetLength);
    FHitResult Block; FCollisionQueryParams Params(SCENE_QUERY_STAT(GasJetReach),false,this);
    if (GetWorld()->LineTraceSingleByChannel(Block,Point+Normal*10.f,Point+Normal*Length,JetOcclusionChannel,Params) && !Cast<APawn>(Block.GetActor())) return 10.f+Block.Distance;
    return Length;
}

bool AGasPipe::TakeBurningLeak(TFunctionRef<bool(const FVector&, float)> Burns, float CooldownSeconds, FVector& OutPoint)
{
    if (!HasAuthority() || Holes.IsEmpty() || !bGasSupplyEnabled || !IntactMesh) return false;
    const float Now=GetWorld()->GetTimeSeconds();
    if (Now<NextLeakBlastTime) return false;
    const float Tan=FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(JetHalfAngle,1.f,85.f)));
    for (const FGasPipeHole& Hole : Holes)
    {
        FVector P,N; GetWorldHole(Hole,P,N);
        const FVector Start=P+N*10.f;
        const ARoom* Room=AssignedRoom.Get();
        if (!Room) Room=IsValid(TargetRoom)?TargetRoom.Get():GetWorld()->GetSubsystem<UGasSystemSubsystem>()->FindRoomAt(Start);
        if (Room && !Room->IsGasExplosionAllowed()) continue;
        const float Length=GetJetReach(P,N);
        for (float Along=0.f; Along<=Length; Along+=25.f)
        {
            if (!Burns(P+N*Along,HoleRadius+Along*Tan)) continue;
            NextLeakBlastTime=Now+FMath::Max(0.f,CooldownSeconds);
            OutPoint=Start;
            return true;
        }
    }
    return false;
}

void AGasPipe::UpdateHoleMaterial()
{
    if (!bUseMaskedHoleMaterial || !IntactMesh || GetNetMode()==NM_DedicatedServer) return;
    // Use the existing assigned masked material; no hard-coded asset reference.
    if (HoleMaterials.IsEmpty())
    {
        for (int32 Slot=0; Slot<IntactMesh->GetNumMaterials(); ++Slot)
            if (auto* MID=IntactMesh->CreateDynamicMaterialInstance(Slot)) HoleMaterials.Add(MID);
    }
    const int32 Count=bDestroyed?0:FMath::Min(Holes.Num(),32);
    for (const auto& MID:HoleMaterials)
    {
        if (!IsValid(MID)) continue;
        MID->SetScalarParameterValue(TEXT("GasHoleCount"),static_cast<float>(Count));
        MID->SetScalarParameterValue(TEXT("GasHoleRadius"),HoleRadius);
        for (int32 Index=0;Index<Count;++Index)
        {
            FVector Point,Normal; GetWorldHole(Holes[Index],Point,Normal);
            MID->SetVectorParameterValue(FName(*FString::Printf(TEXT("GasHoleWorld_%d"),Index)),
                FLinearColor(static_cast<float>(Point.X),static_cast<float>(Point.Y),static_cast<float>(Point.Z),1.f));
        }
    }
}
