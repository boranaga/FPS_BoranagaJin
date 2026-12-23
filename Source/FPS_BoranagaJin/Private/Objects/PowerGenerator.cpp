#include "Objects/PowerGenerator.h"
#include "Objects/DestructibleElevator.h"
#include "Objects/DestructibleLight.h"
#include "Objects/EmergencyLight.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Engine/World.h"

APowerGenerator::APowerGenerator()
{
	PrimaryActorTick.bCanEverTick = false;
}

void APowerGenerator::BeginPlay()
{
	Super::BeginPlay();

	bIsPowered = bStartsPowered;
	WarnAboutInvalidLinks();
	ApplyPowerStateToLinkedActors();
	UpdateRunningSound();

	// Actor BeginPlay order is not defined. A light whose BeginPlay runs after
	// ours resets its own switch (bStartsEnabled), so send the state once more.
	DeferredSyncTimerHandle = GetWorldTimerManager().SetTimerForNextTick(
		this, &APowerGenerator::ApplyPowerStateToLinkedActors);
}

void APowerGenerator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld())
	{
		GetWorldTimerManager().ClearTimer(DeferredSyncTimerHandle);
	}
	if (ActiveRunningSound)
	{
		ActiveRunningSound->Stop();
		ActiveRunningSound = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void APowerGenerator::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	const bool bWasDestroyed = bDestroyed;
	Super::BreakObject(HitLocation, HitDirection);

	// Failure case 1: the generator was destroyed.
	if (!bWasDestroyed && bDestroyed)
	{
		SetGeneratorPowered(false);
	}
}

void APowerGenerator::SetGeneratorPowered(bool bPowered)
{
	if (bPowered && bDestroyed)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: a destroyed generator cannot be powered on."), *GetName());
		return;
	}

	const bool bChanged = bIsPowered != bPowered;
	bIsPowered = bPowered;

	// Cut main power and turn the emergency lights on in the same frame.
	ApplyPowerStateToLinkedActors();
	UpdateRunningSound();

	if (!bChanged || !HasActorBegunPlay())
	{
		return;
	}

	if (USoundBase* Sound = bIsPowered ? PowerOnSound.Get() : PowerLossSound.Get())
	{
		UGameplayStatics::PlaySoundAtLocation(GetWorld(), Sound, GetActorLocation());
	}
	OnPowerChanged.Broadcast(this, bIsPowered);
}

void APowerGenerator::ApplyPowerStateToLinkedActors()
{
	for (ADestructibleLight* Light : PoweredLights)
	{
		// An emergency light has its own battery and is driven by the list below.
		if (!IsValid(Light) || Light->IsA<AEmergencyLight>())
		{
			continue;
		}
		// Only the power supply changes: the light keeps its switch, health and
		// mesh, and comes back by itself when power returns.
		Light->SetExternalPowerAvailable(bIsPowered);
	}

	for (ADestructibleElevator* Elevator : PoweredElevators)
	{
		if (IsValid(Elevator)) Elevator->SetExternalPowerAvailable(bIsPowered);
	}

	for (AEmergencyLight* EmergencyLight : EmergencyLights)
	{
		if (!IsValid(EmergencyLight))
		{
			continue;
		}
		if (bIsPowered)
		{
			EmergencyLight->DeactivateEmergencyLight();
		}
		else
		{
			EmergencyLight->ActivateEmergencyLight();
		}
	}
}

void APowerGenerator::UpdateRunningSound()
{
	const bool bShouldPlay = bIsPowered && !bDestroyed && RunningLoopSound &&
		GetWorld() && HasActorBegunPlay();

	if (bShouldPlay)
	{
		if (!IsValid(ActiveRunningSound))
		{
			ActiveRunningSound = UGameplayStatics::SpawnSoundAttached(
				RunningLoopSound, GetRootComponent());
		}
		return;
	}

	if (IsValid(ActiveRunningSound))
	{
		ActiveRunningSound->Stop();
	}
	ActiveRunningSound = nullptr;
}

void APowerGenerator::OnAfterLoad()
{
	Super::OnAfterLoad();

	// bIsPowered is SaveGame. A destroyed generator is never powered.
	if (bDestroyed)
	{
		bIsPowered = false;
	}

	// Lights save their own power/switch flags, but re-sending is harmless and
	// makes the result independent of the order in which actors are loaded.
	// No sound or OnPowerChanged broadcast: this restores, it does not change.
	ApplyPowerStateToLinkedActors();
	UpdateRunningSound();
}

void APowerGenerator::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	// A repaired generator runs again: lights back on, emergency lights off.
	SetGeneratorPowered(true);
}

void APowerGenerator::WarnAboutInvalidLinks() const
{
	for (const ADestructibleLight* Light : PoweredLights)
	{
		if (IsValid(Light) && Light->IsA<AEmergencyLight>())
		{
			UE_LOG(LogTemp, Warning,
				TEXT("%s: %s is an EmergencyLight in PoweredLights and is ignored there. Put it in EmergencyLights."),
				*GetName(), *Light->GetName());
		}
	}
}

#if WITH_EDITOR
void APowerGenerator::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);

	if (PropertyChangedEvent.GetPropertyName() == GET_MEMBER_NAME_CHECKED(APowerGenerator, PoweredLights))
	{
		WarnAboutInvalidLinks();
	}
}
#endif
