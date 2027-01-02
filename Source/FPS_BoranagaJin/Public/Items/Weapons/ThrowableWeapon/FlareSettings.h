#pragma once

#include "CoreMinimal.h"
#include "FlareSettings.generated.h"

class USoundBase;

/** Light and burn time of a flare (Docs/ThrowableFlare_Design.md). */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FFlareSettings
{
	GENERATED_BODY()

	/** From the ignition in the hand until it goes out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "1.0", Units = "s")) float BurnTime = 60.f;
	/** The light gets darker during the last seconds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "0.1", Units = "s")) float FadeTime = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "0.0", Units = "cm")) float LightRadius = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "0.0")) float LightIntensity = 3000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare") FLinearColor LightColor = FLinearColor(1.f, 0.08f, 0.03f);
	/** Share of the light while it is held, close to the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "0.0", ClampMax = "1.0")) float HeldLightScale = 0.5f;
	/** Enemies stay this far away as long as no wall is in between. Shrinks with the light. 0: they ignore the flare. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare", meta = (ClampMin = "0.0", Units = "cm")) float AvoidRadius = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare") USoundBase* IgniteSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare") USoundBase* LoopSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flare") USoundBase* EndSound = nullptr;
};
