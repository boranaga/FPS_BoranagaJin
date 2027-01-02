# 투척 무기 휠 (UThrowableWeaponInventoryWidget)

작성일: 2026-12-31

![화염병을 고른 화면. 파란 호가 있는 수류탄은 지금 들고 있는 무기다](Images/ThrowableWeaponWheel_Result.jpg)

## 1. 개요

V를 누르고 있는 동안 화면 가운데에 휠이 열린다. 마우스를 움직인 방향이나 커서 위치로 칸을 고르고, V를 떼면 고른 투척 무기를 장착한다. 이전의 격자형 투척 무기 패널을 대체한다. 레퍼런스는 `Reference/ThrowableWeaponInventoryReference.mp4`(GTA5 무기 휠)다.

## 2. 조작

| 입력 | 동작 |
|---|---|
| V 누르기 | 휠이 열린다. 선택된 퀵슬롯이 투척 무기면 그 무기의 칸에서 시작한다 |
| 마우스 이동 | 칸을 고른다 (아래의 선택 방식). 시점은 돌아가지 않고, 이동 키는 계속 쓸 수 있다 |
| 마우스 휠 | 한 칸에 무기가 여러 개일 때 다음 무기로 넘긴다 |
| 오른쪽 클릭 | 선택을 지운다. 마우스를 다시 움직이면 새로 고를 수 있다 |
| V 떼기 | 고른 무기를 장착하고 닫는다 |

### 칸 선택 방식

플레이어가 **설정 > 조작 > 투척 무기 휠 > 무기 선택 방식**에서 고른다. `UFPSGameUserSettings::ThrowableWheelInput`에 저장된다.

| 방식 | 동작 |
|---|---|
| 마우스 방향 (기본값) | 커서 없이 마우스를 움직인 쪽의 칸을 고른다 |
| 커서 위치 | 휠을 열면 커서가 휠 가운데에 나타나고, 커서가 있는 칸을 고른다. 휠 바깥은 그 방향의 칸으로 본다. 가운데 빈 곳에서는 선택이 바뀌지 않는다 |

### 장착하지 않는 경우

아래의 경우에는 장착하지 않고 닫힌다.

- 고른 칸이 없거나, 고른 무기를 가지고 있지 않거나, 이미 선택된 무기인 경우
- 일시정지, 게임 오버, 인벤토리가 휠을 닫은 경우

## 3. 선택한 방식

2026-12-31에 확정했다.

| 항목 | 적용한 방식 | 다른 방식 |
|---|---|---|
| 칸 배치 | 종류별 고정 6칸. 위에서 시계 방향으로 수류탄, 섬광탄, 연막탄, 화염병, 신호탄, 켐라이트 | 주운 순서대로 채우기 |
| 칸 안에서 넘기기 | 기능은 있고, 기본 배치는 칸마다 한 종류 | 처음부터 묶어 두기 |
| 장착 | V를 떼면 장착 | 클릭으로 장착 |
| 칸 선택 | 마우스 방향과 커서 위치를 모두 만들고 설정에서 고른다 | |
| 시간 | 그대로 흐른다 | 슬로 모션 |
| 오른쪽 위 막대 | 표시하지 않는다 | 피해, 범위, 지속 시간 |

## 4. 화면 구성

| 요소 | 내용 |
|---|---|
| 칸 | 아이콘과 남은 개수. 가지고 있지 않은 무기는 흐린 아이콘만 나온다 |
| 파란 칸 | 지금 고른 칸 |
| 바깥쪽 파란 호 | 선택된 퀵슬롯에 있는 무기 |
| 가운데 | 무기 이름, `< 1 / 2 >`(가진 무기가 한 칸에 둘 이상일 때), 설명. 설명은 칸을 고르고 0.1초 뒤에 나타난다 |
| 배경 | 0.2초 동안 흐려지고 어두워진다 |

## 5. 설정

`WBP_ThrowableWeaponInventory`의 클래스 기본값에서 바꾼다.

| 속성 | 기본값 | 설명 |
|---|---|---|
| `SectorLayout` | 6칸 | 칸 배치. 칸마다 무기 목록이 있고, 무기는 `ItemID`, `Description`, `Icon`을 가진다 |
| `PointerDeadZone` | 40 | 마우스 방향 방식에서 마우스를 이만큼 움직여야 칸이 선택된다 |
| `PointerRadius` | 160 | 마우스 방향 방식에서 작을수록 반대쪽 칸으로 빨리 넘어간다 |
| `InnerRadius`, `OuterRadius`, `IconSize` | 165, 310, 88 | 휠의 크기 |
| `RingColor`, `HighlightColor`, `EquippedColor`, `DividerColor` | | 색 |
| `BackgroundBlurStrength`, `BackgroundDarkness`, `BackgroundFadeTime` | 8, 0.35, 0.2초 | 배경 |

### 새 투척 무기 추가

1. `DT_Item`에 `ItemID`와 같은 이름의 행과 아이콘을 넣는다.
2. `SectorLayout`에 칸을 추가하고 `ItemID`와 설명을 적는다. 이 단계를 빼도 무기를 가지고 있는 동안 맨 뒤에 칸이 생긴다. 설명만 나오지 않는다.

### 한 칸에 여러 무기 넣기

한 칸의 `Weapons`에 무기를 여러 개 넣는다. 마지막으로 본 무기를 기억하고, 그 무기를 다 쓰면 가지고 있는 다른 무기를 보여준다.

![신호탄과 켐라이트를 한 칸에 넣은 예](Images/ThrowableWeaponWheel_Cycle.jpg)

## 6. 구현

| 파일 | 내용 |
|---|---|
| `UI/ThrowableWeaponInventoryWidget` | 칸 구성, 선택, 그리기 |
| `PlayerUISubsystem` | 열고 닫기. `CloseThrowableWeaponInventory(true)`일 때만 장착한다 |
| `FPSPlayerController` | V를 뗄 때 `CloseThrowableWeaponInventory(true)`를 부른다 |
| `CharacterPlayer` | 휠이 열려 있으면 시점 입력을 무시한다 |
| `FPSGameUserSettings`, `SettingsMenuRows` | 선택 방식 설정과 메뉴 항목 |
| `UI/ThrowableWeaponWheelTests.cpp` | 테스트 |

- **그리기**: 칸, 아이콘, 글자를 `NativePaint`에서 직접 그린다. `WBP_ThrowableWeaponInventory`의 디자이너에 남아 있는 이전 격자 레이아웃은 실행할 때 쓰지 않는다. 에셋은 수정하지 않았다.
- **마우스 방향**: 게임 화면이 마우스를 계속 잡고 있고, 휠은 매 프레임 이동량(`GetRawKeyValue`)을 더해서 방향을 구한다. 마우스 감도와 상하 반전 설정은 적용되지 않는다.
- **커서 위치**: 커서만 보여주고 클릭은 휠이 받지 않는다. 오른쪽 클릭으로 선택을 지우면 바로 다시 선택되지 않도록 커서를 가운데로 옮긴다.
- **포커스**: 인벤토리를 연 상태에서 V를 누르면 인벤토리가 닫히면서 게임 화면이 포커스를 얻는다. 이때 누르고 있던 키가 떼어진 것으로 처리되면 휠이 바로 닫히므로, 휠을 여는 입력 모드는 키를 유지한다.
- **이동 유지**: UI를 닫으면 `UInventorySystemComponent`가 누르고 있던 키를 모두 떼어진 것으로 만든다. 휠은 키 입력을 가져가지 않으므로 닫을 때 `KeepPressedKeysAfterUI()`로 이 처리만 건너뛴다. 이동, 달리기, 앉기 키가 이어지고, 마우스 버튼을 뗄 때까지 아이템 입력을 막는 처리는 그대로다. 인벤토리와 일시정지 메뉴는 이전처럼 키를 초기화한다.
- **아이콘**: `DT_Item`의 수류탄 그림은 배경이 흰색이고 연막탄 그림에는 워터마크가 있다. 휠에서만 쓰는 `GrenadeWheelImg`, `SmokeGrenadeWheelImg`를 `Tools/Throwable`의 스크립트로 만들었다. 인벤토리와 퀵슬롯의 그림은 그대로다.

### 레퍼런스와 다른 점

- 닫을 때 배경이 서서히 선명해지지 않고 바로 돌아온다.
- 투척 무기에는 부착물이 없어서 부착물 목록 대신 설명을 넣었다.
- 가지고 있지 않은 무기도 흐리게 보여준다.
- 오른쪽 위 능력치 막대는 넣지 않았다.
- 커서 위치로 고르는 방식이 있다.

## 7. 확인한 것

- `FPS.ThrowableWheel` 4개: 방향과 칸, 선택과 장착, 칸 안에서 넘기기, 커서 위치
- `FPS.ThrowableWheelRuntime.KeysAndScreen`: `LV_Boranaga_5_2F`를 `-game`으로 실행해 V 키, 마우스 이동, 마우스 휠, 오른쪽 클릭을 입력하고 화면을 저장했다. 시점 고정, 인벤토리에서 바로 열기, 일시정지로 닫기, 커서 방식도 포함한다
- `FPS.ThrowableWheelRuntime.KeepsMoving`: W와 Shift를 누른 채 두 선택 방식으로 무기를 바꾸는 동안 이동 입력이 매 프레임 이어지는지, 누르고 있던 왼쪽 버튼으로 바로 던지지 않는지 본다

```
UnrealEditor-Cmd <프로젝트> /Game/LevelS/Boranaga/LV_Boranaga_5_2F -game -userdir=<임시 폴더> -RenderOffscreen -WheelShots=<저장 폴더> -ExecCmds="Automation RunTests FPS.ThrowableWheelRuntime; Quit"
```

## 8. 남은 확인

1. 실제 마우스로 두 방식을 써 본 느낌. 마우스 방향이 너무 민감하면 `PointerDeadZone`과 `PointerRadius`를 키운다
2. 밝은 방에서의 가독성. 캡처는 어두운 방에서만 했다
3. 열기, 칸 이동, 닫기 소리. 기존 UI 소리를 쓴다
4. 16:9가 아닌 화면 비율
5. 패키징한 빌드

`InventorySlotWidget`의 투척 무기 슬롯 기능(`ConfigureAsThrowableWeaponSlot`)은 이제 쓰는 곳이 없다. 정리하지 않고 남겨 두었다.

## 인벤토리 화면의 모양

인벤토리(`WBP_PlayerDisplay`)도 휠과 같은 색을 쓴다. 배치와 조작은 바뀌지 않았다.

![인벤토리](Images/Inventory_Look.jpg)

| 요소 | 모양 | 바꾸는 곳 |
|---|---|---|
| 배경 | 0.2초 동안 흐려지고 어두워진다 | `WBP_PlayerDisplay`의 `Inventory > Look` |
| 패널, 슬롯, 부착물 칸, 아이템 메뉴 | 휠의 어두운 색, 얇은 선, 둥근 모서리 | 각 WBP의 Border |
| 마우스를 올린 슬롯 | 휠에서 고른 칸과 같은 파란색. 아이템 메뉴가 열려 있는 동안 유지된다 | 슬롯 WBP의 `HighlightColor` |
| 선택된 퀵슬롯의 아이템 | 파란 테두리 | 슬롯 WBP의 `EquippedColor`, `EquippedOutlineWidth` |

- 휠과 인벤토리가 함께 쓰는 기본값은 `UI/WheelStyle.h`에 있다. 휠은 색을 화면 값 그대로 그리므로, 브러시에 같은 색을 쓰려면 `WheelStyle::ToBrushColor`로 바꾼다.
- 흰 배경이 있던 아이템 그림 11개는 배경을 없애고 같은 에셋에 다시 넣었다 (`Tools/Inventory/cut_out_item_icons.py`).
- WBP의 모양은 `Tools/Inventory/restyle_inventory_widgets.py`로 적용했다. 다시 실행하면 디자이너에서 바꾼 색이 덮어써진다.
- 스크롤 없이 모든 슬롯이 보인다. 헤드기어, 근접 무기, 보조 무기 패널은 슬롯에 맞는 높이이고 아이템 패널이 나머지를 쓴다. 3줄(15칸)이 딱 맞으므로, `MaxItemSlotsCount`를 한 줄 늘리면 `BorderFrame`의 높이도 104 늘린다 (`Tools/Inventory/fit_inventory_slots.py`).
- 테스트: `FPS.InventoryLookRuntime` (`-game`, `-InventoryShots=<폴더>`)
