#include "Settings/GameKeyBindings.h"

#include "InputCoreTypes.h"

#define LOCTEXT_NAMESPACE "GameKeyBindings"

const TArray<FGameKeyBindingRow>& GameKeyBindings::GetRows()
{
	static const TArray<FGameKeyBindingRow> Rows = []
	{
		const FText Move = LOCTEXT("Move", "이동");
		const FText Combat = LOCTEXT("Combat", "전투");
		const FText Item = LOCTEXT("Item", "아이템");
		const FText UI = LOCTEXT("UI", "화면");
		return TArray<FGameKeyBindingRow>{
			{ "MoveForward", Move, LOCTEXT("MoveForward", "앞으로 이동"), { "MoveForward" } },
			{ "MoveBackward", Move, LOCTEXT("MoveBackward", "뒤로 이동"), { "MoveBackward" } },
			{ "MoveLeft", Move, LOCTEXT("MoveLeft", "왼쪽으로 이동"), { "MoveLeft" } },
			{ "MoveRight", Move, LOCTEXT("MoveRight", "오른쪽으로 이동"), { "MoveRight" } },
			{ "Jump", Move, LOCTEXT("Jump", "점프"), { "Jump" } },
			{ "Sprint", Move, LOCTEXT("Sprint", "달리기 / 대시"), { "Sprint" } },
			{ "Crouch", Move, LOCTEXT("Crouch", "앉기 / 슬라이드"), { "Crouch" } },
			{ "Prone", Move, LOCTEXT("Prone", "엎드리기 / 일어서기"), { "Prone" } },
			{ "LeanLeft", Move, LOCTEXT("LeanLeft", "왼쪽으로 기울이기"), { "LeanLeft" } },
			{ "LeanRight", Move, LOCTEXT("LeanRight", "오른쪽으로 기울이기"), { "LeanRight" } },

			{ "Fire", Combat, LOCTEXT("Fire", "사격"),
				{ "LeftSingleShot", "LeftBurstShot", "LeftFullAutoShot", "LeftCharge", "LeftHold", "LeftSwitchFireMode" } },
			{ "Aim", Combat, LOCTEXT("Aim", "조준 / 보조 사격"),
				{ "RightZoom", "RightSingleShot", "RightBurstShot", "RightFullAutoShot", "RightCharge", "RightHold", "RightSwitchFireMode" } },
			{ "Reload", Combat, LOCTEXT("Reload", "재장전"), { "Reload" } },
			{ "SwitchFireMode", Combat, LOCTEXT("SwitchFireMode", "발사 모드 전환"), { "SwitchFireMode" } },
			{ "Skill", Combat, LOCTEXT("Skill", "스킬"), { "Skill" } },
			{ "QuickMelee", Combat, LOCTEXT("QuickMelee", "빠른 근접 공격"), { "QuickMelee" } },

			{ "Interact", Item, LOCTEXT("Interact", "상호작용"), { "Interact" } },
			{ "SecondaryUse", Item, LOCTEXT("SecondaryUse", "손전등 / 보조 동작"), { "SecondaryUse" } },
			{ "NightVision", Item, LOCTEXT("NightVision", "야간 투시경 켜기 / 끄기"), { "NightVision" } },
			{ "Slot1", Item, LOCTEXT("Slot1", "슬롯 1"), { "Slot1" } },
			{ "Slot2", Item, LOCTEXT("Slot2", "슬롯 2"), { "Slot2" } },
			{ "Slot3", Item, LOCTEXT("Slot3", "슬롯 3"), { "Slot3" } },
			{ "Slot4", Item, LOCTEXT("Slot4", "슬롯 4"), { "Slot4" } },
			{ "Slot5", Item, LOCTEXT("Slot5", "슬롯 5"), { "Slot5" } },
			{ "Slot6", Item, LOCTEXT("Slot6", "슬롯 6"), { "Slot6" } },
			{ "ThrowableInventory", Item, LOCTEXT("ThrowableInventory", "투척 무기 선택"), { "ThrowableInventory" } },

			{ "Inventory", UI, LOCTEXT("Inventory", "인벤토리"), { "Inventory" } },
			{ "VitalBars", UI, LOCTEXT("VitalBars", "체력 / 스태미나 바 켜기 / 끄기"), { "VitalBars" } },
		};
	}();
	return Rows;
}

const FGameKeyBindingRow* GameKeyBindings::FindRow(FName Id)
{
	return GetRows().FindByPredicate([Id](const FGameKeyBindingRow& Row) { return Row.Id == Id; });
}

bool GameKeyBindings::IsBindableKey(const FKey& Key)
{
	return Key.IsValid() && Key != EKeys::Escape && Key != EKeys::AnyKey && Key != EKeys::MouseScrollUp && Key != EKeys::MouseScrollDown &&
		!Key.IsGamepadKey() && !Key.IsTouch() && !Key.IsGesture() && !Key.IsAnalog();
}

FText GameKeyBindings::GetKeyText(const FKey& Key)
{
	return Key.IsValid() ? Key.GetDisplayName() : LOCTEXT("Unbound", "없음");
}

#undef LOCTEXT_NAMESPACE
