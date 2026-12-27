#pragma once

#include "CoreMinimal.h"
#include "Interface/InteractableInterface.h"
#include "Objects/DestructibleObject.h"
#include "Monitor.generated.h"

class ACharacterPlayer;
class UPlayerUISubsystem;
struct FMinimalViewInfo;

/**
 * Base class of every display device in the game: a body (IntactMesh) with a flat Screen that faces local +X.
 *
 * Interacting with it moves the player's view to the screen ("screen focus"). While focused the mouse moves the aim dot
 * like a cursor, and the player presses UControlPanelComponent buttons attached to this actor with the left mouse button.
 * The interact key ends it. Subclasses add their own picture and buttons, and react in OnScreenFocusChanged.
 *
 * Only the final view is changed (see ACharacterPlayer::CalcCamera). The pawn, its camera component and the control
 * rotation stay as they are, so leaving the focus always returns to the original view.
 */
UCLASS(Blueprintable)
class FPS_BORANAGAJIN_API AMonitor : public ADestructibleObject, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AMonitor();
	virtual void Tick(float DeltaTime) override;
	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

	//~ IInteractableInterface. BeginFocus and EndFocus are the interaction highlight, not the screen focus.
	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;
	virtual void BeginFocus_Implementation(AActor* Interactor) override;
	virtual void EndFocus_Implementation(AActor* Interactor) override;

	/** False when the player cannot be held in place now, e.g. in the air. */
	UFUNCTION(BlueprintCallable, Category = "Monitor|Focus")
	bool StartScreenFocus(ACharacterPlayer* Player);

	/** Return to the player's own view. bImmediate skips the transition. */
	UFUNCTION(BlueprintCallable, Category = "Monitor|Focus")
	void StopScreenFocus(bool bImmediate = false);

	/** The view has arrived at the screen, and the player can use the aim. */
	UFUNCTION(BlueprintPure, Category = "Monitor|Focus")
	bool IsScreenFocused() const { return FocusPhase == EFocusPhase::Focused; }

	/** The player whose view is at this monitor or on its way there or back. */
	UFUNCTION(BlueprintPure, Category = "Monitor|Focus")
	ACharacterPlayer* GetFocusPlayer() const { return FocusPlayer.Get(); }

	/** Aim and camera angles from the center of the screen, in degrees. X is right, Y is up. */
	UFUNCTION(BlueprintPure, Category = "Monitor|Focus")
	FVector2D GetFocusAim() const { return Aim; }
	UFUNCTION(BlueprintPure, Category = "Monitor|Focus")
	FVector2D GetFocusCameraAngles() const;

	// Called by the player's interaction and camera.
	void AddAimInput(const FVector2D& Degrees);
	void GetAimRay(FVector& OutStart, FVector& OutDirection) const;
	float GetAimTraceLength() const;
	/** Tangents of the angles from the view center to the aim. X is right, Y is up. */
	FVector2D GetAimViewOffset() const;
	void ApplyFocusView(FMinimalViewInfo& View) const;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	/** Fits the Screen and the default body to ScreenSize. */
	virtual void UpdateScreenLayout();
	/** After the monitor is broken, repaired or loaded. */
	virtual void UpdateScreenVisibility();
	/** True when the aim becomes usable, false when the player starts to leave. */
	virtual void OnScreenFocusChanged(bool bFocused);

	UFUNCTION(BlueprintImplementableEvent, Category = "Monitor|Focus", meta = (DisplayName = "On Screen Focus Changed"))
	void ReceiveScreenFocusChanged(bool bFocused);

	/** The picture's upper left corner is at the plane's local -X, -Y corner. Its scale is set from ScreenSize. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Monitor")
	TObjectPtr<UStaticMeshComponent> Screen;

	/** Visible width and height in cm, before the actor scale is applied. */
	UPROPERTY(EditAnywhere, Category = "Monitor", meta = (ClampMin = "1.0", Units = "cm"))
	FVector2D ScreenSize = FVector2D(80.0, 45.0);

	/** Resize IntactMesh to surround the screen. Turn off for a custom body model. */
	UPROPERTY(EditAnywhere, Category = "Monitor")
	bool bFitBodyToScreen = true;

	UPROPERTY(EditAnywhere, Category = "Monitor", meta = (ClampMin = "0.0", Units = "cm", EditCondition = "bFitBodyToScreen"))
	float BezelWidth = 2.f;

	/** Off: the player cannot interact with this monitor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus")
	bool bCanFocus = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus")
	FText FocusInteractionText;

	/** Time to reach the screen, and to return. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.0", Units = "s"))
	float FocusBlendTime = 0.5f;

	/** Fade out health, stamina, ammo and quick slots while the player looks at the screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus")
	bool bHideHUD = true;

	/** Horizontal field of view while focused. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "20.0", ClampMax = "110.0", Units = "deg"))
	float FocusFOV = 60.f;

	/** How much of the view the screen fills. Sets the viewing distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float FocusScreenFill = 0.8f;

	/** Range 1: the camera stays still while the aim is within these angles of the screen center (X yaw, Y pitch). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.0", Units = "deg"))
	FVector2D AimFreeRange = FVector2D(25.0, 15.0);

	/** Range 2: the aim can never leave it. Beyond range 1 the camera turns with the aim. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.0", Units = "deg"))
	FVector2D AimMaxRange = FVector2D(40.0, 27.0);

	/** Frequency of the spring that pulls the aim back into range 1. Higher is stronger. Zero turns it off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.0", ClampMax = "10.0", Units = "Hz"))
	float AimSpringFrequency = 1.f;

	/** Multiplies the player's own monitor sensitivity from the settings menu. Only for a monitor that has to differ from the others. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus", meta = (ClampMin = "0.01"))
	float AimSensitivity = 1.f;

	/** Outline value while the monitor is the interaction target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Monitor|Focus")
	int32 HighlightStencilValue = 1;

private:
	enum class EFocusPhase : uint8 { None, Entering, Focused, Leaving };

	bool IsFocusValid() const;
	void FinishScreenFocus();
	void UpdateAim(float DeltaTime);
	/** Moves the first-person arms out of the way. They are hidden from this player once they are down. */
	void UpdateArms();
	void UpdateHUD();
	/** 0 at the player's own view, 1 once the arms and the HUD are gone. */
	double GetClearAlpha() const;
	double CalculateFocusDistance(const ACharacterPlayer& Player) const;
	void GetFocusBase(FVector& OutLocation, FQuat& OutRotation) const;
	FQuat GetFocusViewRotation() const;
	FVector2D GetMaxRange() const;

	EFocusPhase FocusPhase = EFocusPhase::None;
	/** 0 is the player's own view, 1 is the screen. Linear in time. */
	float FocusAlpha = 0.f;
	double FocusDistance = 0.0;
	FVector2D Aim = FVector2D::ZeroVector;
	FVector2D AimVelocity = FVector2D::ZeroVector;

	TWeakObjectPtr<ACharacterPlayer> FocusPlayer;
	TWeakObjectPtr<APlayerController> FocusController;
	/** Set while this monitor hides the HUD. It outlives the controller and the level. */
	TWeakObjectPtr<UPlayerUISubsystem> HiddenHUD;
	FVector ArmsBaseLocation = FVector::ZeroVector;
	TArray<TWeakObjectPtr<AActor>> HiddenFromPlayer;
};
