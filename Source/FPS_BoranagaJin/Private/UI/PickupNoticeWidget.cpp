#include "UI/PickupNoticeWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"

bool UPickupNoticeWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	// Blueprint 자식 위젯에 레이아웃이 있으면 그대로 사용한다.
	if (NoticeText || !WidgetTree || WidgetTree->RootWidget) { return true; }

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.6f));
	Background->SetPadding(FMargin(20.f, 10.f));
	UCanvasPanelSlot* BackgroundSlot = Root->AddChildToCanvas(Background);
	BackgroundSlot->SetAnchors(FAnchors(0.5f, 0.75f));
	BackgroundSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	BackgroundSlot->SetPosition(FVector2D::ZeroVector);
	BackgroundSlot->SetAutoSize(true);

	NoticeText = WidgetTree->ConstructWidget<UTextBlock>();
	FSlateFontInfo Font = NoticeText->GetFont();
	Font.Size = 20;
	NoticeText->SetFont(Font);
	NoticeText->SetJustification(ETextJustify::Center);
	Background->SetContent(NoticeText);
	return true;
}

void UPickupNoticeWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(HideTimer); }
	Super::NativeDestruct();
}

void UPickupNoticeWidget::ShowNotice(const FText& Message, float Duration)
{
	if (NoticeText) { NoticeText->SetText(Message); }
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(HideTimer, this, &UPickupNoticeWidget::HideNotice, FMath::Max(0.1f, Duration), false);
	}
}

void UPickupNoticeWidget::HideNotice()
{
	SetVisibility(ESlateVisibility::Collapsed);
}
