#include "UI/RepairWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

bool URepairWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	if (TitleText || !WidgetTree || WidgetTree->RootWidget) { return true; }

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;
	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.55f));
	Background->SetPadding(FMargin(20.f, 10.f));
	UCanvasPanelSlot* BackgroundSlot = Root->AddChildToCanvas(Background);
	BackgroundSlot->SetAnchors(FAnchors(0.5f, 0.65f));
	BackgroundSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	BackgroundSlot->SetPosition(FVector2D::ZeroVector);
	BackgroundSlot->SetAutoSize(true);

	UVerticalBox* Lines = WidgetTree->ConstructWidget<UVerticalBox>();
	Background->SetContent(Lines);
	const auto AddText = [&](int32 Size)
	{
		UTextBlock* Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
		Text->SetJustification(ETextJustify::Center);
		Lines->AddChildToVerticalBox(Text)->SetHorizontalAlignment(HAlign_Center);
		return Text;
	};
	TitleText = AddText(20);
	DetailText = AddText(14);

	USizeBox* BarSize = WidgetTree->ConstructWidget<USizeBox>();
	BarSize->SetWidthOverride(320.f);
	BarSize->SetHeightOverride(10.f);
	ProgressBar = WidgetTree->ConstructWidget<UProgressBar>();
	ProgressBar->SetFillColorAndOpacity(FLinearColor(0.95f, 0.65f, 0.15f));
	BarSize->SetContent(ProgressBar);
	Lines->AddChildToVerticalBox(BarSize)->SetPadding(FMargin(0.f, 8.f, 0.f, 0.f));
	return true;
}

void URepairWidget::ShowRepair(const FText& Title, const FText& Detail, bool bProblem, float Progress)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (TitleText) { TitleText->SetText(Title); }
	if (DetailText)
	{
		DetailText->SetText(Detail);
		DetailText->SetColorAndOpacity(bProblem ? FLinearColor(1.f, 0.35f, 0.25f) : FLinearColor(0.8f, 0.8f, 0.8f));
	}
	if (ProgressBar)
	{
		ProgressBar->SetPercent(Progress);
		ProgressBar->SetVisibility(Progress > 0.f ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
