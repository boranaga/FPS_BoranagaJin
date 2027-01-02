#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GasSystemSubsystem.generated.h"

class ARoom;
class AGasPipe;
class ADestructibleDoor;
class APawn;

/** Single fixed-cadence gameplay simulation and room registry per world. */
UCLASS()
class FPS_BORANAGAJIN_API UGasSystemSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual void Deinitialize() override;
    void RegisterRoom(ARoom* Room);
    void UnregisterRoom(ARoom* Room);
    void InvalidateRoomLinks() { bRoomLinksDirty = true; }
    void RegisterPipe(AGasPipe* Pipe);
    void UnregisterPipe(AGasPipe* Pipe);
    ARoom* FindRoomAt(const FVector& Point) const;
    /** The same, but only rooms that have a temperature: an old gas volume inside a room must not hide it. */
    ARoom* FindTemperatureRoomAt(const FVector& Point) const;
    float GetOpticalDepth(const FVector& Start, const FVector& End) const;
    /** Smoke of a grenade: it only blocks sight. It expires by itself after Duration + FadeTime. */
    void AddSmoke(const FVector& Center, float Radius, float ExtinctionPerMeter, float GrowTime, float Duration, float FadeTime);
    static bool BlocksSight(const UWorld* World, const FVector& Start, const FVector& End, float Threshold=1.6f);
    static bool BlocksActorSight(const APawn* Observer, const AActor* Target, float Threshold=1.6f);
    /** A leaking jet that Burns(point, radius) reports as burning. See AGasPipe::TakeBurningLeak. */
    bool TakeBurningLeak(TFunctionRef<bool(const FVector&, float)> Burns, float CooldownSeconds, FVector& OutPoint);
    /** Harm time is the tail of the exposure interval after any grace period. JetPush is where a jet of gas blows the target, zero for gas in the air. */
    void ApplyGasExposure(APawn* Target, float ExposureSeconds, float HarmSeconds,
        float DamagePerSecond, AActor* Source, const FVector& Point, const FVector& JetPush = FVector::ZeroVector);
private:
    struct FRoomLink
    {
        TWeakObjectPtr<ARoom> First;
        TWeakObjectPtr<ARoom> Second;
        TArray<TWeakObjectPtr<ADestructibleDoor>> SharedDoors;
    };
    struct FSmokeVolume
    {
        FVector Center;
        float Radius;
        float Extinction;
        float GrowTime;
        float Duration;
        float FadeTime;
        double StartTime;
    };
    float GetSmokeOpticalDepth(const FVector& Start, const FVector& End) const;
    TArray<FSmokeVolume> SmokeVolumes;
    ARoom* FindRoom(const FVector& Point, bool bWithTemperature) const;
    void UpdateTemperatures(const TArray<TWeakObjectPtr<ARoom>>& RoomSnapshot);
    void RebuildRoomLinks();
    void PropagateBetweenRooms(float DeltaSeconds);
    TArray<FRoomLink> RoomLinks;
    bool bRoomLinksDirty = true;
    TSet<TWeakObjectPtr<ARoom>> Rooms;
    TSet<TWeakObjectPtr<AGasPipe>> Pipes;
    TMap<TWeakObjectPtr<APawn>, float> ProtectedSecondsThisStep;
    float Accumulator = 0.f;
    static constexpr float Step = 0.2f;
};
