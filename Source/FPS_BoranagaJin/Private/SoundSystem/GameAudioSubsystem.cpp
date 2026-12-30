#include "SoundSystem/GameAudioSubsystem.h"

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

#include "SoundSystem/GameAudioSettings.h"
#include "SoundSystem/GameSoundDataAsset.h"
#include "SoundSystem/SoundData.h"

void UGameAudioSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);

    const UGameAudioSettings* Settings = GetDefault<UGameAudioSettings>();

    if (!Settings)
    {
        return;
    }

    SoundDataAsset = Settings->SoundDataAsset.LoadSynchronous();
}

void UGameAudioSubsystem::Deinitialize()
{
    StopBGM(0.f);

    SoundDataAsset = nullptr;

    Super::Deinitialize();
}

void UGameAudioSubsystem::PlaySound2D(ESoundID SoundID)
{
    TryPlaySound2D(SoundID);
}

bool UGameAudioSubsystem::TryPlaySound2D(ESoundID SoundID)
{
    if (SoundID == ESoundID::None || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return false;
    const FGameSoundData* SoundData = GetSoundData(SoundID);
    if (!SoundData || !IsValid(SoundData->Sound))
    {
        if (!WarnedMissing2DSounds.Contains(SoundID))
        {
            WarnedMissing2DSounds.Add(SoundID);
            UE_LOG(LogTemp, Warning, TEXT("GameAudio: missing 2D sound data for %s"), *UEnum::GetValueAsString(SoundID));
        }
        return false;
    }

    const float Volume = SoundData->GetRandomizedVolume();
    const float Pitch = SoundData->GetRandomizedPitch();
    UGameplayStatics::PlaySound2D(
        this,
        SoundData->Sound,
        FMath::IsFinite(Volume) ? FMath::Max(0.f, Volume) : 1.f,
        FMath::IsFinite(Pitch) ? FMath::Max(0.01f, Pitch) : 1.f,
        0.f,
        SoundData->Concurrency,
        nullptr,
        true
    );
    return true;
}

UAudioComponent* UGameAudioSubsystem::PlaySoundAtLocation(ESoundID SoundID, const FVector& Location, float VolumeScale, float PitchScale)
{
    const FGameSoundData* SoundData = GetSoundData(SoundID);

    if (!SoundData)
    {
        return nullptr;
    }

    if (!IsValid(SoundData->Sound))
    {
        return nullptr;
    }

    return UGameplayStatics::SpawnSoundAtLocation(
        this,
        SoundData->Sound,
        Location,
        FRotator::ZeroRotator,
        FMath::Max(0.f, SoundData->GetRandomizedVolume() * (FMath::IsFinite(VolumeScale) ? FMath::Max(0.f, VolumeScale) : 1.f)),
        FMath::Max(0.01f, SoundData->GetRandomizedPitch() * (FMath::IsFinite(PitchScale) ? FMath::Max(0.01f, PitchScale) : 1.f)),
        0.f,
        SoundData->Attenuation,
        SoundData->Concurrency,
        true
    );
}

UAudioComponent* UGameAudioSubsystem::PlaySoundAttached(ESoundID SoundID, USceneComponent* AttachComponent, float VolumeScale, float PitchScale, FName AttachPoint)
{
    if (!IsValid(AttachComponent))
    {
        return nullptr;
    }

    const FGameSoundData* SoundData = GetSoundData(SoundID);

    if (!SoundData || !IsValid(SoundData->Sound))
    {
        return nullptr;
    }

    return UGameplayStatics::SpawnSoundAttached(
        SoundData->Sound,
        AttachComponent,
        AttachPoint,
        FVector::ZeroVector,
        FRotator::ZeroRotator,
        EAttachLocation::KeepRelativeOffset,
        true,
        FMath::Max(0.f, SoundData->GetRandomizedVolume() * (FMath::IsFinite(VolumeScale) ? FMath::Max(0.f, VolumeScale) : 1.f)),
        FMath::Max(0.01f, SoundData->GetRandomizedPitch() * (FMath::IsFinite(PitchScale) ? FMath::Max(0.01f, PitchScale) : 1.f)),
        0.f,
        SoundData->Attenuation,
        SoundData->Concurrency,
        true
    );
}

void UGameAudioSubsystem::PlayBGM(ESoundID SoundID, float FadeInDuration)
{
    const FGameSoundData* SoundData = GetSoundData(SoundID);

    if (!SoundData || !IsValid(SoundData->Sound))
    {
        return;
    }

    if (IsValid(CurrentBGMComponent))
    {
        CurrentBGMComponent->FadeOut(1.f, 0.f);
        CurrentBGMComponent = nullptr;
    }

    CurrentBGMComponent = UGameplayStatics::SpawnSound2D(
        this,
        SoundData->Sound,
        SoundData->VolumeMultiplier,
        SoundData->PitchMultiplier,
        0.f,
        SoundData->Concurrency,
        true,
        true
    );

    if (IsValid(CurrentBGMComponent))
    {
        CurrentBGMComponent->FadeIn(
            FadeInDuration,
            SoundData->VolumeMultiplier
        );
    }
}

void UGameAudioSubsystem::StopBGM(float FadeOutDuration)
{
    if (!IsValid(CurrentBGMComponent))
    {
        return;
    }

    if (FadeOutDuration <= 0.f)
    {
        CurrentBGMComponent->Stop();
    }
    else
    {
        CurrentBGMComponent->FadeOut(FadeOutDuration, 0.f);
    }

    CurrentBGMComponent = nullptr;
}

bool UGameAudioSubsystem::PlayFootstepSound(FName FootstepProfile, EPhysicalSurface SurfaceType, const FVector& Location,
    float VolumeScale, float PitchScale, ESoundID FallbackSoundID)
{
    if (!IsValid(SoundDataAsset)) { return false; }

    ESoundID SoundID = SoundDataAsset->FindFootstepSoundID(FootstepProfile, SurfaceType);
    if (SoundID == ESoundID::None) { SoundID = FallbackSoundID; }
    if (SoundID == ESoundID::None) { return false; }

    return PlaySoundAtLocation(SoundID, Location, VolumeScale, PitchScale) != nullptr;
}

bool UGameAudioSubsystem::HasFootstepSound(FName FootstepProfile, EPhysicalSurface SurfaceType, ESoundID FallbackSoundID) const
{
    if (!IsValid(SoundDataAsset)) { return false; }

    const ESoundID SoundID = SoundDataAsset->FindFootstepSoundID(FootstepProfile, SurfaceType);
    const FGameSoundData* SoundData = GetSoundData(SoundID != ESoundID::None ? SoundID : FallbackSoundID);
    return SoundData && IsValid(SoundData->Sound);
}

const FGameSoundData* UGameAudioSubsystem::GetSoundData(ESoundID SoundID) const
{
    if (!IsValid(SoundDataAsset))
    {
        return nullptr;
    }

    return SoundDataAsset->FindSoundData(SoundID);
}
