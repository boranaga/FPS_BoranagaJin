#include "Objects/Siren.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"
#include "Settings/FPSGameUserSettings.h"

namespace
{
    // Player setting "reduce flashes": slower sweep and dimmer beams.
    constexpr float ReducedRotationSpeed = 45.f;
    constexpr float ReducedIntensityScale = 0.3f;
}

ASiren::ASiren()
{
    bRepairable = true;
    RepairSettings = FRepairSettings(3.f, 1, 5.f, 1);
    RepairSettings.Reach = 350.f;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;

    RotationPivot = CreateDefaultSubobject<USceneComponent>(TEXT("RotationPivot"));
    RotationPivot->SetupAttachment(IntactMesh);
    RotationPivot->SetMobility(EComponentMobility::Movable);

    SpotLightA = CreateDefaultSubobject<USpotLightComponent>(TEXT("SpotLightA"));
    SpotLightB = CreateDefaultSubobject<USpotLightComponent>(TEXT("SpotLightB"));

    for (USpotLightComponent* Light : { SpotLightA.Get(), SpotLightB.Get() })
    {
        Light->SetupAttachment(RotationPivot);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetVisibility(false);
        Light->SetIntensity(5000.f);
        Light->SetLightColor(FLinearColor::Red);
        Light->SetAttenuationRadius(2000.f);
        Light->SetInnerConeAngle(15.f);
        Light->SetOuterConeAngle(30.f);
        Light->SetCastShadows(false);
    }

    SpotLightA->SetRelativeLocation(FVector(10.f, 0.f, 0.f));
    SpotLightB->SetRelativeLocation(FVector(-10.f, 0.f, 0.f));
    SpotLightB->SetRelativeRotation(FRotator(0.f, 180.f, 0.f));

    // Audio is attached to the stationary housing, not the rotating pivot.
    SirenAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("SirenAudio"));
    SirenAudio->SetupAttachment(IntactMesh);
    SirenAudio->SetAutoActivate(false);
    SirenAudio->bAutoDestroy = false;
}

void ASiren::BeginPlay()
{
    Super::BeginPlay();

    if (IsValid(RotationPivot))
    {
        InitialPivotRotation = RotationPivot->GetRelativeRotation().Quaternion();
    }

    InitializeLights();
    bRuntimeReady = true;
    ApplyRotationPhase();
    RefreshSirenState(true);
}

void ASiren::InitializeLights()
{
    ControlledLights.Reset();
    BaseIntensities.Reset();
    bFlashReduced = false;

    TArray<USpotLightComponent*> Lights;
    GetComponents<USpotLightComponent>(Lights);
    for (USpotLightComponent* Light : Lights)
    {
        if (!IsValid(Light)) { continue; }
        Light->SetMobility(EComponentMobility::Movable);

        // Support additional BP-created spotlights as well as the native pair.
        // Preserve authored world pose when bringing a light under the pivot.
        if (IsValid(RotationPivot) && Light->GetAttachParent() != RotationPivot)
        {
            if (!Light->AttachToComponent(RotationPivot, FAttachmentTransformRules::KeepWorldTransform))
            {
                UE_LOG(LogTemp, Warning, TEXT("[Siren] Could not attach light %s to %s"),
                    *GetNameSafe(Light), *GetName());
            }
        }
        // Absolute transforms prevent the common pivot from driving the light.
        if (Light->IsUsingAbsoluteRotation() || Light->IsUsingAbsoluteLocation())
        {
            const FTransform WorldTransform = Light->GetComponentTransform();
            Light->SetAbsolute(false, false, Light->IsUsingAbsoluteScale());
            Light->SetWorldTransform(WorldTransform);
        }
        ControlledLights.Add(Light);
        BaseIntensities.Add(Light->Intensity);
    }
}

void ASiren::RefreshFlashReduction()
{
    const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
    const bool bReduce = Settings && Settings->bReduceFlashes;
    if (bReduce == bFlashReduced) { return; }
    bFlashReduced = bReduce;
    for (int32 Index = 0; Index < ControlledLights.Num(); ++Index)
    {
        if (IsValid(ControlledLights[Index]))
        {
            ControlledLights[Index]->SetIntensity(BaseIntensities[Index] * (bReduce ? ReducedIntensityScale : 1.f));
        }
    }
}

void ASiren::SetSirenActive(bool bEnabled)
{
    if (!HasAuthority()) { return; }
    bManualActive = bEnabled;
    RefreshSirenState();
}

void ASiren::ActivateSiren()
{
    SetSirenActive(true);
}

void ASiren::DeactivateSiren()
{
    SetSirenActive(false);
}

void ASiren::SetTriggerActive(AActor* Source, bool bEnabled)
{
    if (!HasAuthority() || !Source) { return; }

    const TWeakObjectPtr<AActor> Key(Source);
    if (bEnabled)
    {
        if (!IsValid(Source) || Source->GetWorld() != GetWorld()) { return; }
        ActiveTriggerSources.Add(Key);
    }
    else
    {
        ActiveTriggerSources.Remove(Key);
    }
    RefreshSirenState();
}

void ASiren::PruneTriggerSources()
{
    for (auto It = ActiveTriggerSources.CreateIterator(); It; ++It)
    {
        if (!It->IsValid()) { It.RemoveCurrent(); }
    }
}

void ASiren::RefreshSirenState(bool bForceRefresh)
{
    if (!bRuntimeReady) { return; }
    PruneTriggerSources();
    const bool bShouldBeActive = !bDestroyed &&
        (bManualActive || !ActiveTriggerSources.IsEmpty());
    const bool bChanged = bSirenActive != bShouldBeActive;
    if (!bChanged && !bForceRefresh) { return; }

    // Change logical state before audio operations (which may broadcast delegates).
    bSirenActive = bShouldBeActive;
    if (!bSirenActive && bResetRotationOnDeactivate)
    {
        RotationPhaseDegrees = 0.f;
        ApplyRotationPhase();
    }
    SetActorTickEnabled(bSirenActive);
    ApplyOutputs(bSirenActive);
}

void ASiren::ApplyOutputs(bool bEnabled)
{
    RefreshFlashReduction();
    for (USpotLightComponent* Light : ControlledLights)
    {
        if (IsValid(Light)) { Light->SetVisibility(bEnabled); }
    }

    if (!IsValid(SirenAudio)) { return; }
    if (!bEnabled)
    {
        SirenAudio->Stop();
        return;
    }
    if (GetNetMode() == NM_DedicatedServer) { return; }
    if (!SirenAudio->Sound)
    {
        UE_LOG(LogTemp, Warning, TEXT("[Siren] %s: assign a looping sound to SirenAudio."), *GetName());
        return;
    }
    if (!SirenAudio->IsPlaying()) { SirenAudio->Play(); }
}

void ASiren::ApplyRotationPhase()
{
    if (!IsValid(RotationPivot)) { return; }
    if (!FMath::IsFinite(RotationPhaseDegrees)) { RotationPhaseDegrees = 0.f; }
    if (FMath::IsNearlyZero(RotationPhaseDegrees))
    {
        RotationPivot->SetRelativeRotation(InitialPivotRotation);
        return;
    }
    if (RotationAxis.ContainsNaN()) { return; }
    const FVector Axis = RotationAxis.GetSafeNormal();
    if (Axis.IsNearlyZero()) { return; }

    const FQuat LocalSpin(Axis, FMath::DegreesToRadians(static_cast<double>(RotationPhaseDegrees)));
    RotationPivot->SetRelativeRotation((InitialPivotRotation * LocalSpin).GetNormalized());
}

void ASiren::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    RefreshSirenState(); // Also discards destroyed trigger sources.
    if (!bSirenActive || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f ||
        !FMath::IsFinite(RotationSpeed) || RotationAxis.ContainsNaN() || RotationAxis.IsNearlyZero())
    {
        return;
    }

    RefreshFlashReduction();
    const float Speed = bFlashReduced ? FMath::Clamp(RotationSpeed, -ReducedRotationSpeed, ReducedRotationSpeed) : RotationSpeed;

    // Use time, not a fixed angle per frame, and bound the accumulated angle.
    const double NextPhase = static_cast<double>(RotationPhaseDegrees) +
        static_cast<double>(Speed) * DeltaSeconds;
    RotationPhaseDegrees = static_cast<float>(FMath::Fmod(NextPhase, 360.0));
    ApplyRotationPhase();
}

void ASiren::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
    Super::BreakObject(HitLocation, HitDirection);
    // Destruction always overrides all activation requests.
    RefreshSirenState(true);
}

void ASiren::RestoreDestructibleObject()
{
    Super::RestoreDestructibleObject();
    // A repaired siren resumes only if a manual/trigger request still exists.
    RefreshSirenState(true);
}

void ASiren::OnAfterLoad()
{
    Super::OnAfterLoad();
    // Do not serialize audio playback or transient occupancy. The parent already
    // restores durability and destruction meshes.
    if (bRuntimeReady)
    {
        ApplyRotationPhase();
        RefreshSirenState(true);
    }
}

void ASiren::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    bRuntimeReady = false;
    bSirenActive = false;
    ActiveTriggerSources.Reset();
    SetActorTickEnabled(false);
    ApplyOutputs(false);
    Super::EndPlay(EndPlayReason);
}
