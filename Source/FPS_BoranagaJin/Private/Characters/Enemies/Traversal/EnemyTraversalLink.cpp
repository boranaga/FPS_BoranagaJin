#include "Characters/Enemies/Traversal/EnemyTraversalLink.h"

#include "Characters/Enemies/Traversal/TraversalLinkComponent.h"
#include "Components/ArrowComponent.h"
#include "Objects/DestructibleObject.h"

AEnemyTraversalLink::AEnemyTraversalLink()
{
	PrimaryActorTick.bCanEverTick = false;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Arrow = CreateDefaultSubobject<UArrowComponent>(TEXT("Arrow"));
	Arrow->SetupAttachment(Root);
	Arrow->ArrowColor = FColor(80, 220, 120);
	Arrow->SetHiddenInGame(true);
}

void AEnemyTraversalLink::Setup(EEnemyTraversalLinkType InType, const FVector& WorldEnd, bool bInForward, bool bInBackward)
{
	LinkType = InType;
	EndPoint = GetActorTransform().InverseTransformPosition(WorldEnd);
	bForward = bInForward;
	bBackward = bInBackward;
}

void AEnemyTraversalLink::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// Points to the other place, as long as the way.
	Arrow->SetRelativeRotation(EndPoint.Rotation());
	Arrow->SetArrowLength(FMath::Max(EndPoint.Size(), 20.0));
}

void AEnemyTraversalLink::BeginPlay()
{
	Super::BeginPlay();
	bHasSupport = IsValid(Support);
	if (!bForward && !bBackward) { return; }
	NavLink = NewObject<UTraversalLinkComponent>(this, NAME_None, RF_Transient);
	NavLink->Setup(GetActorTransform(), GetPlace(false), GetPlace(true),
		bForward && bBackward ? ENavLinkDirection::BothWays : bForward ? ENavLinkDirection::LeftToRight : ENavLinkDirection::RightToLeft, UNavArea_TraversalLink::StaticClass());
	NavLink->RegisterComponent();
}

bool AEnemyTraversalLink::IsUsable() const
{
	if (!bHasSupport) { return true; }
	const ADestructibleObject* Destructible = Cast<ADestructibleObject>(Support);
	return IsValid(Support) && !(Destructible && Destructible->IsDead());
}
