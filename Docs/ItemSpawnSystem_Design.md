# ItemPickUp 랜덤 생성 시스템 설계

> 상태: 구현 완료 (2026-12-13). 작성일 2026-12-11. 사용법은 [ItemSpawnSystem_Usage.md](ItemSpawnSystem_Usage.md), 설계와 달라진 점은 13절을 참고한다.
> 대상: UE 5.7 C++ / `FPS_BoranagaJin` 모듈

## 0. 요구사항 정리

| # | 요구사항 | 설계에서 담당하는 요소 |
| --- | --- | --- |
| R1 | 맵 곳곳에 "랜덤 생성 박스"를 배치하고, 해당 Transform에 ItemPickUp 하나가 생성된다 | `AItemSpawnPoint` (레벨 배치 액터) |
| R2 | 박스마다 생성될 아이템의 클래스(Weapon, ThrowableWeapon, WeaponAttachmentItem, Headgear 등)를 지정할 수 있다 | `AItemSpawnPoint::CategoryClass` (`TSubclassOf<AItem>`) |
| R3 | 클래스를 지정하면 그 클래스의 세부 아이템 중 하나가 랜덤 생성된다 | `UItemSpawnSubsystem`의 아이템 선택 단계 |
| R4 | 클래스를 지정하지 않으면 랜덤 클래스의 랜덤 아이템이 생성된다 | 카테고리 할당 단계 (자유 박스) |
| R5 | Item 클래스에 드롭 확률(희귀도) 개념을 추가한다 | `AItem`의 `Rarity`, `SpawnWeightOverride`, `bCanRandomSpawn` |
| R6 | 같은 카테고리 안에서는 희귀도에 따라 가중치 랜덤으로 생성된다 | 희귀도 → 가중치 테이블 (`UItemSpawnConfig`) |
| R7 | 맵 전체의 박스 정보를 하나의 시스템이 수집·관리한다 | `UItemSpawnSubsystem` (`UWorldSubsystem`) |
| R8 | 그 시스템이 카테고리별 비중(예: Weapon 30%, Throwable 40%, Headgear 5%)과 분포를 결정하고, 같은 카테고리가 한 곳에 몰리지 않게 분배한다 | 할당량 계산 + 공간 분산 최적화 |
| R9 | 기존 SaveSystem, ObjectPoolingSystem과 연동된다 | 7장, 8장 |
| R10 | 한 게임에 반드시 스폰되어야 하는 아이템의 종류와, 필수 아이템마다 생성 개수를 지정할 수 있다 | `UItemSpawnConfig::GuaranteedItems`, 7.0 (0단계: 필수 아이템 선배치) |

---

## 1. 현재 프로젝트 구조 분석 (설계의 전제)

### 1.1 아이템 / 픽업

- `AItem : AActor, IPoolableActorInterface, ISaveableActorInterface`
  - 파생 클래스: `AWeapon`(→ `AWeaponTargeting`), `AThrowableWeapon`(→ `AGrenade`, `ASmokeGrenade`), `AWeaponAttachmentItem`(→ `AWeaponLightAttachmentItem`), `AHeadgearItem`(→ `AGasMaskItem`), `ABandageItem`, `ABatteryItem`, `AFlashlightItem`. 실제 아이템은 이 클래스들의 **Blueprint 자식**(BP_Rifle 등)이다.
  - `ItemPickUpClass` (`TSubclassOf<AItemPickUp>`, EditAnywhere, protected): 이 아이템이 월드에 놓일 때 사용할 픽업 BP. 현재 public getter가 없다.
  - `ItemID`(DataTable row 이름이자 저장 ID), `ItemName`(`EItemName`).
  - `BeginPlay`에서 `UObjectPoolSubsystem::RegisterActor(this, true)`로 스스로 풀에 등록한다.
- `AItemPickUp : ADestructibleObject, IPoolableActorInterface`
  - `ItemClass`가 **EditDefaultsOnly**다. 즉 "픽업 BP 하나 = 아이템 클래스 하나"인 1:1 구조다 (BP_RiflePickUp → BP_Rifle).
  - `DroppedItemState`(`FItemInstanceSaveData`)가 있으면 `ItemClass`를 대체한다. 이는 플레이어가 버린 아이템 전용이다.
  - `bIsActiveInPool`, `ItemNum`, `NumAmmo`, `DroppedItemState`가 `SaveGame`이다.
  - `BeginPlay`에서 풀에 등록하고(`bStartActive = true`), 습득 시 `ReturnToPool`된다.
- `AItem::CreateDroppedItemPickUp()`: `ItemPickUpClass`로 풀에서 픽업을 꺼내는 기존 경로다. **랜덤 생성도 이와 같은 방식으로 "아이템 클래스 → CDO의 ItemPickUpClass → 풀에서 Spawn"을 따른다.**

### 1.2 ObjectPoolSubsystem

- `UWorldSubsystem`. 클래스별 `FActorPool`(Available / Active)을 관리한다.
- `SpawnFromPool(Class, Loc, Rot, bShouldCreateNewActor)`: Available에서 꺼내거나 새로 만든다. 새로 만든 액터(`CreateNewActor`)에는 `SetRuntimeSpawned(true)`가 호출된다.
- `EnsurePoolCapacity(Class, MinTotal)` 및 `PrewarmPool`이 있다.

### 1.3 SaveGameSubsystem

- `UGameInstanceSubsystem`. 저장 시 `CaptureWorldActorData_Upgrade`가 월드의 모든 `ISaveableActorInterface` 액터를 순회하고 `UPROPERTY(SaveGame)`을 직렬화한다.
  - `IsRuntimeSpawned()`가 참이면 `RuntimeSpawnedWorldActorData`에, 거짓이면 `WorldActorData`에 들어간다.
- 로드 흐름: 레벨 오픈 → 각 액터 `BeginPlay` → `ADefaultGameMode::BeginPlay`가 **다음 틱에** `TryApplyLoadedGame()` 실행 → `ApplyLoadedGame()`.
  - `RestoreRuntimeSpawnedWorldActorData`: 저장된 클래스로 `SpawnFromPool(..., true)` 후 Transform과 SaveGame 프로퍼티를 복원한다. **런타임에 풀에서 생성된 픽업은 별도 작업 없이 저장·복원된다.**
  - `RestoreWorldActorData`: 레벨 배치 액터를 `GetInstanceID()`로 찾아 복원한다.
- 주의할 점:
  - `ADestructibleObject::InstanceID`는 `SaveGame`이 아니다. 런타임 생성 픽업은 로드할 때마다 새 GUID를 받는다. 따라서 **박스 → 생성된 픽업의 링크를 GUID로 유지하는 설계는 피한다.**
  - 풀로 돌아간(비활성) 런타임 픽업도 현재 저장 대상에 포함된다. 기능에는 문제가 없지만 세이브 크기가 커진다 (10장 참고).

### 1.4 그 외 재사용할 패턴

- 등록형 월드 서브시스템: `USphericalScanSchedulerSubsystem`(액터가 BeginPlay에서 Register, EndPlay에서 Unregister).
- 맵별 정보: `UCustomGameInstance::PlayableMaps` (`TArray<FPlayableMapInfo>`). 맵별 설정을 연결할 자리로 적합하다.
- `ARoom`(구획 볼륨): 분산 계산 시 "같은 방" 판정에 활용할 수 있다 (선택 사항).
- 배치 액터 GUID 패턴: `InstanceID` + `PostEditImport`/`PostDuplicate`에서 재발급 (`AItem`, `ADestructibleObject`와 동일).

---

## 2. 전체 구조

```
┌──────────────────────────── 데이터 (에셋) ────────────────────────────┐
│ AItem CDO (BP_Rifle 등)                                                │
│   Rarity / SpawnWeightOverride / bCanRandomSpawn / ItemPickUpClass     │
│                                                                        │
│ UItemSpawnConfig (PrimaryDataAsset, 맵별)                             │
│   Categories[]   : BaseClass, Ratio, Min/Max, Spacing                  │
│   ItemPool[]     : TSoftClassPtr<AItem> (+ 선택적 가중치/수량 오버라이드) │
│   RarityWeights  : Common=100, Uncommon=40 ...                         │
│   분산 파라미터 / Seed                                                  │
└────────────────────────────────────────────────────────────────────────┘
            ▲ 참조 (FPlayableMapInfo.ItemSpawnConfig 또는 기본값)
┌──────────────────────────── 런타임 ────────────────────────────────────┐
│ AItemSpawnPoint (레벨 배치, N개)   ──Register──▶  UItemSpawnSubsystem    │
│   CategoryClass (None = 랜덤)                     (UWorldSubsystem)    │
│   SaveGame: bResolved, ResolvedItemClass          1) 할당량 계산        │
│                                                   2) 공간 분산 할당     │
│                                                   3) 희귀도 가중 선택   │
│                                                   4) 풀에서 픽업 Spawn  │
│                                                         │              │
│ ADefaultGameMode::TryApplyLoadedGame ──▶ GenerateUnresolved()          │
│                                                         ▼              │
│                                    UObjectPoolSubsystem::SpawnFromPool │
│                                                         │              │
│                          AItemPickUp (RuntimeSpawned) ──▶ SaveGameSubsystem │
└────────────────────────────────────────────────────────────────────────┘
```

### 새로 추가할 타입

| 타입 | 종류 | 파일 (제안) |
| --- | --- | --- |
| `EItemRarity` | UENUM | `Public/Items/Spawn/ItemRarity.h` |
| `UItemSpawnConfig` + `FItemSpawnCategoryRule`, `FItemSpawnPoolEntry`, `FItemSpawnGuaranteedEntry`, `FItemSpawnDispersionSettings` | UPrimaryDataAsset + USTRUCT | `Public/Items/Spawn/ItemSpawnConfig.h` |
| `AItemSpawnPoint` | AActor, ISaveableActorInterface | `Public/Items/Spawn/ItemSpawnPoint.h` |
| `UItemSpawnSubsystem` | UWorldSubsystem | `Public/Items/Spawn/ItemSpawnSubsystem.h` |
| (내부) `FItemSpawnPlanner` | 순수 C++ (UObject 아님) | `Private/Items/Spawn/ItemSpawnPlanner.h/.cpp` |

`FItemSpawnPlanner`는 월드와 풀을 모르는 순수 알고리즘 클래스로 분리한다. 위치 배열, 고정 카테고리, 비율을 입력받아 할당 결과만 반환한다. 이렇게 하면 에디터 미리보기와 자동화 테스트에서 그대로 재사용할 수 있다.

### 수정할 기존 타입

| 타입 | 변경 |
| --- | --- |
| `AItem` | 희귀도 관련 프로퍼티 3개, `GetItemPickUpClass()` public getter |
| `AItemPickUp` | (선택) `ApplySpawnQuantity(int32)`: 랜덤 수량을 적용한다 |
| `FPlayableMapInfo` | `TSoftObjectPtr<UItemSpawnConfig> ItemSpawnConfig` |
| `UCustomGameInstance` | `DefaultItemSpawnConfig` (PlayableMaps에 없는 맵, PIE 직접 실행용) |
| `ADefaultGameMode` | `TryApplyLoadedGame()` 끝에서 `UItemSpawnSubsystem::GenerateUnresolved()` 호출 |

---

## 3. 희귀도 (Item 클래스 확장)

### 3.1 `EItemRarity`

```cpp
UENUM(BlueprintType)
enum class EItemRarity : uint8
{
    Common,
    Uncommon,
    Rare,
    Epic,
    Legendary
};
```

### 3.2 `AItem`에 추가할 프로퍼티

```cpp
// Item.h  (Weapon.h처럼 CP949 파일이 섞여 있으므로 인코딩을 유지하며 편집할 것)
public:
    TSubclassOf<AItemPickUp> GetItemPickUpClass() const { return ItemPickUpClass; }
    EItemRarity GetRarity() const { return Rarity; }
    bool CanRandomSpawn() const { return bCanRandomSpawn; }
    float GetSpawnWeightOverride() const { return SpawnWeightOverride; }

protected:
    /** 같은 카테고리 안에서의 생성 확률 등급. 실제 가중치는 UItemSpawnConfig::RarityWeights에서 결정한다. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn")
    EItemRarity Rarity = EItemRarity::Common;

    /** 0보다 크면 희귀도 테이블 대신 이 값을 가중치로 사용한다. 미세 조정용이다. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn", meta = (ClampMin = "0"))
    float SpawnWeightOverride = 0.f;

    /** 키카드, 퓨즈 등 퀘스트 아이템이나 더미 아이템은 false로 설정해 랜덤 생성에서 제외한다. */
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item|Spawn")
    bool bCanRandomSpawn = true;
```

- **CDO(EditDefaultsOnly) 값만 사용한다.** 런타임 인스턴스를 만들지 않고 `ItemClass->GetDefaultObject<AItem>()`로 읽는다.
- 이 값들은 SaveGame이 아니다. 설정 데이터이기 때문이다.
- 희귀도를 `FItemData`(DataTable)에 둘 수도 있다. 하지만 요구사항이 "Item 클래스에 추가"이고, Weapon 계열은 별도 DataTable(`FWeaponData`)을 사용한다. 따라서 공통 부모인 `AItem` CDO에 두는 편이 단순하다.

### 3.3 가중치 결정 규칙

```
Weight(item) =
    PoolEntry.WeightOverride > 0     ? PoolEntry.WeightOverride        // 맵별 조정 (최우선)
  : Item.SpawnWeightOverride > 0     ? Item.SpawnWeightOverride        // 아이템별 조정
  :                                    Config.RarityWeights[Item.Rarity]

P(item | category) = Weight(item) / Σ Weight(같은 카테고리의 후보)
```

기본 희귀도 가중치(제안): Common 100 / Uncommon 40 / Rare 15 / Epic 5 / Legendary 1.
같은 카테고리에 Common 2개와 Rare 1개가 있으면, 각 Common의 확률은 100/215 ≈ 46.5%이고 Rare의 확률은 15/215 ≈ 7%다.

---

## 4. `UItemSpawnConfig` (맵별 생성 정책 DataAsset)

```cpp
USTRUCT(BlueprintType)
struct FItemSpawnCategoryRule
{
    GENERATED_BODY()

    /** 이 카테고리를 대표하는 기반 클래스. 예: AWeapon, AThrowableWeapon, AWeaponAttachmentItem, AHeadgearItem */
    UPROPERTY(EditAnywhere, meta = (AllowAbstract = "true"))
    TSubclassOf<AItem> BaseClass;

    /** 전체 박스 중 이 카테고리가 차지할 비중(상대값). 합이 100일 필요는 없으며 내부에서 정규화한다. */
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
    float Ratio = 0.f;

    /** 선택: 최소/최대 생성 개수 (-1 = 제한 없음) */
    UPROPERTY(EditAnywhere) int32 MinCount = 0;
    UPROPERTY(EditAnywhere) int32 MaxCount = -1;

    /** 같은 카테고리 박스 사이의 목표 간격(cm). 0이면 Dispersion.DefaultSpacing을 사용한다. */
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0"))
    float PreferredSpacing = 0.f;
};

USTRUCT(BlueprintType)
struct FItemSpawnPoolEntry
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) TSoftClassPtr<AItem> ItemClass;
    /** 0보다 크면 CDO의 희귀도와 SpawnWeightOverride보다 우선한다 (이 맵에서만 적용). */
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0")) float WeightOverride = 0.f;
    /** 선택: 스택 아이템의 생성 수량 범위. Min<=0이면 픽업 BP의 기본값을 사용한다. */
    UPROPERTY(EditAnywhere) FInt32Interval Quantity = FInt32Interval(0, 0);
    /** 선택: 맵 전체에서 이 아이템이 생성될 최대 개수 (-1 = 제한 없음) */
    UPROPERTY(EditAnywhere) int32 MaxPerMap = -1;
};

USTRUCT(BlueprintType)
struct FItemSpawnGuaranteedEntry
{
    GENERATED_BODY()

    /** 반드시 생성할 아이템. ItemPool에 없어도 되고, bCanRandomSpawn == false여도 된다 (키카드 등 퀘스트 아이템용). */
    UPROPERTY(EditAnywhere) TSoftClassPtr<AItem> ItemClass;

    /** 한 게임에 생성할 개수. MaxCount > MinCount이면 새 게임마다 [MinCount, MaxCount]에서 정한다. */
    UPROPERTY(EditAnywhere, meta = (ClampMin = "1")) int32 MinCount = 1;
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0")) int32 MaxCount = 0;   // 0 또는 MinCount 이하 = 고정 개수

    /** 필수 개수와 별도로, 일반 랜덤 생성에서 추가로 나올 수 있는지 여부 */
    UPROPERTY(EditAnywhere) bool bAllowExtraRandomSpawns = true;

    /** 선택: 이 태그를 가진 박스에만 배치한다 (예: "Area_B"). None이면 제한하지 않는다. */
    UPROPERTY(EditAnywhere) FName RequiredPointTag = NAME_None;

    /** 같은 필수 아이템끼리의 목표 간격(cm). 0이면 카테고리 간격 또는 DefaultSpacing을 사용한다. */
    UPROPERTY(EditAnywhere, meta = (ClampMin = "0")) float PreferredSpacing = 0.f;

    /** 선택: 스택 아이템의 수량 (0 = 픽업 BP 기본값) */
    UPROPERTY(EditAnywhere) int32 Quantity = 0;
};

USTRUCT(BlueprintType)
struct FItemSpawnDispersionSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) float DefaultSpacing = 1500.f;    // σ (cm)
    UPROPERTY(EditAnywhere) float VerticalDistanceScale = 3.f; // 층이 다르면 더 멀게 계산
    UPROPERTY(EditAnywhere) float SameRoomPenalty = 1.f;       // ARoom 공유 시 추가 페널티 (0 = 사용 안 함)
    UPROPERTY(EditAnywhere) int32 SwapIterationsPerPoint = 30; // 스왑 최적화 반복 횟수 = N * 이 값
};

UCLASS(BlueprintType)
class UItemSpawnConfig : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category = "Categories")
    TArray<FItemSpawnCategoryRule> Categories;

    UPROPERTY(EditAnywhere, Category = "Items")
    TArray<FItemSpawnPoolEntry> ItemPool;

    /** 한 게임에 반드시 생성되어야 하는 아이템과 개수 (4.5 참고) */
    UPROPERTY(EditAnywhere, Category = "Guaranteed")
    TArray<FItemSpawnGuaranteedEntry> GuaranteedItems;

    UPROPERTY(EditAnywhere, Category = "Rarity")
    TMap<EItemRarity, float> RarityWeights;

    UPROPERTY(EditAnywhere, Category = "Distribution")
    FItemSpawnDispersionSettings Dispersion;

    /** 0이면 새 게임마다 랜덤 시드를 사용한다. 0이 아니면 고정 시드를 사용한다 (디버그·재현용). */
    UPROPERTY(EditAnywhere, Category = "Debug")
    int32 FixedSeed = 0;

#if WITH_EDITOR
    /** AssetRegistry에서 AItem 파생 BP를 찾아 ItemPool을 채우는 편의 버튼 */
    UFUNCTION(CallInEditor, Category = "Items")
    void RefreshItemPoolFromAssetRegistry();
    virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
```

### 4.1 카테고리를 "클래스"로 정의하는 이유

- 요구사항이 "어떤 클래스의 아이템인지 지정"이다. 따라서 enum이 아닌 `TSubclassOf<AItem>`를 카테고리 키로 사용한다.
- **아이템의 소속 카테고리는 `Categories` 중 `ItemClass->IsChildOf(BaseClass)`를 만족하는 가장 구체적인(상속 깊이가 가장 깊은) 규칙**이다. `AGasMaskItem`은 `AHeadgearItem` 카테고리에 속하고, `AWeaponTargeting`은 `AWeapon` 카테고리에 속한다.
- 어느 카테고리에도 속하지 않는 아이템(예: 카테고리를 만들지 않은 Bandage)은 랜덤 생성에서 제외하고 경고 로그를 남긴다. "소모품" 카테고리가 필요하면 `BaseClass = AItem`인 규칙을 추가해 나머지를 받는 catch-all로 쓸 수 있다 (가장 덜 구체적이므로 다른 규칙과 충돌하지 않는다).

### 4.2 ItemPool을 명시적 리스트로 두는 이유

- BP 아이템 클래스는 로드하기 전에는 `TObjectIterator`로 찾을 수 없다. 쿠킹된 빌드에서 AssetRegistry로 파생 관계를 런타임에 해석하는 것도 번거롭고 느리다.
- 따라서 런타임에는 명시적 리스트만 사용하고, 에디터에서 `RefreshItemPoolFromAssetRegistry` 버튼으로 리스트를 자동으로 채우는 방식이 안전하다.
- 맵마다 등장 아이템을 다르게 할 수도 있다 (리스트에서 빼면 그 맵에는 나오지 않는다).

### 4.3 맵별 Config 결정 순서

1. `UCustomGameInstance::PlayableMaps`에서 현재 레벨과 `LevelAsset`이 일치하는 항목의 `ItemSpawnConfig`
2. 없으면 `UCustomGameInstance::DefaultItemSpawnConfig`
3. 그래도 없으면 생성하지 않고 경고를 남긴다 (박스는 비어 있는 상태로 남는다)

### 4.4 데이터 검증 (IsDataValid)

- `Ratio` 합이 0이면 오류
- `BaseClass`가 중복되면 오류
- `ItemPool` 항목 중 `bCanRandomSpawn == false`, `ItemPickUpClass == nullptr`, 소속 카테고리 없음 → 경고
- 카테고리에 후보 아이템이 0개면 경고 (그 카테고리로 할당된 박스는 생성 실패)
- `GuaranteedItems`: 같은 `ItemClass` 중복 → 오류, `ItemPickUpClass == nullptr` → 오류, `MinCount`가 해당 아이템의 `ItemPool.MaxPerMap`보다 크면 오류
- 박스 수가 필수 개수 합보다 적은지는 레벨을 알아야 판단할 수 있다. 따라서 DataAsset 검증이 아니라 `AItemSpawnPoint::CheckForErrors`(Map Check)와 런타임 로그에서 확인한다 (7.0 참고).

### 4.5 필수 아이템 (GuaranteedItems)

- 맵 Config마다 "이 게임에서 반드시 나와야 하는 아이템"과 그 개수를 지정한다.
  - 예 1: 탈출용 `BP_KeyCard` 1개, `BP_Fuse` 3개 (`bCanRandomSpawn = false`인 퀘스트 아이템)
  - 예 2: `BP_Pistol` 최소 2개, `BP_Bandage` 4~6개
- 필수 아이템은 **희귀도 룰렛을 거치지 않고 먼저 박스를 차지한다**. 나머지 박스가 기존 방식(비율 → 분산 → 희귀도)으로 채워진다.
- 필수 아이템이 카테고리에 속하면(`IsChildOf(BaseClass)`), 그 박스는 해당 카테고리의 개수로 집계된다. 따라서 "Weapon 30%" 같은 비율은 필수 아이템을 포함한 전체 기준으로 유지된다. 필수 개수가 목표치를 넘으면 필수가 우선한다.
- 어느 카테고리에도 속하지 않는 필수 아이템(키카드 등)은 비율 계산에서 빠지고, 박스 하나를 소모할 뿐이다.
- 개수를 범위로 지정하면 새 게임마다 `Rng`로 정한다. 정해진 개수는 저장하지 않는다. 로드할 때는 이미 생성된 박스 수로 다시 계산하기 때문이다 (7.0의 "이미 충족된 개수" 참고).
- (선택) 난이도나 게임 모드별로 필수 목록을 바꾸고 싶다면 `UItemSpawnSubsystem::SetGuaranteedOverride(TArray<FItemSpawnGuaranteedEntry>)`를 `GenerateUnresolved()` 이전에 호출하는 API를 둔다. 기본값은 Config의 목록이다.

---

## 5. `AItemSpawnPoint` (랜덤 생성 박스)

```cpp
UCLASS(Blueprintable)
class AItemSpawnPoint : public AActor, public ISaveableActorInterface
{
    GENERATED_BODY()
public:
    AItemSpawnPoint();

    /** None이면 Config의 비중에 따라 카테고리가 자동 결정된다.
     *  지정하면 IsChildOf(CategoryClass)인 아이템만 후보가 된다 (AGasMaskItem처럼 세부 클래스 지정도 가능). */
    UPROPERTY(EditInstanceOnly, Category = "Item Spawn", meta = (AllowAbstract = "true"))
    TSubclassOf<AItem> CategoryClass;

    /** 필수 아이템의 RequiredPointTag와 매칭되는 태그 (선택). 예: "Area_B", "SafeRoom" */
    UPROPERTY(EditInstanceOnly, Category = "Item Spawn")
    TArray<FName> SpawnPointTags;

    /** false이면 필수 아이템 배치 대상에서 제외한다 (예: 너무 위험한 위치) */
    UPROPERTY(EditInstanceOnly, Category = "Item Spawn")
    bool bAllowGuaranteedItems = true;

    /** 박스의 Transform 대신 사용할 Spawn 위치 오프셋 (선택) */
    UPROPERTY(EditAnywhere, Category = "Item Spawn")
    FTransform SpawnOffset;

    /** 선택: 아래쪽으로 트레이스해 바닥에 붙여 생성한다 */
    UPROPERTY(EditAnywhere, Category = "Item Spawn")
    bool bSnapToGround = false;

    FTransform GetSpawnTransform() const;
    bool IsResolved() const { return bResolved; }
    void MarkResolved(TSubclassOf<AItem> ItemClass);

    // ISaveableActorInterface
    virtual FGuid GetInstanceID() const override { return InstanceID; }
    virtual bool ShouldSaveTransform() const override { return false; }

protected:
    virtual void BeginPlay() override;   // Subsystem->RegisterSpawnPoint(this)
    virtual void EndPlay(const EEndPlayReason::Type Reason) override; // Unregister
#if WITH_EDITOR
    virtual void PostEditImport() override;   // InstanceID 재발급
    virtual void PostDuplicate(EDuplicateMode::Type Mode) override;
#endif

    UPROPERTY(VisibleInstanceOnly, Category = "Save")
    FGuid InstanceID;

    /** 이 박스가 이미 아이템을 생성했는지 여부. 로드 시 다시 굴리지 않게 하는 핵심 플래그다. */
    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
    bool bResolved = false;

    /** 생성된 아이템 클래스 (디버그 및 향후 리스폰용). */
    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
    TSoftClassPtr<AItem> ResolvedItemClass;

    /** 필수 아이템으로 배치된 박스인지 여부 (디버그 표시 및 통계용) */
    UPROPERTY(VisibleInstanceOnly, SaveGame, Category = "Item Spawn|State")
    bool bResolvedAsGuaranteed = false;

#if WITH_EDITORONLY_DATA
    UPROPERTY() TObjectPtr<UBillboardComponent> Sprite;
    UPROPERTY() TObjectPtr<UArrowComponent> Arrow;
    UPROPERTY() TObjectPtr<UTextRenderComponent> CategoryLabel; // 에디터에서 카테고리 이름 표시
#endif
};
```

- 게임 중에는 보이지 않고 충돌도 없는 마커다 (`SetActorHiddenInGame(true)`, `SetActorEnableCollision(false)`). 다만 저장 상태(`bResolved`)를 가져야 하므로 에디터 전용 액터로 만들지는 않는다.
- 저장 경로는 기존 `WorldActorData` 경로(레벨 배치 + InstanceID)를 그대로 탄다. **SaveGameSubsystem 코드를 수정할 필요가 없다.**
- 에디터에서 `CategoryClass`에 따라 빌보드 색이나 라벨을 바꿔 주면 배치할 때 분포를 눈으로 확인하기 쉽다.

---

## 6. `UItemSpawnSubsystem` (중앙 관리 시스템)

```cpp
UCLASS()
class UItemSpawnSubsystem : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    void RegisterSpawnPoint(AItemSpawnPoint* Point);
    void UnregisterSpawnPoint(AItemSpawnPoint* Point);

    /** 아직 생성하지 않은(bResolved == false) 박스만 대상으로 계획 → 생성한다.
     *  새 게임과 로드 모두 이 함수 하나로 처리한다. */
    void GenerateUnresolved();

    /** 디버그용: 모든 박스를 초기화하고 생성된 픽업을 풀로 반환한 뒤 다시 생성한다 (PIE 전용) */
    void DebugRerollAll(int32 Seed = 0);

    const UItemSpawnConfig* GetActiveConfig() const;

protected:
    virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override; // Game, PIE만

private:
    bool BuildCandidateTable();           // Config → 카테고리별 후보 목록, 가중치
    FItemSpawnPlan Plan(const TArray<AItemSpawnPoint*>& Unresolved, FRandomStream& Rng) const;
    void Execute(const FItemSpawnPlan& Plan);

    UPROPERTY() TArray<TWeakObjectPtr<AItemSpawnPoint>> SpawnPoints;
    UPROPERTY() TObjectPtr<const UItemSpawnConfig> ActiveConfig;

    struct FCategoryRuntime
    {
        TSubclassOf<AItem> BaseClass;
        float Ratio;
        TArray<TSubclassOf<AItem>> Items;
        TArray<float> Weights;       // 같은 인덱스
        TArray<int32> Quantities...; // 선택
    };
    TArray<FCategoryRuntime> Categories;
    bool bGenerated = false;
};
```

### 6.1 실행 시점 (중요)

```
레벨 오픈
 ├─ 각 AItemSpawnPoint::BeginPlay → RegisterSpawnPoint (수집만 하고 생성하지 않는다)
 ├─ ADefaultGameMode::BeginPlay → SetTimerForNextTick(TryApplyLoadedGame)
 └─ (다음 틱) TryApplyLoadedGame
       ├─ HasPendingLoad() 이면 ApplyLoadedGame()
       │     ├─ RestoreRuntimeSpawned…: 저장된 랜덤 픽업이 풀에서 복원됨
       │     └─ RestoreWorldActorData : 각 박스의 bResolved=true 복원
       └─ ItemSpawnSubsystem->GenerateUnresolved()   ◀ 새로 추가하는 호출
             · 새 게임 : 모든 박스가 미해결 → 전체 생성
             · 로드    : 해결된 박스는 건너뜀 → 아무것도 생성되지 않음
             · 예외    : 이 시스템 도입 전 세이브 / 세이브 이후 새로 배치한 박스 → 그 박스만 생성
```

- **BeginPlay에서 바로 생성하면 안 된다.** 로드 데이터가 적용되기 전에 굴리면, 복원되는 픽업과 새로 굴린 픽업이 중복된다.
- `OnSaveGameApplied` 델리게이트를 구독하는 방식도 가능하다. 하지만 새 게임 경로에서는 브로드캐스트되지 않으므로, 두 경로를 모두 지나는 `TryApplyLoadedGame` 끝에서 명시적으로 호출하는 편이 단순하다.
- `ApplyLoadedGame()`이 실패한 경우(레벨 불일치 등) 기존 동작을 유지한다. 이때는 `GenerateUnresolved()`가 새 게임처럼 생성한다. 이 정책은 구현 시 확정해야 한다 (11장).

### 6.2 이미 해결된 박스를 계획에 반영하기

로드 후 일부 박스만 새로 생성하는 경우, 이미 해결된 박스의 카테고리(`ResolvedItemClass`로 역산)를 **고정 박스**로 취급한다. 그러면 비율과 분산 계산이 맵 전체 기준으로 유지된다. 새 게임에서는 고정 박스가 `CategoryClass`를 지정한 박스뿐이다.

필수 아이템도 같은 방식으로 처리한다. 이미 해결된 박스 중 `ResolvedItemClass`가 필수 아이템인 박스 수를 "이미 충족된 개수"로 센다. 플레이어가 이미 주운 아이템도 박스는 해결 상태이므로 충족된 개수에 포함되고, 다시 생성되지 않는다.

---

## 7. 분포 알고리즘 (`FItemSpawnPlanner`)

입력:

- 박스 N개의 위치 `P[i]`, 각 박스의 고정 카테고리(`CategoryClass`를 지정했거나 이미 해결된 박스) 또는 미지정
- 카테고리별 비중 `r_c`, Min/Max, 간격 σ_c
- 필수 아이템 목록 (아이템, 개수, 태그 조건, 간격)
- `FRandomStream Rng`

출력: 각 박스의 카테고리 → 각 박스의 아이템 클래스(+수량)

전체 순서: **0단계 필수 아이템 선배치 → 1단계 카테고리 할당량 → 2단계 공간 분산 → 3단계 희귀도 선택**

### 7.0 0단계: 필수 아이템 선배치

```
for each 필수 항목 g (배치 가능한 박스가 적은 항목부터 처리: 태그 조건이 까다로운 것 우선):
    Count_g   = (MaxCount > MinCount) ? Rng.RandRange(MinCount, MaxCount) : MinCount
    Done_g    = 이미 해결된 박스 중 ResolvedItemClass == g 인 수        // 로드 시
    Need_g    = max(0, Count_g - Done_g)
    Eligible  = 미해결 박스 중
                  bAllowGuaranteedItems
                  && (CategoryClass == None || g.ItemClass->IsChildOf(CategoryClass))
                  && (RequiredPointTag == None || SpawnPointTags.Contains(RequiredPointTag))
                  && 아직 다른 필수 아이템이 차지하지 않음
    Need_g개의 박스를 Eligible에서 고른다 (아래 "박스 선택")
    고른 박스는 ItemClass = g 로 확정하고 이후 단계에서 '고정 박스'로 취급한다
```

**박스 선택 (분산 유지)**: 가중 farthest-point 방식이다.

1. 첫 박스는 Eligible에서 Rng로 무작위로 고른다.
2. 다음 박스부터는 각 후보에 `score = min(같은 필수 아이템까지의 거리, σ_g) + β · min(같은 카테고리 고정 박스까지의 거리, σ_c) + 작은 Rng 지터`를 계산해 가장 큰 박스를 고른다. 같은 필수 아이템끼리 멀어지는 것이 우선이고, 기존 카테고리 분산도 해치지 않게 한다.
3. 후보 우선순위: `CategoryClass`가 해당 카테고리로 지정된 박스를 먼저 고려하고, 그다음 `CategoryClass == None`인 자유 박스를 고려한다. 디자이너가 "여기는 무기"라고 지정한 박스에 필수 무기가 들어가면, 자유 박스를 다른 카테고리 몫으로 남길 수 있다.

**1~3단계와의 관계**

- 필수 박스는 1단계의 `F_c`(고정 박스 수)에 더해진다. 자유 박스 수 `M`에서는 빠진다.
- 2단계의 스왑 대상이 아니다. 에너지 계산에는 포함되므로 주변 자유 박스가 같은 카테고리를 피해 배치된다.
- 3단계에서 `bAllowExtraRandomSpawns == false`인 필수 아이템은 후보에서 제외한다. `MaxPerMap`은 필수 개수를 포함해 센다.

**박스가 부족할 때**

- `Eligible`이 `Need_g`보다 적으면 가능한 만큼만 배치하고 `Error` 로그를 남긴다 (`필수 아이템 BP_Fuse: 3개 필요, 2개 배치`). PIE에서는 화면 메시지도 띄운다.
- 처리 순서는 "배치 가능한 박스가 적은 항목부터"다. 조건이 까다로운 아이템이 다른 아이템에 자리를 빼앗기지 않게 하기 위해서다.
- 에디터 Map Check(`AItemSpawnPoint::CheckForErrors` 또는 Subsystem의 에디터 유틸)에서 "필수 개수 합 > 박스 수"와 태그별 부족을 미리 경고한다.
- 레벨에 박스가 없는 경우에도 필수 아이템이 꼭 필요하다면, 대안으로 별도 `FallbackSpawnPoints`를 지정할 수 있다. 다만 이번 설계에서는 범위 밖으로 둔다 (11장).

### 7.1 1단계: 카테고리 할당량 (정확한 비율 보장)

박스마다 독립적으로 확률을 굴리면 박스 수가 적을 때 비율이 크게 흔들린다 (예: 박스 20개, Headgear 5% → 0개에서 3개까지 나올 수 있다). 요구사항이 "전체에서 30%, 40%…"이므로 **할당량(quota) 방식**을 기본으로 한다.

```
N        = 전체 박스 수
F_c      = 카테고리 c로 고정된 박스 수 (지정 박스 + 이미 해결된 박스)
M        = 자유 박스 수 (CategoryClass == None 이고 미해결)
T_c      = N * r_c / Σr                       // 맵 전체 목표치 (실수)
R_c      = max(0, T_c - F_c)                  // 자유 박스로 채울 부족분
Q_c      = 최대잉여법(Hamilton)으로 Σ Q_c = M 이 되게 정수화
           - floor(R_c * M / ΣR) 후 남은 자리를 소수부가 큰 순으로 배분 (동률이면 Rng)
           - ΣR == 0 이면(고정 박스가 이미 목표를 넘음) r_c 비율 그대로 M을 배분
Min/Max  : 정수화 후 MinCount/MaxCount로 보정하고, 넘치거나 모자란 만큼 다른 카테고리에서 가져온다
후보 아이템이 0개인 카테고리는 r_c = 0 으로 취급한다
```

- 고정 박스가 해당 카테고리의 목표치를 이미 넘었더라도 고정 박스를 바꾸지는 않는다. 디자이너의 지정이 우선이다.
- (옵션) `bUseExactQuota = false`로 두면 박스별 독립 확률 방식으로 동작하게 할 수 있다. 맵을 반복 플레이할 때 "이번엔 무기가 많다" 같은 편차를 원할 때 쓴다.

### 7.2 2단계: 공간 분산 할당 (같은 카테고리가 몰리지 않게)

목표: 할당량 `Q_c`를 지키면서 같은 카테고리 박스끼리 서로 멀리 떨어지게 한다.

**거리 정의**

```
d(i,j) = sqrt( dx² + dy² + (VerticalDistanceScale · dz)² )      // 다른 층은 더 멀게
         (+ SameRoomPenalty: 같은 ARoom 안이면 거리를 줄여서 '가깝다'고 본다, 선택)
```

**에너지 (작을수록 잘 퍼진 배치)**

```
E = Σ_{i<j, cat(i)==cat(j)} exp( -d(i,j)² / (2 σ_c²) )
```

가우시안 반발 에너지다. 가까운 같은 카테고리 쌍만 크게 벌점을 받고, σ보다 훨씬 먼 쌍은 사실상 무시된다. 카테고리별 σ를 다르게 줄 수 있다 (희귀 카테고리는 더 넓게).

**절차**

1. **초기 배치 (그리디)**: 자유 박스를 Rng로 섞은 순서로 방문한다. 각 박스에서 남은 할당량이 있는 카테고리 c마다 `ΔE_c`(이 박스를 c로 두면 늘어나는 에너지)를 계산한다. `ΔE_c - α·(남은 Q_c / 남은 박스 수)`가 가장 작은 c를 고른다. 동률이면 Rng로 정한다. 할당량을 정확히 소진하는 정렬된 배치가 만들어진다.
2. **스왑 개선 (Hill-climbing, 선택적으로 약한 Simulated Annealing)**: `N × SwapIterationsPerPoint`회 반복한다. 카테고리가 다른 자유 박스 두 개 (a, b)를 Rng로 고르고, 서로 바꿨을 때 `ΔE < 0`이면 교환한다. 스왑은 할당량을 바꾸지 않으므로 1단계의 비율이 그대로 유지된다.
3. 고정 박스는 에너지 계산에는 포함하지만 스왑 대상에서는 제외한다.

**비용**: N×N 거리 행렬을 미리 계산한다 (N=300이면 9만 float, 약 360KB). 스왑 한 번의 ΔE는 O(N)이다. N=300, 30회/점이면 9,000 × 300 ≈ 2.7M 연산으로, 레벨 시작 시 1회 실행하면 수 ms 수준이다. 박스가 아주 많다면(수천 개) 균일 그리드 버킷으로 3σ 밖의 쌍을 생략한다.

**대안과 선택 이유**

| 방식 | 장점 | 단점 |
| --- | --- | --- |
| 박스별 독립 랜덤 | 구현이 가장 쉽다 | 비율과 분산을 모두 보장하지 못한다 |
| 공간 해시 + "주변 N m 안에 같은 카테고리 금지" | 직관적이다 | 박스가 촘촘하면 해가 없을 수 있다. 할당량과 충돌한다 |
| **할당량 + 반발 에너지 스왑 (채택)** | 비율을 정확히 지키고 분산도 부드럽게 최적화한다. 항상 해가 있다 | 구현량이 중간 정도다 |

### 7.3 3단계: 카테고리 내 아이템 선택 (희귀도)

박스별로 다음을 실행한다.

1. 후보 = 카테고리 c의 아이템 중 `IsChildOf(Box.CategoryClass)` (박스가 세부 클래스를 지정한 경우 추가로 필터링)
2. `MaxPerMap`에 도달한 아이템은 제외
3. 가중치 룰렛: `Rng.FRandRange(0, ΣW)`로 하나를 선택
4. (선택) "근처 동일 아이템 억제": 이미 선택된 동일 아이템이 σ/2 안에 있으면 가중치에 0.3을 곱한다. 같은 카테고리 안에서도 같은 총이 붙어 나오는 것을 줄인다.
5. 수량: `Quantity` 범위가 있으면 `Rng.RandRange(Min, Max)`

후보가 없으면(지정 클래스에 해당하는 아이템이 Pool에 없음) 경고를 남기고 박스를 `bResolved = true`, 빈 상태로 둔다. 로드할 때마다 같은 경고가 반복되지 않게 하기 위해서다.

### 7.4 난수

- 시드: `Config.FixedSeed != 0 ? FixedSeed : FMath::Rand()` (새 게임마다 다르다). 시드는 로그로 출력해 버그를 재현할 수 있게 한다.
- 모든 무작위 선택은 하나의 `FRandomStream`만 사용한다. 따라서 같은 시드, 같은 박스 집합, 같은 Config이면 결과가 같다.
- 박스 처리 순서가 결과에 영향을 주므로, 계획 전에 박스를 `InstanceID` 기준으로 정렬해 결정성을 확보한다 (`TActorIterator`나 BeginPlay 순서에 의존하지 않는다).
- 이미 생성된 결과는 픽업 자체가 저장되므로, 세이브에 시드를 저장할 필요는 없다.

---

## 8. ObjectPoolSubsystem 연동

```cpp
void UItemSpawnSubsystem::Execute(const FItemSpawnPlan& Plan)
{
    UObjectPoolSubsystem* Pool = GetWorld()->GetSubsystem<UObjectPoolSubsystem>();

    // (선택) 픽업 클래스별 필요 개수를 미리 확보. 한 번에 SpawnActor가 몰리는 것을 정리한다.
    for (const auto& [PickupClass, Count] : Plan.PickupCounts)
        Pool->EnsurePoolCapacity(PickupClass, Count);

    for (const FItemSpawnAssignment& A : Plan.Assignments)
    {
        const AItem* ItemCDO = A.ItemClass->GetDefaultObject<AItem>();
        TSubclassOf<AItemPickUp> PickupClass = ItemCDO->GetItemPickUpClass();
        const FTransform T = A.Point->GetSpawnTransform();

        AItemPickUp* Pickup = Pool->SpawnFromPool<AItemPickUp>(PickupClass, T.GetLocation(), T.Rotator(), false);
        if (!IsValid(Pickup)) { /* 경고, 박스는 미해결로 남김 → 다음 로드 때 재시도 */ continue; }

        if (A.Quantity > 0) Pickup->ApplySpawnQuantity(A.Quantity);  // ItemNum / NumAmmo (SaveGame 필드)
        A.Point->MarkResolved(A.ItemClass);
    }
}
```

포인트:

- **아이템(AItem) 액터는 만들지 않는다.** 픽업만 생성하고, 습득할 때 기존 `AItemPickUp::SpawnItem()`이 풀에서 아이템을 만든다. 맵에 놓여 있는 동안 비용은 픽업 하나다.
- 픽업 BP의 `ItemClass`가 이미 아이템을 가리키므로(1:1), `DroppedItemState`는 사용하지 않는다. 플레이어가 버린 아이템 경로와 섞이지 않는다.
- `SpawnFromPool(..., false)`는 Available 픽업을 재사용할 수 있다. 재사용된 픽업은 `OnDeactivateToPool`에서 이미 기본값으로 리셋되어 있다.
  - 새로 생성된 픽업에는 `bRuntimeSpawned = true`가 설정되어 `RuntimeSpawnedWorldActorData`로 저장된다.
  - 재사용된 픽업이 레벨 배치 픽업(과거에 습득된 것)이면 `WorldActorData` 경로로 Transform과 상태가 저장된다. `AItemPickUp::ShouldSaveTransform() == true`이므로 두 경우 모두 올바르게 복원된다.
- `ItemPickUpClass`가 비어 있는 아이템 BP는 생성할 수 없다. Config 검증(4.4)에서 미리 걸러낸다. Weapon과 Throwable은 습득 시 `ItemPickUpClass`를 픽업에서 역으로 채우는 코드가 있으므로, CDO에 값이 비어 있을 수 있다. **랜덤 생성 대상 BP는 반드시 CDO에 `ItemPickUpClass`를 지정해야 한다.**
- (선택) 박스가 수백 개라면 프레임당 `SpawnBudgetPerFrame`개씩 나눠 생성할 수 있다 (`SphericalScanScheduler`와 같은 분산 방식). 이때 생성이 끝나기 전에 저장하면, 미해결 박스는 다음 로드 때 생성되므로 일관성은 유지된다.

---

## 9. SaveSystem 연동 요약

| 저장 대상 | 저장 경로 | 추가 코드 |
| --- | --- | --- |
| 랜덤 생성된 픽업 (위치, 활성 여부, 수량) | 기존 `RuntimeSpawnedWorldActorData` (또는 재사용 시 `WorldActorData`) | 없음 |
| 박스의 생성 완료 여부 `bResolved`, `ResolvedItemClass`, `bResolvedAsGuaranteed` | 기존 `WorldActorData` (배치 액터 + InstanceID) | 없음 (`AItemSpawnPoint`가 ISaveableActorInterface 구현) |
| 시드, 카테고리 통계, 필수 아이템의 랜덤 개수 | 저장하지 않는다 (결과가 저장되므로 불필요. 필수 개수는 해결된 박스 수로 다시 센다) | — |
| 습득된 픽업 | 기존과 동일 (비활성 상태로 저장 → `OnAfterLoad`에서 풀 반환) | 없음 |

- `SaveGameSubsystem.cpp`는 수정하지 않는다. 바뀌는 지점은 `ADefaultGameMode::TryApplyLoadedGame`에 한 줄을 추가하는 것뿐이다.
- `CurrentSaveVersion`(현재 5)을 6으로 올릴 필요는 없다. 구 세이브에는 박스 데이터가 없으므로 `bResolved = false`로 남고, 로드 직후 생성된다. 다만 "이 세이브가 랜덤 생성 도입 이후인지" 로그로 구분하고 싶다면 6으로 올려 두는 것도 좋다.
- 데이터 손실 방지: 박스의 `bResolved`와 픽업은 같은 저장 시점에 함께 캡처된다. 따라서 "박스는 해결됐는데 픽업이 없는" 상태는 플레이어가 습득한 경우에만 발생하며, 이는 정상이다.

---

## 10. 기존 코드에서 확인된 주의사항 / 함께 고려할 점

1. **런타임 픽업 GUID 비영속**: `ADestructibleObject::InstanceID`가 SaveGame이 아니어서, 런타임 픽업은 로드할 때마다 새 GUID를 받는다. 이 설계는 GUID 링크를 사용하지 않으므로 영향이 없다. 하지만 나중에 "박스에서 생성된 픽업을 추적해 리스폰" 같은 기능을 넣으려면, 픽업 쪽에 별도의 `UPROPERTY(SaveGame) FGuid SourceSpawnPointID`를 두는 것을 권장한다.
2. **비활성 런타임 픽업도 저장됨**: 습득되어 풀로 돌아간 런타임 픽업도 세이브에 남는다. 랜덤 생성으로 픽업 수가 늘어나면 세이브 크기도 함께 커진다. `ShouldSkipWorldItem`에 "런타임 생성 + 비활성 + DroppedItemState 없음 픽업은 저장 생략" 조건을 추가하는 것을 후속 개선으로 고려한다 (단, 레거시 링크 픽업 처리 로직과의 상호작용을 확인해야 한다).
3. **퀘스트 아이템 제외**: `ItemName_ExitDoor_KeyCard/Fuse/Chip`, `ItemName_Dummy`, `ItemName_Base`에 해당하는 BP는 `bCanRandomSpawn = false`로 설정한다.
4. **인코딩**: `Item.h`를 포함한 일부 소스는 CP949다. 희귀도 프로퍼티를 추가할 때는 인코딩을 보존하는 방식으로 편집해야 한다.
5. **픽업 위치 겹침**: 박스 Transform에 메시 피벗이 바닥 중앙이 아닌 픽업이 생성되면 바닥에 박힐 수 있다. `bSnapToGround` + 픽업 BP별 오프셋으로 대응한다.

---

## 11. 결정이 필요한 항목 (모두 제안 기본값으로 구현함)

| 항목 | 제안 기본값 | 대안 |
| --- | --- | --- |
| 비율 보장 방식 | 할당량(정확한 비율) | 박스별 독립 확률 (Config 토글로 둘 다 지원 가능) |
| 박스가 비어 있을 확률 (아무것도 안 나옴) | 없음 (항상 1개) | `Config.EmptyChance` 또는 "Empty" 카테고리 추가 |
| 이미 생성된 박스의 리스폰 | 없음 (한 번 생성하면 끝) | 체크포인트나 일정 시간 후 리스폰 |
| 로드 실패 시 | 새 게임처럼 생성 | 생성하지 않음 |
| Config 연결 위치 | `FPlayableMapInfo` + GameInstance 기본값 | WorldSettings 서브클래스 / 맵에 배치하는 Director 액터 |
| 필수 개수를 범위로 정했을 때 로드 후 미해결 박스가 생기는 경우 | 범위의 최솟값(`MinCount`)만 보장 (로드 시 새로 굴린 개수가 이전보다 클 수 있으므로) | 새 게임 때 정한 개수를 저장해 그대로 사용 |
| 필수 아이템을 놓을 박스가 부족할 때 | 가능한 만큼 배치하고 오류 로그 | 다른 카테고리로 지정된 박스까지 덮어쓰기 / 폴백 위치에 강제 생성 |
| 소모품 (Bandage, Battery, Flashlight) 카테고리 | `BaseClass = AItem` catch-all 카테고리 하나 | 클래스별 카테고리로 분리 |

---

## 12. 구현 단계 제안

1. **기반**: `EItemRarity`, `AItem` 프로퍼티와 getter, `UItemSpawnConfig` (+ 데이터 검증), `FPlayableMapInfo`와 GameInstance 필드
2. **배치/수집**: `AItemSpawnPoint` (InstanceID, SaveGame 플래그, 에디터 시각화), `UItemSpawnSubsystem` Register/Unregister
3. **알고리즘**: `FItemSpawnPlanner` (할당량 → 그리디 → 스왑 → 희귀도 선택). 월드와 무관하게 Automation Test 작성
   - 비율 테스트: N=100, r = {30, 40, 25, 5}이면 정확히 {30, 40, 25, 5}개가 나오는지
   - 분산 테스트: 격자 배치에서 같은 카테고리 최근접 거리 평균이 독립 랜덤보다 큰지
   - 희귀도 테스트: 10만 회 선택 시 빈도가 가중치 비율 ±1% 안에 드는지
   - 결정성 테스트: 같은 시드이면 같은 결과가 나오는지
   - 필수 아이템 테스트: `{KeyCard 1, Fuse 3, Pistol 2~3}`이 항상 지정 개수만큼 나오는지, 태그 조건을 지키는지, 박스가 부족하면 오류를 내고 나머지를 배치하는지, 필수 무기가 Weapon 비율에 포함되는지
4. **연동**: 풀 Spawn, `ADefaultGameMode::TryApplyLoadedGame` 호출 추가, 저장 → 로드 시나리오 검증
   - 새 게임 → 저장 → 로드: 픽업 위치와 종류가 같고 새로 생성되지 않는지
   - 일부 습득 → 저장 → 로드: 습득한 픽업이 다시 나타나지 않는지
   - 구 세이브(v5) 로드: 박스가 로드 직후 생성되는지
   - 세이브 이후 새 박스를 배치한 상태에서 로드: 새 박스만 생성되는지
   - 필수 아이템을 주운 뒤 저장 → 로드: 필수 아이템이 다시 생성되지 않는지
5. **디버그/툴**: 콘솔 변수 `ItemSpawn.Debug 1` (박스 위에 카테고리와 아이템 이름, 같은 카테고리 최근접 거리 표시), PIE 전용 `ItemSpawn.Reroll [Seed]`, 생성 결과 통계 로그 (카테고리별 개수, 희귀도별 개수, 시드)

---

## 13. 구현하면서 설계와 달라진 점

본문의 코드는 설계 당시의 예시다. 실제 동작은 소스 코드와 아래 내용을 기준으로 한다.

| 항목 | 설계 | 구현 | 이유 |
| --- | --- | --- | --- |
| 반발 커널 (7.2) | 가우시안 | 가우시안 × 역제곱 | 박스 간격이 목표 간격보다 촘촘하면 가우시안의 분산 효과가 작았다. 5m 격자 테스트에서 같은 카테고리 최근접 거리 평균이 독립 랜덤 635cm, 가우시안 698cm, 변경 후 852cm였다 |
| 풀 Spawn (8) | `bShouldCreateNewActor = false` | `true` | 기존 드롭, 로드 경로와 같다. 회수된 픽업은 내구도와 파손 상태를 초기화하지 않으므로 재사용하면 파손된 픽업이 나올 수 있다 |
| 퀘스트 아이템의 비율 (7.1) | AItem catch-all 카테고리에 포함 | 비율 계산에서 제외 | 키카드나 퓨즈가 소모품 몫을 차지하지 않게 한다 |
| 픽업 검증 (4.4) | `ItemPickUpClass`가 비었는지 확인 | 픽업의 `ItemClass`가 다시 그 아이템을 가리키는지도 확인 | 다른 아이템의 픽업이 지정된 BP가 실제로 있었다 |
