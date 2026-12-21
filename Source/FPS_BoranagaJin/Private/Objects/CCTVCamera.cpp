#include "Objects/CCTVCamera.h"

#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/ConstructorHelpers.h"

ACCTVCamera::ACCTVCamera()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cube"));
	IntactMesh->SetStaticMesh(Body.Object);
	IntactMesh->SetRelativeScale3D(FVector(0.32, 0.16, 0.16));

	Lens = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Lens"));
	Lens->SetupAttachment(SceneRoot);
	Lens->SetRelativeLocation(FVector(17, 0, 0));
	//Lens->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Lens->bCaptureEveryFrame = false;
	Lens->bCaptureOnMovement = false;
}

void ACCTVCamera::CaptureForMonitor(UTextureRenderTarget2D* Output)
{
	if (IsDead() || !Output || !Lens->IsRegistered())
	{
		return;
	}

	// CaptureScene submits immediately so each monitor can use its own aspect ratio.
	Lens->TextureTarget = Output;
	Lens->CaptureScene();
	Lens->TextureTarget = nullptr;
}
