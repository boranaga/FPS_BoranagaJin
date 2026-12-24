#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/InteractableInterface.h"
#include "ElevatorButton.generated.h"

class ADestructibleElevator;
class UBoxComponent;
class UControlPanelButtonComponent;
class UInteractionPointComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

UENUM(BlueprintType)
enum class EElevatorButtonType : uint8
{
	/** Cab panel: go to Floor. */
	Floor,
	/** Landing: call the cab to go up from Floor. */
	HallUp,
	/** Landing: call the cab to go down from Floor. */
	HallDown,
	DoorOpen,
	DoorClose,
	/** The ceiling hatch: open it, then climb through it. */
	Hatch
};

/**
 * One elevator control. Buttons are pressed through a control panel (UControlPanelComponent) by aiming at them.
 * Only the hatch is a normal interactable with a prompt.
 *
 * ADestructibleElevator spawns the buttons it needs. To place one by hand, turn off
 * the elevator's automatic buttons and set Elevator, ButtonType and FloorIndex here.
 * Attach such buttons below one UControlPanelComponent to group them; alone, a button is its own panel.
 */
UCLASS()
class FPS_BORANAGAJIN_API AElevatorButton : public AActor, public IInteractableInterface
{
	GENERATED_BODY()
public:
	AElevatorButton();

	void SetupButton(ADestructibleElevator* InElevator, EElevatorButtonType InType, int32 InFloor, const FText& InLabel);

	/** Turn this control into an invisible interaction area (used for the hatch). */
	void MakeInvisibleArea(const FVector& Extent, const FVector& PromptOffset);

	/** Show whether the request behind this button is registered. */
	void SetLit(bool bNewLit);

	UControlPanelButtonComponent* GetPanelButton() const { return PanelButton; }

	EElevatorButtonType GetButtonType() const { return ButtonType; }
	int32 GetFloorIndex() const { return FloorIndex; }
	UFUNCTION(BlueprintPure, Category = "Elevator")
	bool IsLit() const { return bLit; }

	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;
	virtual void BeginFocus_Implementation(AActor* Interactor) override;
	virtual void EndFocus_Implementation(AActor* Interactor) override;

protected:
	virtual void BeginPlay() override;

	/** Called when the lamp changes, for materials made in Blueprint. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Elevator")
	void OnLitChanged(bool bNewLit);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Local +X is the side that is pressed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> ButtonMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UTextRenderComponent> Label;

	/** The size of the area to aim at. Only the hatch uses it as collision for the interaction trace. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UBoxComponent> HitArea;

	/** Takes its place and size from HitArea. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelButtonComponent> PanelButton;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UInteractionPointComponent> InteractionPoint;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Elevator")
	TObjectPtr<ADestructibleElevator> Elevator;

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Elevator")
	EElevatorButtonType ButtonType = EElevatorButtonType::Floor;

	/** Index in the elevator's Floors (0 = first). Unused by DoorOpen, DoorClose and Hatch. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Elevator", meta = (ClampMin = "0"))
	int32 FloorIndex = 0;

	/** Optional. Replaces material slot 0 while the button is lit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elevator|Look")
	TObjectPtr<UMaterialInterface> LitMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elevator|Look")
	FColor LabelColor = FColor::White;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elevator|Look")
	FColor LitLabelColor = FColor(255, 140, 0);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Elevator|Look")
	int32 HighlightStencilValue = 1;

private:
	UFUNCTION()
	void HandlePanelPressed(UControlPanelButtonComponent* Button, AActor* Presser);
	UFUNCTION()
	void HandlePanelAimed(UControlPanelButtonComponent* Button, bool bAimed);

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> UnlitMaterial;

	bool bLit = false;
};
