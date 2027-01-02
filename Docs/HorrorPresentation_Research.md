# SF 생존 호러 게임 공포 연출 조사 및 Unreal Engine 구현 가이드

| 항목 | 내용 |
| --- | --- |
| 프로젝트 | FPS_BoranagaJin — Boranaga Station |
| 작성일 | 2026-12-28 |
| 엔진 | Unreal Engine 5.7, C++ 및 Blueprint |
| 코드 기준 | Git HEAD `139ad222` + 조사 당시 작업 트리 |
| 범위 | 유사 장르 사례, 공개 제작 기법, 공포의 원리, 프로젝트 적용 방법, 구현 우선순위 |
| 상태 | 조사·설계 문서. 게임 코드, 맵, 애셋은 변경하지 않음 |

> **핵심 제안:** 플레이어가 환경을 읽고 위험을 예측하는 과정 자체를 공포로 전환하자. 이미 구현된 조명, 소리, 생리적 반응, 감지 장치, 물리 환경 및 Enemy의 추론 능력을 연결하면 우주정거장 전체가 공포 연출 장치가 된다.

## 목차

- [1. 공포 연출의 설계 원리](#1-공포-연출의-설계-원리)
- [2. 유사 장르 게임 사례](#2-유사-장르-게임-사례)
- [3. 현재 프로젝트에서 활용 가능한 기능](#3-현재-프로젝트에서-활용-가능한-기능)
- [4. 공포 연출별 구현 가이드](#4-공포-연출별-구현-가이드)
- [5. 공통 Horror Director 설계](#5-공통-horror-director-설계)
- [6. Boranaga Station 적용 시나리오](#6-boranaga-station-적용-시나리오)
- [7. 콘텐츠 및 애셋 제작 목록](#7-콘텐츠-및-애셋-제작-목록)
- [8. 성능·저장·공정성·접근성](#8-성능저장공정성접근성)
- [9. 구현 계획 및 검증](#9-구현-계획-및-검증)
- [10. 출처](#10-출처)

### 조사 및 해석 범위

- **공개 사실:** 개발자 발표·공식 보도자료·인터뷰·공식 상품 설명에 근거한다. 일부 기술 분석·플레이 가이드는 2차 자료로 구분한다.
- **구현 방법:** 공개 정보를 바탕으로 한 우리 프로젝트용 독자적 설계다. 타 게임의 소스·엔진 내부 수치·데이터 구조를 그대로 확인한 것이 아니다.
- **기존 기능:** 작업 트리의 헤더 및 주요 소스, 기존 설계서를 대조했다. 실제 레벨 배치와 PIE 동작까지 검증한 것은 아니다.
- **실험값:** 시간, 거리, 가중치, 빈도 등은 제안 초기값이며 타 게임의 실제 수치가 아니다.
- 타 게임의 캐릭터·맵·UI·음악·사운드·특정 장면을 복제하지 않고 일반적인 기법만 활용한다.

## 1. 공포 연출의 설계 원리

### 1.1 공포의 종류

| 유형 | 플레이어 경험 | 설계 수단 |
| --- | --- | --- |
| Surprise / 놀람 | 방금 예상하지 못한 일이 발생했다 | 짧은 충격음, 물체 낙하, 조우 |
| Suspense / 긴장 | 무엇인가 발생할 것 같지만 언제인지 모른다 | 접근음, 느린 문, 시야 차폐, 침묵 |
| Dread / 불안 | 앞으로 좋지 않은 일이 일어날 것 같다 | 훼손 흔적, 불확실한 지도, 기록 |
| Helplessness / 무력감 | 현재 수단으로 문제를 쉽게 해결할 수 없다 | 제한된 전력·탄약·배터리, 위험한 선택 |
| Pursuit / 추격 공포 | 위협이 나를 찾고 있다 | 위치 추론, 감지, 은신·우회 |
| Uncanny / 기이함 | 익숙한 대상이 예상과 다르게 움직인다 | 정지, 불규칙한 자세, 행동의 어긋남 |
| Existential / 존재론적 공포 | 세계와 자신에 대한 믿음이 흔들린다 | 환경 서사, 불확실한 신호, 기록 |

Boranaga의 핵심은 긴장, 추격, 기이함, 불안이다. 무장한 플레이어도 상황을 완전히 통제할 수 없으나 실력과 추론으로 살아남을 수 있어야 한다.

### 1.2 공포의 반복 구조

```mermaid
flowchart LR
    A["평온: 공간에 익숙해짐"] --> B["이상 징후"]
    B --> C["위험 추론"]
    C --> D{"확인 / 우회 / 대기"}
    D --> E["충돌 또는 불발"]
    E --> F["안도와 목표 진행"]
    F --> G["환경 변화와 새 단서"]
    G --> A
```

```text
긴장도
  높음 |                  /\
       |        /\       /  \___
       |    ___/  \_____/       \        /\
  낮음 |___/                     \______/  \__
       +-------------------------------------- 시간
         탐색   의심   확인  충돌   안도   재탐색
```

이 그래프는 실제 측정 데이터가 아닌 연출 목표의 예시다.

- 위협을 먼저 보여 주기보다 단서를 제공하고 스스로 상상할 시간을 확보한다.
- 모든 단서가 조우로 이어지면 예측 가능해진다. 일부는 환경 변화이고 일부는 실제 위협이어야 한다.
- 거짓 경보가 지나치게 많으면 단서를 무시하므로 실제 위험 신호의 신뢰도를 유지한다.
- 휴식은 다음 위협과 대비를 만드는 요소다.
- 공포를 이동·사격·조명·복구·정보 확인 등 실제 행동과 그 대가에 연결한다.

## 2. 유사 장르 게임 사례

### 2.1 비교표

| 게임 | 관점 및 유사점 | 공포의 핵심 | 참고 시스템 |
| --- | --- | --- | --- |
| Alien: Isolation (2014) | 1인칭, 우주정거장, 추적 AI | 예측하기 어려운 접근, 행동의 노출 | 감각 기반 사냥, 거시적 긴장 조절 |
| Dead Space (2023) | 3인칭, 우주선, 무장한 생존 | 이미 지나온 공간도 불안함 | Intensity Director, 환경 레이어, 생리 음향 |
| SOMA (2015) | 1인칭, 수중 연구 시설, SF | 괴물의 의도와 정체, 고립감 | 다양한 적대성, 제한된 노출, 공간 음향 |
| Amnesia: The Bunker (2023) | 1인칭, 총기·자원·추적자 | 행동과 소음의 결과, 어둠 | 시스템 기반 위협, 비선형 해결, 자원 |
| Resident Evil 7 (2017) | 1인칭, 자원과 폐쇄 공간 | 현실적인 소리와 낯선 질감 | Foley, 일상음 기반 공포 음향 |
| Outlast (2013) | 1인칭, 탐색·추격 | 시각 정보 부족, 숨기·도주 | 야간투시 배터리와 정보 제약 |

Dead Space는 FPS가 아니지만 고립된 우주선·전투·설비·분위기 연출의 유사성이 높아 포함했다. Outlast는 비무장 게임이므로 무기를 제거하는 대신 정보 제약만 참고한다.

### 2.2 Alien: Isolation — 보이지 않는 괴물의 공포

**연출:** 발소리나 소음으로 접근을 예상한다. 조명과 이동 방식이 노출 위험을 바꾸고 같은 공간에서도 다른 결과가 발생한다.

**공개 구현 정보:** Creative Assembly의 Alistair Hope는 GDC에서 강력한 단일 적, 크리쳐의 감각, 시청각 몰입을 핵심으로 설명했다. 인터뷰에서는 달리기 소리, 손전등, 플레이어 행동에 따라 달라지는 적의 전술을 설명한다. [G1], [G2]

별도의 기술 분석에서는 거시적인 Director와 미시적인 크리쳐 AI, 근접성과 시야 등에 기반한 menace(위협 압박) 지표, 높은 압박 이후 적을 다른 구역으로 보내 휴식시키는 방식, 조건에 따른 행동 해금을 설명했다. 이는 발표에 근거한 2차 분석이며 원본 소스를 확인한 것은 아니다. [G3]

**적용:** 기존 EnemyMemory와 Decision을 연결해 실제 관찰된 소리·빛·혈흔·문소리를 증거로 사용한다. 연출 계층만 전체 긴장도를 알며 적에게 정확한 위치를 전달하지 않는다. Observe/Stalk/Ambush/Reveal/FakeRetreat 같은 기존 전략을 활용하고 실제 전투 피해 및 후퇴 선택을 존중한다.

### 2.3 Dead Space (2023) — 시스템이 공포의 완급을 결정

**연출:** 지나온 방에서도 다른 조명, 증기, 소리, 적과 마주칠 수 있다.

**공개 구현 정보:** Motive의 Intensity Director는 조명, 소리, 안개·증기, 적 스폰 등을 여러 층으로 조합하고 강도를 조절한다. 공식 출시 자료는 재방문 장소의 변화, 스트레스에 연동되는 호흡·심박·힘쓰는 소리를 확인한다. [G4], [G5]

**적용:** Room 방문 기록, 최근 사건, 교전, 실제 위험도, 조명 상태로 연출 후보를 고른다. 우선 조명 이상과 기계음 감소 등 가벼운 조합을 구현한 후 발전기·가스·격벽 같은 실제 상태 변화를 연결한다. 이미 존재하는 심박·호흡으로 위협과 회복을 표현한다.

### 2.4 SOMA — 괴물의 의도를 완전히 이해할 수 없게 한다

**연출:** 괴물이 즉시 공격하지 않거나 정지해 바라보는 등 일정하지 않은 반응을 보인다. 보이지 않는 대상의 존재를 소리와 기록으로 추측한다.

**공개 구현 정보:** 제작자 Thomas Grip은 적대성과 감각·전술의 차이, 제한된 노출, 서사 단서가 플레이어의 상상력을 자극한다고 설명했다. 오디오 디렉터 Samuel Justice는 방 크기에 맞춰 소리를 선택하는 시스템과 공간별로 대비되는 사운드스케이프를 소개했다. [G6], [G7]

**적용:** 적의 관찰·기만·후퇴에 실제 판단 근거를 부여한다. 객실, 복도, 격납고, 감압된 구역의 사운드스케이프를 구분한다. 괴물의 정체를 직접 보여 주기보다 이전 행동 흔적을 기록으로 드러낸다. 피해와 감지 규칙의 일관성은 유지한다.

### 2.5 Amnesia: The Bunker — 자원과 환경의 선택이 공포를 만든다

**연출:** 조명을 유지하고 이동·상호작용·보급을 하는 일 자체가 위험과 연결된다.

**공개 구현 정보:** 개발사 공식 상품 설명은 소리와 행동에 반응하는 지속적인 추적자, 부족한 보급품, 소음이 있는 손전등, 조명 유지, 물리 기반 상호작용과 비선형 해결을 주요 특징으로 소개한다. 세부 AI 코드와 수치는 공개하지 않았다. [G8]

**적용:** 발전기 복구·야간투시·우회 등 서로 다른 해결책을 둔다. 실제 장치 조작은 소음과 시간을 발생시키며 Enemy가 관찰한 소음에 반응한다. 진행에 필요한 최소 자원을 확보할 기회를 보장한다.

### 2.6 Resident Evil 7 — 현실적인 질감의 공포 사운드

**연출:** 친숙한 물체의 작은 접촉음, 기계적·유기적 소리와 공간의 여백이 불안을 유발한다.

**공개 구현 정보:** Capcom의 GDC 발표는 사실적인 고품질 사운드 제작, 자동화된 사운드 구현 도구, 구체음악(musique concrète) 접근으로 다양한 음색·질감·소음을 활용하는 기술을 다뤘다. [G9]

**적용:** 독자적인 금속 진동·공조기·벽체 접촉 등 음원을 가공하여 낯선 질감을 만든다. 볼륨만 키우는 대신 위치, 주파수, 잔향, 시간 간격을 바꾼다. 기존 UGameAudioSubsystem과 SoundDataAsset을 확장한다.

### 2.7 Outlast — 정보를 얻는 데 비용이 든다

**연출 및 확인 범위:** 비공식 플레이 가이드에 따르면 카메라 야간투시는 배터리를 소모하며 숨기와 도주가 중요한 생존 수단이다. 내부 후처리 셰이더 또는 AI 소스는 확인되지 않았다. [G10]

**적용:** ANightVisionItem의 배터리, 낮은 배터리 상태, 신호 약화 및 교체 기능을 활용한다. 손전등은 명확한 정보를 주지만 빛을 노출하고 야간투시는 제한된 시야와 자원 비용을 갖는다. 숨는 동안 발소리나 부분적인 시야를 제공한다. 기존 캐비닛이 완전한 은신 기능을 구현했다고 전제하지 않는다.

## 3. 현재 프로젝트에서 활용 가능한 기능

| 영역 | 확인한 기존 타입·API | 확장 방향 |
| --- | --- | --- |
| 감지 | AEnemyBaseAIController, UEnemyCombatNoiseSubsystem, UEnemyLightSourceSubsystem | 실제 위협과 단서 전달 |
| 기억·판단 | UEnemyMemoryComponent::GetBestClue, UEnemyDecisionComponent::RequestEvaluation/EvaluateNow, EEnemyStrategy | 관찰·잠복·기만의 판단 |
| 환경 행동 | EnemyEnvironment::QueryOffers/TryExecute, IEnemyTacticalInteractable | 환경 조작과 인과 일치. 현재 DisturbProp, DamageLight, TurnOffLight, OpenDoor, CloseDoor |
| 전력 | APowerGenerator::SetGeneratorPowered, OnPowerChanged, AEmergencyLight | 구획 정전과 복구 |
| 조명 | ADestructibleLight::SetLightEnabled/SetLightIntensity/SetEmissiveColor | 일시적인 불안정과 실제 고장 분리 |
| 음향 | UGameAudioSubsystem::PlaySoundAtLocation/PlaySoundAttached/PlayBGM, UFootstepComponent, EnemyAudioComponent | 공간음과 단서 |
| 생리 | UPlayerHeartbeatComponent::GetFear/GetDanger/GetHeartRate, UPlayerBreathingComponent::GetBreathLoad/GetBreathWave | 위험과 회복 표현 |
| 카메라 | UPlayerCameraComponent::RequestCameraMovement/RequestCameraShake/ReleaseCameraMovement | 절제된 카메라 연출 |
| 시야 | ANightVisionItem::GetBatteryPercent/IsRunningLow, UNightVisionCameraModifier | 야간투시, 배터리 |
| 감시 | ACCTVMonitor::HasSignal/RefreshScreen, AScanHologram, ScanDetector, LaserRadar | 신뢰도와 사각지대 |
| 물리 환경 | ARoom::GetGasConcentration/GetOpticalDepth/IsInEmergency, DestructibleWindow, GasPipe, FireAreaComponent | 가스·화재·감압·격벽 |
| 저장 | SaveGameSubsystem, SaveableActorInterface | 실제 상태와 영구 사건 복원 |

### 관련 프로젝트 문서

- [Enemy AI 설계](EnemyAI_Design.md), [Enemy FSM 분석](EnemyStateMachine_Analysis.md), [Enemy 발소리](EnemyFootstep_System.md)
- [Sound System](SoundSystem_Analysis.md), [Player Footstep](PlayerFootstep_System.md), [호흡](PlayerBreathing_Design.md), [심박](PlayerHeartbeat_Design.md)
- [발전기·비상등](PowerGenerator_EmergencyLight.md), [손전등](Flashlight_System.md), [야간투시](NightVision_Design.md), [CCTV](CCTVSystem.md), [홀로그램](SphericalScanHologram.md), [LaserRadar](LaserRadar_Analysis.md)
- [창문](DestructibleWindow_Analysis.md), [화재·폭발](FireAndExplosion_Analysis.md), [소화기 설계](FireExtinguisher_Design.md), [문 사운드](DestructibleDoor_Sound_Design.md), [Room 자동 할당](Room_AutoAssign.md)
- [우주정거장 레이아웃](BoranagaStation_Layout.md), [갑판 성능](Boranaga_3Deck_Performance.md), [미션 설계](Mission_Design.md)

조사한 파일명과 헤더에서 전용 Horror Director 또는 완성된 미션 관리 시스템은 확인하지 못했다. 아래의 Director, 이벤트 데이터, 구역별 연출 상태, 신호 신뢰도, 숨는 공간의 예약·탐색 등은 신규 또는 확장 대상으로 기술한다. 소화기 등 기존 설계 제안과 실제 구현을 구분한다.

## 4. 공포 연출별 구현 가이드

아래 16개 기법은 위 게임의 공개 사례를 바탕으로 재구성한 프로젝트용 설계다. 모든 수치는 실험 초기값이다.

### H01. 암전·조명 불안정·비상등

**참고:** Alien: Isolation의 어둠과 손전등, Dead Space의 동적 조명 [G2], [G4].

**연출:** 정상 조명에 익숙해진 뒤 전원음이 멎고 비상등만 남는다. 가까운 이동 경로는 보이지만 멀리 있는 물체는 윤곽만 보인다.

**UE 구현**

1. Room의 일반 조명, 비상등, 진행 안내등을 구분한다. 실제 전력 고장일 때만 `APowerGenerator::SetGeneratorPowered(false)`를 사용한다. 연결된 승강기도 영향을 받을 수 있다.
2. 일시적인 분위기 효과는 광원의 별도 연출 multiplier로 처리한다. `ULightComponent`의 강도와 MID Emissive를 동시에 조절해 메시와 조명의 불일치를 방지한다.
3. 전력·파괴·사용자 조작·연출 상태를 분리한다. 예: `FinalIntensity = BaseIntensity × PowerFactor × DamageFactor × ControlFactor × CosmeticFactor`. 연출이 끝나도 파괴된 광원이 다시 켜지면 안 된다.
4. Post Process Volume의 Exposure 범위, 적응 속도, Local Exposure를 조절해 자동 노출이 정전 대비를 없애지 않도록 한다. 안내 표지와 이동 경로의 가독성은 보장한다. [U3], [U4]
5. OnPowerChanged에서 실제 변화에 반응하고 CurveFloat/Timer로 밝기를 보간한다.

**초기값:** 1~2초의 밝기 불안정, 0.2~0.7초 밝기 변화, 동일 구역 쿨다운 30초 이상. 점멸 감소 옵션에는 지속적 저조도 등 대체 연출을 제공한다.

**검증:** 정전·파괴·복구·비상등·야간투시·저장 복원을 조합한다.

### H02. 시야 차폐와 폐쇄 공간

**참고:** SOMA의 상상력 유도 [G6], Outlast의 시각 정보 제약 [G10].

**연출:** 문틈, 선반 뒤, 복도 끝, 가스 속, 상하층 통로의 일부만 볼 수 있어 위험을 확신하기 어렵다.

**UE 구현:** 레벨에 시선이 꺾이는 구간, 관측창, 엄폐물을 배치한다. 방향성 조명으로 공간의 깊이를 표현한다. UBoxComponent 진입과 카메라 각도·Line Trace 가시성 판정을 조합한다. 기존 Lean 카메라를 재사용하되 카메라와 몸체의 노출 판정은 별도로 검토한다.

ARoom::GetOpticalDepth 및 실제 가스 농도와 AI 시야를 연결한다. 분위기용 증기 Niagara는 실제 가스 피해 또는 시야 차단을 자동 발생시키지 않는다.

**검증:** 벽을 투과해 적이 보이지 않으며 가스 시야와 AI 감지 규칙이 일관되는지 확인한다.

### H03. 일시적인 실루엣과 주변부 움직임

**참고:** SOMA의 제한된 적 노출, Alien의 시청각 몰입 [G1], [G6].

**연출:** 관측창 건너편이나 통로 끝에 실체가 잠시 나타나고, 다시 바라보면 실제 연결 통로로 이동해 사라져 있다.

**UE 구현:** 기존 EnemyTacticalPoint에 가시 영역·엄폐·이동 경로를 정의하고 Observe/Stalk/Reveal 전략에서 선택한다. NavMesh 경로와 실제 차폐를 검사한다. 정지·고개 돌림·느린 이동 애니메이션을 준비한다. 기존 실제 Enemy를 이동시키고 화면 앞에 순간적으로 생성하지 않는다.

**검증:** 시야 회전·CCTV 관측 중 위치 불연속이나 공간 투과가 없어야 한다.

### H04. 공간적 접근음과 보이지 않는 위험

**참고:** SOMA의 공간 음향, Alien의 감각 중심 설계 [G1], [G7].

**연출:** 벽 건너편에서 둔탁한 발소리가 들리며 거리와 방향을 추정한다. 작은 방, 복도, 큰 격납고의 소리도 다르다.

**UE 구현**

1. 실제 음원 위치에서 UGameAudioSubsystem::PlaySoundAtLocation 또는 PlaySoundAttached를 호출한다.
2. Sound Attenuation의 거리 감쇠, 3D Spatialization, Occlusion 및 차폐 필터를 설정한다. [U1]
3. Room 유형별 Audio Volume의 Reverb 또는 별도 공간 음원 프리셋을 적용한다. [U2]
4. FootstepComponent와 SurfaceType을 유지하고 방 크기별 음원 변형 또는 잔향을 추가한다.
5. 상하층의 가까운 거리를 동일 방의 근접음으로 처리하지 않도록 Room 연결과 문 차폐도 참고한다.

**핵심:** 플레이어가 듣는 오디오와 AI Hearing Stimulus는 자동으로 동일하지 않다. 실제 소음은 UAISense_Hearing::ReportNoiseEvent 또는 기존 전투 소음 경로로 한 번만 보고한다. [U5]

**검증:** 문 개폐, 여러 층, 헤드폰/스피커, 다른 소음과 겹칠 때 방향 및 중요 신호를 확인한다.

### H05. 환경음의 불연속과 침묵

**참고:** Dead Space의 동적 사운드, SOMA의 공간 대비, RE7의 음향 질감 [G4], [G7], [G9].

**연출:** 지속되던 환풍기와 발전기 소리가 사라지면서 친숙한 공간이 낯설어지고 작은 소리가 강조된다.

**UE 구현:** AmbienceMachinery, RoomTone, ThreatTexture, Vital, CriticalGameplay, UI 등을 Sound Class/Submix 성격별로 분리한다. 기존 BGM·AudioComponent 경로를 활용하고 독립 레이어는 새 믹싱 컨트롤러에서 FadeIn/FadeOut한다. 실제 발전기 고장은 이미 존재하는 RunningSound 종료와 함께 처리한다. 연출 때문에 필수 경보와 적의 공격음까지 제거하지 않는다.

**초기값:** 0.5~1.5초 크로스페이드, 4~10초 정적, 동일 방 최대 1개 침묵 이벤트.

**검증:** 클릭 노이즈, 원복 누락, 여러 루프 중첩 방지.

### H06. 불명확한 소리와 가짜 단서

**참고:** SOMA의 상상력, RE7의 음원 질감 [G6], [G9].

**연출:** 오래된 기계나 패널의 진동이 적의 접근음처럼 느껴지지만 직접 확인하면 실제 원인을 알 수 있다.

**UE 구현:** Ambiguous(해석이 어려운 환경음)와 Real(실제 위협음)을 구분한다. 음원의 실제 위치·원인·재질을 정의한다. UEnemyDisturbablePropComponent를 활용하면 적의 실제 환경 교란도 연결 가능하다. 현실적인 충돌음은 AI도 인지할 수 있지만 플레이어 전용 비공간적 긴장 음향은 AI에 보고하지 않는다.

**검증:** 공격을 알리는 고유음 자체를 거짓으로 반복하지 않는다. 같은 계열 단서에 쿨다운을 적용하고 실제 소리의 신뢰도를 플레이테스트한다.

### H07. 적의 간접적 존재 — 환경 변화와 흔적

**참고:** Alien의 환경에 반응하는 적, SOMA의 간접 단서 [G2], [G6].

**연출:** 돌아오는 길의 조명이 파괴되거나 문이 닫혀 있어 괴물이 그 공간을 지났음을 추론한다.

**UE 구현:** EnemyEnvironment::QueryOffers/TryExecute로 실제 대상에 접근하고 조작을 수행한다. 기존 `AI.Interaction.Blocked` 태그 및 출구문·비상등 같은 보호 정책을 준수한다. 실제 조작 후 Actor ID·원인·시점·지속 여부를 신규 사건 로그에 기록하고 오디오·VFX를 연결한다.

현재 EEnemyEnvironmentAction에 발전기·화재·배관 조작은 포함되지 않는다. 확장이 필요하다면 IEnemyTacticalInteractable 및 새 행동과 보호 정책을 정의한다.

**검증:** 실제 물체의 상태와 소리가 일치하고 주요 목표·복구 설비가 막히지 않는다.

### H08. 불완전한 정보에 기반한 추적

**참고:** Alien의 센서와 Director 분리 [G2], [G3].

```mermaid
flowchart TD
    A["Sight / 소리 / 빛 / 혈흔"] --> B["Evidence: 위치·시간·신뢰도"]
    B --> C["Memory / Room Belief"]
    C --> D["Decision: 전략 점수"]
    D --> E["FSM: 이동·관찰·추적·후퇴"]
    E --> F["관찰 가능한 결과"]
    F --> B
    G["Horror Director"] -. "연출 허용 / 새 압박 제한" .-> D
```

**UE 구현:** UEnemyMemoryComponent의 Evidence와 Room Belief, UEnemyDecisionComponent, FSM을 재사용한다. 시야를 잃으면 LastKnownLocation과 증거의 오차·신뢰도·기억에만 따라 행동한다. Director는 적의 목표를 플레이어 실시간 좌표로 덮어쓰지 않는다.

총기·문·발소리·빛·연막 등의 기존 감지 경로를 연결한다. 작업 트리의 WeaponSuppressorAttachmentItem도 실제 소음 파라미터와 연결되는지 검증한 뒤 위험 선택지로 사용한다.

**검증:** 감지 전 숨기, 시야 상실 후 우회, 소리 유인, 빛, 연막, 층간 위치에 대해 정보 누출 여부를 검사한다. 엔진 기본 AI Perception과 프로젝트 가스·빛 필터를 구별한다. [U5]

### H09. 관찰, 스토킹, 가짜 후퇴, 불확실한 적대성

**참고:** SOMA의 다양한 적대성과 Alien의 반응형 행동 [G2], [G6].

**연출:** 괴물이 바라보기만 하다가 떠나거나, 전투 중 충분한 이유가 있어 엄폐 뒤로 사라진다.

**UE 구현:** 이미 정의된 EEnemyStrategy::Observe/Stalk/Ambush/Feint/FakeRetreat/Reveal/GenuineRetreat와 FEnemyActionIntent를 재사용한다. Decision은 감지 신뢰도, 엄폐, 자기 위험, 경험을 비교해 실제 선택한다. FEnemyEncounterEpisode, FEnemyObservedRate 등 관찰한 반응만 누적한다. 관찰하지 못한 행동은 학습 샘플이 아니다. 애니메이션·음향을 전략과 실행 상태에 동기화한다.

여기서 학습은 기존 관찰 통계와 유틸리티 기반 적응을 뜻하며 강화학습 모델 또는 LLM 제어를 뜻하지 않는다.

**검증:** 같은 대기 시간 후 달려오는 패턴의 반복, 피격에 의한 대응 무효화, 적의 실제 위치 누출이 없는지 확인한다.

### H10. 자원과 시야의 트레이드오프

**참고:** Amnesia: The Bunker의 자원, Outlast의 야간투시 [G8], [G10].

**연출:** 손전등으로 명확한 시야를 얻으면 빛이 노출되고, 야간투시는 배터리를 소모하며 시야가 제한된다.

**UE 구현:** 손전등·무기 조명은 EnemyLightSourceSubsystem 등록 경로를 유지한다. ANightVisionItem의 배터리 및 UNightVisionCameraModifier의 후처리 신호 상태를 실제 전원과 동기화한다. 야간투시 자체가 근거 없이 발광해 노출되는 규칙을 만들지 않는다. 저전력 경고, 대체 배터리, 비상 안내등을 함께 설계한다.

**검증:** 배터리 소진으로 목표 진행이 완전히 불가능해지지 않으며 장착 해제·사망·로드·Pool 반납 시 후처리가 남지 않아야 한다.

### H11. 캐비닛·문·모서리에서 숨기와 검사

**참고:** Outlast의 숨기와 도주 [G10].

**연출:** 차폐 뒤에서 발소리와 문 소리를 듣고 기다릴지 이동할지 결정한다.

**UE 구현 제안:** 기존 SteelLocker/DestructibleCabinet, InteractionComponent를 활용하고 신규 UHidingSpotComponent에 Entry/ExitTransform, 점유자, 차폐, 상호작용 시간, 검사 가능 여부를 정의한다. 물리적 시야 차폐와 점유 상태는 분리한다. 적은 진입·직접 단서를 관찰했을 때 검사 점수를 높이고 단서 없는 무작위 검사는 제한한다. 숨는 위치의 진입·퇴장 경로 및 충돌을 미리 검증한다.

**검증:** 문 파괴, 가스, 강제 이동, 입력 잠금 등에서도 안전하게 빠져나오는 규칙이 존재해야 한다.

### H12. 심박·호흡·카메라 표현

**참고:** Dead Space의 스트레스 연동 호흡과 심박 [G5].

**기존 구현:** PlayerHeartbeatComponent의 FindFear는 적의 관측 기억과 거리·사냥 여부를 사용한다. 설정 헤더의 게임 표현용 심박 범위는 65~170 BPM이며 실제 사람의 의학적 모델이 아니다. PlayerBreathingComponent는 활동 및 부하를 관리한다.

**UE 구현:** FOnPlayerHeartbeat, FOnPlayerBreath 또는 공개 getter로 사운드·약한 화면 효과를 조절한다. CameraMovement는 RequestCameraMovement → 핸들 보관 → ReleaseCameraMovement로 관리하며 순간 충격은 RequestCameraShake로 요청한다. ADS, Lean, 달리기, 피격 등 기존 요청과의 우선순위를 검사한다.

**중요:** Director의 숨겨진 실제 위협 값으로 심박을 직접 올리지 않는다. 기존 FindFear가 최근 목격 이후 실제 거리를 참조하는 부분도 은신 중 위치 누출 가능성을 점검해야 한다.

**검증:** 시각·청각 효과 강도 옵션, 카메라 입력과의 충돌, 보이지 않는 적의 실제 위치 누출, 회복 페이드.

### H13. CCTV·스캔 홀로그램의 신뢰도 및 사각지대

**참고:** 정보 장치의 위험 [G3] 및 제한된 시야 [G10]. 아래는 Boranaga 고유 장치에 대한 독자적 설계다.

**연출:** 감시 화면은 과거의 안전한 상태를 표시할 수 있으며 갱신되지 않은 구역은 확인되지 않은 상태로 남는다.

**UE 구현:** CCTV/ScanDetector에 LastSuccessfulCaptureTime, UpdateInterval, SignalState(Normal/Degraded/Offline), SourceRoom, 커버리지를 추가한다. HasSignal/RefreshScreen 및 현재 스케줄러를 재사용하고 Render Target 갱신·해상도·밝기·노이즈를 상황별로 조절한다. 마지막 갱신 시점과 신호 끊김을 표기한다. 스캔 결과가 없다면 안전 상태라고 단정하지 않는다.

**검증:** 표시 실패·해상도 변경·전력 복구·CCTV 시야 밖 이동·층간 데이터의 시간 정합성.

### H14. 재방문 환경의 변화와 이야기 단서

**참고:** Dead Space의 재방문 변화, SOMA의 환경 단서 [G5], [G6], [G7].

**연출:** 이전 방문 때와 달라진 문, 표지판, 물체, 감시 기록을 보고 무언가 발생했음을 파악한다.

**UE 구현:** RoomState에 VisitCount, LastExitTime, RecentEventIDs, PersistentChanges를 저장한다. 재진입 시 제작자가 설정한 이벤트 후보를 평가한다. 물체 변화에는 원인과 후속 단서를 연결한다. 진짜 적의 조작인지 일반 설비 고장인지를 일관되게 표현한다.

**검증:** 빠른 재입장 반복으로 중복 사건이 발생하거나 필수 아이템이 사라지지 않게 한다.

### H15. 설비 위기와 상호작용 압박

**참고:** Amnesia의 상황 해결, Dead Space의 환경 전환 [G4], [G5], [G8].

**연출:** 발전기 정지, 가스 누출, 화재, 감압, 비상문 때문에 안전하다고 판단한 동선을 다시 계산한다.

**UE 구현:** [미션 설계](Mission_Design.md)를 바탕으로 Director는 실행 가능한 사건을 요청하고 실제 변경은 PowerGenerator, Room, GasPipe, FireAreaComponent, DestructibleWindow, Door 등 소유 API가 처리한다. 분위기용 증기와 실제 피해 환경을 구분하고 실제 미션에는 조작·복구·우회 선택지를 둔다.

**검증:** 미션 해결 조건과 월드 상태가 일치하며 필수 경로가 봉쇄되지 않는다. 소화기 진압 등 미구현 기획은 별도 구현 후 연결한다.

### H16. 점프 스케어와 순간 충격

**참고:** 시청각 대비와 예측 불가능성을 일반화한 기법. 특정 게임 장면의 복제가 아니다.

**연출:** 예상보다 가까운 곳에서 물체가 갑자기 움직이거나 실제 적과 마주친다.

**UE 구현:** AHorrorEventAnchor에 트리거·공간·상호작용·가시성·1회성·필요 자산을 정의한다. 실제 물체의 위치에서 오디오와 Niagara를 실행하고 카메라 흔들림은 선택적으로 요청한다. 적과의 조우는 기존 실제 AI 행동과 동기화한다. 모든 충격에 카메라 강제 회전, 큰 음량, 화면 플래시, 적 생성 등을 동시에 쓰지 않는다.

**초기값:** 강한 사건 사이 90~180초 이상과 회복 구간. 전체 세션의 강한 이벤트 예산도 제한한다.

**검증:** 화면 내 스폰, 입력 강제 잠금, 불공정 즉사, 동일 충격의 반복을 방지한다.

## 5. 공통 Horror Director 설계

### 5.1 책임 분리

Director는 공포를 직접 만들어 내는 모든 시스템을 한 클래스에 넣는 것이 아니라 기존 시스템에 실행 가능한 사건을 요청하는 조정자다.

```mermaid
flowchart TD
    A["Room / 방문 / 진행 상태"] --> D["UHorrorDirectorSubsystem"]
    B["교전 / 관찰된 위협 / 자원"] --> D
    C["실제 환경 위험 / 활성 사건"] --> D
    D --> E["후보 필터: 보호·쿨다운·도달 가능"]
    E --> F["강도·예산 기반 선택"]
    F --> G["Horror Event Runtime"]
    G --> H["조명·오디오·카메라·VFX"]
    G --> I["미션 / 설비 변경 요청"]
    G --> J["AI 연출 기회: 정확한 위치 전달 금지"]
    J --> K["기존 Decision / Memory / FSM"]
    H --> L["실행 결과 및 완료 기록"]
    I --> L
    K --> L
    L --> D
```

| 제안 타입(신규) | 책임 |
| --- | --- |
| UHorrorDirectorSubsystem : UWorldSubsystem | 월드 연출 예산과 페이싱 관리, 타이머, 후보 선택 |
| UHorrorEventDataAsset | 이벤트 종류, 허용 Room, 조건, 비용, 쿨다운, 표현 자산 |
| UHorrorRoomComponent 또는 ARoom 확장 데이터 | 해당 Room 방문·위험·오브젝트 연결 정보 |
| AHorrorEventAnchor | 지정된 사건 위치, 트리거·가시성·동선 |
| FHorrorEventRuntime | 이벤트 ID, 상태, 시작·종료 시점, 정리 핸들 |
| FHorrorPacingState | 압박 수치, 최근 사건, 횟수, 회복 상태 |
| FHorrorPersistentState | 영구 사건, Room 방문, 복구·완료 기록 |
| UHorrorPresentationSettings | 연출 강도, 감각 효과 설정 |

실제 AI 계획은 기존 Decision, 실제 환경 상태는 Room 및 각 오브젝트, 진행은 미션 시스템, 렌더링은 각 표현 객체가 소유한다.

### 5.2 압박 수치와 상태 기계

압박 P는 0~1의 게임 페이싱 추정치다. 실제 사람의 공포를 측정하는 값이나 참고 게임의 공식 수치가 아니다.

| 기호 | 참조 데이터(0~1 정규화) | 예시 가중치 |
| --- | --- | ---: |
| K | 최근 인지한 교전과 위협 단서 | 0.30 |
| D | 실제 인접 위험·도달 가능성(Director 내부 전용) | 0.25 |
| H | 현재 Room의 가스·화재 등 환경 위험 | 0.20 |
| V | 어둠·시야 제한 등 정보 불확실성 | 0.15 |
| R | 자원 부족·진행 제약 | 0.10 |

```text
TargetPressure = Clamp(0.30K + 0.25D + 0.20H + 0.15V + 0.10R, 0, 1)
Alpha = 1 - exp(-DeltaTime / Tau)
P(t+Δt) = P(t) + Alpha × (TargetPressure - P(t))
```

상승·하강 Tau의 시작값은 각각 3초, 8초다. 실제 위협 위치 D는 Director 내부만 사용하며 AI 감지 정보, 심박음, HUD 등으로 누출하지 않는다.

```mermaid
stateDiagram-v2
    [*] --> Calm
    Calm --> Build: 탐색 중 / 예산 회복
    Build --> Peak: 압박 상승 / 실제 위험
    Build --> Calm: 사건 불발 또는 소멸
    Peak --> Recovery: 위협 해소 / 강도 한도
    Recovery --> Calm: 최소 회복시간 + 압박 감소
    Recovery --> Peak: 실제 위험 재접촉
```

| 상태 | 운용 정책 |
| --- | --- |
| Calm | 정상 사운드, 믿을 만한 정보, 가벼운 단서 |
| Build | 한두 가지 연출, 실제 AI 관찰·추적 기회 |
| Peak | 새로운 강한 연출을 제한. 실제 위험과 선택이 중심 |
| Recovery | 새 고강도 사건 억제. 실제 위험이나 기존 피해를 삭제하지 않음 |

예시: Build 진입 P >= 0.30, Peak P >= 0.72, 최소 회복 20~40초. 경계에서 전이가 반복되지 않도록 히스테리시스, 최소 상태 체류 시간을 적용한다. 실제 위험이 계속 남아 있으면 회복을 보장한다고 속이지 않는다.

### 5.3 이벤트 선정

1. Room 진입, 교전 종료, 장치 상태 변화 등 기존 시스템의 사건을 수신한다.
2. 등록된 이벤트 후보, Room→Anchor 연결, 자산 로딩 여부, 진행 상태를 확인한다.
3. 하드 제약에 위반하면 후보에서 제외한다.
   - 필수 목표가 막히거나 유일한 경로가 봉쇄되는 사건.
   - 보호 대상, 안전 구역의 금지 사건, 복구 불가능한 설비 변화.
   - 같은 계열 쿨다운 미충족, 활성 이벤트 슬롯 부족.
   - 화면 안 스폰, 적의 지식 규칙 위반, 다른 층 상태 불일치.
   - 사망, 일시정지, 로딩, 접근성 설정 위반.
4. 유효 후보에 대해 현재 강도·새로움·지역·리스크·실행 준비 상태를 점수화한다.
5. 상위 후보 중 난수 스트림으로 변형을 선택한다. Seed와 이유를 기록한다.
6. 실행 직전에 다시 검사하고 실패하면 정리 및 소유 시스템의 결과를 기록한다.

```text
Score = BaseWeight × PhaseSuitability × RoomSuitability
        × Novelty × Readiness × (1 - RepetitionPenalty)
```

영구 세계 변화는 분위기 이벤트보다 더 엄격한 승인·비용·저장 규칙을 적용한다.

### 5.4 신규 Event Data의 C++ 개념 예시

아래 코드는 현재 프로젝트에 적용하거나 컴파일한 코드가 아니다. 실제 구현 시 UHT include, API export, 검증 등을 추가해야 한다.

```cpp
UENUM(BlueprintType)
enum class EHorrorImpact : uint8
{
    Atmosphere,       // 가역적인 시청각 표현
    Encounter,        // 실제 AI의 행동 기회
    PersistentWorld   // 실제 월드와 진행의 변화
};

USTRUCT(BlueprintType)
struct FHorrorEventSpec
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) FName EventId;
    UPROPERTY(EditAnywhere) FName FamilyId;
    UPROPERTY(EditAnywhere) EHorrorImpact Impact = EHorrorImpact::Atmosphere;
    UPROPERTY(EditAnywhere) float BaseWeight = 1.0f;
    UPROPERTY(EditAnywhere) float CooldownSeconds = 60.f;
    UPROPERTY(EditAnywhere) float BudgetCost = 0.15f;
    UPROPERTY(EditAnywhere) bool bOneShotPerRoom = false;
    UPROPERTY(EditAnywhere) TSoftObjectPtr<USoundBase> Cue;
};

UCLASS(BlueprintType)
class UHorrorEventDataAsset : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FHorrorEventSpec Spec;
};
```

월드별 runtime state에는 Actor 약참조, 시작 시각, TimerHandle, CameraRequestHandle, AudioComponent, 조명 override 식별자를 유지한다. 데이터 애셋에 레벨 인스턴스 참조·현재 방문 횟수·타이머를 저장하지 않는다.

```cpp
// 신규 Director 의사코드. 실제 구현 함수가 아님.
void EvaluateHorrorEvents()
{
    if (!CanRunDirector()) return;
    UpdatePacingFromWorldSnapshot();
    TArray<FCandidate> Candidates = QueryRegisteredCandidates();
    RemoveCandidatesFailingHardConstraints(Candidates);

    if (const FCandidate* Selected = ChooseWeightedEligible(Candidates))
    {
        if (ReserveBudgetAndResources(*Selected))
        {
            StartEventThroughOwningSystem(*Selected);
        }
    }
}
```

### 5.5 예산

| 수준 | 이벤트 예시 | 예산 비용 예시 | 초기 제한 |
| --- | --- | ---: | --- |
| Low | 패널 소리, 증기, 환경음 감소 | 0.10 | Room별 1~2개 동시 |
| Medium | 불안정 조명, 물체 교란 | 0.25 | 계열별 30~60초 쿨다운 |
| High | 실제 조우 기회, 정전 미션 | 0.60 | 동시 1개, 90~180초 쿨다운 |
| Recovery | 기존 상태 유지, 회복 | 0.00 | 최소 회복 구간 |

Budget은 **새 연출**이 과도하게 겹치지 않도록 제어한다. 이미 존재하는 적의 정상 행동이나 가스 피해를 예산이 부족하다고 삭제하지 않는다. Pressure와 Budget을 같은 값으로 사용하지 않으며 예산은 안전한 시간 동안 별도로 회복시킨다.

## 6. Boranaga Station 적용 시나리오

아래는 기존 시스템을 결합한 독자적 시나리오 예시이며 실제 레벨 배치·구현 완료를 의미하지 않는다.

### A. 발전기실 귀환

| 단계 | 플레이어 경험 | 시스템 |
| --- | --- | --- |
| 1. 평상시 | 발전기 소리와 조명을 기억하며 구획 이동 | PowerGenerator, Room |
| 2. 사건 | 실제 전력이 끊기고 비상등만 켜짐 | SetGeneratorPowered, EmergencyLight |
| 3. 판단 | CCTV/비상 안내등으로 복구 또는 우회 결정 | CCTV, 인벤토리, Room |
| 4. 위험 | 복구 조작 소리가 주변 적에게 전달 | 상호작용, Hearing, EnemyMemory |
| 5. 결과 | 상황에 따라 숨기·조우·우회·복구 | EnemyDecision, 미션 |
| 6. 회복 | 조명과 기계음이 돌아오고 새 사건 억제 | OnPowerChanged, Director |

완전히 파괴된 발전기가 재가동을 거부한다면 예비 전원 또는 우회 동선을 보장한다.

### B. 가스로 시야가 가린 관측 구획

| 단계 | 플레이어 경험 | 시스템 |
| --- | --- | --- |
| 1 | 분출음, 경보, 가스 시각 변화 | GasPipe, Room, Siren |
| 2 | 방독면 사용 또는 안전 경로 선택 | GasMask, Inventory |
| 3 | 가스 뒤에서 실제 소리를 듣고 추론 | 공간 음향, Enemy |
| 4 | 공급 차단 또는 배기로 시야 회복 | GasPipe, Room OpticalDepth |
| 5 | 실제 적 위치에 따라 조우하거나 빈 공간 확인 | AI Perception, FSM |
| 6 | 누출 원인·농도 확인 후 진행 | Room, 미션 |

가스가 걷힐 때 적을 순간 생성하지 않는다. 실제로 해당 장소를 이동해 온 적만 노출한다.

### C. 격납고와 감시 화면

1. 정상 상태에서 CCTV 커버리지와 출입구를 확인한다.
2. 일부 신호가 약해지고 오래된 영상에 마지막 갱신 시각이 표시된다.
3. 격납고에 들어가면 넓은 공간의 잔향과 실제 멀리서 나는 소리가 긴장을 만든다.
4. 적이 조명을 실제로 조작했다면 해당 물체 변화가 일치한다.
5. 직접 시야 확보·다른 통로·정보 확인 중 선택한다.
6. 조우 여부와 관계없이 실제 환경 변화는 남는다.

### D. 의료 구획 재방문

최초에는 물자를 확보할 수 있는 공간으로 소개한다. 재방문 시 실제로 열린 문, 이동된 물체 또는 장치의 기록이 이전과 다르게 보인다. 남은 단서로 원인을 추론한다. 회복 구역을 무조건 새로운 공격 구역으로 바꾸지 않고 보호 정책을 유지한다.

## 7. 콘텐츠 및 애셋 제작 목록

아래 이름은 신규 제작 후보이며 기존 파일 존재를 의미하지 않는다.

| 분류 | 예시 이름 | 용도 |
| --- | --- | --- |
| DataAsset | DA_HorrorEvent_LightInstability | 일시적 조명 이상 |
| DataAsset | DA_HorrorEvent_AmbientDropout | 환경음 변화 |
| DataAsset | DA_HorrorEvent_PropNoise | 실제 물체 소음 |
| DataAsset | DA_HorrorEvent_ObservationOpportunity | 유효한 AI 관찰 기회 |
| DataAsset | DA_HorrorEvent_RevisitChange | 재방문 변화 |
| Blueprint | BP_HorrorEventAnchor | Room 내 사건 후보 위치 |
| Sound Wave/Cue | SW_Horror_MetalStress_01~04 | 독자적인 구조물 소리 |
| Sound Wave/Cue | SW_Horror_VentRattle_01~04 | 공조·설비 진동 |
| Sound Wave/Cue | SC_Horror_RoomTone_* | 공간별 환경음 |
| Sound Attenuation | ATT_Horror_Prop, ATT_Horror_Footstep | 거리 감쇠와 차폐 |
| Sound Concurrency | CON_Horror_Transient | 중복 제한 |
| Material Instance | MI_Horror_Indicator | 신호·전력 표현 |
| Niagara | NS_Horror_ElectricalDust, NS_Horror_SteamPuff | 분위기용 효과 |
| CurveFloat | CF_Horror_LightEnvelope, CF_Horror_AmbienceFade | 표현 강도 변화 |
| Camera Shake | CS_Horror_SubtleImpact | 작은 원샷 충격 |
| Animation | A_Creature_Listen, A_Creature_Observe, A_Creature_Withdrawing | 독자적 상태 표현 |

먼저 기존 Sound Wave/Cue/Concurrency 및 SoundID·SoundData 체계로 검증한다. 필요시 MetaSound를 연속적 환경음의 파라미터 제어·변형·크로스페이드에 활용한다. 같은 효과를 여러 경로에서 중복 재생하지 않는다.

## 8. 성능·저장·공정성·접근성

### 8.1 성능

여러 갑판을 가진 프로젝트에서는 공포 연출의 추가로 기존 FPS 문제가 악화되지 않아야 한다.

| 상황 | 권장 구현 |
| --- | --- |
| 매 프레임 전체 Room에서 후보 검색 | Room 등록·델리게이트 기반, Director 평가를 0.25~1초 간격으로 시작 |
| 다수 광원이 자주 변화 | 현재 층·인접 구역 중심. 동적 그림자 변화 광원 수 제한(초기 2~4개 실험) |
| CCTV·스캔 전체 갱신 | 실제 관찰 중인 Monitor와 근거리 우선, 기존 Scheduler 확장 |
| 환경음 다수 활성 | Attenuation, concurrency, 가상화, 중요 음향 우선 |
| 모든 Enemy·Room·Anchor 매번 검색 | 등록 목록, 기존 Noise/Light/Tactical Subsystem, 공간 인덱스 활용 |
| Line Trace·NavMesh 과다 | 값 캐시, 발동 직전 재검증, 프레임당 질의 수 제한 |
| Timeline 수백 개 | 실제 활성 중인 사건에만 실행 |
| Lumen/Volumetric Fog 비용 | GPU 시간 측정 후 광원 반경·그림자 수·안개 겹침 조절 |

- Unreal Insights 및 `stat unit`, `stat game`, `stat gpu`로 연출 전후 GameThread/RenderThread/GPU 비용을 비교한다.
- 60 FPS의 프레임 예산은 약 16.67ms다. 예시로 Director 평균 CPU 0.2ms 이하를 목표로 실험할 수 있으나 현재 실측값은 없다.
- 층을 렌더링하지 않는 것과 해당 층의 발전기·가스·AI 시뮬레이션을 중단하는 것은 별도 정책이다.

### 8.2 저장과 재개 및 수명 관리

- 영구 이벤트 ID/Room ID, 발전기·문·설비 상태, 복구 및 방문 이력, 난수 상태, 일회성 사건 실행 여부를 저장 대상으로 고려한다.
- 일회성 소리, 파티클, CameraShake 핸들은 저장하지 않는다. 로드 시 복원된 실제 월드 상태로 재구성한다.
- 기존 SaveGameSubsystem/SaveableActorInterface 로드 순서를 조사해 Room과 Actor의 상태 복원 이후 Director를 재개한다. 실제 Enemy 기억과 위치 저장 여부는 별도로 확인한다.
- EndPlay, 사망, 레벨 전환, Pool 반납, 저장/복원에서 Timer·delegate·audio·camera handle과 표현 override를 정리한다. 일시정지 중 어떤 시간이 흐르는지도 결정한다.
- 중간 종료 시 연출 시작 때의 상태를 강제로 되돌리지 않고 실제 월드에 남은 상태를 재평가한다.

### 8.3 공정한 공포

| 방지할 문제 | 대안 |
| --- | --- |
| 적이 벽 뒤 실시간 Player 위치를 항상 앎 | 증거 위치·시각·신뢰도와 Room belief |
| 화면 혹은 확인 중인 CCTV에서 적 즉시 생성 | 실제 이동·유효 경로·가시성 검사 |
| 심박음이나 음악이 숨겨진 적을 탐지 | 인지한 신호와 실제 신체 상태만으로 표현 |
| 같은 위치에서 반복 충격 | Room/Family/세션 쿨다운 |
| 환경 위험으로 유일한 탈출 경로 봉쇄 | 복구 혹은 대체 경로 검증 |
| 진짜와 가짜 정보가 항상 구별 불가능 | 확인 가능한 소리의 원인과 신뢰도 표기 |
| 공포를 위해 전투 결과 무시 | 실제 피격과 전투 선택을 존중 |
| 반응 불가 피해, 카메라 강제 조작 | 징후, 대응 시간, 플레이어 이동·시점 존중 |

### 8.4 접근성

- 반복 점멸을 최소화하고 지속적인 비상등 등 대체 표현을 제공한다.
- 사운드 동적 범위, 강한 효과 볼륨, 심박·호흡음, 카메라 흔들림·왜곡 강도를 독립 조절한다.
- 필수 경보의 식별성을 보장하며 중요 소리의 자막/시각 보조를 선택 제공한다. 실제 인지 가능한 신호만 표시한다.
- 높은 대비 및 NVG 후처리 등 기존 GameSettings와 충돌하지 않도록 한다.

## 9. 구현 계획 및 검증

### 9.1 단계별 우선순위

| 단계 | 구현 내용 | 우선 연계 기능 | 완료 기준 |
| --- | --- | --- | --- |
| 1 | H01, H04, H05: 조명·공간음·정적 | PowerGenerator, GameAudioSubsystem, Footstep | 테스트 구획에서 정상/불안 대비, 효과 정리 |
| 2 | H06, H07, H03: 환경음과 간접 노출 | EnemyEnvironment, TacticalPoint, EnemyAudio | 실제 원인 일치, 순간이동 없음 |
| 3 | H08, H09, H11: 추적·기만·은신 | 기존 Enemy AI, Memory, FSM | 숨은 Player 실시간 추적 금지, 대응 가능 |
| 4 | H10, H12, H13: 장비·신체·감시 | NVG, Heartbeat, Breathing, CCTV, Scan | 실제 상태와 정보 일치, 누출·충돌 방지 |
| 5 | Director + H14, H16 | Room, 기존 연출 API | 상태 전환·예산·쿨다운·재방문·저장 |
| 6 | H15: 미션 연계 | 발전기, Room, 화재, 가스, 문 | 실제 사건 원인과 해결/복구 정책 |
| 7 | 성능·접근성·전체 갑판 통합 | 프로파일러, GameSettings, Scheduler | 최악 상황의 성능, 접근성 검증 |

가장 비용 대비 효과가 큰 첫 프로토타입은 **정상 발전기 및 공조 소리 → 조명이 약해짐 → 실제 물체 소리 → 적의 접근 또는 불발 → 회복**을 한 복도와 두세 개 Room에서 구현하는 것이다. AI 전체나 7개 층을 재작업하기 전에 감정의 대비를 검증할 수 있다.

### 9.2 디버그 로그 제안

```text
[Horror] Room=Engineering_A Visit=2 Phase=Build Pressure=0.48 Budget=0.75
[Horror] Candidate=LightInstability Valid=1 Score=0.61
[Horror] Candidate=PowerFailure Valid=0 Reason=OnlyExitPath
[Horror] Selected=LightInstability Seed=20261228
[Horror] End Event=LightInstability Result=Succeeded
```

후보 거부 사유, 실제 상태 변경, 이벤트 정리 및 압박값을 개발 모드에서 기록한다. Shipping에서는 상세 로그를 제한한다.

### 9.3 자동화 테스트 후보

| 테스트(신규 제안) | 확인 내용 |
| --- | --- |
| FPS.Horror.EventCooldown | Family 연속 발동 금지 |
| FPS.Horror.HardConstraint | 목표·보호 대상·유일 출구 차단 거부 |
| FPS.Horror.BudgetRecovery | 예산 사용/회복 및 High 동시 1개 |
| FPS.Horror.LightOverride | 정전·파괴·연출 겹침 중 강도 일관성 |
| FPS.Horror.Cleanup | EndPlay/사망/일시정지/로드 후 정리 |
| FPS.Horror.DeterministicSelection | 동일한 seed와 입력의 동일 후보 선택 |
| FPS.Horror.SignalAge | 오래된 CCTV/홀로그램 정보 표시 |
| FPS.Horror.AIKnowledgeIsolation | Director 정보가 Enemy Evidence로 누출되지 않음 |
| FPS.Horror.Accessibility | 점멸/흔들림 감소 대체 효과 동작 |

### 9.4 플레이테스트

- 사건 발생 전후 압박값과 AI 전략을 기록하되 실제 플레이어가 느낀 공포와 동일시하지 않는다.
- 긴장·억울함·감각적 피로·원인 이해·진행 막힘을 구분해 플레이테스터에게 평가받는다.
- 최초 방문/재방문, 밝은/어두운 구역, 조우/불발을 비교한다.
- 고정 스크립트 연출과 후보 기반 Director 방식의 같은 구간을 비교한다.
- 타격 횟수뿐 아니라 도주·우회·확인·대기·교전 전환, 자원 사용, 목표 포기율, 사건 빈도, FPS를 기록한다.
- 선택의 질과 몰입도가 개선되지 않았는데 충격 횟수만 증가했다면 개선으로 보지 않는다.

### 9.5 결론

우리 프로젝트의 차별점은 물리적으로 변화하는 우주정거장과 고지능 Enemy AI의 결합이다. 먼저 독립된 감각 연출을 만든 후 실제 괴물의 의도와 환경 변화가 일치하도록 연결한다. 마지막에 Director로 강도와 빈도를 조정하면 공포 장면의 순서를 외우는 게임이 아니라 위험을 추론하고 대응하는 게임으로 발전시킬 수 있다.

## 10. 출처

검색 확인일: 2026-12-28. 아래 자료를 요약했고 원본 코드·원문 장문 인용은 포함하지 않았다. GDC 발표는 세션 개요를 중심으로 확인했으며 영상 전체를 열람한 것은 아니다. EA의 일부 개발자 글은 검색 색인으로 내용을 확인했고 직접 열기에서는 접근이 제한되어 공식 출시 자료로 핵심 사실을 교차 확인했다.

### 게임 제작 사례

| ID | 출처 | 자료 종류 / 확인 내용 |
| --- | --- | --- |
| G1 | [GDC 2015 — Building Fear in Alien: Isolation](https://www.gdcvault.com/play/1021852/Building-Fear-in-Aliens) | Alistair Hope 발표 개요. 단일 적, 감각, 시청각 몰입 |
| G2 | [First Look: Behind the Terror of Alien: Isolation](https://blog.playstation.com/?p=127046) | Creative Assembly 인터뷰. 반응형 AI, 달리기·빛 노출, 적응 |
| G3 | [The Perfect Organism: The AI of Alien: Isolation](https://www.gamedeveloper.com/design/the-perfect-organism-the-ai-of-alien-isolation) | 기술 분석(2차). Director·AI, menace, 완급 및 행동 해금 |
| G4 | [Inside Dead Space #4: The Intensity Director](https://www.ea.com/able/news/inside-dead-space-4-the-intensity-director) | Motive/EA 개발자 글(검색 색인 확인). 레이어 기반 사건과 스트레스 |
| G5 | [EA — Dead Space Remake Official Launch Release, 2023](https://news.ea.com/press-releases/press-releases-details/2023/Dead-Space-Remake-of-theSci-Fi-Survival-Horror-Classic-Now-Available-on-PlayStation-5-Xbox-Series-XS-and-PC/default.aspx) | 공식 자료. Intensity Director, 재방문, 스트레스에 따른 생리 음향 |
| G6 | [Thomas Grip — 5 Ways the Creatures in SOMA Will Scare You](https://blog.playstation.com/archive/2015/09/10/5-ways-the-creatures-in-ps4-sci-fi-horror-soma-will-scare-you-witless/) | 개발자 글. 적대성, 제한 노출, 상상 유도 |
| G7 | [Frictional Games — SOMA: Behind The Sound](https://frictionalgames.com/2015-09-soma-behind-the-sound/) | 오디오 디렉터 글. 방 크기별 사운드와 공간 대비 |
| G8 | [Amnesia: The Bunker — Frictional Games 공식 상품 설명](https://store.steampowered.com/app/1944430/Amnesia_The_Bunker.html) | 개발사 제공. 추적자, 소음, 조명, 자원, 비선형 해결 |
| G9 | [GDC 2017 — The Sound of Horror: Resident Evil 7](https://www.gdcvault.com/play/1024696/The-Sound-of-Horror-Resident) | Capcom 발표 개요. 사실적 사운드, 구현 도구, 구체음악 |
| G10 | [Outlast: Survival Guide (Gamepressure)](https://www.gamepressure.com/outlast/survival-guide/zf55cb) | 비공식 플레이 가이드(2차). NVG 배터리, 은신·도주. 내부 구현 미확인 |

### UE 기술 자료

| ID | Epic Games 공식 자료 | 활용 내용 |
| --- | --- | --- |
| U1 | [UE 5.7 — Sound Attenuation](https://dev.epicgames.com/documentation/en-us/unreal-engine/sound-attenuation-in-unreal-engine?application_version=5.7) | 거리 감쇠, 공간화, 차폐 |
| U2 | [Audio Volumes](https://dev.epicgames.com/documentation/unreal-engine/audio-volumes-in-unreal-engine) | 구역별 잔향·볼륨·Ambient Zone |
| U3 | [Post Process Effects](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-effects-in-unreal-engine) | 색 보정, 노출, Volume |
| U4 | [Auto Exposure](https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine) | 노출 적응·범위 |
| U5 | [UE 5.7 — AI Perception](https://dev.epicgames.com/documentation/en-us/unreal-engine/ai-perception-in-unreal-engine?application_version=5.7) | Sight/Hearing, Stimulus 및 감지 설정 |

U2~U4는 기본 버전(열람 시 5.9) 문서의 일반 원리를 확인했다. 디테일 패널 명칭과 API 세부는 실제 5.7 에디터·엔진 헤더에서 검증해야 한다.

### 프로젝트 코드 및 문서 근거

주요 확인 경로(기준: `Source/FPS_BoranagaJin/`):

- `Public/Characters/Enemies/Decision/EnemyStrategyTypes.h`, `EnemyDecisionComponent.h`
- `Public/Characters/Enemies/Cognition/EnemyMemoryComponent.h`
- `Public/Characters/Enemies/Environment/EnemyEnvironmentTypes.h`, `EnemyEnvironmentAdapter.h`, `EnemyTacticalInteractable.h`
- `Private/Characters/Enemies/Environment/EnemyEnvironmentAdapter.cpp`
- `Public/Objects/PowerGenerator.h`, `Private/Objects/PowerGenerator.cpp`, `EmergencyLight.h`, `DestructibleLight.h`, `Room.h`
- `Public/Characters/Player/PlayerHeartbeatComponent.h`, `PlayerHeartbeatSettings.h`, `Private/Characters/Player/PlayerHeartbeatComponent.cpp`, `PlayerBreathingComponent.h`, `PlayerCameraComponent.h`
- `Public/SoundSystem/GameAudioSubsystem.h`, `Public/Items/NightVisionItem.h`, `NightVisionCameraModifier.h`
- `Public/Objects/CCTVMonitor.h`, `ScanHologram.h`, 해당 Scheduler 헤더
- `Public/Characters/Enemies/EnemyCombatNoiseSubsystem.h`, `EnemyLightSourceSubsystem.h`

기존 상세 설계서는 [3절](#3-현재-프로젝트에서-활용-가능한-기능)의 상대경로 문서 링크를 참조한다.

[G1]: https://www.gdcvault.com/play/1021852/Building-Fear-in-Aliens
[G2]: https://blog.playstation.com/?p=127046
[G3]: https://www.gamedeveloper.com/design/the-perfect-organism-the-ai-of-alien-isolation
[G4]: https://www.ea.com/able/news/inside-dead-space-4-the-intensity-director
[G5]: https://news.ea.com/press-releases/press-releases-details/2023/Dead-Space-Remake-of-theSci-Fi-Survival-Horror-Classic-Now-Available-on-PlayStation-5-Xbox-Series-XS-and-PC/default.aspx
[G6]: https://blog.playstation.com/archive/2015/09/10/5-ways-the-creatures-in-ps4-sci-fi-horror-soma-will-scare-you-witless/
[G7]: https://frictionalgames.com/2015-09-soma-behind-the-sound/
[G8]: https://store.steampowered.com/app/1944430/Amnesia_The_Bunker.html
[G9]: https://www.gdcvault.com/play/1024696/The-Sound-of-Horror-Resident
[G10]: https://www.gamepressure.com/outlast/survival-guide/zf55cb
[U1]: https://dev.epicgames.com/documentation/en-us/unreal-engine/sound-attenuation-in-unreal-engine?application_version=5.7
[U2]: https://dev.epicgames.com/documentation/unreal-engine/audio-volumes-in-unreal-engine
[U3]: https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-effects-in-unreal-engine
[U4]: https://dev.epicgames.com/documentation/en-us/unreal-engine/auto-exposure-in-unreal-engine
[U5]: https://dev.epicgames.com/documentation/en-us/unreal-engine/ai-perception-in-unreal-engine?application_version=5.7
