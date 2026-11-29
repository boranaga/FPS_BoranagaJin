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
        ButtonItemAction->OnHovered.AddUniqueDynamic(this, &ThisClass::OnButtonHovered);
        ButtonItemAction->OnClicked.AddUniqueDynamic(this, &ThisClass::OnButtonClicked);
    }
}

void UItemActionWidget::NativeDestruct()
{
    if (ButtonItemAction)
    {
        ButtonItemAction->OnHovered.RemoveDynamic(this, &ThisClass::OnButtonHovered);
        ButtonItemAction->OnClicked.RemoveDynamic(this, &ThisClass::OnButtonClicked);
    }
    Super::NativeDestruct();
}

void UItemActionWidget::OnButtonHovered() { PlayUISound(ESoundID::UI_Hover); }
void UItemActionWidget::OnButtonClicked()
{
    PlayUISound(ESoundID::UI_Click);
    OnItemActionClicked.Broadcast();
}
