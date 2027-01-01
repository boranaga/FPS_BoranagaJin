#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "Items/ItemName.h"
#include "Styling/SlateBrush.h"
#include "UI/WheelStyle.h"
#include "InventorySlotWidget.generated.h"

class UInventoryUIWidget;
class AItem;
struct FInventorySlot;
class UTexture2D;
class UThrowableWeaponInventoryWidget;

class UTextBlock;
class UButton;
class UImage;
class UOverlay;
class UCanvasPanel;
class UCanvasPanelSlot;
class UBorder;

class UItemToolWidget;

UCLASS()
class FPS_BORANAGAJIN_API UInventorySlotWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnDragDetected(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent, UDragDropOperation*& OutOperation) override;
	virtual void NativeOnDragCancelled(const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;

	virtual void NativeOnMouseEnter(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseLeave(const FPointerEvent& InMouseEvent) override;

public:
	UPROPERTY(meta = (BindWidget))
	UTextBlock* TextItemQuantity;

	UPROPERTY(meta = (BindWidget))
	UButton* ButtonInventorySlot;

	UPROPERTY(meta = (BindWidget))
	UImage* ItemIcon;

	UPROPERTY(meta = (BindWidget))
	UOverlay* OverlayInventorySlot;

	UPROPERTY(meta = (BindWidget))
	UCanvasPanel* ItemToolCanvas;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItemTool")
	FVector2D ItemToolOffset = FVector2D(-50.f, -50.f);

public:
	void SetIndex(int32 InIndex);
	int32 GetIndex() const { return Index; }

	void SetOwnerInventoryWidget(UInventoryUIWidget* InOwner);
	void SetOwnerThrowableWeaponInventoryWidget() {}

protected:
	UPROPERTY()
	UInventoryUIWidget* OwnerInventoryWidget = nullptr;

public:
	UPROPERTY(EditAnywhere, Category = Weapon)
	TSoftObjectPtr<UDataTable> ItemDataTable;

	UPROPERTY()
	UDataTable* LoadedItemTable = nullptr;

protected:
	void LoadItemDataTable();

public:
	virtual void ClearItemSlotData();
	void SetItemSlotData(FName ItemDataRowName, int32 InItemNum = 1);
	virtual void SetItemSlotSnapshot(const FInventorySlot& Slot);
	UTexture2D* ResolveItemIcon(const AItem& Item);
	bool HasItem() const;
	uint64 GetDataRevision() const { return DataRevision; }
	UInventoryUIWidget* GetOwnerInventoryWidget() const { return OwnerInventoryWidget; }
	void ResetInteractionState();
	void CloseItemTool() { HideItemTool(); }

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItemTool", meta = (ClampMin = "0.01"))
	float ToolHideDelay = 0.15f;

protected:
	EItemName ItemName = EItemName::ItemName_None;
	int32 ItemNum = 0;
	int32 Index = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ItemInventoryUIWidget")
	TSubclassOf<UItemToolWidget> ItemToolWidgetClass;

	UPROPERTY()
	UItemToolWidget* ItemToolWidget = nullptr;

#pragma region ThrowableWeaponSlot
public:
	void ConfigureAsThrowableWeaponSlot(UThrowableWeaponInventoryWidget* InOwner);

protected:
	UPROPERTY()
	UThrowableWeaponInventoryWidget* OwnerThrowableWeaponInventoryWidget = nullptr;

	bool bIsThrowableWeaponSlot = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ThrowableWeaponSlot")
	FLinearColor ThrowableWeaponHoveredColor = FLinearColor(0.45f, 0.45f, 0.45f, 1.0f);

	FLinearColor DefaultSlotColor = FLinearColor::White;
#pragma endregion

#pragma region Look
public:
	/** Fill of the slot under the mouse or with an open item tool. Same as the sector picked in the throwable weapon wheel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look")
	FLinearColor HighlightColor = WheelStyle::ToBrushColor(WheelStyle::Highlight);
	/** Outline of the item in the selected quick slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look")
	FLinearColor EquippedColor = WheelStyle::ToBrushColor(WheelStyle::Equipped);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look", meta = (ClampMin = "0.0"))
	float EquippedOutlineWidth = 3.f;

	bool IsHighlighted() const { return bShownHighlighted; }
	bool IsShownEquipped() const { return bShownEquipped; }

private:
	/** The border inside ButtonInventorySlot. Its look in the Blueprint is the normal look of the slot. */
	UPROPERTY(Transient)
	TObjectPtr<UBorder> SlotBackground;
	FSlateBrush NormalBrush;
	FLinearColor NormalColor = FLinearColor::White;
	bool bShownHighlighted = false;
	bool bShownEquipped = false;

	bool IsInSelectedQuickSlot() const;
	void RefreshSlotLook();
#pragma endregion

protected:
	bool bMouseHoveredOnSlotWidget = false;
	bool bHasItem = false;
	bool bHasRuntimeItem = false;
	bool bDragArmed = false;
	uint64 DataRevision = 1;
	uint64 ArmedRevision = 0;
	uint64 ToolRevision = 0;
	FName CurrentItemID = NAME_None;
	FGuid CurrentInstanceID;
	TWeakObjectPtr<AItem> CurrentItem;
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> CurrentIcon = nullptr;
	bool CanInteract() const;
	void ApplySnapshot(FName RowName, EItemName Name, int32 Quantity, AItem* Item, UTexture2D* Icon, bool bOccupied);
	void RefreshSlotVisuals();
	void ScheduleHideTool();
	void DestroyItemTool();

	FTimerHandle HideToolWidgetTimerHandle;

protected:
	void SetItemData();

	void InitializeItemToolWidget();
	void SetItemToolPosition(const FGeometry& InGeometry);
	void DisplayItemTool();
	void HideItemTool();
	void CheckHideToolWidget();

	void OnMouseEnterToToolWidget();
	void OnMouseLeaveFromToolWidget();

	void OnUseItemRequested();
	void OnDropItemRequested();
	void OnReplaceBatteryRequested();
	/** Shows the battery button of an open or opening tool only if the item needs it. */
	void RefreshToolActions();
	/** The item the tool is about, normally the one in the slot. */
	virtual const AItem* GetToolItem() const { return CurrentItem.Get(); }
	/** True: the tool only opens for a battery replacement and has no other buttons. */
	virtual bool IsToolForBatteryOnly() const { return false; }
};
