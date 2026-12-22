#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SoundSystem/SoundID.h"
#include "FootstepComponent.generated.h"

//class ACharacter; //TODO: APawn으로 대체
class APawn;
class ACharacterPlayer;

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UFootstepComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UFootstepComponent();
protected:
	virtual void BeginPlay() override;
public:
	void SetFootstepMesh(USkeletalMeshComponent* InMesh);
public:
	void PlayFootstep(FName FootSocketName);
	/**
	 * Footstep at a foot position given by the caller (the player has no foot bones, see UPlayerCameraComponent).
	 * Traces the ground below FootLocation for the surface. Returns false when there is no ground there.
	 * NoiseScale multiplies NoiseLoudness when bReportNoise is on.
	 */
	bool PlayFootstepAtLocation(const FVector& FootLocation, float VolumeScale = 1.f, float PitchScale = 1.f, float NoiseScale = 1.f);
	void SetFallbackSoundID(ESoundID InSoundID) { FallbackSoundID = InSoundID; }
	/**
	 * Landing at FootLocation: plays LandSoundID (falls back to the footstep sound when it is not registered)
	 * and reports the noise like a footstep. Returns false when there is no ground there.
	 */
	bool PlayLandingAtLocation(const FVector& FootLocation, ESoundID LandSoundID, float VolumeScale = 1.f, float PitchScale = 1.f, float NoiseScale = 1.f);
private:
	bool TraceGround(FName FootSocketName, FHitResult& OutHitResult) const;
	bool TraceGroundAt(const FVector& FootLocation, FHitResult& OutHitResult) const;

	EPhysicalSurface GetSurfaceType(const FHitResult& HitResult) const;

	bool PlayFootstepSound(EPhysicalSurface SurfaceType, const FVector& Location, float VolumeScale = 1.f, float PitchScale = 1.f);

	void ReportFootstepNoise(const FVector& Location, float NoiseScale = 1.f);
private:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (AllowPrivateAccess = "true"))
	FName FootstepProfile = TEXT("Player");

	/** Played when the sound data asset has no footstep set for FootstepProfile (or no sound for the surface). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (AllowPrivateAccess = "true"))
	ESoundID FallbackSoundID = ESoundID::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Trace", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float TraceStartOffset = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|Trace", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float TraceDistance = 50.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|AI Hearing", meta = (AllowPrivateAccess = "true"))
	bool bReportNoise = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|AI Hearing", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float NoiseLoudness = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|AI Hearing", meta = (AllowPrivateAccess = "true", ClampMin = "0.0"))
	float NoiseMaxRange = 1000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep|AI Hearing", meta = (AllowPrivateAccess = "true"))
	FName NoiseTag = TEXT("Footstep");
private:
	//UPROPERTY()
	//TObjectPtr<ACharacter> CharacterOwner;
	//UPROPERTY()
	//TObjectPtr<ACharacterPlayer> CharacterOwner;
	UPROPERTY()
	TObjectPtr<APawn> PawnOwner;
	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> FootstepMesh;
};