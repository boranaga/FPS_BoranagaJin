#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Items/Spawn/ItemSpawnConfig.h"
#include "ItemSpawnSubsystem.generated.h"

class AItem;
class AItemPickUp;
class AItemSpawnPoint;
class UCustomGameInstance;
struct FItemSpawnPlanInput;

DECLARE_LOG_CATEGORY_EXTERN(LogItemSpawn, Log, All);

/** 맵에 배치된 모든 생성 박스를 수집하고, 어떤 아이템을 어디에 생성할지 결정한다. */
UCLASS()
class FPS_BORANAGAJIN_API UItemSpawnSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	void RegisterSpawnPoint(AItemSpawnPoint* Point);
	void UnregisterSpawnPoint(AItemSpawnPoint* Point);

	/**
	 * 아직 생성하지 않은 박스만 계획하고 생성한다. 새 게임과 로드가 모두 이 함수를 사용한다.
	 * 세이브 데이터가 있으면 반드시 적용한 뒤에 호출해야 중복 생성되지 않는다.
	 */
	void GenerateUnresolved();

	/** 난이도나 게임 모드에 따라 Config의 필수 목록을 대체한다. GenerateUnresolved보다 먼저 호출해야 한다. */
	UFUNCTION(BlueprintCallable, Category = "Item Spawn")
	void SetGuaranteedOverride(const TArray<FItemSpawnGuaranteedEntry>& Entries);

	/** 이번 세션에서 생성한 픽업을 회수하고 다시 생성한다. 로드로 복원된 박스는 유지한다. Seed가 0이면 무작위. */
	void DebugRerollAll(int32 Seed = 0);

	/** 현재 맵의 Config. 없으면 GameInstance의 기본 Config를 사용한다. */
	static const UItemSpawnConfig* FindConfig(const UWorld& World, const UCustomGameInstance* GameInstance);

#if WITH_EDITOR
	/** Map Check에서 필수 아이템을 놓을 박스가 충분한지 검사한다. */
	static void ValidateSpawnPoints(const UWorld& World, const TArray<AItemSpawnPoint*>& Points, TArray<FText>& OutProblems);
#endif

	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** UClass와 액터를 플래너가 사용하는 인덱스로 변환한다. OutItemClasses는 Items와 같은 순서다. */
	static void BuildPlanInput(const UWorld& World, const UItemSpawnConfig& Config,
		const TArray<FItemSpawnGuaranteedEntry>& GuaranteedItems, const TArray<AItemSpawnPoint*>& Points,
		FItemSpawnPlanInput& OutInput, TArray<UClass*>& OutItemClasses);

	AItemPickUp* SpawnPickUp(const AItemSpawnPoint& Point, UClass* ItemClass, int32 Quantity) const;
	void Generate(int32 SeedOverride);

	TArray<TWeakObjectPtr<AItemSpawnPoint>> SpawnPoints;
	TMap<TWeakObjectPtr<AItemSpawnPoint>, TWeakObjectPtr<AItemPickUp>> SpawnedPickUps;
	TOptional<TArray<FItemSpawnGuaranteedEntry>> GuaranteedOverride;
	bool bGenerated = false;
};
