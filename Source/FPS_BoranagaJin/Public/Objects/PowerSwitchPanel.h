#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Interface/PowerSwitchInterface.h"
#include "PowerSwitchPanel.generated.h"

class UControlPanelButtonComponent;
class UControlPanelComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * An ON and an OFF button for a machine with IPowerSwitchInterface, pressed by aiming at them (UControlPanelComponent).
 *
 * APowerGenerator and ATemperatureRegulator carry one in their ControlPanel component. To change the look, make a
 * Blueprint child and set it there. A panel placed by hand works too: set Machine on it.
 * See Docs/PowerSwitchPanel.md.
 */
UCLASS()
class FPS_BORANAGAJIN_API APowerSwitchPanel : public AActor
{
	GENERATED_BODY()
public:
	APowerSwitchPanel();

	UFUNCTION(BlueprintPure, Category = "Power Panel")
	AActor* GetMachine() const { return Machine; }

	UControlPanelComponent* GetPanel() const { return Panel; }
	UControlPanelButtonComponent* GetOnButton() const { return OnButton; }
	UControlPanelButtonComponent* GetOffButton() const { return OffButton; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** For lamps and sounds made in Blueprint. Also called once at the start. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Power Panel")
	void OnPowerStateChanged(EPowerSwitchState State);

	/** Local +X is the side that is pressed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> PlateMesh;

	/** The area in which the aim dot appears. Buttons added below it in Blueprint work like any control panel button. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelComponent> Panel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelButtonComponent> OnButton;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> OnMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UTextRenderComponent> OnLabel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelButtonComponent> OffButton;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> OffMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UTextRenderComponent> OffLabel;

	/** Only for a panel placed by hand. A panel created by a machine belongs to that machine. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Power Panel",
		meta = (AllowedClasses = "/Script/FPS_BoranagaJin.PowerGenerator,/Script/FPS_BoranagaJin.TemperatureRegulator"))
	TObjectPtr<AActor> Machine;

	/** The button that can be pressed now. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power Panel|Look")
	FColor ReadyLabelColor = FColor::White;
	/** ON while the machine is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power Panel|Look")
	FColor OnLabelColor = FColor(40, 255, 90);
	/** OFF while the machine is off. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power Panel|Look")
	FColor OffLabelColor = FColor(255, 60, 30);
	/** Both while the machine has no power or is broken. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Power Panel|Look")
	FColor UnavailableLabelColor = FColor(60, 60, 60);

	/** When a button is pressed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Panel|Sound")
	TObjectPtr<USoundBase> ButtonSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Power Panel|Sound")
	TObjectPtr<USoundAttenuation> ButtonSoundAttenuation;

private:
	void SetupButton(UControlPanelButtonComponent* Button, UStaticMeshComponent* Mesh, UTextRenderComponent* Label, float Height, const TCHAR* Text);
	IPowerSwitchInterface* GetSwitch() const;
	void Refresh();

	UFUNCTION()
	void HandlePressed(UControlPanelButtonComponent* Button, AActor* Presser);

	FDelegateHandle StateHandle;
};
