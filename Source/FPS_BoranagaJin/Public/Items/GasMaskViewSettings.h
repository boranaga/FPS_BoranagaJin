#pragma once

#include "CoreMinimal.h"
#include "GasMaskViewSettings.generated.h"

class UMaterialInterface;

/** Shape of the window seen through the gas mask. */
UENUM(BlueprintType)
enum class EGasMaskFrameShape : uint8
{
	/** Glass and fog only. */
	NoFrame,
	ThinFrame,
	/** One wide window with a nose piece, like SM_GasMask. */
	Panoramic,
	/** Two round lenses. */
	TwinLens,
	/** Two wide rounded lenses. */
	Goggles
};

/** One window shape. All lengths are in screen heights of a 16:9 screen. Other screens stretch it sideways, so that it always fits. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FGasMaskFrame
{
	GENERATED_BODY()

	/** One window, or two side by side. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "1", ClampMax = "2"))
	int32 LensCount = 1;
	/** Half width and half height of one window. Half a screen is 0.89 x 0.5. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask")
	FVector2D HalfSize = FVector2D(0.86, 0.47);
	/** Radius of the corners. The same as both half sizes = a circle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0"))
	float CornerRadius = 0.2f;
	/** Distance between the centers of two windows. Keep it below the full width, or the frame covers the crosshair. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0"))
	float Spacing = 0.f;
	/** How far the nose piece comes up from the bottom of the screen. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "0.3"))
	float NoseHeight = 0.f;
	/** Softens the corners where two windows, or a window and the nose piece, meet. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0.001"))
	float Blend = 0.04f;

	FGasMaskFrame() = default;
	FGasMaskFrame(int32 InCount, const FVector2D& InHalfSize, float InCornerRadius, float InSpacing, float InNoseHeight, float InBlend)
		: LensCount(InCount), HalfSize(InHalfSize), CornerRadius(InCornerRadius), Spacing(InSpacing), NoseHeight(InNoseHeight), Blend(InBlend) {}
};

/** How the frame, the glass and the fog move with the camera. The scene and the crosshair stay where they are. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FGasMaskMoveSettings
{
	GENERATED_BODY()

	/** Shift from the steps, crouching, landing, hits and every other movement of the camera on the body. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "5"))
	float MoveStrength = 1.f;
	/** Share of the camera roll (steps, leaning) that tilts the frame. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "5"))
	float TiltStrength = 1.f;
	/** Shift from turning the view: mouse and weapon recoil. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "5"))
	float LookStrength = 1.f;
	/** The shift gets close to this, but never passes it (screen heights). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "0.1"))
	float MaxMove = 0.025f;
	/** The tilt gets close to this, but never passes it (degrees). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask", meta = (ClampMin = "0", ClampMax = "10"))
	float MaxTilt = 2.f;
};

/** Where the mask is on the screen at one moment. */
struct FGasMaskMotion
{
	/** Right and down, in screen heights. */
	FVector2f Move = FVector2f::ZeroVector;
	/** Clockwise, in degrees. */
	float Tilt = 0.f;
};

/** Fog on the glass at one moment. */
struct FGasMaskFog
{
	/** How far it comes in from the frame, in screen heights. */
	float Reach = 0.f;
	/** 0..1 at the frame. */
	float Opacity = 0.f;
};

/** Everything UGasMaskCameraModifier needs. Set in the item Blueprint. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FGasMaskViewSettings
{
	GENERATED_BODY()

	FGasMaskViewSettings();

	/** M_GasMaskView: post process material, after tonemapping. None = no picture. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask")
	TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Frame")
	EGasMaskFrameShape FrameShape = EGasMaskFrameShape::Panoramic;
	/** Sizes of the shapes. NoFrame has none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Frame")
	TMap<EGasMaskFrameShape, FGasMaskFrame> Frames;
	/** Time (s) to put the mask on or take it off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Frame", meta = (ClampMin = "0"))
	float FadeTime = 0.3f;
	/** Reflections, tint and bent light at the edge of the glass. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Frame", meta = (ClampMin = "0", ClampMax = "2"))
	float GlassAmount = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Movement")
	FGasMaskMoveSettings Movement;

	/** Reach of the fog at the end of an exhale, calm (X) and out of breath (Y), in screen heights. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog")
	FVector2f FogReach = FVector2f(0.14f, 0.32f);
	/** Opacity of the fog at the end of an exhale, calm (X) and out of breath (Y). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog")
	FVector2f FogOpacity = FVector2f(0.5f, 0.9f);
	/** Share of the fog that is still there at the end of an inhale. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog", meta = (ClampMin = "0", ClampMax = "1"))
	float FogAfterInhale = 0.15f;
	/** The same with a used up filter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog", meta = (ClampMin = "0", ClampMax = "1"))
	float DepletedFogAfterInhale = 0.55f;
	/** Reach (X) and opacity (Y) are multiplied by this with a used up filter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog")
	FVector2f DepletedFogScale = FVector2f(1.3f, 1.3f);
	/** Never any fog this close to the middle of the screen (screen heights), so that aiming stays possible. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gas Mask|Fog", meta = (ClampMin = "0"))
	float ClearRadius = 0.2f;

	/** Load: 0 = calm, 1 = out of breath. Exhale: 0 = lungs full, 1 = lungs empty. */
	FGasMaskFog GetFog(float Load, float Exhale, bool bFilterDepleted) const;
	/** Body: camera on the body, right and down in screen heights. Look: the same for a turn of the view. Roll in degrees. */
	FGasMaskMotion GetMotion(const FVector2f& Body, const FVector2f& Look, float Roll) const;
};
