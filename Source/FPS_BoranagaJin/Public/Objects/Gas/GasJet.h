#pragma once

#include "CoreMinimal.h"

/** The cone of gas in front of a hole in a pipe. */
struct FGasJet
{
	FVector Origin = FVector::ZeroVector;
	FVector Direction = FVector::ForwardVector;
	float Length = 0.f;
	float HoleRadius = 0.f;
	/** Tangent of the half angle. */
	float Spread = 0.f;

	/** An upright body (capsule) touches the cone. OutPoint: the touched height on the axis of the body. */
	bool Touches(const FVector& Center, float HalfHeight, float Radius, FVector* OutPoint = nullptr) const
	{
		constexpr int32 Samples = 9;
		const float Reach = FMath::Max(0.f, HalfHeight - Radius);
		double Best = BIG_NUMBER;
		for (int32 Index = 0; Index < Samples; ++Index)
		{
			const FVector Point = Center + FVector(0.f, 0.f, FMath::Lerp(-Reach, Reach, static_cast<float>(Index) / (Samples - 1)));
			const double Along = FVector::DotProduct(Point - Origin, Direction);
			if (Along < 0.0 || Along > Length + Radius) { continue; }
			const double Gap = FVector::Dist(Point, Origin + Direction * Along) - (HoleRadius + Along * Spread + Radius);
			if (Gap > 0.0 || Gap >= Best) { continue; }
			Best = Gap;
			if (OutPoint) { *OutPoint = Point; }
		}
		return Best <= 0.0;
	}
};
