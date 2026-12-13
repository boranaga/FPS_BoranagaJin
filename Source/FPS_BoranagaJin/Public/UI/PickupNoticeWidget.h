#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "PickupNoticeWidget.generated.h"

class UTextBlock;

/** 줍기 실패 안내를 표시하는 위치. */
UENUM(BlueprintType)
enum class EPickupNoticeStyle : uint8
{
	// 화면 아래쪽에 별도 안내 위젯으로 표시한다.
	Screen UMETA(DisplayName = "화면 아래 안내"),
	// 상호작용 위젯의 NoticeText에 표시한다. NoticeText가 없으면 Screen 방식으로 표시한다.
	InteractionWidget UMETA(DisplayName = "상호작용 위젯")
};

/**
 * 화면 아래쪽에 잠깐 나타나는 안내 문구.
 * 레이아웃은 C++에서 만든다. 모양을 바꾸려면 NoticeText라는 TextBlock이 있는 Blueprint 자식 위젯을 사용한다.
 */
UCLASS()
class FPS_BORANAGAJIN_API UPickupNoticeWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	void ShowNotice(const FText& Message, float Duration);
	void HideNotice();
	virtual bool Initialize() override;
protected:
	virtual void NativeDestruct() override;

	UPROPERTY(BlueprintReadOnly, Category = "Notice", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;
private:
	FTimerHandle HideTimer;
};
