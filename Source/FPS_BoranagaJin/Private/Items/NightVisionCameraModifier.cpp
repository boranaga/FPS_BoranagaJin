#include "Items/NightVisionCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Scene.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "Settings/FPSGameUserSettings.h"

/** The engine has no setting for the view channels of a player's view, only for scene captures. */
class FNightVisionViewExtension : public FWorldSceneViewExtension
{
public:
	FNightVisionViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld) : FWorldSceneViewExtension(AutoRegister, InWorld) {}

	virtual void SetupViewFamily(FSceneViewFamily&) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily&) override {}
	virtual void SetupView(FSceneViewFamily&, FSceneView& View) override
	{
		if (!View.bIsSceneCapture) View.ViewLightingChannelMask |= UNightVisionCameraModifier::InfraredViewChannelMask;
	}
};

void UNightVisionCameraModifier::TurnOn(const FNightVisionViewSettings& NewSettings)
{
	Settings = NewSettings;
	AlphaInTime = AlphaOutTime = Settings.FadeTime;
	if (Settings.Material && (!ViewMaterial || ViewMaterial->Parent != Settings.Material))
	{
		ViewMaterial = UMaterialInstanceDynamic::Create(Settings.Material, this);
	}
	else if (!Settings.Material)
	{
		ViewMaterial = nullptr;
	}
	CurrentShape = ENightVisionViewShape::ItemDefault; // Forces ApplyShape in the next frame.
	bInDip = false;
	DipTimeLeft = FMath::FRandRange(Settings.DipPause.X, FMath::Max(Settings.DipPause.X, Settings.DipPause.Y));
	Signal = 1.f;

	UWorld* World = GetWorld();
	if (!ViewExtension && World) ViewExtension = FSceneViewExtensions::NewExtension<FNightVisionViewExtension>(World);
	EnableModifier();
}

void UNightVisionCameraModifier::DisableModifier(bool bImmediate)
{
	Super::DisableModifier(bImmediate);
	if (!bDisabled) return; // Still fading out.
	Alpha = 0.f;
	ViewExtension.Reset();
}

void UNightVisionCameraModifier::UpdateSignal(float DeltaTime, bool bReduceFlashes)
{
	if (!bLowBattery)
	{
		bInDip = false;
		Signal = 1.f;
		return;
	}
	if (bReduceFlashes)
	{
		Signal = Settings.ReducedFlashBrightness;
		return;
	}
	DipTimeLeft -= DeltaTime;
	if (DipTimeLeft <= 0.f)
	{
		bInDip = !bInDip;
		const FVector2f& Range = bInDip ? Settings.DipLength : Settings.DipPause;
		DipTimeLeft = FMath::FRandRange(Range.X, FMath::Max(Range.X, Range.Y));
	}
	Signal = bInDip ? Settings.DipBrightness : 1.f;
}

void UNightVisionCameraModifier::ApplyShape(ENightVisionViewShape Shape)
{
	if (CurrentShape == Shape) return;
	CurrentShape = Shape;
	if (!ViewMaterial) return;

	// 0 = whole screen, 1 = formula, 2 = texture.
	const FNightVisionLensShape* Lens = Settings.LensShapes.Find(Shape);
	const bool bMask = Shape == ENightVisionViewShape::Custom && Settings.CustomMask;
	ViewMaterial->SetScalarParameterValue(TEXT("ShapeMode"), bMask ? 2.f : Lens ? 1.f : 0.f);
	if (bMask) ViewMaterial->SetTextureParameterValue(TEXT("CustomMask"), Settings.CustomMask);
	if (!Lens) return;
	ViewMaterial->SetScalarParameterValue(TEXT("LensCount"), Lens->LensCount);
	ViewMaterial->SetScalarParameterValue(TEXT("LensRadius"), Lens->Radius);
	ViewMaterial->SetScalarParameterValue(TEXT("LensSpacing"), Lens->Spacing);
	ViewMaterial->SetScalarParameterValue(TEXT("LensHalfWidth"), Lens->HalfSize.X);
	ViewMaterial->SetScalarParameterValue(TEXT("LensHalfHeight"), Lens->HalfSize.Y);
	ViewMaterial->SetScalarParameterValue(TEXT("LensSoftness"), Lens->Softness);
}

void UNightVisionCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
	UpdateSignal(DeltaTime, UserSettings && UserSettings->bReduceFlashes);
	ApplyShape(Settings.ResolveShape(UserSettings ? UserSettings->NightVisionViewShape : ENightVisionViewShape::ItemDefault));
	if (Alpha <= 0.f) return;

	PostProcessBlendWeight = Alpha;
	PostProcessSettings.bOverride_AutoExposureMethod = true;
	PostProcessSettings.AutoExposureMethod = AEM_Histogram;
	PostProcessSettings.bOverride_AutoExposureMinBrightness = true;
	PostProcessSettings.AutoExposureMinBrightness = Settings.MinExposure;
	PostProcessSettings.bOverride_AutoExposureMaxBrightness = true;
	PostProcessSettings.AutoExposureMaxBrightness = Settings.MaxExposure;
	PostProcessSettings.bOverride_AutoExposureBias = true;
	PostProcessSettings.AutoExposureBias = Settings.ExposureBias;
	PostProcessSettings.bOverride_AutoExposureSpeedUp = true;
	PostProcessSettings.AutoExposureSpeedUp = Settings.ExposureSpeedUp;
	PostProcessSettings.bOverride_AutoExposureSpeedDown = true;
	PostProcessSettings.AutoExposureSpeedDown = Settings.ExposureSpeedDown;
	PostProcessSettings.bOverride_BloomIntensity = true;
	PostProcessSettings.BloomIntensity = Settings.BloomIntensity;

	if (!ViewMaterial || !CameraOwner) return;
	// Noise would stay on a screen that fades to black (death, level change).
	const bool bDarkFade = CameraOwner->bEnableFading && CameraOwner->FadeColor.GetLuminance() < 0.1f;
	ViewMaterial->SetScalarParameterValue(TEXT("Power"), Alpha);
	ViewMaterial->SetScalarParameterValue(TEXT("BlackFade"), bDarkFade ? FMath::Clamp(CameraOwner->FadeAmount, 0.f, 1.f) : 0.f);
	ViewMaterial->SetScalarParameterValue(TEXT("Signal"), Signal);
	ViewMaterial->SetScalarParameterValue(TEXT("NoiseAmount"), Settings.NoiseAmount * (Signal < 1.f ? 2.f : 1.f));
	// On its own with full weight: blending would mix all parameters with the defaults of the material. Power does the fade.
	FPostProcessSettings MaterialSettings;
	MaterialSettings.AddBlendable(ViewMaterial, 1.f);
	CameraOwner->AddCachedPPBlend(MaterialSettings, 1.f);
}
