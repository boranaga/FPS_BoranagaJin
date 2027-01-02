#pragma once

#include "CoreMinimal.h"
#include "Math/Interval.h"
#include "Objects/DestructibleObject.h"
#include "CCTVCamera.generated.h"

class USceneCaptureComponent2D;
class USpotLightComponent;
class UTextureRenderTarget2D;

/** The picture a camera sends to its monitors. */
UENUM(BlueprintType)
enum class ECCTVViewMode : uint8
{
	Normal,
	NightVisionGreen,
	NightVisionMono
};

UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API ACCTVCamera : public ADestructibleObject
{
	GENERATED_BODY()

public:
	ACCTVCamera();
	void CaptureForMonitor(UTextureRenderTarget2D* Output);

	/** Display gain shared by all monitors receiving this camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV", meta = (ClampMin = "0.0", UIMax = "4.0"))
	float CameraBrightness = 1.f;

	virtual void OnAfterLoad() override;

	/** Shared by all monitors receiving this camera. */
	UFUNCTION(BlueprintCallable, Category = "CCTV|View Mode")
	void SetViewMode(ECCTVViewMode NewMode) { ViewMode = NewMode; }

	UFUNCTION(BlueprintPure, Category = "CCTV|View Mode")
	ECCTVViewMode GetViewMode() const { return ViewMode; }

	/** Turn away from the placed direction, within the limits. Yaw is around the world's up axis, so the picture stays level. */
	UFUNCTION(BlueprintCallable, Category = "CCTV|Pan Tilt")
	void SetPanTilt(float NewYaw, float NewPitch);

	UFUNCTION(BlueprintPure, Category = "CCTV|Pan Tilt")
	float GetPanYaw() const { return PanYaw; }
	UFUNCTION(BlueprintPure, Category = "CCTV|Pan Tilt")
	float GetPanPitch() const { return PanPitch; }

	/** Direction: X is yaw to the right, Y is pitch up. False at the limit, when broken, or when control is off. */
	UFUNCTION(BlueprintPure, Category = "CCTV|Pan Tilt")
	bool CanTurn(FVector2D Direction) const;

	/** Turn at RotationSpeed for DeltaTime. */
	UFUNCTION(BlueprintCallable, Category = "CCTV|Pan Tilt")
	void Turn(FVector2D Direction, float DeltaTime);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV")
	TObjectPtr<USceneCaptureComponent2D> Lens;

	/** Infrared light of the night vision modes. It is on only during this camera's own capture, so nothing else ever sees it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV|View Mode")
	TObjectPtr<USpotLightComponent> InfraredLight;

	/** The mode at the start. Players change it on a monitor. */
	UPROPERTY(EditAnywhere, SaveGame, BlueprintReadOnly, Category = "CCTV|View Mode")
	ECCTVViewMode ViewMode = ECCTVViewMode::Normal;

	virtual void BeginPlay() override;

	/** Off: this camera cannot be turned from a monitor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Pan Tilt")
	bool bCanTurn = true;

	/** Yaw limits from the placed direction. Negative is left. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Pan Tilt", meta = (UIMin = "-180.0", UIMax = "180.0", Units = "deg"))
	FFloatInterval YawLimits = FFloatInterval(-60.f, 60.f);

	/** Pitch limits from the placed direction. Negative is down. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Pan Tilt", meta = (UIMin = "-90.0", UIMax = "90.0", Units = "deg"))
	FFloatInterval PitchLimits = FFloatInterval(-30.f, 30.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Pan Tilt", meta = (ClampMin = "0.0", Units = "DegreesPerSecond"))
	float RotationSpeed = 30.f;

	/** Turn the meshes with the lens, around the actor's origin. Off for a body with a fixed mount. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CCTV|Pan Tilt")
	bool bTurnBody = true;

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "CCTV|Pan Tilt")
	float PanYaw = 0.f;
	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "CCTV|Pan Tilt")
	float PanPitch = 0.f;

private:
	void CacheRestPose();
	void ApplyPanTilt();

	/** Relative transforms at zero yaw and pitch. */
	TMap<TObjectKey<USceneComponent>, FTransform> RestPose;
};
