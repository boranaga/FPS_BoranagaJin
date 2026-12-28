#include "Objects/ElevatorLandingDoor.h"

#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Objects/DestructibleElevator.h"
#include "UObject/ConstructorHelpers.h"

AElevatorLandingDoor::AElevatorLandingDoor()
{
	DoorOpenType = EDoorOpenType::Slide;
	SlideOffset = FVector(0.f, -114.f, 0.f);
	MaxHealth = 200.f;
	bAllowEnemyBreach = false;
	// The way out must not burn down.
	bCanBurn = false;

	// Placeholder until a mesh is set in Blueprint.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	IntactMesh->SetStaticMesh(Cube.Object);
	IntactMesh->SetRelativeLocation(FVector(0.f, 0.f, 107.5f));
	IntactMesh->SetRelativeScale3D(FVector(0.05f, 1.15f, 2.15f));

	// Here the box only measures the doorway (obstruction and escape checks). The door mesh takes the trace.
	bEnableInteractionVolume = false;
	InteractionVolume->SetRelativeLocation(FVector(0.f, 0.f, 107.5f));
	InteractionVolume->SetBoxExtent(FVector(4.f, 50.f, 107.5f));

	// Toward the shaft, the only side from which the door can be used.
	DefaultDoorInteractionPoint->SetRelativeLocation(FVector(-8.f, 0.f, 90.f));

	HallPanel = CreateDefaultSubobject<UArrowComponent>(TEXT("HallPanel"));
	HallPanel->SetupAttachment(SceneRoot);
	HallPanel->SetRelativeLocation(FVector(15.f, 80.f, 110.f));
}

void AElevatorLandingDoor::SetElevator(ADestructibleElevator* InElevator, int32 InFloor)
{
	Elevator = InElevator;
	FloorIndex = InFloor;
}

void AElevatorLandingDoor::DriveByElevator(bool bOpen)
{
	TGuardValue<bool> Allow(bAllowMove, true);
	SetDoorOpen(bOpen);
}

void AElevatorLandingDoor::SetDoorOpen(bool bOpen)
{
	if (bAllowMove) Super::SetDoorOpen(bOpen);
}

bool AElevatorLandingDoor::IsSettled(bool bOpen) const
{
	if (bDestroyed) return true;
	return !bIsMoving && (bIsOpen == bOpen || (bOpen && bEmergencyLocked));
}

FBox AElevatorLandingDoor::GetDoorwayBounds() const
{
	return InteractionVolume->CalcBounds(InteractionVolume->GetComponentTransform()).GetBox();
}

bool AElevatorLandingDoor::IsDoorwayBlocked() const
{
	return ADestructibleElevator::IsPawnInBox(InteractionVolume);
}

bool AElevatorLandingDoor::IsInShaft(const AActor* Actor) const
{
	const ADestructibleElevator* OwnerElevator = Elevator.Get();
	if (!IsValid(OwnerElevator) || !IsValid(Actor)) return false;
	const FVector ToShaft = (OwnerElevator->GetFloorWorldLocation(FloorIndex) - GetActorLocation()).GetSafeNormal2D();
	return FVector::DotProduct(Actor->GetActorLocation() - GetActorLocation(), ToShaft) > 0.0;
}

bool AElevatorLandingDoor::CanInteract_Implementation(AActor* Interactor) const
{
	return Super::CanInteract_Implementation(Interactor) && !bIsOpen && Elevator.IsValid() &&
		Elevator->IsOutOfService() && IsInShaft(Interactor);
}

void AElevatorLandingDoor::Interact_Implementation(AActor* Interactor)
{
	if (CanInteract_Implementation(Interactor)) DriveByElevator(true);
}

FText AElevatorLandingDoor::GetInteractionText_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor) ? ForceOpenText : FText::GetEmpty();
}
