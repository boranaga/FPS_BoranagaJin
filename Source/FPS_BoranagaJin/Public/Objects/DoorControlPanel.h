#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DoorControlPanel.generated.h"

class ADestructibleDoor;
class UControlPanelButtonComponent;
class UControlPanelComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMeshComponent;
class UTextRenderComponent;

/**
 * An open and a close button for an ADestructibleDoor, pressed by aiming at them (UControlPanelComponent).
 *
 * A door whose InteractionType is ControlPanel creates its own panels. To change the look, make a Blueprint child and
 * set it as the door's ControlPanelClass. A panel placed by hand works too: set Door on it.
 */
UCLASS()
class FPS_BORANAGAJIN_API ADoorControlPanel : public AActor
{
	GENERATED_BODY()
public:
	ADoorControlPanel();

	UFUNCTION(BlueprintPure, Category = "Door Panel")
	ADestructibleDoor* GetDoor() const { return Door; }

	UControlPanelComponent* GetPanel() const { return Panel; }
	UControlPanelButtonComponent* GetOpenButton() const { return OpenButton; }
	UControlPanelButtonComponent* GetCloseButton() const { return CloseButton; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Called when the door starts or stops moving, breaks or is locked, for lamps and sounds made in Blueprint. */
	UFUNCTION(BlueprintImplementableEvent, Category = "Door Panel")
	void OnDoorStateChanged(bool bOpen, bool bMoving);

	/** Local +X is the side that is pressed. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> PlateMesh;

	/** The area in which the aim dot appears. Buttons added below it in Blueprint work like any control panel button. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelComponent> Panel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelButtonComponent> OpenButton;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> OpenMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UTextRenderComponent> OpenLabel;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UControlPanelButtonComponent> CloseButton;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UStaticMeshComponent> CloseMesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Component")
	TObjectPtr<UTextRenderComponent> CloseLabel;

	/** Only for a panel placed by hand. A panel created by a door belongs to that door. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Door Panel")
	TObjectPtr<ADestructibleDoor> Door;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Panel|Look")
	FColor ReadyLabelColor = FColor::White;
	/** The button cannot be pressed now. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Panel|Look")
	FColor UnavailableLabelColor = FColor(60, 60, 60);
	/** The door is moving because of this button. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Door Panel|Look")
	FColor MovingLabelColor = FColor(255, 140, 0);

	/** When a button is pressed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door Panel|Sound")
	TObjectPtr<USoundBase> ButtonSound;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Door Panel|Sound")
	TObjectPtr<USoundAttenuation> ButtonSoundAttenuation;

private:
	void SetupButton(UControlPanelButtonComponent* Button, UStaticMeshComponent* Mesh, UTextRenderComponent* Label, float Height, const TCHAR* Text);
	bool CanUse(bool bOpen) const;
	void Refresh();

	UFUNCTION()
	void HandlePressed(UControlPanelButtonComponent* Button, AActor* Presser);

	FDelegateHandle StateHandle;
};
