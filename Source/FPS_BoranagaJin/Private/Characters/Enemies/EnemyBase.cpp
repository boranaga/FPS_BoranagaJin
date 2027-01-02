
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
#include "Characters/Enemies/Traversal/EnemyMovementComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/GameDamageType.h"

#include "SoundSystem/EnemyAudioComponent.h"
#include "SoundSystem/EnemyBreathingComponent.h"
#include "SoundSystem/FootstepComponent.h"

#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

//TODO: Custom Damage Component�� �����ؾ���
#include "Kismet/GameplayStatics.h"
#include "GameFramework/DamageType.h"

AEnemyBase::AEnemyBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UEnemyMovementComponent>(ACharacter::CharacterMovementComponentName))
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
	TraversalComponent = CreateDefaultSubobject<UEnemyTraversalComponent>(TEXT("TraversalComponent"));

	// On a wall the body lies along it and is longer than the capsule, which is then only a ball.
	SurfaceHitBody = CreateDefaultSubobject<UCapsuleComponent>(TEXT("SurfaceHitBody"));
	SurfaceHitBody->SetupAttachment(GetMesh());
	SurfaceHitBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SurfaceHitBody->SetCanEverAffectNavigation(false);

	CrouchedEyeHeight = 45.f;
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

	// Only the capsule stops the player. A long arm or the head would hold a player who climbs a ladder next to the Enemy.
	GetMesh()->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore); // Player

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

FVector AEnemyBase::GetPawnViewLocation() const
{
	const FVector Upright = Super::GetPawnViewLocation();
	const float Crawl = TraversalComponent ? TraversalComponent->GetCrawl() : 0.f;
	if (Crawl <= 0.f) { return Upright; }
	const FQuat& Frame = TraversalComponent->GetSurfaceFrame();
	return FMath::Lerp(Upright, GetActorLocation() + Frame.GetForwardVector() * 55.0 + Frame.GetUpVector() * 20.0, Crawl);
}

FRotator AEnemyBase::GetViewRotation() const
{
	const FRotator Upright = Super::GetViewRotation();
	const float Crawl = TraversalComponent ? TraversalComponent->GetCrawl() : 0.f;
	if (Crawl <= 0.f) { return Upright; }
	// On a wall it looks over its shoulder into the room, on a ceiling ahead and down.
	const FQuat& Frame = TraversalComponent->GetSurfaceFrame();
	const FVector Out = Frame.GetUpVector();
	const FVector Look = Frame.GetForwardVector() * FMath::Abs(Out.Z) + Out * (1.0 - FMath::Max(0.0, Out.Z));
	return FQuat::Slerp(Upright.Quaternion(), Look.ToOrientationQuat(), Crawl).Rotator();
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
	if (DamageInfo.bMeleeWeapon && StateMachineComponent)
	{
		ActualDamage = IsImmuneToMelee() ? 0.f : ActualDamage * StateMachineComponent->GetMeleeSettings().DamageScale;
	}
	const float AppliedDamage = ActualDamage > 0.f ? HealthComponent->ApplyDamage(ActualDamage) : 0.f;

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
		// Only bullets tell where they came from. Before the reaction to the damage, which may already be flight.
		const bool bBullet = DamageInfo.DamageType == EGameDamageType::Bullet || DamageInfo.DamageType == EGameDamageType::Melee;
		if (DamageInfo.bMeleeWeapon) { StateMachineComponent->NotifyMeleeHit(DamageInfo); }
		else if (bBullet && AppliedDamage > 0.f && !DamageInfo.HitDirection.IsNearlyZero())
		{
			StateMachineComponent->NotifyBodyPartHit(FindHitBone(DamageInfo.ImpactPoint, DamageInfo.HitDirection, DamageInfo.HitBoneName), DamageInfo.HitDirection);
		}
		StateMachineComponent->NotifyDamageReceived(AppliedDamage, DamageInstigator, DamageInfo.DamageType, DamageInfo.bMeleeWeapon);
	}

	//------------------------------------------------
	return AppliedDamage;
}

bool AEnemyBase::IsImmuneToMelee() const
{
	return StateMachineComponent && StateMachineComponent->IsImmuneToMelee();
}

bool AEnemyBase::CanAttackBeBlocked() const
{
	return !StateMachineComponent || StateMachineComponent->GetMeleeSettings().bAttackCanBeBlocked;
}

FName AEnemyBase::FindHitBone(const FVector& ImpactPoint, const FVector& Direction, FName GivenBone) const
{
	USkeletalMeshComponent* Body = GetMesh();
	const FVector Dir = Direction.GetSafeNormal();
	if (!Body || !Body->GetSkeletalMeshAsset() || Dir.IsNearlyZero()) { return GivenBone; }
	const FVector Start = ImpactPoint - Dir * 60.f;
	const FVector End = ImpactPoint + Dir * 300.f;

	const FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyHitBone), false);
	FHitResult Hit;
	bool bHit = Body->LineTraceComponent(Hit, Start, End, Params);
	const FName HeadBone(TEXT("head"));
	if (HeadHitRadius > 0.f && Body->GetBoneIndex(HeadBone) != INDEX_NONE)
	{
		const FVector Bone = Body->GetBoneLocation(HeadBone);
		const FVector Center = Bone + (Bone - Body->GetBoneLocation(Body->GetParentBone(HeadBone))).GetSafeNormal() * HeadHitOffset;
		const float Along = FVector::DotProduct(Center - Start, Dir);
		if (FVector::Dist(Center, Start + Dir * Along) <= HeadHitRadius && (!bHit || Along - HeadHitRadius < Hit.Distance)) { return HeadBone; }
	}
	if (bHit) { return Hit.BoneName; }
	if (GivenBone != NAME_None) { return GivenBone; }
	// Just past the bodies, which are thinner than the mesh.
	bHit = Body->SweepComponent(Hit, Start, End, FQuat::Identity, FCollisionShape::MakeSphere(12.f));
	return bHit ? Hit.BoneName : FName(TEXT("spine_02"));
}

EEnemyBodyPart AEnemyBase::GetBodyPart(FName Bone) const
{
	const USkeletalMeshComponent* Body = GetMesh();
	for (FName Name = Bone; Body && Name != NAME_None; Name = Body->GetParentBone(Name))
	{
		const FString Text = Name.ToString();
		if (Text == TEXT("head") || Text.StartsWith(TEXT("neck"))) { return EEnemyBodyPart::Head; }
		const bool bLeft = Text.EndsWith(TEXT("_l")) || Text.Contains(TEXT("_l_"));
		if (Text.StartsWith(TEXT("upperarm_")) || Text.StartsWith(TEXT("u_lowerarm_"))) { return bLeft ? EEnemyBodyPart::ArmLeft : EEnemyBodyPart::ArmRight; }
		if (Text.StartsWith(TEXT("thigh_"))) { return bLeft ? EEnemyBodyPart::LegLeft : EEnemyBodyPart::LegRight; }
	}
	return EEnemyBodyPart::Torso;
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
	const UEnemyMovementComponent* EnemyMovement = Cast<UEnemyMovementComponent>(GetCharacterMovement());
	bFallsAfterDeath = !bUseRagdollOnDeath && EnemyMovement && (EnemyMovement->IsTraversing() || EnemyMovement->IsFalling());
	TraversalComponent->Shutdown();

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

	if (bFallsAfterDeath)
	{
		FallAfterDeath();
	}
	else
	{
		GetCharacterMovement()->DisableMovement();
		DisableEnemyCollision();
	}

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

void AEnemyBase::FallAfterDeath()
{
	// Only the level stops the body: no bullets, no one stands on it.
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetCharacterMovement()->bRunPhysicsWithNoController = true;
	GetCharacterMovement()->SetMovementMode(MOVE_Falling);
}

void AEnemyBase::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!bFallsAfterDeath) { return; }
	bFallsAfterDeath = false;
	GetCharacterMovement()->DisableMovement();
	DisableEnemyCollision();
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
