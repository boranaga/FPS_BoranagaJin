#include "Objects/CCTVCamera.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "UObject/ConstructorHelpers.h"

ACCTVCamera::ACCTVCamera()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(3.f, 1, 5.f, 1);
	RepairSettings.Reach = 350.f;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cube"));
	IntactMesh->SetStaticMesh(Body.Object);
	IntactMesh->SetRelativeScale3D(FVector(0.32, 0.16, 0.16));

	Lens = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Lens"));
	Lens->SetupAttachment(SceneRoot);
	Lens->SetRelativeLocation(FVector(17, 0, 0));
	//Lens->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Lens->bCaptureEveryFrame = false;
	Lens->bCaptureOnMovement = false;

	InfraredLight = CreateDefaultSubobject<USpotLightComponent>(TEXT("InfraredLight"));
	InfraredLight->SetupAttachment(Lens);
	InfraredLight->SetMobility(EComponentMobility::Movable);
	InfraredLight->SetVisibility(false);
	InfraredLight->SetInnerConeAngle(45.f);
	InfraredLight->SetOuterConeAngle(65.f);
	InfraredLight->SetAttenuationRadius(3000.f);
	InfraredLight->SetUseInverseSquaredFalloff(false);
	InfraredLight->SetLightFalloffExponent(2.f);
	InfraredLight->SetIntensity(1.f);
	InfraredLight->SetSpecularScale(0.2f);
	// It is at the lens, so its shadows would never be in the picture.
	InfraredLight->SetCastShadows(false);
	InfraredLight->SetAffectGlobalIllumination(false);
	InfraredLight->SetAffectReflection(false);
	InfraredLight->SetVolumetricScatteringIntensity(0.f);
}

void ACCTVCamera::BeginPlay()
{
	Super::BeginPlay();
	CacheRestPose();
}

void ACCTVCamera::OnAfterLoad()
{
	Super::OnAfterLoad();
	SetPanTilt(PanYaw, PanPitch);
}

bool ACCTVCamera::CanTurn(FVector2D Direction) const
{
	if (!bCanTurn || IsDead())
	{
		return false;
	}
	const auto HasRoom = [](double Sign, float Value, const FFloatInterval& Limits)
	{
		return (Sign > 0.0 && Value < Limits.Max) || (Sign < 0.0 && Value > Limits.Min);
	};
	return HasRoom(Direction.X, PanYaw, YawLimits) || HasRoom(Direction.Y, PanPitch, PitchLimits);
}

void ACCTVCamera::Turn(FVector2D Direction, float DeltaTime)
{
	if (CanTurn(Direction))
	{
		const FVector2D Step = Direction * RotationSpeed * DeltaTime;
		SetPanTilt(PanYaw + Step.X, PanPitch + Step.Y);
	}
}

void ACCTVCamera::SetPanTilt(float NewYaw, float NewPitch)
{
	if (!FMath::IsFinite(NewYaw) || !FMath::IsFinite(NewPitch))
	{
		return;
	}
	PanYaw = FMath::Clamp(NewYaw, YawLimits.Min, FMath::Max(YawLimits.Min, YawLimits.Max));
	PanPitch = FMath::Clamp(NewPitch, PitchLimits.Min, FMath::Max(PitchLimits.Min, PitchLimits.Max));
	ApplyPanTilt();
}

void ACCTVCamera::CacheRestPose()
{
	if (!RestPose.IsEmpty())
	{
		return;
	}
	for (USceneComponent* Component : TArray<USceneComponent*>{ Lens, IntactMesh, BrokenMesh, FracturedMesh })
	{
		if (IsValid(Component))
		{
			RestPose.Add(Component, Component->GetRelativeTransform());
		}
	}
}

void ACCTVCamera::ApplyPanTilt()
{
	CacheRestPose();
	const FTransform* LensRest = RestPose.Find(Lens.Get());
	if (!LensRest)
	{
		return;
	}

	// Turn the lens in world yaw and pitch: with the actor's own axes, a camera placed looking down would roll.
	const FQuat Actor = SceneRoot->GetComponentQuat();
	const FQuat Rest = Actor * LensRest->GetRotation();
	const FRotator RestAngles = Rest.Rotator();
	const FQuat Wanted = FRotator(FMath::Clamp(RestAngles.Pitch + PanPitch, -89.0, 89.0),
		RestAngles.Yaw + PanYaw, RestAngles.Roll).Quaternion();
	const FQuat Local = Actor.Inverse() * Wanted * Rest.Inverse() * Actor;

	for (const TPair<TObjectKey<USceneComponent>, FTransform>& Entry : RestPose)
	{
		USceneComponent* Component = Entry.Key.ResolveObjectPtr();
		// Debris stays where it is.
		if (!Component || (Component != Lens && (!bTurnBody || bDestroyed)))
		{
			continue;
		}
		Component->SetRelativeLocationAndRotation(Local.RotateVector(Entry.Value.GetLocation()), Local * Entry.Value.GetRotation());
	}
}

void ACCTVCamera::CaptureForMonitor(UTextureRenderTarget2D* Output)
{
	if (IsDead() || !Output || !Lens->IsRegistered())
	{
		return;
	}

	// CaptureScene submits immediately so each monitor can use its own aspect ratio.
	Lens->TextureTarget = Output;
	InfraredLight->SetVisibility(ViewMode != ECCTVViewMode::Normal);
	Lens->CaptureScene();
	InfraredLight->SetVisibility(false);
	Lens->TextureTarget = nullptr;
}
