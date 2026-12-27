#include "Objects/DoorNavLinkComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "GameFramework/Controller.h"
#include "Objects/DestructibleDoor.h"

UNavArea_DoorPanel::UNavArea_DoorPanel()
{
	DefaultCost = 1.f;
	FixedAreaEnteringCost = 300.f;
}

UDoorNavLinkComponent::UDoorNavLinkComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	EnabledAreaClass = UNavArea_DoorPanel::StaticClass();
}

void UDoorNavLinkComponent::Setup(const FVector& Start, const FVector& End, ENavLinkDirection::Type Direction)
{
	if (IsRegistered())
	{
		SetLinkData(Start, End, Direction);
		return;
	}
	LinkRelativeStart = Start;
	LinkRelativeEnd = End;
	LinkDirection = Direction;
}

bool UDoorNavLinkComponent::IsLinkPathfindingAllowed(const UObject* Querier) const
{
	const ADestructibleDoor* Door = Cast<ADestructibleDoor>(GetOwner());
	if (!Door) { return false; }
	if (Door->IsDoorOpen() || Door->IsDead()) { return true; }

	// MoveTo asks with the controller, the state machine's own queries with the pawn.
	const AController* Controller = Cast<AController>(Querier);
	const AEnemyBase* Enemy = Cast<AEnemyBase>(Controller ? Controller->GetPawn() : Querier);
	const UEnemyStateMachineComponent* StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
	return StateMachine && StateMachine->CanPlanPathThroughDoor(Door);
}

FNavigationLink UDoorNavLinkComponent::GetLinkModifier() const
{
	FNavigationLink Link = Super::GetLinkModifier();
	// The NavMesh ends an agent radius before the door, and the floor is not exactly at the door's lower edge.
	Link.SnapRadius = 60.f;
	Link.bUseSnapHeight = true;
	Link.SnapHeight = 80.f;
	return Link;
}
