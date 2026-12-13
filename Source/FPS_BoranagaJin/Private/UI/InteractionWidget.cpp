


#include "UI/InteractionWidget.h"

#include "Animation/WidgetAnimation.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "TimerManager.h"
// #include "InterchangeResult.h"
//#include "Items/Projectile/Projectile.h"
//#include "Characters/Player/CharacterPlayer.h"
//#include "Characters/Player/PlayerMovementComponent.h"
//
//#include "Components/CanvasPanelSlot.h"
//#include "Components/Image.h"
//#include "Components/Overlay.h"
//#include "Components/ProgressBar.h"
//#include "Components/TextBlock.h"
//#include "Components/VerticalBox.h"


void UInteractionWidget::NativePreConstruct()
{
    Super::NativePreConstruct();
    SetUIType(EUIType::Interaction);
}

void UInteractionWidget::NativeConstruct()
{
    Super::NativeConstruct();
    HideNotice();
    //UE_LOG(LogTemp, Error, TEXT("UWeaponAimUIWidget::NativeConstruct()!!!"));
}

void UInteractionWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
}

void UInteractionWidget::NativeDestruct()
{
    if (UWorld* World = GetWorld()) { World->GetTimerManager().ClearTimer(NoticeTimer); }
    Super::NativeDestruct();
}

bool UInteractionWidget::ShowNotice(const FText& Message, float Duration)
{
    if (!NoticeText) { return false; }
    NoticeText->SetText(Message);
    NoticeText->SetVisibility(ESlateVisibility::HitTestInvisible);
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(NoticeTimer, this, &UInteractionWidget::HideNotice, FMath::Max(0.1f, Duration), false);
    }
    return true;
}

void UInteractionWidget::HideNotice()
{
    if (NoticeText) { NoticeText->SetVisibility(ESlateVisibility::Collapsed); }
}

void UInteractionWidget::PlayPopUpAnim()
{
    // 대상이 바뀌었으므로 이전 대상의 안내는 지운다.
    HideNotice();
    PlayAnimation(PopUp);
}

void UInteractionWidget::PlayPopUpAnimReverse()
{
    PlayAnimation(PopUp, EUMGSequencePlayMode::Reverse);
}