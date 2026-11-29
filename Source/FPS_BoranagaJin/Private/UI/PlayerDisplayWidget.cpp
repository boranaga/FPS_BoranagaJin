#include "UI/PlayerDisplayWidget.h"
#include "UI/InventoryUIWidget.h"

#include "Items/InventorySlot.h"

#include "GameFramework/PlayerController.h"
#include "UI/InventorySlotWidget.h"
#include "UI/InventoryDragDropOperation.h"
#include "Blueprint/WidgetBlueprintLibrary.h"

void UPlayerDisplayWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    SetUIType(EUIType::Inventory);
}

void UPlayerDisplayWidget::NativeConstruct()
{
    Super::NativeConstruct();
    ConfigureInventories();
    SetInventoryInteractionEnabled(bInventoryOpen);
}

void UPlayerDisplayWidget::NativeDestruct()
{
    ResetInventoryInteraction();
    Super::NativeDestruct();
}

void UPlayerDisplayWidget::ConfigureInventories()
{
    const auto Configure = [this](UInventoryUIWidget* Widget, FName Name)
        {
            if (!IsValid(Widget)) return;
            Widget->InventoryName = Name;
            Widget->SetOwnerDisplay(this);
        };
    Configure(ItemInventoryUIWidget, TEXT("ItemInventory"));
    Configure(PrimaryWeaponInventoryUIWidget, TEXT("PrimaryWeaponInventory"));
    Configure(SecondaryWeaponInventoryUIWidget, TEXT("SecondaryWeaponInventory"));
}

void UPlayerDisplayWidget::SetInventoryInteractionEnabled(bool bEnabled)
{
    for (UInventoryUIWidget* Inventory : { ItemInventoryUIWidget, PrimaryWeaponInventoryUIWidget, SecondaryWeaponInventoryUIWidget })
        if (IsValid(Inventory)) Inventory->SetInteractionEnabled(bEnabled);
}

void UPlayerDisplayWidget::ResetInventoryInteraction()
{
    bInventoryOpen = false;
    SetInventoryInteractionEnabled(false);
    CloseActiveItemTool();
    if (IsDesignTime() || !GetWorld()) return;
    if (auto* Operation = Cast<UInventoryDragDropOperation>(UWidgetBlueprintLibrary::GetDragDroppingContent()))
    {
        UInventoryUIWidget* Source = Operation->GetSourceInventory();
        if (IsValid(Source) && Source->GetOwnerDisplay() == this)
        {
            Operation->Invalidate();
            UWidgetBlueprintLibrary::CancelDragDrop();
        }
    }
}

void UPlayerDisplayWidget::OpenInventory()
{
    ConfigureInventories();
    bInventoryOpen = true;
    SetInventoryInteractionEnabled(true);
    ShowMouseCursor();
}

void UPlayerDisplayWidget::CloseInventory()
{
    ResetInventoryInteraction();
    HideMouseCursor();
}

void UPlayerDisplayWidget::ShowMouseCursor()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(true);
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        PC->SetInputMode(Mode);
    }
}

void UPlayerDisplayWidget::HideMouseCursor()
{
    if (APlayerController* PC = GetOwningPlayer())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void UPlayerDisplayWidget::DisplayInventory() {}

void UPlayerDisplayWidget::ClaimItemTool(UInventorySlotWidget* slot)
{
    if (ActiveToolSlot.Get() == slot) return;
    CloseActiveItemTool();
    ActiveToolSlot = slot;
}

void UPlayerDisplayWidget::ReleaseItemTool(UInventorySlotWidget* slot)
{
    if (ActiveToolSlot.Get() == slot) ActiveToolSlot.Reset();
}

void UPlayerDisplayWidget::CloseActiveItemTool()
{
    UInventorySlotWidget* Previous = ActiveToolSlot.Get();
    ActiveToolSlot.Reset();
    if (IsValid(Previous)) Previous->CloseItemTool();
}

bool UPlayerDisplayWidget::IsInventoryPanelPosition(const FVector2D& ScreenPosition) const
{
    for (const UInventoryUIWidget* Inventory : { ItemInventoryUIWidget, PrimaryWeaponInventoryUIWidget, SecondaryWeaponInventoryUIWidget })
        if (IsValid(Inventory) && Inventory->IsScreenPositionInsideInventory(ScreenPosition)) return true;
    return false;
}

bool UPlayerDisplayWidget::NativeOnDrop(const FGeometry& Geometry, const FDragDropEvent& Event, UDragDropOperation* InOperation)
{
    auto* Operation = Cast<UInventoryDragDropOperation>(InOperation);
    if (!Operation) return Super::NativeOnDrop(Geometry, Event, InOperation);
    UInventoryUIWidget* Source = Operation->GetSourceInventory();
    if (IsInventoryOpen() && bAllowDropOnInventoryBackground && IsValid(Source) && Source->GetOwnerDisplay() == this &&
        Event.GetEffectingButton() == EKeys::LeftMouseButton &&
        !IsInventoryPanelPosition(Event.GetScreenSpacePosition()) && Operation->TryConsume())
    {
        Source->RequestDropInventorySlot(Operation->FromIndex);
    }
    Operation->Invalidate();
    return true;
}

void UPlayerDisplayWidget::CreateItemInventorySlots(int32 InventorySlotCount)
{
    if (ItemInventoryUIWidget)
    {
        ItemInventoryUIWidget->InventoryName = FName("ItemInventory");
        ItemInventoryUIWidget->SetOwnerDisplay(this);
        ItemInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdateItemInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (ItemInventoryUIWidget)
    {
        ItemInventoryUIWidget->InventoryName = TEXT("ItemInventory");
        ItemInventoryUIWidget->SetOwnerDisplay(this);
        ItemInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::CreatePrimaryWeaponInventorySlots(int32 InventorySlotCount)
{
    if (PrimaryWeaponInventoryUIWidget)
    {
        PrimaryWeaponInventoryUIWidget->InventoryName = FName("PrimaryWeaponInventory");
        PrimaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        PrimaryWeaponInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdatePrimaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (PrimaryWeaponInventoryUIWidget)
    {
        PrimaryWeaponInventoryUIWidget->InventoryName = TEXT("PrimaryWeaponInventory");
        PrimaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        PrimaryWeaponInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}

void UPlayerDisplayWidget::CreateSecondaryWeaponInventorySlots(int32 InventorySlotCount)
{
    if (SecondaryWeaponInventoryUIWidget)
    {
        SecondaryWeaponInventoryUIWidget->InventoryName = FName("SecondaryWeaponInventory");
        SecondaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        SecondaryWeaponInventoryUIWidget->CreateInventorySlots(InventorySlotCount);
    }
}

void UPlayerDisplayWidget::UpdateSecondaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    if (SecondaryWeaponInventoryUIWidget)
    {
        SecondaryWeaponInventoryUIWidget->InventoryName = TEXT("SecondaryWeaponInventory");
        SecondaryWeaponInventoryUIWidget->SetOwnerDisplay(this);
        SecondaryWeaponInventoryUIWidget->UpdateInventorySlots(Inventory);
    }
}
