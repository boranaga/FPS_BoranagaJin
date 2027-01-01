#include "Items/GasMaskViewSettings.h"

#include "Materials/MaterialInterface.h"

FGasMaskViewSettings::FGasMaskViewSettings()
{
	Frames.Add(EGasMaskFrameShape::ThinFrame, FGasMaskFrame(1, FVector2D(0.875, 0.485), 0.13f, 0.f, 0.f, 0.04f));
	Frames.Add(EGasMaskFrameShape::Panoramic, FGasMaskFrame(1, FVector2D(0.86, 0.47), 0.27f, 0.f, 0.08f, 0.12f));
	Frames.Add(EGasMaskFrameShape::TwinLens, FGasMaskFrame(2, FVector2D(0.43, 0.43), 0.43f, 0.84f, 0.f, 0.04f));
	Frames.Add(EGasMaskFrameShape::Goggles, FGasMaskFrame(2, FVector2D(0.45, 0.4), 0.22f, 0.8f, 0.f, 0.05f));
}

FGasMaskFog FGasMaskViewSettings::GetFog(float Load, float Exhale, bool bFilterDepleted) const
{
	Load = FMath::Clamp(Load, 0.f, 1.f);
	const float Left = FMath::Clamp(bFilterDepleted ? DepletedFogAfterInhale : FogAfterInhale, 0.f, 1.f);
	const float Amount = FMath::Lerp(Left, 1.f, FMath::Clamp(Exhale, 0.f, 1.f));
	FGasMaskFog Fog;
	Fog.Reach = FMath::Lerp(FogReach.X, FogReach.Y, Load) * Amount * (bFilterDepleted ? DepletedFogScale.X : 1.f);
	Fog.Opacity = FMath::Clamp(FMath::Lerp(FogOpacity.X, FogOpacity.Y, Load) * FMath::Sqrt(Amount) * (bFilterDepleted ? DepletedFogScale.Y : 1.f), 0.f, 1.f);
	return Fog;
}

FGasMaskMotion FGasMaskViewSettings::GetMotion(const FVector2f& Body, const FVector2f& Look, float Roll) const
{
	const auto Limit = [](float Value, float Max) { return Max > 0.f ? Max * FMath::Tanh(Value / Max) : 0.f; };
	FGasMaskMotion Motion;
	const FVector2f Wanted = Body * Movement.MoveStrength + Look * Movement.LookStrength;
	const float Length = Wanted.Size();
	if (Length > UE_SMALL_NUMBER) Motion.Move = Wanted * (Limit(Length, Movement.MaxMove) / Length);
	Motion.Tilt = Limit(Roll * Movement.TiltStrength, Movement.MaxTilt);
	return Motion;
}
