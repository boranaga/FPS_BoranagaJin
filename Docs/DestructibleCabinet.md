# 캐비넷 (`ADestructibleCabinet`)

`ADestructibleDoor`를 상속한 캐비넷이다. 플레이어가 상호작용 버튼 한 번으로 안에 들어가고, 다시 한 번으로 나온다.

문을 열고 닫을 때 손이 손잡이를 잡고 문과 함께 움직인다 (2026-12-21 추가, 1.1절).

C++ 구현, 자동화 테스트, 정지 화면 확인까지 끝났다. **실제 플레이(PIE) 확인은 남아 있다.**

`BP_DestructibleCabinet`은 철제 사물함 메시를 쓴다. 문의 검은 가로줄을 실제로 뚫어 안에서 밖을 볼 수 있는 문 메시가 있고, 구멍의 높이를 조절할 수 있다 (2026-12-25 추가, 1.2절).

## 1. 동작

| 단계 | 들어가기 | 나오기 (역순) |
| --- | --- | --- |
| 1 | 바깥 손잡이 앞으로 다가가 잡는다 | 안쪽 손잡이를 잡는다 |
| 2 | 문을 당기며 뒤로 물러선다 | 문을 밀며 앞으로 따라간다 |
| 3 | 손을 놓고 `InsidePoint`로 걸어 들어간다 | 손을 놓고 안쪽으로 돌아선다 |
| 4 | 문 쪽으로 돌아선다 | 뒷걸음으로 `OutsidePoint`까지 나온다 |
| 5 | 안쪽 손잡이를 잡고 당겨 닫는다 | 문 끝을 잡고 밀어 닫는다 |
| 6 | 손을 놓고 `InsidePoint`로 돌아오면 조작이 돌아온다 | 손을 놓고 `OutsidePoint`로 돌아오면 조작이 돌아온다 |

- 동작 중에는 이동, 시점, 무기와 아이템 입력이 막힌다. 장전 중이었다면 장전이 취소된다.
- 들어간 뒤에는 일반 이동 상태이므로 캐비넷 안에서 걷기, 앉기, 시점 회전이 자유롭다. 닫힌 문과 몸체의 콜리전이 플레이어를 막는다.
- 안에서는 문 쪽(좌우 60도 이내)을 볼 때만 "나오기"가 뜬다. 다른 방향을 볼 때는 캐비넷 안의 아이템을 주울 수 있다.

나오기의 기본값은 들어가기의 역순이라 **뒷걸음으로 나오고, 끝나면 캐비넷을 바라본다.** `Back Out On Exit`을 끄면 앞으로 걸어 나온다. 현재 `BP_DestructibleCabinet`은 꺼져 있다.

앞으로 걸어 나오면 문이 등 뒤에 있으므로, **나온 뒤 돌아서서 손으로 문을 닫는다.** 끝나면 캐비넷을 바라본다. 예전처럼 앞을 본 채 문이 저절로 닫히게 하려면 `Turn Back To Close Door`를 끈다.

### 1.1 손 모션

![손 모션](Images/CabinetHandMotion_Result.png)

실제 `BP_DestructibleCabinet`과 `ABP_PlayerCharacter`로 찍은 정지 화면이다. 위는 1인칭, 아래는 밖에서 본 모습이다. 색은 표면 방향이고, 세로 막대는 잡는 지점을 보여 주려고 촬영할 때만 붙인 것이다.

| 손에 든 것 | 문을 잡는 손 |
| --- | --- |
| 소총, 권총 등 무기, 손전등, 투척 무기 | 왼손. 무기는 오른손에 그대로 있다 |
| 권총 + 왼손 손전등 | 왼손. 손전등을 쥔 채 손잡이에 댄다 |
| 맨손 | 오른손 |

- 문은 **손이 손잡이를 쥔 뒤에** 움직이기 시작한다. 처음에는 천천히, 점점 빠르게 움직인다.
- 플레이어는 손잡이에서 `Handle Stand Distance`만큼 떨어져 문을 따라 움직인다. 멀리 있는 문에는 팔(약 63cm)이 닿지 않기 때문이다. 안에서는 옆벽에 몸이 닿지 않는 범위에서만 움직인다.
- 시선은 손잡이 쪽으로 조금 돌아가고, 손을 놓으면 정면으로 돌아온다.
- 바깥 손잡이는 문이 열리면 문 뒤쪽으로 돌아간다. 이때 손이 문을 뚫지 않도록 **문 끝(경첩 반대쪽 모서리)으로 잡는 곳을 옮긴다.** 닫을 때는 반대로 문 끝에서 손잡이로 옮긴다.
- 손잡이가 손에서 너무 멀어지면 손을 놓고 문은 혼자 마저 움직인다. 안쪽으로 열리는 문이 여기에 해당한다.

### 1.2 문의 구멍

![문의 구멍](Images/CabinetDoorVent_Result.png)

새 문을 넣고 찍은 정지 화면이다 (문 위치는 아래 배치를 적용하기 전이다).

문 메시 `SM_Furn_SteelLocker_DoorL_Vent`는 `SM_Furn_SteelLocker_DoorL`의 복사본이다. 검은 막대 10개(위 5개, 아래 5개)를 없애고 그 자리에 같은 크기의 끝이 둥근 구멍을 뚫었다. 원본 메시와 원본 머티리얼은 바꾸지 않았다.

**적용**: `BP_DestructibleCabinet`의 `IntactMesh`와 `BrokenMesh`에 넣었다. 이때 문이 원래 사물함처럼 몸체 앞면을 덮도록 네 컴포넌트의 배치를 다시 맞췄다.

![새 문 배치](Images/CabinetDoorInstall_Result.png)

| 컴포넌트 | Location | Rotation (Yaw) | Scale |
| --- | --- | --- | --- |
| `CabinetMesh` | (-67.5, 0, -12.475) | -90 | (1.725, 2.7, 1.2475) |
| `DoorPivot` | (1.1, 68.31, 0) | 0 | 1 |
| `IntactMesh`, `BrokenMesh` (`DoorPivot` 기준) | (0, 0, 112.275) | -90 | (3.5211, 1, 1.2475) |

- 몸체 앞면이 액터 원점(X=0)에, 바닥면이 Z=0에 온다. 폭 138cm와 뒷면 위치(X=-135)는 이전과 같고, 깊이는 150cm에서 135cm로 줄었다.
- 회전축은 문의 경첩 중심과 일치한다. 이전에는 경첩 쪽이 약 6cm 벌어져 있었고, 문이 앞면보다 10cm 안쪽에 있었고, 몸체가 원점보다 2.5cm 떠 있었다.
- 레벨에 놓은 캐비넷 33개(`LV_1`, `LV_Boranaga_5`, `LV_Boranaga_5_3Deck`)에도 그대로 적용된다.

**높이 조절**: `BP_DestructibleCabinet`이나 레벨에 놓은 캐비넷의 Details에서 `Cabinet > Vent`의 두 값을 바꾼다. 뷰포트에 바로 보이고, 캐비넷마다 다르게 정할 수 있다. 5개 한 묶음이 함께 움직인다.

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `Upper Vent Height` | 160 cm | 위쪽 묶음의 중심. 선 플레이어의 눈높이다 (원본 메시의 위치는 199 cm) |
| `Lower Vent Height` | 31 cm | 아래쪽 묶음의 중심. 원본 메시의 위치 그대로다 |

- 높이는 액터 원점(바닥)에서 잰다. 실행 중에는 Blueprint에서 `Set Vent Heights`로 바꾼다.
- 현재 문 크기에서 위쪽은 213 cm까지, 아래쪽은 11 cm부터 쓸 수 있다. 문을 벗어나거나 두 묶음이 겹치는 값은 가장 가까운 위치로 맞춘다.
- 위쪽 묶음을 약 **163~186 cm**에 두면 이름표가 구멍 일부를 가린다. 이름표는 움직이지 않는다.
- 구멍은 **보이기만 한다.** 콜리전은 원본과 같은 막힌 상자다. 총알은 구멍을 지나가지 못하고, 적도 구멍으로 안에 숨은 플레이어를 보지 못한다. 플레이어의 심장박동만 `IsLineThroughVent`로 구멍 너머의 적을 알아본다([PlayerHeartbeat_Design.md](PlayerHeartbeat_Design.md)).
- 높이를 바꿔도 메시를 다시 만들지 않는다. 구멍 주변의 정점을 머티리얼(World Position Offset)이 옮긴다. 그래서 문의 0번 머티리얼은 `MI_Furn_LockerDoorVent`이거나, 부모가 `M_Furn_LockerDoorVent`인 인스턴스여야 한다. 다른 머티리얼을 넣으면 구멍이 메시의 원래 위치(199 cm, 31 cm)에 머문다.
- 하드웨어 레이 트레이싱(반사, Lumen)에는 옮긴 높이가 아니라 메시의 원래 높이로 보일 수 있다. 화면에 직접 보이는 모습과 그림자에는 영향이 없다.

구멍의 크기, 개수, 간격을 바꾸려면 `Tools/Furniture/make_locker_door_vent.py`의 값을 고치고 다시 실행한다. 새 메시와 새 머티리얼을 지우고 다시 만드는 스크립트이므로 에디터를 닫고 실행한다.

### 들어갈 수 없는 경우

- 플레이어가 캐비넷의 옆이나 뒤에 있을 때 (벽을 통과하게 되므로 안내도 뜨지 않는다)
- 공중, 슬라이드, 다운, 사망 상태일 때
- 플레이어와 `OutsidePoint`, `InsidePoint` 사이를 적이나 물체가 막고 있을 때
- `InsidePoint`에 플레이어 캡슐이 들어갈 공간이 없을 때 (로그에 `LogCabinet` 경고가 남는다)
- 문이 부서졌을 때. 이때는 상호작용 없이 걸어서 드나든다

### 도중에 끊기는 경우

| 상황 | 결과 |
| --- | --- |
| 문이 부서짐 | 손을 놓고 문 없이 남은 동작을 끝까지 진행한다 |
| 문이 열리는 사이에 길이 막힘 | 이동하지 않고 문만 닫는다 |
| 플레이어 사망, 다운, 텔레포트, 로드 | 동작을 즉시 취소하고 손을 놓고 조작을 돌려준다 |
| 손잡이 앞이 막혀 있음, 모션이 꺼져 있음 | 손 없이 예전처럼 문이 저절로 움직인다 |

### Enemy가 여는 경우 (2027-01-01)

안에서 소리를 내거나 의심스러운 정황이 있으면 Enemy가 문을 열고 플레이어를 공격하거나 밖으로 끌어낸다. 지치거나 크게 다친 상태로 숨으면 거친 숨소리가 4m까지 들린다. 끌려 나오는 약 1초 동안은 조작할 수 없다. 자세한 규칙과 설정은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.40에 있다.

- Enemy는 문 앞 50~150cm, 손잡이 옆에 선다. 이 자리에 NavMesh가 없으면 그 캐비닛은 열지 않는다.
- 플레이어는 앞면에서 95cm 나온 곳에 놓인다. 그 자리가 막혀 있으면 끌어내지 않고 바로 공격한다.

## 2. Blueprint 만들기

1. `DestructibleCabinet`을 부모로 Blueprint를 만든다. 액터 원점은 **문턱 중앙의 바닥**, `+X`는 **캐비넷 바깥(정면)** 이다.
2. `CabinetMesh`에 문을 뺀 몸체 메시를 넣는다.
3. `DoorPivot`을 경첩 위치로 옮기고 `IntactMesh`에 문 메시를 넣는다. `Open Angle`은 바깥쪽으로 열리는 부호로 정한다. 부서진 메시 설정은 기존 문과 같다.
4. `InsidePoint`와 `OutsidePoint`를 발 위치에 놓는다. 화살표 방향은 쓰지 않는다.
   - `InsidePoint`: 서 있는 캡슐이 벽과 닫힌 문에 닿지 않는 곳
   - `OutsidePoint`: 문이 열리는 반경 밖. 문 너비 + 플레이어 반지름(40cm) 이상을 권장한다
5. `InteriorVolume`을 내부 공간에 맞춘다. 안에 있는지 판정하는 데만 쓰며, `OutsidePoint`가 포함되면 안 된다.
6. `InteractionVolume`을 문 크기에, `DefaultDoorInteractionPoint`를 안내 문구가 뜰 위치(문 가운데)에 맞춘다.
7. 손잡이 위치를 정한다. 기본값은 자동이라 그대로 두어도 된다.
   - `Auto Place Handles`가 켜져 있으면 문 메시의 크기로 계산한다. 바깥은 문 끝에서 12cm 안쪽, 안쪽은 경첩에서 문 너비의 약 40% 지점이다. 높이는 `Handle Height`다.
   - 손잡이가 있는 문 메시를 넣으면 `Auto Place Handles`를 끄고 `OutsideHandle`과 `InsideHandle`을 **문이 닫힌 상태에서** 손잡이 위치로 옮긴다.
   - `InsideHandle`을 문 끝에 두면 열린 문까지 팔이 닿지 않을 수 있다. 경첩 쪽에 가까울수록 안전하다.

**몸체 콜리전은 속이 비어 있어야 한다.** 자동 생성된 박스나 convex 콜리전은 내부를 채우므로 들어갈 수 없다. Static Mesh에 벽마다 박스 콜리전을 만들거나, Collision Complexity를 `Use Complex Collision As Simple`로 바꾼다.

플레이어 캡슐은 지름 80cm, 높이 180cm(C++ 기본값)이다. 안에서 움직이려면 내부가 한 변 100cm 이상이어야 한다. 낮은 캐비넷은 앉은 상태로 들어갈 수 있다.

## 3. 설정값

| 프로퍼티 | 기본값 | 설명 |
| --- | --- | --- |
| `Sequence Move Speed` | 180 cm/s | 자동으로 걷는 속도 |
| `Sequence Turn Speed` | 240 도/초 | 자동으로 도는 속도 |
| `Back Out On Exit` | 켜짐 | 켜면 뒷걸음으로, 끄면 앞으로 걸어 나온다 |
| `Use Hand Motion` | 켜짐 | 끄면 손 없이 문이 저절로 열리고 닫힌다 |
| `Turn Back To Close Door` | 켜짐 | 앞으로 걸어 나온 뒤 돌아서서 손으로 닫는다. `Back Out On Exit`이 꺼져 있을 때만 쓴다 |
| `Auto Place Handles` | 켜짐 | 손잡이 위치를 문 메시에서 계산한다 |
| `Handle Height` | 115 cm | 자동으로 놓는 손잡이 높이 (액터 원점 기준) |
| `Handle Stand Distance` | 45 cm | 손잡이와 플레이어 중심의 수평 거리 |
| `Door Ramp Time` | 0.9초 | 손으로 움직이는 문이 원래 속도에 도달하는 시간. 줄이면 문이 빨라진다 |
| `Upper/Lower Vent Height` | 160 / 31 cm | 문 구멍의 높이 (1.2절) |
| `Exit View Half Angle` | 60도 | 안에서 나오기가 가능한 시선 각도 |
| `Enter/Exit Interaction Text` | 들어가기 / 나오기 | 안내 문구 |
| `Open/Close Interp Speed` (부모) | 4 | 문 속도. 전체 동작 시간에 가장 크게 영향을 준다 |

손을 뻗고 쥐는 시간과 손목 각도는 모든 문에 공통이며 `DT_PlayerAnim`의 `PickupSettings`에 있다 ([줍기 모션 6장](ItemPickupMotion_Design.md)).

Blueprint나 AI에서는 `Is Actor Inside`와 `Get Current Sequence`를 쓸 수 있다.

## 4. 코드 변경

| 파일 | 내용 |
| --- | --- |
| `Objects/DestructibleCabinet.h/.cpp` (신규) | 캐비넷 클래스 |
| `Objects/DestructibleCabinetTests.cpp` (신규) | 자동화 테스트 `FPS.Cabinet` |
| `PlayerMovementComponent.h/.cpp`, `PlayerMovementExternal.cpp` | 스크립트 이동 API 추가 |

인벤토리와 `PlayerMovementCollision.cpp`는 수정하지 않았다.

손 모션을 추가하면서 바꾼 파일이다. ABP와 다른 에셋은 바꾸지 않았다.

| 파일 | 내용 |
| --- | --- |
| `DestructibleCabinet.h/.cpp` | 손잡이 두 개, 잡는 단계 `ReachToOpen`과 `ReachToClose`, 문을 따라 움직이는 플레이어 |
| `DestructibleDoor.h/.cpp` | 문 속도를 자식이 바꿀 수 있게 `GetDoorInterpSpeed()`로 분리. 일반 문의 동작은 같다 |
| `PickupMotionComponent`, `PickupMotionSettings` | `HoldHandle()`, `ReleaseHandle()`, `IsHandleGripped()`와 손잡이 자세 |
| `PlayerCharacterAnimInstance` | `UpdatePickupPose()`가 손잡이 자세도 계산한다 |

문의 구멍을 추가하면서 바꾼 파일이다.

| 파일 | 내용 |
| --- | --- |
| `DestructibleCabinet.h/.cpp` | `UpperVentHeight`, `LowerVentHeight`, `SetVentHeights()`, `PlaceVents()` |
| `DestructibleCabinetTests.cpp` | `FPS.Cabinet.VentHeight` 추가 |
| `Content/Fab/Furniture/SM_Furn_SteelLocker_DoorL_Vent` (신규) | 구멍 뚫린 문. 소켓 `VentUpper`, `VentLower`가 구멍의 원래 높이를 나타낸다 |
| `BP_DestructibleCabinet` | 새 문으로 교체하고 몸체, 문, 회전축의 배치를 조정 |
| `Content/Fab/Furniture/Materials/M_Furn_LockerDoorVent`, `MI_Furn_LockerDoorVent` (신규) | 구멍을 옮기는 머티리얼. `M_Furn_Master`의 복사본이다 |
| `Tools/Furniture/make_locker_door_vent.py` (신규) | 위 메시와 머티리얼을 만드는 스크립트 |

`PlaceVents()`는 두 소켓이 있는 문에서만 동작한다. 다른 문 메시를 쓰는 캐비넷에는 영향이 없다.

### 스크립트 이동

플레이어는 커스텀 이동 컴포넌트를 쓰므로, 외부 액터가 플레이어를 옮기는 동안 중력과 입력 이동을 멈출 방법이 필요했다.

- `BeginScriptedMovement(Driver)` / `EndScriptedMovement(Driver)`: 이동 시뮬레이션을 멈추고 위치 제어권을 Driver에 맡긴다. 지상 이동 상태에서만 시작된다.
- 이 동안 `IsGameplayActionBlocked()`가 true가 되어 기존 경로 그대로 무기, 아이템, 기울이기 입력이 막힌다. 사망과 다운만 따로 보려면 새 함수 `IsIncapacitated()`를 쓴다.
- 폭발 등의 외부 충격은 무시한다.
- `ResetMovementRuntime()`(텔레포트, 로드, 빙의 해제)은 제어권을 자동으로 회수한다. 캐비넷은 이를 감지해 동작을 취소한다.
- 측정된 속도는 계속 갱신하므로 발소리와 카메라 흔들림이 걷는 속도에 맞춰 나올 수 있다.

### 알아 둘 점

- 안/밖은 저장된 상태가 아니라 플레이어의 위치로 판정한다. 안에서 저장하고 불러와도 그대로 나올 수 있다.
- 방(Room)의 비상 잠금은 무시한다. 잠기면 안에 있는 플레이어가 갇히기 때문이다.
- 체력은 액터에 하나뿐이라 몸체를 쏴도 문의 체력이 줄어든다.
- 적은 닫힌 문에 시야가 막히면 플레이어를 보지 못한다. 문을 부수는 AI 규칙은 일반 문과 같다. 숨은 플레이어를 위한 별도 AI 로직은 추가하지 않았다.
- 문짝은 하나만 지원한다.

## 5. 검증

- `FPS_BoranagaJinEditor` Win64 Development 빌드 성공
- Win64 Shipping 빌드 성공 (프로젝트 사본에서 확인)
- `FPS.Cabinet` 4개 통과. 전체 `FPS` 50개 중 49개 통과. 실패한 `FPS.Audio.UI.Assets`는 UI 사운드가 지정되지 않아 이전부터 실패하던 테스트다. 실제 플레이어 Blueprint와 상자로 만든 캐비넷으로 다음을 확인했다.
  - 들어가기, 안에서 이동, 닫힌 문에 막힘, 나오기, 다시 들어가기 가능
  - 뒤쪽, 막힌 경로, 속이 찬 몸체에서는 거부
  - 문 파괴, 텔레포트, 캐비넷 제거 시 조작 복구. 문을 잡고 있을 때도 손을 놓는다
  - 손이 쥐기 전에는 문이 움직이지 않고, 문이 멈출 때까지 손이 잡고 있다 (뒷걸음과 앞걸음 나오기 모두)
  - 손 모션을 끄면 예전처럼 문이 바로 열린다
- 실제 `BP_DestructibleCabinet`으로 여섯 가지 손 상태에서 들어가고 나오며, 0.12초 간격으로 손바닥과 잡는 지점의 거리를 쟀다. 손전등, 투척 무기, 맨손은 0.3cm 이내, 소총과 권총은 최대 4cm였다. 왼손에 손전등이 있으면 손가락으로 쥐지 않고 대기만 하므로 이 값으로 판단하지 않았다.
- 들어가기는 약 7초, 나오기는 약 6초 걸린다 (2m 앞에서 시작할 때).

### 문의 구멍 (2026-12-25)

- 프로젝트 사본에서 Editor 빌드 성공, `FPS.Cabinet` 5개 모두 통과. `VentHeight`는 지정한 높이, 문을 벗어난 값, 서로 겹치는 값을 확인한다.
- 정지 화면으로 확인한 것: 원본과 같은 칠 무늬, 높이를 옮겨도 무늬가 늘어나지 않음, 안에서 구멍으로 밖의 물체가 보임.

### PIE에서 확인할 것

- [ ] 문이 열리고 닫힐 때 플레이어 몸을 지나가는 것이 거슬리지 않는지. 이전 배치에도 있던 현상이며, `OutsidePoint`의 X를 120에서 180으로 옮기면 나올 때는 거의 사라지고 들어갈 때는 줄어든다
- [ ] 안에서 구멍으로 밖이 충분히 보이는지, 높이가 알맞은지 (`Upper Vent Height`)
- [ ] 실제 메시로 들어가고 나올 때 카메라가 문이나 벽을 뚫고 보이지 않는지
- [ ] 손을 뻗고 쥐는 동작이 자연스러운지 (`HandleReachTime`, `HandleGripTime`)
- [ ] 전체 시간이 길게 느껴지지 않는지 (`Door Ramp Time`, `Sequence Move Speed`)
- [ ] 안에서 문을 닫을 때 소총 총구가 문을 뚫는 것이 거슬리지 않는지 (밖에서 본 정지 화면에서는 뚫고 나온다)
- [ ] 안내 문구가 안과 밖에서 모두 보이는지
- [ ] 이동, 회전, 문 속도의 느낌
- [ ] 앉은 상태로 들어가고 나오기
- [ ] 안에 있는 상태로 저장하고 불러오기
- [ ] 적이 닫힌 캐비넷 안의 플레이어를 보지 못하는지
