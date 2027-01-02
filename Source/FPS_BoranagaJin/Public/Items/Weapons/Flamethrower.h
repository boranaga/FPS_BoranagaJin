#pragma once

#include "CoreMinimal.h"
#include "Items/Weapons/Weapon.h"
#include "Flamethrower.generated.h"

class ADestructibleObject;
class AFireZone;
class UAudioComponent;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class USoundBase;

/** Fuel, reload time, fire rate and recoil are in DT_Weapon like for every other gun. One "shot" is one step of the stream. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FFlamethrowerSettings
{
	GENERATED_BODY()

	/** Length of the stream. A wall, a closed door or a window ends it earlier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stream", meta = (ClampMin = "100.0", Units = "cm"))
	float Range = 800.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stream", meta = (ClampMin = "0.0", ClampMax = "45.0", Units = "deg"))
	float HalfAngle = 5.f;
	/** Radius of the stream at the nozzle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stream", meta = (ClampMin = "0.0", Units = "cm"))
	float NozzleRadius = 12.f;

	/** Enemies in the stream. The floor fire and the stream do not add up, the stronger one counts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0"))
	float DamagePerSecond = 20.f;
	/** The body burns on for this long after it left the fire. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0", Units = "s"))
	float AfterburnDuration = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0"))
	float AfterburnDamagePerSecond = 5.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0"))
	float ObjectDamagePerSecond = 5.f;
	/** An object catches fire after this long in the stream. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage", meta = (ClampMin = "0.0", Units = "s"))
	float ObjectIgniteDelay = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire")
	bool bLeavesFloorFire = true;
	/** Counts from the moment the stream leaves the spot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "0.1", Units = "s", EditCondition = "bLeavesFloorFire"))
	float FloorFireDuration = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "0.0", EditCondition = "bLeavesFloorFire"))
	float FloorFireDamagePerSecond = 10.f;
	/** How much of the floor fire's damage the player takes. 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "0.0", ClampMax = "1.0", EditCondition = "bLeavesFloorFire"))
	float OwnerDamageScale = 1.f;
	/** The stream has to stay on a spot for this long before the floor burns. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "0.0", Units = "s", EditCondition = "bLeavesFloorFire"))
	float FloorFireInterval = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "50.0", Units = "cm", EditCondition = "bLeavesFloorFire"))
	float FloorFireSpacing = 140.f;
	/** Each fire costs a light and an update of the NavMesh. The oldest one goes out for a new one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Floor Fire", meta = (ClampMin = "1", EditCondition = "bLeavesFloorFire"))
	int32 MaxFloorFires = 8;

	/** Enemies hear the stream this often. Loudness and range are the weapon's FiringSoundLoudness and FiringSoundRange. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "0.05", Units = "s"))
	float NoiseInterval = 0.5f;
	/** Attached to the muzzle, +X forward. Gets User.JetLength, User.JetHalfAngle and User.HoleRadius. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<UNiagaraSystem> StreamEffect;
	/** Flames that roll up where the stream ends and turn to smoke. Placed and fed like StreamEffect. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<UNiagaraSystem> RollEffect;
	/** How fast the front of the stream leaves the nozzle. Only the look: what is in range burns at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "100.0", Units = "cm/s"))
	float FrontSpeed = 2400.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "0.0"))
	float LightIntensity = 2500.f;
	/** The light dies down for this long after the stream ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects", meta = (ClampMin = "0.0", Units = "s"))
	float LightFadeTime = 0.35f;

	/** Small flame that waits at the nozzle while the weapon is held and not firing. +Z up, User.JetLength = its strength around 1. Empty = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pilot Flame")
	TObjectPtr<UNiagaraSystem> PilotEffect;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pilot Flame", meta = (ClampMin = "0.0"))
	float PilotLightIntensity = 12.f;
	/** How far the pilot flame leans back when the nozzle moves. 1 = 45 degrees at 100 cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pilot Flame", meta = (ClampMin = "0.0"))
	float PilotLean = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<USoundBase> IgniteSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<USoundBase> StreamLoopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<USoundBase> StopSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Effects")
	TObjectPtr<USoundBase> FloorFireLoopSound;
};

/**
 * Sprays burning fuel while the fire button is held. Ammo, reload, aiming and input are those of AWeapon in full auto;
 * instead of a projectile each shot burns what is in the stream. What the fire does then is up to the shared fire code:
 * UBurnStatusComponent, ADestructibleObject, AFireZone and UFireSubsystem (Docs/Flamethrower_Design.md).
 */
UCLASS()
class FPS_BORANAGAJIN_API AFlamethrower : public AWeapon
{
	GENERATED_BODY()

public:
	AFlamethrower();

	virtual void Tick(float DeltaTime) override;
	virtual void LoadWeaponData_Upgrade() override;
	virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
	virtual void OnDeactivateToPool() override;
	virtual void FireSingleProjectile(FWeaponFireParams* FireData = nullptr, int32 NumPenetrable = 0, float AdditionalDamage = 0.f, float AdditionalRecoilAmountPitch = 0.f, float AdditionalRecoilAmountYaw = 0.f, float AdditionalProjectileRadius = 0.f, bool bIsHoming = false, AActor* HomingTarget = nullptr) override;

	bool IsStreamBurning() const { return bStreamOn; }
	bool IsPilotBurning() const { return bPilotOn; }
	/** Floor fires of this weapon that still burn. */
	int32 GetFloorFireCount() const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Flamethrower", meta = (ShowOnlyInnerProperties))
	FFlamethrowerSettings Flame;

protected:
	/** One more tick after the weapon is put away, to put the pilot flame and the light out. */
	virtual bool ShouldTickWhileStored() const override { return bPilotOn || StreamGlow > 0.f || Super::ShouldTickWhileStored(); }
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FStream
	{
		FVector Origin = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		float Length = 0.f;
		bool bHitStructure = false;
		FVector HitNormal = FVector::UpVector;

		FVector At(float Distance) const { return Origin + Direction * Distance; }
	};

	bool FindStream(FStream& OutStream) const;
	float GetStreamRadius(float Distance) const;
	bool StreamTouches(const FStream& Stream, const FVector& Point, float Radius) const;
	bool StreamTouches(const FStream& Stream, const FBox& Box) const;
	void BurnTargets(const FStream& Stream, float Seconds);
	void BurnFloor(const FStream& Stream, float Seconds);
	void StartStream();
	void StopStream();
	void UpdateStreamEffects(float DeltaTime);
	void UpdatePilot(float DeltaTime);
	void StopPilot();
	void UpdateLight(float DeltaTime);
	bool IsHeld() const;

	UPROPERTY(VisibleAnywhere, Category = "Weapon|Flamethrower")
	TObjectPtr<UPointLightComponent> StreamLight;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> StreamFX;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> RollFX;
	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> PilotFX;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> StreamAudio;

	/** Oldest first. */
	TArray<TWeakObjectPtr<AFireZone>> FloorFires;
	/** Seconds each object has been in the stream without a break. */
	TMap<TWeakObjectPtr<ADestructibleObject>, float> ContactSeconds;
	bool bStreamOn = false;
	float StreamAge = 0.f;
	bool bPilotOn = false;
	/** 1 while the stream burns, then down to 0 while its light dies. */
	float StreamGlow = 0.f;
	FVector StreamLightAt = FVector::ZeroVector;
	float StreamLightRoom = 1.f;
	float FlickerTime = 0.f;
	FVector LastNozzle = FVector::ZeroVector;
	FVector NozzleVelocity = FVector::ZeroVector;
	double LastStepAt = -1.0;
	double LastNoiseAt = -1.0;
	FVector FloorSpot = FVector::ZeroVector;
	float FloorSpotSeconds = 0.f;
};
