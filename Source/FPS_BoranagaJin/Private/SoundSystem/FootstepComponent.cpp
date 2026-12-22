#include "SoundSystem/FootstepComponent.h"

#include "SoundSystem/GameAudioSubsystem.h"

#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
//#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicalMaterials/PhysicalMaterial.h"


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

void UFootstepComponent::PlayFootstep(FName FootSocketName)
{
	if (!IsValid(PawnOwner))
	{
		return;
	}

	FHitResult HitResult;

	if (!TraceGround(FootSocketName, HitResult))
	{
		return;
	}

	const EPhysicalSurface SurfaceType =
		GetSurfaceType(HitResult);

	PlayFootstepSound(
		SurfaceType,
		HitResult.ImpactPoint
	);

	if (bReportNoise)
	{
		ReportFootstepNoise(
			HitResult.ImpactPoint
		);
	}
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






