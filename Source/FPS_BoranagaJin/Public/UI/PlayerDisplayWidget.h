#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "Items/Weapons/WeaponAttachmentSlot.h"
#include "UI/WheelStyle.h"
#include "PlayerDisplayWidget.generated.h"

class UInventoryUIWidget;
class UInventorySlotWidget;
class UDragDropOperation;
class FNavigationConfig;
class UBackgroundBlur;
class UBorder;

struct FInventorySlot;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnHeadgearSlotTransferRequested, int32 ItemSlotIndex, bool bEquip);
DECLARE_MULTICAST_DELEGATE_FiveParams(FOnWeaponAttachmentTransferRequested, FName WeaponInventoryName,
    int32 WeaponIndex, EWeaponAttachmentSlot SlotType, int32 ItemIndex, bool bAttach);
DECLARE_MULTICAST_DELEGATE_SixParams(FOnWeaponAttachmentMoveRequested, FName FromInventoryName, int32 FromIndex,
    EWeaponAttachmentSlot FromSlot, FName ToInventoryName, int32 ToIndex, EWeaponAttachmentSlot ToSlot);
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnWeaponAttachmentDropRequested, FName WeaponInventoryName, int32 WeaponIndex,
    EWeaponAttachmentSlot SlotType);

UCLASS()
class FPS_BORANAGAJIN_API UPlayerDisplayWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	virtual bool Initialize() override;
	virtual void NativePreConstruct() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void BeginDestroy() override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual bool NativeOnDrop(const FGeometry& InGeometry, const FDragDropEvent& InDragDropEvent, UDragDropOperation* InOperation) override;
	virtual EUIType GetUIType() const override { return EUIType::Inventory; }
	UInventoryUIWidget* GetItemInventoryUIWidget() { return ItemInventoryUIWidget; }
	UInventoryUIWidget* GetPrimaryWeaponInventoryUIWidget() { return PrimaryWeaponInventoryUIWidget; }
	UInventoryUIWidget* GetSecondaryWeaponInventoryUIWidget() { return SecondaryWeaponInventoryUIWidget; }
	UInventoryUIWidget* GetHeadgearInventoryUIWidget() { return HeadgearInventoryUIWidget; }
	UInventoryUIWidget* GetMeleeWeaponInventoryUIWidget() { return MeleeWeaponInventoryUIWidget; }

	FOnHeadgearSlotTransferRequested OnHeadgearSlotTransferRequested;
	FOnWeaponAttachmentTransferRequested OnWeaponAttachmentTransferRequested;
	void RequestWeaponAttachmentTransfer(const UInventoryUIWidget& WeaponInventory, int32 WeaponIndex,
		EWeaponAttachmentSlot SlotType, const UInventoryUIWidget& Bag, int32 ItemIndex, bool bAttach);
	/** From an attachment slot of one weapon straight to one of another weapon. */
	FOnWeaponAttachmentMoveRequested OnWeaponAttachmentMoveRequested;
	void RequestWeaponAttachmentMove(const UInventoryUIWidget& From, int32 FromIndex, EWeaponAttachmentSlot FromSlot,
		const UInventoryUIWidget& To, int32 ToIndex, EWeaponAttachmentSlot ToSlot);
	/** An attachment released outside the inventory panels. */
	FOnWeaponAttachmentDropRequested OnWeaponAttachmentDropRequested;
	void RequestInventorySlotTransfer(const UInventoryUIWidget& Source, int32 FromIndex,
		const UInventoryUIWidget& Destination, int32 ToIndex);
public:
	void OpenInventory();
	void CloseInventory();
	bool IsInventoryOpen() const { return bInventoryOpen && IsInViewport() && IsVisible(); }
	void ResetInventoryInteraction();
	void ClaimItemTool(UInventorySlotWidget* Slot);
	void ReleaseItemTool(UInventorySlotWidget* Slot);
	void CloseActiveItemTool();
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|DragDrop")
	bool bAllowDropOnInventoryBackground = true;

	/** The game behind the inventory is blurred and darkened like behind the throwable weapon wheel. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look", meta = (ClampMin = "0.0", ClampMax = "100.0"))
	float BackgroundBlurStrength = WheelStyle::BlurStrength;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float BackgroundDarkness = WheelStyle::BackgroundDarkness;
	/** 0 = at once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Inventory|Look", meta = (ClampMin = "0.0", Units = "s"))
	float BackgroundFadeTime = WheelStyle::BackgroundFadeTime;
private:
	UPROPERTY(Transient)
	TObjectPtr<UBackgroundBlur> BackgroundBlur;
	UPROPERTY(Transient)
	TObjectPtr<UBorder> BackgroundShade;
	float OpenTime = 0.f;
	void UpdateBackground();

	bool bInventoryOpen = false;

	// Borrow Slate's existing navigation configuration while the inventory is open.
	// Do not replace it or modify arrow/gamepad navigation settings.
	TWeakPtr<FNavigationConfig> InventoryNavigationConfig;
	bool bOwnsTabNavigationOverride = false;
	bool bPreviousTabNavigation = true;
	void DisableInventoryTabNavigation();
	void RestoreInventoryTabNavigation();
	TWeakObjectPtr<UInventorySlotWidget> ActiveToolSlot;
	void ConfigureInventories();
	void SetInventoryInteractionEnabled(bool bEnabled);
	bool IsInventoryPanelPosition(const FVector2D& ScreenPosition) const;
protected:
	void ShowMouseCursor();
	void HideMouseCursor();
	void DisplayInventory();
public:
	UFUNCTION()
	void CreateItemInventorySlots(int32 InventorySlotCount);
	UFUNCTION()
	void UpdateItemInventorySlots(const TArray<FInventorySlot>& Inventory);
	UFUNCTION()
	void CreatePrimaryWeaponInventorySlots(int32 InventorySlotCount);
	UFUNCTION()
	void UpdatePrimaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory);
	UFUNCTION()
	void CreateSecondaryWeaponInventorySlots(int32 InventorySlotCount);
	UFUNCTION()
	void UpdateSecondaryWeaponInventorySlots(const TArray<FInventorySlot>& Inventory);
	void UpdateHeadgearInventorySlot(const FInventorySlot& HeadgearSlot);
	void UpdateMeleeWeaponInventorySlots(const TArray<FInventorySlot>& Inventory);
protected:
	UPROPERTY(EditAnywhere, BlueprintreadWrite, Category = "ItemInventoryUIWidget")
	TSubclassOf<UInventoryUIWidget> ItemInventoryUIWidgetClass;
	UPROPERTY(meta = (BindWidget))
	UInventoryUIWidget* ItemInventoryUIWidget = nullptr;
	UPROPERTY(EditAnywhere, BlueprintreadWrite, Category = "PrimaryWeaponInventoryUIWidget")
	TSubclassOf<UInventoryUIWidget> PrimaryWeaponInventoryUIWidgetClass;
	UPROPERTY(meta = (BindWidget))
	UInventoryUIWidget* PrimaryWeaponInventoryUIWidget = nullptr;
	UPROPERTY(EditAnywhere, BlueprintreadWrite, Category = "SecondaryWeaponInventoryUIWidget")
	TSubclassOf<UInventoryUIWidget> SecondaryWeaponInventoryUIWidgetClass;
	UPROPERTY(meta = (BindWidget))
	UInventoryUIWidget* SecondaryWeaponInventoryUIWidget = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UInventoryUIWidget> HeadgearInventoryUIWidget = nullptr;
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UInventoryUIWidget> MeleeWeaponInventoryUIWidget = nullptr;
};
