#include "Items/Spawn/ItemSpawnConfig.h"
#include "Items/Item.h"
#include "Items/ItemPickUp.h"
#include "Items/HeadgearItem.h"
#include "Items/Weapons/Weapon.h"
#include "Items/Weapons/Melee/MeleeWeapon.h"
#include "Items/Weapons/WeaponAttachmentItem.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "ItemSpawnConfig"

UItemSpawnConfig::UItemSpawnConfig()
{
	const auto AddRule = [this](TSubclassOf<AItem> BaseClass, float Ratio)
	{
		FItemSpawnCategoryRule& Rule = Categories.AddDefaulted_GetRef();
		Rule.BaseClass = BaseClass;
		Rule.Ratio = Ratio;
	};
	AddRule(AWeapon::StaticClass(), 30.f);
	AddRule(AThrowableWeapon::StaticClass(), 25.f);
	AddRule(AMeleeWeapon::StaticClass(), 8.f);
	AddRule(AWeaponAttachmentItem::StaticClass(), 10.f);
	AddRule(AHeadgearItem::StaticClass(), 5.f);
	// 다른 규칙에 속하지 않는 소모품을 모두 받는다.
	AddRule(AItem::StaticClass(), 30.f);

	RarityWeights.Add(EItemRarity::Common, 100.f);
	RarityWeights.Add(EItemRarity::Uncommon, 40.f);
	RarityWeights.Add(EItemRarity::Rare, 15.f);
	RarityWeights.Add(EItemRarity::Epic, 5.f);
	RarityWeights.Add(EItemRarity::Legendary, 1.f);
}

int32 UItemSpawnConfig::FindCategoryIndex(const UClass* ItemClass) const
{
	int32 BestIndex = INDEX_NONE;
	if (!ItemClass) return BestIndex;
	for (int32 Index = 0; Index < Categories.Num(); ++Index)
	{
		const UClass* BaseClass = Categories[Index].BaseClass;
		if (!BaseClass || !ItemClass->IsChildOf(BaseClass)) continue;
		// 후보는 모두 ItemClass의 조상이므로 서로도 상속 관계에 있다.
		if (BestIndex == INDEX_NONE)
		{
			BestIndex = Index;
			continue;
		}
		const UClass* CurrentBest = Categories[BestIndex].BaseClass;
		if (BaseClass != CurrentBest && BaseClass->IsChildOf(CurrentBest)) BestIndex = Index;
	}
	return BestIndex;
}

float UItemSpawnConfig::GetItemWeight(const FItemSpawnPoolEntry& Entry, const AItem& ItemDefaults) const
{
	if (Entry.WeightOverride > 0.f) return Entry.WeightOverride;
	if (ItemDefaults.GetSpawnWeightOverride() > 0.f) return ItemDefaults.GetSpawnWeightOverride();
	const float* Weight = RarityWeights.Find(ItemDefaults.GetRarity());
	return Weight ? FMath::Max(0.f, *Weight) : 0.f;
}

bool UItemSpawnConfig::HasValidPickUp(const UClass& ItemClass)
{
	const TSubclassOf<AItemPickUp> PickUpClass = ItemClass.GetDefaultObject<AItem>()->GetItemPickUpClass();
	if (!PickUpClass) return false;
	const AItemPickUp* PickUp = PickUpClass->GetDefaultObject<AItemPickUp>();
	// 탄창 픽업은 무기 클래스를 가리키지만 무기가 아닌 탄약만 준다.
	return PickUp->GetItemClass().Get() == &ItemClass && !PickUp->IsMagazine();
}

#if WITH_EDITOR
void UItemSpawnConfig::RefreshItemPoolFromAssetRegistry()
{
	const IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	TSet<FTopLevelAssetPath> DerivedPaths;
	Registry.GetDerivedClassNames({ AItem::StaticClass()->GetClassPathName() }, TSet<FTopLevelAssetPath>(), DerivedPaths);

	TArray<FTopLevelAssetPath> SortedPaths = DerivedPaths.Array();
	SortedPaths.Sort([](const FTopLevelAssetPath& A, const FTopLevelAssetPath& B) { return A.ToString() < B.ToString(); });

	Modify();
	int32 AddedCount = 0;
	for (const FTopLevelAssetPath& Path : SortedPaths)
	{
		// 네이티브 클래스에는 메시나 픽업이 없으므로 Blueprint만 후보로 삼는다.
		const FString PathString = Path.ToString();
		// 편집 중인 Blueprint의 SKEL_, REINST_ 임시 클래스도 레지스트리에 함께 나타난다.
		const FString ClassName = Path.GetAssetName().ToString();
		if (PathString.StartsWith(TEXT("/Script/")) || ClassName.StartsWith(TEXT("SKEL_")) || ClassName.StartsWith(TEXT("REINST_"))) continue;
		UClass* Class = LoadClass<AItem>(nullptr, *PathString);
		if (!Class || Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists)) continue;

		const AItem* Defaults = Class->GetDefaultObject<AItem>();
		if (!Defaults->CanRandomSpawn()) continue;
		if (!HasValidPickUp(*Class))
		{
			UE_LOG(LogTemp, Warning, TEXT("ItemSpawnConfig: %s의 ItemPickUpClass가 없거나 다른 아이템의 픽업이어서 ItemPool에 추가하지 않았습니다."), *PathString);
			continue;
		}
		const TSoftClassPtr<AItem> SoftClass(Class);
		if (ItemPool.ContainsByPredicate([&SoftClass](const FItemSpawnPoolEntry& Entry) { return Entry.ItemClass == SoftClass; })) continue;
		ItemPool.AddDefaulted_GetRef().ItemClass = SoftClass;
		++AddedCount;
	}
	MarkPackageDirty();
	UE_LOG(LogTemp, Log, TEXT("ItemSpawnConfig: %s의 ItemPool에 %d개를 추가했습니다."), *GetName(), AddedCount);
}

EDataValidationResult UItemSpawnConfig::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	const uint32 InitialErrors = Context.GetNumErrors();

	float RatioSum = 0.f;
	TSet<const UClass*> BaseClasses;
	for (const FItemSpawnCategoryRule& Rule : Categories)
	{
		RatioSum += FMath::Max(0.f, Rule.Ratio);
		const UClass* BaseClass = Rule.BaseClass;
		if (!BaseClass)
		{
			Context.AddError(LOCTEXT("MissingBaseClass", "Categories에 BaseClass가 비어 있는 항목이 있습니다."));
			continue;
		}
		const FText ClassName = FText::FromString(BaseClass->GetName());
		bool bAlreadyInSet = false;
		BaseClasses.Add(BaseClass, &bAlreadyInSet);
		if (bAlreadyInSet)
			Context.AddError(FText::Format(LOCTEXT("DuplicateCategory", "카테고리 {0}이(가) 중복되었습니다."), ClassName));
		if (Rule.MaxCount >= 0 && Rule.MinCount > Rule.MaxCount)
			Context.AddError(FText::Format(LOCTEXT("InvalidCounts", "카테고리 {0}의 MinCount가 MaxCount보다 큽니다."), ClassName));
	}
	if (RatioSum <= 0.f) Context.AddError(LOCTEXT("ZeroRatio", "카테고리 Ratio의 합이 0입니다."));

	TArray<int32> CandidateCounts;
	CandidateCounts.Init(0, Categories.Num());
	TMap<FSoftObjectPath, int32> MaxPerMapByItem;
	for (const FItemSpawnPoolEntry& Entry : ItemPool)
	{
		const FText ItemName = FText::FromString(Entry.ItemClass.ToString());
		const UClass* Class = Entry.ItemClass.LoadSynchronous();
		if (!Class)
		{
			Context.AddError(FText::Format(LOCTEXT("MissingItem", "ItemPool의 아이템 클래스를 불러올 수 없습니다: {0}"), ItemName));
			continue;
		}
		if (MaxPerMapByItem.Contains(Entry.ItemClass.ToSoftObjectPath()))
			Context.AddError(FText::Format(LOCTEXT("DuplicateItem", "ItemPool에 {0}이(가) 중복되었습니다."), ItemName));
		MaxPerMapByItem.Add(Entry.ItemClass.ToSoftObjectPath(), Entry.MaxPerMap);

		const AItem* Defaults = Class->GetDefaultObject<AItem>();
		const int32 CategoryIndex = FindCategoryIndex(Class);
		if (!Defaults->CanRandomSpawn())
			Context.AddWarning(FText::Format(LOCTEXT("RandomDisabled", "{0}은(는) bCanRandomSpawn이 false라서 랜덤 생성되지 않습니다."), ItemName));
		else if (!HasValidPickUp(*Class))
			Context.AddWarning(FText::Format(LOCTEXT("MissingPickup", "{0}의 ItemPickUpClass가 없거나 다른 아이템의 픽업이어서 랜덤 생성되지 않습니다."), ItemName));
		else if (CategoryIndex == INDEX_NONE)
			Context.AddWarning(FText::Format(LOCTEXT("MissingCategory", "{0}이(가) 속하는 카테고리가 없습니다."), ItemName));
		else if (GetItemWeight(Entry, *Defaults) <= 0.f)
			Context.AddWarning(FText::Format(LOCTEXT("ZeroWeight", "{0}의 생성 가중치가 0입니다."), ItemName));
		else
			++CandidateCounts[CategoryIndex];
	}
	for (int32 Index = 0; Index < Categories.Num(); ++Index)
	{
		const UClass* BaseClass = Categories[Index].BaseClass;
		if (BaseClass && Categories[Index].Ratio > 0.f && CandidateCounts[Index] == 0)
			Context.AddWarning(FText::Format(LOCTEXT("EmptyCategory", "카테고리 {0}에 생성할 수 있는 아이템이 없습니다."), FText::FromString(BaseClass->GetName())));
	}

	TSet<FSoftObjectPath> GuaranteedClasses;
	for (const FItemSpawnGuaranteedEntry& Entry : GuaranteedItems)
	{
		const FText ItemName = FText::FromString(Entry.ItemClass.ToString());
		const UClass* Class = Entry.ItemClass.LoadSynchronous();
		if (!Class)
		{
			Context.AddError(FText::Format(LOCTEXT("MissingGuaranteed", "GuaranteedItems의 아이템 클래스를 불러올 수 없습니다: {0}"), ItemName));
			continue;
		}
		bool bAlreadyInSet = false;
		GuaranteedClasses.Add(Entry.ItemClass.ToSoftObjectPath(), &bAlreadyInSet);
		if (bAlreadyInSet)
			Context.AddError(FText::Format(LOCTEXT("DuplicateGuaranteed", "GuaranteedItems에 {0}이(가) 중복되었습니다."), ItemName));
		if (!HasValidPickUp(*Class))
			Context.AddError(FText::Format(LOCTEXT("GuaranteedPickup", "필수 아이템 {0}의 ItemPickUpClass가 없거나 다른 아이템의 픽업입니다."), ItemName));
		const int32* MaxPerMap = MaxPerMapByItem.Find(Entry.ItemClass.ToSoftObjectPath());
		if (MaxPerMap && *MaxPerMap >= 0 && FMath::Max(Entry.MinCount, Entry.MaxCount) > *MaxPerMap)
			Context.AddError(FText::Format(LOCTEXT("GuaranteedOverMax", "필수 아이템 {0}의 개수가 MaxPerMap보다 큽니다."), ItemName));
	}

	return Context.GetNumErrors() > InitialErrors ? EDataValidationResult::Invalid
		: CombineDataValidationResults(SuperResult, EDataValidationResult::Valid);
}
#endif

#undef LOCTEXT_NAMESPACE
