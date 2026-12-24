#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "ElevatorDisplayWidget.generated.h"

class UTextBlock;

/** 표시기에 보여 줄 내용 */
UENUM(BlueprintType)
enum class EElevatorDisplayStatus : uint8
{
	None,
	GoingUp,
	GoingDown,
	DoorOpening,
	DoorClosing,
	/** 정전되었거나 고장 난 상태 */
	OutOfService
};

/**
 * 엘리베이터 층 표시기 화면: 현재 층, 진행 방향, 운행 상태.
 * 모양은 C++에서 만든다. 바꾸려면 FloorText, UpArrow, DownArrow, StatusText라는 TextBlock이 있는
 * Blueprint 자식 위젯을 사용한다. 필요 없는 항목은 빼도 된다.
 */
UCLASS()
class FPS_BORANAGAJIN_API UElevatorDisplayWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;

	/** Direction: 1 위, -1 아래, 0 없음. bMoving: 화살표가 흐른다. */
	void ShowState(const FText& Floor, int32 Direction, bool bMoving, EElevatorDisplayStatus Status);

	UFUNCTION(BlueprintPure, Category = "Elevator Display")
	FText GetFloor() const { return ShownFloor; }
	UFUNCTION(BlueprintPure, Category = "Elevator Display")
	int32 GetDirection() const { return ShownDirection; }
	UFUNCTION(BlueprintPure, Category = "Elevator Display")
	EElevatorDisplayStatus GetStatus() const { return ShownStatus; }

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** 표시 내용이 바뀔 때의 추가 연출 */
	UFUNCTION(BlueprintImplementableEvent, Category = "Elevator Display")
	void OnDisplayChanged(const FText& Floor, int32 Direction, EElevatorDisplayStatus Status);

	UPROPERTY(BlueprintReadOnly, Category = "Elevator Display", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FloorText;
	UPROPERTY(BlueprintReadOnly, Category = "Elevator Display", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> UpArrow;
	UPROPERTY(BlueprintReadOnly, Category = "Elevator Display", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DownArrow;
	UPROPERTY(BlueprintReadOnly, Category = "Elevator Display", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator Display")
	FLinearColor NormalColor = FLinearColor(1.f, 0.35f, 0.02f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator Display")
	FLinearColor OutOfServiceColor = FLinearColor(0.5f, 0.f, 0.f);

	/** 상태별 문구. 비워 두면 그 상태에서는 문구가 나오지 않는다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator Display")
	TMap<EElevatorDisplayStatus, FText> StatusMessages;

	/** 이동 중 화살표가 한 번 흐르는 시간(초) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator Display", meta = (ClampMin = "0.1"))
	float ArrowScrollTime = 1.f;
	/** 이동 중 화살표가 흐르는 거리 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Elevator Display", meta = (ClampMin = "0.0"))
	float ArrowScrollDistance = 120.f;

private:
	void BuildLayout();
	void ApplyState();

	FText ShownFloor;
	int32 ShownDirection = 0;
	bool bShownMoving = false;
	EElevatorDisplayStatus ShownStatus = EElevatorDisplayStatus::None;
	float ArrowTime = 0.f;
};
