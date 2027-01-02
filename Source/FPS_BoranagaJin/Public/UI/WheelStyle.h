#pragma once

#include "CoreMinimal.h"

/** 투척 무기 휠과 인벤토리가 함께 쓰는 모양. */
namespace WheelStyle
{
	inline const FLinearColor Highlight(0.16f, 0.42f, 0.78f, 0.55f);
	inline const FLinearColor Equipped(0.24f, 0.56f, 0.95f, 1.f);
	/** 휠은 색을 화면 값 그대로 정점에 쓰고, 브러시는 선형 값을 받는다. 브러시에서 같은 색으로 보이게 바꾼다. */
	inline FLinearColor ToBrushColor(const FLinearColor& Color)
	{
		FLinearColor Result = FLinearColor::FromSRGBColor(Color.ToFColor(false));
		Result.A = Color.A;
		return Result;
	}

	inline constexpr float BlurStrength = 8.f;
	inline constexpr float BackgroundDarkness = 0.35f;
	/** 배경이 흐려지는 시간(초). */
	inline constexpr float BackgroundFadeTime = 0.2f;
}
