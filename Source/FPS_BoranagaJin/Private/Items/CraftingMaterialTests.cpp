// FPS.CraftingMaterial.*: the six ingredients of Docs/ItemCraftingSystem.md.
#include "Characters/Player/CharacterPlayer.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "Items/CraftingMaterialItem.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Spawn/ItemSpawnConfig.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableTestScope.h"
#include "Misc/CommandLine.h"
#include "ObjectPoolSubsystem.h"
#include "PlayerUISubsystem.h"
#include "SaveSystem/InventorySaveData.h"
#include "Tests/AutomationCommon.h"
#include "UI/InventorySlotWidget.h"
#include "UnrealClient.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace CraftingMaterialTests
{
	struct FMaterial { const TCHAR* Name; const TCHAR* ID; EItemName ItemName; };
	const FMaterial Materials[] = {
		{ TEXT("Sensor"), TEXT("Material_SensorUnit"), EItemName::ItemName_Sensor },
		{ TEXT("Adhesive"), TEXT("Material_Adhesive"), EItemName::ItemName_Adhesive },
		{ TEXT("Ethanol"), TEXT("Material_Ethanol"), EItemName::ItemName_Ethanol },
		{ TEXT("Metal"), TEXT("Material_MetalPart"), EItemName::ItemName_Metal },
		{ TEXT("Plastic"), TEXT("Material_Plastic"), EItemName::ItemName_Plastic },
		{ TEXT("Oil"), TEXT("Material_Oil"), EItemName::ItemName_Oil } };

	UClass* PickupClass(const FMaterial& Material)
	{
		return LoadClass<AItemPickUp>(nullptr, *FString::Printf(TEXT("/Game/BORANAGA/Items/ItemPickUp/BP_PickUp_%s.BP_PickUp_%s_C"), Material.Name, Material.Name));
	}

	bool PickUp(const ThrowableTests::FScope& Scope, const FMaterial& Material)
	{
		AItemPickUp* Item = Scope.World->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(PickupClass(Material), FVector(100, 0, ThrowableTests::FloorZ), FRotator::ZeroRotator, true);
		if (!Item || Scope.Player->GetInventorySystemComponent()->TryStorePickup(Item, 0.f) != EPickupResult::Stored) { return false; }
		Item->DeactivateItemPickUp();
		return true;
	}
}

#define MATERIAL_TEST(ClassName, Name) IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(ClassName, ThrowableTests::FTestBase, "FPS.CraftingMaterial." Name, \
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

MATERIAL_TEST(FCraftingMaterialAssetsTest, "Assets")
bool FCraftingMaterialAssetsTest::RunTest(const FString& Parameters)
{
	const UDataTable* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/BORANAGA/DataTables/DT_Item.DT_Item"));
	const UItemSpawnConfig* Config = LoadObject<UItemSpawnConfig>(nullptr, TEXT("/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default.DA_ItemSpawnConfig_Default"));
	if (!TestNotNull(TEXT("DT_Item"), Table) || !TestNotNull(TEXT("Spawn config"), Config)) { return false; }
	TSet<UTexture2D*> Icons;
	TSet<UStaticMesh*> Meshes;
	for (const CraftingMaterialTests::FMaterial& Material : CraftingMaterialTests::Materials)
	{
		const FString Name = Material.Name;
		const UClass* Class = CraftingMaterialTests::PickupClass(Material);
		if (!TestNotNull(Name, Class)) { continue; }
		const AItemPickUp* Pickup = GetDefault<AItemPickUp>(const_cast<UClass*>(Class));
		const AItem* Item = Pickup->GetItemClass() ? Pickup->GetItemClass().GetDefaultObject() : nullptr;
		if (!TestTrue(Name + TEXT(": gives a crafting material"), Item && Item->IsA<ACraftingMaterialItem>())) { continue; }
		TestEqual(Name + TEXT(": ID"), Item->GetItemID(), FName(Material.ID));
		TestTrue(Name + TEXT(": names"), Item->GetItemName() == Material.ItemName && Pickup->GetItemName() == Material.ItemName);
		TestEqual(Name + TEXT(": shown name"), Item->GetItemDisplayName().ToString(), Name);
		TestTrue(Name + TEXT(": both Blueprints point at each other"), UItemSpawnConfig::HasValidPickUp(*Item->GetClass()));
		TestTrue(Name + TEXT(": stackable"), Pickup->IsStackable());
		TestFalse(Name + TEXT(": not in random spawns"), Item->CanRandomSpawn() || Config->ItemPool.ContainsByPredicate([&](const FItemSpawnPoolEntry& Entry) { return Entry.ItemClass == Item->GetClass(); }));
		const FItemData* Row = Table->FindRow<FItemData>(Material.ID, TEXT("CraftingMaterial"));
		if (TestTrue(Name + TEXT(": row with an icon"), Row && Row->ItemImage && Row->ItemName == Material.ItemName)) { Icons.Add(Row->ItemImage); }
		const FBox Box = Pickup->GetItemBox();
		TestTrue(FString::Printf(TEXT("%s: size %s"), *Name, *Box.GetSize().ToString()), Box.GetSize().GetMax() > 10.0 && Box.GetSize().GetMax() < 30.0);
		for (const UActorComponent* Component : Pickup->GetComponents())
		{
			const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Component);
			if (Mesh && Mesh->GetStaticMesh()) { Meshes.Add(Mesh->GetStaticMesh()); }
		}
	}
	TestEqual(TEXT("Each has its own icon"), Icons.Num(), 6);
	TestEqual(TEXT("Each has its own mesh"), Meshes.Num(), 6);
	return true;
}

MATERIAL_TEST(FCraftingMaterialInventoryTest, "PickUpStackUseSaveDrop")
bool FCraftingMaterialInventoryTest::RunTest(const FString& Parameters)
{
	const ThrowableTests::FScope Scope;
	UInventorySystemComponent* Inventory = Scope.Player->GetInventorySystemComponent();
	for (const CraftingMaterialTests::FMaterial& Material : CraftingMaterialTests::Materials)
	{
		for (int32 Count = 0; Count < 3; ++Count) { TestTrue(FString(Material.Name) + TEXT(": picked up"), CraftingMaterialTests::PickUp(Scope, Material)); }
	}
	const auto CheckAll = [&](const TCHAR* When)
	{
		int32 Used = 0;
		for (const FInventorySlot& Slot : *Inventory->GetInventoryConst(EInventoryName::Item)) { Used += Slot.IsEmpty() ? 0 : 1; }
		TestEqual(FString(When) + TEXT(": one slot each"), Used, 6);
		for (const CraftingMaterialTests::FMaterial& Material : CraftingMaterialTests::Materials)
			TestEqual(FString(When) + TEXT(": ") + Material.Name, Inventory->GetItemNumByID(Material.ID), 3);
	};
	CheckAll(TEXT("Picked up"));
	UClass* SlotClass = LoadClass<UInventorySlotWidget>(nullptr, TEXT("/Game/BORANAGA/UI/WBP_InventorySlot.WBP_InventorySlot_C"));
	UInventorySlotWidget* SlotWidget = SlotClass ? CreateWidget<UInventorySlotWidget>(Scope.World, SlotClass) : nullptr;
	if (!TestNotNull(TEXT("Slot widget"), SlotWidget)) { return false; }
	for (const FInventorySlot& Slot : *Inventory->GetInventoryConst(EInventoryName::Item)) { TestTrue(TEXT("Icon in the slot"), Slot.IsEmpty() || SlotWidget->ResolveItemIcon(*Slot.Item)); }
	for (int32 Index = 0; Index < 6; ++Index) { Scope.Player->OnInventorySlotUseRequestedDelegate.Broadcast(TEXT("ItemInventory"), Index); }
	CheckAll(TEXT("Used"));

	TArray<FInventorySlotSaveData> Saved;
	TestTrue(TEXT("Saved"), Inventory->WriteInventorySaveData(Saved, EInventoryName::Item));
	TestTrue(TEXT("Loaded"), Inventory->RestoreInventoryFromSaveData(Saved, EInventoryName::Item));
	CheckAll(TEXT("Loaded"));

	for (int32 Index = 0; Index < 6; ++Index) { Scope.Player->OnInventorySlotDropRequestedDelegate.Broadcast(TEXT("ItemInventory"), Index); }
	int32 Dropped = 0;
	for (TActorIterator<AItemPickUp> It(Scope.World); It; ++It) { Dropped += It->IsActiveInPool() && It->HasDroppedItemState() ? 1 : 0; }
	TestTrue(TEXT("Dropped on the floor"), Dropped >= 6);
	for (const CraftingMaterialTests::FMaterial& Material : CraftingMaterialTests::Materials) { TestTrue(FString(Material.Name) + TEXT(": dropped"), Inventory->GetItemNumByID(Material.ID) < 3); }
	return true;
}

#undef MATERIAL_TEST

// Shows the materials in the real inventory. -CraftingShots=<folder> saves the screen:
// UnrealEditor-Cmd <project> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -RenderOffscreen -userdir=<folder> -ExecCmds="Automation RunTests FPS.CraftingMaterialRuntime; Quit"
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FCraftingMaterialScreenTest, ThrowableTests::FTestBase, "FPS.CraftingMaterialRuntime.Inventory",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FCraftingMaterialScreenTest::RunTest(const FString& Parameters)
{
	const auto LocalPlayer = [] { return GEngine->GameViewport ? GEngine->GetFirstGamePlayer(GEngine->GameViewport) : nullptr; };
	const auto Player = [LocalPlayer]
	{
		const APlayerController* Controller = LocalPlayer() ? LocalPlayer()->GetPlayerController(nullptr) : nullptr;
		return Controller ? Cast<ACharacterPlayer>(Controller->GetPawn()) : nullptr;
	};
	const auto Step = [](TFunction<void()> Action, float Wait)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Action] { Action(); return true; }));
		ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(Wait));
	};
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Player] { return Player() && Player()->HasActorBegunPlay(); }, [this] { AddError(TEXT("Needs a map with a player")); return true; }, 60.f));
	ADD_LATENT_AUTOMATION_COMMAND(FEngineWaitLatentCommand(3.f));
	Step([this, Player]
	{
		for (const CraftingMaterialTests::FMaterial& Material : CraftingMaterialTests::Materials)
		{
			AItemPickUp* Item = Player()->GetWorld()->GetSubsystem<UObjectPoolSubsystem>()->SpawnFromPool<AItemPickUp>(CraftingMaterialTests::PickupClass(Material), Player()->GetActorLocation(), FRotator::ZeroRotator, true);
			if (TestTrue(Material.Name, Item && Player()->GetInventorySystemComponent()->TryStorePickup(Item) == EPickupResult::Stored)) { Item->DeactivateItemPickUp(); }
		}
	}, 1.f);
	Step([LocalPlayer] { LocalPlayer()->GetSubsystem<UPlayerUISubsystem>()->OpenInventory(); }, 1.5f);
	Step([]
	{
		FString Folder;
		if (FParse::Value(FCommandLine::Get(), TEXT("CraftingShots="), Folder)) { FScreenshotRequest::RequestScreenshot(Folder / TEXT("Materials.png"), true, false); }
	}, 1.f);
	return true;
}
#endif
