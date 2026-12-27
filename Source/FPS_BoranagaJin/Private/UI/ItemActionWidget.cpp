#include "UI/ItemActionWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UItemActionWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    SetUIType(EUIType::Inventory);
    if (TxtTextBlock) TxtTextBlock->SetText(ActionText);
}

void UItemActionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (ButtonItemAction)
    {
        BindUIHoverSound(ButtonItemAction);
        ButtonItemAction->OnClicked.AddUniqueDynamic(this, &ThisClass::OnButtonClicked);
    }
}

void UItemActionWidget::NativeDestruct()
{
    if (ButtonItemAction)
    {
        ButtonItemAction->OnClicked.RemoveDynamic(this, &ThisClass::OnButtonClicked);
    }
    Super::NativeDestruct();
}

void UItemActionWidget::SetActionText(const FText& NewText)
{
    ActionText = NewText;
    if (TxtTextBlock) TxtTextBlock->SetText(ActionText);
}

void UItemActionWidget::OnButtonClicked()
{
    // The inventory operation reports Confirm/Error/DropSuccess after processing.
    // Do not also play a click for the same action.
    OnItemActionClicked.Broadcast();
}
