#include "Items/Spawn/ItemSpawnSubsystem.h"
#include "Items/Spawn/ItemSpawnPlanner.h"
#include "Items/Spawn/ItemSpawnPoint.h"
#include "Items/Item.h"
#include "Items/ItemPickUp.h"
#include "Instance/DefaultGameInstance.h"
#include "ObjectPoolSubsystem.h"
#include "Objects/Room.h"
#include "DrawDebugHelpers.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

#if WITH_EDITOR
#include "GameMapsSettings.h"
#endif

#define LOCTEXT_NAMESPACE "ItemSpawnSubsystem"

DEFINE_LOG_CATEGORY(LogItemSpawn);

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarItemSpawnDebug(
	TEXT("ItemSpawn.Debug"), 0,
	TEXT("1: show every item spawn point with its resolved item and the distance to the nearest point of the same category."));

static FAutoConsoleCommandWithWorldAndArgs ItemSpawnRerollCommand(
	TEXT("ItemSpawn.Reroll"),
	TEXT("ItemSpawn.Reroll [Seed]: return pickups spawned this session to the pool and generate them again."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (UItemSpawnSubsystem* Subsystem = World ? World->GetSubsystem<UItemSpawnSubsystem>() : nullptr)
			Subsystem->DebugRerollAll(Args.IsEmpty() ? 0 : FCString::Atoi(*Args[0]));
	}));
#endif

bool UItemSpawnSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UItemSpawnSubsystem::RegisterSpawnPoint(AItemSpawnPoint* Point)
{
	if (!IsValid(Point)) return;
	SpawnPoints.AddUnique(Point);
	// 뒤늦게 로드된 서브레벨의 박스는 저장 상태가 복원되지 않으므로, 자동으로 생성하면 로드마다 중복된다.
	if (bGenerated)
		UE_LOG(LogItemSpawn, Warning, TEXT("%s: 생성이 끝난 뒤 등록되어 아이템을 생성하지 않습니다. 박스는 퍼시스턴트 레벨에 배치하세요."), *Point->GetName());
}

void UItemSpawnSubsystem::UnregisterSpawnPoint(AItemSpawnPoint* Point)
{
	SpawnPoints.Remove(Point);
	SpawnedPickUps.Remove(Point);
}

void UItemSpawnSubsystem::SetGuaranteedOverride(const TArray<FItemSpawnGuaranteedEntry>& Entries)
{
	if (bGenerated) UE_LOG(LogItemSpawn, Warning, TEXT("SetGuaranteedOverride: 이미 생성이 끝나 이번 게임에는 적용되지 않습니다."));
	GuaranteedOverride = Entries;
}

void UItemSpawnSubsystem::GenerateUnresolved()
{
	Generate(0);
}

void UItemSpawnSubsystem::DebugRerollAll(int32 Seed)
{
	for (const TPair<TWeakObjectPtr<AItemSpawnPoint>, TWeakObjectPtr<AItemPickUp>>& Entry : SpawnedPickUps)
	{
		if (AItemPickUp* PickUp = Entry.Value.Get()) PickUp->DeactivateItemPickUp();
		if (AItemSpawnPoint* Point = Entry.Key.Get()) Point->ResetResolved();
	}
	SpawnedPickUps.Reset();
	Generate(Seed);
}

const UItemSpawnConfig* UItemSpawnSubsystem::FindConfig(const UWorld& World, const UCustomGameInstance* GameInstance)
{
	if (!GameInstance) return nullptr;
	const FString CurrentMap = UWorld::RemovePIEPrefix(World.GetOutermost()->GetName());
	for (const FPlayableMapInfo& Map : GameInstance->GetPlayableMaps())
	{
		if (Map.LevelAsset.GetLongPackageName() != CurrentMap || Map.ItemSpawnConfig.IsNull()) continue;
		if (const UItemSpawnConfig* Config = Map.ItemSpawnConfig.LoadSynchronous()) return Config;
		UE_LOG(LogItemSpawn, Error, TEXT("맵 전용 ItemSpawnConfig를 불러올 수 없어 기본 Config를 사용합니다: %s"), *Map.ItemSpawnConfig.ToString());
	}
	return GameInstance->GetDefaultItemSpawnConfig().LoadSynchronous();
}

void UItemSpawnSubsystem::BuildPlanInput(const UWorld& World, const UItemSpawnConfig& Config,
	const TArray<FItemSpawnGuaranteedEntry>& GuaranteedItems, const TArray<AItemSpawnPoint*>& Points,
	FItemSpawnPlanInput& OutInput, TArray<UClass*>& OutItemClasses)
{
	OutInput.Dispersion = Config.Dispersion;
	const double DefaultSpacing = FMath::Max(1.f, Config.Dispersion.DefaultSpacing);
	for (const FItemSpawnCategoryRule& Rule : Config.Categories)
	{
		FItemSpawnPlanInput::FCategory& Category = OutInput.Categories.AddDefaulted_GetRef();
		Category.Ratio = Rule.BaseClass ? FMath::Max(0.f, Rule.Ratio) : 0.f;
		Category.MinCount = Rule.MinCount;
		Category.MaxCount = Rule.MaxCount;
		Category.Spacing = Rule.PreferredSpacing > 0.f ? Rule.PreferredSpacing : DefaultSpacing;
	}

	const auto FindOrAddItem = [&](UClass* Class) -> int32
	{
		const int32 Existing = OutItemClasses.IndexOfByKey(Class);
		if (Existing != INDEX_NONE) return Existing;
		FItemSpawnPlanInput::FItem& Item = OutInput.Items.AddDefaulted_GetRef();
		// 랜덤 생성에서 제외된 퀘스트 아이템은 박스만 차지하고 비율에는 포함하지 않는다.
		if (Class->GetDefaultObject<AItem>()->CanRandomSpawn()) Item.Category = Config.FindCategoryIndex(Class);
		return OutItemClasses.Add(Class);
	};

	for (const FItemSpawnPoolEntry& Entry : Config.ItemPool)
	{
		UClass* Class = Entry.ItemClass.LoadSynchronous();
		if (!Class)
		{
			UE_LOG(LogItemSpawn, Warning, TEXT("ItemPool의 아이템을 불러올 수 없습니다: %s"), *Entry.ItemClass.ToString());
			continue;
		}
		const AItem* Defaults = Class->GetDefaultObject<AItem>();
		FItemSpawnPlanInput::FItem& Item = OutInput.Items[FindOrAddItem(Class)];
		Item.MaxPerMap = Entry.MaxPerMap;
		Item.Quantity = Entry.Quantity;
		if (!Defaults->CanRandomSpawn()) continue;
		if (!UItemSpawnConfig::HasValidPickUp(*Class))
		{
			UE_LOG(LogItemSpawn, Warning, TEXT("%s: ItemPickUpClass가 없거나 다른 아이템의 픽업이어서 랜덤 생성에서 제외합니다."), *Class->GetName());
			continue;
		}
		if (Item.Category == INDEX_NONE)
			UE_LOG(LogItemSpawn, Warning, TEXT("%s: 속하는 카테고리가 없어, 이 클래스를 지정한 박스에서만 생성됩니다."), *Class->GetName());
		Item.Weight = Config.GetItemWeight(Entry, *Defaults);
	}

	TArray<const ARoom*> Rooms;
	if (Config.Dispersion.SameRoomPenalty > 0.f)
	{
		for (TActorIterator<ARoom> It(&World); It; ++It) Rooms.Add(*It);
	}

	for (const AItemSpawnPoint* Source : Points)
	{
		FItemSpawnPlanInput::FPoint& Point = OutInput.Points.AddDefaulted_GetRef();
		Point.Location = Source->GetActorLocation();
		Point.Room = Rooms.IndexOfByPredicate([&Point](const ARoom* Room) { return Room->ContainsPoint(Point.Location); });
		Point.bResolved = Source->IsResolved();
		if (Point.bResolved)
		{
			if (UClass* Class = Source->GetResolvedItemClass().LoadSynchronous())
			{
				Point.ResolvedItem = FindOrAddItem(Class);
				Point.Category = OutInput.Items[Point.ResolvedItem].Category;
			}
			OutInput.bGuaranteeMinimumOnly = true;
			continue;
		}
		if (!Source->CategoryClass) continue;

		Point.Category = Config.FindCategoryIndex(Source->CategoryClass);
		// AItem 카테고리가 없는 Config에서 AItem을 지정한 것은 제한이 없다는 뜻과 같다.
		if (Point.Category == INDEX_NONE && Source->CategoryClass == AItem::StaticClass()) continue;
		Point.bClassSpecified = true;
		for (int32 Item = 0; Item < OutInput.Items.Num(); ++Item)
		{
			if (OutItemClasses[Item]->IsChildOf(Source->CategoryClass) &&
				(Point.Category == INDEX_NONE || OutInput.Items[Item].Category == Point.Category))
			{
				Point.AllowedItems.Add(Item);
			}
		}
	}

	for (const FItemSpawnGuaranteedEntry& Entry : GuaranteedItems)
	{
		UClass* Class = Entry.ItemClass.LoadSynchronous();
		if (!Class || !UItemSpawnConfig::HasValidPickUp(*Class))
		{
			UE_LOG(LogItemSpawn, Error, TEXT("필수 아이템을 생성할 수 없습니다. 클래스나 ItemPickUpClass를 확인하세요: %s"), *Entry.ItemClass.ToString());
			continue;
		}
		const int32 Item = FindOrAddItem(Class);
		if (OutInput.Guaranteed.ContainsByPredicate([Item](const FItemSpawnPlanInput::FGuaranteed& Other) { return Other.Item == Item; }))
		{
			UE_LOG(LogItemSpawn, Error, TEXT("GuaranteedItems에 %s이(가) 중복되어 첫 항목만 사용합니다."), *Class->GetName());
			continue;
		}

		const int32 ClassCategory = Config.FindCategoryIndex(Class);
		FItemSpawnPlanInput::FGuaranteed& Guaranteed = OutInput.Guaranteed.AddDefaulted_GetRef();
		Guaranteed.Item = Item;
		Guaranteed.MinCount = FMath::Max(1, Entry.MinCount);
		Guaranteed.MaxCount = Entry.MaxCount;
		Guaranteed.bAllowExtraRandomSpawns = Entry.bAllowExtraRandomSpawns;
		Guaranteed.Quantity = Entry.Quantity;
		Guaranteed.Spacing = Entry.PreferredSpacing > 0.f ? Entry.PreferredSpacing
			: OutInput.Categories.IsValidIndex(ClassCategory) ? OutInput.Categories[ClassCategory].Spacing : DefaultSpacing;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const AItemSpawnPoint* Source = Points[Index];
			const FItemSpawnPlanInput::FPoint& Point = OutInput.Points[Index];
			if (Point.bResolved || !Source->bAllowGuaranteedItems) continue;
			if (!Entry.RequiredPointTag.IsNone() && !Source->SpawnPointTags.Contains(Entry.RequiredPointTag)) continue;
			if (Point.bClassSpecified && (!Class->IsChildOf(Source->CategoryClass) ||
				(Point.Category != INDEX_NONE && Point.Category != ClassCategory))) continue;
			Guaranteed.EligiblePoints.Add(Index);
		}
	}
}

AItemPickUp* UItemSpawnSubsystem::SpawnPickUp(const AItemSpawnPoint& Point, UClass* ItemClass, int32 Quantity) const
{
	UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();
	if (!Pool) return nullptr;
	const TSubclassOf<AItemPickUp> PickUpClass = ItemClass->GetDefaultObject<AItem>()->GetItemPickUpClass();
	const FTransform Transform = Point.GetSpawnTransform();
	// 드롭과 로드 경로처럼 새 액터를 풀에 등록한다. 회수된 픽업은 이전 내구도와 파손 상태를 유지하므로 재사용하지 않는다.
	AItemPickUp* PickUp = Pool->SpawnFromPool<AItemPickUp>(PickUpClass, Transform.GetLocation(), Transform.Rotator(), true);
	if (IsValid(PickUp) && Quantity > 0) PickUp->ApplySpawnQuantity(Quantity);
	return PickUp;
}

void UItemSpawnSubsystem::Generate(int32 SeedOverride)
{
	UWorld* World = GetWorld();
	if (!World) return;
	bGenerated = true;

	TArray<AItemSpawnPoint*> Points;
	bool bHasUnresolved = false;
	for (const TWeakObjectPtr<AItemSpawnPoint>& Entry : SpawnPoints)
	{
		if (AItemSpawnPoint* Point = Entry.Get())
		{
			Points.Add(Point);
			bHasUnresolved |= !Point->IsResolved();
		}
	}
	if (!bHasUnresolved) return;

	const UItemSpawnConfig* Config = FindConfig(*World, Cast<UCustomGameInstance>(World->GetGameInstance()));
	if (!Config)
	{
		UE_LOG(LogItemSpawn, Warning, TEXT("ItemSpawnConfig가 없어 박스 %d개에 아이템을 생성하지 않습니다. GameInstance의 DefaultItemSpawnConfig를 확인하세요."), Points.Num());
		return;
	}

	// 등록 순서에 의존하지 않아야 같은 시드에서 같은 결과가 나온다.
	Points.Sort([](const AItemSpawnPoint& A, const AItemSpawnPoint& B) { return A.GetInstanceID() < B.GetInstanceID(); });

	FItemSpawnPlanInput Input;
	TArray<UClass*> ItemClasses;
	BuildPlanInput(*World, *Config, GuaranteedOverride.IsSet() ? GuaranteedOverride.GetValue() : Config->GuaranteedItems, Points, Input, ItemClasses);

	const int32 Seed = SeedOverride != 0 ? SeedOverride
		: Config->FixedSeed != 0 ? Config->FixedSeed : static_cast<int32>(GetTypeHash(FGuid::NewGuid()));
	FRandomStream Rng(Seed);
	const FItemSpawnPlan Plan = FItemSpawnPlanner::Plan(Input, Rng);

	for (const FItemSpawnPlan::FShortage& Shortage : Plan.Shortages)
	{
		const FString Message = FString::Printf(TEXT("필수 아이템 %s: %d개 필요, %d개 배치"),
			*ItemClasses[Input.Guaranteed[Shortage.Guaranteed].Item]->GetName(), Shortage.Required, Shortage.Placed);
		UE_LOG(LogItemSpawn, Error, TEXT("%s"), *Message);
#if !UE_BUILD_SHIPPING
		if (GEngine) GEngine->AddOnScreenDebugMessage(INDEX_NONE, 15.f, FColor::Red, Message);
#endif
	}

	TMap<FString, int32> CategoryCounts;
	TMap<FString, int32> RarityCounts;
	int32 SpawnedCount = 0;
	for (const FItemSpawnPlan::FAssignment& Assignment : Plan.Assignments)
	{
		AItemSpawnPoint* Point = Points[Assignment.Point];
		if (Assignment.Item == INDEX_NONE)
		{
			UE_LOG(LogItemSpawn, Warning, TEXT("%s: 생성할 수 있는 아이템이 없어 비워 둡니다. CategoryClass, ItemPool, MaxCount, MaxPerMap을 확인하세요."), *Point->GetName());
			Point->MarkResolved(nullptr, false);
			SpawnedPickUps.Add(Point, nullptr);
			continue;
		}

		UClass* ItemClass = ItemClasses[Assignment.Item];
		AItemPickUp* PickUp = SpawnPickUp(*Point, ItemClass, Assignment.Quantity);
		if (!IsValid(PickUp))
		{
			// 미해결 상태로 두면 다음 로드에서 다시 시도한다.
			UE_LOG(LogItemSpawn, Error, TEXT("%s: %s의 픽업을 생성하지 못했습니다."), *Point->GetName(), *ItemClass->GetName());
			continue;
		}
		Point->MarkResolved(ItemClass, Assignment.bGuaranteed);
		SpawnedPickUps.Add(Point, PickUp);
		++SpawnedCount;

		const UClass* CategoryClass = Config->Categories.IsValidIndex(Assignment.Category) ? Config->Categories[Assignment.Category].BaseClass.Get() : nullptr;
		++CategoryCounts.FindOrAdd(GetNameSafe(CategoryClass));
		++RarityCounts.FindOrAdd(StaticEnum<EItemRarity>()->GetNameStringByValue(static_cast<int64>(ItemClass->GetDefaultObject<AItem>()->GetRarity())));
	}

	const auto JoinCounts = [](const TMap<FString, int32>& Counts)
	{
		return FString::JoinBy(Counts, TEXT(", "), [](const TPair<FString, int32>& Entry) { return FString::Printf(TEXT("%s=%d"), *Entry.Key, Entry.Value); });
	};
	UE_LOG(LogItemSpawn, Log, TEXT("아이템 %d개 생성 (전체 박스 %d개, Config=%s, Seed=%d) | 카테고리: %s | 희귀도: %s"),
		SpawnedCount, Points.Num(), *Config->GetName(), Seed, *JoinCounts(CategoryCounts), *JoinCounts(RarityCounts));
}

#if WITH_EDITOR
void UItemSpawnSubsystem::ValidateSpawnPoints(const UWorld& World, const TArray<AItemSpawnPoint*>& Points, TArray<FText>& OutProblems)
{
	const UClass* GameInstanceClass = GetDefault<UGameMapsSettings>()->GameInstanceClass.TryLoadClass<UGameInstance>();
	const UItemSpawnConfig* Config = FindConfig(World, GameInstanceClass ? Cast<UCustomGameInstance>(GameInstanceClass->GetDefaultObject()) : nullptr);
	if (!Config)
	{
		OutProblems.Add(LOCTEXT("MissingConfig", "이 맵에 적용할 ItemSpawnConfig가 없어 아이템이 생성되지 않습니다."));
		return;
	}

	FItemSpawnPlanInput Input;
	TArray<UClass*> ItemClasses;
	BuildPlanInput(World, *Config, Config->GuaranteedItems, Points, Input, ItemClasses);
	// 범위로 지정한 항목은 최댓값까지 놓을 수 있어야 한다.
	for (FItemSpawnPlanInput::FGuaranteed& Entry : Input.Guaranteed) Entry.MinCount = FMath::Max(Entry.MinCount, Entry.MaxCount);
	FRandomStream Rng(1);
	for (const FItemSpawnPlan::FShortage& Shortage : FItemSpawnPlanner::Plan(Input, Rng).Shortages)
	{
		OutProblems.Add(FText::Format(LOCTEXT("Shortage", "필수 아이템 {0}: 최대 {1}개가 필요하지만 {2}개만 배치할 수 있습니다. 박스를 늘리거나 태그와 클래스 조건을 확인하세요."),
			FText::FromString(ItemClasses[Input.Guaranteed[Shortage.Guaranteed].Item]->GetName()), Shortage.Required, Shortage.Placed));
	}
}
#endif

bool UItemSpawnSubsystem::IsTickable() const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return CVarItemSpawnDebug.GetValueOnGameThread() != 0;
#endif
}

void UItemSpawnSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
#if !UE_BUILD_SHIPPING && ENABLE_DRAW_DEBUG
	const UWorld* World = GetWorld();
	const UItemSpawnConfig* Config = FindConfig(*World, Cast<UCustomGameInstance>(World->GetGameInstance()));
	if (!Config) return;

	struct FEntry
	{
		const AItemSpawnPoint* Point;
		const UClass* ItemClass;
		int32 Category;
	};
	TArray<FEntry> Entries;
	for (const TWeakObjectPtr<AItemSpawnPoint>& Weak : SpawnPoints)
	{
		if (const AItemSpawnPoint* Point = Weak.Get())
		{
			const UClass* ItemClass = Point->GetResolvedItemClass().Get();
			Entries.Add({ Point, ItemClass, Config->FindCategoryIndex(ItemClass) });
		}
	}
	for (const FEntry& Entry : Entries)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FEntry& Other : Entries)
		{
			if (Other.Point != Entry.Point && Entry.Category != INDEX_NONE && Other.Category == Entry.Category)
				Nearest = FMath::Min(Nearest, FVector::Dist(Entry.Point->GetActorLocation(), Other.Point->GetActorLocation()));
		}
		const FColor Color = !Entry.ItemClass ? FColor::Silver
			: FLinearColor::MakeFromHSV8(static_cast<uint8>((FMath::Max(0, Entry.Category) * 47) % 256), 200, 255).ToFColor(true);
		const FString Text = FString::Printf(TEXT("%s%s\n%s\n%s"),
			Entry.Point->WasResolvedAsGuaranteed() ? TEXT("[Required] ") : TEXT(""),
			Entry.ItemClass ? *Entry.ItemClass->GetName() : Entry.Point->IsResolved() ? TEXT("Empty") : TEXT("Unresolved"),
			Config->Categories.IsValidIndex(Entry.Category) ? *GetNameSafe(Config->Categories[Entry.Category].BaseClass.Get()) : TEXT("No category"),
			Nearest < TNumericLimits<double>::Max() ? *FString::Printf(TEXT("nearest same: %.1fm"), Nearest / 100.0) : TEXT(""));
		DrawDebugSphere(World, Entry.Point->GetActorLocation(), 30.f, 12, Color, false, -1.f, SDPG_Foreground);
		DrawDebugString(World, Entry.Point->GetActorLocation() + FVector(0.f, 0.f, 50.f), Text, nullptr, Color, 0.f);
	}
#endif
}

TStatId UItemSpawnSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UItemSpawnSubsystem, STATGROUP_Tickables);
}

#undef LOCTEXT_NAMESPACE
