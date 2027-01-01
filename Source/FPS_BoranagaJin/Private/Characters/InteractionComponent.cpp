#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Characters/Player/PlayerRepairComponent.h"
#include "PlayerUISubsystem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"
#include "Objects/DestructibleContainer.h"
#include "Objects/DestructibleLadder.h"
#include "Objects/ExitDoor.h"
#include "Objects/Monitor.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Settings/GameSettingsSubsystem.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

#include "DrawDebugHelpers.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Interface/InteractableInterface.h"
#include "Kismet/KismetSystemLibrary.h"
#include "TimerManager.h"

UInteractionComponent::UInteractionComponent()
{
    // Target search is timer-driven; cheap prompt positioning stays frame-smooth.
    PrimaryComponentTick.bCanEverTick = true;

    static ConstructorHelpers::FObjectFinder<USoundBase> ImpactSound(TEXT("/Game/BORANAGA/Sound/Throwable/SCue_Throwable_Bounce.SCue_Throwable_Bounce"));
    CarrySettings.ImpactSound = ImpactSound.Object;
}

void UInteractionComponent::BeginPlay()
{
    Super::BeginPlay();

    OwnerCharacter = Cast<ACharacterPlayer>(GetOwner());
    if (!IsValid(OwnerCharacter))
    {
        UE_LOG(LogTemp, Error,
            TEXT("UInteractionComponent must be owned by ACharacterPlayer. Owner: %s"),
            *GetNameSafe(GetOwner()));
        return;
    }

    OwnerPlayerController = Cast<APlayerController>(OwnerCharacter->GetController());
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(
            InteractionTraceTimerHandle, this,
            &UInteractionComponent::UpdateInteractionTarget,
            FMath::Max(0.01f, TraceInterval), true, 0.f);
    }
}

void UInteractionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(InteractionTraceTimerHandle);
    }
    if (AMonitor* Monitor = FocusedMonitor.Get()) { Monitor->StopScreenFocus(true); }
    StopCarrying();
    AimedPickup.Reset();
    SetControlPanel(nullptr);
    ClearInteractionTarget();
    Super::EndPlay(EndPlayReason);
}

void UInteractionComponent::TickComponent(float DeltaTime, ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    // Aiming at small buttons has to follow the camera every frame.
    if (CurrentControlPanel.IsValid() || FocusedMonitor.IsValid() || AimedPickup.IsValid() || CarriedPickup.IsValid())
    {
        UpdateInteractionTarget();
        return;
    }

    // The expensive sphere query is timer-driven, but the existing world-space
    // interaction HUD should follow its target smoothly every rendered frame.
    if (IsValid(CurrentInteractionTarget) && !IsWorldInteractionBlocked())
    {
        UpdateInteractionPrompt();
    }
}

UPlayerUISubsystem* UInteractionComponent::ResolvePlayerUISubsystem() const
{
    // Prefer the live controller to the cached one (possession can happen after BeginPlay).
    const APlayerController* PC = IsValid(OwnerCharacter)
        ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
    if (!IsValid(PC))
    {
        PC = OwnerPlayerController.Get();
    }
    if (!IsValid(PC)) { return nullptr; }

    const ULocalPlayer* LocalPlayer = PC->GetLocalPlayer();
    return LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr;
}

bool UInteractionComponent::IsWorldInteractionBlocked() const
{
    const UPlayerUISubsystem* UI = ResolvePlayerUISubsystem();
    return IsValid(UI) && UI->IsWorldInteractionInputBlocked();
}

void UInteractionComponent::TryInteract()
{
    if (IsWorldInteractionBlocked()) { return; }

    if (AMonitor* Monitor = FocusedMonitor.Get())
    {
        Monitor->StopScreenFocus();
        return;
    }

    if (UPlayerMovementComponent* Movement = OwnerCharacter ? OwnerCharacter->GetPlayerMovementComponent() : nullptr;
        Movement && Movement->IsOnLadder())
    {
        Movement->LetGoOfLadder();
        return;
    }

    // Revalidate at the moment of input rather than relying on an old timer result.
    UpdateInteractionTarget();
    if (AItemPickUp* Carried = CarriedPickup.Get())
    {
        // Storing may equip the item, which carrying would block. An item that cannot be stored falls.
        StopCarrying();
        TryPickUpItem(Carried, true);
        return;
    }
    if (const UControlPanelComponent* Panel = CurrentControlPanel.Get())
    {
        UControlPanelButtonComponent* Button = AimedPanelButton.Get();
        if (Button && Panel->GetInputMode() == EControlPanelInputMode::InteractKey) { Button->Press(GetOwner()); }
        return;
    }
    AActor* Target = CurrentInteractionTarget.Get();
    if (!IsValid(Target)) { return; }

    if (AItemPickUp* Pickup = Cast<AItemPickUp>(Target))
    {
        TryPickUpItem(Pickup, Pickup == AimedPickup.Get());
        return; // One key press must never trigger two interactions.
    }

    if (!CanInteractWithActor(Target))
    {
        ClearInteractionTarget();
        return;
    }

    IInteractableInterface::Execute_Interact(Target, GetOwner());
}

bool UInteractionComponent::TryPickUpItem(AItemPickUp* Pickup, bool bInReach)
{
    if (!IsValid(OwnerCharacter) || !IsValid(Pickup) || Pickup->IsDead() || (!bInReach && !IsPickupAvailable(Pickup))) { return false; }

    UInventorySystemComponent* Inventory = OwnerCharacter->GetInventorySystemComponent();
    if (!IsValid(Inventory)) { return false; }

    // Do not pick up items while the held item is firing, reloading, throwing or switching.
    if (const AItem* HeldItem = Inventory->GetCurrentItem(); IsValid(HeldItem) && HeldItem->IsBusy())
    {
        ShowPickupNotice(EPickupResult::WeaponBusy);
        return false;
    }

    // The motion is only for show: the item is stored right now. Only an item that goes straight into the empty hand waits
    // until the hand has reached it.
    UPickupMotionComponent* Motion = OwnerCharacter->GetPickupMotionComponent();
    const bool bPlayMotion = IsValid(Motion) && Motion->CanPlay();
    const bool bRightHand = bPlayMotion && Motion->ShouldUseRightHand();
    const bool bWasEquipPending = Inventory->IsPickupEquipPending();

    // Inventory mutates its slots and publishes inventory delegates only.
    const EPickupResult Result = Inventory->TryStorePickup(Pickup, bPlayMotion ? Motion->GetGrabTime() : 0.f);
    if (bPlayMotion && (Result == EPickupResult::Stored || Result == EPickupResult::AmmoRecovered))
    {
        // Before the pickup goes back to the pool: its meshes are copied.
        Motion->Play(*Pickup, bRightHand, Result == EPickupResult::Stored, !bWasEquipPending && Inventory->IsPickupEquipPending());
    }
    if (Result != EPickupResult::Stored)
    {
        ShowPickupNotice(Result);
        // Recovering ammo leaves the dropped gun in the world.
        return Result == EPickupResult::AmmoRecovered;
    }

    // The interaction layer consumes the world pickup only after inventory
    // storage succeeds (including magazines and duplicate-weapon ammo).
    ClearInteractionTarget();
    Pickup->DeactivateItemPickUp();
    UpdateInteractionTarget();
    return true;
}

void UInteractionComponent::ShowPickupNotice(EPickupResult Result) const
{
    UPlayerUISubsystem* UI = ResolvePlayerUISubsystem();
    if (!IsValid(UI)) { return; }

    FText Message;
    switch (Result)
    {
    case EPickupResult::Stored:
        return;
    case EPickupResult::AmmoRecovered:
        Message = NSLOCTEXT("Pickup", "AmmoRecovered", "버려진 총에서 탄약을 회수했습니다.");
        break;
    case EPickupResult::WeaponBusy:
        Message = NSLOCTEXT("Pickup", "WeaponBusy", "무기를 사용하거나 교체하는 중에는 주울 수 없습니다.");
        break;
    case EPickupResult::InventoryFull:
        Message = NSLOCTEXT("Pickup", "InventoryFull", "인벤토리가 가득 찼습니다.");
        break;
    case EPickupResult::WeaponSlotsFull:
        Message = NSLOCTEXT("Pickup", "WeaponSlotsFull", "무기 슬롯이 가득 찼습니다.");
        break;
    case EPickupResult::MeleeSlotFull:
        Message = NSLOCTEXT("Pickup", "MeleeSlotFull", "근접 무기 슬롯이 가득 찼습니다.");
        break;
    case EPickupResult::ThrowableSlotsFull:
        Message = NSLOCTEXT("Pickup", "ThrowableSlotsFull", "투척 무기 슬롯이 가득 찼습니다.");
        break;
    case EPickupResult::AmmoFull:
        Message = NSLOCTEXT("Pickup", "AmmoFull", "탄약을 더 가질 수 없습니다.");
        break;
    case EPickupResult::NoMatchingWeapon:
        Message = NSLOCTEXT("Pickup", "NoMatchingWeapon", "이 탄약을 사용하는 무기가 없습니다.");
        break;
    case EPickupResult::AlreadyOwnedWeapon:
        Message = NSLOCTEXT("Pickup", "AlreadyOwnedWeapon", "이미 가지고 있는 무기이고, 회수할 탄약이 없습니다.");
        break;
    default:
        Message = NSLOCTEXT("Pickup", "Failed", "지금은 주울 수 없습니다.");
        break;
    }
    UI->ShowPickupNotice(Message);
}

void UInteractionComponent::HandleEscapeInput()
{
    UPlayerUISubsystem* UI = ResolvePlayerUISubsystem();
    if (!IsValid(UI)) { return; }

    // ExitDoor editing has precedence over PauseMenu.
    if (UI->IsExitDoorUIOpen())
    {
        UI->CloseExitDoorUI();
        return;
    }

    // Preserve any existing game-over UI rather than stacking PauseMenu on top.
    if (UI->IsGameOverUIOpened()) { return; }

    UI->TogglePauseMenu();
}

void UInteractionComponent::UpdateInteractionTarget()
{
    if (!IsValid(OwnerCharacter)) { return; }

    // Possession can change after BeginPlay; prefer the live controller.
    if (APlayerController* LiveController = Cast<APlayerController>(OwnerCharacter->GetController()))
    {
        OwnerPlayerController = LiveController;
    }

    AimedPickup.Reset();
    if (UpdateCarrying())
    {
        SetControlPanel(nullptr);
        ClearInteractionTarget();
        UpdateInteractionPrompt();
        return;
    }

    const UPlayerRepairComponent* Repair = OwnerCharacter->GetRepairComponent();
    if (IsWorldInteractionBlocked() || (Repair && Repair->IsRepairing()))
    {
        SetControlPanel(nullptr);
        ClearInteractionTarget();
        UpdateInteractionPrompt();
        return;
    }

    if (const AMonitor* Monitor = FocusedMonitor.Get())
    {
        FHitResult Hit;
        UControlPanelComponent* Panel = GetAimingMonitor() && PerformInteractionTrace(Hit)
            ? Cast<UControlPanelComponent>(Hit.GetComponent()) : nullptr;
        const AActor* PanelOwner = Panel ? Panel->GetOwner() : nullptr;
        SetControlPanel(PanelOwner && (PanelOwner == Monitor || PanelOwner->IsAttachedTo(Monitor)) ? Panel : nullptr);
        ClearInteractionTarget();
        return;
    }

    // Both hands are on the ladder. The interact key lets go (TryInteract).
    if (const UPlayerMovementComponent* Movement = OwnerCharacter->GetPlayerMovementComponent(); Movement && Movement->IsOnLadder())
    {
        SetControlPanel(nullptr);
        ClearInteractionTarget();
        UpdateInteractionPrompt();
        return;
    }

    // Explicit camera-traced world interactables (e.g., ExitDoor) take priority.
    // If no valid interface actor is hit, reuse the legacy nearby-item search.
    AActor* NextTarget = nullptr;
    FHitResult HitResult;
    const bool bHit = PerformInteractionTrace(HitResult);

    // A control panel replaces the whole prompt system with its own aim dot.
    UControlPanelComponent* Panel = bHit ? Cast<UControlPanelComponent>(HitResult.GetComponent()) : nullptr;
    // The item under the dot is what both the mouse and the interact key use.
    AItemPickUp* Aimed = Panel ? nullptr : FindAimedPickup();
    AimedPickup = Aimed;
    SetControlPanel(Panel);
    if (Panel)
    {
        ClearInteractionTarget();
        return;
    }

    if (Aimed)
    {
        NextTarget = Aimed;
    }
    else if (bHit)
    {
        AActor* HitActor = HitResult.GetActor();
        if (IsActorInteractable(HitActor) && CanInteractWithActor(HitActor))
        {
            NextTarget = HitActor;
        }
    }

    if (!IsValid(NextTarget))
    {
        NextTarget = SearchLadders();
    }
    if (!IsValid(NextTarget))
    {
        NextTarget = SearchItems();
    }

    SetInteractionTarget(NextTarget);
    UpdateInteractionPrompt();
}

#pragma region ControlPanel
void UInteractionComponent::SetupControlPanelInput(UEnhancedInputComponent* InputComponent)
{
    if (!PanelClickAction)
    {
        PanelClickAction = NewObject<UInputAction>(this, NAME_None, RF_Transient);
        PanelClickContext = NewObject<UInputMappingContext>(this, NAME_None, RF_Transient);
        PanelClickContext->MapKey(PanelClickAction, EKeys::LeftMouseButton);
        BlockedFireAction = NewObject<UInputAction>(this, NAME_None, RF_Transient);
    }
    InputComponent->BindAction(PanelClickAction, ETriggerEvent::Started, this, &UInteractionComponent::HandleControlPanelClick);
    InputComponent->BindAction(PanelClickAction, ETriggerEvent::Completed, this, &UInteractionComponent::HandleControlPanelClickEnd);
    InputComponent->BindAction(PanelClickAction, ETriggerEvent::Canceled, this, &UInteractionComponent::HandleControlPanelClickEnd);
}

UControlPanelComponent* UInteractionComponent::GetCurrentControlPanel() const
{
    return CurrentControlPanel.Get();
}

UControlPanelButtonComponent* UInteractionComponent::GetAimedPanelButton() const
{
    return AimedPanelButton.Get();
}

void UInteractionComponent::SetControlPanel(UControlPanelComponent* NewPanel)
{
    CurrentControlPanel = NewPanel;

    UControlPanelButtonComponent* NewButton = nullptr;
    if (NewPanel)
    {
        const FVector Start = GetTraceStart();
        NewButton = NewPanel->FindAimedButton(Start, Start + GetTraceDirection() * GetTraceLength(), GetOwner());
    }
    if (HeldPanelButton.Get() != NewButton) { ReleaseHeldPanelButton(); }
    if (UControlPanelButtonComponent* OldButton = AimedPanelButton.Get(); OldButton != NewButton)
    {
        AimedPanelButton = NewButton;
        if (OldButton) { OldButton->SetAimed(false); }
        if (NewButton) { NewButton->SetAimed(true); }
    }

    UpdateControlPanelClickCapture();
    if (UPlayerUISubsystem* UI = ResolvePlayerUISubsystem())
    {
        // On a focused monitor the dot is a cursor: it moves, and shows beside the panels as well.
        const AMonitor* Monitor = UI->IsWorldInteractionInputBlocked() ? nullptr : GetAimingMonitor();
        UI->UpdateControlPanelAim(NewPanel || Monitor || IsAimingAtPickup(), NewButton != nullptr || IsAimingAtPickup(), Monitor ? Monitor->GetAimViewOffset() : FVector2D::ZeroVector);
    }
}

void UInteractionComponent::ReleaseHeldPanelButton()
{
    UControlPanelButtonComponent* Button = HeldPanelButton.Get();
    HeldPanelButton.Reset();
    if (Button) { Button->SetHeld(false, GetOwner()); }
}

void UInteractionComponent::HandleControlPanelClick()
{
    if (IsWorldInteractionBlocked()) { return; }

    UpdateInteractionTarget();
    if (AimedPickup.IsValid())
    {
        StartCarrying();
        return;
    }
    const UControlPanelComponent* Panel = CurrentControlPanel.Get();
    UControlPanelButtonComponent* Button = AimedPanelButton.Get();
    // The interact key leaves a focused monitor, so its buttons always take the click.
    if (!Panel || !Button || (Panel->GetInputMode() != EControlPanelInputMode::MouseClick && !FocusedMonitor.IsValid())) { return; }

    ReleaseHeldPanelButton();
    HeldPanelButton = Button;
    Button->SetHeld(true, GetOwner());
    Button->Press(GetOwner());
}

void UInteractionComponent::HandleControlPanelClickEnd()
{
    ReleaseHeldPanelButton();
    StopCarrying();
}

void UInteractionComponent::UpdateControlPanelClickCapture()
{
    const UControlPanelComponent* Panel = CurrentControlPanel.Get();
    const APlayerController* Controller = IsValid(OwnerCharacter) ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
    UEnhancedInputLocalPlayerSubsystem* Subsystem = nullptr;
    const bool bWantsClick = FocusedMonitor.IsValid() || IsAimingAtPickup() || (Panel && Panel->GetInputMode() == EControlPanelInputMode::MouseClick);
    if (bWantsClick && PanelClickContext && Controller)
    {
        Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Controller->GetLocalPlayer());
    }

    UEnhancedInputLocalPlayerSubsystem* Active = PanelClickSubsystem.Get();
    // On a pickup no weapon may fire, so another fire key is taken as well.
    FKey FireKey = Subsystem && IsAimingAtPickup() ? UGameSettingsSubsystem::GetKey(Controller->GetLocalPlayer(), TEXT("Fire")) : FKey();
    if (FireKey == EKeys::LeftMouseButton) { FireKey = FKey(); }
    if (Subsystem == Active && FireKey == BlockedFireKey) { return; }
    // A weapon that is firing or charging still needs the release of the button.
    if (Subsystem && !Active && Controller->IsInputKeyDown(EKeys::LeftMouseButton)) { return; }
    if (FireKey.IsValid() && Controller->IsInputKeyDown(FireKey)) { return; }
    if (FireKey != BlockedFireKey)
    {
        PanelClickContext->UnmapAllKeysFromAction(BlockedFireAction);
        if (FireKey.IsValid()) { PanelClickContext->MapKey(BlockedFireAction, FireKey); }
        BlockedFireKey = FireKey;
        if (Subsystem == Active)
        {
            if (Active) { Active->RequestRebuildControlMappings(); }
            return;
        }
    }

    // The higher priority context consumes the button, so the weapon's mappings on it are inactive.
    // Enhanced Input ignores a button that is still held when the context goes away, so leaving the panel does not fire.
    constexpr int32 ClickPriority = 100;
    if (Active) { Active->RemoveMappingContext(PanelClickContext); }
    if (Subsystem) { Subsystem->AddMappingContext(PanelClickContext, ClickPriority); }
    PanelClickSubsystem = Subsystem;
}
#pragma endregion

#pragma region Monitor
void UInteractionComponent::SetFocusedMonitor(AMonitor* Monitor)
{
    FocusedMonitor = Monitor;
    UpdateInteractionTarget();
}

AMonitor* UInteractionComponent::GetFocusedMonitor() const
{
    return FocusedMonitor.Get();
}

AMonitor* UInteractionComponent::GetAimingMonitor() const
{
    AMonitor* Monitor = FocusedMonitor.Get();
    return Monitor && Monitor->IsScreenFocused() ? Monitor : nullptr;
}

bool UInteractionComponent::HandleMonitorLookInput(const FVector2D& LookInput)
{
    AMonitor* Monitor = FocusedMonitor.Get();
    if (!Monitor) { return false; }

    // The same conversion to degrees as APlayerController::AddYawInput and AddPitchInput.
    FVector2D Degrees = LookInput;
    if (GetDefault<UInputSettings>()->bEnableLegacyInputScales && IsValid(OwnerPlayerController))
    {
        PRAGMA_DISABLE_DEPRECATION_WARNINGS
        Degrees *= FVector2D(OwnerPlayerController->GetDeprecatedInputYawScale(), OwnerPlayerController->GetDeprecatedInputPitchScale());
        PRAGMA_ENABLE_DEPRECATION_WARNINGS
    }
    Monitor->AddAimInput(Degrees);
    return true;
}
#pragma endregion

#pragma region Carry
bool UInteractionComponent::IsAimingAtPickup() const
{
    return AimedPickup.IsValid() || CarriedPickup.IsValid();
}

AItemPickUp* UInteractionComponent::GetAimedPickup() const
{
    return AimedPickup.Get();
}

AItemPickUp* UInteractionComponent::GetCarriedPickup() const
{
    return CarriedPickup.Get();
}

AItemPickUp* UInteractionComponent::FindAimedPickup() const
{
    if (!CarrySettings.bEnable || !IsValid(OwnerCharacter)) { return nullptr; }
    // Aiming down the sights means fighting: the weapon keeps the button.
    if (UInventorySystemComponent* Inventory = OwnerCharacter->GetInventorySystemComponent(); IsValid(Inventory))
    {
        const AThrowableWeapon* Throwable = Cast<AThrowableWeapon>(Inventory->GetCurrentItem());
        if (Inventory->IsZoomIn() || (IsValid(Throwable) && Throwable->IsAiming())) { return nullptr; }
    }

    const FVector Start = GetTraceStart();
    const FVector Direction = GetTraceDirection();
    AItemPickUp* Best = nullptr;
    float BestScore = MAX_flt;
    float BestDistance = 0.f;
    for (AItemPickUp* Pickup : FindPickupsInRange())
    {
        const USceneComponent* Root = Pickup->GetRootComponent();
        if (!Root || Root->Mobility != EComponentMobility::Movable) { continue; }

        const FTransform Transform(Pickup->GetActorQuat(), Pickup->GetActorLocation());
        const FBox Box = Pickup->GetItemBox();
        const FVector LocalStart = Transform.InverseTransformPosition(Start);
        const FVector LocalEnd = Transform.InverseTransformPosition(Start + Direction * GetTraceLength());
        const auto HitsBox = [&](float Padding, float& OutDistance)
        {
            FVector Location, Normal;
            float Time = 0.f;
            if (!FMath::LineExtentBoxIntersection(Box, LocalStart, LocalEnd, FVector(Padding), Location, Normal, Time)) { return false; }
            OutDistance = Time * GetTraceLength();
            return true;
        };
        // An item right under the dot wins over one that is only close to it.
        float Distance = 0.f;
        float Score = 0.f;
        if (HitsBox(0.f, Distance)) { Score = Distance; }
        else if (HitsBox(CarrySettings.AimPadding, Distance)) { Score = Distance + GetTraceLength(); }
        else { continue; }
        if (Score < BestScore)
        {
            Best = Pickup;
            BestScore = Score;
            BestDistance = Distance;
        }
    }
    if (!Best) { return nullptr; }

    // Not through a wall or a closed door.
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PickupAim), false, OwnerCharacter.Get());
    Params.AddIgnoredActor(Best);
    FHitResult Hit;
    if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, Start + Direction * FMath::Max(0.f, BestDistance - 1.f), InteractionTraceChannel, Params)) { return Best; }
    // Dropped items are put on the floor by their origin, so a flat one, such as the chip, can lie just below it.
    constexpr double MaxSunk = 8.0;
    const FBox WorldBox = Best->GetItemBox().TransformBy(FTransform(Best->GetActorQuat(), Best->GetActorLocation()));
    return Hit.ImpactNormal.Z > 0.7 && Hit.ImpactPoint.Z - WorldBox.Max.Z < MaxSunk ? Best : nullptr;
}

bool UInteractionComponent::StartCarrying()
{
    AItemPickUp* Pickup = AimedPickup.Get();
    if (!Pickup || CarriedPickup.IsValid() || !IsValid(OwnerCharacter)) { return false; }
    if (!UItemCarryBodyComponent::Start(*Pickup, CarrySettings, OwnerCharacter)) { return false; }

    const FVector Center = Pickup->GetActorTransform().GetRotation().RotateVector(Pickup->GetItemBox().GetCenter()) + Pickup->GetActorLocation();
    const float MinDistance = FMath::Max(CarrySettings.MinHoldDistance, Pickup->GetItemBox().GetExtent().Size() + 30.f);
    CarryDistance = FMath::Clamp(FVector::Dist(GetTraceStart(), Center), MinDistance, FMath::Max(MinDistance, CarrySettings.MaxHoldDistance));
    CarriedPickup = Pickup;
    if (UInventorySystemComponent* Inventory = OwnerCharacter->GetInventorySystemComponent()) { Inventory->SetGameplayItemInputBlockedByCarry(true); }
    if (UPlayerMovementComponent* Movement = OwnerCharacter->GetPlayerMovementComponent()) { Movement->SetShiftPressed(false); }
    UpdateInteractionTarget();
    return CarriedPickup.IsValid();
}

void UInteractionComponent::StopCarrying()
{
    // The item may have been destroyed in the meantime.
    if (CarriedPickup.IsExplicitlyNull()) { return; }
    AItemPickUp* Pickup = CarriedPickup.Get();
    CarriedPickup.Reset();
    if (UItemCarryBodyComponent* Body = Pickup ? Pickup->GetCarryBody() : nullptr) { Body->Release(); }
    if (UInventorySystemComponent* Inventory = IsValid(OwnerCharacter) ? OwnerCharacter->GetInventorySystemComponent() : nullptr)
    {
        Inventory->SetGameplayItemInputBlockedByCarry(false);
    }
}

bool UInteractionComponent::UpdateCarrying()
{
    if (CarriedPickup.IsExplicitlyNull()) { return false; }
    AItemPickUp* Pickup = CarriedPickup.Get();
    UItemCarryBodyComponent* Body = Pickup ? Pickup->GetCarryBody() : nullptr;
    const UPlayerMovementComponent* Movement = OwnerCharacter->GetPlayerMovementComponent();
    if (!Body || !Body->IsHeld() || Body->IsStuck() || IsWorldInteractionBlocked() || FocusedMonitor.IsValid() || OwnerCharacter->IsDead() ||
        (Movement && (Movement->IsOnLadder() || Movement->IsGameplayActionBlocked())))
    {
        StopCarrying();
        return false;
    }
    const FVector Direction = GetTraceDirection();
    Body->SetTarget(GetTraceStart() + Direction * CarryDistance, IsValid(OwnerPlayerController) ? OwnerPlayerController->GetControlRotation().Yaw : Direction.Rotation().Yaw,
        OwnerCharacter->GetVelocity());
    return true;
}
#pragma endregion

TArray<AItemPickUp*> UInteractionComponent::FindPickupsInRange() const
{
    TArray<AItemPickUp*> Pickups;
    if (!IsValid(OwnerCharacter) || !GetWorld() || SearchItemRadius <= 0.f)
    {
        return Pickups;
    }

    TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
    ObjectTypes.Add(UEngineTypes::ConvertToObjectType(PickupObjectChannel.GetValue()));

    TArray<AActor*> IgnoredActors;
    IgnoredActors.Add(OwnerCharacter.Get());

    TArray<AActor*> OverlappingActors;
    UKismetSystemLibrary::SphereOverlapActors(
        GetWorld(), OwnerCharacter->GetActorLocation(), SearchItemRadius,
        ObjectTypes, AItemPickUp::StaticClass(), IgnoredActors, OverlappingActors);

    for (AActor* Candidate : OverlappingActors)
    {
        AItemPickUp* Pickup = Cast<AItemPickUp>(Candidate);
        if (IsValid(Pickup) && !Pickup->IsDead() &&
            FVector::DistSquared(OwnerCharacter->GetActorLocation(), Pickup->GetActorLocation()) <= FMath::Square(SearchItemRadius) &&
            !ADestructibleContainer::IsSealed(*Pickup))
        {
            Pickups.Add(Pickup);
        }
    }
    return Pickups;
}

AItemPickUp* UInteractionComponent::SearchItems() const
{
    AItemPickUp* Nearest = nullptr;
    float BestDistanceSquared = FMath::Square(SearchItemRadius);

    for (AItemPickUp* Pickup : FindPickupsInRange())
    {
        if (!IsPickupAvailable(Pickup)) { continue; }

        const float DistanceSquared = FVector::DistSquared(
            OwnerCharacter->GetActorLocation(), Pickup->GetActorLocation());
        if (DistanceSquared < BestDistanceSquared)
        {
            BestDistanceSquared = DistanceSquared;
            Nearest = Pickup;
        }
    }
    return Nearest;
}

bool UInteractionComponent::IsPickupAvailable(AItemPickUp* Pickup) const
{
    if (!IsValid(Pickup) || Pickup->IsDead() || !IsValid(OwnerCharacter))
    {
        return false;
    }

    if (FVector::DistSquared(OwnerCharacter->GetActorLocation(),
        Pickup->GetActorLocation()) > FMath::Square(SearchItemRadius))
    {
        return false;
    }

    // A long pickup mesh may have its origin off-screen while one of its
    // intentionally placed interaction points is in the eligible view area.
    TInlineComponentArray<UInteractionPointComponent*> Points(Pickup);
    bool bHasEnabledPoint = false;
    for (const UInteractionPointComponent* Point : Points)
    {
        if (!IsValid(Point) || !Point->IsRegistered() || !Point->IsInteractionPointEnabled())
        {
            continue;
        }
        bHasEnabledPoint = true;
        if (IsPointWithinPickupViewport(Point->GetInteractionWidgetLocation()))
        {
            return true;
        }
    }
    return !bHasEnabledPoint && IsPointWithinPickupViewport(Pickup->GetActorLocation());
}

bool UInteractionComponent::IsPointWithinPickupViewport(const FVector& WorldLocation) const
{
    APlayerController* Controller = IsValid(OwnerCharacter)
        ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
    if (!IsValid(Controller)) { return false; }

    FVector2D ScreenLocation;
    if (!Controller->ProjectWorldLocationToScreen(WorldLocation, ScreenLocation))
    {
        return false;
    }

    int32 Width = 0;
    int32 Height = 0;
    Controller->GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0) { return false; }

    // Match the prior viewport-ratio semantics: 0.7 means the center 40%
    // of each axis ([0.3, 0.7]), while 0/1 allow the whole axis.
    const auto WithinAxis = [](float Pixel, float Size, float Ratio)
        {
            if (Ratio <= 0.f || Ratio >= 1.f)
            {
                return Pixel >= 0.f && Pixel <= Size;
            }
            const float Edge = FMath::Min(Ratio, 1.f - Ratio);
            return Pixel >= Size * Edge && Pixel <= Size * (1.f - Edge);
        };

    return WithinAxis(ScreenLocation.X, static_cast<float>(Width), SearchItemViewportRatio_Width)
        && WithinAxis(ScreenLocation.Y, static_cast<float>(Height), SearchItemViewportRatio_Height);
}

void UInteractionComponent::RefreshInteractionPrompt()
{
    UpdateInteractionPrompt();
}

bool UInteractionComponent::IsPointVisibleFromCamera(
    const FVector& WorldLocation, AActor* Target) const
{
    if (!GetWorld() || !IsValid(Target) || !IsValid(OwnerCharacter)) { return false; }

    FCollisionQueryParams Params(SCENE_QUERY_STAT(InteractionPointOcclusion), false);
    Params.AddIgnoredActor(OwnerCharacter.Get());

    FHitResult Hit;
    // A hit on the target's mesh or interaction volume is expected and does
    // not count as an occluder. Other actors block this specific point.
    return !GetWorld()->LineTraceSingleByChannel(
        Hit, GetTraceStart(), WorldLocation, PromptOcclusionTraceChannel, Params)
        || Hit.GetActor() == Target;
}

bool UInteractionComponent::FindBestInteractionPoint(AActor* Target, FVector& OutLocation)
{
    if (!IsValid(Target)) { SelectedInteractionPoint.Reset(); return false; }

    TInlineComponentArray<UInteractionPointComponent*> Points(Target);
    bool bHasEnabledPoint = false;
    for (const UInteractionPointComponent* Point : Points)
    {
        if (IsValid(Point) && Point->IsRegistered() && Point->IsInteractionPointEnabled())
        {
            bHasEnabledPoint = true;
            break;
        }
    }

    if (!bHasEnabledPoint)
    {
        SelectedInteractionPoint.Reset();
        // Preserve legacy behavior if the actor has no enabled anchors.
        if (const AExitDoor* ExitDoor = Cast<AExitDoor>(Target))
        {
            OutLocation = ExitDoor->GetInteractionPromptLocation();
        }
        else if (const ADestructibleLadder* Ladder = Cast<ADestructibleLadder>(Target))
        {
            OutLocation = Ladder->GetPromptLocation(IsValid(OwnerCharacter) ? OwnerCharacter->GetNavAgentLocation() : Target->GetActorLocation());
        }
        else
        {
            OutLocation = Target->GetActorLocation();
        }
        return true;
    }

    APlayerController* Controller = IsValid(OwnerCharacter)
        ? Cast<APlayerController>(OwnerCharacter->GetController()) : nullptr;
    if (!IsValid(Controller)) { SelectedInteractionPoint.Reset(); return false; }

    int32 Width = 0;
    int32 Height = 0;
    Controller->GetViewportSize(Width, Height);
    if (Width <= 0 || Height <= 0) { SelectedInteractionPoint.Reset(); return false; }

    UInteractionPointComponent* Best = nullptr;
    float BestScore = -BIG_NUMBER;
    UInteractionPointComponent* Previous = SelectedInteractionPoint.Get();
    float PreviousScore = -BIG_NUMBER;

    const FVector CameraLocation = GetTraceStart();
    const FVector CameraForward = GetTraceDirection();

    for (UInteractionPointComponent* Point : Points)
    {
        if (!IsValid(Point) || !Point->IsRegistered() || !Point->IsInteractionPointEnabled())
        {
            continue;
        }

        const FVector WorldLocation = Point->GetInteractionWidgetLocation();
        const FVector ToPoint = WorldLocation - CameraLocation;
        if (FVector::DotProduct(CameraForward, ToPoint) <= 0.f) { continue; }

        FVector2D Screen;
        if (!Controller->ProjectWorldLocationToScreen(WorldLocation, Screen)) { continue; }
        if (Screen.X < 0.f || Screen.X > Width || Screen.Y < 0.f || Screen.Y > Height)
        {
            continue;
        }
        if (Point->RequiresClearLineOfSight() &&
            !IsPointVisibleFromCamera(WorldLocation, Target))
        {
            continue;
        }

        // Priority + proximity to the screen center + slightly shorter camera
        // distance. All values are normalized so the choice is predictable.
        const float X = (Screen.X / static_cast<float>(Width) - 0.5f) * 2.f;
        const float Y = (Screen.Y / static_cast<float>(Height) - 0.5f) * 2.f;
        const float CenterPenalty = FVector2D(X, Y).Size();
        const float DistancePenalty = FMath::Clamp(ToPoint.Size() / 1500.f, 0.f, 1.f);
        const float Score = Point->GetSelectionPriority() * 0.25f
            - CenterPenalty - 0.2f * DistancePenalty;

        if (Score > BestScore)
        {
            Best = Point;
            BestScore = Score;
        }
        if (Point == Previous)
        {
            PreviousScore = Score;
        }
    }

    if (!IsValid(Best))
    {
        SelectedInteractionPoint.Reset();
        return false; // Explicit anchors exist, but none can be shown.
    }

    if (IsValid(Previous) && Previous != Best &&
        PreviousScore >= BestScore - PromptPointSwitchHysteresis)
    {
        Best = Previous;
    }

    SelectedInteractionPoint = Best;
    OutLocation = Best->GetInteractionWidgetLocation();
    return true;
}

void UInteractionComponent::UpdateInteractionPrompt()
{
    if (!IsValid(OwnerCharacter)) { return; }

    AActor* Target = CurrentInteractionTarget.Get();
    if (!IsValid(Target) || IsWorldInteractionBlocked())
    {
        SelectedInteractionPoint.Reset();
        OwnerCharacter->OnInteractionUIUpdatedDelegate.Broadcast(false, FVector::ZeroVector);
        return;
    }

    FVector PromptLocation;
    if (!FindBestInteractionPoint(Target, PromptLocation))
    {
        OwnerCharacter->OnInteractionUIUpdatedDelegate.Broadcast(false, FVector::ZeroVector);
        return;
    }

    OwnerCharacter->OnInteractionUIUpdatedDelegate.Broadcast(true, PromptLocation);
}

bool UInteractionComponent::PerformInteractionTrace(FHitResult& OutHitResult) const
{
    if (!GetWorld() || !IsValid(OwnerCharacter)) { return false; }

    const FVector TraceStart = GetTraceStart();
    const FVector TraceEnd = TraceStart + GetTraceDirection() * GetTraceLength();

    FCollisionQueryParams QueryParams(
        SCENE_QUERY_STAT(InteractionTrace), bTraceComplex, GetOwner());
    QueryParams.AddIgnoredActor(GetOwner());

    const bool bHit = GetWorld()->LineTraceSingleByChannel(
        OutHitResult, TraceStart, TraceEnd, InteractionTraceChannel, QueryParams);

#if ENABLE_DRAW_DEBUG
    if (bDrawDebugTrace)
    {
        const FColor Color = bHit ? FColor::Green : FColor::Red;
        DrawDebugLine(GetWorld(), TraceStart, TraceEnd, Color,
            false, TraceInterval, 0, 1.5f);
        if (bHit)
        {
            DrawDebugSphere(GetWorld(), OutHitResult.ImpactPoint, 8.f,
                12, Color, false, TraceInterval);
        }
    }
#endif

    return bHit;
}

void UInteractionComponent::SetInteractionTarget(AActor* NewTarget)
{
    if (CurrentInteractionTarget == NewTarget) { return; }

    if (IsActorInteractable(CurrentInteractionTarget.Get()))
    {
        IInteractableInterface::Execute_EndFocus(CurrentInteractionTarget.Get(), GetOwner());
    }

    CurrentInteractionTarget = NewTarget;
    SelectedInteractionPoint.Reset();

    if (IsActorInteractable(NewTarget))
    {
        IInteractableInterface::Execute_BeginFocus(NewTarget, GetOwner());
    }

    OnInteractionTargetChanged.Broadcast(NewTarget);
    if (IsValid(NewTarget) && IsValid(OwnerCharacter))
    {
        OwnerCharacter->OnInteractionUIPopUpDelegate.Broadcast();
    }
}

void UInteractionComponent::ClearInteractionTarget()
{
    if (!IsValid(CurrentInteractionTarget))
    {
        CurrentInteractionTarget = nullptr;
        if (IsValid(OwnerCharacter))
        {
            OwnerCharacter->OnInteractionUIUpdatedDelegate.Broadcast(false, FVector::ZeroVector);
        }
        return;
    }

    SetInteractionTarget(nullptr);
    if (IsValid(OwnerCharacter))
    {
        OwnerCharacter->OnInteractionUIUpdatedDelegate.Broadcast(false, FVector::ZeroVector);
    }
}

bool UInteractionComponent::IsActorInteractable(AActor* TargetActor) const
{
    return IsValid(TargetActor) && TargetActor->Implements<UInteractableInterface>();
}

AActor* UInteractionComponent::SearchLadders() const
{
    // The trace misses a ladder easily: it goes between the rungs, and from the upper floor the ladder is below the view.
    // ADestructibleLadder::CanInteract checks the place and the view itself.
    AActor* Best = nullptr;
    double BestDistance = TNumericLimits<double>::Max();
    for (TActorIterator<ADestructibleLadder> It(GetWorld()); It; ++It)
    {
        const double Distance = FVector::DistSquared2D(It->GetActorLocation(), OwnerCharacter->GetActorLocation());
        if (Distance < BestDistance && CanInteractWithActor(*It))
        {
            Best = *It;
            BestDistance = Distance;
        }
    }
    return Best;
}

bool UInteractionComponent::CanInteractWithActor(AActor* TargetActor) const
{
    if (AItemPickUp* Pickup = Cast<AItemPickUp>(TargetActor))
    {
        return IsPickupAvailable(Pickup) && !ADestructibleContainer::IsSealed(*Pickup);
    }
    return IsActorInteractable(TargetActor) &&
        IInteractableInterface::Execute_CanInteract(TargetActor, GetOwner());
}

float UInteractionComponent::GetTraceLength() const
{
    const AMonitor* Monitor = GetAimingMonitor();
    return Monitor ? Monitor->GetAimTraceLength() : InteractionDistance;
}

FVector UInteractionComponent::GetTraceStart() const
{
    if (const AMonitor* Monitor = GetAimingMonitor())
    {
        FVector Start;
        FVector Direction;
        Monitor->GetAimRay(Start, Direction);
        return Start;
    }
    if (IsValid(OwnerPlayerController))
    {
        FVector ViewLocation;
        FRotator ViewRotation;
        OwnerPlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
        return ViewLocation;
    }
    return IsValid(OwnerCharacter)
        ? OwnerCharacter->GetPawnViewLocation() : GetOwner()->GetActorLocation();
}

FVector UInteractionComponent::GetTraceDirection() const
{
    if (const AMonitor* Monitor = GetAimingMonitor())
    {
        FVector Start;
        FVector Direction;
        Monitor->GetAimRay(Start, Direction);
        return Direction;
    }
    if (IsValid(OwnerPlayerController))
    {
        FVector ViewLocation;
        FRotator ViewRotation;
        OwnerPlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
        return ViewRotation.Vector();
    }
    return IsValid(OwnerCharacter)
        ? OwnerCharacter->GetBaseAimRotation().Vector()
        : GetOwner()->GetActorForwardVector();
}

AActor* UInteractionComponent::GetCurrentInteractionTarget() const
{
    return CurrentInteractionTarget.Get();
}

bool UInteractionComponent::HasInteractionTarget() const
{
    return IsValid(CurrentInteractionTarget);
}

FText UInteractionComponent::GetCurrentInteractionText() const
{
    if (!IsValid(CurrentInteractionTarget)) { return FText::GetEmpty(); }

    if (Cast<AItemPickUp>(CurrentInteractionTarget.Get()))
    {
        return NSLOCTEXT("Interaction", "Pickup", "아이템 줍기");
    }

    if (!IsActorInteractable(CurrentInteractionTarget.Get()))
    {
        return FText::GetEmpty();
    }

    return IInteractableInterface::Execute_GetInteractionText(
        CurrentInteractionTarget, GetOwner());
}
