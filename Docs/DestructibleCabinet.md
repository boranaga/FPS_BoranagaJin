# 캐비넷 (`ADestructibleCabinet`)

`ADestructibleDoor`를 상속한 캐비넷이다. 플레이어가 상호작용 버튼 한 번으로 안에 들어가고, 다시 한 번으로 나온다.

C++ 구현과 자동화 테스트까지 끝났다. **캐비넷 메시를 넣은 Blueprint는 아직 없으므로 2장의 순서대로 만들어야 하며, 실제 플레이(PIE) 확인도 남아 있다.**

## 1. 동작

| 단계 | 들어가기 | 나오기 (역순) |
| --- | --- | --- |
| 1 | 문이 열리는 동안 `OutsidePoint`로 이동하며 캐비넷을 바라본다 | 문이 열리는 동안 `InsidePoint`로 이동하며 문을 바라본다 |
| 2 | `InsidePoint`로 걸어 들어간다 | 안쪽으로 돌아선다 |
| 3 | 문 쪽으로 돌아선다 | 뒷걸음으로 `OutsidePoint`까지 나온다 |
| 4 | 문이 닫히면 조작이 돌아온다 | 문이 닫히면 조작이 돌아온다 |

- 동작 중에는 이동, 시점, 무기와 아이템 입력이 막힌다. 장전 중이었다면 장전이 취소된다.
- 들어간 뒤에는 일반 이동 상태이므로 캐비넷 안에서 걷기, 앉기, 시점 회전이 자유롭다. 닫힌 문과 몸체의 콜리전이 플레이어를 막는다.
- 안에서는 문 쪽(좌우 60도 이내)을 볼 때만 "나오기"가 뜬다. 다른 방향을 볼 때는 캐비넷 안의 아이템을 주울 수 있다.

나오기는 요청대로 들어가기의 정확한 역순이라 **뒷걸음으로 나오고, 끝나면 캐비넷을 바라본다.** 문을 본 채 앞으로 걸어 나오게 하려면 `Back Out On Exit`을 끈다.

### 들어갈 수 없는 경우

- 플레이어가 캐비넷의 옆이나 뒤에 있을 때 (벽을 통과하게 되므로 안내도 뜨지 않는다)
- 공중, 슬라이드, 다운, 사망 상태일 때
- 플레이어와 `OutsidePoint`, `InsidePoint` 사이를 적이나 물체가 막고 있을 때
- `InsidePoint`에 플레이어 캡슐이 들어갈 공간이 없을 때 (로그에 `LogCabinet` 경고가 남는다)
- 문이 부서졌을 때. 이때는 상호작용 없이 걸어서 드나든다

### 도중에 끊기는 경우

| 상황 | 결과 |
| --- | --- |
| 문이 부서짐 | 문 없이 남은 동작을 끝까지 진행한다 |
| 문이 열리는 사이에 길이 막힘 | 이동하지 않고 문만 닫는다 |
| 플레이어 사망, 다운, 텔레포트, 로드 | 동작을 즉시 취소하고 조작을 돌려준다 |

## 2. Blueprint 만들기

1. `DestructibleCabinet`을 부모로 Blueprint를 만든다. 액터 원점은 **문턱 중앙의 바닥**, `+X`는 **캐비넷 바깥(정면)** 이다.
2. `CabinetMesh`에 문을 뺀 몸체 메시를 넣는다.
3. `DoorPivot`을 경첩 위치로 옮기고 `IntactMesh`에 문 메시를 넣는다. `Open Angle`은 바깥쪽으로 열리는 부호로 정한다. 부서진 메시 설정은 기존 문과 같다.
4. `InsidePoint`와 `OutsidePoint`를 발 위치에 놓는다. 화살표 방향은 쓰지 않는다.
   - `InsidePoint`: 서 있는 캡슐이 벽과 닫힌 문에 닿지 않는 곳
   - `OutsidePoint`: 문이 열리는 반경 밖. 문 너비 + 플레이어 반지름(40cm) 이상을 권장한다
5. `InteriorVolume`을 내부 공간에 맞춘다. 안에 있는지 판정하는 데만 쓰며, `OutsidePoint`가 포함되면 안 된다.
6. `InteractionVolume`을 문 크기에, `DefaultDoorInteractionPoint`를 안내 문구가 뜰 위치(문 가운데)에 맞춘다.

**몸체 콜리전은 속이 비어 있어야 한다.** 자동 생성된 박스나 convex 콜리전은 내부를 채우므로 들어갈 수 없다. Static Mesh에 벽마다 박스 콜리전을 만들거나, Collision Complexity를 `Use Complex Collision As Simple`로 바꾼다.

플레이어 캡슐은 지름 80cm, 높이 180cm(C++ 기본값)이다. 안에서 움직이려면 내부가 한 변 100cm 이상이어야 한다. 낮은 캐비넷은 앉은 상태로 들어갈 수 있다.

## 3. 설정값

| 프로퍼티 | 기본값 | 설명 |
| --- | --- | --- |
| `Sequence Move Speed` | 180 cm/s | 자동으로 걷는 속도 |
| `Sequence Turn Speed` | 240 도/초 | 자동으로 도는 속도 |
| `Back Out On Exit` | 켜짐 | 켜면 뒷걸음으로, 끄면 앞으로 걸어 나온다 |
| `Exit View Half Angle` | 60도 | 안에서 나오기가 가능한 시선 각도 |
| `Enter/Exit Interaction Text` | 들어가기 / 나오기 | 안내 문구 |
| `Open/Close Interp Speed` (부모) | 4 | 문 속도. 전체 동작 시간에 가장 크게 영향을 준다 |

Blueprint나 AI에서는 `Is Actor Inside`와 `Get Current Sequence`를 쓸 수 있다.

## 4. 코드 변경

| 파일 | 내용 |
| --- | --- |
| `Objects/DestructibleCabinet.h/.cpp` (신규) | 캐비넷 클래스 |
| `Objects/DestructibleCabinetTests.cpp` (신규) | 자동화 테스트 `FPS.Cabinet` |
| `PlayerMovementComponent.h/.cpp`, `PlayerMovementExternal.cpp` | 스크립트 이동 API 추가 |

`ADestructibleDoor`, 인벤토리, `PlayerMovementCollision.cpp`는 수정하지 않았다.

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
- `FPS.Cabinet` 3개와 기존 `FPS.Inventory` 전체 통과. 실제 플레이어 Blueprint와 상자로 만든 캐비넷으로 다음을 확인했다.
  - 들어가기, 안에서 이동, 닫힌 문에 막힘, 나오기, 다시 들어가기 가능
  - 뒤쪽, 막힌 경로, 속이 찬 몸체에서는 거부
  - 문 파괴, 텔레포트, 캐비넷 제거 시 조작 복구

### PIE에서 확인할 것

- [ ] 실제 메시로 들어가고 나올 때 카메라가 문이나 벽을 뚫고 보이지 않는지
- [ ] 안내 문구가 안과 밖에서 모두 보이는지
- [ ] 이동, 회전, 문 속도의 느낌
- [ ] 앉은 상태로 들어가고 나오기
- [ ] 안에 있는 상태로 저장하고 불러오기
- [ ] 적이 닫힌 캐비넷 안의 플레이어를 보지 못하는지
