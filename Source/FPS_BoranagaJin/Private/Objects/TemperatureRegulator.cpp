#include "Objects/TemperatureRegulator.h"

#include "Components/AudioComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Objects/PowerGenerator.h"
#include "Objects/PowerSwitchPanel.h"
#include "Objects/Room.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

ATemperatureRegulator::ATemperatureRegulator()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(4.f, 1, 8.f, 2);
	PrimaryActorTick.bCanEverTick = false;
	StatusLamp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("StatusLamp"));
	StatusLamp->SetupAttachment(IntactMesh);
	StatusLamp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	StatusLamp->SetCanEverAffectNavigation(false);
	StatusLamp->SetCastShadow(false);

	ControlPanel = CreateDefaultSubobject<UChildActorComponent>(TEXT("ControlPanel"));
	ControlPanel->SetupAttachment(SceneRoot);
	ControlPanel->SetUsingAbsoluteScale(true);
	// On the front of BP_TemperatureRegulator, beside the lamp.
	ControlPanel->SetRelativeLocationAndRotation(FVector(-45.f, 27.5f, 118.f), FRotator(0.f, 90.f, 0.f));
	ControlPanel->SetChildActorClass(APowerSwitchPanel::StaticClass());
}

void ATemperatureRegulator::BeginPlay()
{
	Super::BeginPlay();
	bSwitchedOn = bStartsSwitchedOn;
	ApplyOperatingState();
	// The generator may send its state after this. The check of the links also needs every actor in place.
	StartupTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ATemperatureRegulator::FinishStartup);
}

void ATemperatureRegulator::FinishStartup()
{
	ApplyOperatingState();
	WarnAboutInvalidLinks();
}

void ATemperatureRegulator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetWorld()) { GetWorldTimerManager().ClearTimer(StartupTimer); }
	for (ARoom* Room : ControlledRooms) { if (IsValid(Room)) { Room->RemoveTemperatureControl(this); } }
	if (IsValid(ActiveRunningSound)) { ActiveRunningSound->Stop(); }
	ActiveRunningSound = nullptr;
	Super::EndPlay(EndPlayReason);
}

void ATemperatureRegulator::SetExternalPowerAvailable(bool bAvailable)
{
	const bool bWasOperating = IsOperating();
	bHasExternalPower = bAvailable;
	HandleStateChange(bWasOperating);
}

void ATemperatureRegulator::SetSwitchedOn(bool bOn)
{
	const bool bWasOperating = IsOperating();
	bSwitchedOn = bOn;
	HandleStateChange(bWasOperating);
}

EPowerSwitchState ATemperatureRegulator::GetPowerSwitchState() const
{
	if (bDestroyed) { return EPowerSwitchState::Broken; }
	if (!bHasExternalPower) { return EPowerSwitchState::NoPower; }
	return bSwitchedOn ? EPowerSwitchState::On : EPowerSwitchState::Off;
}

void ATemperatureRegulator::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	const bool bWasOperating = IsOperating();
	Super::BreakObject(HitLocation, HitDirection);
	HandleStateChange(bWasOperating);
}

void ATemperatureRegulator::RestoreDestructibleObject()
{
	const bool bWasOperating = IsOperating();
	Super::RestoreDestructibleObject();
	// A repaired wreck runs again, like the generator.
	bSwitchedOn = true;
	HandleStateChange(bWasOperating);
}

void ATemperatureRegulator::OnAfterLoad()
{
	Super::OnAfterLoad();
	// A restored machine does not go through BreakObject. No sound and no event: this restores, it does not change.
	ApplyOperatingState();
}

void ATemperatureRegulator::HandleStateChange(bool bWasOperating)
{
	if (!HasActorBegunPlay()) { return; }
	ApplyOperatingState();
	if (bWasOperating == IsOperating()) { return; }
	if (USoundBase* Sound = IsOperating() ? StartSound : StopSound) { UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation()); }
	OnOperatingChanged.Broadcast(this, IsOperating());
}

void ATemperatureRegulator::ApplyOperatingState()
{
	const bool bOperating = IsOperating();
	for (ARoom* Room : ControlledRooms) { if (IsValid(Room)) { Room->SetTemperatureControl(this, bOperating); } }

	StatusLamp->SetVisibility(!bDestroyed);
	if (UMaterialInterface* Material = bOperating ? LampOnMaterial : LampOffMaterial) { StatusLamp->SetMaterial(0, Material); }

	if (bOperating && RunningLoopSound && GetWorld() && HasActorBegunPlay())
	{
		if (!IsValid(ActiveRunningSound)) { ActiveRunningSound = UGameplayStatics::SpawnSoundAttached(RunningLoopSound, GetRootComponent()); }
	}
	else
	{
		if (IsValid(ActiveRunningSound)) { ActiveRunningSound->Stop(); }
		ActiveRunningSound = nullptr;
	}
	PowerSwitchStateChanged.Broadcast();
}

void ATemperatureRegulator::WarnAboutInvalidLinks() const
{
	int32 Rooms = 0;
	for (const ARoom* Room : ControlledRooms)
	{
		if (!IsValid(Room)) { continue; }
		++Rooms;
		if (!Room->IsTemperatureEnabled()) { UE_LOG(LogTemp, Warning, TEXT("[Temperature] %s: the temperature of %s is turned off."), *GetName(), *Room->GetName()); }
	}
	if (Rooms == 0) { UE_LOG(LogTemp, Warning, TEXT("[Temperature] %s has no ControlledRooms."), *GetName()); }

	int32 Generators = 0;
	for (TActorIterator<APowerGenerator> It(GetWorld()); It; ++It) { Generators += It->PowersTemperatureRegulator(this) ? 1 : 0; }
	if (Generators == 0) { UE_LOG(LogTemp, Warning, TEXT("[Temperature] %s is in no PoweredTemperatureRegulators list, so it always has power."), *GetName()); }
	else if (Generators > 1) { UE_LOG(LogTemp, Warning, TEXT("[Temperature] %s is powered by %d generators. The last one that changes wins."), *GetName(), Generators); }
}
