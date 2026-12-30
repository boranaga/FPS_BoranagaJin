
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/AIControllers/EnemyBaseAIController.h"
#include "Characters/HealthComponent.h"
#include "Characters/BurnStatusComponent.h"
#include "Characters/StaminaComponent.h"
#include "Characters/BloodTrailComponent.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Cognition/EnemyMemoryComponent.h"
#include "Characters/Enemies/Decision/EnemyDecisionComponent.h"
#include "Characters/Enemies/Tactics/EnemyTacticalSubsystem.h"
#include "Characters/GameDamageType.h"

#include "SoundSystem/EnemyAudioComponent.h"
#include "SoundSystem/EnemyBreathingComponent.h"
#include "SoundSystem/FootstepComponent.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

//TODO: Custom Damage Component�� �����ؾ���
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"

AEnemyBase::AEnemyBase()
{
	PrimaryActorTick.bCanEverTick = true;

	AIControllerClass = AEnemyBaseAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	StaminaComponent = CreateDefaultSubobject<UStaminaComponent>(TEXT("StaminaComponent"));
	BloodTrailComponent = CreateDefaultSubobject<UBloodTrailComponent>(TEXT("BloodTrailComponent"));
	EnemyAudioComponent = CreateDefaultSubobject<UEnemyAudioComponent>(TEXT("AudioComponent"));
	FootstepComponent = CreateDefaultSubobject<UFootstepComponent>(TEXT("FootstepComponent"));
	FootstepComponent->SetFootstepProfile(TEXT("Enemy"));
	FootstepComponent->SetFallbackSoundID(ESoundID::Enemy_Footstep);
	BreathingComponent = CreateDefaultSubobject<UEnemyBreathingComponent>(TEXT("BreathingComponent"));
	StateMachineComponent = CreateDefaultSubobject<UEnemyStateMachineComponent>(TEXT("StateMachineComponent"));
	MemoryComponent = CreateDefaultSubobject<UEnemyMemoryComponent>(TEXT("MemoryComponent"));
	DecisionComponent = CreateDefaultSubobject<UEnemyDecisionComponent>(TEXT("DecisionComponent"));
	BurnStatusComponent = CreateDefaultSubobject<UBurnStatusComponent>(TEXT("BurnStatusComponent"));

	Tags.AddUnique(TEXT("Enemy"));
}

void AEnemyBase::BeginPlay()
{
	Super::BeginPlay();


	if (!IsValid(Cast<AAIController>(GetController())))
	{
		UE_LOG(LogEnemyAI, Warning, TEXT("Enemy %s has no AIController at BeginPlay"), *GetName());
	}

	if (IsValid(FootstepComponent))
	{
		FootstepComponent->SetFootstepMesh(GetMesh());
	}

	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddUObject(this, &AEnemyBase::OnDeath);
	}
	if (BurnStatusComponent && StateMachineComponent)
	{
		BurnStatusComponent->OnCaughtFire.AddUObject(StateMachineComponent, &UEnemyStateMachineComponent::NotifyCaughtFire);
	}
}

void AEnemyBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

#if ENABLE_DRAW_DEBUG

	if (StateMachineComponent)
	{
		StateMachineComponent->DrawDebug();
	}

#endif
}

float AEnemyBase::GetCurrentHealth() const
{
	return HealthComponent ? HealthComponent->GetCurrentHealth() : 0.f;
}

float AEnemyBase::GetMaxHealth() const
{
	return HealthComponent ? HealthComponent->GetMaxHealth() : 0.f;
}

float AEnemyBase::ReceiveDamage(const FDamageParams& DamageInfo)
{
	if (!HealthComponent || HealthComponent->IsDead()) { return 0.f; }
	float ActualDamage = DamageInfo.DamageAmount;
	if (DamageInfo.bIsCritical)
	{
		ActualDamage *= 2.f; //TODO: Set Critical Damage as Variable
	}
	const float AppliedDamage = HealthComponent->ApplyDamage(ActualDamage);

	//------------------------------------------------

	//// <Old>
	//if (!HealthComponent->IsDead())
	//{
	//	AActor* InstigatorActor = nullptr;

	//	if (DamageInfo.InstigatorController)
	//	{
	//		InstigatorActor = DamageInfo.InstigatorController->GetPawn();
	//	}

	//	if (!InstigatorActor)
	//	{
	//		InstigatorActor = DamageInfo.DamageCauser;
	//	}

	//	OnDamagedBy(InstigatorActor);
	//}

	// <New>

	AActor* DamageInstigator = nullptr;

	if (DamageInfo.InstigatorController)
	{
		DamageInstigator = DamageInfo.InstigatorController->GetPawn();
	}

	if (!DamageInstigator)
	{
		DamageInstigator = DamageInfo.DamageCauser;
	}

	//if (BloodTrailComponent)
	//{
	//	BloodTrailComponent->NotifyDamageReceived(AppliedDamage);
	//}

	if (!HealthComponent->IsDead() && StateMachineComponent)
	{
		StateMachineComponent->NotifyDamageReceived(AppliedDamage, DamageInstigator, DamageInfo.DamageType);
	}

	//------------------------------------------------
	return AppliedDamage;
}

bool AEnemyBase::IsDead() const
{
	return HealthComponent ? HealthComponent->IsDead() : true;
}

void AEnemyBase::OnDeath()
{
	// Single death path (B2): HealthComponent::OnDeath -> OnDeath -> Die.
	Die();

	// ���⼭ ���� Die ó�� ����
	// StopMovement, DisableCollision, DeathMontage, Ragdoll, SetLifeSpan ��
}

//void AEnemyBase::TakeEnemyDamage(float DamageAmount)
//{
//	if (IsDead()) return;
//
//	//CurrentHealth -= DamageAmount;
//
//	if (CurrentHealth <= 0.f)
//	{
//		CurrentHealth = 0.f;
//		Die();
//	}
//}

void AEnemyBase::AttackTarget(AActor* Target)
{
	if (!Target) return;
	//UE_LOG(LogTemp, Warning, TEXT("Enemy Attack Target: %s"), *Target->GetName());

	// ���߿� ���⼭:
	// 1. Attack Montage ���
	// 2. AnimNotify���� ���� ������ ����
	// 3. ���� Trace / Melee Hit ó��

	if (AttackMontage)
	{
		PlayAnimMontage(AttackMontage);
	}

	// ������ �׽�Ʈ������ ��� ������
	// ���߿��� AnimNotify���� ApplyAttackDamage(Target)�� ȣ���ϴ� ������ ����
	ApplyAttackDamage(Target);
}

void AEnemyBase::ApplyAttackDamage(AActor* Target)
{
	if (!Target) return;

	FDamageParams Damage;
	Damage.DamageAmount = AttackDamage;
	Damage.DamageType = EGameDamageType::Melee;
	Damage.bCanForceDamage = false;
	//Damage.HitBoneName = BoneName;
	//Damage.ImpulseDirection = ImpulseDirection;
	//Damage.SurfaceType = SurfaceType;
	//Damage.ImpactPoint = ImpactPoint;
	Damage.DamageCauser = this;

	if (Target->GetClass()->ImplementsInterface(UDamageableInterface::StaticClass()))
	{
		Cast<IDamageableInterface>(Target)->ReceiveDamage(Damage);
	}
}

void AEnemyBase::Die()
{
	if (bDeathHandled) { return; }
	bDeathHandled = true;

	UEnemyStateMachineComponent* StateMachine = GetStateMachineComponent();
	if (StateMachine)
	{
		StateMachine->RequestStateTransition(EEnemyStateType::Dead,
			EEnemyTransitionReason::Death, EEnemyTransitionPriority::Death);
	}

	// Shutdown order: state machine (above) -> decision -> memory (2.5.7).
	if (DecisionComponent)
	{
		DecisionComponent->ShutdownAI();
	}
	if (MemoryComponent)
	{
		MemoryComponent->ShutdownAI();
	}
	if (UEnemyTacticalSubsystem* Tactics = GetWorld() ? GetWorld()->GetSubsystem<UEnemyTacticalSubsystem>() : nullptr)
	{
		Tactics->ReleaseAll(this);
	}

	AEnemyBaseAIController* EnemyAIController = Cast<AEnemyBaseAIController>(GetController());
	if (EnemyAIController)
	{
		EnemyAIController->StopAIMovement();
		EnemyAIController->DisablePerception();
	}

	GetCharacterMovement()->DisableMovement();

	DisableEnemyCollision();

	if (bUseRagdollOnDeath)
	{
		StartRagdoll();
	}
	else if (DeathMontage)
	{
		PlayAnimMontage(DeathMontage);
	}

	//-------------------------------------

	// <Object Pooling ��� ���� ���>
	SetLifeSpan(DestroyDelayAfterDeath);

	//// <Obejct Pooling ����� ���>
	//GetWorld()->GetTimerManager().SetTimer(
	//	DeathTimerHandle,
	//	this,
	//	&AEnemyCharacter::ReturnToPool,
	//	DestroyDelayAfterDeath,
	//	false
	//);

}

void AEnemyBase::DisableEnemyCollision()
{
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Mesh�� ��� �ִϸ��̼��� ������� �ϹǷ� �⺻������ Query�� �����ϰų� NoCollision ó�� ����
	if (!bUseRagdollOnDeath)
	{
		GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}

void AEnemyBase::StartRagdoll()
{
	GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
	GetMesh()->SetSimulatePhysics(true);
	GetMesh()->WakeAllRigidBodies();

	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
}
