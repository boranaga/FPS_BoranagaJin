#include "Objects/DestructibleObject.h"
#include "Characters/Enemies/Traversal/EnemySurfaceGraphSubsystem.h"
#include "Objects/FireVisualLibrary.h"
#include "Objects/FireAreaComponent.h"
#include "Objects/Fire/FireSubsystem.h"
#include "Objects/Repair/RepairSubsystem.h"
#include "DrawDebugHelpers.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/PrimitiveComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "NiagaraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"

#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Field/FieldSystemObjects.h"


ADestructibleObject::ADestructibleObject()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	IntactMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("IntactMesh"));
	IntactMesh->SetupAttachment(SceneRoot);
	IntactMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	IntactMesh->SetSimulatePhysics(false);

	BrokenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BrokenMesh"));
	BrokenMesh->SetupAttachment(SceneRoot);
	BrokenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BrokenMesh->SetSimulatePhysics(false);
	BrokenMesh->SetVisibility(false);

	FireAreaComponent = CreateDefaultSubobject<UFireAreaComponent>(TEXT("FireAreaComponent"));
	FireAreaComponent->SetupAttachment(SceneRoot);
	FireAreaComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	FracturedMesh = CreateDefaultSubobject<UGeometryCollectionComponent>(TEXT("FracturedMesh"));
	FracturedMesh->SetupAttachment(SceneRoot);
	FracturedMesh->SetVisibility(false);
	FracturedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FracturedMesh->SetSimulatePhysics(false);
	FracturedMesh->bUseAttachParentBound = true;

	// <Save>
	if (!InstanceID.IsValid())
	{
		InstanceID = FGuid::NewGuid();
	}
}


void ADestructibleObject::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();

	// This delegate also detects direct edits to the IntactMesh component
	// in a Blueprint viewport and runtime changes made by gameplay code.
	if (IsValid(IntactMesh))
	{
		IntactMesh->TransformUpdated.RemoveAll(this);
		IntactMesh->TransformUpdated.AddUObject(
			this, &ADestructibleObject::HandleIntactMeshTransformUpdated);
	}
}

void ADestructibleObject::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	SynchronizeDestructionMeshTransforms();
}

void ADestructibleObject::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(IntactMesh))
	{
		IntactMesh->TransformUpdated.RemoveAll(this);
	}
	if (URepairSubsystem* Repairs = GetWorld() ? GetWorld()->GetSubsystem<URepairSubsystem>() : nullptr) { Repairs->Unregister(this); }

	Super::EndPlay(EndPlayReason);
}

#if WITH_EDITOR
void ADestructibleObject::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	// Called when bSynchronizeMeshTransforms changes in actor Details.
	// Component transform edits also reach the TransformUpdated delegate.
	SynchronizeDestructionMeshTransforms();
}
#endif

void ADestructibleObject::HandleIntactMeshTransformUpdated(
	USceneComponent* UpdatedComponent,
	EUpdateTransformFlags UpdateTransformFlags,
	ETeleportType Teleport)
{
	if (UpdatedComponent == IntactMesh)
	{
		SynchronizeDestructionMeshTransforms();
	}
}

void ADestructibleObject::SetMeshTransformSynchronizationEnabled(bool bEnabled)
{
	bSynchronizeMeshTransforms = bEnabled;
	SynchronizeDestructionMeshTransforms();
}

void ADestructibleObject::SynchronizeOneDestructionMesh(USceneComponent* TargetMesh)
{
	if (!bSynchronizeMeshTransforms || !IsValid(IntactMesh) || !IsValid(TargetMesh) ||
		TargetMesh == IntactMesh || bSynchronizingMeshTransforms)
	{
		return;
	}

	// Never teleport a running Chaos collection or a simulated broken mesh.
	if (const UPrimitiveComponent* Primitive = Cast<UPrimitiveComponent>(TargetMesh))
	{
		if (Primitive->IsSimulatingPhysics()) { return; }
	}

	TGuardValue<bool> SyncGuard(bSynchronizingMeshTransforms, true);

	// Matching parents: make the editable relative transforms identical.
	// Different parents: preserve an identical world transform instead.
	if (TargetMesh->GetAttachParent() == IntactMesh->GetAttachParent() &&
		TargetMesh->IsUsingAbsoluteLocation() == IntactMesh->IsUsingAbsoluteLocation() &&
		TargetMesh->IsUsingAbsoluteRotation() == IntactMesh->IsUsingAbsoluteRotation() &&
		TargetMesh->IsUsingAbsoluteScale() == IntactMesh->IsUsingAbsoluteScale())
	{
		const FTransform SourceRelative = IntactMesh->GetRelativeTransform();
		if (!TargetMesh->GetRelativeTransform().Equals(SourceRelative))
		{
			TargetMesh->SetRelativeTransform(SourceRelative, false, nullptr,
				ETeleportType::TeleportPhysics);
		}
	}
	else
	{
		const FTransform SourceWorld = IntactMesh->GetComponentTransform();
		if (!TargetMesh->GetComponentTransform().Equals(SourceWorld))
		{
			TargetMesh->SetWorldTransform(SourceWorld, false, nullptr,
				ETeleportType::TeleportPhysics);
		}
	}
}

void ADestructibleObject::SynchronizeDestructionMeshTransforms()
{
	// Once fractured, Chaos owns the fragment transforms until restoration.
	// BreakStaticMesh/BreakGeometryCollection explicitly position their mesh
	// just before enabling physics, including during save-game load.
	if (!bSynchronizeMeshTransforms || bDestroyed || bSynchronizingMeshTransforms)
	{
		return;
	}

	SynchronizeOneDestructionMesh(BrokenMesh);
	SynchronizeOneDestructionMesh(FracturedMesh);
}

#if WITH_EDITOR
void ADestructibleObject::PostEditImport()
{
	Super::PostEditImport();

	// 에디터에서 복사된 Actor가 기존 Actor와 같은 ID를 가지지 않도록 합니다.
	InstanceID = FGuid::NewGuid();
}

void ADestructibleObject::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);

	if (DuplicateMode == EDuplicateMode::Normal)
	{
		InstanceID = FGuid::NewGuid();
	}
}
#endif

void ADestructibleObject::OnBeforeSave()
{
	// Called once through the virtual SaveableActorInterface hierarchy.
	// Health, destruction, burning and hidden state already have SaveGame UPROPERTYs.
	CurrentDurability = FMath::Max(0.f, CurrentHealth);
	SavedObjectRuntimeState.Version = 1;

	// Some derived actors (e.g. ExitDoor/ItemPickUp) already use
	// FWorldActorSaveData.ActorTransform via ShouldSaveTransform() == true.
	// Do not serialize the actor transform a second time for those actors.
	SavedObjectRuntimeState.bHasActorWorldTransform = !ShouldSaveTransform();
	SavedObjectRuntimeState.ActorWorldTransform =
		SavedObjectRuntimeState.bHasActorWorldTransform
		? GetActorTransform() : FTransform::Identity;

	FTimerManager& Timers = GetWorldTimerManager();
	SavedObjectRuntimeState.BrokenMeshHideTimeRemaining =
		bDestroyed && !bBrokenMeshHidden
		? Timers.GetTimerRemaining(HideBrokenMeshTimerHandle) : -1.f;
	SavedObjectRuntimeState.ActorLifeSpanRemaining =
		bDestroyed && bDestroyActorAfterBreak && GetLifeSpan() > 0.f
		? GetLifeSpan() : -1.f;
	SavedObjectRuntimeState.BurnDurationTimeRemaining =
		bBurning && !bDestroyed
		? Timers.GetTimerRemaining(BurnDurationTimerHandle) : -1.f;
	SavedObjectRuntimeState.BurnDamageTimeRemaining =
		bBurning && !bDestroyed
		? Timers.GetTimerRemaining(BurnDamageTimerHandle) : -1.f;

	const bool bSaveStaticDebris = bDestroyed && !bBrokenMeshHidden &&
		!ShouldKeepIntactMeshAfterBreak() && ShouldSimulateBrokenStaticMesh() &&
		GetEffectiveDestructionMeshType() == EDestructionMeshType::StaticMesh &&
		IsValid(BrokenMesh) && BrokenMesh->IsSimulatingPhysics();
	SavedObjectRuntimeState.bHasBrokenStaticMeshPhysics = bSaveStaticDebris;
	SavedObjectRuntimeState.BrokenStaticMeshWorldTransform =
		bSaveStaticDebris ? BrokenMesh->GetComponentTransform() : FTransform::Identity;
	SavedObjectRuntimeState.BrokenStaticMeshLinearVelocity =
		bSaveStaticDebris ? BrokenMesh->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	SavedObjectRuntimeState.BrokenStaticMeshAngularVelocity =
		bSaveStaticDebris ? BrokenMesh->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
}

void ADestructibleObject::OnAfterLoad()
{
	const bool bHasRuntimeSnapshot = SavedObjectRuntimeState.Version >= 1;
	const bool bShouldResumeFire = bBurning && !bDestroyed && bCanBurn;

	FTimerManager& Timers = GetWorldTimerManager();
	StopBurning(); // Clear stale fire effects/timers even when the loaded flag is false.
	StopZeroGravityFracture();
	Timers.ClearTimer(HideBrokenMeshTimerHandle);
	SetLifeSpan(0.f); // Clear a previous destruction countdown if reloading in-place.

	// The save subsystem restores ActorTransform only for ShouldSaveTransform()==true.
	// Other destructible objects persist their world transform exactly once here.
	if (bHasRuntimeSnapshot && SavedObjectRuntimeState.bHasActorWorldTransform &&
		!ShouldSaveTransform())
	{
		SetActorTransform(SavedObjectRuntimeState.ActorWorldTransform,
			false, nullptr, ETeleportType::TeleportPhysics);
	}

	CurrentHealth = FMath::Clamp(CurrentHealth, 0.f, FMath::Max(0.f, MaxHealth));
	if (bDestroyed) { CurrentHealth = 0.f; }
	CurrentDurability = CurrentHealth;

	if (IsValid(BrokenMesh))
	{
		BrokenMesh->SetSimulatePhysics(false);
		BrokenMesh->SetVisibility(false);
		BrokenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	if (IsValid(FracturedMesh))
	{
		FracturedMesh->SetSimulatePhysics(false);
		FracturedMesh->SetVisibility(false);
		FracturedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);

	// A destroyed actor can deliberately retain its intact mesh. Restore its
	// visuals without reviving health or restarting burn/cleanup timers.
	if (!bDestroyed || ShouldKeepIntactMeshAfterBreak())
	{
		if (bDestroyed)
		{
			bBrokenMeshHidden = true;
		}
		if (IsValid(IntactMesh))
		{
			IntactMesh->SetSimulatePhysics(false);
			IntactMesh->SetVisibility(true);
			IntactMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		}
		SynchronizeDestructionMeshTransforms();

		if (bShouldResumeFire)
		{
			// The saved bBurning bool is an authoritative state flag; effects
			// and timer handles are runtime-only and must be recreated.
			StartBurning(nullptr);

			if (bBurning && bHasRuntimeSnapshot)
			{
				const float BurnTime = SavedObjectRuntimeState.BurnDurationTimeRemaining;
				if (BurnTime >= 0.f)
				{
					Timers.SetTimer(BurnDurationTimerHandle, this,
						&ADestructibleObject::StopBurning,
						FMath::Max(0.01f, BurnTime), false);
				}

				const float DamageTime = SavedObjectRuntimeState.BurnDamageTimeRemaining;
				if (DamageTime >= 0.f)
				{
					const float Rate = FMath::Max(0.01f, BurnDamageInterval);
					Timers.SetTimer(BurnDamageTimerHandle, this,
						&ADestructibleObject::ApplyBurnDamage, Rate, true,
						FMath::Max(0.01f, DamageTime));
				}
			}
		}
		return;
	}

	if (IsValid(IntactMesh))
	{
		IntactMesh->SetVisibility(false);
		IntactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		IntactMesh->SetSimulatePhysics(false);
	}

	// Recreate the destroyed visual state. No break sound/effect or new damage.
	if (!bBrokenMeshHidden && bIsDestructible)
	{
		switch (GetEffectiveDestructionMeshType())
		{
		case EDestructionMeshType::StaticMesh:
			BreakStaticMesh(GetActorLocation(), FVector::ZeroVector);
			if (bHasRuntimeSnapshot &&
				SavedObjectRuntimeState.bHasBrokenStaticMeshPhysics &&
				IsValid(BrokenMesh) && BrokenMesh->IsSimulatingPhysics())
			{
				BrokenMesh->SetWorldTransform(
					SavedObjectRuntimeState.BrokenStaticMeshWorldTransform,
					false, nullptr, ETeleportType::TeleportPhysics);
				BrokenMesh->SetPhysicsLinearVelocity(
					SavedObjectRuntimeState.BrokenStaticMeshLinearVelocity);
				BrokenMesh->SetPhysicsAngularVelocityInRadians(
					SavedObjectRuntimeState.BrokenStaticMeshAngularVelocity);
			}
			break;

		case EDestructionMeshType::GeometryCollection:
			// Current Chaos APIs do not restore independent shard positions here.
			BreakGeometryCollection(GetActorLocation(), FVector::UpVector, false);
			break;
		default:
			break;
		}
	}

	if (bDestroyActorAfterBreak)
	{
		// Actors already removed from the level cannot be rediscovered by the
		// current WorldActorData actor iterator; only existing actors reach here.
		const float SavedRemaining = bHasRuntimeSnapshot
			? SavedObjectRuntimeState.ActorLifeSpanRemaining : -1.f;
		const float Remaining = SavedRemaining > 0.f
			? SavedRemaining : BrokenMeshLifeTime;
		if (Remaining > 0.f) { SetLifeSpan(Remaining); }
	}
	else if (!bBrokenMeshHidden && bHideBrokenMeshAfterDelay && BrokenMeshLifeTime > 0.f)
	{
		const float SavedRemaining = bHasRuntimeSnapshot
			? SavedObjectRuntimeState.BrokenMeshHideTimeRemaining : -1.f;
		const float Remaining = SavedRemaining >= 0.f
			? FMath::Max(0.01f, SavedRemaining) : BrokenMeshLifeTime;
		Timers.SetTimer(HideBrokenMeshTimerHandle, this,
			&ADestructibleObject::HideBrokenMesh, Remaining, false);
	}
}

void ADestructibleObject::SetRuntimeSpawned(bool bIsRuntimeSpawned)
{
	bRuntimeSpawned = bIsRuntimeSpawned;
}

void ADestructibleObject::BeginPlay()
{
	Super::BeginPlay();

	SynchronizeDestructionMeshTransforms();
	SetRepairable(bRepairable);

	CurrentHealth = MaxHealth;
	CurrentDurability = CurrentHealth;

	if (BrokenMesh)
	{
		BrokenMesh->SetVisibility(false);
		BrokenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BrokenMesh->SetSimulatePhysics(false);
	}

	if (FracturedMesh)
	{
		FracturedMesh->SetVisibility(false);
		FracturedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FracturedMesh->SetSimulatePhysics(false);
	}
}

float ADestructibleObject::ReceiveDamage(const FDamageParams& DamageData)
{
	if (bDestroyed || !bIsDestructible) return 0.f;
	if (DamageData.DamageAmount <= 0.f) return 0.f;

	CurrentHealth = FMath::Max(0.f, CurrentHealth - DamageData.DamageAmount);
	CurrentDurability = CurrentHealth;

	if (CurrentHealth <= 0.f)
	{
		BreakObject(DamageData.ImpactPoint, DamageData.HitDirection);
	}
	else
	{
		if (bCanIgniteFromDamage && IgnitionDamageThreshold > CurrentHealth)
		{
			if (!bBurning)
			{
				StartBurning();
			}
		}
	}


	return DamageData.DamageAmount;
}

bool ADestructibleObject::IsDead() const
{
	return bDestroyed;
}

void ADestructibleObject::Ignite(AActor* FireCauser)
{
	StartBurning(FireCauser);
}

void ADestructibleObject::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	// <Old>

	//if (bDestroyed) return;

	//StopBurning();

	//bDestroyed = true;

	//if (BreakEffect)
	//{
	//	UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(), BreakEffect, HitLocation, HitDirection.Rotation());
	//}

	//if (BreakSound)
	//{
	//	//TODO: Integrate with SoundSystem
	//	UGameplayStatics::PlaySoundAtLocation(GetWorld(), BreakSound, HitLocation);
	//}

	//if (!bIsDestructible) return;

	//if (IntactMesh)
	//{
	//	IntactMesh->SetVisibility(false);
	//	IntactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	//	IntactMesh->SetSimulatePhysics(false);
	//}

	//if (BrokenMesh)
	//{
	//	BrokenMesh->SetWorldTransform(IntactMesh->GetComponentTransform());

	//	BrokenMesh->SetVisibility(true);
	//	BrokenMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	//	BrokenMesh->SetSimulatePhysics(true);

	//	const FVector ImpulseDirection = HitDirection.GetSafeNormal();

	//	BrokenMesh->AddImpulseAtLocation(ImpulseDirection * BreakImpulse, HitLocation, NAME_None);
	//}

	//if (bDestroyActorAfterBreak)
	//{
	//	SetLifeSpan(BrokenMeshLifeTime);
	//}
	//else if (bHideBrokenMeshAfterDelay)
	//{
	//	GetWorldTimerManager().SetTimer(
	//		HideBrokenMeshTimerHandle,
	//		this,
	//		&ADestructibleObject::HideBrokenMesh,
	//		BrokenMeshLifeTime,
	//		false
	//	);
	//}

	// <New>

	if (bDestroyed)
	{
		return;
	}

	StopBurning();

	// Capture any last runtime/editor transform before the intact state disappears.
	SynchronizeDestructionMeshTransforms();
	bDestroyed = true;
	bBrokenMeshHidden = false;
	// Repairing the wreck is another job than patching it up was.
	RepairProgress = 0.f;
	CurrentHealth = 0.f;
	CurrentDurability = 0.f;
	// There may be room to crawl now where it was.
	if (UEnemySurfaceGraphSubsystem* Surfaces = GetWorld()->GetSubsystem<UEnemySurfaceGraphSubsystem>()) { Surfaces->NotifyChanged(GetComponentsBoundingBox()); }

	if (BreakEffect)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			GetWorld(),
			BreakEffect,
			HitLocation,
			HitDirection.Rotation()
		);
	}

	if (BreakSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			GetWorld(),
			BreakSound,
			HitLocation
		);
	}

	if (!bIsDestructible)
	{
		return;
	}

	if (ShouldKeepIntactMeshAfterBreak())
	{
		// No debris is produced. Keep the existing intact visibility,
		// collision and transform; do not schedule destruction cleanup.
		bBrokenMeshHidden = true;
		GetWorldTimerManager().ClearTimer(HideBrokenMeshTimerHandle);
		GetWorldTimerManager().ClearTimer(FragmentStartTimerHandle);
		GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);
		SetLifeSpan(0.f);
		return;
	}

	if (IntactMesh)
	{
		IntactMesh->SetVisibility(false);
		IntactMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		IntactMesh->SetSimulatePhysics(false);
	}

	switch (GetEffectiveDestructionMeshType())
	{
	case EDestructionMeshType::StaticMesh:
		BreakStaticMesh(HitLocation, HitDirection);
		break;

	case EDestructionMeshType::GeometryCollection:
		BreakGeometryCollection(HitLocation, HitDirection);
		break;

	default:
		break;
	}

	if (bDestroyActorAfterBreak)
	{
		SetLifeSpan(BrokenMeshLifeTime);
	}
	else if (bHideBrokenMeshAfterDelay && BrokenMeshLifeTime > 0.f)
	{
		GetWorldTimerManager().SetTimer(
			HideBrokenMeshTimerHandle,
			this,
			&ADestructibleObject::HideBrokenMesh,
			BrokenMeshLifeTime,
			false
		);
	}

}

void ADestructibleObject::HideBrokenMesh()
{
	GetWorldTimerManager().ClearTimer(FragmentStartTimerHandle);
	GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);
	bBrokenMeshHidden = true;
	if (BrokenMesh)
	{
		BrokenMesh->SetVisibility(false);
		BrokenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BrokenMesh->SetSimulatePhysics(false);
	}

	if (FracturedMesh)
	{
		FracturedMesh->SetVisibility(false);
		FracturedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FracturedMesh->SetSimulatePhysics(false);
	}
}

void ADestructibleObject::StartBurning(AActor* FireCauser)
{
	if (bDestroyed) return;
	if (!bCanBurn) return;
	if (bBurning) return;
	if (!UFireSubsystem::CanBurnAt(GetWorld(), GetActorLocation())) return;

	bBurning = true;
	BurnCauser = FireCauser;

	if (FireAreaComponent)
	{
		FireAreaComponent->ActivateFireArea(FireCauser);
	}

	ActiveFireEffect = UFireVisualLibrary::StartFire(IntactMesh, FireEffect, BurnVisualPreset);

	if (FireStartSound)
	{
		UGameplayStatics::PlaySoundAtLocation(
			GetWorld(),
			FireStartSound,
			GetActorLocation()
		);
	}

	if (FireLoopSound)
	{
		ActiveFireLoopSound = UGameplayStatics::SpawnSoundAttached(
			FireLoopSound,
			GetRootComponent()
		);
	}

	GetWorldTimerManager().SetTimer(
		BurnDamageTimerHandle,
		this,
		&ADestructibleObject::ApplyBurnDamage,
		BurnDamageInterval,
		true
	);

	GetWorldTimerManager().SetTimer(
		BurnDurationTimerHandle,
		this,
		&ADestructibleObject::StopBurning,
		BurnDuration,
		false
	);
}

void ADestructibleObject::StopBurning()
{
	// Also cleans up when deserialization overwrote bBurning with false.

	bBurning = false;
	BurnCauser = nullptr;

	GetWorldTimerManager().ClearTimer(BurnDamageTimerHandle);
	GetWorldTimerManager().ClearTimer(BurnDurationTimerHandle);

	if (FireAreaComponent)
	{
		FireAreaComponent->DeactivateFireArea();
	}

	if (ActiveFireEffect)
	{
		ActiveFireEffect->Deactivate();
		ActiveFireEffect = nullptr;
	}

	if (ActiveFireLoopSound)
	{
		ActiveFireLoopSound->Stop();
		ActiveFireLoopSound = nullptr;
	}
}

void ADestructibleObject::UpdateBurnAir(float DeltaSeconds)
{
	const float BurnRate = UFireSubsystem::GetBurnRate(GetWorld(), GetActorLocation());
	if (!bBurning || BurnRate == 1.f) return;
	// Thin air: the rest of the burning time runs faster.
	FTimerManager& Timers = GetWorldTimerManager();
	const float Remaining = Timers.GetTimerRemaining(BurnDurationTimerHandle) - (BurnRate - 1.f) * DeltaSeconds;
	if (BurnRate <= 0.f || Remaining <= 0.f)
	{
		StopBurning();
		return;
	}
	Timers.SetTimer(BurnDurationTimerHandle, this, &ADestructibleObject::StopBurning, Remaining, false);
}

void ADestructibleObject::ApplyBurnDamage()
{
	if (bDestroyed)
	{
		StopBurning();
		return;
	}

	FDamageParams Damage;
	Damage.DamageType = EGameDamageType::Fire;
	Damage.DamageAmount = BurnDamage;
	Damage.ImpactPoint = GetActorLocation();
	Damage.HitDirection = FVector::UpVector;
	Damage.DamageCauser = BurnCauser;

	ReceiveDamage(Damage);
}


void ADestructibleObject::BreakStaticMesh(
	const FVector& HitLocation,
	const FVector& HitDirection)
{
	if (!BrokenMesh)
	{
		return;
	}

	// Position exactly at the intact mesh before enabling rigid-body physics.
	// Disabled synchronization preserves the designer's independent offset.
	SynchronizeOneDestructionMesh(BrokenMesh);
	RememberDebrisHome(BrokenMesh, BrokenMeshHome);

	const bool bSimulatePhysics = ShouldSimulateBrokenStaticMesh();
	if (!bSimulatePhysics)
	{
		// Do not briefly start simulation or apply an impulse. Collision is
		// independent of simulation, so the fixed mesh can still block actors.
		BrokenMesh->SetSimulatePhysics(false);
	}
	BrokenMesh->SetVisibility(true);
	BrokenMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (!bSimulatePhysics)
	{
		return;
	}
	BrokenMesh->SetSimulatePhysics(true);

	const FVector ImpulseDirection = HitDirection.GetSafeNormal();

	BrokenMesh->AddImpulseAtLocation(
		ImpulseDirection * BreakImpulse,
		HitLocation
	);
}


void ADestructibleObject::BreakGeometryCollection(
	const FVector& HitLocation,
	const FVector& HitDirection,
	bool bPlayFractureAnimation)
{
	if (!IsValid(FracturedMesh) || !FracturedMesh->GetRestCollection())
	{
		UE_LOG(LogTemp, Warning, TEXT("Geometry Collection is not configured: %s"), *GetName());
		return;
	}

	// Align the collection's initial transform before Chaos simulates pieces.
	SynchronizeOneDestructionMesh(FracturedMesh);
	RememberDebrisHome(FracturedMesh, FracturedMeshHome);

	FracturedMesh->SetVisibility(true);
	FracturedMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FracturedMesh->SetEnableGravity(!bUseZeroGravityFracture);
	FracturedMesh->SetSimulatePhysics(true);

	FracturedMesh->ApplyExternalStrain(
		INDEX_NONE, HitLocation, FractureDamageRadius, 0, 1.f, FractureStrain);

	if (!bPlayFractureAnimation)
	{
		// Load restores the broken state, not the old particle transforms.
		// Gravity remains disabled in zero-gravity mode.
		return;
	}

	if (bUseZeroGravityFracture)
	{
		StartZeroGravityFracture(HitLocation);
	}
	else
	{
		const FVector Direction = HitDirection.GetSafeNormal();
		if (!Direction.IsNearlyZero())
		{
			FracturedMesh->AddImpulseAtLocation(
				Direction * FractureImpulseStrength, HitLocation);
		}
	}
}

void ADestructibleObject::StartZeroGravityFracture(const FVector& Origin)
{
	if (!IsValid(FracturedMesh)) return;

	GetWorldTimerManager().ClearTimer(FragmentStartTimerHandle);
	GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);

	FragmentSpreadOrigin = Origin;
	FragmentSpreadElapsed = 0.f;
	FragmentAngularAxis = FMath::VRand();
	FracturedMesh->SetEnableGravity(false);

	GetWorldTimerManager().SetTimer(
		FragmentStartTimerHandle, this,
		&ADestructibleObject::UpdateZeroGravityFracture,
		FMath::Max(0.01f, FragmentStartDelay), false);
}

void ADestructibleObject::ApplyFragmentLinearVelocity(const FVector& Origin, float Speed)
{
	if (!IsValid(FracturedMesh)) return;

	URadialVector* RadialField = NewObject<URadialVector>(this);
	RadialField->SetRadialVector(Speed, Origin);
	FracturedMesh->ApplyPhysicsField(
		true, EGeometryCollectionPhysicsTypeEnum::Chaos_LinearVelocity,
		nullptr, RadialField);
}

void ADestructibleObject::ApplyFragmentAngularVelocity(float Speed)
{
	if (!IsValid(FracturedMesh)) return;

	UUniformVector* AngularField = NewObject<UUniformVector>(this);
	AngularField->SetUniformVector(Speed, FragmentAngularAxis);
	FracturedMesh->ApplyPhysicsField(
		true, EGeometryCollectionPhysicsTypeEnum::Chaos_AngularVelocity,
		nullptr, AngularField);
}

void ADestructibleObject::UpdateZeroGravityFracture()
{
	if (!IsValid(FracturedMesh) || !bDestroyed || bBrokenMeshHidden)
	{
		GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);
		return;
	}

	const float Duration = FMath::Max(0.01f, FragmentSpreadDuration);
	const float Alpha = FMath::Clamp(FragmentSpreadElapsed / Duration, 0.f, 1.f);
	const float Ratio = FMath::Square(1.f - Alpha);

	ApplyFragmentLinearVelocity(FragmentSpreadOrigin, FragmentSpreadSpeed * Ratio);
	ApplyFragmentAngularVelocity(FragmentAngularSpeed * Ratio);

	if (Alpha >= 1.f)
	{
		StopZeroGravityFracture();
		return;
	}

	const float Interval = FMath::Max(0.01f, FragmentUpdateInterval);
	FragmentSpreadElapsed = FMath::Min(Duration, FragmentSpreadElapsed + Interval);
	GetWorldTimerManager().SetTimer(
		FragmentUpdateTimerHandle, this,
		&ADestructibleObject::UpdateZeroGravityFracture, Interval, false);
}

void ADestructibleObject::StopZeroGravityFracture()
{
	GetWorldTimerManager().ClearTimer(FragmentStartTimerHandle);
	GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);

	if (bFreezeFragmentsAfterSpread && bDestroyed && !bBrokenMeshHidden &&
		IsValid(FracturedMesh) && FracturedMesh->IsSimulatingPhysics())
	{
		ApplyFragmentLinearVelocity(FragmentSpreadOrigin, 0.f);
		ApplyFragmentAngularVelocity(0.f);
	}
}

void ADestructibleObject::RestoreDestructibleObject()
{
	GetWorldTimerManager().ClearTimer(FragmentStartTimerHandle);
	GetWorldTimerManager().ClearTimer(FragmentUpdateTimerHandle);
	GetWorldTimerManager().ClearTimer(HideBrokenMeshTimerHandle);
	StopBurning();
	SetLifeSpan(0.f);

	if (FracturedMesh)
	{
		FracturedMesh->SetVisibility(false);
		FracturedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		FracturedMesh->SetSimulatePhysics(false);
		// SetSimulatePhysics(false) leaves the pieces where they flew. Put them together for the next break.
		if (bDestroyed && FracturedMesh->GetRestCollection()) { FracturedMesh->ResetState(); }
	}
	if (BrokenMesh)
	{
		BrokenMesh->SetVisibility(false);
		BrokenMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BrokenMesh->SetSimulatePhysics(false);
	}

	CurrentHealth = MaxHealth;
	CurrentDurability = CurrentHealth;
	bDestroyed = false;
	bBrokenMeshHidden = false;
	RepairProgress = 0.f;
	ReturnDebrisHome(BrokenMesh, BrokenMeshHome);
	ReturnDebrisHome(FracturedMesh, FracturedMeshHome);
	// Physics is off; restore the authored mesh alignment for the next break.
	SynchronizeDestructionMeshTransforms();
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	if (IntactMesh)
	{
		IntactMesh->SetVisibility(true);
		IntactMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		IntactMesh->SetSimulatePhysics(false);
	}
}

void ADestructibleObject::RememberDebrisHome(USceneComponent* Mesh, TPair<TWeakObjectPtr<USceneComponent>, FTransform>& Home) const
{
	if (Mesh->GetAttachParent()) { Home = { Mesh->GetAttachParent(), Mesh->GetRelativeTransform() }; }
}

void ADestructibleObject::ReturnDebrisHome(USceneComponent* Mesh, const TPair<TWeakObjectPtr<USceneComponent>, FTransform>& Home) const
{
	if (!IsValid(Mesh) || Mesh->GetAttachParent() || !Home.Key.IsValid()) { return; }
	Mesh->AttachToComponent(Home.Key.Get(), FAttachmentTransformRules::KeepRelativeTransform);
	Mesh->SetRelativeTransform(Home.Value, false, nullptr, ETeleportType::TeleportPhysics);
}

#pragma region Repair
void ADestructibleObject::SetRepairable(bool bNewRepairable)
{
	bRepairable = bNewRepairable;
	URepairSubsystem* Repairs = GetWorld() ? GetWorld()->GetSubsystem<URepairSubsystem>() : nullptr;
	if (!Repairs) { return; }
	if (bRepairable) { Repairs->Register(this); }
	else { Repairs->Unregister(this); }
}

EDestructibleRepairState ADestructibleObject::GetRepairState() const
{
	if (!bRepairable || !bIsDestructible) { return EDestructibleRepairState::None; }
	if (bDestroyed)
	{
		return RepairSettings.bCanRepairDestroyed && !bDestroyActorAfterBreak ? EDestructibleRepairState::Destroyed : EDestructibleRepairState::None;
	}
	return RepairSettings.bCanRepairDamaged && HasRepairableDamage() ? EDestructibleRepairState::Damaged : EDestructibleRepairState::None;
}

bool ADestructibleObject::HasRepairableDamage() const
{
	return CurrentHealth < MaxHealth * RepairSettings.DamagedThreshold;
}

bool ADestructibleObject::CanRepairNow(FText& OutReason) const
{
	if (bBurning)
	{
		OutReason = FText::FromString(TEXT("\uBD88\uC744 \uBA3C\uC800 \uAEBC\uC57C \uD569\uB2C8\uB2E4"));
		return false;
	}
	return true;
}

namespace
{
	/** The box of the intact mesh around the location of the component, turned like the component. */
	bool GetRepairBody(const UStaticMeshComponent* Mesh, FTransform& OutTransform, FBox& OutBox)
	{
		if (!IsValid(Mesh) || !Mesh->GetStaticMesh()) { return false; }
		const FVector Scale = Mesh->GetComponentScale();
		const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
		OutBox = FBox(ForceInit);
		OutBox += Box.Min * Scale;
		OutBox += Box.Max * Scale;
		OutTransform = FTransform(Mesh->GetComponentQuat(), Mesh->GetComponentLocation());
		return true;
	}
}

FVector ADestructibleObject::GetRepairPoint(const FVector& ViewLocation) const
{
	FVector Point = GetActorLocation();
	FTransform Body;
	FBox Box;
	if (GetRepairBody(IntactMesh, Body, Box))
	{
		// The middle, but along a long object the part in front of the player.
		constexpr double Rim = 75.0;
		const FVector Room = (Box.GetExtent() - FVector(Rim)).ComponentMax(FVector::ZeroVector);
		const FVector Local = Body.InverseTransformPosition(ViewLocation) - Box.GetCenter();
		Point = Body.TransformPosition(Box.GetCenter() + FVector(FMath::Clamp(Local.X, -Room.X, Room.X),
			FMath::Clamp(Local.Y, -Room.Y, Room.Y), FMath::Clamp(Local.Z, -Room.Z, Room.Z)));
	}
	return Point + GetActorQuat().RotateVector(RepairSettings.RepairPointOffset);
}

bool ADestructibleObject::IsNearForRepair(const FVector& ViewLocation) const
{
	return FVector::DistSquared(GetRepairPoint(ViewLocation), ViewLocation) <= FMath::Square(double(RepairSettings.Reach));
}

bool ADestructibleObject::IsRepairBodyHit(const FVector& Start, const FVector& End) const
{
	FTransform Body;
	FBox Box;
	if (!GetRepairBody(IntactMesh, Body, Box)) { return false; }
	const FVector LocalStart = Body.InverseTransformPosition(Start);
	const FVector LocalEnd = Body.InverseTransformPosition(End);
	return Box.IsInside(LocalStart) || FMath::LineBoxIntersection(Box, LocalStart, LocalEnd, LocalEnd - LocalStart);
}

float ADestructibleObject::GetRepairViewRadius() const
{
	FTransform Body;
	FBox Box;
	return GetRepairBody(IntactMesh, Body, Box) ? float(Box.GetExtent().Size()) : 50.f;
}

bool ADestructibleObject::IsRepairSpaceOccupied() const
{
	FTransform Body;
	FBox Box;
	// A mesh that stayed is in nobody's way.
	if (!bDestroyed || !GetWorld() || ShouldKeepIntactMeshAfterBreak() || !GetRepairBody(IntactMesh, Body, Box)) { return false; }
	const FVector Extent = (Box.GetExtent() - FVector(3.0)).ComponentMax(FVector(1.0));
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Body.TransformPosition(Box.GetCenter()), Body.GetRotation(),
		FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllDynamicObjects), FCollisionShape::MakeBox(Extent),
		FCollisionQueryParams(SCENE_QUERY_STAT(RepairSpace), false, this));
	return Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap) { return Cast<APawn>(Overlap.GetActor()) != nullptr; });
}

const UStaticMeshComponent* ADestructibleObject::GetMissingRepairMesh() const
{
	return bDestroyed && IsValid(IntactMesh) && IntactMesh->GetStaticMesh() && !IntactMesh->GetVisibleFlag() ? IntactMesh : nullptr;
}

bool ADestructibleObject::CompleteRepair()
{
	const EDestructibleRepairState State = GetRepairState();
	if (State == EDestructibleRepairState::None || !HasAuthority()) { return false; }
	if (State == EDestructibleRepairState::Destroyed) { RestoreDestructibleObject(); }
	else
	{
		CurrentHealth = MaxHealth;
		CurrentDurability = CurrentHealth;
		HandleDamageRepaired();
	}
	RepairProgress = 0.f;
	ReceiveRepaired(State == EDestructibleRepairState::Destroyed);
	return true;
}
#pragma endregion

void ADestructibleObject::DrawDurabilityDebug(const FVector& ViewerLocation,
	float MaxDistance, float HeightOffset, float FontScale)
{
#if WITH_EDITOR && ENABLE_DRAW_DEBUG
	UWorld* World = GetWorld();
	if (!World || World->WorldType != EWorldType::PIE ||
		(IsHidden() && !bDestroyed))
	{
		return;
	}

	// Use the original object, not light attenuation/fire volumes or moving debris.
	// Keep the destroyed label at the object's original mesh position.
	FVector LabelLocation = GetActorLocation();
	if (IsValid(IntactMesh) && IntactMesh->GetStaticMesh())
	{
		LabelLocation = IntactMesh->Bounds.Origin;
		LabelLocation.Z += IntactMesh->Bounds.BoxExtent.Z;
	}
	LabelLocation.Z += HeightOffset;

	if (LabelLocation.ContainsNaN() || ViewerLocation.ContainsNaN() ||
		(MaxDistance > 0.f &&
			FVector::DistSquared(ViewerLocation, LabelLocation) > FMath::Square(static_cast<double>(MaxDistance))))
	{
		return;
	}

	// Read the same authoritative health used by ReceiveDamage and SaveGame.
	const float Maximum = GetMaximumDurability();
	const float Remaining = bDestroyed ? 0.f : GetRemainingDurability();
	const bool bValidRatio = FMath::IsFinite(Maximum) && Maximum > 0.f && FMath::IsFinite(Remaining);
	const float Ratio = bValidRatio ? FMath::Clamp(Remaining / Maximum, 0.f, 1.f) : 0.f;

	FColor Color = Ratio >= 0.7f ? FColor::Green :
		(Ratio >= 0.3f ? FColor::Yellow : FColor::Red);
	const TCHAR* Status = TEXT("");
	if (bDestroyed)
	{
		Color = FColor::Red;
		Status = TEXT(" | DESTROYED");
	}
	else if (!bIsDestructible)
	{
		Color = FColor(180, 180, 180);
		Status = TEXT(" | INDESTRUCTIBLE");
	}
	else if (!bValidRatio)
	{
		Color = FColor(180, 180, 180);
	}

	const FString Label = bValidRatio
		? FString::Printf(TEXT("HP: %.1f / %.1f (%.0f%%)%s"), Remaining, Maximum, Ratio * 100.f, Status)
		: FString::Printf(TEXT("HP: %.1f / %.1f (N/A)%s"), Remaining, Maximum, Status);

	// One-frame text: no persistent debug strings and no global flush on toggle-off.
	// TestBaseActor makes TextLocation a world-space offset from this actor.
	DrawDebugString(World, LabelLocation - GetActorLocation(), Label, this,
		Color, 0.f, true, FMath::Max(0.1f, FontScale));
#endif
}
