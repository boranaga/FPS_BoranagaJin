
#include "UI/ThrowableWeaponInventoryWidget.h"
#include "UI/InventorySlotWidget.h"
#include "Items/InventorySlot.h"

#include "Components/WrapBox.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

void UThrowableWeaponInventoryWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
	SetUIType(EUIType::ThrowableWeaponInventory);
}

void UThrowableWeaponInventoryWidget::NativeConstruct()
{
	Super::NativeConstruct();
}

void UThrowableWeaponInventoryWidget::OpenUI()
{
	SetVisibility(ESlateVisibility::Visible);
}

void UThrowableWeaponInventoryWidget::CloseUI()
{
	SetVisibility(ESlateVisibility::Hidden);
}

void UThrowableWeaponInventoryWidget::ShowMouseCursor()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (PlayerController)
	{
		PlayerController->SetShowMouseCursor(true);
		FInputModeGameAndUI NewInputMode;
		PlayerController->SetInputMode(NewInputMode);
	}
}

void UThrowableWeaponInventoryWidget::HideMouseCursor()
{
	APlayerController* PlayerController = UGameplayStatics::GetPlayerController(GetWorld(), 0);
	if (PlayerController)
	{
		PlayerController->SetShowMouseCursor(false);
		FInputModeGameOnly NewInputMode;
		PlayerController->SetInputMode(NewInputMode);
	}
}

void UThrowableWeaponInventoryWidget::CreateInventorySlots(int32 InventorySlotCount)
{
	if (!WrapBoxInventory) return;

	WrapBoxInventory->ClearChildren();
	InventorySlotWidgets.Empty();

	for (int32 i = 0; i < InventorySlotCount; i++)
	{
		UInventorySlotWidget* NewInventorySlot = CreateWidget<UInventorySlotWidget>(GetWorld(), InventorySlotWidgetClass);
		if (!NewInventorySlot) { continue; }
		if (NewInventorySlot)
		{
			NewInventorySlot->SetIndex(i);

			NewInventorySlot->ConfigureAsThrowableWeaponSlot(this);
			InventorySlotWidgets.Add(NewInventorySlot);
			NewInventorySlot->SetVisibility(ESlateVisibility::Visible);
			WrapBoxInventory->AddChildToWrapBox(NewInventorySlot);
		}
	}
}

void UThrowableWeaponInventoryWidget::UpdateInventorySlots(const TArray<FInventorySlot>& Inventory)
{
	for (int32 i = 0; i < Inventory.Num(); i++)
	{
		if (!InventorySlotWidgets.IsValidIndex(i) || !InventorySlotWidgets[i]) { continue; }

		// 빈 슬롯도 갱신해야 버린 무기의 아이콘이 남지 않는다.
		if (Inventory[i].IsEmpty())
		{
			InventorySlotWidgets[i]->SetItemSlotData(NAME_None, 0);
		}
		else
		{
			InventorySlotWidgets[i]->SetItemSlotData(Inventory[i].ItemID, Inventory[i].Count());
		}
	}
}

void UThrowableWeaponInventoryWidget::RequestEquipSlot(int32 SlotIndex)
{
	if (SlotIndex == INDEX_NONE)
	{
		return;
	}

	OnThrowableWeaponEquipRequested.Broadcast(SlotIndex);
}