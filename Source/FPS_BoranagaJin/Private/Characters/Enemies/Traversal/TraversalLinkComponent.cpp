#include "Characters/Enemies/Traversal/TraversalLinkComponent.h"

#include "Characters/Enemies/EnemyBase.h"
#include "Characters/Enemies/EnemyStateMachineComponent.h"
#include "Characters/Enemies/Traversal/EnemyCrawlPassage.h"
#include "Characters/Enemies/Traversal/EnemyTraversalComponent.h"
#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"
#include "GameFramework/Controller.h"
#include "Objects/DestructibleLadder.h"

namespace
{
	/** Path queries of the engine ask with the controller or its path following, those of the state machine with the pawn. */
	const AEnemyBase* FindEnemy(const UObject* Object)
	{
		if (const UActorComponent* Component = Cast<UActorComponent>(Object)) { Object = Component->GetOwner(); }
		if (const AController* Controller = Cast<AController>(Object)) { Object = Controller->GetPawn(); }
		return Cast<AEnemyBase>(Object);
	}
}

UNavArea_Ladder::UNavArea_Ladder()
{
	// About the time it takes: 60 cm/s on a ladder, 480 cm/s on the floor.
	DefaultCost = 5.f;
	FixedAreaEnteringCost = 400.f;
}

UNavArea_TraversalLink::UNavArea_TraversalLink()
{
	DefaultCost = 1.f;
	FixedAreaEnteringCost = 500.f;
}

UNavArea_CrawlPassage::UNavArea_CrawlPassage()
{
	// About the time it takes: 180 cm/s in the vent, about 2 s to get down and up.
	DefaultCost = 2.7f;
	FixedAreaEnteringCost = 700.f;
}

UTraversalLinkComponent::UTraversalLinkComponent(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	EnabledAreaClass = UNavArea_Ladder::StaticClass();
}

void UTraversalLinkComponent::Setup(const FTransform& Owner, const FVector& Bottom, const FVector& Top, ENavLinkDirection::Type Direction, TSubclassOf<UNavArea> Area)
{
	LinkRelativeStart = Owner.InverseTransformPosition(Bottom);
	LinkRelativeEnd = Owner.InverseTransformPosition(Top);
	LinkDirection = Direction;
	if (Area) { EnabledAreaClass = Area; }
}

bool UTraversalLinkComponent::IsLinkPathfindingAllowed(const UObject* Querier) const
{
	const AEnemyBase* Enemy = FindEnemy(Querier);
	const UEnemyStateMachineComponent* StateMachine = Enemy ? Enemy->GetStateMachineComponent() : nullptr;
	if (!StateMachine) { return false; }
	if (const AEnemyTraversalLink* Link = Cast<AEnemyTraversalLink>(GetOwner())) { return StateMachine->CanUseLink(Link); }
	if (const AEnemyCrawlPassage* Passage = Cast<AEnemyCrawlPassage>(GetOwner())) { return StateMachine->CanUsePassage(Passage); }
	const ADestructibleLadder* Ladder = Cast<ADestructibleLadder>(GetOwner());
	return Ladder && StateMachine->CanUseLadder(Ladder);
}

FNavigationLink UTraversalLinkComponent::GetLinkModifier() const
{
	FNavigationLink Link = Super::GetLinkModifier();
	// The floors are not exactly level with the ends of the ladder.
	Link.SnapRadius = 60.f;
	Link.bUseSnapHeight = true;
	Link.SnapHeight = 80.f;
	return Link;
}

bool UTraversalLinkComponent::OnLinkMoveStarted(UObject* PathComp, const FVector& DestPoint)
{
	Super::OnLinkMoveStarted(PathComp, DestPoint);
	const AEnemyBase* Enemy = FindEnemy(PathComp);
	UEnemyTraversalComponent* Traversal = Enemy ? Enemy->GetTraversalComponent() : nullptr;
	if (!GetOwner() || !Traversal) { return false; }
	Traversal->RequestWay(GetOwner(), FVector::DistSquared(DestPoint, GetEndPoint()) < FVector::DistSquared(DestPoint, GetStartPoint()));
	return true;
}

void UTraversalLinkComponent::OnLinkMoveFinished(UObject* PathComp)
{
	Super::OnLinkMoveFinished(PathComp);
	const AEnemyBase* Enemy = FindEnemy(PathComp);
	if (UEnemyTraversalComponent* Traversal = Enemy ? Enemy->GetTraversalComponent() : nullptr) { Traversal->ClearRequest(); }
}
