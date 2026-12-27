# 문 조작 패널 (ADestructibleDoor)

작성일: 2026-12-25

## 1. 개요

문을 여닫는 방식을 문마다 고를 수 있다. 기본값은 기존 방식이므로 이미 배치한 문은 그대로 동작한다.

| `InteractionType` | 조작 |
|---|---|
| `Interaction Prompt` (기본값) | 문을 바라보고 상호작용 키를 누른다(기존 방식) |
| `Control Panel` | 문 옆 패널의 `OPEN` / `CLOSE` 버튼을 화면 중앙의 점으로 조준해서 누른다. 문 자체에는 반응이 없고 기존 위젯도 나오지 않는다 |

버튼을 누르는 방식(마우스 클릭 또는 상호작용 키)은 엘리베이터와 같이 **설정 > 조작 > 조작 패널**을 따른다. 공통 동작은 [ControlPanel_Interaction.md](ControlPanel_Interaction.md)를 참고한다.

| 클래스 | 역할 |
|---|---|
| `ADoorControlPanel` (새 클래스) | 판, 열기 버튼, 닫기 버튼으로 된 패널. `UControlPanelComponent`를 쓴다 |
| `ADestructibleDoor` | 방식 선택, 패널 생성과 자동 배치 |

## 2. 사용 방법

1. 문 BP의 클래스 디폴트나 레벨에 놓은 문의 디테일에서 `Door|Control Panel > Interaction Type`을 `Control Panel`로 바꾼다.
2. 문의 앞뒤에 패널이 하나씩 생긴다. 에디터 뷰포트에서 바로 보인다.
3. 위치가 맞지 않으면 아래 속성으로 옮긴다.

BP에서 바꾸면 그 BP로 만든 모든 문에, 레벨에서 바꾸면 그 문에만 적용된다.

## 3. 동작

| 문 상태 | OPEN | CLOSE |
|---|---|---|
| 닫힘 | 누를 수 있음 | 반응 없음 |
| 열림 | 반응 없음 | 누를 수 있음 |
| 움직이는 중 | 반응 없음 | 반응 없음 |
| 비상 잠금 | 반응 없음 | 문이 열려 있으면 누를 수 있음 |
| 파괴됨 | 반응 없음 | 반응 없음 |

- 글자색으로 상태를 표시한다. 흰색은 누를 수 있음, 어두운 회색은 누를 수 없음, 주황색은 그 버튼의 동작으로 문이 움직이는 중이다.
- 패널은 문짝을 따라 움직이지 않는다. 문이 부서져도 벽에 남고, 문을 복구하면 다시 동작한다.
- 적 AI, 방의 비상 폐쇄, 저장과 불러오기는 패널을 거치지 않으므로 방식과 관계없이 기존과 같다.
- `ExitDoor`, `ElevatorLandingDoor`, `DestructibleCabinet`은 여는 방법이 따로 있어 이 옵션을 쓰지 않는다. 디테일에도 표시하지 않는다.

## 4. 패널 위치

`bAutoPlacePanels`가 켜져 있으면(기본값) 문 메시의 크기로 위치를 정한다.

- **앞과 뒤**: 문의 얇은 축(X 또는 Y)의 + 방향이 앞, - 방향이 뒤다.
- **좌우**: 회전문은 경첩의 반대쪽, 옆으로 미는 문은 열리는 방향의 반대쪽이다. 위로 열리는 문은 + 방향이다.
- **벽면**: 문과 BP에 넣은 문틀의 표면에 붙인다. 그 앞을 레벨의 고정 스태틱 메시(벽, 문틀)가 가리면 그 표면으로 나온다.
- 문의 스케일을 바꿔도 패널 크기는 그대로다.

| 속성 (`Door\|Control Panel`) | 기본값 | 설명 |
|---|---|---|
| `InteractionType` | Interaction Prompt | 조작 방식 |
| `ControlPanelClass` | `ADoorControlPanel` | 생성할 패널 |
| `bCreateFrontPanel`, `bCreateBackPanel` | true | 앞뒤 패널 생성 여부. 하나만 켜면 한쪽에서만 조작한다 |
| `bAutoPlacePanels` | true | 자동 배치. 끄면 `FrontPanel`, `BackPanel` 컴포넌트를 직접 옮긴다 |
| `bFlipPanelSide` | false | 문의 반대쪽 옆에 둔다 |
| `PanelSideDistance` | 30cm | 문 가장자리에서 패널 중심까지 |
| `PanelHeight` | 110cm | 문 아래쪽에서 패널 중심까지 |
| `PanelWallOffset` | 0cm | 벽에서 더 나오게(+) 또는 들어가게(-) |
| `PanelWallSearchDistance` | 100cm | 앞을 가린 벽을 찾는 거리. 0이면 찾지 않는다 |

고정된 상자나 장식이 문 옆에 있으면 패널이 그 표면에 붙을 수 있다. 이때는 `bFlipPanelSide`나 `PanelSideDistance`로 피하거나 `PanelWallSearchDistance`를 줄인다. 패널이 켜진 채 벽만 옮겼다면 에디터의 미리보기는 문을 움직일 때 갱신된다. 게임에서는 시작할 때 다시 계산한다.

## 5. 패널 모양 바꾸기

지금은 엔진 기본 큐브를 쓴다.

1. `DoorControlPanel`을 부모로 BP를 만든다.
2. `PlateMesh`, `OpenMesh`, `CloseMesh`에 메시를 지정한다. 원점은 벽면이고 +X가 누르는 쪽이다.
3. 버튼 크기가 달라지면 `OpenButton`, `CloseButton`(조준 영역)과 `Panel`(점이 나타나는 영역)의 박스도 맞춘다. `Panel` 박스의 앞면은 다른 메시보다 앞에 있어야 한다.
4. 문의 `ControlPanelClass`에 이 BP를 지정한다.

- 버튼 글자는 `OpenLabel`, `CloseLabel`에서 바꾼다. 기본 글꼴에는 한글이 없으므로 `열기`, `닫기`로 쓰려면 한글이 들어 있는 오프라인 폰트와 텍스트 머티리얼을 지정해야 한다.
- 글자색은 `ReadyLabelColor`, `UnavailableLabelColor`, `MovingLabelColor`다.
- 소리와 램프는 버튼의 `OnPressed`나 패널의 `OnDoorStateChanged(bOpen, bMoving)` 이벤트에 연결한다.
- 버튼을 더하려면 `Panel` 아래에 `Control Panel Button`을 붙이고 `OnPressed`에 동작을 연결한다.

### 패널을 따로 배치하기

`DoorControlPanel`을 레벨에 직접 놓고 `Door`에 문을 지정하면 떨어진 곳에서도 문을 조작할 수 있다. 문의 `InteractionType`과 관계없이 동작한다.

## 6. API

| 위치 | 이름 | 설명 |
|---|---|---|
| 문 | `UsesControlPanel()` | 패널 방식인지 여부 |
| 문 | `CanUseControlPanel(bOpen)` | 지금 열기(닫기) 버튼을 쓸 수 있는지 |
| 문 | `GetFrontControlPanel()`, `GetBackControlPanel()` | 생성된 패널. 없으면 null |
| 문 (C++) | `OnDoorStateChanged` | 문 상태가 바뀔 때 알림 |
| 문 (C++) | `SupportsControlPanel()` | 자식 문에서 패널을 막을 때 재정의 |
| 패널 | `GetDoor()` | 연결된 문 |

## 7. 확인한 것과 남은 것

자동화 테스트 `FPS.Door` 4개로 확인했다. 실제 플레이어 BP의 시선 트레이스와 상호작용 키 처리를 사용한다.

- `PromptModeUnchanged`: 기존 방식으로 열기와 닫기, 패널이 생기지 않음
- `PanelOpensAndCloses`: 앞 패널로 열기, 뒤 패널로 닫기, 이동 중과 비상 잠금, 문 자체는 반응하지 않음
- `PanelAfterBreakAndRestore`: 파괴 후 정지, 복구 후 동작
- `PanelOptions`: 한쪽 패널, 스케일한 문의 자동 배치, 앞을 가린 벽, 엘리베이터 문 제외, 따로 배치한 패널

`LV_Boranaga_4`에 배치된 `BP_DestructibleDoor_Slide` 6개를 실행 중에 패널 방식으로 바꿔 배치를 확인했다(레벨은 저장하지 않았다). 12곳 모두 벽면에 붙었고 상호작용 트레이스에 맞았다. 화면으로 본 문 5개 중 2개(`BP_DestructibleDoor_Slide_C_1`, `BP_DestructibleDoor_Slide_C_9`)의 뒤쪽 패널은 벽 메시에 전부 또는 일부 가려지므로, 이 문들은 좌우나 거리를 조정해야 한다.

아직 확인하지 못한 것은 다음과 같다.

- 직접 플레이할 때의 조작감과 패널 크기
- 회전문 BP를 배치한 레벨에서의 패널 위치
- 실제 패널 메시
