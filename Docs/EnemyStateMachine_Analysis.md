# Enemy AI StateMachine 분석서

> 프로젝트: FPS_BoranagaJin (Unreal Engine C++)  
> 분석일: 2026-12-19 · Git 기준: `8af2420` + 현재 작업 트리  
> 범위: BORANAGA의 C++ Enemy AI 구현. 소스 정적 분석이며, Blueprint 그래프·DataTable의 실제 Row 값 및 PIE 동작은 검증하지 않았다. 본문 수치는 별도 표시가 없으면 C++의 기본값이다. 거리와 속도의 단위는 각각 cm, cm/s, 시간은 s이다.  
> 갱신: 2026-12-26 · Flee 고착 수정(§4.10–4.12, §5, §6 매개변수 표, 위험 목록, 검증 표)과 Patrol 정지 수정(§4.3, §6 매개변수 표, 위험 목록, 검증 표), ControlPanel로 문 열기(§2.2, §4.3, §4.4, §4.6, §4.7, §4.9, §5, §6.1, §7.2, §8, §10, §11) 반영. 2026-12-29 · 가스 분사에 당황하는 반응(§3.2, §8, §10, §11) 반영. 2026-12-30 · 조준 회피(§6.6, §7.2, §10, §11) 반영. 2026-12-31 · 부위별 피격 반응(§6.7, §7.2, §10, §11) 반영. 2027-01-01 · 공격 모션(§4.7, §4.9, §7.2, §8, §10) 반영. 다른 절은 분석일 기준 그대로다.

## 목차

1. [시스템 개요와 클래스 구조](#1-시스템-개요와-클래스-구조)
2. [FSM 생명주기와 상태 전환](#2-fsm-생명주기와-상태-전환)
3. [감지·정보 기억·신뢰도](#3-감지정보-기억신뢰도)
4. [12개 상태별 상세 로직](#4-12개-상태별-상세-로직)
5. [상태 전환 조건 총정리](#5-상태-전환-조건-총정리)
6. [이동·전투·회복의 수학적 모델](#6-이동전투회복의-수학적-모델)
7. [DataTable과 설정](#7-datatable과-설정)
8. [외부 시스템 연동](#8-외부-시스템-연동)
9. [잠재 문제 및 개선 방향](#9-잠재-문제-및-개선-방향)
10. [검증 시나리오](#10-검증-시나리오)
11. [관련 소스 색인](#11-관련-소스-색인)

## 1. 시스템 개요와 클래스 구조

### 1.1 설계 방식

현재 Enemy AI는 **열거형 하나를 현재 상태로 유지하는 유한 상태 머신(Finite State Machine, FSM)** 으로 구현되어 있다. 각 상태를 별도 UObject로 생성하는 State Pattern이나 Behavior Tree 중심의 구성과는 다르다. `UEnemyStateMachineComponent` 내부의 switch, 상태별 Update 함수, 감지 콜백과 Timer가 결합되어 동작한다.

- **판단**: StateMachine이 상황에 따라 어떤 상태에 있어야 하는지 결정한다.
- **감지 및 경로 실행**: AI Controller가 AIPerception 및 NavMesh API를 사용한다.
- **실행 주체**: AEnemyBase가 이동·공격·피해·애니메이션의 실제 Actor다.
- **설정**: StateMachine과 Controller가 별도의 DataTable Row를 읽는다.
- **표현**: EnemyAnimInstance와 EnemyAudioComponent는 상태를 시각·청각적으로 표시한다.

`BT_Enemy.uasset`, `BB_Enemy.uasset`가 저장소에 존재하지만, 분석한 BORANAGA C++ 경로에는 `RunBehaviorTree` 또는 `UseBlackboard` 호출이 없다. Blueprint에서 별도 실행하는지는 확인되지 않았으며, 템플릿의 Variant_Shooter AI는 본 FSM과 구분하였다.

### 1.2 클래스 및 데이터 흐름

```mermaid
flowchart TD
    Player["Player · Weapon · Projectile · Flashlight"]
    Noise["EnemyCombatNoiseLibrary + WorldSubsystem"]
    Lights["EnemyLightSourceSubsystem"]
    Gas["GasSystemSubsystem"]
    Controller["AEnemyBaseAIController<br/>Sight / Hearing / Light / MoveTo"]
    SM["UEnemyStateMachineComponent<br/>CurrentState + 기억 + 전환 판단"]
    Enemy["AEnemyBase / AEnemyMonsterA<br/>CharacterMovement · AttackTarget"]
    HS["HealthComponent / StaminaComponent"]
    Blood["BloodTrailComponent / BloodStainActor"]
    Door["ADestructibleDoor"]
    Anim["EnemyAnimInstance"]
    Audio["EnemyAudioComponent"]
    DT["StateMachine / AIController DataTable"]
    Player --> Noise --> Controller
    Player --> Lights --> Controller
    Player -->|"UAISense_Sight, 일반 소리"| Controller
    Gas -->|"광학 차단 필터"| Controller
    Controller -->|"감지 이벤트 · SetState"| SM
    SM -->|"이동 요청"| Controller
    Controller -->|"NavMesh 경로 추종"| Enemy
    SM -->|"공격 / 회전 / 속도"| Enemy
    Enemy -->|"실제 적용 피해"| SM
    SM <-->|"체력·스태미나 조회 / 소비 / 회복"| HS
    HS --> Blood
    Blood -->|"혈흔 위치 및 순번"| SM
    SM -->|"문 장애물 판정"| Door
    Enemy -->|"DamageInterface 공격"| Door
    SM --> Anim
    SM --> Audio
    DT --> SM
    DT --> Controller
```

| 클래스 | 역할 |
|---|---|
| `AEnemyBase` | Character 기반 Enemy, AI 자동 Possess, 체력·스태미나·혈흔·발소리·오디오·FSM 컴포넌트 생성 |
| `AEnemyMonsterA` | 현재 C++에서는 기본 Enemy 동작을 상속하며 별도 FSM 동작이 없음 |
| `EEnemyStateType` | 12개의 Enum 상태 정의. 같은 파일의 `AEnemyStateType` Actor는 상태 객체로 사용되지 않음 |
| `UEnemyStateMachineComponent` | 판단, 상태 생명주기, 위치 기억, 탐색, 회피, 도주, 공격 요청 |
| `AEnemyBaseAIController` | Sight/Hearing 감지, Gas 시야 필터, 빛 관찰, 경로 탐색 요청 및 추적 캐싱 |
| `FEnemyStateMachineSettings` | 상태별 속도/비용/기억/회피/도주/혈흔/문 파괴 등 튜닝 |
| `FEnemyAIControllerSettings` | 시야·청각·빛 감지 및 NavMesh 이동 설정 |
| `AEnemyPatrolPoint` | 월드에 배치되는 순찰 위치 Actor |

## 2. FSM 생명주기와 상태 전환

### 2.1 전체 상태 전환 그림

아래 그림은 코드의 주요 전환을 기능별로 분리하여 나타낸 것이다. 동일한 이름의 상태가 여러 그룹에 표시되더라도 실제로는 동일한 Enum 값이다. `Chase`의 일반 이동·기억 추적·지그재그는 별도 Enum 상태가 아니다. 세부 예외와 우선순위는 아래 전환 표 및 흐름도로 확인한다.

![Enemy AI 상태 전환 개요](Images/EnemyStateMachine_Transitions.svg)

### 2.2 상태 그래프 (Mermaid 원본)

GitHub 등 Mermaid 지원 환경에서는 아래 그래프도 렌더링된다. `Passive`는 설명용 묶음, `Return`은 복귀 판단을 표현한 가상 노드이며 실제 상태가 아니다. 여러 이벤트 경로를 읽기 쉽게 묶었으므로 모든 화살표는 뒤의 조건표를 함께 참고한다.

```mermaid
flowchart TB
    Start([BeginPlay]) -->|"순찰점 있음"| Patrol
    Start -->|"순찰점 없음"| Idle
    subgraph P["평상시 / 단서 탐색"]
        Idle["Idle"] -->|"Idle 타이머"| Patrol["Patrol"]
        Patrol -->|"순찰점 없음"| Idle
        Idle -->|"소리·빛"| Investigate["Investigate"]
        Patrol -->|"소리·빛"| Investigate
        Idle -->|"혈흔 발견"| TrackBlood["TrackBlood"]
        Patrol -->|"혈흔 발견"| TrackBlood
        Investigate -->|"유효 단서 없이 혈흔 발견"| TrackBlood
        TrackBlood -->|"혈흔 소실 / 마지막 좌표"| Investigate
        TrackBlood -->|"좌표 없음"| Patrol
        TrackBlood -->|"새 소리·빛"| Investigate
        Investigate -->|"조사 종료 / 시간 초과"| ReturnPassive{"순찰점?"}
        ReturnPassive -->|"있음"| Patrol
        ReturnPassive -->|"없음"| Idle
    end
    Idle -->|"확인 위치 기억"| Chase
    Patrol -->|"확인 위치 기억"| Chase
    Investigate -->|"확인 위치 기억"| Chase
    TrackBlood -->|"확인 위치 기억"| Chase
    subgraph C["추적 / 전투"]
        Chase["Chase"] -->|"공격 범위 + 위험 예외 없음"| Attack["Attack"]
        Attack -->|"범위 이탈 / 시야 상실 후 기억 / 비용 부족"| Chase
        Chase -->|"스태미나 부족"| Patrol
        Attack -->|"타깃 무효"| Patrol
        Chase -->|"시야 기억 만료 + 조사 단서"| Investigate
        Chase -->|"시야 기억 만료 + 단서 없음"| ReturnPassive
        Attack -->|"시야 기억 없음 + 단서"| Investigate
        Attack -->|"시야 기억 없음 + 무단서"| ReturnPassive
        Chase -->|"패널로 열 수 없는 문"| BreachDoor["BreachDoor"]
        Attack -->|"패널로 열 수 없는 문"| BreachDoor
        Investigate -->|"최근 전투 소리·빛 + 패널로 열 수 없는 문"| BreachDoor
        BreachDoor -->|"종료 + 확인 위치 기억"| Chase
        BreachDoor -->|"종료 + 단서만 있음"| Investigate
        BreachDoor -->|"종료 + 무단서"| ReturnPassive
    end
    Impact["근처 충돌음 이벤트<br/>방어·직접 추적·시야 조건 검사"] --> EvadeImpact["EvadeImpact"]
    EvadeImpact -->|"회피 완료 / 시야 또는 기억"| Chase
    EvadeImpact -->|"안전한 조사 단서"| Investigate
    EvadeImpact -.->|"코드상 혈흔 복귀 분기"| TrackBlood
    EvadeImpact -->|"유효 단서 없음"| ReturnPassive
    Damage["피해 이벤트<br/>저체력 또는 누적 피해"] --> Flee
    subgraph D["생존 / 방어"]
        Flee["Flee"] -->|"은신점 도달 + 가려짐"| Hide["Hide"]
        Hide -->|"최소 은신 시간 + 체력 미달"| Recover["Recover"]
        Hide -->|"노출"| Flee
        Recover -->|"노출"| Flee
        Hide -->|"최소 시간 + 체력 충분"| Return{"복귀 판단"}
        Recover -->|"목표 체력 또는 최대 시간"| Return
    end
    Return -->|"시각 기억"| Chase
    Return -->|"이전 Idle / Patrol / Investigate"| P
    Return -->|"그 외"| Patrol
    Any["모든 살아 있는 상태"] -->|"사망 / OnDeath"| Dead["Dead"]
    classDef passive fill:#e3f1ff,stroke:#377cb7,color:#142638
    classDef combat fill:#fff0d9,stroke:#bd7d20,color:#442c0c
    classDef defense fill:#e1f5e8,stroke:#328455,color:#153d27
    classDef terminal fill:#f8dfe1,stroke:#ac4148,color:#591e24
    class Idle,Patrol,Investigate,TrackBlood passive
    class Chase,Attack,BreachDoor,EvadeImpact combat
    class Flee,Hide,Recover defense
    class Dead terminal
```

> ControlPanel로 문을 여는 동작은 별도 상태가 아니어서 그래프에 없다. 현재 상태를 유지한 채 이동만 잠시 멈춘다(§4.9).

> 주의: 새 시야를 얻는 Controller 콜백은 방어 상태와 BreachDoor를 제외하고 즉시 Chase로 전환할 수 있다. 따라서 회피 완료를 기다리지 않고 EvadeImpact에서 Chase로 갈 수도 있다. Attack에서 기억이 없더라도 남은 조사 단서가 있다면 Investigate로 가며, TrackBlood 복귀 분기는 현재 정리 코드 때문에 사실상 도달하기 어려운 점이 §9에 설명되어 있다.

### 2.3 초기화와 실행 순서

`BeginPlay()` (SM.cpp 243–283):

1. 선택된 DataTable Row 적용 및 PatrolPoint 태그 해석.
2. Owner를 AEnemyBase로 Cast하고 Controller, Health, Stamina, Audio 참조 확보.
3. TargetActor와 위치 기억 이동 캐시 초기화.
4. 원래 CharacterMovement.MaxWalkSpeed 저장.
5. 순찰점이 존재하면 Patrol, 아니면 Idle 선택.
6. 초기 이동 속도 강제 적용.

`AEnemyBaseAIController`는 Actor Tick을 끄고, BeginPlay에서 AIPerception 콜백과 빛/가스 관찰 Timer를 등록한다. SM은 Component Tick을 사용한다. Possess가 늦으면 SM Tick에서 Controller 포인터를 다시 구한다.

```mermaid
flowchart TD
    T([TickComponent]) --> C["Controller 미확보 시 재획득"]
    C --> U["UpdateState"]
    U --> D{"Enemy 사망?"}
    D -->|"예"| Dead["SetState(Dead) + UpdateState 반환"]
    D -->|"아니오"| S["CurrentState에 맞는 Update 함수"]
    Dead --> M
    S --> M{"현재 Investigate/TrackBlood이고<br/>확인된 위치 기억 있음?"}
    M -->|"예"| Chase["SetState(Chase)"]
    M -->|"아니오"| H
    Chase --> H["지그재그 시작 / 피격 반응 만료 확인"]
    H --> V["ApplyStateMovementSpeed(DeltaTime)"]
    V --> End([틱 종료])
```

감지 이벤트, 피해 이벤트, 타이머 콜백은 Tick 밖에서도 상태를 변경한다. 즉, 하나의 전역 if-else 우선순위 트리가 아니라 **각 이벤트와 Update 함수의 조건들이 합쳐져 전환 규칙을 구성**한다.

### 2.4 SetState의 핵심 동작

```cpp
// 실제 구현의 흐름을 요약
if (CurrentState == NewState) return;
ExitState(CurrentState);
CurrentState = NewState;
ApplyStateMovementSpeed(0.f);
EnterState(CurrentState);
if (EnemyAudioComponent)
    EnemyAudioComponent->NotifyStateChanged(CurrentState);
```

- `ExitState`: 상태별 타이머·캐시·추적 대상 정리.
- `EnterState`: 이동 시작/중지, 새 타이머, 상태별 행동 초기화.
- 동일 상태 재설정은 무시되므로 반복 감지가 모든 이동과 타이머를 초기화하지는 않는다.
- **SetState 자체에는 허용 전환표나 Dead 방어 조건이 없다.** 정책은 호출하는 이벤트/Update 함수가 담당한다.
- 재진입 시 효과는 새 상태의 Enter가 실행될 때만 발생한다. 초깃값 역시 Idle인 관계로 초기 Idle의 Enter가 건너뛰어지는 문제가 있다(§9).

## 3. 감지·정보 기억·신뢰도

### 3.1 감지 정보를 세 종류로 나누는 설계

| 정보 | 주요 변수 | 의미 | 허용 행동 |
|---|---|---|---|
| 직접 시야 | `TargetActor`, `bTargetCurrentlyVisible` | 플레이어가 현재 시각적으로 확인됨 | 실제 Actor 추적, 공격, 전투 지그재그 |
| 시각 기억 | `LastSeenTargetLocation`, `LastSeenTargetTime`, `bHasLastSeenTargetLocation` | 마지막 시야 확인 좌표의 유효기간 내 기억 | 그 좌표로만 Chase, 공격 불가 |
| 미확인 단서 | `LastHeardLocation`, `bHasHeardLocation`, `EstimatedGunshotLocation`, `LastEstimatedLightSource` | 위치 가설. 실제 플레이어의 현재 위치를 모름 | Investigate, 제한적 문 파괴 |
| 혈흔 | `CurrentBloodStain`, `TrackedBloodOwner`, `CurrentBloodSequenceIndex` | 진행 방향을 추론하는 흔적 | TrackBlood |
| 충돌 위험 | `LastImpactLocation`, `LastImpactTime`, `LastCombatThreatTime` | 가까운 위험 또는 전투 중 위협 | EvadeImpact 또는 Chase 내부 지그재그 |

`HasPriorityPlayerPositionMemory()`는 Enemy가 살아 있고, 현재 확인된 Actor가 있거나 유효한 마지막 시야 좌표가 있으면 true다. Gunshot/Light의 추정 위치는 이 함수에 포함되지 않는다.

```mermaid
flowchart LR
    Sight["Sight 성공"] --> Gas{"가스 차단?"}
    Gas -->|"아니오"| Confirm["SetTarget + OnTargetFound"]
    Gas -->|"예"| Miss
    Confirm --> Chase["Chase<br/>실제 Actor 목표"]
    Chase -->|"시야 상실"| Miss["OnTargetMissed"]
    Miss --> Memory["Chase<br/>마지막 좌표만 추적"]
    Memory -->|"재발견"| Confirm
    Memory -->|"기억 만료"| Clue{"조사 단서 존재?"}
    Sound["발소리 / 총성 / 빛"] --> Guess["추정 좌표"]
    Guess -->|"확인 기억 없음 + 전환 허용"| Inv["Investigate"]
    Guess -->|"확인 기억 있음"| Hold["단서만 보존 또는 무시"]
    Clue -->|"있음"| Inv
    Clue -->|"없음"| Passive["Patrol / Idle"]
```

### 3.2 Sight 및 가스 차단

Controller의 `OnTargetPerceptionUpdated`는 감지 Sense ID에 따라 Sight/Hearing을 구분한다. Sight는 `ACharacterPlayer` 또는 Player 태그 Actor만 대상으로 처리한다.

- 기본 SightRadius 2,000, LoseSightRadius 5,000, PeripheralVisionAngleDegrees 120°, StimulusMaxAge 10초.
- Raw Sight 성공에 대해 `UGasSystemSubsystem::BlocksActorSight`를 추가 검사. 가스는 기존 시야를 막을 뿐 새 시야를 만들어 내지 않는다.
- `GasSightOpticalDepthThreshold = 1.6`, 이미 가려진 경우 회복 임계치는 1.6 × 0.8 = 1.28. 임계치에 히스테리시스를 두어 경계에서 잦은 감지 토글을 완화한다.
- LightObservation Timer(기본 0.3초)에서 `PollGasFilteredSight`를 함께 실행하여 가스 농도 변화나 잊힌 Raw Sight를 반영한다.
- (2026-12-29 추가) 새로 뚫린 GasPipe의 분사에 직접 맞으면 3초 동안 가스 농도와 상관없이 시야가 막힌다. 이때 State는 1.5초 멈추고 분사 밖으로 물러난다. 규칙과 설정은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.21에 있다.
- 처음 보거나 다시 보이면 `SetTarget` → `OnTargetFound`. 방어 상태에서는 위협 참조만 갱신하며, BreachDoor도 유지한다. 그 외에는 Chase.
- 이미 같은 타깃이 보이는 상황은 중복 콜백을 무시한다(Attack 리셋 방지).
- 시야를 잃으면 딱 한 번 `OnTargetMissed`: visible=false, 마지막 기억 좌표는 유지, 기억 시작 시간을 현재로 갱신, 지그재그 제거, 기억 만료 타이머 설정.

기억의 유효 조건:

```text
bHasLastSeenTargetLocation && 0 <= now - LastSeenTargetTime < TargetMemoryDuration
```

기본 3초. Chase 중 직접 보일 때 매 Tick 마지막 좌표를 갱신하며, 시야 상실 후에는 새 실제 Actor 좌표를 읽지 않고 마지막 위치만 사용한다. 해당 위치 도착 시 이동 중지 후 기다리며, 재발견 또는 만료를 기다린다.

### 3.3 Hearing과 전투 소음

전투 소리 API와 실제 소리가 들리는 Audio 재생은 별도다. 발소리/재장전/보관 박스와 사물함 여닫기(`Container`, 2027-01-01 추가) 같은 이벤트는 일반 Hearing, 총기/투사체 충돌/페이로드는 상세 데이터가 붙은 Hearing이다.

```text
Weapon / Projectile / ThrowableWeaponProjectile
    -> UEnemyCombatNoiseLibrary::Report...
    -> UEnemyCombatNoiseSubsystem::RegisterNoise (CN_ 태그)
    -> UAISense_Hearing::ReportNoiseEvent (이벤트 1회)
    -> AEnemyBaseAIController::HandleHearingStimulus
    -> ResolveNoise (태그·시간·발생 Actor·좌표 일치 검사)
    -> NotifyGunshotHeard / NotifyProjectileImpactHeard
```

- Subsystem은 4,096개 고정 슬롯 태그를 재사용하며 5초가 지난 기록을 제거한다. 오래된 Stimulus가 다른 이벤트로 해석되지 않도록 발생 Actor와 위치(5cm 이내)도 확인한다.
- 없는/만료된 전투 메타데이터는 일반 정확 좌표 소리로 변환하지 않고 무시.
- 레거시 `Firing`, `ProjectileHit` 태그는 전용 경로로 처리한다.
- 실패 Stimulus, 본인 소리, 설정상 Enemy 태그 소리를 무시한다.
- 일반 소리는 확인된 위치 기억이나 Chase/Attack/방어/BreachDoor/EvadeImpact가 없을 때만 Stimulus 위치로 Investigate를 요청한다.
- 총성은 StateMachine에서 추가 거리·차폐 검사를 수행하고 위치 오차가 있는 목표를 만든다. 코드상 유효 감지 거리 R=min(CombatHearingRange, MaxRange×Loudness), 가청도 A=clamp(1−Distance/R,0,1)이며 Visibility 차폐 시 A에 0.55를 곱한다(소리 발생점 자체와 35cm 이내의 Hit 제외). A≥0.06인 경우만 유효하다. 청각 위치 오차는 가청도가 높을수록 감소하며, NavMesh에 투영을 시도한다. 최근 총성의 추정 위치는 0.35 비율로 보간하며, 최근 기억은 기본 10초.
- 현재 보이는 동일 타깃이 발생시킨 총성은 CombatThreat를 갱신한다. 그 자체로 새 타깃을 지정하지 않는다.
- 충돌음은 위험 위치와 최근 시각을 저장하고 방향 단서가 유효한 전투 이벤트에 대해서만 기존 추정치를 보정한다. 반복 충돌음은 0.35초 및 300cm 조건으로 필터링한다. 투척물 반동·페이로드에는 발원 추론 권한을 부여하지 않는다.
- 우선 시각 기억이 있는 동안 총성·빛 단서를 저장해도 현재 Chase의 권한을 확장하지 않는다.

### 3.4 플레이어 조명 감지

`EnemyLightSourceSubsystem`은 FlashlightItem 및 WeaponLightAttachmentItem이 등록한 SpotLight의 weak reference 목록을 관리한다. 실제 켜진 조명만 반환하며 손전등은 장착, 전원, 배터리 상태도 검사한다.

Controller는 주기적으로 활성 조명을 검사한다.

1. Enemy 생존, 현재 시야 미확인, 비방어 상태인지 확인.
2. 조명 강도·거리·콘·FOV·LOS·가스 차단을 판단.
3. 조명이 Enemy 방향을 밝히고 발광 위치가 보이면 발광 위치 주변의 오차 좌표를 생성.
4. 아니면 기본 5개의 빔 Trace로 조명에 닿는 표면을 샘플링하고, 같은 조명 면이 보이는지 확인. Lamp→Patch→Eye의 가스 광학 깊이 합도 검사.
5. 점수가 가장 높은 단서를 선택하고 새 빛/위치 변화/보고 쿨다운에 따라 SM에 전달.
6. SM은 NavMesh 투영 및 보간(직접 0.5, 간접 0.25) 후 조사 위치를 갱신한다. 최근 총성이 있으면 간접 조명보다 총성을 우선한다.

이는 화면 픽셀의 밝기를 분석하는 것이 아니라 SpotLight의 기하학적 근사다. 월드의 모든 조명이나 GI를 감지하지 않으며, 빛만 보았다고 Player Actor를 지정하지 않는다.

## 4. 12개 상태별 상세 로직

### 4.1 상태별 개요

| 상태 | 주 목적 | 기본 속도 | 정지/이동 |
|---|---|---:|---|
| Idle | 대기 및 좌우 주변 확인 | 0 | 정지, 회전 |
| Patrol | 순찰점 순회 | 260 | 이동/지점 대기 |
| Investigate | 소리·빛·마지막 혈흔 좌표 확인 | 320 | 위치 목표 |
| TrackBlood | Player 혈흔 추적 | 300 | 위치 목표 |
| Chase | 확인된 플레이어 또는 마지막 시야 좌표 추적 | 480 (지그재그 520) | Actor 또는 위치 목표 |
| Attack | 근접 공격 | 0 | 정지, 타깃 회전 |
| EvadeImpact | 충돌 위험 지역에서 벗어남 | 620 | 위치 목표 |
| BreachDoor | 경로를 막는 약한 문 접근 및 공격 | 230 | 접근 후 정지 |
| Flee | 생존을 위한 은신점 탐색 및 도주 | 580 | 위치 목표 |
| Hide | 가려진 장소에서 대기 | 0 | 정지 |
| Recover | 은신 상태에서 HP 회복 | 0 | 정지 |
| Dead | AI 종료 | 0 | 정지, SM Tick 비활성 |

### 4.2 Idle

- Enter: 이동 중지, IdleToPatrol 4초 타이머 시작, 기준 Yaw 저장.
- Idle 내부에는 `EEnemyIdleLookPhase::Waiting/Rotating` 두 단계가 있다. 0.8~1.8초 임의 대기 후 기준 Yaw 대비 -60°, 0°, +60°, 0° 순으로 회전.
- RInterpConstantTo(120°/s) 및 허용 오차 2° 사용.
- 매 Tick 확인된 위치 기억을 먼저 확인한 후 혈흔 탐색. 없다면 주위를 살핀다.
- Exit: IdleToPatrol 타이머 제거.
- 초기 Idle 동일 상태 진입 문제 및 순찰점 없는 Idle↔Patrol 전환은 §9 참조.

### 4.3 Patrol

- Enter: 현재 순번부터 차례로, **완전 경로로 도달 가능한** 첫 PatrolPoint로 이동한다. 갈 수 없는 지점(ControlPanel로 열 수 없는 닫힌 문 너머 등)과 이미 서 있는 지점은 건너뛴다. NavMesh가 닫힌 문을 통과하는 경로를 주는 경우도 있어, 경로 위에 닫힌 문이 있으면 갈 수 없는 것으로 본다(`IsClosedDoorOnPath`, Flee의 은신점 검색에도 적용). 단, Patrol에서는 ControlPanel로 열 수 있는 문을 통과 가능으로 보고 이동 중에 연다(§4.9).
- 갈 수 있는 순찰점이 하나도 없으면 `PatrolRoamRadius`(1500cm) 안의 갈 수 있는 임의 지점을 돌아다닌다(배회). 배회 지점에 도착할 때마다 순찰점을 다시 확인하므로, 문이 열리면 원래 순찰로 돌아간다.
- 업데이트: 시각 기억 우선, 이후 혈흔 탐색. 순찰점이 비어 있으면 Idle.
- 현재 속도 방향으로 Actor Yaw를 보간한다. **발 위치** 기준으로 목표와 수평 거리 100 이내, 높이 차 150 이내면 도착으로 보고 1.5초 기다린다.
- 이동이 끝났는데 도착하지 못했거나 2초 동안 진행이 없으면 1초 간격으로 다시 이동을 요청한다. 진행이 없던 순찰점은 30초 동안 제외하고 다음 지점으로 넘긴다.
- 어디로도 걸어갈 수 없으면 `Patrol: nowhere to walk` 경고를 한 번 남긴다. Enemy가 NavMesh 밖에 배치된 경우다.
- Timer 완료 시 CurrentPatrolIndex를 증가시키고 배열 마지막에서 0으로 순환. 배회 중이었으면 순번을 그대로 둔다.
- Exit: 대기 타이머 지우고 대기 플래그 false.
- DataTable 태그 목록이 유효하면 월드에서 해당 태그 Actor를 찾아 순서대로 배열을 재구성, 중복 제거. 모든 태그 해석 실패 시 기존 수동 할당을 보존한다.

수정 전 정지 원인 (2026-12-26 수정):

| 원인 | 수정 전 동작 |
| --- | --- |
| 닫힌 문이 NavMesh를 끊어 순찰점에 도달할 수 없음 | 부분 경로 끝(문 앞)까지만 가고, 도착하지 못해 다음 지점으로 넘어가지 않았다 |
| 도착 판정이 캡슐 중심 기준 3D 거리 | 순찰점은 바닥에 있고 Enemy 캡슐 중심은 바닥에서 120cm 위라서, 지점 위에 정확히 서도 거리가 100을 넘어 도착으로 인정되지 않았다 |
| 이동 요청이 상태 진입 시 한 번뿐 | 시작할 때 공중에 있거나 경로가 실패하면 다시 시도하지 않았다 |

### 4.4 Investigate

- Enter: 시작 시간 저장, 대기 플래그 초기화, LastHeardLocation으로 이동.
- 실제 플레이어를 보지 못했지만 소리/빛/혈흔 등의 위치 단서를 확인하는 상태다.
- Update 우선순위: 시각 기억 → 혈흔 탐색(활성 조사 좌표가 없을 때만) → 단서 유무 → 최근 전투 총성/빛이 있으면 문 장애물 검사(패널로 열기, 불가하면 파괴) → 이동 시간 초과 → 도착 대기 → 경로 재요청.
- 조사 경로를 막은 문은 일반 발소리 단서만으로도 ControlPanel로 연다. 여는 동안 조사 제한 시간은 멈춘다(§4.9).
- 도착 기준 3D 거리 100, 대기 2초. 이동과 대기를 포함한 시작 이후 최대 12초를 검사한다.
- 위치단서가 크게 바뀌는 전투 소리·빛은 대기 타이머 취소 및 조사 시작시간 리셋. 일반 Hearing 콜백은 좌표만 갱신하고 같은 Investigate의 진입 처리는 다시 실행하지 않는다.
- 재경로: 시간 간격 충족 AND (위치가 충분히 이동 OR 활성 경로 없음). 총성은 0.65초/150cm, 빛 1.0초/160cm, 일반 0.85초/150cm.
- 종료: 단서와 총성 기억 플래그를 정리하고 순찰점 유/무에 따라 Patrol/Idle. 재발견은 Chase.

### 4.5 TrackBlood

- Passive(Idle, Patrol, Investigate)에서만 0.5초마다 혈흔 탐색 가능. 확인 위치 기억이나 진행 중인 조사 좌표가 있으면 탐색하지 않는다.
- 초기 혈흔: 월드의 활성 ABloodStainActor 중 TrailOwner가 Player 태그이며 최대 나이 25초, 수평 거리 700 이내인 가장 가까운 혈흔.
- Enter: 혈흔 위치 이동.
- Update: 시각 기억이 생기면 Chase. 유효하지 않은 혈흔은 복귀 처리. 혈흔 수평 거리 150 이내 도착 시 다음 후보 탐색.
- 다음 혈흔: 기존 TrailOwner가 동일하고 SequenceIndex가 현재보다 큰 활성 혈흔 가운데 연결 반경 1,200 이내. 가장 작은 다음 SequenceIndex를 우선하고 동률은 가까운 위치 선택.
- 다음 혈흔이 없으면 이동을 멈추고 2초 탐색 대기. 그 뒤 마지막 혈흔 좌표로 Investigate(좌표가 0벡터이면 Patrol).
- Exit: 혈흔 참조, owner, index, 대기 시간을 모두 정리. 따라서 EvadeImpact 이후 이전 혈흔 복귀 분기가 존재하나 복귀 데이터는 일반 경로에서 제거된다.

### 4.6 Chase — 세 가지 추적 방식

1. **직접 추적**: 타깃이 보일 때 Controller의 MoveToTarget으로 움직이는 Actor 목표를 따라감.
2. **기억 추적**: 시야 상실 후 3초 내 마지막 위치만 이동. 실제 움직이는 타깃 위치를 사용하지 않음.
3. **Combat Zigzag**: 시야 확인 + 최근 위협 + 충분히 떨어져 있을 때 NavMesh의 측면 waypoint를 순차적으로 요청.

```mermaid
flowchart TD
    A([UpdateChase]) --> B{"유효한 시각 기억?"}
    B -->|"아니오"| L["StopChase → 조사 또는 평상시"]
    B -->|"예"| D{"생존?"}
    D -->|"아니오"| Dead["Dead"]
    D -->|"예"| S{"Chase 스태미나 소비 성공?"}
    S -->|"아니오"| Patrol["Patrol"]
    S -->|"예"| V{"타깃 보임?"}
    V -->|"아니오"| MM["마지막 확인 좌표만 사용"]
    MM --> MD{"문이 막음?"}
    MD -->|"예"| Panel{"패널로 열 수 있음?"}
    Panel -->|"예"| Open["패널로 열기 · Chase 유지"]
    Panel -->|"아니오 + 파괴 조건 충족"| Door["BreachDoor"]
    MD -->|"아니오"| MoveMem["좌표 이동 / 도착 대기"]
    V -->|"예"| U["시각 기억 갱신 · 진행 거리 기록"]
    U --> M{"문이 막음?"}
    M -->|"예"| Panel
    M -->|"아니오"| R{"공격 범위 + 즉시 위험 예외 없음?"}
    R -->|"예"| Attack["Attack"]
    R -->|"아니오"| Near{"가까운 직접 추적 우선?"}
    Near -->|"예"| Direct["지그재그 해제 · MoveToActor"]
    Near -->|"아니오"| Zig{"유효한 지그재그 경로?"}
    Zig -->|"예"| Way["Waypoint 경로 유지"]
    Zig -->|"아니오"| Direct
```

- Chase Enter는 혈흔 컨텍스트, 문 진행 추적, 위치기억 경로, 지그재그 waypoint를 초기화하고 ChaseStart 이벤트를 재생한다.
- 초당 5 스태미나를 DeltaTime에 비례해 소비한다. 소비 실패 시 Patrol.
- 시각 기억이 없는 경우 StopChase가 조사 단서가 있으면 Investigate, 아니면 Patrol/Idle로 분기.
- 가까운 타깃 우선(기본 600cm, 2D)은 실제 시야가 있을 때만 적용. 기억 좌표 근처에 있는 경우에는 해당하지 않는다.
- 문 장애물 검사는 근접 공격 및 지그재그보다 앞서 수행한다.
- 문을 여는 동안 시각 기억 3초는 멈춘다. 열린 뒤 남은 시간만큼 마지막 확인 위치로 계속 추적한다.
- 근접 공격 범위는 3D 거리(Enemy.AttackRange 200). 활성 지그재그의 최근 충돌 위험 반경 안에 있고 직접 추적 우선이 아니면 Attack보다 회피를 우선한다.
- Exit: 지그재그, 기억 이동 캐시, 피격 반응 정리.

### 4.7 Attack

Enter 시 이동 중지. 매 Tick 먼저 visible 여부를 검사한다.

- 시야 상실 + 기억 있음 → Chase(좌표 추적); 기억 없음 → StopChase.
- TargetActor 무효 → Patrol. 범위 이탈 → Chase.
- 문이 공격 경로를 막으면, ControlPanel로 열 수 있는 문은 Chase로 바꾼 뒤 열고 그렇지 않으면 BreachDoor 진입 가능.
- 정지 후 Target 방향으로 Yaw 보간.
- AttackCooldown 1.5초가 지나고 스태미나 20 소비 가능하면 공격 시간 기록, 오디오 알림 후 `BeginAttackAction`으로 공격 모션을 시작한다(2027-01-01 변경). 부족하면 Chase.
- 피해는 시작 0.5초 뒤 `StrikeBlow`에서 한 번 판정한다. 거리 `AttackRange + 40`, 정면 35도 이내, 벽이 없을 때만 `ApplyAttackDamage`(기본 10, Melee)를 호출하고 아니면 헛친다. 준비 중에는 상황에 따라 앞으로 내딛고, 비틀거림·섬광·가스·불길·사망이면 피해 없이 취소된다. `TickComponent`에서 비틀거림 다음에 실행되며 그동안 Attack State의 Update는 멈춘다. 전체 규칙은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.42.
- 시작과 동시에 피해를 주고 AttackMontage를 재생하는 `AEnemyBase::AttackTarget`은 사다리 공격과 `AttackMotion.bEnable`이 꺼졌을 때만 쓴다.
- Attack 상태에 계속 머물며 쿨다운이 끝날 때마다 반복 공격한다.

### 4.8 EvadeImpact

충돌음의 위험 거리 안에서 우선 조건이 충족되지 않은 경우 짧게 이탈하는 별도 상태다. Health 기반 Flee와 목적이 다르다.

- 기본 충돌 반응 반경 1,500, 안전 거리 1,650, 탐색 반경 1,300, 도달 허용 110. 최소 0.8초, 최대 6초.
- Enter: 이동 중지, 시작 시각 기록, NavMesh에서 도달 가능한 목적지 검색 후 이동.
- 다시 충돌음을 받으면 기존 EvadeImpact라면 타이머와 목적지를 재계산할 수 있다.
- Update: Chase에서 시작했고 가까운 시야 타깃이 나타나면 즉시 완료. 최대 시간이 다 되거나 최소 시간 + 안전 거리 충족 시 완료. 도착 후에도 부족하면 목적지 재탐색 간격 0.65초, 이동 재요청 1초.
- 완료 우선순위: 현재 시야/유효 기억 → Chase; 충돌 위치와 충분히 떨어진 최근 총성 가설 → Investigate; 이전 혈흔 복귀 분기; 이전 Investigate의 안전한 단서 → Investigate; 그 외 단서 정리 후 Patrol/Idle.
- 방어 상태는 충돌음 반응을 무시한다. 문 파괴에서는 특별히 가까운 위험(반응 반경과 hazard 반경 중 작은 값)만 EvadeImpact 허용.
- 실제 시야가 있고 Chase/Attack/Investigate/EvadeImpact에서 일정 조건을 만족하면 독립 회피 대신 Chase의 전투 위협을 갱신한다. 이미 공격 범위이며 즉시 위험이 아니면 현 상태를 유지할 수 있다.

```mermaid
flowchart TD
    I["유효 충돌음"] --> D{"방어 상태?"}
    D -->|"예"| Ignore["무시"]
    D -->|"아니오"| N{"Chase 또는 Chase 출발 회피<br/>+ 가까운 확인 타깃?"}
    N -->|"예"| Direct["직접 Chase 유지/복귀"]
    N -->|"아니오"| Door{"BreachDoor?"}
    Door -->|"예, 위험 매우 가까움"| Evade["EvadeImpact"]
    Door -->|"예, 그 외"| Keep["문 파괴 유지"]
    Door -->|"아니오"| Live{"시야 있음 + 해당 전투/조사 상태<br/>+ 반응 반경 + 자기 소음 아님?"}
    Live -->|"예"| Zig["전투 위협 등록<br/>조건 충족 시 Chase"]
    Live -->|"아니오"| Range{"충돌이 반응 반경 밖?"}
    Range -->|"예"| Guess["평상시의 유효 총성 가설만<br/>Chase 또는 Investigate"]
    Range -->|"아니오"| Evade
    Evade --> F{"완료 시 확인 위치 기억?"}
    F -->|"예"| Chase["Chase"]
    F -->|"아니오"| Clue{"안전한 단서?"}
    Clue -->|"예"| Inv["Investigate"]
    Clue -->|"아니오"| Passive["Patrol / Idle"]
```

### 4.9 BreachDoor

#### 먼저 하는 일: ControlPanel로 열기 (2026-12-26 추가)

진로를 막은 문은 먼저 ControlPanel로 연다. 별도 상태가 아니라 현재 상태를 유지한 채 이동만 멈추는 단계다(`EnemyStateMachineComponent_Door.cpp`).

- `UpdateState`가 상태별 처리보다 먼저 `UpdateDoorOpen`을 호출한다. 여는 중이면 그 Tick의 상태 처리는 건너뛴다.
- 시작: 따라가는 경로에서 350cm 안에 닫힌 문이 있거나(`FindDoorAhead`, 0.15초 간격), 아래의 문 장애물 검사(`TryBeginDoorBreach`)에서 문을 찾았을 때.
- 조건: Enemy 쪽 면에 누를 수 있는 OPEN 버튼이 있고, 패널 앞까지 완전 경로가 있으며, 보호 대상 문이 아니어야 한다.
- 단계: Approach(패널 앞 이동) → Press(150cm 이내, 패널을 보고 0.4초 뒤 버튼 누름) → Wait(문이 다 열릴 때까지) → 같은 상태의 이동 재개(`FinishDoorOpen`).
- 실패: 패널 도달 불가, 도중에 잠김, 8초 초과. 그 문은 10초 동안 경로와 시도에서 제외되고, 조건이 맞으면 BreachDoor가 이어받는다.
- 상태가 바뀌면(`SetState`) 문 열기는 취소된다. Hide, Recover, EvadeImpact, Idle, AmbushWait, BreachDoor에서는 열지 않는다. Flee에서는 문을 열지 않고 갈 수 있는 가려진 곳이 없을 때 연다(`FindHideRoute`, 설계서 §12.16).
- 문 너머로 가는 경로는 `UDoorNavLinkComponent`가 만든다. 닫힌 문은 지금 열 수 있는 Enemy에게만 통과를 허용한다.

설계 이유와 측정 결과는 [설계서](EnemyAI_Design.md) §12.14에 있다.

#### BreachDoor 상태

Enemy가 이미 알고 있는 Chase 목적지 또는 강한 조사 단서로 가는 경로가 **ControlPanel로 열 수 없는** 닫힌 파괴 가능 문에 막힐 때 진입한다.

- `FindDoorBlockingDestination`: Enemy 높이 +80에서 알려진 Goal 높이 +80까지 Visibility Trace. 첫 장애물이 ADestructibleDoor이며 패널로 열 수 있거나 문 파괴 가능/표면 거리 750 이내인지 검사한다.
- `IsDoorSignificantObstacle`: NavMesh 완전 경로가 없거나 경로 길이가 직선의 1.85배 초과 또는 이동 정체(0.85초 동안 의미 있는 진행 45cm 미만). NavMesh 링크로 경로가 이어져 있어도 그 위의 문이 닫혀 있으면 장애로 본다.
- 검색 0.45초 간격, 실패 후 5초 쿨다운. 일반 발소리 조사만으로는 문을 공격하지 않는다. CanEnemyBreachDoor는 파괴 허용, AI 피해 가능, 닫힘·비이동, 유효한 가시 IntactMesh와 Pawn Block 충돌, 잔여 내구도 조건을 요구한다. 기본 내구도 임계치는 최대 내구도의 50%이며 절대 수치 설정 시 이를 우선한다.
- Enter: 기존 이동 중지, 시작 시각과 접근 상태 리셋.
- Update: 문 파괴/열림/유효성 상실/공격 불가 → 정상 종료; 12초 초과 → 실패. 저장된 목표에 대해 첫 장애물이 여전히 해당 문인지 검사.
- Enemy 쪽 문 표면의 접근 후보를 NavMesh에 투영하고 도달 가능한 완전 경로를 확인. 공격 거리 min(170, max(35, AttackRange)) 이내에서 이동 중지 및 문 방향 회전. 접근 이동의 허용 거리도 이 범위로 제한한다(이전에는 조금 먼 곳에서 멈춰 공격하지 못하는 경우가 있었다).
- 기존 공격 쿨다운과 스태미나 비용 공유. 부족하면 실패 종료. 공격은 §4.7과 같은 공격 모션이며 0.5초 뒤 문에 피해를 준다(내딛기 없음).
- 완료 후 시각 기억 → Chase, 조사 단서 → Investigate, 아니면 Patrol/Idle. 이전 상태를 무조건 복원하지 않는다.
- 시각 기억이 만료되어도 진행 중인 문 공격은 완료 가능. 근처 위험음이나 Flee 피해 이벤트로 중단될 수도 있다.

### 4.10–4.12 Flee / Hide / Recover

```mermaid
flowchart TD
    Damage["실제 적용 피해 > 0 + 생존"] --> Acc["BurstDamageWindow 갱신 · 피해 누적"]
    Acc --> F{"HP <= 30% 또는<br/>1.5초 윈도우 누적 피해 >= 35?"}
    F -->|"아니오"| Normal["정상 Chase 피격 반응 / 기억·총성 판단"]
    F -->|"예"| Begin["BeginFlee<br/>이전 상태 · 회복 상한 · 은신 위치"]
    Begin --> Flee["Flee"]
    Flee -->|"노출 / 1초 정체: 다음 은신점"| Flee
    Flee -->|"도착 + 가려짐"| Hide["Hide"]
    Flee -->|"갈 곳 없음 / 정체 3회 / 12초 초과"| NoCover["엄폐 실패 종료<br/>6초간 재도주 금지"]
    NoCover --> Return
    Hide -->|"위협에게 노출"| Flee
    Hide -->|"3초 전"| Hide
    Hide -->|"3초 이상 + 체력 미달"| Recover["Recover"]
    Hide -->|"3초 이상 + 체력 충분"| Return{"복귀"}
    Recover -->|"위협에게 노출"| Flee
    Recover -->|"회복 목표 또는 은신 시작 후 8초"| Return
    Return -->|"확인 위치 기억"| Chase["Chase"]
    Return -->|"이전 Idle / Patrol / Investigate"| Previous["해당 상태"]
    Return -->|"그 외"| Patrol["Patrol"]
```

**Flee**: NotifyDamageReceived의 피해 누적 후 ShouldFlee로 진입. 단순히 HP가 낮아졌다는 지속 Tick 검사만으로 진입하는 것은 아니다. BeginFlee는 가해자를 `ThreatActor`에 기록하고(시각 타깃과 분리), 비방어 상태였으면 StateBeforeFlee를 저장한 뒤 회복 상한을 계산한다.

은신점은 적 주변 링에서 뽑은 후보 중 **완전 경로로 도달 가능한 곳만** 고른다. 가려진 곳이 우선이고, 없으면 노출돼 있어도 위협에서 100cm 이상 더 먼 곳을 고른다. 도착한 뒤에는 Enemy가 실제로 서 있는 위치가 가려졌는지 보고 Hide로 간다. 노출돼 있거나 1초 동안 진행이 없으면 그 은신점을 버리고 다음 곳을 찾는다.

**Flee의 종료 보장 (2026-12-26 수정)**: Flee는 Hide, 엄폐 실패 종료, 사망 중 하나로 반드시 끝난다. 갈 수 있는 은신점이 없거나, 세 곳을 연속으로 시도해도 움직이지 못하거나, 누적 도주 시간이 `MaximumFleeTime`(12초)을 넘으면 `EndFleeWithoutCover`가 방어 복귀 규칙으로 보낸다. 그 뒤 `FleeRetryCooldown`(6초) 동안은 다시 도주하지 않으므로 막다른 곳의 Enemy는 싸운다. 도주 시간은 Hide에서 노출돼 다시 도주할 때 이어지고, Recover에 들어가면 초기화된다.

수정 전 고착 원인:

| 원인 | 수정 전 동작 | 수정 |
| --- | --- | --- |
| 도달할 수 없는 은신점 선택 (주원인) | 닫힌 문이나 벽 너머의 점도 NavMesh 투영과 차폐 검사만 통과하면 선택됐다. MoveTo가 부분 경로로 문 앞까지 간 뒤 멈추고, 매 Tick 같은 요청을 반복했다 | `IsReachableByCompletePath`로 완전 경로만 허용. 이동 요청도 부분 경로 금지(`MoveToExactLocationPoint`) |
| 도착 판정 불일치 | 엔진은 허용 반경에 캡슐 반경의 1.1배를 더해 도착으로 보는데(130 + 49.5cm), FSM은 130cm만 허용해 그 사이에 서면 미도착으로 남았다 | 이동 요청에서 캡슐 반경을 빼고 정확히 접근. 다른 층의 같은 2D 위치도 제외 |
| 은신점을 못 찾을 때 출구 없음 | 재검색만 반복하며 Flee 유지 | 엄폐 실패 종료 |
| Flee와 Hide의 노출 검사 높이 차이 | Flee는 바닥, Hide는 캡슐 중심 기준이라 낮은 엄폐물에서 두 상태를 오갈 수 있었다 | 둘 다 발 위치 기준 |

**Hide**: 이동을 멈추고 HideStartTime 기록. 위협 시점부터 은신점으로 Visibility Trace가 차단되어야 한다. 노출되면 은신점 재검색 후 Flee. 최소 3초가 지나면 체력에 따라 Recover 또는 복귀.

**Recover**: 정지 상태에서 초당 8 HP를 회복. 목표 회복 체력 또는 Hide 시작 후 최대 8초 도달 시 복귀. 노출 시 Flee. 회복량은 회복 상한을 넘지 않도록 제한한다.

**방어 복귀 규칙**: 유효 시각 기억이 있으면 Chase 우선. 그렇지 않으면 StateBeforeFlee가 Idle/Patrol/Investigate 중 하나인 경우 해당 상태, 나머지(Attack, Chase, TrackBlood, BreachDoor, EvadeImpact 등)는 Patrol. Flee/Hide/Recover에서는 빛과 가까운 충돌에 의한 전환이 제한되고 시야 재발견도 현재 방어 상태를 유지한다.

### 4.13 Dead

`UpdateState`의 맨 앞 사망 검사 또는 HealthComponent::OnDeath → AEnemyBase::OnDeath를 통해 전환된다.

- Dead Enter: 이동 중지, 타깃 해제, 사망 오디오, FSM Component Tick off.
- Dead Update는 현재 실질적인 처리가 없는 자리만 존재.
- AEnemyBase::Die에는 감지 비활성화, Movement 비활성화, 캡슐/메시 충돌 해제, Ragdoll 또는 DeathMontage, SetLifeSpan이 별도로 구현되어 있다. 그러나 C++ OnDeath는 Die를 직접 호출하지 않는다.
- 따라서 **FSM 사망 상태와 완전한 사망 처리(물리 및 수명)가 같은 경로로 연결되어 있지 않다**. Blueprint 연결 여부는 확인 대상이다.

### 4.14 CabinetSearch (2027-01-01 추가)

플레이어가 숨어 있다고 의심되는 `ADestructibleCabinet`을 열어 보고, 안에 있으면 공격하거나 끌어낸다. 전략 시스템이 꺼져 있어도 쓰는 State다. 의심 조건, 확률, 설정은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.40에 있다.

- 단계(`EEnemyCabinetStep`): Approach → Listen → Grip → Open → StepIn → Grab → Pull → Release, 비어 있으면 StepIn → Empty.
- 시작은 모두 `TrySearchCabinet`을 거친다. 호출하는 곳은 `NotifyCabinetNoise`(청각), `ReturnFromBloodTracking`(혈흔), `UpdateCabinetSighting`(들어가는 것을 봄), `TrySearchCabinetAfterChase`(놓친 자리), `OnInvestigateWaitFinished`와 `AdvanceSearchPoint`(수색)다.
- Grab과 Pull은 `TickComponent` 앞쪽에서 실행되어 다른 반응보다 먼저다. 섬광과 가스에는 놓아준다.
- Exit에서 항상 플레이어의 조작을 돌려주고 캐비닛 예약을 푼다.

## 5. 상태 전환 조건 총정리

아래 표는 실제 호출 위치를 기준으로 정리한 전환 명세다. SP = 확인된 위치 기억(`HasPriorityPlayerPositionMemory()`), P/I = 순찰점 있으면 Patrol, 없으면 Idle. 이 표에는 이벤트 루트와 상태별 Update의 예외를 함께 포함한다. SetState의 임의 외부 호출은 제외한다.

| 출발 상태 | 목적 상태 | 전환 조건 / 이벤트 | 주요 함수 |
|---|---|---|---|
| 시작 | Patrol / Idle | PatrolPoint 배열 존재 여부 | BeginPlay |
| Idle | Patrol | IdleToPatrol 타이머 만료 | OnIdleFinished |
| Patrol | Idle | 순찰점 없음 | UpdatePatrol |
| Idle, Patrol | Chase | SP 또는 visible + 유효 Target | UpdateIdle / UpdatePatrol |
| Idle, Patrol, Investigate | TrackBlood | SP 없음, 조사 진행 중 아님, 탐색 주기 경과, 혈흔 발견 | CanSearchForBlood / TryAcquireBloodTrail |
| Idle, Patrol, TrackBlood | Investigate | 일반 Hearing 또는 유효 전투/빛 단서, SP 없음 | HandleHearingStimulus / ProcessUnconfirmedInvestigationClue |
| Chase, Attack(시야 없음) | Investigate | SP 없음, 미확인 전투/빛 단서가 수신됨 | ProcessUnconfirmedInvestigationClue |
| Investigate, TrackBlood | Chase | SP 또는 타깃 현재 확인 | Update / Tick 후 보정 |
| 모든 비방어·생존 상태(BreachDoor 제외) | Chase | 신규/재획득 플레이어 Sight, 기존 visible 동일 타깃 아님 | ApplyGasFilteredSight |
| Chase | Attack | 시야 확인, 공격 범위, 즉시 충돌 위험 예외 없음 | UpdateChase |
| Chase | Patrol | 추적 스태미나 소비 실패 | UpdateChase |
| Chase, Attack | Investigate / P/I | 유효 시각 기억이 만료됨. 조사 좌표가 있으면 Investigate | StopChase |
| Attack | Chase | 시야 상실 + SP, 공격 범위 이탈, 공격 비용 부족 | UpdateAttack |
| Attack | Patrol | visible인데 Target 무효, ShouldLoseTarget 분기(현재 visible이면 거리 검사 false) | UpdateAttack |
| Chase, Attack, Investigate | BreachDoor | 문 파괴 옵션 + 유효 첫 장애물 + 심각한 경로 장애 + ControlPanel로 열 수 없음. Investigate는 최근 총성/빛 필요 | TryBeginDoorBreach |
| Attack | Chase | 공격 경로를 막은 문을 ControlPanel로 열기 시작 | TryBeginDoorOpen |
| BreachDoor | Chase / Investigate / P/I | 문 열림·파괴·불필요·실패 등 종료 시 SP/단서/순찰점 검사 | FinishDoorBreach |
| Investigate | P/I | 단서 없음, 최대 조사 시간, 도착 후 대기 완료 | UpdateInvestigate / OnInvestigateWaitFinished |
| TrackBlood | Investigate / Patrol | 혈흔 무효 또는 소실 대기 만료 + SP 없음; 마지막 위치 유무 | ReturnFromBloodTracking |
| Idle, Patrol, TrackBlood | Chase / Investigate | 멀리 있는 충돌음 + 총성 가설 있음(SP 우선) | NotifyProjectileImpactHeard |
| 비방어 상태(플레이어가 보이지 않음. EvadeImpact, BreachDoor 제외) | CabinetSearch | 캐비닛 안의 소리, 들어가는 것을 봄, 캐비닛 앞의 혈흔, 캐비닛 문소리, 근처에서 놓침, 근처 수색 | TrySearchCabinet |
| CabinetSearch | Chase | 안의 플레이어를 공격하거나 끌어낸 뒤. 접근 중에는 플레이어 Sight | FinishCabinetSearch / RequestChaseFromSight |
| CabinetSearch | Chase / Investigate / P/I | 비어 있음, 갈 수 없음, 문이 열리지 않음 | FinishCabinetSearch → ReturnToPassiveBehavior |
| 비방어 상태 | EvadeImpact | 충분히 가까운 충돌, 가까운 확인 타깃 우선/시야 전투 처리에 해당하지 않음. BreachDoor는 더 엄격한 근접 위험만 | NotifyProjectileImpactHeard |
| Attack, Investigate, EvadeImpact | Chase | 시야·가까운 충돌·비자기 소음, 공격 범위 밖 또는 hazard 반경 내 | NotifyProjectileImpactHeard |
| EvadeImpact | Chase | 가까운 확정 타깃으로 즉시 종료(Chase 출발), 또는 회피 완료 + SP | FinishImpactEvasion |
| EvadeImpact | Investigate | 완료 후 최근 총성 또는 이전 조사 좌표가 안전 거리 기준 충족 | FinishImpactEvasion |
| EvadeImpact | TrackBlood | 이전 TrackBlood 및 여전히 유효한 혈흔(현재 Exit 정리로 사실상 어려움) | FinishImpactEvasion |
| EvadeImpact | P/I | 완료 후 SP, 안전한 조사 단서/혈흔 복귀 조건 없음 | FinishImpactEvasion |
| 모든 살아 있는 상태(방어 포함) | Flee | 실제 적용 피해 >0, HP ≤30% 또는 누적 피해 ≥35 | NotifyDamageReceived / BeginFlee |
| Flee | Hide | 은신 위치 도착 및 위협의 시야에서 가려짐 | UpdateFlee |
| Flee | Chase / 이전 평상시 상태 / Patrol | 도달 가능한 은신점 없음, 3곳 연속 정체, 또는 누적 도주 시간 ≥ 12초 | EndFleeWithoutCover |
| Hide | Flee | 은신 중 노출 | UpdateHide |
| Hide | Recover | 최소 은신 시간 경과, 회복 목표보다 HP 낮음 | UpdateHide |
| Hide | Chase / 이전 평상시 상태 / Patrol | 최소 은신 시간 경과, 회복 목표 이상 | ReturnToPreviousBehavior |
| Recover | Flee | 회복 중 노출 | UpdateRecover |
| Recover | Chase / 이전 평상시 상태 / Patrol | 목표 HP 달성 또는 최대 은신 시간 경과 | ReturnToPreviousBehavior |
| 비방어 상태(Instigator가 있는 피해) | Chase / Investigate | Flee 조건 아님, SP 혹은 최근 총성 가설(단서 정책 준수) | NotifyDamageReceived |
| 모든 상태 | Dead | 사망 | UpdateState / AEnemyBase::OnDeath / Die |

**기억과 상태의 우선 관계**는 절대적인 하나의 숫자 순위가 아니다.

| 판단 상황 | 실제 우선순위 |
|---|---|
| Tick 시작 | 사망 검사 → 상태별 Update |
| 피해 이벤트 | 사망 여부 → 실제 피해 누적 → Flee → Chase HitReaction/기억·총성 판단 |
| Sight 이벤트 | 방어 유지 / BreachDoor 유지 → 그 외 Chase |
| Passive Update | 시각 기억 → 혈흔 → 기본 상태 동작 |
| Chase Update | 기억 유효성 → 생존/스태미나 → 안 보이면 위치 기억 → 보이면 문 장애 → 공격 가능 → 직접 추적 → 지그재그 → 일반 추적 |
| 전투 단서 | 시각 기억을 덮어쓰지 않음; 방어·특수 상태 보호. 근처 충돌음은 별도 분기를 통해 예외적으로 행동 변경 |
| 회피/문 파괴/방어 완료 | 확인된 시각 기억 → 상황별 단서/이전 상태 → 평상시 |

## 6. 이동·전투·회복의 수학적 모델

### 6.1 경로 이동 계층

| Controller 함수 | 목표 종류 | 구현 특징 |
|---|---|---|
| MoveToTarget | Actor | FAIMoveRequest, 완전 경로, 캐싱. 실패/정체 시 투영된 위치 fallback |
| MoveToLocationPoint | FVector | 엔진 GoalLocation 투영, 위치 이동 |
| MoveToLocationPoint_Upgrade | FVector | 수직 GroundTrace → NavMesh 투영 → 완전 경로 요청. 300cm 위에서 찾지 못하면(낮은 천장) 목표 높이에서 다시 Trace. 투영 실패 시 새 경로 요청 없음 |
| MoveToCombatDodgeLocation | FVector | 미리 투영한 지그재그 waypoint, 부분 경로 금지 |
| MoveToDoorBreachPosition | FVector | 미리 투영한 문 접근점 또는 ControlPanel 앞 지점, 부분 경로 금지, 도착 판정에 캡슐 반지름을 더하지 않음 |
| StopAIMovement | 없음 | Chase 캐시 제거 후 StopMovement |

Actor 목표 경로는 UE PathFollowing이 움직이는 Actor를 추적한다. 매 Tick 다시 MoveTo하면 기존 경로를 덮어쓰기 때문에 Controller는 대상, RequestID, 마지막 요청/진행 시각, 목표 도착 상태를 보존한다.

기본 추적 요청 간격 0.65초, 진행 판단 10cm, 정체 시간 2.25초. 기본 acceptance 75cm. 완전 경로를 요청하다가 실패/정체 시 GoalLocation을 NavMesh 위에 투영하여 다시 시도한다(투영 범위 250,250,400). `OnMoveCompleted`에서 해당 요청 ID에 대한 성공/실패를 기록하고 실패하면 fallback 선호를 설정한다.

### 6.2 이동 속도

```text
Vdesired = Vbase(CurrentState) × StateMovementSpeedScale
                              × RuntimeMovementSpeedMultiplier
                              × ChaseHitSpeedMultiplier
```

- 각각 기본 1의 설정/런타임 배율. Vbase는 §4.1 참조.
- 실제 지그재그 MoveTo가 수락되고 활성일 때만 CombatDodgeMovementSpeed(520) 적용.
- 일반 모드(480)와 지그재그 모드는 동일 Chase Enum을 유지한다.
- 상태별 속도 옵션 false이면 초기 CharacterMovement 속도를 복원하고 상태/런타임 배율은 1, Chase 피격 배율만 적용 가능하다.
- MaxWalkSpeed에 직접 적용. 기본 즉시 전환이며, interpolate 옵션으로 FInterpTo(기본 8)를 사용. 정지 상태는 옵션에 따라 즉시 반영한다.
- DeltaTime 기준 보간은 실제 속도 자체가 아니라 최대 걷기 속도의 목표값을 조절한다.

### 6.3 일반 Chase 피격 반응

`TryStartChaseHitReaction`은 Flee가 필요 없는 피해에서, 현재 Chase이고 실제 피해 ≥1, 허용 피해 타입, 쿨다운 0.85초가 지난 경우 적용한다. 기본 Bullet/Melee true, Explosion false. 현재 프로젝트의 일부 Projectile Melee 분류와 호환되도록 설정되어 있다.

| 경과 시간 | 속도 배율 | 기본 Chase 480 기준 |
|---|---:|---:|
| 0 ~ 0.10 | 0.10 | 48 |
| 0.10 ~ 0.35 | 0.50 | 240 |
| 0.35 ~ 0.75 | 0.5 → 1.0 | 240 → 480 |
| 0.75 이후 | 1.0 | 480 |

회복 단계에서 정규화 시간 a = clamp((t-0.35)/0.4,0,1), smoothstep = a²(3−2a), m = 0.5 + 0.5 × smoothstep. StopMovementKeepPathing 옵션으로 순간 속도를 끊되 현재 MoveTo 경로는 유지한다. 실제 지그재그가 시작되면 실행 중인 피격 반응도 즉시 해제한다.

### 6.4 Combat Zigzag (Chase 내부)

- 활성 조건: 옵션 true + 현재 시야/Target 있음 + 비방어 + 직접 추적 우선 거리 바깥 + 최근 CombatThreat(2.8초 내).
- 전진 벡터 및 XY 평면의 수직벡터로 좌우 waypoint 후보를 생성한다(한쪽 3폭씩 최대 6개). NavMesh 투영 및 완전 경로 여부를 확인하고, 전진 진행·선호 방향·최근 위험·이동 거리 등을 평가하여 점수가 최대인 waypoint를 선택한다.
- 순수 좌우 반복이 아니라 플레이어 방향으로 접근하는 이동이다. 단, 위험이 매우 가까울 때에는 일시적으로 거리를 벌리는 후보도 허용.
- waypoint 도달, 목표 이동, 측면 교대, 경로 나이 또는 긴급 갱신 조건으로 다시 탐색한다. 최소 0.35초, 최대 경로 갱신 간격 1.15초, 측면 교대 0.95초, 목표 이동 threshold 420, 도달 허용 95.
- 경로 요청 수락 시 일반 MoveToActor를 호출하지 않는다. 후보가 없거나 위협이 만료되면 일반 Chase로 되돌아간다.
- 단순 피격 자체가 반드시 지그재그를 시작하는 것은 아니다. 같은 가시 타깃의 소음, 근처 충돌 이벤트, 시야 재발견 시 최근 충돌 등이 CombatThreat를 등록한다.

### 6.5 은신점 및 회복

`FindHideLocation_Upgrade`는 기본 반경 배열 [600, 1000, 1500]과 각 12방향, 홀수 링 각도 오프셋으로 주변 36개의 원형 후보를 생성한다. 후보를 NavMesh로 투영하고 ThreatActor로부터 최소 이격(200), Visibility Trace 차단을 만족해야 한다. 점수:

```text
Score = Distance2D(Candidate, Threat) - 0.25 × Distance2D(Candidate, Enemy)
```

최고 점수 후보 채택. 투영은 가능하지만 실제 완전 경로 검사는 이 함수에 없는 점과 fallback에 유의해야 한다. 은신 여부 검사에서는 위협의 눈 위치에서 후보점+80까지 LineTrace하고 Observer/Enemy는 무시한다. 위협의 FOV를 직접 검사하지 않으므로 코드상 은신은 주로 **기하학적 가림 여부**다.

피해 누적은 첫 피해에 시작하는 고정 길이 윈도우 방식이다(슬라이딩 윈도우가 아님). 윈도우가 경과하면 다음 피해에서 이전 누적을 0으로 리셋한다.

```text
ShouldFlee = (HP / MaxHP <= 0.30) OR (AccumulatedBurstDamage >= 35)
RecoveryHealthCap = max(MaxHP × 0.65, HP_at_BeginFlee)
HealAmount = min(8 × DeltaTime, RecoveryHealthCap - HP)
```

예: MaxHP=100, 피해 후 25이면 목표 65, 완전히 가려진 상태에서 Hide 3초 후 Recover에 진입한다. 기본 최대 은신 시간 8초는 Recover 진입 시각이 아니라 HideStartTime부터 계산되므로 최대 약 5초의 회복 기회가 있다.

### 6.6 조준 회피 (2026-12-30 추가)

총소리나 착탄이 없어도, 플레이어가 총으로 조준하는 것을 보면 옆으로 피한다. State가 아니라 현재 State를 잠시 멈추는 단계이며, `TickComponent`에서 섬광·불길·가스·플레어 반응 다음, `UpdateState` 앞에서 실행된다.

- 판정: 카메라 정면 선과 캡슐 중심축의 거리가 캡슐 반지름 + 50cm 이하이고, 3~30m이며, 시야가 확인되고 막힌 것이 없음.
- 누적: n ← max(0, n ± Δt / T). T는 정조준 0.25초, 일반 조준 0.5초. n이 1이 되면 회피한다.
- 이동: 조준선의 수직 방향 기준 0도, ±30도로 200·300·400cm 후보 18곳. 플레이어에게 가려지는 곳을 먼저 고른다. 속도 800, 최대 1.2초.
- 끝나면 `ResumeStateAfterPause`로 하던 State의 이동을 다시 요청하고, 2초 동안 다시 피하지 않는다.
- Attack·방어 상태·Dead·EvadeImpact·BreachDoor, 지그재그 이동 중, 공격 범위 안에서는 피하지 않는다.
- 전체 규칙과 설정은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.27에 있다.

### 6.7 신체 부위별 피격 반응 (2026-12-31 추가)

§6.3의 Chase 피격 감속과 별개로, 총알이 맞은 부위에 따라 반응한다. 캡슐에 맞은 총알은 경로를 몸 안쪽까지 이어 뼈를 찾는다(`AEnemyBase::FindHitBone`).

- 3초 안에 같은 부위에 맞은 발수 n으로 센다. 머리 2, 몸통 8, 팔 5, 다리 5가 되면 큰 반응이 나오고, 같은 부위는 6초 동안 다시 나오지 않는다.
- 비틀거림(머리 0.5초, 몸통 0.4초, 다리 0.7초)은 State가 아니라 현재 State를 잠시 멈추는 단계다. `TickComponent`에서 섬광·불길·가스 반응 다음, 플레어·조준 회피 앞에서 실행된다.
- 속도 배율 = Chase 피격 배율 × 다리 배율. 다리 배율은 한 발 뒤 1초 동안 0.8, 큰 반응 뒤 0.6.
- 공격 간격 = `AttackCooldown` × 1.5 (팔의 큰 반응 뒤 4초). 플레이어 공격과 문 부수기에 모두 적용된다.
- 방어 상태(Flee, Hide, Recover)에서는 비틀거리지 않고 다리 감속만 적용된다.
- 헤드샷 추가 피해도 같은 부위 판정을 쓴다.
- 전체 규칙과 설정은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.28에 있다.

## 7. DataTable과 설정

### 7.1 에디터 자산과 우선순위

- `Content/BORANAGA/DataTables/DT_EnemyStateMachine.uasset` → FEnemyStateMachineSettings Row Struct.
- `Content/BORANAGA/DataTables/DT_EnemyAIController.uasset` → FEnemyAIControllerSettings Row Struct.
- `StateMachineSettingsRow`는 Enemy의 StateMachineComponent에서 설정. `AIControllerSettingsRow`는 Controller에서 설정.
- BeginPlay 및 명시적 Reload 함수가 Row 타입/이름/존재를 검증해 설정값을 복사한다. 미할당/유효하지 않은 경우 기존 C++/Blueprint 기본값을 보존한다.
- StateMachine Reload는 런타임 상태나 타이머를 복제/재시작하지 않는다. 이동 속도는 적용하고 PatrolPoint 태그를 다시 해석한다. Controller Reload는 감지 설정을 갱신하고 관찰 타이머도 재스케줄한다.
- HP/Stamina의 설정은 관련 CharacterComponentSettingsSource 및 각 컴포넌트의 자체 설정 경로를 따르며 FSM Row 내 값은 비용과 회복·도주 판단용이다.
- 아래 기본값과 실제 Blueprint/DataTable Row 값은 다를 수 있다. 에디터에서 각 BP에 배정된 Row를 확인한다.

### 7.2 주요 파라미터 요약

| 그룹 | 파라미터 | 기본값 |
|---|---|---|
| 시야 기억 | TargetMemoryDuration | 3 |
| 기억 이동 | PlayerMemoryMoveRequestInterval / RetargetDistance / AcceptanceRadius | 0.85 / 150 / 110 |
| Idle | IdleToPatrolTime, IdleLookWaitTimeMin/Max | 4, 0.8/1.8 |
| Patrol | PatrolWaitTime / PatrolAcceptanceRadius / PatrolRoamRadius | 1.5 / 100 / 1500 |
| 추적·공격 비용 | ChaseStaminaCostPerSecond / AttackStaminaCost | 5 / 20 |
| 공격 (EnemyBase) | AttackRange / AttackDamage / AttackCooldown | 200 / 10 / 1.5 |
| Investigate | AcceptanceRadius / WaitTime / MaximumTravelTime | 100 / 2 / 12 |
| 일반 감지 | SightRadius / LoseSightRadius / HearingRange | 2000 / 5000 / 3500 |
| 빛 감지 | LightObservationInterval / Source·PatchDetectionRange / HalfFOV | 0.3 / 2400 / 100° |
| 빛 기억 | LightCueMemoryDuration / LightCueRetargetInterval | 7 / 1 |
| 혈흔 | BloodDetectionRadius / LinkRadius / MaximumTrackableBloodAge | 700 / 1200 / 25 |
| 혈흔 탐색 | BloodSearchInterval / TrailLostWaitTime / TrackAcceptanceRadius | 0.5 / 2 / 150 |
| 전투 소리 | CombatHearingRange / OccludedSoundMultiplier / MinimumAudibility | 3500 / 0.55 / 0.06 |
| 총성 기억 | GunshotMemoryDuration / EstimateError Min·Max | 10 / 120·800 |
| 위험 회피 | ImpactReactionRadius / ImpactSafeDistance / ImpactEvadeMaximumTime | 1500 / 1650 / 6 |
| 지그재그 | DirectChaseOverrideDistance / CombatDodgeThreatMemory / HazardRadius | 600 / 2.8 / 620 |
| 조준 회피 (컴포넌트) | AimDodgeSightsNoticeTime / HipNoticeTime / Cooldown / MovementSpeed | 0.25 / 0.5 / 2 / 800 |
| 부위별 피격 반응 | `HitReaction`(컴포넌트 설정) | 머리 2발, 몸통 8발, 팔 5발, 다리 5발. 간격 6초. 전체 목록은 EnemyAI_Design §12.28 |
| 캐비닛 수색 | `Cabinet`: PullChance / ListenTime / RecheckTime | 0.7 / 1 / 60. 전체 목록은 EnemyAI_Design §12.40 |
| 공격 모션 | `AttackMotion`: WindupTime / TrackingPortion / HitTolerance / LungeDistance | 0.5 / 0.7 / 40 / 130. 전체 목록은 EnemyAI_Design §12.42 |
| 장치 조작 | `Machines`(전략 설정): MinimumScore / EnemyCooldown / TurnOffCooldown / PlayerRestoredProtection | 0.25 / 60 / 180 / 120. 발전기와 온도 유지장치의 패널을 `InteractEnvironment` State에서 누른다. 전체 목록은 EnemyAI_Design §12.44 |
| 문 파괴 | DoorBreachDetectionRadius / DetourRatio / MaximumDuration / FailureCooldown | 750 / 1.85 / 12 / 5 |
| 문 열기 | bEnableDoorOpen / DoorOpenTriggerDistance / Reach / PressDelay / MaximumDuration / FailureCooldown | true / 350 / 150 / 0.4 / 8 / 10 |
| 방어 | FleeHealthThresholdPercent / BurstDamageThreshold / BurstDamageWindow | 0.3 / 35 / 1.5 |
| 도주 제한 | MaximumFleeTime / FleeStuckTime / FleeRetryCooldown | 12 / 1 / 6 |
| 회복 | MinimumHideTime / MaximumHideTime / RecoveryHealthPerSecond / RecoveryHealthCapPercent | 3 / 8 / 8 / 0.65 |
| 경로 | ChaseMoveAcceptanceRadius / RetryInterval / StuckTime / ProgressThreshold | 75 / 0.65 / 2.25 / 10 |

전체 설정 목록의 단일 기준은 `EnemyStateMachineSettings.h`, `EnemyAIControllerSettings.h`이며 위 표는 동작 이해와 실험에 필요한 주요 설정을 추린 것이다.

## 8. 외부 시스템 연동

| 시스템 | 연결 지점 / 작동 |
|---|---|
| Health | EnemyBase::ReceiveDamage → Health.ApplyDamage의 실제 피해 → 살아 있을 경우 NotifyDamageReceived. Critical은 기본 2배. 사망은 OnDeath delegate 및 Tick 검사 |
| Stamina | Chase 매 프레임 소모, Attack/문 공격마다 비용. UStaminaComponent가 자체 Tick/회복 지연 후 회복. Recover 상태의 직접 회복 대상은 HP이지 ST가 아님 |
| DamageableInterface | Enemy의 근접 공격 및 문 공격에 공통 사용. 문 자체의 CanBeDamagedByAI / CanEnemyBreachDoor 정책이 선행 |
| BloodTrail | Health에서 출혈 시작 조건을 평가하고 BloodTrailComponent가 혈흔을 생성. Enemy는 활성 ABloodStainActor의 Owner 및 SequenceIndex로 플레이어 혈흔만 추적 |
| Animation | EnemyAnimInstance.NativeUpdateAnimation에서 수평 GroundSpeed, IsFalling, bIsDead, FSM 현재 Enum을 읽음. 공격 자세는 `UpdateAttackPose`가 코드로 그린다(§12.42). 문과 장치의 패널을 누르는 손은 `UpdateReachPose`가 뻗는다(§12.44). AttackMontage 실행은 AEnemyBase이며 사다리 공격에만 쓴다. 플레이어가 보이고(`IsTargetCurrentlyVisible`) 몸이 그쪽을 향하면 목과 머리를 플레이어의 얼굴로 돌림(2027-01-01 추가, [EnemyAI_Design.md](EnemyAI_Design.md) §12.39) |
| Audio | SetState → NotifyStateChanged → 상태별 Vocal, 공격 NotifyAttack, 피해 NotifyDamage, Dead NotifyDeath. ChaseStart가 EnterState와 HandleStateAudio 양쪽에 있어 점검 필요 |
| Breathing | `UEnemyBreathingComponent`가 매 0.05초 현재 상태, 속도, 스태미나, 체력을 읽어 숨소리를 재생. Stalk·AmbushWait는 무음, Vocal 재생 중에는 멈춤. FSM에는 영향 없음 ([EnemyBreathing_System.md](EnemyBreathing_System.md)) |
| Footstep | EnemyBase가 발소리 Mesh 지정. FootstepComponent의 Hearing 보고는 일반 소음이며 Enemy 태그 소리는 기본 무시 |
| Weapon/Projectile | Weapon.cpp의 총성 보고와 일반 소리, Projectile.cpp 충돌 보고, ThrowableWeaponProjectile.cpp 충돌/페이로드 보고 |
| Flashlight/장착형 조명 | FlashlightItem 및 WeaponLightAttachmentItem이 EnemyLightSourceSubsystem에 SpotLight 등록/해제 |
| Gas | Controller의 Raw Sight 필터와 직접/간접 빛 차단 계산. 가스 피해가 Enemy.ReceiveDamage 경로에 들어오면 동일 피해 기반 판단을 따름(직접 Health 경로와는 구분). 새 구멍의 분사에 맞으면 GasPipe가 `ApplyGasBurst`를 호출해 당황과 시야 방해를 일으킴 |
| DestructibleDoor | AI 피해 가능, 닫힌 상태/파괴 가능 정책, 표면점 계산, 공격 DamageInterface. 연결된 ControlPanel 목록과 `FindOpenPanel`, 패널이 있을 때의 NavMesh 링크 |
| DoorControlPanel | 시작할 때 문에 자신을 등록. Enemy는 플레이어와 같은 OPEN 버튼을 누른다 |
| Debug | AEnemyBase.Tick의 DrawDebug: 상태명, HP/ST, 기억 위치(자홍), 총성 기억(청록), 회피 충돌점(빨강)/목표(초록), 지그재그 waypoint 및 위험 반경 |

## 9. 잠재 문제 및 개선 방향

아래는 소스의 실제 분기나 호출 관계로부터 발견한 **정적 분석 결과**다. Blueprint 및 런타임 재현을 확인하지 않았으므로 확정된 게임 증상으로 단정하지 않는다. 이번 문서 작업에서 코드는 변경하지 않았다.

| 우선 | 관찰된 위험 | 코드 근거 | 검증/개선 방향 |
|---|---|---|---|
| 높음 | 최초 Idle Enter 누락 | CurrentState 기본 Idle, BeginPlay가 SetState(Idle), 동일 상태 return | 초기 상태 진입 별도 처리. Idle 타이머 및 주변 회전 초기화 확인 |
| 높음 | 완전 사망 처리 미연결 | AEnemyBase::OnDeath는 SetState(Dead)만 호출; Die는 별도 | Blueprint 사망 처리 유무 확인 후 Die 단일 경로 정리. 모든 감지/타이머/충돌/수명 처리 확인 |
| 높음 | Chase 스태미나 부족 시 Patrol↔Chase 반복 | UpdateChase는 소비 불가 시 Patrol, UpdatePatrol은 SP 있으면 즉시 Chase | 스태미나 재개 기준/휴식 전략 필요. 비용 0도 CanConsume가 false인 점 수정 검토 |
| 높음 | 타깃과 시각 기억의 정합성 | BeginFlee는 TargetActor 직접 대입, SetTarget은 바뀐 Actor의 기억을 정리하되 visible 플래그 자체는 초기화하지 않음 | ThreatActor와 시각 Target을 별도 참조로 분리. 다른 Instigator에서 위치 기억 권한이 전달되지 않는지 검증 |
| 중간 | 기억 추적 만료 콜백 | OnTargetMissed의 Timer가 StopChase 호출, StopChase는 먼저 ClearTarget 후 상태 검사, Dead 진입 시 타이머 전체 정리 없음 | 방어/특수 상태 중 위협 참조 소실 여부 확인. 상태별 타이머 소유권 및 Dead 가드 정리 |
| 중간 | EvadeImpact 후 혈흔 복귀 실패 | ExitState(TrackBlood)가 ClearBloodTrail, FinishImpactEvasion은 유효 CurrentBloodStain 요구 | 이어서 추적하려면 중단 컨텍스트 별도 보존 또는 복귀 분기 제거 |
| 해결됨 (2026-12-26) | 은신 위치를 못 찾거나 도달하지 못하면 Flee 장기 고착 | 완전 경로 검사, 정체·시간 제한, 엄폐 실패 종료 추가 (§4.10) | 재검색 한 번에 후보 수만큼 동기 경로 탐색이 생길 수 있음(최대 36회). 여러 Enemy가 동시에 도주할 때 프로파일 필요 |
| 중간 | 많은 Enemy에서 경로/혈흔 탐색 비용 | 혈흔 World actor iterator 반복, Flee·TrackBlood는 위치 MoveTo 반복, 은신 후보마다 투영/Trace, 지그재그 및 문 파괴는 동기식 NavPath | Unreal Insights/AI 디버깅으로 프로파일, 혈흔 공간 인덱스, 이동 재요청 제한, 후보 계산 예산 검토 |
| 일부 해결 (2026-12-26) | 위치 기반 이동과 도착 판정 불일치 | Patrol은 투영 좌표와 발 위치 기준으로 통일(§4.3). Investigate는 바닥 투영 목표와 원래 3D 거리 검사 | Investigate도 동일한 투영 좌표와 acceptance 기준 사용, 수직 차이가 큰 위치 테스트 |
| 해결됨 (2026-12-26) | 초기 Controller 부재 시 Patrol 이동 누락 | UpdatePatrol이 이동 중이 아니면 1초 간격으로 다시 요청 | - |
| 중간 | Idle과 Patrol 빈 순찰점 전환 | Idle timer는 배열 검사 없이 Patrol, Patrol Tick은 비면 Idle | Idle 유지 여부와 순찰점 유효성 조건 개선 |
| 중간 | 조사 중 일반 소음 위치 변경과 대기 | 일반 Hearing은 SetLastHeardLocation만 호출, 전투 단서는 대기 취소·타이머 리셋 | 새 일반 단서의 이동/대기 정책 통일 여부 확인 |
| 중간 | ChaseStart 중복 및 특수 상태 오디오 | EnterState(Chase)와 EnemyAudioComponent::HandleStateAudio(Chase)가 모두 이벤트 호출, EvadeImpact/BreachDoor 전용 핸들러 없음 | 오디오 내부 쿨다운 여부 확인, 전용 상태 오디오와 기존 ambient 정리 정의 |
| 해결 | 공격 애니메이션과 실제 피해 프레임 불일치 | 2027-01-01 공격 모션 구현. 손이 닿는 시점에 거리, 각도, 벽을 다시 확인하고 피해를 준다 | 사다리 공격은 아직 즉시 피해다 |
| 낮음 | 오해하기 쉬운 레거시 함수/변수 | CanSeeTarget()은 HasTarget()만 반환; OnDamagedBy는 즉시 Chase(현재 ReceiveDamage에서는 주석); FleeSearchRadius는 구형 탐색 함수에서만, LightCueMinimumMoveDistance는 로드되나 사용 없음 | 호출부와 실제 권한 정책 확인, 제거/명명 개선, DataTable 미사용 필드 정리 |
| 낮음 | 최대 은신 시간의 의미 | Hide에서는 최소 시간만 검사, Recover에서만 최대 경과 확인 | 최대 제한을 전체 방어에 적용할 요구인지 검토 |
| 낮음 | BP와 C++ 상태 권한 | SetState 허용 전환/사망 불변식 검사 없음 | 의도적 강제 전환 API와 일반 요청 API 구분, 상태 전환 로그/사유 도입 |

**핵심 권장 방향**: 현재 FSM은 상태 판단과 행동 실행을 한 컴포넌트가 관리해 이해하기 쉽지만 함수 규모가 커져, 새로운 상태를 추가하면 이벤트 콜백·Enter/Exit·Update·표시·데이터 설정을 동시에 고려해야 한다. 향후 `RequestStateTransition(NewState, Reason)` 같은 공통 전환 요청 API, 타깃/단서 정보의 분리, 상태별 컨텍스트 구조화가 유용하다. 지금의 12개 상태를 무조건 각각 클래스로 옮길 필요는 없으며 테스트 가능한 규칙 분리부터 시작하는 것이 적합하다.

## 10. 검증 시나리오

PIE에서는 실제 Row 값을 확인한 뒤 Enemy 위 디버그 상태 표시, HP/ST 및 NavMesh(P 키), AI 경로, 선형 Trace/위험 위치를 함께 관찰한다. 아래 기대 결과는 C++ 기본 설정을 전제로 한 테스트 기준이다.

| 번호 | 테스트 | 기대 상태/관찰 |
|---|---|---|
| 1 | 순찰점 2개 이상 설정 | Patrol, 도착 후 1.5초 대기, 순환 |
| 1-1 | 순찰점이 모두 ControlPanel로 열 수 없는 닫힌 문 너머에 있음 | 방 안을 배회하고, 문이 열리면 순찰점으로 이동 |
| 1-2 | ControlPanel이 있는 닫힌 문 너머의 순찰점 | 패널로 문을 열고 순찰점으로 이동 |
| 2 | 순찰점 없음 및 첫 스폰 | Idle 진입 타이머/주변 회전이 실제로 실행되는지 확인(초기 동일 상태 문제) |
| 3 | 시야 범위 안 가시 플레이어 | Chase → 공격 범위에서 Attack |
| 4 | Chase 중 벽 뒤로 이탈 | 약 3초 마지막 위치만 추적. 실제 Player 좌표를 계속 따라가지 않는지 확인 |
| 5 | 기억 만료 전 재발견 | Chase 유지, 새 시야 기억 복원 |
| 6 | 시야 차단 상태에서 발소리·재장전·총성 | Investigate, visible=false, 총성은 추정 좌표 |
| 7 | 빛만 보임(발광원 또는 밝은 벽) | Investigate, 실시간 플레이어 Actor 추적으로 전환하지 않음 |
| 8 | 시야 경로에 가스 농도 증가/감소 | 차단 → 기억 Chase, 가스 감소 후 Raw Sight가 아직 유효하면 회복 |
| 8-1 | Chase 중인 Enemy 옆의 GasPipe를 쏴 분사에 맞힘 | 0.5초 멈춤 → 분사 밖으로 물러남 → 1.5초 뒤 행동 재개, 3초 뒤 시야 회복. 8초 안에 다시 맞히면 당황하지 않음 |
| 9 | Chase 중 충분히 먼 가시 타깃의 전투 소음 | 조건 충족 시 지그재그 waypoint 및 520 속도 |
| 9-1 | 멀리서 Enemy를 보며 쏘지 않고 조준만 유지 | 정조준 0.25초, 일반 조준 0.5초 뒤 옆으로 2~4m 회피 후 행동 재개. 끝난 뒤 2초 동안 다시 피하지 않음. 등 뒤에서 조준하면 반응 없음 |
| 9-2 | 같은 부위를 이어서 사격 | 머리 2발, 몸통 8발, 다리 5발에 비틀거림. 팔 5발 뒤 4초 동안 공격이 느려지고, 다리 5발 뒤 5초 동안 절뚝거림. Flee 중에는 비틀거리지 않음 |
| 10 | 현재 가시 타깃이 600 이내로 진입 | 직접 Chase 또는 Attack 우선 |
| 11 | 시야 미확인 상태에서 가까운 충돌음 | EvadeImpact → 조건에 따라 Investigate/평상시 |
| 12 | 정상 Chase 상태에서 소량 허용 피해 | 순간 속도 감소 및 0.75초 내 복귀, 기존 경로 유지 |
| 13 | 실제 지그재그 중 소량 피격 | 지그재그 피격 속도 반응 면제 여부 확인 |
| 14 | 유효하고 오래되지 않은 Player 혈흔 연속 배치 | TrackBlood, 이후 혈흔 Sequence 증가 |
| 15 | TrackBlood 중 가까운 충돌 후 회피 | 기존 혈흔 컨텍스트가 유지되는지 확인(Exit 정리 문제) |
| 16 | 비상 잠금된 문(내구도 50% 이하) + 확인된 목표 + 우회 불가 | BreachDoor → 문 공격 → 조건별 복귀 |
| 16-1 | ControlPanel이 있는 닫힌 문 + 확인된 목표 | Chase를 유지한 채 패널로 열고 추적 재개. BreachDoor로 가지 않음 |
| 17 | 일반 발소리만으로 문 뒤 조사 | 문 파괴는 하지 않음. ControlPanel이 있으면 열고 조사 |
| 17-1 | 지친 채 캐비닛에 숨고 4m 안에 Enemy가 있음 | CabinetSearch. 천천히 다가와 1초 멈춘 뒤 문을 연다. 70%는 끌어낸 뒤, 30%는 바로 공격 |
| 17-2 | 캐비닛 앞에서 끊기는 혈흔 | TrackBlood → 90%로 CabinetSearch. 비어 있으면 문을 열어 두고 떠나며 60초 동안 다시 열지 않음 |
| 18 | 피해 후 HP 30% 이하 또는 1.5초 누적 35 이상 | Flee → Hide → Recover, 회복 한도 검사 |
| 18-1 | 문이 닫힌 방에서 도주 (방 안에 엄폐 없음) | ControlPanel로 문을 열고 나가 Hide. 열 수 없는 문이면 Flee에 멈춰 있지 않고 Chase 또는 이전 상태로 복귀 |
| 19 | Hide/Recover 중 가림 제거 | Flee 재진입. 시야 인식 자체로 Chase가 되지 않는지 확인 |
| 20 | Chase/Attack 스태미나 부족, 비용 0 | 상태 반복 및 회복 가능 여부 점검 |
| 21 | Enemy 사망 | Dead, 이동/상태 Tick 정지. 감지/충돌/Ragdoll/LifeSpan 실제 연결도 별도 검사 |
| 22 | Enemy 다수 + 혈흔/문/지그재그 | GameThread 및 동기 경로 계산 프로파일 측정 |

## 11. 관련 소스 색인

경로는 Docs 폴더 기준 상대 링크이며 아래 번호는 분석 당시 소스의 범위다. 추후 수정되면 줄번호가 변경될 수 있다.

| 파일 | 분석 위치 |
|---|---|
| [EnemyStateMachineComponent.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp) | 28–241 DT/순찰 태그, 243–325 초기화/Tick, 331–608 이동/피격, 615–702 Idle, 722–1021 기억/감지, 1023–1332 FSM 생명주기, 1334–1407 Passive, 1413–1695 문 파괴, 1697–2048 Chase/Attack/방어 상태, 2050–2501 은신/복귀, 2503–2807 Task/조사/피해, 2853–3169 청각/충돌, 3171–3366 회피, 3373–3620 지그재그, 3622–3727 디버그, 3728–3978 혈흔 |
| [EnemyStateMachineComponent_Cabinet.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Cabinet.cpp) / [EnemyCabinetSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyCabinetSettings.h) | 캐비닛 의심, 문 열기, 공격과 끌어내기, 설정 |
| [EnemyStateMachineComponent_Attack.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Attack.cpp) / [EnemyAttackSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAttackSettings.h) | 공격 모션의 진행, 내딛기 판단, 명중 판정, 취소, 설정 |
| [EnemyStateMachineComponent.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h) | 상태·메모리·설정·메서드 선언 |
| [EnemyStateType.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateType.h) | 상태 12개 및 Enum 정의 |
| [EnemyStateMachineSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineSettings.h) | StateMachine Row 설정 전체 |
| [EnemyBaseAIController.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp) | 26–189 초기화, 191–383 시야/가스/청각, 385–727 NavMesh, 733–980 빛 관찰 |
| [EnemyBaseAIController.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyBaseAIController.h) | Controller 변수, 가스 히스테리시스, API |
| [EnemyAIControllerSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyAIControllerSettings.h) | 감지/경로 Row 설정 |
| [EnemyBase.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyBase.cpp) / [EnemyBase.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyBase.h) | Enemy 컴포넌트, 피해/공격/사망 |
| [EnemyMonsterA.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyMonsterA.cpp) | 기본 Enemy 상속 |
| [EnemyPatrolPoint.h](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyPatrolPoint.h) | 순찰점 |
| [EnemyCombatNoiseLibrary.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyCombatNoiseLibrary.cpp) | 게임 전투 소음 보고 |
| [EnemyCombatNoiseSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyCombatNoiseSubsystem.cpp) | 전투 소음 메타데이터 레지스트리 |
| [EnemyLightSourceSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyLightSourceSubsystem.cpp) | 활성 플레이어 조명 목록 |
| [HealthComponent.cpp](../Source/FPS_BoranagaJin/Private/Characters/HealthComponent.cpp) / [StaminaComponent.cpp](../Source/FPS_BoranagaJin/Private/Characters/StaminaComponent.cpp) | 실제 피해량, 사망 이벤트, 회복 및 소비 |
| [BloodTrailComponent.cpp](../Source/FPS_BoranagaJin/Private/Characters/BloodTrailComponent.cpp) / [BloodStainActor.h](../Source/FPS_BoranagaJin/Public/Characters/BloodStainActor.h) | 혈흔 정보 |
| [EnemyAnimInstance.cpp](../Source/FPS_BoranagaJin/Private/Animations/EnemyAnimInstance.cpp) | 애니메이션 상태 데이터 동기화, 피격·특수 이동 자세, 플레이어를 쳐다보는 머리 회전, 캐비닛 문과 플레이어를 잡는 손 |
| [EnemyAudioComponent.cpp](../Source/FPS_BoranagaJin/Private/SoundSystem/EnemyAudioComponent.cpp) | 상태/피해/공격/사망 오디오 |
| [EnemyBreathingComponent.cpp](../Source/FPS_BoranagaJin/Private/SoundSystem/EnemyBreathingComponent.cpp) | 숨소리: 상태별 부하, 박자, 재생 |
| [FootstepComponent.cpp](../Source/FPS_BoranagaJin/Private/SoundSystem/FootstepComponent.cpp) | 일반 Hearing 발소리 보고 |
| [Weapon.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/Weapon.cpp) | 1953, 1980 주변 소음 보고 |
| [Projectile.cpp](../Source/FPS_BoranagaJin/Private/Items/Projectile/Projectile.cpp) | 충돌음 보고 |
| [DestructibleDoor.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleDoor.cpp) | AI 문 장애물/피해 처리, ControlPanel 등록과 NavMesh 링크 생성 |
| [DestructibleContainer.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleContainer.cpp) | 보관 박스와 사물함 여닫는 소음 보고(`ReportLidNoise`) |
| [EnemyStateMachineComponent_Door.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Door.cpp) | ControlPanel로 문 열기 |
| [DoorNavLinkComponent.cpp](../Source/FPS_BoranagaJin/Private/Objects/DoorNavLinkComponent.cpp) | 닫힌 문의 NavMesh 링크와 통과 허용 판단 |
| [EnemyStateMachineComponent_Gas.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Gas.cpp) | 가스 분사에 당황, 시야 방해, 물러날 곳 찾기 |
| [EnemyStateMachineComponent_AimDodge.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_AimDodge.cpp) | 조준 감지와 옆으로 피하는 이동 |
| [EnemyStateMachineComponent_HitReaction.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_HitReaction.cpp) | 부위별 피격 반응 |
| [EnemyStateMachineComponent_Traversal.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Traversal.cpp) | 사다리 앞에서 기다리기, 추격 방식, 매달린 동안의 전환 보류와 재개 |
| [EnemyTraversalComponent.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyTraversalComponent.cpp) | 사다리, 벽 넘기, 점프의 진행, 막힘, 추락 |
| [EnemyCrouch.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyCrouch.cpp) | 낮은 천장 앞에서 웅크리고 일어서기 |
| [EnemySurfacePlan.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemySurfacePlan.cpp) | 벽을 오르내리는 길, 벽에서의 캡슐과 메시, `ai.Enemy.ClimbWall` |
| [EnemyStateMachineComponent_Passage.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Passage.cpp) | 환풍구를 쓸 수 있는 State, 안에서의 공격, 통로에 숨은 플레이어 추격 |
| [EnemyCrawlPlan.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyCrawlPlan.cpp) | 환풍구를 지나는 길, 뒤로 기어 나오기, 안에서의 피격과 당황 |
| [EnemyCrawlPassage.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyCrawlPassage.cpp) | 환풍구 통로(맵에 놓는 액터) |
| [EnemyStateMachineComponent_Ceiling.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Ceiling.cpp) | 천장 매복, 은밀한 이동, 추격 중 천장의 시작 조건, 떨어지기 전 신호(`AnnounceDrop`), 떨어져서 추격으로 이어지기 |
| [EnemyFreeCrawlPlan.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyFreeCrawlPlan.cpp), [EnemySurfaceGraphSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemySurfaceGraphSubsystem.cpp) | `FreeCrawl`: 방마다 벽과 천장의 그래프, 그 위에서 길 찾기, 추격 중 길 바꾸기 |
| [EnemyCeilingPlan.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyCeilingPlan.cpp) | 천장 길 찾기, 떨어질 곳, `ai.Enemy.ClimbCeiling` |
| [EnemyTraversalLink.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Traversal/EnemyTraversalLink.cpp) | 벽 넘기와 점프 자리(맵에 놓는 액터) |
| [GasSystemSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasSystemSubsystem.cpp) | 시야 광학 차단 |

---

### 결론

현재 Enemy AI의 핵심은 **확인한 플레이어의 위치로 추적하고, 확인하지 못한 위치는 조사하며, 위험과 체력 상태에 따라 이동 방식·상태를 변경한다**는 정보 권한 기반 FSM이다. 시야 기억, 소리·빛 단서, 혈흔, 피격/회피의 데이터를 구분하는 구조가 중요한 특징이다. 다만 상태 진입/복귀 시 컨텍스트 정리, 스태미나와 사망 처리 연결, 경로 요청 빈도 등은 다음 개발 단계에서 우선 검증할 가치가 있다.
