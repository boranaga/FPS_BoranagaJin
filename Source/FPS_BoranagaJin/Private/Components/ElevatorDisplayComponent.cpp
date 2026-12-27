#include "Components/ElevatorDisplayComponent.h"

#include "Objects/DestructibleElevator.h"
#include "UI/ElevatorDisplayWidget.h"

UElevatorDisplayComponent::UElevatorDisplayComponent()
{
	SetWidgetSpace(EWidgetSpace::World);
	SetWidgetClass(UElevatorDisplayWidget::StaticClass());
	// 30 cm x 20 cm.
	SetDrawSize(FVector2D(300.0, 200.0));
	SetRelativeScale3D(FVector(0.1f));
	SetBlendMode(EWidgetBlendMode::Opaque);
	SetTwoSided(false);
	// Drawn only while somebody can see it, and not more often than the arrow needs.
	SetTickWhenOffscreen(false);
	SetRedrawTime(1.f / 30.f);
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	SetCastShadow(false);
}

void UElevatorDisplayComponent::BeginPlay()
{
	Super::BeginPlay();
	if (!Elevator) Elevator = Cast<ADestructibleElevator>(GetOwner());
	UpdateDisplay();
}

void UElevatorDisplayComponent::SetElevator(ADestructibleElevator* InElevator)
{
	Elevator = InElevator;
	UpdateDisplay();
}

void UElevatorDisplayComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	// The floor between two stops has no event, so the display reads the elevator. The widget changes only with the values.
	UpdateDisplay();
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UElevatorDisplayComponent::UpdateDisplay()
{
	UElevatorDisplayWidget* Display = Cast<UElevatorDisplayWidget>(GetUserWidgetObject());
	if (!Display || !IsValid(Elevator)) return;

	const EElevatorState State = Elevator->GetElevatorState();
	const int32 Direction = Elevator->GetTravelDirection();
	EElevatorDisplayStatus Status = EElevatorDisplayStatus::None;
	if (Elevator->IsOutOfService()) Status = EElevatorDisplayStatus::OutOfService;
	else if (State == EElevatorState::Opening) Status = EElevatorDisplayStatus::DoorOpening;
	// Closing also covers the wait for a safe start, when the doors are already closed.
	else if (State == EElevatorState::Closing && Elevator->GetCabDoorOpenAlpha() > 0.f) Status = EElevatorDisplayStatus::DoorClosing;
	else if (State == EElevatorState::Moving && Direction != 0) Status = Direction > 0 ? EElevatorDisplayStatus::GoingUp : EElevatorDisplayStatus::GoingDown;

	Display->ShowState(Elevator->GetFloorName(Elevator->GetNearestFloor()), Direction, State == EElevatorState::Moving, Status);
}
