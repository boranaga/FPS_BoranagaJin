#pragma once

#include "CoreMinimal.h"
#include "EnemyEvidence.generated.h"

/** What kind of observation an Evidence entry is (EnemyAI_Design.md 3.1). */
UENUM(BlueprintType)
enum class EEnemyEvidenceKind : uint8
{
	SightConfirmed,
	SightLost,
	Hearing,
	LightCue,
	BloodTrace,
	EnvironmentalChange,
	DetectorCue,
	Damage,
	ClearSearch,
	/** A glow stick: the player was here at some time. */
	MarkerSeen,
	Count UMETA(Hidden)
};

constexpr int32 EnemyEvidenceKindCount = static_cast<int32>(EEnemyEvidenceKind::Count);

/**
 * One observation, copied at the moment it was made. It never points at the
 * player Actor, so reading it later cannot reveal where the player is now.
 */
USTRUCT(BlueprintType)
struct FEnemyEvidence
{
	GENERATED_BODY()

	/** Issued by UEnemyMemoryComponent; 0 = not stored yet. */
	uint32 EvidenceId = 0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	EEnemyEvidenceKind Kind = EEnemyEvidenceKind::Hearing;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	FVector ObservedPosition = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	bool bHasPosition = false;

	/** Only when it could actually be observed (player velocity in sight, damage direction). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	FVector ObservedDirection = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	bool bHasDirection = false;

	/** Confidence when observed, [0,1]. It decays with the kind's half-life. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	float Confidence = 0.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	float ErrorRadiusCm = 0.f;

	/** World time (pauses with the game). Negative = stamp when stored. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	double ObservedAt = -1.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	FName RoomId = NAME_None;

	/** Repeated events of one source (a gunshot burst, one light) share this and merge. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Evidence")
	FName CorrelationId = NAME_None;

	static FEnemyEvidence At(EEnemyEvidenceKind InKind, const FVector& Position,
		float InConfidence, float InErrorRadiusCm)
	{
		FEnemyEvidence Evidence;
		Evidence.Kind = InKind;
		Evidence.ObservedPosition = Position;
		Evidence.bHasPosition = true;
		Evidence.Confidence = FMath::Clamp(InConfidence, 0.f, 1.f);
		Evidence.ErrorRadiusCm = FMath::Max(0.f, InErrorRadiusCm);
		return Evidence;
	}

	static FEnemyEvidence Toward(EEnemyEvidenceKind InKind, const FVector& Direction, float InConfidence)
	{
		FEnemyEvidence Evidence;
		Evidence.Kind = InKind;
		Evidence.ObservedDirection = Direction.GetSafeNormal();
		Evidence.bHasDirection = !Evidence.ObservedDirection.IsNearlyZero();
		Evidence.Confidence = FMath::Clamp(InConfidence, 0.f, 1.f);
		return Evidence;
	}
};

/** How fast one kind of evidence fades. */
USTRUCT(BlueprintType)
struct FEnemyEvidenceDecay
{
	GENERATED_BODY()

	/** c(t) = c0 * 2^(-dt / HalfLife) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence", meta = (ClampMin = "0.1"))
	float HalfLifeSeconds = 5.f;

	/** Removed after this age even if confidence is still above the floor. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Evidence", meta = (ClampMin = "0.1"))
	float TimeToLiveSeconds = 15.f;
};

namespace EnemyEvidenceMath
{
	/** Confidence after Age seconds with the given half-life (never NaN, clamped to [0,1]). */
	inline float DecayedConfidence(float InitialConfidence, double AgeSeconds, float HalfLifeSeconds)
	{
		const float C0 = FMath::Clamp(InitialConfidence, 0.f, 1.f);
		if (AgeSeconds <= 0.0) { return C0; }
		const float HalfLife = FMath::Max(0.1f, HalfLifeSeconds);
		return C0 * FMath::Pow(2.f, -static_cast<float>(AgeSeconds) / HalfLife);
	}
}
