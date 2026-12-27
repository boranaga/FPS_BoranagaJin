#pragma once

#include "CoreMinimal.h"
#include "BaseUIWidget.h"
#include "InventoryUIWidget.generated.h"


DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnSwapInventorySlotsRequested, FName TargetInventoryName, int32 FromIndex, int32 ToIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnDropInventorySlotRequested, FName TargetInventoryName, int32 SlotIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnUseInventorySlotRequested, FName TargetInventoryName, int32 SlotIndex);
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnReplaceBatteryRequested, FName TargetInventoryName, int32 SlotIndex);

class UInventorySlotWidget;
class UPlayerDisplayWidget;

class UWrapBox;

struct FInventorySlot;

UCLASS()
class FPS_BORANAGAJIN_API UInventoryUIWidget : public UBaseUIWidget
{
	GENERATED_BODY()
public:
	virtual void NativeDestruct() override;
public:
	FOnSwapInventorySlotsRequested OnSwapInventorySlotsRequestedDelegate;
	FOnDropInventorySlotRequested OnDropInventorySlotRequestedDelegate;
	FOnUseInventorySlotRequested OnUseInventorySlotRequestedDelegate;
	FOnReplaceBatteryRequested OnReplaceBatteryRequestedDelegate;
public:
	UPROPERTY(meta = (BindWidget))
	UWrapBox* WrapBoxInventory;

	UPROPERTY(EditAnywhere, BlueprintreadWrite, Category = "InventorySlotWidget")
	TSubclassOf<UInventorySlotWidget> InventorySlotWidgetClass;
protected:
	UPROPERTY()
	TArray<UInventorySlotWidget*> InventorySlotWidgets;

	//	UPROPERTY(EditAnywhere, Category = Weapon)
	//	TSoftObjectPtr<UDataTable> ItemDataTable;
	//	UPROPERTY() UDataTable* LoadedItemTable = nullptr;
	//protected:
	//	void LoadItemDataTable();
public:
	UPROPERTY(EditAnywhere)
	FName InventoryName;
public:
	UFUNCTION()
	void CreateInventorySlots(int32 InventorySlotCount);
	UFUNCTION()
	void UpdateInventorySlots(const TArray<FInventorySlot>& Inventory);
	void RequestSwapInventorySlots(int32 FromIndex, int32 ToIndex);
	void RequestDropInventorySlot(int32 SlotIndex);
	void RequestUseInventorySlot(int32 SlotIndex);
	void RequestReplaceBattery(int32 SlotIndex);
	bool IsScreenPositionInsideInventory(const FVector2D& ScreenPosition) const;
	void SetOwnerDisplay(UPlayerDisplayWidget* Display);
	UPlayerDisplayWidget* GetOwnerDisplay() const;
	bool IsInteractionEnabled() const;
	bool IsCurrentSlot(int32 SlotIndex, const UInventorySlotWidget* Slot) const;
	void SetInteractionEnabled(bool bEnabled);
	void ResetSlotInteractions();
	void ClaimItemTool(UInventorySlotWidget* Slot);
	void ReleaseItemTool(UInventorySlotWidget* Slot);
	void CloseActiveItemTool();
private:
	void RebuildInventorySlots(int32 SlotCount, const TArray<FInventorySlot>* Inventory);

	UPROPERTY(Transient)
	TWeakObjectPtr<UPlayerDisplayWidget> OwnerDisplay;
	TWeakObjectPtr<UInventorySlotWidget> ActiveToolSlot;
	bool bInteractionEnabled = true;
};
