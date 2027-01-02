


#include "UI/AmmoCounterWidget.h"

#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "PlayerUISubsystem.h"
#include "UI/QuickSlotWidget.h"

void UAmmoCounterWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	SetUIType(EUIType::AmmoCounter);
}

void UAmmoCounterWidget::NativeConstruct()
{
	Super::NativeConstruct();
	//SetUIType(EUIType::UIType_AmmoCounter);
	RefreshContentVisibility();
}

void UAmmoCounterWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	RefreshContentVisibility();
}

bool UAmmoCounterWidget::IsReplacedByQuickSlot() const
{
	const ULocalPlayer* Player = GetOwningLocalPlayer();
	const UPlayerUISubsystem* UISubsystem = Player ? Player->GetSubsystem<UPlayerUISubsystem>() : nullptr;
	const UQuickSlotWidget* QuickSlot = UISubsystem ? Cast<UQuickSlotWidget>(UISubsystem->GetUIWidget(EUIType::QuickSlot)) : nullptr;
	return IsValid(QuickSlot) && !QuickSlot->bShowOldAmmoCounter && QuickSlot->IsInViewport() && QuickSlot->IsVisible();
}

void UAmmoCounterWidget::RefreshContentVisibility()
{
	if (UWidget* Content = GetRootWidget())
	{
		Content->SetVisibility(IsReplacedByQuickSlot() ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

void UAmmoCounterWidget::UpdateAmmoCount(int32 NewAmmoCount)
{
	AmmoCount->SetText(FText::FromString(FString::Printf(TEXT("%d"), NewAmmoCount)));
}

void UAmmoCounterWidget::UpdateTotalAmmo(int32 NewTotalAmmo)
{
	TotalAmmo->SetText(FText::FromString(FString::Printf(TEXT("%d"), NewTotalAmmo)));
}

