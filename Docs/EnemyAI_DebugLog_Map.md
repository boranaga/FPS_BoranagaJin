# Enemy AI 로그·디버그 코드 위치

| 항목 | 내용 |
| --- | --- |
| 작성일 | 2026-12-26 |
| 기준 | `Boranaga` 브랜치 be44cc2 + 커밋 전 변경(Patrol 정지 수정, 정보 패널과 N·M 토글) |
| 범위 | `Characters/Enemies` 아래 C++ 전체와, Enemy가 함께 쓰는 컴포넌트. 블루프린트 내부의 Print String 등은 확인하지 않았다 |
| 관련 문서 | [EnemyAI_Design.md](EnemyAI_Design.md) §11.1, [EnemyStateMachine_Analysis.md](EnemyStateMachine_Analysis.md) |

줄 번호는 위 기준 시점의 값이다. 코드가 바뀌어 어긋나면 함수 이름이나 로그 문구로 검색한다.

## 1. 켜고 끄는 방법

### 1.0 단축키

게임 중 플레이어가 누른다. 게임을 시작할 때는 둘 다 켜져 있고, Shipping 빌드에는 포함되지 않는다.

| 키 | 켜고 끄는 것 | 콘솔 변수 | 키 연결 |
| --- | --- | --- | --- |
| N | 화면 왼쪽 중간의 전략·상태 패널(§3.0) | `ai.Enemy.InfoPanel` | [FPSPlayerController.cpp:155](../Source/FPS_BoranagaJin/Private/Characters/Player/FPSPlayerController.cpp#L155) |
| M | Enemy가 월드에 그리는 디버그 표시 전체(§3.1~3.3) | `ai.Enemy.DrawOverhead` | [FPSPlayerController.cpp:156](../Source/FPS_BoranagaJin/Private/Characters/Player/FPSPlayerController.cpp#L156) |

M은 전체 스위치다(2027-01-02 변경). 끄면 아래의 콘솔 변수나 설정 플래그를 켜 두었어도 아무것도 그리지 않는다. 켜면 머리 위 글자, 은신처 검색, 총성 위치, 착탄 회피 표시가 나오고, 나머지는 각자의 콘솔 변수나 플래그를 켠 것만 나온다. N의 정보 패널과 로그에는 영향이 없다.

새로 디버그 그리기를 넣을 때는 `EnemyAIConsole::ShouldDrawOverhead()`나 그 아래의 `ShouldDraw...` 함수를 조건으로 쓴다. 테스트 `FPS.EnemyAI.DebugDraw.Toggle`이 M 키 동작을 확인한다.

M으로 끄면 이미 그려져 있던 구와 선도 바로 지워진다. 이때 다른 시스템이 시간을 정해 그린 디버그 선도 함께 지워진다. `BP_Weapon_3`의 스킬 전환(`IA_SkillToggle`)도 M 키라서, 그 무기를 들고 누르면 둘 다 동작한다.

### 1.1 콘솔 변수

PIE 콘솔(`~`)에서 `ai.Enemy.Debug 1`처럼 입력한다. 모든 Enemy에 적용된다.

| 콘솔 변수 | 기본값 | 하는 일 | 등록 | 사용 위치 |
| --- | --- | --- | --- | --- |
| `ai.Enemy.StrategicAI` | 1 | 0이면 모든 Enemy가 기존 FSM만 사용한다. 출력이 아니라 동작을 바꾼다 | [EnemyAITypes.cpp:9](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L9) | `IsStrategicAIAllowed()` |
| `ai.Enemy.LogTransitions` | 0 | 상태 전환 요청을 이유, 우선순위, 거부 여부와 함께 기록 | [EnemyAITypes.cpp:14](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L14) | [EnemyStateMachineComponent.cpp:1112](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1112) |
| `ai.Enemy.LogDecisions` | 0 | 전략 결정, 에피소드, 계획 종료를 기록 | [EnemyAITypes.cpp:19](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L19) | [EnemyDecisionComponent.cpp:944](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L944), [EnemyDecisionComponent.cpp:1002](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L1002), [EnemyStateMachineComponent_Strategic.cpp:404](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Strategic.cpp#L404) |
| `ai.Enemy.Debug` | 0 | 머리 위에 전략, 계획 번호, 상위 점수 표시 | [EnemyAITypes.cpp:24](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L24) | [EnemyDecisionComponent.cpp:1013](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L1013) |
| `ai.Enemy.DrawMemory` | 0 | 단서 기억과 방별 추정 확률 표시 | [EnemyAITypes.cpp:29](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L29) | [EnemyMemoryComponent.cpp:88](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L88) |
| `ai.Enemy.DrawRoomGraph` | 0 | 방 그래프와 방 사이 연결 표시 | [EnemyAITypes.cpp:34](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L34) | [EnemyTacticalSubsystem.cpp:429](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L429) |
| `ai.Enemy.DrawTacticalPoints` | 0 | 전술 지점과 예약 상태 표시 | [EnemyAITypes.cpp:39](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L39) | [EnemyTacticalSubsystem.cpp:448](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L448) |
| `ai.Enemy.InfoPanel` | 1 | 전략·상태 패널 표시(N) | [EnemyAITypes.cpp:44](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L44) | [EnemyDebugPanelSubsystem.cpp:116](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Debug/EnemyDebugPanelSubsystem.cpp#L116) |
| `ai.Enemy.DrawOverhead` | 1 | 전체 스위치(M). 0이면 이 표의 다른 `Draw` 변수와 `ai.Enemy.Debug`도 그리지 않는다 | [EnemyAITypes.cpp:49](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L49) | [EnemyStateMachineComponent.cpp:2446](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2446) |

값을 읽는 함수는 `EnemyAIConsole` 네임스페이스에 모여 있다(선언 [EnemyAITypes.h:97](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L97)부터, 구현 [EnemyAITypes.cpp:78](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L78)부터).

### 1.2 설정 플래그

DataTable 행이나 블루프린트 기본값으로 켠다. DataTable 행이 지정돼 있으면 행의 값이 우선한다. 아래 기본값은 C++ 기본값이며, 실제 DataTable 행의 값은 확인하지 않았다.

| 플래그 | C++ 기본값 | 하는 일 | 컴포넌트 선언 | DataTable 필드 | 사용 위치 |
| --- | --- | --- | --- | --- | --- |
| `bLogChaseHitReaction` | false | 추격 중 피격 반응 로그 | [EnemyStateMachineComponent.h:170](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h#L170) | [EnemyStateMachineSettings.h:382](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineSettings.h#L382) | [EnemyStateMachineComponent.cpp:574](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L574), [EnemyStateMachineComponent.cpp:628](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L628) |
| `bDrawDoorBreachDebug` | false | 문 부수기 목표 표시 | [EnemyStateMachineComponent.h:779](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h#L779) | [EnemyStateMachineSettings.h:192](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineSettings.h#L192) | [EnemyStateMachineComponent.cpp:1910](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1910) |
| `bDrawPlayerMemoryDebug` | false | 기억한 플레이어 위치 표시 | [EnemyStateMachineComponent.h:987](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h#L987) | [EnemyStateMachineSettings.h:327](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineSettings.h#L327) | [EnemyStateMachineComponent.cpp:4290](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4290) |
| `bDrawCombatDodgeDebug` | **true** | 지그재그 회피 경로 표시 | [EnemyStateMachineComponent.h:1075](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h#L1075) | [EnemyStateMachineSettings.h:422](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineSettings.h#L422) | [EnemyStateMachineComponent.cpp:4320](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4320) |
| `bLogChaseMoveDiagnostics` | **true** | 추격 이동 실패 진단 로그 | [EnemyBaseAIController.h:165](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyBaseAIController.h#L165) | [EnemyAIControllerSettings.h:160](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyAIControllerSettings.h#L160) | [EnemyBaseAIController.cpp:443](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L443), [EnemyBaseAIController.cpp:523](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L523) |
| `bDrawLightObservationDebug` | false | 감지한 손전등 빛의 추정 위치 표시 | [EnemyBaseAIController.h:134](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyBaseAIController.h#L134) | [EnemyAIControllerSettings.h:120](../Source/FPS_BoranagaJin/Public/Characters/Enemies/AIControllers/EnemyAIControllerSettings.h#L120) | [EnemyBaseAIController.cpp:1006](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L1006) |

### 1.3 로그 카테고리

- `LogEnemyAI`: Enemy AI 전용. 선언 [EnemyAITypes.h:7](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L7), 정의 [EnemyAITypes.cpp:5](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L5).
- `Verbose` 로그는 기본으로 출력되지 않는다. 콘솔에서 `Log LogEnemyAI Verbose`로 켜고 `Log LogEnemyAI Log`로 되돌린다.
- `EnemyBaseAIController.cpp`의 설정 로그와 추격 로그는 아직 `LogTemp`를 쓴다. 출력 로그에서 `LogEnemyAI`로만 거르면 보이지 않으므로 `[EnemyAIController]`, `[EnemyChase]`로 검색한다.

## 2. 로그 출력 위치

### 2.1 상태 머신

| 위치 | 함수 | 수준 | 내용 | 조건 |
| --- | --- | --- | --- | --- |
| [EnemyStateMachineComponent.cpp:41](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L41) | DataTable 설정 적용 | Error | DataTable 행 구조체가 다름 | 항상 |
| [EnemyStateMachineComponent.cpp:50](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L50) | DataTable 설정 적용 | Warning | 행을 찾지 못함 | 항상 |
| [EnemyStateMachineComponent.cpp:207](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L207) | DataTable 설정 적용 | Log | 적용한 테이블과 행 이름 | 항상 |
| [EnemyStateMachineComponent.cpp:243](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L243) | 순찰 태그 해석 | Warning | 순찰 태그와 일치하는 지점이 1개가 아님 | 항상 |
| [EnemyStateMachineComponent.cpp:576](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L576) | 추격 중 피격 반응 | Log | 지그재그 중이라 감속을 무시함 | `bLogChaseHitReaction` |
| [EnemyStateMachineComponent.cpp:630](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L630) | 추격 중 피격 반응 | Log | 피격 감속 발동(피해량, 속도 배율) | `bLogChaseHitReaction` |
| [EnemyStateMachineComponent.cpp:1114](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1114) | `RequestStateTransition` | Log | `이전 -> 다음 (이유, 우선순위)`, 거부되면 `REJECTED` | `ai.Enemy.LogTransitions` |
| [EnemyStateMachineComponent.cpp:2185](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2185) | `EndFleeWithoutCover` | Verbose | 숨지 못하고 Flee가 끝난 이유와 시간 | Verbose |
| [EnemyStateMachineComponent.cpp:2367](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2367), [EnemyStateMachineComponent.cpp:2376](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2376) | `FindHideLocation` | Warning | `FindHideLocation Error 1`, `Error 2` | 호출하는 C++ 코드 없음(§5) |
| [EnemyStateMachineComponent.cpp:2467](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2467), [EnemyStateMachineComponent.cpp:2475](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2475), [EnemyStateMachineComponent.cpp:2481](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2481) | `FindHideLocation_Upgrade` | Warning | Enemy·World 없음, 내비게이션 없음, 검색 설정값 오류 | 항상 |
| [EnemyStateMachineComponent.cpp:2642](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2642) | `FindHideLocation_Upgrade` | Verbose | 갈 수 있는 은신 지점 없음(후보 수) | Verbose |
| [EnemyStateMachineComponent.cpp:3100](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L3100) | Patrol 이동 | Warning | `Patrol: nowhere to walk`. Enemy가 NavMesh 밖에 있을 가능성 | 땅에 서 있을 때 한 번 |
| [EnemyStateMachineComponent_Door.cpp:149](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Door.cpp#L149) | ControlPanel로 문 열기 | Log | `cannot reach the panel of X`. 패널 앞까지 갈 수 없어 이 문을 10초 제외 | 사건마다 |
| [EnemyStateMachineComponent_Door.cpp:164](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Door.cpp#L164) | ControlPanel로 문 열기 | Verbose | `goes to the panel of X`. 문 열기 시작 | 사건마다 |
| [EnemyStateMachineComponent_Door.cpp:260](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Door.cpp#L260) | ControlPanel로 문 열기 | Log | `opens X with its panel`. OPEN 버튼을 누름 | 사건마다 |
| [EnemyStateMachineComponent_Door.cpp:287](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Door.cpp#L287) | ControlPanel로 문 열기 | Log | `could not open X`. 잠김 또는 8초 초과로 실패 | 사건마다 |
| [EnemyStateMachineComponent_AimDodge.cpp:138](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_AimDodge.cpp#L138) | 조준 회피 | Verbose | `Dodges the aim of the player`. 조준을 알아차리고 회피를 시작 | 사건마다 |
| [EnemyStateMachineComponent_HitReaction.cpp:46](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_HitReaction.cpp#L46) | 부위별 피격 | Verbose | `Big hit reaction: 부위`. 한 부위에 여러 발 맞아 큰 반응이 나옴 | 사건마다 |

### 2.2 전략 결정

| 위치 | 함수 | 수준 | 내용 | 조건 |
| --- | --- | --- | --- | --- |
| [EnemyDecisionComponent.cpp:36](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L36) | 설정 검증 | Warning | 전략 설정의 잘못된 값을 보정함 | 항상 |
| [EnemyDecisionComponent.cpp:946](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L946) | `RecordEpisode` | Log | 행동에 대한 플레이어 반응 기록 | `ai.Enemy.LogDecisions` |
| [EnemyDecisionComponent.cpp:1004](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L1004) | `LogDecision` | Log | 선택한 전략, 상위 3개 점수, 제외 사유, 판단 입력값 | `ai.Enemy.LogDecisions` |
| [EnemyStateMachineComponent_Strategic.cpp:406](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Strategic.cpp#L406) | `FinishActivePlan` | Log | 계획 종료 결과 | `ai.Enemy.LogDecisions` |
| [EnemyTacticalSubsystem.cpp:206](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L206) | 방 그래프 생성 | Log | 노드와 연결 개수 | 항상 |

### 2.3 AI Controller

| 위치 | 함수 | 카테고리 / 수준 | 내용 | 조건 |
| --- | --- | --- | --- | --- |
| [EnemyBaseAIController.cpp:50](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L50) | DataTable 설정 적용 | LogTemp / Warning | 행 이름이 비어 있음 | 항상 |
| [EnemyBaseAIController.cpp:55](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L55) | DataTable 설정 적용 | LogTemp / Error | 행 구조체가 다름 | 항상 |
| [EnemyBaseAIController.cpp:64](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L64) | DataTable 설정 적용 | LogTemp / Warning | 행을 찾지 못함 | 항상 |
| [EnemyBaseAIController.cpp:103](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L103) | DataTable 설정 적용 | LogTemp / Log | 적용한 테이블과 행 이름 | 항상 |
| [EnemyBaseAIController.cpp:465](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L465) | `LogChaseMoveFailure` | LogTemp / Warning | 추격 이동 실패 이유, 위치, NavMesh 여부, 속도 | `bLogChaseMoveDiagnostics`, 1.5초에 한 번 |
| [EnemyBaseAIController.cpp:525](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L525) | `TryChaseNavmeshFallback` | LogTemp / Log | 대체 경로 이동을 받아들임 | `bLogChaseMoveDiagnostics` |
| [EnemyBaseAIController.cpp:643](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L643) | `OnMoveCompleted` | LogEnemyAI / Verbose | 위치 이동이 성공하지 못하고 끝난 결과 | Verbose |
| [EnemyBaseAIController.cpp:730](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L730) | `MoveToLocationPoint_Upgrade` | LogEnemyAI / Verbose | 목표 근처에 걸을 수 있는 지점 없음 | Verbose |

`LogChaseMoveFailure`를 부르는 곳과 이유:

| 위치 | 이유 문구 |
| --- | --- |
| [EnemyBaseAIController.cpp:484](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L484) | NavigationSystem missing |
| [EnemyBaseAIController.cpp:492](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L492) | Target cannot be projected onto NavMesh |
| [EnemyBaseAIController.cpp:500](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L500) | Projected goal is too far from player |
| [EnemyBaseAIController.cpp:515](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L515) | Projected-position MoveTo failed |
| [EnemyBaseAIController.cpp:568](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L568) | Stalled while following chase path |
| [EnemyBaseAIController.cpp:627](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L627) | Actor MoveTo FAILED; trying NavMesh fallback |
| [EnemyBaseAIController.cpp:656](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L656) | Chase path finished unsuccessfully |

### 2.4 Enemy 본체와 공용 컴포넌트

| 위치 | 함수 | 카테고리 / 수준 | 내용 | 조건 |
| --- | --- | --- | --- | --- |
| [EnemyBase.cpp:49](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyBase.cpp#L49) | `AEnemyBase::BeginPlay` | LogEnemyAI / Warning | AIController가 없음 | 항상 |
| [FootstepComponent.cpp:26](../Source/FPS_BoranagaJin/Private/SoundSystem/FootstepComponent.cpp#L26) | `UFootstepComponent::BeginPlay` | LogTemp / Error | 소유자가 Pawn이 아님. 플레이어도 함께 쓰는 컴포넌트 | 항상 |

## 3. 화면 디버그 표시 위치

### 3.0 전략·상태 패널

[EnemyDebugPanelSubsystem.cpp:47](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Debug/EnemyDebugPanelSubsystem.cpp#L47)가 `AHUD::OnHUDPostRender`를 받아 화면 왼쪽 중간에 그린다. 플레이어와 가까운 Enemy 3마리까지 표시한다. 한 마리의 글자는 [EnemyDebugPanelSubsystem.cpp:57](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Debug/EnemyDebugPanelSubsystem.cpp#L57)에서 만든다.

| 줄 | 내용 |
| --- | --- |
| 이름 | Enemy 이름과 플레이어와의 거리 |
| State | 현재 상태와 유지 시간 |
| From | 이전 상태와 전환 이유 |
| Aim | 조준을 알아차린 정도(`noticed N%`) 또는 회피 중(`dodging`). 해당할 때만 표시(EnemyAI_Design §12.27) |
| Hit | 부위별 피격 반응: 비틀거림(`stagger`), 절뚝거림(`limp`), 다리 감속(`leg slow`), 공격 지연(`arm weak`). 해당할 때만 표시(EnemyAI_Design §12.28) |
| HP / ST | 체력과 스태미나 |
| Strategy | 실행 중인 전략과 계획 번호. 전략 AI가 꺼진 Enemy는 `off` |
| Last pick | 마지막 전략 평가의 상위 3개 점수 |
| Mind | Confidence, Suspicion, Frustration |
| Player | 플레이어 위치를 확신하는 정도와 기억한 단서 수 |

### 3.1 상태 머신 오버레이

[EnemyBase.cpp:71](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyBase.cpp#L71) (`AEnemyBase::Tick`)가 매 프레임 [EnemyStateMachineComponent.cpp:4228](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4228) (`UEnemyStateMachineComponent::DrawDebug`)를 부른다.

| 위치 | 표시 | 색 | 조건 |
| --- | --- | --- | --- |
| [EnemyStateMachineComponent.cpp:4245](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4245) | `State : 상태 이름` | 청록 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:4257](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4257) | `HP : 현재 / 최대` | 초록 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:4274](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4274) | `ST : 현재 / 최대` | 노랑 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:4295](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4295) | 기억한 플레이어 위치와 연결선 | 자홍 | M, `bDrawPlayerMemoryDebug` |
| [EnemyStateMachineComponent.cpp:4304](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4304) | 추정한 총성 위치 | 청록 | M, 최근 총성 기억이 있을 때 |
| [EnemyStateMachineComponent.cpp:4309](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4309) | 피해야 할 착탄 위치 | 빨강 | M, EvadeImpact 상태 |
| [EnemyStateMachineComponent.cpp:4313](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4313) | 회피 목표와 연결선 | 초록 | M, EvadeImpact 상태 |
| [EnemyStateMachineComponent.cpp:4325](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4325) | 지그재그 이동 목표와 연결선 | 청록 | M, `bDrawCombatDodgeDebug`, Chase |
| [EnemyStateMachineComponent.cpp:4329](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L4329) | 착탄 위험 반경 | 주황 | M, `bDrawCombatDodgeDebug`, 최근 착탄 |

### 3.2 문 부수기, 은신처 검색, 빛 감지

| 위치 | 함수 | 표시 | 유지 시간 | 조건 |
| --- | --- | --- | --- | --- |
| [EnemyStateMachineComponent.cpp:1912](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1912) | 문 부수기 갱신 | 문 표면과 접근 지점(주황) | 0.15초 | M, `bDrawDoorBreachDebug` |
| [EnemyStateMachineComponent.cpp:2448](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2448) | `FindHideLocation` | 고른 은신처(파랑) | 5초 | 호출하는 C++ 코드 없음(§5) |
| [EnemyStateMachineComponent.cpp:2536](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2536) | `FindHideLocation_Upgrade` | NavMesh에 없는 후보(빨강) | 10초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:2560](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2560) | `FindHideLocation_Upgrade` | 위협과 너무 가까운 후보(주황) | 10초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:2594](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2594) | `FindHideLocation_Upgrade` | 가려지지 않는 후보(노랑) | 2초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:2614](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2614) | `FindHideLocation_Upgrade` | 가려지는 후보(초록) | 3초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:2652](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2652), [EnemyStateMachineComponent.cpp:2664](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2664) | `FindHideLocation_Upgrade` | 고른 은신처와 연결선(파랑) | 5초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyStateMachineComponent.cpp:2725](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2725) | `IsLocationHiddenFromPoint` | 시야 검사 선(초록 = 가려짐, 빨강 = 보임) | 10초 | `ai.Enemy.DrawOverhead` (M) |
| [EnemyBaseAIController.cpp:1008](../Source/FPS_BoranagaJin/Private/Characters/Enemies/AIControllers/EnemyBaseAIController.cpp#L1008) | 손전등 빛 관찰 | 추정 위치(노랑 = 광원 직접, 청록 = 표면의 빛) | 관찰 간격 + 0.2초 | M, `bDrawLightObservationDebug` |

### 3.3 전략 AI

| 위치 | 함수 | 표시 | 조건 |
| --- | --- | --- | --- |
| [EnemyDecisionComponent.cpp:1018](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L1018) | `LogDecision` | 전략 / 상태 / 계획 번호, 상위 점수, Confidence·Suspicion·Frustration | M, `ai.Enemy.Debug` |
| [EnemyMemoryComponent.cpp:427](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L427) | `DrawDebugMemory` | 아래 단서와 방 추정 전체 | M, `ai.Enemy.DrawMemory` |
| [EnemyMemoryComponent.cpp:448](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L448), [EnemyMemoryComponent.cpp:451](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L451), [EnemyMemoryComponent.cpp:454](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L454) | 〃 | 위치가 있는 단서: 위치, 오차 반경, 종류·신뢰도·경과 시간 | 〃 |
| [EnemyMemoryComponent.cpp:459](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L459) | 〃 | 방향만 아는 단서: 화살표와 이름 | 〃 |
| [EnemyMemoryComponent.cpp:473](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L473) | 〃 | 방별 확률. 붉을수록 높음 | 〃 |
| [EnemyTacticalSubsystem.cpp:422](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L422) | `DrawDebugGraph` | 아래 방 그래프와 전술 지점 전체 | 각 콘솔 변수 |
| [EnemyTacticalSubsystem.cpp:433](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L433) | 〃 | 방 범위와 이름 | M, `ai.Enemy.DrawRoomGraph` |
| [EnemyTacticalSubsystem.cpp:442](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L442) | 〃 | 방 연결(주황 = 문 있음, 초록 = 문 없음) | M, `ai.Enemy.DrawRoomGraph` |
| [EnemyTacticalSubsystem.cpp:457](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tactics/EnemyTacticalSubsystem.cpp#L457) | 〃 | 전술 지점, 방향, 이름(빨강 = 예약됨, 노랑 = 비어 있음) | M, `ai.Enemy.DrawTacticalPoints` |
| `UEnemyTraversalComponent::DrawDebug` | 특수 이동 | 계획한 길과 도착점 | M, `ai.Enemy.DrawTraversal` |
| `UEnemySurfaceGraphSubsystem::DrawDebug` | 표면 그래프 | 벽과 천장의 지점, 연결선 | M, `ai.Enemy.DrawTraversal` |

단서 종류별 색은 [EnemyMemoryComponent.cpp:29](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Cognition/EnemyMemoryComponent.cpp#L29)에서 정한다.

## 4. 전환 기록 버퍼

콘솔 변수와 관계없이 최근 전환 요청 32개가 Enemy마다 메모리에 남는다. 거부된 요청도 포함된다.

| 항목 | 위치 |
| --- | --- |
| 기록 한 건의 구조 `FEnemyTransitionRecord` | [EnemyAITypes.h:61](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L61) |
| 링 버퍼 `FEnemyTransitionLog` | [EnemyAITypes.h:75](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L75), 구현 [EnemyAITypes.cpp:55](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyAITypes.cpp#L55) |
| 전환 이유 `EEnemyTransitionReason` | [EnemyAITypes.h:26](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L26) |
| 이름을 문자열로 바꾸는 `EnemyAIText` | [EnemyAITypes.h:117](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyAITypes.h#L117) |
| 기록하는 곳 | [EnemyStateMachineComponent.cpp:1110](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1110), [EnemyStateMachineComponent.cpp:1158](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L1158) |
| 읽는 함수 `GetTransitionLog()` | [EnemyStateMachineComponent.h:388](../Source/FPS_BoranagaJin/Public/Characters/Enemies/EnemyStateMachineComponent.h#L388) |
| 테스트 `FPS.EnemyAI.Transition.LogRingBuffer` | [EnemyTransitionTests.cpp:101](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Tests/EnemyTransitionTests.cpp#L101) |

지금 `GetTransitionLog()`를 쓰는 곳은 자동화 테스트뿐이다.

## 5. 사용되지 않는 디버그 코드

| 위치 | 상태 |
| --- | --- |
| [EnemyDecisionComponent.cpp:1024](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decision/EnemyDecisionComponent.cpp#L1024) (선언 [EnemyDecisionComponent.h:115](../Source/FPS_BoranagaJin/Public/Characters/Enemies/Decision/EnemyDecisionComponent.h#L115)) | 본문이 비어 있고 부르는 곳이 없다. 표시는 `LogDecision`이 한다 |
| [EnemyStateMachineComponent.cpp:2363](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp#L2363) | 부르는 C++ 코드가 없는 이전 버전. 실제로는 `FindHideLocation_Upgrade`를 쓴다 |
| [EnemyBase.cpp:175](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyBase.cpp#L175), [BTD_IsWithinIdealRadius.cpp:23](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Decorators/BTD_IsWithinIdealRadius.cpp#L23), [BTS_CalculateDistanceToAttackTarget.cpp:45](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Services/BTS_CalculateDistanceToAttackTarget.cpp#L45), [BTS_CalculateDistanceToAttackTarget.cpp:48](../Source/FPS_BoranagaJin/Private/Characters/Enemies/Services/BTS_CalculateDistanceToAttackTarget.cpp#L48) | 주석 처리된 로그 |

## 6. 정리할 때 참고할 점

- **끌 수 없는 화면 표시:** 총성 기억과 EvadeImpact 표시는 끄는 옵션이 없다. 끄려면 콘솔 변수나 플래그 조건을 추가해야 한다.
- **기본으로 켜진 플래그:** `bDrawCombatDodgeDebug`, `bLogChaseMoveDiagnostics`.
- **Shipping 빌드:** 화면 표시 코드는 `ENABLE_DRAW_DEBUG` 안에 있거나 그 안에서만 불린다. 콘솔 변수 등록에는 빌드 조건이 없어, `!UE_BUILD_SHIPPING`에서만 등록한다는 설계서 §11.1의 설명과 다르다.

다시 찾을 때는 `Source/FPS_BoranagaJin`에서 다음을 실행한다.

```bash
grep -rnE "UE_LOG|DrawDebug|TAutoConsoleVariable|bLog[A-Z]|bDraw[A-Z]" Public/Characters/Enemies Private/Characters/Enemies
```
