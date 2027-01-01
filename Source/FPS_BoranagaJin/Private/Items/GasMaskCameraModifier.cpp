#include "Items/GasMaskCameraModifier.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerBreathingComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Scene.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Items/GasMaskItem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Settings/FPSGameUserSettings.h"

static TAutoConsoleVariable<int32> CVarGasMaskShape(TEXT("fps.GasMask.Shape"), -1,
	TEXT("Compares the frame shapes while playing. -1: the item decides, 0: no frame, 1: thin frame, 2: panoramic, 3: twin lens, 4: goggles."), ECVF_Cheat);

UGasMaskCameraModifier::UGasMaskCameraModifier()
{
	// Last: after the camera shakes (127), whose movement the mask follows. With the same number it would run before them.
	Priority = 255;
}

void UGasMaskCameraModifier::PutOn(AGasMaskItem* NewMask)
{
	if (!IsValid(NewMask) || (IsOn() && Mask == NewMask)) return;
	Mask = NewMask;
	Settings = NewMask->GetViewSettings();
	AlphaInTime = AlphaOutTime = Settings.FadeTime;
	ViewMaterial = Settings.Material ? UMaterialInstanceDynamic::Create(Settings.Material, this) : nullptr;
	bJustPutOn = true;
	bResetMotion = true;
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

bool UGasMaskCameraModifier::ModifyCamera(float DeltaTime, FMinimalViewInfo& InOutPOV)
{
	if (IsWorn()) UpdateMotion(DeltaTime, InOutPOV);
	return Super::ModifyCamera(DeltaTime, InOutPOV);
}

void UGasMaskCameraModifier::UpdateMotion(float DeltaTime, const FMinimalViewInfo& POV)
{
	// Screen heights per degree and per cm: half a degree and one cm on a running step give a bit more than 1 % of the screen.
	constexpr float PerDegree = 0.015f;
	constexpr float PerCm = 0.006f;
	// A turn of the view: how fast the mask catches up (s), the turn (degrees) that gives half of the largest shift, and that shift.
	constexpr float CatchUpTime = 0.12f;
	constexpr float HalfTurn = 3.f;
	constexpr float LargestLook = 0.018f;

	ACharacterPlayer* Player = Cast<ACharacterPlayer>(Mask->GetAttachParentActor());
	const UCameraComponent* Camera = Player ? Player->GetCameraComponent() : nullptr;
	if (!Camera || DeltaTime <= 0.f) return;

	// What the control rotation does is the look. The rest of the view comes from the body: steps, leaning, landing, hits.
	const FRotator Look = CameraOwner->PCOwner->GetControlRotation();
	const FRotator Body = (Look.Quaternion().Inverse() * POV.Rotation.Quaternion()).Rotator();
	const FVector Feet = Player->GetActorLocation() - FVector(0.0, 0.0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FVector Eye = FRotator(0.0, Look.Yaw, 0.0).UnrotateVector(POV.Location - Feet);
	if (bResetMotion || CameraOwner->bGameCameraCutThisFrame)
	{
		bResetMotion = false;
		UsualEye = Eye;
		LastLook = Look;
		LookLead = LookMove = FVector2f::ZeroVector;
		MotionWeight = 0.f;
	}

	UsualEye = FMath::Lerp(Eye, UsualEye, FMath::Exp(-DeltaTime / 0.6f));
	const FVector Shift = Eye - UsualEye;
	const FVector2f BodyMove(Body.Yaw * PerDegree + Shift.Y * PerCm, -Body.Pitch * PerDegree - Shift.Z * PerCm);

	const FRotator Turn = (Look - LastLook).GetNormalized();
	LastLook = Look;
	LookLead += FVector2f(Turn.Yaw * FMath::Cos(FMath::DegreesToRadians(Look.Pitch)), -Turn.Pitch);
	LookLead *= FMath::Exp(-DeltaTime / CatchUpTime);
	// Small turns (recoil) still show, and a fast turn does not push the frame far.
	LookMove = FVector2f(FMath::Vector2DInterpTo(FVector2D(LookMove), FVector2D(LookLead * (LargestLook / (LookLead.Size() + HalfTurn))), DeltaTime, 25.f));

	// A monitor or a repair moves the view away from the camera on the body.
	const bool bOnBody = FVector::DistSquared(POV.Location, Camera->GetComponentLocation()) < FMath::Square(20.0)
		&& FMath::Abs(Body.Yaw) < 20.0 && FMath::Abs(Body.Pitch) < 20.0;
	MotionWeight = FMath::FInterpTo(MotionWeight, bOnBody ? 1.f : 0.f, DeltaTime, 10.f);
	Motion = Settings.GetMotion(BodyMove * MotionWeight, LookMove * MotionWeight, Body.Roll * MotionWeight);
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
	ViewMaterial->SetScalarParameterValue(TEXT("MoveX"), Motion.Move.X);
	ViewMaterial->SetScalarParameterValue(TEXT("MoveY"), Motion.Move.Y);
	ViewMaterial->SetScalarParameterValue(TEXT("Tilt"), FMath::DegreesToRadians(Motion.Tilt));
	ViewMaterial->SetScalarParameterValue(TEXT("Power"), Alpha);
	// The material draws over the white (flashbang) or black (death, level change) screen of the engine, so it has to step back.
	ViewMaterial->SetScalarParameterValue(TEXT("ScreenFade"), CameraOwner->bEnableFading ? FMath::Clamp(CameraOwner->FadeAmount, 0.f, 1.f) : 0.f);
	// On its own with full weight, like the night vision: blending would mix the parameters with the defaults of the material.
	FPostProcessSettings MaterialSettings;
	MaterialSettings.AddBlendable(ViewMaterial, 1.f);
	CameraOwner->AddCachedPPBlend(MaterialSettings, 1.f);
}
