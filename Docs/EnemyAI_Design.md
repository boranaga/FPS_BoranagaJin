# Enemy AI 설계서 — 지능형 크리쳐와 심리전

| 항목 | 내용 |
| --- | --- |
| 프로젝트 | Unreal Engine FPS (`FPS_BORANAGAJIN`) |
| 목표 엔진 | Unreal Engine 5.7 / C++ 중심 |
| 문서 버전 | 1.0 (설계 초안) |
| 작성일 | 2026-12-21 |
| 대상 | 우주선 내부의 고지능 괴물 크리쳐 Enemy AI |
| 권장 경로 | `Docs/EnemyAI_Design.md` |

> **핵심 목표:** 플레이어가 괴물을 관찰하고 대응 방법을 학습하는 동시에 괴물도 플레이어에게서 관찰한 정보를 학습하여 전략을 바꾸는 FPS 공포 게임. 괴물의 지능은 전지적 위치 추적이 아니라 불완전한 정보에 기반한 합리적 판단, 환경 활용, 행동의 다양성, 그리고 상호 기만으로 표현한다.

## 0. 문서 범위와 기존 시스템 확인

이 문서는 이전에 논의한 행동 패턴을 실제 개발 가능한 아키텍처, 데이터, State 전환, 알고리즘, 작업 단위 및 검증 기준으로 구체화한다. 실제 C++ 수정은 포함하지 않는다. 현재 작업 환경에는 원본 게임 저장소가 없으므로, 저장된 **2026-11-22 스냅샷**과 이후 대화에서 확인된 기능을 바탕으로 설계한다. 최신 소스의 함수명, 상태 전환, 에셋, 위치는 구현 Phase 0에서 대조해야 한다.

### 0.1. 확인한 기존 코드 (Library 스냅샷)

- `EnemyStateMachineComponent(20261122-082132).h`: `EEnemyStateType`, `SetState`, `EnterState`, `ExitState`, `UpdateState`, 기존 이동/방어/수색 로직, 시야 및 위치 기억, 혈흔 추적 관련 선언 확인.
- `EnemyStateMachineComponent(20261122-082139).cpp`: 초기부와 `ReloadSettingsFromDataTable()`의 설정 적용 방식 확인. 전체 CPP의 재분석은 수행하지 않았다.
- `EnemyStateMachineSettings(9).h`: `FEnemyStateMachineSettings : FTableRowBase`와 기존 State별 이동 속도, 기억 기간과 스태미나 관련 설정 확인.

### 0.2. 재사용할 기능

| 기존 기능 | 설계 방향 |
| --- | --- |
| `AEnemyBaseAIController`, Sight/Hearing | 실제로 획득한 자극을 정규화하여 AI 기억으로 전달. 기존 소리 위치 추정 존중 |
| `UEnemyStateMachineComponent` | 기존 전투·방어·이동 State의 실행 책임 유지. 상위 전략 결정 계층과 분리 |
| `Idle`, `Patrol`, `Investigate`, `TrackBlood` | 불확실한 단서를 조사하고 탐색·추적하는 기본 행동 |
| `Chase`, `Attack` | 시각 확인과 확인된 시야 기억 규칙 유지, 지그재그 및 피격 반응 유지 |
| `EvadeImpact`, `Flee`, `Hide`, `Recover`, `Dead` | 위협 대응, 실제 후퇴·은폐·회복·사망의 기존 기능 유지 |
| `BreachDoor` | 실제 이동 장애물 처리. 전략적 환경 조작과 분리 |
| `FEnemyStateMachineSettings` | 기존 이동과 실행 파라미터의 기준. 전략 및 학습 파라미터는 별도 설정 |
| `UEnemyLightSourceSubsystem`, 손전등, `ADestructibleLight`, `AGenerator` | 광원 단서, 조명 위험도와 은폐, 제한적 환경 상호작용 |
| `ABloodStainActor` 및 혈흔 시스템 | 관찰 가능한 추적 단서와 위치 믿음 갱신 |
| Room, Door, Window, GasPipe, Siren, 산소/가스 | 공간 그래프, 통행 변화, 위험도, 제한적 환경 행동 |
| Spherical/RectangularScanDetector, 홀로그램 | 탐지기 신호 인지 및 회피 (관찰 가능한 신호에 한정) |
| 사운드 시스템, `UEnemyAudioComponent` | Enemy 존재감, 공간적으로 일관된 단서, 행동 사운드 |
| SaveGameSubsystem | 안정적인 기억/학습 저장 및 복원 (후반 Phase) |

마지막 5개 시스템의 상세 API는 최신 코드에서 검증되지 않았다. 이 문서의 신규 이름·인터페이스·수치는 **설계 제안**이며 기존 코드에 이미 존재한다고 가정하지 않는다.

## 1. 디자인 원칙 및 요구사항

### 1.1. 공포의 구조

1. **불확실성:** 플레이어는 Enemy가 자신을 발견했는지, 은폐했는지, 포기했는지 확신하기 어렵다.
2. **예측과 반전:** 반복 행동에 일정한 패턴은 존재하지만, 관찰과 상황이 달라지면 전략도 달라진다.
3. **환경의 신뢰 변화:** 안전하다고 여긴 공간에 불안 요인이 생기지만, 모든 안전 수단을 무력화하지 않는다.
4. **상호 학습:** Enemy는 플레이어의 관찰 가능한 반응을 기록하고, 플레이어는 이를 역이용할 수 있다.
5. **호흡:** 관찰 → 압박 → 조우 → 이탈 → 안도 → 새로운 단서의 리듬을 유지한다.
6. **행동의 가시성:** 중요한 환경 변화와 공격에는 이해 가능한 단서 및 대응 시간이 존재한다.

### 1.2. 절대 규칙 (Invariant)

- Enemy는 플레이어 위치의 실시간 전역 접근, 벽 너머 카메라/조준 방향, 정확한 체력·탄약·인벤토리 조회를 전략 판단에 사용하지 않는다.
- Sight가 끊기면 라이브 Actor transform, Actor 기반 추적 요청, 지속 Focus를 중단한다. 기존 확정 기억의 위치 스냅샷 또는 추정 위치만 사용한다.
- 소리·빛·혈흔·환경 변화는 추정 단서이며 시각적으로 확인된 타겟 상태를 자동 부여하지 않는다.
- 공격은 실제 대상이 유효하고 실행 시점에 기존 거리/충돌/시야 및 공격 가능 조건을 만족해야 한다. 추정만으로 실제 대상을 지정하거나 공격 판정을 내지 않는다.
- 실제 사망은 되돌릴 수 없는 상태다. 죽은 척은 HP > 0인 별도 전략이며 사망과 혼용하지 않는다.
- 이동은 힘과 속도, NavMesh/충돌 제약을 준수하고, 기습을 위해 순간이동하거나 보이지 않는 위치로 스폰하지 않는다.
- 출구, 진행 필수 오브젝트, 안전 규칙은 Enemy의 환경 조작보다 우선한다. 진행 불능과 반복 강제 피해를 방지한다.
- 플레이어를 속이는 행동도 위치, 사운드, 물체 상호작용의 물리적·게임 내 근거를 갖는다. 무작위 점프스케어만으로 지능을 표현하지 않는다.

### 1.3. 범위 설정

- MVP: 단일 Enemy, 기존 지상 NavMesh 및 현재 맵, 관찰/추적/수색/매복/기만 중심.
- MVP 이후: 환경 조작, 탐지기 회피, 플레이어 모델, 다수 Enemy 협력, Horror Director.
- 천장/환풍구 이동, 음성 모방, 완전한 역학 학습은 별도 이동·오디오·에셋 비용이 발생하여 옵션으로 분리한다.
- 런타임 LLM, 강화학습 모델, 네트워크 연결을 필수 전제로 하지 않는다.

## 2. 시스템 아키텍처

### 2.1. 정보 흐름

```mermaid
flowchart TD
    P[Controller + 기존 감각 / 피격] --> E[Evidence Adapter]
    E --> M[Enemy Memory]
    E --> B[Observed Player Behavior]
    R[Room / 환경의 관찰된 정보] --> M
    M --> C[Decision Context Snapshot]
    B --> C
    V[자신의 HP / Stamina / 내부 상태] --> C
    D[Horror Director: 연출 예산] -.-> C
    C --> U[Utility 전략 평가]
    U --> O[Strategy Plan / Action Intent]
    O --> F[기존 State Machine + 신규 State]
    F --> A[Movement / Combat / Audio / Environment]
    A --> X[행동 결과 / 실패 이유]
    X --> M
    X --> U
    E --> H[긴급 전환 요청]
    H --> F
```

**계층별 책임:**

| 계층 | 권장 요소 | 역할/금지 |
| --- | --- | --- |
| 감각 | 기존 Controller + `FEnemyEvidence` 어댑터 | 감지한 사실 저장. 전략 직접 강제 금지 (긴급 및 레거시 경로 제외) |
| 인지 | `UEnemyMemoryComponent` | 단서/확정 기억/Room belief/환경 기억의 출처 및 만료 관리 |
| 학습 | `UEnemyBehaviorModelComponent` | 관찰한 플레이어 행위 빈도와 신뢰도. 숨겨진 런타임 정보 금지 |
| 전략 | `UEnemyDecisionComponent` | 가능한 전략 필터링, Utility 평가, 계획 생성/종료. 이동·공격 직접 실행 금지 |
| 실행 | 기존 `UEnemyStateMachineComponent` | State 진입/갱신/종료, 기존 보호 규칙, 요청 중재, 이동·공격·상호작용 |
| 공간 | `UEnemyTacticalSubsystem` (WorldSubsystem 후보) | 정적 공간/후보 위치/Room 연결, 비용 제한된 조회. 플레이어의 실제 위치를 저장하지 않음 |
| 환경 | `IEnemyTacticalInteractable` (신규 제안) | 객체의 허용 행동 조회와 실제 기존 API에 위임 |
| 연출 | `UHorrorDirectorSubsystem` (후순위 후보) | 공포 연출 예산/빈도 관리. AI에게 타겟 위치 전달 금지 |

### 2.2. 결정 구조: Strategy와 State의 분리

`State`는 현재 캐릭터가 **어떤 행동을 실행하고 있는지**, `Strategy`는 **왜 그 행동을 실행하는지**를 나타낸다. 예를 들어, 진짜 후퇴와 거짓 후퇴는 둘 다 이동/은폐가 필요하지만 HP 회복 여부와 다음 전환이 다르다.

| Strategy (`EEnemyStrategy`, 제안) | 사용하는 State / Action |
| --- | --- |
| Patrol | Idle / Patrol |
| Investigate | Investigate / TrackBlood / Search (신규) |
| Observe | Observe (신규) |
| Stalk | Stalk / Relocate (신규) / Observe |
| Ambush | Relocate / AmbushWait (신규) / Attack |
| DirectEngage | Chase / Attack / BreachDoor |
| Feint | Deceive (신규, 하위 Action: FeintApproach) / Relocate |
| FakeRetreat | Deceive (FakeRetreat) / Relocate / Observe 또는 AmbushWait |
| FeignDeath | Deceive (FeignDeath, 후순위) / Observe / Relocate |
| Reveal | Deceive (IntentionalExposure) / Relocate |
| ManipulateEnvironment | InteractEnvironment (신규) / Relocate |
| AvoidDetector | Relocate / Observe / InteractEnvironment (허용된 오브젝트만) |
| GenuineRetreat | Flee / Hide / Recover |

기존 `Hide`의 치료 직전 은폐 기능은 유지한다. 관찰/매복 중에 은폐하는 것을 모두 `Hide`로 처리하지 않으며, 거짓 후퇴는 `Flee → Recover`에 연결하지 않는다. `Dead`, `EvadeImpact`는 전략이 아니라 생명/긴급 실행 경로이다.

### 2.3. 전략·State 전환 개요

```mermaid
stateDiagram-v2
    [*] --> Idle
    Idle --> Patrol
    Patrol --> Investigate: 불확실한 단서
    Investigate --> TrackBlood: 관찰된 혈흔
    TrackBlood --> Search: 혈흔을 잃음
    Investigate --> Search: 단서 위치 비어 있음
    Search --> Patrol: 수색 예산 또는 기억 만료
    Patrol --> Observe: Sight 확인 + 전략 선택
    Investigate --> Observe: Sight 확인 + 전략 선택
    Search --> Observe: Sight 재확인
    Observe --> Stalk: 추적 적합
    Observe --> Relocate: 은폐/매복 위치 이동
    Stalk --> Observe: 위치 확보
    Stalk --> Relocate: 노출 또는 경로 변경
    Relocate --> AmbushWait: 유효한 매복 위치 도착
    Relocate --> Observe: 관찰 위치 도착
    AmbushWait --> Attack: 실제 타겟 확인 및 공격 가능
    AmbushWait --> Search: 대기 시간/믿음 만료
    Observe --> Chase: 직접 교전 선택
    Stalk --> Chase: 직접 교전 선택
    Chase --> Attack: 기존 공격 조건
    Attack --> Chase: 공격 종료 및 유효 타겟
    Chase --> Search: 확정 위치 기억까지 만료
    Observe --> Deceive: 기만 계획 채택
    Chase --> Deceive: 교전 중 기만 계획 채택
    Deceive --> Relocate: 행동 수행/후퇴
    Deceive --> Observe: 계획 종료
    Observe --> InteractEnvironment: 허용된 환경 행동
    InteractEnvironment --> Observe: 결과 확인
    Chase --> BreachDoor: 기존 장애물 처리
    BreachDoor --> Chase: 유효 목표로 복귀
    Flee --> Hide
    Hide --> Recover: 기존 회복 조건
    Recover --> Patrol: 복귀 전략 재평가
    EvadeImpact --> Search: 긴급 회피 후 재평가 예시
    Dead --> [*]
```

위 그림은 정상 경로 예시다. 모든 살아 있는 State에 다음 전역 중재 규칙이 적용되며, 종료 후 기존 전략을 무조건 복원하지 않는다.

| 우선순위 | 이벤트 / 전환 |
| --- | --- |
| P0 | 실제 사망/Destroy/레벨 정리 → 실행 종료 (사망이면 Dead) |
| P1 | 즉각적인 위험 및 기존 긴급 회피 조건 → EvadeImpact 또는 위험 이탈 |
| P2 | 실제 부상/생존 한계 → 기존 Flee/Hide/Recover 규칙 |
| P3 | 실행 불가능, 이동 실패, 타겟/예약 무효, 유효 시간 만료 → 취소 및 재평가 |
| P4 | 가까운 실제 위협, 기존 전투 정책상 필요한 강제 대응 → 확인된 타겟에 한정하여 Chase/Attack 또는 회피 |
| P5 | 현재 계획 완료 또는 전략 점수 기반 전환 |

P1~P4의 세부 순서는 Phase 0에서 최신 레거시 예외와 대조한다. 예를 들어 기존 근거리 직접 Chase 우선/회피 예외 및 피격 중 지그재그 규칙을 보존한다. 진행 중 공격이나 환경 상호작용의 비가역 커밋 구간은 원자적으로 처리하되 P0은 즉시 정리한다.

### 2.4. Action 계약과 실행 수명주기

```mermaid
sequenceDiagram
    participant C as AIController
    participant M as Memory
    participant D as Decision
    participant F as FSM
    participant A as Action / Actor
    C->>M: 감지된 자극(위치, 시간, 출처)
    D->>M: 일관된 Context 스냅샷
    D->>D: 후보 필터 → 점수 → 계획
    D->>F: SubmitIntent(PlanId, 목적, 기한)
    F->>F: 인터럽트 / 권한 / 유효성 검사
    F->>A: 실제 호출(이동·공격·상호작용)
    A-->>F: 완료 / 실패 / 취소
    F-->>D: ReportOutcome(PlanId, Result)
    D->>M: 관찰 가능한 결과와 실패 갱신
```

- 모든 계획에 단조 증가 `PlanId`, 시작 시각, 만료 시각, 목표 위치/객체 ID, 다음 행동, 결과(enum)를 포함한다.
- 각 FSM State는 `Enter → Update → Exit`에서 자신의 타이머, Move 요청 ID, 예약, 음향·애니메이션 상태를 관리한다.
- Move 완료 콜백/애니메이션 콜백은 `PlanId`와 요청 ID가 일치할 때만 처리한다. 지연 완료 이벤트가 새 계획을 바꾸지 않도록 한다.
- 이동 실패는 `Unreachable`, `Blocked`, `Interrupted`, `Timeout`, `InvalidGoal` 등으로 구분하고, 동일 목표에는 실패 Cooldown을 둔다.
- 전략과 FSM 양쪽에서 `MoveTo`를 호출하지 않는다. 이동 소유자는 오직 FSM 또는 기존 Controller의 실행 어댑터이다.
- 예외 발생 시 예약과 Focus를 해제하고, 기존 `Investigate/Patrol` 등 유효한 행동으로 복귀한다.

## 3. 감각·기억·불완전한 정보

### 3.1. Evidence 정의 (의사 코드)

```cpp
// UHT 매크로/모듈 API 표기 및 실제 enum 이름은 구현 시 프로젝트와 대조한다.
enum class EEnemyEvidenceKind : uint8 {
    SightConfirmed, SightLost, Hearing, LightCue, BloodTrace,
    EnvironmentalChange, DetectorCue, Damage, ClearSearch
};
struct FEnemyEvidence {
    uint64 EvidenceId = 0;
    EEnemyEvidenceKind Kind;
    FVector ObservedPosition = FVector::ZeroVector;
    FVector ObservedDirection = FVector::ZeroVector; // 관찰 가능한 경우만
    float Confidence = 0.f;       // [0,1], 단서 신뢰도
    float ErrorRadiusCm = 0.f;    // 위치 추정 오차
    double ObservedAt = 0.0;      // 게임 시각
    FName RoomId = NAME_None;
    FName CorrelationId = NAME_None;  // 중복 이벤트 그룹
};
```

Evidence는 Actor의 실제 위치에 대한 포인터가 아니라 **감지 시점의 복사된 값**이다. 확인된 타겟 핸들은 별도 관리하고, 가시성 플래그와 유효성이 유지될 때만 공격/실시간 추적에 접근한다. `Confidence`는 게임 내 추정 신뢰도로서 반드시 보정된 실제 확률일 필요는 없다.

| 감각 | 획득 정보 | 금지 사항 |
| --- | --- | --- |
| Sight | 시각 확인 위치, 제한된 관찰 방향, 최근 이동 변화 | LOS 밖의 지속 갱신 |
| Hearing | 거리·차폐를 반영한 추정 위치/오차, 발소리·환경음·총성 등 | NoiseInstigator 위치를 즉시 정확하게 읽기 |
| LightCue | 관측된 밝은 영역/직접 보이는 광원 방향 | 손전등 소유자를 자동 Target으로 설정 |
| BloodTrace | 실제로 감지한 혈흔의 위치/나이·방향 추정 | 멀리 떨어진 모든 혈흔 스캔으로 실제 위치 유추 |
| Damage | 자신이 받은 피해 유형/관찰 가능한 방향과 시간 | Instigator를 통해 보이지 않는 플레이어 추적 |
| Environment | 관찰된 문/조명/경보/물체 변화 | 모든 Room 이벤트를 신뢰도 1의 타겟 단서로 처리 |
| DetectorCue | 실제 감지 가능한 신호, 적이 영향받은 사건 | 게임 UI 또는 플레이어 장비 데이터 직접 조회 |
| ClearSearch | 직접 조사한 가시 부분이 비었음 | 방 전체의 플레이어 부재를 무조건 확정 |

기존 스냅샷은 `IsTargetCurrentlyVisible()`, `HasPriorityPlayerPositionMemory()`, `GetPriorityPlayerMemoryLocation()`을 구분하며, 시야가 끊기면 라이브 위치를 사용하지 않는 규칙을 명시한다. 이 의미를 유지한다. `NotifyGunshotHeard`, `NotifyPlayerLightObserved`, `NotifyProjectileImpactHeard`, `NotifyDamageReceived`의 신규 인지 어댑터를 점진적으로 연결한다.

### 3.2. 기억 종류와 만료

| 기억 | 예시 초기값 | 처리 |
| --- | --- | --- |
| 확정 위치 (LastVisual) | 기존 3초 | 기존 `TargetMemoryDuration` 우선, 만료 후 추정에만 이용 |
| 소리 단서 | 기존 총성 10초 참고 | 오차 반경/출처/만료, 중복 결합 제한 |
| 광원 단서 | 기존 7초 참고 | 시각 밖에서 새로운 소유자 위치 생성 금지 |
| 혈흔 | 기존 최대 추적 나이 25초 참고 | 객체 무효/풀 재사용과 나이 확인 |
| 환경 관찰 | 30~90초 (새 제안) | 동적 Door/Light 상태는 재확인; 오래되면 Unknown |
| 수색 기록 | 10~30초 (새 제안) | 최근 실제 확인한 영역만 재수색 비용 가산 |
| 행동 모델 | 60~120초 반감기 (새 제안) | 관찰 단위별 신뢰도와 시간 감쇠 |

단서의 시간 감쇠는 다음 형태로 시작한다.

$$c(t) = c_0 \cdot 2^{-\Delta t / h}$$

`h`는 단서 종류별 반감기(초)다. 만료 시 제거하며, 이벤트 수를 제한한다(예: 종류별 최근 8개, 전체 64개). 직접 감지한 사실과 추정 추론을 별도 필드로 관리한다. 감각값을 `0`으로 초기화하는 것과 실제 `0` 관측을 혼동하지 않도록 `bHasValue` 또는 optional을 사용한다.

### 3.3. 공간 그래프와 Room Belief Map

Room 시스템을 공간 논리의 상위 그래프로 사용한다. 큰 Room은 필요 시 여러 탐색 구역으로 분할하고 자연스러운 연결이 없는 복도에 별도 노드를 둔다.

```mermaid
flowchart LR
    A[Room A] ---|Door 1| H[Corridor]
    B[Room B] ---|Door 2| H
    H ---|Door 3| C[Room C]
    H ---|Open Portal| D[Room D]
    C ---|Door 4| D
```

각 노드에는 안정적 `RoomId`, 연결 간선, 포털 위치, 알려진 통행 상태, 관찰 시각, 후보 지점, 알려진 위험도를 기록한다. 월드의 실제 연결 구조(공간을 학습/정의한 범위)와 Enemy가 마지막으로 확인한 현재 통행 상태(unknown/open/closed/blocked)는 구분한다. 실제 이동의 NavMesh 검증은 물리적 제약이며 벽 뒤 플레이어의 정보를 제공하지 않는다.

플레이어 위치를 `P_i = P(Player in node i | Evidence)`로 표현한다. 플레이어의 가능한 위치를 일정 간격으로 다음처럼 갱신한다.

1. 시야를 잃는 시점: 마지막 시각 확인 노드에 높은 확률을 놓고, 시간/오차에 따라 연결 노드에 소량 분산.
2. 시간 경과: 연결 간선을 통해 가중치가 있는 확률 질량 이동. 최근 관찰된 이동 방향, 경과 시간, 관찰/학습된 이동 습관을 제한적으로 반영.
3. 단서 관측: 각 노드가 단서를 설명할 가능도를 적용 (주변 소리/빛의 방향·오차, 최근 혈흔 등).
4. 실제 조사한 구간이 비어 있다면 그 노드 확률 감소. 수색 품질이 낮으면 감소 폭도 작게.
5. 합이 1이 되도록 정규화. 합이 0에 근접하거나 근거가 모두 만료되면 알려진 탐색 분포로 초기화하고 위치 확신도를 낮춘다.

$$\hat{p}_j = \sum_i p_i T_{ij},\qquad p'_j = \frac{L(e\mid j)\hat{p}_j}{\sum_k L(e\mid k)\hat{p}_k}$$

`T`는 이동 전이 행렬(행 합 1), `L`은 단서 우도이다. `p`가 확률 분포인 것과 확정적인 플레이어 인식은 별개다. 별도의 `LocationConfidence`에 최신 증거 신뢰도와 시간을 반영한다. 높은 확률의 Room도 시야가 없다면 `Search/Investigate`의 목적지일 뿐 공격 타겟이 아니다.

예시: A/B/C/D의 시작 확률을 `[0.10, 0.55, 0.25, 0.10]`으로 두고 B의 수색 결과가 비었다면 B의 우도를 0.2, 다른 노드를 1.0으로 설정한다. 정규화 후 `[0.179, 0.196, 0.446, 0.179]`가 된다. C가 우선 조사 후보가 되지만 플레이어가 실제 C에 있는지는 아직 모른다.

초기 버전은 Room 수가 작으므로 `TMap<FName,float>` 기반 희소 인접 리스트 계산으로 충분하다. 동일 소리 파생 이벤트를 별도 독립 증거처럼 반복 곱하지 않는다. 관측이 없으면 가정이 지나치게 확신으로 굳지 않도록 확신 감소 및 탐색 분포와의 혼합을 적용한다.

## 4. 플레이어 행동 모델과 크리쳐 내부 상태

### 4.1. 관찰 기반 모델

| 특징 | 관찰 단위 | 전략에 반영하는 방법 |
| --- | --- | --- |
| Aggression | 상호 조우 후 사격하거나 접근한 비율 | Feint/직접 교전/거리 유지의 상대 효용 |
| PursuitTendency | Enemy 후퇴 후 플레이어를 실제로 재관찰했을 때 추격한 비율 | FakeRetreat의 효용 |
| Caution | 직접 보인 주변 확인, 정지/거리 유지 반응 | Observe/Stalk/Reveal의 효용 |
| LightReliance | 관찰 가능한 손전등 사용 구간의 비율 | 조명 근처 이동·관찰 판단 |
| PreferredCombatDistance | 확인한 교전 거리의 이동 평균(cm) | 전투 거리 관리 및 은폐 위치 선택 |
| RoutePreference | 반복 관찰한 Room 간 이동 | Belief 전이 가중치 (상한 둠) |
| DeceptionResistance | 기만 후 실제로 관찰한 반응 | 같은 기만 행동의 반복 감소 |

**관찰하지 못한 것은 실패나 성공으로 기록하지 않는다.** 예를 들어 거짓 후퇴 후 플레이어를 전혀 보지 못했다면 `NoObservation`이다. 한 교전에서 계속 들어오는 감각 이벤트를 수백 개의 표본으로 취급하지 않고 Encounter/행동 단위로 기록한다.

```cpp
struct FObservedRate {
    float SuccessMass = 1.f; // prior: 초기 가설 0.5
    float FailureMass = 1.f;
    int32 EpisodeCount = 0;
    double LastObservationTime = 0.0;
    float Estimate() const { return SuccessMass / (SuccessMass + FailureMass); }
};
struct FEnemyPlayerModel {
    FObservedRate Aggression;
    FObservedRate PursuitTendency;
    FObservedRate Caution;
    FObservedRate LightReliance;
    FObservedRate DeceptionResistance;
    float PreferredCombatDistanceCm = 0.f; // bHasSample과 함께 사용
    int32 DistanceObservationCount = 0;
    // Observed Room transitions as bounded weighted counters.
};
```

시간 경과에 따라 prior(1,1)를 제외한 가중치를 감쇠하고 신뢰할 만한 관찰이면 가중치 `w`를 더한다. `SuccessMass = 1 + (SuccessMass-1)*decay + w*x` 및 `FailureMass = 1 + (FailureMass-1)*decay + w*(1-x)` (x는 0 또는 1). 미관찰 사건에는 `w=0`, EpisodeCount는 늘리지 않는다.

예시: 확실하게 확인한 다섯 번의 조우에서 플레이어가 네 번 먼저 사격했다면 prior 포함 추정치는 `(1+4)/(2+5)=0.714`. 4회가 아닌 우연한 한 번의 행동만으로 전략이 고착되지 않는다. 최소 유효 관찰 3회부터 적응 가중치를 적용하고 모델의 Utility 영향은 초기에 ±0.15 이내로 제한하는 것을 권장한다. 개체별 모델을 기본으로 하며, 협력 AI Phase에서 실제 공유된 정보만 전달한다.

### 4.2. Enemy의 내부 상태 (자신의 정보)

| 변수 | 초기 설계 | 변화/효과 |
| --- | --- | --- |
| Aggression | 크리쳐 성향값 [0,1] | 직접 교전 및 압박 비중 |
| Confidence | 0.6 | 실제 성공/피해/행동 실패로 증감 |
| Suspicion | 0.0 | 새 단서로 상승, 관측이 없으면 감쇠 |
| Patience | 개체 성향 0.7 | Observe/Ambush 유지시간과 재평가 빈도 |
| Frustration | 0.0 | 실제 수색/기만 실패에 상승, 휴식에서 감쇠 |
| Fear/RiskAversion | 개체 성향 | 위험 지역/불리한 교전에 대한 비용 |
| Health/Stamina | 기존 컴포넌트 | 긴급 방어/실제 공격 가능성 |

`Confidence`, `Suspicion`, `Frustration`은 게임 내 상태값(0~1)이며 실제 심리 측정치가 아니다. 프레임마다 랜덤 변경하지 말고 이벤트 및 초 단위 감쇠를 사용한다. 예를 들어 Confidence는 피해를 받은 양을 자기 최대 HP로 정규화한 만큼 하락하고 유효한 기습 성공에서 상승할 수 있다. Stamina는 기존 로직에서 소비/회복하며 신규 전략이 별도 스태미나를 중복 소모하지 않도록 한다.

### 4.3. 크리쳐 성격 프리셋

| 개체 유형 | Aggression | Patience | RiskAversion | 특징 |
| --- | ---: | ---: | ---: | --- |
| Shadow | 0.35 | 0.85 | 0.65 | 은폐 추적·관찰·장기 매복 |
| Trickster | 0.50 | 0.70 | 0.45 | 기만·환경 상호작용 중심 |
| Hunter | 0.75 | 0.45 | 0.35 | 교전 기회를 빠르게 활용 |

수치는 플레이테스트를 위한 가설이다. Enemy 외형마다 행동을 하드코딩하는 대신 성격과 능력 플래그, Strategy별 가중치로 조정한다. 개체 성격은 동일한 감각 공정성 규칙을 지켜야 한다.

## 5. Utility AI 전략 선택

### 5.1. Context 스냅샷

```cpp
struct FEnemyDecisionContext {
    bool bSightConfirmed = false;
    bool bHasLastVisualMemory = false;
    bool bHasInvestigationClue = false;
    bool bCanAttack = false;
    bool bImmediateDanger = false;
    float LocationConfidence01 = 0.f;
    float LocalDarkness01 = 0.f;
    float CoverQuality01 = 0.f;
    float ExpectedEncounter01 = 0.f;
    float Risk01 = 0.f;
    float SelfConfidence01 = 0.f;
    float Opportunity01 = 0.f;
    float PursuitEstimate01 = 0.5f;
    float SelfHealth01 = 1.f;
    float SelfStamina01 = 1.f;
    // A copied belief distribution, candidate IDs, valid evidence and cooldowns.
};
```

Context는 오직 한 번의 평가에서 사용되는 일관된 값이다. Context 구성 중 플레이어 비공개 값(HP/Inventory 등)을 요청하지 않는다. `bCanAttack`는 기존 공격 가능 조건의 read-only 결과로, 실제 공격 시 재검사한다. 위치 확신도와 직접 Sight를 분리한다.

### 5.2. 하드 필터 → 점수 → 중재

- 1단계: 능력/설정/대상 유효성/자원/경로/진행 보호/쿨다운 검사. 불가능한 전략을 후보에서 제외.
- 2단계: `[0,1]`로 정규화한 특성으로 Utility 계산.
- 3단계: 개체 성향, 학습, 실행 예상 비용, 실패/반복 패널티 적용.
- 4단계: 강제 전환 검토, 최소 실행 시간 및 점수 차이(hysteresis) 확인.
- 5단계: 거의 동률인 유효 후보 중 제한된 변동성으로 선정하고 계획을 FSM에 제출.

예시 점수식(초기값): D=어둠, K=은폐 품질, P=위치 확신도, E=매복 구역에서 조우할 가능성, R=위험도, C=자기 자신감, O=교전 기회, T=추격 성향, H=자기 체력 비율, A=관찰된 공격 성향, N=새 단서 신뢰도.

| Strategy | 기본 Utility | 필수 조건 |
| --- | --- | --- |
| Patrol | `0.20 + 0.60*(1-P)` | 기본 행동, 안전한 목적지 |
| Investigate/Search | `0.45*N + 0.35*(1-P) + 0.20*(1-R)` | 유효한 단서 또는 미수색 위치 믿음 |
| Observe | `0.35*K + 0.30*P + 0.20*D + 0.15*(1-R)` | 관찰 목적지/최근 단서와 안전 확보 |
| Stalk | `0.30*D + 0.30*P + 0.25*K + 0.15*(1-R)` | 확정된 최근 발견 및 유효 후보 위치 |
| Ambush | `0.25*D + 0.30*K + 0.30*E + 0.15*(1-R)` | 유효한 매복 후보, 근거 있는 예측, 예약 가능 |
| DirectEngage | `(0.40*C + 0.35*O + 0.25*P)*(1-0.70*R)` | Sight 또는 기존 확정 기억(Chase 한정), 자원 |
| Feint | `0.35*A + 0.25*C + 0.25*K + 0.15*(1-R)` | 실제 접촉/교전, 되돌아갈 유효 경로 |
| FakeRetreat | `0.35*T + 0.30*K + 0.20*C + 0.15*(1-R)` | 실제 교전, 생존 여유, 유효한 후퇴 목적지 |
| FeignDeath | `0.35*T + 0.25*C + 0.25*K + 0.15*(1-R)` | 능력 플래그, HP>0, 위험 한계, 연출 예산 |
| Reveal | `0.35*K + 0.30*P + 0.20*C + 0.15*(1-R)` | 관찰됨을 유도할 수 있는 실제 위치, 안전한 이탈 |
| ManipulateEnvironment | `0.55*Benefit + 0.25*Opportunity + 0.20*(1-R)` | 조작 가능 객체, 실제 상호작용 허용 |
| AvoidDetector | `0.45*DetectorEvidence + 0.35*RouteQuality + 0.20*(1-R)` | 신뢰할 만한 탐지기 단서 및 대체 경로 |
| GenuineRetreat | `0.45*R + 0.35*(1-H) + 0.20*(1-C)` | 실제 방어/생존 조건 또는 위험 이탈 |

이 점수는 합리적인 초기 튜닝을 위한 가상 값이지 검증된 최종 밸런스가 아니다. P0~P4 강제/긴급 전환은 이 점수보다 우선한다. 위험한 매복 후보는 점수가 높더라도 필수 조건에서 제외한다. P=0이라면 `Observe/Stalk/Reveal` 등이 높은 은폐 점수만으로 선택되지 않도록 최소 단서 신뢰도를 별도로 설정한다.

최종 점수 예시:

$$U_s = \operatorname{clamp}(W_s U_{base} + B_{learned} + B_{personality} - C_{path} - C_{repeat} - C_{failure},\ 0,\ 1)$$

예를 들어 D=.8, K=.7, E=.75, P=.75, R=.25, C=.55, O=.6인 상황에서 Ambush 기본 점수는 .7475, DirectEngage는 약 .5094이다. 매복 위치가 유효하고 점수 조정 후에도 차이가 충분하다면 Ambush를 실행한다. 매복 위치가 통행 불가능하면 점수와 관계없이 제외한다.

### 5.3. 전략 안정화와 변동성

| 설정 | 초기 권장값 | 목적 |
| --- | --- | --- |
| DecisionInterval | 0.5초 | 전역 전략을 매 Tick 변경하지 않음 |
| MinimumPlanCommitTime | 2초 | 급격한 전략 왕복 방지 (긴급 예외) |
| SwitchUtilityMargin | 0.12 | 현재 계획 대비 충분한 개선이 있는 경우만 변경 |
| NearTieTolerance | 0.05 | 효용이 비슷한 후보에만 가벼운 변동성 적용 |
| RepeatPenaltyPerUse | 0.08 | 최근 같은 기만/연출을 반복하는 행동 감소 |
| MaxRepeatPenalty | 0.24 | 패널티 과잉 방지 |
| CandidateFailureCooldown | 5초 | 막힌 위치 재시도 방지 |
| FeintCooldown | 15~30초 | 기만 행동 남용 방지 |
| FakeRetreatCooldown | 25~45초 | 긴장감과 반복 방지 |
| FeignDeathCooldown | 90초 이상 또는 조우당 최대 1회 | 신뢰 훼손과 연출 남용 방지 |

`FRandomStream`을 제안한다(시드 기록). 상위 후보가 일정 오차 범위 안에 있을 때만 선택에 변동성을 부여하며, 분명히 더 우수한 전략을 무작위로 배제하지 않는다. 현재 계획이 여전히 가능하고 최소 유지시간/차이 조건을 만족하지 못하면 유지한다. 실패/유효성 상실 시 즉시 재평가 요청을 큐에 넣되, 긴급 이외의 중복 요청은 한 평가 주기로 병합한다.

## 6. 행동 패턴 상세 명세

행동별로 실행 진입 조건, 과정, 종료 조건, 플레이어가 읽을 수 있는 단서와 대응, 악용 방지를 정의한다. 아래 거리/시간은 테스트용 설정 초기값이며 개체 속도, Map scale 및 무기 밸런스를 기반으로 조정한다.

### 6.1. Observe — 관찰 (MVP)

- 진입: Sight 또는 유효한 최근 관찰 단서, 이동 가능한 관찰 위치, 즉각적인 생존 위협 없음.
- 실행: 주변 은폐 후보 중 관찰 방향 확보가 가능한 위치를 선택하고 멈추거나 느리게 움직인다. 직접 관찰 시 플레이어가 수행한 이벤트를 행동 모델의 관찰 에피소드에 기록한다.
- 종료: 3~10초 기본 관찰 창이 끝나거나, 노출 위험 변화, 단서 소멸, 더 적합한 전략. 근거리 위협은 기존 직접 대응으로.
- 공포 단서: 먼 곳의 실루엣·짧은 숨소리·시선이 돌아가면 사라지는 모습. 실제 Enemy가 해당 위치에 존재해야 한다.
- 대응: 플레이어가 주위를 살피거나 광원으로 확인하고 경로를 변경하면 AI의 관찰이 어려워진다. 가시성 추정은 Enemy가 관찰한 플레이어 방향을 사용한다.

### 6.2. Stalk — 은밀한 추적 (MVP)

- 진입: 최근 확정된 플레이어 발견과 적절한 추적 거리·은폐 후보. 청각만으로 처음 본 적 없는 Target을 생성하지 않음.
- 실행: 권장 추적거리 600~1400cm, 조용한 이동 속도 180~230cm/s로 시작. 플레이어의 관찰된 이동 방향/마지막 위치 기준으로 도달 가능한 분리 지점으로 이동하고, 직접 Sight가 유지되는 동안만 위치 스냅샷을 갱신한다.
- 위치가 가깝거나 발각 위험이 높은 경우 `Relocate`; 너무 먼 경우 마지막 위치에 대한 기존 추적·수색을 이용한다. 플레이어 정지 반응은 관찰된 경우에만 변화시킨다.
- 종료: 확정 기억 만료 후 `Search`, 안전 한계 위반 시 회피/후퇴, 공격 기회가 충분하면 직접 교전 또는 매복.
- 공포 단서: 간헐적인 발소리, 먼 실루엣. 발소리는 실제 이동과 동기화한다.
- 대응: 주변 확인, 다른 동선 선택, 조명 확보. Enemy의 이동 거리를 순간적으로 유지하기 위한 속도 치팅 금지.

### 6.3. Relocate / AmbushWait — 공간 선점과 매복 (MVP)

- 진입: 관찰/Room 믿음으로 접근할 가능성이 높은 위치에 유효한 경로와 매복 후보가 있고, 예약 충돌이 없는 경우.
- 실행: `Relocate`로 이동 → 숨을 위치/회전 방향 검증 → `AmbushWait`에서 4~12초 대기 → 직접 인식/기존 공격 가능 조건이면 경고 동작을 거쳐 Attack. 추정만으로 공격 판정을 실행하지 않는다.
- 취소: 후보 노출, Room 접근 불가, 현지 위험, 기다림 만료, 진행 필수 통로 금지, 플레이어의 경로 가설이 약화됨.
- 대응: 코너 탐지, 손전등, 다른 통로 선택, 소리로 다른 위치를 조사하게 유도. 장시간 같은 지점에 갇히지 않도록 재평가.

```mermaid
flowchart TD
    A[관찰 단서 또는 최근 시각 기억] --> B[후보 지점 조회]
    B --> C{경로 / 위험 / 진행 보호 / 예약 검증}
    C -->|실패| F[Search 또는 Observe 재평가]
    C -->|성공| D[Relocate]
    D --> E{도착 후 위치 유효?}
    E -->|No| F
    E -->|Yes| G[AmbushWait]
    G --> H{실제 대상 확인 및 공격 조건?}
    H -->|Yes| I[기존 Attack]
    H -->|No, 대기 중| G
    H -->|만료 또는 위험| F
```

### 6.4. Search / Investigate — 의심과 불확실성 수색 (MVP)

- `Investigate`는 현재 단일 단서 위치 확인을 유지하고, `Search`는 Room belief 및 수색 기록에 따라 복수 탐색 지점을 선택한다.
- 제한: 탐색 계획당 15~25초, 후보당 이동 타임아웃, 1회 유효 관측 없이 이미 확인한 지점의 재방문 방지. 수색 결과는 실제 확인한 영역 범위만 belief에 반영한다.
- 종료: Sight 재확인, 새로운 유효 단서, 기억 만료 또는 수색 예산 소진. 더 이상 정보가 없으면 Patrol/Idle.
- 공포 단서: 멈춤, 주변 둘러보기, 일부러 소음을 줄였다가 다시 걷는 실제 수색 행동.
- 대응: 플레이어가 소리나 움직임을 제어하여 탐색 방향을 바꿀 수 있고, AI가 잘못된 장소를 조사하는 것이 허용된다.

### 6.5. Feint Attack — 페이크 공격

- 진입: 실제 조우/교전, 회수 가능한 이동 경로, 생존 여유, Cooldown 통과.
- 실행: `Deceive(FeintApproach)`에서 짧은 접근/공격 예고 → 실제 타격을 커밋하지 않고 중단 → 관찰된 플레이어 반응 평가 → `Relocate/Observe`.
- 반응 평가: 플레이어의 사격, 접근, 거리 유지 등 직접 관찰한 사건만 기록한다. 사격으로 탄약이 실제로 얼마나 줄었는지는 모른다.
- 실제 공격과 페이크의 사운드/애니메이션 일부를 공유할 수 있으나 강제 무기 피해 판정을 생성하지 않는다. 공격 커밋 후에는 텔레그래프와 판정이 일관되어야 한다.
- 대응: 바로 사격하지 않고 거리 유지, 역기만, 실제 공격 준비 구간과 구별. 반복 대응을 관찰하면 Feint 효용이 내려간다.

### 6.6. Fake Retreat — 거짓 후퇴

- 진입: 실제 부상으로 인한 강제 `Flee`가 아닌 상황, 유효한 이탈 지점·경로, 자신감 및 체력이 충분함.
- 실행: `Deceive(FakeRetreat)` → 관찰된 추격 여부로 분기. 직접 관찰된 추격은 이후 `AmbushWait` 후보를 고려할 수 있다. 관찰하지 못하면 따라왔다고 판단하지 않고 Observe/Search로 복귀한다.
- 기존 `Flee/Hide/Recover`와 분리하여 HP 회복을 자동 부여하지 않는다. 실행 도중 진짜 위험이 상승하면 기존 GenuineRetreat 경로로 전환한다.
- 대응: 거리를 유지하거나 추격을 포기하고 다른 경로 선택. 진짜 후퇴/거짓 후퇴를 단일 애니메이션 플래그만으로 판별하지 못하되, 비용과 환경 단서는 일관성을 유지.

### 6.7. Intentional Exposure — 의도적 모습 노출

- 진입: 최근 단서와 가능한 관찰 방향, 실제 노출 위치 및 안전한 이탈 경로, 연출 예산.
- 실행: 잠시 조명/시야 가까운 지점에 이동하거나 멈춘 후 이탈한다. 플레이어가 실제로 봤는지는 Enemy가 관찰 가능한 증거로만 추정한다.
- 공포 목표: 직접 공격하지 않아도 존재를 알리고 불확실성을 증가시킨다. 플레이어가 보지 못했다고 연출을 즉시 반복하지 않는다.
- 대응: 공격 기회일 수도 있으므로 플레이어에게 실제 위험/대응 가능성이 있어야 한다.

### 6.8. Feign Death — 죽은 척하기 (후순위)

- 진입: 별도 능력과 애니메이션, HP>0, 실제 사망 전환이 아님, 충분한 위험 평가, 조우당 제한.
- 실행: `Deceive(FeignDeath)`에서 낮은 자세/정지 연출. 피해는 기존 Health 규칙을 따르며 무적이 아니다. 실제 HP=0이면 즉시 Dead로 전환한다. 관찰/이동 재개 전에는 알아차릴 수 있는 동작이 존재해야 한다.
- 연출: 떨어져 있던 플레이어가 다시 방문할 때 이미 시체처럼 보였던 Enemy가 다른 곳에 이동했을 수 있다. 사라지는 과정은 실제 이동으로 처리한다.
- 사체 아이템, 퀘스트킬, 사망 통계/저장 플래그를 발생시키지 않는다. 검증 없이 움직이지 않는 대상을 적대 행동으로 강제 공격하게 하지 않는다.
- 대응: 움직임/환경음을 경계하거나 안전거리 유지, 진짜 사망의 판정은 일관되게 처리한다.

### 6.9. 환경 조작 / 탐지기 회피 / 협력 (후속)

환경 행동은 8장, 탐지기와 협력은 9장에 상세히 정의한다. 단일 Enemy의 Observe / Stalk / Ambush / Search 복합 행동이 공정하게 작동한 이후 추가한다.

## 7. 전술적 위치 탐색과 경로

### 7.1. 후보 위치 생성

1. Editor에서 `AEnemyTacticalPoint`(제안) 배치: 관찰, 은폐, 매복, 환경 상호작용 대기 위치 등의 Tag와 예상 시선 방향 지정.
2. Room/포털 근처의 NavMesh를 제한적으로 샘플링. 후보를 프로젝트의 실제 충돌/NavMesh로 투영하고 캡슐이 놓일 수 있는지 검증.
3. 현재 계획에 필요한 유형에만 후보 생성. 각 Enemy당 평가할 후보 수를 제한하고 경로 및 LOS 조회를 분리한다.
4. 장애물, 위험 지역, 예약, 진행 필수 위치는 하드 필터링. 이동 가능하더라도 현재 능력상의 이동 수단(지상/환풍구 등)이 없으면 배제.

### 7.2. 후보 점수식과 선택

$$S(q)=0.30\,Cover(q)+0.20\,Dark(q)+0.25\,Encounter(q)+0.15\,Escape(q)-0.10\,Travel(q)-0.25\,Hazard(q)$$

- `Cover`: 관찰된/기억된 적 위치 또는 포털 방향에서 몸이 가려질 가능성. 실시간 플레이어 카메라 조회 금지.
- `Dark`: 현재 위치 또는 실제 감지/기억 가능한 광원의 상대적 어두움.
- `Encounter`: Room belief 및 최근 관찰된 이동 방향과의 연관성. 플레이어의 실제 미래 경로를 사용하지 않음.
- `Escape`: 가능한 이탈 경로의 품질.
- `Travel`: 경로 비용을 `reference distance`로 정규화·clamp.
- `Hazard`: 자체 감각/알려진 위험과 개체의 저항 특성 반영.

모든 항은 [0,1]. 점수는 비교용이며 확률이 아니다. 최상위 후보 몇 개를 상세 경로 검증하고, 실패 시 해당 후보를 제외한다. 숨을 위치는 `IsLocationHiddenFromActor` 같은 기존 함수의 Observer 입력이 보이지 않는 플레이어 Actor를 몰래 사용하지 않는지 Phase 0에서 검토한다. 필요 시 관찰 위치/방향을 받는 가상의 관측 지점 기반 조회로 대체한다.

### 7.3. 이동 실행

- `SightConfirmed`인 기존 Chase는 Actor 추적 가능. SightLost에서 즉시 마지막 시각 확인 위치로 `MoveToLocation` 형태의 요청을 교체한다.
- Stalk/Relocate/Ambush/Search는 공간 후보의 위치 값에 이동한다. 이동 목적지 변경 거리 임계값(150~250cm), 최소 재요청 간격(0.65~1.0초) 적용.
- 기존 플레이어 NavMesh 장애물 문제와 문 이동/잠금 상태를 테스트한다. 장애물은 비정상적인 순간이동으로 해결하지 않는다.
- `BreachDoor` 실행이 끝나면 이전 State의 이름만 보고 강제 복귀하지 않고 원래 목표/계획 유효성을 검증한다.
- `TacticalPoint` 예약은 TTL과 소유 `PlanId`를 사용하며 취소/사망/레벨 종료 시 해제한다.
- 후보가 없다면 비용이 적은 유효한 기존 수색, 순찰, 실제 후퇴 중 하나로 돌아간다.

## 8. 환경 시스템 통합

### 8.1. 환경 행동 계약

환경 상태를 직접 수정하는 방식이 아닌 기존 클래스의 정상적인 상호작용 API/피해 이벤트에 위임하는 adapter를 권장한다.

```cpp
// 실제 코드가 아닌 통합 API 스케치.
enum class EEnemyEnvironmentAction : uint8 {
    DisturbProp, DamageLight, OperateDoor, DisruptGenerator,
    InspectDetector, DisableDetector, TriggerAllowedDevice
};
struct FEnemyEnvironmentOffer {
    FName ObjectId;
    EEnemyEnvironmentAction Action;
    FVector InteractionLocation;
    float ExpectedBenefit01 = 0.f;
    float EstimatedCost01 = 0.f;
};
// QueryAllowedActions(Requester, ObservedContext) -> allowed offers
// TryExecuteAction(Requester, PlanId, Offer) -> Started / Rejected
// Finish or cancellation -> actual result, no direct state reset
```

1. 실제로 확인했거나 이전에 알아 둔 오브젝트만 전략 후보로 삼는다.
2. 환경 상호작용 능력(Capability), 거리, 도달 가능성, 실제 객체 상태, 진행 보호, 자동 비상 시스템 우선권을 검증한다.
3. `InteractEnvironment` State에서 접근 → 예고 동작/소리 → 정상 상호작용 수행 → 결과 확인 → 전략 재평가.
4. 계획과 객체가 갑자기 무효화되면 취소한다. 일부만 수행된 비가역 변화는 롤백하지 않으며 실제 결과를 기록한다.

| 시스템 | 권장 게임 내 활용 | 구현 및 공정성 제약 |
| --- | --- | --- |
| Light | 일부 조명에 변화 유발, 밝은 영역 피해 이동 | `ADestructibleLight` 기존 훼손 API, 실제 위치 근처에서만 동작, 진행·안전용 광원 보호 |
| Generator | 설정된 선택적 구역의 전력 변화 | 조작 허용 태그 필요, 기존 전력 이벤트 재사용, 필수 전원 보호 |
| Door | 문 너머 탐색 여부 판단, 선택적으로 문과 상호작용 | 기존 이동 중 잠금/비상 잠금 및 `BreachDoor` 규칙 존중, 강제 통행 차단 금지 옵션 |
| Siren | 실제 경보 상태의 소음을 환경 단서로 활용 | 실제 존재하는 경보음만 발생. 자동 비상 시스템을 우회하지 않음 |
| Window/GasPipe/Room | 현실감 있는 위험 상태를 인식하여 회피 또는 설정된 크리쳐 저항에 따라 이동 | 기존 농도·피해·유출·흡인력 시스템 그대로 사용, 첫 통합에서는 의도적으로 위험 상태를 생성하지 않음 |
| Physics props | 접근 가능한 사물 접촉으로 공간 소리 발생 | 실제 물리/게임 상호작용, 임의 위치 오디오 생성 금지 |
| ScanDetector | 관찰 가능한 탐지 신호/효과 회피 | 9장 참조, 플레이어 UI/타겟 정보 직접 읽지 않음 |

초기 환경 통합은 Light/Props/Door와 Room 위험 회피 중심이다. 의도적 가스 또는 압력 이벤트 생성은 게임 플레이 보호 규칙을 먼저 검증한 뒤 별도 에디터 지정 구역의 연출로만 검토한다. 가스와 산소에 대한 크리쳐 저항은 기존 피해 처리와 생물 설정에 따라 별도로 정의하며 보편적 면역을 가정하지 않는다.

### 8.2. 환경 변화와 기억 갱신

Room의 실제 상태는 계속 시뮬레이션하지만, AI의 전략적 세계 모델은 **감각으로 확인된 변화**만 갱신한다. 실제 위험 진입으로 받은 피해는 자기 정보로 즉시 반영한다. Door/NavMesh의 물리적 이동 실패는 접근 결과이며, 멀리 있는 플레이어의 위치를 노출시키지 않는다.

- `EnvironmentRevision`을 도입하여 변한 오브젝트/Room 주변의 후보 위치 캐시와 관련 경로만 무효화하는 방안을 검토한다.
- Room의 비상 자동 닫힘/잠금/경보가 우선이며 AI 요청은 실패할 수 있다.
- 동일 이벤트를 Hearing과 EnvironmentalChange 양쪽에서 받으면 CorrelationId로 병합한다.
- 필수 경로 하나뿐인 공간, 저장/튜토리얼/출구 관련 오브젝트는 `AIInteractionBlocked` 같은 정책 태그를 통해 조작 후보에서 제외한다(명칭은 제안).

### 8.3. 사운드의 두 경로

- **Gameplay stimulus:** 기존 `UAISense_Hearing::ReportNoiseEvent` 계열의 청각 자극. 소리 종류/거리/차폐/출처 ID 정보. 플레이어의 위치를 직접 넘겨주지 않음.
- **Presentation audio:** `UEnemyAudioComponent` 및 프로젝트 사운드 시스템의 공간 음향. 실제 위치에 붙은 발소리, 포효, 숨소리, 환경음. 소리 출력과 AI 감각 이벤트는 분리하되 동일한 행동에서 중복 보고하지 않음.
- 자신이 만들어 낸 소리나 팀원이 공유한 알려진 신호는 출처 정보로 필터링한다. 플레이어에게는 방향성과 공간적 일관성을 제공한다. 단순한 무작위로 공간에 존재하지 않는 Enemy의 소리를 넣는 것은 별도 공포 연출로 구분한다.
- 동시 발음 제한(Concurrency 설정), 조용한 이동의 실제 볼륨/청각 반경 조정, 개체별 반복 사운드 Cooldown을 권장한다. 최신 사운드 API 및 에셋 연결 방식은 Phase 0에서 확인한다.

## 9. 탐지기, 협력 AI, Horror Director

### 9.1. Detector Avoidance

탐지기의 정확한 수학적 범위/스캔 주기는 원칙적으로 AI에게 공개되지 않는다. 기존 Spherical/RectangularScanDetector가 Enemy에게 실제 감지 가능한 신호(가시 스캔, 근거리 소리, 자신의 탐지 발생에 따른 게임 내 반응 등)를 제공하는지 확인한다. 그런 단서가 없다면 AI는 회피 전략을 사용하지 않는다.

- `FDetectorObservation`: 관찰 시각, 위치 추정, 관찰한 방향, 반복 관측에서 추정한 주기, 신뢰도, 오차 범위.
- 단일 관찰만으로 정확한 스캔 주기나 경계를 알 수 없게 한다. 반복 관측을 통해 제한적으로 추정하고 시간에 따라 불확실성을 증가시킨다.
- 실제 이동 경로 후보 중 탐지될 것으로 추정되는 경로에 비용을 주며, 피할 경로가 없다면 기존 탐색 정책과 위험 평가로 결정한다.
- 무력화는 해당 Detector가 명시적으로 상호작용 대상일 때만 가능. 홀로그램에 출력되는 PlayerPoint 또는 AI 목록, 실제 스캔 결과 전부를 읽어오는 방식 금지.
- UI의 탐지 정보는 게임의 정의된 감지 규칙에 충실하게 유지한다. 전략이 있다고 허위로 실제 Enemy 표시를 지우지 않는다.

### 9.2. 여러 Enemy 협력

최초 설계는 개체별 독립 기억이다. 이후 협력 개체에 `FEnemySharedClue`를 도입하여 공유할 수 있는 단서 종류/위치/시간/신뢰도만 전달한다.

- 각 개체가 실제 인지한 정보를 유효 범위의 소리/제스처/게임 내 통신 능력으로 공유하도록 한다.
- 전달된 단서는 원본보다 낮거나 같은 신뢰도이며 수신 측에서 Sight 확인을 새로 만들지 않는다. 반복 전달에 의해 신뢰도가 무한 증가하지 않도록 Source/CorrId와 TTL 적용.
- 전술 지점 중복 예약 방지, 관찰자와 조사자 역할 분담. 다른 Enemy의 계획/확정 위치도 능력과 공유 조건을 따르며 전역 정답 전송을 금지한다.
- 같은 구역에서 모든 Enemy가 동일한 연출을 동시에 반복하지 않도록 예산을 공유한다.
- 단일 Enemy 시스템의 기능, 성능, 공정성 검증이 끝난 뒤 도입한다.

### 9.3. Horror Director (연출 조절, 선택적 기능)

Director는 **긴장 리듬만 담당하고 개별 AI의 전략이나 위치를 직접 강제하지 않는다.** 게임 레벨의 전역 상태를 이용하더라도 타겟의 비공개 위치·체력·탄약이 개별 전략으로 흘러가지 않도록 인터페이스를 분리한다. 임의의 단서 생성/Enemy 스폰 및 위치 텔레포트는 범위에서 제외한다.

```mermaid
stateDiagram-v2
    [*] --> Calm
    Calm --> Unease: 시간이 지나거나 실제 단서 증가
    Unease --> Pressure: 적절한 조우/유효한 압박
    Pressure --> Encounter: 실제 조우
    Pressure --> Relief: 압박 창 만료
    Encounter --> Relief: 조우 종료
    Relief --> Calm: 최소 안도 구간 완료
```

- `TensionProxy`는 실제 조우 빈도, 경보/환경 사건, 최근 연출 및 휴식 시간을 기반으로 계산한 디자인 지표이며 실제 플레이어 공포 감정의 측정값이 아니다.
- 각 연출에 `Cost`, 공유 `PresentationBudget`, 회복 속도와 Cooldown 부여. 예: Reveal/Feint 연출에만 예산 적용, 생존을 위한 기존 방어와 전투 행동을 예산으로 막지 않는다.
- 안도 구간에는 과도한 의도적 노출/가짜 연출을 줄인다. 실제로 마주친 Enemy나 진행된 환경 위험을 마법처럼 제거하지 않는다.
- 출력은 `CanRequestPresentation`, `TensionBand`, `CooldownMultiplier` 등의 제한 요소로 한정한다. AI가 Director의 내부 플레이어 데이터에 직접 접근하지 않게 한다.
- 정확한 리듬과 연출 빈도는 플레이테스트로 조정하며 지속적인 공포만을 목표로 하지 않는다.

## 10. 구현 구조, 설정 및 저장

### 10.1. 권장 파일 분리 (제안)

실제 `Source` 트리, 네이밍, 모듈 구조는 최신 체크아웃에서 확인 후 적용한다. 아래는 현재 `Characters/Enemies` 기반의 논리적 배치다.

```text
Source/FPS_BORANAGAJIN/
  Characters/Enemies/
    AIControllers/
      EnemyBaseAIController.h/.cpp           [수정]
    EnemyStateType.h                        [수정]
    EnemyStateMachineComponent.h/.cpp       [수정]
    EnemyStateMachineSettings.h             [수정: 신규 State 실행 설정]
    Cognition/
      EnemyEvidence.h                      [신규]
      EnemyMemoryComponent.h/.cpp          [신규]
      EnemyWorldModelTypes.h               [신규]
      EnemyBehaviorModelComponent.h/.cpp   [신규, 후속]
    Decision/
      EnemyStrategyTypes.h                 [신규]
      EnemyDecisionComponent.h/.cpp        [신규]
      EnemyUtilityEvaluator.h/.cpp         [신규: 순수 계산]
      EnemyStrategySettings.h              [신규]
      EnemyStrategyPlan.h                  [신규]
    Tactics/
      EnemyTacticalPoint.h/.cpp            [신규]
      EnemyTacticalSubsystem.h/.cpp        [신규, 필요 시]
      EnemyTacticalInteractable.h          [신규, 환경 Phase]
    Debug/
      EnemyAIDebugSnapshot.h               [신규]
  Subsystems/
    HorrorDirectorSubsystem.h/.cpp         [신규, 후속]
  Tests/
    EnemyDecisionTests.cpp                 [신규]
    EnemyMemoryTests.cpp                   [신규]
    EnemyStateTransitionTests.cpp          [신규]
```

실제 `EnemyBase`/Controller/Subsystem의 소유 구조에 따라 컴포넌트 초기화 위치를 조정한다. 초기에는 모든 하위 행동을 별도의 UObject State 클래스로 전면 리팩터링하지 않는다. FSM에 신규 State가 추가될 때 기존 `SelectBaseMovementSpeed`, `IsStationaryMovementState`, 상태 문자열/디버그/에디터, Enter/Exit/Update, 애니메이션 매핑 등 모든 분기와 타이머 정리를 함께 점검한다. FSM 크기가 여전히 과도해질 경우 전략별 Action Handler 분리를 후속 리팩터링으로 진행한다.

### 10.2. 설정 소유권과 DataTable

- **기존 `FEnemyStateMachineSettings`:** 기존 및 신규 State 이동 속도, 회피/공격/회복 등 실제 실행 제약. `StateMachineSettingsRow`, `ReloadSettingsFromDataTable()`에 신규 실행 필드 반영.
- **신규 `FEnemyStrategySettings` (DataTable row 또는 DataAsset 중 하나로 일관되게 선택):** 전략 활성화, 개체 능력/성격, Utility 변수와 가중치, cooldown, memory/decision budgets.
- **컴포넌트 런타임:** 단서, 기억, 현재 전략/계획/타이머/Actor 참조 등 데이터를 설정 테이블 안에 넣지 않는다.
- 잘못된 값(음수 시간, `Min > Max`, NaN, 유효 범위 밖 가중치)은 로드 시 검증. 잘못된/미지정 row는 기존 BP 기본값 또는 안전한 레거시 정책 유지.
- 사용자 구현 순서상 `bEnableStrategicAI`를 기본 false로 추가한 뒤 맵·Enemy별로 점진 활성화. `bEnableAdaptiveModel`, `bEnableEnvironmentalActions`, `bEnableDetectorAvoidance`, `bEnableHorrorDirector` 등은 사용 준비 후 선택적으로 적용.

### 10.3. 런타임 업데이트 주기 및 비용 목표

아래는 성능 측정 전의 초기 목표. 실제 프로젝트에서 게임 스레드 호출 비용과 개체 수를 측정하여 수정한다.

| 작업 | 갱신 방식 | 초기 예산/제약 |
| --- | --- | --- |
| 감각 이벤트 | 기존 delegate/event 기반 | 같은 소리/장면의 중복 이벤트 제한 |
| FSM 실행/회전·공격 | 기존 Tick, 상태별 필요 시 | 기존 동작 프레임률 유지 |
| Strategy 재평가 | 0.5초/긴급 이벤트 | 정상적으로 Enemy당 초당 2회, 프레임 분산 |
| Belief 지도 | 0.75~1.0초/신규 단서 병합 | Room 그래프 크기에 비례, sparse |
| 기억 정리 | 1초 또는 간격 타이머 | 증거 최대 개수 및 TTL 제한 |
| 후보 Broad search | 계획당 1회/무효 시 | 12~24개 초기 후보, 근거리/Room 사전 필터 |
| 후보 LOS/경로 정밀 검증 | 큐에서 프레임 분산 | 후보당 필요 시, 최상위 경로 2~4개만 상세 검사 |
| 경로 갱신 | 위치 변화/막힘 또는 실패 | 신규 상태 최소 0.65~1.0초, 레거시 속도/예외 보존 |
| Director | 1~2초/조우 사건 | 전역 연출 예산만 갱신 |

- Utility 순수 계산은 경량 구조체로 동작. 경로, Trace, UObject 접근은 게임 스레드 안전 규칙을 따르고 월드가 무효인 경우 완료 이벤트를 무시한다. 무리하게 비동기 월드 접근을 하지 않는다.
- 모든 Enemy의 Timer 시작을 같은 프레임에 집중시키지 않는다. 점수 평가 및 후보 조회에 전역 예산을 추가할 수 있다.
- 새로운 매 Tick `TActorIterator`, 전체 Actor 순회, 무제한 Trace/Pathfinding을 도입하지 않는다. WorldSubsystem 등록/해제, 캐시, 영향 구역 무효화 사용.
- 신규 시스템의 목표는 예시로 **활성 Enemy 8마리에서 인지/전략 추가 비용 평균 0.5ms 이내, p95 1.0ms 이내**이다(게임 스레드, 개발 PC 기준 목표이며 보장값 아님). 기존 이동/물리/렌더링 비용과 구분한다. Unreal Insights나 프로젝트의 프로파일링 방식으로 1/4/8/16 Enemy 상황에서 측정하고 목표를 하드웨어에 맞춰 재정의한다.

### 10.4. Save/Load 및 객체 수명주기

- Phase 0~2에서는 레거시 저장 호환이 최우선이며 AI 기억 저장을 필수로 만들지 않는다. 신규 필드가 없는 구버전 Save는 초기 기본값에서 시작한다.
- 후속 Phase에는 Enemy 안정 ID, 모델 버전, 성격, 관찰된 성향 통계, 살아 있는 확정 기억의 **남은 TTL**, 허용된 Room 기억/쿨다운을 저장한다.
- UObject 포인터, NavPath, 타이머 핸들, 실시간 focus/MoveRequestID, 예약/Director 캐시는 저장하지 않는다. ID를 복원 가능한 형태로 관리하며 월드 리로드 후 재조회한다.
- 로드 직후 현재 환경/개체 상태를 검증하고 기억이 무효하면 삭제한다. 실제 사망한 개체를 FeignDeath로 되돌리지 않는다. 실행 중이던 복잡한 계획은 무조건 이어서 재생하지 않고 안전 행동에서 시작해 재평가한다.
- Game pause 중 게임 시간 기반 TTL과 cooldown이 실시간으로 진행되지 않게 기준 시계를 통일한다. 레벨 전환/풀 사용/월드 정리 시 delegate, 타이머, 이동, 예약, 관찰 데이터를 정리한다.
- 혈흔 Actor가 오브젝트 풀에서 재사용될 경우 `Actor` 주소만으로 기억을 동일시하지 않고 단서 ID/생성 세대를 검증한다.

## 11. 디버깅 및 에디터 지원

### 11.1. 오버레이와 로그

Enemy마다 필요 시 다음 항목을 표시한다(Shipping에서 비활성화).

- 현재 Strategy / State / Action / PlanId 및 경과·남은 시간
- Sight 확인 여부, LastVisual 위치, 단서 종류·출처·나이·신뢰도·오차 반경
- Room belief(색상 및 값), 직접 수색된 영역, 추정 경로, 선택된 위치와 대체 후보
- 각 전략의 Utility, 후보 제외 사유, 최종 선택 이유, 강제 전환 우선순위
- Player Model 표본 수와 추정치, 자기 HP/Stamina, Confidence/Suspicion
- 예약 소유자/기한, 경로 요청 실패, 환경 인터랙션 결과, Director 예산

예상 디버그 콘솔 옵션: `ai.Enemy.Debug`, `.DrawBelief`, `.DrawTacticalPoints`, `.LogDecisions`, `.EnableStrategicAI` (신규 CVar 명칭 제안). 기존 `DrawDebug()` 및 각 State의 디버그 플래그를 보존하고 중복 선/텍스트를 줄인다. PIE에서만 가시화하며 플레이어 일반 UI에 내부 실제 타겟 정보와 판단 근거를 노출하지 않는다.

```text
[EnemyAI] Enemy=E_03 Plan=42 Strategy=Ambush State=Relocate
Sight=Lost Age=1.4s LocationConfidence=.63 Belief=Room_B:.48
Top=Ambush:.74 Observe:.61 Engage:EXCLUDED(no verified pursuit)
Chosen=TP_B_02  Reason=Cover+RoomBelief  Result=MoveStarted
```

이유 로그를 매 프레임 출력하지 않고 전략 선택/실패/전환 등 사건 기준으로 남긴다. 동일 RNG 시드 및 기록된 Evidence 시퀀스로 재현 가능한 디버깅을 목표로 한다.

### 11.2. 에디터 수동 작업

- 크리쳐 유형별 Strategy 설정 행/에셋 생성 및 BP 기본값 지정.
- 테스트 맵에 관찰/매복/이탈 `TacticalPoint`를 배치하고 범위 및 예상 관찰 방향을 Editor에서 시각화.
- Room ID 및 연결 경계, Door 포털, 배치된 환경 상호작용 허용/금지 정책 검증.
- NavMesh 연결, 접근성, 이동 속도, 캡슐/높이, 실제 시야를 PIE에서 확인.
- Observe/Stalk/Feign/Reveal/Pose 등의 애니메이션·사운드 준비 및 기존 애니메이션 체계(코드/ABP/몽타주)와 매핑.
- 탐지기에 감지 가능한 신호가 필요한 경우 해당 VFX/오디오/이벤트 설정.
- 공포 연출 빈도, 체감 공정성, 사운드 크기와 전투 복귀 일관성을 플레이테스트로 튜닝.

## 12. 개발 로드맵 (기능 단위 Git 커밋)

선행 Phase의 종료 조건이 충족된 다음 기능을 진행한다. 모든 Phase에서 레거시 동작 테스트를 반복한다.

| Phase | 작업 및 주요 산출물 | 완료 조건 |
| --- | --- | --- |
| 0. Baseline | 최신 헤더/CPP/State enum/Controller/Settings/Room/Sound/Save 대조, State 전환 표, 현재 PIE 테스트 맵/프로파일 기준, 기능 플래그 확보 | 기본 AI의 순찰·교전·피격·도주·회복·문 파괴·저장 정상. 의도치 않은 시야 정보 누출 경로 목록 작성 |
| 1. 인지 기반 | Evidence 어댑터, Memory, 확인/추정 분리, TTL, 기존 FSM 감각 이벤트 연결 | LOS 상실 후 Actor 추적 중지, 청각/광원은 Investigate로만 처리, 기존 모드 동작 유지 |
| 2. 공간·탐색 | Room graph / Belief / Search / TacticalPoint 후보, 위치 검증과 예약 | 미확인 위치 추정 가능, 빈 구역 조사 결과 반영, 막힌 경로에서 정상 복귀 |
| 3. 전략 및 은밀 행동 | Utility 평가·Context·Plan 계약, Observe/Stalk/Relocate/AmbushWait | 발견 즉시 공격하지 않는 전략 구현, 최소 유지·전환 차이·긴급 중재와 매복 검증 |
| 4. 심리전 | Deceive Action(Feint, FakeRetreat, Reveal), 결과 기록 및 신뢰도, 회수 가능한 계획 | 관찰된 반응만 기록, 페이크가 실제 피해를 불필요하게 생성하지 않음, 후퇴·진짜 부상 처리 구분 |
| 5. 환경 통합 | Light/Props/Door 어댑터, Room 위험도 및 소리 피드백, 보호 정책 | 환경 변경이 기존 시스템을 통해 동작하고 필수 경로/비상 시스템 보호 |
| 6. 적응 행동 | Player Behavior Model, 개체 성격/전략 보정, 기록 감쇠와 적응 한계 | 공격적/신중/경로 변경 플레이어에 서로 다른 선택이 나타나며 보이지 않는 정보는 이용하지 않음 |
| 7. 확장 | Detector 회피, FeignDeath(필요 시), 감각 신호·에셋·저장/복원 통합 | 관측 근거 기반 회피, 실제 사망과 분리, 구버전 Save와 정상 복원 |
| 8. 협력 및 Director | 단서 공유/예약/연출 예산, 성능·난이도·공포 리듬 평가 | 전지적 정보 공유 없이 다수 행동, 중복 연출 제어, 성능 예산 및 플레이테스트 기준 충족 |

우선 구현할 수직 슬라이스: **Phase 0~3**. 기존 추격 AI와 비교하여 같은 맵에서 관찰-추적-이탈-수색-매복이 자연스럽게 이루어지는지 검증한다. 플레이어 성향 모델(Phase 6)은 가짜 기만을 처음부터 정교하게 만드는 것보다 우선하지 않으며, Phase 4에서는 최소 관찰 결과부터 수집해 모델 데이터의 기반을 만든다.

추천 브랜치/커밋 예시:

```text
feat/enemy-strategic-ai
feat(ai): introduce perception evidence and bounded enemy memory
feat(ai): add room belief search and tactical point selection
feat(ai): add utility strategy planning and stealth behaviors
feat(ai): introduce creature deception actions and observed outcomes
feat(ai): integrate permission-gated environmental interactions
feat(ai): adapt strategies using observed player behavior
feat(ai): add observable detector avoidance and memory persistence
feat(ai): coordinate enemy clues and horror presentation pacing
```

## 13. 검증 계획 및 수용 기준

### 13.1. 자동화 테스트 (수학/전환/수명주기)

| ID | 상황 | 기대 결과 |
| --- | --- | --- |
| M01 | 시야를 잃은 뒤 플레이어 실제 위치 이동 | Sight가 재확인될 때까지 동일 관측 입력에서 추정과 명령이 실제 변위에 따라 바뀌지 않음 |
| M02 | 청각/광원만 감지 | 확정 Sight/Target을 생성하지 않고 조사 단서로 분류 |
| M03 | 시간이 지나 기억 만료 | 확정 기억으로 Chase하지 않고 Search/Patrol 경로로 재평가 |
| M04 | Belief 전파 및 우도 갱신 | 합이 오차 1e-5 이내 1, 음수/NaN 없음, 모든 우도 0인 경우 안전한 fallback |
| M05 | 동일 CorrelationId 반복 보고 | 중복 독립 증거/행동 에피소드로 과도하게 누적하지 않음 |
| M06 | 미관찰 반응 | 플레이어 모델 성공/실패 표본 수 변화 없음 |
| M07 | 풀 재사용 혈흔 및 만료 객체 | 과거 기억이 새 혈흔/객체를 잘못 참조하지 않음 |
| U01 | 높은 점수지만 필수 조건 실패 | 후보에서 제외 (점수로 강제 실행 불가) |
| U02 | 작은 Utility 변화 반복 | 최소 유지 및 Hysteresis 동작, State 진동 없음 |
| U03 | RNG seed/입력이 동일 | 동일 유효 후보 평가 및 선택 재현 |
| S01 | Feint 중 피격으로 생존 조건 발생 | 기존 방어/피격 정책 우선, FakeRetreat와 혼동 없음 |
| S02 | FeignDeath 중 실제 HP=0 | Dead 전환 및 타이머/이동 정리, 사망 이벤트 1회 |
| S03 | 계획 변경 후 과거 Move 완료 콜백 도착 | PlanId 불일치로 무시 |
| S04 | Pause, Load, World teardown | TTL 일관성, 불필요한 callback/예약/포커스 없음 |
| E01 | 환경 상호작용 대상 이동/파괴/잠금 | 실행 거부 또는 취소, 기존 Room/오브젝트 상태 일관성 |
| E02 | 진행 필수 오브젝트와 상호작용 시도 | 보호 정책으로 제외, 정상 진행 가능 |
| L01 | 구버전 Save 및 플래그 비활성화 | 기존 AI 동작 및 저장 호환 |

**정보 공정성 테스트:** 두 개의 테스트 월드에서 Enemy가 받을 Evidence 스트림, 알려진 환경과 RNG seed를 동일하게 하고 플레이어의 관찰 불가능한 위치/탄약/HP만 다르게 둔다. 실제 감지나 물리적 상호작용이 발생하기 전까지 Utility 결과와 목적지 요청이 같아야 한다. 이 테스트는 미확인 공간으로의 우발적인 이동 자체가 아니라 비공개 정보 유출 여부를 판별한다.

### 13.2. PIE 통합 시나리오

| ID | 상황 | 관찰해야 할 행동/결과 |
| --- | --- | --- |
| P01 | 어두운 복도, 멀리서 실제 Sight | Observe/Stalk를 선택할 가능성, 항상 즉시 Chase하지 않음 |
| P02 | 플레이어가 시야를 벗어나 다른 Room 이동 | 마지막 위치/단서/Room 믿음 기반 조사, 라이브 추격 금지 |
| P03 | 예상 Room의 문이 비상 잠금 | 이동 실패/경로 무효 처리, 잠긴 문 반복 요청 방지 및 기존 규칙 존중 |
| P04 | 플레이어가 일부러 다른 위치에서 소음을 냄 | AI가 정당하게 잘못된 위치를 수색할 수 있고 확인 후 믿음 수정 |
| P05 | 플레이어가 Enemy의 접근을 경계하며 사격 보류 | Feint 결과가 관찰된 경우만 모델에 반영, 반복 Feint 감소 |
| P06 | 거짓 후퇴를 추격하거나 추격하지 않는 두 경우 | 관찰 증거에 따라 분기, 보이지 않는 플레이어 위치 선점 없음 |
| P07 | 조명 변화 후 손전등 사용 | 실제 조명/감지 단서와 AI 판단, 조명 복구/다른 경로 등 플레이어 대응 유지 |
| P08 | Gas/산소 위험 또는 흡인력 발생 | 기존 환경 피해와 이동/생존 규칙 유지, 임의 면역/직접 농도 변경 없음 |
| P09 | 탐지기 감지 신호 유무 비교 | 단서가 있을 때만 탐지기 회피에 영향을 줌 |
| P10 | 1/4/8/16 Enemy 및 장시간 실행 | 캐시/기억 크기 제한, 경로 요청/Trace 비용 확인, 같은 위치 예약 충돌 없음 |
| P11 | 전투 중 Save/Load 및 맵 전환 | 포인터/이동/예약 정리, 유효한 기억만 복원 |
| P12 | 기존 Chase/Attack/Flee/Hide/Recover와 신규 시스템 비교 | 피격 반응/지그재그/근접 추격/혈흔/문 등 기존 규칙 유지 |

### 13.3. 플레이테스트 지표 (초기 목표)

| 지표 | 예시 목표/평가 |
| --- | --- |
| AI 지능 체감 | 블라인드 비교에서 기존 AI보다 판단이 목적 있어 보이는지 질문 (5점 척도) |
| 공포/긴장 | 조우 전후의 긴장과 안도 구간을 각각 기록. 단순 최고 공포 점수만 최적화하지 않음 |
| 공정성 | 관찰할 수 있는 단서와 유효한 대응이 있었는지 확인. 정보 누출/불가능 조우는 0건 목표 |
| 다양성 | 동일 조건 반복에서 유효 후보에 한한 변동성, 동일 기만 연속 사용 제한 확인 |
| 전략 전환 | 정상 상황에서 2초 최소 계획 유지 기준, 긴급 인터럽트는 즉시 반영 |
| 진행 안정성 | 필수 목표/출구 도달 불가가 AI 환경 행동으로 발생하지 않음 (0건 목표) |
| 성능 | 10.3절 목표를 개발 PC에서 기록, p95/최대 프레임 spike와 경로 요청 빈도 비교 |

전체 테스트를 개발용 맵과 실전 맵에서 별도로 진행하고, 실험 횟수·RNG seed·개체 수·설정을 남긴다. 공포 연출의 호불호 및 긴장 체감은 정량 지표와 자유 피드백을 함께 기록한다. 위 목표는 초기 설계의 수용 기준이지 이미 수행한 시험 결과가 아니다.

## 14. 위험 분석 및 의사결정 기록

| 위험 | 대응 설계 |
| --- | --- |
| FSM 거대화와 의존성 | Strategy와 실행 분리, 기존 State/예외 보존, Action 계약, 단계별 기능 플래그 |
| 높은 지능이 치팅처럼 느껴짐 | evidence-only context, 관측되지 않은 전역 정보 금지, 정보 공정성 테스트 |
| 매복/은밀 추적으로 게임 정체 | 수색/대기 예산 및 최대 시간, 유효한 다른 전략, 실제 교전 가능성 유지 |
| Utility 무한 전환 | Hysteresis, 최소 계획 시간, cooldown, 실패 이유별 억제 |
| 사운드·환경 남용 | 물리/객체 근거, 공유 연출 budget, 중요 오브젝트 보호 |
| 플레이어 모델 과적합 | prior, 표본 수, 에피소드 기반, 감쇠 및 ±0.15 초기 전략 영향 제한 |
| NavMesh/문 장애물과 예약 교착 | 타임아웃, 후보 실패 쿨다운, 점진적 경로 재요청, 예약 TTL |
| Save/Load 불일치 | 안정 ID/버전 정책, 타이머/Actor 참조 저장 금지, 로드 후 재평가 |
| 인력과 에셋 비용 | 먼저 기존 지상 이동과 기본 오디오 활용, 환풍구/FeignDeath/협력 연출 후순위 |

### 주요 결정

- D1: 기존 C++ FSM을 제거하지 않고 Utility 기반 상위 전략 계층을 얹는다. 기존 프로젝트 보호 및 디버그 가능성을 우선한다.
- D2: Room belief와 실제 Sight 타겟 확인을 분리한다. 불확실성을 게임 플레이의 핵심으로 사용한다.
- D3: 플레이어 학습은 투명한 통계 모델에서 시작한다. 강화학습/신경망은 향후 별도 실험 대상으로 두며 현재 의존하지 않는다.
- D4: 직접 환경 위험 생성과 비상 정책 변경은 기본 범위에서 제한하며 현재 Room 시스템의 안전 규칙 및 진행성을 보존한다.
- D5: Director는 연출 빈도만 조절한다. 높은 지능을 표현하는 주체는 개별 Enemy의 실제 기억과 행동이다.
- D6: 수치와 신규 클래스 이름은 구현·플레이테스트에서 확인할 출발점이며, 현재 소스의 확정 API가 아니다.

## 15. 목표 경험 예시 (게임 내 플레이 흐름)

```mermaid
sequenceDiagram
    participant P as Player
    participant E as Enemy
    participant W as World / Room
    P->>W: 복도를 탐색
    E->>E: 실제 Sight 획득, Observe 선정
    E->>E: 은폐 위치로 실제 이동, Stalk
    P->>W: 다른 Room으로 이동, 시야 끊김
    E->>E: 마지막 관측 + Room 믿음으로 Search
    P->>W: 우회 및 경계, 가상 게임 속 단서 변화
    W-->>E: 감지 가능한 단서
    E->>E: 믿음 수정, 유효 매복 위치 평가
    E->>E: Relocate 후 AmbushWait
    alt 실제 Sight 및 공격 조건 충족
        E->>P: 일관된 공격 예고 및 정상 Attack
    else 단서 약화 / 대기 만료
        E->>E: 수색 또는 관찰 복귀
    end
    E->>E: 관찰된 반응만 학습
```

플레이어의 경험은 “괴물이 지금 어디 있고 무엇을 하려는지 모르겠다”에서 끝나지 않는다. 반복 조우 이후 “이 괴물은 내가 이전에 하던 행동을 기억하며, 내가 행동을 바꾸면 그 판단도 달라진다”는 인상을 주는 것이 성공 기준이다. 이를 위해 Enemy에게 **실수, 학습, 기억의 한계, 비용이 있는 전략**을 모두 부여한다.

---

## 부록 A. Phase 0 구현 전 체크리스트

- [ ] 최신 `EnemyStateType.h` 및 모든 switch 분기/상태 전환 진입점을 목록화한다.
- [ ] SightLost/TargetMemory/Investigate의 현재 우선순위를 소스와 PIE에서 대조한다.
- [ ] `GetTrackedTarget()`/실시간 Actor 위치/Focus 조회가 Sight 밖에서 사용하는 경로를 감사한다.
- [ ] 현재 이동, 회피, 피격, 방어 및 공격 타이밍의 기준 영상을 확보한다.
- [ ] Door breach와 Room 비상 잠금, Gas/Oxygen 상태의 구체 API와 이벤트를 확인한다.
- [ ] 조명, 소음, 혈흔, 탐지기의 감지 신뢰도 및 중복 이벤트 경로를 확인한다.
- [ ] 전략 모드 feature flag 및 레거시 fallback 경로를 준비한다.
- [ ] 테스트용 Room 3~4개와 복도, 문, 광원, 은폐 후보, 지정된 경로를 가진 테스트 맵을 마련한다.
- [ ] 결정/이동/Trace 기준 프로파일을 기록한다.
- [ ] 최신 프로젝트의 Docs 경로/기존 Enemy AI 분석 문서와 본 설계서를 함께 정리한다.
