#pragma once

#include "CoreMinimal.h"
#include "Settings/GameSettingsSubsystem.h"
#include "UI/BaseUIWidget.h"
#include "SettingsMenuWidget.generated.h"

class UBorder;
class UFPSGameUserSettings;
class UHorizontalBox;
class UScrollBox;
class USettingsEntryWidget;
class USettingsTextButton;
class UTextBlock;
struct FSettingRow;

enum class ESettingsTab : uint8
{
	Display,
	Graphics,
	Controls,
	Keys,
	Audio,
	Gameplay,
	Accessibility,
	Count,
	/** 첫 실행 때 한 번 보여 주는 화면. 탭 목록에는 나오지 않는다. */
	InitialSetup = Count
};

/**
 * 메인 메뉴와 일시정지 메뉴가 함께 쓰는 설정 화면. 레이아웃은 C++에서 만든다.
 * 값을 바꾸면 바로 미리 보여 주고, '적용'을 눌러야 저장한다. 버리면 화면을 연 때의 값으로 돌아간다.
 */
UCLASS()
class FPS_BORANAGAJIN_API USettingsMenuWidget : public UBaseUIWidget
{
	GENERATED_BODY()

public:
	virtual EUIType GetUIType() const override { return EUIType::SettingsMenu; }
	virtual bool Initialize() override;

	void OpenMenu(bool bInitialSetup);
	/** Esc와 일시정지 키. 키 입력 대기 > 확인 창 > 설정 화면 순서로 하나씩 닫는다. */
	void HandleBack();
	void SelectTab(ESettingsTab Tab);

	/** 닫아도 되는 상태가 되면 호출된다. */
	FSimpleDelegate OnCloseRequested;

	/** 탭의 줄 구성. 화면 없이도 테스트할 수 있다. */
	static TArray<FSettingRow> BuildRows(ESettingsTab Tab);

protected:
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

private:
	struct FDialogButton
	{
		FText Label;
		TFunction<void()> Action;
		ESoundID ClickSound = ESoundID::UI_Click;
	};

	void RefreshRows();
	void HandleRowChanged(const FSettingRow& Row, float Value);
	void HandleRowHovered(const FSettingRow& Row);

	bool IsDirty() const;
	void CaptureSnapshot();
	void Apply();
	void Discard();
	void ResetTab(ESettingsTab Tab);
	void ResetAll();
	void AutoDetect();

	void BeginKeyCapture(const FSettingRow& Row);
	void EndKeyCapture(const FKey& Key);
	void RequestKey(FName RowId, const FKey& Key);

	void ShowDialog(const FText& Message, TArray<FDialogButton> Buttons);
	void CloseDialog();
	void ShowVideoConfirm();
	void FinishVideoConfirm(bool bKeep);
	void SetStatus(const FText& Text);

	ESettingsTab CurrentTab = ESettingsTab::Display;
	/** 키 입력을 기다리는 줄. None이면 대기 중이 아니다. */
	FName CapturingKeyId;
	/** 화면 설정을 되돌릴 실제 시각. 0이면 확인 중이 아니다. 게임이 멈춰도 흐른다. */
	double VideoConfirmDeadline = 0.0;

	/** 화면을 열었을 때(또는 마지막으로 적용했을 때)의 값 */
	UPROPERTY()
	TObjectPtr<UFPSGameUserSettings> Snapshot;
	FKeyBindingSnapshot KeySnapshot;

	UPROPERTY()
	TObjectPtr<UTextBlock> TitleText;
	UPROPERTY()
	TObjectPtr<UHorizontalBox> TabBar;
	UPROPERTY()
	TArray<TObjectPtr<USettingsTextButton>> TabButtons;
	UPROPERTY()
	TObjectPtr<UScrollBox> RowList;
	UPROPERTY()
	TArray<TObjectPtr<USettingsEntryWidget>> Entries;
	UPROPERTY()
	TObjectPtr<UTextBlock> DescriptionText;
	UPROPERTY()
	TObjectPtr<UTextBlock> StatusText;
	UPROPERTY()
	TObjectPtr<UHorizontalBox> FooterButtons;
	UPROPERTY()
	TObjectPtr<USettingsTextButton> SetupDoneButton;
	UPROPERTY()
	TObjectPtr<UBorder> Dialog;
	UPROPERTY()
	TObjectPtr<UTextBlock> DialogText;
	UPROPERTY()
	TObjectPtr<UHorizontalBox> DialogButtons;
};
