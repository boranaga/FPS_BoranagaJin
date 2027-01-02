// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UI/BaseUIWidget.h"
#include "ItemToolWidget.generated.h"

DECLARE_MULTICAST_DELEGATE(FOnToolWidgetEnter);
DECLARE_MULTICAST_DELEGATE(FOnToolWidgetLeave);

DECLARE_MULTICAST_DELEGATE(FOnUseItemRequested);
DECLARE_MULTICAST_DELEGATE(FOnDropItemRequested);
DECLARE_MULTICAST_DELEGATE(FOnToolReplaceBatteryRequested);

class UItemActionWidget;

class UBorder;
class UTextBlock;

UCLASS()
class FPS_BORANAGAJIN_API UItemToolWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	FOnToolWidgetEnter OnToolWidgetEnter;
	FOnToolWidgetLeave OnToolWidgetLeave;

	FOnUseItemRequested OnUseItemRequested;
	FOnDropItemRequested OnDropItemRequested;
	FOnToolReplaceBatteryRequested OnReplaceBatteryRequested;

	virtual bool Initialize() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	//virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime);
	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

	//void SetInventoryIndex(int32 NewIndex);
protected:
	void OnUseClicked();
	void OnDropClicked();
	void OnReplaceBatteryClicked();
public:
	UPROPERTY(meta = (BindWidget))
	UBorder* Border_ItemTool;
	UPROPERTY(meta = (BindWidget))
	UTextBlock* TxtItemName;
	UPROPERTY(meta = (BindWidget))
	UItemActionWidget* ItemAction_Use;
	UPROPERTY(meta = (BindWidget))
	UItemActionWidget* ItemAction_Drop;
	/** Only shown for an item whose battery is low or empty. Created below ItemAction_Use if the Blueprint has none. */
	UPROPERTY(meta = (BindWidgetOptional))
	UItemActionWidget* ItemAction_ReplaceBattery = nullptr;

	void SetItemName(const FText& NewName);
	/** bHasBattery false: the button is shown, but cannot be clicked. */
	void SetReplaceBatteryAction(bool bShow, bool bHasBattery);
	/** Hides every other action for good. */
	void KeepOnlyReplaceBattery();
protected:
	bool bMouseHovered = false;
public:
	bool IsHoveredToolWidget() const { return bMouseHovered && IsVisible(); }
	void ResetHoverState() { bMouseHovered = false; }
	FVector2D GetToolDesiredSize() const;

	void SetItemToolPosition();
};
