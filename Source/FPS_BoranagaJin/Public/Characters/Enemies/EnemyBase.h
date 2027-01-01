#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Interface/DamageInterface.h"
#include "Characters/CharacterComponentSettingsSource.h"
#include "Characters/Enemies/EnemyHitReactionTypes.h"
#include "EnemyBase.generated.h"

class ACharacterPlayer;
class UHealthComponent;
class UStaminaComponent;
class UBloodTrailComponent;
class UEnemyAudioComponent;
class UFootstepComponent;
class UEnemyBreathingComponent;
class UEnemyStateMachineComponent;
class UEnemyMemoryComponent;
class UEnemyDecisionComponent;
class UBurnStatusComponent;
class UCapsuleComponent;
class UEnemyTraversalComponent;

UCLASS()
class FPS_BORANAGAJIN_API AEnemyBase : public ACharacter, public IDamageableInterface, public ICharacterComponentSettingsSource
{
	GENERATED_BODY()
public:
	AEnemyBase(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	// Shared table used by all owned Health/Stamina/BloodTrail components.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy - Component Settings",
		meta = (RowType = "/Script/FPS_BORANAGAJIN.CharacterComponentSettingsRow"))
	FDataTableRowHandle CharacterComponentSettingsRow;

	virtual FDataTableRowHandle GetCharacterComponentSettingsRow() const override
	{
		return CharacterComponentSettingsRow;
	}
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Landed(const FHitResult& Hit) override;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UHealthComponent> HealthComponent;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UStaminaComponent> StaminaComponent;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UBloodTrailComponent> BloodTrailComponent;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UEnemyAudioComponent> EnemyAudioComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UFootstepComponent> FootstepComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|Audio", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UEnemyBreathingComponent> BreathingComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
	UEnemyStateMachineComponent* StateMachineComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
	TObjectPtr<UEnemyMemoryComponent> MemoryComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Enemy|AI")
	TObjectPtr<UEnemyDecisionComponent> DecisionComponent;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UBurnStatusComponent> BurnStatusComponent;
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UEnemyTraversalComponent> TraversalComponent;

	/** Takes the bullets while the Enemy crawls on a wall. */
	UPROPERTY(VisibleAnywhere, Category = "Enemy|Components")
	TObjectPtr<UCapsuleComponent> SurfaceHitBody;

public:
	UHealthComponent* GetHealthComponent() const { return HealthComponent; }
	UStaminaComponent* GetStaminaComponent() const { return StaminaComponent; }
	UEnemyAudioComponent* GetAudioComponent() const { return EnemyAudioComponent; }
	UFootstepComponent* GetFootstepComponent() const { return FootstepComponent; }
	UEnemyBreathingComponent* GetBreathingComponent() const { return BreathingComponent; }
	UEnemyStateMachineComponent* GetStateMachineComponent() const { return StateMachineComponent; };
	UEnemyMemoryComponent* GetMemoryComponent() const { return MemoryComponent; }
	UEnemyDecisionComponent* GetDecisionComponent() const { return DecisionComponent; }
	UBurnStatusComponent* GetBurnStatusComponent() const { return BurnStatusComponent; }
	/** Leads the body over ladders. */
	UEnemyTraversalComponent* GetTraversalComponent() const { return TraversalComponent; }
	UCapsuleComponent* GetSurfaceHitBody() const { return SurfaceHitBody; }
	/** On a wall the eyes are where the head is. */
	virtual FVector GetPawnViewLocation() const override;
	virtual FRotator GetViewRotation() const override;
	float GetCurrentHealth() const;
	float GetMaxHealth() const;
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat")
	float AttackRange = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat")
	float AttackDamage = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat")
	float AttackCooldown = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat")
	float AttackRotationSpeed = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Combat")
	UAnimMontage* AttackMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Detection")
	float LoseTargetDistance = 1500.f;

	//void TakeEnemyDamage(float DamageAmount);

	void AttackTarget(AActor* Target);
	void ApplyAttackDamage(AActor* Target);

	/** The bone a bullet hits that touched the body at ImpactPoint. The capsule stops bullets in front of the mesh, so it follows
	 *  the line into the body. GivenBone: bone of the hit result, None for the capsule. */
	FName FindHitBone(const FVector& ImpactPoint, const FVector& Direction, FName GivenBone = NAME_None) const;
	EEnemyBodyPart GetBodyPart(FName Bone) const;

	/** Melee weapons bounce off. */
	bool IsImmuneToMelee() const;
	bool CanAttackBeBlocked() const;

protected:
	/** The physics asset has no body for the head: a ball around the head bone stands in for it. In front of the bone along the neck. */
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float HeadHitRadius = 20.f;
	UPROPERTY(EditAnywhere, Category = "Enemy|Combat", meta = (Units = "cm"))
	float HeadHitOffset = 10.f;
public:

#pragma region DamageInterface
	virtual float ReceiveDamage(const FDamageParams& DamageInfo) override;
	virtual bool IsDead() const override;
#pragma endregion
protected:
	void OnDeath();
	bool bDeathHandled = false;

#pragma region Death
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Death")
	UAnimMontage* DeathMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Death")
	bool bUseRagdollOnDeath = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Enemy|Death")
	float DestroyDelayAfterDeath = 5.f;

	UFUNCTION()
	void Die();

	void DisableEnemyCollision();
	/** Died on a ladder or in the air: the body falls first. */
	void FallAfterDeath();
	bool bFallsAfterDeath = false;
	void StartRagdoll();
#pragma endregion
};