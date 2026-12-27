#pragma once

#include "CoreMinimal.h"
#include "PlayerLadderBobSettings.generated.h"

/** View movement of one rung on a ladder. The view leans to the hand that keeps its hold, so the sides alternate. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FPlayerLadderBobSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (Units = "deg"))
	float Roll = 3.5f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (Units = "deg"))
	float Yaw = 1.8f;
	/** Sideways, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (Units = "cm"))
	float Sway = 1.2f;
	/** Settling on the new rung. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (Units = "cm"))
	float Dip = 0.8f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (Units = "deg"))
	float DipPitch = 0.5f;
	/** Climbing down moves the view this much less. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "0.0"))
	float DownScale = 0.7f;
	/** Getting on and climbing onto the upper floor dip the view this much more. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ladder", meta = (ClampMin = "0.0"))
	float ExitDip = 3.f;
};
