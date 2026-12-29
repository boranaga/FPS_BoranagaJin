#include "Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h"
#include "Objects/FireVisualLibrary.h"
#include "Objects/Fire/BlastLibrary.h"
#include "Objects/Fire/FireZone.h"
#include "Characters/BurnStatusComponent.h"
#include "Items/Weapons/ThrowableWeapon/ChemLightMarker.h"
#include "Items/Weapons/ThrowableWeapon/FlareBurnComponent.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Characters/DamageParams.h"
#include "Interface/DamageInterface.h"
#include "ObjectPoolSubsystem.h"
#include "SoundSystem/SurfaceTypeName.h"

#include "Components/SphereComponent.h"
#include "Components/DecalComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Perception/AISense_Hearing.h"
#include "Characters/Enemies/EnemyCombatNoiseLibrary.h"
#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Components/PointLightComponent.h"
#include "Engine/PointLight.h"
#include "Settings/FPSGameUserSettings.h"
#include "Objects/Gas/GasSystemSubsystem.h"

AThrowableWeaponProjectile::AThrowableWeaponProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	CollisionComp = CreateDefaultSubobject<USphereComponent>(TEXT("SphereComp"));
	CollisionComp->SetCollisionProfileName(TEXT("PlayerProjectile"));
	CollisionComp->SetCollisionObjectType(ECC_GameTraceChannel3);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel5, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComp->bReturnMaterialOnMove = true;
	CollisionComp->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
	CollisionComp->CanCharacterStepUpOn = ECB_No;
	RootComponent = CollisionComp;

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileComp"));
	ProjectileMovement->UpdatedComponent = CollisionComp;
	ProjectileMovement->InitialSpeed = 1000.f;
	ProjectileMovement->MaxSpeed = 0.f;
	ProjectileMovement->bInitialVelocityInLocalSpace = false;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = true;
	ProjectileMovement->Bounciness = 0.35f;
	ProjectileMovement->Friction = 0.6f;
	ProjectileMovement->BounceVelocityStopSimulatingThreshold = 10.f;
	ProjectileMovement->ProjectileGravityScale = 1.f;
	ProjectileMovement->bForceSubStepping = true;
	ProjectileMovement->bAutoActivate = false;
	ProjectileMovement->BounceAdditionalIterations = 4;
	ProjectileMovement->bBounceAngleAffectsFriction = false;
	ProjectileMovement->OnProjectileBounce.AddDynamic(this, &AThrowableWeaponProjectile::HandleProjectileBounce);
	ProjectileMovement->OnProjectileStop.AddDynamic(this, &AThrowableWeaponProjectile::HandleProjectileStop);

	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ProjectileMesh"));
	ProjectileMesh->SetupAttachment(RootComponent);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	ProjectileMesh->SetCollisionObjectType(ECC_GameTraceChannel3);
	ProjectileMesh->SetCastShadow(false);

	InitialLifeSpan = 0.f;
	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

void AThrowableWeaponProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsActiveInPool)
	{
		return;
	}

	UpdateTrailEffect();
	UpdateStickSupport(DeltaTime);

	if (bIsHitScan && bActivatedMeshMovementForHitScan)
	{
		UpdateHitScanProjectileMovement(DeltaTime);
	}

	if (bUseCustomProjectieMovement)
	{
		UpdateProjectileMovement(DeltaTime);
	}

	// A throwable is allowed to come to rest while its fuse is still running.
	// The old stuck check would incorrectly return a resting grenade to the pool.
	if (!bUseThrowableBehavior)
	{
		CheckAndDeactivateIfStuck();
	}
}

void AThrowableWeaponProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);

	if (TrailEffectComponent)
	{
		if (bShouldUpdateTrailEffect)
		{
			TrailEffectComponent->Deactivate();
			TrailEffectComponent->DestroyComponent();
		}
	}
}

void AThrowableWeaponProjectile::BeginDestroy()
{
	Super::BeginDestroy();
}

void AThrowableWeaponProjectile::FellOutOfWorld(const UDamageType& dmgType)
{
	SetActorLocation(FVector::ZeroVector);
	SetActorRotation(FRotator::ZeroRotator);

	DeactivateProjectile();
}

void AThrowableWeaponProjectile::OutsideWorldBounds()
{
	SetActorLocation(FVector::ZeroVector);
	SetActorRotation(FRotator::ZeroRotator);

	DeactivateProjectile();
}

void AThrowableWeaponProjectile::InitProjectile(AActor* OwnerOfProjectile, AThrowableWeapon* OwnerWeapon, float additonalDamage, int32 NumPenetrable, bool HitScan)
{
	// Data must be loaded before trail spawning, movement setup, fuse setup, and bounce setup.
	LoadProjectileData();

	bIsActivated = true;
	bPayloadActivated = false;
	DetonationHit = FHitResult();
	LastReportedImpactNoiseTime = -BIG_NUMBER;
	LastBounceSoundTime = -BIG_NUMBER;
	LastReportedImpactNoiseLocation = FVector::ZeroVector;
	bUseThrowableBehavior = !HitScan;
	bUseCustomProjectieMovement = false; // Never mix custom Tick movement with built-in movement on a thrown object.

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);

	ProjectileOwner = IsValid(OwnerOfProjectile) ? OwnerOfProjectile : nullptr;
	ThrowableWeapon = IsValid(OwnerWeapon) ? OwnerWeapon : nullptr;
	AdditionalDamage = additonalDamage;

	ConfigureFlightCollision();

	if (ProjectileMesh)
	{
		ProjectileMesh->SetVisibility(true);
	}

	if (ProjectileMovement && CollisionComp)
	{
		ProjectileMovement->Deactivate();
		ProjectileMovement->StopMovementImmediately();
		ProjectileMovement->SetUpdatedComponent(CollisionComp);
		ProjectileMovement->bSimulationEnabled = true;
		ProjectileMovement->Velocity = FVector::ZeroVector;
	}

	// The flame of a flare belongs to its UFlareBurnComponent.
	if (TrailEffect && ProjectileType != EThrowableProjectileType::Flare)
	{
		SpawnTrailEffect();
	}

	if (HitScan)
	{
		bIsHitScan = true;
		NumPenetrableObjects = NumPenetrable;
		InitHitScan();
	}
	else
	{
		bIsHitScan = false;

		if (!CollisionComp->OnComponentHit.IsAlreadyBound(this, &AThrowableWeaponProjectile::OnHit))
		{
			CollisionComp->OnComponentHit.AddDynamic(this, &AThrowableWeaponProjectile::OnHit);
		}

		// Preserve the legacy penetration path when explicitly requested.
		if (NumPenetrable > 0)
		{
			NumPenetrableObjects = NumPenetrable;
			InitPhysicsProjectile();
		}
	}

	CurrentRicochetCount = 0;
	NumPenetratedObjects = 0;
	StuckCount = 0;
	DistanceMoved = 0.f;
}

void AThrowableWeaponProjectile::InitPhysicsProjectile()
{
	if (!CollisionComp->OnComponentHit.IsAlreadyBound(this, &AThrowableWeaponProjectile::OnHit))
	{
		CollisionComp->OnComponentHit.AddDynamic(this, &AThrowableWeaponProjectile::OnHit);
	}
	if (!CollisionComp->OnComponentBeginOverlap.IsAlreadyBound(this, &AThrowableWeaponProjectile::OnComponentBeginOverlap))
	{
		CollisionComp->OnComponentBeginOverlap.AddDynamic(this, &AThrowableWeaponProjectile::OnComponentBeginOverlap);
	}
	CollisionComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel6, ECR_Overlap);
}

void AThrowableWeaponProjectile::InitHitScan()
{
	CollisionComp->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel6, ECR_Overlap);
}

void AThrowableWeaponProjectile::LoadProjectileData()
{
	ProjectileData = nullptr;

	if (bUseDataTable)
	{
		ProjectileData = ProjectileDataTableHandle.GetRow<FThrowableWeaponProjectileData>(TEXT("AThrowableWeaponProjectile::LoadProjectileData"));
	}
	else
	{
		ProjectileData = &BlueprintProjectileData;
	}

	if (!ProjectileData)
	{
		UE_LOG(LogTemp, Warning, TEXT("Throwable projectile data is invalid: %s"), *GetName());
		return;
	}

	ApplyProjectileData();
}

const FThrowableWeaponProjectileData* AThrowableWeaponProjectile::FindProjectileData() const
{
	return bUseDataTable ? ProjectileDataTableHandle.GetRow<FThrowableWeaponProjectileData>(TEXT("AThrowableWeaponProjectile::FindProjectileData")) : &BlueprintProjectileData;
}

bool AThrowableWeaponProjectile::GetTrajectoryPhysics(FThrowableProjectileTrajectoryPhysics& OutPhysics) const
{
	const FThrowableWeaponProjectileData* Data = FindProjectileData();

	if (!IsValid(CollisionComp) || !IsValid(ProjectileMovement))
	{
		return false;
	}

	// ApplyProjectileData() sets these exact properties on the live projectile.
	OutPhysics.Radius = Data ? Data->InitialRadius : CollisionComp->GetUnscaledSphereRadius();
	OutPhysics.GravityScale = Data ? Data->ProjectileGravityScale : ProjectileMovement->ProjectileGravityScale;
	OutPhysics.MaxSpeed = Data ? Data->MaxSpeed : ProjectileMovement->MaxSpeed;
	if (Data)
	{
		// Payload activation / pool return terminates flight before subsequent collisions.
		const float Fuse = Data->FuseTime;
		const float Lifetime = Data->InitialLifeSpan;
		OutPhysics.MaxFlightTime = Fuse > 0.f ? Fuse : 0.f;
		if (Lifetime > 0.f)
		{
			OutPhysics.MaxFlightTime = OutPhysics.MaxFlightTime > 0.f
				? FMath::Min(OutPhysics.MaxFlightTime, Lifetime) : Lifetime;
		}
	}
	OutPhysics.ObjectChannel = ECC_GameTraceChannel3;

	// Match the overrides in ConfigureFlightCollision() exactly.
	OutPhysics.CollisionResponses = CollisionComp->GetCollisionResponseToChannels();
	OutPhysics.CollisionResponses.SetResponse(ECC_GameTraceChannel1, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_GameTraceChannel2, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_GameTraceChannel3, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_GameTraceChannel4, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_GameTraceChannel5, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_Camera, ECR_Ignore);
	OutPhysics.CollisionResponses.SetResponse(ECC_WorldStatic, ECR_Block);

	OutPhysics.Radius = FMath::Max(0.1f, OutPhysics.Radius);
	return true;
}

void AThrowableWeaponProjectile::SetWeapon(AThrowableWeapon* NewWeapon)
{
	ThrowableWeapon = NewWeapon;
}

void AThrowableWeaponProjectile::LaunchProjectile(FVector StartPos, FRotator Direction)
{
	SetActorLocationAndRotation(StartPos, Direction);
	ProjectileMovement->Activate();
}

bool AThrowableWeaponProjectile::LaunchProjectile(const FVector& StartPosition, const FVector& Direction, float LaunchSpeed)
{
	if (!bIsActivated || !IsValid(ProjectileMovement) || !IsValid(CollisionComp) ||
		StartPosition.ContainsNaN() || Direction.ContainsNaN() || !FMath::IsFinite(LaunchSpeed) || LaunchSpeed <= 0.f)
	{
		return false;
	}

	const FVector NormalizedDirection = Direction.GetSafeNormal();
	if (NormalizedDirection.IsNearlyZero())
	{
		return false;
	}

	SetActorLocationAndRotation(StartPosition, NormalizedDirection.Rotation());

	ProjectileMovement->Deactivate();
	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->SetUpdatedComponent(CollisionComp);
	ProjectileMovement->bSimulationEnabled = true;
	bUseCustomProjectieMovement = false;
	ProjectileMovement->bShouldBounce = bUseThrowableBehavior || bCanSimpleBounce;
	// Limit the initial velocity exactly as the predictor does when MaxSpeed is configured.
	const FVector RawLaunchVelocity = NormalizedDirection * LaunchSpeed;
	ProjectileMovement->Velocity = ProjectileMovement->LimitVelocity(RawLaunchVelocity);
	if (ProjectileMovement->Velocity.IsNearlyZero() || ProjectileMovement->Velocity.ContainsNaN()) return false;
	ProjectileMovement->Activate(true);
	if (!ProjectileMovement->IsActive()) return false;

	UE_LOG(LogTemp, Verbose, TEXT("[ThrowableBounce] Launch: Bounce=%d Active=%d Sim=%d Updated=%s Velocity=%s"),
		ProjectileMovement->bShouldBounce,
		ProjectileMovement->IsActive(),
		ProjectileMovement->bSimulationEnabled,
		*GetNameSafe(ProjectileMovement->UpdatedComponent),
		*ProjectileMovement->Velocity.ToString());

	StartFuse();
	StickSupportTime = 0.f;
	if (bIsActivated && !bPayloadActivated && ProjectileType != EThrowableProjectileType::Flare) StartLifeTimer(LifeSpan);
	if (ProjectileType == EThrowableProjectileType::ChemLight) { StartChemGlow(); }

	UE_LOG(LogTemp, Verbose, TEXT("Throwable launched. Type=%s Speed=%.1f GravityScale=%.2f"),
		*UEnum::GetValueAsString(ProjectileType),
		LaunchSpeed,
		ProjectileMovement->ProjectileGravityScale);
	return true;
}

void AThrowableWeaponProjectile::HandleProjectileBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	if (!bUseThrowableBehavior || !bIsActivated || bPayloadActivated) return;

	if (ImpactResult.bBlockingHit && ImpactResult.GetActor() != ProjectileOwner)
	{
		// ImpactVelocity is the velocity BEFORE the bounce (better than current velocity).
		ReportImpactNoiseToAI(ImpactResult.ImpactPoint, ImpactVelocity.GetSafeNormal());
	}

	UE_LOG(LogTemp, Verbose, TEXT("[ThrowableBounce] Bounce: Surface=%s Normal=%s Incoming=%s Outgoing=%s"),
		*GetNameSafe(ImpactResult.GetActor()),
		*ImpactResult.ImpactNormal.ToString(),
		*ImpactVelocity.ToString(),
		ProjectileMovement ? *ProjectileMovement->Velocity.ToString() : TEXT("None"));
}

void AThrowableWeaponProjectile::HandleProjectileStop(const FHitResult& ImpactResult)
{
	if (!bUseThrowableBehavior || !bIsActivated || bPayloadActivated) return;

	if (ImpactResult.bBlockingHit && ImpactResult.GetActor() != ProjectileOwner)
	{
		// No dependable pre-impact velocity here; avoid inventing a shot direction.
		ReportImpactNoiseToAI(ImpactResult.ImpactPoint, FVector::ZeroVector);
	}
	if (IsStick()) { RestStick(ImpactResult); }

	UE_LOG(LogTemp, Verbose, TEXT("[ThrowableBounce] Movement stopped: Surface=%s Bounce=%d Sim=%d Velocity=%s"),
		*GetNameSafe(ImpactResult.GetActor()),
		ProjectileMovement ? ProjectileMovement->bShouldBounce : false,
		ProjectileMovement ? ProjectileMovement->bSimulationEnabled : false,
		ProjectileMovement ? *ProjectileMovement->Velocity.ToString() : TEXT("None"));
}

void AThrowableWeaponProjectile::StartLifeTimer(float Seconds)
{
	if (Seconds > 0.f)
	{
		TWeakObjectPtr WeakThis = this;
		GetWorld()->GetTimerManager().SetTimer(LifeTimer, FTimerDelegate::CreateWeakLambda(this, [WeakThis]()
			{
				if (auto* HardThis = WeakThis.Get())
				{
					HardThis->OnLifeTimeOver();
				}
			}), Seconds, false);
	}
}

void AThrowableWeaponProjectile::StopLifeTimer()
{
	GetWorldTimerManager().ClearTimer(LifeTimer);
}

void AThrowableWeaponProjectile::ApplyExplosiveDamage(bool bCanExplosiveDamage, FVector CenterLocation)
{
	if (!bCanExplosiveDamage || MaxExplosionRadius <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	if (bVisualizeExplosionRadius)
	{
		DrawSphere(CenterLocation, MaxExplosionRadius);
	}

	FBlastParams Params;
	Params.Center = CenterLocation;
	Params.Radius = MaxExplosionRadius;
	Params.MaxDamage = MaxExplosiveDamage;
	Params.MinDamage = MinExplosiveDamage;
	Params.FalloffExponent = ExplosionDamageFalloffExponent;
	Params.bRequiresLineOfSight = bExplosionRequiresLineOfSight;
	Params.bDamagesWindows = bExplosionDamagesWindows;
	Params.DamageCauser = ProjectileOwner;
	Params.Ignored = { this };
	if (IsValid(ProjectileOwner))
	{
		(bCanAffectOwner ? Params.NotBlocking : Params.Ignored).Add(ProjectileOwner);
		Params.ScaledActor = ProjectileOwner;
		Params.ScaledActorDamage = OwnerDamageScale;
	}
	const int32 Count = Blast::ApplyDamage(GetWorld(), Params);
	for (int32 Index = 0; Index < Count && OnBodyShot.IsBound(); ++Index) { OnBodyShot.Execute(); }
}

void AThrowableWeaponProjectile::ApplyDamage(AActor* OtherActor, float DamageAmount, EGameDamageType DamageType, bool bCanForceDamage, const FName BoneName, TEnumAsByte<EPhysicalSurface> SurfaceType, const FVector ImpulseDirection, const FVector ImpactPoint)
{
	FDamageParams Damage; //TODO: ��ź ��ġ
	Damage.DamageAmount = DamageAmount;
	Damage.DamageType = DamageType;
	Damage.bCanForceDamage = bCanForceDamage;
	Damage.HitBoneName = BoneName;
	Damage.ImpulseDirection = ImpulseDirection;
	Damage.SurfaceType = SurfaceType;
	Damage.ImpactPoint = ImpactPoint;
	Damage.DamageCauser = this->ProjectileOwner;

	if (OtherActor->GetClass()->ImplementsInterface(UDamageableInterface::StaticClass()))
	{
		Cast<IDamageableInterface>(OtherActor)->ReceiveDamage(Damage);
	}
}

void AThrowableWeaponProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	// Normal bullets and throwable grenades both use the physical collision callback.
	// The helper suppresses duplicates from ProjectileMovement's bounce/stop delegates.
	if (bIsActivated && !bPayloadActivated && Hit.bBlockingHit &&
		OtherActor != ProjectileOwner && !Cast<APawn>(OtherActor))
	{
		FVector TravelDir = ProjectileMovement ? ProjectileMovement->Velocity.GetSafeNormal() : FVector::ZeroVector;
		if (TravelDir.IsNearlyZero()) { TravelDir = PM_Dir.GetSafeNormal(); }
		if (TravelDir.IsNearlyZero() && !bUseThrowableBehavior) { TravelDir = GetActorForwardVector(); }
		ReportImpactNoiseToAI(Hit.ImpactPoint, TravelDir);
	}

	if (bUseThrowableBehavior)
	{
		if (!bIsActivated || bPayloadActivated)
		{
			return;
		}

		if (OtherActor == ProjectileOwner)
		{
			return;
		}

		if (bDetonateOnImpact)
		{
			// It breaks here, so there is no bounce to hear.
			DetonationHit = Hit;
			ActivatePayload();
			return;
		}

		// OnHit is expected on every bounce. Do not deactivate a normal grenade here.
		if (Hit.bBlockingHit)
		{
			// Loud on the first contact, quiet for the last small hops, silent while rolling.
			const float Now = GetWorld()->GetTimeSeconds();
			const float NormalSpeed = ProjectileMovement ? FMath::Abs(FVector::DotProduct(ProjectileMovement->Velocity, Hit.ImpactNormal)) : 0.f;
			if (NormalSpeed > 40.f && Now - LastBounceSoundTime >= 0.08f)
			{
				LastBounceSoundTime = Now;
				PlaySoundAtLocationByMaterial(UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get()), Hit.ImpactPoint,
					FMath::GetMappedRangeValueClamped(FVector2f(40.f, 700.f), FVector2f(0.15f, 1.f), NormalSpeed));
			}
		}

		return;
	}


	UE_LOG(LogTemp, Verbose, TEXT("void AThrowableWeaponProjectile::OnHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)"));

	if (NumPenetrableObjects > 0)
	{
		SpawnImpactEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
		SpawnDecalEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());

		if (bShouldUpdateTrailEffect)
		{
			if (TrailEffectComponent)
			{
				TrailEffectComponent->Deactivate();
				TrailEffectComponent->DestroyComponent();
				TrailEffectComponent = nullptr;
			}
		}


	}
	else
	{
		if (OtherActor != nullptr)
		{
			if (OtherActor != ProjectileOwner)
			{
				// Only add impulse and destroy projectile if we hit a physics
				if ((OtherActor != nullptr) && (OtherActor != this) && (OtherComp != nullptr) && OtherComp->IsSimulatingPhysics())
				{
					OtherComp->AddImpulseAtLocation(GetVelocity() * 100.0f, GetActorLocation());
				}

				SpawnImpactEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
				SpawnDecalEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
				if (!bShouldUpdateTrailEffect)
				{
					if (TrailEffectComponent)
					{
						TrailEffectComponent->Deactivate();
						TrailEffectComponent->DestroyComponent();
						TrailEffectComponent = nullptr;
					}
				}

				//TODO: SoundSystem�� ����
				PlaySoundAtLocationByMaterial(UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get()), Hit.ImpactPoint);

				if (HeadShotAdditionalDamage > 0.f && CheckHeadHit(Hit))
				{
					ApplyDamage(OtherActor, DefaultDamage + AdditionalDamage + HeadShotAdditionalDamage, EGameDamageType::Melee, false, Hit.BoneName, UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get()), Hit.ImpactNormal, Hit.ImpactPoint);

					if (OnHeadShot.IsBound())
					{
						OnHeadShot.Execute();
					}
				}
				else
				{
					ApplyDamage(OtherActor, DefaultDamage + AdditionalDamage, EGameDamageType::Melee, false, Hit.BoneName, UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get()), Hit.ImpactNormal, Hit.ImpactPoint);
					//UE_LOG(LogTemp, Error, TEXT("bone11-1: %s"), *Hit.BoneName.ToString());
					if (Cast<ACharacter>(OtherActor))
					{
						if (OnBodyShot.IsBound())
						{
							OnBodyShot.Execute();
						}
					}
				}

				ApplyExplosiveDamage(bIsExplosive, Hit.ImpactPoint);

				if (bCanApplyImpulseToEnemy)
				{
					AddImpulseToEnemy(OtherActor, GetVelocity().GetSafeNormal() * HitImpulseToEnemy);
				}

				if (Cast<ACharacter>(OtherActor))
				{
					DeactivateProjectile();
				}
				else
				{
					if (bCanSimpleBounce && CurrentRicochetCount < MaxRicochetCount && CheckRicochetAngle(Hit.ImpactNormal, ProjectileMovement->Velocity))
					{
						CurrentRicochetCount++;
					}
					else
					{
						DeactivateProjectile();
					}
				}
			}
		}
		else //TODO: �̰��� �ݵ�� �ʿ��� �б��ΰ�?
		{
			SpawnImpactEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
			SpawnDecalEffect(Hit.ImpactPoint, Hit.ImpactNormal.Rotation());
			DeactivateProjectile();
		}
	}
}

void AThrowableWeaponProjectile::OnComponentBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	if (NumPenetrableObjects > 0)
	{
		if (OtherActor == nullptr) { return; }
		if (OtherActor != ProjectileOwner)
		{
			if ((OtherActor != this) && (OtherComp != nullptr) && OtherComp->IsSimulatingPhysics())
			{
				OtherComp->AddImpulseAtLocation(GetVelocity() * 100.0f, GetActorLocation());
			}

			if (HeadShotAdditionalDamage > 0.f && CheckHeadOvelap(OtherActor, SweepResult))
			{
				SpawnImpactEffect(SweepResult.ImpactPoint, SweepResult.ImpactNormal.Rotation());
				ApplyDamage(OtherActor, DefaultDamage + AdditionalDamage + HeadShotAdditionalDamage, EGameDamageType::Melee, false, SweepResult.BoneName, UPhysicalMaterial::DetermineSurfaceType(SweepResult.PhysMaterial.Get()), SweepResult.ImpactNormal, SweepResult.ImpactPoint);

				if (OnHeadShot.IsBound())
				{
					OnHeadShot.Execute();
				}
			}
			else
			{
				SpawnImpactEffect(SweepResult.ImpactPoint, SweepResult.ImpactNormal.Rotation());
				ApplyDamage(OtherActor, DefaultDamage + AdditionalDamage, EGameDamageType::Melee, false, SweepResult.BoneName, UPhysicalMaterial::DetermineSurfaceType(SweepResult.PhysMaterial.Get()), SweepResult.ImpactNormal, SweepResult.ImpactPoint);
				if (Cast<ACharacter>(OtherActor))
				{
					if (OnBodyShot.IsBound())
					{
						OnBodyShot.Execute();
					}
				}
			}

			ApplyExplosiveDamage(bIsExplosive, SweepResult.ImpactPoint);

			if (bCanApplyImpulseToEnemy)
			{
				AddImpulseToEnemy(OtherActor, GetVelocity().GetSafeNormal() * HitImpulseToEnemy);
			}

			UpdatePenetration();
			if (NumPenetratedObjects > NumPenetrableObjects)
			{
				ResetPenetration();


				if (bShouldUpdateTrailEffect)
				{
					TrailEffectComponent->Deactivate();
					TrailEffectComponent->DestroyComponent();
				}

				DeactivateProjectile();
			}
		}
	}
}

void AThrowableWeaponProjectile::SpawnImpactEffect(FVector SpawnLocation, FRotator SpawnRotation)
{
	if (ImpactEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), ImpactEffect, SpawnLocation, SpawnRotation, FVector(1.0f), true, true, ENCPoolMethod::AutoRelease);
	}
}
void AThrowableWeaponProjectile::SpawnExplosionEffect(FVector SpawnLocation)
{
	if (ExplosionEffect || bIsExplosive)
	{
		UFireVisualLibrary::Blast(this, SpawnLocation, ExplosionEffect, EFireVisualPreset::GrenadeBlast);
	}
}
void AThrowableWeaponProjectile::SpawnTrailEffect(bool bShouldAttachedToWeapon)
{
	if (ProjectileMesh && TrailEffect)
	{
		FTransform TrailStartTransform = ProjectileMesh->GetSocketTransform(FName(TEXT("TrailStart")), ERelativeTransformSpace::RTS_Component);
		FTransform TrailEndTransform = ProjectileMesh->GetSocketTransform(FName(TEXT("TrailEnd")), ERelativeTransformSpace::RTS_Component);
		FVector TrailLocationOffset = (TrailEndTransform.GetLocation() - TrailStartTransform.GetLocation()).GetSafeNormal() * TrailOffsetDist;

		if (bShouldAttachedToWeapon && IsValid(ThrowableWeapon)) //TODO: ��� ����
		{
			TrailEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), TrailEffect,
				ThrowableWeapon->GetMuzzlePointTransform().GetLocation(),
				FRotator(0.f, 0.f, 0.f), FVector(1), true, true, ENCPoolMethod::AutoRelease);

			bShouldUpdateTrailEffect = true;

			TrailEffectComponent->SetVectorParameter(FName(TEXT("Beam End")), ProjectileMesh->GetSocketLocation(FName(TEXT("TrailStart"))));
		}
		else
		{
			TrailEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
				TrailEffect,
				ProjectileMesh,
				FName(TEXT("TrailStart")),
				TrailLocationOffset,
				FRotator(0, 0, 0),
				EAttachLocation::KeepRelativeOffset,
				true, true, ENCPoolMethod::AutoRelease);
		}
	}
}
void AThrowableWeaponProjectile::SpawnDecalEffect(FVector SpawnLocation, FRotator SpawnRotation)
{
	if (ImpactDecalMaterial)
	{
		FVector DecalSize = FVector(2.0f, 8.0f, 8.0f);

		UDecalComponent* ProjectileDecal =
			UGameplayStatics::SpawnDecalAtLocation(
				GetWorld(),
				ImpactDecalMaterial,
				DecalSize,
				SpawnLocation,
				SpawnRotation,
				10.0f
			);
		ProjectileDecal->SetFadeScreenSize(0.0001f);
	}
}

void AThrowableWeaponProjectile::UpdateTrailEffect() //TODO: Is this necessary?
{
	if (bShouldUpdateTrailEffect)
	{
		if (TrailEffectComponent)
		{
			TrailEffectComponent->SetVectorParameter(FName(TEXT("Beam End")), ProjectileMesh->GetSocketLocation(FName(TEXT("TrailStart"))));
		}
	}
}

void AThrowableWeaponProjectile::DrawSphere(FVector Location, float Radius)
{
	DrawDebugSphere(
		GetWorld(),
		Location,
		Radius,
		12,
		FColor::Red,
		false,
		5.0f,
		0,
		2.0f
	);
}

void AThrowableWeaponProjectile::PlaySoundAtLocationByMaterial(EPhysicalSurface SurfaceType, FVector Location, float VolumeMultiplier) //TODO: SoundSystem�� ����
{
	USoundBase* SoundToPlay = nullptr;

	switch (SurfaceType)
	{
	case SURFACE_DEFAULT: SoundToPlay = HitSound_Default; break;
	case SURFACE_METAL:   SoundToPlay = HitSound_Metal;  break;
	case SURFACE_GLASS:   SoundToPlay = HitSound_Glass;  break;
	case SURFACE_ENEMY:
	case SURFACE_HEAD:
	case SURFACE_BODY:
	case SURFACE_LEFT_ARM:
	case SURFACE_RIGHT_ARM:
		SoundToPlay = HitSound_Enemy;
		break;
	case SURFACE_ENERGY:  SoundToPlay = HitSound_Energy; break;
	default:              break;
	}

	if (!SoundToPlay) { SoundToPlay = HitSound_Default; }
	if (SoundToPlay)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SoundToPlay, Location, VolumeMultiplier);
	}
}

void AThrowableWeaponProjectile::PerformHitScan(FVector StartLocation, FVector TraceDirection, float MaxDistance, float SphereRadius, TArray<FVector>& OutHitLocations)
{
	FVector Start = StartLocation;
	FVector Direction = TraceDirection;
	FVector End = StartLocation + TraceDirection * MaxDistance;

	TArray<FVector> HitStaticLocations;

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(ProjectileOwner);
	Params.AddIgnoredComponent(ProjectileMesh);
	Params.AddIgnoredActor(this);
	Params.bReturnPhysicalMaterial = true;

	FCollisionResponseParams ResponseParams;
	ResponseParams.CollisionResponse.SetResponse(ECC_GameTraceChannel6, ECR_Overlap); //PawnEnemy

	FCollisionShape Sphere = FCollisionShape::MakeSphere(SphereRadius);

	for (int32 RicochetCount = 0; RicochetCount <= MaxRicochetCount; RicochetCount++)
	{
		TArray<FHitResult> TempHitResults;

		bool bHit = GetWorld()->SweepMultiByChannel(
			TempHitResults,
			Start,
			End,
			FQuat::Identity,
			ECC_GameTraceChannel3,
			Sphere,
			Params,
			ResponseParams
		);

		if (bDebugHitScan) { DrawDebugLine(GetWorld(), Start, End, FColor::Blue, false, 10.f); }

		bool bIsBlockedByWorldStatic = false;

		if (bHit)
		{
			TArray<AActor*> OnceDamagedEnemies;
			for (const FHitResult& HitResult : TempHitResults)
			{
				if (NumPenetratedObjects <= NumPenetrableObjects)
				{
					ACharacter* Enemy = Cast<ACharacter>(HitResult.GetActor());
					if (Enemy && !OnceDamagedEnemies.Contains(Enemy))
					{
						OnceDamagedEnemies.AddUnique(Enemy);

						if (HeadShotAdditionalDamage > 0.f && CheckHeadHit(HitResult))
						{
							SpawnImpactEffect(HitResult.ImpactPoint, (-HitResult.ImpactNormal).Rotation());
							ApplyDamage(HitResult.GetActor(), DefaultDamage + AdditionalDamage + HeadShotAdditionalDamage,
								EGameDamageType::Melee, false, HitResult.BoneName, UPhysicalMaterial::DetermineSurfaceType(HitResult.PhysMaterial.Get()), TraceDirection, HitResult.ImpactPoint);

							if (OnHeadShot.IsBound())
							{
								OnHeadShot.Execute();
							}
						}
						else
						{
							SpawnImpactEffect(HitResult.ImpactPoint, (-HitResult.ImpactNormal).Rotation());
							ApplyDamage(HitResult.GetActor(), DefaultDamage + AdditionalDamage, EGameDamageType::Melee, false, HitResult.BoneName, UPhysicalMaterial::DetermineSurfaceType(HitResult.PhysMaterial.Get()), TraceDirection, HitResult.ImpactPoint);
							//UE_LOG(LogTemp, Error, TEXT("bone11-2: %s"), *HitResult.BoneName.ToString());
							if (OnBodyShot.IsBound())
							{
								OnBodyShot.Execute();
							}
						}

						UpdatePenetration();
					}
				}

				if (HitResult.GetComponent()->GetCollisionObjectType() == ECC_WorldStatic)
				{
					ReportImpactNoiseToAI(HitResult.ImpactPoint, Direction);
					HitStaticLocations.Add(HitResult.ImpactPoint);

					if (bDebugHitScan) { DrawDebugSphere(GetWorld(), HitResult.ImpactPoint, 20.f, 12, FColor::Red, false, 50.f); }

					Start = HitResult.ImpactPoint;

					if (CheckRicochetAngle(HitResult.ImpactNormal, Direction))
					{
						Direction = GetReflectionAngle(HitResult.ImpactNormal, Direction);
						Start = Start + Direction.GetSafeNormal() * (SphereRadius + 1.f);
						End = Start + Direction * MaxDistance;
						CurrentRicochetCount++;
					}
					else
					{
						RicochetCount = MaxRicochetCount + 1;
					}
					SpawnImpactEffect(HitResult.ImpactPoint, (-HitResult.ImpactNormal).Rotation());
					bIsBlockedByWorldStatic = true;
					break;
				}
			}
		}

		if (!bHit || !bIsBlockedByWorldStatic)
		{
			HitStaticLocations.Add(End);
			break;
		}
	}

	OutHitLocations = HitStaticLocations;
}
void AThrowableWeaponProjectile::InitHitScanProjectileMovement(FVector StartLocation)
{
	bActivatedMeshMovementForHitScan = true;

	if (!HitScanEndPoints.IsEmpty())
	{
		//FVector CurrLocation = GetActorLocation();
		FVector TargetLocation = HitScanEndPoints[0];
		MovementDirection = (TargetLocation - StartLocation).GetSafeNormal();
		SetActorLocationAndRotation(StartLocation, MovementDirection.Rotation());
		//SetActorRotation(MovementDirection.Rotation());
		TargetDistance = FVector::Dist(StartLocation, TargetLocation);
		CurrEndPointIdx = 0;
	}
}
void AThrowableWeaponProjectile::UpdateHitScanProjectileMovement(float DeltaTime)
{
	FVector CurrLocation = GetActorLocation();
	FVector TargetLocation = HitScanEndPoints[CurrEndPointIdx];

	FVector DeltaPosition = MovementDirection * HitScanProjectileVelocity * DeltaTime;

	CurrLocation = CurrLocation + DeltaPosition;
	SetActorLocation(CurrLocation);

	DistanceMoved += DeltaPosition.Length();

	if ((TargetLocation - CurrLocation).IsNearlyZero() || TargetDistance <= DistanceMoved)
	{
		if (CurrEndPointIdx + 1 > HitScanEndPoints.Num() - 1)
		{
			//TODO: �״�� ����? Destroy?
			if (TrailEffectComponent)
			{
				TrailEffectComponent->Deactivate();
				TrailEffectComponent->DestroyComponent();
				TrailEffectComponent = nullptr;
			}
			DeactivateProjectile();
		}
		else
		{
			CurrEndPointIdx++;
			CurrLocation = TargetLocation;
			SetActorLocation(CurrLocation);
			TargetLocation = HitScanEndPoints[CurrEndPointIdx];
			MovementDirection = (TargetLocation - CurrLocation).GetSafeNormal();
			SetActorRotation(MovementDirection.Rotation());
			TargetDistance = FVector::Dist(CurrLocation, TargetLocation);
			DistanceMoved = 0;
		}
	}
}

void AThrowableWeaponProjectile::SetHitScanActive(bool bflag)
{
	bIsHitScan = bflag;
}
void AThrowableWeaponProjectile::LaunchHitScan(FVector StartLocation, FVector TraceDirection, FVector MuzzlePos)
{
	//PerformHitScan(StartLocation, TraceDirection, 50000.f, ProjectileRadius, HitScanEndPoints); //TODO: MaxDistnace �����ؾ���
	PerformHitScan(StartLocation, TraceDirection, 50000.f, ProjectileRadius, HitScanEndPoints); //TODO: MaxDistnace �����ؾ���

	InitHitScanProjectileMovement(MuzzlePos);
}

void AThrowableWeaponProjectile::UpdatePenetration()
{
	NumPenetratedObjects++;
}
void AThrowableWeaponProjectile::ResetPenetration()
{
	NumPenetratedObjects = 0;
}

bool AThrowableWeaponProjectile::CheckHeadHit(const FHitResult& Hit)
{
	//UE_LOG(LogTemp, Error, TEXT("FName: %s"), *HitResult.BoneName.ToString());
	if (Hit.BoneName == "head")
	{
		return true;
	}
	return false;
}
bool AThrowableWeaponProjectile::CheckHeadOvelap(const AActor* OverlappedActor, const FHitResult& SweepResult)
{
	if (!OverlappedActor) return false;

	USkeletalMeshComponent* SkeletalMesh = OverlappedActor->GetComponentByClass<USkeletalMeshComponent>();

	if (SkeletalMesh && SkeletalMesh->DoesSocketExist(FName(TEXT("head"))))
	{
		if (CollisionComp->GetScaledSphereRadius() > FVector::Distance(SweepResult.ImpactPoint, SkeletalMesh->GetBoneLocation(FName(TEXT("head")))))
		{
			//UE_LOG(LogTemp, Error, TEXT("Head Shot!!!"));
			return true;
		}
	}
	return false;
}

void AThrowableWeaponProjectile::AddImpulseToEnemy(AActor* OtherActor, FVector Force)
{
	if (OtherActor != nullptr && IsValid(OtherActor))
	{
		ACharacter* Enemy = Cast<ACharacter>(OtherActor);
		if (Enemy)
		{
			Enemy->LaunchCharacter(Force, false, false);
		}
	}
}

bool AThrowableWeaponProjectile::CheckRicochetAngle(FVector normal, FVector vel)
{
	return FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(-normal.GetSafeNormal(), vel.GetSafeNormal()))) > MinIncidenceAngle;
}

FVector AThrowableWeaponProjectile::GetReflectionAngle(FVector normal, FVector input)
{
	FVector norm = normal.GetSafeNormal();
	FVector in = input.GetSafeNormal();

	return in - 2 * (FVector::DotProduct(in, norm) * norm);
}

void AThrowableWeaponProjectile::InitProjectileMovement(FVector StartPos, FVector Direction, FVector MuzzlePos)
{
	bUseCustomProjectieMovement = true;

	ProjectileMesh->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	//ProjectileMesh->SetUsing

	//TODO: Dettach MeshComponent from Collision(Root)Component	
	PM_Cam_Pos = StartPos;
	PM_Dir = Direction.GetSafeNormal();

	PM_d_Pos = PM_Cam_Pos + PM_Dir * PM_Cam_To_d_Len;
	PM_Dir_d_To_Muzzle = (MuzzlePos - PM_d_Pos).GetSafeNormal();

	PM_Start_To_d_Len = FMath::Abs(FVector::DotProduct((-PM_Dir), PM_Dir_d_To_Muzzle)) * FVector::Distance(PM_d_Pos, MuzzlePos);
	PM_Start_Pos = PM_Cam_Pos + PM_Dir * (PM_Cam_To_d_Len - PM_Start_To_d_Len);

	PM_k_by_d = FVector::Distance(PM_d_Pos, MuzzlePos) / PM_Start_To_d_Len;

	//------------------------------
	ProjectileMesh->SetVisibility(true);
	DistanceMoved = 0.f;
	SetActorLocation(PM_Start_Pos);

	FVector MeshTargetLocation = PM_Start_Pos + (PM_d_Pos - PM_Start_Pos) + PM_Dir_d_To_Muzzle * (PM_d_Pos - PM_Start_Pos).Length() * PM_k_by_d;
	ProjectileMesh->SetWorldLocationAndRotation(MeshTargetLocation, (-PM_Dir_d_To_Muzzle).Rotation());

	////TODO: Draw Debug Sphere
	//DrawDebugLine(
	//	GetWorld(),
	//	PM_Start_Pos,
	//	PM_Start_Pos + PM_Dir * 1000.f,
	//	FColor::Red,
	//	false,
	//	50.f);

	//DrawDebugLine(
	//	GetWorld(),
	//	MuzzlePos,
	//	MuzzlePos + (-1) * PM_Dir_d_To_Muzzle * FVector::Distance(PM_d_Pos, MuzzlePos),
	//	FColor::Blue,
	//	false,
	//	50.f);
}
void AThrowableWeaponProjectile::UpdateProjectileMovement(float DeltaTime)
{
	FVector CurrLocation = GetActorLocation();

	FVector DeltaPos = PM_Dir * PM_Vel * DeltaTime;

	FVector CollisionTargetLocation = CurrLocation + DeltaPos;

	DistanceMoved += DeltaPos.Length();

	//SetActorLocation(CollisionTargetLocation);
	AddActorWorldOffset(DeltaPos, /*bSweep=*/true);

	if (DistanceMoved < PM_Start_To_d_Len)
	{
		FVector MeshTargetLocation = CollisionTargetLocation + (PM_d_Pos - CollisionTargetLocation) + PM_Dir_d_To_Muzzle * (PM_d_Pos - CollisionTargetLocation).Length() * PM_k_by_d;
		ProjectileMesh->SetWorldLocationAndRotation(MeshTargetLocation, (-PM_Dir_d_To_Muzzle).Rotation());
	}
	else
	{
		//TODO: Attach MeshComponent to Collision Component (Once)
		ProjectileMesh->SetWorldLocationAndRotation(CollisionTargetLocation, PM_Dir.Rotation());
	}
}

void AThrowableWeaponProjectile::CheckAndDeactivateIfStuck()
{
	if (bIsActivated)
	{
		if ((PrevProjectileLoc - GetActorLocation()).IsNearlyZero())
		{
			StuckCount++;
		}
		else
		{
			StuckCount = 0;
		}

		if (StuckCount > MaxStuckCount)
		{
			UE_LOG(LogTemp, Error, TEXT("Projectile is Stuck!!!"));
			DeactivateProjectile();
		}
		else
		{
			PrevProjectileLoc = GetActorLocation();
		}
	}
}

void AThrowableWeaponProjectile::ReportImpactNoiseToAI(
	const FVector& ImpactLocation, const FVector& IncomingTravelDirection)
{
	if (!GetWorld() || !bIsActivated || bPayloadActivated ||
		ProjectileHitNoiseLoudness <= 0.f || ProjectileHitNoiseRange <= 0.f)
	{
		return;
	}

	// OnHit and OnProjectileBounce can both fire for the same physical contact.
	// Do not suppress subsequent bounces at new positions or after the cooldown.
	const float Now = GetWorld()->GetTimeSeconds();
	if ((Now - LastReportedImpactNoiseTime) < 0.12f &&
		FVector::DistSquared(LastReportedImpactNoiseLocation, ImpactLocation) < FMath::Square(100.f))
	{
		return;
	}

	LastReportedImpactNoiseTime = Now;
	LastReportedImpactNoiseLocation = ImpactLocation;
	if (ProjectileType == EThrowableProjectileType::ChemLight)
	{
		// Nothing to be afraid of: an ordinary noise makes Enemies come and look instead of evading.
		if (ProjectileData && ProjectileData->ChemLight.ImpactNoiseRange > 0.f)
		{
			// Loudness 1: it would scale the range.
			UAISense_Hearing::ReportNoiseEvent(this, ImpactLocation, 1.f, IsValid(ProjectileOwner) ? ProjectileOwner : this,
				ProjectileData->ChemLight.ImpactNoiseRange, TEXT("ChemLight"));
		}
		return;
	}
	UEnemyCombatNoiseLibrary::ReportProjectileImpact(
		this,
		ImpactLocation,
		IsValid(ProjectileOwner) ? ProjectileOwner : this,
		IncomingTravelDirection.GetSafeNormal(),
		ProjectileHitNoiseLoudness,
		ProjectileHitNoiseRange,
		false);
}

void AThrowableWeaponProjectile::ReportNoiseToAI()
{
	// Payload activation is also emitted through the SAME hearing pipeline.
	// Use the persistent projectile owner to keep the source valid when the
	// pooled projectile is returned before perception processes the event.
	AActor* SoundOwner = IsValid(ProjectileOwner) ? ProjectileOwner : this;
	UEnemyCombatNoiseLibrary::ReportPayloadActivation(
		this, GetActorLocation(), SoundOwner,
		ProjectileHitNoiseLoudness, ProjectileHitNoiseRange);
}

void AThrowableWeaponProjectile::ApplyProjectileData()
{
	if (!ProjectileData)
	{
		return;
	}

	ProjectileType = ProjectileData->ProjectileType;
	FuseTime = ProjectileData->FuseTime;
	LifeSpan = ProjectileData->InitialLifeSpan;
	bDetonateOnImpact = ProjectileData->bDetonateOnImpact;
	bCanAffectOwner = ProjectileData->bCanAffectOwner;

	TrailEffect = ProjectileData->TrailEffect;
	ImpactEffect = ProjectileData->ImpactEffect;
	ExplosionEffect = ProjectileData->ExplosionEffect;
	FlashEffect = ProjectileData->FlashEffect;
	SmokeEffect = ProjectileData->SmokeEffect;
	ImpactDecalMaterial = ProjectileData->ImpactDecal;
	TrailOffsetDist = ProjectileData->TrailOffsetDist;

	HitSound_Default = ProjectileData->HitSound_Default;
	HitSound_Metal = ProjectileData->HitSound_Metal;
	HitSound_Glass = ProjectileData->HitSound_Glass;
	HitSound_Enemy = ProjectileData->HitSound_Enemy;
	HitSound_Energy = ProjectileData->HitSound_Energy;
	DetonationSound = ProjectileData->DetonationSound;
	FlashSound = ProjectileData->FlashSound;
	SmokeStartSound = ProjectileData->SmokeStartSound;

	DefaultDamage = ProjectileData->DefaultDamage;
	HeadShotAdditionalDamage = ProjectileData->HeadShotAdditionalDamage;

	bIsExplosive = ProjectileData->bIsExplosive;
	bVisualizeExplosionRadius = ProjectileData->bVisualizeExplosionRadius;
	MaxExplosiveDamage = ProjectileData->MaxExplosiveDamage;
	MinExplosiveDamage = ProjectileData->MinExplosiveDamage;
	MaxExplosionRadius = ProjectileData->MaxExplosionRadius;
	ExplosionDamageFalloffExponent = ProjectileData->ExplosionDamageFalloffExponent;
	bExplosionRequiresLineOfSight = ProjectileData->bExplosionRequiresLineOfSight;

	FlashRadius = ProjectileData->FlashRadius;
	FlashMinDuration = ProjectileData->FlashMinDuration;
	FlashMaxDuration = ProjectileData->FlashMaxDuration;
	FlashDistanceFalloffExponent = ProjectileData->FlashDistanceFalloffExponent;
	bFlashRequiresLineOfSight = ProjectileData->bFlashRequiresLineOfSight;
	bFlashFadeAudio = ProjectileData->bFlashFadeAudio;

	SmokeDuration = ProjectileData->SmokeDuration;
	SmokeRadius = ProjectileData->SmokeRadius;
	bSmokeBlocksEnemySight = ProjectileData->bSmokeBlocksEnemySight;
	SmokeExtinctionPerMeter = ProjectileData->SmokeExtinctionPerMeter;
	SmokeGrowTime = ProjectileData->SmokeGrowTime;
	SmokeFadeTime = ProjectileData->SmokeFadeTime;
	FireRadius = ProjectileData->FireRadius;
	FireDuration = ProjectileData->FireDuration;
	FireSpreadTime = ProjectileData->FireSpreadTime;
	FireDamagePerSecond = ProjectileData->FireDamagePerSecond;
	AfterburnDuration = ProjectileData->AfterburnDuration;
	AfterburnDamagePerSecond = ProjectileData->AfterburnDamagePerSecond;
	BreakSound = ProjectileData->BreakSound;
	FireLoopSound = ProjectileData->FireLoopSound;
	OwnerDamageScale = ProjectileData->OwnerDamageScale;
	bExplosionDamagesWindows = ProjectileData->bExplosionDamagesWindows;
	FlashBehindScale = ProjectileData->FlashBehindScale;
	FlashAfterimage = ProjectileData->FlashAfterimage;
	EnemyFlashReaction = ProjectileData->EnemyFlashReaction;
	EnemyFlashMinDuration = ProjectileData->EnemyFlashMinDuration;
	EnemyFlashMaxDuration = ProjectileData->EnemyFlashMaxDuration;

	InitialSpeed = ProjectileData->InitialSpeed;
	InitialRadius = ProjectileData->InitialRadius;
	ProjectileRadius = ProjectileData->InitialRadius;
	bCanSimpleBounce = ProjectileData->bCanSimpleBounce;

	bCanApplyImpulseToEnemy = ProjectileData->bCanApplyImpulseToEnemy;
	HitImpulseToEnemy = ProjectileData->HitImpulseToEnemy;
	MaxRicochetCount = ProjectileData->MaxRicochetCount;
	MinIncidenceAngle = ProjectileData->MinIncidenceAngle;
	bDebugHitScan = ProjectileData->bDebugHitScan;
	PM_Cam_To_d_Len = ProjectileData->PM_Cam_To_d_Len;

	if (CollisionComp)
	{
		CollisionComp->SetSphereRadius(InitialRadius);
	}

	if (ProjectileMovement)
	{
		ProjectileMovement->InitialSpeed = ProjectileData->InitialSpeed;
		ProjectileMovement->MaxSpeed = ProjectileData->MaxSpeed;
		ProjectileMovement->ProjectileGravityScale = ProjectileData->ProjectileGravityScale;
		// Throwable projectiles must bounce on blocking hits; a legacy DT row may have bCanSimpleBounce=false.
		// Keep the DT field for non-throwable legacy use, but enforce bounce for physical throws.
		ProjectileMovement->bShouldBounce = bUseThrowableBehavior || ProjectileData->bCanSimpleBounce;
		ProjectileMovement->Bounciness = ProjectileData->Bounciness;
		ProjectileMovement->Friction = ProjectileData->Friction;
		ProjectileMovement->BounceVelocityStopSimulatingThreshold = ProjectileData->BounceVelocityStopSimulatingThreshold;
		ProjectileMovement->bForceSubStepping = ProjectileData->bForceSubStepping;
		ProjectileMovement->bRotationFollowsVelocity = true;
		ProjectileMovement->bInitialVelocityInLocalSpace = false;
	}

	PM_Vel = ProjectileData->MaxSpeed > 0.f ? ProjectileData->MaxSpeed : ProjectileData->InitialSpeed;
	HitScanProjectileVelocity = ProjectileData->InitialSpeed;
}

void AThrowableWeaponProjectile::ConfigureFlightCollision()
{
	if (!CollisionComp)
	{
		return;
	}

	CollisionComp->SetCollisionProfileName(TEXT("PlayerProjectile"));
	CollisionComp->SetCollisionObjectType(ECC_GameTraceChannel3);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel1, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel3, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel4, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_GameTraceChannel5, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CollisionComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionComp->SetGenerateOverlapEvents(true);
	CollisionComp->SetSphereRadius(InitialRadius);
}

void AThrowableWeaponProjectile::StopProjectileMovement()
{
	if (!ProjectileMovement)
	{
		return;
	}

	ProjectileMovement->StopMovementImmediately();
	ProjectileMovement->Velocity = FVector::ZeroVector;
	ProjectileMovement->Deactivate();
}

void AThrowableWeaponProjectile::StopTrailEffect()
{
	if (!TrailEffectComponent)
	{
		return;
	}

	TrailEffectComponent->Deactivate();
	TrailEffectComponent->DestroyComponent();
	TrailEffectComponent = nullptr;
	bShouldUpdateTrailEffect = false;
}

void AThrowableWeaponProjectile::ClearThrowableTimers()
{
	if (!GetWorld())
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(FuseTimerHandle);
	GetWorldTimerManager().ClearTimer(PersistentEffectTimerHandle);
}

void AThrowableWeaponProjectile::StartFuse()
{
	if (bPayloadActivated)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(FuseTimerHandle);
	if (IsStick()) { return; } // A flare burns out instead, a ChemLight never does.

	if (FuseTime <= KINDA_SMALL_NUMBER)
	{
		ActivatePayload();
		return;
	}

	GetWorldTimerManager().SetTimer(
		FuseTimerHandle,
		this,
		&AThrowableWeaponProjectile::OnFuseExpired,
		FuseTime,
		false);
}

void AThrowableWeaponProjectile::OnFuseExpired()
{
	ActivatePayload();
}

void AThrowableWeaponProjectile::ActivatePayload()
{
	if (bPayloadActivated || !bIsActivated)
	{
		return;
	}

	bPayloadActivated = true;

	GetWorldTimerManager().ClearTimer(FuseTimerHandle);
	StopLifeTimer();
	StopProjectileMovement();
	StopTrailEffect();

	const FVector ActivationLocation = GetActorLocation();

	switch (ProjectileType)
	{
	case EThrowableProjectileType::Grenade:
		ActivateGrenadePayload();
		break;

	case EThrowableProjectileType::Flashbang:
		ActivateFlashbangPayload();
		break;

	case EThrowableProjectileType::SmokeGrenade:
		ActivateSmokePayload();
		break;

	case EThrowableProjectileType::Molotov:
		ActivateMolotovPayload();
		break;

	default:
		break;
	}

	BP_OnPayloadActivated(ProjectileType, ActivationLocation);

	if (ProjectileType != EThrowableProjectileType::SmokeGrenade)
	{
		DeactivateProjectile();
	}
}

void AThrowableWeaponProjectile::ActivateGrenadePayload()
{
	const FVector CenterLocation = GetActorLocation();

	SpawnExplosionEffect(CenterLocation);

	if (DetonationSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DetonationSound, CenterLocation);
	}

	ApplyExplosiveDamage(bIsExplosive, CenterLocation);
	ReportNoiseToAI();
}

void AThrowableWeaponProjectile::ActivateFlashbangPayload()
{
	const FVector CenterLocation = GetActorLocation();

	if (UNiagaraComponent* Puff = FlashEffect ? UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), FlashEffect, CenterLocation) : nullptr)
	{
		// A single burst, also from a looping effect. The particles that are out live on.
		FTimerHandle PuffTimer;
		GetWorldTimerManager().SetTimer(PuffTimer, FTimerDelegate::CreateWeakLambda(Puff, [Puff]() { Puff->Deactivate(); }), 0.1f, false);
	}

	// The flash itself: it lights up the surroundings for a moment.
	if (APointLight* Light = GetWorld()->SpawnActor<APointLight>(CenterLocation + FVector(0.f, 0.f, 25.f), FRotator::ZeroRotator))
	{
		const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
		Light->SetMobility(EComponentMobility::Movable);
		Light->PointLightComponent->SetAttenuationRadius(FlashRadius);
		Light->PointLightComponent->SetLightColor(FLinearColor(0.9f, 0.95f, 1.f));
		Light->PointLightComponent->SetIntensity(Settings && Settings->bReduceFlashes ? 20000.f : 400000.f);
		Light->SetLifeSpan(0.12f);
	}

	if (FlashSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, FlashSound, CenterLocation);
	}

	ApplyFlashEffect(CenterLocation);
	ReportNoiseToAI();
}

void AThrowableWeaponProjectile::ActivateMolotovPayload()
{
	const bool bHit = DetonationHit.bBlockingHit;
	const FVector Point = bHit ? FVector(DetonationHit.ImpactPoint) : GetActorLocation();
	if (BreakSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, BreakSound, Point);
	}

	FFireZoneParams Params;
	Params.Radius = FireRadius;
	Params.Duration = FireDuration;
	Params.SpreadTime = FireSpreadTime;
	Params.LoopSound = FireLoopSound;
	Params.Damage.DamagePerSecond = FireDamagePerSecond;
	Params.Damage.AfterburnDuration = AfterburnDuration;
	Params.Damage.AfterburnDamagePerSecond = AfterburnDamagePerSecond;
	Params.Damage.Starter = ProjectileOwner;
	Params.Damage.StarterDamageScale = bCanAffectOwner ? OwnerDamageScale : 0.f;

	// Away from the wall first: the fire burns at its foot.
	FVector Floor;
	const FVector From = Point + (bHit ? FVector(DetonationHit.ImpactNormal) : FVector::UpVector) * 20.f;
	AFireZone* Zone = AFireZone::FindFloor(GetWorld(), From, 600.f, Floor) ? AFireZone::Start(GetWorld(), Floor, Params) : nullptr;

	const AActor* HitActor = bHit ? DetonationHit.GetActor() : nullptr;
	if (UBurnStatusComponent* Burn = HitActor ? HitActor->FindComponentByClass<UBurnStatusComponent>() : nullptr)
	{
		Burn->Ignite(Params.Damage, Zone);
	}
	ReportNoiseToAI();
}

void AThrowableWeaponProjectile::LightFlare(UFlareBurnComponent* FromHand)
{
	if (!bIsActivated || ProjectileType != EThrowableProjectileType::Flare || !ProjectileData) { return; }
	if (!FlareBurn)
	{
		FlareBurn = NewObject<UFlareBurnComponent>(this, NAME_None, RF_Transient);
		FlareBurn->SetupAttachment(ProjectileMesh, UFlareBurnComponent::TipSocket);
		FlareBurn->SetAnchor(CollisionComp);
		FlareBurn->OnBurntOut.AddUObject(this, &AThrowableWeaponProjectile::DeactivateProjectile);
		FlareBurn->RegisterComponent();
	}
	if (FromHand && FromHand->IsBurning()) { FlareBurn->TakeOver(*FromHand); }
	else { FlareBurn->Ignite(ProjectileData->Flare, TrailEffect); }
}

bool AThrowableWeaponProjectile::IsStick() const
{
	return ProjectileType == EThrowableProjectileType::Flare || ProjectileType == EThrowableProjectileType::ChemLight;
}

void AThrowableWeaponProjectile::StartChemGlow()
{
	if (!ProjectileData) { return; }
	if (!ChemGlow)
	{
		ChemGlow = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		ChemGlow->SetupAttachment(CollisionComp);
		ChemGlow->SetMobility(EComponentMobility::Movable);
		ChemGlow->RegisterComponent();
	}
	ProjectileData->ChemLight.TurnOn(*ChemGlow, *ProjectileMesh);
	if (ProjectileData->ChemLight.CrackSound) { UGameplayStatics::PlaySoundAtLocation(this, ProjectileData->ChemLight.CrackSound, GetActorLocation()); }
}

void AThrowableWeaponProjectile::PlaceChemLight(const FHitResult& Ground)
{
	UClass* MarkerClass = ProjectileData ? ProjectileData->ChemLight.MarkerClass.Get() : nullptr;
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (MarkerClass && Pool)
	{
		// RestStick laid the long Z axis along the ground.
		const FTransform Place = AChemLightMarker::MakeRestingTransform(Ground, GetActorUpVector());
		// A new actor, like every dropped item, so that it is saved.
		Pool->SpawnFromPool(MarkerClass, Place.GetLocation(), Place.Rotator(), true);
	}
	else { UE_LOG(LogTemp, Warning, TEXT("%s has no ChemLight MarkerClass: the stick is lost."), *GetName()); }
	DeactivateProjectile();
}

void AThrowableWeaponProjectile::OnLifeTimeOver()
{
	if (ProjectileType == EThrowableProjectileType::ChemLight && bIsActivated)
	{
		// It never came to rest. Below the level there is no floor, and the stick is gone.
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ChemLightFloor), false, this);
		FCollisionResponseParams Response(CollisionComp->GetCollisionResponseToChannels());
		Response.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		FHitResult Floor;
		const FVector Start = GetActorLocation();
		if (GetWorld()->LineTraceSingleByChannel(Floor, Start, Start - FVector(0.f, 0.f, 10000.f), CollisionComp->GetCollisionObjectType(), Params, Response))
		{
			PlaceChemLight(Floor);
			return;
		}
	}
	DeactivateProjectile();
}

void AThrowableWeaponProjectile::RestStick(const FHitResult& Ground)
{
	// The stick is long along its Z axis.
	const FVector Normal = Ground.bBlockingHit ? FVector(Ground.ImpactNormal) : FVector::UpVector;
	const FVector Along = FVector::VectorPlaneProject(GetActorForwardVector(), Normal).GetSafeNormal();
	SetActorRotation(FRotationMatrix::MakeFromZX(Along.IsNearlyZero() ? FVector::ForwardVector : Along, Normal).Rotator());

	UPrimitiveComponent* Base = Ground.GetComponent();
	if (Base && Base->Mobility == EComponentMobility::Movable && !Cast<APawn>(Ground.GetActor()))
	{
		AttachToComponent(Base, FAttachmentTransformRules::KeepWorldTransform);
	}
}

void AThrowableWeaponProjectile::UpdateStickSupport(float DeltaTime)
{
	if (!IsStick() || !bIsActivated || !ProjectileMovement || !ProjectileMovement->HasStoppedSimulation()) { return; }
	StickSupportTime += DeltaTime;
	if (StickSupportTime < 0.25f) { return; }
	StickSupportTime = 0.f;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(StickSupport), false, this);
	FHitResult Ground;
	const FVector Start = GetActorLocation();
	const bool bGround = GetWorld()->SweepSingleByChannel(Ground, Start, Start - FVector(0.f, 0.f, 5.f), FQuat::Identity, CollisionComp->GetCollisionObjectType(),
		FCollisionShape::MakeSphere(InitialRadius), Params, FCollisionResponseParams(CollisionComp->GetCollisionResponseToChannels()));
	const APawn* Below = bGround ? Cast<APawn>(Ground.GetActor()) : nullptr;
	if (bGround && !Below)
	{
		if (ProjectileType == EThrowableProjectileType::ChemLight) { PlaceChemLight(Ground); }
		return;
	}

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	// It does not stay on the head of somebody.
	const FVector Aside = Below ? (Start - Below->GetActorLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, Below->GetActorForwardVector()) * 150.f : FVector::ZeroVector;
	ProjectileMovement->SetUpdatedComponent(CollisionComp);
	ProjectileMovement->bSimulationEnabled = true;
	ProjectileMovement->Velocity = Aside + FVector(0.f, 0.f, -20.f);
	ProjectileMovement->Activate(true);
}

void AThrowableWeaponProjectile::ActivateSmokePayload()
{
	const FVector CenterLocation = GetActorLocation();

	if (ProjectileMesh)
	{
		ProjectileMesh->SetVisibility(false);
	}

	if (SmokeEffect)
	{
		SmokeEffectComponent = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			SmokeEffect,
			CenterLocation,
			FRotator::ZeroRotator,
			FVector::OneVector,
			true,
			false,
			ENCPoolMethod::None);
		if (SmokeEffectComponent)
		{
			// NS_SmokeGrenade comes from NS_GasJet and keeps its parameter name: the length is the radius of the smoke.
			SmokeEffectComponent->SetVariableFloat(TEXT("User.JetLength"), SmokeRadius);
			SmokeEffectComponent->SetSystemFixedBounds(FBox(FVector(-1.5f * SmokeRadius), FVector(1.5f * SmokeRadius)));
			SmokeEffectComponent->Activate(true);
		}
	}

	if (SmokeStartSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, SmokeStartSound, CenterLocation);
	}

	if (CollisionComp)
	{
		CollisionComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// The gas system already filters what Enemies see, so the smoke is one more volume there and not a solid sphere.
	if (UGasSystemSubsystem* Gas = bSmokeBlocksEnemySight ? GetWorld()->GetSubsystem<UGasSystemSubsystem>() : nullptr)
	{
		Gas->AddSmoke(CenterLocation, SmokeRadius, SmokeExtinctionPerMeter, SmokeGrowTime, SmokeDuration, SmokeFadeTime);
	}

	BP_OnSmokeStarted(CenterLocation, SmokeRadius, SmokeDuration);
	ReportNoiseToAI();

	if (SmokeDuration <= KINDA_SMALL_NUMBER)
	{
		FinishSmokeEffect();
		return;
	}

	GetWorldTimerManager().SetTimer(
		PersistentEffectTimerHandle,
		this,
		&AThrowableWeaponProjectile::FinishSmokeEffect,
		SmokeDuration,
		false);
}

void AThrowableWeaponProjectile::FinishSmokeEffect()
{
	GetWorldTimerManager().ClearTimer(PersistentEffectTimerHandle);

	if (SmokeEffectComponent)
	{
		// Emission stops here. The component removes itself once the last puff has faded.
		SmokeEffectComponent->Deactivate();
		SmokeEffectComponent = nullptr;
	}

	DeactivateProjectile();
}

void AThrowableWeaponProjectile::ApplyFlashEffect(const FVector& CenterLocation)
{
	if (FlashRadius <= KINDA_SMALL_NUMBER)
	{
		return;
	}

	TArray<AActor*> AffectedActors;
	if (!FindActorsInRadius(CenterLocation, FlashRadius, AffectedActors, bCanAffectOwner))
	{
		return;
	}

	for (AActor* AffectedActor : AffectedActors)
	{
		if (!IsValid(AffectedActor) || AffectedActor == this)
		{
			continue;
		}

		if (bFlashRequiresLineOfSight && !HasEffectLineOfSight(CenterLocation, AffectedActor))
		{
			continue;
		}

		const float Intensity = CalculateFlashIntensity(CenterLocation, AffectedActor);
		if (Intensity <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const float Duration = FMath::Lerp(FlashMinDuration, FlashMaxDuration, Intensity);

		if (ACharacterPlayer* Player = Cast<ACharacterPlayer>(AffectedActor))
		{
			// The afterimage lasts exactly as long as the white screen.
			const float BlindDuration = Player->ApplyFlashBlind(Intensity, Duration, bFlashFadeAudio);
			Player->ApplyFlashAfterimage(FlashAfterimage, CenterLocation, Intensity, BlindDuration);
		}
		else if (const AEnemyBase* Enemy = Cast<AEnemyBase>(AffectedActor))
		{
			UEnemyStateMachineComponent* StateMachine = Enemy->GetStateMachineComponent();
			if (StateMachine && EnemyFlashReaction != EEnemyFlashReaction::None)
			{
				StateMachine->ApplyFlashBlind(FMath::Lerp(EnemyFlashMinDuration, EnemyFlashMaxDuration, Intensity),
					EnemyFlashReaction == EEnemyFlashReaction::StunAndBlind);
			}
		}

		// Hook for extra per-Blueprint reactions; the player and Enemies are handled above.
		BP_OnFlashActorAffected(AffectedActor, Intensity, Duration);
	}
}

float AThrowableWeaponProjectile::CalculateFlashIntensity(const FVector& CenterLocation, const AActor* TargetActor) const
{
	if (!IsValid(TargetActor) || FlashRadius <= KINDA_SMALL_NUMBER)
	{
		return 0.f;
	}

	const float Distance = FVector::Distance(CenterLocation, GetEffectTargetPoint(TargetActor));
	const float DistanceAlpha = 1.f - FMath::Clamp(Distance / FlashRadius, 0.f, 1.f);
	const float Intensity = FMath::Pow(DistanceAlpha, FMath::Max(FlashDistanceFalloffExponent, 0.01f));

	const APawn* Pawn = Cast<APawn>(TargetActor);
	if (!Pawn) { return Intensity; }
	FVector Eyes;
	FRotator View;
	Pawn->GetActorEyesViewPoint(Eyes, View);
	// The control rotation of an AI is not where its head points.
	const FVector Forward = Pawn->IsPlayerControlled() ? View.Vector() : Pawn->GetActorForwardVector();
	const float Facing = FMath::SmoothStep(-0.3f, 0.7f, static_cast<float>(FVector::DotProduct(Forward, (CenterLocation - Eyes).GetSafeNormal())));
	return Intensity * FMath::Lerp(FMath::Clamp(FlashBehindScale, 0.f, 1.f), 1.f, Facing);
}

FVector AThrowableWeaponProjectile::GetEffectTargetPoint(const AActor* TargetActor)
{
	return Blast::GetTargetPoint(TargetActor);
}

bool AThrowableWeaponProjectile::HasEffectLineOfSight(const FVector& CenterLocation, const AActor* TargetActor) const
{
	TArray<const AActor*> Ignored = { this };
	if (IsValid(ProjectileOwner)) { Ignored.Add(ProjectileOwner); }
	return Blast::HasLineOfSight(GetWorld(), CenterLocation, TargetActor, Ignored);
}

bool AThrowableWeaponProjectile::FindActorsInRadius(
	const FVector& CenterLocation,
	float SearchRadius,
	TArray<AActor*>& OutActors,
	bool bIncludeOwner) const
{
	if (!GetWorld() || SearchRadius <= KINDA_SMALL_NUMBER)
	{
		return false;
	}

	TArray<const AActor*> Ignored = { this };
	if (!bIncludeOwner && IsValid(ProjectileOwner)) { Ignored.Add(ProjectileOwner); }
	Blast::FindActors(GetWorld(), CenterLocation, SearchRadius, Ignored, OutActors);
	return !OutActors.IsEmpty();
}


void AThrowableWeaponProjectile::SetOwningPool(UObjectPoolSubsystem* NewPool)
{
	OwningPool = NewPool;
}

void AThrowableWeaponProjectile::OnActivateFromPool()
{
	LastReportedImpactNoiseTime = -BIG_NUMBER;
	LastBounceSoundTime = -BIG_NUMBER;
	LastReportedImpactNoiseLocation = FVector::ZeroVector;
	bIsActiveInPool = true;
	bIsActivated = false;
	bPayloadActivated = false;
	DetonationHit = FHitResult();
	bUseThrowableBehavior = true;
	bUseCustomProjectieMovement = false;

	SetActorHiddenInGame(false);
	SetActorTickEnabled(true);

	ClearThrowableTimers();

	if (ProjectileMesh)
	{
		ProjectileMesh->SetVisibility(true);
	}

	if (CollisionComp)
	{
		CollisionComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	if (ProjectileMovement && CollisionComp)
	{
		ProjectileMovement->Deactivate();
		ProjectileMovement->StopMovementImmediately();
		ProjectileMovement->SetUpdatedComponent(CollisionComp);
		ProjectileMovement->bSimulationEnabled = true;
		ProjectileMovement->Velocity = FVector::ZeroVector;
	}

	CurrentRicochetCount = 0;
	NumPenetratedObjects = 0;
	StuckCount = 0;
	PrevProjectileLoc = GetActorLocation();
	DistanceMoved = 0.f;
	bIsHitScan = false;
	bActivatedMeshMovementForHitScan = false;
	HitScanEndPoints.Reset();
	CurrEndPointIdx = 0;
	MovementDirection = FVector::ZeroVector;
}

void AThrowableWeaponProjectile::OnDeactivateToPool()
{
	LastReportedImpactNoiseTime = -BIG_NUMBER;
	LastBounceSoundTime = -BIG_NUMBER;
	LastReportedImpactNoiseLocation = FVector::ZeroVector;
	bIsActiveInPool = false;
	bIsActivated = false;
	bPayloadActivated = false;
	DetonationHit = FHitResult();
	bUseCustomProjectieMovement = false;

	ClearThrowableTimers();
	StopLifeTimer();
	StopTrailEffect();
	if (FlareBurn) { FlareBurn->Extinguish(); }
	if (ChemGlow && ChemGlow->GetVisibleFlag())
	{
		ChemGlow->SetVisibility(false);
		ProjectileMesh->SetMaterial(0, nullptr);
	}
	if (GetAttachParentActor()) { DetachFromActor(FDetachmentTransformRules::KeepWorldTransform); }

	if (SmokeEffectComponent)
	{
		// Emission stops here. The component removes itself once the last puff has faded.
		SmokeEffectComponent->Deactivate();
		SmokeEffectComponent = nullptr;
	}

	if (ProjectileMovement)
	{
		ProjectileMovement->StopMovementImmediately();
		ProjectileMovement->Velocity = FVector::ZeroVector;
		ProjectileMovement->Deactivate();
	}

	if (CollisionComp)
	{
		CollisionComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		CollisionComp->SetSphereRadius(InitialRadius);
	}

	if (ProjectileMesh)
	{
		ProjectileMesh->SetVisibility(true);
	}

	CurrentRicochetCount = 0;
	NumPenetratedObjects = 0;
	StuckCount = 0;
	PrevProjectileLoc = FVector::ZeroVector;
	DistanceMoved = 0.f;
	HitScanEndPoints.Reset();
	CurrEndPointIdx = 0;
	MovementDirection = FVector::ZeroVector;
	AdditionalDamage = 0.f;
	ProjectileOwner = nullptr;
	ThrowableWeapon = nullptr;
	ProjectileData = nullptr;

	SetActorHiddenInGame(true);
	SetActorTickEnabled(false);
}

bool AThrowableWeaponProjectile::IsActiveInPool() const
{
	return bIsActiveInPool;
}

void AThrowableWeaponProjectile::DeactivateProjectile()
{
	if (!OwningPool) { return; }
	OwningPool->ReturnToPool(this);
}
