
#include "UI/BaseUIWidget.h"

#include "Engine/LocalPlayer.h"
#include "PlayerUISubsystem.h"
#include "Components/Button.h"

void UBaseUIWidget::SetUIType(EUIType NewUIType)
{
	UIType = NewUIType;
}

void UBaseUIWidget::PlayUISound(ESoundID SoundID) const
{
	if (IsDesignTime()) return;
	if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
	{
		if (UPlayerUISubsystem* UI = LocalPlayer->GetSubsystem<UPlayerUISubsystem>())
		{
			UI->PlayUISound(SoundID);
		}
	}
}

void UBaseUIWidget::BindUIHoverSound(UButton* Button)
{
    if (!IsValid(Button) || IsDesignTime()) return;
    FButtonStyle Style = Button->GetStyle();
    Style.HoveredSlateSound = FSlateSound();
    Style.PressedSlateSound = FSlateSound();
    Style.ClickedSlateSound = FSlateSound();
    Button->SetStyle(Style);
    Button->OnHovered.AddUniqueDynamic(this, &ThisClass::HandleUIHoverSound);
    SoundHoverButtons.RemoveAll([](const TWeakObjectPtr<UButton>& Entry) { return !Entry.IsValid(); });
    SoundHoverButtons.AddUnique(TWeakObjectPtr<UButton>(Button));
}

void UBaseUIWidget::HandleUIHoverSound()
{
    if (IsVisible() && GetIsEnabled()) PlayUISound(ESoundID::UI_Hover);
}

void UBaseUIWidget::NativeConstruct()
{
    Super::NativeConstruct();
    if (IsDesignTime() || !UPlayerUISubsystem::IsHUDType(GetUIType())) return;
    const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
    if (const UPlayerUISubsystem* UI = LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr)
    {
        SetRenderOpacity(UI->GetHUDOpacity());
    }
}

void UBaseUIWidget::NativeDestruct()
{
    for (const TWeakObjectPtr<UButton>& Button : SoundHoverButtons)
    {
        if (Button.IsValid()) Button->OnHovered.RemoveDynamic(this, &ThisClass::HandleUIHoverSound);
    }
    SoundHoverButtons.Reset();
    Super::NativeDestruct();
}
