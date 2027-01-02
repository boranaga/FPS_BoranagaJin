#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "MeleeAimWidget.generated.h"

/** The dot in the middle of the screen while a melee weapon is held. It flashes when the weapon hits something. */
UCLASS()
class FPS_BORANAGAJIN_API UMeleeAimWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	/** @param bEffective false: the weapon bounced off */
	void ShowHit(bool bEffective);
	FLinearColor GetDotColor() const;

protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
		int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	static constexpr double FlashTime = 0.18;
	double HitAt = -1.0;
	bool bHitEffective = false;
};
