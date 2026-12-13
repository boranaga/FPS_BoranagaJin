

#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "InteractionWidget.generated.h"

class ACharacterPlayer;

class UWidgetAnimation;
class UTextBlock;
//class UVerticalBox;
//class UImage;
//class UOverlay;
//class UProgressBar;
//class UTextBlock;

UCLASS()
class FPS_BORANAGAJIN_API UInteractionWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime);
	virtual EUIType GetUIType() const { return EUIType::Interaction; }
protected:
	UPROPERTY(meta = (BindWidgetAnim), Transient)
	UWidgetAnimation* PopUp;

	// 줍기 실패 안내를 표시할 TextBlock. 위젯 Blueprint에 같은 이름으로 추가하면 연결된다.
	UPROPERTY(BlueprintReadOnly, Category = "Interaction", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;

	//UPROPERTY(meta = (BindWidget))
	//UImage* Image = nullptr;
public:
	void PlayPopUpAnim();
	void PlayPopUpAnimReverse();

	// NoticeText가 없으면 false를 반환한다.
	bool ShowNotice(const FText& Message, float Duration);
	void HideNotice();
private:
	FTimerHandle NoticeTimer;
};
