#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SoundSystem/SoundID.h"
#include "FootstepComponent.generated.h"

//class ACharacter; //TODO: APawn으로 대체
class APawn;
class ACharacterPlayer;

DECLARE_LOG_CATEGORY_EXTERN(LogFootstep, Log, All);

/** Footsteps played by UAnimNotify_Footstep (Enemies). The player has its own FPlayerFootstepSettings. */
USTRUCT(BlueprintType)
struct FAnimFootstepSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep")
	bool bEnable = true;

	/** Slower than this: no footstep (the walk animation fades out while the owner already stands). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", Units = "cm/s"))
	float MinSpeed = 40.f;

	/** While Walk and Run blend, both of them send their steps. The second one within this time is dropped. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", Units = "s"))
	float MinInterval = 0.2f;

	/** Volume and pitch go from Quiet at QuietSpeed to Loud at LoudSpeed. They multiply the values of the sound data asset. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", Units = "cm/s"))
	float QuietSpeed = 150.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0", Units = "cm/s"))
	float LoudSpeed = 600.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float QuietVolume = 0.45f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.0"))
	float LoudVolume = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.01"))
	float QuietPitch = 0.95f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (ClampMin = "0.01"))
	float LoudPitch = 1.05f;

	/** X = volume, Y = pitch. */
	FVector2f GetVolumeAndPitch(float Speed) const;
};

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
	/** Called by UAnimNotify_Footstep. Returns false when no step was made (standing, in the air, too soon, no ground). */
	bool PlayFootstep(FName FootSocketName);
	const FAnimFootstepSettings& GetAnimFootstepSettings() const { return AnimFootstep; }
	FName GetFootstepProfile() const { return FootstepProfile; }
	void SetFootstepProfile(FName InProfile) { FootstepProfile = InProfile; }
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
	/** Hand or foot on a ladder: no ground to trace. Silent while no sound is registered for the ID, the AI noise still counts. */
	void PlayLadderSound(ESoundID SoundID, const FVector& Location, float VolumeScale, float PitchScale, float NoiseScale);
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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Footstep", meta = (AllowPrivateAccess = "true"))
	FAnimFootstepSettings AnimFootstep;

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
	float LastAnimFootstepTime = -BIG_NUMBER;
	bool bCheckedSound = false;
};