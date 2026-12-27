#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "ControlPanelButtonComponent.generated.h"

class UControlPanelButtonComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnControlPanelButtonPressed, UControlPanelButtonComponent*, Button, AActor*, Presser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnControlPanelButtonAimed, UControlPanelButtonComponent*, Button, bool, bAimed);
DECLARE_DELEGATE_RetVal_OneParam(bool, FControlPanelButtonCheck, const AActor* /*Presser*/);

/**
 * One button (or lever, switch...) of a UControlPanelComponent. The box is the area to aim at.
 *
 * In a Blueprint, attach it below the panel, attach the button mesh below this component, and use OnPressed.
 * The box has no collision: the panel finds it from the aim ray.
 */
UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UControlPanelButtonComponent : public UBoxComponent
{
	GENERATED_BODY()
public:
	UControlPanelButtonComponent();

	UFUNCTION(BlueprintPure, Category = "Control Panel")
	bool CanPress(const AActor* Presser) const;

	/** Does nothing when CanPress is false. */
	UFUNCTION(BlueprintCallable, Category = "Control Panel")
	void Press(AActor* Presser);

	/**
	 * Called by the player's interaction: true after a mouse press, false when the mouse is released or the aim leaves.
	 * A press with the interact key is never held.
	 */
	void SetHeld(bool bNewHeld, AActor* Presser);

	/** For controls that work for as long as the mouse button is down. */
	UFUNCTION(BlueprintPure, Category = "Control Panel")
	bool IsHeld() const { return bHeld; }

	/** Called by the player's interaction when the aim enters or leaves this button. */
	void SetAimed(bool bNewAimed);

	UFUNCTION(BlueprintPure, Category = "Control Panel")
	bool IsAimed() const { return bAimed; }

	UPROPERTY(BlueprintAssignable, Category = "Control Panel")
	FOnControlPanelButtonPressed OnPressed;
	/** The end of a held mouse press. */
	UPROPERTY(BlueprintAssignable, Category = "Control Panel")
	FOnControlPanelButtonPressed OnHoldEnded;
	UPROPERTY(BlueprintAssignable, Category = "Control Panel")
	FOnControlPanelButtonAimed OnAimed;

	/** Optional extra condition set by C++ owners. */
	FControlPanelButtonCheck PressCheck;

	/** To tell buttons apart when several share one OnPressed handler. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel")
	FName ButtonId;

	/** Off: the aim passes over this button without reacting. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel")
	bool bButtonEnabled = true;

	/** Outline the meshes attached below this component while aimed at. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel")
	bool bHighlightAttachedMeshes = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel", meta = (EditCondition = "bHighlightAttachedMeshes"))
	int32 HighlightStencilValue = 1;

private:
	bool bAimed = false;
	bool bHeld = false;
};
