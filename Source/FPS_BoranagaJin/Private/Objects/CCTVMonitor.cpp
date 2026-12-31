#include "Objects/CCTVMonitor.h"

#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Objects/CCTVCamera.h"
#include "Objects/CCTVMonitorSchedulerSubsystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// Left, right, up, down. X is yaw to the right, Y is pitch up.
	const FVector2D TurnDirections[] = { { -1.0, 0.0 }, { 1.0, 0.0 }, { 0.0, 1.0 }, { 0.0, -1.0 } };
	const TCHAR* const TurnNames[] = { TEXT("Left"), TEXT("Right"), TEXT("Up"), TEXT("Down") };
	// Distance from the center of the group to a button, in button sizes.
	constexpr double ButtonSpacing = 1.1;
	constexpr double ButtonDepth = 1.0;
	// Half the width of the plate, half the height of the arrow group, and the mode rows below it, in button sizes.
	constexpr double GroupExtent = ButtonSpacing + 0.75;
	constexpr double ModeRowHeight = 0.7;
	constexpr double ModeButtonHeight = 0.6;
	constexpr double ModeMargin = 0.15;

	const ECCTVViewMode ViewModes[] = { ECCTVViewMode::Normal, ECCTVViewMode::NightVisionGreen, ECCTVViewMode::NightVisionMono };
	const TCHAR* const ModeNames[] = { TEXT("Normal"), TEXT("NightGreen"), TEXT("NightMono") };
	// The font of text components has no Korean letters.
	const TCHAR* const ModeTexts[] = { TEXT("NORMAL"), TEXT("NIGHT GREEN"), TEXT("NIGHT B/W") };

	void SetupControlMesh(UStaticMeshComponent& Mesh, UStaticMesh* Shape, UMaterialInterface* Material)
	{
		Mesh.SetStaticMesh(Shape);
		Mesh.SetMaterial(0, Material);
		Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh.SetGenerateOverlapEvents(false);
		Mesh.SetCanEverAffectNavigation(false);
		Mesh.SetCastShadow(false);
		Mesh.SetHiddenInSceneCapture(true);
	}
}

ACCTVMonitor::ACCTVMonitor()
{
	Screen->SetHiddenInSceneCapture(true);

	ControlPanel = CreateDefaultSubobject<UControlPanelComponent>(TEXT("ControlPanel"));
	ControlPanel->SetupAttachment(SceneRoot);
	ControlPanel->SetPanelEnabled(false);

	// A flat cone is an arrow. The screen's material gives it a plain color that does not depend on the light.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cone(TEXT("/Engine/BasicShapes/Cone"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Display(
		TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque_OneSided"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	ControlPlate = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ControlPlate"));
	ControlPlate->SetupAttachment(ControlPanel);
	SetupControlMesh(*ControlPlate, Cube.Object, Display.Object);
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TurnDirections); ++Index)
	{
		const FVector2D& Direction = TurnDirections[Index];
		const FString Name = FString(TEXT("Turn")) + TurnNames[Index];
		auto* Button = CreateDefaultSubobject<UControlPanelButtonComponent>(*(Name + TEXT("Button")));
		Button->SetupAttachment(ControlPanel);
		Button->ButtonId = *Name;
		ControlButtons.Add(Button);

		auto* Arrow = CreateDefaultSubobject<UStaticMeshComponent>(*(Name + TEXT("Arrow")));
		Arrow->SetupAttachment(Button);
		SetupControlMesh(*Arrow, Cone.Object, Display.Object);
		// The tip is at +Z. The viewer's right is local -Y.
		Arrow->SetRelativeRotation(FRotator(0.0, 0.0, Direction.X != 0.0 ? -90.0 * Direction.X : (Direction.Y > 0.0 ? 0.0 : 180.0)));
		ControlArrows.Add(Arrow);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> TextMaterial(TEXT("/Engine/EngineMaterials/UnlitText"));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(ViewModes); ++Index)
	{
		const FString Name = FString(TEXT("Mode")) + ModeNames[Index];
		auto* Button = CreateDefaultSubobject<UControlPanelButtonComponent>(*(Name + TEXT("Button")));
		Button->SetupAttachment(ControlPanel);
		Button->ButtonId = *Name;
		ModeButtons.Add(Button);

		auto* Plate = CreateDefaultSubobject<UStaticMeshComponent>(*(Name + TEXT("Plate")));
		Plate->SetupAttachment(Button);
		SetupControlMesh(*Plate, Cube.Object, Display.Object);
		ModePlates.Add(Plate);

		auto* Label = CreateDefaultSubobject<UTextRenderComponent>(*(Name + TEXT("Label")));
		Label->SetupAttachment(Button);
		Label->SetText(FText::AsCultureInvariant(ModeTexts[Index]));
		Label->SetTextMaterial(TextMaterial.Object);
		Label->SetTextRenderColor(FLinearColor(0.15f, 0.15f, 0.15f).ToFColor(true));
		Label->SetHorizontalAlignment(EHTA_Center);
		Label->SetVerticalAlignment(EVRTA_TextCenter);
		Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Label->SetGenerateOverlapEvents(false);
		Label->SetCanEverAffectNavigation(false);
		Label->SetCastShadow(false);
		Label->SetHiddenInSceneCapture(true);
		ModeLabels.Add(Label);
	}

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> NightVision(TEXT("/Game/BORANAGA/Objects/CCTV/M_CCTVNightVision"));
	NightVisionMaterial = NightVision.Object;
}

void ACCTVMonitor::UpdateScreenLayout()
{
	Super::UpdateScreenLayout();
	const FVector ActorScale = GetActorScale3D().GetAbs();
	if (ActorScale.GetMin() <= UE_SMALL_NUMBER)
	{
		return;
	}

	// Work in world cm and divide by the actor scale, so the buttons keep their shape on a stretched monitor.
	const FVector2D WorldSize = ScreenSize * FVector2D(ActorScale.Y, ActorScale.Z);
	const double Size = WorldSize.Y * ControlButtonSize;
	// The mode rows make the panel longer at the bottom. The arrows stay at the anchor.
	const double HalfModes = Size * (ModeRowHeight * ModeButtons.Num() + ModeMargin) * 0.5;
	const FVector Center(ButtonDepth, (0.5 - ControlAnchor.X) * WorldSize.X, (0.5 - ControlAnchor.Y) * WorldSize.Y - HalfModes);
	// Follow a screen that was moved or turned in a Blueprint.
	const FQuat Turn = Screen->GetRelativeRotation().Quaternion() * FRotator(0, -90, 90).Quaternion().Inverse();
	ControlPanel->SetRelativeLocationAndRotation(Screen->GetRelativeLocation() + Turn.RotateVector(Center / ActorScale), Turn);
	const double PanelWidth = Size * GroupExtent;
	const double PanelHeight = PanelWidth + HalfModes;
	ControlPanel->SetBoxExtent(FVector(ButtonDepth, PanelWidth, PanelHeight) / ActorScale);

	ControlPlate->SetRelativeLocation(FVector(-0.5 * ButtonDepth, 0.0, 0.0) / ActorScale);
	ControlPlate->SetRelativeScale3D(FVector(0.1, PanelWidth * 2.0, PanelHeight * 2.0) / 100.0 / ActorScale);
	for (int32 Index = 0; Index < ControlButtons.Num(); ++Index)
	{
		const FVector2D Offset = TurnDirections[Index] * Size * ButtonSpacing;
		ControlButtons[Index]->SetRelativeLocation(FVector(0.0, -Offset.X, Offset.Y + HalfModes) / ActorScale);
		ControlButtons[Index]->SetBoxExtent(FVector(ButtonDepth, Size * 0.5, Size * 0.5) / ActorScale);
		// The basic shapes are 100 cm.
		ControlArrows[Index]->SetRelativeScale3D(FVector(0.2, Size, Size * 0.8) / 100.0 / ActorScale);
	}
	for (int32 Index = 0; Index < ModeButtons.Num(); ++Index)
	{
		const FVector Extent(ButtonDepth, PanelWidth - Size * ModeMargin, Size * ModeButtonHeight * 0.5);
		ModeButtons[Index]->SetRelativeLocation(FVector(0.0, 0.0, HalfModes - PanelWidth - Size * ModeRowHeight * (Index + 0.5)) / ActorScale);
		ModeButtons[Index]->SetBoxExtent(Extent / ActorScale);
		ModePlates[Index]->SetRelativeScale3D(FVector(0.1, Extent.Y * 2.0, Extent.Z * 2.0) / 100.0 / ActorScale);
		ModeLabels[Index]->SetRelativeLocation(FVector(0.2, 0.0, 0.0) / ActorScale);
		ModeLabels[Index]->SetRelativeScale3D(FVector::OneVector / ActorScale);
		ModeLabels[Index]->SetWorldSize(Size * ModeButtonHeight * 0.75);
	}
}

void ACCTVMonitor::BeginPlay()
{
	Super::BeginPlay();
	Screen->SetVisibility(false);

	for (int32 Index = 0; Index < ControlButtons.Num(); ++Index)
	{
		ControlButtons[Index]->PressCheck.BindWeakLambda(this, [this, Index](const AActor*)
		{
			return bControlsVisible && IsValid(TargetCamera) && TargetCamera->CanTurn(TurnDirections[Index]);
		});
		ControlMaterials.Add(MakePlainMaterial(*ControlArrows[Index]));
	}
	for (int32 Index = 0; Index < ModeButtons.Num(); ++Index)
	{
		ModeButtons[Index]->PressCheck.BindWeakLambda(this, [this](const AActor*) { return bControlsVisible && HasSignal(); });
		ModeButtons[Index]->OnPressed.AddUniqueDynamic(this, &ACCTVMonitor::HandleModePressed);
		ModeMaterials.Add(MakePlainMaterial(*ModePlates[Index]));
	}
	if (UMaterialInstanceDynamic* Plate = MakePlainMaterial(*ControlPlate))
	{
		Plate->SetVectorParameterValue(TEXT("TintColorAndOpacity"), ControlPlateColor);
	}
	SetControlsVisible(false);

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

UMaterialInstanceDynamic* ACCTVMonitor::MakePlainMaterial(UStaticMeshComponent& Mesh)
{
	UMaterialInstanceDynamic* Material = Mesh.CreateDynamicMaterialInstance(0);
	if (Material)
	{
		Material->SetTextureParameterValue(TEXT("SlateUI"),
			LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture")));
	}
	return Material;
}

void ACCTVMonitor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SetControlsVisible(IsScreenFocused() && bShowCameraControls && HasSignal());
	if (!bControlsVisible)
	{
		return;
	}
	for (int32 Index = 0; Index < ControlButtons.Num(); ++Index)
	{
		if (ControlButtons[Index]->IsHeld())
		{
			TargetCamera->Turn(TurnDirections[Index], DeltaTime);
		}
	}
	UpdateControlColors();
}

void ACCTVMonitor::OnScreenFocusChanged(bool bFocused)
{
	SetControlsVisible(bFocused && bShowCameraControls && HasSignal());
	Super::OnScreenFocusChanged(bFocused);
}

void ACCTVMonitor::SetControlsVisible(bool bVisible)
{
	bControlsVisible = bVisible;
	// The panel would otherwise cover the monitor's own interaction.
	ControlPanel->SetPanelEnabled(bVisible);
	ControlPlate->SetVisibility(bVisible);
	for (UStaticMeshComponent* Arrow : ControlArrows)
	{
		Arrow->SetVisibility(bVisible);
	}
	for (int32 Index = 0; Index < ModeButtons.Num(); ++Index)
	{
		ModePlates[Index]->SetVisibility(bVisible);
		ModeLabels[Index]->SetVisibility(bVisible);
	}
	if (bVisible)
	{
		UpdateControlColors();
	}
}

void ACCTVMonitor::UpdateControlColors()
{
	for (int32 Index = 0; Index < ControlMaterials.Num(); ++Index)
	{
		if (ControlMaterials[Index])
		{
			ControlMaterials[Index]->SetVectorParameterValue(TEXT("TintColorAndOpacity"), !TargetCamera->CanTurn(TurnDirections[Index])
				? ControlLimitColor : ControlButtons[Index]->IsAimed() ? ControlAimedColor : ControlColor);
		}
	}
	for (int32 Index = 0; Index < ModeMaterials.Num(); ++Index)
	{
		if (ModeMaterials[Index])
		{
			ModeMaterials[Index]->SetVectorParameterValue(TEXT("TintColorAndOpacity"), TargetCamera->GetViewMode() == ViewModes[Index]
				? ModeActiveColor : ModeButtons[Index]->IsAimed() ? ModeAimedColor : ModeInactiveColor);
		}
	}
}

void ACCTVMonitor::HandleModePressed(UControlPanelButtonComponent* Button, AActor* Presser)
{
	const int32 Index = ModeButtons.IndexOfByKey(Button);
	if (Index != INDEX_NONE && HasSignal())
	{
		TargetCamera->SetViewMode(ViewModes[Index]);
	}
}

void ACCTVMonitor::ShowViewMode(ECCTVViewMode Mode)
{
	const bool bNight = Mode != ECCTVViewMode::Normal && NightVisionDisplay;
	if (bNight)
	{
		NightVisionDisplay->SetScalarParameterValue(TEXT("Mono"), Mode == ECCTVViewMode::NightVisionMono ? 1.f : 0.f);
	}
	Screen->SetMaterial(0, bNight ? NightVisionDisplay : DisplayMaterial);
}

void ACCTVMonitor::UpdateScreenVisibility()
{
	// The scheduler turns the screen on with the next picture.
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
		if (NightVisionMaterial)
		{
			NightVisionDisplay = UMaterialInstanceDynamic::Create(NightVisionMaterial, this);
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
		if (NightVisionDisplay)
		{
			NightVisionDisplay->SetScalarParameterValue(TEXT("Brightness"), Brightness);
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
		if (NightVisionDisplay)
		{
			NightVisionDisplay->SetTextureParameterValue(TEXT("SlateUI"), Video);
		}
	}
	else if (Video->SizeX != Size.X || Video->SizeY != Size.Y)
	{
		Video->ResizeTarget(Size.X, Size.Y);
	}

	TargetCamera->CaptureForMonitor(Video);
	ShowViewMode(TargetCamera->GetViewMode());
	Screen->SetVisibility(true);
}
