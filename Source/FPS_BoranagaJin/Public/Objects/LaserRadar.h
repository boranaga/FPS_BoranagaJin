#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "LaserRadar.generated.h"

class ACharacterPlayer;
class ASiren;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USceneComponent;
struct FCollisionQueryParams;

UENUM(BlueprintType)
enum class ELaserRadarPattern : uint8
{
    SingleBeam, HorizontalLine, VerticalLine, Cross, Grid,
    Circle, FilledCircle, Rectangle, FilledRectangle, Custom
};

UENUM(BlueprintType)
enum class ELaserRadarMotion : uint8
{
    Fixed, Loop, PingPong
};

/** Coordinates on the normalized projection plane: X = horizontal, Y = vertical. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FLaserRadarStroke
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar")
    FVector2D Start = FVector2D(-1.0, 0.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar")
    FVector2D End = FVector2D(1.0, 0.0);
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLaserRadarFocusChanged,
    ACharacterPlayer*, Player, bool, bFocused);

/** A destructible, sampled laser projector. No player or siren source changes needed. */
UCLASS()
class FPS_BORANAGAJIN_API ALaserRadar : public ADestructibleObject
{
    GENERATED_BODY()
public:
    ALaserRadar();
    virtual void Tick(float DeltaSeconds) override;
    virtual void RestoreDestructibleObject() override;
    virtual void OnAfterLoad() override;

    UFUNCTION(BlueprintCallable, Category="Radar|Control")
    void SetRadarEnabled(bool bEnabled);

    UFUNCTION(BlueprintPure, Category="Radar|Control")
    bool IsRadarEnabled() const { return bRadarEnabled && !bDestroyed; }

    UFUNCTION(BlueprintPure, Category="Radar|Control")
    bool HasPlayerFocus() const { return bHasFocus && FocusedPlayer.IsValid(); }

    UFUNCTION(BlueprintPure, Category="Radar|Control")
    ACharacterPlayer* GetFocusedPlayer() const;

    /** Rebuild after changing pattern, sweep settings, or material at runtime. Resets scan/focus. */
    UFUNCTION(BlueprintCallable, Category="Radar|Control")
    void RefreshRadarConfiguration();

    UPROPERTY(BlueprintAssignable, Category="Radar|Events")
    FOnLaserRadarFocusChanged OnFocusChanged;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

    /** Author the neutral direction by rotating this component (+X is the laser direction). */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Radar|Components")
    TObjectPtr<USceneComponent> AimBase;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Radar|Components")
    TObjectPtr<USceneComponent> LaserPivot;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Radar|Components")
    TObjectPtr<UInstancedStaticMeshComponent> BeamInstances;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Radar|Components")
    TObjectPtr<UInstancedStaticMeshComponent> SurfaceInstances;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, SaveGame, Category="Radar|Control")
    bool bRadarEnabled = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern")
    ELaserRadarPattern Pattern = ELaserRadarPattern::HorizontalLine;

    /** Half angles of the projection plane. Full horizontal span = twice this angle. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern", meta=(ClampMin="0.0", ClampMax="80.0"))
    float HorizontalHalfAngle = 15.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern", meta=(ClampMin="0.0", ClampMax="80.0"))
    float VerticalHalfAngle = 10.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern")
    float PatternRotationDegrees = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern", meta=(ClampMin="2", ClampMax="256"))
    int32 SamplesPerStroke = 64;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern", meta=(ClampMin="2", ClampMax="16"))
    int32 GridLinesPerAxis = 5;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern", meta=(ClampMin="2", ClampMax="32"))
    int32 FillRows = 9;

    /** Maximum total sampled rays, including the optional tracking beam. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Performance", meta=(ClampMin="1", ClampMax="512"))
    int32 MaxRays = 192;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern")
    TArray<FLaserRadarStroke> CustomStrokes;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Pattern")
    TArray<FVector2D> CustomPoints;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Detection", meta=(ClampMin="1.0", Units="cm"))
    float LaserRange = 1800.f;

    /** World obstruction channel, NOT the player object channel. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Detection")
    TEnumAsByte<ECollisionChannel> OcclusionChannel = ECC_Visibility;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Detection")
    bool bTraceComplex = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Detection")
    TArray<TObjectPtr<AActor>> IgnoredOccluders;

    /** Extra radius around each sampled ray. Match to BeamRadius for a fair warning. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Detection", meta=(ClampMin="0.0", Units="cm"))
    float DetectionRadius = 3.f;

    /** 0 = every frame. No catch-up trace bursts after a hitch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Performance", meta=(ClampMin="0.0", ClampMax="0.25"))
    float UpdateInterval = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion")
    ELaserRadarMotion Motion = ELaserRadarMotion::PingPong;

    /** X = yaw, Y = pitch in AimBase's local frame. Fixed uses ScanStartAngles. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion")
    FVector2D ScanStartAngles = FVector2D(-35.0, 0.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion")
    FVector2D ScanEndAngles = FVector2D(35.0, 0.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion", meta=(ClampMin="0.0"))
    float ScanSpeed = 35.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion", meta=(ClampMin="0.0"))
    float StartHoldSeconds = 0.5f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Motion", meta=(ClampMin="0.0"))
    float EndHoldSeconds = 0.5f;

    /** Mechanical limits, relative to AimBase. Each pair is yaw/pitch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Tracking")
    FVector2D MinAimAngles = FVector2D(-75.0, -45.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Tracking")
    FVector2D MaxAimAngles = FVector2D(75.0, 45.0);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Tracking", meta=(ClampMin="0.0"))
    float TrackingSpeed = 180.f;

    /** Seconds of LOS loss allowed. Out-of-range/limit/dead targets are released immediately. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Tracking", meta=(ClampMin="0.0"))
    float LostSightGraceSeconds = 0.15f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Tracking")
    bool bShowCenterBeamWhenFocused = true;

    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Radar|Alarm")
    TArray<TObjectPtr<ASiren>> TargetSirens;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual")
    TObjectPtr<UMaterialInterface> LaserMaterial;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual")
    FLinearColor ScanColor = FLinearColor(0.02f, 0.3f, 1.f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual")
    FLinearColor FocusColor = FLinearColor(1.f, 0.025f, 0.01f, 1.f);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual", meta=(ClampMin="0.0"))
    float EmissiveStrength = 12.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual")
    bool bShowBeams = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual", meta=(ClampMin="0.1", Units="cm"))
    float BeamRadius = 3.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual")
    bool bShowSurfaceMarks = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual", meta=(ClampMin="0.1", Units="cm"))
    float SurfaceMarkRadius = 7.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual", meta=(ClampMin="0.1", Units="cm"))
    float SurfaceMarkThickness = 0.6f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Visual", meta=(ClampMin="0.0", Units="cm"))
    float SurfaceOffset = 0.6f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Radar|Debug")
    bool bDrawDebugRays = false;

private:
    struct FRayResult
    {
        FVector End = FVector::ZeroVector;
        FVector Normal = FVector::UpVector;
        bool bHit = false;
    };

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> LaserMID;

    UPROPERTY(VisibleInstanceOnly, Transient, Category="Radar|Runtime")
    bool bHasFocus = false;

    UPROPERTY(VisibleInstanceOnly, Transient, Category="Radar|Runtime")
    FVector2D CurrentAim = FVector2D::ZeroVector;

    /** Scan phase only; focus, siren requests, and visuals are reconstructed. */
    UPROPERTY(VisibleInstanceOnly, SaveGame, Category="Radar|Runtime")
    float ScanElapsed = 0.f;

    TWeakObjectPtr<ACharacterPlayer> FocusedPlayer;
    TSet<TWeakObjectPtr<ASiren>> RequestedSirens;
    TArray<FVector> PatternDirections;
    TArray<FRayResult> RayResults;
    TArray<FTransform> BeamTransforms;
    TArray<FTransform> SurfaceTransforms;
    float UpdateAccumulator = 0.f;
    float LostSightTime = 0.f;
    bool bReturningToScan = false;
    bool bRuntimeReady = false;
    bool bStopping = false;

    void BuildPattern();
    void SetupVisualMaterial();
    void UpdateVisualColor();
    void HideVisuals();
    void UpdateVisuals(const FVector& Origin);
    void ResetRuntime(bool bResetScan);
    void UpdateRadar(float Dt);
    void UpdateScanAim(float Dt);
    FVector2D EvaluateScan(float Dt);
    FVector2D ClampAim(const FVector2D& Angles) const;
    FVector2D StepAim(const FVector2D& From, const FVector2D& To, float MaxDelta) const;
    void ApplyAim();
    void GatherPlayers(TArray<ACharacterPlayer*>& OutPlayers, FCollisionQueryParams& Query) const;
    bool GetTrackingAim(ACharacterPlayer* Player, FVector2D& OutAim, FVector& OutPoint) const;
    bool HasClearSight(const FVector& Point, const FCollisionQueryParams& Query) const;
    void TracePattern(const FCollisionQueryParams& Query);
    ACharacterPlayer* FindDetectedPlayer(const TArray<ACharacterPlayer*>& Players,
        const FCollisionQueryParams& Query) const;
    void SetFocus(ACharacterPlayer* Player, bool bNotify = true);
    void SyncSirenRequests();
    void ReleaseSirenRequests();
};
