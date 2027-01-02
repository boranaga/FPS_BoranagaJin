#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/Enemies/AIControllers/EnemyAIControllerSettings.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/EnemyCombatNoiseSubsystem.h"
#include "Characters/Enemies/EnemyLightSourceSubsystem.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightSubsystem.h"
#include "Objects/Gas/GasSystemSubsystem.h"

#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense.h"
#include "Perception/AISenseConfig_Sight.h"
#include "Perception/AISenseConfig_Hearing.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "DrawDebugHelpers.h"

AEnemyBaseAIController::AEnemyBaseAIController()
{
    PrimaryActorTick.bCanEverTick = false;
    AIPerceptionComponent = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("AIPerceptionComponent"));
    SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("SightConfig"));
    HearingConfig = CreateDefaultSubobject<UAISenseConfig_Hearing>(TEXT("HearingConfig"));

    // Class defaults exist even without a DataTable assignment. Do not fetch
    // the asset here: Blueprint/instance row selection is applied at BeginPlay.
    const FEnemyAIControllerSettings Defaults;
    ApplyPerceptionSettings(Defaults);
    SetPerceptionComponent(*AIPerceptionComponent);
}

bool AEnemyBaseAIController::ReloadSettingsFromDataTable()
{
    const UDataTable* Table = AIControllerSettingsRow.DataTable;
    if (!Table)
    {
        // No DataTable row assigned: preserve C++/Blueprint instance settings.
        return false;
    }
    if (AIControllerSettingsRow.RowName.IsNone())
    {
        UE_LOG(LogTemp, Warning, TEXT("[EnemyAIController] DataTable set but RowName is empty: %s"), *GetName());
        return false;
    }
    if (Table->GetRowStruct() != FEnemyAIControllerSettings::StaticStruct())
    {
        UE_LOG(LogTemp, Error, TEXT("[EnemyAIController] Wrong row struct in %s (AI=%s)"),
            *GetNameSafe(Table), *GetName());
        return false;
    }

    const FEnemyAIControllerSettings* Row = Table->FindRow<FEnemyAIControllerSettings>(
        AIControllerSettingsRow.RowName, TEXT("EnemyAIController.Settings"), true);
    if (!Row)
    {
        UE_LOG(LogTemp, Warning, TEXT("[EnemyAIController] Row %s not found in %s (AI=%s)"),
            *AIControllerSettingsRow.RowName.ToString(), *GetNameSafe(Table), *GetName());
        return false;
    }

    // All editable values declared in the original AIController (except the
    // UAISenseConfig objects, which ApplyPerceptionSettings updates directly).
    bIgnoreEnemyGeneratedNoise = Row->bIgnoreEnemyGeneratedNoise;
    LightObservationInterval = FMath::Max(0.1f, Row->LightObservationInterval);
    LightSourceDetectionRange = FMath::Max(100.0f, Row->LightSourceDetectionRange);
    LightPatchDetectionRange = FMath::Max(100.0f, Row->LightPatchDetectionRange);
    LightObservationHalfFOV = FMath::Clamp(Row->LightObservationHalfFOV, 0.0f, 179.0f);
    MinimumVisibleLightIntensity = FMath::Max(0.0f, Row->MinimumVisibleLightIntensity);
    LightMaxBeamTraceLength = FMath::Max(100.0f, Row->LightMaxBeamTraceLength);
    LightBeamTraceCount = FMath::Clamp(Row->LightBeamTraceCount, 1, 5);
    LightEstimateLocationError = FMath::Max(0.0f, Row->LightEstimateLocationError);
    LightObservationReportCooldown = FMath::Max(0.1f, Row->LightObservationReportCooldown);
    LightObservationRetargetDistance = FMath::Max(20.0f, Row->LightObservationRetargetDistance);
    bDetectLightOnSurfaces = Row->bDetectLightOnSurfaces;
    bDrawLightObservationDebug = Row->bDrawLightObservationDebug;
    GroundTraceHeight = FMath::Max(0.0f, Row->GroundTraceHeight);
    GroundTraceDepth = FMath::Max(0.0f, Row->GroundTraceDepth);
    NavProjectionExtent = FVector(FMath::Max(1.f, Row->NavProjectionExtent.X), FMath::Max(1.f, Row->NavProjectionExtent.Y), FMath::Max(1.f, Row->NavProjectionExtent.Z));
    ChaseMoveAcceptanceRadius = FMath::Max(30.0f, Row->ChaseMoveAcceptanceRadius);
    ChaseMoveRetryInterval = FMath::Max(0.1f, Row->ChaseMoveRetryInterval);
    ChaseFallbackRetargetDistance = FMath::Max(20.0f, Row->ChaseFallbackRetargetDistance);
    ChaseStuckTime = FMath::Max(0.5f, Row->ChaseStuckTime);
    ChaseProgressThreshold = FMath::Max(1.0f, Row->ChaseProgressThreshold);
    ChaseNavProjectionExtent = FVector(FMath::Max(1.f, Row->ChaseNavProjectionExtent.X), FMath::Max(1.f, Row->ChaseNavProjectionExtent.Y), FMath::Max(1.f, Row->ChaseNavProjectionExtent.Z));
    bLogChaseMoveDiagnostics = Row->bLogChaseMoveDiagnostics;

    ApplyPerceptionSettings(*Row);

    // A live reload must also reschedule the sampling timer with the new rate.
    if (HasActorBegunPlay() && IsValid(GetPawn()))
    {
        StartLightObservation();
    }

    UE_LOG(LogTemp, Log, TEXT("[EnemyAIController] Applied %s / %s to %s"),
        *GetNameSafe(Table), *AIControllerSettingsRow.RowName.ToString(), *GetName());
    return true;
}

void AEnemyBaseAIController::ApplyPerceptionSettings(const FEnemyAIControllerSettings& Settings)
{
    if (!SightConfig || !HearingConfig || !AIPerceptionComponent)
    {
        return;
    }

    // Sight: keep LoseSightRadius at least as large as SightRadius.
    SightConfig->SightRadius = FMath::Max(0.f, Settings.SightRadius);
    SightConfig->LoseSightRadius = FMath::Max(
        SightConfig->SightRadius, Settings.LoseSightRadius);
    SightConfig->PeripheralVisionAngleDegrees = FMath::Clamp(
        Settings.PeripheralVisionAngleDegrees, 0.f, 180.f);
    SightConfig->SetMaxAge(FMath::Max(0.f, Settings.SightStimulusMaxAge));
    SightConfig->DetectionByAffiliation.bDetectEnemies = Settings.bSightDetectEnemies;
    SightConfig->DetectionByAffiliation.bDetectFriendlies = Settings.bSightDetectFriendlies;
    SightConfig->DetectionByAffiliation.bDetectNeutrals = Settings.bSightDetectNeutrals;

    // Hearing: remains the SINGLE hearing sense. Combat event type resolution
    // is still handled in HandleHearingStimulus / EnemyCombatNoiseSubsystem.
    HearingConfig->HearingRange = FMath::Max(0.f, Settings.HearingRange);
    HearingConfig->LoSHearingRange = FMath::Max(0.f, Settings.LoSHearingRange);
    HearingConfig->SetMaxAge(FMath::Max(0.f, Settings.HearingStimulusMaxAge));
    HearingConfig->DetectionByAffiliation.bDetectEnemies = Settings.bHearingDetectEnemies;
    HearingConfig->DetectionByAffiliation.bDetectFriendlies = Settings.bHearingDetectFriendlies;
    HearingConfig->DetectionByAffiliation.bDetectNeutrals = Settings.bHearingDetectNeutrals;

    AIPerceptionComponent->ConfigureSense(*SightConfig);
    AIPerceptionComponent->ConfigureSense(*HearingConfig);
    AIPerceptionComponent->SetDominantSense(SightConfig->GetSenseImplementation());

    // UAIPerceptionSystem caches listener ranges. Push updated settings at
    // runtime instead of only changing config object properties.
    if (HasActorBegunPlay())
    {
        AIPerceptionComponent->RequestStimuliListenerUpdate();
    }
}

void AEnemyBaseAIController::BeginPlay()
{
    Super::BeginPlay();

    ReloadSettingsFromDataTable();
    // OnPossess may precede BeginPlay. Start observation exactly once,
    // after the selected row has been applied to this controller.
    if (IsValid(GetPawn()) && GetWorld() &&
        !GetWorld()->GetTimerManager().IsTimerActive(LightObservationTimerHandle))
    {
        StartLightObservation();
    }

    if (AIPerceptionComponent)
    {
        AIPerceptionComponent->OnTargetPerceptionUpdated.AddUniqueDynamic(
            this, &AEnemyBaseAIController::OnTargetPerceptionUpdated);
    }
}

void AEnemyBaseAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    // Do not start the observation timer until BeginPlay has loaded the DT row.
    if (HasActorBegunPlay())
    {
        StartLightObservation();
    }
}

void AEnemyBaseAIController::OnUnPossess()
{
    ResetChaseMoveCache();
    StopLightObservation();
    Super::OnUnPossess();
}

void AEnemyBaseAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ResetChaseMoveCache();
    StopLightObservation();
    Super::EndPlay(EndPlayReason);
}

void AEnemyBaseAIController::OnTargetPerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
    if (Stimulus.Type == UAISense::GetSenseID<UAISense_Sight>())
    {
        HandleSightStimulus(Actor, Stimulus);
    }
    else if (Stimulus.Type == UAISense::GetSenseID<UAISense_Hearing>())
    {
        HandleHearingStimulus(Actor, Stimulus);
    }
}

bool AEnemyBaseAIController::IsBlinded() const
{
    const AEnemyBase* Enemy = GetEnemyCharacter();
    const UEnemyStateMachineComponent* SM = IsValid(Enemy) ? Enemy->GetStateMachineComponent() : nullptr;
    return SM && (SM->IsFlashBlind() || SM->IsGasBlind());
}

// AIPerception owns the raw sight result (range, FOV, affiliation and geometry).
// Gas only filters successful raw sight; it never manufactures a new sight stimulus.
bool AEnemyBaseAIController::IsSightBlockedByGas(AActor* Actor) const
{
    if (!IsValid(Actor) || !IsValid(GetPawn())) return false;
    if (IsBlinded()) return true;
    const bool bWasBlocked = GasBlockedSightActors.Contains(TWeakObjectPtr<AActor>(Actor));
    const float Threshold = FMath::Max(0.01f, GasSightOpticalDepthThreshold);
    const float EffectiveThreshold = bWasBlocked
        ? Threshold * FMath::Clamp(GasSightRecoveryRatio, 0.1f, 1.f) : Threshold;
    return UGasSystemSubsystem::BlocksActorSight(GetPawn(), Actor, EffectiveThreshold);
}

void AEnemyBaseAIController::ApplyGasFilteredSight(AActor* Actor, bool bVisible)
{
    AEnemyBase* Enemy = GetEnemyCharacter();
    if (!bObservationEnabled || !IsValid(Enemy) || Enemy->IsDead() || !IsValid(Actor)) return;
    UEnemyStateMachineComponent* SM = Enemy->GetStateMachineComponent();
    if (!IsValid(SM) || SM->GetCurrentState() == EEnemyStateType::Dead) return;
    if (!Actor->IsA(ACharacterPlayer::StaticClass()) && !Actor->ActorHasTag(TEXT("Player"))) return;

    if (bVisible)
    {
        // Do not restart Chase or cancel Attack on every periodic observation.
        if (SM->GetTrackedTarget() == Actor && SM->IsTargetCurrentlyVisible()) return;
        SM->SetTarget(Actor);
        SM->OnTargetFound();
        if (SM->IsInDefensiveState())
        {
            SM->NotifyThreatSeen(Actor);
            return;
        }
        // BreachDoor keeps its committed strike; stamina exhaustion may hold Chase back.
        SM->RequestChaseFromSight();
    }
    else if (SM->GetTrackedTarget() == Actor && SM->IsTargetCurrentlyVisible())
    {
        // Exactly once per loss; repeating this would restart the memory timer.
        SM->OnTargetMissed();
    }
}

void AEnemyBaseAIController::HandleSightStimulus(AActor* Actor, const FAIStimulus& Stimulus)
{
    if (!bObservationEnabled || !IsValid(Actor) ||
        (!Actor->IsA(ACharacterPlayer::StaticClass()) && !Actor->ActorHasTag(TEXT("Player")))) return;
    const bool bRawVisible = Stimulus.WasSuccessfullySensed();
    const bool bGasBlocked = bRawVisible && IsSightBlockedByGas(Actor);
    const TWeakObjectPtr<AActor> Key(Actor);
    if (bGasBlocked) GasBlockedSightActors.Add(Key);
    else GasBlockedSightActors.Remove(Key);
    ApplyGasFilteredSight(Actor, bRawVisible && !bGasBlocked);
}

void AEnemyBaseAIController::PollGasFilteredSight()
{
    AEnemyBase* Enemy = GetEnemyCharacter();
    if (!bObservationEnabled || !IsValid(Enemy) || Enemy->IsDead() || !AIPerceptionComponent) return;
    UEnemyStateMachineComponent* SM = Enemy->GetStateMachineComponent();
    if (!IsValid(SM) || SM->GetCurrentState() == EEnemyStateType::Dead) return;

    TArray<AActor*> RawVisibleActors;
    AIPerceptionComponent->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(), RawVisibleActors);
    TSet<TWeakObjectPtr<AActor>> CurrentBlocked;
    TArray<AActor*> ClearActors;
    for (AActor* Actor : RawVisibleActors)
    {
        if (!IsValid(Actor) || (!Actor->IsA(ACharacterPlayer::StaticClass()) && !Actor->ActorHasTag(TEXT("Player")))) continue;
        if (IsSightBlockedByGas(Actor))
        {
            CurrentBlocked.Add(TWeakObjectPtr<AActor>(Actor));
            ApplyGasFilteredSight(Actor, false);
        }
        else
        {
            ClearActors.Add(Actor);
        }
    }
    GasBlockedSightActors = MoveTemp(CurrentBlocked);

    // Also handle forgotten raw stimuli; clearing gas cannot recover a target
    // that is behind a wall, outside the FOV or no longer perceived.
    AActor* Tracked = SM->GetTrackedTarget();
    if (IsValid(Tracked) && SM->IsTargetCurrentlyVisible() && !ClearActors.Contains(Tracked))
        ApplyGasFilteredSight(Tracked, false);

    // Prefer the existing target; otherwise pick one currently visible player.
    // No state changes while an already visible target stays visible.
    if (SM->IsTargetCurrentlyVisible()) return;
    if (IsValid(Tracked) && ClearActors.Contains(Tracked))
        ApplyGasFilteredSight(Tracked, true);
    else if (!ClearActors.IsEmpty())
        ApplyGasFilteredSight(ClearActors[0], true);
}

void AEnemyBaseAIController::HandleHearingStimulus(AActor* Actor, const FAIStimulus& Stimulus)
{
    if (!Stimulus.WasSuccessfullySensed()) return; // Ignore expired/forgotten stimuli.

    AEnemyBase* Enemy = GetEnemyCharacter();
    if (!IsValid(Enemy) || Enemy->IsDead()) return;

    UEnemyStateMachineComponent* SM = Enemy->GetStateMachineComponent();
    if (!SM || !GetWorld()) return;
    if (!IsValid(Actor) || Actor == Enemy) return;

    if (bIgnoreEnemyGeneratedNoise && Actor->ActorHasTag(TEXT("Enemy")))
    {
        return;
    }

    const FVector HeardLocation = Stimulus.StimulusLocation;
    UEnemyCombatNoiseSubsystem* Store = GetWorld()->GetSubsystem<UEnemyCombatNoiseSubsystem>();

    if (UEnemyCombatNoiseSubsystem::IsCombatNoiseTag(Stimulus.Tag))
    {
        // A combat tag with missing/expired metadata must NOT become a generic
        // 'investigate the precise stimulus location' order.
        FEnemyCombatNoiseEvent Event;
        if (!Store || !Store->ResolveNoise(Stimulus.Tag, HeardLocation, Actor, Event))
        {
            return;
        }

        switch (Event.Type)
        {
        case EEnemyCombatNoiseType::Gunshot:
            // No SetTarget/Chase. We know only an approximate bearing.
            SM->NotifyGunshotHeard(Event.Location, Event.Loudness, Event.MaxRange,
                Event.Instigator.Get());
            // Close enough to tell that the shot came out of a cabinet.
            if (FVector::Dist(Event.Location, Enemy->GetActorLocation()) <= SM->GetCabinetSettings().GunshotDistance)
            {
                SM->NotifyCabinetNoise(Event.Location, false);
            }
            return;

        case EEnemyCombatNoiseType::ProjectileImpact:
            SM->NotifyProjectileImpactHeard(
                Event.Location, Event.TravelDirection, Event.Loudness, Event.MaxRange,
                Event.bMayInferSourceFromTravel, Event.Instigator.Get());
            return;

        case EEnemyCombatNoiseType::PayloadActivation:
            // Grenade/flash/smoke activation is a danger cue without a known trajectory.
            SM->NotifyProjectileImpactHeard(
                Event.Location, FVector::ZeroVector, Event.Loudness, Event.MaxRange,
                false, Event.Instigator.Get());
            return;
        }
        return;
    }

    // Backward compatibility for noise sources not yet migrated to CombatNoise.
    // Still NEVER set TargetActor based on a hearing-only stimulus.
    if (Stimulus.Tag == TEXT("Firing"))
    {
        SM->NotifyGunshotHeard(HeardLocation, Stimulus.Strength, HearingConfig->HearingRange, Actor);
        return;
    }
    if (Stimulus.Tag == TEXT("ProjectileHit"))
    {
        SM->NotifyProjectileImpactHeard(
            HeardLocation, FVector::ZeroVector, Stimulus.Strength, HearingConfig->HearingRange,
            false, Actor);
        return;
    }

    // Before the rest: even a chase after a player out of sight follows a sound from inside a cabinet.
    if (SM->NotifyCabinetNoise(HeardLocation, Stimulus.Tag == TEXT("Door")))
    {
        SM->RememberHeardClue(HeardLocation, Stimulus.Strength);
        return;
    }

    const EEnemyStateType State = SM->GetCurrentState();
    if (SM->IsInDefensiveState() || State == EEnemyStateType::Dead ||
        State == EEnemyStateType::EvadeImpact ||
        State == EEnemyStateType::BreachDoor ||
        State == EEnemyStateType::Chase || State == EEnemyStateType::Attack)
    {
        return;
    }

    // Generic sounds cannot override a sight-confirmed or inferred player goal.
    if (SM->HasPriorityPlayerPositionMemory()) return;

    // Footsteps, Reloading and other ordinary gameplay cues.
    SM->RememberHeardClue(HeardLocation, Stimulus.Strength);
    SM->SetLastHeardLocation(HeardLocation);
    if (UEnemyStateMachineComponent::IsStrategyOwnedState(State))
    {
        // An ambush or stalk keeps its plan; the new clue goes to the next decision.
        SM->RequestStrategyEvaluation(EEnemyTransitionReason::HearingClue);
        return;
    }
    if (State == EEnemyStateType::Investigate)
    {
        SM->ResumeInvestigation();
        return;
    }
    SM->RequestStateTransition(EEnemyStateType::Investigate,
        EEnemyTransitionReason::HearingClue, EEnemyTransitionPriority::Strategy);
}

bool AEnemyBaseAIController::FindGroundNavLocation(
    const FVector& InputLocation, FVector& OutLocation) const
{
    UWorld* World = GetWorld();
    if (!World) return false;

    const FVector TraceEnd = InputLocation - FVector::UpVector * GroundTraceDepth;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(AIMoveGroundTrace), false);
    if (const APawn* pawn = GetPawn()) Params.AddIgnoredActor(pawn);

    UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(World);
    if (!Nav) return false;

    // Under a low ceiling the first trace starts above it and hits its top side,
    // so the second one starts at the location itself.
    for (const float StartHeight : { GroundTraceHeight, 0.f })
    {
        FHitResult GroundHit;
        FNavLocation Projected;
        if (World->LineTraceSingleByChannel(GroundHit, InputLocation + FVector::UpVector * StartHeight,
                TraceEnd, ECC_Visibility, Params) &&
            Nav->ProjectPointToNavigation(GroundHit.ImpactPoint, Projected, NavProjectionExtent))
        {
            OutLocation = Projected.Location;
            return true;
        }
    }
    return false;
}

AEnemyBase* AEnemyBaseAIController::GetEnemyCharacter() const
{
    return Cast<AEnemyBase>(GetPawn());
}

void AEnemyBaseAIController::ResetChaseMoveCache()
{
    ChaseMoveTarget.Reset();
    ChaseMoveRequestID = FAIRequestID::InvalidRequest;
    bChaseMoveUsesFallback = false;
    bChaseMoveReachedGoal = false;
    bPreferChaseNavFallback = false;
    ChaseTargetLocationAtRequest = FVector::ZeroVector;
    ChasePawnLocationAtProgress = FVector::ZeroVector;
    LastChaseMoveRequestTime = -BIG_NUMBER;
    LastChaseProgressTime = -BIG_NUMBER;
}

void AEnemyBaseAIController::LogChaseMoveFailure(const TCHAR* Reason, AActor* Target) const
{
    if (!bLogChaseMoveDiagnostics || !GetWorld()) return;
    const float Now = GetWorld()->GetTimeSeconds();
    if (Now - LastChaseFailureLogTime < 1.5f) return;
    LastChaseFailureLogTime = Now;

    const APawn* pawn = GetPawn();
    const ACharacter* CharacterPawn = Cast<ACharacter>(pawn);
    const UCharacterMovementComponent* Movement =
        CharacterPawn ? CharacterPawn->GetCharacterMovement() : nullptr;
    UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());

    bool bAgentOnNav = false;
    bool bTargetOnNav = false;
    if (Nav && pawn && IsValid(Target))
    {
        FNavLocation Projected;
        bAgentOnNav = Nav->ProjectPointToNavigation(
            pawn->GetActorLocation(), Projected, ChaseNavProjectionExtent);
        bTargetOnNav = Nav->ProjectPointToNavigation(
            Target->GetActorLocation(), Projected, ChaseNavProjectionExtent);
    }

    UE_LOG(LogTemp, Warning,
        TEXT("[EnemyChase][%s] %s Target=%s Pawn=%s TargetLoc=%s "
            "Nav=%d PawnOnNav=%d TargetOnNav=%d Following=%d "
            "MovementMode=%d MaxSpeed=%.1f Velocity=%.1f"),
        *GetName(), Reason, *GetNameSafe(Target),
        pawn ? *pawn->GetActorLocation().ToString() : TEXT("None"),
        IsValid(Target) ? *Target->GetActorLocation().ToString() : TEXT("None"),
        Nav != nullptr, bAgentOnNav, bTargetOnNav, IsFollowingAPath(),
        Movement ? static_cast<int32>(Movement->MovementMode) : -1,
        Movement ? Movement->MaxWalkSpeed : -1.f,
        pawn ? pawn->GetVelocity().Size2D() : -1.f);
}

bool AEnemyBaseAIController::TryChaseNavmeshFallback(
    AActor* Target, const FVector& TargetLocation)
{
    UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
    if (!Nav)
    {
        LogChaseMoveFailure(TEXT("NavigationSystem missing"), Target);
        return false;
    }

    FNavLocation ProjectedGoal;
    if (!Nav->ProjectPointToNavigation(
        TargetLocation, ProjectedGoal, ChaseNavProjectionExtent))
    {
        LogChaseMoveFailure(TEXT("Target cannot be projected onto NavMesh"), Target);
        return false;
    }

    // Reject a floor on the other side of a large gap or very distant island.
    if (FVector::Dist2D(TargetLocation, ProjectedGoal.Location) >
        FMath::Max(ChaseNavProjectionExtent.X, ChaseNavProjectionExtent.Y))
    {
        LogChaseMoveFailure(TEXT("Projected goal is too far from player"), Target);
        return false;
    }

    FAIMoveRequest Request;
    Request.SetGoalLocation(ProjectedGoal.Location);
    Request.SetUsePathfinding(true);
    Request.SetProjectGoalLocation(false); // Already projected by NavSystem.
    Request.SetAllowPartialPath(false);
    Request.SetAcceptanceRadius(ChaseMoveAcceptanceRadius);

    FNavPathSharedPtr Path;
    const FPathFollowingRequestResult MoveResult = MoveTo(Request, &Path);
    if (MoveResult.Code == EPathFollowingRequestResult::Failed)
    {
        LogChaseMoveFailure(TEXT("Projected-position MoveTo failed"), Target);
        return false;
    }

    ChaseMoveRequestID = MoveResult.MoveId;
    bChaseMoveUsesFallback = true;
    bChaseMoveReachedGoal = (MoveResult.Code == EPathFollowingRequestResult::AlreadyAtGoal);

    if (bLogChaseMoveDiagnostics)
    {
        UE_LOG(LogTemp, Log,
            TEXT("[EnemyChase][%s] NavMesh fallback accepted: %s Result=%d"),
            *GetName(), *ProjectedGoal.Location.ToString(),
            static_cast<int32>(MoveResult.Code));
    }
    return true;
}

void AEnemyBaseAIController::MoveToTarget(AActor* Target)
{
    if (!IsValid(Target) || !IsValid(GetPawn()) || !GetWorld()) return;

    const float Now = GetWorld()->GetTimeSeconds();
    const FVector TargetLocation = Target->GetActorLocation();
    const FVector PawnLocation = GetPawn()->GetActorLocation();
    const bool bTargetChanged = ChaseMoveTarget.Get() != Target;

    if (bTargetChanged)
    {
        ResetChaseMoveCache();
        ChaseMoveTarget = Target;
    }

    const bool bTargetMoved = FVector::DistSquared2D(TargetLocation, ChaseTargetLocationAtRequest) >=
        FMath::Square(ChaseFallbackRetargetDistance);

    if (!bTargetChanged && IsFollowingAPath())
    {
        // An Actor goal is followed by the engine as it moves; do not
        // cancel the current chase path by reissuing MoveTo every Tick.
        if (!bChaseMoveUsesFallback || !bTargetMoved)
        {
            // Detect a path that is technically running but produces no motion.
            if (FVector::DistSquared2D(PawnLocation, ChasePawnLocationAtProgress) >=
                FMath::Square(ChaseProgressThreshold))
            {
                ChasePawnLocationAtProgress = PawnLocation;
                LastChaseProgressTime = Now;
            }
            else if (Now - LastChaseProgressTime >= ChaseStuckTime &&
                FVector::Dist2D(PawnLocation, TargetLocation) >
                ChaseMoveAcceptanceRadius + 100.f)
            {
                LogChaseMoveFailure(TEXT("Stalled while following chase path"), Target);
                // Abandon only the stuck path. Next attempt uses projected Nav goal.
                ChaseMoveRequestID = FAIRequestID::InvalidRequest;
                StopMovement();
                bPreferChaseNavFallback = true;
                LastChaseMoveRequestTime = Now - ChaseMoveRetryInterval;
                LastChaseProgressTime = Now;
            }
            else
            {
                return;
            }

            if (IsFollowingAPath()) return;
        }
    }

    // No per-Tick path requests, even when navigation fails.
    if (Now - LastChaseMoveRequestTime < ChaseMoveRetryInterval) return;

    // At goal: wait until player moves away; otherwise unnecessary MoveTo
    // requests repeat while we stand in melee distance.
    if (bChaseMoveReachedGoal && !bTargetMoved &&
        FVector::Dist2D(PawnLocation, TargetLocation) <=
        ChaseMoveAcceptanceRadius + 100.f)
    {
        return;
    }

    LastChaseMoveRequestTime = Now;
    ChaseTargetLocationAtRequest = TargetLocation;
    ChasePawnLocationAtProgress = PawnLocation;
    LastChaseProgressTime = Now;
    ChaseMoveRequestID = FAIRequestID::InvalidRequest;
    bChaseMoveReachedGoal = false;

    // If the actor-target request failed previously, try the on-NavMesh goal.
    // After player movement during projected fallback, retry Actor mode.
    // Do not immediately retry Actor if an Actor path just stalled/failed.
    if (bTargetMoved && bChaseMoveUsesFallback) bPreferChaseNavFallback = false;

    if (!bPreferChaseNavFallback)
    {
        FAIMoveRequest Request;
        Request.SetGoalActor(Target);
        Request.SetUsePathfinding(true);
        Request.SetAllowPartialPath(false);
        Request.SetAcceptanceRadius(ChaseMoveAcceptanceRadius);

        FNavPathSharedPtr Path;
        const FPathFollowingRequestResult MoveResult = MoveTo(Request, &Path);
        if (MoveResult.Code != EPathFollowingRequestResult::Failed)
        {
            ChaseMoveRequestID = MoveResult.MoveId;
            bChaseMoveUsesFallback = false;
            bChaseMoveReachedGoal = MoveResult.Code == EPathFollowingRequestResult::AlreadyAtGoal;
            return;
        }

        LogChaseMoveFailure(TEXT("Actor MoveTo FAILED; trying NavMesh fallback"), Target);
        bPreferChaseNavFallback = true;
    }

    TryChaseNavmeshFallback(Target, TargetLocation);
}

void AEnemyBaseAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
    Super::OnMoveCompleted(RequestID, Result);

    if (RequestID != ChaseMoveRequestID)
    {
        // Location moves (Search, Investigate...) report back by id; the Chase cache is separate.
        if (Result.Code != EPathFollowingResult::Success)
        {
            UE_LOG(LogEnemyAI, Verbose, TEXT("[%s] location move %u ended: %s"),
                *GetNameSafe(GetPawn()), RequestID.GetID(), *Result.ToString());
        }
        OnLocationMoveFinished.Broadcast(RequestID, Result.Code);
        return;
    }

    ChaseMoveRequestID = FAIRequestID::InvalidRequest;
    bChaseMoveReachedGoal = Result.Code == EPathFollowingResult::Success;

    if (Result.Code != EPathFollowingResult::Success)
    {
        bPreferChaseNavFallback = true;
        LogChaseMoveFailure(TEXT("Chase path finished unsuccessfully"), ChaseMoveTarget.Get());
    }
}

bool AEnemyBaseAIController::MoveToCombatDodgeLocation(
    const FVector& Location, float AcceptanceRadius)
{
    ResetChaseMoveCache();
    if (!IsValid(GetPawn()) || !GetWorld()) return false;

    FAIMoveRequest Request;
    Request.SetGoalLocation(Location);
    Request.SetAcceptanceRadius(FMath::Max(20.f, AcceptanceRadius));
    Request.SetUsePathfinding(true);
    Request.SetProjectGoalLocation(false); // StateMachine already projected it.
    Request.SetAllowPartialPath(false);

    FNavPathSharedPtr Path;
    const FPathFollowingRequestResult Result = MoveTo(Request, &Path);
    return Result.Code != EPathFollowingRequestResult::Failed;
}

bool AEnemyBaseAIController::MoveToDoorBreachPosition(const FVector& Location, float AcceptanceRadius)
{
    ResetChaseMoveCache();
    if (!IsValid(GetPawn()) || !GetWorld()) return false;
    FAIMoveRequest Request;
    Request.SetGoalLocation(Location);
    Request.SetUsePathfinding(true);
    Request.SetProjectGoalLocation(false); // projected by state machine
    Request.SetAllowPartialPath(false);
    Request.SetAcceptanceRadius(FMath::Max(20.f, AcceptanceRadius));
    // Otherwise the capsule radius is added and the Enemy stops out of reach of the door.
    Request.SetReachTestIncludesAgentRadius(false);

    FNavPathSharedPtr Path;
    const FPathFollowingRequestResult Result = MoveTo(Request, &Path);
    return Result.Code != EPathFollowingRequestResult::Failed;
}

void AEnemyBaseAIController::MoveToLocationPoint(const FVector& Location, float AcceptanceRadius)
{
    ResetChaseMoveCache();
    FAIMoveRequest Request;
    Request.SetGoalLocation(Location);
    Request.SetProjectGoalLocation(true);
    Request.SetAcceptanceRadius(FMath::Max(0.f, AcceptanceRadius));
    Request.SetUsePathfinding(true);
    FNavPathSharedPtr Path;
    MoveTo(Request, &Path);
}

bool AEnemyBaseAIController::MoveToExactLocationPoint(const FVector& Location, float AcceptanceRadius)
{
    ResetChaseMoveCache();
    FAIMoveRequest Request;
    Request.SetGoalLocation(Location);
    Request.SetProjectGoalLocation(true);
    Request.SetAcceptanceRadius(FMath::Max(0.f, AcceptanceRadius));
    Request.SetReachTestIncludesAgentRadius(false);
    Request.SetUsePathfinding(true);
    Request.SetAllowPartialPath(false);
    FNavPathSharedPtr Path;
    return MoveTo(Request, &Path).Code != EPathFollowingRequestResult::Failed;
}

FAIRequestID AEnemyBaseAIController::MoveToLocationPoint_Upgrade(
    const FVector& Location, float AcceptanceRadius, bool bExact)
{
    ResetChaseMoveCache();
    FVector GroundLocation;
    if (!FindGroundNavLocation(Location, GroundLocation))
    {
        // Keep legacy behavior: no new path when correction fails.
        UE_LOG(LogEnemyAI, Verbose, TEXT("MoveToLocationPoint_Upgrade: no ground-nav point for %s"),
            *Location.ToString());
        return FAIRequestID::InvalidRequest;
    }

    FAIMoveRequest Request;
    Request.SetGoalLocation(GroundLocation);
    Request.SetAcceptanceRadius(FMath::Max(0.f, AcceptanceRadius));
    Request.SetUsePathfinding(true);
    Request.SetProjectGoalLocation(false);
    Request.SetAllowPartialPath(false);
    // Exact: the capsule radius is not added to the acceptance radius.
    Request.SetReachTestIncludesAgentRadius(!bExact);
    FNavPathSharedPtr Path;
    const FPathFollowingRequestResult Result = MoveTo(Request, &Path);
    return Result.Code == EPathFollowingRequestResult::Failed ? FAIRequestID::InvalidRequest : Result.MoveId;
}

FPathFollowingRequestResult AEnemyBaseAIController::MoveTo(const FAIMoveRequest& MoveRequest, FNavPathSharedPtr* OutPath)
{
    const AEnemyBase* EnemyCharacter = GetEnemyCharacter();
    if (EnemyCharacter && EnemyCharacter->GetStateMachineComponent() && EnemyCharacter->GetStateMachineComponent()->IsTraversing()) { return FPathFollowingRequestResult(); }
    return Super::MoveTo(MoveRequest, OutPath);
}

void AEnemyBaseAIController::StopAIMovement()
{
    ResetChaseMoveCache();
    StopMovement();
}

void AEnemyBaseAIController::DisablePerception()
{
    StopLightObservation();
    if (AIPerceptionComponent)
    {
        AIPerceptionComponent->Deactivate();
        AIPerceptionComponent->SetComponentTickEnabled(false);
    }
}

// -----------------------------------------------------------------------------
// Light is a separate VISUAL cue. It is never reported as UAISense_Hearing.
// Registered player lights only; no TActorIterator on AI Tick.
// -----------------------------------------------------------------------------
void AEnemyBaseAIController::StartLightObservation()
{
    if (!GetWorld() || !HasAuthority() || !GetPawn()) return;
    bObservationEnabled = true;
    // Restarting the timer after loading a different row must not leave the
    // previous sampling cadence active.
    GetWorld()->GetTimerManager().ClearTimer(LightObservationTimerHandle);
    const float Interval = FMath::Max(0.1f, LightObservationInterval);
    GetWorld()->GetTimerManager().SetTimer(
        LightObservationTimerHandle, this,
        &AEnemyBaseAIController::PollVisiblePlayerLights,
        Interval, true, FMath::FRandRange(0.05f, Interval));
}

void AEnemyBaseAIController::StopLightObservation()
{
    bObservationEnabled = false;
    GasBlockedSightActors.Reset();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(LightObservationTimerHandle);
    LastObservedSpotLight.Reset();
}

bool AEnemyBaseAIController::CanObserveLightPoint(
    const FVector& EyeLocation, const FVector& Point,
    const AActor* Emitter, const AActor* Player, const AActor* SurfaceActor,
    const FVector& LitSurfaceNormal) const
{
    const AEnemyBase* Enemy = GetEnemyCharacter();
    if (!IsValid(Enemy) || !GetWorld() || IsBlinded()) return false;

    if (UGasSystemSubsystem::BlocksSight(GetWorld(), EyeLocation, Point, GasSightOpticalDepthThreshold)) return false;

    const FVector ToPoint = Point - EyeLocation;
    if (ToPoint.IsNearlyZero()) return true;

    const FVector Facing = Enemy->GetActorForwardVector().GetSafeNormal();
    const float FacingDot = FVector::DotProduct(Facing, ToPoint.GetSafeNormal());
    if (FacingDot < FMath::Cos(FMath::DegreesToRadians(
        FMath::Clamp(LightObservationHalfFOV, 0.f, 179.f)))) return false;

    FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyLightObservationLOS), false);
    Params.AddIgnoredActor(Enemy);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(
        Hit, EyeLocation, Point, ECC_Visibility, Params)) return true;

    // The player can occlude a lamp worn on their body; the first actor is
    // still physically the player, not an invisible wall.
    if (!SurfaceActor && (Hit.GetActor() == Emitter || Hit.GetActor() == Player))
    {
        return true; // Looking at emitter, possibly with carrier in front.
    }
    if (SurfaceActor && Hit.GetActor() == SurfaceActor &&
        FVector::DistSquared(Hit.ImpactPoint, Point) < FMath::Square(16.f) &&
        FVector::DotProduct(Hit.ImpactNormal, LitSurfaceNormal) > 0.7f)
    {
        return true; // The same ILLUMINATED face, not the back of a thin wall.
    }
    return false;
}

bool AEnemyBaseAIController::TryObserveSpotLight(
    const USpotLightComponent* Light, const AActor* Emitter, const AActor* Player,
    FVector& OutEstimatedPosition, bool& bOutEmitterDirectlyVisible,
    float& OutScore) const
{
    const AEnemyBase* Enemy = GetEnemyCharacter();
    if (!IsValid(Light) || !IsValid(Enemy) || !GetWorld() ||
        !IsValid(Emitter) || !IsValid(Player) || !Light->IsVisible() ||
        Light->Intensity < MinimumVisibleLightIntensity) return false;

    FVector EyeLocation;
    FRotator EyeRotation;
    Enemy->GetActorEyesViewPoint(EyeLocation, EyeRotation);

    const FVector LightOrigin = Light->GetComponentLocation();
    const FVector BeamForward = Light->GetForwardVector().GetSafeNormal();
    const float EffectiveBeamRadius = FMath::Min(
        Light->AttenuationRadius, LightMaxBeamTraceLength);
    if (EffectiveBeamRadius <= 50.f) return false;
    if (FVector::DistSquared(EyeLocation, LightOrigin) >
        FMath::Square(EffectiveBeamRadius + LightPatchDetectionRange)) return false;

    // Light illuminating the enemy: source position is visually discernible.
    // No LOS -> no direct identification through walls.
    const FVector LightToEnemy = EyeLocation - LightOrigin;
    const float DirectDistance = LightToEnemy.Size();
    const float ConeThreshold = FMath::Cos(FMath::DegreesToRadians(
        FMath::Clamp(Light->OuterConeAngle, 0.f, 89.f)));
    if (DirectDistance > 5.f &&
        DirectDistance <= FMath::Min(LightSourceDetectionRange, EffectiveBeamRadius) &&
        FVector::DotProduct(BeamForward, LightToEnemy / DirectDistance) >= ConeThreshold &&
        CanObserveLightPoint(EyeLocation, LightOrigin, Emitter, Player))
    {
        const FVector2D Error = FMath::RandPointInCircle(LightEstimateLocationError);
        OutEstimatedPosition = LightOrigin + FVector(Error.X, Error.Y, 0.f);
        bOutEmitterDirectlyVisible = true;
        OutScore = 2.0f - (DirectDistance / FMath::Max(100.f, LightSourceDetectionRange));
        return true;
    }

    if (!bDetectLightOnSurfaces) return false;

    // Approximate the visible pool of spotlight illumination. This is NOT a
    // readback of the rendered screen, GI, bounced light or Niagara emission.
    const float HalfConeRadians = FMath::DegreesToRadians(
        FMath::Clamp(Light->OuterConeAngle * 0.67f, 1.f, 70.f));
    const float Tangent = FMath::Tan(HalfConeRadians);
    const FVector Right = Light->GetRightVector();
    const FVector Up = Light->GetUpVector();
    const FVector2D Offsets[] = {
        FVector2D(0.f, 0.f), FVector2D(-0.7f, 0.f),
        FVector2D(0.7f, 0.f), FVector2D(0.f, -0.7f), FVector2D(0.f, 0.7f)
    };

    float BestScore = -BIG_NUMBER;
    FVector BestEstimate = FVector::ZeroVector;
    const int32 Count = FMath::Clamp(LightBeamTraceCount, 1, 5);

    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FVector2D& Offset = Offsets[Index];
        const FVector Direction = (BeamForward +
            Right * (Offset.X * Tangent) + Up * (Offset.Y * Tangent)).GetSafeNormal();

        // Ignore source and its carrier in the forward beam cast only.
        FCollisionQueryParams BeamParams(SCENE_QUERY_STAT(EnemySpotLightSurface), false);
        BeamParams.AddIgnoredActor(Emitter);
        BeamParams.AddIgnoredActor(Player);
        FHitResult SurfaceHit;
        if (!GetWorld()->LineTraceSingleByChannel(
            SurfaceHit, LightOrigin + Direction * 10.f,
            LightOrigin + Direction * EffectiveBeamRadius,
            ECC_Visibility, BeamParams)) continue;

        const AActor* SurfaceActor = SurfaceHit.GetActor();
        if (!IsValid(SurfaceActor) || SurfaceActor == Enemy ||
            SurfaceActor->IsA(APawn::StaticClass())) continue;

        // Strongly grazing hits do not form a reliable visible light patch.
        if (FVector::DotProduct(SurfaceHit.ImpactNormal, -Direction) < 0.15f) continue;

        const FVector Patch = SurfaceHit.ImpactPoint + SurfaceHit.ImpactNormal * 8.f;
        const float ObserverDist = FVector::Dist(EyeLocation, Patch);
        if (ObserverDist > LightPatchDetectionRange ||
            !CanObserveLightPoint(EyeLocation, Patch, Emitter, Player,
                SurfaceActor, SurfaceHit.ImpactNormal))
        {
            continue;
        }

        // A reflected light cue traverses two gas segments: lamp -> patch -> eye.
        if (const UGasSystemSubsystem* Gas = GetWorld()->GetSubsystem<UGasSystemSubsystem>())
        {
            const float OpticalDepth = Gas->GetOpticalDepth(LightOrigin, Patch) +
                Gas->GetOpticalDepth(Patch, EyeLocation);
            if (OpticalDepth >= FMath::Max(0.01f, GasSightOpticalDepthThreshold)) continue;
        }

        // If only the pool of light is visible, the source direction/distance
        // is uncertain. Investigate an estimated point on the illuminated side
        // of the surface; NEVER use Player->GetActorLocation().
        const float PatchScore = 1.f - ObserverDist / FMath::Max(100.f, LightPatchDetectionRange);
        if (PatchScore > BestScore)
        {
            BestScore = PatchScore;
            BestEstimate = SurfaceHit.ImpactPoint + SurfaceHit.ImpactNormal * 260.f;
        }
    }

    if (BestScore <= -BIG_NUMBER / 2.f) return false;
    const FVector2D Error = FMath::RandPointInCircle(LightEstimateLocationError);
    OutEstimatedPosition = BestEstimate + FVector(Error.X, Error.Y, 0.f);
    bOutEmitterDirectlyVisible = false;
    OutScore = BestScore;
    return true;
}

void AEnemyBaseAIController::PollChemLights(UEnemyStateMachineComponent& SM)
{
    const UChemLightSubsystem* Sticks = GetWorld()->GetSubsystem<UChemLightSubsystem>();
    if (!Sticks || Sticks->GetCount() == 0 || !SM.CanNoticeChemLights()) return;

    FVector Eyes;
    FRotator Unused;
    GetEnemyCharacter()->GetActorEyesViewPoint(Eyes, Unused);
    TArray<AChemLightMarker*> Near;
    Sticks->FindWithin(Eyes, SM.GetChemLightNoticeRange(), Near);
    for (const AChemLightMarker* Stick : Near)
    {
        if (!SM.KnowsChemLight(*Stick) && CanObserveLightPoint(Eyes, Stick->GetGlowLocation(), Stick, Stick)) { SM.NotifyChemLightSeen(*Stick); }
    }
}

void AEnemyBaseAIController::PollVisiblePlayerLights()
{
    PollGasFilteredSight();
    AEnemyBase* Enemy = GetEnemyCharacter();
    if (!IsValid(Enemy) || Enemy->IsDead() || !GetWorld()) return;
    UEnemyStateMachineComponent* SM = Enemy->GetStateMachineComponent();
    if (IsValid(SM)) { PollChemLights(*SM); }
    if (!IsValid(SM) || SM->IsTargetCurrentlyVisible() || SM->IsInDefensiveState() ||
        SM->GetCurrentState() == EEnemyStateType::Dead) return;

    UEnemyLightSourceSubsystem* Registry = GetWorld()->GetSubsystem<UEnemyLightSourceSubsystem>();
    if (!Registry) return;

    TArray<FEnemyRegisteredSpotLight> Sources;
    Registry->GetActivePlayerSpotLights(Sources);

    bool bFound = false;
    float BestScore = -BIG_NUMBER;
    FVector BestEstimate = FVector::ZeroVector;
    bool bBestDirect = false;
    USpotLightComponent* BestLight = nullptr;

    for (const FEnemyRegisteredSpotLight& Entry : Sources)
    {
        const AActor* Player = Entry.PlayerActor.Get();
        const AActor* Emitter = Entry.EmitterActor.Get();
        USpotLightComponent* Light = Entry.Light.Get();
        if (!IsValid(Player) || !IsValid(Emitter) || !IsValid(Light)) continue;

        // Limit event origin to the player's own light sources, never an
        // ambient/world spotlight or a hostile enemy's equipment.
        if (!Player->IsA(ACharacterPlayer::StaticClass()) &&
            !Player->ActorHasTag(TEXT("Player"))) continue;

        FVector Candidate;
        bool bDirect = false;
        float Score = -BIG_NUMBER;
        if (TryObserveSpotLight(Light, Emitter, Player, Candidate, bDirect, Score) &&
            (!bFound || Score > BestScore))
        {
            bFound = true;
            BestScore = Score;
            BestEstimate = Candidate;
            bBestDirect = bDirect;
            BestLight = Light;
        }
    }
    if (!bFound || !BestLight) return;

    const float Now = GetWorld()->GetTimeSeconds();
    const bool bNewLight = LastObservedSpotLight.Get() != BestLight;
    const bool bMovedSignificantly = FVector::DistSquared2D(
        LastSubmittedLightEstimate, BestEstimate) >=
        FMath::Square(LightObservationRetargetDistance);
    if (!bNewLight && !bMovedSignificantly &&
        Now - LastLightSubmissionTime < LightObservationReportCooldown) return;

    LastObservedSpotLight = BestLight;
    LastSubmittedLightEstimate = BestEstimate;
    LastLightSubmissionTime = Now;
    SM->NotifyPlayerLightObserved(BestEstimate, bBestDirect, BestLight->GetOwner());

#if ENABLE_DRAW_DEBUG
    if (bDrawLightObservationDebug && EnemyAIConsole::ShouldDrawOverhead())
    {
        DrawDebugSphere(GetWorld(), BestEstimate, 24.f, 8,
            bBestDirect ? FColor::Yellow : FColor::Cyan, false,
            LightObservationInterval + 0.2f);
    }
#endif
}
