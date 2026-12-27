#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleDoor.h"
#include "ElevatorLandingDoor.generated.h"

class ADestructibleElevator;

/**
 * The fixed outer door on one floor of an ADestructibleElevator.
 *
 * It opens and closes only for its elevator. Nobody can open it by hand, except from
 * inside the shaft while the elevator has no power or is broken.
 * Place it with local +X toward the hall and its origin at floor level.
 */
UCLASS(HideCategories = ("Door|Control Panel"))
class FPS_BORANAGAJIN_API AElevatorLandingDoor : public ADestructibleDoor
{
	GENERATED_BODY()
public:
	AElevatorLandingDoor();

	/** This door has its own way of opening. */
	virtual bool SupportsControlPanel() const override { return false; }

	void SetElevator(ADestructibleElevator* InElevator, int32 InFloor);

	/** The only normal way to move this door. Safe to call every frame. */
	void DriveByElevator(bool bOpen);

	/** True when the door will not move any closer to the requested state. */
	bool IsSettled(bool bOpen) const;

	/** Ignored unless the request comes from the elevator or from inside the shaft. */
	virtual void SetDoorOpen(bool bOpen) override;

	/** The doorway in world space, whether the door is open or closed. */
	FBox GetDoorwayBounds() const;
	bool IsDoorwayBlocked() const;

	USceneComponent* GetHallPanel() const { return HallPanel; }

	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;

protected:
	/** Where the call buttons appear. Local +X is the side that is pressed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Elevator")
	TObjectPtr<USceneComponent> HallPanel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Elevator")
	FText ForceOpenText = NSLOCTEXT("Elevator", "ForceLandingDoor", "강제로 열기");

private:
	bool IsInShaft(const AActor* Actor) const;

	TWeakObjectPtr<ADestructibleElevator> Elevator;
	int32 FloorIndex = INDEX_NONE;
	bool bAllowMove = false;
};
