#include "UI/SettingsEntryWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/ButtonSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "PlayerUISubsystem.h"
#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameKeyBindings.h"
#include "Settings/GameSettingsSubsystem.h"

#define LOCTEXT_NAMESPACE "SettingsMenu"

namespace
{
	const FLinearColor ButtonColor(0.08f, 0.09f, 0.1f, 1.f);
	const FLinearColor SelectedButtonColor(0.35f, 0.08f, 0.06f, 1.f);
	const FLinearColor HoverColor(1.f, 1.f, 1.f, 0.06f);

	void FillSlot(UHorizontalBoxSlot* Slot, float Fill)
	{
		Slot->SetVerticalAlignment(VAlign_Center);
		Slot->SetPadding(FMargin(4.f, 0.f));
		if (Fill > 0.f)
		{
			FSlateChildSize Size(ESlateSizeRule::Fill);
			Size.Value = Fill;
			Slot->SetSize(Size);
		}
	}
}

#pragma region USettingsTextButton
USettingsTextButton* USettingsTextButton::Create(UUserWidget& Owner, const FText& Text, TFunction<void()> InAction, ESoundID InClickSound)
{
	USettingsTextButton* Button = Owner.WidgetTree->ConstructWidget<USettingsTextButton>();
	Button->Action = MoveTemp(InAction);
	Button->SoundOwner = &Owner;
	Button->ClickSound = InClickSound;
	FButtonStyle Style = Button->GetStyle();
	Style.Normal.TintColor = FLinearColor(0.75f, 0.75f, 0.75f);
	Style.Hovered.TintColor = FLinearColor::White;
	Style.HoveredSlateSound = FSlateSound();
	Style.PressedSlateSound = FSlateSound();
	Style.ClickedSlateSound = FSlateSound();
	Button->SetStyle(Style);
	Button->OnHovered.AddUniqueDynamic(Button, &USettingsTextButton::HandleHovered);
	Button->OnClicked.AddDynamic(Button, &USettingsTextButton::HandleClicked);

	Button->Label = Owner.WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Button->Label->GetFont();
	Font.Size = 16;
	Button->Label->SetFont(Font);
	Button->Label->SetColorAndOpacity(FLinearColor(0.9f, 0.9f, 0.9f));
	Button->Label->SetText(Text);
	if (UButtonSlot* LabelSlot = Cast<UButtonSlot>(Button->AddChild(Button->Label)))
	{
		LabelSlot->SetPadding(FMargin(14.f, 6.f));
		LabelSlot->SetHorizontalAlignment(HAlign_Center);
	}
	Button->SetSelected(false);
	return Button;
}

void USettingsTextButton::SetText(const FText& Text)
{
	Label->SetText(Text);
}

void USettingsTextButton::SetSelected(bool bSelected)
{
	bSelectedForSound = bSelected;
	SetBackgroundColor(bSelected ? SelectedButtonColor : ButtonColor);
}

void USettingsTextButton::HandleClicked()
{
	// Action이 이 버튼을 화면에서 없앨 수 있으므로 복사본을 실행한다.
	const TFunction<void()> Current = Action;
	if (Current && GetIsEnabled())
	{
		if (ClickSound != ESoundID::UI_TabChange || !bSelectedForSound) RequestSound(ClickSound);
		Current();
	}
}
void USettingsTextButton::RequestSound(ESoundID SoundID) const
{
	if (const UUserWidget* Owner = SoundOwner.Get())
	{
		if (Owner->IsDesignTime()) return;
		if (ULocalPlayer* LocalPlayer = Owner->GetOwningLocalPlayer())
		{
			if (UPlayerUISubsystem* UI = LocalPlayer->GetSubsystem<UPlayerUISubsystem>()) UI->PlayUISound(SoundID);
		}
	}
}

void USettingsTextButton::HandleHovered()
{
	if (GetIsEnabled()) RequestSound(ESoundID::UI_Hover);
}
#pragma endregion

#pragma region USettingsEntryWidget
void USettingsEntryWidget::Build(const FSettingRow& InRow)
{
	Row = InRow;
	SetVisibility(ESlateVisibility::Visible);

	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor::Transparent);
	Background->SetPadding(FMargin(8.f, Row.Type == ESettingRowType::Header ? 12.f : 5.f));
	WidgetTree->RootWidget = Background;

	UHorizontalBox* Box = WidgetTree->ConstructWidget<UHorizontalBox>();
	Background->SetContent(Box);

	UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = Label->GetFont();
	Font.Size = Row.Type == ESettingRowType::Header ? 18 : 16;
	Label->SetFont(Font);
	Label->SetColorAndOpacity(Row.Type == ESettingRowType::Header ? FLinearColor(0.75f, 0.25f, 0.2f) : FLinearColor(0.85f, 0.85f, 0.85f));
	Label->SetText(Row.Label);
	FillSlot(Box->AddChildToHorizontalBox(Label), 1.f);
	if (Row.Type == ESettingRowType::Header) { return; }

	USizeBox* ControlSize = WidgetTree->ConstructWidget<USizeBox>();
	ControlSize->SetWidthOverride(400.f);
	ControlSize->SetMinDesiredHeight(38.f);
	FillSlot(Box->AddChildToHorizontalBox(ControlSize), 0.f);
	UHorizontalBox* Controls = WidgetTree->ConstructWidget<UHorizontalBox>();
	ControlSize->SetContent(Controls);

	switch (Row.Type)
	{
	case ESettingRowType::Slider:
	{
		Slider = WidgetTree->ConstructWidget<USlider>();
		Slider->SetMinValue(Row.Min);
		Slider->SetMaxValue(Row.Max);
		Slider->SetStepSize(Row.Step);
		Slider->OnValueChanged.AddDynamic(this, &ThisClass::HandleSliderChanged);
		FillSlot(Controls->AddChildToHorizontalBox(Slider), 1.f);

		USizeBox* ValueSize = WidgetTree->ConstructWidget<USizeBox>();
		ValueSize->SetWidthOverride(90.f);
		ValueBox = WidgetTree->ConstructWidget<UEditableTextBox>();
		ValueBox->SetJustification(ETextJustify::Center);
		ValueBox->WidgetStyle.SetBackgroundColor(ButtonColor);
		ValueBox->WidgetStyle.SetForegroundColor(FLinearColor::White);
		ValueBox->WidgetStyle.SetFocusedForegroundColor(FLinearColor::White);
		ValueBox->SetSelectAllTextWhenFocused(true);
		ValueBox->OnTextCommitted.AddDynamic(this, &ThisClass::HandleTextCommitted);
		ValueSize->SetContent(ValueBox);
		FillSlot(Controls->AddChildToHorizontalBox(ValueSize), 0.f);
		break;
	}
	case ESettingRowType::Choice:
	{
		FillSlot(Controls->AddChildToHorizontalBox(USettingsTextButton::Create(*this, INVTEXT("<"), [this] { StepChoice(-1); })), 0.f);
		ChoiceText = WidgetTree->ConstructWidget<UTextBlock>();
		ChoiceText->SetFont(Font);
		ChoiceText->SetJustification(ETextJustify::Center);
		FillSlot(Controls->AddChildToHorizontalBox(ChoiceText), 1.f);
		FillSlot(Controls->AddChildToHorizontalBox(USettingsTextButton::Create(*this, INVTEXT(">"), [this] { StepChoice(1); })), 0.f);
		break;
	}
	case ESettingRowType::Key:
		KeyButton = USettingsTextButton::Create(*this, FText::GetEmpty(), [this] { OnKeyChangeRequested.ExecuteIfBound(Row); });
		FillSlot(Controls->AddChildToHorizontalBox(KeyButton), 1.f);
		FillSlot(Controls->AddChildToHorizontalBox(USettingsTextButton::Create(*this, LOCTEXT("ResetKey", "기본값"),
			[this] { OnKeyResetRequested.ExecuteIfBound(Row); })), 0.f);
		break;
	case ESettingRowType::Button:
		FillSlot(Controls->AddChildToHorizontalBox(USettingsTextButton::Create(*this, Row.Label, Row.Action)), 1.f);
		break;
	case ESettingRowType::Calibration:
		for (const float Shade : { 0.0006f, 0.004f, 0.03f })
		{
			UBorder* Outer = WidgetTree->ConstructWidget<UBorder>();
			Outer->SetBrushColor(FLinearColor::Black);
			Outer->SetPadding(FMargin(24.f));
			UBorder* Inner = WidgetTree->ConstructWidget<UBorder>();
			Inner->SetBrushColor(FLinearColor(Shade, Shade, Shade));
			USizeBox* InnerSize = WidgetTree->ConstructWidget<USizeBox>();
			InnerSize->SetHeightOverride(56.f);
			Inner->SetContent(InnerSize);
			Outer->SetContent(Inner);
			FillSlot(Controls->AddChildToHorizontalBox(Outer), 1.f);
		}
		break;
	default:
		break;
	}
}

void USettingsEntryWidget::Refresh(const UFPSGameUserSettings& Settings)
{
	SetIsEnabled(!Row.IsEnabled || Row.IsEnabled(Settings));
	if (Slider)
	{
		const float Value = Row.Get(Settings);
		{
			// SetValue도 변경 알림을 보내므로 다시 저장하지 않게 막는다.
			TGuardValue<bool> Guard(bRefreshing, true);
			Slider->SetValue(Value);
		}
		ValueBox->SetText(FormatValue(Value));
	}
	else if (ChoiceText)
	{
		ChoiceIndex = FMath::RoundToInt(Row.Get(Settings));
		ChoiceText->SetText(Row.Options.IsValidIndex(ChoiceIndex) ? Row.Options[ChoiceIndex] : Row.CustomText);
	}
	else if (KeyButton)
	{
		KeyButton->SetText(GameKeyBindings::GetKeyText(UGameSettingsSubsystem::GetKey(GetOwningLocalPlayer(), Row.KeyId)));
	}
}

FText USettingsEntryWidget::FormatValue(float Value) const
{
	if (Row.bPercent) { return FText::FromString(FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Value * 100.f))); }
	return FText::FromString(Row.Step >= 1.f ? FString::FromInt(FMath::RoundToInt(Value)) : FString::Printf(TEXT("%.2f"), Value));
}

void USettingsEntryWidget::HandleSliderChanged(float Value)
{
	if (bRefreshing) { return; }
	const float Snapped = FMath::Clamp(FMath::GridSnap(Value, Row.Step), Row.Min, Row.Max);
	ValueBox->SetText(FormatValue(Snapped));
	OnChanged.ExecuteIfBound(Row, Snapped);
}

void USettingsEntryWidget::HandleTextCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	float Value = 0.f;
	const FString Number = Text.ToString().Replace(TEXT("%"), TEXT("")).TrimStartAndEnd();
	if (CommitMethod == ETextCommit::OnCleared || !LexTryParseString(Value, *Number) || !FMath::IsFinite(Value))
	{
		ValueBox->SetText(FormatValue(Slider->GetValue()));
		return;
	}
	if (Row.bPercent) { Value /= 100.f; }
	HandleSliderChanged(Value);
}

void USettingsEntryWidget::StepChoice(int32 Direction)
{
	if (Row.Options.IsEmpty()) { return; }
	const int32 Count = Row.Options.Num();
	const int32 Next = Row.Options.IsValidIndex(ChoiceIndex) ? (ChoiceIndex + Direction + Count) % Count : (Direction > 0 ? 0 : Count - 1);
	OnChanged.ExecuteIfBound(Row, Next);
}

void USettingsEntryWidget::NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseEnter(InGeometry, InMouseEvent);
	if (Row.Type == ESettingRowType::Header) { return; }
	Background->SetBrushColor(HoverColor);
	OnHovered.ExecuteIfBound(Row);
	if (Row.Type == ESettingRowType::Slider && GetIsEnabled())
	{
		if (ULocalPlayer* LocalPlayer = GetOwningLocalPlayer())
			if (UPlayerUISubsystem* UI = LocalPlayer->GetSubsystem<UPlayerUISubsystem>()) UI->PlayUISound(ESoundID::UI_Hover);
	}
}

void USettingsEntryWidget::NativeOnMouseLeave(const FPointerEvent& InMouseEvent)
{
	Super::NativeOnMouseLeave(InMouseEvent);
	Background->SetBrushColor(FLinearColor::Transparent);
}
#pragma endregion

#undef LOCTEXT_NAMESPACE
