#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea.h"
#include "NavLinkCustomComponent.h"
#include "DoorNavLinkComponent.generated.h"

/** The doorway of a door that an Enemy may have to open: a short detour through open rooms is cheaper. */
UCLASS()
class FPS_BORANAGAJIN_API UNavArea_DoorPanel : public UNavArea
{
	GENERATED_BODY()
public:
	UNavArea_DoorPanel();
};

/**
 * Connects the NavMesh on both sides of an ADestructibleDoor, which a closed door cuts.
 *
 * The door creates it at runtime when it has a control panel. While the door is closed, only an Enemy that can press
 * the panel now gets paths through it (IsLinkPathfindingAllowed is asked in every path query). Nothing else changes
 * in the NavMesh, so doors do not rebuild it when they are locked or unlocked.
 */
UCLASS()
class FPS_BORANAGAJIN_API UDoorNavLinkComponent : public UNavLinkCustomComponent
{
	GENERATED_BODY()
public:
	UDoorNavLinkComponent(const FObjectInitializer& ObjectInitializer);

	/** Points relative to the owner. Works before and after registration. */
	void Setup(const FVector& Start, const FVector& End, ENavLinkDirection::Type Direction);

	virtual bool IsLinkPathfindingAllowed(const UObject* Querier) const override;
	virtual FNavigationLink GetLinkModifier() const override;
};
