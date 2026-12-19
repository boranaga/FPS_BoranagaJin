#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "SoundSystem/SoundID.h"
#include "SettingsEntryWidget.generated.h"

class UBorder;
class UEditableTextBox;
class UFPSGameUserSettings;
class USlider;
class UTextBlock;

/** 클릭하면 Action을 실행하는 글자 버튼 */
UCLASS()
class FPS_BORANAGAJIN_API USettingsTextButton : public UButton
{
	GENERATED_BODY()

public:
	static USettingsTextButton* Create(UUserWidget& Owner, const FText& Text, TFunction<void()> InAction, ESoundID InClickSound = ESoundID::UI_Click);
	void SetText(const FText& Text);
	void SetSelected(bool bSelected);

private:
	UFUNCTION()
	void HandleClicked();
	UFUNCTION()
	void HandleHovered();
	void RequestSound(ESoundID SoundID) const;
	TWeakObjectPtr<UUserWidget> SoundOwner;
	ESoundID ClickSound = ESoundID::UI_Click;
	bool bSelectedForSound = false;

	UPROPERTY()
	TObjectPtr<UTextBlock> Label;
	TFunction<void()> Action;
};

enum class ESettingRowType : uint8
{
	Header,
	Slider,
	/** 켬/끔도 선택지 2개로 표현한다. */
	Choice,
	Key,
	Button,
	/** 밝기 보정용 문양 */
	Calibration
};

/** 설정 화면의 한 줄. 값은 설정 객체에서 읽고 쓰므로 기본값 객체에도 같은 줄을 쓸 수 있다. */
struct FSettingRow
{
	ESettingRowType Type = ESettingRowType::Header;
	FText Label;
	FText Description;

	TFunction<float(const UFPSGameUserSettings&)> Get;
	TFunction<void(UFPSGameUserSettings&, float)> Set;
	/** 비어 있으면 항상 사용 가능 */
	TFunction<bool(const UFPSGameUserSettings&)> IsEnabled;

	// Slider
	float Min = 0.f;
	float Max = 1.f;
	float Step = 0.01f;
	bool bPercent = false;

	// Choice. Get이 -1을 주면 CustomText를 보여 준다.
	TArray<FText> Options;
	FText CustomText;

	// Key
	FName KeyId;

	// Button
	TFunction<void()> Action;
};

DECLARE_DELEGATE_TwoParams(FOnSettingRowChanged, const FSettingRow&, float);
DECLARE_DELEGATE_OneParam(FOnSettingRowEvent, const FSettingRow&);

UCLASS()
class FPS_BORANAGAJIN_API USettingsEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** 화면에 추가하기 전에 한 번 호출한다. */
	void Build(const FSettingRow& InRow);
	void Refresh(const UFPSGameUserSettings& Settings);

	FOnSettingRowChanged OnChanged;
	FOnSettingRowEvent OnHovered;
	FOnSettingRowEvent OnKeyChangeRequested;
	FOnSettingRowEvent OnKeyResetRequested;

protected:
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

private:
	UFUNCTION()
	void HandleSliderChanged(float Value);
	UFUNCTION()
	void HandleTextCommitted(const FText& Text, ETextCommit::Type CommitMethod);
	void StepChoice(int32 Direction);
	FText FormatValue(float Value) const;

	FSettingRow Row;
	int32 ChoiceIndex = 0;
	bool bRefreshing = false;

	UPROPERTY()
	TObjectPtr<UBorder> Background;
	UPROPERTY()
	TObjectPtr<USlider> Slider;
	UPROPERTY()
	TObjectPtr<UEditableTextBox> ValueBox;
	UPROPERTY()
	TObjectPtr<UTextBlock> ChoiceText;
	UPROPERTY()
	TObjectPtr<USettingsTextButton> KeyButton;
};
