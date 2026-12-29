#include "Objects/AutomaticDoor.h"

#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Interface/DamageInterface.h"
#include "TimerManager.h"

AAutomaticDoor::AAutomaticDoor()
{
	DoorOpenType = EDoorOpenType::Slide;
	bEnableInteractionVolume = false;

	Sensor = CreateDefaultSubobject<UBoxComponent>(TEXT("Sensor"));
	Sensor->SetupAttachment(SceneRoot);
	Sensor->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	Sensor->SetBoxExtent(FVector(250.f, 100.f, 110.f));
	Sensor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	// No query of the game looks for this type, so blasts and traces do not take the large box for the door.
	Sensor->SetCollisionObjectType(ECC_Vehicle);
	Sensor->SetCollisionResponseToAllChannels(ECR_Ignore);
	Sensor->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Sensor->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Overlap); // Player
	Sensor->SetGenerateOverlapEvents(true);
	Sensor->SetCanEverAffectNavigation(false);
}

void AAutomaticDoor::OnConstruction(const FTransform& Transform)
{
	bEnableInteractionVolume = false; // A Blueprint made from another door may still have it on.
	Super::OnConstruction(Transform);
	FitSensor();
}

void AAutomaticDoor::BeginPlay()
{
	bEnableInteractionVolume = false;
	FitSensor(); // Super may move the door to its open pose.
	Super::BeginPlay();

	Sensor->OnComponentBeginOverlap.AddUniqueDynamic(this, &AAutomaticDoor::HandleSensorBeginOverlap);
	// Someone may already stand here, or the door starts open. Otherwise this ends after one look.
	StartSensing();
}

void AAutomaticDoor::FitSensor()
{
	FBox DoorBox, FrameBox;
	if (!bAutoFitSensor || !IsValid(Sensor) || !GetPanelBoxes(DoorBox, FrameBox)) { return; }

	const FVector Scale = SceneRoot->GetComponentScale().GetAbs().ComponentMax(FVector(0.01));
	const FVector Size = DoorBox.GetSize() * Scale;
	const int32 Thin = Size.X <= Size.Y ? 0 : 1;
	FVector Extent = DoorBox.GetExtent();
	Extent[Thin] += SensorDistance / Scale[Thin];
	Extent[1 - Thin] += SensorSideMargin / Scale[1 - Thin];
	Sensor->SetRelativeLocationAndRotation(DoorBox.GetCenter(), FRotator::ZeroRotator);
	Sensor->SetRelativeScale3D(FVector::OneVector);
	Sensor->SetBoxExtent(Extent);
}

void AAutomaticDoor::SetSensorEnabled(bool bEnabled)
{
	if (bSensorEnabled == bEnabled) { return; }
	bSensorEnabled = bEnabled;
	if (bEnabled) { StartSensing(); }
}

bool AAutomaticDoor::CanBeSensed(const AActor* Actor)
{
	const IDamageableInterface* Damageable = Cast<IDamageableInterface>(Actor);
	return IsValid(Actor) && Actor->IsA<APawn>() && !(Damageable && Damageable->IsDead());
}

bool AAutomaticDoor::OpensByItselfFor(const AActor* Actor) const
{
	return bSensorEnabled && !bEmergencyLocked && !bDestroyed && CanBeSensed(Actor);
}

AActor* AAutomaticDoor::FindSensedActor() const
{
	for (const FOverlapInfo& Overlap : Sensor->GetOverlapInfos())
	{
		const UPrimitiveComponent* Component = Overlap.OverlapInfo.GetComponent();
		AActor* Actor = Component ? Component->GetOwner() : nullptr;
		if (CanBeSensed(Actor)) { return Actor; }
	}
	return nullptr;
}

void AAutomaticDoor::HandleSensorBeginOverlap(UPrimitiveComponent*, AActor* OtherActor, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	if (!CanBeSensed(OtherActor)) { return; }
	StartSensing();
	UpdateSensor(); // Do not wait for the timer.
}

void AAutomaticDoor::StartSensing()
{
	if (!bSensorEnabled || bDestroyed || !GetWorld() || !HasAuthority() || !HasActorBegunPlay()) { return; }
	FTimerManager& Timers = GetWorldTimerManager();
	if (Timers.IsTimerActive(SensorTimer)) { return; }
	LastSensedTime = GetWorld()->GetTimeSeconds();
	Timers.SetTimer(SensorTimer, this, &AAutomaticDoor::UpdateSensor, 0.2f, true);
}

void AAutomaticDoor::UpdateSensor()
{
	if (!bSensorEnabled || bDestroyed)
	{
		GetWorldTimerManager().ClearTimer(SensorTimer);
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	AActor* Sensed = FindSensedActor();
	if (Sensed && !bEmergencyLocked)
	{
		LastSensedTime = Now;
		// The opener makes the noise of the door, so Enemies hear the player come through (and not each other).
		if (!bIsOpen) { SetDoorOpenBy(true, Sensed); }
	}
	else if (bIsOpen && !bIsMoving && Now - LastSensedTime >= AutoCloseDelay)
	{
		SetDoorOpen(false);
	}
	else if (!Sensed && !bIsOpen && !bIsMoving)
	{
		GetWorldTimerManager().ClearTimer(SensorTimer);
	}
}

void AAutomaticDoor::SetDoorOpen(bool bOpen)
{
	const bool bWasOpen = bIsOpen;
	Super::SetDoorOpen(bOpen);
	if (!bWasOpen && bIsOpen)
	{
		// Also a door that something else opened closes again.
		StartSensing();
		if (UWorld* World = GetWorld()) { LastSensedTime = World->GetTimeSeconds(); }
	}
}

void AAutomaticDoor::RequestEmergencyClosure(bool bLockPermanently)
{
	// A room asks again and again until its doors are closed. Without a lock the door would open at once for whoever
	// stands here, over and over. It closes by itself when they are gone.
	if (!bLockPermanently && bSensorEnabled && !bEmergencyLocked && !bDestroyed && FindSensedActor()) { return; }
	Super::RequestEmergencyClosure(bLockPermanently);
}

void AAutomaticDoor::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	StartSensing();
}

void AAutomaticDoor::OnAfterLoad()
{
	bEnableInteractionVolume = false;
	Super::OnAfterLoad();
	StartSensing();
}

FBox AAutomaticDoor::GetComponentsBoundingBox(bool bNonColliding, bool bIncludeFromChildActors) const
{
	FBox Box(ForceInit);
	ForEachComponent<UPrimitiveComponent>(bIncludeFromChildActors, [&](const UPrimitiveComponent* Component)
	{
		if (Component != Sensor && Component->IsRegistered() && (bNonColliding || Component->IsCollisionEnabled()))
		{
			Box += Component->Bounds.GetBox();
		}
	});
	return Box;
}
