#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightSettings.h"
#include "Items/Weapons/ThrowableWeapon/FlareSettings.h"
#include "Items/Weapons/ThrowableWeapon/FlashAfterimageSettings.h"
#include "ThrowableWeaponProjectileData.generated.h"

class UNiagaraSystem;
class UMaterialInterface;
class USoundBase;

UENUM(BlueprintType)
enum class EThrowableProjectileType : uint8
{
	Grenade		UMETA(DisplayName = "Grenade"),
	Flashbang	UMETA(DisplayName = "Flashbang"),
	SmokeGrenade UMETA(DisplayName = "Smoke Grenade"),
	Molotov		UMETA(DisplayName = "Molotov"),
	Flare		UMETA(DisplayName = "Flare"),
	ChemLight	UMETA(DisplayName = "ChemLight")
};

UENUM(BlueprintType)
enum class EEnemyFlashReaction : uint8
{
	/** Blind, stands still and cannot attack. */
	StunAndBlind	UMETA(DisplayName = "Stun and Blind"),
	/** Loses sight only; keeps acting on what it remembers and hears. */
	BlindOnly		UMETA(DisplayName = "Blind Only"),
	None			UMETA(DisplayName = "None")
};

USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FThrowableWeaponProjectileData : public FTableRowBase
{
	GENERATED_BODY()

	// ---------------------------------------------------------------------
	// General
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|General") EThrowableProjectileType ProjectileType = EThrowableProjectileType::Grenade;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|General", meta = (ClampMin = "0.0")) float FuseTime = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|General", meta = (ClampMin = "0.0")) float InitialLifeSpan = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|General") bool bDetonateOnImpact = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|General") bool bCanAffectOwner = true;

	// ---------------------------------------------------------------------
	// Projectile Movement
	// Launch speed is normally supplied by AThrowableWeapon.
	// MaxSpeed = 0 means no speed clamp.
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float InitialSpeed = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float MaxSpeed = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float InitialRadius = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float ProjectileGravityScale = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement") bool bCanSimpleBounce = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float Bounciness = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float Friction = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement", meta = (ClampMin = "0.0")) float BounceVelocityStopSimulatingThreshold = 50.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Movement") bool bForceSubStepping = true;

	// ---------------------------------------------------------------------
	// Effects
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UNiagaraSystem* TrailEffect = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UNiagaraSystem* ImpactEffect = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UNiagaraSystem* ExplosionEffect = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UNiagaraSystem* FlashEffect = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UNiagaraSystem* SmokeEffect = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect") UMaterialInterface* ImpactDecal = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Effect", meta = (ClampMin = "0.0")) float TrailOffsetDist = 100.f;

	// ---------------------------------------------------------------------
	// Sound
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound_Default = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound_Metal = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound_Glass = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound_Enemy = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* HitSound_Energy = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* DetonationSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* FlashSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Sound") USoundBase* SmokeStartSound = nullptr;

	// ---------------------------------------------------------------------
	// Direct-hit compatibility data (legacy projectile features)
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Damage") float DefaultDamage = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Damage") float HeadShotAdditionalDamage = 1.f;

	// ---------------------------------------------------------------------
	// Grenade
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade") bool bIsExplosive = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade") bool bVisualizeExplosionRadius = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade", meta = (ClampMin = "0.0")) float MaxExplosiveDamage = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade", meta = (ClampMin = "0.0")) float MinExplosiveDamage = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade", meta = (ClampMin = "0.0")) float MaxExplosionRadius = 450.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade", meta = (ClampMin = "0.01")) float ExplosionDamageFalloffExponent = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade") bool bExplosionRequiresLineOfSight = true;
	/** Share of the explosion damage the thrower takes. 0: none. Needs bCanAffectOwner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade", meta = (ClampMin = "0.0", ClampMax = "1.0")) float OwnerDamageScale = 1.f;
	/** The explosion damages destructible windows, so a broken one lets the air out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Grenade") bool bExplosionDamagesWindows = true;

	// ---------------------------------------------------------------------
	// Flashbang
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0")) float FlashRadius = 1800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0")) float FlashMinDuration = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0")) float FlashMaxDuration = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.01")) float FlashDistanceFalloffExponent = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang") bool bFlashRequiresLineOfSight = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang") bool bFlashFadeAudio = true;
	/** Share of the intensity left for someone looking away from the flash. 1: the direction does not matter. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0", ClampMax = "1.0")) float FlashBehindScale = 0.25f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang") FFlashAfterimageSettings FlashAfterimage;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang") EEnemyFlashReaction EnemyFlashReaction = EEnemyFlashReaction::StunAndBlind;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0", Units = "s")) float EnemyFlashMinDuration = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flashbang", meta = (ClampMin = "0.0", Units = "s")) float EnemyFlashMaxDuration = 5.f;

	// ---------------------------------------------------------------------
	// Smoke Grenade
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke", meta = (ClampMin = "0.0")) float SmokeDuration = 15.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke", meta = (ClampMin = "0.0")) float SmokeRadius = 500.f;
	/** Hides what is behind the smoke from Enemies. No collision is used, so interaction and other traces pass. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke") bool bSmokeBlocksEnemySight = true;
	/** Optical depth per meter of smoke. An Enemy loses sight at its GasSightOpticalDepthThreshold (1.6 by default). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke", meta = (ClampMin = "0.0")) float SmokeExtinctionPerMeter = 1.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke", meta = (ClampMin = "0.0", Units = "s")) float SmokeGrowTime = 1.5f;
	/** The smoke thins out for this long after SmokeDuration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Smoke", meta = (ClampMin = "0.0", Units = "s")) float SmokeFadeTime = 3.f;

	// ---------------------------------------------------------------------
	// Molotov. Set bDetonateOnImpact, and FuseTime only as a time limit for a bottle that hits nothing (0 breaks it in the hand).
	// OwnerDamageScale is also the share of the fire damage the thrower takes.
	// Oxygen, gas and the spread to objects are the same for every fire: Project Settings > Game > Fire.
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0", ClampMax = "600.0", Units = "cm")) float FireRadius = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0", Units = "s")) float FireDuration = 10.f;
	/** The flames reach the edge of the fire after this time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0", Units = "s")) float FireSpreadTime = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0")) float FireDamagePerSecond = 10.f;
	/** The body keeps burning after leaving the fire. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0", Units = "s")) float AfterburnDuration = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov", meta = (ClampMin = "0.0")) float AfterburnDamagePerSecond = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") USoundBase* BreakSound = nullptr;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Molotov") USoundBase* FireLoopSound = nullptr;

	// ---------------------------------------------------------------------
	// Flare. It ignores FuseTime and InitialLifeSpan: it returns to the pool when it is burnt out.
	// The flame is the TrailEffect at the mesh socket FlareTip, in the hand and on the floor.
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Flare") FFlareSettings Flare;

	// ---------------------------------------------------------------------
	// ChemLight. It ignores FuseTime. Where it stops, MarkerClass takes its place.
	// InitialLifeSpan: time limit for a stick that never stops.
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|ChemLight") FChemLightSettings ChemLight;

	// ---------------------------------------------------------------------
	// Legacy / optional features preserved from the existing projectile
	// ---------------------------------------------------------------------
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Impulse") bool bCanApplyImpulseToEnemy = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Impulse") float HitImpulseToEnemy = 100.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Ricochet") int32 MaxRicochetCount = 4;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|Ricochet") float MinIncidenceAngle = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|HitScan") bool bDebugHitScan = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Throwable|CustomMovement") float PM_Cam_To_d_Len = 500.f;
};
