# 조작 패널 상호작용 (UControlPanelComponent)

작성일: 2026-12-24

## 1. 개요

버튼 여러 개를 묶은 영역(조작 패널)을 바라보면 화면 중앙에 점이 나타나고, 그 점으로 버튼을 조준해서 누르는 기능이다. 엘리베이터, 문([DestructibleDoor_ControlPanel.md](DestructibleDoor_ControlPanel.md)), 발전기와 온도 유지장치([PowerSwitchPanel.md](PowerSwitchPanel.md))에 적용했고, 다른 기계장치에는 컴포넌트만 붙이면 쓸 수 있다.

| 클래스 | 역할 |
|---|---|
| `UControlPanelComponent` | 패널 영역(박스). 기존 상호작용 트레이스에 맞으면 상호작용 대상이 된다 |
| `UControlPanelButtonComponent` | 버튼 하나의 조준 영역(박스). 눌리면 `OnPressed`를 알린다 |
| `UControlPanelAimWidget` | 화면 중앙의 점 |
| `UInteractionComponent` | 패널 감지, 조준, 입력 처리(기존 클래스에 추가) |

## 2. 동작

1. 기존 상호작용 트레이스(화면 중앙, `InteractionDistance`)가 패널 박스에 맞으면 패널이 대상이 된다. 기존 상호작용 위젯은 나오지 않는다.
2. 화면 중앙에 점이 나타난다. 무기 조준점은 그동안 숨는다.
3. 누를 수 있는 버튼을 조준하면 점이 주황색으로 커지고 버튼이 강조된다. 지금 누를 수 없는 버튼(예: 정전된 엘리베이터의 층 버튼)에는 반응하지 않는다.
4. 선택한 방식으로 버튼을 누른다.
5. 패널에서 시선을 돌리거나 멀어지면, 또는 메뉴나 인벤토리를 열면 점이 사라진다.

### 누르는 방식

| 방식 | 버튼 누르기 | 패널을 보는 동안의 마우스 왼쪽 버튼 |
|---|---|---|
| 마우스 클릭(기본값) | 마우스 왼쪽 버튼 | 버튼 조작에만 쓰고 **사격하지 않는다** |
| 상호작용 키 | 기존 상호작용 키 | 평소처럼 사격한다 |

- 플레이어 설정: **설정 > 조작 > 조작 패널 > 버튼 누르기** (`UFPSGameUserSettings::ControlPanelInput`, 저장됨)
- 패널별 지정: 패널의 `InputMode`를 `MouseClick`이나 `InteractKey`로 바꾸면 플레이어 설정보다 우선한다. 기본값은 `PlayerSetting`이다.

클릭 방식에서는 패널을 보는 동안에만 우선순위가 높은 입력 매핑을 추가해 왼쪽 버튼이 무기에 전달되지 않게 한다. 사격 중에 패널을 보게 되면 버튼을 뗀 뒤부터 적용되고, 패널에서 누른 채 시선을 돌려도 총이 나가지 않는다. 키 설정에서 사격 키를 바꿔도 패널 클릭은 항상 마우스 왼쪽 버튼이다.

## 3. 새 기계장치에 적용하기 (블루프린트)

`IInteractableInterface`는 필요 없다.

1. 액터 BP에 `Control Panel` 컴포넌트를 추가하고, 박스를 버튼 전체를 덮는 크기로 맞춘다. 가장자리에 여유를 두면 점이 조금 일찍 나타난다.
2. 패널 **아래에** `Control Panel Button` 컴포넌트를 버튼 수만큼 붙이고, 박스를 버튼 크기에 맞춘다.
3. 버튼 메시는 버튼 컴포넌트 **아래에** 붙인다. 조준할 때 자동으로 강조된다(`HighlightStencilValue`).
4. 버튼의 `OnPressed` 이벤트에 동작을 연결한다. 여러 버튼을 한 이벤트로 처리하려면 `ButtonId`로 구분한다.

```text
BP_Machine
└ Root
   ├ Mesh
   └ ControlPanel              (Control Panel)
      ├ StartButton            (Control Panel Button, ButtonId = Start)
      │  └ StartButtonMesh
      └ StopButton             (Control Panel Button, ButtonId = Stop)
         └ StopButtonMesh
```

주의할 점은 다음과 같다.

- 트레이스가 패널 박스에 먼저 닿아야 한다. `Visibility` 채널을 막는 메시가 패널 앞을 가리면 대상이 되지 않으므로, 박스 앞면이 벽이나 본체 메시보다 앞에 나오게 한다.
- 패널과 떨어진 곳에 있거나 실행 중에 만든 버튼은 `AddButton`으로 등록한다.
- 한 액터에 패널을 여러 개 둘 수 있다.

### C++

```cpp
Button->OnPressed.AddDynamic(this, &AMyMachine::HandlePressed);   // UFUNCTION(UControlPanelButtonComponent*, AActor* Presser)
Button->PressCheck.BindUObject(this, &AMyMachine::CanUse);        // 선택: bool(const AActor* Presser)
```

## 4. 속성과 API

| 위치 | 이름 | 기본값 | 설명 |
|---|---|---|---|
| 패널 | `InputMode` | PlayerSetting | 누르는 방식 |
| 패널 | `AimPadding` | 1cm | 버튼 조준 영역을 넓히는 여유 |
| 패널 | `SetPanelEnabled` | | 패널 사용 여부 |
| 패널 | `AddButton` / `RemoveButton` | | 버튼 등록과 해제 |
| 버튼 | `bButtonEnabled` | true | 끄면 조준해도 반응하지 않는다 |
| 버튼 | `ButtonId` | 없음 | 버튼 구분용 이름 |
| 버튼 | `bHighlightAttachedMeshes`, `HighlightStencilValue` | true, 1 | 조준 강조 |
| 버튼 | `OnPressed(Button, Presser)` / `OnAimed(Button, bAimed)` | | 이벤트 |
| 버튼 | `IsHeld` / `OnHoldEnded(Button, Presser)` | | 마우스 왼쪽 버튼을 누르고 있는지, 뗐거나 조준이 벗어났을 때의 이벤트. 상호작용 키로 누르면 유지되지 않는다 |
| `UInteractionComponent` | `GetCurrentControlPanel`, `GetAimedPanelButton` | | 현재 패널과 조준한 버튼 |

모니터(`AMonitor`)에 포커싱한 동안에는 점이 화면 중앙에 고정되지 않고 마우스를 따라 움직이며, 버튼은 항상 마우스 클릭으로 누른다. [CCTVSystem.md](CCTVSystem.md) 참고.

### 점 모양 바꾸기

`UControlPanelAimWidget`을 부모로 위젯 BP를 만들어 플레이어 컨트롤러 BP의 `ControlPanelAimWidgetClass`에 지정한다. 비워 두면 C++ 기본 모양을 쓴다.

- 색과 크기만 바꾸려면 `NormalColor`, `OnButtonColor`, `OnButtonScale`을 수정한다.
- 모양을 바꾸려면 화면 중앙에 `AimDot`이라는 이름의 Image를 둔다. 추가 연출은 `OnAimStateChanged` 이벤트를 쓴다.

## 5. 엘리베이터 적용

- 칸 안의 버튼 전체가 패널 하나, 각 층의 호출 버튼이 층마다 패널 하나다. 자동으로 만들어지므로 기존 BP와 레벨 배치를 고칠 필요가 없다.
- 패널이 바깥 버튼보다 얼마나 넓은지는 엘리베이터의 `Elevator|Buttons > PanelMargin`(기본 6cm)으로 정한다.
- 직접 배치한 버튼은 하나씩 독립된 패널이 된다. 묶으려면 `UControlPanelComponent` 아래에 붙인다.
- 천장 탈출구와 층 고정문 강제 개방은 버튼이 아니므로 기존 상호작용 위젯과 키를 그대로 쓴다.
- 버튼의 조준 영역은 `HitArea` 크기를 따른다.

정전 때 칸의 `<>` 버튼으로 문을 강제로 열고 나가는 조작도 패널에서 한다.

## 6. 확인한 것과 남은 것

자동화 테스트로 확인했다.

- `FPS.ControlPanel.AimAndPress`: 엘리베이터가 아닌 일반 액터에서 조준, 누르기, 비활성 버튼과 패널, 거리 이탈
- `FPS.ControlPanelRuntime.ClickDoesNotFire`: 실제 게임(`LV_Boranaga_4`)에서 소총을 든 채 클릭 방식과 상호작용 키 방식, 사격 차단, 점과 기존 위젯의 표시. 이 테스트는 `-game`으로 실행한다
- `FPS.Elevator` 10개: 모든 층 버튼 조준, 직접 배치한 버튼

아직 확인하지 못한 것은 다음과 같다.

- 직접 플레이할 때의 조작감: 점 크기와 색, 버튼 간격, `PanelMargin`
- 레벨에 배치한 엘리베이터에서의 실제 플레이
- 투척 무기를 든 상태의 클릭(소총으로만 확인했다)
