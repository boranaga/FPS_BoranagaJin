#pragma once

// Body part reactions of an Enemy to bullets (Docs/EnemyAI_Design.md 12.28).

#include "CoreMinimal.h"
#include "EnemyHitReactionTypes.generated.h"

class UAnimSequence;

UENUM(BlueprintType)
enum class EEnemyBodyPart : uint8
{
	None,
	Head,
	Torso,
	ArmLeft,
	ArmRight,
	LegLeft,
	LegRight,
	Count UMETA(Hidden)
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FEnemyHitReactionSettings
{
	GENERATED_BODY()

	/** Off: every hit does the same again. Head shots still do more damage. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction")
	bool bEnabled = true;

	/** Hits on the same part add up while they are younger than this. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction", meta = (ClampMin = "0.1", Units = "s"))
	float HitMemory = 3.f;
	/** Pellets of one shot count at most this often for each part. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction", meta = (ClampMin = "1"))
	int32 MaximumHitsPerShot = 3;
	/** No second big reaction of the same part for this long. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction", meta = (ClampMin = "0.0", Units = "s"))
	float BigReactionCooldown = 6.f;

	/** Hits needed for the big reaction. 0: never. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Head", meta = (ClampMin = "0"))
	int32 HeadHits = 2;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Head", meta = (ClampMin = "0.0", Units = "s"))
	float HeadStaggerDuration = 0.5f;

	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Torso", meta = (ClampMin = "0"))
	int32 TorsoHits = 8;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Torso", meta = (ClampMin = "0.0", Units = "s"))
	float TorsoStaggerDuration = 0.4f;

	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Arm", meta = (ClampMin = "0"))
	int32 ArmHits = 5;
	/** Attacks less often for this long. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Arm", meta = (ClampMin = "0.0", Units = "s"))
	float ArmWeakDuration = 4.f;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Arm", meta = (ClampMin = "1.0"))
	float ArmAttackCooldownScale = 1.5f;

	/** Every hit on a leg. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0.0", Units = "s"))
	float LegSlowDuration = 1.f;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float LegSlowSpeedScale = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0"))
	int32 LegHits = 5;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0.0", Units = "s"))
	float LegStaggerDuration = 0.7f;
	/** Limps after the stagger. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0.0", Units = "s"))
	float LimpDuration = 5.f;
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Leg", meta = (ClampMin = "0.05", ClampMax = "1.0"))
	float LimpSpeedScale = 0.6f;

	/** How far the part that was hit is knocked back. 0: not at all. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Animation", meta = (ClampMin = "0.0", ClampMax = "3.0"))
	float FlinchScale = 1.f;
	/** Played over the whole body during a stagger of the head or the torso, and of a leg. */
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Animation")
	TSoftObjectPtr<UAnimSequence> StaggerAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_Damage.Anim_Monster_10_Damage")));
	UPROPERTY(EditAnywhere, Category = "Hit Reaction|Animation")
	TSoftObjectPtr<UAnimSequence> LegStaggerAnimation = TSoftObjectPtr<UAnimSequence>(FSoftObjectPath(TEXT("/Game/Monster_Pack_3/Animations/Monster_10/Anim_Monster_10_Damage2.Anim_Monster_10_Damage2")));
};
