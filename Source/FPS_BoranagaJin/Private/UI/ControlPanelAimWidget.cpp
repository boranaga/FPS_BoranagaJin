#include "UI/ControlPanelAimWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"

bool UControlPanelAimWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	// Blueprint 자식 위젯에 레이아웃이 있으면 그대로 사용한다.
	if (!AimDot && WidgetTree && !WidgetTree->RootWidget)
	{
		UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>();
		WidgetTree->RootWidget = Root;

		constexpr float Size = 8.f;
		AimDot = WidgetTree->ConstructWidget<UImage>();
		// 밝은 배경에서도 보이도록 어두운 테두리를 두른다.
		AimDot->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, Size * 0.5f, FLinearColor(0.f, 0.f, 0.f, 0.8f), 1.f, FVector2f(Size, Size)));
		UCanvasPanelSlot* DotSlot = Root->AddChildToCanvas(AimDot);
		DotSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		DotSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		DotSlot->SetPosition(FVector2D::ZeroVector);
		DotSlot->SetSize(FVector2D(Size, Size));
	}
	ApplyState();
	return true;
}

void UControlPanelAimWidget::ShowAim(bool bOnButton)
{
	SetVisibility(ESlateVisibility::HitTestInvisible);
	if (bIsOnButton == bOnButton) { return; }
	bIsOnButton = bOnButton;
	ApplyState();
	OnAimStateChanged(bIsOnButton);
}

void UControlPanelAimWidget::HideAim()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UControlPanelAimWidget::ApplyState()
{
	if (!AimDot) { return; }
	AimDot->SetColorAndOpacity(bIsOnButton ? OnButtonColor : NormalColor);
	AimDot->SetRenderScale(FVector2D(bIsOnButton ? OnButtonScale : 1.f));
}
