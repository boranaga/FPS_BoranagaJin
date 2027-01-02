#include "Items/Weapons/ThrowableWeapon/FlashAfterimageCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/Scene.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphUtils.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "ScreenPass.h"
#include "Settings/FPSGameUserSettings.h"
#include "TextureResource.h"

/** Copies one frame of the player's view into a render target, before the tonemapper: the white screen is not on it yet and
 *  the light of the flash is not cut off at white. */
class FFlashAfterimageViewExtension : public FWorldSceneViewExtension
{
public:
	FFlashAfterimageViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld) : FWorldSceneViewExtension(AutoRegister, InWorld) {}

	void Request(UTextureRenderTarget2D* InTarget, const FVector& InFlashLocation)
	{
		Target = InTarget;
		FlashLocation = InFlashLocation;
		bTaken = false;
	}
	bool IsTaken() const { return bTaken; }
	/** Where the flash is on the picture, 0~1. It can be a little outside. */
	const FVector2f& GetFlashUV() const { return FlashUV; }

	virtual void SetupViewFamily(FSceneViewFamily&) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily&) override {}
	virtual void SetupView(FSceneViewFamily&, FSceneView& View) override
	{
		if (bTaken || View.bIsSceneCapture || !Target.IsValid()) return;
		bTaken = true;

		const FVector4 Clip = View.WorldToScreen(FlashLocation);
		FlashUV = Clip.W > UE_KINDA_SMALL_NUMBER
			? FVector2f(0.5f + 0.5f * Clip.X / Clip.W, 0.5f - 0.5f * Clip.Y / Clip.W) : FVector2f(-10.f);

		FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
		ENQUEUE_RENDER_COMMAND(FlashAfterimageRequest)([Self = AsShared(), Resource](FRHICommandListImmediate&)
		{
			static_cast<FFlashAfterimageViewExtension&>(*Self).Resource_RenderThread = Resource;
		});
	}

	virtual void SubscribeToPostProcessingPass(EPostProcessingPass Pass, const FSceneView& View, FPostProcessingPassDelegateArray& Callbacks, bool) override
	{
		if (Pass == EPostProcessingPass::MotionBlur && Resource_RenderThread && !View.bIsSceneCapture)
		{
			Callbacks.Add(FPostProcessingPassDelegate::CreateRaw(this, &FFlashAfterimageViewExtension::Copy_RenderThread));
		}
	}

private:
	FScreenPassTexture Copy_RenderThread(FRDGBuilder& GraphBuilder, const FSceneView& View, const FPostProcessMaterialInputs& Inputs)
	{
		if (FTextureRenderTargetResource* Resource = Resource_RenderThread)
		{
			Resource_RenderThread = nullptr;
			const FScreenPassTexture Scene = FScreenPassTexture::CopyFromSlice(GraphBuilder, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));
			FRDGTextureRef Output = RegisterExternalTexture(GraphBuilder, Resource->GetRenderTargetTexture(), TEXT("FlashAfterimage"));
			AddDrawTexturePass(GraphBuilder, FScreenPassViewInfo(View), Scene, FScreenPassRenderTarget(Output, ERenderTargetLoadAction::ENoAction));
		}
		return Inputs.ReturnUntouchedSceneColorForPostProcessing(GraphBuilder);
	}

	TWeakObjectPtr<UTextureRenderTarget2D> Target;
	FVector FlashLocation = FVector::ZeroVector;
	FVector2f FlashUV = FVector2f(-10.f);
	bool bTaken = true;
	FTextureRenderTargetResource* Resource_RenderThread = nullptr;
};

float UFlashAfterimageCameraModifier::GetFade(float Elapsed, float Duration, float FadeStart)
{
	const float Start = Duration * FMath::Clamp(FadeStart, 0.f, 0.95f);
	return Duration > 0.f ? 1.f - FMath::Clamp((Elapsed - Start) / (Duration - Start), 0.f, 1.f) : 0.f;
}

void UFlashAfterimageCameraModifier::Start(const FFlashAfterimageSettings& NewSettings, const FVector& FlashLocation, float Intensity, float InDuration)
{
	UWorld* World = GetWorld();
	if (!World || !NewSettings.Material || !(InDuration > 0.f)) return;
	Settings = NewSettings;
	Duration = InDuration;
	Opacity = FMath::Clamp(Intensity * Settings.OpacityScale, 0.f, 1.f);
	StartTime = World->GetTimeSeconds();

	if (!Picture)
	{
		// The picture is blurred, so it does not need the size of the screen.
		Picture = NewObject<UTextureRenderTarget2D>(this);
		Picture->AddressX = Picture->AddressY = TA_Clamp;
		Picture->InitCustomFormat(960, 540, PF_FloatRGBA, true);
		Picture->UpdateResourceImmediate(true);
	}
	if (!Material || Material->Parent != Settings.Material) Material = UMaterialInstanceDynamic::Create(Settings.Material, this);
	if (!ViewExtension) ViewExtension = FSceneViewExtensions::NewExtension<FFlashAfterimageViewExtension>(World);
	ViewExtension->Request(Picture, FlashLocation);

	Material->SetTextureParameterValue(TEXT("Picture"), Picture);
	Material->SetScalarParameterValue(TEXT("Opacity"), Opacity);
	Material->SetScalarParameterValue(TEXT("BlurRadius"), Settings.BlurRadius);
	const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
	Material->SetScalarParameterValue(TEXT("SpotRadius"), UserSettings && UserSettings->bReduceFlashes ? 0.f : Settings.SpotRadius);
	AlphaInTime = AlphaOutTime = 0.f;
	EnableModifier();
}

void UFlashAfterimageCameraModifier::DisableModifier(bool bImmediate)
{
	Super::DisableModifier(bImmediate);
	if (!bDisabled) return;
	ViewExtension.Reset();
	Picture = nullptr;
}

void UFlashAfterimageCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	const UWorld* World = GetWorld();
	const float Fade = World ? GetFade(static_cast<float>(World->GetTimeSeconds() - StartTime), Duration, Settings.FadeStart) : 0.f;
	if (Fade <= 0.f)
	{
		DisableModifier(true);
		return;
	}
	if (!CameraOwner || !Material || !ViewExtension || !ViewExtension->IsTaken()) return;

	// The material covers what the engine has drawn, so it has to draw the white (or death) screen itself.
	const FLinearColor White = CameraOwner->FadeColor;
	Material->SetVectorParameterValue(TEXT("FadeColor"), FLinearColor(White.ToFColorSRGB().ReinterpretAsLinear()));
	Material->SetScalarParameterValue(TEXT("FadeAmount"), CameraOwner->bEnableFading ? FMath::Clamp(CameraOwner->FadeAmount, 0.f, 1.f) : 0.f);
	Material->SetScalarParameterValue(TEXT("Fade"), Fade);
	const FVector2f& FlashUV = ViewExtension->GetFlashUV();
	Material->SetVectorParameterValue(TEXT("FlashUV"), FLinearColor(FlashUV.X, FlashUV.Y, 0.f));
	// On its own with full weight, like the night vision: blending would mix the parameters with the defaults of the material.
	FPostProcessSettings MaterialSettings;
	MaterialSettings.AddBlendable(Material, 1.f);
	CameraOwner->AddCachedPPBlend(MaterialSettings, 1.f);
}
