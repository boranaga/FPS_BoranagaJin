#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Items/ItemCarryBodyComponent.h"
#include "InteractionComponent.generated.h"

class ACharacterPlayer;
class APlayerController;
class UPlayerUISubsystem;
class AItemPickUp;
class AMonitor;
class UInteractionPointComponent;
class UControlPanelComponent;
class UControlPanelButtonComponent;
class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
enum class EPickupResult : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FOnInteractionTargetChanged,
    AActor*, NewTarget
);

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class FPS_BORANAGAJIN_API UInteractionComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UInteractionComponent();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

public:
    /** Called by CharacterPlayer when the interaction InputAction starts. */
    UFUNCTION(BlueprintCallable, Category = "Interaction")
    void TryInteract();

    /** Called by CharacterPlayer when EscapeInputAction starts. */
    UFUNCTION(BlueprintCallable, Category = "Interaction|Input")
    void HandleEscapeInput();

    /** True while ExitDoor UI is editing requirements. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Input")
    bool IsWorldInteractionBlocked() const;

    UFUNCTION(BlueprintCallable, Category = "Interaction")
    void UpdateInteractionTarget();

    UFUNCTION(BlueprintPure, Category = "Interaction")
    AActor* GetCurrentInteractionTarget() const;

    UFUNCTION(BlueprintPure, Category = "Interaction")
    bool HasInteractionTarget() const;

    UFUNCTION(BlueprintPure, Category = "Interaction")
    FText GetCurrentInteractionText() const;

    /** Re-evaluate the active target's best world-space prompt anchor. */
    UFUNCTION(BlueprintCallable, Category = "Interaction|Widget")
    void RefreshInteractionPrompt();

    /** Called by CharacterPlayer. Binds the mouse click used on control panels. */
    void SetupControlPanelInput(UEnhancedInputComponent* InputComponent);

    /** The control panel the player is looking at. While it is set there is no interaction target. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Control Panel")
    UControlPanelComponent* GetCurrentControlPanel() const;

    /** The pressable button under the aim dot. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Control Panel")
    UControlPanelButtonComponent* GetAimedPanelButton() const;

    /** The aim dot is on a pickup that can be dragged, or drags one. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Carry")
    bool IsAimingAtPickup() const;

    UFUNCTION(BlueprintPure, Category = "Interaction|Carry")
    AItemPickUp* GetAimedPickup() const;

    /** The pickup that is being moved by hand. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Carry")
    AItemPickUp* GetCarriedPickup() const;

    /** Grabs the pickup under the aim dot. */
    UFUNCTION(BlueprintCallable, Category = "Interaction|Carry")
    bool StartCarrying();

    UFUNCTION(BlueprintCallable, Category = "Interaction|Carry")
    void StopCarrying();

    /** Called by AMonitor. While set, the interact key ends the screen focus, and only that monitor's panels can be used. */
    void SetFocusedMonitor(AMonitor* Monitor);

    /** The monitor that holds the player's view, including the way there and back. */
    UFUNCTION(BlueprintPure, Category = "Interaction|Monitor")
    AMonitor* GetFocusedMonitor() const;

    /** Mouse movement in look input units. True when a monitor took it, so the view must not turn. */
    bool HandleMonitorLookInput(const FVector2D& LookInput);

protected:
    bool PerformInteractionTrace(FHitResult& OutHitResult) const;

    /** Finds the closest active pickup within the old inventory search sphere/viewport. */
    AItemPickUp* SearchItems() const;
    /** The nearest ladder that can be grabbed from here. */
    AActor* SearchLadders() const;
    bool IsPickupAvailable(AItemPickUp* Pickup) const;
    /** bInReach: the item is carried or under the aim dot, so its place on the screen does not matter. */
    bool TryPickUpItem(AItemPickUp* Pickup, bool bInReach = false);
    TArray<AItemPickUp*> FindPickupsInRange() const;
    AItemPickUp* FindAimedPickup() const;
    /** Moves the carried item along with the view. False when nothing is carried (any more). */
    bool UpdateCarrying();
    void ShowPickupNotice(EPickupResult Result) const;
    bool IsPointWithinPickupViewport(const FVector& WorldLocation) const;
    bool FindBestInteractionPoint(AActor* Target, FVector& OutLocation);
    bool IsPointVisibleFromCamera(const FVector& WorldLocation, AActor* Target) const;
    void UpdateInteractionPrompt();
    void SetInteractionTarget(AActor* NewTarget);
    void ClearInteractionTarget();
    bool IsActorInteractable(AActor* TargetActor) const;
    bool CanInteractWithActor(AActor* TargetActor) const;
    FVector GetTraceStart() const;
    FVector GetTraceDirection() const;
    float GetTraceLength() const;

    void SetControlPanel(UControlPanelComponent* NewPanel);
    void HandleControlPanelClick();
    void ReleaseHeldPanelButton();
    void HandleControlPanelClickEnd();
    /** The focused monitor, when its aim is in use. */
    AMonitor* GetAimingMonitor() const;
    /** While a panel is used by mouse click, the left button must not reach the weapon. */
    void UpdateControlPanelClickCapture();

    /** Player UI lookup stays inside the interaction/input boundary. */
    UPlayerUISubsystem* ResolvePlayerUISubsystem() const;

protected:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Trace",
        meta = (ClampMin = "0.0", Units = "cm"))
    float InteractionDistance = 250.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Trace",
        meta = (ClampMin = "0.01", Units = "s"))
    float TraceInterval = 0.1f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Trace")
    TEnumAsByte<ECollisionChannel> InteractionTraceChannel = ECC_Visibility;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Trace")
    bool bTraceComplex = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Debug")
    bool bDrawDebugTrace = false;

    // Moved from InventorySystemComponent: detection and visual filtering
    // now belong exclusively to interaction gameplay.
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Pickup",
        meta = (ClampMin = "0.0", Units = "cm"))
    float SearchItemRadius = 150.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Pickup",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float SearchItemViewportRatio_Width = 0.7f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Pickup",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float SearchItemViewportRatio_Height = 0.7f;

    // Retain the existing pickup object channel (GameTraceChannel6).
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Pickup")
    TEnumAsByte<ECollisionChannel> PickupObjectChannel = ECC_GameTraceChannel6;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Carry", meta = (ShowOnlyInnerProperties))
    FItemCarrySettings CarrySettings;

    /** Channel used solely for choosing a visible widget location. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Widget")
    TEnumAsByte<ECollisionChannel> PromptOcclusionTraceChannel = ECC_Visibility;

    /** A point must beat the currently selected point by this score to switch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Interaction|Widget",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float PromptPointSwitchHysteresis = 0.12f;

    /** Points are evaluated only for the current target, not all nearby actors. */
    UPROPERTY(BlueprintAssignable, Category = "Interaction")
    FOnInteractionTargetChanged OnInteractionTargetChanged;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Interaction")
    TObjectPtr<AActor> CurrentInteractionTarget;

private:
    UPROPERTY()
    TObjectPtr<ACharacterPlayer> OwnerCharacter;

    UPROPERTY()
    TObjectPtr<APlayerController> OwnerPlayerController;

    FTimerHandle InteractionTraceTimerHandle;

    TWeakObjectPtr<UInteractionPointComponent> SelectedInteractionPoint;

    TWeakObjectPtr<UControlPanelComponent> CurrentControlPanel;
    TWeakObjectPtr<UControlPanelButtonComponent> AimedPanelButton;
    TWeakObjectPtr<UControlPanelButtonComponent> HeldPanelButton;
    TWeakObjectPtr<AMonitor> FocusedMonitor;
    TWeakObjectPtr<AItemPickUp> AimedPickup;
    TWeakObjectPtr<AItemPickUp> CarriedPickup;
    /** From the camera to the middle of the carried item. */
    float CarryDistance = 0.f;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> PanelClickAction;
    /** Takes the fire key while the dot is on a pickup, when it is not the left mouse button. */
    UPROPERTY(Transient)
    TObjectPtr<UInputAction> BlockedFireAction;
    FKey BlockedFireKey;
    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> PanelClickContext;
    /** Where PanelClickContext is active now. */
    TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> PanelClickSubsystem;
};
