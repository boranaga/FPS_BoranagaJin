#include "Objects/EmergencyLight.h"
#include "Components/SceneComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

AEmergencyLight::AEmergencyLight()
{
	// Tick only runs while the beacon rotates.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	// Off until a generator fails. Typical emergency colour.
	bStartsEnabled = false;
	bLightEnabled = false;
	LightColor = FLinearColor(1.f, 0.05f, 0.02f);
}

void AEmergencyLight::BeginPlay()
{
	Super::BeginPlay();

	// The base BeginPlay copies bStartsEnabled into the switch. A generator that
	// started unpowered may already have activated us before our BeginPlay.
	if (bEmergencyActive)
	{
		SetLightEnabled(true);
	}
	RefreshBeaconTick();
}

void AEmergencyLight::ActivateEmergencyLight()
{
	// Keep the request even when broken: a later RestoreDestructibleObject
	// brings the light back on while the generator is still down.
	const bool bWasActive = bEmergencyActive;
	bEmergencyActive = true;
	SetLightEnabled(true); // Ignored by the base while destroyed.
	RefreshBeaconTick();

	if (!bWasActive && !bDestroyed && ActivateSound && GetWorld() && HasActorBegunPlay())
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), ActivateSound, GetActorLocation());
	}
}

void AEmergencyLight::DeactivateEmergencyLight()
{
	bEmergencyActive = false;
	SetLightEnabled(false);
	RefreshBeaconTick();
}

void AEmergencyLight::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	RefreshBeaconTick();
}

void AEmergencyLight::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	// Super restores the stored switch (bLightEnabled); re-apply the emergency request.
	SetLightEnabled(bEmergencyActive);
	RefreshBeaconTick();
}

void AEmergencyLight::OnAfterLoad()
{
	Super::OnAfterLoad();
	// bLightEnabled and bEmergencyActive are both SaveGame. The generator's
	// OnAfterLoad re-applies its state too, so either load order ends the same.
	if (bEmergencyActive && !bDestroyed)
	{
		SetLightEnabled(true);
	}
	RefreshBeaconTick();
}

void AEmergencyLight::RefreshBeaconTick()
{
	const bool bShouldTick = bRotateLightWhenActive && bEmergencyActive && !bDestroyed;
	SetActorTickEnabled(bShouldTick);
	// Every change of the emergency state comes through here.
	RefreshSparks();
}

void AEmergencyLight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bRotateLightWhenActive || !bEmergencyActive || bDestroyed || !IsValid(LightRoot))
	{
		SetActorTickEnabled(false);
		return;
	}

	LightRoot->AddLocalRotation(FRotator(0.f, BeaconRotationSpeed * DeltaSeconds, 0.f));
}
