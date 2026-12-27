#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "Settings/FPSGameUserSettings.h"
#include "ControlPanelComponent.generated.h"

class UControlPanelButtonComponent;

UENUM(BlueprintType)
enum class EControlPanelInputOverride : uint8
{
	/** Use the choice made in the settings menu. */
	PlayerSetting,
	MouseClick,
	InteractKey
};

/**
 * The boundary around a group of buttons on any machine.
 *
 * While the player's interaction trace hits this box, the panel is the interaction target: no interaction prompt appears,
 * an aim dot is shown instead, and the player presses the UControlPanelButtonComponent under the dot.
 *
 * In a Blueprint, add it to any actor and attach the button components below it. Buttons elsewhere can join with AddButton.
 * The actor does not need IInteractableInterface.
 */
UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UControlPanelComponent : public UBoxComponent
{
	GENERATED_BODY()
public:
	UControlPanelComponent();

	UFUNCTION(BlueprintCallable, Category = "Control Panel")
	void AddButton(UControlPanelButtonComponent* Button);
	UFUNCTION(BlueprintCallable, Category = "Control Panel")
	void RemoveButton(UControlPanelButtonComponent* Button);

	/**
	 * Move and resize this box around its buttons, in the space of its attach parent.
	 * Only for buttons that are not attached below this panel.
	 */
	void FitToButtons(float Margin);

	/** The pressable button on the aim ray, or null. Of overlapping areas, the one with the nearest center wins. */
	UControlPanelButtonComponent* FindAimedButton(const FVector& Start, const FVector& End, const AActor* Presser) const;

	UFUNCTION(BlueprintPure, Category = "Control Panel")
	EControlPanelInputMode GetInputMode() const;

	/** Off: the player's interaction ignores this panel. */
	UFUNCTION(BlueprintCallable, Category = "Control Panel")
	void SetPanelEnabled(bool bEnabled);

	/** The panel that a component is attached below, or null. */
	static UControlPanelComponent* FindParentPanel(const USceneComponent* Component);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel")
	EControlPanelInputOverride InputMode = EControlPanelInputOverride::PlayerSetting;

	/** Makes every button this much easier to hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Control Panel", meta = (ClampMin = "0.0", Units = "cm"))
	float AimPadding = 1.f;

protected:
	virtual void BeginPlay() override;

private:
	TArray<TWeakObjectPtr<UControlPanelButtonComponent>> Buttons;
};
