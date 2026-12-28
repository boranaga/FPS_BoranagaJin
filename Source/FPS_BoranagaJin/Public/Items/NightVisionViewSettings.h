#pragma once

#include "CoreMinimal.h"
#include "NightVisionViewSettings.generated.h"

class UMaterialInterface;
class UTexture2D;

/** Shape of the picture seen through the night vision goggles. The order is also the order of the settings menu. */
UENUM(BlueprintType)
enum class ENightVisionViewShape : uint8
{
	/** Settings menu only: use FNightVisionViewSettings::DefaultShape of the item. */
	ItemDefault,
	FullScreen,
	Monocular,
	Binocular,
	Panoramic,
	Quad,
	Goggles,
	/** FNightVisionViewSettings::CustomMask. Not in the settings menu. */
	Custom
};

/** One lens shape. All lengths are in screen heights, so circles stay round on every screen. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FNightVisionLensShape
{
	GENERATED_BODY()

	/** Number of circles side by side. 0 = one rounded box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0", ClampMax = "8"))
	int32 LensCount = 1;
	/** Radius of a circle, or of the corners of the box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0.01"))
	float Radius = 0.47f;
	/** Distance between two circles. With 3 or more circles it grows on screens wider than 16:9. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0"))
	float Spacing = 0.f;
	/** Half width and half height of the box. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision")
	FVector2D HalfSize = FVector2D(0.84, 0.45);
	/** Width of the soft edge. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0.001"))
	float Softness = 0.02f;

	FNightVisionLensShape() = default;
	FNightVisionLensShape(int32 InCount, float InRadius, float InSpacing) : LensCount(InCount), Radius(InRadius), Spacing(InSpacing) {}
};

/** Everything UNightVisionCameraModifier needs to draw the picture. Set in the item Blueprint. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FNightVisionViewSettings
{
	GENERATED_BODY()

	FNightVisionViewSettings();

	/** M_NightVision: post process material, after tonemapping. Without it only the exposure changes. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision")
	TObjectPtr<UMaterialInterface> Material;
	/** Used while the settings menu is on "item default". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Shape")
	ENightVisionViewShape DefaultShape = ENightVisionViewShape::Panoramic;
	/** White = visible, black = outside the lens. Stretched over the screen. Only for the shape Custom. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Shape")
	TObjectPtr<UTexture2D> CustomMask;
	/** Sizes of the shapes drawn by formula. FullScreen and Custom have none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Shape")
	TMap<ENightVisionViewShape, FNightVisionLensShape> LensShapes;

	/** Time (s) to turn the picture on or off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0"))
	float FadeTime = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision", meta = (ClampMin = "0", ClampMax = "1"))
	float NoiseAmount = 0.16f;

	/** Narrow exposure range (EV100): the picture cannot adapt to a bright place, which burns out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure")
	float MinExposure = -2.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure")
	float MaxExposure = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure")
	float ExposureBias = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure", meta = (ClampMin = "0.02"))
	float ExposureSpeedUp = 6.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure", meta = (ClampMin = "0.02"))
	float ExposureSpeedDown = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Exposure", meta = (ClampMin = "0"))
	float BloomIntensity = 1.5f;

	/** Low battery: steady picture (s) between two short dips. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Low Battery")
	FVector2f DipPause = FVector2f(4.f, 8.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Low Battery")
	FVector2f DipLength = FVector2f(0.08f, 0.25f);
	/** Brightness during a dip. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Low Battery", meta = (ClampMin = "0", ClampMax = "1"))
	float DipBrightness = 0.35f;
	/** Steady brightness used instead of the dips when the player has turned on "reduce flashes". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Night Vision|Low Battery", meta = (ClampMin = "0", ClampMax = "1"))
	float ReducedFlashBrightness = 0.7f;

	/** The shape to draw for the player's choice. Never ItemDefault, and Custom only with a mask. */
	ENightVisionViewShape ResolveShape(ENightVisionViewShape PlayerChoice) const;
};
