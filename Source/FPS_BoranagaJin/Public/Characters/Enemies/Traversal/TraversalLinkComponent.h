#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea.h"
#include "NavLinkCustomComponent.h"
#include "TraversalLinkComponent.generated.h"

/** Climbing is slow: stairs that are not too far away are cheaper. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_Ladder : public UNavArea
{
	GENERATED_BODY()
public:
	UNavArea_Ladder();
};

/** Climbing over something or jumping: about a second, as long as 5 m on the floor. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_TraversalLink : public UNavArea
{
	GENERATED_BODY()
public:
	UNavArea_TraversalLink();
};

/** On hands and feet through a vent. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_CrawlPassage : public UNavArea
{
	GENERATED_BODY()
public:
	UNavArea_CrawlPassage();
};

/**
 * Joins the NavMesh at both ends of an ADestructibleLadder, an AEnemyTraversalLink or an AEnemyCrawlPassage. The actor makes it at runtime, so maps and Blueprints stay as they are.
 * Only an Enemy that may climb now gets paths through it.
 */
UCLASS()
class FPS_BORANAGAJIN_API UTraversalLinkComponent : public UNavLinkCustomComponent
{
	GENERATED_BODY()
public:
	UTraversalLinkComponent(const FObjectInitializer& ObjectInitializer);

	/** World places on the lower and the upper floor, or start and end. Before registration. */
	void Setup(const FTransform& Owner, const FVector& Bottom, const FVector& Top, ENavLinkDirection::Type Direction = ENavLinkDirection::BothWays, TSubclassOf<UNavArea> Area = nullptr);

	virtual bool IsLinkPathfindingAllowed(const UObject* Querier) const override;
	virtual FNavigationLink GetLinkModifier() const override;
	virtual bool OnLinkMoveStarted(UObject* PathComp, const FVector& DestPoint) override;
	virtual void OnLinkMoveFinished(UObject* PathComp) override;
};
