#include "Items/Spawn/ItemSpawnPlanner.h"

FItemSpawnPlan FItemSpawnPlanner::Plan(const FItemSpawnPlanInput& Input, FRandomStream& Rng)
{
	FItemSpawnPlanner Planner(Input, Rng);
	Planner.PlaceGuaranteedItems();
	Planner.AssignCategories();
	Planner.SelectItems();
	return MoveTemp(Planner.Result);
}

FItemSpawnPlanner::FItemSpawnPlanner(const FItemSpawnPlanInput& InInput, FRandomStream& InRng)
	: Input(InInput), Rng(InRng)
{
	PointCategories.Init(INDEX_NONE, Input.Points.Num());
	PointItems.Init(INDEX_NONE, Input.Points.Num());
	PointGuaranteed.Init(INDEX_NONE, Input.Points.Num());
	ItemCounts.Init(0, Input.Items.Num());
	ExtraRandomBlocked.Init(false, Input.Items.Num());

	for (int32 Point = 0; Point < Input.Points.Num(); ++Point)
	{
		const FItemSpawnPlanInput::FPoint& Data = Input.Points[Point];
		PointCategories[Point] = Data.Category;
		if (Data.bResolved && Input.Items.IsValidIndex(Data.ResolvedItem))
		{
			PointItems[Point] = Data.ResolvedItem;
			++ItemCounts[Data.ResolvedItem];
		}
	}
	for (const FItemSpawnPlanInput::FGuaranteed& Entry : Input.Guaranteed)
	{
		if (!Entry.bAllowExtraRandomSpawns) ExtraRandomBlocked[Entry.Item] = true;
	}
}

// ---------------------------------------------------------------------------
// 0단계: 필수 아이템
// ---------------------------------------------------------------------------

void FItemSpawnPlanner::PlaceGuaranteedItems()
{
	TArray<int32> Order;
	for (int32 Index = 0; Index < Input.Guaranteed.Num(); ++Index) Order.Add(Index);
	// 조건이 까다로운 항목이 먼저 자리를 고른다.
	Order.StableSort([this](int32 A, int32 B)
	{
		return Input.Guaranteed[A].EligiblePoints.Num() < Input.Guaranteed[B].EligiblePoints.Num();
	});

	for (const int32 Index : Order)
	{
		const FItemSpawnPlanInput::FGuaranteed& Entry = Input.Guaranteed[Index];
		const int32 Target = !Input.bGuaranteeMinimumOnly && Entry.MaxCount > Entry.MinCount
			? Rng.RandRange(Entry.MinCount, Entry.MaxCount) : Entry.MinCount;
		const int32 Existing = ItemCounts[Entry.Item];

		int32 Placed = 0;
		while (Existing + Placed < Target)
		{
			TArray<int32> Candidates;
			for (const int32 Point : Entry.EligiblePoints)
			{
				if (!Input.Points[Point].bResolved && PointGuaranteed[Point] == INDEX_NONE) Candidates.Add(Point);
			}

			bool bPlaced = false;
			if (!Candidates.IsEmpty())
			{
				const int32 Point = ChooseGuaranteedPoint(Index, Candidates);
				PointGuaranteed[Point] = Index;
				PointItems[Point] = Entry.Item;
				bPlaced = true;
			}
			else
			{
				// 다른 필수 아이템을 옮기면 자리가 나는 경우까지 확인한다.
				TSet<int32> Visited;
				for (const int32 Point : Entry.EligiblePoints)
				{
					if (TryReserve(Index, Point, Visited))
					{
						bPlaced = true;
						break;
					}
				}
			}
			if (!bPlaced) break;
			++Placed;
		}

		ItemCounts[Entry.Item] += Placed;
		if (Existing + Placed < Target)
		{
			FItemSpawnPlan::FShortage& Shortage = Result.Shortages.AddDefaulted_GetRef();
			Shortage.Guaranteed = Index;
			Shortage.Required = Target;
			Shortage.Placed = Existing + Placed;
		}
	}

	for (int32 Point = 0; Point < Input.Points.Num(); ++Point)
	{
		if (PointGuaranteed[Point] != INDEX_NONE) PointCategories[Point] = Input.Items[PointItems[Point]].Category;
	}
}

bool FItemSpawnPlanner::TryReserve(int32 GuaranteedIndex, int32 Point, TSet<int32>& VisitedPoints)
{
	if (Input.Points[Point].bResolved || VisitedPoints.Contains(Point)) return false;
	VisitedPoints.Add(Point);

	const int32 Owner = PointGuaranteed[Point];
	if (Owner == GuaranteedIndex) return false;
	if (Owner != INDEX_NONE)
	{
		bool bMoved = false;
		for (const int32 Other : Input.Guaranteed[Owner].EligiblePoints)
		{
			if (TryReserve(Owner, Other, VisitedPoints))
			{
				bMoved = true;
				break;
			}
		}
		if (!bMoved) return false;
	}
	PointGuaranteed[Point] = GuaranteedIndex;
	PointItems[Point] = Input.Guaranteed[GuaranteedIndex].Item;
	return true;
}

int32 FItemSpawnPlanner::ChooseGuaranteedPoint(int32 GuaranteedIndex, const TArray<int32>& Candidates)
{
	constexpr double CategoryInfluence = 0.25;
	constexpr double JitterFraction = 0.05;

	const FItemSpawnPlanInput::FGuaranteed& Entry = Input.Guaranteed[GuaranteedIndex];
	const int32 Category = Input.Items[Entry.Item].Category;
	const double CategorySpacing = Input.Categories.IsValidIndex(Category) ? Input.Categories[Category].Spacing : 0.0;

	// 클래스가 지정된 박스를 먼저 쓰면 자유 박스를 다른 카테고리에 남길 수 있다.
	const TArray<int32> Specified = Candidates.FilterByPredicate([this](int32 Point) { return Input.Points[Point].bClassSpecified; });
	const TArray<int32>& Pool = Specified.IsEmpty() ? Candidates : Specified;

	int32 BestPoint = Pool[0];
	double BestScore = -1.0;
	for (const int32 Point : Pool)
	{
		double SameItem = Entry.Spacing;
		double SameCategory = CategorySpacing;
		for (int32 Other = 0; Other < Input.Points.Num(); ++Other)
		{
			if (Other == Point || PointItems[Other] == INDEX_NONE) continue;
			if (PointItems[Other] == Entry.Item)
				SameItem = FMath::Min(SameItem, FMath::Sqrt(GetDistanceSquared(Point, Other)));
			else if (Category != INDEX_NONE && Input.Items[PointItems[Other]].Category == Category)
				SameCategory = FMath::Min(SameCategory, FMath::Sqrt(GetDistanceSquared(Point, Other)));
		}
		const double Score = SameItem + CategoryInfluence * SameCategory + Rng.FRand() * JitterFraction * Entry.Spacing;
		if (Score > BestScore)
		{
			BestScore = Score;
			BestPoint = Point;
		}
	}
	return BestPoint;
}

// ---------------------------------------------------------------------------
// 1단계: 카테고리 할당량
// ---------------------------------------------------------------------------

void FItemSpawnPlanner::AssignCategories()
{
	TArray<int32> FreePoints;
	for (int32 Point = 0; Point < Input.Points.Num(); ++Point)
	{
		const FItemSpawnPlanInput::FPoint& Data = Input.Points[Point];
		if (Data.bResolved || Data.bClassSpecified || PointGuaranteed[Point] != INDEX_NONE) continue;
		PointCategories[Point] = INDEX_NONE;
		FreePoints.Add(Point);
	}
	if (!FreePoints.IsEmpty() && !Input.Categories.IsEmpty()) DisperseCategories(FreePoints, CalculateQuotas(FreePoints));
}

TArray<int32> FItemSpawnPlanner::CalculateQuotas(const TArray<int32>& FreePoints)
{
	const int32 NumCategories = Input.Categories.Num();
	const int32 NumFree = FreePoints.Num();
	TArray<int32> Fixed, Capacity, Low, High, Quotas;
	TArray<bool> HasCandidate;
	TArray<double> Ideal;
	Fixed.Init(0, NumCategories);
	Capacity.Init(0, NumCategories);
	Low.Init(0, NumCategories);
	High.Init(0, NumCategories);
	Quotas.Init(0, NumCategories);
	HasCandidate.Init(false, NumCategories);
	Ideal.Init(0.0, NumCategories);

	// 카테고리가 없는 박스(퀘스트 아이템 등)는 비율의 모수에서 제외한다.
	int32 NumRatioPoints = NumFree;
	for (const int32 Category : PointCategories)
	{
		if (Category == INDEX_NONE) continue;
		++Fixed[Category];
		++NumRatioPoints;
	}

	// MaxPerMap 때문에 카테고리가 실제로 채울 수 있는 박스 수를 구한다.
	for (int32 Item = 0; Item < Input.Items.Num(); ++Item)
	{
		const FItemSpawnPlanInput::FItem& Data = Input.Items[Item];
		if (Data.Category == INDEX_NONE || !IsRandomCandidate(Item)) continue;
		HasCandidate[Data.Category] = true;
		const int32 Remaining = Data.MaxPerMap < 0 ? NumFree : FMath::Min(NumFree, Data.MaxPerMap - ItemCounts[Item]);
		Capacity[Data.Category] = FMath::Min(NumFree, Capacity[Data.Category] + Remaining);
	}

	double RatioSum = 0.0;
	for (int32 Category = 0; Category < NumCategories; ++Category)
	{
		if (HasCandidate[Category]) RatioSum += FMath::Max(0.0, Input.Categories[Category].Ratio);
	}

	double DeficitSum = 0.0;
	for (int32 Category = 0; Category < NumCategories; ++Category)
	{
		if (!HasCandidate[Category]) continue;
		const FItemSpawnPlanInput::FCategory& Rule = Input.Categories[Category];
		High[Category] = Capacity[Category];
		if (Rule.MaxCount >= 0) High[Category] = FMath::Min(High[Category], FMath::Max(0, Rule.MaxCount - Fixed[Category]));
		Low[Category] = FMath::Clamp(Rule.MinCount - Fixed[Category], 0, High[Category]);
		if (RatioSum > 0.0)
			Ideal[Category] = FMath::Max(0.0, NumRatioPoints * FMath::Max(0.0, Rule.Ratio) / RatioSum - Fixed[Category]);
		DeficitSum += Ideal[Category];
	}

	int32 Total = 0;
	for (int32 Category = 0; Category < NumCategories; ++Category)
	{
		if (DeficitSum > UE_DOUBLE_SMALL_NUMBER)
			Ideal[Category] *= NumFree / DeficitSum;
		else if (HasCandidate[Category] && RatioSum > 0.0)
			Ideal[Category] = NumFree * FMath::Max(0.0, Input.Categories[Category].Ratio) / RatioSum;
		Quotas[Category] = FMath::Clamp(FMath::FloorToInt32(Ideal[Category] + 1e-6), Low[Category], High[Category]);
		Total += Quotas[Category];
	}

	// 나머지가 같은 카테고리끼리는 무작위 순서로 우선권을 준다.
	TArray<int32> Order;
	for (int32 Category = 0; Category < NumCategories; ++Category) Order.Add(Category);
	Shuffle(Order);

	while (Total < NumFree)
	{
		int32 Best = INDEX_NONE;
		for (const int32 Category : Order)
		{
			if (Quotas[Category] >= High[Category] || Input.Categories[Category].Ratio <= 0.0) continue;
			if (Best == INDEX_NONE || Ideal[Category] - Quotas[Category] > Ideal[Best] - Quotas[Best] + 1e-9) Best = Category;
		}
		if (Best == INDEX_NONE) break; // 모든 카테고리가 MaxCount 또는 MaxPerMap에 도달했다.
		++Quotas[Best];
		++Total;
	}
	while (Total > NumFree)
	{
		// MinCount의 합이 박스 수보다 크면 최솟값도 줄일 수밖에 없다.
		int32 Best = INDEX_NONE;
		for (const bool bRespectMinimum : { true, false })
		{
			for (const int32 Category : Order)
			{
				if (Quotas[Category] <= (bRespectMinimum ? Low[Category] : 0)) continue;
				if (Best == INDEX_NONE || Quotas[Category] - Ideal[Category] > Quotas[Best] - Ideal[Best] + 1e-9) Best = Category;
			}
			if (Best != INDEX_NONE) break;
		}
		--Quotas[Best];
		--Total;
	}
	return Quotas;
}

// ---------------------------------------------------------------------------
// 2단계: 공간 분산
// ---------------------------------------------------------------------------

void FItemSpawnPlanner::DisperseCategories(const TArray<int32>& FreePoints, TArray<int32> Quotas)
{
	const int32 NumCategories = Input.Categories.Num();
	Field.SetNum(NumCategories);
	for (TArray<double>& Values : Field) Values.Init(0.0, Input.Points.Num());
	for (int32 Point = 0; Point < Input.Points.Num(); ++Point)
	{
		if (PointCategories[Point] != INDEX_NONE) AddToField(Point, PointCategories[Point], 1.0);
	}

	TArray<int32> Order = FreePoints;
	Shuffle(Order);
	TArray<int32> Assigned;
	for (int32 Index = 0; Index < Order.Num(); ++Index)
	{
		const int32 Point = Order[Index];
		int32 Best = INDEX_NONE;
		double BestScore = 0.0;
		for (int32 Category = 0; Category < NumCategories; ++Category)
		{
			if (Quotas[Category] <= 0) continue;
			const double RemainingShare = static_cast<double>(Quotas[Category]) / (Order.Num() - Index);
			const double Score = Field[Category][Point] - RemainingShare + Rng.FRand() * 1e-4;
			if (Best == INDEX_NONE || Score < BestScore)
			{
				Best = Category;
				BestScore = Score;
			}
		}
		if (Best == INDEX_NONE) break;
		--Quotas[Best];
		PointCategories[Point] = Best;
		Assigned.Add(Point);
		AddToField(Point, Best, 1.0);
	}

	// 서로 다른 카테고리의 자리만 바꾸므로 할당량은 변하지 않는다.
	const int64 Iterations = Assigned.Num() < 2 ? 0
		: static_cast<int64>(Assigned.Num()) * FMath::Max(0, Input.Dispersion.SwapIterationsPerPoint);
	for (int64 Iteration = 0; Iteration < Iterations; ++Iteration)
	{
		const int32 A = Assigned[Rng.RandRange(0, Assigned.Num() - 1)];
		const int32 B = Assigned[Rng.RandRange(0, Assigned.Num() - 1)];
		const int32 CategoryA = PointCategories[A];
		const int32 CategoryB = PointCategories[B];
		if (CategoryA == CategoryB) continue;

		const double Before = Field[CategoryA][A] + Field[CategoryB][B];
		const double After = Field[CategoryB][A] - GetRepulsion(CategoryB, A, B)
			+ Field[CategoryA][B] - GetRepulsion(CategoryA, A, B);
		if (After >= Before - 1e-6) continue;

		AddToField(A, CategoryA, -1.0);
		AddToField(B, CategoryB, -1.0);
		AddToField(A, CategoryB, 1.0);
		AddToField(B, CategoryA, 1.0);
		PointCategories[A] = CategoryB;
		PointCategories[B] = CategoryA;
	}
}

// ---------------------------------------------------------------------------
// 3단계: 희귀도에 따른 아이템 선택
// ---------------------------------------------------------------------------

void FItemSpawnPlanner::SelectItems()
{
	const auto AddAssignment = [this](int32 Point, int32 Item, int32 Quantity, bool bGuaranteed)
	{
		FItemSpawnPlan::FAssignment& Assignment = Result.Assignments.AddDefaulted_GetRef();
		Assignment.Point = Point;
		Assignment.Item = Item;
		Assignment.Category = PointCategories[Point];
		Assignment.Quantity = Quantity;
		Assignment.bGuaranteed = bGuaranteed;
	};

	TArray<int32> Order;
	for (int32 Point = 0; Point < Input.Points.Num(); ++Point)
	{
		if (Input.Points[Point].bResolved) continue;
		if (PointGuaranteed[Point] == INDEX_NONE)
		{
			Order.Add(Point);
			continue;
		}
		const FItemSpawnPlanInput::FGuaranteed& Entry = Input.Guaranteed[PointGuaranteed[Point]];
		AddAssignment(Point, Entry.Item, Entry.Quantity, true);
	}

	// MaxPerMap이 있는 아이템이 특정 박스에 치우치지 않도록 섞고, 후보가 제한된 지정 박스를 먼저 처리한다.
	Shuffle(Order);
	Order.StableSort([this](int32 A, int32 B) { return Input.Points[A].bClassSpecified && !Input.Points[B].bClassSpecified; });
	for (const int32 Point : Order)
	{
		int32 Item = SelectItem(Point, PointCategories[Point]);
		if (Item == INDEX_NONE && !Input.Points[Point].bClassSpecified && PointCategories[Point] != INDEX_NONE)
		{
			// 지정 박스가 이 카테고리의 MaxPerMap을 먼저 소진했다면 다른 카테고리로 채운다.
			TArray<int32> Fallbacks;
			for (int32 Category = 0; Category < Input.Categories.Num(); ++Category)
			{
				const FItemSpawnPlanInput::FCategory& Rule = Input.Categories[Category];
				if (Category == PointCategories[Point] || Rule.Ratio <= 0.0) continue;
				int32 Count = 0;
				for (const int32 Other : PointCategories) Count += Other == Category ? 1 : 0;
				if (Rule.MaxCount < 0 || Count < Rule.MaxCount) Fallbacks.Add(Category);
			}
			Shuffle(Fallbacks);
			for (const int32 Category : Fallbacks)
			{
				Item = SelectItem(Point, Category);
				if (Item == INDEX_NONE) continue;
				PointCategories[Point] = Category;
				break;
			}
		}

		int32 Quantity = 0;
		if (Item != INDEX_NONE)
		{
			PointItems[Point] = Item;
			++ItemCounts[Item];
			const FInt32Interval& Range = Input.Items[Item].Quantity;
			if (Range.Min > 0) Quantity = Rng.RandRange(Range.Min, FMath::Max(Range.Min, Range.Max));
		}
		AddAssignment(Point, Item, Quantity, false);
	}
	Result.Assignments.Sort([](const FItemSpawnPlan::FAssignment& A, const FItemSpawnPlan::FAssignment& B) { return A.Point < B.Point; });
}

int32 FItemSpawnPlanner::SelectItem(int32 Point, int32 Category)
{
	const FItemSpawnPlanInput::FPoint& Data = Input.Points[Point];
	if (!Data.bClassSpecified && Category == INDEX_NONE) return INDEX_NONE;

	TSet<int32> NearbyItems;
	if (Input.Dispersion.NearbyDuplicateWeightScale < 1.f)
	{
		const double Spacing = Input.Categories.IsValidIndex(Category) ? Input.Categories[Category].Spacing : Input.Dispersion.DefaultSpacing;
		const double NearbySquared = FMath::Square(Spacing * 0.5);
		for (int32 Other = 0; Other < Input.Points.Num(); ++Other)
		{
			if (Other != Point && PointItems[Other] != INDEX_NONE && GetDistanceSquared(Point, Other) < NearbySquared)
				NearbyItems.Add(PointItems[Other]);
		}
	}

	TArray<TPair<int32, double>> Candidates;
	double TotalWeight = 0.0;
	const auto AddCandidate = [&](int32 Item)
	{
		if (!IsRandomCandidate(Item)) return;
		double Weight = Input.Items[Item].Weight;
		if (NearbyItems.Contains(Item)) Weight *= Input.Dispersion.NearbyDuplicateWeightScale;
		Candidates.Emplace(Item, Weight);
		TotalWeight += Weight;
	};
	if (Data.bClassSpecified)
	{
		for (const int32 Item : Data.AllowedItems) AddCandidate(Item);
	}
	else
	{
		for (int32 Item = 0; Item < Input.Items.Num(); ++Item)
		{
			if (Input.Items[Item].Category == Category) AddCandidate(Item);
		}
	}
	if (Candidates.IsEmpty()) return INDEX_NONE;

	double Roll = Rng.FRand() * TotalWeight;
	for (const TPair<int32, double>& Candidate : Candidates)
	{
		Roll -= Candidate.Value;
		if (Roll < 0.0) return Candidate.Key;
	}
	return Candidates.Last().Key;
}

// ---------------------------------------------------------------------------

double FItemSpawnPlanner::GetDistanceSquared(int32 A, int32 B) const
{
	const FItemSpawnPlanInput::FPoint& PointA = Input.Points[A];
	const FItemSpawnPlanInput::FPoint& PointB = Input.Points[B];
	FVector Delta = PointA.Location - PointB.Location;
	Delta.Z *= Input.Dispersion.VerticalDistanceScale;
	double DistanceSquared = Delta.SizeSquared();
	if (PointA.Room != INDEX_NONE && PointA.Room == PointB.Room)
		DistanceSquared /= FMath::Square(1.0 + FMath::Max(0.f, Input.Dispersion.SameRoomPenalty));
	return DistanceSquared;
}

double FItemSpawnPlanner::GetRepulsion(int32 Category, int32 A, int32 B) const
{
	// 가우시안만 쓰면 박스가 Spacing보다 촘촘할 때 거리 차이가 거의 반영되지 않는다.
	// 역제곱 항을 곱해 가까운 쌍일수록 확실히 큰 벌점을 받게 한다. 0.01은 겹친 박스의 상한이다.
	const double Normalized = GetDistanceSquared(A, B) / FMath::Square(FMath::Max(1.0, Input.Categories[Category].Spacing));
	return FMath::Exp(-0.5 * Normalized) / (Normalized + 0.01);
}

void FItemSpawnPlanner::AddToField(int32 Point, int32 Category, double Sign)
{
	for (int32 Other = 0; Other < Input.Points.Num(); ++Other)
	{
		if (Other != Point) Field[Category][Other] += Sign * GetRepulsion(Category, Point, Other);
	}
}

bool FItemSpawnPlanner::IsRandomCandidate(int32 Item) const
{
	const FItemSpawnPlanInput::FItem& Data = Input.Items[Item];
	return Data.Weight > 0.0 && !ExtraRandomBlocked[Item] && (Data.MaxPerMap < 0 || ItemCounts[Item] < Data.MaxPerMap);
}

void FItemSpawnPlanner::Shuffle(TArray<int32>& Values)
{
	for (int32 Index = Values.Num() - 1; Index > 0; --Index) Values.Swap(Index, Rng.RandRange(0, Index));
}
