#pragma once

// What melee weapons of the player do to an Enemy (Docs/MeleeWeapon_Design.md chapter 6).

#include "CoreMinimal.h"
#include "EnemyMeleeTypes.generated.h"

UENUM(BlueprintType)
enum class EEnemyMeleeResponse : uint8
{
	/** Is hurt, flinches and staggers. */
	Vulnerable,
	/** Feels nothing. The weapon bounces off. */
	Immune
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyMeleeSettings
{
	GENERATED_BODY()

	static constexpr float PushTime = 0.3f;

	UPROPERTY(EditAnywhere, Category = "Melee")
	EEnemyMeleeResponse Response = EEnemyMeleeResponse::Vulnerable;
	UPROPERTY(EditAnywhere, Category = "Melee", meta = (ClampMin = "0.0"))
	float DamageScale = 1.f;

	/** The stagger power of the hits adds up to this. Crowbar: 1 each, pipe wrench: 2. */
	UPROPERTY(EditAnywhere, Category = "Melee|Stagger", meta = (ClampMin = "0.1"))
	float StaggerThreshold = 2.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Stagger", meta = (ClampMin = "0.1", Units = "s"))
	float StaggerMemory = 3.f;
	UPROPERTY(EditAnywhere, Category = "Melee|Stagger", meta = (ClampMin = "0.0", Units = "s"))
	float StaggerDuration = 0.8f;
	/** From the start of a stagger. Until then hits only make it flinch. */
	UPROPERTY(EditAnywhere, Category = "Melee|Stagger", meta = (ClampMin = "0.0", Units = "s"))
	float StaggerCooldown = 4.f;
	/** Pushed back while it staggers. */
	UPROPERTY(EditAnywhere, Category = "Melee|Stagger", meta = (ClampMin = "0.0"))
	float PushScale = 1.f;

	/** The player can block its blows. */
	UPROPERTY(EditAnywhere, Category = "Melee|Block")
	bool bAttackCanBeBlocked = true;
};
