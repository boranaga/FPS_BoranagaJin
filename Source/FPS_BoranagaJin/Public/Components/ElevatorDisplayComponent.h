#pragma once

#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "ElevatorDisplayComponent.generated.h"

class ADestructibleElevator;

/**
 * A screen that shows the floor, direction and status of an elevator. Local +X is the side that is read.
 * On an ADestructibleElevator it shows that elevator; anywhere else, set Elevator.
 */
UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UElevatorDisplayComponent : public UWidgetComponent
{
	GENERATED_BODY()
public:
	UElevatorDisplayComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "Elevator Display")
	void SetElevator(ADestructibleElevator* InElevator);

protected:
	/** Empty: the elevator this component belongs to. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Elevator Display")
	TObjectPtr<ADestructibleElevator> Elevator;

private:
	void UpdateDisplay();
};
