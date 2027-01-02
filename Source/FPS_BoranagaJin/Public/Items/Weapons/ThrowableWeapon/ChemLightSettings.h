#pragma once

#include "CoreMinimal.h"
#include "ChemLightSettings.generated.h"

class AChemLightMarker;
class UMaterialInterface;
class UMeshComponent;
class UPointLightComponent;
class USoundBase;

/** A glow stick that marks a place (Docs/ChemLight_Design.md). */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FChemLightSettings
{
	GENERATED_BODY()

	/** The pickup that lies where the stick stopped. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight") TSubclassOf<AChemLightMarker> MarkerClass;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight", meta = (ClampMin = "0.0", Units = "cm")) float LightRadius = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight", meta = (ClampMin = "0.0")) float LightIntensity = 35.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight") FLinearColor LightColor = FLinearColor(0.1f, 1.f, 0.25f);
	/** From here on the light around the stick gets darker. The stick itself stays bright. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight", meta = (ClampMin = "0.0", Units = "cm")) float LightFadeStart = 2000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight", meta = (ClampMin = "0.0", Units = "cm")) float LightFadeEnd = 2500.f;
	/** Enemies hear the stick land from here. It is an ordinary noise: they come to look. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight", meta = (ClampMin = "0.0", Units = "cm")) float ImpactNoiseRange = 800.f;
	/** On the first material slot of the stick while it glows. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight") UMaterialInterface* GlowMaterial = nullptr;
	/** Bending the stick as it leaves the hand. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChemLight") USoundBase* CrackSound = nullptr;

	/** Without shadows, because there is no limit for the number of sticks. */
	void TurnOn(UPointLightComponent& Light, UMeshComponent& Stick) const;
};
