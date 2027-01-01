#include "UI/MeleeAimWidget.h"

#include "Brushes/SlateRoundedBoxBrush.h"
#include "HAL/PlatformTime.h"
#include "Rendering/DrawElements.h"

void UMeleeAimWidget::ShowHit(bool bEffective)
{
	HitAt = FPlatformTime::Seconds();
	bHitEffective = bEffective;
}

FLinearColor UMeleeAimWidget::GetDotColor() const
{
	const FLinearColor Normal(1.f, 1.f, 1.f, 0.75f);
	if (HitAt < 0.0) { return Normal; }
	const float Flash = 1.f - static_cast<float>(FMath::Clamp((FPlatformTime::Seconds() - HitAt) / FlashTime, 0.0, 1.0));
	return FMath::Lerp(Normal, bHitEffective ? FLinearColor(1.f, 0.15f, 0.1f, 1.f) : FLinearColor(1.f, 0.7f, 0.1f, 1.f), Flash);
}

int32 UMeleeAimWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements,
	int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	LayerId = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId, InWidgetStyle, bParentEnabled);
	static const FSlateRoundedBoxBrush Dot(FLinearColor::White, 2.5f);
	const FVector2D Size(5.0, 5.0);
	FSlateDrawElement::MakeBox(OutDrawElements, ++LayerId, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(AllottedGeometry.GetLocalSize() * 0.5 - Size * 0.5)),
		&Dot, ESlateDrawEffect::None, GetDotColor());
	return LayerId;
}
