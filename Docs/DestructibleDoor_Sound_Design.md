# 문 사운드 설계 (ADestructibleDoor)

- 작성일: 2026-12-27
- 상태: **1단계와 2단계 구현 완료 (2026-12-27). 실제 청취와 에디터 플레이 확인은 남아 있다.** 구현 결과와 설계에서 달라진 점은 §8에 있다. §2는 작업 전 상태의 기록이다.
- 근거: 프로젝트 C++ 코드, 문 블루프린트의 저장된 속성, UE 5.7 엔진 소스
- 관련 문서: [DestructibleDoor_ControlPanel.md](DestructibleDoor_ControlPanel.md), [EnemyAI_Design.md](EnemyAI_Design.md) §3.4, [SoundSystem_Analysis.md](SoundSystem_Analysis.md)

## 1. 요약

작업을 두 단계로 나눈다.

| 단계 | 내용 | 결과 |
|---|---|---|
| 1. 재생 | 열기, 닫기, 멈춤, 버튼, 파괴 소리 | 플레이어가 문소리를 듣는다 |
| 2. AI 청각 | 누가 문을 움직였는지 전달하고 소음을 보고 | Enemy가 문소리를 듣고 조사하러 온다 |

핵심 결정은 네 가지다.

1. 사운드는 문마다 바꿀 수 있도록 `ADestructibleDoor`의 속성으로 둔다.
2. 문에서 나는 사건은 `HandleDoorSoundEvent()` 한 곳을 거친다. 2단계의 소음 보고도 여기에 붙인다.
3. 들리는 소리와 AI 소음은 값을 따로 둔다. 사용자가 음량을 0으로 해도, 음원이 비어 있어도 Enemy는 같은 거리에서 듣는다.
4. 문소리는 Enemy에게 발소리와 같은 **일반 소리**로 보고한다. 기존 조사(Investigate) 흐름을 그대로 쓰므로 새 AI 상태가 필요 없다.

## 2. 현재 상태

### 2.1 문을 움직이는 경로

| 누가 | 경로 | 움직인 주체를 알 수 있는가 |
|---|---|---|
| 플레이어 (직접 상호작용) | `Interact_Implementation` → `ToggleDoor` | `Interactor` |
| 플레이어, Enemy (패널) | `Button->Press` → `ADoorControlPanel::HandlePressed` | `Presser` |
| Enemy (환경 행동) | `EnemyEnvironment::TryExecute` | `Requester` |
| 방 비상 폐쇄 | `ARoom` → `RequestEmergencyClosure` | 없음 |
| 엘리베이터 | `AElevatorLandingDoor::DriveByElevator` | 없음 |
| 캐비닛 | `ADestructibleCabinet::DriveDoor` | `SequencePlayer` |
| ExitDoor 잠금과 해제 | `SetLinkedActorsLocked` → `OpenDoor` / `CloseDoor` | 없음 |

모두 `ADestructibleDoor::SetDoorOpen(bool)`을 거친다. 이 함수는 주체를 받지 않으므로 지금은 문이 누가 자신을 움직였는지 모른다.

### 2.2 소리와 관련된 것

- 열기, 닫기, 멈춤, 버튼 소리를 재생하는 코드가 없다.
- 부모 `ADestructibleObject`에 `BreakSound`가 있지만 문 BP 4종(`Slide`, `Upside`, `Rotate`, `Rotate_Exit`)에서 비어 있다.
- `ESoundID::Door_Open`, `Door_Close`는 쓰는 코드가 없고 `GameSoundDataAsset`에도 등록되어 있지 않다.
- 문은 AI에 소음을 보고하지 않는다.

### 2.3 문이 움직이는 시간

문은 `VInterpTo` / `RInterpTo`로 움직여서 빠르게 출발하고 끝에서 느려진다. 남은 비율은 대략 `e^(-속도 × 시간)`이다. 기본 속도 4에서 360cm를 움직이는 `BP_DestructibleDoor_Slide`의 계산값은 다음과 같다.

| 시각 | 진행 | 남은 거리 |
|---|---|---|
| 0.25초 | 63% | 132cm |
| 0.75초 | 95% | 18cm |
| 0.98초 | 98% | 7cm |
| 약 1.6초 | 완료 (`FinishDoorMovement`) | 0.5cm 이내 |

완료 시점에 멈춤음을 내면 눈으로 보기에 다 멈춘 뒤 약 0.6초 늦게 들린다.

## 3. 1단계: 소리 재생

### 3.1 사건과 재생 시점

```cpp
enum class EDoorSoundEvent : uint8 { OpenStart, CloseStart, OpenStop, CloseStop };
```

| 사건 | 시점 | 위치 |
|---|---|---|
| OpenStart, CloseStart | `ADestructibleDoor::SetDoorOpen`에서 검사를 통과해 실제로 움직이기 시작할 때 | 문간 중심 |
| OpenStop, CloseStop | 진행률이 `StopSoundProgress`(기본 0.98)를 넘을 때 한 번 | 문간 중심 |
| 버튼 | `ADoorControlPanel::HandlePressed` | 누른 버튼 |
| 파괴 | 기존 `BreakSound` | 맞은 위치 (기존과 같음) |

- 누를 수 없는 버튼은 `OnPressed`가 호출되지 않으므로 소리가 나지 않는다.
- 진행률은 `1 - 남은 거리 / 전체 거리`다. 회전문은 각도로 계산한다. 자세로 계산하므로 속도를 직접 조절하는 캐비닛에서도 맞는다.
- 프레임이 낮아 0.98을 건너뛰고 완료되면 `FinishDoorMovement`에서 재생한다.
- 열림과 닫힘은 이동 중에 뒤집을 수 없으므로(`SetDoorOpen`이 무시함) 소리가 서로 끊는 경우는 없다.

**이동 루프음은 넣지 않는다.** 눈에 보이는 움직임이 약 1초여서, 모터와 미끄러지는 소리까지 담은 1초 안팎의 시작음 하나로 충분하다. 나중에 몇 초씩 움직이는 문이 생기면 그때 추가한다.

### 3.2 추가할 속성

`ADestructibleDoor`, 카테고리 `Door|Sound`:

| 속성 | 기본값 | 설명 |
|---|---|---|
| `OpenSound` | 없음 | 열리기 시작할 때 |
| `CloseSound` | 없음 | 닫히기 시작할 때 |
| `OpenStopSound` | 없음 | 끝까지 열렸을 때 |
| `CloseStopSound` | 없음 | 완전히 닫혔을 때 |
| `StopSoundProgress` | 0.98 | 멈춤음을 내는 진행률 (0.5~1.0) |
| `DoorSoundAttenuation` | 없음 | 거리 감쇠와 벽 뒤 먹먹함 |
| `DoorSoundConcurrency` | 없음 | 동시 재생 제한 |

`ADoorControlPanel`, 카테고리 `Door Panel|Sound`: `ButtonSound`, `ButtonSoundAttenuation`.

음원이 비어 있으면 조용히 넘어간다. 음높이와 음량 변화는 Sound Cue나 MetaSound 안에서 만든다.

`ESoundID` 대신 속성을 쓰는 이유는 ID가 게임 전체에서 소리 하나를 가리키기 때문이다. 슬라이드 문, 회전문, 캐비닛, 출구 문이 서로 다른 소리를 내려면 ID를 문 종류마다 늘려야 한다. 엘리베이터와 로커도 같은 속성 방식이다. 이미 있는 `Door_Open`, `Door_Close`는 저장된 값의 순서가 밀리지 않도록 지우지 않는다.

### 3.3 재생 방법

```cpp
void ADestructibleDoor::HandleDoorSoundEvent(EDoorSoundEvent Event)
{
	PlayDoorSound(Event);
	// 2단계: ReportDoorNoise(Event);
}
```

- **붙이는 곳**: `SceneRoot`에 `SpawnSoundAttached`로 붙이고, 닫힌 문 메시의 중심을 상대 위치로 준다. 문짝(`DoorPivot`)에 붙이면 위로 360cm 올라가는 문의 소리가 천장으로 따라간다.
- **`PlaySoundAtLocation`을 쓰지 않는 이유**: 엔진의 가림(occlusion) 검사는 소리의 소유 액터만 무시한다. 붙여서 재생하면 소유자가 문이 되지만, 위치로만 재생하면 소유자가 없어 닫힌 문짝이 자기 소리를 가린다.
- **패널 버튼**: 같은 이유로 버튼 컴포넌트에 붙인다.
- **중단**: 시작음의 `UAudioComponent`를 보관했다가, 이동 중 파괴되거나 세이브를 불러오면 짧게 페이드아웃한다. 멈춤음 예약도 함께 취소한다.

### 3.4 소리가 나면 안 되는 경우

| 상황 | 처리 |
|---|---|
| 레벨 시작 시 `bStartsOpen` 자세 적용 | `SetDoorOpen`을 거치지 않으므로 그대로 조용하다 |
| 세이브 불러오기 | `OnAfterLoad`는 자세만 복원한다. 이동 중에 저장된 문은 마저 움직이되, 시작음과 멈춤음은 내지 않는다 |
| 이미 닫힌 문의 비상 잠금 | 움직이지 않으므로 조용하다 |
| 파괴된 문 복구 | 재생하지 않는다 |

예외가 하나 있다. 문 자세가 없는 예전 세이브를 불러오면 `AExitDoor::OnAfterLoad`가 `OpenDoor()`나 `CloseDoor()`를 부른다. 이 호출 동안만 재생을 막는 플래그를 켠다.

### 3.5 파생 클래스

| 클래스 | 설정 |
|---|---|
| `AElevatorLandingDoor` | 음원을 비워 둔다. 엘리베이터의 `CabDoorSound`가 함께 재생되므로 넣으면 겹친다. 층마다 다른 소리가 필요할 때만 채운다 |
| `ADestructibleCabinet` | 철제 가구용 음원. 플레이어가 안에 숨으므로 슬라이드 문보다 작게 |
| `AExitDoor` | 더 크고 무거운 전용 음원. 잠금 해제로 열릴 때도 재생된다 |

### 3.6 필요한 에셋

| 에셋 | 요구 사항 |
|---|---|
| 슬라이드 문 열기, 닫기 | 각 1.0초 안팎, 모노. 앞부분이 가장 강해야 문의 빠른 출발과 맞는다 |
| 슬라이드 문 멈춤 (열림, 닫힘) | 0.2~0.4초 금속 충돌음. 닫힘이 더 무겁게 |
| 패널 버튼 | 0.1~0.2초 |
| 문 파괴 | 금속이 찢어지거나 무너지는 소리 |
| `SA_Door` | 거리 감쇠와 가림 사용. `SA_EnemyFootstep`을 출발점으로 삼는다 |
| `SCon_Door` | 비상 폐쇄로 여러 문이 함께 닫힐 때를 대비해 동시 재생 수를 제한. 8개에서 시작 |

프로젝트에는 SF 슬라이드 문에 맞는 전용 음원이 파일 이름으로는 보이지 않는다. 임시로 쓸 만한 후보는 가구용 `S_Furn_LockerOpen` / `Close` 계열(회전문, 캐비닛)과 `Defense_Metal_2~5`(멈춤, 파괴)이며, 들어 보고 골라야 한다. SoundClass를 지정하지 않으면 프로젝트 기본값 `SC_SFX`로 처리되어 효과음 볼륨을 따른다.

## 4. 2단계: Enemy가 문소리에 반응

### 4.1 흐름

```mermaid
flowchart LR
    P[플레이어 상호작용, 패널] --> B[SetDoorOpenBy<br/>주체 전달]
    E[Enemy 패널, 환경 행동] --> B
    A[비상 폐쇄, 엘리베이터] --> S[SetDoorOpen]
    B --> S
    S --> H[HandleDoorSoundEvent]
    H --> PS[PlayDoorSound<br/>플레이어가 들음]
    H --> N[ReportDoorNoise<br/>태그 Door]
    N --> AI[HandleHearingStimulus<br/>기존 일반 소리 분기]
    AI --> I[Investigate 또는 전략 재평가]
```

### 4.2 움직인 주체 전달

```cpp
/** Moves the door and remembers who did it, for AI hearing. */
void SetDoorOpenBy(bool bOpen, AActor* InInstigator);
```

이 함수는 `TGuardValue`로 `DoorInstigator`를 잠시 설정하고 기존 `SetDoorOpen(bOpen)`을 부른다. 가상 함수 `SetDoorOpen`의 인자를 바꾸지 않으므로 이를 재정의한 `AExitDoor`, `AElevatorLandingDoor`, `ADestructibleCabinet`과 기존 블루프린트 호출이 그대로 동작한다.

바꿀 호출부:

| 위치 | 넘길 주체 |
|---|---|
| `ADestructibleDoor::Interact_Implementation` | `Interactor` |
| `AExitDoor::Interact_Implementation` (해제 후 수동 개폐) | `Interactor` |
| `ADoorControlPanel::HandlePressed` | `Presser` |
| `EnemyEnvironment::TryExecute` | `Requester` |
| `ADestructibleCabinet::DriveDoor` | `SequencePlayer` |

### 4.3 소음 보고 규칙

`ReportDoorNoise`는 `UAISense_Hearing::ReportNoiseEvent`를 태그 `Door`로 한 번 부른다.

| 항목 | 결정 | 이유 |
|---|---|---|
| 보고 시점 | 시작(OpenStart, CloseStart)만 | 멈춤까지 보고하면 문 한 번에 조사 목표가 두 번 갱신된다 |
| 주체가 플레이어 | 보고한다 | 이 기능의 목적이다 |
| 주체가 Enemy | 보고하되 기존 필터가 거른다 | 자기 소리 제외와 `Enemy` 태그 검사가 이미 있다. Enemy끼리 듣게 하려면 `bIgnoreEnemyGeneratedNoise`만 바꾸면 된다 |
| 주체가 없음 (비상 폐쇄, 엘리베이터 등) | 보고하지 않는다 | 플레이어가 있다는 단서가 아니다. 비상 폐쇄 때 Enemy가 빈 문으로 몰리는 것도 막는다 |
| 파괴 | 보고하지 않는다 | 탄환 착탄과 폭발물 작동은 이미 전투 소음으로 보고된다 |
| 월드 | 게임 월드의 서버에서만 | 기존 전투 소음과 같은 규칙 |

주체를 비워 둔 채 보고하면 엔진이 소리를 버린다. AI Perception은 자극을 발생 액터별로 저장하고, 액터가 없으면 처리를 건너뛰기 때문이다. 나중에 주체 없는 문소리도 들려주려면 문 자신을 주체로 넘긴다.

**전투 소음(`CN_`)으로 만들지 않는 이유**: 전투 소음은 총성 추정, 회피, 문 부수기 허용으로 이어진다. 문 여닫는 소리에는 지나친 반응이다. 일반 소리로 보고하면 Enemy는 길을 막은 문을 패널로 열 수는 있어도, 그 소리만으로 문을 부수지는 않는다.

### 4.4 소음 위치

소음은 재생 위치(문 중심)가 아니라 **문간의 바닥 중앙**에서 보고한다.

`FindGroundNavLocation`은 들은 위치에서 300cm 위부터 아래로 바닥을 찾는다. 문 중심은 바닥에서 1~2m 위라서 시작점이 천장을 넘어 위층 바닥을 잡을 수 있다. 여러 층으로 된 맵에서 특히 위험하다. 발소리처럼 바닥 높이에서 보고하면 이 위험이 발소리와 같은 수준으로 줄어든다.

위치에 오차를 더하지 않는다. 문은 고정된 물체이므로 정확한 위치를 아는 것이 자연스럽고, 문을 연 플레이어가 어느 쪽에 있는지는 드러나지 않는다.

### 4.5 추가할 속성과 시작값

카테고리 `Door|Enemy AI`:

| 속성 | 시작값 | 설명 |
|---|---|---|
| `bReportDoorNoise` | true | 이 문의 소음 보고 여부 |
| `OpenNoiseLoudness` | 1.0 | 거리에 곱하는 배율 |
| `CloseNoiseLoudness` | 1.2 | 닫는 소리가 조금 더 멀리 간다 |
| `DoorNoiseRange` | 1200cm | 기준 거리 |

감지 거리는 `min(HearingRange, DoorNoiseRange) × Loudness`다. 시작값이면 열기 12m, 닫기 14.4m로 걷기(10m)와 달리기(16m) 사이다. 조정이 필요한 임시값이다. 캐비닛은 4~5m로 낮춰야 숨는 순간 들키지 않는다.

### 4.6 예상 반응

기존 일반 소리 규칙(EnemyAI_Design.md §3.4.4)을 그대로 따른다.

| Enemy 상태 | 반응 |
|---|---|
| Idle, Patrol, TrackBlood, Search | 문으로 조사하러 간다 |
| Investigate | 목표를 문으로 바꾼다 |
| Observe, Stalk, AmbushWait 등 전략 상태 | 상태를 유지하고 전략을 다시 평가한다 |
| Chase, Attack, BreachDoor, EvadeImpact, Flee, Hide, Recover | 무시한다 |
| 플레이어를 보고 있거나 본 지 3초 이내 | 무시한다 |

단서는 Hearing Evidence로도 남아 이후 수색할 방을 고르는 데 쓰인다. 문은 두 방의 경계에 있으므로 플레이어가 없는 쪽 방의 확률이 오를 수도 있다. 이는 소리만 들은 Enemy의 착각으로 받아들인다.

### 4.7 함께 처리할 기존 AI 한계

EnemyAI_Design.md §3.4.7에 이미 기록된 항목이다. 문소리가 추가되면 더 자주 드러난다.

| 항목 | 문소리에 미치는 영향 | 제안 |
|---|---|---|
| #1 조사 지점에서 대기하는 1초 동안 들은 일반 소리를 놓친다 | 발소리를 따라온 Enemy가 바로 옆 문소리를 무시한다 | **2단계에 포함해 수정** |
| #5 일반 소리는 벽을 반영하지 않는다 | 벽과 층을 넘어 12m 안이면 모두 듣는다 | 우선 거리로 조절하고, 심하면 별도 작업으로 가청도 계산을 적용 |

사이렌, 유리창, 발전기 소음(#6의 나머지)은 이 작업에 넣지 않는다.

## 5. 검증 계획

`PlayDoorSound`와 `ReportDoorNoise`를 `protected virtual`로 두고, 테스트용 자식 문이 호출을 기록하게 한다. 실제 음원이나 오디오 장치가 없어도 시점과 횟수를 확인할 수 있다.

**1단계 자동 테스트 `FPS.Door.Sound.*`**

- 열기와 닫기에서 시작음과 멈춤음이 각각 한 번씩 난다 (슬라이드, 회전)
- 이동 중이거나 같은 상태를 다시 요청하면 추가로 나지 않는다
- 멈춤음은 완료보다 먼저 나고, 낮은 프레임에서도 빠지지 않는다
- 이동 중 파괴되면 시작음이 멈추고 멈춤음이 나지 않는다
- 시작 자세 적용과 세이브 불러오기에서는 나지 않는다

**2단계 자동 테스트 `FPS.EnemyAI.Hearing.Door*`**

- 플레이어가 연 문소리로 Patrol → Investigate 전환, 목표는 문 위치
- Enemy가 연 문, 비상 폐쇄는 반응 없음
- 감지 거리 밖, Chase 중에는 반응 없음
- 음원이 비어 있어도 소음은 보고됨
- 조사 대기 중에 들은 문소리로 다시 이동 (#1 수정 확인)
- 닫힌 문에서 바닥 위치가 같은 층의 NavMesh로 정해짐

**직접 확인할 것**: 문의 움직임과 소리의 맞물림, 벽 너머 먹먹함, 비상 폐쇄 때 전체 음량, Enemy가 오는 거리의 체감.

> 참고: 기존 패널 테스트 `DoorControlPanelTests.cpp`는 파일 전체가 주석 처리되어 있어 `FPS.Door` 테스트가 지금은 실행되지 않는다. 1단계에서 문 코드를 고치기 전에 되살려 기준으로 삼는 것이 좋다. 주석 처리한 이유를 먼저 확인해야 한다.

## 6. 작업 순서와 바꿀 파일

| 순서 | 작업 | 파일 |
|---|---|---|
| 1-1 | 사운드 속성, 사건 함수, 멈춤 시점 | `DestructibleDoor.h/.cpp` |
| 1-2 | 예전 세이브 예외 처리 | `ExitDoor.cpp` |
| 1-3 | 버튼음 | `DoorControlPanel.h/.cpp` |
| 1-4 | 자동 테스트 | `DoorSoundTests.cpp` (새 파일) |
| 1-5 | 음원, `SA_Door`, `SCon_Door` 제작과 문 BP 지정 | `Content/BORANAGA/Sound/Door` (새 폴더), 문 BP |
| 1-6 | 청취와 조정 | - |
| 2-1 | 주체 전달 `SetDoorOpenBy`와 호출부 | 문, 패널, ExitDoor, 캐비닛, `EnemyEnvironmentAdapter.cpp` |
| 2-2 | 소음 보고와 속성 | `DestructibleDoor.h/.cpp` |
| 2-3 | 조사 대기 중 소리를 놓치는 문제 수정 | `EnemyStateMachineComponent.cpp` |
| 2-4 | 자동 테스트와 `EnemyAI_Design.md` §3.4 갱신 | `EnemyDoorTests.cpp` 또는 새 파일 |

1단계는 숨소리 작업이 수정 중인 파일과 겹치지 않는다. 2-3은 지금 커밋되지 않은 변경이 있는 파일이므로 그 변경을 커밋한 뒤 시작한다.

## 7. 결정한 것

2026-12-27에 모두 제안대로 결정했다. 음원은 `/Game/BORANAGA/Sound/Door`에 준비된 것을 쓴다.

| # | 질문 | 결정 |
|---|---|---|
| D1 | 비상 폐쇄처럼 자동으로 움직인 문소리에도 Enemy가 반응할까? | 아니요. 플레이어가 움직인 문에만 반응 |
| D2 | 다른 Enemy가 연 문소리에 반응할까? | 아니요. 기존 규칙 유지 |
| D3 | 문소리를 듣는 거리 | 열기 12m, 닫기 14.4m로 시작해 플레이하며 조정 |
| D4 | 음원 | 직접 고른 음원이 가장 좋다. 없으면 임시 음원으로 먼저 구현 |

## 8. 구현 결과 (2026-12-27)

### 8.1 음원

`/Game/BORANAGA/Sound/Door`의 원본 3개는 모두 모터가 돌다가 금속 충돌로 끝나는 로봇 발소리다. 모터 부분은 문이 움직이는 소리로, 충돌 부분은 멈춤음으로 잘라 썼다. 원본은 바꾸지 않았다. 자른 음원은 모노이며 `Door/Clips`에 있다.

| 클립 | 길이 | 원본과 처리 |
|---|---|---|
| `SW_Door_Open` | 1.03초 | `017`의 모터. 저음을 줄이고 문의 속도에 맞춰 앞은 크게, 뒤는 작게 |
| `SW_Door_Close` | 1.03초 | `330678`의 모터. 같은 처리 |
| `SW_Door_OpenStop` | 0.39초 | `017`의 두 번째 충돌 |
| `SW_Door_CloseStop` | 0.65초 | `330678`의 낮은 충돌. 열림보다 무겁다 |
| `SW_Door_Break` | 1.15초 | `014`의 충돌과 뒤따르는 금속 떨림. 음높이를 낮춤 |
| `SW_Door_Button` | 0.10초 | `014`의 금속 떨림 하나 |

파형과 주파수를 분석해 자른 것이며 귀로 듣고 고른 것은 아니다. 다시 만들려면 `Tools/DoorSound`의 `make_door_sounds.py`, `import_door_sounds.py`를 차례로 쓴다. 두 번째 스크립트는 문 블루프린트의 사운드 설정을 덮어쓴다.

### 8.2 블루프린트 설정

| 블루프린트 | 음원 | 음높이 / 음량 | AI 거리 |
|---|---|---|---|
| `BP_DestructibleDoor_Slide`, `Upside`, `Rotate` | 위 클립 | 1.0 / 1.0 | 12m, 14.4m |
| `BP_DestructibleDoor_Rotate_Exit`, `BP_ExitDoor_1~4` | 같은 클립 | 0.85 / 1.2 (더 무겁게) | 같음 |
| `BP_DestructibleCabinet` | 로커의 `S_Furn_LockerOpen_v3`, `LockerClose_v3` | 1.0 / 0.7 | 4m, 4.8m |
| `BP_ElevatorLandingDoor` | 없음 (`CabDoorSound`와 겹치지 않게) | - | 주체가 없어 보고 안 함 |

`SA_Door`는 3m까지 최대 음량, 이후 30m에 걸쳐 줄어들고 벽 뒤에서 먹먹해진다. `SCon_Door`는 동시에 8개까지만 재생하고 먼 소리부터 멈춘다.

### 8.3 설계에서 달라진 점

- 음높이와 음량 변화를 Sound Cue 대신 문 속성(`DoorSoundVolume`, `DoorSoundPitch`, `DoorSoundPitchVariation`)으로 만들었다. 같은 음원을 문마다 다르게 쓸 수 있다.
- 테스트용 자식 문 대신 `OnDoorSoundEvent` 델리게이트로 사건을 기록한다.
- 캐비닛의 닫는 소리는 부딪치는 순간이 음원 시작 0.2초 뒤라서, 진행률 0.85에서 `CloseStopSound`로 재생한다.
- 파괴음은 부모 클래스가 감쇠 없이 재생하므로, 감쇠를 음원 자체에도 지정했다.
- 버튼음은 `ADoorControlPanel`의 기본값으로 지정했다.
- Enemy가 바닥에서 난 소리에 도착해도 도착으로 인정되지 않던 기존 문제를 함께 고쳤다(EnemyAI_Design.md §12.17).

### 8.4 확인한 것과 남은 것

- 자동화 테스트 `FPS.Door.Sound.*` 3개, `FPS.EnemyAI.Hearing.Door*` 2개를 추가했고 모두 통과한다. `FPS` 전체 126개 중 `FPS.Audio.UI.Assets`만 실패하며, UI 음원이 없어서 생기는 기존 문제다.
- 주석 처리된 `DoorControlPanelTests.cpp`는 임시로 되살려 실행했을 때 4개 모두 통과했다. 파일은 원래대로 두었다.
- 소리 없이 실행한 게임에서 슬라이드 문, 출구용 회전문, 캐비닛의 소리가 정한 시점에 재생되고, 이동 중 부서지면 끊기는 것을 확인했다.
- 남은 것: 실제로 들어 보고 음량과 음색 조정, 벽 너머와 비상 폐쇄 때의 소리, 플레이 중 Enemy가 오는 거리의 체감.
