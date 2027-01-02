#include "Items/NightVisionViewSettings.h"

#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"

FNightVisionViewSettings::FNightVisionViewSettings()
{
	LensShapes.Add(ENightVisionViewShape::Monocular, FNightVisionLensShape(1, 0.47f, 0.f));
	LensShapes.Add(ENightVisionViewShape::Binocular, FNightVisionLensShape(2, 0.46f, 0.52f));
	LensShapes.Add(ENightVisionViewShape::Panoramic, FNightVisionLensShape(3, 0.46f, 0.72f));
	LensShapes.Add(ENightVisionViewShape::Quad, FNightVisionLensShape(4, 0.40f, 0.42f));
	LensShapes.Add(ENightVisionViewShape::Goggles, FNightVisionLensShape(0, 0.24f, 0.f));
}

ENightVisionViewShape FNightVisionViewSettings::ResolveShape(ENightVisionViewShape PlayerChoice) const
{
	const ENightVisionViewShape Shape = PlayerChoice == ENightVisionViewShape::ItemDefault ? DefaultShape : PlayerChoice;
	if (Shape == ENightVisionViewShape::FullScreen || LensShapes.Contains(Shape)) return Shape;
	if (Shape == ENightVisionViewShape::Custom && CustomMask) return Shape;
	return LensShapes.Contains(ENightVisionViewShape::Panoramic) ? ENightVisionViewShape::Panoramic : ENightVisionViewShape::FullScreen;
}
