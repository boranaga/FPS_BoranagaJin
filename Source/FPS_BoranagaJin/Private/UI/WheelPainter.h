#pragma once

#include "CoreMinimal.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/Geometry.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"

/** 투척 무기 휠과 퀵슬롯을 그리는 데 필요한 도형과 글자. 좌표는 위젯의 로컬 좌표다. */
struct FWheelPainter
{
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	int32 Layer;
	float Opacity;
	FVector2f Center;

	FLinearColor Fade(FLinearColor Color) const
	{
		Color.A *= Opacity;
		return Color;
	}

	static FVector2f Direction(float Degrees)
	{
		// 0도가 위쪽이고 시계 방향으로 늘어난다.
		const float Radians = FMath::DegreesToRadians(Degrees);
		return FVector2f(FMath::Sin(Radians), -FMath::Cos(Radians));
	}

	/** 안쪽과 바깥쪽 가장자리를 화면의 한 픽셀만큼 흐리게 해서 계단 모양이 보이지 않게 한다. */
	void Arc(float Inner, float Outer, float Start, float End, const FLinearColor& Color) const
	{
		const float Edge = 1.f / FMath::Max(Geometry.GetAccumulatedLayoutTransform().GetScale(), KINDA_SMALL_NUMBER);
		const float Radii[4] = { FMath::Max(Inner - Edge, 0.f), Inner, Outer, Outer + Edge };
		const FColor Solid = Fade(Color).ToFColor(false);
		const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
		const int32 Steps = FMath::Max(2, FMath::CeilToInt((End - Start) / 2.f));

		TArray<FSlateVertex> Vertices;
		TArray<SlateIndex> Indices;
		Vertices.Reserve((Steps + 1) * 4);
		Indices.Reserve(Steps * 18);
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			const FVector2f Dir = Direction(FMath::Lerp(Start, End, static_cast<float>(Step) / Steps));
			for (int32 Ring = 0; Ring < 4; ++Ring)
			{
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
					Center + Dir * Radii[Ring], FVector2f(0.5f, 0.5f), Ring == 0 || Ring == 3 ? Clear : Solid));
			}
			if (Step == Steps) { break; }
			for (int32 Ring = 0; Ring < 3; ++Ring)
			{
				const SlateIndex A = Step * 4 + Ring;
				for (const SlateIndex Index : { A, SlateIndex(A + 1), SlateIndex(A + 4), SlateIndex(A + 4), SlateIndex(A + 1), SlateIndex(A + 5) })
				{
					Indices.Add(Index);
				}
			}
		}
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}

	/** 왼쪽에서 오른쪽으로 진해지고, SolidFrom(0~1)부터 오른쪽 끝까지 같은 색인 상자. */
	void FadeInBox(const FVector2f& Position, const FVector2f& Size, float SolidFrom, const FLinearColor& Color) const
	{
		const FColor Solid = Fade(Color).ToFColor(false);
		const FColor Clear(Solid.R, Solid.G, Solid.B, 0);
		const float Columns[3] = { 0.f, SolidFrom * Size.X, Size.X };
		TArray<FSlateVertex> Vertices;
		for (int32 Column = 0; Column < 3; ++Column)
		{
			for (const float Y : { 0.f, Size.Y })
			{
				Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Geometry.GetAccumulatedRenderTransform(),
					Position + FVector2f(Columns[Column], Y), FVector2f(0.5f, 0.5f), Column == 0 ? Clear : Solid));
			}
		}
		const TArray<SlateIndex> Indices = { 0, 2, 1, 1, 2, 3, 2, 4, 3, 3, 4, 5 };
		const FSlateResourceHandle Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
		FSlateDrawElement::MakeCustomVerts(Elements, Layer, Handle, Vertices, Indices, nullptr, 0, 0);
	}

	void Line(const FVector2f& From, const FVector2f& To, const FLinearColor& Color, float Thickness) const
	{
		FSlateDrawElement::MakeLines(Elements, Layer, Geometry.ToPaintGeometry(), TArray<FVector2f>{ From, To }, ESlateDrawEffect::None, Fade(Color), true, Thickness);
	}

	void Box(const FVector2f& Position, const FVector2f& Size, const FSlateBrush* Brush, const FLinearColor& Color) const
	{
		FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Position)), Brush, ESlateDrawEffect::None, Fade(Color));
	}

	static float TextWidth(const FString& String, int32 Size, const ANSICHAR* Typeface = "Regular")
	{
		return String.IsEmpty() ? 0.f : FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, FCoreStyle::GetDefaultFontStyle(Typeface, Size)).X;
	}

	/** 글자의 세로 가운데에서 밑줄(baseline)까지의 거리. 크기가 다른 글자를 나란히 놓을 때 쓴다. */
	static float TextBaseline(int32 Size, const ANSICHAR* Typeface = "Regular")
	{
		const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		return Measure->GetMaxCharacterHeight(Font) * 0.5f + Measure->GetBaseline(Font);
	}

	/** AlignX: 0이면 X가 왼쪽 끝, 0.5면 가운데, 1이면 오른쪽 끝. Y는 글자의 세로 가운데다. */
	void Text(const FString& String, const FVector2f& Position, float AlignX, int32 Size, const FLinearColor& Color, const ANSICHAR* Typeface = "Regular") const
	{
		if (String.IsEmpty()) { return; }
		const FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		const FVector2f Extent(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(String, Font));
		const FVector2f At = Position - FVector2f(Extent.X * AlignX, Extent.Y * 0.5f);
		// 밝은 배경에서도 읽히도록 그림자를 먼저 그린다.
		const TPair<float, FLinearColor> Passes[] = { { 1.5f, FLinearColor(0.f, 0.f, 0.f, 0.7f * Color.A) }, { 0.f, Color } };
		for (const TPair<float, FLinearColor>& Pass : Passes)
		{
			FSlateDrawElement::MakeText(Elements, Layer, Geometry.ToPaintGeometry(Extent, FSlateLayoutTransform(At + FVector2f(Pass.Key, Pass.Key))),
				String, Font, ESlateDrawEffect::None, Fade(Pass.Value));
		}
	}
};
