#include "Objects/PowerGenerator.h"
#include "Objects/DestructibleElectricWire.h"
#include "Objects/DestructibleElevator.h"
#include "Objects/DestructibleLight.h"
#include "Objects/EmergencyLight.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Objects/TemperatureRegulator.h"
#include "Components/AudioComponent.h"
#include "Components/ChildActorComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "Engine/World.h"

APowerGenerator::APowerGenerator()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(5.f, 1, 15.f, 3);
	PrimaryActorTick.bCanEverTick = false;

	ControlPanel = CreateDefaultSubobject<UChildActorComponent>(TEXT("ControlPanel"));
	ControlPanel->SetupAttachment(SceneRoot);
	ControlPanel->SetUsingAbsoluteScale(true);
	// On the front of BP_PowerGenerator, low enough for the units that hang high.
	ControlPanel->SetRelativeLocation(FVector(34.f, 45.f, -45.f));
	ControlPanel->SetChildActorClass(APowerSwitchPanel::StaticClass());
}

void APowerGenerator::BeginPlay()
{
	Super::BeginPlay();

	bIsPowered = bStartsPowered;
	// Picks up lights assigned to a room after the editor sync ran.
	AddLightsFromRooms(nullptr, nullptr);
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

	for (ATemperatureRegulator* Regulator : PoweredTemperatureRegulators)
	{
		if (IsValid(Regulator)) Regulator->SetExternalPowerAvailable(bIsPowered);
	}

	for (ADestructibleElectricWire* Wire : PoweredElectricWires)
	{
		if (IsValid(Wire)) Wire->SetExternalPowerAvailable(bIsPowered);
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

	PowerSwitchStateChanged.Broadcast();
}

EPowerSwitchState APowerGenerator::GetPowerSwitchState() const
{
	if (bDestroyed) { return EPowerSwitchState::Broken; }
	return bIsPowered ? EPowerSwitchState::On : EPowerSwitchState::Off;
}

bool APowerGenerator::PowersTemperatureRegulator(const ATemperatureRegulator* Regulator) const
{
	return PoweredTemperatureRegulators.Contains(Regulator);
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

int32 APowerGenerator::AddLightsFromRooms(TArray<TObjectPtr<ADestructibleLight>>* OutAddedLights,
	TArray<TObjectPtr<AEmergencyLight>>* OutAddedEmergencyLights)
{
	int32 Added = 0;
	auto AddEmergency = [&](AEmergencyLight* Light)
	{
		if (!IsValid(Light) || EmergencyLights.Contains(Light)) return;
		EmergencyLights.Add(Light);
		if (OutAddedEmergencyLights) OutAddedEmergencyLights->Add(Light);
		++Added;
	};
	for (const ARoom* Room : PoweredRooms)
	{
		if (!IsValid(Room)) continue;
		for (ADestructibleLight* Light : Room->GetRoomLights())
		{
			if (!IsValid(Light)) continue;
			// An emergency light in the wrong room list still belongs in EmergencyLights.
			if (AEmergencyLight* Emergency = Cast<AEmergencyLight>(Light)) { AddEmergency(Emergency); continue; }
			if (PoweredLights.Contains(Light)) continue;
			PoweredLights.Add(Light);
			if (OutAddedLights) OutAddedLights->Add(Light);
			++Added;
		}
		for (AEmergencyLight* Light : Room->GetEmergencyLights()) AddEmergency(Light);
	}
	return Added;
}

#if WITH_EDITOR
void APowerGenerator::SyncLightsFromRooms()
{
	for (const TObjectPtr<ADestructibleLight>& Light : LightsAddedFromRooms) PoweredLights.Remove(Light);
	for (const TObjectPtr<AEmergencyLight>& Light : EmergencyLightsAddedFromRooms) EmergencyLights.Remove(Light);
	LightsAddedFromRooms.Reset();
	EmergencyLightsAddedFromRooms.Reset();
	PoweredLights.RemoveAll([](const TObjectPtr<ADestructibleLight>& E) { return !IsValid(E); });
	EmergencyLights.RemoveAll([](const TObjectPtr<AEmergencyLight>& E) { return !IsValid(E); });

	AddLightsFromRooms(&LightsAddedFromRooms, &EmergencyLightsAddedFromRooms);
	UE_LOG(LogTemp, Log, TEXT("[PowerGenerator] %s: %d rooms -> %d lights, %d emergency lights from rooms (total %d/%d)."),
		*GetName(), PoweredRooms.Num(), LightsAddedFromRooms.Num(), EmergencyLightsAddedFromRooms.Num(),
		PoweredLights.Num(), EmergencyLights.Num());
}
#endif

void APowerGenerator::AssignLightsFromRooms()
{
#if WITH_EDITOR
	UWorld* World = GetWorld();
	if (!World || World->IsGameWorld() || !GetLevel())
	{
		UE_LOG(LogTemp, Warning, TEXT("[PowerGenerator] %s: Assign Lights From Rooms works only on a placed generator in the editor."), *GetName());
		return;
	}
	Modify();
	SyncLightsFromRooms();
	PostEditChange();
	MarkPackageDirty();
#endif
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

	const FName MemberName = PropertyChangedEvent.GetMemberPropertyName();
	if (MemberName == GET_MEMBER_NAME_CHECKED(APowerGenerator, PoweredRooms))
	{
		// Registering or removing a room updates the light lists right away.
		// The editor already recorded this object for undo before the change.
		SyncLightsFromRooms();
	}
	if (MemberName == GET_MEMBER_NAME_CHECKED(APowerGenerator, PoweredLights))
	{
		WarnAboutInvalidLinks();
	}
}
#endif
