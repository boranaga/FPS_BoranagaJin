#include "Characters/Enemies/Environment/EnemyDisturbablePropComponent.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "TimerManager.h"

UEnemyDisturbablePropComponent::UEnemyDisturbablePropComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

UPrimitiveComponent* UEnemyDisturbablePropComponent::FindSimulatingPrimitive() const
{
	const AActor* Owner = GetOwner();
	if (!Owner) { return nullptr; }
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()); Root && Root->IsSimulatingPhysics())
	{
		return Root;
	}
	TArray<UPrimitiveComponent*> Primitives;
	Owner->GetComponents(Primitives);
	for (UPrimitiveComponent* Primitive : Primitives)
	{
		if (Primitive && Primitive->IsSimulatingPhysics()) { return Primitive; }
	}
	return nullptr;
}

void UEnemyDisturbablePropComponent::QueryEnemyOffers(const AActor* Requester, TArray<FEnemyEnvironmentOffer>& OutOffers) const
{
	const UWorld* World = GetWorld();
	if (bBlocked || !World || World->GetTimeSeconds() - LastDisturbTime < Cooldown) { return; }
	const UPrimitiveComponent* Primitive = FindSimulatingPrimitive();
	if (!Primitive) { return; } // a prop that cannot really move makes no real sound

	FEnemyEnvironmentOffer Offer;
	Offer.Target = GetOwner();
	Offer.Action = EEnemyEnvironmentAction::DisturbProp;
	const FVector Location = Primitive->GetComponentLocation();
	const FVector From = Requester ? Requester->GetActorLocation() : Location;
	Offer.InteractionLocation = FVector(Location.X, Location.Y, From.Z) + (From - Location).GetSafeNormal2D() * 90.f;
	Offer.BaseBenefit01 = 0.5f;
	OutOffers.Add(Offer);
}

bool UEnemyDisturbablePropComponent::TryExecuteEnemyAction(AActor* Requester, int32 PlanId, EEnemyEnvironmentAction Action)
{
	UWorld* World = GetWorld();
	UPrimitiveComponent* Primitive = FindSimulatingPrimitive();
	if (Action != EEnemyEnvironmentAction::DisturbProp || !World || !Primitive || bBlocked) { return false; }

	FVector Push = Requester ? (Primitive->GetComponentLocation() - Requester->GetActorLocation()).GetSafeNormal2D() : FVector::ForwardVector;
	if (Push.IsNearlyZero()) { Push = FVector::ForwardVector; }
	Primitive->AddImpulse((Push + FVector(0.f, 0.f, 0.3f)).GetSafeNormal() * ImpulseSpeed, NAME_None, true);

	LastDisturbTime = World->GetTimeSeconds();
	LastRequester = Requester;
	if (DisturbSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, DisturbSound, Primitive->GetComponentLocation());
	}
	World->GetTimerManager().SetTimer(NoiseTimerHandle, this, &UEnemyDisturbablePropComponent::ReportNoise,
		FMath::Max(0.01f, NoiseDelay), false);
	return true;
}

void UEnemyDisturbablePropComponent::ReportNoise()
{
	const UPrimitiveComponent* Primitive = FindSimulatingPrimitive();
	const FVector Location = Primitive ? Primitive->GetComponentLocation()
		: (GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector);
	// Where the prop actually is now, never an invented location.
	UAISense_Hearing::ReportNoiseEvent(this, Location, NoiseLoudness, LastRequester.Get(), NoiseRange, TEXT("EnemyProp"));
}
