#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "SoundID.h"
#include "GameAudioSubsystem.generated.h"

class UAudioComponent;
class UGameSoundDataAsset;
class USoundBase;

UCLASS()
class FPS_BORANAGAJIN_API UGameAudioSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
public:
    void PlaySound2D(ESoundID SoundID);
    /** Returns whether a valid playback request was submitted, not audibility. */
    bool TryPlaySound2D(ESoundID SoundID);
    /** VolumeScale / PitchScale multiply the registered (randomized) volume and pitch. */
    UAudioComponent* PlaySoundAtLocation(ESoundID SoundID, const FVector& Location, float VolumeScale = 1.f, float PitchScale = 1.f);
    UAudioComponent* PlaySoundAttached(ESoundID SoundID, USceneComponent* AttachComponent, float VolumeScale = 1.f, float PitchScale = 1.f,
        FName AttachPoint = NAME_None);
#pragma region BGM
public:
    void PlayBGM(ESoundID SoundID, float FadeInDuration = 1.f);
    void StopBGM(float FadeOutDuration = 1.f);
private:
    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> CurrentBGMComponent;
#pragma endregion

#pragma region Footstep
public:
    /**
     * Plays the footstep of the profile for the surface. FallbackSoundID is used when the profile has no sound set
     * (or no sound for the surface). Returns whether a sound was submitted.
     */
    bool PlayFootstepSound(FName FootstepProfile, EPhysicalSurface SurfaceType, const FVector& Location,
        float VolumeScale = 1.f, float PitchScale = 1.f, ESoundID FallbackSoundID = ESoundID::None);
    /** Whether the data asset has a sound for this footstep. PlayFootstepSound also returns false when nobody can hear it. */
    bool HasFootstepSound(FName FootstepProfile, EPhysicalSurface SurfaceType, ESoundID FallbackSoundID = ESoundID::None) const;


#pragma endregion

#pragma region SoundData
private:
    const struct FGameSoundData* GetSoundData(ESoundID SoundID) const;

private:
    UPROPERTY(EditDefaultsOnly, Category = "Audio")
    TObjectPtr<UGameSoundDataAsset> SoundDataAsset;
    TSet<ESoundID> WarnedMissing2DSounds;
#pragma endregion
};
