#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleObject.h"
#include "CCTVCamera.generated.h"

class USceneCaptureComponent2D;
class UTextureRenderTarget2D;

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

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CCTV")
	TObjectPtr<USceneCaptureComponent2D> Lens;
};
