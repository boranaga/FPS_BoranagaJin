#include "Items/GasMaskCameraModifier.h"

#include "Camera/PlayerCameraManager.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Engine/Scene.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/GasMaskItem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Settings/FPSGameUserSettings.h"

static TAutoConsoleVariable<int32> CVarGasMaskShape(TEXT("fps.GasMask.Shape"), -1,
	TEXT("Compares the frame shapes while playing. -1: the item decides, 0: no frame, 1: thin frame, 2: panoramic, 3: twin lens, 4: goggles."), ECVF_Cheat);

void UGasMaskCameraModifier::PutOn(AGasMaskItem* NewMask)
{
	if (!IsValid(NewMask) || (IsOn() && Mask == NewMask)) return;
	Mask = NewMask;
	Settings = NewMask->GetViewSettings();
	AlphaInTime = AlphaOutTime = Settings.FadeTime;
	ViewMaterial = Settings.Material ? UMaterialInstanceDynamic::Create(Settings.Material, this) : nullptr;
	bJustPutOn = true;
	EnableModifier();
}

bool UGasMaskCameraModifier::IsWorn() const
{
	const AGasMaskItem* Item = Mask.Get();
	return Item && Item->IsEquipped() && CameraOwner && CameraOwner->PCOwner && CameraOwner->PCOwner->GetPawn() == Item->GetAttachParentActor();
}

void UGasMaskCameraModifier::UpdateFog(float DeltaTime)
{
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(Mask->GetAttachParentActor());
	const UPlayerBreathingComponent* Breathing = Player ? Player->GetBreathingComponent() : nullptr;
	FGasMaskFog Target;
	if (Breathing && !Player->IsDead())
	{
		const FPlayerBreathState& Breath = Breathing->GetBreathState();
		if (bJustPutOn || Breath.Phase >= Breath.InhaleRatio) FogLoad = Breath.Load;
		// The wave turns exactly where the sounds of the inhale and the exhale start.
		Target = Settings.GetFog(FogLoad, 0.5f - 0.5f * Breath.GetWave(), Mask->IsDepleted());
	}
	// Only hides jumps: a new load, a used up filter, death.
	const float Speed = bJustPutOn ? 0.f : 12.f;
	Fog.Reach = FMath::FInterpTo(Fog.Reach, Target.Reach, DeltaTime, Speed);
	Fog.Opacity = FMath::FInterpTo(Fog.Opacity, Target.Opacity, DeltaTime, Speed);
	bJustPutOn = false;
}

void UGasMaskCameraModifier::ApplyShape(EGasMaskFrameShape Shape)
{
	const FGasMaskFrame* Frame = Settings.Frames.Find(Shape);
	CurrentShape = Frame ? Shape : EGasMaskFrameShape::NoFrame;
	ViewMaterial->SetScalarParameterValue(TEXT("LensCount"), Frame ? Frame->LensCount : 0.f);
	if (!Frame) return;
	ViewMaterial->SetScalarParameterValue(TEXT("HalfWidth"), Frame->HalfSize.X);
	ViewMaterial->SetScalarParameterValue(TEXT("HalfHeight"), Frame->HalfSize.Y);
	ViewMaterial->SetScalarParameterValue(TEXT("CornerRadius"), FMath::Min3(Frame->CornerRadius, static_cast<float>(Frame->HalfSize.X), static_cast<float>(Frame->HalfSize.Y)));
	ViewMaterial->SetScalarParameterValue(TEXT("Spacing"), Frame->Spacing);
	ViewMaterial->SetScalarParameterValue(TEXT("NoseHeight"), Frame->NoseHeight);
	ViewMaterial->SetScalarParameterValue(TEXT("Blend"), FMath::Max(Frame->Blend, 0.001f));
}

void UGasMaskCameraModifier::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PostProcessSettings)
{
	// Taken off, dropped, swapped, pooled or destroyed: the last picture fades out.
	if (IsWorn()) UpdateFog(DeltaTime);
	else if (!bPendingDisable) DisableModifier(false);
	if (Alpha <= 0.f || !ViewMaterial || !CameraOwner) return;

	const int32 Forced = CVarGasMaskShape.GetValueOnGameThread();
	ApplyShape(Forced >= 0 && Forced <= static_cast<int32>(EGasMaskFrameShape::Goggles) ? static_cast<EGasMaskFrameShape>(Forced) : Settings.FrameShape);
	const UFPSGameUserSettings* UserSettings = UFPSGameUserSettings::Get();
	ViewMaterial->SetScalarParameterValue(TEXT("FogReach"), Fog.Reach);
	ViewMaterial->SetScalarParameterValue(TEXT("FogOpacity"), Fog.Opacity * (UserSettings ? UserSettings->GasMaskFogScale : 1.f));
	ViewMaterial->SetScalarParameterValue(TEXT("ClearRadius"), Settings.ClearRadius);
	ViewMaterial->SetScalarParameterValue(TEXT("GlassAmount"), Settings.GlassAmount);
	ViewMaterial->SetScalarParameterValue(TEXT("Power"), Alpha);
	// The material draws over the white (flashbang) or black (death, level change) screen of the engine, so it has to step back.
	ViewMaterial->SetScalarParameterValue(TEXT("ScreenFade"), CameraOwner->bEnableFading ? FMath::Clamp(CameraOwner->FadeAmount, 0.f, 1.f) : 0.f);
	// On its own with full weight, like the night vision: blending would mix the parameters with the defaults of the material.
	FPostProcessSettings MaterialSettings;
	MaterialSettings.AddBlendable(ViewMaterial, 1.f);
	CameraOwner->AddCachedPPBlend(MaterialSettings, 1.f);
}
