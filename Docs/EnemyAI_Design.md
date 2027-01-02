# Enemy AI 설계서 — 지능형 크리쳐와 심리전

| 항목 | 내용 |
| --- | --- |
| 프로젝트 | Unreal Engine FPS (`FPS_BORANAGAJIN`) |
| 목표 엔진 | Unreal Engine 5.7 / C++ 중심 |
| 문서 버전 | 1.40 (발전기와 온도 유지장치 조작) |
| 작성일 | 2026-12-21 (v1.0), 2026-12-21 (v1.1 개정), 2026-12-22 (v1.2 구현 현황), 2026-12-22 (v1.3 Phase 4), 2026-12-22 (v1.4 Phase 5), 2026-12-26 (v1.5 Flee 수정), 2026-12-26 (v1.6 Patrol 수정), 2026-12-26 (v1.7 문 열기), 2026-12-26 (v1.8 Hearing 설명), 2026-12-26 (v1.9 도착 판정 수정), 2026-12-26 (v1.10 Flee 중 문 열기), 2026-12-27 (v1.11 문소리 반응), 2026-12-28 (v1.12 섬광탄과 연막탄), 2026-12-28 (v1.13 소음기 총성), 2026-12-28 (v1.14 화염병과 불길), 2026-12-29 (v1.15 자동문 통과), 2026-12-29 (v1.16 가스 분사에 당황), 2026-12-29 (v1.17 플레어의 빛), 2026-12-29 (v1.18 케미라이트 조사), 2026-12-30 (v1.19 방 온도), 2026-12-30 (v1.20 수리 소음), 2026-12-30 (v1.21 숨소리), 2026-12-30 (v1.22 조준 회피), 2026-12-31 (v1.23 부위별 피격 반응), 2026-12-31 (v1.24 총성 거리), 2027-01-01 (v1.35 머리 회전), 2027-01-01 (v1.36 캐비닛 수색), 2027-01-01 (v1.37 보관 박스 소리), 2027-01-01 (v1.38 공격 모션), 2027-01-02 (v1.39 플레이어 근접 무기), 2027-01-02 (v1.40 발전기와 온도 유지장치 조작) |
| 코드 기준 | Git `c5a5159` (Enemy 관련 소스는 `8af2420` 이후 변경 없음) |
| 대상 | 우주선 내부의 고지능 괴물 크리쳐 Enemy AI |
| 권장 경로 | `Docs/EnemyAI_Design.md` |

> **핵심 목표:** 플레이어가 괴물을 관찰하고 대응 방법을 학습하는 동시에 괴물도 플레이어에게서 관찰한 정보를 학습하여 전략을 바꾸는 FPS 공포 게임. 괴물의 지능은 전지적 위치 추적이 아니라 불완전한 정보에 기반한 합리적 판단, 환경 활용, 행동의 다양성, 그리고 상호 기만으로 표현한다.

## 0. 문서 범위와 기존 시스템 확인

이 문서는 행동 패턴을 실제 개발 가능한 아키텍처, 데이터, State 전환, 알고리즘, 작업 단위 및 검증 기준으로 구체화한다. 실제 C++ 수정은 포함하지 않는다.

v1.0은 저장소 없이 2026-11-22 스냅샷으로 작성했다. **v1.1에서는 실제 저장소(`c5a5159`)의 Enemy 소스와 [EnemyStateMachine_Analysis.md](EnemyStateMachine_Analysis.md)(2026-12-19, `8af2420` 기준)를 대조했다.** 분석서 작성 이후 Enemy 관련 C++ 파일은 변경되지 않았으므로 분석서의 상태 전환표, 수치, 잠재 문제 목록을 그대로 기준선으로 사용한다. 대조 결과 바뀐 가정은 §0.3, 구현 전에 정리해야 할 문제는 §0.4, 기존 FSM에 새 계층을 붙이는 구체적인 방법은 §2.5, 단계별 구현 계획은 §12에 정리했다.

### 0.1. 대조한 실제 코드

| 영역 | 파일 (`Source/FPS_BoranagaJin/` 기준) | 확인 내용 |
| --- | --- | --- |
| State enum | `Public/Characters/Enemies/EnemyStateType.h` | 12개 상태 `Idle, Patrol, Chase, Attack, Investigate, TrackBlood, Flee, Hide, Recover, Dead, EvadeImpact, BreachDoor` (이 순서로 uint8 값 고정) |
| FSM | `Public·Private/Characters/Enemies/EnemyStateMachineComponent.h/.cpp` (847줄 / 3,979줄) | `SetState` 호출 62곳, `EnterState/ExitState/UpdateState` switch, 시야 기억·총성·빛·혈흔·문 파괴·지그재그·Flee 전부 한 컴포넌트 |
| Controller | `.../AIControllers/EnemyBaseAIController.h/.cpp` | Sight 콜백이 `SM->OnTargetFound()` 후 `SM->SetState(Chase)` 직접 호출(228–235행), 일반 Hearing이 `SetState(Investigate)` 직접 호출(381행). 위치 이동 API `MoveToLocationPoint_Upgrade`, `MoveToTarget`, `StopAIMovement` |
| Enemy | `EnemyBase.h/.cpp`, `EnemyMonsterA` | `OnDeath`/`Die`/`OnDamagedBy`에서 `SetState` 3곳. `AttackRange 200`, `AttackCooldown 1.5`, `LoseTargetDistance` |
| 설정 | `EnemyStateMachineSettings.h`, `EnemyAIControllerSettings.h` | `FTableRowBase` Row, `ReloadSettingsFromDataTable()`로 BeginPlay에 복사 |
| 표현 | `SoundSystem/EnemyAudioComponent.cpp`, `EnemyAudioEvent.h`, `Animations/EnemyAnimInstance` | 상태별 switch 2곳(349행, 507행). `EEnemyAudioEvent`에 Investigate/Alert/ChaseStart/Attack/Flee/Hide/Recover 등 15개 |
| 구 BT 자산 | `BTT_MoveToTarget`, `BTS_CalculateDistanceToAttackTarget`, `BTD_IsWithinIdealRadius`, `BT_Enemy/BB_Enemy` | C++ FSM에서 `RunBehaviorTree` 호출 없음. 신규 설계에서 사용하지 않음 |
| 테스트 | `Private/**/**Tests.cpp` | `IMPLEMENT_SIMPLE_AUTOMATION_TEST(..., "FPS.<Area>.<Name>", ...)` 패턴 사용 중 (Lean, ItemSpawn, Inventory 등) |

### 0.2. 재사용할 기능 (실제 API)

| 기존 기능 | 실제 API / 위치 | 설계 방향 |
| --- | --- | --- |
| Sight + 가스 필터 (v1.12부터 연막과 섬광 실명, v1.16부터 가스 분사 시야 방해도 여기서 걸러짐, §12.18, §12.21) | `AEnemyBaseAIController::ApplyGasFilteredSight` → `SM::OnTargetFound/OnTargetMissed` | Evidence `SightConfirmed/SightLost`로 이중 기록. 전략 모드에서는 Sight 직후 Chase 강제를 결정 계층으로 위임 (§2.5.3) |
| 일반 Hearing | `HandleHearingStimulus` → `SM::SetLastHeardLocation` + `SetState(Investigate)` | Evidence `Hearing`. 전환은 `RequestStateTransition` 경유 |
| 전투 소음 | `UEnemyCombatNoiseSubsystem` 태그 → `NotifyGunshotHeard`, `NotifyProjectileImpactHeard` | 가청도·오차 반경이 이미 계산되므로 Evidence의 `Confidence`, `ErrorRadiusCm`에 그대로 사용 |
| 플레이어 조명 | `UEnemyLightSourceSubsystem` → Controller 빔 샘플링 → `NotifyPlayerLightObserved` | Evidence `LightCue`. 직접 발광원(0.5)/간접 패치(0.25) 보간 계수를 신뢰도 차등에 사용 |
| 혈흔 | `ABloodStainActor`(`TrailOwner`, `SequenceIndex`), `SM::TryAcquireBloodTrail` | Evidence `BloodTrace`. 현재 `TActorIterator` 전역 순회는 Phase 0/2에서 비용 개선 |
| 시야 기억 | `HasPriorityPlayerPositionMemory()`, `GetPriorityPlayerMemoryLocation()`, `TargetMemoryDuration 3s` | 의미 유지. Room belief의 초기값으로 사용 |
| 문 파괴 | `TryBeginDoorBreach`, `ADestructibleDoor::CanEnemyBreachDoor`, `IsEmergencyLocked` | 이동 장애 처리 유지. 단, ControlPanel로 열 수 있는 문은 먼저 연다(v1.7, §12.14). 신규 State 이동 중에도 같은 함수 호출 |
| 방어 | `Flee/Hide/Recover`, `FindHideLocation_Upgrade`, `IsLocationHiddenFromActor` | `GenuineRetreat` 전략의 실행부. 단 §0.4의 라이브 위치 누출부터 수정 |
| Room | `ARoom`(= `AOxygenVolume`): `Doors`, `ManualNeighbors`, `AutomaticNeighborDistance`, `OnEmergencyPhaseChanged()`, `ContainsObjectPoint()` / `UGasSystemSubsystem::FindRoomAt(Point)` | 공간 그래프의 노드와 Door 간선. 읽기 전용 getter만 추가 (§12 Step 2-1) |
| 조명 | `ADestructibleLight::TurnOffLight/SetLightEnabled/IsLightOn`, `ADestructibleObject` 피해 경로 | 환경 조작(Phase 5)은 피해 또는 공개 API에 위임 |
| 경보 | `ASiren::IsSirenActive`, `SetTriggerActive` | 경보는 실제 재생되는 소리를 Hearing으로만 인지 |
| 오디오 | `UEnemyAudioComponent::NotifyStateChanged`, `EEnemyAudioEvent` | 신규 State용 이벤트 추가 (§12 Step 3-9) |
| 저장 | `USaveGameSubsystem`, `Public/Interface/SaveableActorInterface.h` | **Enemy는 현재 저장 대상이 아님.** AI 기억 저장은 Enemy 저장 도입 이후로 미룸 (§0.3) |

### 0.3. v1.0 가정 중 실제 코드와 다른 점

| v1.0 가정 | 실제 확인 결과 | 설계 수정 |
| --- | --- | --- |
| `AGenerator`가 존재 | v1.1 시점에는 발전기 클래스 없음. **v1.2: `APowerGenerator`·`AEmergencyLight`가 추가됨(커밋 `9b72723`)** | MVP 범위에서는 계속 제외. Phase 5 환경 통합 때 `APowerGenerator`를 상호작용 대상으로 재검토 |
| ScanDetector가 Enemy가 감지할 신호를 줄 수 있음 | `ASphericalScanDetector`는 Pawn을 스캔할 뿐 AI 자극(Noise/Visual)을 발생시키지 않음 | Detector 회피는 **탐지기에 관찰 가능한 신호(스캔 펄스 소음 등)를 먼저 추가**해야 가능. Phase 7로 유지 |
| SaveGameSubsystem으로 AI 기억 저장 | `AEnemyBase`가 `ISaveableActorInterface`를 구현하지 않음. Enemy 위치·HP도 저장되지 않음 | AI 기억 저장은 "Enemy 저장 도입" 이후. Phase 0~6에서는 저장을 고려하지 않음 |
| Room 그래프는 새로 정의 | `ARoom`이 이미 `Doors`, `ManualNeighbors`, 자동 인접 거리(100cm)를 가스 전파용으로 보유 | 새 그래프를 만들지 않고 Room 데이터를 읽어 구축. Room이 없는 복도용으로만 `AEnemySearchZone` 추가 |
| 소스 경로 `Source/FPS_BORANAGAJIN/Characters/...` | 실제 경로는 `Source/FPS_BoranagaJin/Public·Private/Characters/Enemies/...` | §10.1 파일 배치 수정 |
| `EvadeImpact` 후 혈흔 복귀 가능 | `ExitState(TrackBlood)`가 혈흔 정보를 지워 사실상 도달 불가 | 신규 설계에서는 혈흔 복귀를 `Search`가 대신함 |

### 0.4. Phase 0 감사 결과: 신규 계층 전에 정리할 문제

#### 0.4.1. 정보 공정성 위반 (Sight 없이 라이브 위치 사용)

| 위치 (SM.cpp 행) | 현재 동작 | 문제 | 수정 방향 |
| --- | --- | --- | --- |
| `BeginFlee` 1148, 1163 / `UpdateFlee` 1861–1887 / `UpdateHide` 1909–1916 / `UpdateRecover` 1948–1955 | 피해 Instigator를 `TargetActor`에 넣고 `FindHideLocation_Upgrade(TargetActor)`, `IsLocationHiddenFromActor(..., TargetActor)`로 **매 Tick 실제 플레이어 위치**에서 Trace | 보이지 않는 플레이어 위치를 따라 은신점이 계속 갱신됨. 벽 너머 플레이어 이동을 아는 것과 같음 | `ThreatActor`(약참조)와 `LastKnownThreatLocation`(스냅샷)을 분리. Sight가 없으면 스냅샷 위치 기준으로 가림 검사. 단, Enemy가 **실제로 다시 보이는지**(플레이어가 Enemy를 보고 있는지)는 Sight 이벤트로만 판정 |
| `ShouldLoseTarget` 2018–2027 | 시야 없을 때 `TargetActor->GetActorLocation()`과의 거리로 포기 판단 | 라이브 거리 사용 | `LastSeenTargetLocation` 기준으로 변경 (현재 visible이면 false 유지) |
| `EnemyBase::OnDamagedBy` 170 | 즉시 `SetState(Chase)` (현재 `ReceiveDamage`에서는 주석 처리) | 재활성화되면 Instigator 기반 전지적 추적 | 삭제 또는 `RequestStateTransition` + Damage Evidence로 대체 |

`RotateToTarget`(2813), `IsTargetInAttackRange`(1998), `BreachDoor`(1597), 지그재그(3392–3607)는 `bTargetCurrentlyVisible`이 참일 때만 실제 위치를 사용하므로 유지한다.

#### 0.4.2. 선행 버그 (분석서 §9 중 신규 계층에 직접 영향)

| ID | 문제 | 영향 | 처리 Step |
| --- | --- | --- | --- |
| B1 | 최초 Idle의 `EnterState` 누락 (CurrentState 기본값 Idle, `SetState(Idle)`은 같은 상태라 무시) | 첫 전략 평가 시 Idle 타이머/회전 상태가 비어 있음 | 0-3 |
| B2 | `OnDeath`는 `SetState(Dead)`만, `Die()`(감지·충돌·Ragdoll·LifeSpan)는 별도 | 사망 후 Decision 타이머/예약 정리 경로가 둘로 갈림 | 0-4 |
| B3 | Chase 스태미나 부족 → Patrol → 다음 Tick SP로 Chase 반복 | 전략 평가가 진동하는 상태를 입력으로 받음 | 0-6 |
| B4 | `TargetActor`가 시각 타깃과 위협 대상을 겸함 | §0.4.1 누출의 원인. Context의 `bSightConfirmed`가 오염됨 | 0-5 |
| B5 | `FindNextBloodStain` 루프 안 `UE_LOG(LogTemp, Error, ...)` (3874행) | 혈흔 탐색마다 Error 로그 폭주, 프로파일 왜곡 | 0-2 |
| B6 | `SetState`에 허용 전환/사망 가드 없음, 전환 사유 기록 없음 | 신규 State 추가 시 디버깅 불가 | 0-3 |
| B7 | Dead 진입 시 `TargetDurationTimerHandle` 등 타이머 일괄 정리 없음 | 사망 후 `StopChase` 콜백이 상태 변경 시도 가능 | 0-4 |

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
- 천장/환풍구 이동, 음성 모방, 완전한 역학 학습은 별도 이동·오디오·에셋 비용이 발생하여 옵션으로 분리한다. 사다리, 벽 넘기, 점프, 웅크리기, 벽타기, 천장, 환풍구 이동은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md)에 따로 설계했다(2026-12-31). 모두 구현했다(§12.30~§12.38).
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

### 2.5. 기존 FSM 통합 방식 (v1.1 구체화)

§0.1의 실제 코드 구조를 기준으로, 신규 계층을 **기존 FSM을 갈아엎지 않고** 붙이는 방법을 정한다. 핵심은 (1) 모든 상태 변경을 한 진입점으로 모으고, (2) Sight 직후 Chase로 직행하는 두 경로만 전략 모드에서 결정 계층에 위임하며, (3) 기억 만료 후 복귀 경로를 한 함수로 합치는 것이다.

#### 2.5.1. 두 실행 모드

| 모드 | 조건 | 동작 |
| --- | --- | --- |
| Legacy | `bEnableStrategicAI == false` (기본값) 또는 `UEnemyDecisionComponent` 없음 | 현재 FSM과 100% 동일. Evidence/Memory는 기록만 한다(관찰·디버그용) |
| Strategic | 플래그 true + Decision 컴포넌트 유효 | P0~P4 전환은 기존 FSM 규칙 그대로, P5(전략) 전환만 Decision이 결정 |

모드 판정은 `UEnemyStateMachineComponent::IsStrategicModeActive()` 하나로 통일하고, 콘솔 변수 `ai.Enemy.StrategicAI`(0=강제 Legacy, 1=설정 따름)로 PIE 중 즉시 비교할 수 있게 한다.

#### 2.5.2. 단일 전환 진입점 `RequestStateTransition`

```cpp
// 설계 스케치. 실제 UENUM/UFUNCTION 매크로는 구현 시 추가.
enum class EEnemyTransitionPriority : uint8
{
    Death = 0,        // P0: 사망/정리
    Emergency = 1,    // P1: EvadeImpact 등 즉각 위험
    Survival = 2,     // P2: Flee/Hide/Recover
    Invalidation = 3, // P3: 목표 무효, 이동 실패, 시간 초과, 기억 만료
    ForcedCombat = 4, // P4: 근접 확인 타깃, 공격 범위, 피격 중 교전
    Strategy = 5      // P5: Decision이 제출한 계획
};

enum class EEnemyTransitionReason : uint8
{
    Initial, SightAcquired, SightMemoryExpired, HearingClue, CombatNoiseClue, LightClue,
    BloodFound, BloodLost, ImpactHazard, DamageFlee, HideReached, RecoveryDone,
    AttackRange, AttackRangeLost, StaminaExhausted, DoorBlocked, DoorFinished,
    PatrolTimer, InvestigateFinished, PlanIntent, PlanFinished, PlanFailed, Death
};

bool RequestStateTransition(EEnemyStateType NewState,
                            EEnemyTransitionReason Reason,
                            EEnemyTransitionPriority Priority,
                            int32 PlanId = INDEX_NONE);
```

- **처리 순서:** `Dead`이면 거부(종료 상태) → 커밋 구간(공격 판정 직전 0.2초, 환경 상호작용 실행 중)이면 P0~P2만 허용 → 현재 계획의 `MinimumPlanCommitTime` 안이면 P5 거부 → `SetState` 호출(private로 내림) → 전환 기록.
- **전환 기록:** 최근 32개를 링 버퍼(`FEnemyTransitionRecord { Time, From, To, Reason, Priority, PlanId }`)로 보관하고 `ai.Enemy.LogTransitions 1`일 때만 `LogEnemyAI`로 출력한다.
- **기존 67곳(SM 62, Controller 2, EnemyBase 3)의 `SetState` 호출은 Step 0-3에서 기계적으로 치환**한다. 이 단계에서는 사유와 우선순위만 붙이고 동작은 바꾸지 않는다. Controller(228–235, 381행)와 `EnemyBase`(157, 170, 231행)도 포함한다.
- `SetState`의 BlueprintCallable 공개는 하지 않는다. 디버그용 강제 전환이 필요하면 `DebugForceState(NewState)`를 별도로 둔다(`!UE_BUILD_SHIPPING`).

#### 2.5.3. Sight 획득 경로 (전략 모드에서 바뀌는 유일한 감각 경로)

현재 `AEnemyBaseAIController::ApplyGasFilteredSight`는 Sight를 얻으면 `OnTargetFound()` 후 방어 상태와 `BreachDoor`를 제외하고 곧바로 `SetState(Chase)`를 호출한다. 또 `TickComponent`(306행)와 `UpdateIdle/UpdatePatrol`(1338–1365행)은 SP가 있으면 Chase로 바꾼다. 전략 모드에서는 이 세 경로를 다음 함수로 모은다.

```cpp
// 전략 모드에서만 Chase 직행 대신 호출.
void UEnemyStateMachineComponent::HandleSightAcquired(EEnemyTransitionReason Reason);
```

| 현재 상태 | Legacy | Strategic |
| --- | --- | --- |
| Flee / Hide / Recover | 위협 갱신만 (유지) | 동일 |
| BreachDoor | 유지 | 동일 |
| Chase / Attack | 유지 (같은 타깃) | 동일 |
| EvadeImpact | Chase | 동일 (P1 회피 후 기존 규칙) |
| Idle / Patrol / Investigate / TrackBlood / Search | Chase | **강제 교전 조건**이면 Chase(P4), 아니면 `Decision->RequestEvaluation(SightAcquired)` 후 결정 전까지 현재 상태 유지 + 이동 정지 + 타깃 방향 회전 |
| Observe / Stalk / Relocate / AmbushWait / Deceive | (해당 없음) | 현재 계획 유지. Decision이 다음 평가에서 계획 갱신 |

**강제 교전 조건 (P4):** 아래 중 하나라도 참이면 전략 평가 없이 Chase한다. 전략 AI가 "가까이서 보고도 멈춰 서는" 상황을 막는다.

1. 수평 거리 ≤ `ForcedEngageDistance` (기본값은 기존 `DirectChaseOverrideDistance` 600cm 재사용)
2. 최근 `ForcedEngageAfterDamageWindow`(기본 3초) 안에 실제 피해를 받음
3. 이미 공격 범위(`Enemy->AttackRange`) 안
4. 성격 설정 `bAlwaysEngageOnSight`(Hunter 디버그용)

Decision 평가는 Sight 이벤트에서 **같은 프레임에 동기 호출하지 않고** 다음 Tick에 처리하도록 큐에 넣는다(재진입 방지). 결정이 0.5초 안에 나오지 않으면 안전장치로 Chase한다.

#### 2.5.4. 복귀 경로 통합 `ReturnToPassiveBehavior`

현재 "순찰점이 있으면 Patrol, 없으면 Idle" 분기가 `StopChase`, `OnInvestigateWaitFinished`, `ReturnFromBloodTracking`, `FinishImpactEvasion`, `FinishDoorBreach`, `ReturnToPreviousBehavior` 6곳에 흩어져 있다. 이를 하나로 합친다.

```cpp
void ReturnToPassiveBehavior(EEnemyTransitionReason Reason);
// Legacy: 기존 분기 그대로 (SP → Chase, 단서 → Investigate, 순찰점 → Patrol, 그 외 Idle)
// Strategic: SP → Chase, 단서 → Investigate, Room belief 유효 → Search, 그 외 Decision 평가
```

Step 0-3에서 함수만 추출해 동작을 유지하고, Step 2-7에서 Strategic 분기에 `Search`를 연결한다.

#### 2.5.5. 신규 State 추가 위치와 수정해야 할 switch

신규 State는 **기존 값 뒤에 append**한다. `EEnemyStateType`은 `uint8`이며 ABP, DataTable, 디버그가 값을 참조할 수 있으므로 기존 12개 값의 순서를 바꾸지 않는다.

| 값 | State | 도입 Step | 기본 속도(cm/s) | 정지 상태 여부 |
| ---: | --- | --- | ---: | --- |
| 12 | `Search` | 2-7 | 300 | 아니오 |
| 13 | `Observe` | 3-5 | 0 (재배치 시 120) | 예 |
| 14 | `Stalk` | 3-6 | 200 | 아니오 |
| 15 | `Relocate` | 3-7 | 360 | 아니오 |
| 16 | `AmbushWait` | 3-7 | 0 | 예 |
| 17 | `Deceive` | 4-1 | 하위 Action별 (Feint 520, FakeRetreat 420, Reveal 160) | 하위 Action별 |
| 18 | `InteractEnvironment` | 5-2 | 230 | 접근 후 예 |

State 하나를 추가할 때마다 아래 지점을 모두 수정한다. Step 2-7에서 이 표를 코드 주석(`// EnemyState switch site`)으로 표시해 두면 이후 추가가 쉬워진다.

| 파일 | 지점 |
| --- | --- |
| `EnemyStateType.h` | enum 값 + `DisplayName` |
| `EnemyStateMachineComponent.cpp` | `EnterState`, `ExitState`, `UpdateState`, `SelectBaseMovementSpeed`, `IsStationaryMovementState`, `IsDefensiveState`(신규는 모두 false), `DrawDebug` 상태 문자열 |
| `EnemyStateMachineComponent.h` | `Update<State>` 선언, 속도 UPROPERTY, 상태 전용 런타임 필드 |
| `EnemyStateMachineSettings.h/.cpp` | 속도·시간 필드 + `ReloadSettingsFromDataTable` 복사 |
| `EnemyAudioComponent.cpp` | `NotifyStateChanged` switch. 호흡은 v1.21부터 `EnemyBreathingComponent.cpp`의 `FEnemyBreathStateLoads::Get`(§12.26) |
| `EnemyAnimInstance` / ABP | 상태 enum → 자세(낮은 자세, 정지 관찰 등) 매핑 (에디터 작업) |
| `EnemyBaseAIController.cpp` | `ApplyGasFilteredSight`의 상태 예외 목록, `HandleHearingStimulus`의 "조사 전환 허용 상태" 목록 |
| `SM::NotifyProjectileImpactHeard` / `NotifyDamageReceived` | 상태별 예외 분기에 신규 State 포함 여부 결정 |

#### 2.5.6. Intent 제출과 이동 결과 보고

```cpp
struct FEnemyActionIntent
{
    int32 PlanId = INDEX_NONE;
    EEnemyStrategy Strategy = EEnemyStrategy::Patrol;
    EEnemyStateType ExecState = EEnemyStateType::Patrol;
    uint8 SubAction = 0;                       // Deceive 등 하위 Action
    FVector GoalLocation = FVector::ZeroVector;
    FVector FacingDirection = FVector::ZeroVector;
    TWeakObjectPtr<AEnemyTacticalPoint> TacticalPoint;
    float StartTime = 0.f;
    float ExpireTime = 0.f;                    // 게임 시간
};

enum class EEnemyPlanResult : uint8
{
    Succeeded, Unreachable, Blocked, Interrupted, Timeout, InvalidGoal, Preempted, Exposed
};

// SM
bool SubmitIntent(const FEnemyActionIntent& Intent);           // P5 전환 요청 포함
DECLARE_MULTICAST_DELEGATE_TwoParams(FOnEnemyPlanFinished, int32 /*PlanId*/, EEnemyPlanResult);
FOnEnemyPlanFinished OnPlanFinished;
```

- 이동 결과 식별을 위해 Controller의 `MoveToLocationPoint_Upgrade`가 `FAIRequestID`를 반환하도록 바꾸고, 기존 `OnMoveCompleted` 오버라이드에서 `OnLocationMoveFinished(RequestID, Result)`를 브로드캐스트한다. Chase 전용 캐시(`ResetChaseMoveCache`)와 섞지 않는다.
- SM은 `ActiveIntent.PlanId`와 `ActiveMoveRequestId`가 모두 일치할 때만 결과를 처리한다(테스트 S03).
- P0~P4 전환으로 계획이 끊기면 SM이 `Preempted`를 보고한다. Decision은 같은 계획을 자동 재개하지 않고 다음 평가에서 다시 고른다.

#### 2.5.7. 컴포넌트 소유와 초기화 순서

| 컴포넌트 | 소유자 | 생성 | Tick |
| --- | --- | --- | --- |
| `UEnemyStateMachineComponent` | `AEnemyBase` (기존) | 생성자 (기존) | Component Tick (기존) |
| `UEnemyMemoryComponent` | `AEnemyBase` | 생성자 `CreateDefaultSubobject` | Tick 없음. 1초 정리 타이머 + 이벤트 |
| `UEnemyDecisionComponent` | `AEnemyBase` | 생성자 | Tick 없음. 0.5초 타이머 (Enemy마다 0~0.5초 랜덤 위상) |
| `UEnemyTacticalSubsystem` | World | `UWorldSubsystem` | 없음. `OnWorldBeginPlay`에서 그래프 구축 |

`BeginPlay` 순서가 보장되지 않으므로 Decision은 첫 평가 시 SM·Memory 포인터를 지연 확보하고, SM의 초기 상태 진입(Step 0-3) 이후에만 평가를 시작한다. 사망(`OnDeath`/`Die`)에서는 SM → Decision → Memory 순으로 `ShutdownAI()`를 호출해 타이머·예약·델리게이트를 정리한다.

## 3. 감각·기억·불완전한 정보

### 3.1. Evidence 정의 (의사 코드)

```cpp
// UHT 매크로/모듈 API 표기 및 실제 enum 이름은 구현 시 프로젝트와 대조한다.
enum class EEnemyEvidenceKind : uint8 {
    SightConfirmed, SightLost, Hearing, LightCue, BloodTrace,
    EnvironmentalChange, DetectorCue, Damage, ClearSearch,
    MarkerSeen // v1.18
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
| MarkerSeen (v1.18, §12.23) | 플레이어가 언젠가 놓은 케미라이트의 위치 | 플레이어가 지금 그 근처에 있다고 판단 |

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

### 3.4. Hearing 인지 시스템 (현재 구현)

이 절은 설계안이 아니라 **2026-12-27 현재 코드의 동작**을 정리한 것이다. 수치는 `BP_EnemyMonster_B`가 사용하는 `DT_EnemyAIController`, `DT_EnemyStateMachine`의 `Enemy_A` 행과 플레이어·무기 블루프린트에서 읽은 실제 값이다.

핵심 원칙은 하나다. **소리는 조사 단서일 뿐이다.** 소리만으로는 `TargetActor`가 지정되지 않으며, 소리를 낸 Actor의 실제 위치도 읽지 않는다. 추적(Chase)은 시각으로 확인한 기억이 있을 때만 시작한다.

#### 3.4.1. 전체 흐름

```mermaid
flowchart TD
    A[발소리, 착지, 재장전, 문] -->|ReportNoiseEvent 직접 호출| P[UAISense_Hearing<br/>거리 판정]
    B[총성, 착탄, 투척물 작동] --> L[UEnemyCombatNoiseLibrary]
    L --> T[UEnemyCombatNoiseSubsystem<br/>CN_ 태그로 종류와 탄도 저장]
    L -->|CN_ 태그를 붙여 보고| P
    P --> H[AEnemyBaseAIController<br/>HandleHearingStimulus]
    H -->|일반 소리| G[SetLastHeardLocation<br/>실제 소리 위치]
    H -->|총성| N[NotifyGunshotHeard<br/>오차가 있는 추정 위치]
    H -->|착탄, 작동| I[NotifyProjectileImpactHeard<br/>회피 또는 추정 보정]
    G --> S[Investigate 또는 전략 재평가]
    N --> S
    I --> E[EvadeImpact, 지그재그 추적, Investigate]
    G & N & I -.-> M[UEnemyMemoryComponent<br/>Hearing Evidence, Room Belief]
```

| 단계 | 담당 | 역할 |
| --- | --- | --- |
| 발생 | `UFootstepComponent`, `ADestructibleDoor`, `ADestructibleContainer`, `AWeapon`, `AProjectile`, `AThrowableWeaponProjectile`, `UEnemyDisturbablePropComponent` | 소리 위치, 크기(Loudness), 최대 거리, 태그를 보고 |
| 전투 소음 보관 | `UEnemyCombatNoiseLibrary`, `UEnemyCombatNoiseSubsystem` | 종류, 진행 방향, 발생자를 5초간 보관. 태그는 최대 4096개를 재사용하고, 위치와 발생자가 맞지 않으면 무시 |
| 감지 | `UAISense_Hearing` (엔진) | 거리만으로 1차 판정 |
| 분류 | `AEnemyBaseAIController::HandleHearingStimulus` | 자기 소리와 Enemy 소리 제외, 태그별 분기 |
| 판단 | `UEnemyStateMachineComponent` | 전투 소음의 가청도와 추정 위치 계산, 상태 전환 |
| 기억 | `UEnemyMemoryComponent` | Hearing Evidence 저장, Room Belief 갱신 |

사운드 재생과 AI 청각은 별개다(§8.3). 플레이어에게 들리는 소리라도 `ReportNoiseEvent`를 부르지 않으면 Enemy는 듣지 못한다.

#### 3.4.2. Enemy가 듣는 소리

엔진은 귀(Enemy의 눈 높이, 바닥에서 약 184cm)와 소리 사이의 3차원 거리가 아래 값보다 작을 때 감지한다.

$$d \le \min(\text{HearingRange},\ \text{MaxRange}) \times \text{Loudness}$$

`HearingRange`는 3500cm다. Loudness는 소리의 세기이면서 **거리에 곱해지는 배율**이다.

| 소리 | 태그 | Loudness | MaxRange | 감지 거리 |
| --- | --- | --- | --- | --- |
| 걷기 | `Footstep` | 1.0 | 1000 | 10m |
| 달리기 | `Footstep` | 1.6 | 1000 | 16m |
| 앉아 걷기 | `Footstep` | 0.3 | 1000 | 3m (수평 약 2.4m) |
| 엎드려 이동 | `Footstep` | 0.2 | 1000 | 2m (수평 약 0.8m) |
| 착지 | `Footstep` | 1.0~2.0 (낙하 속도) | 1000 | 10~20m |
| 재장전 | `Reloading` | 0.5 | 800 | 4m |
| 문 열기 | `Door` | 1.0 | 1200 | 12m |
| 문 닫기 | `Door` | 1.2 | 1200 | 14.4m |
| 캐비닛 문 열기 / 닫기 | `Door` | 1.0 / 1.2 | 400 | 4m / 4.8m |
| 보관 박스, 철제 사물함 열기 / 닫기 | `Container` | 1.0 / 1.2 | 800 | 8m / 9.6m (§12.41) |
| 총성 (저격총 제외) | `CN_` (Gunshot) | 2.5 | 3000 | 75m, 이후 3.4.3의 2차 판정 |
| 총성 (저격총) | `CN_` (Gunshot) | 3.0 | 6000 | 105m, 이후 3.4.3의 2차 판정으로 다른 총과 같음 |
| 총성 (소음기) | `CN_` (Gunshot) | 0.5 | 3000 | 15m, 이후 3.4.3의 2차 판정으로 약 14.1m |
| 탄환 착탄 | `CN_` (ProjectileImpact) | 2.0 | 2500 | 50m, 이후 3.4.3의 2차 판정으로 약 47m |
| 투척물 충돌 | `CN_` (ProjectileImpact, 방향 추정 안 함) | 2.0 | 2500 | 위와 같음 |
| 수류탄, 섬광탄, 연막탄 작동 | `CN_` (PayloadActivation) | 2.0 | 2500 | 위와 같음 |
| 캐비닛 안의 거친 숨 | `Breath` | 1.0 | 400 | 4m. 지치거나 크게 다쳤을 때만 (§12.40) |
| Enemy가 건드린 물리 소품 | `EnemyProp` | 1.0 | 1500 | Enemy 소리로 분류되어 무시됨 |

- 발소리 값은 게이트 기준 속도로 움직일 때다. 더 느리게 걸으면 속도 비율만큼 줄어든다.
- 샷건은 산탄 수와 상관없이 총성 1회로 보고한다.
- 문은 플레이어가 움직였을 때만 단서가 된다. 자세한 규칙은 §12.17에 있다.
- 닫힌 캐비닛 안에서 난 소리는 조사 대신 그 캐비닛을 여는 행동으로 이어진다(§12.40).
- **듣지 못하는 소리:** 캐비닛 밖의 플레이어 숨소리, 저절로 움직인 문(비상 폐쇄, 엘리베이터, ExitDoor 잠금 해제), 문이 멈추거나 부서지는 소리, 사이렌, 유리창, 발전기, 투척 동작은 AI 청각 이벤트를 보고하지 않는다. 다만 투척물의 충돌과 작동은 듣는다. Enemy 발소리도 `bReportNoise`가 꺼져 있어 보고하지 않는다.
- 엔진 단계에서는 벽을 고려하지 않는다. `LoSHearingRange`는 설정에 있지만 UE 5.7의 `UAISense_Hearing`이 사용하지 않으므로 바꿔도 효과가 없다.
- Enemy에는 팀이 설정되어 있지 않다. 다른 Enemy의 소리는 `bIgnoreEnemyGeneratedNoise`가 켜져 있고 발생자에 `Enemy` 태그가 있을 때 걸러진다.

#### 3.4.3. 전투 소음의 가청도와 위치 추정

전투 소음은 `TryHearCombatNoise`에서 한 번 더 판정한다. 귀 위치는 Enemy 중심에서 위로 75cm다.

$$R = \min(\text{CombatHearingRange},\ \text{MaxRange} \times \text{Loudness}) = \min(7500,\ 7500) = 7500\text{cm}$$

$$A = \left(1 - \frac{d}{R}\right) \times \begin{cases}1 & \text{가려지지 않음}\\ 0.55 & \text{사이에 벽이 있음}\end{cases}$$

`A`가 `MinimumAudibility`(0.06) 이상이면 들은 것으로 본다. 벽은 `ECC_Visibility` 트레이스로 확인하고, 소리 위치 35cm 이내의 충돌은 벽으로 치지 않는다. 결과적으로 총성의 최대 거리는 트인 곳에서 약 70.5m, 벽 너머에서 약 66.8m다(v1.24에서 확대. 전에는 약 47m, 44.5m). 소음기를 붙인 총성은 `R`이 1500cm가 되어 각각 약 14.1m, 13.4m다. 착탄과 투척물은 `R`이 5000cm라 약 47m, 44.5m다. 착탄 소리는 소음기의 영향을 받지 않는다.

총성 위치는 `EstimateGunshotLocation`이 방향과 거리에 오차를 넣어 추정한다. 오차 반경은 `Lerp(800, 120, A)`cm다.

| 거리 | 트인 곳 A / 오차 | 벽 너머 A / 오차 |
| --- | --- | --- |
| 10m | 0.87 / 2.1m | 0.48 / 4.8m |
| 20m | 0.73 / 3.0m | 0.40 / 5.3m |
| 30m | 0.60 / 3.9m | 0.33 / 5.8m |
| 40m | 0.47 / 4.8m | 0.26 / 6.3m |
| 60m | 0.20 / 6.6m | 0.11 / 7.3m |

- **연사:** `GunshotMemoryDuration`(10초) 안에 다시 들으면 기존 추정에 새 추정을 35% 섞는다.
- **착탄으로 보정:** 튕기지 않은 탄환의 진행 방향을 거꾸로 따라간 선 쪽으로 총성 추정을 25% 옮긴다. 보정 거리가 7m를 넘으면 쓰지 않는다.
- **착탄만 들었을 때:** 진행 방향의 반대쪽 12~22m 사이 임의 지점을 발사 위치로 추정하고 오차를 더한다.

#### 3.4.4. 소리별 반응

**일반 소리(발소리, 착지, 재장전, 문, 보관 박스).** 전달받은 실제 소리 위치를 그대로 조사 목표로 삼는다.

| 현재 상태 | 반응 |
| --- | --- |
| Idle, Patrol, TrackBlood, Search | Investigate로 전환 |
| Investigate | 목표 위치를 갱신. 도착 후 대기 중이었고 새 소리가 다른 곳에서 났다면 대기를 취소하고 다시 이동 (v1.11) |
| Observe, Stalk, Relocate, AmbushWait, Deceive, InteractEnvironment | 상태를 유지하고 전략 재평가 요청 |
| Chase, Attack, BreachDoor, EvadeImpact, Flee, Hide, Recover, Dead | 무시 |
| 플레이어를 보고 있거나 본 지 3초(`TargetMemoryDuration`) 이내 | 상태와 상관없이 무시 |

**총성.** 추정 위치를 기억하고, 새 추정이 이전 목표에서 `GunshotRetargetDistance`(1.5m) 이상 떨어졌을 때만 목표를 바꾼다.

| 현재 상태 | 반응 |
| --- | --- |
| Idle, Patrol, TrackBlood, Search, 시각 기억이 끝난 Chase·Attack | Investigate로 전환 |
| Investigate | 목표를 바꾸고, 도착 후 대기 중이었다면 대기를 취소하고 다시 이동 |
| 보고 있는 대상이 쏜 총성 | 지그재그 추적 시작(`RegisterCombatThreat`) |
| 시각 기억 있음, BreachDoor, EvadeImpact, Flee, Hide, Recover | 위치만 기억 |
| Observe, Stalk 등 전략 상태 | 위치만 기억 (3.4.7의 2번) |

**착탄과 투척물 작동.** 같은 곳(3m 이내)의 착탄은 0.35초에 한 번만 처리하고, Flee·Hide·Recover에서는 무시한다. 아래를 위에서부터 차례로 검사한다.

1. 추적 중이고 플레이어가 가까우면(`DirectChaseOverrideDistance` 5m) 회피하지 않고 계속 추적한다.
2. BreachDoor 중에는 5m 이내일 때만 회피한다.
3. 보고 있는 대상이 있고 10m 이내면 Chase를 유지하거나 Chase로 바꾸고 지그재그로 접근한다. 공격 범위 안의 Attack은 착탄이 5m 이내일 때만 바꾼다.
4. 10m(`ImpactReactionRadius`)보다 멀면, 총성 기억이 있는 Idle·Patrol·TrackBlood에서만 Investigate로 전환한다.
5. 10m 이내면 EvadeImpact로 전환해 착탄 지점에서 멀어진다. 회피 후 최근 총성 추정이 착탄 지점에서 5.6m 이상 떨어져 있으면 그곳을 조사한다.

섬광에 맞아 멈춘 동안에도 소리는 듣고 상태도 바뀔 수 있지만, 움직이는 것은 멈춤이 끝난 뒤다(v1.12, §12.18). 가스 분사에 당황한 동안도 같다(v1.16, §12.21). 조준을 피하는 동안에도 소리는 듣지만, EvadeImpact로 바뀌면 조준 회피는 바로 끝난다(v1.22, §12.27). 불길에서 빠져나오는 동안에는 착탄과 투척물 작동 소리를 무시한다(v1.14, §12.19). EvadeImpact의 회피 지점에서는 플레어의 빛 안도 제외한다(v1.17, §12.22).

#### 3.4.5. 조사(Investigate)와 기억

조사는 `LastHeardLocation`으로 500cm/s로 이동해 도착하면 1초 기다린 뒤 끝난다. 도착은 발 위치로 판정하며, 반경은 이동이 실제로 멈추는 거리(`CalculateMoveStopDistance`)다(§12.17). 12초 안에 도착하지 못하면 포기한다. 길을 막은 문은 ControlPanel로 열고(§12.14), 부수기(BreachDoor)는 최근 총성이나 빛 단서가 있을 때만 허용한다. 발소리나 문소리만으로는 문을 부수지 않는다.

모든 상태 전환과 별개로 단서는 Evidence로 남는다. 반감기는 4초, 최대 수명은 10초다.

| 출처 | Confidence | ErrorRadius | 묶음 |
| --- | --- | --- | --- |
| 일반 소리 | Loudness를 0.3~0.8로 제한 | 300cm 고정 | 없음. 소리마다 따로 기록 |
| 총성 | 가청도 A | 120~800cm | `Gunshot` + 교전 번호. 연사는 하나로 합침 |
| 방향을 아는 착탄 | A x 0.6 | 120~800cm | 총성과 같은 묶음 |
| 투척물 충돌과 작동 | 기록하지 않음 | - | - |

새 Evidence는 `ApplyEvidenceToBelief`에서 소리에 가까운 Room의 확률을 높인다. 묶인 총성은 첫 발만 반영하므로 연사가 확신을 부풀리지 않는다. 이 Room Belief는 조사 후 Search할 방을 고르거나 Stalk을 유지할지 판단할 때 쓰인다.

#### 3.4.6. 설정과 디버그

| 조정할 것 | 위치 |
| --- | --- |
| 모든 소리의 기본 감지 거리 | `DT_EnemyAIController` > `HearingRange` |
| Enemy끼리 소리 무시 | `DT_EnemyAIController` > `bIgnoreEnemyGeneratedNoise` |
| 전투 소음 거리, 벽 감쇠, 최소 가청도 | `DT_EnemyStateMachine` > `CombatHearingRange`, `OccludedSoundMultiplier`, `MinimumAudibility` |
| 총성 추정 오차와 기억 시간 | `DT_EnemyStateMachine` > `GunshotMinimumEstimateError`, `GunshotMaximumEstimateError`, `GunshotMemoryDuration` |
| 착탄 회피 거리 | `DT_EnemyStateMachine` > `ImpactReactionRadius`, `ImpactSafeDistance` |
| 플레이어 발소리 거리 | `BP_PlayerCharacter` > FootstepComponent의 `NoiseMaxRange`, 카메라 컴포넌트의 게이트별 `NoiseLoudness` |
| 문소리 | 문 블루프린트 > `Door\|Enemy AI`의 `bReportDoorNoise`, `OpenNoiseLoudness`, `CloseNoiseLoudness`, `DoorNoiseRange` |
| 총성 | 무기 블루프린트 > `FiringSoundLoudness`, `FiringSoundRange`. 소음기는 `BP_WeaponSuppressorAttachmentItem` > `NoiseLoudnessMultiplier` ([무기 부착물](WeaponAttachment_System.md) 6장) |
| 착탄과 투척물 | 발사체 블루프린트 > `ProjectileHitNoiseLoudness`, `ProjectileHitNoiseRange` |

- 전투 소음의 상한은 `CombatHearingRange`(7500)다. 총성을 더 멀리 들리게 하려면 이 값과 `FiringSoundLoudness`를 함께 올린다. 하나만 올리면 다른 쪽에 막힌다. 저격총(`BP_Weapon_SniperRifle`)만 자체 값(3.0, 6000)을 쓰지만 상한에 걸려 다른 총과 같은 거리에서 들린다.
- 재장전 소리 값(`ReloadingSoundLoudness`, `ReloadingSoundRange`)은 `Weapon.h`에만 있고 에디터에 노출되어 있지 않다.
- `ai.Enemy.DrawMemory 1`은 Hearing Evidence를 하늘색 구와 오차 원으로 표시한다. `ai.Enemy.LogTransitions 1`은 `HearingClue`, `CombatNoiseClue`, `ImpactHazard` 사유로 전환을 기록한다. 머리 위 디버그 표시를 켜면(M 키) 총성 추정 위치가 하늘색, 착탄 지점이 빨간색 구로 보인다.

#### 3.4.7. 확인된 한계와 개선 후보

코드를 읽어 확인한 내용이다. 1번은 v1.11에서 수정했고, 나머지는 게임에서 재현하거나 수정하지 않았다.

| # | 내용 | 영향 | 개선 방향 |
| --- | --- | --- | --- |
| 1 | **(v1.11에서 수정, §12.17)** 조사 지점에서 대기하는 1초 동안 들은 일반 소리는 목표만 바꾸고 대기를 취소하지 않는다. 대기가 끝나면 단서가 지워지고, 가 보지 않은 새 위치가 "확인했고 비었음"(ClearSearch)으로 기록된다. 총성은 정상 처리된다. | 바로 옆에서 난 발소리를 놓치고 그 방의 확률까지 낮춘다 | 일반 소리도 총성처럼 대기를 취소하고 다시 이동 |
| 2 | 전략 상태에서 총성을 들으면 전략 재평가를 요청하지 않는다. 발소리는 요청한다. | 매복이나 미행 중 총성에 대한 반응이 발소리보다 늦다 | `ProcessUnconfirmedInvestigationClue`에서도 재평가 요청 |
| 3 | 총성 기억이 없으면 10m보다 먼 폭발과 투척물 충돌은 상태도 기억도 바꾸지 않는다. | 던진 물건이나 먼 폭발로 Enemy를 유인할 수 없다 | 착탄 위치를 약한 조사 단서로 기록 |
| 4 | 3.4.4의 4번 조건은 총성 기억이 있는지만 보고 10초가 지났는지는 확인하지 않는다. | 오래된 총성 때문에 조사로 전환될 수 있다 | `HasRecentGunshotMemory()` 사용 |
| 5 | 일반 소리는 벽과 거리를 반영하지 않고 정확한 위치로 이동한다. Evidence의 오차 300cm는 기록용이다. | §3.1의 "추정 위치/오차" 원칙과 다르고, 벽 너머 발소리도 정확히 찾아온다 | 전투 소음의 가청도와 오차 계산을 일반 소리에도 적용 |
| 6 | 사이렌, 유리창, 발전기가 소음을 보고하지 않는다. 문은 v1.11부터 보고한다. | §0.2의 "경보는 Hearing으로 인지"가 아직 동작하지 않는다 | 실제 재생 위치에서 소음 보고 추가 |
| 7 | 전투 소음의 가청도, 위치 추정, 반응을 검증하는 자동화 테스트가 없다. 일반 소리는 v1.11에서 문소리로 감지와 반응을 테스트한다(`FPS.EnemyAI.Hearing.Door*`). | 수치나 분기를 바꿀 때 회귀를 알기 어렵다 | `FPS.EnemyAI.Hearing.*`에 전투 소음 추가 |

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
- 진로를 막은 닫힌 문은 ControlPanel로 먼저 열고, 열 수 없을 때만 `BreachDoor`를 쓴다(v1.7, §12.14).
- `BreachDoor` 실행이 끝나면 이전 State의 이름만 보고 강제 복귀하지 않고 원래 목표/계획 유효성을 검증한다.
- `TacticalPoint` 예약은 TTL과 소유 `PlanId`를 사용하며 취소/사망/레벨 종료 시 해제한다.
- 후보가 없다면 비용이 적은 유효한 기존 수색, 순찰, 실제 후퇴 중 하나로 돌아간다.

## 8. 환경 시스템 통합

### 8.1. 환경 행동 계약

환경 상태를 직접 수정하는 방식이 아닌 기존 클래스의 정상적인 상호작용 API/피해 이벤트에 위임하는 adapter를 권장한다.

```cpp
// 실제 코드가 아닌 통합 API 스케치.
enum class EEnemyEnvironmentAction : uint8 {
    DisturbProp, DamageLight, OperateDoor,   // v1.1: DisruptGenerator 삭제 (발전기 클래스 없음)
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
| (Generator) | v1.1: 발전기 클래스가 없어 범위에서 제외. v1.2: `APowerGenerator`·`AEmergencyLight`가 생겼으나 아직 범위 밖. **v1.40: Enemy가 패널로 끄고 켠다(§12.44)** | 보호 규칙은 §12.44.6 |
| Door | 문 너머 탐색 여부 판단, 선택적으로 문과 상호작용. 진로를 막은 문을 ControlPanel로 여는 것은 환경 행동이 아니라 이동의 일부다(§12.14) | 기존 이동 중 잠금/비상 잠금 및 `BreachDoor` 규칙 존중, 강제 통행 차단 금지 옵션 |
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

> 현재 구현된 청각 자극의 종류, 거리, 반응은 §3.4에 정리되어 있다.

- **Gameplay stimulus:** 기존 `UAISense_Hearing::ReportNoiseEvent` 계열의 청각 자극. 소리 종류/거리/차폐/출처 ID 정보. 플레이어의 위치를 직접 넘겨주지 않음.
- **Presentation audio:** `UEnemyAudioComponent` 및 프로젝트 사운드 시스템의 공간 음향. 실제 위치에 붙은 발소리, 포효, 숨소리, 환경음. 소리 출력과 AI 감각 이벤트는 분리하되 동일한 행동에서 중복 보고하지 않음.
- 자신이 만들어 낸 소리나 팀원이 공유한 알려진 신호는 출처 정보로 필터링한다. 플레이어에게는 방향성과 공간적 일관성을 제공한다. 단순한 무작위로 공간에 존재하지 않는 Enemy의 소리를 넣는 것은 별도 공포 연출로 구분한다.
- 동시 발음 제한(Concurrency 설정), 조용한 이동의 실제 볼륨/청각 반경 조정, 개체별 반복 사운드 Cooldown을 권장한다. 최신 사운드 API 및 에셋 연결 방식은 Phase 0에서 확인한다.

## 9. 탐지기, 협력 AI, Horror Director

### 9.1. Detector Avoidance

탐지기의 정확한 수학적 범위/스캔 주기는 원칙적으로 AI에게 공개되지 않는다. 기존 Spherical/RectangularScanDetector가 Enemy에게 실제 감지 가능한 신호(가시 스캔, 근거리 소리, 자신의 탐지 발생에 따른 게임 내 반응 등)를 제공하는지 확인한다. 그런 단서가 없다면 AI는 회피 전략을 사용하지 않는다.

> **v1.1 확인:** 현재 `ASphericalScanDetector::Scan()`은 Trace로 Pawn을 기록하고 홀로그램을 갱신할 뿐, `ReportNoiseEvent`나 Enemy가 볼 수 있는 시각 신호를 만들지 않는다. 따라서 Detector 회피를 하려면 먼저 탐지기 쪽에 "스캔 펄스" 자극(예: 스캔 시작 시 `UEnemyCombatNoiseLibrary`와 같은 방식의 `CN_ScanPulse` 태그 소음, 또는 Enemy Sight가 볼 수 있는 펄스 메시)을 추가해야 한다. 이 선행 작업은 §12 Step 7-1에 포함한다.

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

v1.1에서 실제 모듈 구조(`Public`/`Private` 분리, 모듈명 `FPS_BoranagaJin`)에 맞게 수정했다. 헤더는 `Public/`, 구현은 `Private/`의 같은 하위 경로에 둔다.

```text
Source/FPS_BoranagaJin/
  Public/Characters/Enemies/
    EnemyStateType.h                         [수정: State append, 2.5.5]
    EnemyStateMachineComponent.h             [수정: RequestStateTransition, SubmitIntent, 신규 State 선언]
    EnemyStateMachineSettings.h              [수정: 신규 State 속도/시간]
    EnemyAITypes.h                           [신규: 전환 사유/우선순위, 전환 기록, LogEnemyAI 선언]
    AIControllers/EnemyBaseAIController.h    [수정: 위치 이동 RequestID 반환, 이동 결과 델리게이트]
    Cognition/
      EnemyEvidence.h                        [신규: EEnemyEvidenceKind, FEnemyEvidence]
      EnemyMemoryComponent.h                 [신규]
      EnemyBeliefMath.h                      [신규: Room belief 순수 함수]
      EnemyBehaviorModel.h                   [신규, Phase 6: FObservedRate, FEnemyPlayerModel]
    Decision/
      EnemyStrategyTypes.h                   [신규: EEnemyStrategy, FEnemyActionIntent, EEnemyPlanResult]
      EnemyStrategySettings.h                [신규: FEnemyStrategySettings Row]
      EnemyUtilityEvaluator.h                [신규: 순수 계산, UObject 의존 없음]
      EnemyDecisionComponent.h               [신규]
    Tactics/
      EnemyTacticalSubsystem.h               [신규: Room 그래프, 후보 조회, 예약]
      EnemyTacticalPoint.h                   [신규: 배치형 관찰/매복/수색 지점]
      EnemySearchZone.h                      [신규: Room이 없는 복도용 볼륨]
      EnemyTacticalInteractable.h            [신규, Phase 5]
  Private/Characters/Enemies/
    EnemyStateMachineComponent.cpp           [수정: 기존 12개 State + 전환 진입점]
    EnemyStateMachineComponent_Strategic.cpp [신규: 같은 클래스의 신규 State Enter/Update/Exit]
    Cognition/ Decision/ Tactics/            [위 헤더의 구현]
    Tests/
      EnemyTransitionTests.cpp               [신규: FPS.EnemyAI.Transition.*]
      EnemyMemoryTests.cpp                   [신규: FPS.EnemyAI.Memory.*]
      EnemyBeliefTests.cpp                   [신규: FPS.EnemyAI.Belief.*]
      EnemyUtilityTests.cpp                  [신규: FPS.EnemyAI.Utility.*]
  Public·Private/Objects/Room.h/.cpp         [수정: 읽기 전용 getter만 (GetDoors, GetNeighborRooms)]
  Public·Private/SoundSystem/EnemyAudio*.h/.cpp [수정: 신규 State 오디오 이벤트]
```

`EnemyStateMachineComponent.cpp`가 이미 약 4,000줄이므로 신규 State의 구현은 **같은 클래스의 별도 번역 단위**(`EnemyStateMachineComponent_Strategic.cpp`)에 둔다. 클래스를 쪼개지 않아도 되고, 기존 private 멤버에 그대로 접근할 수 있으며, 레거시 코드 diff가 작아진다. Horror Director(`Subsystems/HorrorDirectorSubsystem`)는 Phase 8에서 추가한다.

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

- **v1.1 확인:** 현재 `AEnemyBase`는 저장 대상이 아니다(`ISaveableActorInterface` 미구현). 따라서 아래 AI 기억 저장은 Step 7-3의 "Enemy 저장 도입" 이후에만 적용한다.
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

디버그 콘솔 옵션(v1.1 확정 명칭): `ai.Enemy.StrategicAI`, `ai.Enemy.Debug`, `ai.Enemy.LogTransitions`, `ai.Enemy.LogDecisions`, `ai.Enemy.DrawMemory`, `ai.Enemy.DrawRoomGraph`, `ai.Enemy.DrawTacticalPoints`. 2026-12-26에 `ai.Enemy.InfoPanel`(N 키, 화면 왼쪽 중간의 전략·상태 패널)과 `ai.Enemy.DrawOverhead`(M 키, 머리 위 글자와 은신처 검색 표시)를 추가했다. 2027-01-02부터 M 키는 Enemy가 월드에 그리는 디버그 표시 전체의 스위치다. 코드 위치는 [EnemyAI_DebugLog_Map.md](EnemyAI_DebugLog_Map.md)에 있다. 모두 `!UE_BUILD_SHIPPING`에서만 등록한다. 기존 `DrawDebug()` 및 각 State의 디버그 플래그를 보존하고 중복 선/텍스트를 줄인다. PIE에서만 가시화하며 플레이어 일반 UI에 내부 실제 타겟 정보와 판단 근거를 노출하지 않는다.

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

## 12. 단계별 구현 계획 (v1.1 세분화)

v1.0의 Phase 표를 실제 코드 기준의 **Step 단위**로 나눴다. 한 Step은 한 번의 빌드·테스트·커밋으로 끝낼 수 있는 크기(대략 반나절~2일)를 목표로 했다. 각 Step은 다음 규칙을 따른다.

- **레거시 보존:** Phase 0~2의 모든 Step은 `bEnableStrategicAI == false`에서 기존 동작이 바뀌지 않아야 한다. 동작이 바뀌는 수정(§0.4의 버그 수정)은 Step에 명시하고 별도 커밋으로 분리한다.
- **완료 기준:** 빌드 성공 + 해당 Step의 자동화 테스트 통과 + 표에 적은 PIE 확인. 회귀 확인은 [EnemyStateMachine_Analysis.md §10](EnemyStateMachine_Analysis.md#10-검증-시나리오)의 22개 시나리오 중 Step에 관련된 번호를 다시 실행한다.
- **크기 표기:** S = 반나절 이하, M = 1일 내외, L = 2일 이상. 에디터 작업은 (E)로 표시한다.
- **커밋 메시지:** 저장소 관례(`feat: Title Case`)를 따른다. Step별 예시는 각 Phase 끝에 적었다.

### 12.0. 전체 흐름과 의존 관계

```mermaid
flowchart LR
    subgraph P0["Phase 0 기반 정리"]
        S01[0-1 테스트 맵/기준선] --> S03
        S02[0-2 로그 정리] --> S03
        S03[0-3 전환 진입점] --> S04[0-4 사망 경로]
        S03 --> S05[0-5 Threat 분리]
        S03 --> S06[0-6 스태미나 진동]
        S03 --> S07[0-7 기능 플래그]
        S07 --> S08[0-8 테스트 하네스]
    end
    subgraph P1["Phase 1 인지"]
        S11[1-1 Evidence 타입] --> S12[1-2 Memory]
        S12 --> S13[1-3 감각 이중 기록]
        S13 --> S14[1-4 디버그]
    end
    subgraph P2["Phase 2 공간·수색"]
        S21[2-1 Room getter] --> S23[2-3 Tactical 그래프]
        S22[2-2 SearchZone] --> S23
        S23 --> S24[2-4 TacticalPoint]
        S23 --> S25[2-5 Belief]
        S26a[2-6 이동 결과 ID] --> S27
        S25 --> S27[2-7 Search State]
        S24 --> S27
    end
    subgraph P3["Phase 3 전략·은밀 (MVP)"]
        S31[3-1 전략 타입/설정] --> S32[3-2 Utility]
        S32 --> S33[3-3 Decision]
        S33 --> S34[3-4 Intent·Sight 위임]
        S34 --> S35[3-5 Observe]
        S34 --> S36[3-6 Stalk]
        S34 --> S37[3-7 Relocate/Ambush]
        S35 --> S38[3-8~3-11 내부 상태·표현·검증]
        S36 --> S38
        S37 --> S38
    end
    P0 --> P1 --> P2 --> P3
    P3 --> P4[Phase 4 기만]
    P3 --> P5[Phase 5 환경]
    P4 --> P6[Phase 6 적응]
    P5 --> P7[Phase 7 확장]
    P6 --> P7 --> P8[Phase 8 협력·Director]
```

**수직 슬라이스(MVP) = Phase 0~3.** 이 범위가 끝나면 같은 테스트 맵에서 "발견 → 관찰/은밀 추적 → 시야 상실 → Room belief 수색 → 매복 → 공격"이 레거시 AI와 나란히 비교 가능해야 한다. Phase 4 이후는 MVP 플레이테스트 결과를 보고 우선순위를 다시 정한다.

### 12.1. Phase 0 — 기반 정리와 선행 버그 수정

목표: 신규 계층을 얹기 전에 전환 경로를 한곳으로 모으고, 정보 누출과 진동 버그를 없앤다. 이 Phase가 끝나도 Enemy의 겉보기 행동은 거의 같아야 한다(B1·B3·B4 수정에 따른 차이만 허용).

| Step | 작업 | 수정 파일 / 함수 | 완료 기준 | 크기 |
| --- | --- | --- | --- | --- |
| 0-1 (E) | AI 테스트 맵 `LV_EnemyAITest` 제작: Room 4개(어두운 방 2, 밝은 방 1, 창고 1) + 복도 2 + `ADestructibleDoor` 3(일반/AI 파괴 가능/비상 잠금 Room 소속) + `ADestructibleLight` 4 + PatrolPoint 6 + 엄폐 박스. 기준 영상 녹화, Unreal Insights로 Enemy 1/4/8마리 GameThread 기록 | `Content/BORANAGA/Maps/Test/` (신규 맵) | 분석서 §10 시나리오 1~22를 이 맵에서 재현 가능. 기준 프로파일 수치를 이 문서 부록 B에 기록 | M |
| 0-2 | 로그 카테고리 `LogEnemyAI` 추가, `FindNextBloodStain`의 루프 내 `UE_LOG(LogTemp, Error, ...)`(3874행) 삭제, SM 내부 `LogTemp` 경고를 `LogEnemyAI`로 이동 | `EnemyAITypes.h`(신규), `EnemyStateMachineComponent.cpp` | 혈흔 추적 중 Error 로그 0건 (B5) | S |
| 0-3 | **단일 전환 진입점.** `EEnemyTransitionReason/Priority`, `FEnemyTransitionRecord` 링 버퍼(32), `RequestStateTransition` 추가. `SetState`를 private로 내리고 기존 67곳(SM 62, Controller 2, EnemyBase 3)을 사유·우선순위를 붙여 치환. Dead 종료 가드. BeginPlay에서 초기 상태를 `ForceEnterInitialState()`로 진입(B1). "P/I 복귀" 6곳을 `ReturnToPassiveBehavior(Reason)`로 추출 (동작 동일) | `EnemyStateMachineComponent.h/.cpp`, `EnemyBaseAIController.cpp`, `EnemyBase.cpp`, `EnemyStateType.h`는 변경 없음 | 테스트 `FPS.EnemyAI.Transition.DeadIsTerminal`, `.InitialStateEntered` 통과. 시나리오 1~5, 16, 18 회귀 동일. `ai.Enemy.LogTransitions 1`에서 전환마다 사유 출력 | L |
| 0-4 | **사망 경로 단일화(B2, B7).** `HealthComponent::OnDeath` → `AEnemyBase::OnDeath` → `Die()` 한 경로로 정리(BP 사망 처리 유무를 먼저 확인). `EnterState(Dead)`에서 `GetTimerManager().ClearAllTimersForObject(this)`, `StopAIMovement`, `DisablePerception`, 이후 Decision/Memory `ShutdownAI()` 호출 지점 마련 | `EnemyBase.cpp`(`OnDeath`, `Die`), `EnemyStateMachineComponent.cpp`(`EnterState`) | 시나리오 21: 사망 후 상태 변경 로그 0건, 충돌·Ragdoll·LifeSpan 동작 | M |
| 0-5 | **위협/시각 타깃 분리(B4, §0.4.1).** `TWeakObjectPtr<AActor> ThreatActor` + `FVector LastKnownThreatLocation` + `float LastKnownThreatTime` 추가. `BeginFlee`는 `TargetActor` 대신 `ThreatActor`에 기록. Flee/Hide/Recover의 `FindHideLocation_Upgrade`, `IsLocationHiddenFromActor`는 **Sight가 있을 때만** 라이브 위치, 없으면 `LastKnownThreatLocation` 기준 함수(`IsLocationHiddenFromPoint`) 사용. `ShouldLoseTarget`은 `LastSeenTargetLocation` 기준. `OnDamagedBy`의 직접 Chase 삭제 | `EnemyStateMachineComponent.h/.cpp`(1148, 1163, 1861–1955, 2018–2027행 주변), `EnemyBase.cpp`(170행) | 신규 테스트 시나리오 "Flee 중 플레이어가 벽 너머로 이동": 은신점이 플레이어의 새 위치를 따라 바뀌지 않음. 시나리오 18, 19 회귀 | M |
| 0-6 | **스태미나 진동 해결(B3).** `bChaseExhausted` + `ChaseResumeStaminaPercent`(기본 0.35) 추가. 소비 실패 시 Patrol 대신 `ReturnToPassiveBehavior(StaminaExhausted)`, 재개 비율 도달 전에는 Passive Update의 SP→Chase 전환 억제(근접 강제 교전·피격은 예외). `ConsumeStamina(0)`이 false가 되는 문제 확인 | `EnemyStateMachineComponent.cpp`(`UpdateChase`, `UpdateIdle/Patrol`), `EnemyStateMachineSettings.h` | 시나리오 20: 1초 안에 Chase↔Patrol 왕복 0회 | S |
| 0-7 | **기능 플래그.** `bEnableStrategicAI`(SM, 기본 false) + CVar `ai.Enemy.StrategicAI`, `ai.Enemy.LogTransitions`, `ai.Enemy.Debug`. `IsStrategicModeActive()` 구현(이 시점에는 Decision이 없으므로 항상 false) | `EnemyAITypes.h`, `EnemyStateMachineComponent.cpp` | CVar 변경이 PIE 중 즉시 반영 | S |
| 0-8 | **테스트 하네스.** `Private/Characters/Enemies/Tests/` 생성, 기존 프로젝트 패턴(`IMPLEMENT_SIMPLE_AUTOMATION_TEST`, `EAutomationTestFlags::EditorContext \| EngineFilter`)으로 `FPS.EnemyAI.*` 그룹 구성. 월드가 필요 없는 순수 함수 테스트를 기본으로 하고, 전환 테스트는 `UEnemyStateMachineComponent`의 테스트 전용 훅(`#if WITH_DEV_AUTOMATION_TESTS`)으로 상태 머신만 구동 | `Tests/EnemyTransitionTests.cpp` | 세션 프런트엔드에서 `FPS.EnemyAI` 필터로 실행 가능 | S |

**0-3 치환 규칙 (예):**

| 기존 호출 위치 | 새 호출 |
| --- | --- |
| `UpdateState`의 `Enemy->IsDead()` | `RequestStateTransition(Dead, Death, Death)` |
| Controller `ApplyGasFilteredSight` → `SetState(Chase)` | `RequestStateTransition(Chase, SightAcquired, ForcedCombat)` (0-3 시점에는 모두 P4로 두고, 3-4에서 전략 분기) |
| Controller `HandleHearingStimulus` → `SetState(Investigate)` | `RequestStateTransition(Investigate, HearingClue, Strategy)` |
| `NotifyProjectileImpactHeard` → `SetState(EvadeImpact)` | `(..., ImpactHazard, Emergency)` |
| `NotifyDamageReceived` → `BeginFlee` → `SetState(Flee)` | `(..., DamageFlee, Survival)` |
| `StopChase` / `OnInvestigateWaitFinished` / `FinishDoorBreach` 등의 P/I 분기 | `ReturnToPassiveBehavior(<Reason>)` |
| `UpdateChase` → `SetState(Attack)` | `(..., AttackRange, ForcedCombat)` |

커밋 예시: `refactor: Enemy State Transition Entry Point`, `fix: Enemy Death Path and Timer Cleanup`, `fix: Separate Enemy Threat From Visual Target`, `fix: Enemy Chase Stamina Oscillation`.

### 12.2. Phase 1 — 인지 기반 (Evidence와 Memory)

목표: 기존 감각 처리 결과를 **복사된 Evidence**로 Memory에 기록한다. FSM의 기존 변수(`LastHeardLocation`, `EstimatedGunshotLocation` 등)는 그대로 두고 판단에도 계속 쓴다(이중 기록). 전략 계층은 Phase 3부터 Memory만 읽는다.

| Step | 작업 | 수정 파일 / 함수 | 완료 기준 | 크기 |
| --- | --- | --- | --- | --- |
| 1-1 | `EnemyEvidence.h`: §3.1의 `EEnemyEvidenceKind`, `FEnemyEvidence`(USTRUCT). `EvidenceId`는 Memory가 발급하는 단조 증가 `uint32`. `RoomId`, `CorrelationId`, `bHasPosition`/`bHasDirection` 플래그 포함 | `Public/.../Cognition/EnemyEvidence.h` | 컴파일, 기본값 테스트 | S |
| 1-2 | `UEnemyMemoryComponent`: 종류별 링 버퍼(기본 8, 전체 64), `AddEvidence`, 종류별 반감기 `c(t)=c0·2^(-Δt/h)`, TTL 만료 정리(1초 타이머), `CorrelationId` 병합(같은 상관 ID는 신뢰도 max + 시간 갱신), `GetBestClue(MinConfidence)`, `GetLastVisual()`. 시간은 `GetWorld()->GetTimeSeconds()`(일시정지 시 멈춤)로 통일. `AEnemyBase` 생성자에서 생성 | `Cognition/EnemyMemoryComponent.h/.cpp`, `EnemyBase.h/.cpp` | 테스트 `FPS.EnemyAI.Memory.Decay`, `.CorrelationMerge`(M05), `.CapacityBound`, `.Expiry`(M03) | M |
| 1-3 | **감각 이중 기록.** 아래 표의 각 지점에서 Memory에 Evidence를 추가. 판단 로직은 변경 없음 | SM `OnTargetFound/OnTargetMissed`, `HandleHearingStimulus`(Controller), `NotifyGunshotHeard`, `NotifyPlayerLightObserved`, `NotifyProjectileImpactHeard`, `SetCurrentBloodStain`, `NotifyDamageReceived`, Investigate 도착 후 대기 완료(`ClearSearch`) | 시나리오 3, 6, 7, 14 진행 중 Memory 디버그에 기대한 Evidence가 기대한 신뢰도로 쌓임. 레거시 동작 변화 없음 | M |
| 1-4 | **디버그 표시.** `ai.Enemy.DrawMemory 1`: Evidence 위치에 종류별 색 구, 오차 반경 원, 나이/신뢰도 텍스트. 기존 `AEnemyBase::Tick`의 `DrawDebug`와 겹치지 않게 별도 CVar로 분리 | `EnemyMemoryComponent.cpp` (`DrawDebugMemory`) | PIE에서 소리·빛·혈흔 단서가 구분되어 보임 | S |
| 1-5 | **혈흔 탐색 비용 개선(선택).** `TActorIterator<ABloodStainActor>` 전역 순회를 `BloodTrailComponent`가 관리하는 활성 혈흔 목록 또는 Room 단위 버킷 조회로 교체 | `EnemyStateMachineComponent.cpp`(`FindInitialBloodStain`, `FindNextBloodStain`), `BloodTrailComponent` | Enemy 8마리 + 혈흔 100개에서 탐색 비용이 0-1 기준 대비 감소, 동작 동일(시나리오 14) | M |

**1-3 Evidence 매핑:**

| 기존 지점 | Kind | Confidence | ErrorRadiusCm | 비고 |
| --- | --- | --- | --- | --- |
| `OnTargetFound` | `SightConfirmed` | 1.0 | 0 | 위치는 그 순간의 스냅샷, `ObservedDirection`은 플레이어 속도 방향(보이는 동안만) |
| `OnTargetMissed` | `SightLost` | 1.0 | 0 | `LastSeenTargetLocation` 복사. Belief 초기화 트리거(Phase 2) |
| 일반 Hearing | `Hearing` | `Stimulus.Strength` clamp 0.3~0.8 | 300 | 발소리·재장전 |
| `NotifyGunshotHeard` | `Hearing` | 계산된 가청도 A | `EstimateGunshotLocation`의 오차(120~800) | `CorrelationId = CN_ 태그` |
| `NotifyPlayerLightObserved` | `LightCue` | 직접 0.7 / 간접 0.4 | 직접 150 / 간접 400 | Source Actor는 기록하지 않음 |
| `SetCurrentBloodStain` | `BloodTrace` | 1 − 나이/25초 | 0 | 혈흔 ID + `SequenceIndex`로 풀 재사용 구분(M07) |
| `NotifyDamageReceived` | `Damage` | 1.0 | 방향만 | Instigator 위치 기록 금지, 피해 방향 벡터만 |
| Investigate 대기 완료 | `ClearSearch` | 0.6 | 조사 반경 | Belief 감소 입력(Phase 2) |

커밋 예시: `feat: Enemy Perception Evidence and Memory`, `feat: Enemy Memory Debug Overlay`.

### 12.3. Phase 2 — 공간 그래프, Room Belief, Search

목표: "시야를 잃은 플레이어가 어디 있을까"를 Room 단위 확률로 추정하고, 새 `Search` State로 여러 후보를 차례로 수색한다. 전략 모드에서만 `ReturnToPassiveBehavior`가 Search를 선택한다.

| Step | 작업 | 수정 파일 / 함수 | 완료 기준 | 크기 |
| --- | --- | --- | --- | --- |
| 2-1 | `ARoom`에 읽기 전용 getter만 추가: `GetDoors()`, `GetEffectiveNeighborRooms()`(Manual 또는 자동 인접), `GetRoomBounds()`. 가스 로직 변경 없음 | `Objects/Room.h/.cpp` | 기존 가스 전파 테스트/PIE 동작 동일 | S |
| 2-2 | `AEnemySearchZone`(Box 볼륨): Room이 없는 복도/홀을 노드로 정의. `ZoneId`, 수동 이웃 목록, 겹침 기반 자동 이웃 | `Tactics/EnemySearchZone.h/.cpp` | 테스트 맵 복도 2곳에 배치, 에디터에서 연결선 표시 | S |
| 2-3 | `UEnemyTacticalSubsystem`(WorldSubsystem): `OnWorldBeginPlay`에서 Room·SearchZone을 한 번만 수집해 그래프 구축. 노드 ID = Actor 이름(`FName`), 간선 = 공유 Door(포털 위치 = 문 표면점) 또는 인접/겹침(열린 포털). `FindNodeAt(Location)`(Room은 `UGasSystemSubsystem::FindRoomAt` 재사용, 없으면 Zone 박스 검사), `GetNeighbors(NodeId)`, `GetPortal(A,B)`. 문 상태는 **Enemy가 관찰한 값**을 Memory가 따로 보관하고, 그래프는 구조만 가진다 | `Tactics/EnemyTacticalSubsystem.h/.cpp` | `ai.Enemy.DrawRoomGraph 1`로 노드·간선 표시. 테스트 맵 노드 6개, 간선 수 일치 | M |
| 2-4 | `AEnemyTacticalPoint`: 유형 비트플래그(Observe, Ambush, Search, Hide, Retreat), 시선 방향 Arrow, 최대 대기 시간, `bAllowForStrategies`. BeginPlay에 Subsystem 등록(노드 자동 결정). 예약 API `TryReserve(Point, Owner, PlanId, TTL)`, `Release`, 사망/EndPlay 시 자동 해제 | `Tactics/EnemyTacticalPoint.h/.cpp`, Subsystem | 같은 지점 동시 예약 거부 테스트. 테스트 맵에 지점 12개 배치 (E) | M |
| 2-5 | **Room Belief.** `EnemyBeliefMath.h`의 순수 함수 `Predict(Belief, Graph, dt, MoveRate)`, `Update(Belief, Likelihood)`, `Normalize`, `MixWithPrior`. Memory에 `TMap<FName,float> RoomBelief` + `LocationConfidence`. 갱신: `SightLost` 시 초기화(마지막 노드 0.8, 이웃 분배), 1초마다 예측, Hearing/Light/Blood 시 우도(오차 반경과 노드 거리로 계산), `ClearSearch` 시 해당 노드 우도 0.2~0.5 | `Cognition/EnemyBeliefMath.h`, `EnemyMemoryComponent.cpp` | 테스트 `FPS.EnemyAI.Belief.SumToOne`, `.AllZeroFallback`, `.ClearedRoomExample`(§3.3 예시 `[0.179, 0.196, 0.446, 0.179]` 재현), `.NoNaN`(M04) | M |
| 2-6 | **이동 결과 식별.** `MoveToLocationPoint_Upgrade`가 `FAIRequestID` 반환(기존 호출부는 반환값 무시로 호환), `OnMoveCompleted`에서 `OnLocationMoveFinished(RequestID, EPathFollowingResult)` 브로드캐스트. Chase 캐시 경로와 분리 | `EnemyBaseAIController.h/.cpp` | 이동 실패(문 잠금)가 RequestID와 함께 로그에 남음 | S |
| 2-7 | **`Search` State 추가 (enum 12).** §2.5.5의 모든 switch 지점 수정. Enter: Belief 상위 노드에서 수색점 최대 4개 선택(우선순위 = 노드 확률 × 미수색 보너스 − 이동 비용, 후보는 `TacticalPoint(Search)` 우선, 없으면 노드 포털/중심의 NavMesh 투영). Update: 점 도착 → 1.5초 주변 회전(Idle 회전 로직 재사용) → `ClearSearch` Evidence → 다음 점. 예산 20초, 점당 이동 타임아웃 8초, 실패 점은 5초 쿨다운. 종료: Sight → `HandleSightAcquired`, 새 단서 → Investigate, 예산 소진/Belief 확신도 < 0.15 → Patrol/Idle. 전략 모드의 `ReturnToPassiveBehavior`만 Search를 선택 | SM `.h`, `EnemyStateMachineComponent_Strategic.cpp`(신규), `EnemyStateType.h`, Settings, `EnemyAudioComponent.cpp`(Search = Investigate 사운드 재사용) | PIE P02, P03, P04 통과. Legacy 모드에서 Search 진입 0회 | L |

**Search 수색점 점수 (초기값):**

$$S_{search}(q) = 0.55\,P(node_q) + 0.25\,(1 - Searched(q)) + 0.20\,(1 - Travel(q))$$

`Searched(q)`는 최근 30초 안에 직접 조사했으면 1에서 시간에 따라 0으로 감소, `Travel`은 경로 길이 / 3000cm clamp. 경로 길이는 상위 4개 후보만 `FindPathToLocationSynchronously`로 계산한다(§10.3 예산).

커밋 예시: `feat: Enemy Tactical Room Graph`, `feat: Enemy Room Belief`, `feat: Enemy Search State`.

### 12.4. Phase 3 — Utility 전략과 은밀 행동 (MVP 완성)

목표: Sight를 얻었을 때 "바로 Chase"가 아닌 Observe/Stalk/Ambush를 상황에 따라 고르는 전략 계층을 붙인다. 강제 교전 조건(§2.5.3)과 P0~P4 규칙은 그대로 유지한다.

| Step | 작업 | 수정 파일 / 함수 | 완료 기준 | 크기 |
| --- | --- | --- | --- | --- |
| 3-1 | `EnemyStrategyTypes.h`(`EEnemyStrategy`, `FEnemyActionIntent`, `EEnemyPlanResult`, `FEnemyDecisionContext`), `FEnemyStrategySettings : FTableRowBase`(전략 on/off, 성격 Aggression/Patience/RiskAversion, §5.2 가중치 표, §5.3 안정화 값, 쿨다운). `Validate()`로 음수·Min>Max·NaN 보정(LeanSettings 패턴). `DT_EnemyStrategy` + Row `Shadow/Trickster/Hunter` (E) | `Decision/EnemyStrategyTypes.h`, `Decision/EnemyStrategySettings.h/.cpp`, `Content/BORANAGA/DataTables/DT_EnemyStrategy` | 테스트 `FPS.EnemyAI.Settings.Validate` | M |
| 3-2 | `FEnemyUtilityEvaluator`(UObject 없는 순수 struct): 하드 필터 → §5.2 기본식 → 성격/반복/실패 보정 → hysteresis(`SwitchUtilityMargin 0.12`, `MinimumPlanCommitTime 2s`) → near-tie(`0.05`) 안에서만 `FRandomStream` 선택. 결과에 후보별 점수·제외 사유 포함 | `Decision/EnemyUtilityEvaluator.h/.cpp` | 테스트 U01(필수 조건 실패 시 제외), U02(작은 변화 반복 시 전환 0회), U03(같은 seed 같은 결과), §5.2 예시값(Ambush .7475, DirectEngage ≈.5094) 재현 | M |
| 3-3 | `UEnemyDecisionComponent`: 0.5초 타이머(랜덤 위상), `RequestEvaluation(Reason)` 큐(같은 주기 병합, 긴급은 다음 Tick), Context 빌더(SM의 visible/SP/공격 가능, Memory의 단서·Belief·LocationConfidence, Health/Stamina 비율, Tactical 후보 수, 주변 밝기 = 노드의 관찰된 조명 상태), 계획 수명주기(PlanId 발급, 만료, `OnPlanFinished` 수신), `ShutdownAI()`. 이 Step에서는 Patrol/Investigate/Search/DirectEngage/GenuineRetreat만 활성화해 **레거시와 같은 결과**가 나오는지 확인 | `Decision/EnemyDecisionComponent.h/.cpp`, `EnemyBase` 생성자 | 전략 모드 on + 은밀 전략 off 상태에서 시나리오 1~22 결과가 Legacy와 동일 | L |
| 3-4 | **Intent 수신과 Sight 위임.** SM `SubmitIntent`, `ActiveIntent`, `OnPlanFinished`, PlanId/RequestID 검사. §2.5.3의 `HandleSightAcquired` + 강제 교전 조건 + 0.5초 안전장치 구현. Controller의 Sight 분기에서 전략 모드면 `HandleSightAcquired` 호출 | SM, `EnemyBaseAIController.cpp`(`ApplyGasFilteredSight`) | 테스트 S03(이전 PlanId의 이동 완료 무시). PIE: 600cm 안 발견은 항상 Chase | M |
| 3-5 | **`Observe` State (13).** Enter: 현재 위치가 엄폐 점수 기준 미달이면 근처 `TacticalPoint(Observe)`로 짧게 재배치(≤ 600cm), 아니면 정지. Update: Sight 유지 중 타깃 방향으로 회전만(머리/상체 추적은 ABP), 관찰 창 3~10초(Patience 비례), 플레이어가 Enemy 쪽으로 다가오며 거리 < 900cm면 재평가 요청. Sight 상실 시 `SightLost` 후 Decision이 Stalk/Search 선택 | `EnemyStateMachineComponent_Strategic.cpp`, Settings | PIE P01: 어두운 복도 원거리 발견 시 Observe 선택 비율 > 0, 근거리 발견은 항상 Chase | M |
| 3-6 | **`Stalk` State (14).** 목표 거리 600~1400cm 유지. Sight 중에는 플레이어 진행 방향 뒤쪽·옆쪽의 도달 가능 지점을 1초 간격으로 선택(후보 = TacticalPoint + 포털), 이동 속도 200, 목적지 변경 임계 200cm. Sight 상실 후에는 `LastVisual` 스냅샷과 Belief만 사용(라이브 위치 금지). 플레이어가 Enemy 방향을 0.8초 이상 바라보면(시선은 Sight 중에만 계산) `Exposed` 결과로 Relocate 또는 Observe 재평가 | 위와 동일 | PIE: Stalk 중 시야를 끊어도 실제 플레이어 위치로 직행하지 않음(M01, 정보 공정성 테스트) | L |
| 3-7 | **`Relocate`(15) + `AmbushWait`(16).** Relocate: 예약한 `TacticalPoint(Ambush)`로 이동, 도착 후 위치·시선 재검증. AmbushWait: 4~12초 대기(Patience), 정지·낮은 자세, 실제 Sight + 공격 가능 거리면 0.35초 예고(Alert 오디오) 후 Chase/Attack(P4). 만료·노출·Belief 약화 시 Search. 예약은 Exit에서 반드시 해제 | 위와 동일, Tactical 예약 | §6.3 흐름도의 모든 분기를 PIE로 확인. 사망/레벨 종료 후 예약 0건 | L |
| 3-8 | **내부 상태값.** Decision에 `Confidence/Suspicion/Frustration/Patience` 추가, 이벤트 기반 갱신(피해 시 Confidence −피해/MaxHP, 매복 성공 +0.1, 수색 실패 Frustration +0.15, 초당 감쇠 0.02). Context에 반영 | `EnemyDecisionComponent.cpp` | 디버그에 값 변화가 사건과 일치 | S |
| 3-9 | **표현 연결.** `EEnemyAudioEvent`에 `StalkBreath`, `AmbushAlert` 추가(append). `NotifyStateChanged`·호흡 switch에 신규 State: Observe = 호흡 낮춤, Stalk = 발소리 볼륨 0.6·호흡 없음, AmbushWait = 무음, Search = Investigate 재사용. ABP에서 신규 State 자세 매핑 (E) | `EnemyAudioEvent.h`, `EnemyAudioComponent.cpp`, ABP | 신규 State에서 오디오가 끊기거나 중복 재생되지 않음 | M |
| 3-10 | **전략 디버그.** `ai.Enemy.Debug 1` 오버레이(§11.1 항목 중 Strategy/State/PlanId/Top3 점수/제외 사유/Belief 색), `ai.Enemy.LogDecisions 1` 사건 로그(§11.1 예시 형식) | `EnemyDecisionComponent.cpp`, `EnemyMemoryComponent.cpp` | PIE에서 선택 이유를 화면만 보고 설명 가능 | M |
| 3-11 | **MVP 검증.** 정보 공정성 테스트(§13.1 하단), PIE P01·P02·P04·P10·P12, Enemy 1/4/8마리 프로파일을 0-1 기준과 비교. 결과를 부록 B에 기록하고 Phase 4 이후 우선순위 결정 | 문서 | §10.3 예산(8마리 평균 0.5ms, p95 1.0ms) 충족 또는 초과 원인 기록 | M |

커밋 예시: `feat: Enemy Strategy Settings and Utility Evaluator`, `feat: Enemy Decision Component`, `feat: Enemy Observe and Stalk States`, `feat: Enemy Ambush States`.

### 12.5. Phase 4 — 심리전 (Deceive)

| Step | 작업 | 완료 기준 | 크기 |
| --- | --- | --- | --- |
| 4-1 | `Deceive` State(17) + `EEnemyDeceiveAction { FeintApproach, FakeRetreat, IntentionalExposure }`(Intent의 `SubAction`). 하위 Action별 Enter/Update/Exit를 함수로 분리 | Deceive 진입·종료가 모든 우선순위 전환과 충돌 없음 (S01) | M |
| 4-2 | **FeintApproach.** 1.2~2초 돌진 → 공격 예고 애니메이션 시작 → 커밋 전(예고 0.25초 시점) 중단 → 측면 이탈. `ApplyAttackDamage` 호출 금지. 관찰 결과(사격/후퇴/정지)를 Episode로 기록 | 페이크 중 플레이어 피해 0, 실제 공격은 예고와 판정이 일치 | M |
| 4-3 | **FakeRetreat.** `TacticalPoint(Retreat)`로 후퇴(HP 회복 없음), 도착 후 Observe. Sight로 추격을 실제 확인했을 때만 Ambush 후보 가산. 실행 중 Flee 조건 발생 시 P2로 즉시 GenuineRetreat | P06 두 경우 분기, Flee와 혼동 없음 | M |
| 4-4 | **IntentionalExposure(Reveal).** 플레이어가 볼 수 있는 밝은 지점에서 1~2초 정지 후 어두운 쪽으로 이탈. "봤는지"는 플레이어의 시선 방향을 Sight 중에만 계산해 추정 | 노출 지점에 실제 Enemy 존재, 같은 연출 연속 2회 없음 | M |
| 4-5 | **Episode 기록.** `FEnemyEncounterEpisode`(시작/종료 시각, 사용 Action, 관찰된 반응, `NoObservation` 구분). Phase 6 모델의 입력 | 미관찰 반응은 표본 수 변화 없음 (M06) | S |
| 4-6 | 반복 패널티·쿨다운(§5.3) 적용, Feint/FakeRetreat/Reveal 오디오·애니메이션 (E) | 10분 플레이에서 같은 기만 연속 사용 0회 | M |

커밋 예시: `feat: Enemy Deceive State and Feint`, `feat: Enemy Fake Retreat and Reveal`.

### 12.6. Phase 5 — 환경 통합

| Step | 작업 | 완료 기준 | 크기 |
| --- | --- | --- | --- |
| 5-1 | `IEnemyTacticalInteractable`(UINTERFACE): `QueryEnemyOffers(Requester, OutOffers)`, `TryExecuteEnemyAction(Requester, PlanId, Action)`, `IsEnemyInteractionBlocked()`. 정책 태그 `AI.Interaction.Blocked` | 인터페이스 미구현 Actor는 후보 0 | S |
| 5-2 | `InteractEnvironment` State(18): 접근 → 예고(소리) → 실행 → 결과 확인 → 재평가. 커밋 구간 중에는 P0~P2만 허용 | 대상 파괴/이동/잠금 시 취소(E01) | M |
| 5-3 | `ADestructibleLight` 구현: `DamageLight`(기존 피해 경로로 파손) 또는 `TurnOffLight`. 진행·안전용 조명은 태그로 보호. Memory의 노드 밝기 갱신은 Enemy가 본 경우에만 | P07: 조명 변화가 실제 Light 상태로만 일어남 | M |
| 5-4 | `ADestructibleDoor` 구현: `OpenDoor/CloseDoor`(공개 API), `IsEmergencyLocked` 존중, 필수 경로 문은 Blocked. 문 상태 관찰을 Memory에 기록(그래프 간선 통행 상태) | P03 + E02(필수 문 조작 0회) | M |
| 5-5 | Physics prop 교란: 실제 물리 임펄스 → `ReportNoiseEvent`(Enemy 태그로 자기 소음 필터). 임의 위치 오디오 금지 | 소리 위치 = prop 위치 | S |
| 5-6 | Room 위험 회피: Enemy가 들어가 본/관찰한 Room의 가스 농도·비상 단계(`OnEmergencyPhaseChanged`를 **Enemy가 그 Room 안 또는 인접 노드에 있을 때만** 수신)를 노드 위험도로 기록, 후보 점수 `Hazard`에 반영 | P08: 기존 피해·이동 규칙 유지, 원격 Room 정보 사용 0건 | M |

커밋 예시: `feat: Enemy Environment Interaction Interface`, `feat: Enemy Light and Door Interactions`.

### 12.7. Phase 6~8 — 적응, 확장, 협력 (MVP 이후)

| Step | 작업 | 선행 조건 / 완료 기준 |
| --- | --- | --- |
| 6-1 | `FObservedRate`, `FEnemyPlayerModel`(§4.1) 순수 구조체 + 테스트(prior, 감쇠, 최소 표본 3) | 테스트 `FPS.EnemyAI.Model.*` |
| 6-2 | Episode → 모델 갱신(Aggression, PursuitTendency, Caution, LightReliance, PreferredCombatDistance, RoutePreference) | M06 유지 |
| 6-3 | Utility에 학습 보정 `B_learned`(±0.15 상한), Belief 전이에 RoutePreference(상한) 반영 | 공격적/신중 플레이어에 다른 선택 분포 |
| 7-1 | 탐지기 관찰 신호 추가: `ASphericalScanDetector::Scan()`에서 `CN_ScanPulse` 소음 또는 가시 펄스. 그 뒤 `DetectorCue` Evidence와 경로 비용 | P09 |
| 7-2 | FeignDeath(능력 플래그, HP>0, 조우당 1회, 실제 HP=0이면 Dead 우선) | S02 |
| 7-3 | Enemy 저장 도입(`ISaveableActorInterface` 구현: 위치, HP, 상태) → 그 위에 AI 기억 저장(성격, 모델 통계, 남은 TTL) | L01, P11 |
| 8-1 | `FEnemySharedClue` 단서 공유(통신 범위·신뢰도 감소·TTL), 예약 공유 | 전지적 공유 0건 |
| 8-2 | `UHorrorDirectorSubsystem` 연출 예산(§9.3) | 연출 빈도·안도 구간 플레이테스트 |

### 12.8. Step별 회귀 체크 요약

| Phase 완료 시 | 반드시 다시 실행할 분석서 시나리오 | 추가 시나리오 (§13) |
| --- | --- | --- |
| 0 | 1~5, 14, 16, 18~21 | S04 |
| 1 | 3, 6, 7, 8, 14 | M02, M03, M05, M07 |
| 2 | 4, 6, 7, 16, 17 | M04, P02, P03, P04 |
| 3 | 1~22 전체 (Legacy·Strategic 각각) | M01, U01~U03, S03, P01, P10, P12, 정보 공정성 |
| 4 | 3, 9~13, 18 | S01, P05, P06 |
| 5 | 16, 17 | E01, E02, P07, P08 |

### 12.9. 구현 현황 (2026-12-22, v1.2)

Phase 0~3(MVP)의 코드 작업을 마쳤다. 모두 `bEnableStrategicAI == false`(기본값)에서는 Legacy 동작을 유지하며, 아래 표의 "동작 변경"만 예외다. 자동화 테스트 `FPS.EnemyAI` 27개 통과. 전체 `FPS` 스위트는 80개 중 79개 통과(실패 1개는 이번 작업과 무관한 `FPS.Audio.UI.Assets` UI 사운드 에셋 누락). PIE·프로파일은 아직 하지 않았다.

| Step | 상태 | 구현 위치 / 메모 |
| --- | --- | --- |
| 0-1 테스트 맵·기준선 | 미완 (E) | 에디터 작업. 부록 B 측정 필요 |
| 0-2 ~ 0-6 | 완료 | `EnemyAITypes.h/.cpp`(우선순위·사유·전환 로그·CVar), `RequestStateTransition`, `ReturnToPassiveBehavior`, 초기 State 진입, 단일 사망 경로 |
| 1-1 ~ 1-4, 1-6 | 완료 | `Cognition/EnemyEvidence.h`, `Cognition/EnemyMemoryComponent.h/.cpp`, 감각 → Evidence 기록 |
| 1-5 혈흔 탐색 최적화 | 보류 | 선택 항목. 0-1 측정 후 판단 |
| 2-1 ~ 2-4 | 완료 | `Tactics/EnemyTacticalSubsystem`(Room·SearchZone 그래프, 포털, 예약 TTL, 디버그), `Tactics/EnemySearchZone`, `Tactics/EnemyTacticalPoint` |
| 2-5 Room Belief | 완료 | `Cognition/EnemyBeliefMath.h/.cpp` + Memory의 `RoomBelief`/`LocationConfidence`. 위치 단서는 Bayes 갱신 뒤 단서 Room으로 `0.5*c` 만큼 재고정(사전확률 0인 방도 다시 오를 수 있게 함) |
| 2-6 이동 결과 | 완료 | `MoveToLocationPoint_Upgrade`가 `FAIRequestID` 반환, `OnLocationMoveFinished` 브로드캐스트 |
| 2-7 Search (12) | 완료 | `EnemyStateMachineComponent_Strategic.cpp`. 전략 모드 전용(Legacy에서는 전환 자체가 거부됨) |
| 3-1 Settings | 완료 (DataTable 에셋은 미작성) | `Decision/EnemyStrategySettings.h/.cpp`, `MakePreset(Shadow/Trickster/Hunter)`. `DT_EnemyStrategy` 에셋은 에디터 작업 (E) |
| 3-2 Utility 평가기 | 완료 | `Decision/EnemyUtilityEvaluator.h/.cpp` |
| 3-3 Decision 컴포넌트 | 완료 | `Decision/EnemyDecisionComponent.h/.cpp`. Sight 대기 중이거나 전략 State(Observe/Stalk/Relocate/AmbushWait) 실행 중일 때만 개입 |
| 3-4 Intent·Sight 위임 | 완료 | `SubmitIntent`, `OnPlanFinished`, `HandleSightAcquired`, 0.5초 안전장치. 전략 모드에서 `CanStartChaseFromMemory`는 강제 교전 조건이나 DirectEngage 계획일 때만 참 |
| 3-5 ~ 3-7 State 13~16 | 완료 | Observe, Stalk, Relocate, AmbushWait. 예약 해제는 계획 종료·사망 시 Decision이 담당 |
| 3-8 내부 상태값 | 완료 | Confidence / Suspicion / Frustration (이벤트 + 초당 0.02 감쇠) |
| 3-9 표현 연결 | 일부 | 오디오 switch만 반영(전략 State는 보컬 정지, Stalk·AmbushWait는 호흡 끔(v1.21에서 실제 숨소리로 구현, §12.26), 매복 예고는 기존 `Alert` 이벤트 재사용). `StalkBreath`·`AmbushAlert` 신규 이벤트와 ABP 자세 매핑은 에셋 작업 (E) |
| 3-10 전략 디버그 | 완료 | `ai.Enemy.LogDecisions 1`(선택·상위 3개 점수·제외 사유·Context), `ai.Enemy.Debug 1`(머리 위 전략/State/PlanId/점수/내부 상태), `ai.Enemy.DrawMemory 1`(Belief), `ai.Enemy.DrawRoomGraph 1`, `ai.Enemy.DrawTacticalPoints 1` |
| 3-11 MVP 검증 | 미완 | PIE P01·P02·P04·P10·P12, 정보 공정성, 1/4/8마리 프로파일 |

**동작 변경 (Legacy에도 적용):** 사망 경로가 `Die()` 하나로 통합되어 시체가 `DestroyDelayAfterDeath` 뒤 사라진다. Chase 중 스태미나가 바닥나면 강제 교전 조건이 아닌 한 추격을 멈추고 `ChaseResumeStaminaPercent`까지 회복한 뒤 다시 추격한다.

**설계와 다르게 구현한 점:**

- `GenuineRetreat`은 계획을 만들지 않고 기존 `BeginFlee`(Flee → Hide → Recover)를 그대로 호출한다.
- 주변 밝기 D는 조명 지도가 없어 `AssumedDarkness`(0.6)에 Enemy가 관찰한 LightCue만큼 낮춘 값을 쓴다.
- 은폐 품질 K는 주변 1200cm 안의 Observe/Ambush/Hide 지점 수로 계산한다(지점이 없으면 0.2).
- 예상 조우 E는 Belief를 4초 앞으로 예측한 분포에서 매복 지점 노드의 확률을 최댓값으로 나눈 값이다.

### 12.10. Phase 4 구현 현황 (2026-12-22, v1.3)

Phase 4(Deceive)의 코드 작업을 마쳤다. 전략 모드(`bEnableStrategicAI`)에서만 동작하고, Legacy에서는 `Deceive` 전환 자체가 거부된다. 설정 `bEnableDeceiveStrategies`(기본 켜짐)로 세 기만을 한꺼번에 끌 수 있다. 빌드 성공, 자동화 테스트 `FPS.EnemyAI` 32개 모두 통과. PIE 검증은 아직 하지 않았다.

| Step | 상태 | 구현 위치 / 메모 |
| --- | --- | --- |
| 4-1 Deceive (17) | 완료 | `EEnemyStateType::Deceive`, `EEnemyDeceiveAction`(Intent `SubAction`), `EnterDeceive`/`UpdateDeceive`/`ExitDeceive`와 Action별 `UpdateFeint`/`UpdateFakeRetreat`/`UpdateReveal` (`EnemyStateMachineComponent_Strategic.cpp`). 전략 State로 취급되어 Decision이 중재하지만, 기만이 진행 중이면 재평가로 끊지 않는다. 끊는 것은 P0~P4 전환(사망·피격·강제 교전)뿐 |
| 4-2 FeintApproach | 완료 (애니메이션 E) | 진입 거리 700~1600cm, `FeintMovementSpeed` 520으로 1.2~2초 돌진, `max(FeintStopDistance 350, AttackRange+100)`에서 정지, 예고 0.25초(`Alert` 오디오 재사용) 뒤 플레이어 기준 ±70° 측면 지점으로 이탈. 공격 함수는 호출하지 않는다. 플레이어가 공격 범위 안으로 들어오면 그때만 Chase(P3) |
| 4-3 FakeRetreat | 완료 | `TacticalPoint(Retreat)` 중 플레이어에서 더 멀어지는 지점을 예약, 없으면 NavMesh에서 플레이어 반대쪽 1000cm(시야 밖 우선). HP 회복 없음. 도착 후 4초 동안 제자리에서 길목을 주시(Observe 역할)하고 끝난다. HP가 `FakeRetreatMinHealth`(0.35) 이하면 후보에서 빠지고 GenuineRetreat이 선택되며, 실행 중 피격으로 Flee 조건이 되면 기존 `BeginFlee`가 우선한다 |
| 4-4 IntentionalExposure | 완료 | 플레이어 추정 위치에서 800~1800cm 떨어진, 마지막 목격 시점에서 실제로 보이는 `Observe` 지점을 예약해 `RevealMovementSpeed` 160으로 이동, 1~2초 정지 후 시야 밖 지점으로 이탈. "봤는지"는 정지 중 Enemy가 플레이어를 보고 있을 때만 시선 25° 안인지로 기록 |
| 4-5 Episode | 완료 | `FEnemyEncounterEpisode`(시작/종료, Action, `EEnemyObservedReaction { NoObservation, Fired, Approached, Retreated, Held }`, Reveal 시선 여부). 반응은 Sight 중 플레이어 접근 속도 평균(±100cm/s), Sight 중 들은 총성, 피격만으로 판단. Decision의 `RecordEpisode`가 최근 16개를 보관하고, `NoObservation`은 표본으로 세지 않는다(M06) |
| 4-6 반복 억제 | 완료 (오디오·애니 E) | 사용 즉시 쿨다운 시작(Feint 20초, FakeRetreat 35초, Reveal 30초), 같은 기만 연속 2회 금지(`LastDeceive`), 은밀 전략과 같은 반복 패널티. 오디오는 Deceive에서 보컬 정지·호흡 0.6. 전용 애니메이션과 신규 오디오 이벤트는 에셋 작업 (E) |

**Utility 입력 A, T:** 관찰 비율 `FEnemyObservedRate`(사전 1:1 Beta)로 계산한다. 표본 3개 전에는 0.5, 이후에도 0.5에서 ±0.15까지만 움직인다(§4.1의 "Utility 최대 ±15%"). A는 기만에 대한 사격·접근 비율, T는 FakeRetreat 뒤 추격 비율이다. FakeRetreat 뒤 실제로 추격을 본 경우 15초 동안 매복 지점의 E에 0.2를 더한다(Ambush 후보 가산).

**성격:** `Cunning`(0~1)을 추가했다. Trickster 0.85, Shadow 0.4, Hunter 0.3. 기만 세 가지의 성격 편향은 `(Cunning-0.5)*2*Influence`에서 신중함을 조금 뺀 값이다.

**새 테스트:** `FPS.EnemyAI.Deceive.Requirements`(필터·§5.2 수식), `.NoRepeat`(쿨다운·연속 금지·반복 패널티), `.EpisodeSamples`(M06, 표본 3개 미만·±0.15 제한), `.FeintNeverAttacks`(Attack 전환 없음, Episode `Held`), `.DamageInterrupts`(S01: 피격 시 즉시 Chase, 계획 `Preempted`, Episode `Fired`, Legacy 거부).

**설계와 다르게 구현한 점:**

- FakeRetreat 도착 뒤 별도 Observe 계획으로 넘어가지 않고 Deceive 안에서 주시 단계를 끝낸 뒤 Decision이 다음 전략을 고른다. 추격을 봤다면 그때 Ambush 점수가 오른다.
- 기만의 공격 예고는 기존 `Alert` 오디오 이벤트를 재사용한다. 예고 애니메이션과 판정 일치 확인은 애니메이션 작업 때 한다.

### 12.11. Phase 5 구현 현황 (2026-12-22, v1.4)

Phase 5(환경 통합)의 코드 작업을 마쳤다. 전략 모드에서만 동작하고, 환경 행동은 설정 `bEnableEnvironmentalActions`(**기본 꺼짐**, §10.2)를 켜야 선택된다. 위험 기억(5-6)은 이 설정과 상관없이 전략 모드면 동작한다. 빌드 성공, 자동화 테스트 `FPS.EnemyAI` 37개 모두 통과. PIE 검증은 아직 하지 않았다. 조명·문 클래스(`ADestructibleLight`, `ADestructibleDoor`) 코드는 고치지 않았다.

| Step | 상태 | 구현 위치 / 메모 |
| --- | --- | --- |
| 5-1 인터페이스 | 완료 | `Environment/EnemyTacticalInteractable.h`(`QueryEnemyOffers`, `TryExecuteEnemyAction`, `IsEnemyInteractionBlocked`, Actor 또는 컴포넌트가 구현), `Environment/EnemyEnvironmentTypes.h`(`EEnemyEnvironmentAction { DisturbProp, DamageLight, TurnOffLight, OpenDoor, CloseDoor }`, Offer, 정책 태그 `AI.Interaction.Blocked`). 조명·문은 `Environment/EnemyEnvironmentAdapter.cpp`가 공개 API로 처리하고, 그 밖에 인터페이스가 없는 Actor는 후보가 0개다. `AExitDoor`와 `AEmergencyLight`는 코드에서 항상 보호한다 |
| 5-2 InteractEnvironment (18) | 완료 (애니메이션 E) | 접근(`InteractEnvironmentMovementSpeed` 230, 10초 제한) → 예고 0.5초(`Alert` 오디오) → 실행 → 결과 확인 0.6초 → `OnPlanFinished`. 예고부터 결과까지는 커밋 구간이라 `RequestStateTransition`이 P3~P5를 거부한다(P0~P2만 허용). 대상이 사라지거나 150cm 넘게 움직이거나 보호되거나 행동을 더 이상 제공하지 않으면 `InvalidGoal`/`Blocked`로 취소한다(E01). 일부만 일어난 변화는 되돌리지 않는다 |
| 5-3 조명 | 완료 | 켜져 있고 전원이 있는 조명만 대상. 파괴 가능하면 `DamageLight`(기존 `ReceiveDamage` 경로, Melee), 아니면 `TurnOffLight`. Enemy가 시야로 본 조명의 켜짐 상태만 기억한다 |
| 5-4 문 | 완료 | `SetDoorOpen`으로 열기/닫기. 비상 잠금·이동 중·파괴된 문은 제외. 거절되거나 도달하지 못한 대상은 30초 동안 다시 시도하지 않는다(P03). 문 열림·잠김 상태는 본 경우에만 기억하며, 열기 가치는 문 너머 Room의 Belief로 계산한다 |
| 5-5 물리 소품 | 완료 (배치 E) | `UEnemyDisturbablePropComponent`를 물리 시뮬레이션 소품에 붙인다. 실제 임펄스를 준 뒤 0.25초 후 소품의 실제 위치에서 `ReportNoiseEvent`(Instigator = Enemy, Tag `EnemyProp`)를 보내므로 기존 `Enemy` 태그 필터로 자기 소음이 걸러진다. 시뮬레이션하지 않는 소품은 후보가 아니다 |
| 5-6 Room 위험 | 완료 | 1초마다 서 있는 Room의 가스(기본 독성 기준 0.15 대비), 산소, 비상 단계를 노드 위험도로 기록하고, `OnEmergencyPhaseChanged`는 Enemy가 그 Room이나 인접 노드에 있을 때만 받아들인다. 위험도는 90초 시간 상수로 잊는다. Observe/Ambush/Reveal/Retreat 지점은 위험도 0.6 이상이면 제외하고, 매복 점수와 수색 점수에서 `0.25×Hazard`를 뺀다. `HazardTolerance`로 크리쳐 저항을 줄 수 있다 |

**전략 선택:** `ManipulateEnvironment` = `0.55×Benefit + 0.25×O + 0.20×(1-R)`(§5.2). 후보는 지금 보이는 오브젝트(1초마다 2000cm 안 시야 검사)뿐이다. Benefit은 조명이면 Enemy 1500cm 안에서 밝을수록, 문 열기면 문 너머 Belief가 높을수록, 문 닫기면 들키지 않은 상태에서 플레이어가 문 너머에 있을 확률이 0.3 이상일 때, 소품이면 들키지 않은 상태에서 플레이어 추정 위치 2000cm 안이면서 Enemy에게서 500cm 이상 떨어진 소품일 때 생긴다. 이동 거리 비용과 대상 노드 위험도를 빼고, 0.2 미만이면 후보에서 뺀다. 사용 뒤 20초 쿨다운, 반복 패널티를 적용한다.

**관찰 단서:** Enemy가 다시 본 오브젝트의 상태가 바뀌어 있고 자신이 바꾼 것이 아니면(자기 변경은 5초 동안 무시) 그 위치에 신뢰도 0.4의 `EnvironmentalChange` Evidence를 남긴다. 플레이어 위치가 아니라 오브젝트 위치다.

**새 테스트:** `FPS.EnemyAI.Environment.Offers`(인터페이스 없는 Actor 0개, 보호 태그, 비상 조명, 꺼진 조명, 잠긴 문), `.Utility`(§5.2 수식, 기본 꺼짐), `.InteractCommit`(커밋 중 P4 거부, 문이 실제 API로 열림, Legacy 거부), `.TargetGoneCancels`(E01), `.HazardOnlyNearby`(먼 Room 무시, 인접 Room 기록, 시간에 따른 감쇠).

**설계와 다르게 구현한 점:**

- 조명·문에 인터페이스를 직접 넣지 않고 어댑터로 처리했다(§8.1 권장 방식). 두 클래스의 파일과 Save 형식은 그대로다.
- `APowerGenerator` 조작은 넣지 않았다. 구역 전력 차단은 영향 범위가 커서 진행 보호 규칙을 먼저 정한 뒤 다룬다. (v1.40: §12.44)
- 문 상태는 그래프 간선 통행 여부로 따로 쓰지 않고, 기억과 실패 쿨다운으로만 쓴다. 길찾기는 계속 NavMesh와 기존 `BreachDoor` 규칙을 따른다. (v1.7: 패널이 있는 문은 NavMesh 링크로 이어진다. §12.14)
- 같은 소리를 Hearing과 EnvironmentalChange 양쪽에서 받는 경우의 `CorrelationId` 병합은 아직 없다.

**에디터 작업 (E):** 맵별로 설정을 켜기 전에 진행·안전용 조명과 필수 경로 문에 `AI.Interaction.Blocked` 태그를 붙인다. 소품에는 `UEnemyDisturbablePropComponent`를 붙이고, 환경 행동 예고 애니메이션을 연결한 뒤 PIE P03·P07·P08·E01·E02를 확인한다.

### 12.12. Flee 고착 수정 (2026-12-26, v1.5)

**증상:** Enemy가 Flee로 전환된 뒤 어떤 지점까지 이동하고, 그 자리에서 계속 Flee로 멈춰 있었다. Legacy와 전략 모드가 같은 `Flee → Hide → Recover`를 쓰므로 두 모드 모두 해당된다.

**원인:** 은신점 검색이 도달 가능 여부를 확인하지 않아 닫힌 문이나 벽 너머를 골랐다. 부분 경로 끝(문 앞)에서 멈춘 뒤에는 도착도 실패도 아니어서 Flee를 벗어날 조건이 없었다. 도착 판정 불일치 등 나머지 원인은 [분석서](EnemyStateMachine_Analysis.md) §4.10에 정리했다.

**수정:**

- 은신점은 완전 경로가 있는 후보만 고른다. 가려진 곳이 없으면 위협에서 더 먼 노출 지점을 차선으로 쓴다.
- 1초 동안 진행이 없으면 다른 은신점을 고른다. 세 곳 연속 정체, 후보 없음, 누적 12초 초과 중 하나면 `EndFleeWithoutCover`로 Flee를 끝낸다.
- 엄폐 실패 뒤 6초 동안은 다시 도주하지 않는다. 전략 모드의 `GenuineRetreat`도 이 동안 `no cover lately`로 제외된다.
- 설정 추가: `FEnemyStateMachineSettings`의 `MaximumFleeTime`, `FleeStuckTime`, `FleeRetryCooldown`.

**검증:** 실제 맵을 화면 없이 실행하고, Enemy를 무작위 위치에 두고 플레이어의 공격으로 도주시켜 25초씩 관찰했다. "고착"은 Flee 상태로 5초 넘게 정지한 경우다.

| 맵 | 수정 전 고착 | 수정 후 고착 | 수정 후 주된 흐름 |
| --- | --- | --- | --- |
| LV_Boranaga_5 | 24 / 24 | 0 / 24 | 엄폐가 없어 짧게 물러난 뒤 Chase |
| LV_Boranaga_4 | 측정 안 함 | 0 / 24 | Flee → Hide → (체력이 낮으면 Recover) → Patrol |
| LV_1 | 측정 안 함 | 0 / 24 | 대부분 엄폐가 없어 바로 Chase |

새 테스트 `FPS.EnemyAI.Flee.EndsWithoutCover`를 포함해 `FPS.EnemyAI` 38개 모두 통과. 에디터 PIE에서 직접 플레이한 확인은 아직 하지 않았다.

**남은 점:** (v1.10에서 해결) 도주 중에 문을 열지 못해, 엄폐가 없는 닫힌 방에서는 도주가 짧았다. 이제 ControlPanel로 문을 열고 나간다(§12.16).

### 12.13. Patrol 정지 수정 (2026-12-26, v1.6)

**증상:** Enemy가 Patrol 상태인데 움직이지 않고 서 있었다.

**원인:** 닫힌 문이 NavMesh를 끊어 대부분의 순찰점에 도달할 수 없었고, 바닥에 놓인 순찰점까지의 거리를 캡슐 중심(바닥에서 120cm)에서 재어 도착(100cm)이 성립하지 않았다. 이동 요청도 상태 진입 시 한 번뿐이라 실패하면 그대로 멈췄다. 자세한 내용은 [분석서](EnemyStateMachine_Analysis.md) §4.3에 있다.

**수정:** 완전 경로가 있고 그 위에 닫힌 문이 없는 순찰점만 차례로 돌고, 갈 곳이 없으면 `PatrolRoamRadius`(기본 1500cm, 0이면 끔) 안을 배회한다. 도착은 발 위치로 판정하고, 이동이 끊기면 1초 간격으로 다시 요청한다.

**검증:** 실제 맵을 화면 없이 90초씩 실행했다. 플레이어는 맵 밖으로 옮겨 Patrol만 관찰했다. 수정 후의 정지 약 1.5초는 지점마다 기다리는 정상 대기 시간이다.

| 맵 / Enemy | 수정 전 최장 정지 | 수정 후 최장 정지 | 수정 후 동작 |
| --- | --- | --- | --- |
| LV_Boranaga_5 / 1번 | 87.8초 | 1.5초 | 갈 수 있는 순찰점 1개와 그 주변을 배회 |
| LV_Boranaga_5 / 1번, 30초에 모든 문을 엶 | 측정 안 함 | 1.5초 | 문이 열린 뒤 순찰점 순서대로 순찰 재개 |
| LV_Boranaga_4 / 1번 | 88.6초 | 1.5초 | 배회 |
| LV_Boranaga_4 / 2번 | 90초 | 90초 | 천장 메시 위에 배치돼 있어 이동 불가. 배치 수정 필요 |
| LV_1 / 1번 | 90초 | 1.6초 | 배회 |
| LV_1 / 2번 | 90초 | 1.5초 | 갈 수 있는 구역이 약 2.8m x 2.5m로 좁아 그 안에서만 배회 |

새 테스트 `FPS.EnemyAI.Patrol.Arrival`을 포함해 `FPS.EnemyAI` 39개 모두 통과. 에디터 PIE에서 직접 플레이한 확인은 아직 하지 않았다.

**남은 점:** 이 수정까지는 Enemy가 순찰 중에 문을 열지 않았다. v1.7에서 ControlPanel이 있는 문을 열게 되었다(§12.14).

### 12.14. ControlPanel로 문 열기 (2026-12-26, v1.7)

**요구:** 진로를 막은 `ADestructibleDoor`를 Enemy가 ControlPanel로 연다. 문을 부수는 BreachDoor는 ControlPanel로 열 수 없는 문에만 쓴다.

**설계 결정:** 새 State를 만들지 않고, 현재 State를 잠시 멈추는 단계로 넣었다. State를 바꾸면 혈흔 추적 정보, 수색 지점, 전략 계획(PlanId)이 정리되어 문을 연 뒤 하던 일을 이어갈 수 없기 때문이다.

```mermaid
flowchart LR
    Move["현재 State의 이동"] -->|"경로 앞 350cm 안에 닫힌 문"| Q{"이쪽 면의 패널로<br/>열 수 있는가?"}
    Q -->|"예"| A["Approach<br/>패널 앞으로 이동"]
    A -->|"150cm 이내"| P["Press<br/>패널을 보고 0.4초 뒤 OPEN"]
    P --> W["Wait<br/>문이 다 열릴 때까지 정지"]
    W -->|"열림"| R["같은 State, 같은 목표로 이동 재개"]
    A -->|"도달 불가 / 잠김 / 8초 초과"| F["이 문을 10초 동안 제외"]
    Q -->|"아니오"| B{"BreachDoor 조건 충족?"}
    F --> B
    B -->|"예"| Br["BreachDoor"]
    B -->|"아니오"| N["다른 경로 또는 기존 실패 처리"]
```

**경로 계획:** 닫힌 문은 NavMesh를 끊으므로 문 너머로 가는 경로 자체가 없었다. 패널이 있는 문은 실행 중에 양쪽을 잇는 NavMesh 링크(`UDoorNavLinkComponent`)를 만든다. 맵이나 Blueprint 에셋은 바뀌지 않는다.

- 링크는 경로를 요청한 대상마다 허용 여부를 답한다. 닫힌 문은 지금 그 문을 열 수 있는 Enemy에게만 통과를 허용하고, 열렸거나 부서진 문은 모두에게 허용한다.
- 링크를 지나는 비용이 300 추가되어, 짧은 우회로가 있으면 문을 열지 않고 돌아간다.
- 패널이 한쪽 면에만 있으면 링크도 그 방향으로만 통한다.

**State별 허용:**

| 구분 | State |
| --- | --- |
| 문을 연다 | Patrol, Investigate, TrackBlood, Chase, Attack(Chase로 바꾼 뒤), Search, Observe, Stalk, Relocate, Deceive, InteractEnvironment, Flee(v1.10, 조건은 §12.16) |
| 열지 않는다 | Hide, Recover(제자리에 머무름), EvadeImpact(공격받는 중에 패널 앞에 멈추지 않도록), Idle, AmbushWait, BreachDoor, Dead |

**규칙:**

- 플레이어와 같은 OPEN 버튼을 누른다(`UControlPanelButtonComponent::Press`). 비상 잠금 등 버튼의 사용 조건과 램프 표시가 그대로 적용된다.
- 태그 `AI.Interaction.Blocked`가 있는 문, ExitDoor, 엘리베이터 층 문은 열지 않는다(§8.1의 보호 정책과 같다).
- 손으로 배치해 문에 연결한 패널도 사용한다.
- 문을 여는 동안 조사·수색 제한 시간과 플레이어 시각 기억(3초)은 멈춘다. 멈추지 않으면 문이 열리는 순간 Chase가 끝난다.
- Chase 중 플레이어가 문 이쪽의 공격 범위에 들어오면 문 열기를 취소하고 싸운다.
- 지나간 뒤 문을 닫지 않으며, 버튼을 누르는 전용 애니메이션은 없다.

**설정** (`FEnemyStateMachineSettings`, 분류 `DoorOpen`):

| 이름 | 기본값 | 의미 |
| --- | --- | --- |
| `bEnableDoorOpen` | true | 기능 사용 |
| `DoorOpenTriggerDistance` | 350cm | 경로상 이 거리 안의 닫힌 문에 반응 |
| `DoorOpenReach` | 150cm | 버튼을 누를 수 있는 거리 |
| `DoorOpenPressDelay` | 0.4초 | 패널 앞에서 누르기까지의 시간 |
| `DoorOpenMaximumDuration` | 8초 | 넘으면 실패 |
| `DoorOpenFailureCooldown` | 10초 | 실패한 문을 경로와 시도에서 제외하는 시간 |

**함께 고친 문제:** 맵 측정 중에 찾았다.

| 문제 | 수정 |
| --- | --- |
| 조사 위치의 바닥을 300cm 위에서 찾아, 천장이 낮은 곳에서는 천장 윗면에 걸려 이동하지 못했다 | 실패하면 조사 위치 높이에서 다시 찾는다(`EnemyBaseAIController.cpp`) |
| BreachDoor가 문을 때리기에 조금 먼 곳에서 도착으로 처리되어 시간 초과까지 서 있었다 | 도착 판정에서 캡슐 반지름을 빼고, 허용 거리를 공격이 닿는 범위로 제한 |

**검증:** 프로젝트 복사본을 빌드해 실제 맵을 화면 없이 실행했다. LV_Boranaga_5에서는 패널이 있는 문 35개를 양쪽에서 한 번씩, 상황마다 70회 시험했다.

| 상황 | 문 너머 도달 | 도달하지 못한 경우 |
| --- | --- | --- |
| Investigate | 68 / 70 | 2회 모두 한쪽에 바닥이 없는 `BP_DestructibleDoor_Slide_C_18` |
| Chase (문 너머에서 시야를 잃은 상태) | 65 / 70 | 2회는 위와 같은 문, 3회는 다른 문을 여는 도중 시험용 순간 이동을 한 영향 |
| BreachDoor (비상 잠금 + 내구도 20%) | 63 / 70 | 1회는 바닥이 없는 문. 나머지는 문이 부서졌지만 25초 안에 도달하지 못했거나(2회) 문이 부서지지 않은 경우(4회). 이 중 문이 닫히던 중에 시작한 2회는 완전히 닫힌 뒤 다시 시험해 통과 |

| Patrol 맵 | 시간 | 연 문 | 최장 정지 | 이동 거리 |
| --- | --- | --- | --- | --- |
| LV_Boranaga_5 | 150초 | 15회 | 1.9초 | 280m |
| LV_Boranaga_4 / 1번 | 120초 | 3회 | 1.9초 | 295m |
| LV_1 / 1번 | 120초 | 2회 | 1.9초 | 300m |

새 테스트 `FPS.EnemyAI.Door.*` 4개를 포함해 `FPS` 테스트 113개 중 112개가 통과했다. 실패한 `FPS.Audio.UI.Assets`는 UI 사운드 에셋이 없어서이며 이 작업과 무관하다. 에디터 PIE에서 직접 플레이한 확인은 아직 하지 않았다.

**남은 점:**

- `InteractionType`이 `Prompt`인 문(LV_1의 `BP_DestructibleDoor_Rotate` 등)은 패널이 없어 Enemy가 열지 못한다. 열게 하려면 문에서 `ControlPanel`로 바꾼다.
- BreachDoor의 기존 조건은 그대로다. 열 수 없는 문이라도 내구도가 50%를 넘으면 부수지 않는다.

### 12.15. 전략 이동 도착 판정 수정 (2026-12-26, v1.9)

**증상:** 매복 지점 약 108cm 앞에서 멈춘 Enemy가 도착으로 처리되지 않아 12초 뒤 Ambush가 Timeout으로 끝났다.

**원인:** 경로 이동은 목표에서 `AcceptanceRadius + 캡슐 반지름 × 1.1` 거리에 들어오면 끝난다(60 + 45 × 1.1 = 109.5cm). 도착 판정은 그보다 작은 100cm(Relocate, Reveal)와 80cm(Observe)였다. Search도 121.5cm에서 멈출 수 있는데 판정은 120cm였다.

**수정:** `HasStrategicArrived`와 Search 도착 판정이 `CalculateMoveStopDistance`(위 거리 + 여유 5cm)보다 작은 반경을 쓰지 않는다. 테스트: `FPS.EnemyAI.Move.StopDistance`.

### 12.16. Flee 중 ControlPanel로 문 열기 (2026-12-26, v1.10)

**요구:** 도주 중에도 진로를 막은 문을 ControlPanel로 열 수 있게 한다. 문을 여는 절차와 설정은 §12.14와 같다.

**은신점 선택 순서:**

1. 가려진 곳 중 문을 열지 않고 갈 수 있는 곳
2. 가려진 곳 중 문을 열어야 갈 수 있는 곳
3. 노출되어 있지만 위협에서 더 먼 곳(이 안에서도 문을 열지 않는 곳이 먼저)

문을 여는 동안 약 2초 멈춰 있으므로, 바로 갈 수 있는 엄폐물이 있으면 그쪽을 쓴다.

**규칙:**

- 위협이 Enemy보다 더 가까이 있는 문은 쓰지 않는다. 위협의 위치는 다른 도주 판단과 같이 마지막으로 알려진 위치다.
- 문이 도중에 잠기거나 패널에 갈 수 없으면, 그 문을 10초 동안 제외하고 곧바로 다른 은신점을 찾는다. 없으면 §12.12처럼 Flee를 끝낸다.
- 문을 여는 시간은 정체 판정(1초)과 최대 도주 시간(12초)에 넣지 않는다. 문 하나에 쓰는 시간은 `DoorOpenMaximumDuration`(8초)으로 제한된다.
- 다른 State와 달리 문을 여는 동안 플레이어 시각 기억을 멈추지 않는다. 도주 뒤에 다시 추격할지는 이전과 같은 규칙으로 정해진다.
- 은신점 검색은 Flee로 바뀐 뒤에 한다. 문을 지나는 경로는 지금 State가 문을 열 수 있을 때만 나오는데, 이전에는 Hide나 Recover 상태에서 미리 검색했다.
- 나간 뒤 문을 닫지 않는다. 열린 문으로 은신점이 보이면 다음 은신점을 찾는다.

**구현:** `CanOpenDoorsInState`에 Flee 추가, 경로를 구분하는 `FindHideRoute`(`EnemyStateMachineComponent_Door.cpp`), 은신점 선택 `FindHideLocation_Upgrade`, 문을 연 뒤의 재개 `FinishDoorOpen`. 새 설정은 없으며 `bEnableDoorOpen`을 끄면 Flee에서도 열지 않는다.

**검증:** LV_Boranaga_5를 화면 없이 실행했다. 패널이 있는 문 35개의 양쪽(70회)에서 모든 문을 닫고, Enemy를 문 앞에, 플레이어 대역을 같은 방 안쪽에 둔 뒤 큰 피해를 주어 도주시켰다.

| 결과 | 문 열기 끔(이전 동작) | 문 열기 켬 |
| --- | --- | --- |
| 문을 열고 나가 Hide | 0 | 61 |
| 문을 열지 않고 Hide | 11 | 7 |
| 엄폐 없이 Flee 종료 | 58 | 1 |
| 시작 불가 | 1 | 1 |

- 종료 1회와 시작 불가 1회는 모두 한쪽에 바닥이 없는 `BP_DestructibleDoor_Slide_C_18`이다.
- 문을 열고 숨기까지 평균 7.6초, 가장 긴 정지는 1.9초였다. 은신점 검색 한 번은 평균 0.8ms, 최대 1.5ms다.
- 위협을 문 쪽에 둔 70회에서는 위협 쪽 문을 연 경우가 없었다. 39회는 다른 문을 열고 숨었다.
- 버튼을 누르기 직전에 문을 잠근 시험에서도 Flee에 멈춘 경우는 없었다. 다른 곳에 숨거나 Flee를 끝냈다.
- `FPS` 테스트 116개 중 115개 통과. 실패한 `FPS.Audio.UI.Assets`는 UI 사운드 에셋이 없어서이며 이 작업과 무관하다.
- 플레이어 대역은 움직이거나 쏘지 않았다. 에디터 PIE에서 직접 플레이한 확인은 아직 하지 않았다.

### 12.17. 문소리 반응 (2026-12-27, v1.11)

**요구:** 플레이어가 문을 여닫는 소리를 Enemy가 듣고 반응한다. 소리 재생을 포함한 전체 설계는 [DestructibleDoor_Sound_Design.md](DestructibleDoor_Sound_Design.md)에 있다.

**규칙:**

| 상황 | Enemy의 반응 |
| --- | --- |
| 플레이어가 문을 직접, 또는 ControlPanel로 움직임 | 일반 소리로 듣는다(§3.4.4). 열기 12m, 닫기 14.4m |
| 플레이어가 캐비닛에 드나듦 | 같은 규칙, 4m와 4.8m |
| 다른 Enemy나 자신이 문을 움직임 | 무시 (`bIgnoreEnemyGeneratedNoise`) |
| 비상 폐쇄, 엘리베이터, ExitDoor 잠금 해제 | 보고하지 않는다. 움직인 주체가 없어 플레이어의 단서가 아니다 |
| 문이 파괴됨 | 보고하지 않는다. 탄환 착탄과 폭발은 이미 전투 소음이다 |

- 움직이기 시작할 때 한 번만 보고한다. 멈춤까지 보고하면 문 한 번에 조사 목표가 두 번 바뀐다.
- 위치는 문간의 바닥 중앙이다. 문 중심(바닥에서 1~2m 위)에서 보고하면 바닥 검색이 위층을 잡을 수 있다.
- 음원이 비어 있거나 음량이 0이어도 Enemy는 같은 거리에서 듣는다.
- 벽은 반영하지 않는다(§3.4.7의 5번).

**구현:** `SetDoorOpenBy(bOpen, Instigator)`가 움직인 주체를 전달하고, `ReportDoorNoise`가 `Door` 태그로 `UAISense_Hearing::ReportNoiseEvent`를 부른다. 새 State는 없다.

**함께 수정한 기존 문제 (발소리 등 모든 일반 소리에 적용):**

1. **조사 지점에 도착해도 끝나지 않음.** 도착을 캡슐 중심(발에서 120cm 위)과 소리 위치의 3차원 거리 100cm로 판정했다. 바닥에서 난 소리에는 도착할 수 없어 12초 제한 시간까지 서 있었다. 이제 발 위치와, 이동이 실제로 멈추는 거리로 판정한다. 소리 위치에 NavMesh가 없어 옆 지점으로 이동한 경우에는 그 지점에 도착해도 인정한다(`InvestigateMoveGoal`).
2. **대기 중에 들은 소리를 놓침(§3.4.7의 1번).** `ResumeInvestigation`이 대기를 취소하고 새 위치로 이동하게 한다.

**검증:** LV_Boranaga_5를 화면 없이 실행했다. 패널이 있는 문 35개를 대상으로, Enemy를 문 근처 임의 위치에 두고 플레이어 대역이 문을 열게 했다.

| 결과 | 도착 판정 수정 전 | 수정 후 |
| --- | --- | --- |
| 소리를 듣고 조사한 횟수 | 11 | 45 |
| 조사가 끝날 때까지 걸린 시간 | 모두 12.1초 (시간 초과) | 평균 2.3초, 최대 6.6초 |

- 수정 전에는 시험용 배치 코드의 오류로 11개 문에서만 시험할 수 있었다.
- 수정 후 시험에는 이전에 시간 초과가 반복된 문을 다시 시험한 것이 포함된다. 13.4m에서 연 문은 예상대로 듣지 못했다.
- 테스트: `FPS.EnemyAI.Hearing.DoorNoise`(주체별 반응, 거리, 끄기, Hide 중 무시), `FPS.EnemyAI.Hearing.DoorDuringWait`(대기 중 들은 소리).
- 에디터에서 직접 플레이한 확인은 아직 하지 않았다. 거리 값은 시작값이며 플레이하며 조정해야 한다.

### 12.18. 섬광탄과 연막탄 (2026-12-28, v1.12)

**요구:** 섬광탄에 맞은 Enemy는 앞을 보지 못하고 멈춘다(사용자 선택). 연막은 Enemy의 시야만 막는다. 투척 무기 전체 설명은 [ThrowableWeapon_Analysis.md](ThrowableWeapon_Analysis.md)에 있다.

**섬광탄 규칙:**

| 항목 | 내용 |
| --- | --- |
| 맞는 조건 | 섬광 지점에서 18m 이내이고, 몸 중심이나 눈높이 중 한 곳이 벽에 가리지 않음 |
| 지속 시간 | 1~5초. 가까울수록, 섬광 쪽을 보고 있을수록 길다. 등지면 강도가 1/4이다 |
| 실명 | Sight와 플레이어 손전등 감지를 모두 막는다. 소리는 듣는다 |
| 멈춤 | 이동 속도 0, 공격 불가. 재생 중인 공격 몽타주와 열던 문은 취소한다 |
| 기억 | 플레이어를 보고 있었다면 마지막으로 본 위치를 기억한다. 멈춘 동안에는 이 기억이 만료되지 않는다 |
| 피해 | 없음 |
| 다시 맞음 | 남은 시간과 새 시간 중 긴 쪽을 쓴다 |

- 새 State를 만들지 않았다. 문 열기(§12.14)처럼 현재 State를 잠시 멈추는 단계이며, `TickComponent`에서 State 갱신보다 먼저 검사한다.
- 멈춘 동안 피격이나 소리로 State가 바뀔 수 있다. 바뀐 State는 멈춤이 끝난 뒤에 움직이기 시작한다.
- 10m 이내에서는 섬광탄이 터지는 소리 때문에 EvadeImpact로 바뀐다(§3.4.4). 회피 시간(`ImpactEvadeMaximumTime`, 기본 6초)은 멈춘 동안에도 흐르므로, 멈춤이 끝나면 남은 시간만 섬광 지점에서 멀어진 뒤 이전 행동으로 돌아간다.
- 끝나면 `ResumeStateAfterPause`가 State의 제한 시간을 멈춘 만큼 늦추고 이동을 다시 요청한다. 문 열기를 마칠 때 쓰던 코드를 분리해 함께 쓴다.

**연막 규칙:** 연막은 `UGasSystemSubsystem`에 등록되는 구 모양의 부피다. 시선이 연막을 지나는 1m마다 광학 깊이 1.5를 더하고, `GasSightOpticalDepthThreshold`(기본 1.6)를 넘으면 가스와 똑같이 시야가 막힌다. 약 1.1m를 지나면 가려진다. 가스 필터를 쓰던 Sight, 손전등 감지, 시야 확인이 모두 그대로 적용되므로 Enemy 쪽에 연막 전용 코드는 없다. 벽 너머의 시선에는 더하지 않는다.

**수류탄:** 피해를 주도록 고쳤다. Enemy는 기존 피격 반응을 그대로 쓴다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_Flash.cpp` (신규) | `ApplyFlashBlind(Duration, bStun)`, `IsFlashBlind`, `UpdateFlashStun` |
| `EnemyStateMachineComponent.cpp` | 멈춘 동안 State 갱신을 건너뛰고 목표 속도를 0으로 함 |
| `EnemyStateMachineComponent_Door.cpp` | `FinishDoorOpen`에서 `ResumeStateAfterPause` 분리. 문 열기 동작은 같다 |
| `EnemyBaseAIController.cpp` | `IsBlindedByFlash`(v1.16부터 `IsBlinded`)를 `IsSightBlockedByGas`와 `CanObserveLightPoint`에서 확인 |
| `GasSystemSubsystem.cpp` | `AddSmoke`, `GetSmokeOpticalDepth` |

**설정:** `DT_ThrowableWeaponProjectile`의 Flashbang 행에 있는 `EnemyFlashReaction`(`Stun and Blind`, `Blind Only`, `None`), `EnemyFlashMinDuration`, `EnemyFlashMaxDuration`, `FlashBehindScale`과 SmokeGrenade 행의 `SmokeExtinctionPerMeter`, `bSmokeBlocksEnemySight`.

**검증:** `FPS.Throwable.FlashStunsEnemy`(반응 3종, 벽 뒤, 방향에 따른 시간, 회복), `FPS.Throwable.SmokeBlocksEnemySight`(연막 통과, 옆, 벽 너머, 사라진 뒤), `FPS.Throwable.GrenadeDamage`. 기존 `FPS.EnemyAI` 테스트도 통과했다. NavMesh가 있는 레벨에서 추적 중에 맞고 다시 추적하는 모습은 아직 PIE로 확인하지 않았다.

**남은 점:** 섬광에 맞았을 때의 전용 애니메이션과 소리가 없어, 지금은 그 자리에 서 있기만 한다.

### 12.19. 화염병과 불길 (2026-12-28, v1.14)

**요구:** Enemy는 불길을 피해 돌아가고, 돌아갈 길이 없으면 기다리며, 몸에 불이 붙으면 달아난다(사용자 선택). 화염병 전체 설명은 [ThrowableWeapon_Analysis.md](ThrowableWeapon_Analysis.md) 13장에 있다. 아래 규칙은 불타는 문이나 물체의 불에도 똑같이 적용된다.

**규칙:**

| 상황 | 행동 |
| --- | --- |
| 불길 안 | 공격 중이어도 EvadeImpact로 바꿔 가장 가까운 바깥으로 나간다. 나올 때까지 죽음을 제외한 다른 전환을 막고, 0.5초마다 출구를 다시 찾는다 |
| 불이 붙은 채 밖으로 나옴 | `BeginFlee`로 달아나 숨는다. 위협 위치는 플레이어가 아니라 불길이다. 한 번 붙을 때마다 한 번만 시도한다 |
| 도주 대기 시간이라 달아날 수 없음 | 불길 밖에서 이전 State로 돌아간다 |
| 이동 경로 앞에 불길 | 다른 길이 있으면 돌아간다. 없으면 불길 `FireStopDistance`(1.5m) 앞에 멈춰 목표를 바라본다. 0.5초마다 길을 다시 찾고, 열리면 이어서 간다 |
| Flee 중 앞에 불길 | 기다리지 않고 다른 은신점을 고른다. 불길을 지나야 하는 은신점은 처음부터 제외한다 |
| EvadeImpact 중 앞에 불길 | 다른 회피 지점을 고른다 |
| 공격 범위 안에 보이는 대상 | 불길 때문에 기다리지 않는다 |
| 불 피해 | 추격을 일으키지 않고, 던진 사람의 위치 단서도 만들지 않는다. 고통 소리와 전략의 피해 기록에는 반영한다 |

**몸에 붙은 불:** 불길 안에서 초당 10, 벗어난 뒤 3초 동안 초당 5의 피해를 받는다. 플레이어와 같은 `UBurnStatusComponent`를 쓴다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_Fire.cpp` (신규) | `UpdateFireHazard`, 불길 탈출, 도주 연결, 불길 앞 대기 |
| `EnemyStateMachineComponent.cpp` | `TickComponent`에서 섬광 멈춤 다음, State 갱신보다 먼저 불길을 검사. 전환 제한, 회피 지점에서 불길 제외, `Fire` 피해 처리 |
| `EnemyStateMachineComponent_Door.cpp` | 불길을 지나는 은신 경로 제외 |
| `EnemyAITypes.h` | `EEnemyTransitionReason` 끝에 `FireHazard` 추가. 우선순위는 `Emergency`(P1) |
| `EnemyBase.h/.cpp` | `BurnStatusComponent` 추가. 불이 붙으면 `NotifyCaughtFire` 호출 |
| `FireAreaComponent`, `FireSubsystem` | NavMesh에 비용 20배의 `UNavArea_Fire`를 표시하고, 위치와 경로가 불길에 걸리는지 알려 준다 |

- 우회는 NavMesh 비용이 맡는다. 3m의 불길을 지나는 비용이 60m를 돌아가는 것과 같다. 지나갈 수 없는 영역으로 만들지 않은 이유는 불길 안의 Enemy가 길을 찾지 못해 갇히기 때문이다.
- 대기는 새 State가 아니라 현재 State를 잠시 멈추는 단계다. 끝나면 `ResumeStateAfterPause`가 제한 시간을 멈춘 만큼 늦추고 이동을 다시 요청하므로, 추격의 막힘 판정이나 문 부수기로 넘어가지 않는다.
- 문을 여는 동안에는 불길 대기를 시작하지 않는다. 불길 안에 들어가면 탈출이 우선이다.

**설정:** `Enemy|Fire`의 `FireStopDistance`(기본 150cm). 불길의 피해와 시간은 `DT_ThrowableWeaponProjectile`의 Molotov 행과 프로젝트 설정 > Game > Fire에 있다.

**검증:** `FPS.Throwable.Molotov.EnemyEscape`(0.7초 만에 탈출, 도주와 은신), `EnemyPath`(우회, 외길에서 대기 후 피해 없이 통과), `EnemyChase`(추격 중 대기 후 플레이어에게 도달), `Damage`. 기존 `FPS.EnemyAI` 테스트 48개도 통과했다. 실제 레벨에서의 모습은 아직 PIE로 확인하지 않았다.

**남은 점:**

- 보지 못한 불길도 경로 계산에서 피한다. 불길이 10초면 꺼지므로 단순하게 두었다.
- 불이 붙었을 때의 전용 애니메이션이 없다. 몸에는 불꽃 이펙트만 붙는다.
- 불빛을 보고 조사하러 오지는 않는다.

### 12.20. 자동문 통과 (2026-12-29, v1.15)

**요구:** 센서로 열리는 `AAutomaticDoor`를 플레이어와 Enemy가 똑같이 쓴다. 문 자체의 설명은 [AutomaticDoor.md](AutomaticDoor.md)에 있다.

**규칙:**

| 상황 | 행동 |
| --- | --- |
| 진로에 닫힌 자동문 | 장애물로 보지 않고 그대로 걸어간다. 센서가 문을 연다. 패널 단계(§12.14)를 거치지 않으므로 모든 State에서 통과한다 |
| 은신 경로에 자동문 | 막히지 않은 경로로 본다. 위협과의 거리 비교(§12.16)는 하지 않는다 |
| 내구도가 낮은 자동문 | 부수지 않는다 |
| 비상 잠금, 센서 꺼짐 | 자동문으로 취급하지 않는다. 패널이 없으므로 다른 길을 찾거나 BreachDoor 조건을 따른다 |
| 환경 행동(InteractEnvironment) | 문을 여닫는 행동의 대상에서 제외한다. 센서가 결과를 되돌리기 때문이다 |
| 소리 | 플레이어가 연 문소리만 단서가 된다(§12.17). 저절로 닫히는 소리는 단서가 아니다 |

**구현:** 자동문도 양쪽을 잇는 `UDoorNavLinkComponent`를 만든다. `ADestructibleDoor::OpensByItselfFor(Enemy)`가 참이면 링크 통과를 허용하고, `FindClosedDoorOnSegment`와 `FindDoorBlockingDestination`이 그 문을 건너뛴다.

**검증:** `FPS.Door.Automatic` 7개 통과. LV_Boranaga_5의 슬라이드 문 12개를 실행 중에만 자동문으로 바꾸고 `BP_EnemyMonster_B`를 문 너머로 보냈을 때 12마리 모두 통과했다. 6m 앞에서 출발해 통과까지 약 1.5초가 걸렸고(같은 자리의 패널 문은 약 4초), 문은 통과한 뒤 저절로 닫혔다.

**남은 점:** 링크를 지나는 추가 비용 300은 패널 문과 같다. 자동문을 더 자주 쓰게 하려면 비용이 낮은 영역 클래스를 따로 만든다.

### 12.21. 가스 분사에 당황 (2026-12-29, v1.16)

**요구:** 플레이어가 Enemy 근처의 GasPipe를 쏴 구멍을 내고, 갑자기 분사된 가스에 Enemy가 직접 맞으면 일시적으로 당황하고 시야를 방해받는다. 세부 규칙은 사용자가 골랐다.

**규칙:**

| 항목 | 동작 |
| --- | --- |
| 맞는 조건 | 구멍이 난 지 1초 이내이고, 몸(캡슐)의 어느 부분이든 분사 원뿔(기본 길이 2.5m, 반각 13도)에 닿으며, 사이에 벽이 없음. 누가 뚫었는지는 상관없다 |
| 당황 (1.5초) | 처음 0.5초는 움찔하며 멈춘다. 나머지 1초는 고르지 않은 걸음으로 가장 가까운 분사 범위 밖까지 물러난다. 진행 중인 공격과 문 열기는 끊긴다 |
| 시야 방해 (3초) | 맞은 순간부터 플레이어와 손전등 빛을 보지 못한다. 소리는 듣는다 |
| 끝난 뒤 | 하던 State를 이어서 한다. 플레이어가 보이면 다시 Chase로 바꾸고, 안 보이면 마지막으로 본 위치를 찾는다. 당황하는 1.5초는 기억 시간(3초)에서 빼지 않는다 |
| 재발동 | 맞은 순간부터 8초 동안 다시 당황하지 않는다. 가스 피해는 그대로 받는다 |
| 제외 | 사망, 불길에서 탈출 중, 섬광으로 멈춘 중, 이미 새고 있던 분사, 가스 공급이 끊긴 파이프, 저장을 불러온 뒤의 기존 구멍 |

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_Gas.cpp` (신규) | `ApplyGasBurst`, `UpdateGasPanic`, 물러날 곳 찾기(`FindGasExit`) |
| `Objects/Gas/GasJet.h` (신규) | 분사 원뿔과 몸이 닿는지 계산하는 `FGasJet` |
| `GasPipe.h/.cpp` | 구멍이 난 시각(`OpenedAt`, 저장하지 않음)을 기록하고, `Simulate`(0.2초마다)에서 새 구멍의 분사에 맞은 Enemy에게 알린다 |
| `EnemyStateMachineComponent.cpp` | `TickComponent`에서 섬광, 불길 다음에 가스 당황을 검사. 당황 중 이동 속도 |
| `EnemyStateMachineComponent_Flash.cpp`, `_Fire.cpp` | 당황 중 섬광을 맞으면 섬광이 이어받는다. 당황 중에는 불길 앞 대기를 하지 않는다 |
| `EnemyBaseAIController` | `IsBlindedByFlash`를 `IsBlinded`로 바꾸고 가스 시야 방해도 포함 |
| `EnemyDebugPanelSubsystem.cpp` | 디버그 패널(N 키)에 `Gas panic` / `Gas blind` 표시 |

- 새 State가 아니라 현재 State를 잠시 멈추는 단계다. 당황 중 소리나 피해로 State가 바뀌어도 물러나는 이동이 우선이고, 끝나면 `ResumeStateAfterPause`가 그 State의 이동을 다시 요청한다.
- 반응 판정은 피해 판정과 다르다. 분사 피해는 기존대로 몸 중심과 눈높이 두 점만 검사하므로, 다리에만 맞으면 피해 없이 당황할 수 있다.
- 총알이 파이프에 맞는 소리도 들으므로 EvadeImpact(§3.4.4)로 함께 바뀔 수 있다. 이때는 당황이 끝난 뒤 남은 시간 동안 착탄 지점에서 계속 멀어진다.
- 방에 퍼진 가스의 시야 차단(`GasSightOpticalDepthThreshold`)과 별개다. 3초가 지나도 방의 가스가 짙으면 계속 보지 못한다.

**설정:** Enemy 블루프린트의 StateMachine 컴포넌트 > `Enemy|Gas`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bReactToGasBurst` | 켜짐 | 끄면 이 반응 전체를 쓰지 않는다 |
| `GasSurpriseWindow` | 1초 | 구멍이 난 뒤 이 시간 안에 맞아야 당황한다 |
| `GasFlinchDuration` | 0.5초 | 멈춰 있는 시간 |
| `GasPanicDuration` | 1.5초 | 당황 전체 시간(멈춤 포함). 0이면 시야만 방해받는다 |
| `GasBlindDuration` | 3초 | 시야 방해 시간 |
| `GasPanicCooldown` | 8초 | 다시 당황하기까지의 시간 |
| `GasPanicMovementSpeed` | 200cm/s | 물러나는 최고 속도 |
| `GasPanicMontage`, `GasPanicSound` | 비어 있음 | 당황할 때 재생할 애니메이션과 소리 |

분사 길이와 각도는 GasPipe 블루프린트의 `JetLength`, `JetHalfAngle`이 정한다.

**검증:** `FPS.EnemyAI.Gas.Panic`(0.1초 뒤 반응, 약 0.95초에 분사 범위 이탈, 1.5초 뒤 행동 재개, 3초 실명, 8초 재발동 제한), `Rules`(옆, 먼 거리, 벽 뒤, 오래된 구멍, 끔, 공급 차단에서는 반응 없음. 섬광과 겹침, 당황 중 사망), `SightReturns`(`BP_EnemyMonster_B`의 실제 감지로 시야 방해 뒤 플레이어를 다시 보고 Chase와 Attack). 실제 레벨에서의 모습은 아직 PIE로 확인하지 않았다.

**남은 점:**

- 전용 애니메이션과 소리가 없어 지금은 멈춤과 걸음으로만 표현한다.
- 당황이 끝난 뒤의 경로는 분사를 피하지 않는다. 플레이어가 분사 너머에 있으면 다시 지나가며 피해를 받을 수 있다.

### 12.22. 플레어의 빛 (2026-12-29, v1.17)

**요구:** Enemy는 플레어의 빛을 싫어해서 가까이 오지 않는다(사용자 선택). 플레어 전체 설명은 [ThrowableWeapon_Analysis.md](ThrowableWeapon_Analysis.md) 14장에 있다.

**피하는 범위:** 타는 플레어에서 5m 안이면서 벽이나 닫힌 문에 가리지 않은 곳. 플레어가 어두워지면 함께 줄어든다. 물러날 때는 1m 더 나가서 경계에서 떨지 않는다.

**규칙:**

| 상황 | 행동 |
| --- | --- |
| 이동 경로가 빛을 지남 | 다른 길이 있으면 돌아간다. 없으면 빛 1.5m 앞에서 멈춰 목표를 바라본다. 0.5초마다 길을 다시 찾는다 |
| 3초를 기다려도 막혀 있음 | 전략 모드에서는 계획을 끝내고 Decision이 다시 고른다. 전략을 쓰지 않는 Enemy는 계속 기다린다 |
| 빛 안에 있음 | EvadeImpact로 바꿔 가장 가까운 바깥으로 나간다. 플레어를 든 플레이어를 지나치는 길은 고르지 않는다. 이미 시작한 공격 모션은 끝까지 한다 |
| 1초 동안 나갈 길이 없음 | 4초 동안 빛을 무시한다. 플레이어가 보이면 공격한다 |
| Hide, Recover 중 빛이 닿음 | Flee로 바꿔 다른 은신점을 찾는다 |
| Flee, 전술 지점 선택 | 빛 안의 지점과 빛을 지나는 은신 경로를 제외한다 |
| 빛 밖에서 공격 범위 안에 플레이어가 보임 | 기다리지 않고 공격한다 |
| 플레이어가 빛 안에 있다고 알고 있음 | 속임수 전략을 후보에서 빼고, DirectEngage는 바로 공격할 수 있을 때만 남긴다. Observe, Stalk 등으로 어두운 곳에서 지켜본다 |
| 불길과 겹침 | 불길에서 나오는 것이 먼저다. 이때는 빛 안으로 들어갈 수 있다 |

빛은 플레이어의 위치를 알려 주지 않는다. `LightCue`를 만들지 않고, 플레이어가 빛 안에 있는지는 Enemy가 보고 있거나 기억하는 위치로만 판단한다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_Flare.cpp` (신규) | `UpdateFlareLight`, 빛에서 나가기(`FindLightExit`), 빛 앞 대기(`UpdateLightWait`), 반격, 다시 판단하기 |
| `EnemyStateMachineComponent.cpp` | `TickComponent`에서 섬광, 불길, 가스 당황 다음에 빛을 검사. 회피 지점에서 빛 제외, 추격으로 바로 돌아가는 조건에 빛 추가 |
| `EnemyStateMachineComponent_Door.cpp`, `_Strategic.cpp` | 빛을 지나는 은신 경로와 빛 안의 도주 지점 제외 |
| `EnemyUtilityEvaluator.cpp`, `EnemyStrategyTypes.h` | 후보 제외 조건 `player in light` (`bPlayerInLight`) |
| `EnemyDecisionComponent.cpp` | Observe, Ambush, Retreat, Reveal 지점에서 빛 안을 제외 |
| `EnemyAITypes.h` | `EEnemyTransitionReason` 끝에 `LightHazard` 추가. 우선순위는 `Survival`(P2)로, 불길의 `Emergency`(P1)보다 낮다 |
| `FlareSubsystem`, `FlareBurnComponent` | 위치와 경로가 빛에 걸리는지 알려 주고, 바닥에 멈춘 플레어만 NavMesh에 비용 20배의 `UNavArea_FlareLight`를 표시한다 |

- 들고 있거나 날아가는 플레어는 NavMesh를 바꾸지 않는다. Enemy가 0.1초마다 앞의 경로와 현재 위치를 검사한다.
- 전략 모드에서 플레이어가 빛 안에 계속 보이면 1초마다 다시 판단한다. DirectEngage가 빠지면 모든 전략이 재사용 대기 중일 수 있고, 시야를 잃은 적이 없으므로 새 감지도 오지 않아 Enemy가 가만히 서 있던 문제를 막는다.

**설정:** Enemy 블루프린트의 StateMachine 컴포넌트 > `Enemy|Flare`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bAvoidFlareLight` | 켜짐 | 끄면 빛을 무시한다 |
| `LightLeaveMargin` | 100cm | 나갈 때 더 멀어지는 거리 |
| `LightStopDistance` | 150cm | 빛 앞에서 멈추는 거리 |
| `LightWaitLimit` | 3초 | 전략 모드에서 기다리는 시간 |
| `LightCorneredTime` | 1초 | 나갈 길이 없을 때 반격하기까지의 시간 |
| `LightIgnoreDuration` | 4초 | 반격하며 빛을 무시하는 시간 |

피하는 거리 5m는 `DT_ThrowableWeaponProjectile`의 Flare 행 `AvoidRadius`가 정한다.

**검증:** `FPS.Throwable.Flare`

| 테스트 | 결과 |
| --- | --- |
| `EnemyAvoid` | 열린 곳에서는 빛에 들어가지 않고 돌아갔다. 복도가 막히면 6m 거리에서 기다렸다가 플레어가 어두워진 뒤 지나갔다. 벽 너머의 플레어는 3m 옆이어도 무시했다 |
| `EnemyBackOff` | 플레어를 들고 다가가면 물러났고 가장 가까웠던 거리는 4.9m였다. 12초 동안 빛 안에 있던 시간은 0.4초 이하이고, 플레이어는 공격받지 않았다. 전략 모드에서는 Observe와 Stalk로 지켜봤다 |
| `EnemyCornered` | 막다른 복도에서 1.3초 뒤 반격했다 |

기존 `FPS.EnemyAI` 테스트 51개도 모두 통과했다. 실제 레벨에서의 모습은 아직 PIE로 확인하지 않았다.

**남은 점:**

- 보지 못한 플레어도 경로 계산에서 피한다. 불길(§12.19)과 같은 단순화다.
- 전략 모드에서 전략이 모두 재사용 대기 중이면 Observe와 Idle을 짧게 오갈 수 있다. 테스트를 되풀이했을 때 한 번은 12초 중 Idle이 3초였다.
- 전용 애니메이션과 소리가 없어 멈춤과 걸음으로만 표현한다.

### 12.23. 케미라이트 조사 (2026-12-29, v1.18)

**요구:** Enemy는 처음 보는 케미라이트를 보면 다가와서 조사한다(사용자 선택). 케미라이트 전체 설명은 [ThrowableWeapon_Analysis.md](ThrowableWeapon_Analysis.md) 15장에 있다.

**규칙:**

| 상황 | 행동 |
| --- | --- |
| Idle, Patrol, TrackBlood, Search 중 12m 안에서 처음 보는 스틱이 보임 | Investigate로 가서 조사하고, 기존 대기 시간 뒤 하던 일로 돌아간다. 여러 개가 보이면 가장 가까운 것을 고른다 |
| 스틱 조사를 시작한 뒤 30초 | 새로 본 스틱은 기억만 한다. 길 표시를 따라 플레이어에게 가지 않게 한다 |
| 이미 본 스틱 | 다시 조사하지 않는다. Enemy마다 따로 기억한다. 주워서 다시 던진 것은 새 스틱이다 |
| 이미 Investigate 중 | 기억만 하고 30초 제한을 시작한다. 대부분 그 스틱의 소리를 듣고 온 경우이고, 총성 같은 단서는 스틱보다 중요하다 |
| 플레이어를 보고 있거나 기억함, Chase, Attack, 전략 상태 | 하던 일을 계속하고 기억만 한다 |
| Flee, Hide, Recover | 확인하지 않는다 |
| 벽, 닫힌 문, 연막 뒤에 있거나 Enemy가 실명 중 | 보지 못한 것이다. 기억하지 않는다 |
| 스틱이 플레어의 빛이나 불길 안에 있음 | 기억만 하고 들어가지 않는다 |
| 저장에서 불러온 스틱 | 모든 Enemy가 이미 본 것으로 친다 |
| 떨어지는 소리 | 8m 안에서 들리는 일반 소리(태그 `ChemLight`)다. 조사하러 오며, 다른 투척 무기의 충돌 소리처럼 피하지 않는다 |

스틱은 플레이어의 위치를 알려 주지 않는다. 문 부수기를 허용하는 `LightCue`를 만들지 않고, 신뢰도 0.15, 오차 8m의 `MarkerSeen`만 기억에 남긴다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_ChemLight.cpp` (신규) | `NotifyChemLightSeen`: 본 스틱 기억, 30초 제한, 상태별 판단. 조사는 기존 `ProcessUnconfirmedInvestigationClue`를 쓴다 |
| `EnemyBaseAIController.cpp` | `PollChemLights`: 손전등을 확인하는 주기(0.3초)에 가까운 스틱을 `CanObserveLightPoint`로 검사한다 |
| `EnemyEvidence.h`, `EnemyMemoryComponent.cpp` | 증거 종류 `MarkerSeen`과 감쇠, 디버그 색 |
| `ThrowableWeaponProjectile.cpp` | 케미라이트의 충돌만 `UAISense_Hearing::ReportNoiseEvent`로 알린다 |
| `ChemLightSubsystem` | 놓인 스틱의 목록과 거리 검색 |

**설정:** Enemy 블루프린트의 StateMachine 컴포넌트 > `Enemy|ChemLight`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bInvestigateChemLight` | 켜짐 | 끄면 스틱을 봐도 반응하지 않는다. 떨어지는 소리는 계속 듣는다 |
| `ChemLightNoticeRange` | 1200cm | 스틱을 알아보는 거리 |
| `ChemLightInvestigateCooldown` | 30초 | 다음 스틱을 조사하기까지의 시간 |

소리가 들리는 거리는 `DT_ThrowableWeaponProjectile`의 ChemLight 행 `ImpactNoiseRange`가 정한다.

**검증:** `FPS.Throwable.ChemLight`

| 테스트 | 결과 |
| --- | --- |
| `EnemyInvestigate` | 8m 앞의 스틱으로 가서 조사하고 돌아갔다. 벽 뒤, 15m 거리, 저장에서 온 것, 플레어 빛 안의 것은 조사하지 않았다. 가는 중에 스틱을 주워도 그 자리까지 갔다. 제한이 끝난 뒤 새 스틱에는 다시 반응했다 |
| `EnemyTrail` | 5m 간격으로 놓은 6개 중 첫 번째만 조사하고 따라오지 않았다 |
| `EnemyBusy` | 추격을 멈추지 않았다. 등 뒤 5m에 떨어진 소리에는 조사하러 왔고 10m에서는 반응하지 않았다. 어느 경우에도 도망가지 않았다 |

기존 `FPS.EnemyAI` 테스트도 통과했다. 다만 `Gas.SightReturns`(§12.21)는 되풀이하면 가끔 실패한다. 시야가 돌아온 뒤 추격 대신 Observe나 Stalk를 고르는 경우를 테스트가 받아들이지 않기 때문이다. 실제 레벨에서의 모습은 아직 PIE로 확인하지 않았다.

**남은 점:**

- 주워서 다시 던지면 30초마다 같은 Enemy를 부를 수 있다. 너무 강하면 제한 시간을 늘린다.
- 스틱을 살펴보는 전용 애니메이션이 없어 기존 조사 동작을 쓴다.

### 12.24. 방 온도: 고온만 기피 (2026-12-30, v1.19)

**요구:** Enemy는 추위에 영향을 받지 않고, 고온만 피한다(사용자 결정). 온도 시스템 전체 설명은 [RoomTemperature_Design.md](RoomTemperature_Design.md)에 있다.

**규칙:** `UEnemyDecisionComponent::ComputeRoomHazard01`이 구하는 Room 위험도(§12.11의 5-6)에 고온 항을 더했다. 가스, 산소, 비상 단계, 고온 중 가장 큰 값을 쓴다.

| 방 온도 | 40℃ 이하 (영하 포함) | 50℃ | 55℃ | 60℃ 이상 |
| --- | ---: | ---: | ---: | ---: |
| 위험도 | 0 | 0.4 | 0.6 | 0.8 |

- **55℃부터** `HazardAvoidThreshold`(0.6)에 이르러 그 방의 수색 지점과 전술 지점이 후보에서 빠진다. 40~55℃에서는 점수만 낮아진다. 이 온도는 `HazardTolerance`가 0일 때의 값이다. 저항이 있는 개체는 더 뜨거운 방도 고른다.
- Enemy는 자기가 들어가 본 방의 온도만 안다. 떠난 뒤에는 기억이 옅어져 다시 후보가 된다.
- 바뀌는 것은 다음에 갈 곳을 고르는 판단뿐이다. 전략 모드에서만 동작한다. 플레이어를 쫓는 중에는 뜨거운 방에도 들어가고, 이미 안에 있다고 뛰쳐나오지 않는다. 불꽃을 피하는 행동(§12.19)은 그대로다.
- 온도는 Enemy에게 피해나 감속을 주지 않는다. 피해 종류 `Cold`와 `Heat`는 플레이어 체온 컴포넌트만 만든다.
- 온도 유지장치(`ATemperatureRegulator`)를 일부러 부수지는 않는다. v1.40부터 패널로 끄고 켠다(§12.44).

**플레이에 미치는 결과:** 추운 방은 플레이어에게만 불리하다. 추운 방에 숨어도 Enemy는 평소처럼 수색한다.

**설정:** Project Settings > Game > Temperature > Enemy

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `EnemyHeatStart` | 40℃ | 위험도가 오르기 시작하는 온도 |
| `EnemyHeatFull` | 60℃ | 위험도가 최대가 되는 온도 |
| `EnemyHeatHazard` | 0.8 | 최대 위험도. 0이면 고온도 무시한다 |

**검증:** `FPS.Temperature.Enemy`와 `FPS.Temperature.Model`에서 -60℃의 위험도 0, 55℃의 위험도 0.6, -60℃ 방에 20초 있어도 체력이 줄지 않는 것을 확인했다. 뜨거운 방을 실제로 피해 다니는 모습은 자동 테스트나 PIE로 확인하지 않았다.

### 12.25. 수리 소음 (2026-12-30, v1.20)

플레이어가 오브젝트를 수리하는 동안 1.5초마다 소음이 난다. 수리 시스템 전체 설명은 [DestructibleRepair_Design.md](DestructibleRepair_Design.md)에 있다.

- **소음:** `UAISense_Hearing::ReportNoiseEvent`, 태그 `Repair`, 원인은 플레이어, 위치는 플레이어의 발밑. 범위는 오브젝트의 `RepairSettings.NoiseRange`(기본 1200cm)이고 0이면 나지 않는다.
- **반응:** 발소리와 같은 일반 소음으로 처리한다. `Repair` 전용 코드는 없다. 들린 위치를 단서로 기억하고 조사하러 가며, 매복이나 미행 중이면 다음 판단에 반영한다. 이미 플레이어를 쫓거나 공격하는 중이면 무시한다.
- 키를 떼면 소음도 멈춘다. Enemy는 마지막으로 들린 위치를 조사한다.
- Enemy는 오브젝트를 수리하지 않는다. 플레이어가 고친 문과 조명은 다시 부술 수 있다.

**검증:** `FPS.Repair.Noise`에서 청각을 가진 AI가 10m에서 듣고 15m에서 듣지 못하는 것을 확인했다. Enemy가 실제로 찾아오는 모습은 확인하지 않았다.

### 12.26. Enemy 숨소리 (2026-12-30, v1.21)

Enemy가 들숨과 날숨 소리를 낸다. 전체 설명과 조정 방법은 [EnemyBreathing_System.md](EnemyBreathing_System.md)에 있다.

- **구조:** `UEnemyBreathingComponent`가 플레이어 숨소리의 계산(`FPlayerBreathState`)을 다시 쓴다. State, 이동 속도, 스태미나, 체력을 읽기만 하고 AI의 판단에는 영향을 주지 않는다.
- **은밀 상태:** Stalk과 AmbushWait에서는 숨을 참는다(`SneakVolume` 0). Observe는 가장 약하게 숨 쉰다.
- **공포 단서:** 추격이나 도주가 끝나도 한동안 헐떡이므로, 플레이어는 지치거나 다친 Enemy를 소리로 알아챌 수 있다.
- **청각:** `ReportNoiseEvent`를 부르지 않으므로 다른 Enemy가 듣지 않는다.
- **새 State를 추가할 때:** `FEnemyBreathStateLoads::Get`에 넣지 않으면 쉬는 상태와 같은 부하 0을 쓴다. 숨을 참아야 하면 `FEnemyBreathingSettings::IsSneaking`에도 추가한다.

**검증:** `FPS.EnemyAI.Breathing.Settings`, `.States`, `.Assets`가 통과했고, `LV_Boranaga_5`에서 숨소리가 재생되는 것을 화면 없이 확인했다. 음색과 크기는 귀로 확인하지 않았다.

### 12.27. 조준 회피 (2026-12-30, v1.22)

**요구:** 플레이어가 총으로 조준하고 있다는 것을 Enemy가 알아차리면 조준 방향에서 벗어나는 회피 이동을 한다. 세부 규칙은 사용자가 골랐다.

기존 회피(EvadeImpact, 지그재그)는 총소리나 착탄이 있어야 시작한다. 이 회피는 쏘기 전, 조준 단계에서 시작한다.

**규칙:**

| 항목 | 동작 |
| --- | --- |
| 알아차리는 조건 | Enemy가 플레이어를 직접 보고 있고, 플레이어가 쏠 수 있는 총을 들고 있으며, 조준선이 몸(캡슐)에서 50cm 이내를 지나고, 사이가 막히지 않음. 거리는 3m~30m |
| 반응 시간 | 조준이 유지된 시간으로 센다. 정조준(ADS) 0.25초, 일반 조준 0.5초. 조준선이 벗어나면 쌓인 만큼 같은 속도로 줄어든다 |
| 조준으로 보지 않는 경우 | 장전 중, 무기 교체 중, 정조준 없이 달리는 중, 메뉴·오브젝트 운반 등으로 총을 쓸 수 없을 때, 투척 무기나 손전등만 든 경우 |
| 이동 | 조준선의 옆으로 2~4m, 최고 800cm/s. 후보는 좌우 각각 세 방향(바로 옆, 플레이어 쪽 30도, 반대쪽 30도)과 세 거리, 모두 18곳 |
| 후보 선택 | 플레이어에게 가려지는 자리가 있으면 먼저 고른다. 없으면 이미 치우쳐 있는 쪽을 고르고, 조준선이 몸 한가운데면 좌우를 무작위로 고른다. 닫힌 문, 불길, 플레어의 빛을 지나는 곳은 제외 |
| 끝난 뒤 | 하던 State를 이어서 한다. Observe에서 관찰 지점에 서 있었다면 돌아가지 않고 새 자리에서 계속 관찰한다 |
| 재발동 | 회피가 끝난 뒤 2초 동안 다시 피하지 않는다. 그 뒤 다시 반응 시간만큼 조준되어야 한다 |
| 피하지 않는 State | Attack, Flee, Hide, Recover, Dead, EvadeImpact, BreachDoor, 이미 시작한 환경 행동 |
| 그 밖의 제외 | 공격 범위 안 또는 3m 이내, 공격 동작 중, ControlPanel로 문을 여는 중, 지그재그 이동 중(이미 옆으로 움직이고 있음), 공중, 섬광·불길·가스·플레어 빛에 반응하는 중 |

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyStateMachineComponent_AimDodge.cpp` (신규) | 조준 판정(`GetPlayerAimLine`, `IsAimedAtByPlayer`), `UpdateAimDodge`, 피할 곳 찾기(`FindAimDodgeGoal`) |
| `EnemyStateMachineComponent.h/.cpp` | 설정값. `TickComponent`에서 섬광, 불길, 가스, 플레어 다음에 검사. 회피 중 이동 속도. `SetState`에서 피하지 않는 State가 되면 회피를 끝냄 |
| `EnemyStateMachineComponent_Flash.cpp`, `_Gas.cpp` | 섬광이나 가스에 맞으면 회피를 끝낸다 |
| `EnemyDebugPanelSubsystem.cpp` | 디버그 패널(N 키)에 `Aim noticed N%` / `Aim dodging` 표시 |
| `Tests/EnemyAimDodgeTests.cpp` (신규) | 아래 검증 |

- 새 State가 아니라 가스 당황(§12.21)처럼 현재 State를 잠시 멈추는 단계다. 회피 중 소리나 피해로 다른 State가 되면, 피할 수 있는 State에서는 회피를 마저 하고 나머지에서는 바로 끝낸다.
- 조준선은 총알과 같은 카메라의 위치와 정면이다. 기울이기, 앉기, 엎드리기가 그대로 반영된다. 탄 퍼짐은 반영하지 않는다.
- **정보 공정성:** `bTargetCurrentlyVisible`이 아니면 조준을 검사하지 않는다. 등 뒤나 벽 너머의 조준은 알 수 없다.
- 회피 중에는 플레이어를 바라보며, 가려져서 시야를 잃어도 기억 시간 3초를 쓰지 않는다.
- 추격 중 맞으면 피격 감속이 회피 속도에도 적용된다.

**설정:** Enemy 블루프린트의 StateMachine 컴포넌트 > `Enemy|Aim Dodge`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bDodgePlayerAim` | 켜짐 | 끄면 이 회피를 쓰지 않는다 |
| `AimDodgeSightsNoticeTime` | 0.25초 | 정조준에 반응하는 시간 |
| `AimDodgeHipNoticeTime` | 0.5초 | 일반 조준에 반응하는 시간 |
| `AimDodgeCooldown` | 2초 | 회피가 끝난 뒤 다시 피하기까지의 시간. 늘리면 맞히기 쉬워진다 |
| `AimDodgeLineMargin` | 50cm | 조준선이 몸에서 이만큼 벗어나도 조준으로 본다 |
| `AimDodgeMinimumDistance` | 300cm | 이보다 가까우면 피하지 않는다 |
| `AimDodgeMaximumDistance` | 3000cm | 이보다 멀면 알아차리지 못한다 |
| `AimDodgeMinimumStep`, `AimDodgeMaximumStep` | 200cm, 400cm | 피하는 거리 |
| `AimDodgeMovementSpeed` | 800cm/s | 피하는 속도 |
| `AimDodgeMaximumDuration` | 1.2초 | 이 시간이 지나면 도착하지 못해도 끝낸다 |
| `AimDodgeMontage` | 비어 있음 | 회피할 때 재생할 애니메이션 |

**검증:** `FPS.EnemyAI.AimDodge.Step`(정조준 0.25초, 일반 조준 0.5초에 반응, 조준선에서 1.5m 이상 이탈, 2초 이상 간격, 추격 재개), `Rules`(몸에서 먼 조준, 보지 못함, 벽, 총 없음, 근거리, 끔, 먼 거리, 도주, 총을 쓸 수 없음에서는 반응 없음. Observe와 Investigate에서는 반응), `Cover`(기둥이 있는 쪽으로 피함), `Interrupt`(섬광, 도주, 사망으로 끝남), `Senses`(`BP_EnemyMonster_B`의 실제 감지로 앞에서는 피하고 등 뒤의 조준에는 반응하지 않음). 실제 레벨에서의 모습과 난이도는 아직 PIE로 확인하지 않았다.

**남은 점:**

- 전용 애니메이션이 없어 지금은 빠른 옆 이동으로만 보인다.
- 피할 곳을 찾지 못하면(좁은 통로 등) 0.5초 뒤부터 다시 시도하고, 그동안 하던 행동을 계속한다.

### 12.28. 신체 부위별 피격 반응 (2026-12-31, v1.23)

**요구:** 총알에 맞은 신체 부위에 따라 Enemy가 다르게 반응한다. 세부 규칙은 사용자가 골랐다.

**부위 판정:** 총알은 대부분 메시보다 바깥에 있는 캡슐에 먼저 맞아 뼈 이름이 비어 있다. `AEnemyBase::FindHitBone`이 총알 경로를 몸 안쪽까지 이어 실제로 닿는 뼈를 찾고, `GetBodyPart`가 뼈를 머리, 몸통, 왼팔, 오른팔, 왼다리, 오른다리로 나눈다. 등 쪽의 작은 팔도 팔이다. 어느 부위에도 닿지 않으면 가까운 부위를, 그것도 없으면 몸통으로 본다. 물리 에셋에 머리 충돌체가 없어, 머리는 `head` 뼈 앞쪽 10cm를 중심으로 반지름 20cm인 구로 계산한다. 캡슐과 에셋은 바꾸지 않았다.

**반응:**

| 부위 | 한 발 | 3초 안에 여러 발 |
| --- | --- | --- |
| 머리 | 윗몸과 목이 총알 방향으로 젖혀짐 | 2발: 0.5초 비틀거리며 멈추고, 다음 공격까지의 대기가 처음부터 다시 시작 |
| 몸통 | 상체가 움찔함. Chase의 피격 감속은 그대로 | 8발: 0.4초 멈칫함 |
| 팔 | 맞은 팔이 튕김 | 5발: 공격 대기가 다시 시작되고 4초 동안 공격 간격 1.5배 |
| 다리 | 맞은 다리가 꺾이고 1초 동안 속도 80% | 5발: 0.7초 휘청인 뒤 5초 동안 속도 60% |

- 좌우 팔과 다리는 따로 센다. 산탄은 한 번 쏠 때 부위마다 최대 3발로 센다.
- 큰 반응 뒤 6초 동안은 같은 부위의 큰 반응이 다시 나오지 않고, 그동안 맞은 것은 세지 않는다.
- 비틀거림은 새 State가 아니라 가스 당황(§12.21)처럼 현재 State를 잠시 멈추는 단계다. 끝나면 `ResumeStateAfterPause`로 이어서 한다. 비틀거리는 동안 플레이어를 기억하는 시간은 줄지 않는다.
- 비틀거리지 않는 때: Flee, Hide, Recover, Dead, 섬광, 가스 당황, 불길이나 플레어 빛에서 벗어나는 중, 이미 시작한 환경 행동. 다리 감속은 Flee에서도 적용한다. 비틀거리는 중에 Flee가 되면 비틀거림(최대 0.7초)을 마친 뒤 도망친다.
- 다리 감속은 Chase의 피격 감속과 곱해지고, 지그재그와 조준 회피에도 적용된다.
- 조준 회피와 문 열기는 비틀거리면 끝난다. 섬광, 가스, 사망은 비틀거림을 끝낸다.
- 폭발, 불, 가스 피해와 방향이 없는 피해는 부위 반응을 일으키지 않는다.

**헤드샷 피해:** 총알의 머리 판정도 같은 방법을 쓴다. 전에는 캡슐에 막혀 `HeadShotAdditionalDamage`가 사실상 더해지지 않았다. 계산식은 그대로다: 머리 피해 = `DefaultDamage` + 추가 피해 + `HeadShotAdditionalDamage`. Enemy가 아닌 대상의 판정은 바뀌지 않았다.

**움직임 표현:** `UEnemyAnimInstance`의 Proxy가 애니메이션 블루프린트의 결과 위에 뼈 회전과 비틀거림 애니메이션을 더한다. 블루프린트에 노드나 몽타주 슬롯이 필요 없다. `Anim_Monster_10_Damage`(머리, 몸통)와 `Damage2`(다리)는 몸을 옆으로 돌린 자세로 만들어져 있어 재생할 때 현재 골반 방향에 맞춰 돌린다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyHitReactionTypes.h` (신규) | `EEnemyBodyPart`, `FEnemyHitReactionSettings` |
| `EnemyStateMachineComponent_HitReaction.cpp` (신규) | 부위별 횟수, 큰 반응, 비틀거림, 감속, 공격 간격 |
| `EnemyStateMachineComponent.h/.cpp`, `_Flash.cpp`, `_Gas.cpp` | 설정값, `TickComponent`에서 가스 다음에 검사, 속도와 공격 간격 반영, 섬광·가스·사망 때 끝냄 |
| `EnemyBase.h/.cpp` | `FindHitBone`, `GetBodyPart`, `ReceiveDamage`에서 부위 전달 |
| `Projectile.h/.cpp` | Enemy에게 총알 방향 전달, 머리 판정에 `FindHitBone` 사용 |
| `EnemyAnimInstance.h/.cpp` | 뼈 꺾임과 비틀거림 재생 |
| `EnemyDebugPanelSubsystem.cpp` | 디버그 패널(N 키)에 `Hit stagger / limp / leg slow / arm weak` 표시 |
| `Tests/EnemyHitReactionTests.cpp` (신규) | 아래 검증 |

**설정:** Enemy 블루프린트의 StateMachine 컴포넌트 > `Enemy|Hit Reaction`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bEnabled` | 켜짐 | 끄면 부위별 반응을 쓰지 않는다. 헤드샷 피해는 유지 |
| `HitMemory` | 3초 | 이 시간 안에 맞은 것을 함께 센다 |
| `MaximumHitsPerShot` | 3 | 산탄 한 번에 부위마다 세는 최대 수 |
| `BigReactionCooldown` | 6초 | 같은 부위의 큰 반응 사이 간격 |
| `HeadHits`, `TorsoHits`, `ArmHits`, `LegHits` | 2, 8, 5, 5 | 큰 반응에 필요한 발수. 0이면 나오지 않는다 |
| `HeadStaggerDuration`, `TorsoStaggerDuration`, `LegStaggerDuration` | 0.5초, 0.4초, 0.7초 | 멈추는 시간 |
| `ArmWeakDuration`, `ArmAttackCooldownScale` | 4초, 1.5 | 팔 부상 시간과 공격 간격 배율 |
| `LegSlowDuration`, `LegSlowSpeedScale` | 1초, 0.8 | 다리에 한 발 맞았을 때 |
| `LimpDuration`, `LimpSpeedScale` | 5초, 0.6 | 절뚝거림 |
| `FlinchScale` | 1 | 뼈가 꺾이는 정도. 0이면 꺾이지 않는다 |
| `StaggerAnimation`, `LegStaggerAnimation` | `Damage`, `Damage2` | 비틀거릴 때 재생할 애니메이션 |

머리 구의 크기와 위치는 Enemy 블루프린트의 `Enemy|Combat` > `HeadHitRadius`(20cm), `HeadHitOffset`(10cm)에서 조절한다.

**검증:** `FPS.EnemyAI.HitReaction.Parts`(`BP_EnemyMonster_B`를 네 방향에서 겨눠 14개 뼈의 부위 확인), `Bullet`(권총탄을 실제로 발사해 머리 21, 몸통과 다리 1의 피해. 관통탄도 한 발에 한 번만 피해), `Big`(필요한 발수, 멈추는 시간, 감속, 재발동 제한, 회복), `Rules`(산탄, 오래된 피격, 도주, 섬광, 끔, 폭발, 사망), `Pose`(맞은 부위만 총알 방향으로 움직이고 돌아옴, 비틀거림 중 몸 방향 유지). 실제 레벨에서의 모습과 난이도는 아직 PIE로 확인하지 않았다.

**남은 점:**

- `SK_Monster_B`에는 `neck_01`과 `head` 뼈에 붙은 메시가 없다. 머리 판정은 어깨 사이 가시가 모인 곳이며, 머리에 맞으면 윗가슴이 함께 젖혀지게 했다.
- 등 쪽에서 쏘면 등이 머리를 가려 몸통으로 판정될 수 있다.
- 몸통 피해 1, 체력 10,000에서는 권총 헤드샷 2발(42)이 2초 안에 들어가면 피해 35 기준을 넘어 도주한다(재도주 제한 6초). 비틀거림보다 도주가 잦으면 헤드샷 피해나 도주 기준을 함께 조절해야 한다.
- 절뚝거림은 속도로만 표현한다. 전용 걷기 애니메이션이 없다.
- 공격 피해는 시작 0.5초 뒤에 들어가므로(§12.42, v1.38), 그 전에 비틀거리면 그 공격은 피해 없이 끊긴다.

### 12.29. 뒤돌면 다가오기: Creep (2026-12-31, v1.25)

플레이어와 마주쳐 서로 본 뒤 플레이어가 뒤돌면, Enemy가 소리를 죽이고 등 뒤로 천천히 다가온다. 다시 돌아보면 상황에 따라 멈추거나 엄폐물 뒤로 숨는다.

**왜 따로 만들었나:** Stalk은 플레이어와 6~14m를 유지하고 6m 안으로는 다가가지 않는다. 플레이어가 보이면서 5m(`DirectChaseOverrideDistance`) 이내면 시선과 상관없이 바로 Chase가 된다. 그래서 등 뒤까지 몰래 다가오는 행동이 나올 수 없었다.

**흐름:**

| 단계 | 조건 | 동작 |
| --- | --- | --- |
| 1. 마주침 | Enemy가 플레이어를 보고 있고, 플레이어의 시선이 Enemy에서 25도 이내로 합계 0.5초 이상. 마지막으로 본 뒤 10초 동안 기억 | 기억만 한다. 하던 Observe나 Stalk을 계속한다 |
| 2. 뒤돎 | 시선이 100도 이상 벗어난 채 0.4초 유지, 거리 5~20m, Observe나 Stalk 중 | 하던 계획을 바꿔 Creep 시작 |
| 3. 접근 (`Approach`) | 시선이 60도 밖 | 150cm/s로 플레이어의 등 뒤 1m를 향해 이동 |
| 4. 돌아봄 | 시선이 60도 이내로 돌아옴 | 일단 멈추고(`Freeze`) 0.3초 뒤 아래 표에 따라 한 번 고른다 |
| 5. 도달 | 공격 거리 안 | 경고(Alert) 0.35초 뒤 Chase와 Attack |

각도는 수평 방향만 본다. 위아래를 보는 것은 뒤돈 것이 아니다.

**돌아봤을 때 멈출지 숨을지:**

| 상황 | 행동 |
| --- | --- |
| 5m 이내 | 멈춘다. 1.5초 이상 똑바로(25도 이내) 바라보면 경고 뒤 덮친다 |
| 5~9m | 멈춘다. 플레이어가 총으로 조준하고 있거나 Enemy 체력이 50% 이하면 숨는다 |
| 9m 이상 | 숨는다 |
| 숨어야 하는데 7m 안에 갈 수 있는 엄폐물이 없음 | 멈춘다 |
| 5m보다 먼 곳에 멈춰 있는데 1.5초 이상 똑바로 바라봄 | 엄폐물이 있으면 숨고, 없으면 Creep을 끝내고 다른 전략을 고른다 |

- 멈춘 동안 플레이어를 바라보고 서 있다. 시선이 75도 밖으로 벗어나면 다시 접근한다.
- 엄폐물은 플레이어의 눈에서 몸 가운데, 머리, 양쪽이 모두 가려지는 가장 가까운 곳이다. 플레이어에게서 5m 이내, 닫힌 문, 불길, 플레어 빛을 지나는 곳은 제외한다. `RelocateMovementSpeed`(360)로 이동한다.
- 엄폐물 뒤에서 2~4초 기다린 뒤 마지막으로 본 위치로 다시 다가간다. 한 번의 Creep에서 두 번까지만 숨는다. 그 뒤에는 멈추기만 한다.
- 엄폐물 뒤에서 다시 눈에 띄었을 때 5m 이내면 경고 뒤 덮친다.

**끝나거나 시작하지 않는 경우:**

- 20초(숨는 시간 제외)가 지나거나 거리가 25m를 넘으면 끝낸다. 끝난 뒤 15초 동안 다시 시작하지 않는다.
- 플레이어가 시야에서 사라지면 마지막으로 본 위치까지 가고, 없으면 끝내 Decision이 다음 전략을 고른다.
- 최근 3초 안에 맞았으면 시작하지 않고, 도중에 맞으면 Chase가 된다. 도주, 섬광, 불길, 가스, 플레어, 조준 회피는 지금처럼 먼저 처리한다. 엄폐물로 가는 중에는 조준 회피를 하지 않는다.
- 플레어 빛 안의 플레이어에게는 시작하지 않는다.
- 전략 모드(`bEnableStrategicAI`)의 Enemy만 한다. 지금은 `BP_EnemyMonster_B`다.

**정보 공정성:** 시선은 `bTargetCurrentlyVisible`일 때만 읽는다. 벽 너머에서 돌아선 것은 알 수 없다.

**구현:**

| 파일 | 변경 |
| --- | --- |
| `EnemyGazeTracker.h` (신규) | 시선 각도와 마주침, 뒤돎, 응시 시간. World 없이 테스트할 수 있는 구조체 |
| `EnemyStateMachineComponent_Creep.cpp` (신규) | 시작, 접근, 멈춤, 엄폐물 찾기, 숨기, 덮치기 |
| `EnemyStateMachineComponent.h/.cpp`, `_Strategic.cpp` | 매 Tick 시선 기록, Stalk State에서 Creep 실행, Creep 속도. Creep 중에는 5m 이내 즉시 Chase(D9)를 적용하지 않는다 |
| `EnemyStateMachineComponent_AimDodge.cpp` | 엄폐물로 가는 중에는 회피하지 않음 |
| `EnemyStrategyTypes.h`, `EnemyUtilityEvaluator.cpp`, `EnemyDecisionComponent.h/.cpp` | `EEnemyStrategy::Creep`, `StartCreep()`, 쿨다운. 점수 경쟁에는 들어가지 않고 뒤돎으로만 시작한다 |
| `EnemyStrategySettings.h/.cpp` | `Creep` 설정값과 검증 |
| `EnemyDebugPanelSubsystem.cpp` | 디버그 패널(N 키)에 `Gaze 134 deg  approach` 표시 |
| `Tests/EnemyCreepTests.cpp` (신규) | 아래 검증 |

새 State가 아니라 Stalk State에서 실행하는 별도 계획이다. 문 열기, 무음 음성, 작은 숨소리가 그대로 적용된다. 발소리는 느린 속도에 맞춰 작게(볼륨 0.45) 난다.

**설정:** `DT_EnemyStrategy` > `Creep`

| 값 | 기본값 | 설명 |
| --- | --- | --- |
| `bEnableCreep` | 켜짐 | 끄면 이 행동을 하지 않는다 |
| `CreepLookAngle` / `CreepContactSeconds` / `CreepContactMemory` | 25도 / 0.5초 / 10초 | 마주침으로 보는 각도, 시간, 기억 시간 |
| `CreepTurnAngle` / `CreepTurnSeconds` | 100도 / 0.4초 | 뒤돈 것으로 보는 각도와 시간 |
| `CreepFreezeAngle` / `CreepResumeAngle` | 60도 / 75도 | 멈추는 각도와 다시 움직이는 각도 |
| `CreepReactSeconds` / `CreepCaughtSeconds` | 0.3초 / 1.5초 | 멈출지 숨을지 고르는 시간, 들킨 것으로 보는 시간 |
| `CreepMinStartDistance` / `CreepMaxStartDistance` / `CreepMaxDistance` | 500 / 2000 / 2500cm | 시작 거리와 포기 거리 |
| `CreepSpeed` | 150cm/s | 접근 속도 |
| `CreepRepathInterval` | 0.5초 | 목표 갱신 간격 |
| `CreepMaxSeconds` / `CreepCooldown` | 20초 / 15초 | 최대 시간과 다시 시작하기까지의 시간 |
| `CreepHideDistance` / `CreepHideHealth` | 900cm / 0.5 | 이 거리 이상이거나 체력 비율이 이 이하면 숨기를 고른다 |
| `CreepHideMaxPath` | 700cm | 엄폐물까지의 최대 경로 |
| `CreepHideMinSeconds` / `CreepHideMaxSeconds` / `CreepMaxHides` | 2초 / 4초 / 2회 | 숨어 있는 시간과 횟수 |

**결정 (2026-12-31, 사용자):** 1 지켜보는 중에만 시작(A), 2 멈춤(A)과 숨기(C)를 상황에 따라 선택, 3 공격 거리까지 와서 공격(A), 4 작은 발소리와 숨소리 유지(A), 5 항상 시작하고 15초 쿨다운(A).

**검증:** `FPS.EnemyAI.Creep` 8개 통과(Gaze, Approach, Rules, Freeze, Pounce, Cover, Interrupt, Senses). `Senses`는 실제 `BP_EnemyMonster_B`의 시각과 전략으로 12~18m에서 마주친 뒤 뒤도는 상황을 5번 돌리며, 확인한 실행에서는 5번 모두 접근을 시작했다. `FPS.EnemyAI` 전체 73개와 `FPS.Throwable`, `FPS.Weapon`, `FPS.Gas`, `FPS.Fire` 46개도 통과했다.

**남은 점:**

- PIE에서 느낌과 실제 맵의 엄폐물 선택을 확인하지 않았다.
- Enemy의 `AudioDataAsset`이 비어 있으면 덮치기 전 경고 소리(Alert)가 들리지 않는다. 시간 0.35초는 그대로 적용된다.
- 처음 마주친 거리가 5m 이내면 지금처럼 바로 Chase가 되므로 Creep이 나오지 않는다.

### 12.30. 사다리 이동: 특수 이동 0, 1단계 (2026-12-31, v1.26)

Enemy가 `ADestructibleLadder`로 층을 오간다. 설계, 설정값, 구현 기록은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md)에 있고, 여기에는 이 문서의 다른 규칙과 만나는 부분만 적는다.

| 항목 | 규칙 |
|---|---|
| 새 State 여부 | 아니다. 문 열기처럼 지금 State를 멈췄다가 바닥에 서면 이어 간다 |
| 쓰는 State | Patrol, Investigate, Search, TrackBlood, Chase, Stalk, Relocate, Flee. Creep 중에는 쓰지 않는다 |
| 매달린 동안의 전환 요청 | 거절하고 기억했다가, 바닥에 선 뒤 가장 급한 것 하나를 적용한다. 사망만 바로 적용한다. 1.5초보다 오래된 EvadeImpact는 버린다 |
| 전략 계층 | 매달린 동안 새 판단과 Intent를 받지 않는다. 진행 중이던 Intent의 만료 시간은 걸린 시간만큼 늘린다 |
| Tick 순서 | 매달림과 추락은 섬광보다 먼저, 사다리 앞에서 기다리기는 모든 반응 뒤, 조준 회피 앞에서 확인한다 |
| 섬광, 가스, 화염 | 손을 놓고 떨어진 뒤 반응한다 |
| 피격 | 매달린 동안 비틀거리지 않는다. 1초 안에 최대 체력의 15% 이상을 잃으면 떨어지고 0.6초 비틀거린다 |
| 공중 사망 | 바닥까지 떨어진 뒤 이동과 충돌을 끈다. 사다리가 아니라 공중에서 죽어도 같다 |
| 플레이어가 사다리에 있을 때 | `LadderPursuit`: `WaitForPlayer`(기본) 또는 `FollowAndAttack` |

**검증:** `FPS.EnemyAI` 82개 통과(새 `FPS.EnemyAI.Traversal` 9개 포함). `LV_Boranaga_5_2F`의 사다리 2개를 양방향으로 통과했다. 플레이하며 본 느낌은 확인하지 않았다.

### 12.31. 벽 넘기와 점프: 특수 이동 2단계 (2026-12-31, v1.27)

맵에 놓은 `AEnemyTraversalLink`를 따라 상자에 오르고, 낮은 벽을 넘고, 틈을 건너거나 뛰어내린다. 놓는 방법과 설정값은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 12장에 있다.

- State를 멈췄다가 이어 가는 방식, 쓰는 State, 전환 보류는 §12.30의 사다리와 같다.
- 1~2초 안에 끝나므로 섬광, 가스, 화염에는 착지한 뒤 반응한다. 점프 중 큰 피해를 받으면 착지한 뒤 비틀거린다.
- 뛰기 전 0.25초 웅크리고, 착지한 뒤 0.3초 멈춘다. 플레이어가 대응할 시간이다.
- `LV_Boranaga_5_2F`에 링크 16개를 놓았다(테이블 6개, 선반, 사물함, 계단실 2곳). 다른 맵에는 없다.
- 넘다가 막히면 1.5초 뒤 온 길로 되돌아 내려온다.

**검증:** `FPS.EnemyAI` 86개 통과(새 테스트 `Traversal.Mantle`, `Jump`, `LinkInterrupt`, `ClimbBack` 포함). 맵의 링크 16개도 게임 모드에서 통과했다.

### 12.32. 웅크리기: 특수 이동 3단계 (2026-12-31, v1.28)

천장이 낮은 자리 앞에서 몸을 240cm에서 140cm로 낮추고, 지나가면 일어선다. 자세한 조건과 설정값은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 13장에 있다.

- State나 이동 명령을 바꾸지 않는 자세다. 이동하는 모든 State에서 작동하고, 가던 길을 그대로 간다.
- 낮은 천장 아래에서는 State 속도의 0.6배로 걷는다.
- Stalk와 Creep(§12.29)은 넓은 곳에서도 웅크린 채 접근한다. 속도는 그대로다. 엄폐물로 달려갈 때와 공격 직전 경고에서는 일어선다. `bCrouchToSneak`으로 끈다.
- 웅크린 동안 눈과 맞는 범위도 낮아진다. 낮은 가구 뒤의 Enemy는 서로 보이지 않을 수 있다.

**검증:** `FPS.EnemyAI` 88개 통과(새 테스트 `Traversal.Crouch`, `CrouchSneak` 포함).

### 12.33. 벽타기와 기는 자세: 특수 이동 4단계 (2026-12-31, v1.29)

네 발로 벽을 오르고, 머물고, 머리부터 내려온다. 자세한 동작과 조건은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 14장에 있다.

- **아직 AI가 스스로 쓰지 않는다.** 천장 이동을 만드는 6단계에서 Stalk, Relocate, AmbushWait, Chase에 연결한다. 지금은 콘솔 명령 `ai.Enemy.ClimbWall`로 볼 수 있다.
- 벽에 있는 동안 State는 멈추고, 바닥에 서면 이어진다(사다리와 같다, §12.30).
- 부위별 피격 반응(§12.28)은 벽에서도 맞은 부위대로 나온다. 1초 안에 최대 체력의 15% 이상 맞거나 섬광, 화염, 가스를 맞으면 떨어진다.
- 눈의 위치와 시선은 벽에 붙은 머리를 따른다.

**검증:** `FPS.EnemyAI` 92개 통과(새 테스트 `Traversal.Wall`, `WallRules`, `WallFall`, `WallHit`).

### 12.34. 환풍구 기어가기: 특수 이동 5단계 (2026-12-31, v1.30)

맵에 놓은 `AEnemyCrawlPassage`가 두 방을 NavMesh 링크로 잇고, Enemy가 네 발로 지나간다. 자세한 동작, 놓는 방법, 후보 방은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 15장에 있다. `LV_Boranaga_5_2F`에 5개를 놓았다(§12.38).

- **쓰는 State:** Patrol, Investigate, Search, Chase, Stalk, Relocate, Flee. 경로가 통로를 지나면 스스로 쓴다. 지나는 동안 State는 멈추고, 나와서 일어서면 이어진다(§12.30).
- **통로에 숨은 플레이어:** Chase 중에 들어가는 것을 보았거나 입구 250cm 안에서 놓쳤을 때만 따라 들어간다. 머리 앞 약 1m에서 멈추고 공격한다.
- **끼어들기:** 큰 피해를 받으면 0.3초 멈춘다. 섬광, 화염, 가스를 맞으면 가까운 입구로 나간 뒤 반응한다. 막히면 뒤로 기어 나온다. 죽으면 그 자리에 남는다.
- 한 통로는 한 번에 한 명만 쓴다.

**검증:** `FPS.EnemyAI` 96개 통과(새 테스트 `Traversal.Vent`, `VentRules`, `VentInterrupt`, `VentPlayer`).

### 12.35. 천장 매복과 은밀한 이동: 특수 이동 6단계 (2026-12-31, v1.31)

벽을 타고 천장에 올라가 매복하거나 방 안을 이동한다. 자세한 동작, 설정, 방별 성공률은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 16장에 있다. 천장 매복 지점은 `LV_Boranaga_5_2F`에 27개를 놓았다(§12.38).

- **매복:** 지점 종류 `CeilingAmbush`가 새로 생겼다. Ambush 전략이 이 지점도 고른다. AmbushWait에서 올라가고, 길이 없으면 바닥에서 기다린다. 플레이어가 아래를 지나가면 소리를 내고 0.4초 뒤 등 뒤로 떨어져 Chase로 이어진다.
- **은밀한 이동:** Stalk과 Relocate에서 목표가 같은 방 6m 이상 떨어져 있고 플레이어가 보고 있지 않을 때 쓴다. 15초 간격을 둔다.
- **들키거나 총을 맞으면** 떨어져서 추격한다. 계획 결과는 `Exposed`로 남는다.
- **공정성:** 떨어지기 전에 소리가 나고, 착지하고 0.5초 뒤부터 공격한다.
- 매달린 동안 State는 멈춘다(§12.30). 매복이 플레이어 없이 끝나면 계획 결과는 `Timeout`이다.

**검증:** `FPS.EnemyAI` 101개, `FPS.Throwable` 39개, 사다리 6개, 엎드리기 2개 통과. 새 테스트는 `Traversal.Ceiling`, `CeilingRules`, `CeilingFall`, `CeilingAmbush`, `CeilingSneak`이다.

### 12.36. 추격 중 천장: 특수 이동 7단계 (2026-12-31, v1.32)

Chase에서 바닥 길이 나쁘거나 총구가 향해 있으면 천장으로 다가온다. 자세한 동작과 설정은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 17장에 있다.

- **시작:** 플레이어가 지금 보이고, 같은 방에서 6~20m 떨어져 있고, 다음 중 하나일 때다. 바닥 길에 불이나 빛이 있다, 길이 직선의 2배 이상이다, 총구가 0.7초 동안 향했다. 조준 회피(§12.27)가 먼저 일어난다.
- **끝:** 소리를 내고 0.4초 뒤 떨어져 플레이어에게서 2~4m 떨어진 곳에 선다. 첫 공격은 착지 0.5초 뒤부터다.
- **제한:** 천장에는 8초까지만 있고, 내려온 뒤 15초 동안 다시 쓰지 않는다.
- **정보 공정성:** 시야를 잃으면 마지막으로 본 자리까지만 간다(§1.2).
- 도주는 바로 떨어진 뒤 적용한다. 스치는 총알은 무시하고, 큰 피해에는 떨어진다.

**검증:** `FPS.EnemyAI` 103개, `FPS.Throwable` 39개, 사다리 6개, 엎드리기 2개 통과. 새 테스트는 `Traversal.CeilingChase`, `CeilingChaseLimits`다.

### 12.37. 벽과 천장의 자유로운 길 `FreeCrawl`: 특수 이동 8단계 (2026-12-31, v1.33)

천장으로 가는 길을 찾는 두 번째 방식이다. 기본값은 `Planned`이고, `SurfacePathMode`로 바꾼다. 자세한 내용은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 18장에 있다.

- 방마다 벽과 천장의 그래프를 여러 프레임에 나누어 만들고, A*로 장애물을 돌아가는 길을 찾는다.
- 매복, 은밀한 이동, 추격 중 천장의 시작 조건은 바뀌지 않는다. 길을 더 자주 찾을 뿐이다.
- 은밀히 움직일 때는 플레이어가 보고 있는 곳을 피한다. 추격할 때는 지금 보이는 플레이어만 따라간다(§1.2).
- `LV_Boranaga_5_2F`에서 이동 성공률은 16%에서 67%, 매복은 26%에서 71%로 올랐다.

**검증:** `FPS.EnemyAI` 105개, `FPS.Throwable` 39개, `FPS.Ladder` 6개, Prone 2개 모두 통과. `Gas.SightReturns`(가끔 실패하던 테스트)는 중간 실행에서 한 번 실패했고, 그 뒤 세 번은 통과했다. 새 테스트는 `Traversal.SurfaceGraph`, `FreeCrawlChase`다.

### 12.38. 소리, 환풍구와 천장 매복 지점 배치: 특수 이동 9단계 (2026-12-31, v1.34)

자세한 내용은 [EnemyTraversal_Design.md](EnemyTraversal_Design.md) 15.8, 16.9, 19장에 있다.

- **배치:** `LV_Boranaga_5_2F`에 환풍구 5개와 천장 매복 지점(`CeilingAmbush`) 27개를 놓았다.
- **매복 지점 고르기:** `FindAmbushPoint`가 점수가 비슷하면 지난번과 다른 종류(천장 또는 바닥)를 고른다. Ambush 전략의 점수는 바뀌지 않는다.
- **소리 4종:** 벽과 천장, 환풍구 안, 덮개가 떨어질 때, 천장에서 떨어지기 전. 떨어지기 전 신호는 목소리 데이터가 비어 있어 들리지 않던 것을 고쳤다. 모두 임시 소리이고 AI 청각에는 영향이 없다.

**검증:** `FPS.EnemyAI` 106개, `FPS.Throwable` 39개, `FPS.Ladder` 6개, Prone 2개 모두 통과. 새 테스트는 `Traversal.Sounds`다. 소리와 난이도는 PIE에서 확인해야 한다.

### 12.39. 플레이어를 쳐다보는 머리 (2027-01-01, v1.35)

Enemy가 플레이어를 보고 있고 몸이 플레이어 쪽을 향하면, 목과 머리를 돌려 플레이어의 얼굴(카메라 위치)을 쳐다본다. 표현만 바꾸며 시야, 청각, 전략, 피격 판정 방법은 바뀌지 않는다.

**쳐다보는 조건 (모두 만족):**

- 플레이어가 지금 시야에 보인다(`IsTargetCurrentlyVisible`). 소리를 들었거나 마지막 위치를 기억할 뿐이면 돌리지 않는다. 모르는 위치를 머리 방향으로 알려 주지 않기 위해서다.
- 플레이어가 몸 정면에서 90도 안에 있다. 쳐다보기 시작한 뒤에는 105도까지 유지해 경계에서 머리가 왔다 갔다 하지 않는다.
- Enemy와 플레이어가 살아 있고, 섬광이나 가스로 눈이 멀지 않았다.

State는 가리지 않는다. 등을 보이고 달아날 때(Flee, `FakeRetreat`)는 각도 조건 때문에 돌아보지 않는다.

**움직임:**

- 좌우 65도, 위아래 45도까지 돌린다. 그보다 옆에 있으면 끝까지 돌린 채로 둔다.
- 회전의 40%는 `neck_01`, 60%는 `head`가 맡는다. 애니메이션의 머리 방향에서 85도 넘게는 꺾지 않는다.
- 0.35초에 걸쳐 돌아보고, 같은 시간에 걸쳐 원래 자세로 돌아간다. 플레이어가 움직이면 조금 늦게 따라간다.
- 메쉬 기준으로 계산하므로 웅크린 자세와 벽, 천장에서도 동작한다.

**구현:** `UpdateHeadLook`이 방향과 비중을 정하고, Proxy의 `ApplyLook`이 블루프린트 결과 위에 뼈를 돌린다. 순서는 점프, 웅크리기, 사다리, 기기, **머리**, 비틀거림, 꺾임이다. 그래서 피격 반응은 그대로 위에 더해진다. 애니메이션 블루프린트의 노드는 바꾸지 않았다.

**설정:** `ABP_EnemyAnimInstance`의 Class Defaults > `Enemy | Head Look`

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `bLookAtPlayer` | 켜짐 | 기능 켜기 |
| `LookFacingAngle` | 90도 | 몸이 플레이어를 향한다고 보는 각도 |
| `LookMaxYaw` / `LookMaxPitch` | 65도 / 45도 | 머리가 돌아가는 한계 |
| `LookFollowSpeed` | 8 | 플레이어를 따라가는 빠르기. 낮추면 느리게 따라온다 |
| `LookBlendTime` | 0.35초 | 돌아보고 되돌아가는 시간 |

**검증:** `FPS.EnemyAI` 107개, `FPS.Throwable` 39개, `FPS.Ladder` 6개, Prone 2개 모두 통과. 새 테스트는 `HeadLook`이다. 보이지 않을 때 돌리지 않음, 좌우와 위의 플레이어를 오차 5도 안에서 쳐다봄, 한계 각도, 뒤에 있을 때 돌아옴, 웅크린 자세를 확인한다. 서기, 웅크리기, 천장 자세는 화면으로도 확인했다. 느낌은 PIE에서 확인해야 한다.

### 12.40. 캐비닛 수색과 플레이어 끌어내기 (2027-01-01, v1.36)

플레이어가 숨어 있다고 의심되는 `ADestructibleCabinet`에 다가가 문을 연다. 안에 플레이어가 있으면 그 자리에서 공격하거나, 붙잡아 밖으로 끌어낸 뒤 공격한다. 새 State `CabinetSearch`가 맡으며, 전략 시스템이 꺼져 있어도 동작한다.

Enemy는 문을 열기 전까지 안에 누가 있는지 모른다. 소리와 정황만으로 움직이므로 빈 캐비닛을 열 수도 있다.

**의심하는 단서:**

| 단서 | 조건 | 열어 볼 확률 |
| --- | --- | --- |
| 안에서 난 소리 | 닫힌 캐비닛 내부에서 난 플레이어의 소리를 들음. 거친 숨소리(4m), 발소리, 재장전, 15m 안의 총성 | 100% |
| 들어가는 것을 봄 | 마지막으로 본 위치가 캐비닛 안이거나 문 앞 | 100% |
| 혈흔 | 따라간 혈흔이 캐비닛 2.5m 안에서 끝남 | 90% |
| 캐비닛 문소리 | 플레이어가 여닫은 문소리를 들음 | 80% |
| 근처에서 놓침 | 추격하다 놓친 위치에서 4.5m 안에 캐비닛이 있음 | 60% |
| 수색 | 수색하거나 조사한 지점에서 7m 안에 있음 (캐비닛마다 판정) | 35% |

- 거리 조건에 벽은 통하지 않는다. 벽 너머의 캐비닛은 후보가 아니다.
- 닫힌 캐비닛 안의 혈흔은 보이지 않으므로 따라가지 않는다. 흔적은 문 앞에서 끝난 것으로 본다.
- 확률에서 빠지면 그 캐비닛은 20초 동안 정황만으로 다시 판정하지 않는다.
- 열어 봤는데 비어 있으면 60초 동안 다시 열지 않는다. 그 뒤에 새로 난 소리나 새 혈흔이 있으면 바로 다시 의심한다.
- 한 캐비닛은 한 번에 한 Enemy만 살핀다.
- 플레이어가 보이는 동안, Flee/Hide/Recover, 회피, 문 파괴 중에는 시작하지 않는다.

**거친 숨소리:** `UPlayerBreathingComponent`가 숨을 내쉴 때 소음(`Breath`, 4m)을 보고한다. 지쳐서 헐떡이거나(Heavy) 크게 다쳐 숨이 떨릴 때만이고, 평온한 숨은 보고하지 않는다. 캐비닛 밖의 숨소리는 보고하지 않는다.

**문을 열기까지:**

1. **접근(approach):** 조사 속도로 걷고(들어가는 것을 봤으면 추격 속도), 마지막 4m는 130cm/s로 천천히 간다. 문이 열리는 범위를 피해 손잡이 옆에 선다. 길을 막은 문은 ControlPanel로 연다.
2. **멈춤(listen):** 문 앞에 1초 서 있는다. 플레이어가 드나드는 중이면 끝날 때까지 기다린다.
3. **열기(grip, open):** 손잡이 쪽 손을 뻗어 잡고 문을 연다.
4. **확인(step in):** 안을 보고 플레이어가 있으면 한 걸음 다가선다.

접근하는 동안 플레이어를 발견하면 평소처럼 추격한다. 정황만으로 가던 중에 다른 곳에서 새 소리를 들으면 그쪽을 조사한다.

**플레이어가 있을 때:**

- **끌어내기(70%, `PullChance`):** 두 손으로 어깨를 잡고(0.3초) 뒷걸음으로 끌어낸다. 플레이어가 놓일 때까지 약 1초 걸린다. 그동안 플레이어는 움직이거나 아이템을 쓸 수 없고, 시선은 Enemy의 얼굴로 돌아간다. 이때는 피해가 없다. 놓아준 뒤 0.6초가 지나면 공격을 시작한다. 플레이어가 버티는 조작은 없다.
- **바로 공격(30%):** 문만 연 채 안의 플레이어를 공격한다.
- 앞에 공간이 없거나 플레이어가 쓰러진 상태라 끌어낼 수 없으면 바로 공격한다.
- Enemy가 죽거나, 섬광탄이나 가스에 맞거나, 제거되거나, 플레이어가 죽으면 즉시 놓아준다.

**비어 있을 때:** 0.8초 안을 들여다보고, 문을 열어 둔 채 수색 결과를 기억(`ClearSearch`)에 남기고 떠난다.

**State 규칙:** 접근이 끝난 뒤에는 사망, 방어(Flee)보다 낮은 우선순위의 전환을 받지 않는다(`HoldsCabinetTransition`). 문을 연 뒤에는 안의 플레이어가 보여도 `RequestChaseFromSight`가 State를 바꾸지 않는다. 끌어내는 동안에는 조준 회피와 비틀거림도 하지 않는다.

**설정:** `DT_EnemyStateMachine` > `Enemy_A` > `Cabinet`. 게임을 시작할 때 이 값이 컴포넌트에 복사되므로 DataTable에서 바꾼다.

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `bEnable` | 켜짐 | 기능 켜기 |
| `DoorSoundChance` / `BloodChance` / `LostSightChance` / `SearchChance` | 0.8 / 0.9 / 0.6 / 0.35 | 단서별 확률 |
| `BloodRadius` / `LostSightRadius` / `SearchRadius` | 250 / 450 / 700cm | 단서와 캐비닛의 거리 |
| `GunshotDistance` | 1500cm | 총성이 캐비닛에서 난 것을 알아채는 거리 |
| `RecheckTime` / `SkipTime` | 60 / 20초 | 빈 캐비닛, 확률에서 빠진 캐비닛을 다시 의심하지 않는 시간 |
| `ApproachSpeed` / `SlowDistance` | 130cm/s / 400cm | 천천히 다가가는 속도와 구간 |
| `ListenTime` | 1초 | 문 앞에서 멈추는 시간 |
| `PullChance` | 0.7 | 끌어낼 확률. 나머지는 바로 공격 |
| `GrabTime` / `PullSpeed` / `PullAttackDelay` | 0.3초 / 260cm/s / 0.6초 | 잡는 시간, 끌어내는 속도, 놓은 뒤 공격까지의 시간 |

숨소리가 들리는 거리는 플레이어 블루프린트의 BreathingComponent > `CabinetNoiseRange`(400cm, 0이면 끔)에서 바꾼다.

**구현:** `EnemyStateMachineComponent_Cabinet.cpp`, `EnemyCabinetSettings.h`. 손 자세는 `UEnemyAnimInstance::UpdateReachPose`가 코드로 그린다. 디버그 패널(N)에 `Cabinet` 줄로 단계와 단서가 나온다.

**범위:** `ASteelLocker`에는 플레이어가 들어갈 수 없으므로 대상이 아니다. 끌어내는 전용 애니메이션과 소리는 없다.

**검증:** `FPS.EnemyAI` 113개, `FPS.Throwable`·`FPS.Cabinet`·`FPS.Breathing` 48개, `FPS.Ladder`·`FPS.Prone`·`FPS.Door` 18개 모두 통과. 새 테스트 `FPS.EnemyAI.Cabinet` 6개는 끌어내기(순서, 시간, 시선, 피해 없음, 조작 복구), 바로 공격, 빈 캐비닛, 단서별 반응(전략 시스템 켬과 끔), 숨소리, 도중에 끊김을 확인한다. `LV_Boranaga_5_2F`의 캐비닛 15개 모두 앞에 Enemy가 설 NavMesh가 있다. 손 자세와 1인칭 화면은 정지 화면으로 확인했다. 느낌은 PIE에서 확인해야 한다.

### 12.41. 보관 박스와 사물함 여닫는 소리 (2027-01-01, v1.37)

플레이어가 `ADestructibleContainer`를 열거나 닫으면 Enemy가 듣고 조사하러 온다. 이를 상속한 `ASteelLocker`(철제 사물함)도 같다.

- **소음:** `UAISense_Hearing::ReportNoiseEvent`, 태그 `Container`, 원인은 플레이어. 여닫기를 시작할 때 한 번 보고한다.
- **위치:** 박스가 아니라 그 앞에 선 플레이어의 발밑이다. 박스 안은 Enemy가 걸어갈 수 없는 곳이라서 그렇다(§12.25의 수리 소음과 같은 방식).
- **거리:** 열기 8m, 닫기 9.6m. 문(12m / 14.4m)보다 작고 캐비닛 문(4m / 4.8m)보다 크다.
- **반응:** 발소리와 같은 일반 소음으로 처리한다(§3.4.4). `Container` 전용 코드는 없다. Idle, Patrol 등에서는 Investigate로 바뀌고, 매복이나 미행 중이면 다음 판단에 반영하며, 쫓거나 공격하거나 도망치는 중이면 무시한다.
- **소음이 나지 않는 경우:** 코드나 블루프린트가 `SetLidOpen`을 직접 불러 움직였을 때, 박스가 부서졌을 때. 박스를 부순 총성과 착탄은 따로 들린다.
- Enemy는 박스를 열지 않는다. 플레이어가 들어갈 수 없으므로 캐비닛 수색(§12.40)의 대상도 아니다.

**설정:** 박스와 사물함 BP의 `Container > Enemy AI`. 배치한 액터마다 바꿀 수도 있다.

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `bReportLidNoise` | 켜짐 | Enemy가 듣게 하기 |
| `LidNoiseRange` | 800cm | 기준 거리. 0이면 소음이 나지 않는다 |
| `OpenNoiseLoudness` / `CloseNoiseLoudness` | 1.0 / 1.2 | 기준 거리에 곱하는 값 |

`OpenSound`, `CloseSound`의 크기와는 별개다. 들리는 소리를 바꿔도 Enemy가 듣는 거리는 그대로다.

**검증:** `FPS.EnemyAI` 114개, `FPS.Container`·`FPS.Cabinet`·`FPS.Door`·`FPS.Repair` 30개 모두 통과. 새 테스트 `FPS.EnemyAI.ContainerNoise`는 박스와 사물함 각각에서 7m의 Enemy가 여는 소리를 듣고 1.5m 안까지 다가오는 것, 8.8m에서는 닫는 소리만 듣는 것, 10.5m에서는 둘 다 듣지 못하는 것, 플레이어 없이 움직인 문에는 반응하지 않는 것을 확인한다. 전략 시스템을 끈 상태의 테스트다. 느낌은 PIE에서 확인해야 한다.

### 12.42. 공격 모션 (2027-01-01, v1.38)

공격을 시작하면 팔을 들어 올리는 준비 동작이 나오고, 0.5초 뒤 손이 닿는 순간 피해가 들어간다. 팔, 어깨, 허리 자세는 애니메이션 클립 없이 `UEnemyAnimInstance`가 매 프레임 계산한다. 플레이어 공격과 문 부수기에 쓴다. 사다리, 벽, 천장에서의 공격은 기존 동작 그대로다.

**순서**

| 구간 | 시간 | 내용 |
| --- | --- | --- |
| 준비 | 0~0.5초 | 팔을 든다. 앞 70%(0.35초)까지만 플레이어를 따라 몸을 돌리고 그 뒤에는 방향이 고정된다 |
| 타격 | 0.5초 | 이때 한 번만 명중을 판정하고 피해를 준다 |
| 마무리 | 0.2초 | 팔이 끝까지 휘둘러진다. 제자리에 서 있다 |
| 복귀 | 0.35초 | 팔이 돌아온다. 이미 다시 움직일 수 있다 |

- **명중 조건:** 거리 `AttackRange + 40cm`(240cm) 이내, 정면에서 35도 이내, 사이에 벽이 없을 것. 하나라도 어긋나면 헛친다.
- **공격 간격:** 공격을 시작한 시각부터 센다. `AttackCooldown` 1.5초, 스태미나 20, 피해 10은 그대로다.
- **모션 5종:** 오른손 할퀴기, 왼손 할퀴기, 두 손 내려치기, 오른손 찌르기, 두 손으로 양옆에서 덮치기. 무작위이며 같은 모션이 연달아 나오지 않는다. 피해는 모두 같다. 캐비닛 안의 플레이어에게는 내려치기와 찌르기만, 자세가 낮은 플레이어에게는 찌르기와 덮치기를 뺀 나머지만 쓴다.
- **다리:** 공격하는 동안, 그리고 Attack·BreachDoor에서 서 있는 동안 ABP에 `Idle`을 넘긴다. 전에는 제자리에서 달리는 클립이 재생되었다.

**내딛기: 상황에 따른 판단**

공격을 시작할 때 플레이어의 속도로 타격 시점의 거리를 예측해 제자리 공격과 앞으로 내딛는 공격 중에서 고른다.

| 상황 | 선택 |
| --- | --- |
| 예상 거리 150cm 이하 | 제자리 |
| 150~190cm | 거리가 멀수록 높은 확률로 내딛기 |
| 190cm 이상 | 내딛기 |
| 직전 공격이 거리가 모자라 빗나감 | 확률 +25% |
| 플레이어가 옆으로 200cm/s보다 빠르게 이동 | 확률 -25% |
| 다리 부상, 스태미나 20% 미만, 플레이어가 캐비닛 안, 앞에 NavMesh나 공간이 없음, 앞에 불길 | 항상 제자리 |

내딛기는 준비 구간의 35%부터 타격까지이며 최대 130cm를 움직이고 플레이어 110cm 앞에서 멈춘다. 왼발을 들어 앞에 딛고 오른발은 뒤에서 민다.

**취소:** 비틀거림(§12.28), 섬광, 가스 분사, 불길 탈출, 특수 이동, 다른 State로의 전환, 사망. 타격 전에 취소되면 피해가 없다. 준비와 마무리 동안에는 Survival보다 약한 이유로 State가 바뀌지 않는다. 플레이어가 물러나도 공격은 끝까지 이어진다.

**설정:** `DT_EnemyStateMachine`의 `AttackMotion`

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `bEnable` | 켜짐 | 끄면 이전처럼 시작과 동시에 피해가 들어가고 모션이 없다 |
| `WindupTime` / `FollowTime` / `ReturnTime` | 0.5 / 0.2 / 0.35초 | 준비, 마무리, 복귀 |
| `TrackingPortion` | 0.7 | 준비 중 플레이어를 따라 도는 비율 |
| `HitTolerance` / `HitAngle` | 40cm / 35도 | 명중 여유 거리와 각도 |
| `bEnableLunge` | 켜짐 | 내딛기 사용 |
| `LungeNearDistance` / `LungeFarDistance` | 150 / 190cm | 내딛지 않는 거리 / 반드시 내딛는 거리 |
| `LungeDistance` / `LungeStopDistance` | 130 / 110cm | 최대 이동 거리 / 플레이어 앞에서 멈추는 거리 |

**구현:** `EnemyStateMachineComponent_Attack.cpp`, `EnemyAttackSettings.h`, 자세는 `UEnemyAnimInstance::UpdateAttackPose`. 디버그 패널(N)에 `Attack` 줄로 모션과 단계, 결과가 나온다.

**참고**

- 이 경로는 `AttackMontage`를 재생하지 않는다. 몽타주를 지정해도 사다리 공격과 `bEnable`이 꺼졌을 때만 쓰인다.
- 공격을 보고 피할 수 있으므로 이전보다 전투가 쉬워진다. `WindupTime`을 줄이거나 `HitAngle`을 늘리면 어려워진다.

**검증:** `FPS.EnemyAI` 119개 모두 통과. 새 테스트 `FPS.EnemyAI.Attack` 5개는 다음을 확인한다. `Timing`(0.5초 뒤 한 번만 피해, 간격 1.5초, 5종이 모두 나오고 연달아 반복되지 않음, 손이 가슴 35cm 안까지 닿음), `Miss`(뒤나 옆으로 피하거나 벽 뒤에 있으면 헛침), `Cancel`(머리·팔 비틀거림, 섬광, 도주, 사망에서 피해 없음), `Lunge`(거리와 상황에 따른 선택, 이동 거리), `Door`(문 부수기). 가스 분사, 불길, 특수 이동의 취소는 코드에만 있고 전용 테스트가 없다. 모션 5종과 내딛기는 정지 화면으로 자세를 확인했다. 실제 플레이에서의 느낌과 난이도는 PIE에서 확인해야 한다.

### 12.43. 플레이어의 근접 무기 (2027-01-02, v1.39)

쇠지렛대와 파이프 렌치에 맞으면 비틀거리며 밀려난다. 플레이어가 도망치거나 한두 번 더 칠 틈을 주는 무기이며, 이 공격으로는 도주하지 않는다. 플레이어 쪽 규칙은 `Docs/MeleeWeapon_Design.md`에 있다.

**맞았을 때**

| 결과 | `Vulnerable` (기본) | `Immune` |
| --- | --- | --- |
| 피해 | 쇠지렛대 12, 렌치 25 | 0 |
| 움찔거림 | 맞은 부위 (§12.28) | 없음 |
| 비틀거림 | 수치 합이 2가 되면 0.8초. 쇠지렛대 1, 렌치 2 | 없음 |
| 밀림 | 비틀거릴 때만. 쇠지렛대 약 40cm, 렌치 약 60cm | 없음 |
| 플레이어 무기 | 그대로 휘두른다 | 튕기고 회복이 0.35초 길어진다 |
| 인식 | 맞은 방향만 안다 | 맞은 방향만 안다 |

- 수치는 3초 동안 쌓인다. 비틀거리기 시작하면 4초 동안 다시 비틀거리지 않으므로 계속 쳐서 묶어 둘 수 없다.
- 비틀거리면 하던 공격은 피해 없이 끊기고, 다음 공격은 그 순간부터 `AttackCooldown` 뒤에 시작된다.
- 비틀거릴 수 없는 상황(§12.28의 `CanHitStagger`)에서는 피해와 움찔거림만 있다.
- 밀림은 0.3초 동안 줄어드는 Root Motion Source다. 속도를 직접 쓰면 서 있는 몸의 제동에 먹혀 13cm만 움직였다. 뒤에 NavMesh나 공간이 모자라면 그만큼 덜 민다.

**도주:** 근접 무기의 피해는 순간 피해(`AccumulatedBurstDamage`)에 더하지 않고 `ShouldFlee()`도 검사하지 않는다. 총의 도주 규칙은 그대로다.

**막힌 공격:** 플레이어가 막으면 `NotifyAttackBlocked`가 불려 공격 대기 시간이 막은 순간부터 다시 시작된다. 막지 않았을 때보다 0.5초 늦다.

**소리:** 적을 때리면 12m, 막으면 15m, 벽이나 물건을 치거나 튕기면 25m까지 들린다. 태그는 `MeleeImpact`이며 일반 소음으로 조사한다.

**설정:** `UEnemyStateMachineComponent`의 `Melee`. 적 Blueprint마다 다르게 정할 수 있다.

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `Response` | `Vulnerable` | `Immune`이면 근접 무기가 통하지 않는다 |
| `DamageScale` | 1.0 | 근접 피해 배율 |
| `StaggerThreshold` / `StaggerMemory` | 2 / 3초 | 비틀거리는 데 필요한 수치 / 수치가 쌓여 있는 시간 |
| `StaggerDuration` / `StaggerCooldown` | 0.8 / 4초 | 비틀거리는 시간 / 다시 비틀거리기까지의 시간 |
| `PushScale` | 1.0 | 밀리는 정도 |
| `bAttackCanBeBlocked` | 켜짐 | 끄면 이 적의 공격은 막을 수 없다 |

**구현:** `EnemyStateMachineComponent_Melee.cpp`, `EnemyMeleeTypes.h`.

**검증:** 새 테스트 `FPS.EnemyAI.Melee` 5개(`Stagger`, `Immune`, `NoFlee`, `Interrupt`, `Block`)를 포함해 `FPS.EnemyAI` 전체가 통과했다. 벽이나 난간 앞에서 덜 밀리는 것은 전용 테스트가 없다. 밀리는 거리와 비틀거리는 시간이 도망치기에 충분한지는 PIE에서 확인해야 한다.

### 12.44. 발전기와 온도 유지장치 조작 (2027-01-02, v1.40)

Enemy가 `APowerGenerator`와 `ATemperatureRegulator`의 `ON` / `OFF` 패널(`APowerSwitchPanel`)까지 걸어가 플레이어와 같은 버튼(`UControlPanelButtonComponent`)을 손으로 눌러 장치를 끄고 켠다. 패널 자체의 동작은 [PowerSwitchPanel.md](PowerSwitchPanel.md)에 있다.

#### 12.44.1. 전제와 결정

- Enemy는 추위의 영향을 받지 않고(§12.24), 시야 거리도 방의 어둠에 따라 줄지 않는다. 그래서 장치를 끄는 것은 플레이어에게만 불리하다.
- `LV_Boranaga_5`는 방마다 발전기와 온도 유지장치가 하나씩 있어, 장치 하나의 영향은 그 방에 그친다. 발전기를 끄면 그 방의 온도 유지장치도 멈춘다.

| 항목 | 결정 (사용자, 2027-01-02) |
| --- | --- |
| 언제 끄는가 | 들키지 않은 상태에서, 플레이어가 있거나 곧 올 것 같은 방의 장치 |
| 언제 켜는가 | 플레이어가 꺼 둔 장치를 발견했을 때, 그리고 Enemy가 끈 장치의 매복이 끝났을 때 |
| 아는 범위 | 직접 본 장치만. 위치와 마지막으로 본 상태를 기억해 보이지 않아도 찾아간다 |
| 전투 중 | 쓰지 않는다 |
| 높은 패널 | 손이 닿는 높이까지만 |
| 플레이어 보호 | 재사용 대기시간, 플레이어가 다시 켠 장치는 한동안 끄지 않음, 엘리베이터에 연결된 발전기는 **플레이어가 그 엘리베이터에 타고 있지 않을 때만** |
| 모션 | `UEnemyAnimInstance`에서 코드로 한 손을 뻗어 누른다. 문 패널에도 적용 |

#### 12.44.2. 장치 기억

- 환경 스캔(1초마다, 2000cm)의 대상에 `APowerSwitchPanel`을 더한다. 패널의 **앞면이 보일 때만** 상태(`On`, `Off`, `NoPower`, `Broken`)를 읽는다.
- 패널은 벽에 고정되어 있으므로 위치를 잊지 않는다. 조명과 문은 기존대로 180초 뒤에 잊는다.
- 전에 켜져 있던 장치가 꺼져 있고 Enemy가 끈 것이 아니면 **플레이어가 끈 장치**로 기억한다. 처음 볼 때부터 꺼져 있던 장치는 레벨이 정한 상태로 보고 켜지 않는다.
- 플레이어가 켜거나 끈 흔적은 `EnvironmentalChange` 단서(신뢰도 0.4, 장치 위치)가 된다. Enemy가 발전기를 조작해서 꺼지거나 켜진 조명은 단서로 삼지 않는다.
- 실제 상태가 기억과 다르면 도착해서 보고 알게 되고, 그때 계획을 취소한다.

#### 12.44.3. 끄는 판단

전략 모드에서 `Idle`, `Patrol`, `Search`, `Observe`, `Stalk` 중이고 플레이어가 보이지 않을 때 1초마다 검토한다. `Investigate`, `Chase`, `Attack`, 매복, 도주, 특수 이동 중에는 검토하지 않는다.

```
RoomChance = 장치가 맡은 방들의 max(Belief, 4초 뒤 예측 Belief) 합, 1로 제한
Score      = RoomChance × (발전기 1.0 / 온도 유지장치 0.8) × (1 - 0.4 × 거리 / MaxDistance)
             + 0.1 (지난번에 끈 것과 다른 종류) - 0.5 × 방 위험도
```

`Score`가 `MinimumScore`(0.25) 이상인 것 중 가장 높은 장치를 고른다. 플레이어 위치를 짐작할 근거가 없으면(`LocationConfidence`가 `MinimumCueConfidence` 미만) 끄지 않는다. 플레이어를 마지막으로 본 지 얼마 되지 않았다면 그 자리에서 `MinPlayerDistance`(600cm) 안의 패널도 제외한다.

끈 뒤에는 바로 전략을 다시 평가하므로, 매복 지점이 있으면 어두워진 방에서 `Ambush`가 이어질 수 있다.

#### 12.44.4. 켜는 판단

`Idle`, `Patrol`, `Search` 중이고 플레이어가 보이지 않을 때만 켠다. 순서는 플레이어가 끈 장치 켜기, 끄기(§12.44.3), Enemy가 끈 장치 켜기다.

| 누가 껐나 | 조건 |
| --- | --- |
| 플레이어 | 발견하면 켠다. 같은 장치를 다시 켜는 것은 `TurnOnCooldown`(60초) 뒤 |
| Enemy | 발전기는 45초(`DarkHoldTime`), 온도 유지장치는 300초(`ColdHoldTime`)가 지났고, 플레이어가 그 방에 있을 확률이 낮을 때(`RoomChance` 0.25 미만) |

- 추위는 몇 분에 걸쳐 쌓이므로(21℃에서 0℃까지 약 5분) 온도 유지장치는 오래 꺼 둔다.
- 여러 Enemy가 있을 때 한 Enemy가 끈 장치를 다른 Enemy가 플레이어가 끈 것으로 오해하지 않도록, 누가 껐는지는 `UEnemyTacticalSubsystem`에 함께 기록한다.
- 발전기를 켜면 끊어진 전깃줄에 다시 전기가 흐르므로 플레이어에게 함정이 될 수 있다.

#### 12.44.5. 이동과 누르기

기존 `InteractEnvironment` State(§12.11의 5-2)에 행동 `TurnOffMachine`, `TurnOnMachine`을 더한다.

1. **접근:** 패널 앞 NavMesh 위의 설 자리로 걷는다(230cm/s, 최대 20초). 길을 막은 문은 §12.14대로 열고 간다. 플레이어가 보이면 바로 취소한다.
2. **손 뻗기:** 패널을 바라보고 가까운 쪽 손을 버튼으로 뻗는다(0.5초). 여기부터는 §12.11의 커밋 구간이다.
3. **누르기:** `UControlPanelButtonComponent::Press(Enemy)`. 버튼의 규칙, 소리, 표시가 플레이어가 누를 때와 같다.
4. **확인:** 0.6초 뒤 실제 상태로 성공 여부를 정하고 전략을 다시 평가한다. 실패한 패널은 30초 동안 다시 고르지 않는다.

조명을 부술 때 내는 `Alert` 소리는 내지 않는다. 플레이어에게는 버튼 소리와 발전기가 멎는 소리가 단서가 된다.

**높이:** 설 자리 바닥에서 버튼까지의 높이가 `ReachHeight` 이하인 패널만 쓴다. 더 높은 패널은 후보가 되지 않는다.

#### 12.44.6. 플레이어 보호 규칙

| 규칙 | 값 |
| --- | --- |
| 한 Enemy가 장치를 조작한 뒤 다음 장치까지 | `EnemyCooldown` 60초 |
| Enemy가 끈 장치를 다시 끄기까지 (Enemy 전체 공유) | `TurnOffCooldown` 180초 |
| 플레이어가 켜거나 수리한 장치를 끄지 않는 시간 (Enemy 전체 공유) | `PlayerRestoredProtection` 120초 |
| 엘리베이터에 연결된 발전기 | 플레이어가 그 엘리베이터 안이나 지붕에 있으면 끄지 않는다. 누르기 직전에 다시 확인한다 |
| `AI.Interaction.Blocked` 태그 | 장치나 패널에 붙이면 Enemy가 조작하지 않는다 |

#### 12.44.7. 설정

`DT_EnemyStrategy`의 `Machines`. 기존 `bEnableEnvironmentalActions`(기본 꺼짐)와 상관없이 따로 켜고 끈다.

| 이름 | 기본값 | 뜻 |
| --- | --- | --- |
| `bEnable` | 켜짐 | 장치 조작 전체 |
| `bTurnOffGenerators` / `bTurnOffRegulators` / `bTurnOn` | 켜짐 | 종류별로 끄기 |
| `MaxDistance` | 3000cm | 이보다 먼 패널은 찾아가지 않는다 |
| `ReachHeight` | 285cm | 손이 닿는 높이. 정지 화면에서 270cm까지 손이 닿는 것을 확인했다 |
| `ApproachTimeout` | 20초 | 걸어가는 시간 제한 |
| 나머지 | 위 표 | `MinimumScore`, `MinPlayerDistance`, `DarkHoldTime`, `ColdHoldTime`, `TurnOnCooldown`, `EnemyCooldown`, `TurnOffCooldown`, `PlayerRestoredProtection` |

#### 12.44.8. 구현 단계

| 단계 | 작업 | 완료 기준 |
| --- | --- | --- |
| 1 | 설정 `FEnemyMachineSettings`, 패널을 환경 대상에 추가, 장치 기억 | 앞면을 본 패널만 기억하고, 플레이어가 끈 장치를 구분한다 |
| 2 | 끄기·켜기 판단, `UEnemyTacticalSubsystem`의 공유 기록, 보호 규칙 | 조건별 테스트 통과 |
| 3 | `InteractEnvironment`에서 실제 버튼 누르기, 플레이어가 보이면 취소 | 실제 BP 장치가 꺼지고 켜진다 |
| 4 | 손 뻗는 모션, 문 패널에 적용 | 손이 버튼에 닿는다 |
| 5 | 테스트, 정지 화면 확인, 문서 | `FPS.EnemyAI` 전체 통과 |

#### 12.44.9. 구현 결과 (2027-01-02)

1~5단계를 모두 구현했다.

| 내용 | 위치 |
| --- | --- |
| 설정 | `FEnemyMachineSettings` (`EnemyMachineSettings.h`), `FEnemyStrategySettings::Machines` |
| 판단 | `UEnemyDecisionComponent::TryStartMachineAction`, `FindMachineOffer`, `GetPlayerChanceAt` (`EnemyDecisionComponent_Machines.cpp`) |
| 설 자리, 누르는 손 | `UEnemyStateMachineComponent::FindMachineStandLocation`, `GetPressHand` (`EnemyStateMachineComponent_Machine.cpp`) |
| 버튼 누르기 | `EnemyEnvironment::TryExecute`, `GetMachineButton`, `IsPlayerInPoweredElevator` (`EnemyEnvironmentAdapter.cpp`) |
| 누가 켜고 껐는지의 공유 기록 | `FEnemyMachineRecord`, `UEnemyTacticalSubsystem::PressMachineButton` |
| 모션 | `UEnemyAnimInstance::UpdateReachPose` |

- 낮은 버튼은 팔이 닿을 때까지 무릎을 굽히고 몸을 숙인다(최대 45cm). 온도 유지장치의 패널(바닥에서 90~130cm)이 여기에 해당한다.
- 접근 중에는 기억한 상태로 계획을 유지하고, 패널이 보여 상태가 달라진 것을 알면 그때 취소한다. 누르기 직전에는 실제 상태와 엘리베이터 규칙을 다시 확인한다.
- 버튼을 누르지 못하고 끝난 계획은 `EnemyCooldown` 대신 10초 뒤에 다시 검토한다.
- 디버그 패널(N)의 `Machine` 줄에 대상 장치와 단계(walks there / presses / done)가 나온다.
- 공유 기록은 저장하지 않는다. 세이브를 불러오면 누가 껐는지와 대기시간이 초기화된다.

**검증**

- 자동화 테스트 `FPS.EnemyAI.Machine.*` 5개(`TurnsOff`, `TurnsOn`, `Rules`, `Cancel`, `ThroughDoor`)를 포함해 `FPS.EnemyAI` 129개가 모두 통과했다. 실제 발전기와 온도 유지장치 BP, `BP_EnemyMonster_B`, NavMesh를 쓴다.
- 패널 높이 110, 160, 210, 250, 270cm의 정지 화면에서 손목이 버튼에서 12cm(손바닥 길이)까지 간다.
- `LV_Boranaga_5_2F`의 NavMesh에서 발전기 82개 모두와 온도 유지장치 82개 중 81개의 패널 앞에 설 자리가 있다. 예외는 `BP_TemperatureRegulator_2F_W3_1`로, 패널 앞의 가장 가까운 NavMesh가 288cm 아래에 있다. 그 자리까지 가는 경로는 맵에서 따로 확인하지 않았다.
- 남은 일: PIE에서 빈도(대기시간, `MinimumScore`)와 긴장감, 소리 확인.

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
| P13 | ControlPanel이 있는 닫힌 문이 진로를 막음 | 패널 앞으로 가서 OPEN을 누르고, 열린 뒤 같은 State와 목표로 이동 |
| P14 | 비상 잠금된 문이 진로를 막음 | 패널을 쓰지 않음. 내구도 50% 이하면 BreachDoor, 아니면 다른 경로 |
| P15 | 플레이어가 멀리서 Enemy를 정조준 | 약 0.25초 뒤 옆으로 피하고 하던 행동을 계속함. 회피가 끝난 뒤 2초 이상 다시 피하지 않아 쏠 틈이 있음 |
| P16 | 같은 부위를 이어서 맞힘 | 머리 2발, 몸통 8발, 다리 5발에 비틀거림. 팔 5발 뒤 공격이 느려지고, 다리 5발 뒤 절뚝거림. 6초 안에 같은 부위의 비틀거림이 반복되지 않음 |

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
- D7 (v1.1): 신규 State는 `EEnemyStateType` 끝에 append한다. 기존 12개 값과 순서는 바꾸지 않는다.
- D8 (v1.1): 모든 상태 변경은 `RequestStateTransition`(사유·우선순위·PlanId)으로만 한다. `SetState`는 private 구현 세부로 내린다.
- D9 (v1.1): 전략 모드에서도 근거리 발견·최근 피격·공격 범위는 즉시 Chase(P4)한다. 전략 계층은 "거리가 있고 안전한 발견"에서만 행동을 바꾼다. 예외: Creep 중에는 거리만으로 Chase하지 않는다(v1.25, §12.29).
- D10 (v1.1): 신규 State 구현은 같은 클래스의 별도 번역 단위(`EnemyStateMachineComponent_Strategic.cpp`)에 둔다. Action Handler 클래스 분리는 MVP 이후 필요할 때 검토한다.
- D11 (v1.1): Room 그래프는 기존 `ARoom`(가스 전파용 Doors/Neighbors)을 읽어 만들고, Room이 없는 공간만 `AEnemySearchZone`으로 보완한다.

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

v1.1 문서 작업에서 정적 분석으로 끝낸 항목은 체크했다. 나머지는 §12 Phase 0 Step에서 처리한다.

- [x] 최신 `EnemyStateType.h` 및 모든 switch 분기/상태 전환 진입점을 목록화한다. → §0.1, §2.5.5 (`SetState` 67곳, 상태 switch 지점)
- [x] SightLost/TargetMemory/Investigate의 현재 우선순위를 소스와 대조한다. → 분석서 §5와 동일함을 확인 (Enemy 소스 변경 없음)
- [ ] 같은 우선순위를 PIE에서 대조한다. → Step 0-1
- [x] `GetTrackedTarget()`/실시간 Actor 위치/Focus 조회가 Sight 밖에서 사용하는 경로를 감사한다. → §0.4.1
- [ ] 현재 이동, 회피, 피격, 방어 및 공격 타이밍의 기준 영상을 확보한다. → Step 0-1
- [x] Door breach와 Room 비상 잠금, Gas/Oxygen 상태의 구체 API와 이벤트를 확인한다. → §0.2 (`CanEnemyBreachDoor`, `IsEmergencyLocked`, `OnEmergencyPhaseChanged`, `FindRoomAt`)
- [x] 조명, 소음, 혈흔, 탐지기의 감지 경로를 확인한다. → §0.2, §0.3 (탐지기는 AI 자극 없음)
- [ ] 전략 모드 feature flag 및 레거시 fallback 경로를 준비한다. → Step 0-7
- [ ] 테스트용 Room 3~4개와 복도, 문, 광원, 은폐 후보, 지정된 경로를 가진 테스트 맵을 마련한다. → Step 0-1
- [ ] 결정/이동/Trace 기준 프로파일을 기록한다. → Step 0-1, 부록 B
- [x] 기존 Enemy AI 분석 문서와 본 설계서를 함께 정리한다. → v1.1

## 부록 B. 기준선·측정 기록 (구현 중 채움)

| 항목 | 측정 시점 | Enemy 수 | 값 | 비고 |
| --- | --- | ---: | --- | --- |
| SM Tick 평균 / p95 (ms) | Step 0-1 | 1 / 4 / 8 | (미측정) | Unreal Insights `EnemyStateMachine` 스코프 |
| 혈흔 탐색 비용 (ms) | Step 0-1, 1-5 | 8 | (미측정) | 혈흔 100개 |
| Decision 평가 평균 / p95 (ms) | Step 3-11 | 1 / 4 / 8 | (미측정) | 목표 §10.3 |
| 경로 요청 수 / 초 | Step 0-1, 3-11 | 8 | (미측정) | Legacy vs Strategic |

## 부록 C. 변경 이력

| 버전 | 날짜 | 내용 |
| --- | --- | --- |
| 1.0 | 2026-12-21 | 스냅샷 기반 설계 초안 (아키텍처, 전략, 행동 패턴, 검증 계획) |
| 1.1 | 2026-12-21 | 실제 코드(`c5a5159`)와 분석서 대조: §0 전면 개정(실제 API, 가정 정정, 정보 누출·선행 버그 감사), §2.5 FSM 통합 방식 신설(전환 진입점, Sight 위임, 복귀 통합, State append 규칙, Intent 계약, 컴포넌트 소유), §8·§9 발전기 삭제와 탐지기 신호 전제 추가, §10.1 실제 파일 배치, §10.4 Enemy 미저장 반영, §11 CVar 확정, §12 Step 단위 구현 계획으로 교체, 부록 A 갱신, 부록 B·C 추가 |
| 1.2 | 2026-12-22 | Phase 0~3 구현 반영: §12.9 구현 현황 추가, §0.3·§8 발전기 항목 갱신(`APowerGenerator`·`AEmergencyLight` 추가됨) |
| 1.3 | 2026-12-22 | Phase 4(Deceive) 구현 반영: §12.10 추가(Feint/FakeRetreat/Reveal, Episode, 관찰 비율 A·T, 쿨다운, `Cunning` 성격 값) |
| 1.4 | 2026-12-22 | Phase 5(환경 통합) 구현 반영: §12.11 추가(상호작용 인터페이스와 조명·문 어댑터, InteractEnvironment 커밋 구간, 물리 소품 소음, Room 위험 기억과 지점 점수 반영) |
| 1.5 | 2026-12-26 | Flee 고착 수정: §12.12 추가(완전 경로 은신점, 정체·시간 제한, 엄폐 실패 종료와 재도주 쿨다운) |
| 1.6 | 2026-12-26 | Patrol 정지 수정: §12.13 추가(도달 가능한 순찰점만 순회, 배회, 발 위치 도착 판정, 이동 재시도) |
| 1.7 | 2026-12-26 | ControlPanel로 문 열기: §12.14 추가(NavMesh 링크, 패널 접근과 버튼 조작, BreachDoor는 열 수 없는 문에만 사용), 낮은 천장 아래 조사 이동과 BreachDoor 접근 거리 수정 |
| 1.8 | 2026-12-26 | Hearing 인지 시스템 설명: §3.4 추가(소리별 감지 거리, 가청도와 위치 추정, 상태별 반응, 설정, 한계 7건). 코드 변경 없음 |
| 1.9 | 2026-12-26 | 전략 이동 도착 판정 수정: §12.15 추가(이동이 멈추는 거리보다 작은 도착 반경을 쓰지 않음) |
| 1.10 | 2026-12-26 | Flee 중 문 열기: §12.16 추가(문 너머 은신점 선택, 위협에 더 가까운 문 제외, 실패 시 다른 은신점), §12.12와 §12.14 갱신 |
| 1.11 | 2026-12-27 | 문소리 반응: §12.17 추가(주체별 규칙, 소음 위치와 거리), 조사 도착 판정과 대기 중 소리를 놓치는 문제 수정, §3.4 갱신 |
| 1.12 | 2026-12-28 | 섬광탄과 연막탄: §12.18 추가(섬광 실명과 멈춤, 멈춘 뒤 State 재개, 연막의 시야 차단), §0.2와 §3.4.4 갱신 |
| 1.13 | 2026-12-28 | 소음기 총성: §3.4.2, §3.4.3, §3.4.6에 듣는 거리 추가. Enemy 코드 변경 없음 |
| 1.14 | 2026-12-28 | 화염병과 불길: §12.19 추가(불길 탈출, 불이 붙으면 도주, 우회와 대기, 불 피해는 단서가 되지 않음), 전환 이유 `FireHazard` 추가, §3.4.4 갱신 |
| 1.15 | 2026-12-29 | 자동문 통과: §12.20 추가(닫힌 자동문을 지나는 경로, 부수기와 환경 행동에서 제외, 소리 규칙) |
| 1.16 | 2026-12-29 | 가스 분사에 당황: §12.21 추가(움찔하고 물러남, 3초 시야 방해, 재발동 제한), `FPS.EnemyAI.Gas` 테스트 3개, §0.2와 §3.4.4 갱신 |
| 1.17 | 2026-12-29 | 플레어의 빛: §12.22 추가(우회와 대기, 빛에서 물러남, 막다른 곳에서 반격, 빛 안의 플레이어에 대한 전략 제한), 전환 이유 `LightHazard` 추가, §3.4.4 갱신 |
| 1.18 | 2026-12-29 | 케미라이트 조사: §12.23 추가(처음 본 스틱만 조사, 30초 제한, 떨어지는 소리), 증거 종류 `MarkerSeen` 추가, §3.1 갱신 |
| 1.19 | 2026-12-30 | 방 온도: §12.24 추가(추위 무시, 55℃부터 후보에서 제외, 온도 피해 없음), Room 위험도에 고온 항 추가 |
| 1.20 | 2026-12-30 | 수리 소음: §12.25 추가(태그 `Repair`, 일반 소음으로 조사) |
| 1.21 | 2026-12-30 | Enemy 숨소리: §12.26 추가(상태, 속도, 스태미나, 부상에 따른 호흡, 은밀 상태는 무음), `FPS.EnemyAI.Breathing` 테스트 3개, §2.5.5 갱신 |
| 1.22 | 2026-12-30 | 조준 회피: §12.27 추가(조준을 알아차리는 조건, 옆으로 이탈, 엄폐 자리 우선, 재발동 제한), `FPS.EnemyAI.AimDodge` 테스트 5개, §3.4.4와 §13.2 갱신 |
| 1.23 | 2026-12-31 | 신체 부위별 피격 반응: §12.28 추가(부위 판정, 부위별 반응, 헤드샷 피해가 적용되도록 수정), `FPS.EnemyAI.HitReaction` 테스트 5개, §13.2 갱신 |
| 1.24 | 2026-12-31 | 총성 인지 거리 확대: 약 47m에서 70.5m(§3.4.2, §3.4.3, §3.4.6). 소음기, 착탄, 투척물, 폭발의 거리는 유지. `FPS.EnemyAI.Hearing.Gunshot` 테스트 추가 |
| 1.25 | 2026-12-31 | 뒤돌면 다가오기: §12.29 추가(시선 기록, 등 뒤 접근, 멈춤과 숨기 선택, 덮치기), 전략 `Creep` 추가, `FPS.EnemyAI.Creep` 테스트 8개, D9 갱신 |
| 1.26 | 2026-12-31 | 사다리 이동: §12.30 추가(특수 이동 0, 1단계), 매달린 동안의 전환 보류, 공중 사망, `FPS.EnemyAI.Traversal` 테스트 9개 |
| 1.27 | 2026-12-31 | 벽 넘기와 점프: §12.31 추가(특수 이동 2단계), `AEnemyTraversalLink`, `LV_Boranaga_5_2F`에 16개 배치, 테스트 4개 |
| 1.28 | 2026-12-31 | 웅크리기: §12.32 추가(특수 이동 3단계), 낮은 통로와 Stalk·Creep 접근 자세, 테스트 2개 |
| 1.29 | 2026-12-31 | 벽타기: §12.33 추가(특수 이동 4단계), 기는 자세와 벽에서의 피격 부위, 테스트 4개 |
| 1.30 | 2026-12-31 | 환풍구: §12.34 추가(특수 이동 5단계), `AEnemyCrawlPassage`, 통로에 숨은 플레이어 추격, 테스트 4개 |
| 1.31 | 2026-12-31 | 천장: §12.35 추가(특수 이동 6단계), 지점 종류 `CeilingAmbush`, 천장을 쓰는 은밀한 이동, 테스트 5개 |
| 1.32 | 2026-12-31 | 추격 중 천장: §12.36 추가(특수 이동 7단계), 테스트 2개 |
| 1.33 | 2026-12-31 | `FreeCrawl`: §12.37 추가(특수 이동 8단계), 테스트 2개 |
| 1.34 | 2026-12-31 | 특수 이동 9단계: §12.38 추가, 환풍구와 천장 매복 지점 배치, 소리 4종, 매복 지점 번갈아 쓰기, 테스트 1개 |
| 1.35 | 2027-01-01 | 플레이어를 쳐다보는 머리: §12.39 추가(`UEnemyAnimInstance`의 목·머리 회전), `FPS.EnemyAI.HeadLook` 테스트 추가 |
| 1.36 | 2027-01-01 | 캐비닛 수색과 플레이어 끌어내기: §12.40 추가(State `CabinetSearch`, 설정 `Cabinet`), §3.4.2에 캐비닛 안의 거친 숨소리 추가, `FPS.EnemyAI.Cabinet` 테스트 6개 |
| 1.37 | 2027-01-01 | 보관 박스와 사물함 여닫는 소리: §12.41 추가(태그 `Container`, 일반 소음으로 조사), §3.4.2 소리 표에 추가, 테스트 `FPS.EnemyAI.ContainerNoise` |
| 1.38 | 2027-01-01 | 공격 모션: §12.42 추가(코드로 그리는 공격 5종, 0.5초 뒤 명중 판정, 상황에 따른 내딛기, 취소), 설정 `AttackMotion`, `FPS.EnemyAI.Attack` 테스트 5개, §12.28 갱신 |
| 1.39 | 2027-01-02 | 플레이어 근접 무기: §12.43 추가(비틀거림과 밀림, 통하지 않는 적, 도주 제외, 막힌 공격), 설정 `Melee`, `FPS.EnemyAI.Melee` 테스트 5개 |
| 1.40 | 2027-01-02 | 발전기와 온도 유지장치 조작: §12.44 추가(장치 기억, 끄고 켜는 판단, 보호 규칙, 패널을 누르는 모션) |
