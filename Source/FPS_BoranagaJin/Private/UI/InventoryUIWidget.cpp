#include "UI/InventoryUIWidget.h"
#include "UI/InventorySlotWidget.h"
#include "UI/PlayerDisplayWidget.h"
#include "UI/WeaponInventorySlotWidget.h"
#include "Items/InventorySlot.h"
#include "Items/Weapons/Weapon.h"
#include "Components/WrapBox.h"
#include "GameFramework/PlayerController.h"

void UInventoryUIWidget::NativeDestruct()
{
    ResetSlotInteractions();
    Super::NativeDestruct();
}

void UInventoryUIWidget::SetOwnerDisplay(UPlayerDisplayWidget* Display)
{
    if (OwnerDisplay.Get() == Display) return;
    ResetSlotInteractions();
    OwnerDisplay = Display;
}

UPlayerDisplayWidget* UInventoryUIWidget::GetOwnerDisplay() const { return OwnerDisplay.Get(); }

bool UInventoryUIWidget::IsInteractionEnabled() const
{
    if (!bInteractionEnabled || !IsVisible()) return false;
    const UPlayerDisplayWidget* Display = OwnerDisplay.Get();
    return !Display || Display->IsInventoryOpen();
}

void UInventoryUIWidget::SetInteractionEnabled(bool bEnabled)
{
    bInteractionEnabled = bEnabled;
    if (!bEnabled) ResetSlotInteractions();
}

bool UInventoryUIWidget::IsCurrentSlot(int32 SlotIndex, const UInventorySlotWidget* slot) const
{
    return IsValid(slot) && InventorySlotWidgets.IsValidIndex(SlotIndex) &&
        InventorySlotWidgets[SlotIndex] == slot && slot->GetOwnerInventoryWidget() == this &&
        IsValid(WrapBoxInventory) && slot->GetParent() == WrapBoxInventory;
}

void UInventoryUIWidget::ResetSlotInteractions()
{
    CloseActiveItemTool();
    for (UInventorySlotWidget* Widget : InventorySlotWidgets)
        if (IsValid(Widget)) Widget->ResetInteractionState();
}

void UInventoryUIWidget::ClaimItemTool(UInventorySlotWidget* slot)
{
    if (UPlayerDisplayWidget* Display = OwnerDisplay.Get()) Display->ClaimItemTool(slot);
    else if (ActiveToolSlot.Get() != slot)
    {
        CloseActiveItemTool();
        ActiveToolSlot = slot;
    }
}

void UInventoryUIWidget::ReleaseItemTool(UInventorySlotWidget* slot)
{
    if (UPlayerDisplayWidget* Display = OwnerDisplay.Get()) Display->ReleaseItemTool(slot);
    if (ActiveToolSlot.Get() == slot) ActiveToolSlot.Reset();
}

void UInventoryUIWidget::CloseActiveItemTool()
{
    if (UPlayerDisplayWidget* Display = OwnerDisplay.Get()) Display->CloseActiveItemTool();
    UInventorySlotWidget* Previous = ActiveToolSlot.Get();
    ActiveToolSlot.Reset();
    if (IsValid(Previous)) Previous->CloseItemTool();
}

void UInventoryUIWidget::CreateInventorySlots(int32 SlotCount)
{
    RebuildInventorySlots(SlotCount, nullptr);
}

void UInventoryUIWidget::RebuildInventorySlots(int32 SlotCount, const TArray<FInventorySlot>* Inventory)
{
    if (!IsValid(WrapBoxInventory) || !InventorySlotWidgetClass || SlotCount < 0) return;
    APlayerController* PC = GetOwningPlayer();
    if (!IsValid(PC)) return;

    const auto GetSlotClass = [this, Inventory](int32 Index) -> TSubclassOf<UInventorySlotWidget>
    {
        if (Inventory && Inventory->IsValidIndex(Index))
        {
            if (const AWeapon* Weapon = Cast<AWeapon>((*Inventory)[Index].GetItem()))
            {
                if (const auto OverrideClass = Weapon->GetInventorySlotWidgetOverride();
                    OverrideClass && !OverrideClass->HasAnyClassFlags(CLASS_Abstract))
                    return OverrideClass.Get();
            }
        }
        return InventorySlotWidgetClass;
    };

    // Clear malformed layouts. For class changes, preserve the unchanged prefix and
    // re-add the suffix in index order so the live WrapBox stays in sync.
    bool bLayoutValid = WrapBoxInventory->GetChildrenCount() == InventorySlotWidgets.Num();
    for (int32 Index = 0; bLayoutValid && Index < InventorySlotWidgets.Num(); ++Index)
    {
        bLayoutValid = IsCurrentSlot(Index, InventorySlotWidgets[Index]) &&
            WrapBoxInventory->GetChildAt(Index) == InventorySlotWidgets[Index];
    }
    if (!bLayoutValid)
    {
        ResetSlotInteractions();
        WrapBoxInventory->ClearChildren();
        InventorySlotWidgets.Reset();
    }
    int32 ReuseCount = FMath::Min(SlotCount, InventorySlotWidgets.Num());
    for (int32 Index = 0; Inventory && Index < ReuseCount; ++Index)
    {
        if (InventorySlotWidgets[Index]->GetClass() != GetSlotClass(Index).Get())
            ReuseCount = Index;
    }
    while (InventorySlotWidgets.Num() > ReuseCount)
    {
        UInventorySlotWidget* Widget = InventorySlotWidgets.Last();
        Widget->ResetInteractionState();
        Widget->SetOwnerInventoryWidget(nullptr);
        WrapBoxInventory->RemoveChild(Widget);
        InventorySlotWidgets.Pop();
    }
    while (InventorySlotWidgets.Num() < SlotCount)
    {
        UInventorySlotWidget* Widget = CreateWidget<UInventorySlotWidget>(PC, GetSlotClass(InventorySlotWidgets.Num()));
        if (!IsValid(Widget)) break; // No hole or shifted index if creation fails.
        Widget->SetIndex(InventorySlotWidgets.Num());
        Widget->SetOwnerInventoryWidget(this);
        Widget->SetVisibility(ESlateVisibility::Visible);
        Widget->ClearItemSlotData();
        InventorySlotWidgets.Add(Widget);
        WrapBoxInventory->AddChildToWrapBox(Widget);
    }
}

void UInventoryUIWidget::UpdateInventorySlots(const TArray<FInventorySlot>& Inventory)
{
    RebuildInventorySlots(Inventory.Num(), &Inventory);
    for (int32 Index = 0; Index < InventorySlotWidgets.Num(); ++Index)
    {
        UInventorySlotWidget* Widget = InventorySlotWidgets[Index];
        if (!IsValid(Widget)) continue;
        if (Inventory.IsValidIndex(Index)) Widget->SetItemSlotSnapshot(Inventory[Index]);
        else Widget->ClearItemSlotData();
    }
}

void UInventoryUIWidget::RequestSwapInventorySlots(int32 FromIndex, int32 ToIndex)
{
    if (!IsInteractionEnabled() || InventoryName.IsNone() || FromIndex == ToIndex ||
        !InventorySlotWidgets.IsValidIndex(FromIndex) || !InventorySlotWidgets.IsValidIndex(ToIndex) ||
        !IsCurrentSlot(FromIndex, InventorySlotWidgets[FromIndex]) || !IsCurrentSlot(ToIndex, InventorySlotWidgets[ToIndex]) ||
        !InventorySlotWidgets[FromIndex]->HasItem()) return;
    OnSwapInventorySlotsRequestedDelegate.Broadcast(InventoryName, FromIndex, ToIndex);
}

void UInventoryUIWidget::RequestDropInventorySlot(int32 SlotIndex)
{
    if (!IsInteractionEnabled() || InventoryName.IsNone() || !InventorySlotWidgets.IsValidIndex(SlotIndex) ||
        !IsCurrentSlot(SlotIndex, InventorySlotWidgets[SlotIndex]) || !InventorySlotWidgets[SlotIndex]->HasItem()) return;
    OnDropInventorySlotRequestedDelegate.Broadcast(InventoryName, SlotIndex);
}

void UInventoryUIWidget::RequestUseInventorySlot(int32 SlotIndex)
{
    if (!IsInteractionEnabled() || InventoryName.IsNone() || !InventorySlotWidgets.IsValidIndex(SlotIndex) ||
        !IsCurrentSlot(SlotIndex, InventorySlotWidgets[SlotIndex]) || !InventorySlotWidgets[SlotIndex]->HasItem()) return;
    OnUseInventorySlotRequestedDelegate.Broadcast(InventoryName, SlotIndex);
}

void UInventoryUIWidget::RequestReplaceBattery(int32 SlotIndex)
{
    if (!IsInteractionEnabled() || InventoryName.IsNone() || !InventorySlotWidgets.IsValidIndex(SlotIndex) ||
        !IsCurrentSlot(SlotIndex, InventorySlotWidgets[SlotIndex]) || !InventorySlotWidgets[SlotIndex]->HasItem()) return;
    OnReplaceBatteryRequestedDelegate.Broadcast(InventoryName, SlotIndex);
}

bool UInventoryUIWidget::IsScreenPositionInsideInventory(const FVector2D& ScreenPosition) const
{
    if (!IsVisible()) return false;
    const auto Contains = [&ScreenPosition](const FGeometry& Geometry)
        {
            const FVector2D Size = Geometry.GetLocalSize();
            if (Size.X <= 0.f || Size.Y <= 0.f) return false;
            const FVector2D Local = Geometry.AbsoluteToLocal(ScreenPosition);
            return Local.X >= 0.f && Local.Y >= 0.f && Local.X <= Size.X && Local.Y <= Size.Y;
        };
    // Protect the entire panel, including headers and padding, from world drops.
    // The WrapBox additionally covers content that extends past its panel bounds.
    return Contains(GetCachedGeometry()) ||
        (IsValid(WrapBoxInventory) && WrapBoxInventory->IsVisible() && Contains(WrapBoxInventory->GetCachedGeometry()));
}
