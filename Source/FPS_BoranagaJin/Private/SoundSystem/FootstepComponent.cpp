#include "SoundSystem/FootstepComponent.h"

#include "SoundSystem/GameAudioSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
//#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

DEFINE_LOG_CATEGORY(LogFootstep);

FVector2f FAnimFootstepSettings::GetVolumeAndPitch(float Speed) const
{
	const float Alpha = LoudSpeed > QuietSpeed ? FMath::Clamp((Speed - QuietSpeed) / (LoudSpeed - QuietSpeed), 0.f, 1.f) : 1.f;
	return FVector2f(FMath::Lerp(QuietVolume, LoudVolume, Alpha), FMath::Lerp(QuietPitch, LoudPitch, Alpha));
}

UFootstepComponent::UFootstepComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UFootstepComponent::BeginPlay()
{
	Super::BeginPlay();

	PawnOwner = Cast<APawn>(GetOwner());

	if (!IsValid(PawnOwner))
	{
		UE_LOG(
			LogTemp,
			Error,
			TEXT("UFootstepComponent: Owner must be ACharacter. Owner: %s"),
			*GetNameSafe(GetOwner())
		);
	}
}

void UFootstepComponent::SetFootstepMesh(USkeletalMeshComponent* InMesh)
{
	FootstepMesh = InMesh;
}

bool UFootstepComponent::PlayFootstep(FName FootSocketName)
{
	if (!IsValid(PawnOwner) || !GetWorld() || !AnimFootstep.bEnable) { return false; }

	const float Speed = PawnOwner->GetVelocity().Size2D();
	const float Now = GetWorld()->GetTimeSeconds();
	const UPawnMovementComponent* Movement = PawnOwner->GetMovementComponent();
	if (Speed < AnimFootstep.MinSpeed || Now - LastAnimFootstepTime < AnimFootstep.MinInterval ||
		(Movement && Movement->IsFalling())) { return false; }

	FHitResult HitResult;

	if (!TraceGround(FootSocketName, HitResult)) { return false; }
	LastAnimFootstepTime = Now;

	const EPhysicalSurface SurfaceType =
		GetSurfaceType(HitResult);

	const FVector2f Scale = AnimFootstep.GetVolumeAndPitch(Speed);
	const bool bPlayed = PlayFootstepSound(SurfaceType, HitResult.ImpactPoint, Scale.X, Scale.Y);
	UE_LOG(LogFootstep, Verbose, TEXT("%s %s speed=%.0f surface=%d volume=%.2f pitch=%.2f played=%d"), *PawnOwner->GetName(),
		*FootSocketName.ToString(), Speed, static_cast<int32>(SurfaceType), Scale.X, Scale.Y, bPlayed);
	// Not played is normal when the listener is out of the sound's range; only missing sound data is reported.
	if (!bPlayed && !bCheckedSound)
	{
		bCheckedSound = true;
		const UGameAudioSubsystem* Audio = PawnOwner->GetGameInstance() ? PawnOwner->GetGameInstance()->GetSubsystem<UGameAudioSubsystem>() : nullptr;
		if (Audio && !Audio->HasFootstepSound(FootstepProfile, SurfaceType, FallbackSoundID))
		{
			UE_LOG(LogFootstep, Warning, TEXT("%s: no footstep sound for profile %s, surface %d. Check GameSoundDataAsset."),
				*PawnOwner->GetName(), *FootstepProfile.ToString(), static_cast<int32>(SurfaceType));
		}
	}

	if (bReportNoise)
	{
		ReportFootstepNoise(HitResult.ImpactPoint, Scale.X);
	}
	return true;
}

bool UFootstepComponent::PlayFootstepAtLocation(const FVector& FootLocation, float VolumeScale, float PitchScale, float NoiseScale)
{
	if (!IsValid(PawnOwner) || FootLocation.ContainsNaN()) { return false; }

	FHitResult HitResult;
	if (!TraceGroundAt(FootLocation, HitResult)) { return false; }

	PlayFootstepSound(GetSurfaceType(HitResult), HitResult.ImpactPoint, VolumeScale, PitchScale);
	if (bReportNoise)
	{
		ReportFootstepNoise(HitResult.ImpactPoint, NoiseScale);
	}
	// The step happened even without a registered sound (the AI noise and the trace still count).
	return true;
}

bool UFootstepComponent::PlayLandingAtLocation(const FVector& FootLocation, ESoundID LandSoundID, float VolumeScale, float PitchScale, float NoiseScale)
{
	if (!IsValid(PawnOwner) || FootLocation.ContainsNaN()) { return false; }

	FHitResult HitResult;
	if (!TraceGroundAt(FootLocation, HitResult)) { return false; }

	UGameInstance* GameInstance = PawnOwner->GetGameInstance();
	UGameAudioSubsystem* AudioSubsystem = IsValid(GameInstance) ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr;
	const bool bLandSound = IsValid(AudioSubsystem) && LandSoundID != ESoundID::None
		&& AudioSubsystem->PlaySoundAtLocation(LandSoundID, HitResult.ImpactPoint, VolumeScale, PitchScale) != nullptr;
	if (!bLandSound)
	{
		PlayFootstepSound(GetSurfaceType(HitResult), HitResult.ImpactPoint, VolumeScale, PitchScale);
	}
	if (bReportNoise)
	{
		ReportFootstepNoise(HitResult.ImpactPoint, NoiseScale);
	}
	return true;
}

void UFootstepComponent::PlayLadderSound(ESoundID SoundID, const FVector& Location, float VolumeScale, float PitchScale, float NoiseScale)
{
	if (!IsValid(PawnOwner) || Location.ContainsNaN()) { return; }
	const UGameInstance* GameInstance = PawnOwner->GetGameInstance();
	if (UGameAudioSubsystem* AudioSubsystem = IsValid(GameInstance) ? GameInstance->GetSubsystem<UGameAudioSubsystem>() : nullptr)
	{
		AudioSubsystem->PlaySoundAtLocation(SoundID, Location, VolumeScale, PitchScale);
	}
	if (bReportNoise && NoiseScale > 0.f) { ReportFootstepNoise(Location, NoiseScale); }
}

bool UFootstepComponent::TraceGround(FName FootSocketName, FHitResult& OutHitResult) const
{
	if (!IsValid(PawnOwner)) { return false; }
	if (!IsValid(FootstepMesh)) { return false; }

	FVector FootLocation;
	if (!FootSocketName.IsNone() && FootstepMesh->DoesSocketExist(FootSocketName))
	{
		FootLocation = FootstepMesh->GetSocketLocation(FootSocketName);
	}
	else
	{
		FootLocation = PawnOwner->GetActorLocation();
	}
	// The bones are not updated while the mesh is not rendered, and the foot is still a little above the ground at its
	// step. Only its horizontal position counts; the height is that of the owner's feet.
	FootLocation.Z = PawnOwner->GetNavAgentLocation().Z;

	return TraceGroundAt(FootLocation, OutHitResult);
}

bool UFootstepComponent::TraceGroundAt(const FVector& FootLocation, FHitResult& OutHitResult) const
{
	if (!IsValid(PawnOwner)) { return false; }
	UWorld* World = GetWorld();
	if (!IsValid(World)) { return false; }

	const FVector TraceStart = FootLocation + FVector::UpVector * TraceStartOffset;
	const FVector TraceEnd = FootLocation - FVector::UpVector * TraceDistance;

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(Footstep), false);
	QueryParams.AddIgnoredActor(PawnOwner);

	/*
	 * 이것이 반드시 true여야 PhysicalMaterial을 받을 수 있다.
	 */
	QueryParams.bReturnPhysicalMaterial = true;

	return World->LineTraceSingleByChannel(
		OutHitResult,
		TraceStart,
		TraceEnd,
		ECC_Visibility,
		QueryParams
	);
}

EPhysicalSurface UFootstepComponent::GetSurfaceType(
	const FHitResult& HitResult) const
{
	if (!HitResult.PhysMaterial.IsValid())
	{
		return SurfaceType_Default;
	}

	return UPhysicalMaterial::DetermineSurfaceType(
		HitResult.PhysMaterial.Get()
	);
}

bool UFootstepComponent::PlayFootstepSound(
	EPhysicalSurface SurfaceType,
	const FVector& Location,
	float VolumeScale,
	float PitchScale)
{
	if (!IsValid(PawnOwner))
	{
		return false;
	}

	UGameInstance* GameInstance =
		PawnOwner->GetGameInstance();

	if (!IsValid(GameInstance))
	{
		return false;
	}

	UGameAudioSubsystem* AudioSubsystem =
		GameInstance->GetSubsystem<UGameAudioSubsystem>();

	if (!IsValid(AudioSubsystem))
	{
		return false;
	}

	return AudioSubsystem->PlayFootstepSound(
		FootstepProfile,
		SurfaceType,
		Location,
		VolumeScale,
		PitchScale,
		FallbackSoundID
	);
}

void UFootstepComponent::ReportFootstepNoise(
	const FVector& Location,
	float NoiseScale)
{
	if (!IsValid(PawnOwner))
	{
		return;
	}

	UAISense_Hearing::ReportNoiseEvent(
		this,
		Location,
		NoiseLoudness * (FMath::IsFinite(NoiseScale) ? FMath::Max(0.f, NoiseScale) : 1.f),
		PawnOwner,
		NoiseMaxRange,
		NoiseTag
	);
}






