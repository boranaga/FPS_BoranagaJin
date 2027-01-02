#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "Templates/SubclassOf.h"
#include "MeleeWeaponData.generated.h"

class UCameraShakeBase;
class UNiagaraSystem;
class USoundBase;
class UStaticMesh;

/** Row of DT_MeleeWeapon (Docs/MeleeWeapon_Design.md). The defaults are the crowbar. */
USTRUCT(BlueprintType)
struct FPS_BORANAGAJIN_API FMeleeWeaponData : public FTableRowBase
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mesh")
	TObjectPtr<UStaticMesh> Mesh;

	/** Middle of the grip, mesh space. This point lies in the palm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mesh")
	FVector GripPoint = FVector::ZeroVector;

	/** Where the grip point is, hand_r space. The left hand uses the mirrored place. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mesh")
	FVector GripLocation = FVector(-9.5f, 4.5f, 0.5f);

	/** Rotation of the mesh in hand_r space: +X of the mesh leaves the fist on the side of the thumb, tilted by 35 degrees to the fingers. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Mesh")
	FRotator GripRotation = FRotationMatrix::MakeFromXZ(FVector(-0.5736, 0.0, 0.8192), FVector::YAxisVector).Rotator();

	/** A swing: windup, then the time in which it hits, then the recovery. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.01", Units = "s"))
	float WindUpTime = 0.16f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.01", Units = "s"))
	float HitTime = 0.1f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.01", Units = "s"))
	float RecoveryTime = 0.34f;

	/** From the camera. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "30.0", Units = "cm"))
	float Reach = 170.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float EnemyDamage = 12.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float ObjectDamage = 35.f;
	/** Adds up on the Enemy until FEnemyMeleeSettings::StaggerThreshold. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float StaggerPower = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0", Units = "cm/s"))
	float PushSpeed = 250.f;
	/** Paid when the swing starts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Attack", meta = (ClampMin = "0.0"))
	float StaminaCost = 90.f;

	/** Part of the damage that a block takes away. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0.0", ClampMax = "0.95"))
	float BlockDamageReduction = 0.7f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0.0"))
	float BlockStaminaCost = 120.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Block", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float GuardMoveSpeed = 0.6f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> EquipSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> SwingSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> FleshHitSound;
	/** Walls and objects. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> HardHitSound;
	/** An Enemy that melee weapons do nothing to. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> ImmuneHitSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> BlockSound;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sound")
	TObjectPtr<USoundBase> GuardBreakSound;

	/** Where the weapon bounces off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	TObjectPtr<UNiagaraSystem> SparkEffect;
	/** When the weapon hits something. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect")
	TSubclassOf<UCameraShakeBase> HitCameraShake;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0.0"))
	float HitCameraShakeScale = 1.f;
	/** The pose stops for this long when an Enemy is hit. The game goes on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Effect", meta = (ClampMin = "0.0", ClampMax = "0.5", Units = "s"))
	float HitPause = 0.05f;
};
