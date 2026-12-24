# 엘리베이터(ADestructibleElevator)

작성일: 2026-12-22 / 갱신: 2026-12-24 (버튼 조작을 조작 패널 방식으로 변경, 칸 내부 층 표시기 추가)

## 1. 개요

버튼으로 부르고 타는 엘리베이터다. 버튼은 화면 중앙의 점으로 조준해서 누른다. 발전기(`APowerGenerator`)의 전력으로 움직이고, 이동 중에 정전되면 그 자리에 멈춘다. 그때 플레이어는 천장 탈출구를 열고 칸 위로 올라가, 승강로 쪽에서 층 고정문을 강제로 열고 나갈 수 있다.

| 클래스 | 부모 | 역할 |
|---|---|---|
| `ADestructibleElevator` | `ADestructibleObject` | 엘리베이터 본체. 칸, 칸 문, 천장 탈출구, 이동, 호출 처리 |
| `AElevatorLandingDoor` | `ADestructibleDoor` | 층마다 고정된 바깥문. 평소에는 엘리베이터만 움직일 수 있다 |
| `AElevatorButton` | `AActor` | 버튼 하나. 엘리베이터가 자동으로 만들고 조작 패널로 묶는다 |
| `UControlPanelComponent` | `UBoxComponent` | 버튼을 묶은 조작 패널. 다른 기계장치도 쓰는 공용 기능이다. [ControlPanel_Interaction.md](ControlPanel_Interaction.md) 참고 |
| `UElevatorDisplayComponent` | `UWidgetComponent` | 층 표시기. 엘리베이터 상태를 읽어 화면에 보낸다 |
| `UElevatorDisplayWidget` | `UUserWidget` | 표시기 화면(층, 화살표, 문구) |

파일은 `Source/FPS_BoranagaJin/Public`과 `Private`의 `Objects`(엘리베이터, 층 고정문, 버튼), `Components`(패널, 표시기), `UI`(표시기 화면) 폴더에 클래스 이름대로 있다. 테스트는 `Private/Objects/DestructibleElevatorTests.cpp`다.

처음 구현할 때 기존 파일은 두 곳을 수정했다.

- `PowerGenerator.h/.cpp`: `PoweredElevators` 목록을 추가했다.
- `EnemyEnvironmentAdapter.cpp`: 적 AI가 층 고정문을 조작 대상으로 고르지 않게 했다.

조작 패널을 추가하면서 바뀐 플레이어 상호작용, 설정, UI는 조작 패널 문서에서 설명한다.

## 2. 빠른 사용 방법

메시가 없어도 큐브로 된 임시 모양이 나오므로 바로 시험할 수 있다.

1. `Content/BORANAGA/Objects/Elevator`의 `BP_DestructibleElevator`와 `BP_ElevatorLandingDoor`를 쓴다. 새로 만들려면 `ADestructibleElevator`와 `AElevatorLandingDoor`를 부모로 BP를 하나씩 만든다.
2. `BP_DestructibleElevator`를 승강로에 놓는다. 액터 원점이 **칸 바닥의 중심**이고, **+X가 출입구 방향**이다.
3. 층마다 `BP_ElevatorLandingDoor`를 놓는다. 원점은 **그 층 바닥 높이**, **+X는 복도 방향**이다. 기본 크기라면 엘리베이터 중심에서 +X로 **125cm** 떨어진 곳에 둔다. 층 바닥은 약 118cm 지점부터 시작하면 틈이 거의 없다.
4. 엘리베이터의 `Floors`에 아래층부터 순서대로 항목을 추가하고, 각 `LandingDoor`에 그 층의 문을 지정한다. 정지 높이는 문의 높이에서 자동으로 정해진다.
5. 발전기의 Details에서 `Generator|Links > PoweredElevators`에 엘리베이터를 추가한다. 발전기에 연결하지 않으면 항상 전력이 있는 것으로 동작한다.
6. PIE에서 문 옆의 버튼을 바라보면 화면 중앙에 점이 나타난다. 버튼을 조준하고 마우스 왼쪽 버튼을 누른다.

### 승강로 조건 (기본 크기 기준)

- 칸은 안쪽이 약 2 x 2 x 2.4m, 바깥쪽이 약 2.2 x 2.1m다.
- 칸 지붕 위로 플레이어가 설 공간이 약 2m 필요하다. 최상층에서도 탈출구를 쓰려면 승강로 천장이 최상층 바닥보다 약 4.5m 이상 높아야 한다.
- **층 간격은 약 4.9m 이하**를 권장한다. 더 넓으면 어느 문에도 닿지 않는 정지 위치가 생긴다. 그런 위치에 멈추면 `LogElevator` 경고가 나온다. 이 경우 승강로에 사다리를 두면 된다.

## 3. 동작

### 버튼

| 위치 | 버튼 | 동작 |
|---|---|---|
| 복도 | UP / DOWN | 칸을 부른다. 최하층에는 UP, 최상층에는 DOWN만 있다 |
| 칸 | 층 번호 | 그 층으로 간다 |
| 칸 | `<>` / `><` | 문 열기 / 문 닫기 |

여러 층을 누르면 실제 엘리베이터처럼 진행 방향에 있는 층부터 들르고, 그 방향이 끝나면 반대로 돈다. 등록된 버튼은 불이 들어온다.

### 버튼 누르기 (조작 패널)

칸 안의 버튼 전체가 조작 패널 하나이고, 각 층의 호출 버튼이 층마다 패널 하나다.

1. 상호작용 거리 안에서 패널을 바라보면 화면 중앙에 점이 나타난다. 기존 상호작용 위젯은 나오지 않고, 무기 조준점은 숨는다.
2. 누를 수 있는 버튼을 조준하면 점이 주황색으로 커지고 버튼이 강조된다. 정전된 엘리베이터의 층 버튼처럼 지금 쓸 수 없는 버튼에는 반응하지 않는다.
3. 마우스 왼쪽 버튼으로 누른다. **설정 > 조작 > 조작 패널**에서 상호작용 키로 바꿀 수 있다.
4. 시선이 패널을 벗어나거나 멀어지면 점이 사라진다.

마우스 클릭 방식에서는 패널을 보는 동안 왼쪽 버튼으로 사격하지 않는다. 천장 탈출구와 층 고정문 강제 개방은 패널 버튼이 아니므로 기존 상호작용 위젯과 상호작용 키를 쓴다.

### 층 표시기

칸 안의 버튼 위에 표시기가 있다. 자동으로 생기므로 기존 BP와 레벨 배치를 고칠 필요가 없다.

| 상황 | 층 | 화살표 | 문구 |
|---|---|---|---|
| 대기, 문이 열린 상태 | 현재 층 | 다음 목적지가 남아 있으면 그 방향, 없으면 꺼짐 | 없음 |
| 이동 중 | 가장 가까운 층. 지나가면서 바뀐다 | 진행 방향으로 흐른다 | 올라갑니다 / 내려갑니다 |
| 문이 열리는 중 / 닫히는 중 | 현재 층 | 대기와 같다 | 문이 열립니다 / 문이 닫힙니다 |
| 정전, 고장 | 가장 가까운 층(빨간색) | 꺼짐 | 운행 정지 |

층 이름은 버튼과 같이 `Floors`의 `DisplayName`을 쓰고, 비어 있으면 1부터 센 층 번호가 나온다. 긴 이름은 칸에 맞게 줄어든다. 정전 때는 칸의 비상등처럼 배터리로 켜져 있는 것으로 보고 화면을 끄지 않는다.

### 문 순서

| 상황 | 기본 순서 | 옵션 |
|---|---|---|
| 복도에서 불러서 도착 | 층 고정문 → 칸 문 | `CalledDoorOrder` |
| 칸에서 고른 층에 도착 | 칸 문 → 층 고정문 | `DestinationDoorOrder` |
| 닫힐 때 | 열린 순서의 반대 | `DoorCloseOrder` |

한 층이 복도 호출이면서 칸에서 고른 목적지이기도 하면 목적지 순서를 쓴다. 도착한 뒤에는 다시 조작할 때까지 문을 연 채로 기다린다. `bAutoCloseDoors`를 켜면 `AutoCloseDelay`초 뒤에 닫힌다. 문 사이에 누가 있으면 닫지 않고, 닫히는 중이면 다시 연다.

### 정전

1. 이동 중이면 **그 자리에서 즉시** 멈춘다. 등록된 호출은 모두 취소되고 칸 안에 빨간 비상등이 켜진다.
2. 천장 탈출구를 바라보고 상호작용 키를 누르면 열린다. 한 번 더 상호작용하면 자동으로 칸 위로 올라간다. 전력이 있을 때는 잠겨 있다.
3. 칸 위에서 층 고정문을 바라보고 상호작용 키를 누르면 강제로 열린다. 복도 쪽에서는 열 수 없다.
4. 문 위치에 따라 그냥 걸어 나가거나, 앉아서 나가거나, 점프해서 기어오른다.

탈출이 막히지 않도록 다음 처리를 추가했다.

- 칸 위에서 닿는 층 고정문이 없는 위치(예: 최상층 바로 아래)에서는 칸의 `<>` 버튼으로 칸 문을 강제로 열 수 있다. 문이 열린 뒤 `<>`를 한 번 더 누르면 그 틈으로 나간다. 버튼 글자는 `<>` 그대로이고, 누를 수 있을 때만 점이 주황색으로 바뀐다.
- 층에 서 있는 상태에서 정전되면 `<>` 버튼으로 문을 강제로 열 수 있다. 닫히던 문은 다시 열린다.

### 전력 복구

칸은 멈춘 자리에서 버튼을 누를 때까지 기다린다. 버튼을 누르면 탈출구와 강제로 열린 문을 먼저 닫고 출발한다. **칸 위에 플레이어가 있으면 움직이지 않고**, 내려가는 길에 플레이어가 있으면 그 앞에서 멈춘다.

### 파괴

- 엘리베이터 체력(기본 1000)이 0이 되면 칸은 사라지지 않고 그 자리에서 영구 고장 난다. 탈출 방법은 정전 때와 같다. 전력이 돌아와도 움직이지 않는다.
- 층 고정문(기본 체력 200)이 파괴되어도 엘리베이터는 계속 운행한다. 그 층은 승강로가 뚫린 상태가 된다.

### 탑승자, 적, 저장

- 플레이어, 적, 바닥에 떨어진 아이템이 칸과 함께 이동한다.
- 적은 엘리베이터를 부르거나 층 고정문을 열지 않는다. 칸 안에 있으면 함께 이동한다.
- 위치, 문과 탈출구 상태, 남은 호출을 저장한다. 이동 중에 저장하면 불러온 뒤 이어서 이동한다. 저장 후 `Floors` 개수를 바꾸면 그 저장의 엘리베이터 상태는 무시된다.

## 4. 주요 속성 (ADestructibleElevator)

| 카테고리 | 속성 | 기본값 | 설명 |
|---|---|---|---|
| Elevator | `Floors` | 없음 | 층 목록. `DisplayName`(비우면 층 번호), `LandingDoor`, `StopLocation`, `bUseLandingDoorHeight` |
| Elevator | `StartFloor` | 0 | 시작 층. 0이 첫 항목이다 |
| Movement | `MaxSpeed` / `Acceleration` | 200 / 100 | 최고 속도(cm/s)와 가속도 |
| Movement | `bUseTrackSpline` | false | 켜면 `TrackSpline`을 따라간다. 꺼져 있으면 층 사이를 직선으로 이동한다 |
| Doors | `CabDoorDuration` | 1.5 | 칸 문이 열리는 시간(초) |
| Doors | `MinimumOpenTime` | 3 | 남은 호출이 있어도 문을 열어 두는 최소 시간(초) |
| Doors | `DepartureDelay` | 1 | 버튼을 누른 뒤 문이 닫히기 시작할 때까지의 시간(초) |
| Doors | `CabDoorLeftSlide` / `CabDoorRightSlide` | Y -50 / +50 | 칸 문이 밀리는 거리 |
| Hatch | `HatchOpenRotation`, `HatchDuration` | Pitch 90, 1초 | 탈출구가 열리는 각도와 시간 |
| Hatch | `ClimbSpeed` | 180 | 올라가는 속도(cm/s) |
| Hatch | `EscapeReachHeight` | 120 | 칸 지붕에서 닿을 수 있다고 보는 문턱 높이(cm). 점프나 기어오르기 높이를 바꾸면 함께 조정한다 |
| Hatch | `MinimumEscapeOpening` | 90 | 탈출구로 인정하는 최소 틈(cm). 앉은 플레이어는 80cm다 |
| Buttons | `ButtonClass` | `AElevatorButton` | 버튼 BP를 만들어 바꿀 수 있다 |
| Buttons | `bCreateCabButtons` / `bCreateHallButtons` | true | 버튼 자동 생성 |
| Buttons | `PanelMargin` | 6 | 조작 패널이 바깥 버튼보다 넓은 정도(cm) |
| Sound | 6개 | 없음 | 이동, 도착, 칸 문, 버튼, 비상 정지, 탈출구 소리 |

층 고정문의 이동 방향, 시간, 소리는 부모인 `ADestructibleDoor`의 속성에서 설정한다.

## 5. 메시 바꾸기

- **칸**: `IntactMesh`에 메시를 넣으면 큐브 벽, 바닥, 지붕이 자동으로 숨는다. 메시에는 출입구와 **천장 구멍**이 있어야 하고, 충돌에도 그 부분이 뚫려 있어야 한다. 구멍은 플레이어 캡슐(지름 80cm)보다 커야 한다.
- **칸 문**: `CabDoorLeft`, `CabDoorRight`의 메시와 위치를 바꾼다. 에디터에 놓인 위치가 닫힌 위치다.
- **탈출구**: `HatchMesh`를 바꾸고, `HatchPivot`을 경첩 위치에 둔다.
- **칸 크기를 바꿨다면** `CabVolume`(칸 안), `RoofVolume`(지붕 위, 아래 면이 지붕 표면), `CabDoorway`(문 사이), `CabPanel`(버튼 위치), `HatchCenter`(구멍 중심), `RoofExitPoint`(올라선 위치)를 맞춘다.
- **층 고정문**: `IntactMesh`를 바꾸고 `InteractionVolume`을 문 구멍 크기에 맞춘다. 복도 버튼 위치는 `HallPanel`이다.
- **버튼**: `AElevatorButton` BP에서 `ButtonMesh`, `LitMaterial`, 글자색을 설정한다. 조준 영역은 `HitArea`의 크기를 따른다. 더 복잡한 연출은 `OnLitChanged` 이벤트를 쓴다.

- **층 표시기**: `CabDisplay`의 위치와 크기(Scale)를 바꾼다. `CabPanel`에 붙어 있어 버튼과 함께 움직인다. 기본 크기는 30 x 20cm다. 버튼 줄이 많아 겹치면 자동으로 그 위로 올라간다. 필요 없으면 `CabDisplay`의 `Visible`을 끈다.

표시기의 모양은 `UElevatorDisplayWidget`을 부모로 위젯 BP를 만들어 `CabDisplay`의 `Widget Class`에 지정해서 바꾼다.

- 색, 문구, 화살표 속도만 바꾸려면 `NormalColor`, `OutOfServiceColor`, `StatusMessages`, `ArrowScrollTime`을 수정한다.
- 배치까지 바꾸려면 `FloorText`, `UpArrow`, `DownArrow`, `StatusText`라는 이름의 TextBlock을 둔다. 필요 없는 항목은 빼도 된다. 추가 연출은 `OnDisplayChanged` 이벤트를 쓴다. 화면 크기는 `CabDisplay`의 `Draw Size`에 맞춘다.

표시기를 더 두려면(예: 문 위) 엘리베이터 BP에 `Elevator Display` 컴포넌트를 추가한다. 엘리베이터가 아닌 액터에 붙이면 레벨에 놓은 액터의 Details에서 `Elevator`를 지정한다. 복도 표시기도 이 방법으로 만들 수 있다.

버튼을 직접 배치하려면 자동 생성을 끄고, 레벨에 놓은 버튼에 `Elevator`, `ButtonType`, `FloorIndex`를 지정한다. 이렇게 놓은 버튼은 하나씩 독립된 패널이 된다. 한 패널로 묶으려면 `UControlPanelComponent` 아래에 붙인다. 탈출구의 상호작용 영역은 이 설정과 관계없이 자동으로 만들어진다.

## 6. 블루프린트 API

| 이름 | 설명 |
|---|---|
| `PressButton(Type, Floor, Presser)` / `CanPressButton` | 이벤트나 스크립트에서 버튼을 누른다 |
| `SetExternalPowerAvailable(bool)` | 전력 공급과 차단. 발전기가 호출한다 |
| `GetElevatorState`, `GetCurrentFloor`, `GetNearestFloor`, `GetTravelDirection` | 층 표시기용. `GetCurrentFloor`는 층 사이에서 -1이다 |
| `GetFloorName(Floor)` | 버튼과 표시기에 나오는 층 이름 |
| `IsOutOfService`, `IsHatchOpen`, `IsActorInCab`, `IsActorOnRoof` | 상태 확인 |
| `OnElevatorStateChanged`, `OnFloorReached`, `OnServiceChanged` | 이벤트 |

## 7. 확인한 것과 남은 것

자동화 테스트 `FPS.Elevator` 11개가 통과한다. 실제 `BP_PlayerCharacter`를 층 간격 4m의 임시 월드에 놓고 확인했다.

- 호출과 탑승, 두 가지 문 순서, 호출 처리 순서, 문 옵션과 끼임 방지
- 이동 중 플레이어와 적이 칸 바닥에서 떨어지지 않는 것
- 발전기 파괴로 인한 정지, 탈출구, 층 고정문 강제 개방, 전력 복구
- 30cm 간격의 정지 높이마다 탈출 경로가 있는 것, 대표 높이 5곳에서 실제 이동 입력으로 복도까지 나가는 것
- 파괴, 저장과 불러오기
- 칸의 모든 층 버튼과 문 열기 버튼을 조준할 수 있는 것, 직접 배치한 버튼
- 층 표시기가 대기, 이동, 도착, 문 여닫기, 정전, 복구에 맞게 바뀌는 것

마우스 클릭과 사격 차단은 실제 게임에서 임시 패널로 따로 확인했다(`FPS.ControlPanelRuntime`). 층 표시기의 모양은 `LV_1`에 배치된 `BP_DestructibleElevator`를 게임에서 실행한 화면으로 확인했다.

아직 확인하지 못한 것은 다음과 같다.

- **PIE에서 직접 플레이한 느낌**: 카메라 흔들림, 속도, 버튼 크기와 간격, 점으로 조준하는 느낌, 소리
- 실제 메시와 BP, 실제 레벨 배치
- 게임의 실제 저장 파일을 통한 저장과 불러오기(테스트는 저장 전후 함수를 직접 호출했다)
- `bUseTrackSpline`을 켠 곡선 이동

제약: 적 AI의 길찾기는 엘리베이터를 층 사이의 경로로 쓰지 않는다. 한 엘리베이터를 여러 발전기에 연결하면 마지막으로 상태를 보낸 발전기를 따른다.
