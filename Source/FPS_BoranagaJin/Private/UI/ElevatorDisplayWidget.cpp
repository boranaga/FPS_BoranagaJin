#include "UI/ElevatorDisplayWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"

#define LOCTEXT_NAMESPACE "ElevatorDisplay"

bool UElevatorDisplayWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	if (StatusMessages.IsEmpty())
	{
		StatusMessages.Add(EElevatorDisplayStatus::GoingUp, LOCTEXT("GoingUp", "올라갑니다"));
		StatusMessages.Add(EElevatorDisplayStatus::GoingDown, LOCTEXT("GoingDown", "내려갑니다"));
		StatusMessages.Add(EElevatorDisplayStatus::DoorOpening, LOCTEXT("DoorOpening", "문이 열립니다"));
		StatusMessages.Add(EElevatorDisplayStatus::DoorClosing, LOCTEXT("DoorClosing", "문이 닫힙니다"));
		StatusMessages.Add(EElevatorDisplayStatus::OutOfService, LOCTEXT("OutOfService", "운행 정지"));
	}
	// Blueprint 자식 위젯에 레이아웃이 있으면 그대로 사용한다.
	if (WidgetTree && !WidgetTree->RootWidget) { BuildLayout(); }
	if (ShownFloor.IsEmpty()) { ShownFloor = FText::AsNumber(1); } // 에디터 미리보기
	ApplyState();
	return true;
}

void UElevatorDisplayWidget::BuildLayout()
{
	const auto MakeText = [this](const FText& Text, int32 Size)
	{
		UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>();
		Block->SetText(Text);
		Block->SetJustification(ETextJustify::Center);
		FSlateFontInfo Font = Block->GetFont();
		Font.Size = Size;
		Block->SetFont(Font);
		return Block;
	};

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor::Black);
	Background->SetPadding(FMargin(12.f, 8.f));
	Background->SetHorizontalAlignment(HAlign_Fill);
	Background->SetVerticalAlignment(VAlign_Fill);
	WidgetTree->RootWidget = Background;

	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Background->SetContent(Rows);
	UHorizontalBox* Top = WidgetTree->ConstructWidget<UHorizontalBox>();
	Rows->AddChildToVerticalBox(Top)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	// 화살표는 이 칸 안에서만 흐른다.
	USizeBox* ArrowBox = WidgetTree->ConstructWidget<USizeBox>();
	ArrowBox->SetWidthOverride(100.f);
	ArrowBox->SetClipping(EWidgetClipping::ClipToBounds);
	Top->AddChildToHorizontalBox(ArrowBox);
	UOverlay* Arrows = WidgetTree->ConstructWidget<UOverlay>();
	ArrowBox->SetContent(Arrows);
	UpArrow = MakeText(FText::FromString(TEXT("\u25B2")), 62);
	DownArrow = MakeText(FText::FromString(TEXT("\u25BC")), 62);
	for (UTextBlock* Arrow : { UpArrow.Get(), DownArrow.Get() })
	{
		UOverlaySlot* ArrowSlot = Arrows->AddChildToOverlay(Arrow);
		ArrowSlot->SetHorizontalAlignment(HAlign_Center);
		ArrowSlot->SetVerticalAlignment(VAlign_Center);
	}

	// 긴 층 이름은 칸에 맞게 줄어든다.
	UScaleBox* FloorBox = WidgetTree->ConstructWidget<UScaleBox>();
	FloorBox->SetStretch(EStretch::ScaleToFit);
	FloorBox->SetStretchDirection(EStretchDirection::DownOnly);
	UHorizontalBoxSlot* FloorSlot = Top->AddChildToHorizontalBox(FloorBox);
	FloorSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	FloorSlot->SetHorizontalAlignment(HAlign_Fill);
	FloorSlot->SetVerticalAlignment(VAlign_Fill);
	FloorText = MakeText(FText::GetEmpty(), 92);
	FloorBox->SetContent(FloorText);

	// 문구가 없을 때도 층 숫자의 자리가 바뀌지 않도록 높이를 고정한다.
	USizeBox* StatusBox = WidgetTree->ConstructWidget<USizeBox>();
	StatusBox->SetHeightOverride(40.f);
	Rows->AddChildToVerticalBox(StatusBox)->SetHorizontalAlignment(HAlign_Center);
	StatusText = MakeText(FText::GetEmpty(), 24);
	StatusBox->SetContent(StatusText);
}

void UElevatorDisplayWidget::ShowState(const FText& Floor, int32 Direction, bool bMoving, EElevatorDisplayStatus Status)
{
	if (ShownFloor.EqualTo(Floor) && ShownDirection == Direction && bShownMoving == bMoving && ShownStatus == Status) { return; }
	if (ShownDirection != Direction || bShownMoving != bMoving) { ArrowTime = 0.f; }
	ShownFloor = Floor;
	ShownDirection = Direction;
	bShownMoving = bMoving;
	ShownStatus = Status;
	ApplyState();
	OnDisplayChanged(ShownFloor, ShownDirection, ShownStatus);
}

void UElevatorDisplayWidget::ApplyState()
{
	const FSlateColor Color(ShownStatus == EElevatorDisplayStatus::OutOfService ? OutOfServiceColor : NormalColor);
	for (UTextBlock* Text : { FloorText.Get(), UpArrow.Get(), DownArrow.Get(), StatusText.Get() })
	{
		if (Text) { Text->SetColorAndOpacity(Color); }
	}
	if (FloorText) { FloorText->SetText(ShownFloor); }
	if (StatusText) { StatusText->SetText(StatusMessages.FindRef(ShownStatus)); }
	const auto ShowArrow = [](UTextBlock* Arrow, bool bShow)
	{
		if (!Arrow) { return; }
		// Hidden은 자리를 유지한다.
		Arrow->SetVisibility(bShow ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		Arrow->SetRenderTranslation(FVector2D::ZeroVector);
	};
	ShowArrow(UpArrow, ShownDirection > 0);
	ShowArrow(DownArrow, ShownDirection < 0);
}

void UElevatorDisplayWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UTextBlock* Arrow = ShownDirection > 0 ? UpArrow : DownArrow;
	if (!bShownMoving || ShownDirection == 0 || !Arrow) { return; }
	// 가운데에서 시작해 진행 방향으로 빠져나간 뒤 반대쪽에서 들어온다.
	ArrowTime += InDeltaTime;
	const float Phase = FMath::Frac(ArrowTime / FMath::Max(ArrowScrollTime, 0.1f) + 0.5f) - 0.5f;
	Arrow->SetRenderTranslation(FVector2D(0.0, -ShownDirection * Phase * ArrowScrollDistance));
}

#undef LOCTEXT_NAMESPACE
