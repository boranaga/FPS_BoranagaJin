#include "Objects/CCTVMonitor.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Objects/CCTVCamera.h"
#include "Objects/CCTVMonitorSchedulerSubsystem.h"
#include "UObject/ConstructorHelpers.h"

ACCTVMonitor::ACCTVMonitor()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cube"));
	IntactMesh->SetStaticMesh(Body.Object);
	IntactMesh->SetRelativeScale3D(FVector(0.08, 0.84, 0.49));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Display(
		TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque_OneSided"));
	Screen = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Screen"));
	Screen->SetupAttachment(SceneRoot);
	Screen->SetStaticMesh(Plane.Object);
	Screen->SetMaterial(0, Display.Object);
	Screen->SetRelativeLocation(FVector(4.1, 0, 0));
	Screen->SetRelativeRotation(FRotator(0, 90, -90));
	Screen->SetRelativeScale3D(FVector(0.8, 0.45, 1));
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetGenerateOverlapEvents(false);
	Screen->SetCastShadow(false);
	Screen->SetHiddenInSceneCapture(true);
}

void ACCTVMonitor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateScreenLayout();
}

void ACCTVMonitor::UpdateScreenLayout()
{
	const FVector ActorScale = GetActorScale3D().GetAbs();
	if (ActorScale.GetMin() <= UE_SMALL_NUMBER)
	{
		return;
	}

	// Component scales multiply per axis and ignore the screen's 90 degree rotation,
	// so convert the actor's Y/Z scale to the screen's local X/Y axes.
	if (const UStaticMesh* Mesh = Screen->GetStaticMesh())
	{
		const FVector Size = Mesh->GetBoundingBox().GetSize();
		if (FMath::Min(Size.X, Size.Y) > UE_SMALL_NUMBER)
		{
			FVector Scale = Screen->GetRelativeScale3D();
			Scale.X = ScreenSize.X * ActorScale.Y / (Size.X * ActorScale.X);
			Scale.Y = ScreenSize.Y * ActorScale.Z / (Size.Y * ActorScale.Y);
			Screen->SetRelativeScale3D(Scale);
		}
	}

	const UStaticMesh* BodyMesh = IntactMesh->GetStaticMesh();
	if (bFitBodyToScreen && BodyMesh)
	{
		const FVector Size = BodyMesh->GetBoundingBox().GetSize();
		if (FMath::Min(Size.Y, Size.Z) > UE_SMALL_NUMBER)
		{
			FVector Scale = IntactMesh->GetRelativeScale3D();
			Scale.Y = (ScreenSize.X + 2.0 * BezelWidth) / Size.Y;
			Scale.Z = (ScreenSize.Y + 2.0 * BezelWidth) / Size.Z;
			IntactMesh->SetRelativeScale3D(Scale);
		}
	}
}

void ACCTVMonitor::BeginPlay()
{
	Super::BeginPlay();
	UpdateScreenLayout(); // Placed actors saved before a layout change are not reconstructed on load.
	Screen->SetVisibility(false);
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (auto* Scheduler = GetWorld()->GetSubsystem<UCCTVMonitorSchedulerSubsystem>())
		{
			Scheduler->RegisterMonitor(*this, 1.0 / FMath::Clamp(FramesPerSecond, 1, 60));
		}
	}
}

void ACCTVMonitor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Scheduler = GetWorld()->GetSubsystem<UCCTVMonitorSchedulerSubsystem>())
	{
		Scheduler->UnregisterMonitor(*this);
	}
	Super::EndPlay(EndPlayReason);
}

void ACCTVMonitor::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	if (IsDead())
	{
		Screen->SetVisibility(false);
	}
}

FIntPoint ACCTVMonitor::GetScreenResolution() const
{
	const FVector Size = Screen->GetStaticMesh()->GetBoundingBox().GetSize()
		* Screen->GetComponentScale().GetAbs();
	const double LongEdge = FMath::Max(Size.X, Size.Y);
	if (FMath::Min(Size.X, Size.Y) <= UE_SMALL_NUMBER)
	{
		return FIntPoint::ZeroValue;
	}

	const double Density = FMath::Min(double(PixelsPerCentimeter),
		FMath::Clamp(MaxResolution, 64, 4096) / LongEdge);
	return FIntPoint(FMath::Max(1, FMath::RoundToInt32(Size.X * Density)),
		FMath::Max(1, FMath::RoundToInt32(Size.Y * Density)));
}

bool ACCTVMonitor::IsBeingWatched() const
{
	if (!Screen->WasRecentlyRendered())
	{
		return false;
	}
	if (MaxViewDistance <= 0.f)
	{
		return true;
	}

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Player = It->Get();
		if (Player && Player->IsLocalController())
		{
			FVector ViewLocation;
			FRotator ViewRotation;
			Player->GetPlayerViewPoint(ViewLocation, ViewRotation);
			if (FVector::DistSquared(ViewLocation, Screen->GetComponentLocation())
				<= FMath::Square(double(MaxViewDistance)))
			{
				return true;
			}
		}
	}
	return false;
}

bool ACCTVMonitor::HasSignal() const
{
	return !IsDead() && IsValid(TargetCamera) && !TargetCamera->IsDead()
		&& TargetCamera->HasActorBegunPlay() && Screen->GetStaticMesh();
}

float ACCTVMonitor::GetDisplayBrightness() const
{
	return FMath::Max(0.f, TargetCamera->CameraBrightness) * FMath::Max(0.f, MonitorBrightness);
}

bool ACCTVMonitor::NeedsRefresh() const
{
	if (!HasSignal())
	{
		return Screen->IsVisible();
	}
	return !Screen->IsVisible() || AppliedBrightness != GetDisplayBrightness() || IsBeingWatched();
}

void ACCTVMonitor::RefreshScreen()
{
	if (!HasSignal())
	{
		Screen->SetVisibility(false);
		return;
	}

	if (!DisplayMaterial)
	{
		DisplayMaterial = Screen->CreateDynamicMaterialInstance(0);
		if (!DisplayMaterial)
		{
			return;
		}
		bUseBrightnessScalar = DisplayMaterial->GetScalarParameterValue(FMaterialParameterInfo(TEXT("Brightness")), BaseBrightness);
		if (!bUseBrightnessScalar)
		{
			DisplayMaterial->GetVectorParameterValue(FMaterialParameterInfo(TEXT("TintColorAndOpacity")), BaseTint);
		}
	}

	const float Brightness = GetDisplayBrightness();
	if (AppliedBrightness != Brightness)
	{
		// Also update the frozen image when the camera is outside the capture budget.
		if (bUseBrightnessScalar)
		{
			DisplayMaterial->SetScalarParameterValue(TEXT("Brightness"), BaseBrightness * Brightness);
		}
		else
		{
			FLinearColor Tint = BaseTint * Brightness;
			Tint.A = BaseTint.A;
			DisplayMaterial->SetVectorParameterValue(TEXT("TintColorAndOpacity"), Tint);
		}
		AppliedBrightness = Brightness;
	}

	// Keep the last image while unwatched. A hidden screen always captures once first,
	// because it cannot be rendered (and so detected as watched) until it is visible.
	if (Screen->IsVisible() && !IsBeingWatched())
	{
		return;
	}

	const FIntPoint Size = GetScreenResolution();
	if (Size == FIntPoint::ZeroValue)
	{
		Screen->SetVisibility(false);
		return;
	}

	if (!Video)
	{
		Video = NewObject<UTextureRenderTarget2D>(this);
		Video->RenderTargetFormat = RTF_RGBA8_SRGB;
		Video->ClearColor = FLinearColor::Black;
		Video->InitAutoFormat(Size.X, Size.Y);
		DisplayMaterial->SetTextureParameterValue(TEXT("SlateUI"), Video);
	}
	else if (Video->SizeX != Size.X || Video->SizeY != Size.Y)
	{
		Video->ResizeTarget(Size.X, Size.Y);
	}

	TargetCamera->CaptureForMonitor(Video);
	Screen->SetVisibility(true);
}
