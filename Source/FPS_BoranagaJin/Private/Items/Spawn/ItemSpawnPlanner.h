#pragma once

#include "CoreMinimal.h"
#include "Math/RandomStream.h"
#include "Items/Spawn/ItemSpawnConfig.h"

/** 월드와 에셋을 모르는 순수 계획 입력. 모든 참조는 배열 인덱스다. */
struct FItemSpawnPlanInput
{
	struct FCategory
	{
		double Ratio = 0.0;
		int32 MinCount = 0;
		int32 MaxCount = -1;
		double Spacing = 1500.0;
	};

	struct FItem
	{
		int32 Category = INDEX_NONE;
		/** 0이면 일반 랜덤 생성의 후보가 아니다. */
		double Weight = 0.0;
		int32 MaxPerMap = -1;
		FInt32Interval Quantity = FInt32Interval(0, 0);
	};

	struct FPoint
	{
		FVector Location = FVector::ZeroVector;
		int32 Room = INDEX_NONE;
		/** 클래스가 지정된 박스. AllowedItems 안에서만 고른다. */
		bool bClassSpecified = false;
		TArray<int32> AllowedItems;
		/** 지정 클래스 또는 이미 생성된 아이템의 카테고리. */
		int32 Category = INDEX_NONE;
		bool bResolved = false;
		int32 ResolvedItem = INDEX_NONE;
	};

	struct FGuaranteed
	{
		int32 Item = INDEX_NONE;
		int32 MinCount = 1;
		int32 MaxCount = 0;
		bool bAllowExtraRandomSpawns = true;
		double Spacing = 1500.0;
		int32 Quantity = 0;
		TArray<int32> EligiblePoints;
	};

	TArray<FCategory> Categories;
	TArray<FItem> Items;
	TArray<FPoint> Points;
	TArray<FGuaranteed> Guaranteed;
	FItemSpawnDispersionSettings Dispersion;
	/** 로드 후에는 범위를 다시 굴리지 않고 최솟값만 보장한다. */
	bool bGuaranteeMinimumOnly = false;
};

struct FItemSpawnPlan
{
	struct FAssignment
	{
		int32 Point = INDEX_NONE;
		/** INDEX_NONE이면 후보가 없어 비워 둔다. */
		int32 Item = INDEX_NONE;
		int32 Category = INDEX_NONE;
		int32 Quantity = 0;
		bool bGuaranteed = false;
	};

	struct FShortage
	{
		int32 Guaranteed = INDEX_NONE;
		int32 Required = 0;
		int32 Placed = 0;
	};

	TArray<FAssignment> Assignments;
	TArray<FShortage> Shortages;
};

/** 필수 배치 -> 할당량 -> 공간 분산 -> 희귀도 선택. */
class FItemSpawnPlanner
{
public:
	static FItemSpawnPlan Plan(const FItemSpawnPlanInput& Input, FRandomStream& Rng);

private:
	FItemSpawnPlanner(const FItemSpawnPlanInput& InInput, FRandomStream& InRng);

	void PlaceGuaranteedItems();
	bool TryReserve(int32 GuaranteedIndex, int32 Point, TSet<int32>& VisitedPoints);
	int32 ChooseGuaranteedPoint(int32 GuaranteedIndex, const TArray<int32>& Candidates);
	void AssignCategories();
	TArray<int32> CalculateQuotas(const TArray<int32>& FreePoints);
	void DisperseCategories(const TArray<int32>& FreePoints, TArray<int32> Quotas);
	void SelectItems();
	int32 SelectItem(int32 Point, int32 Category);

	double GetDistanceSquared(int32 A, int32 B) const;
	double GetRepulsion(int32 Category, int32 A, int32 B) const;
	void AddToField(int32 Point, int32 Category, double Sign);
	bool IsRandomCandidate(int32 Item) const;
	void Shuffle(TArray<int32>& Values);

	const FItemSpawnPlanInput& Input;
	FRandomStream& Rng;
	TArray<int32> PointCategories;
	TArray<int32> PointItems;
	TArray<int32> PointGuaranteed;
	TArray<int32> ItemCounts;
	TArray<bool> ExtraRandomBlocked;
	/** Field[Category][Point] = 해당 카테고리로 배치된 다른 박스들이 주는 반발 에너지의 합. */
	TArray<TArray<double>> Field;
	FItemSpawnPlan Result;
};
