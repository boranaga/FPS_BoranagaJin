#include "Items/ItemCarryBodyComponent.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Engine/World.h"
#include "Items/ItemPickUp.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Sound/SoundBase.h"

namespace ItemCarryBody
{
	constexpr float Mass = 5.f;
	/** Thinner items, such as key cards, would slip through the floor. */
	constexpr float MinHalfSize = 1.5f;
	constexpr float LiftStep = 1.f;
	/** Movement within RestInterval that still counts as lying still. */
	constexpr float RestInterval = 0.5f;
	constexpr float RestDistance = 1.f;
	constexpr float RestDegrees = 2.f;
	/** A longer fall leaves the level. */
	constexpr float MaxFall = 10000.f;
	constexpr double NoiseInterval = 0.5;
}

UItemCarryBodyComponent::UItemCarryBodyComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;

	SetMobility(EComponentMobility::Movable);
	SetHiddenInGame(true);
	SetCanEverAffectNavigation(false);
	SetGenerateOverlapEvents(false);
	CanCharacterStepUpOn = ECB_No;
	SetCollisionObjectType(ECC_PhysicsBody);
	SetSolid(true);
	SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	BodyInstance.bUseCCD = true;
	BodyInstance.bNotifyRigidBodyCollision = true;
	BodyInstance.SetMassOverride(ItemCarryBody::Mass);
	BodyInstance.AngularDamping = 2.f;
	BodyInstance.bStartAwake = true;
}

void UItemCarryBodyComponent::SetSolid(bool bNewSolid)
{
	bSolid = bNewSolid;
	// Only the level and its furniture. Characters, shots, traces and other pickups pass.
	SetCollisionResponseToAllChannels(ECR_Ignore);
	if (!bSolid) { return; }
	SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	SetCollisionResponseToChannel(ECC_Destructible, ECR_Block);
}

UItemCarryBodyComponent* UItemCarryBodyComponent::Start(AItemPickUp& Pickup, const FItemCarrySettings& InSettings, ACharacterPlayer* InCarrier)
{
	USceneComponent* Root = Pickup.GetRootComponent();
	if (!Root || Root->Mobility != EComponentMobility::Movable || !Pickup.GetWorld()) { return nullptr; }

	UItemCarryBodyComponent* Body = Pickup.GetCarryBody();
	if (!Body)
	{
		// A thrown stick may ride on a door or a lift.
		Pickup.DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
		const FBox Box = Pickup.GetItemBox();
		const FTransform ActorTransform(Pickup.GetActorQuat(), Pickup.GetActorLocation());

		Body = NewObject<UItemCarryBodyComponent>(&Pickup, NAME_None, RF_Transient);
		Body->Center = Box.GetCenter();
		Body->StartTransform = Pickup.GetActorTransform();
		Body->InitBoxExtent(Box.GetExtent().ComponentMax(FVector(ItemCarryBody::MinHalfSize)));
		// Not attached: a simulated body moves on its own and the actor follows.
		Body->SetWorldLocationAndRotation(ActorTransform.TransformPosition(Body->Center), ActorTransform.GetRotation());

		// Items often lie a little inside the floor. Lift them out, at most by their own height, so nothing pushes them away.
		const FVector Location = Body->GetComponentLocation();
		const float MaxLift = Body->GetUnscaledBoxExtent().Size() * 2.f + 2.f;
		float Lift = 0.f;
		while (Lift <= MaxLift && Body->IsBlockedAt(Location + FVector(0.f, 0.f, Lift))) { Lift += ItemCarryBody::LiftStep; }
		if (Lift <= MaxLift) { Body->SetWorldLocation(Location + FVector(0.f, 0.f, Lift)); }
		else { Body->SetSolid(false); }

		// Its own movement would work against the body.
		Body->bActorTicked = Pickup.IsActorTickEnabled();
		Pickup.SetActorTickEnabled(false);
		Pickup.AddInstanceComponent(Body);
		Body->OnComponentHit.AddDynamic(Body, &UItemCarryBodyComponent::HandleImpact);
		Body->RegisterComponent();
		Body->SetSimulatePhysics(true);
	}

	Body->Settings = InSettings;
	Body->Carrier = InCarrier;
	Body->bHeld = true;
	Body->bHasGrabYaw = false;
	Body->StuckTime = 0.f;
	Body->Target = Body->GetComponentLocation();
	Body->TargetVelocity = FVector::ZeroVector;
	Body->GrabRotation = Body->GetComponentQuat();
	Body->SetEnableGravity(false);
	Body->WakeAllRigidBodies();
	return Body;
}

void UItemCarryBodyComponent::OnUnregister()
{
	// The pickup was picked up, destroyed or returned to its pool.
	if (AActor* Owner = GetOwner(); bActorTicked && IsValid(Owner) && !Owner->IsActorBeingDestroyed()) { Owner->SetActorTickEnabled(true); }
	bActorTicked = false;
	Super::OnUnregister();
}

bool UItemCarryBodyComponent::IsBlockedAt(const FVector& Location) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ItemCarryBody), false, GetOwner());
	FCollisionResponseParams Response(ECR_Ignore);
	for (const ECollisionChannel Channel : { ECC_WorldStatic, ECC_WorldDynamic, ECC_PhysicsBody, ECC_Destructible })
	{
		Response.CollisionResponse.SetResponse(Channel, ECR_Block);
	}
	// A little smaller, so lying on a surface is not being inside it.
	const FVector Extent = (GetUnscaledBoxExtent() - FVector(0.5f)).ComponentMax(FVector(0.5f));
	return GetWorld() && GetWorld()->OverlapBlockingTestByChannel(Location, GetComponentQuat(), ECC_PhysicsBody, FCollisionShape::MakeBox(Extent), Params, Response);
}

void UItemCarryBodyComponent::SetTarget(const FVector& Location, float ViewYaw, const FVector& CarrierVelocity)
{
	if (!bHasGrabYaw)
	{
		bHasGrabYaw = true;
		GrabYaw = ViewYaw;
	}
	Target = Location;
	TargetYaw = ViewYaw;
	TargetVelocity = CarrierVelocity;
}

void UItemCarryBodyComponent::Release()
{
	if (!bHeld) { return; }
	bHeld = false;
	// Never left the surface it lay in.
	if (!bSolid) { ReturnToStart(); return; }

	SetPhysicsLinearVelocity(GetPhysicsLinearVelocity().GetClampedToMaxSize(Settings.MaxReleaseSpeed));
	SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	SetEnableGravity(true);
	WakeAllRigidBodies();
	LastVelocity = GetPhysicsLinearVelocity();
	RestLocation = GetComponentLocation();
	RestRotation = GetComponentQuat();
	RestTime = 0.f;
}

void UItemCarryBodyComponent::Finish()
{
	if (IsBeingDestroyed()) { return; }
	bHeld = false;
	DestroyComponent();
}

void UItemCarryBodyComponent::ReturnToStart()
{
	GetOwner()->SetActorTransform(StartTransform, false, nullptr, ETeleportType::TeleportPhysics);
	Finish();
}

void UItemCarryBodyComponent::MoveActor()
{
	const FQuat Rotation = GetComponentQuat();
	GetOwner()->SetActorLocationAndRotation(GetComponentLocation() - Rotation.RotateVector(Center), Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void UItemCarryBodyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const AItemPickUp* Pickup = Cast<AItemPickUp>(GetOwner());
	if (!Pickup || Pickup->IsDead())
	{
		Finish();
		return;
	}

	MoveActor();
	if (!bHeld)
	{
		LastVelocity = GetPhysicsLinearVelocity();
		UpdateRest(DeltaTime);
		return;
	}

	if (!bSolid && !IsBlockedAt(GetComponentLocation())) { SetSolid(true); }

	const FVector Gap = Target - GetComponentLocation();
	StuckTime = !bSolid || Gap.SizeSquared() > FMath::Square(Settings.BreakDistance) ? StuckTime + DeltaTime : 0.f;
	// A long frame must not overshoot.
	const float Rate = FMath::Min(Settings.FollowRate, 0.8f / FMath::Max(DeltaTime, UE_KINDA_SMALL_NUMBER));
	SetPhysicsLinearVelocity(TargetVelocity + (Gap * Rate).GetClampedToMaxSize(Settings.MaxFollowSpeed));

	FQuat Turn = FQuat(FVector::UpVector, FMath::DegreesToRadians(FRotator::NormalizeAxis(TargetYaw - GrabYaw))) * GrabRotation * GetComponentQuat().Inverse();
	Turn.EnforceShortestArcWith(FQuat::Identity);
	SetPhysicsAngularVelocityInRadians(Turn.ToRotationVector() * Rate);
}

void UItemCarryBodyComponent::UpdateRest(float DeltaTime)
{
	const FVector Location = GetComponentLocation();
	if (StartTransform.GetLocation().Z - Location.Z > ItemCarryBody::MaxFall)
	{
		// A key card must not be lost below the level.
		ReturnToStart();
		return;
	}

	RestTime += DeltaTime;
	if (RestTime < ItemCarryBody::RestInterval) { return; }
	const bool bResting = FVector::Dist(Location, RestLocation) < ItemCarryBody::RestDistance &&
		FMath::RadiansToDegrees(GetComponentQuat().AngularDistance(RestRotation)) < ItemCarryBody::RestDegrees;
	if (bResting)
	{
		Finish();
		return;
	}
	RestLocation = Location;
	RestRotation = GetComponentQuat();
	RestTime = 0.f;
}

void UItemCarryBodyComponent::HandleImpact(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, FVector NormalImpulse, const FHitResult& Hit)
{
	UWorld* World = GetWorld();
	if (bHeld || !World || World->GetTimeSeconds() - LastNoiseTime < ItemCarryBody::NoiseInterval) { return; }
	// The velocity before the impact: the solver has changed the current one already.
	if (FMath::Abs(FVector::DotProduct(LastVelocity, Hit.ImpactNormal)) < Settings.NoiseImpactSpeed) { return; }

	LastNoiseTime = World->GetTimeSeconds();
	if (Settings.ImpactSound) { UGameplayStatics::PlaySoundAtLocation(this, Settings.ImpactSound, GetComponentLocation(), Settings.ImpactVolume); }
	if (Settings.NoiseRange > 0.f && Carrier.IsValid())
	{
		// An ordinary noise: Enemies come and look.
		UAISense_Hearing::ReportNoiseEvent(this, GetComponentLocation(), 1.f, Carrier.Get(), Settings.NoiseRange, TEXT("ItemDrop"));
	}
}
