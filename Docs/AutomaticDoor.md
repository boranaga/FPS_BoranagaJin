# 자동문 (AAutomaticDoor)

작성일: 2026-12-29

## 1. 개요

플레이어나 Enemy가 센서 영역에 들어오면 열리고, 영역이 빈 뒤 일정 시간이 지나면 닫히는 문이다. `ADestructibleDoor`를 상속하므로 움직임, 사운드, 파괴, 저장, 비상 잠금은 기존 문과 같다. 상호작용 프롬프트와 조작 패널은 없다.

## 2. 자식 클래스로 만든 이유

| 기준 | 자식 클래스 (선택) | `ADestructibleDoor`에 옵션 추가 |
|---|---|---|
| 성능 | 센서 컴포넌트와 타이머를 자동문만 가진다 | 모든 문이 센서를 갖거나, 옵션에 따라 실행 중에 만들고 지워야 한다 |
| 다른 문에 주는 영향 | 없다 | 같은 부모를 쓰는 `ExitDoor`, `ElevatorLandingDoor`, `DestructibleCabinet`에도 옵션이 생겨 각각 막아야 한다 |
| 범용성 | 여는 방향, 회전, 메시, 사운드는 부모 설정을 그대로 쓴다. 기존 문 BP는 부모 클래스만 바꾸면 자동문이 된다 | 레벨에 놓은 문의 디테일에서 바로 바꿀 수 있다 |
| 유지보수 | 자동문 규칙이 한 파일에 모인다 | 프롬프트, 패널, 센서의 조합마다 예외 처리가 필요하다 |

옵션 방식의 장점은 이미 배치한 문을 그 자리에서 바꾸는 것뿐이다. 이것은 에디터의 `Replace Selected Actors With`로 대신할 수 있다.

## 3. 사용 방법

1. `/Game/BORANAGA/Objects/Door`의 `BP_AutomaticDoor_Slide` 또는 `BP_AutomaticDoor_Upside`를 레벨에 놓는다. 기존 `BP_DestructibleDoor_Slide`, `_Upside`와 메시, 움직임, 사운드가 같다.
2. 이미 놓은 문을 바꾸려면 문을 선택하고 콘텐츠 브라우저에서 자동문 BP를 선택한 뒤, 문을 우클릭해 `Replace Selected Actors With`를 고른다. 바꾼 뒤에는 그 문을 참조하던 `ARoom`의 `Doors`를 확인한다.
3. 다른 모양의 문은 기존 문 BP를 복제하고 `File > Reparent Blueprint`에서 `AutomaticDoor`를 고른다.

| 속성 (`Door\|Sensor`) | 기본값 | 설명 |
|---|---|---|
| `AutoCloseDelay` | 2초 | 센서 영역이 빈 뒤 닫히기 시작할 때까지의 시간 |
| `SensorDistance` | 250cm | 문의 앞뒤로 감지하는 거리. 문의 스케일과 관계없이 cm 단위다 |
| `SensorSideMargin` | 30cm | 문의 양옆으로 더 감지하는 폭 |
| `bAutoFitSensor` | true | 문 메시 크기에 맞춰 센서 영역을 정한다. 끄면 `Sensor` 박스를 직접 놓는다 |
| `bSensorEnabled` | true | 끄면 문이 그 상태로 멈춘다. 실행 중에는 `SetSensorEnabled`로 바꾼다. 이때도 `OpenDoor`, `CloseDoor`는 동작한다 |

## 4. 동작

| 상황 | 동작 |
|---|---|
| 살아 있는 플레이어나 Enemy가 영역에 들어옴 | 바로 열린다 |
| 누군가 영역 안에 있음 | 계속 열려 있다. 닫히는 시간은 마지막 한 명이 나간 뒤부터 센다 |
| 닫히는 중에 다시 들어옴 | 끝까지 닫히지 않고 그 자리에서 다시 열린다 |
| 시체 | 감지하지 않는다 |
| 열린 채로 시작, 다른 코드가 엶, 열린 상태로 불러옴 | `AutoCloseDelay` 뒤에 닫힌다 |
| Room의 비상 폐쇄 (잠금 없음) | 영역에 사람이 있으면 닫지 않는다. 나가면 닫힌다 |
| Room의 비상 폐쇄 (`bPermanentlyLockEmergencyDoors`) | 닫히고 잠긴다. 더는 감지에 반응하지 않는다 |
| 파괴됨 | 움직이지 않는다 |

센서 박스는 캐릭터만 감지한다. 총알, 시야, 폭발, 불길은 센서 박스를 문으로 취급하지 않는다. 벽을 가려서 감지하지는 않으므로, 센서가 옆방까지 닿으면 `SensorSideMargin`이나 `SensorDistance`를 줄인다.

**성능:** 문은 겹침 이벤트로 깨어난다. 주변에 아무도 없고 닫혀 있으면 Tick과 타이머가 모두 꺼져 있다. 깨어 있는 동안에는 0.2초마다 이미 겹친 목록만 확인한다.

## 5. Enemy

- 닫힌 자동문 너머로도 경로를 찾고, 멈추지 않고 걸어가 통과한다. 자동문을 부수거나 패널을 찾으려 하지 않는다. 잠겼거나 센서가 꺼진 자동문은 일반 닫힌 문으로 본다.
- 플레이어가 문을 열면 그 소리를 듣는다. Enemy가 연 문과 저절로 닫히는 문의 소리에는 반응하지 않는다.

자세한 내용은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.20에 있다.

## 6. 구현

| 파일 | 내용 |
|---|---|
| `AutomaticDoor.h/.cpp` (신규) | 센서, 자동 닫힘, 비상 폐쇄 예외 |
| `DestructibleDoor.h/.cpp` | `IsAutomatic`, `OpensByItselfFor`, `CanReverseMovement` 추가. 기본값은 모두 false라 기존 문의 동작은 같다. `RequestEmergencyClosure`를 virtual로 바꿈 |
| `Tools/AutomaticDoor/make_automatic_doors.py` | BP 두 개를 만든 스크립트. 이미 있으면 건드리지 않는다 |
| `AutomaticDoorTests.cpp` | `FPS.Door.Automatic` 테스트 7개 |

## 7. 남은 점

- 에디터 PIE에서 감지 거리와 닫히는 시간의 느낌을 확인해야 한다.
- 센서 장치 모양의 메시는 없다. 필요하면 BP에 메시를 추가한다.
