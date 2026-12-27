# 손전등 시스템 (AFlashlightItem)

- 작성일: 2026-12-27 (커밋 `da95396a` 기준)
- 상태: **전원, 배터리 소모와 소진, 고장, 줌, 왼손 파지, 저장, 소진 아이콘은 구현되어 있다. 게임 안에서 배터리를 교체하는 경로는 아직 없다.**
- 확인 방법: C++ 코드를 읽고 정리했다. Blueprint는 에셋 파일에 저장된 이름만 검색했고, 에디터에서 열어 보지는 않았다. 이 문서를 쓰면서 빌드, 테스트, PIE는 실행하지 않았다.

함께 볼 문서: [Harries Technique](HarriesTechnique_Design.md), [손전등만 들었을 때의 왼손 동작](Flashlight_LeftHand.md), [인벤토리 분석](InventorySystem_Analysis.md), [적 상태머신 분석](EnemyStateMachine_Analysis.md)

## 1. 개요

손전등은 플레이어가 줍고, 퀵슬롯 4번(0부터 센 인덱스, 다섯 번째 칸)으로 꺼내 드는 아이템이다. 드는 방법은 두 가지다.

| | 주 손(오른손) | 왼손 (Harries 자세) |
|---|---|---|
| 조건 | 한손 무기를 들고 있지 않을 때 | 한손 무기를 들고 있을 때 |
| 시작 함수 | `Equip()` | `EquipOffHand()` |
| 켜는 방법 | 좌클릭 | 꺼내기가 끝나면 자동 |
| 끄는 방법 | 좌클릭, 장착 해제 | 장착 해제 (인벤토리의 "사용"으로도 켜고 끌 수 있다) |
| 줌 | 우클릭 | 없음 (우클릭은 무기가 쓴다) |
| 팔 몽타주 | 재생 | 재생하지 않음 |

### 1.1 관련 파일

경로는 `Source/FPS_BoranagaJin/Public`과 `Private` 기준이다.

| 파일 | 역할 |
|---|---|
| `Items/FlashlightItem` | 손전등 본체. 장착, 입력, 줌, 전원, 배터리, 고장 |
| `Items/BatteryItem` | 배터리 아이템 |
| `Items/InventorySystemComponent` | 손전등 키, 퀵슬롯, 왼손 파지, 소진 알림 |
| `PlayerUISubsystem` | 소진 알림을 인벤토리 위젯에 전달 |
| `UI/InventorySlotWidget` | 슬롯 아이콘 결정 |
| `Characters/Enemies/EnemyLightSourceSubsystem` | 플레이어가 켠 조명 목록 |
| `Characters/Enemies/AIControllers/EnemyBaseAIController` | 조명 감지 |
| `Data/PlayerAnimationData.h` | 손 위치와 `FHarriesSettings` |
| `Items/InventorySystemTests.cpp` | 자동 테스트 |

에셋은 `BP_FlashlightItem`, `BP_PickUp_FlashLight`, `BP_BatteryItem`, `BP_PickUp_Battery`, `DT_Item`이다.

### 1.2 구성 요소

- `ItemMesh`: 손전등 메시. 충돌이 없고, 들고 있을 때만 보인다.
- `FlashlightLight`: `ItemMesh`에 붙은 `USpotLightComponent`. 기본값은 아래와 같다.

| 항목 | 값 |
|---|---|
| Intensity | 5000 |
| Attenuation Radius | 2000 |
| Inner / Outer Cone Angle | 12° / 25° |
| Cast Shadows | 켬 |

액터는 Tick을 쓰지 않는다. 시간이 필요한 동작은 모두 타이머로 처리한다.

| 타이머 | 용도 |
|---|---|
| `SwitchingTimer` | 장착과 장착 해제 완료 |
| `BatteryDrainTimerHandle` | 배터리 소모 (반복) |
| `FlickerTimerHandle` | 고장 났을 때의 깜빡임 (매번 다시 예약) |

### 1.3 상태 변수

장착과 전원은 서로 독립적이다. 전원을 꺼도 장착은 풀리지 않는다.

| 변수 | 의미 | 저장 |
|---|---|---|
| `bIsEquipping` | 꺼내는 중 | X |
| `bIsEquipped` | 장착 완료 | X |
| `bIsOffHand` | 왼손에 들고 있음. 집어넣기가 끝날 때까지 유지 | X |
| `bIsFlashlightOn` | 전원. 깜빡임으로 빛이 잠시 꺼져도 `true`다 | X |
| `bIsZoomed` | 줌 중 | X |
| `CurrentBatteryCharge` | 배터리 잔량 | O |
| `CurrentDurability` | 내구도 | O |
| `bIsBroken` | 고장 | O |

## 2. 장착과 해제

### 2.1 손전등 키와 퀵슬롯

손전등 키(`FlashLightAction`)는 `HandleFlashLightAction()`으로 들어온다.

```text
HandleFlashLightAction()
 ├ 아이템 입력이 막혀 있으면 무시
 ├ 든 무기에 장착 조명이 있으면 그 조명을 켜고 끈다 (TryToggleMountedLight) → 끝
 └ ToggleFlashLight()
     ├ 손전등이 없으면 인벤토리에서 찾고, 그래도 없으면 끝
     ├ 왼손에 들고 있으면 집어넣는다
     ├ 한손 무기를 들고 있으면 왼손에 꺼낸다
     ├ 주 손에 들고 있으면 무기 슬롯으로 돌아간다 (무기가 없으면 그대로 든다)
     └ 그 밖에는 퀵슬롯 4번을 선택한다
```

퀵슬롯 4번을 직접 골랐을 때도 한손 무기를 들고 있으면 왼손 손전등만 켜고 끈다(`IsOffHandToggleSlot()`). 선택된 슬롯 표시는 무기에 남는다. 무기를 집어넣는 중이라면 손전등이 다음 주 손 아이템이 된다.

### 2.2 주 손 장착

1. `Equip()`이 `FlashLight` 소켓에 붙이고 `AM_Equip_Character`를 재생한다. 이때 빛은 꺼져 있다.
2. `SwitchingRate`(기본 1초) 뒤 `OnEquipEnded()`가 `bIsEquipped`를 켜고 마우스 입력을 연결한다.
3. 자동으로 켜지지 않는다. 좌클릭해야 켜진다.

### 2.3 왼손 장착

`TryEnableOffHandFlashlight()`는 한손 무기가 주 손에 있고 `Idle` 상태일 때만 성공한다. 재장전이나 무기 교체 중에는 꺼낼 수 없다.

1. 무기를 한손 파지(`OneHanded`)로 바꾸고 `EquipOffHand()`를 호출한다.
2. 처음부터 왼손(`hand_l`)에 붙는다. 크기는 `FlashlightScale`(0.6배)로 줄인다.
3. `DrawTime`(0.45초) 뒤 `OnEquipEnded()`가 전원을 켠다. 배터리가 없으면 켜지지 않는다.
4. 마우스 입력은 연결하지 않는다. 좌클릭과 우클릭은 무기의 것이다.

`GetOffHandProgress()`는 `SwitchingTimer`의 남은 시간으로 진행도(0~1)를 계산하고, 애니메이션이 이 값을 읽는다. 진행도가 0.5보다 작으면 메시를 숨긴다. 집어넣는 도중에 다시 꺼내면 그 진행도에서 이어진다.

왼손 손전등은 함께 꺼낸 한손 무기가 주 손에 있을 때만 유효하다. 조건이 깨지면 `ValidateOffHandFlashlight()`가 집어넣는다.

자세와 소켓 값은 [Harries Technique](HarriesTechnique_Design.md)에 있다.

### 2.4 해제

`Unequip()`은 두 경우를 모두 처리한다.

1. 장착 상태를 풀고 적 AI 목록에서 빼고, 입력과 줌을 해제하고, 전원을 끈다.
2. 주 손은 `SwitchingRate`, 왼손은 `StowTime`(0.35초) × 현재 진행도만큼 기다린다.
3. `OnUnequipEnded()`가 플레이어에게서 떼어 내고 인벤토리에 알린다.

장착 도중에 호출해도 같은 타이머를 덮어쓰므로 장착이 뒤늦게 완료되지 않는다. 왼손일 때 몽타주를 재생하지 않는 것은 총을 든 팔까지 내려가기 때문이다.

버리거나 풀로 돌아갈 때는 `OnDeactivateToPool()`이 타이머, 입력, 줌, 전원을 바로 정리한다.

## 3. 입력과 줌

| 입력 | 동작 | 함수 |
|---|---|---|
| 좌클릭 | 전원 켜고 끄기 | `HandleLeftMouseInput()` → `UseItem()` → `ToggleFlashlight()` |
| 우클릭 | 줌 켜고 끄기 | `HandleRightMouseInput()` → `ToggleZoom()` |

- 주 손에 장착이 끝났을 때만 연결하고, 해제할 때 끊는다.
- 인벤토리에서 "사용"을 골라도 `UseItem()`이 호출된다. 장착하지 않았으면 실패한다.
- `IsConsumable()`이 `false`라서 사용해도 수량이 줄지 않는다.
- 아이템 입력이 막히면 줌만 풀린다. 전원, 배터리 소모, 깜빡임은 그대로 이어진다.

줌은 `UPlayerCameraComponent`에 요청을 보내고, 받은 핸들로 해제한다.

| 항목 | 기본값 |
|---|---|
| `ZoomTargetFOV` | 65 |
| `ZoomBlendInSpeed` / `ZoomBlendOutSpeed` | 12 / 12 |
| `ZoomPriority` | 10 |

줌은 카메라 시야각만 바꾼다. 빛의 각도와 배터리 소모에는 영향이 없다. `RightHandSocketTransform_Zoom`은 아직 애니메이션에서 쓰지 않는다.

## 4. 전원

- `TurnOnFlashlight()`: 배터리가 없으면 `false`를 반환한다. 있으면 전원을 켜고, 적 AI 목록에 등록하고, 배터리 소모를 시작한다. 고장 상태면 깜빡임을, 아니면 조명을 켠다.
- `TurnOffFlashlight()`: 전원, 배터리 소모, 깜빡임, 조명을 모두 끈다.
- `SetLightEnabled()`: 실제 조명을 켜고 끄는 유일한 함수다. 전원이 켜져 있고 배터리가 있을 때만 켠다.

## 5. 배터리

### 5.1 데이터

| 변수 | 기본값 | 의미 |
|---|---|---|
| `MaxBatteryCharge` | 100 | 최대 충전량 |
| `CurrentBatteryCharge` | 100 | 현재 잔량 (`SaveGame`) |
| `BatteryDrainAmount` | 1 | 한 번에 줄어드는 양 |
| `BatteryDrainInterval` | 1초 | 줄어드는 간격 |

`BP_FlashlightItem`에서 이 값들을 바꾼 흔적은 없다. 그래서 완충 상태로 계속 켜 두면 **약 100초** 뒤에 소진된다.

```text
사용 시간(초) = CurrentBatteryCharge / BatteryDrainAmount × BatteryDrainInterval
```

`BatteryDrainAmount`나 `BatteryDrainInterval`이 0이면 소모 타이머를 시작하지 않으므로 배터리가 줄지 않는다.

### 5.2 조회 함수

| 함수 | 반환 |
|---|---|
| `GetCurrentBatteryCharge()` | 현재 잔량 |
| `GetMaxBatteryCharge()` | 최대 충전량 |
| `GetBatteryPercent()` | 0~1 비율 |
| `HasBatteryCharge()` | 잔량이 있는가 |
| `IsDepleted()` | 소진되었는가 (`!HasBatteryCharge()`) |

`GetBatteryPercent()`는 C++와 Blueprint 어디에서도 쓰지 않는다. **화면에 잔량을 보여 주는 UI는 없다.**

### 5.3 소모와 소진

```text
TurnOnFlashlight()
 └ StartBatteryDrain()          반복 타이머 시작
     └ DrainBattery()           BatteryDrainInterval마다 BatteryDrainAmount만큼 감소
         └ 잔량 0 → HandleBatteryDepleted()
             ├ 전원, 소모 타이머, 깜빡임, 조명을 모두 끈다
             └ NotifyDepletionChanged()   UI에 알린다
```

- 전원을 끄거나 장착을 해제하면 타이머도 멈춘다. 켜져 있을 때만 줄어든다.
- 고장으로 깜빡이는 동안에도 전원은 켜진 상태라 배터리는 계속 줄어든다. 빛이 잠시 꺼진 순간도 포함된다.
- 소진된 뒤에는 `TurnOnFlashlight()`가 실패하므로 좌클릭해도 켜지지 않는다.

### 5.4 교체

**함수만 있고, 게임 안에서 호출하는 곳은 없다.** (9장 1번)

| 함수 | 동작 |
|---|---|
| `ReplaceBattery(ABatteryItem*)` | 배터리에 충전량이 있으면 소모하고 아래 함수를 호출한다 |
| `ReplaceBatteryByCharge(float)` | 잔량을 새 값으로 바꾼다. 0 이하면 실패한다 |

- 기존 잔량에 **더하지 않고 덮어쓴다.** 최대 충전량을 넘으면 잘린다.
- 켜져 있었거나 왼손에 들고 있으면 켜진 상태가 된다. 왼손에는 켜는 입력이 따로 없기 때문이다.
- 소진되어 꺼진 주 손의 손전등은 자동으로 켜지지 않는다. 직접 좌클릭해야 한다.
- 소진 여부가 바뀌었을 때만 UI에 알린다.

### 5.5 배터리 아이템 (`ABatteryItem`)

| 항목 | 내용 |
|---|---|
| `BatteryCharge` | 제공하는 충전량. 기본 100 |
| `bWasConsumed` | 이미 썼는지 여부 |
| `bIsStackable` | `true`. 한 슬롯에 여러 개가 쌓인다 |
| `UseItem()` | **항상 `false`** |
| `UseBatteryOnFlashlight()` | `ReplaceBattery()`를 호출한다. 호출하는 곳은 없다 |
| `ConsumeBattery()` | 충전량을 반환하고 사용한 것으로 표시한다 |

## 6. 고장과 깜빡임

| 변수 | 기본값 | 의미 |
|---|---|---|
| `MaxDurability` | 100 | 최대 내구도 |
| `MinFlickerInterval` / `MaxFlickerInterval` | 0.05초 / 0.25초 | 다음 깜빡임까지의 무작위 간격 |
| `FlickerOnProbability` | 0.65 | 갱신할 때 빛이 켜질 확률 |

- `ApplyFlashlightDamage()`가 내구도를 줄이고, 0이 되면 `BreakFlashlight()`가 고장 상태로 만든다.
- 고장 난 손전등도 켤 수 있다. 켜져 있는 동안 `UpdateFlicker()`가 빛을 무작위로 켜고 끈다.
- `RepairFlashlight()`는 내구도를 최대로 되돌리고 깜빡임을 멈춘다.
- C++에서 이 함수들을 부르는 곳은 테스트뿐이다. Blueprint에서도 호출을 찾지 못했다. 그래서 현재 게임 안에서는 손전등이 고장 나지 않는다.

## 7. 인벤토리 소진 아이콘

배터리가 소진되면 인벤토리 슬롯의 아이콘이 빨간색 이미지로 바뀐다.

```text
AFlashlightItem::NotifyDepletionChanged()
 → UInventorySystemComponent::NotifyItemDepletionChanged()   아이템이 ItemInventory에 있을 때만
 → OnItemDepletionChanged (Delegate)
 → UPlayerUISubsystem::HandleItemDepletionChanged()
 → UPlayerDisplayWidget::UpdateItemInventorySlots()
 → UInventorySlotWidget::ResolveItemIcon()                   IsDepleted()이면 DepletedItemImage
```

- 소진 여부가 **바뀔 때만** 알린다. 잔량이 줄 때마다 알리지 않는다.
- 이미지는 `DT_Item`의 FlashLight 행 `DepletedItemImage`에 있는 `DepletedFlashLightIMG`다. 원래 이미지를 빨갛게 칠한 별도 텍스처다.
- `BP_FlashlightItem`에는 `ItemDataTable`이 없다. 그래서 슬롯 위젯이 직접 `DT_Item`에서 이미지를 찾는다.
- 방독면(`AGasMaskItem`)도 `IsDepleted()`를 쓰지만, 알림은 전용 Delegate인 `OnHeadgearSlotChanged`로 보낸다.
- 배터리를 교체할 수 없으므로, 한번 빨간색이 되면 계속 유지된다.

## 8. 저장과 적 AI

### 8.1 저장

`SaveGame`이 붙은 `CurrentBatteryCharge`, `CurrentDurability`, `bIsBroken`이 저장된다. 로드하면 `OnItemStateRestored()`가 값을 0과 최대치 사이로 보정하고 전원을 끈다. **전원 상태는 저장하지 않으므로 항상 꺼진 상태로 시작한다.**

### 8.2 적 AI의 조명 감지

손전등은 자신의 `USpotLightComponent`를 `UEnemyLightSourceSubsystem`에 등록한다. 적은 이 목록만 확인하고, 월드의 다른 조명은 보지 않는다.

- 등록: `InitItem()`, 장착 완료, 전원 켜기
- 해제: `Unequip()`, `OnDeactivateToPool()`, `EndPlay()`

목록에 있어도 다음 조건을 모두 만족해야 감지 대상이 된다.

1. 장착되어 있다 (`IsEquipped()`)
2. 전원이 켜져 있다 (`IsFlashlightOn()`)
3. 배터리가 있다 (`HasBatteryCharge()`)
4. 조명이 실제로 보인다. 깜빡임으로 꺼진 순간은 제외된다

적(`AEnemyBaseAIController`)은 두 가지 방법으로 빛을 알아챈다.

| 방법 | 조건 | 추정 위치 |
|---|---|---|
| 광원을 직접 봄 | 빛이 적을 비추고, 거리가 2400 이내이고, 가리는 것이 없다 | 광원 근처 |
| 비춰진 표면을 봄 | 빛이 닿은 면이 적의 2400 이내에 보인다 | 빛이 닿은 면 앞쪽 |

- 확인 간격은 0.3초이고, 추정 위치에는 반경 130의 오차가 있다. 거리 단위는 cm다.
- 두 번째 방법은 플레이어의 실제 위치를 쓰지 않는다. 비춰진 면에서 260 떨어진 지점을 조사한다.
- 광원에서 표면, 표면에서 눈까지의 가스가 짙으면 표면의 빛은 보이지 않는다.
- 이미 플레이어를 보고 있거나 방어 상태인 적은 빛을 확인하지 않는다.

위 숫자는 C++ 기본값이다. 적 Blueprint에서 바꿨는지는 확인하지 않았다.

## 9. 확인된 문제점

1. **배터리를 쓸 수 없다.** `ABatteryItem::UseItem()`이 항상 `false`를 반환하고, 교체 함수를 부르는 곳은 테스트뿐이다. [인벤토리 분석](InventorySystem_Analysis.md)의 C-4이며 보류된 항목이다.
2. **그대로 연결하면 묶음이 통째로 소모된다.** 배터리는 여러 개가 액터 하나로 쌓이는데 `bWasConsumed`가 그 액터에 있다. 하나만 써도 나머지까지 방전된 것으로 처리된다.
3. **짧게 껐다 켜면 배터리가 줄지 않는다.** 전원을 끌 때 소모 타이머가 초기화된다. 1초(`BatteryDrainInterval`) 미만으로 켠 시간은 계산되지 않는다.
4. **BP에서 최대치만 올리면 완충으로 시작하지 않는다.** 현재 잔량은 C++ 생성자에서 100으로 정해진다. 예를 들어 최대치를 200으로 바꾸면 절반만 찬 상태로 시작한다.

### 수정 방향

1번과 2번은 함께 처리하는 것을 추천한다.

| 문제 | 방향 |
|---|---|
| 1, 2 | 인벤토리가 보유한 손전등을 찾아 `ReplaceBatteryByCharge()`를 호출하고, 성공하면 배터리 수량을 하나만 줄인다. `bWasConsumed`는 제거한다 |
| 3 | 끌 때 지난 시간을 기억했다가 다음에 켤 때 이어서 계산한다 |
| 4 | 새로 만든 손전등은 `BeginPlay()`에서 현재 잔량을 최대치로 맞춘다. 저장된 값을 덮어쓰지 않도록 복원 순서를 확인해야 한다 |

## 10. 테스트

`Items/InventorySystemTests.cpp`에 있다.

| 테스트 | 확인하는 것 |
|---|---|
| `FPS.Inventory.FlashlightUseKeepsItem` | 인벤토리에서 사용하면 켜지고, 아이템은 남는다 |
| `FPS.Inventory.FlashlightStateSurvivesSave` | 배터리 잔량과 고장 상태가 저장되고 복원된다 |
| `FPS.Inventory.FlashlightDepletionUpdatesIcon` | 소진과 교체 때 한 번씩 알리고, 아이콘이 바뀌었다가 돌아온다 |
| `FPS.Inventory.OffHandFlashlight` | 왼손 장착 취소, 휠 전환, 장착 도중 버리기 |
| `FPS.Inventory.OffHandFlashlightKeepsWeapon` | 왼손에 들어도 무기, 입력, 팔 위치가 유지되고 자동으로 켜진다 |

테스트로 확인하지 않는 것은 다음과 같다.

- `UPlayerUISubsystem`이 알림을 받아 실제 인벤토리 화면을 갱신하는 구간
- 줌과 깜빡임의 모습
- PIE에서 본 소진 아이콘
