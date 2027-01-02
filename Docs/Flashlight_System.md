# 손전등 시스템 (AFlashlightItem)

- 작성일: 2026-12-27 / 갱신: 2026-12-27 (줌 삭제, 배터리 부족 상태, 배터리 교체 버튼, 문제점 수정, 탈출용 배터리 분리)
- 상태: **전원, 배터리 소모와 부족과 소진, 배터리 교체, 고장, 왼손 파지, 저장, 상태별 아이콘까지 구현되어 있다. PIE 확인이 남았다.**
- 확인 방법: C++ 코드를 읽고 정리했다. 빌드하고 자동 테스트를 실행했으며, 배터리 교체 버튼은 `WBP_ItemTool`을 이미지로 그려 확인했다. Blueprint는 에셋 파일에 저장된 이름만 검색했다. PIE로 플레이해 보지는 않았다.

함께 볼 문서: [Harries Technique](HarriesTechnique_Design.md), [손전등만 들었을 때의 왼손 동작](Flashlight_LeftHand.md), [인벤토리 분석](InventorySystem_Analysis.md), [적 상태머신 분석](EnemyStateMachine_Analysis.md)

## 1. 개요

손전등은 플레이어가 줍고, 퀵슬롯 4번(0부터 센 인덱스, 다섯 번째 칸)으로 꺼내 드는 아이템이다. 드는 방법은 두 가지다.

| | 주 손(오른손) | 왼손 (Harries 자세) |
|---|---|---|
| 조건 | 한손 무기를 들고 있지 않을 때 | 한손 무기를 들고 있을 때 |
| 시작 함수 | `Equip()` | `EquipOffHand()` |
| 켜는 방법 | 좌클릭 | 꺼내기가 끝나면 자동 |
| 끄는 방법 | 좌클릭, 장착 해제 | 장착 해제 (인벤토리의 "사용"으로도 켜고 끌 수 있다) |
| 우클릭 | 동작 없음 | 무기가 쓴다 |
| 팔 몽타주 | 재생 | 재생하지 않음 |

### 1.1 관련 파일

경로는 `Source/FPS_BoranagaJin/Public`과 `Private` 기준이다.

| 파일 | 역할 |
|---|---|
| `Items/FlashlightItem` | 손전등 본체. 장착, 입력, 전원, 배터리, 고장 |
| `Items/BatteryItem` | 배터리 아이템 |
| `Items/InventorySystemComponent` | 손전등 키, 퀵슬롯, 왼손 파지, 배터리 상태 알림, 배터리 교체 |
| `PlayerUISubsystem` | 배터리 상태 알림을 인벤토리 위젯에, 교체 요청을 플레이어에게 전달 |
| `UI/InventorySlotWidget` | 슬롯 아이콘 결정, 교체 버튼을 보일지 결정 |
| `UI/ItemToolWidget` | 슬롯에 마우스를 올리면 나오는 메뉴. 교체 버튼 |
| `Data/ItemData.h` | `DT_Item` 행 구조. 상태별 아이콘 |
| `Characters/Enemies/EnemyLightSourceSubsystem` | 플레이어가 켠 조명 목록 |
| `Characters/Enemies/AIControllers/EnemyBaseAIController` | 조명 감지 |
| `Data/PlayerAnimationData.h` | 손 위치와 `FHarriesSettings` |
| `Items/InventorySystemTests.cpp` | 자동 테스트 |

에셋은 `BP_FlashlightItem`, `BP_PickUp_FlashLight`, `BP_BatteryItem`, `BP_PickUp_Battery`, `M_FlashlightBattery`, `DT_Item`, `WBP_ItemTool`이다. 탈출용 배터리의 에셋은 5.7절에 있다.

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
| `LowBatteryFlickerTimerHandle` | 배터리가 부족할 때의 깜빡임 (매번 다시 예약) |

### 1.3 상태 변수

장착과 전원은 서로 독립적이다. 전원을 꺼도 장착은 풀리지 않는다.

| 변수 | 의미 | 저장 |
|---|---|---|
| `bIsEquipping` | 꺼내는 중 | X |
| `bIsEquipped` | 장착 완료 | X |
| `bIsOffHand` | 왼손에 들고 있음. 집어넣기가 끝날 때까지 유지 | X |
| `bIsFlashlightOn` | 전원. 깜빡임으로 빛이 잠시 꺼져도 `true`다 | X |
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

1. 장착 상태를 풀고 적 AI 목록에서 빼고, 입력을 해제하고, 전원을 끈다.
2. 주 손은 `SwitchingRate`, 왼손은 `StowTime`(0.35초) × 현재 진행도만큼 기다린다.
3. `OnUnequipEnded()`가 플레이어에게서 떼어 내고 인벤토리에 알린다.

장착 도중에 호출해도 같은 타이머를 덮어쓰므로 장착이 뒤늦게 완료되지 않는다. 왼손일 때 몽타주를 재생하지 않는 것은 총을 든 팔까지 내려가기 때문이다.

버리거나 풀로 돌아갈 때는 `OnDeactivateToPool()`이 타이머, 입력, 전원을 바로 정리한다.

## 3. 입력

| 입력 | 동작 | 함수 |
|---|---|---|
| 좌클릭 | 전원 켜고 끄기 | `HandleLeftMouseInput()` → `UseItem()` → `ToggleFlashlight()` |

- 주 손에 장착이 끝났을 때만 연결하고, 해제할 때 끊는다.
- 인벤토리에서 "사용"을 골라도 `UseItem()`이 호출된다. 장착하지 않았으면 실패한다.
- `IsConsumable()`이 `false`라서 사용해도 수량이 줄지 않는다.
- 아이템 입력이 막혀도 전원, 배터리 소모, 깜빡임은 그대로 이어진다.

우클릭 줌은 삭제했다. 줌 설정, `RightMouseAction`, 쓰지 않던 `RightHandSocketTransform_Zoom`도 함께 없앴다. 무기의 조준(ADS)은 별도 코드이므로 그대로다.

## 4. 전원

- `TurnOnFlashlight()`: 배터리가 없으면 `false`를 반환한다. 있으면 전원을 켜고, 적 AI 목록에 등록하고, 배터리 소모를 시작한다. 고장 상태면 깜빡임을, 아니면 조명을 켠다.
- `TurnOffFlashlight()`: 전원, 배터리 소모, 깜빡임, 조명을 모두 끈다.
- `SetLightEnabled()`: 실제 조명을 켜고 끄는 유일한 함수다. 전원이 켜져 있고 배터리가 있을 때만 켠다.

## 5. 배터리

### 5.1 데이터

| 변수 | 기본값 | 의미 |
|---|---|---|
| `MaxBatteryCharge` | C++ 100, `BP_FlashlightItem` 200 | 최대 충전량 |
| `CurrentBatteryCharge` | 가득 참 | 현재 잔량 (`SaveGame`) |
| `BatteryDrainAmount` | 1 | 한 번에 줄어드는 양 |
| `BatteryDrainInterval` | 1초 | 줄어드는 간격 |
| `LowBatteryPercent` | 0.2 | 이 비율 이하이면 배터리 부족 |

새로 만든 손전등은 `PostInitializeComponents()`에서 `CurrentBatteryCharge`를 `MaxBatteryCharge`로 맞춘다. Blueprint에서 최대치를 바꿔도 완충으로 시작한다. 내구도도 같다. 저장된 값은 그 뒤에 복원되므로 덮어쓰지 않는다. `BeginPlay()`는 복원보다 늦게 불릴 수 있어서 쓰지 않았다.

`BP_FlashlightItem`은 최대 충전량만 200으로 바꿨다. 그래서 완충 상태로 계속 켜 두면 **약 200초** 뒤에 소진된다. 배터리 하나는 100을 채우므로 교체하면 절반(100초)이 된다.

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
| `GetBatteryState()` | `Normal`, `Low`, `Depleted` 중 하나 |
| `IsRunningLow()` | `Low`인가. 소진된 상태는 포함하지 않는다 |
| `NeedsBatteryReplacement()` | `Low` 또는 `Depleted`인가 |
| `HasSpareBattery()` | 인벤토리에 쓸 수 있는 배터리가 있는가 |

**잔량을 숫자나 막대로 보여 주는 UI는 없다.** 슬롯 아이콘의 색(7장)과 깜빡임(5.4절)으로만 알 수 있다.

### 5.3 소모와 소진

```text
TurnOnFlashlight()
 └ StartBatteryDrain()          반복 타이머 시작
     └ DrainBattery()           BatteryDrainInterval마다 BatteryDrainAmount만큼 감소
         ├ Low가 되면 → 배터리 부족 깜빡임을 시작하고 UI에 알린다
         └ 잔량 0 → HandleBatteryDepleted()
             ├ 전원, 소모 타이머, 깜빡임, 조명을 모두 끈다
             └ NotifyBatteryStateChanged()   UI에 알린다
```

- 전원을 끄거나 장착을 해제하면 타이머도 멈춘다. 켜져 있을 때만 줄어든다.
- 끌 때 다음 감소까지 남은 시간을 `BatteryDrainTimeLeft`에 기억하고, 다시 켜면 이어서 계산한다. 짧게 껐다 켜기를 반복해도 켜져 있던 시간만큼 줄어든다.
- 고장으로 깜빡이는 동안에도 전원은 켜진 상태라 배터리는 계속 줄어든다. 빛이 잠시 꺼진 순간도 포함된다.
- 소진된 뒤에는 `TurnOnFlashlight()`가 실패하므로 좌클릭해도 켜지지 않는다.

### 5.4 배터리 부족 깜빡임

잔량이 `LowBatteryPercent`(20%) 이하이고 켜져 있으면, 고장 나지 않아도 가끔 짧게 깜빡인다.

```text
4~8초 동안 정상으로 켜짐 → 2~4번 빠르게 꺼졌다 켜짐 → 다시 4~8초 동안 정상 → ...
```

| 변수 | 기본값 | 의미 |
|---|---|---|
| `MinLowBatteryFlickerPause` / `MaxLowBatteryFlickerPause` | 4초 / 8초 | 깜빡임 사이에 정상으로 켜져 있는 시간 |
| `MinLowBatteryBlinks` / `MaxLowBatteryBlinks` | 2 / 4 | 한 번 깜빡일 때 꺼지는 횟수 |
| `MinLowBatteryBlinkTime` / `MaxLowBatteryBlinkTime` | 0.04초 / 0.14초 | 꺼짐과 켜짐 하나의 길이 |

- 기본 소모 속도에서는 부족 상태가 약 40초 이어지므로 소진될 때까지 5~9번쯤 깜빡인다. `BatteryDrainInterval`을 늘려 사용 시간을 늘리면 깜빡임 간격도 함께 늘리는 것이 좋다.
- 항상 켜진 상태로 끝난다. 깜빡이는 도중에 배터리를 교체해도 바로 켜진 상태로 돌아온다.
- 고장 난 손전등은 6장의 깜빡임만 쓴다.
- 꺼진 순간에는 적 AI도 빛을 보지 못한다.

### 5.5 배터리 교체

배터리가 부족하거나 소진되면, 인벤토리에서 손전등에 마우스를 올렸을 때 나오는 메뉴(`UItemToolWidget`)에 **Swap Battery** 버튼이 표시된다. 누르면 인벤토리의 배터리 하나를 소모해 교체한다.

| 상태 | 버튼 |
|---|---|
| `Normal` | 보이지 않음 |
| `Low`, `Depleted`이고 배터리가 있음 | 표시 |
| `Low`, `Depleted`이고 배터리가 없음 | 흐리게 표시되고 누를 수 없음 |

```text
Swap Battery 클릭
 → UItemToolWidget::OnReplaceBatteryRequested
 → UInventorySlotWidget → UInventoryUIWidget::RequestReplaceBattery()
 → UPlayerUISubsystem::RequestReplaceBattery()
 → ACharacterPlayer::OnInventoryBatteryReplaceRequestedDelegate
 → UInventorySystemComponent::ReplaceFlashlightBattery()
     ├ 배터리를 쓰는 아이템이 아니거나 아직 충분하면 실패 (배터리를 쓰지 않는다)
     ├ 배터리 수량을 하나 줄인다
     ├ AItem::ReplaceBatteryByCharge() (손전등, 야간 투시경, 무기 라이트가 재정의. 무기는 붙어 있는 라이트로 넘긴다)
     └ 인벤토리 UI 갱신
```

- 같은 버튼과 배터리를 [야간 투시경](NightVision_Design.md)도 쓴다. 투시경은 가방과 헤드기어 슬롯에서 모두 교체할 수 있다.
- [무기 라이트](WeaponAttachment_System.md)(5.7절)도 같은 배터리를 쓴다. 가방에서, 또는 무기에 붙인 채로 교체할 수 있다.
- 메뉴가 열려 있는 동안 배터리가 부족해지면 버튼이 바로 나타난다.
- `ReplaceBatteryByCharge()`는 기존 잔량에 **더하지 않고 덮어쓴다.** 최대 충전량을 넘으면 잘리고, 0 이하면 실패한다.
- 켜져 있었거나 왼손에 들고 있으면 켜진 상태가 된다. 왼손에는 켜는 입력이 따로 없기 때문이다.
- 소진되어 꺼진 주 손의 손전등은 자동으로 켜지지 않는다. 직접 좌클릭해야 한다.
- 버튼은 `WBP_ItemTool`에 없으면 코드가 `ItemAction_Use` 바로 아래에 같은 모양으로 만든다. 위치나 모양을 바꾸려면 `WBP_ItemTool`에 `ItemAction_ReplaceBattery`라는 이름으로 `WBP_ItemAction`을 추가하면 된다. 문구는 코드에서 정한다.

### 5.6 배터리 아이템 (`ABatteryItem`)

| 항목 | 내용 |
|---|---|
| `BatteryCharge` | 제공하는 충전량. 기본 100 |
| `bIsStackable` | `true`. 한 슬롯에 여러 개가 쌓인다 |
| `HasCharge()` | 충전량이 0보다 큰가 |
| `UseItem()` | 항상 `false`. 배터리는 쓰는 아이템 쪽의 교체 버튼으로만 쓴다 |

묶음 전체를 사용한 것으로 만들던 `bWasConsumed`와 이를 쓰던 `ConsumeBattery()`, `UseBatteryOnFlashlight()`, `AFlashlightItem::ReplaceBattery()`는 삭제했다. 사용 여부는 수량으로만 관리한다.

### 5.7 탈출용 배터리와의 구분

탈출구(`AExitDoor`)가 요구하는 배터리는 손전등 배터리와 **다른 아이템**이다. 서로 쌓이지 않고, 서로 대신 쓸 수도 없다.

| | 손전등 배터리 | 탈출용 배터리 |
|---|---|---|
| ItemID | `Battery` | `ExitDoor_Battery` |
| `EItemName` | `ItemName_Battery` | `ItemName_ExitDoor_Battery` |
| 아이템 | `BP_BatteryItem` (`ABatteryItem`) | `BP_ExitDoorBatteryItem` (`AItem`) |
| 픽업 | `BP_PickUp_Battery` | `BP_PickUp_ExitDoorBattery` |
| 모양과 아이콘 | 주황색 건전지 (`Battery_Low`, `IMG_Battery`) | 초록색 18650 배터리 (`Battery_18650_LOD0`, `UI/Battery`) |
| 쓰는 곳 | Swap Battery 버튼 | 탈출구 1, 2, 4 |
| 아이템 랜덤 생성 | 랜덤 후보 | 필수 아이템으로 1개 이상 |

- 손전등은 `ABatteryItem`만 배터리로 인정한다. 탈출용 배터리는 `AItem`이므로 교체 버튼이 소모하지 않는다.
- 전에는 두 용도가 `Battery` 하나를 함께 썼고, 픽업은 초록색인데 아이콘은 주황색이었다. 픽업의 모양을 아이콘에 맞추면서 `M_FlashlightBattery` 재질을 새로 만들었다.
- 필수 아이템 목록(`DA_ItemSpawnConfig_Default`)의 배터리는 탈출용으로 바꿨다. 그래서 손전등 배터리는 더 이상 반드시 나오지는 않는다. 보장하려면 `Guaranteed Items`에 `BP_BatteryItem`을 추가한다.
- 탈출구 옆이나 임무 위치에 놓인 배터리를 탈출용으로 교체한 맵: `LV_1`, `LV_Boranaga_4`, `LV_Boranaga_5`, `LV_Boranaga_5_3Deck`, `LV_Boranaga_MultiLayer`, `_V2`, `_V3`
- `Jin/TestWorld_2`와 `Jin/TestWorld_2_v3`는 바꾸지 않았다. 이 맵의 탈출구를 열려면 `BP_PickUp_Battery`를 `BP_PickUp_ExitDoorBattery`로 바꿔야 한다.
- 분리하기 전에 저장한 게임에는 예전 요구 아이템이 남아 있을 수 있으므로 새 게임으로 확인한다.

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

## 7. 인벤토리 아이콘 색

| 배터리 상태 | 아이콘 | `DT_Item`의 FlashLight 행 |
|---|---|---|
| `Normal` | 원래 색 | `ItemImage` (`IMG_FlashLight`) |
| `Low` | **주황색** | `LowItemImage` (`LowFlashLightIMG`) |
| `Depleted` | 빨간색 | `DepletedItemImage` (`DepletedFlashLightIMG`) |

```text
AFlashlightItem::NotifyBatteryStateChanged()
 → UInventorySystemComponent::NotifyItemDepletionChanged()   아이템이 ItemInventory에 있을 때만
 → OnItemDepletionChanged (Delegate)
 → UPlayerUISubsystem::HandleItemDepletionChanged()
 → UPlayerDisplayWidget::UpdateItemInventorySlots()
 → UInventorySlotWidget::ResolveItemIcon()                   IsDepleted(), IsRunningLow()로 이미지 선택
```

- 배터리 상태가 **바뀔 때만** 알린다. 잔량이 줄 때마다 알리지 않는다.
- 아이콘 이미지가 슬롯을 채우므로, 원래 이미지에 색을 입힌 별도 텍스처를 쓴다.
- `LowItemImage`는 `FItemData`에 새로 추가한 항목이다. 비어 있으면 원래 이미지를 쓴다. 다른 아이템도 `IsRunningLow()`를 구현하면 쓸 수 있다.
- `BP_FlashlightItem`에는 `ItemDataTable`이 없다. 그래서 슬롯 위젯이 직접 `DT_Item`에서 이미지를 찾는다.
- 방독면(`AGasMaskItem`)도 `IsDepleted()`를 쓰지만, 알림은 전용 Delegate인 `OnHeadgearSlotChanged`로 보낸다.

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

## 9. 해결한 문제점

| | 문제 | 해결 |
|---|---|---|
| 1 | 배터리를 쓸 수 없었다. `ABatteryItem::UseItem()`이 항상 실패하고 교체 함수를 부르는 곳이 없었다 ([인벤토리 분석](InventorySystem_Analysis.md)의 C-4) | 인벤토리 메뉴의 Swap Battery 버튼 (5.5절) |
| 2 | 그대로 연결하면 배터리 묶음이 통째로 소모되었다. `bWasConsumed`가 묶음 전체를 나타내는 액터에 있었다 | `bWasConsumed`를 없애고 수량을 하나만 줄인다 (5.6절) |
| 3 | 1초 미만으로 짧게 껐다 켜면 배터리가 줄지 않았다 | 남은 시간을 기억해 이어서 계산한다 (5.3절) |
| 4 | BP에서 최대치만 올리면 완충으로 시작하지 않았다 | 생성할 때 최대치로 맞춘다 (5.1절) |
| 5 | 탈출구와 손전등이 같은 배터리를 써서, 손전등에 모두 쓰면 탈출할 수 없었다 | 탈출용 배터리를 별도 아이템으로 나눴다 (5.7절) |

남은 점은 다음과 같다.

- 손전등을 고장 내는 코드가 게임 안에 없다 (6장).
- `Jin` 폴더의 테스트 맵 두 개에는 탈출용 배터리가 아직 없다 (5.7절).

## 10. 테스트

`Items/InventorySystemTests.cpp`에 있다.

| 테스트 | 확인하는 것 |
|---|---|
| `FPS.Inventory.FlashlightUseKeepsItem` | 인벤토리에서 사용하면 켜지고, 아이템은 남는다 |
| `FPS.Inventory.FlashlightStateSurvivesSave` | 배터리 잔량과 고장 상태가 저장되고 복원된다 |
| `FPS.Inventory.FlashlightDepletionUpdatesIcon` | 부족, 소진, 교체 때 한 번씩 알리고, 상태마다 아이콘이 다르다 |
| `FPS.Inventory.FlashlightBatteryReplacement` | 부족하거나 소진되었을 때만 배터리를 하나씩 소모하고, 배터리가 없으면 실패한다 |
| `FPS.Inventory.FlashlightBatteryDrain` | 짧게 껐다 켜도 켜져 있던 만큼 줄고, 최대치를 바꿔도 완충으로 시작한다 |
| `FPS.Inventory.FlashlightLowBatteryFlicker` | 부족할 때만 긴 간격으로 깜빡이고, 교체하면 바로 멈춘다 |
| `FPS.Inventory.FlashlightBatteryButton` | `WBP_ItemTool`에 버튼이 만들어지고, 표시와 비활성화와 클릭이 동작한다 |
| `FPS.Inventory.ExitBatteryIsSeparate` | 두 배터리가 따로 쌓이고 손전등은 탈출용을 쓰지 않는다. 탈출구 1~4가 요구하는 아이템과 아이콘이 모두 존재한다 |
| `FPS.Inventory.OffHandFlashlight` | 왼손 장착 취소, 휠 전환, 장착 도중 버리기 |
| `FPS.Inventory.OffHandFlashlightKeepsWeapon` | 왼손에 들어도 무기, 입력, 팔 위치가 유지되고 자동으로 켜진다 |

테스트로 확인하지 않는 것은 다음과 같다.

- 실제 인벤토리 화면에서 마우스를 올리고 버튼을 누르는 전체 과정 (`UPlayerUISubsystem`을 거치는 구간)
- 깜빡임이 눈에 자연스럽게 보이는지
- PIE에서 본 아이콘 색
