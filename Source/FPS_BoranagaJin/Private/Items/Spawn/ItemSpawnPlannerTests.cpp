#include "Items/Spawn/ItemSpawnPlanner.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace ItemSpawnPlannerTests
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	FItemSpawnPlanInput MakeInput(int32 NumPoints, const TArray<double>& Ratios, double GridSpacing = 500.0)
	{
		FItemSpawnPlanInput Input;
		for (int32 Category = 0; Category < Ratios.Num(); ++Category)
		{
			Input.Categories.AddDefaulted_GetRef().Ratio = Ratios[Category];
			FItemSpawnPlanInput::FItem& Item = Input.Items.AddDefaulted_GetRef();
			Item.Category = Category;
			Item.Weight = 100.0;
		}
		const int32 Columns = FMath::CeilToInt32(FMath::Sqrt(static_cast<double>(NumPoints)));
		for (int32 Point = 0; Point < NumPoints; ++Point)
			Input.Points.AddDefaulted_GetRef().Location = FVector(Point % Columns * GridSpacing, Point / Columns * GridSpacing, 0.0);
		return Input;
	}

	TArray<int32> CountCategories(const FItemSpawnPlan& Plan, int32 NumCategories)
	{
		TArray<int32> Counts;
		Counts.Init(0, NumCategories);
		for (const FItemSpawnPlan::FAssignment& Assignment : Plan.Assignments)
		{
			if (Assignment.Item != INDEX_NONE && Assignment.Category != INDEX_NONE) ++Counts[Assignment.Category];
		}
		return Counts;
	}

	int32 CountItem(const FItemSpawnPlan& Plan, int32 Item)
	{
		return Plan.Assignments.FilterByPredicate([Item](const FItemSpawnPlan::FAssignment& Assignment) { return Assignment.Item == Item; }).Num();
	}

	double AverageNearestSameCategory(const FItemSpawnPlanInput& Input, const TArray<int32>& Categories)
	{
		double Sum = 0.0;
		for (int32 A = 0; A < Categories.Num(); ++A)
		{
			double Nearest = TNumericLimits<double>::Max();
			for (int32 B = 0; B < Categories.Num(); ++B)
			{
				if (A != B && Categories[A] == Categories[B]) Nearest = FMath::Min(Nearest, FVector::Dist(Input.Points[A].Location, Input.Points[B].Location));
			}
			Sum += Nearest;
		}
		return Sum / Categories.Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSpawnQuotaTest, "FPS.ItemSpawn.Quota", ItemSpawnPlannerTests::Flags)
bool FItemSpawnQuotaTest::RunTest(const FString& Parameters)
{
	using namespace ItemSpawnPlannerTests;
	for (int32 Seed = 1; Seed <= 20; ++Seed)
	{
		FRandomStream Rng(Seed);
		FItemSpawnPlanInput Input = MakeInput(100, { 30, 40, 25, 5 });
		TestEqual(TEXT("Exact ratio"), CountCategories(FItemSpawnPlanner::Plan(Input, Rng), 4), TArray<int32>({ 30, 40, 25, 5 }));

		// 지정 박스도 전체 비율에 포함된다.
		for (int32 Point = 0; Point < 10; ++Point)
		{
			Input.Points[Point].bClassSpecified = true;
			Input.Points[Point].Category = 3;
			Input.Points[Point].AllowedItems = { 3 };
		}
		const TArray<int32> OverTarget = CountCategories(FItemSpawnPlanner::Plan(Input, Rng), 4);
		TestEqual(TEXT("Designer choice wins over ratio"), OverTarget[3], 10);
		TestEqual(TEXT("Every point is filled"), OverTarget[0] + OverTarget[1] + OverTarget[2], 90);

		FItemSpawnPlanInput Limited = MakeInput(20, { 50, 45, 5, 0 });
		Limited.Categories[0].MaxCount = 4;
		Limited.Categories[2].MinCount = 3;
		Limited.Items[1].MaxPerMap = 11;
		const TArray<int32> Counts = CountCategories(FItemSpawnPlanner::Plan(Limited, Rng), 4);
		TestEqual(TEXT("MaxCount"), Counts[0], 4);
		TestTrue(TEXT("MaxPerMap"), Counts[1] <= 11);
		TestTrue(TEXT("MinCount"), Counts[2] >= 3);
		TestEqual(TEXT("Zero ratio"), Counts[3], 0);
		TestEqual(TEXT("Limited points are all filled"), Counts[0] + Counts[1] + Counts[2], 20);

		// 후보가 없는 카테고리의 몫은 나머지 카테고리가 나눠 가진다.
		FItemSpawnPlanInput Missing = MakeInput(10, { 50, 50 });
		Missing.Items[1].Weight = 0.0;
		TestEqual(TEXT("Category without candidates"), CountCategories(FItemSpawnPlanner::Plan(Missing, Rng), 2), TArray<int32>({ 10, 0 }));
	}

	FRandomStream Rng(1);
	TestEqual(TEXT("No points"), FItemSpawnPlanner::Plan(MakeInput(0, { 1 }), Rng).Assignments.Num(), 0);
	TestEqual(TEXT("No categories"), FItemSpawnPlanner::Plan(MakeInput(3, {}), Rng).Assignments.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSpawnDispersionTest, "FPS.ItemSpawn.Dispersion", ItemSpawnPlannerTests::Flags)
bool FItemSpawnDispersionTest::RunTest(const FString& Parameters)
{
	using namespace ItemSpawnPlannerTests;
	const FItemSpawnPlanInput Input = MakeInput(100, { 25, 25, 25, 25 });
	double Planned = 0.0;
	double Random = 0.0;
	for (int32 Seed = 1; Seed <= 20; ++Seed)
	{
		FRandomStream Rng(Seed);
		TArray<int32> Categories;
		for (const FItemSpawnPlan::FAssignment& Assignment : FItemSpawnPlanner::Plan(Input, Rng).Assignments) Categories.Add(Assignment.Category);
		Planned += AverageNearestSameCategory(Input, Categories) / 20.0;
		for (int32 Index = Categories.Num() - 1; Index > 0; --Index) Categories.Swap(Index, Rng.RandRange(0, Index));
		Random += AverageNearestSameCategory(Input, Categories) / 20.0;
	}
	AddInfo(FString::Printf(TEXT("Average nearest same category: planned %.0f cm, random %.0f cm"), Planned, Random));
	TestTrue(TEXT("Planned layout is spread at least 20% wider than a random one"), Planned > Random * 1.2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSpawnRarityTest, "FPS.ItemSpawn.Rarity", ItemSpawnPlannerTests::Flags)
bool FItemSpawnRarityTest::RunTest(const FString& Parameters)
{
	using namespace ItemSpawnPlannerTests;
	FItemSpawnPlanInput Input = MakeInput(100, { 100 });
	Input.Dispersion.NearbyDuplicateWeightScale = 1.f;
	Input.Dispersion.SwapIterationsPerPoint = 0;
	const TArray<double> Weights = { 100.0, 100.0, 15.0 };
	Input.Items.Reset();
	for (const double Weight : Weights)
	{
		FItemSpawnPlanInput::FItem& Item = Input.Items.AddDefaulted_GetRef();
		Item.Category = 0;
		Item.Weight = Weight;
	}
	TArray<int32> Counts = { 0, 0, 0 };
	FRandomStream Rng(7);
	for (int32 Run = 0; Run < 1000; ++Run)
	{
		for (const FItemSpawnPlan::FAssignment& Assignment : FItemSpawnPlanner::Plan(Input, Rng).Assignments) ++Counts[Assignment.Item];
	}
	for (int32 Item = 0; Item < 3; ++Item)
		TestTrue(FString::Printf(TEXT("Item %d frequency"), Item), FMath::IsNearlyEqual(Counts[Item] / 100000.0, Weights[Item] / 215.0, 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSpawnDeterminismTest, "FPS.ItemSpawn.Determinism", ItemSpawnPlannerTests::Flags)
bool FItemSpawnDeterminismTest::RunTest(const FString& Parameters)
{
	using namespace ItemSpawnPlannerTests;
	const FItemSpawnPlanInput Input = MakeInput(60, { 30, 40, 25, 5 });
	const auto GetItems = [&Input](int32 Seed)
	{
		FRandomStream Rng(Seed);
		TArray<int32> Items;
		for (const FItemSpawnPlan::FAssignment& Assignment : FItemSpawnPlanner::Plan(Input, Rng).Assignments) Items.Add(Assignment.Item);
		return Items;
	};
	TestEqual(TEXT("Same seed"), GetItems(42), GetItems(42));
	TestNotEqual(TEXT("Different seed"), GetItems(42), GetItems(43));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FItemSpawnGuaranteedTest, "FPS.ItemSpawn.Guaranteed", ItemSpawnPlannerTests::Flags)
bool FItemSpawnGuaranteedTest::RunTest(const FString& Parameters)
{
	using namespace ItemSpawnPlannerTests;
	// 0=무기, 1=소모품, 2=키카드(카테고리 없음), 3=퓨즈(카테고리 없음)
	FItemSpawnPlanInput Input = MakeInput(23, { 50, 50 });
	Input.Items.AddDefaulted(2);
	const auto AddGuaranteed = [](FItemSpawnPlanInput& Target, int32 Item, int32 Min, int32 Max, const TArray<int32>& Points) -> FItemSpawnPlanInput::FGuaranteed&
	{
		FItemSpawnPlanInput::FGuaranteed& Entry = Target.Guaranteed.AddDefaulted_GetRef();
		Entry.Item = Item;
		Entry.MinCount = Min;
		Entry.MaxCount = Max;
		Entry.EligiblePoints = Points;
		return Entry;
	};
	TArray<int32> All;
	for (int32 Point = 0; Point < Input.Points.Num(); ++Point) All.Add(Point);
	AddGuaranteed(Input, 2, 1, 0, { 4, 5 });
	AddGuaranteed(Input, 3, 2, 0, All);
	AddGuaranteed(Input, 0, 2, 3, All).bAllowExtraRandomSpawns = false;

	TSet<int32> WeaponCounts;
	for (int32 Seed = 1; Seed <= 50; ++Seed)
	{
		FRandomStream Rng(Seed);
		const FItemSpawnPlan Plan = FItemSpawnPlanner::Plan(Input, Rng);
		TestEqual(TEXT("No shortage"), Plan.Shortages.Num(), 0);
		TestEqual(TEXT("Key card count"), CountItem(Plan, 2), 1);
		TestEqual(TEXT("Fuse count"), CountItem(Plan, 3), 2);
		WeaponCounts.Add(CountItem(Plan, 0));
		TestEqual(TEXT("Every point is filled"), CountItem(Plan, INDEX_NONE), 0);
		for (const FItemSpawnPlan::FAssignment& Assignment : Plan.Assignments)
			if (Assignment.Item == 2) TestTrue(TEXT("Key card respects eligible points"), Assignment.Point == 4 || Assignment.Point == 5);
	}
	TestTrue(TEXT("Weapon count covers exactly [2, 3]"), WeaponCounts.Num() == 2 && WeaponCounts.Contains(2) && WeaponCounts.Contains(3));

	// 필수 무기는 무기 비율에 포함되고, 카테고리가 없는 아이템은 모수에서 빠진다: (23 - 3) * 50% = 10
	Input.Guaranteed[2].bAllowExtraRandomSpawns = true;
	FRandomStream Rng(3);
	TestEqual(TEXT("Guaranteed items count toward the ratio"), CountCategories(FItemSpawnPlanner::Plan(Input, Rng), 2), TArray<int32>({ 10, 10 }));

	// 먼저 자리를 잡은 필수 아이템을 옮겨야만 모두 배치할 수 있는 경우.
	for (int32 Seed = 1; Seed <= 50; ++Seed)
	{
		FItemSpawnPlanInput Tight = MakeInput(3, { 100 });
		Tight.Items.AddDefaulted(2);
		AddGuaranteed(Tight, 0, 1, 0, { 0, 1 });
		AddGuaranteed(Tight, 1, 1, 0, { 1, 2 });
		AddGuaranteed(Tight, 2, 1, 0, { 0, 1 });
		FRandomStream TightRng(Seed);
		TestEqual(TEXT("Items are moved to make room"), FItemSpawnPlanner::Plan(Tight, TightRng).Shortages.Num(), 0);
	}

	// 박스가 부족하면 가능한 만큼 배치하고 부족분을 보고한다.
	FItemSpawnPlanInput Short = MakeInput(2, { 100 });
	AddGuaranteed(Short, 0, 3, 0, { 0, 1 });
	const FItemSpawnPlan ShortPlan = FItemSpawnPlanner::Plan(Short, Rng);
	TestEqual(TEXT("Shortage reported"), ShortPlan.Shortages.Num(), 1);
	TestEqual(TEXT("Placed as many as possible"), CountItem(ShortPlan, 0), 2);

	// 로드 후: 이미 생성된 개수를 빼고 최솟값까지만 채운다.
	FItemSpawnPlanInput Loaded = MakeInput(10, { 50, 50 });
	Loaded.Items.AddDefaulted();
	Loaded.bGuaranteeMinimumOnly = true;
	for (int32 Point = 0; Point < 2; ++Point)
	{
		Loaded.Points[Point].bResolved = true;
		Loaded.Points[Point].ResolvedItem = 2;
	}
	AddGuaranteed(Loaded, 2, 3, 9, { 2, 3, 4, 5, 6, 7, 8, 9 });
	const FItemSpawnPlan LoadedPlan = FItemSpawnPlanner::Plan(Loaded, Rng);
	TestEqual(TEXT("Resolved points are not planned again"), LoadedPlan.Assignments.Num(), 8);
	TestEqual(TEXT("Only the missing guaranteed item is added"), CountItem(LoadedPlan, 2), 1);
	return true;
}

#endif
