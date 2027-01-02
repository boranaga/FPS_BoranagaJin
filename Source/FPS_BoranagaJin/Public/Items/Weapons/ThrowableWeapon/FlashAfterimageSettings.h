#pragma once

#include "CoreMinimal.h"
#include "FlashAfterimageSettings.generated.h"

class UMaterialInterface;

/** The picture burnt into the eyes of a player who looked at a flashbang. It lasts as long as the white screen. */
USTRUCT(BlueprintType)
struct FFlashAfterimageSettings
{
	GENERATED_BODY()

	/** M_FlashAfterimage. None: no afterimage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage") TObjectPtr<UMaterialInterface> Material = nullptr;
	/** Only if the flash is within this angle of the middle of the view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg")) float MaxViewAngle = 45.f;
	/** Multiplied by the flash intensity (0~1). The picture hides the real view completely from 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage", meta = (ClampMin = "0.0")) float OpacityScale = 1.5f;
	/** Part of the duration after which the real view comes back through the picture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage", meta = (ClampMin = "0.0", ClampMax = "0.95")) float FadeStart = 0.7f;
	/** Share of the screen height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage", meta = (ClampMin = "0.0", ClampMax = "0.05")) float BlurRadius = 0.008f;
	/** Bright spot where the flash went off, share of the screen height. It is the last thing to disappear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Afterimage", meta = (ClampMin = "0.0", ClampMax = "1.0")) float SpotRadius = 0.1f;
};
