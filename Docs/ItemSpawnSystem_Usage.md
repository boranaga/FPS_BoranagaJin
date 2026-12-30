# 아이템 랜덤 생성 시스템 사용법

맵에 생성 박스를 배치하면, 새 게임을 시작할 때 시스템이 박스마다 아이템 하나를 정해 생성한다.
설계 배경과 알고리즘은 [ItemSpawnSystem_Design.md](ItemSpawnSystem_Design.md)를 참고한다.

## 1. 빠른 시작

1. 에디터의 Place Actors 패널이나 Content Browser(C++ Classes)에서 `ItemSpawnPoint`를 찾아 맵에 배치한다. 복제(Alt+드래그)해도 된다.
2. 특정 종류만 나오게 할 박스는 Details에서 `Category Class`를 지정한다. 비워 두면 모든 종류가 나올 수 있다.
3. `/Game/BORANAGA/Items/Spawn/DA_ItemSpawnConfig_Default`를 열어 비율, 후보 아이템, 필수 아이템을 조정한다.
4. 각 아이템 BP에서 `Rarity`를 정한다. **현재는 모든 아이템이 Common이므로 같은 카테고리 안의 확률이 모두 같다.**
5. PIE를 실행하고 콘솔에 `ItemSpawn.Debug 1`을 입력해 결과를 확인한다.

맵의 GameMode가 `BP_DefaultGameMode`(`ADefaultGameMode` 파생)여야 한다. 현재 등록된 LV_1, LV_Boranaga_4, TestWorld_2는 모두 해당한다.

## 2. 생성 박스 (`AItemSpawnPoint`)

| 프로퍼티 | 설명 |
| --- | --- |
| `Category Class` | None이면 Config의 비율에 따라 종류가 정해진다. 지정하면 그 클래스와 하위 클래스의 아이템만 나온다. 예: `Weapon`, `ThrowableWeapon`, `WeaponAttachmentItem`, `HeadgearItem` |
| `Spawn Point Tags` | 필수 아이템의 배치 구역을 정할 때 쓰는 태그. 예: `Area_B` |
| `Allow Guaranteed Items` | 끄면 필수 아이템이 이 박스에 배치되지 않는다 |
| `Spawn Offset` | 박스 기준 생성 위치와 회전. Scale은 무시한다 |
| `Snap To Ground` | 아래 5m 안의 바닥(WorldStatic)에 맞춰 생성한다 |

- 박스 하나에는 아이템이 하나만 생성되며, 주운 뒤에는 다시 생성되지 않는다.
- 지정 박스도 전체 비율 계산에 포함된다. 무기 지정 박스가 많으면 나머지 박스에서는 무기가 덜 나온다.
- **박스는 퍼시스턴트 레벨에 배치한다.** 게임 중 스트리밍되는 서브레벨의 박스는 생성되지 않고 경고만 남는다. World Partition 맵에서는 박스가 항상 로드되도록 설정되어 있다.

## 3. Config (`UItemSpawnConfig`)

### 3.1 카테고리 비율: `Categories`

기본값은 다음과 같다.

| BaseClass | Ratio |
| --- | --- |
| Weapon | 30 |
| ThrowableWeapon | 25 |
| WeaponAttachmentItem | 10 |
| HeadgearItem | 5 |
| Item (위에 속하지 않는 소모품 전체) | 30 |

- `Ratio`는 상대값이다. 합이 100이 아니어도 된다.
- 비율은 확률이 아니라 **개수**로 맞춘다. 박스 100개에 무기 30이면 정확히 30개가 나온다.
- 박스가 적으면 비율이 낮은 카테고리는 0개가 될 수 있다. 최소 개수가 필요하면 `Min Count`를 쓴다.
- `Max Count`는 카테고리의 최대 개수다(-1은 제한 없음).
- `Preferred Spacing`은 같은 카테고리 사이의 목표 간격(cm)이다. 0이면 `Dispersion.DefaultSpacing`(15m)을 쓴다. 목표값이므로 박스가 촘촘하면 더 가까워질 수 있다.

### 3.2 후보 아이템: `ItemPool`

여기에 있는 아이템만 일반 랜덤 생성에 나온다. 새 아이템 BP를 만들었다면 Details의 **Refresh Item Pool From Asset Registry** 버튼을 누른다. 없는 항목만 추가되고 기존 설정은 유지된다.

| 프로퍼티 | 설명 |
| --- | --- |
| `Weight Override` | 0보다 크면 이 맵에서 희귀도 대신 이 가중치를 쓴다 |
| `Quantity` | 생성 수량 범위. 무기와 투척 무기는 탄약(개수)으로, 쌓을 수 있는 아이템은 개수로 적용된다. Min이 0이면 픽업 BP의 값을 쓴다 |
| `Max Per Map` | 맵 전체의 최대 개수(필수 아이템 포함). -1은 제한 없음 |

### 3.3 필수 아이템: `GuaranteedItems`

한 게임에 반드시 나와야 하는 아이템과 개수를 정한다. 일반 랜덤보다 먼저 배치된다. 기본 Config에는 비어 있다.

| 프로퍼티 | 설명 |
| --- | --- |
| `Item Class` | 필수 아이템. `ItemPool`에 없어도 되고 `Can Random Spawn`이 꺼져 있어도 된다 |
| `Min Count` / `Max Count` | Max가 Min보다 크면 새 게임마다 범위 안에서 정한다. Max가 0이면 Min개로 고정 |
| `Required Point Tag` | 지정하면 이 태그가 있는 박스에만 배치한다 |
| `Allow Extra Random Spawns` | 끄면 필수 개수 외에 일반 랜덤으로 더 나오지 않는다 |
| `Preferred Spacing` / `Quantity` | 같은 필수 아이템 사이의 간격 / 픽업 하나의 수량 |

예: 키카드 1개를 B구역에, 퓨즈 3개를 맵 전체에 배치

| Item Class | Min Count | Required Point Tag |
| --- | --- | --- |
| `BP_KeyCardItem` | 1 | `Area_B` |
| `BP_FuseItem` | 3 | (None) |

- 필수 아이템은 `Category Class`가 비어 있거나 그 아이템을 허용하는 박스에만 들어간다.
- 놓을 박스가 부족하면 가능한 만큼만 배치하고, 로그와 화면에 오류를 표시한다.
- 난이도별로 목록을 바꾸려면 생성 전에 `ItemSpawnSubsystem`의 `Set Guaranteed Override`를 호출한다. 생성은 맵의 BeginPlay 다음 틱에 실행되므로 BeginPlay에서 호출하면 된다.

### 3.4 희귀도: `RarityWeights`

카테고리가 정해진 뒤, 그 안의 아이템을 가중치로 뽑는다. 기본값은 Common 100, Uncommon 40, Rare 15, Epic 5, Legendary 1이다.

예: 무기 후보가 Rifle(Common), ShotGun(Common), RocketLauncher(Rare)이면 각각 100/215, 100/215, 15/215의 비율로 나온다.

가까운 곳에 같은 아이템이 있으면 가중치를 낮춘다(`Dispersion.NearbyDuplicateWeightScale`, 기본 0.3). 희귀도만으로 뽑으려면 1로 바꾼다.

### 3.5 맵별 Config

1. `BP_CustomGameInstance`의 `Playable Maps` 항목에 있는 `Item Spawn Config`
2. 비어 있으면 같은 BP의 `Default Item Spawn Config` (현재 `DA_ItemSpawnConfig_Default`)

맵별로 다르게 하려면 기본 Config를 복제해 1번에 지정한다.

## 4. 아이템 BP 설정 (`Item | Spawn`)

| 프로퍼티 | 설명 |
| --- | --- |
| `Rarity` | 희귀도 |
| `Spawn Weight Override` | 0보다 크면 희귀도 대신 이 가중치를 쓴다 |
| `Can Random Spawn` | 끄면 일반 랜덤에 나오지 않는다. 필수 아이템으로는 지정할 수 있다 |
| `Item Pick Up Class` (기존) | 월드에 놓일 픽업 BP. **이 픽업의 `Item Class`가 다시 이 아이템을 가리켜야 한다** |

새 아이템을 추가하는 순서: 아이템 BP와 픽업 BP를 만들어 서로 지정 → `Rarity` 설정 → Config에서 Refresh 버튼.

## 5. 세이브와 로드

- 별도 설정은 필요 없다. 로드하면 남은 픽업이 같은 위치와 종류로 복원되고, 주운 아이템은 다시 나오지 않는다.
- 예전 세이브를 불러오거나 세이브 후 박스를 추가했다면, 아직 생성된 적이 없는 박스에만 새로 생성된다.
- 박스를 삭제하고 다시 배치하면 새 박스로 취급한다.

## 6. 확인과 디버그

| 명령 / 기능 | 내용 |
| --- | --- |
| `ItemSpawn.Debug 1` | 박스 위치에 생성된 아이템, 카테고리, 같은 카테고리까지의 최근접 거리를 표시한다. 필수 아이템에는 `[Required]`가 붙는다 |
| `ItemSpawn.Reroll [Seed]` | 이번 실행에서 생성한 픽업을 회수하고 다시 생성한다. 로드로 복원된 픽업은 유지하고, 이미 주운 아이템의 박스에는 새로 생성한다. 테스트용이며 Shipping에는 없다 |
| Config의 `Fixed Seed` | 0이 아니면 항상 같은 결과가 나온다. **배포 전에는 0으로 되돌린다** |
| Output Log의 `LogItemSpawn` | 시드, 카테고리별 개수, 희귀도별 개수 |
| Build > Map Check | 박스 ID 중복, Config 누락, 필수 아이템을 놓을 박스 부족 |
| Config 우클릭 > Asset Actions > Validate Assets | 중복 항목, 잘못된 픽업 등 설정 오류 |
| Session Frontend > Automation > `FPS.ItemSpawn` | 비율, 분산, 희귀도, 시드, 필수 아이템 테스트 |

## 7. 문제 해결

| 증상 | 확인할 것 |
| --- | --- |
| 아무것도 생성되지 않는다 | 맵의 GameMode, `Default Item Spawn Config` 지정 여부, `LogItemSpawn` 경고 |
| 특정 아이템이 나오지 않는다 | `ItemPool` 포함 여부, `Can Random Spawn`, `Item Pick Up Class`가 올바른 픽업인지 |
| 박스가 비어 있다 | `Category Class`에 맞는 후보가 `ItemPool`에 있는지, `Max Count`와 `Max Per Map`이 너무 작지 않은지 |
| 필수 아이템이 부족하다 | 태그가 있는 박스 수, `Allow Guaranteed Items`, 박스의 `Category Class` |

## 8. 현재 에셋 상태

- 랜덤 후보 14개: Bandage, Battery, Flashlight, GasMask, NightVision, WeaponLight, Suppressor, Pistol, Rifle, RocketLauncher, ShotGun, Grenade, SmokeGrenade, Flashbang
- 2026-12-30 조준경 4종 추가: RedDotSight, Scope2x(Uncommon), Scope4x(Rare), Scope8x(Epic). 현재 후보는 모두 22개다.
- `Can Random Spawn`을 끈 아이템: KeyCard, Fuse, Chip, ExitDoorBattery, Dummy, Dummy_2
- 필수 아이템의 배터리는 탈출용(`BP_ExitDoorBatteryItem`)이다. 랜덤 후보의 Battery는 손전등용이다.
- `Item Pick Up Class`를 바로잡은 아이템
  - Battery: Bandage 픽업 → Battery 픽업
  - Pistol: RocketLauncher 픽업 → Pistol 픽업
  - Grenade, SmokeGrenade, WeaponLight: 비어 있던 값을 지정
- `BP_Weapon_Flaregun`은 후보에서 제외했다. 픽업과 아이템 이름이 모두 RocketLauncher로 설정되어 있고, `BP_PickUp_Flaregun`의 `Item Class`도 RocketLauncher다. 사용하려면 이 값들을 먼저 고친다.
- `BP_HeadgearItem`은 효과가 없는 기반 아이템이라 후보에서 뺐다. Refresh 버튼을 누르면 다시 추가되므로, 계속 제외하려면 BP에서 `Can Random Spawn`을 끈다.
