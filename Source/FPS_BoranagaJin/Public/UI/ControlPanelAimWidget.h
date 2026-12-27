#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ControlPanelAimWidget.generated.h"

class UImage;

/**
 * 조작 패널을 볼 때 화면 중앙에 나타나는 점. 모니터에 포커싱한 동안에는 커서처럼 움직인다.
 * 모양은 C++에서 만든다. 바꾸려면 AimDot이라는 Image가 있는 Blueprint 자식 위젯을 사용한다.
 */
UCLASS()
class FPS_BORANAGAJIN_API UControlPanelAimWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;

	/** bOnButton: 누를 수 있는 버튼을 조준하고 있는지 */
	void ShowAim(bool bOnButton);
	void HideAim();
	/** 화면 중앙에서 점까지의 거리(슬레이트 단위). 위젯 전체를 옮기므로 Blueprint 자식 위젯에도 적용된다. */
	void SetAimPosition(const FVector2D& Position) { SetRenderTranslation(Position); }

	UFUNCTION(BlueprintPure, Category = "Control Panel")
	bool IsOnButton() const { return bIsOnButton; }

protected:
	/** 버튼을 조준하거나 벗어날 때의 추가 연출 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Control Panel")
	void OnAimStateChanged(bool bOnButton);

	UPROPERTY(BlueprintReadOnly, Category = "Control Panel", meta = (BindWidgetOptional))
	TObjectPtr<UImage> AimDot;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Panel")
	FLinearColor NormalColor = FLinearColor(1.f, 1.f, 1.f, 0.85f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Panel")
	FLinearColor OnButtonColor = FLinearColor(1.f, 0.45f, 0.f, 1.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Control Panel", meta = (ClampMin = "0.1"))
	float OnButtonScale = 1.5f;

private:
	void ApplyState();

	bool bIsOnButton = false;
};
