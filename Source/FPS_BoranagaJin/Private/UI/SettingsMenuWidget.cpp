#include "UI/SettingsMenuWidget.h"

#include "Framework/Application/SlateApplication.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/LocalPlayer.h"
#include "Settings/FPSGameUserSettings.h"
#include "Settings/GameKeyBindings.h"
#include "UI/SettingsEntryWidget.h"

#define LOCTEXT_NAMESPACE "SettingsMenu"

namespace
{
	constexpr double VideoConfirmSeconds = 15.0;

	FText GetTabName(ESettingsTab Tab)
	{
		switch (Tab)
		{
		case ESettingsTab::Display: return LOCTEXT("TabDisplay", "화면");
		case ESettingsTab::Graphics: return LOCTEXT("TabGraphics", "그래픽");
		case ESettingsTab::Controls: return LOCTEXT("TabControls", "조작");
		case ESettingsTab::Keys: return LOCTEXT("TabKeys", "키 설정");
		case ESettingsTab::Audio: return LOCTEXT("TabAudio", "오디오");
		case ESettingsTab::Gameplay: return LOCTEXT("TabGameplay", "게임플레이");
		case ESettingsTab::Accessibility: return LOCTEXT("TabAccessibility", "접근성");
		default: return FText::GetEmpty();
		}
	}

	UTextBlock* MakeText(UWidgetTree& Tree, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Text = Tree.ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = Size;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(Color);
		Text->SetAutoWrapText(true);
		return Text;
	}

	void AddButton(UHorizontalBox* Box, USettingsTextButton* Button)
	{
		Box->AddChildToHorizontalBox(Button)->SetPadding(FMargin(0.f, 0.f, 8.f, 0.f));
	}
}

#pragma region Layout
bool USettingsMenuWidget::Initialize()
{
	if (!Super::Initialize()) { return false; }
	if (!WidgetTree || WidgetTree->RootWidget) { return true; }
	SetIsFocusable(true);

	UOverlay* Root = WidgetTree->ConstructWidget<UOverlay>();
	WidgetTree->RootWidget = Root;

	UBorder* Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrushColor(FLinearColor(0.004f, 0.005f, 0.006f, 0.96f));
	Background->SetPadding(FMargin(80.f, 48.f));
	UOverlaySlot* BackgroundSlot = Root->AddChildToOverlay(Background);
	BackgroundSlot->SetHorizontalAlignment(HAlign_Fill);
	BackgroundSlot->SetVerticalAlignment(VAlign_Fill);

	UVerticalBox* Page = WidgetTree->ConstructWidget<UVerticalBox>();
	Background->SetContent(Page);

	TitleText = MakeText(*WidgetTree, 30, FLinearColor::White);
	Page->AddChildToVerticalBox(TitleText)->SetPadding(FMargin(0.f, 0.f, 0.f, 20.f));

	TabBar = WidgetTree->ConstructWidget<UHorizontalBox>();
	Page->AddChildToVerticalBox(TabBar)->SetPadding(FMargin(0.f, 0.f, 0.f, 16.f));
	for (int32 Index = 0; Index < static_cast<int32>(ESettingsTab::Count); ++Index)
	{
		const ESettingsTab Tab = static_cast<ESettingsTab>(Index);
		USettingsTextButton* Button = USettingsTextButton::Create(*this, GetTabName(Tab), [this, Tab] { SelectTab(Tab); }, ESoundID::UI_TabChange);
		TabButtons.Add(Button);
		AddButton(TabBar, Button);
	}

	UHorizontalBox* Body = WidgetTree->ConstructWidget<UHorizontalBox>();
	Page->AddChildToVerticalBox(Body)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	RowList = WidgetTree->ConstructWidget<UScrollBox>();
	Body->AddChildToHorizontalBox(RowList)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));

	USizeBox* SideSize = WidgetTree->ConstructWidget<USizeBox>();
	SideSize->SetWidthOverride(420.f);
	Body->AddChildToHorizontalBox(SideSize)->SetPadding(FMargin(40.f, 8.f, 0.f, 0.f));
	UVerticalBox* Side = WidgetTree->ConstructWidget<UVerticalBox>();
	SideSize->SetContent(Side);
	DescriptionText = MakeText(*WidgetTree, 16, FLinearColor(0.7f, 0.7f, 0.7f));
	Side->AddChildToVerticalBox(DescriptionText);
	StatusText = MakeText(*WidgetTree, 16, FLinearColor(0.9f, 0.6f, 0.25f));
	Side->AddChildToVerticalBox(StatusText)->SetPadding(FMargin(0.f, 20.f, 0.f, 0.f));

	FooterButtons = WidgetTree->ConstructWidget<UHorizontalBox>();
	Page->AddChildToVerticalBox(FooterButtons)->SetPadding(FMargin(0.f, 20.f, 0.f, 0.f));
	AddButton(FooterButtons, USettingsTextButton::Create(*this, LOCTEXT("Apply", "적용"), [this] { Apply(); }));
	AddButton(FooterButtons, USettingsTextButton::Create(*this, LOCTEXT("ResetTab", "이 탭 기본값"), [this]
	{
		ResetTab(CurrentTab);
		RefreshRows();
	}));
	AddButton(FooterButtons, USettingsTextButton::Create(*this, LOCTEXT("ResetAll", "전체 기본값"), [this]
	{
		ShowDialog(LOCTEXT("ResetAllConfirm", "모든 설정과 키를 기본값으로 바꿀까요?"),
			{ { LOCTEXT("ResetYes", "기본값으로"), [this] { ResetAll(); } }, { LOCTEXT("Cancel", "취소"), nullptr } });
	}));
	AddButton(FooterButtons, USettingsTextButton::Create(*this, LOCTEXT("Back", "뒤로"), [this] { HandleBack(); }, ESoundID::None));

	SetupDoneButton = USettingsTextButton::Create(*this, LOCTEXT("SetupDone", "완료"), [this] { HandleBack(); }, ESoundID::None);
	Page->AddChildToVerticalBox(SetupDoneButton)->SetHorizontalAlignment(HAlign_Left);

	// 확인 창과 키 입력 대기 화면
	Dialog = WidgetTree->ConstructWidget<UBorder>();
	Dialog->SetBrushColor(FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Dialog->SetHorizontalAlignment(HAlign_Center);
	Dialog->SetVerticalAlignment(VAlign_Center);
	Dialog->SetVisibility(ESlateVisibility::Collapsed);
	UOverlaySlot* DialogSlot = Root->AddChildToOverlay(Dialog);
	DialogSlot->SetHorizontalAlignment(HAlign_Fill);
	DialogSlot->SetVerticalAlignment(VAlign_Fill);

	UBorder* DialogPanel = WidgetTree->ConstructWidget<UBorder>();
	DialogPanel->SetBrushColor(FLinearColor(0.02f, 0.022f, 0.025f, 1.f));
	DialogPanel->SetPadding(FMargin(40.f, 30.f));
	Dialog->SetContent(DialogPanel);
	UVerticalBox* DialogBox = WidgetTree->ConstructWidget<UVerticalBox>();
	DialogPanel->SetContent(DialogBox);
	DialogText = MakeText(*WidgetTree, 18, FLinearColor::White);
	DialogText->SetAutoWrapText(false);
	DialogText->SetJustification(ETextJustify::Center);
	DialogBox->AddChildToVerticalBox(DialogText)->SetPadding(FMargin(0.f, 0.f, 0.f, 24.f));
	DialogButtons = WidgetTree->ConstructWidget<UHorizontalBox>();
	DialogBox->AddChildToVerticalBox(DialogButtons)->SetHorizontalAlignment(HAlign_Center);
	return true;
}

void USettingsMenuWidget::SelectTab(ESettingsTab Tab)
{
	CurrentTab = Tab;
	const bool bSetup = Tab == ESettingsTab::InitialSetup;
	TitleText->SetText(bSetup ? LOCTEXT("SetupTitle", "시작하기 전에") : LOCTEXT("Title", "설정"));
	TabBar->SetVisibility(bSetup ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	FooterButtons->SetVisibility(bSetup ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	SetupDoneButton->SetVisibility(bSetup ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	for (int32 Index = 0; Index < TabButtons.Num(); ++Index) { TabButtons[Index]->SetSelected(Index == static_cast<int32>(Tab)); }
	DescriptionText->SetText(bSetup ? LOCTEXT("SetupDesc", "나중에 설정 화면에서 언제든지 바꿀 수 있습니다.") : FText::GetEmpty());
	SetStatus(GIsEditor && (Tab == ESettingsTab::Display || Tab == ESettingsTab::Graphics)
		? LOCTEXT("EditorNotice", "에디터에서는 해상도, 품질, 프레임 제한을 저장만 하고 적용하지 않습니다.") : FText::GetEmpty());

	RowList->ClearChildren();
	Entries.Reset();
	for (FSettingRow& Row : BuildRows(Tab))
	{
		// 이 화면에 하나뿐인 버튼 항목
		if (Row.Type == ESettingRowType::Button) { Row.Action = [this] { AutoDetect(); }; }

		USettingsEntryWidget* Entry = CreateWidget<USettingsEntryWidget>(this, USettingsEntryWidget::StaticClass());
		Entry->Build(Row);
		Entry->OnChanged.BindUObject(this, &ThisClass::HandleRowChanged);
		Entry->OnHovered.BindUObject(this, &ThisClass::HandleRowHovered);
		Entry->OnKeyChangeRequested.BindUObject(this, &ThisClass::BeginKeyCapture);
		Entry->OnKeyResetRequested.BindWeakLambda(this, [this](const FSettingRow& KeyRow)
		{
			RequestKey(KeyRow.KeyId, UGameSettingsSubsystem::GetDefaultKey(GetOwningLocalPlayer(), KeyRow.KeyId));
		});
		RowList->AddChild(Entry);
		Entries.Add(Entry);
	}
	RowList->ScrollToStart();
	RefreshRows();
	// 포커스가 있던 줄이 사라져도 Esc를 계속 받는다.
	SetFocus();
}

void USettingsMenuWidget::RefreshRows()
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }
	for (USettingsEntryWidget* Entry : Entries) { Entry->Refresh(*Settings); }
}

void USettingsMenuWidget::HandleRowHovered(const FSettingRow& Row)
{
	DescriptionText->SetText(Row.Description);
}

void USettingsMenuWidget::SetStatus(const FText& Text)
{
	StatusText->SetText(Text);
}
#pragma endregion

#pragma region Values
void USettingsMenuWidget::OpenMenu(bool bInitialSetup)
{
	UGameSettingsSubsystem::RegisterInputContexts(GetOwningLocalPlayer());
	CaptureSnapshot();
	SelectTab(bInitialSetup ? ESettingsTab::InitialSetup : ESettingsTab::Display);
}

void USettingsMenuWidget::CaptureSnapshot()
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings) { return; }
	if (!Snapshot) { Snapshot = NewObject<UFPSGameUserSettings>(this); }
	Snapshot->CopyValuesFrom(*Settings);
	KeySnapshot = UGameSettingsSubsystem::CaptureKeys(GetOwningLocalPlayer());
}

bool USettingsMenuWidget::IsDirty() const
{
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	return Settings && Snapshot && (!Settings->HasSameValues(*Snapshot) ||
		!KeySnapshot.OrderIndependentCompareEqual(UGameSettingsSubsystem::CaptureKeys(GetOwningLocalPlayer())));
}

void USettingsMenuWidget::HandleRowChanged(const FSettingRow& Row, float Value)
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings || !Row.Set) { return; }
	Row.Set(*Settings, Value);
	if (UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this)) { Subsystem->ApplyPreview(); }
	RefreshRows();
}

void USettingsMenuWidget::Apply()
{
	UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this);
	if (!Subsystem) { return; }
	UGameSettingsSubsystem::SaveKeys(GetOwningLocalPlayer());
	const bool bNeedsConfirm = Subsystem->ApplyAndSave();
	CaptureSnapshot();
	RefreshRows();
	SetStatus(LOCTEXT("Applied", "설정을 저장했습니다."));
	if (bNeedsConfirm) { ShowVideoConfirm(); }
}

void USettingsMenuWidget::Discard()
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	if (!Settings || !Snapshot) { return; }
	Settings->CopyValuesFrom(*Snapshot);
	if (!UGameSettingsSubsystem::RestoreKeys(GetOwningLocalPlayer(), KeySnapshot) && !KeySnapshot.IsEmpty())
	{
		UE_LOG(LogTemp, Warning, TEXT("Settings: some keys could not be restored."));
	}
	if (UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this)) { Subsystem->ApplyPreview(); }
}

void USettingsMenuWidget::ResetTab(ESettingsTab Tab)
{
	UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this);
	if (!Settings || !Subsystem) { return; }

	if (Tab == ESettingsTab::Keys)
	{
		UGameSettingsSubsystem::ResetKeys(GetOwningLocalPlayer());
		return;
	}
	UFPSGameUserSettings* Defaults = NewObject<UFPSGameUserSettings>(this);
	Defaults->SetToDefaults();
	for (const FSettingRow& Row : BuildRows(Tab))
	{
		if (Row.Get && Row.Set) { Row.Set(*Settings, Row.Get(*Defaults)); }
	}
	// 품질의 기본값은 고정값이 아니라 이 컴퓨터에 맞는 단계다.
	if (Tab == ESettingsTab::Graphics) { Subsystem->RunAutoDetect(); }
	Subsystem->ApplyPreview();
}

void USettingsMenuWidget::ResetAll()
{
	for (int32 Index = 0; Index < static_cast<int32>(ESettingsTab::Count); ++Index) { ResetTab(static_cast<ESettingsTab>(Index)); }
	RefreshRows();
	SetStatus(LOCTEXT("ResetDone", "기본값으로 바꿨습니다. '적용'을 눌러야 저장됩니다."));
}

void USettingsMenuWidget::AutoDetect()
{
	if (UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this)) { Subsystem->RunAutoDetect(); }
	RefreshRows();
	SetStatus(LOCTEXT("DetectDone", "이 컴퓨터에 맞는 품질을 골랐습니다. '적용'을 눌러야 저장됩니다."));
}

void USettingsMenuWidget::HandleBack()
{
	if (!CapturingKeyId.IsNone()) { EndKeyCapture(EKeys::Invalid); return; }
	if (VideoConfirmDeadline > 0.0) { FinishVideoConfirm(false); return; }
	if (Dialog->IsVisible()) { CloseDialog(); return; }

	if (CurrentTab == ESettingsTab::InitialSetup)
	{
		if (UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get()) { Settings->bInitialSetupDone = true; }
		Apply();
		OnCloseRequested.ExecuteIfBound();
		return;
	}
	if (!IsDirty()) { OnCloseRequested.ExecuteIfBound(); return; }

	ShowDialog(LOCTEXT("Unsaved", "적용하지 않은 변경이 있습니다."), {
		{ LOCTEXT("ApplyAndClose", "적용"), [this]
		{
			Apply();
			if (VideoConfirmDeadline <= 0.0) { OnCloseRequested.ExecuteIfBound(); }
		}, ESoundID::None },
		{ LOCTEXT("DiscardAndClose", "버리기"), [this] { Discard(); OnCloseRequested.ExecuteIfBound(); }, ESoundID::None },
		{ LOCTEXT("KeepEditing", "계속 편집"), nullptr } });
}

void USettingsMenuWidget::NativeDestruct()
{
	// 맵 이동 등으로 화면이 강제로 닫히면 확인하지 않은 변경을 남기지 않는다.
	if (VideoConfirmDeadline > 0.0) { FinishVideoConfirm(false); }
	else if (IsDirty()) { Discard(); }
	Super::NativeDestruct();
}
#pragma endregion

#pragma region Dialog
void USettingsMenuWidget::ShowDialog(const FText& Message, TArray<FDialogButton> Buttons)
{
	DialogText->SetText(Message);
	DialogButtons->ClearChildren();
	for (const FDialogButton& Button : Buttons)
	{
		const TFunction<void()> Action = Button.Action;
		AddButton(DialogButtons, USettingsTextButton::Create(*this, Button.Label, [this, Action]
		{
			CloseDialog();
			if (Action) { Action(); }
		}, Button.ClickSound));
	}
	Dialog->SetVisibility(ESlateVisibility::Visible);
	SetFocus();
}

void USettingsMenuWidget::CloseDialog()
{
	Dialog->SetVisibility(ESlateVisibility::Collapsed);
	SetFocus();
}

void USettingsMenuWidget::ShowVideoConfirm()
{
	VideoConfirmDeadline = FPlatformTime::Seconds() + VideoConfirmSeconds;
	ShowDialog(FText::GetEmpty(), {
		{ LOCTEXT("KeepVideo", "유지"), [this] { FinishVideoConfirm(true); } },
		{ LOCTEXT("RevertVideo", "되돌리기"), [this] { FinishVideoConfirm(false); } } });
}

void USettingsMenuWidget::FinishVideoConfirm(bool bKeep)
{
	VideoConfirmDeadline = 0.0;
	CloseDialog();
	if (UGameSettingsSubsystem* Subsystem = UGameSettingsSubsystem::Get(this))
	{
		bKeep ? Subsystem->ConfirmVideoMode() : Subsystem->RevertVideoMode();
	}
	CaptureSnapshot();
	RefreshRows();
	SetStatus(bKeep ? LOCTEXT("VideoKept", "화면 설정을 저장했습니다.") : LOCTEXT("VideoReverted", "이전 화면 설정으로 되돌렸습니다."));
}

void USettingsMenuWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (VideoConfirmDeadline <= 0.0) { return; }
	const double Remaining = VideoConfirmDeadline - FPlatformTime::Seconds();
	if (Remaining <= 0.0) { FinishVideoConfirm(false); return; }
	DialogText->SetText(FText::Format(LOCTEXT("VideoConfirm", "이 화면 설정을 유지할까요?\n{0}초 뒤 이전 설정으로 돌아갑니다."), FMath::CeilToInt(Remaining)));
}
#pragma endregion

#pragma region Keys
void USettingsMenuWidget::BeginKeyCapture(const FSettingRow& Row)
{
	ShowDialog(FText::Format(LOCTEXT("PressKey", "[{0}]에 사용할 키나 마우스 버튼을 누르세요.\nEsc: 취소"), Row.Label), {});
	CapturingKeyId = Row.KeyId;
}

void USettingsMenuWidget::EndKeyCapture(const FKey& Key)
{
	const FName RowId = CapturingKeyId;
	CapturingKeyId = NAME_None;
	CloseDialog();
	if (Key.IsValid() && Key != EKeys::Escape) { RequestKey(RowId, Key); }
}

void USettingsMenuWidget::RequestKey(FName RowId, const FKey& Key)
{
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const FText KeyText = GameKeyBindings::GetKeyText(Key);
	if (!GameKeyBindings::IsBindableKey(Key) || UGameSettingsSubsystem::IsReservedKey(LocalPlayer, Key))
	{
		PlayUISound(ESoundID::UI_Error);
		SetStatus(FText::Format(LOCTEXT("KeyNotAllowed", "[{0}] 키는 사용할 수 없습니다."), KeyText));
		return;
	}

	const TArray<const FGameKeyBindingRow*> Conflicts = UGameSettingsSubsystem::FindConflicts(LocalPlayer, RowId, Key);
	const auto Assign = [this, RowId, Key, Conflicts]
	{
		const bool bAssigned = UGameSettingsSubsystem::AssignKey(GetOwningLocalPlayer(), RowId, Key);
		PlayUISound(bAssigned ? ESoundID::UI_Confirm : ESoundID::UI_Error);
		FText Status = bAssigned ? FText::GetEmpty() : LOCTEXT("KeyFailed", "키를 바꾸지 못했습니다. 이전 키를 유지합니다.");
		// 교체로 받은 키를 또 다른 기능이 함께 쓰고 있을 수 있다(재장전과 발사 모드는 기본 키가 같다).
		for (const FGameKeyBindingRow* Swapped : Conflicts)
		{
			const FKey SwappedKey = UGameSettingsSubsystem::GetKey(GetOwningLocalPlayer(), Swapped->Id);
			const TArray<const FGameKeyBindingRow*> Shared = UGameSettingsSubsystem::FindConflicts(GetOwningLocalPlayer(), Swapped->Id, SwappedKey);
			if (bAssigned && !Shared.IsEmpty())
			{
				Status = FText::Format(LOCTEXT("KeyShared", "[{0}] 키를 [{1}]와(과) [{2}]가 함께 사용합니다. 하나를 바꾸세요."),
					GameKeyBindings::GetKeyText(SwappedKey), Swapped->Label, Shared[0]->Label);
			}
		}
		SetStatus(Status);
		RefreshRows();
	};

	if (Conflicts.IsEmpty()) { Assign(); return; }

	TArray<FText> Names;
	for (const FGameKeyBindingRow* Conflict : Conflicts) { Names.Add(Conflict->Label); }
	ShowDialog(FText::Format(LOCTEXT("KeyConflict", "[{0}] 키는 이미 [{1}]에 사용 중입니다.\n교체하면 두 기능의 키를 서로 바꿉니다."),
		KeyText, FText::Join(INVTEXT(", "), Names)),
		{ { LOCTEXT("Swap", "교체"), Assign, ESoundID::None }, { LOCTEXT("Cancel", "취소"), nullptr } });
}

FReply USettingsMenuWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!CapturingKeyId.IsNone())
	{
		EndKeyCapture(InKeyEvent.GetKey());
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (!InKeyEvent.IsRepeat()) { HandleBack(); }
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

FReply USettingsMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// 설정 중에도 게임은 계속된다. 일시정지 키와 포커스 이동 키만 통과시켜 캐릭터가 움직이지 않게 한다.
	const bool bPassThrough = UGameSettingsSubsystem::IsReservedKey(GetOwningLocalPlayer(), InKeyEvent.GetKey())
		|| FSlateApplication::Get().GetNavigationDirectionFromKey(InKeyEvent) != EUINavigation::Invalid;
	return bPassThrough ? Super::NativeOnKeyDown(InGeometry, InKeyEvent) : FReply::Handled();
}

FReply USettingsMenuWidget::NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (!CapturingKeyId.IsNone())
	{
		EndKeyCapture(InMouseEvent.GetEffectingButton());
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(InGeometry, InMouseEvent);
}

FReply USettingsMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// 빈 곳을 눌러도 게임 화면으로 포커스가 넘어가지 않게 한다.
	SetFocus();
	return FReply::Handled();
}

FReply USettingsMenuWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}
#pragma endregion

#undef LOCTEXT_NAMESPACE
