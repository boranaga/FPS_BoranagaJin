# FPS_BoranagaJin 사운드 시스템 분석 보고서

- 작성일: 2026-12-19
- 대상: Unreal Engine 5.7 / FPS_BoranagaJin, 로컬 작업 트리 (HEAD: `636821b`, 커밋되지 않은 변경 포함)
- 분석 범위: `Source/FPS_BoranagaJin`의 C++ 헤더·구현·호출부, `Config`의 INI, 사운드 관련 Content 파일 및 설정 테스트
- 검증 수준: 정적 코드 분석. 빌드, PIE, 패키징, 실제 청취 및 바이너리 에셋 내부 검증은 수행하지 않았다. 코드의 기본값과 BP/데이터 에셋에서 덮어쓴 런타임 값은 다를 수 있다.
- 목적: 현재 구현의 아키텍처, 데이터 흐름, 수학적 계산, 의존성, 결함 및 개선 계획을 한 문서에서 파악한다.

---

## 1. 종합 평가

현재 사운드 시스템은 하나의 재생 관리자로 모든 소리를 통제하는 구조가 아니다. 다음 네 가지 계층이 공존한다.

| 계층 | 책임 | 대표 클래스 |
| --- | --- | --- |
| 공통 사운드 서비스 | ID 기반 에셋 조회, 2D/3D/부착 재생, BGM | `UGameAudioSubsystem` |
| 도메인별 사운드 연출 | 움직임, 무기, 피격, 환경 등 고유한 수명과 파라미터 관리 | `ACharacterPlayer`, `AWeapon`, `AProjectile`, `ASiren` 등 |
| 사용자 믹싱 정책 | 카테고리별 볼륨, 전체 볼륨, 포커스 이탈 시 음소거 | `UGameSettingsSubsystem`, `UFPSGameUserSettings` |
| 게임플레이 청각 | AI가 소음에 반응하는 규칙과 위치 추정 | `UEnemyCombatNoiseLibrary`, `UEnemyCombatNoiseSubsystem`, AIController, 상태 머신 |

**핵심 판단:** 데이터 주도형 사운드 서비스의 기반과 사용자 음량 제어는 이미 존재한다. 적 음성 및 표면별 발소리의 추상화도 마련되어 있다. 하지만 실제 재생 경로는 중앙 서비스와 레거시 직접 호출로 분산되어 있고, 루프 수명 관리, 누락된 데이터 진단, 상태 전환 및 AI 소음 발생의 일관성이 부족하다. 현재의 시스템을 전면 폐기하기보다는 이러한 경계를 정립한 뒤 점진적으로 통합하는 것이 적합하다.

특히 FPS에서 **사용자가 듣는 음향과 게임 세계에서 AI가 감지하는 소음은 별개**다. 사용자 음량을 0으로 낮추어도 적이 발사 소음을 정상적으로 인식해야 하며, 반대로 연출용 UI 효과음은 AI 청각 자극을 발생시키지 않아야 한다.

## 2. 전체 구조

```mermaid
flowchart TD
    CGI[GameInstance] --> AS[GameAudioSubsystem]
    CGI --> GS[GameSettingsSubsystem]
    ACFG[GameAudioSettings / DefaultGame.ini] --> DA[GameSoundDataAsset]
    DA --> AS
    UI[BaseUIWidget / PlayerUISubsystem] --> AS
    F[FootstepComponent] --> AS
    E[EnemyAudioComponent] --> AS
    ED[EnemyAudioDataAsset] --> E
    AN[AnimNotify_Footstep] --> F
    SM[EnemyStateMachineComponent] --> E
    P[Player / Weapon / Projectile / Environment] --> D[직접 재생 / AudioComponent]
    AS --> UE[Unreal Audio Engine]
    D --> UE
    SET[FPSGameUserSettings / Settings UI] --> GS
    GS --> MIX[SoundClass / SoundMix]
    MIX --> UE
    P --> NL[EnemyCombatNoiseLibrary]
    NL --> NS[EnemyCombatNoiseSubsystem]
    NL --> H[AI Perception Hearing]
    F --> H
    H --> AI[EnemyBaseAIController]
    NS --> AI
    AI --> SM
```

| 객체 | 수명 | 의미 |
| --- | --- | --- |
| GameAudioSubsystem | GameInstance | 레벨 이동을 넘어 공통 사운드 데이터 유지 |
| GameSettingsSubsystem | GameInstance | 현재 사용자 설정을 월드 오디오 장치에 적용 |
| EnemyCombatNoiseSubsystem | World | 해당 레벨에서 발생한 소음 메타데이터만 관리 |
| EnemyAudioComponent / FootstepComponent | Actor | 캐릭터 개별 상태와 음성, 발소리 |
| UAudioComponent | 생성 방식에 따라 다름 | 이동하는 음원, 루프, 페이드, 정지 및 파라미터 제어 |
| DataAsset / DataTable | 에셋 로드 및 참조 수명 | 재생 자원과 설계 파라미터 분리 |

## 3. 중앙 SoundSystem 디렉터리 분석

다음 20개 파일이 직접적인 SoundSystem 모듈을 구성한다. 경로 기준은 `Source/FPS_BoranagaJin/{Public,Private}/SoundSystem`이다.

| 파일 | 역할 |
| --- | --- |
| SoundID.h | Blueprint 호환 `ESoundID : uint8` 식별자. Player, Weapon, Throwable, Item, Enemy, Environment, UI, Music 구분 |
| SoundData.h | `FGameSoundData`: USoundBase, 볼륨·피치, 랜덤 범위, 감쇠 및 동시 재생 설정 |
| GameAudioSettings.h | `UDeveloperSettings`, Config=Game; 전역 사운드 데이터의 소프트 참조 |
| GameSoundDataAsset.h/.cpp | ID → FGameSoundData, 프로필 → FFootstepSoundSet 조회 |
| GameAudioSubsystem.h/.cpp | 공통 재생 API, 초기화/해제, BGM 관리 |
| SurfaceTypeName.h | 표면 타입 이름과 SurfaceType1~9의 매크로 매핑 |
| FootstepSoundSet.h/.cpp | 표면별 발소리 ID 매핑과 DefaultSoundID |
| AnimNotify_Footstep.h/.cpp | AnimNotify에서 발소리 컴포넌트 찾아 호출 |
| FootstepComponent.h/.cpp | 발 위치 추적, 지면 물리 머티리얼, 3D 사운드, 선택적 AI 청각 보고 |
| EnemyAudioEvent.h/.cpp | 적 음성 이벤트 enum; cpp는 정의 헤더 include만 존재 |
| EnemyAudioDataAsset.h/.cpp | 이벤트별 음원 후보, 확률, 쿨다운, 우선순위, 반복 주기 |
| EnemyAudioComponent.h/.cpp | 상태별 음성 및 호흡, 확률·가중치 선택, 타이머 및 컴포넌트 관리 |

### 3.1 ESoundID와 FGameSoundData

ID는 에셋 경로에 직접 의존하지 않는 논리적 식별자다. 예를 들어 UI는 `UI_Click`만 전달하고 해당 음원이 어떤 Sound Wave/Cue/MetaSound인지 알 필요가 없다.

`FGameSoundData`의 필드:

| 필드 | 기본값 | 의미 |
| --- | --- | --- |
| Sound | nullptr | 재생할 USoundBase 계열 에셋 |
| VolumeMultiplier | 1 | 기준 음량 배율 |
| PitchMultiplier | 1 | 기준 피치 배율 |
| RandomVolumeRange | 0 | 기준 음량에 더하는 균등 난수의 반폭 |
| RandomPitchRange | 0 | 기준 피치에 더하는 균등 난수의 반폭 |
| Attenuation | nullptr | 거리 감쇠 및 공간화 설정 에셋 |
| Concurrency | nullptr | 동시 재생 제한·해결 정책 에셋 |

현재 난수 계산은 곱셈이 아닌 덧셈이다.

$$V=V_0+U(-r_v,r_v),\qquad P=P_0+U(-r_p,r_p)$$

예를 들어 기본 볼륨 0.8, 범위 0.1이면 0.7~0.9에서 음량을 선택한다. 독립적인 균등분포를 가정하면 평균은 기본값, 분산은 각 범위의 제곱을 3으로 나눈 값이다. 반복 발소리가 기계적으로 동일하게 들리는 것을 줄일 수 있다.

현재 입력에 ClampMin 메타데이터나 런타임 유한성/범위 검사가 없다. 랜덤 범위가 기본 음량보다 크면 음량이 음수가 될 수 있고, 피치가 0 이하가 되는 등 의도하지 않은 요청을 엔진으로 전달할 수 있다. 실제 엔진 처리와 별개로 데이터 검증을 추가하는 것이 바람직하다.

ID가 enum으로 고정된 것은 타입 안정성과 검색 편의 측면에서 유리하다. 그러나 무기 종류와 음성 Variation이 늘어날 때 enum의 수정 및 에디터 에셋 참조 관리가 필요하며, 기존 값의 순서 변경/삭제는 직렬화된 참조에 영향을 줄 수 있다. 규모가 증가하면 GameplayTag 또는 이벤트 데이터 에셋 ID를 검토할 수 있다.

### 3.2 UGameAudioSettings / UGameSoundDataAsset

`Config/DefaultGame.ini:22~23`:

```ini
[/Script/FPS_BoranagaJin.GameAudioSettings]
SoundDataAsset=/Game/BORANAGA/Sound/GameSoundDataAsset.GameSoundDataAsset
```

1. Subsystem 초기화 시 `GetDefault<UGameAudioSettings>()`로 설정을 읽는다.
2. `SoundDataAsset.LoadSynchronous()`로 지정 에셋을 동기 로드한다.
3. 이후 SoundDataMap을 통해 ID를 조회한다. None 또는 등록되지 않은 ID는 실패한다.
4. FootstepSoundSets에서는 FootstepProfile을 찾고 표면별 ID 또는 프로필 기본 ID를 반환한다. 프로필 자체가 없으면 None이다.
5. Subsystem 종료 시 BGM을 정지하고 데이터 에셋 참조를 해제한다.

설정의 외부 참조는 소프트 참조지만 `FGameSoundData` 내부의 Sound/Attenuation/Concurrency는 하드 참조이다. 따라서 중앙 데이터 에셋을 초기화 때 로드하면 참조된 사운드 자원이 함께 로드될 수 있다. 대규모 콘텐츠에서 시작 시간·메모리 비용을 측정한 후 에셋 번들 혹은 필요한 범위별 비동기 로딩을 고려해야 한다. Sound Wave의 실제 PCM 데이터가 모두 즉시 메모리에 상주한다고 단정할 수는 없다.

### 3.3 UGameAudioSubsystem 공개 인터페이스

| API | 내부 UE 호출 | 특징 |
| --- | --- | --- |
| PlaySound2D(ID) | UGameplayStatics::PlaySound2D | 공간 위치를 사용하지 않는 일회성 UI 등에 적합; Concurrency와 랜덤 배율 전달 |
| PlaySoundAtLocation(ID, Location) | SpawnSoundAtLocation | 고정 위치 3D 음원, AudioComponent 반환, 자동 파괴 |
| PlaySoundAttached(ID, AttachComponent) | SpawnSoundAttached | 상대 위치/회전 0, 대상에 부착, 부착 대상 파괴 시 정지, 자동 파괴 |
| PlayBGM(ID, FadeInDuration=1) | SpawnSound2D + FadeIn | CurrentBGMComponent 관리; 레벨 전환 유지 옵션 사용 |
| StopBGM(FadeOutDuration=1) | Stop / FadeOut | 즉시 정지 또는 페이드 후 참조 해제 |
| PlayFootstepSound(Profile, Surface, Location) | ID 조회 → PlaySoundAtLocation | 발소리 공통 경로 |

근거: `Private/SoundSystem/GameAudioSubsystem.cpp:9~183`.

PlaySound2D는 반환값이 없고 위치/부착 버전은 컴포넌트 포인터를 반환한다. 짧은 효과음에는 적합하지만 호출부에서 루프를 여러 개 생성하면 기존 음원 정지 및 파괴 책임은 호출부가 가진다. 현재 ID 외에 소켓, 상대 오프셋, 볼륨/피치 추가 배율, 요청자, 카테고리, 재생 실패 사유 등 공통 요청 파라미터는 없다.

### 3.4 BGM

PlayBGM은 기존 트랙이 있다면 1초간 FadeOut한 뒤 참조를 제거하고, 새로운 트랙을 SpawnSound2D로 만든다. 랜덤 배율 대신 고정 VolumeMultiplier/PitchMultiplier를 사용한다. FadeIn 목표에도 VolumeMultiplier를 전달한다.

- 새 트랙의 생성이 실패하면 이전 트랙은 이미 페이드 중이므로 음악이 사라질 수 있다.
- 동일 ID의 반복 요청을 차단하는 로직이나 현재 BGM ID, 전환 상태는 없다.
- 레벨 간 유지가 설정되어 있으므로 맵 전환 시 음악 정책이 필요하다.
- 생성 배율과 FadeIn 목표의 곱셈 여부를 엔진의 실제 출력으로 검증해야 한다(예: 0.5가 기대치 0.5인지 0.25인지).
- C++ 검색상 PlayBGM 외부 호출부는 확인되지 않았다. BGM_MainMenu, BGM_Gameplay, BGM_Combat ID가 존재한다고 실제 자동 전환이 동작한다는 뜻은 아니다.

권장: 음악 상태 머신, 동일 트랙 유지, 전환/중단 경로 명시, 실제 믹싱 값과 레벨 이동 회귀 테스트.

## 4. 발소리 시스템

```mermaid
sequenceDiagram
    participant N as AnimNotify_Footstep
    participant F as FootstepComponent
    participant W as World Collision
    participant S as GameAudioSubsystem
    participant H as AI Hearing
    N->>F: PlayFootstep(FootSocketName)
    F->>W: 지면 LineTrace (Physical Material 반환)
    W-->>F: SurfaceType, ImpactPoint
    F->>S: PlayFootstepSound(Profile, Surface, ImpactPoint)
    S->>S: SoundID 및 FGameSoundData 조회 → 3D 재생
    opt bReportNoise
        F->>H: ReportNoiseEvent
    end
```

### 4.1 탐색 및 데이터

UAnimNotify_Footstep::Notify는 메시와 Owner를 검사하고 Owner의 UFootstepComponent를 찾아 설정된 FootSocketName으로 호출한다. 컴포넌트는 APawn 소유자를 캐싱한다. 발소리는 Tick 기반이 아니라 애니메이션 접지 이벤트에 의해 발생한다.

| 필드 | C++ 기본값 |
| --- | --- |
| FootstepProfile | Player |
| TraceStartOffset | 10 cm |
| TraceDistance | 50 cm |
| Trace channel | ECC_Visibility |
| bReportNoise | false |
| NoiseLoudness | 1 |
| NoiseMaxRange | 1000 cm |
| NoiseTag | Footstep |

소켓이 유효하면 FootstepMesh의 소켓 월드 위치, 아니면 Pawn의 중심 위치를 사용한다. Trace 시작점은 발 위치 + 월드 Z 10, 끝점은 발 위치 - 월드 Z 50이다. 자기 자신을 제외하고 PhysicalMaterial을 반환하도록 설정한다. 지면 검출에 실패하면 재생 및 AI 보고 모두 하지 않는다. 지면 물리 머티리얼이 없으면 SurfaceType_Default를 반환한다.

### 4.2 실제 연결과 문제

- ACharacterPlayer 생성 시 컴포넌트를 만들고 BeginPlay에서 `SetFootstepMesh(HandsMesh)`를 호출한다. FPS 손 메시의 발 소켓 부재 시 중심점에서 50cm만 아래로 검사하게 되어 바닥을 놓칠 수 있다. 코드에는 TODO도 있다. 전신 메시 또는 커스텀 이동 컴포넌트의 캡슐 바닥/접지 위치와 연결하는 것을 권장한다.
- AEnemyBase는 BeginPlay에서 `GetMesh()`를 할당한다. FootstepProfile은 공용 컴포넌트 기본값이 Player이므로 적 전용 프로필이 BP에서 설정되어 있는지 검증해야 한다.
- `bReportNoise=false`는 양쪽 모두 공통 기본값이다. 플레이어 발소리가 AI에게 들리지 않는다면 첫 확인 대상이다.
- 실제 사운드 재생 실패와 무관하게 bReportNoise가 켜져 있으면 청각 자극을 보낼 수 있다. 이는 음향과 게임플레이 분리 관점에서 적절하다.
- 애니메이션 재생/LOD/Notify 실행 여부, 공중·미끄러짐 중 Notify, 서로 다른 메시의 중복 Notify 및 잘못된 소켓을 검증해야 한다. 멀티플레이 권한 정책이 명시되지 않은 발소리 ReportNoiseEvent도 점검 대상이다.
- 표면별 ID가 None이거나 프로필이 없으면 경고 없이 재생되지 않는다. 일반 바닥, 금속, 유리 및 미등록 표면에 대해 테스트가 필요하다.

근거: `AnimNotify_Footstep.cpp`, `FootstepComponent.cpp:14~170`, `FootstepSoundSet.cpp`, `CharacterPlayer.cpp:103,225~228`, `EnemyBase.cpp:30~57`.

## 5. 적 음성 및 호흡 시스템

### 5.1 이벤트와 데이터

`EEnemyAudioEvent`는 IdleVocal, PatrolVocal, Investigate, Alert, ChaseStart, ChaseVocal, Attack, PainLight, PainHeavy, Flee, Hide, Recover, Death를 정의한다. 음성 이벤트를 게임 상태와 독립된 의미 단위로 표현한다.

`UEnemyAudioDataAsset::EventDataMap`은 이벤트별 `FEnemyAudioEventData`를 저장한다.

| 속성 | 기본값 | 기능 |
| --- | --- | --- |
| Variations | 빈 배열 | SoundID와 Weight 후보 목록 |
| Weight | 1 | 후보 상대 선택 확률 |
| PlayProbability | 1 | 이벤트 자체 재생 확률 |
| CooldownMin/Max | 2/5초 | 같은 이벤트 재요청 제한 |
| Priority | 10 | 현재 음성 인터럽트 비교 기준 |
| bInterruptLowerPriority | false | 낮은 우선순위 음성을 끊을지 결정 |
| AmbientIntervalMin/Max | 3/7초 | 반복 음성의 타이머 간격 |

### 5.2 PlayEvent 실행 순서

1. None 및 월드, 이벤트별 NextAllowedPlayTimes 검사
2. 이벤트 데이터 조회
3. PlayProbability 확률 검사
4. 현재 음성의 재생/우선순위 검사. 재생 중이면 새 이벤트의 interrupt 옵션과 엄격히 더 높은 Priority 필요
5. SelectWeightedSound_1로 후보 선택
6. PlayVocalSound: 이전 컴포넌트의 완료 콜백 해제 및 정지 → GameAudioSubsystem::PlaySoundAttached로 적 RootComponent에 부착
7. 새 컴포넌트의 Priority/Event 기록 및 OnAudioFinished 연결
8. LastPlayedSounds 및 NextAllowedPlayTimes 갱신

### 5.3 가중치 수학

후보 집합 C의 유효 가중치가 모두 양수라면:

$$P(i)=\frac{w_i}{\sum_{j\in C}w_j}$$

예를 들어 가중치가 1, 2, 3인 세 음원은 각각 1/6, 2/6, 3/6 확률로 선택된다.

`SelectWeightedSound_1`은 None/0 이하를 제외하고 가능하면 직전 SoundID를 제외한 뒤 누적 가중치에서 균등 난수를 빼는 방식이다. 후보가 모두 제외되면 다시 유효 후보 전체로 대체한다. 직전 소리가 가중치 3인 후보였다면 다음 후보 확률은 1/3과 2/3으로 재정규화된다. O(n) 시간, 후보 포인터 배열 O(n) 추가 메모리를 사용한다.

`SelectWeightedSound_2`는 누적 가중치 W에 대해 새 항목을 w/W 확률로 교체하는 가중 Reservoir 방식으로 O(n) 시간, O(1) 추가 메모리이며 직전 소리를 fallback으로 보존한다. 현재 PlayEvent에서는 _1만 호출한다.

재생 확률, 우선순위, 쿨다운을 통과한 경우에만 위 선택 확률이 성립한다. 실제 재생 횟수는 데이터뿐 아니라 다른 음성에 의해 제한된다.

$$t_{next}=t_{now}+U(\min(c_1,c_2),\max(c_1,c_2))$$

쿨다운은 이벤트마다 독립적으로 저장되고 월드 시간 기준이다. Ambient는 한 번짜리 타이머를 매 재생 시도 후 다시 예약한다. 따라서 Tick 없이 임의 간격으로 시도할 수 있다. 쿨다운과 Ambient 간격이 겹치면 일부 시도가 건너뛰어지는 구조다.

### 5.4 상태별 연출

> 2026-12-30 갱신: 표의 호흡 Intensity와 아래의 루프 방식 호흡 설명은 이전 코드의 기록이다. 해당 코드는 삭제했고, 숨소리는 `UEnemyBreathingComponent`가 맡는다. [EnemyBreathing_System.md](EnemyBreathing_System.md)를 참고한다.

| 상태 | 순간 음성 | 반복 음성 | 호흡 Intensity |
| --- | --- | --- | --- |
| Idle | 없음 | IdleVocal | 0.2 |
| Patrol | 없음 | PatrolVocal | 0.3 |
| Investigate / TrackBlood | Investigate | 중지 | 0.45 |
| Chase | ChaseStart | ChaseVocal | 0.9 |
| Attack | 실제 공격 NotifyAttack | 중지 | 1.0 |
| Flee | Flee | 중지 | 1.0 |
| Hide | Hide | 중지 | 0.55 |
| Recover | Recover | 중지 | 0.75 |
| Dead | NotifyDeath에서 Death | 중지 | 호흡 종료 |
| EvadeImpact / BreachDoor | 명시적 switch 분기 없음 | 이전 Ambient 유지 가능 | 기본값 0.3 |

피해량이 25 이상이면 PainHeavy, 양수이며 25 미만이면 PainLight를 요청한다. 사망 시 Ambient 타이머 정지, 기존 Vocal 정지, Death 요청, 호흡 중지 순서다. Death 역시 확률/쿨다운/후보 검사에 실패할 수 있다.

호흡은 BreathingSoundID가 None이 아니고 소유자가 유효할 때만 AudioSubsystem을 통해 부착한다. 별도의 BreathingAudioComponent로 Vocal과 병행할 수 있고, `SetFloatParameter("Intensity", Clamp(Intensity,0,1))`로 사운드에 상태 강도를 전달한다. 실제 변화는 해당 Sound/MetaSound에 Intensity 입력과 루프가 설정되어 있어야 작동한다.

### 5.5 발견 사항

| 중요도 | 근거와 영향 |
| --- | --- |
| 높음 | `EnemyStateMachineComponent::EnterState(Chase)`와 `EnemyAudioComponent::HandleStateAudio(Chase)`가 모두 ChaseStart를 요청한다. 양수 쿨다운 등으로 차단될 수 있지만 확률 재시도/중복 요청이 발생한다. 이벤트 소유자를 한 곳으로 정해야 한다. |
| 높음 | PlayVocalSound가 void라 재생 실패해도 PlayEvent에서 LastPlayedSounds와 쿨다운을 갱신하고 true를 반환한다. 누락 에셋, Concurrency 거절 등의 경우 실패한 재생이 성공으로 기록될 수 있다. bool/결과 구조를 반환하도록 개선한다. |
| 중간 | CurrentState 기본값 Idle이고 BeginPlay에서 Idle을 다시 SetState하면 동일 상태 early return으로 첫 EnterState 및 NotifyStateChanged가 실행되지 않는다. 처음부터 Patrol인 경우도 컴포넌트 BeginPlay 순서와 Enemy 캐싱 시점을 확인해야 한다. 명시적 초기 상태 진입이 필요하다. |
| 중간 | EvadeImpact/BreachDoor 상태의 Ambient 정책이 없다. 이전 Chase/Idle 음성이 계속 예약될 수 있다. |
| 중간 | 컴포넌트에 EndPlay/OnUnregister의 명시적인 타이머·Vocal·Breathing 정리 구현이 없다. UObject/Actor 기본 수명에 의존하는 부분과 재사용·비활성화 경로를 검증해야 한다. |
| 중간 | BreathingAudioComponent가 유효하기만 하면 재시작하지 않는다. 루프 에셋이 종료되거나 정지된 상황의 복구 정책이 필요하다. |
| 낮음 | Ambient interval의 역전·0 이하 런타임 값 검증 없음. _2 미사용 및 Alert 이벤트의 활성 C++ 호출부 미확인. |

근거: `EnemyAudioComponent.cpp`(PlayEvent, PlayVocalSound, HandleStateAudio, NotifyDeath, UpdateBreathingFromState), `EnemyStateMachineComponent.cpp:243~280,1025~1100,1199~1201,2517~2519,2766~2768`, `EnemyStateMachineComponent.h:239`.

## 6. 플레이어 이동 사운드

발소리 이외의 이동 연출은 중앙 SoundID가 아닌 `Public/Data/PlayerSoundData.h`의 `UPlayerSound_DataAsset`과 `FPlayerSoundData`를 사용한다. 해당 에셋 파일 `Content/GameAttributes/DataAssets/DA_PlayerSound.uasset`이 존재한다. CharacterPlayer의 실제 BP 할당 여부는 별도 확인 대상이다.

FPlayerSoundData는 Sound, Debug 옵션, 속도→볼륨/피치 매핑 여부와 각각의 입력·결과 FFloatInterval을 저장한다. 기본 속도 범위 0~1000 cm/s, 볼륨/피치 결과 범위 0~1, 매핑 활성이다.

속도 s를 입력 구간 [a,b], 출력 구간 [c,d]로 매핑하면(a<b):

$$\alpha=\operatorname{clamp}\left(\frac{s-a}{b-a},0,1\right),\quad y=c+\alpha(d-c)$$

매핑을 비활성화하면 배율은 1이다. 예를 들어 속도 구간 0~1000, 음량 범위 0.3~1이면 속도 500에서 0.65다. 피치도 독립 구간으로 같은 계산을 사용한다.

| 이동 이벤트 | 음원 선택/재생 | 특징 |
| --- | --- | --- |
| OnJump | PrimaryJumpSound, SpawnSoundAttached | Velocity.Size() |
| OnWallJump | PrimaryJumpSound, SpawnSoundAttached | 전용 음원 대신 점프 데이터 재사용 |
| OnLand(ZSpeed) | LandSound, SpawnSoundAttached | abs(ZSpeed)로 착지 강도 |
| OnDash | DashSound, SpawnSoundAttached | 속도 매핑 |
| OnWallRun | WallRunAudioComponent | 고정 컴포넌트 Play, 종료 0.4초 FadeOut |
| OnSlide | SlideAudioComponent | 직전 슬라이드 종료 0.75초 이내 SkipStart=true, 종료 0.4초 FadeOut |

두 지속 컴포넌트는 생성자에서 Root에 부착되고 AutoActivate=false이다. BeginPlay에서 DataAsset의 Sound를 설정하고 OnAudioPlaybackPercent를 구독한다. 재생 중 콜백에서 GetActualVelocity().Size()를 이용하여 VolumeMultiplier/PitchMultiplier를 다시 기록한다. MovementComponent의 점프·벽달리기·슬라이드·착지·대시 델리게이트가 CharacterPlayer의 핸들러로 연결된다.

위험 및 개선:

- BeginPlay의 `checkf(PlayerSound_DataAsset,...)`는 데이터가 할당되지 않았을 때 개발 빌드에서 중단되는 경로이며, 이후 포인터 직접 역참조도 존재한다. 필수 데이터 검증과 오류/대체 처리 필요.
- 직접 VolumeMultiplier/PitchMultiplier 멤버 변경이 재생 중 활성 사운드까지 전달되는지, PlaybackPercent가 실제 MetaSound/압축 설정에서 발생하는지 검증한다. 명시적 SetVolumeMultiplier/SetPitchMultiplier 또는 사운드 파라미터 갱신을 권장한다.
- 기본 피치 범위의 하한 0, 퇴화/역전된 속도 구간을 검증한다. 디버그가 켜진 점프 경로의 GEngine 검사도 일관되지 않다.
- DoubleJumpSound 및 적 유형별 HitSound 필드는 데이터에 남아 있으나 활성 C++ 소비 경로는 확인되지 않았다. OnDamaged는 TODO 상태이다.
- 슬라이드/벽달리기 루프는 이동 리셋, 사망, 포제션 해제, 레벨 이동 중에도 반드시 정지되는지 확인한다.
- 중앙 사운드 서비스의 볼륨/피치 랜덤화와 정책을 거치지 않지만 엔진 SoundClass에서 음량 조절을 받는 것은 가능하다.

근거: `CharacterPlayer.cpp:131~137,203~241,599~755,932~955,1068~1073`, `PlayerSoundData.h`.

## 7. 무기, 투사체와 투척 사운드

### 7.1 일반 무기

`PlayerWeaponPrimaryDataAsset.h`의 FireSound_L/R/Skill 등의 소프트 참조를 무기 로드 경로에서 해석하여 `FWeaponFireParams`에 전달한다. Weapon.cpp에서 각 발사 방식은 실제 발사 처리 후 FireSound가 있으면 플레이어 Actor 위치로 `PlaySoundAtLocation`을 호출한다. 중앙 SoundID와 별도 경로이다.

충전/타깃 탐색 루프는 `PlayWeaponSound(USoundBase*)` → SpawnSoundAttached로 생성하고 WeaponAudioComponent에 저장한다. StopWeaponSound로 중지한다. WeaponTargeting.cpp에는 탐색 루프, 타깃 고정음, 별도의 발사 처리 및 종료 경로가 있다.

AI 발사 소음은 ReportFiringSoundToAI에서 WeaponMesh의 Muzzle 소켓, MuzzlePoint 또는 Actor 위치 순으로 위치를 선택하고 Shooter를 Character 또는 무기 자체로 지정한다. 네 일반 발사 경로에서 호출하며 펠릿마다 발사 소음을 보내지 않도록 되어 있다. 재장전은 ReportReloadingSoundToAI가 직접 Hearing에 Reloading 태그를 전달한다.

| 기본 AI 파라미터(Weapon.h) | 값 |
| --- | --- |
| FiringSoundLoudness | 2.0 |
| FiringSoundRange | 3000 cm |
| ReloadingSoundLoudness | 0.5 |
| ReloadingSoundRange | 800 cm |

재생 위치(플레이어 중심)와 Hearing 위치(총구)의 차이는 근거리 공간화에서 체감될 수 있다. 별도 WeaponTargeting.cpp의 발사음 경로에 일반 ReportFiringSoundToAI 호출이 보이지 않으므로 해당 경로에서 상위 발사 처리로 소음이 이미 발생하는지 이벤트 단위로 검증할 필요가 있다.

PlayWeaponSound는 기존 컴포넌트를 정리하기 전에 포인터를 덮어쓸 수 있고 StopWeaponSound는 nullptr 검사만 하며 포인터를 초기화하지 않는다. 여러 루프가 겹칠 가능성이 있으므로 역할별 루프 핸들과 IsValid 검사 및 종료 처리를 권장한다.

근거: `Weapon.cpp:445~447,655~657,1118~1121,1231~1236,1540~1543,1647~1652,1911~1958,2395~2409`, `WeaponTargeting.cpp:490,544,604,641,926,1017,1060,1136`, `Weapon.h:470~485`.

### 7.2 일반 투사체 / 투척 투사체의 표면별 충돌음

ProjectileData와 ThrowableWeaponProjectileData의 HitSound_Default/Metal/Glass/Enemy/Energy를 각 Projectile로 복사한다. `PlaySoundAtLocationByMaterial`은 EPhysicalSurface switch로 음원을 정한 뒤 충돌 지점에서 직접 재생한다.

| 매크로 / SurfaceType | 선택 사운드 |
| --- | --- |
| SURFACE_DEFAULT / SurfaceType1 | HitSound_Default |
| SURFACE_METAL / SurfaceType2 | HitSound_Metal |
| SURFACE_GLASS / SurfaceType3 | HitSound_Glass |
| SURFACE_ENEMY / SurfaceType4 | HitSound_Enemy |
| SURFACE_ENERGY / SurfaceType5 | HitSound_Energy |
| SURFACE_HEAD/BODY/LEFT_ARM/RIGHT_ARM / SurfaceType6~9 | HitSound_Enemy |
| 그 외(엔진 SurfaceType_Default 포함) | 현재 switch에서 재생 없음 |

`SurfaceTypeName.h`의 SURFACE_DEFAULT는 UE의 SurfaceType_Default와 동일하지 않다. 현재 switch의 default 분기는 음원이 없으므로 미등록 표면 또는 기본 물리 머티리얼에서 충돌음이 누락될 수 있다. FootstepSoundSet와 달리 실제 fallback 동작이 존재하지 않는다. 두 클래스에 동일한 switch가 중복되어 있으므로 표면별 공통 조회 유틸리티로 통합하는 것이 좋다. 프로젝트 Config의 표면 이름 등록 및 각 PhysicalMaterial의 실제 Surface Type도 에디터에서 확인해야 한다.

일반 Projectile은 피격 위치와 이동 방향, ProjectileOwner, Loudness/Range를 ReportImpactNoiseToAI로 별도 전달한다. 최초 리코셰 전인 경우만 방향으로 발사원 추정을 허용한다. 투척 Projectile의 충돌은 OnHit와 Bounce의 중복 보고를 시간 0.12초 이내, 위치 100cm 이내 조건으로 억제하며 방향으로 최초 투척원을 추정하지 않는다. 두 클래스의 충돌음 직접 재생 자체도 중복 호출되지 않는지 확인해야 한다(소음 보고 억제와 실제 음원 재생 억제는 별개).

근거: `Projectile.cpp:387,626,711,949~974,1040,1099,1237,1622~1639`, `ThrowableWeaponProjectile.cpp:517,573,780~805,1136~1178,1200`.

### 7.3 투척 무기

- AThrowableWeapon은 FireSound를 PrimaryDataAsset으로부터 FireParams에 저장하여 실제 던지기 경로에서 재생한다.
- `ReportFiringSoundToAI`와 `ReportReloadingSoundToAI`는 함수는 존재하지만 내부가 모두 주석 처리되어 있어 던지는 행동 자체의 AI 소음은 현재 이 함수에서 발생하지 않는다. 의도한 은밀한 투척인지 기능 공백인지 설계 결정 필요.
- AThrowableWeaponProjectile은 착지/반사 충돌음 외에도 실제 Payload에 따라 DetonationSound, FlashSound, SmokeStartSound를 직접 재생한다.
- Payload 활성 소음은 `ReportPayloadActivation`을 통해 동일한 AI Hearing 경로에 전달한다. 충돌과 활성 모두 ProjectileHitNoiseLoudness/Range를 사용하므로 폭발/섬광/연막 등의 고유 소음 설정을 분리할 수 있다.
- ProjectileOwner를 사용하여 풀에 반환될 Projectile의 일시적 Actor 수명과 AI 이벤트를 가능한 한 분리한다. 실제 재사용 시 쿨다운/중복 방지 상태 초기화도 테스트해야 한다.

근거: `ThrowableWeapon.cpp:240,356,1614~1617,1708~1712,1783~1786,2134~2159`, `ThrowableWeaponProjectile.cpp:1158~1178,1405,1431,1462`.

## 8. AI Hearing (게임플레이 청각)

### 8.1 구조

AI 청각 자극은 실제 오디오 장치의 음파를 분석하지 않는다. C++에서 명시적으로 이벤트를 UAISense_Hearing에 보고하는 설계이다.

| 생산자 | 이벤트 | 수신 처리 |
| --- | --- | --- |
| Weapon | Gunshot | 전투 소음 메타데이터, 총성 추정 |
| Projectile | ProjectileImpact | 충돌 위치와 비행 방향, 위협 판단 |
| ThrowableWeaponProjectile | ProjectileImpact / PayloadActivation | 충돌 또는 효과 발동, 방향 추정 제한 |
| FootstepComponent | Footstep | 일반 청각 자극(옵션) |
| Weapon | Reloading | 일반 청각 자극 |
| Variant_Shooter | MakeNoise | 템플릿 독립 경로; 실제 본 게임 사용 여부 미확인 |

UEnemyCombatNoiseLibrary는 BlueprintFunctionLibrary로 ReportGunshot, ReportProjectileImpact, ReportPayloadActivation을 제공한다. 내부 EmitCombatSound는 컨텍스트/Instigator/양수 Loudness와 MaxRange, GameWorld 및 NM_Client 제외를 검사한다. WorldSubsystem에 메타데이터를 등록한 뒤 그 Tag로 UAISense_Hearing::ReportNoiseEvent를 한 번만 호출한다. AI 개체 전체를 직접 순회하지 않는다.

### 8.2 메타데이터 저장소

`FEnemyCombatNoiseEvent`: Type, Location, TravelDirection(정규화), bMayInferSourceFromTravel, Loudness, MaxRange, TimeSeconds, 약한 Instigator 참조.

`UEnemyCombatNoiseSubsystem`:

- Tag는 CN_0000~CN_4095 슬롯 순환으로 FName 개수를 최대 4096으로 제한한다.
- 수명 5초, 등록 64회마다 만료 데이터 삭제.
- ResolveNoise는 존재/수명/Instigator 동일 여부 및 위치 차이 5cm 이내를 검사한다.
- 만료되거나 잘못된 Combat Tag는 일반 소음으로 해석하지 않는 방식으로 잘못된 위치 추적을 방지한다.
- 극단적으로 5초 이내 4096회 이상 이벤트가 발생하면 슬롯 재사용 가능; 같은 Instigator/거의 같은 위치이면 오래된 이벤트와 새로운 이벤트를 구별 못 할 여지가 있다. 성능 테스트로 검증한다.

### 8.3 AIController 수신 및 상태 전환

AEnemyBaseAIController는 DataTable/Settings 기반으로 HearingRange, LoSHearingRange, StimulusMaxAge, affiliation을 구성한다. 성공적으로 감지된 자극만 처리하고 죽은 적, 자기 자신, 옵션에 따른 Enemy 태그 소음을 제외한다. Combat Tag의 payload를 해석해서 상태 머신에게 전달하며 기존 Firing/ProjectileHit 태그도 호환한다.

일반 발소리·재장전 등은 기존 확정된 플레이어 위치 기억이나 Chase/Attack/방어 상태 등을 덮어쓰지 않는 경우에만 HeardLocation을 기록하고 Investigate로 전환한다. 청각만으로 TargetActor를 직접 설정하지 않는 점이 중요하다.

### 8.4 가청성과 위치 추정 모델

엔진 Hearing의 1차 범위 필터 이후, 상태 머신 TryHearCombatNoise에서 자체 필터를 한 번 더 수행한다. 거리 단위는 UE 기본 cm.

$$R_{eff}=\min(R_{combat}, R_{event}\cdot L),\qquad A=\operatorname{clamp}(1-d/\max(R_{eff},1),0,1)$$

적 위치 + Z 75cm에서 소음 위치까지 거리 d를 측정한다. 거리 초과 시 즉시 실패한다. Visibility LineTrace가 중간 장애물에 막히면 감쇠 배율 k를 적용한다(소음 위치 35cm 이내의 벽 충돌은 장애물로 간주하지 않음).

$$A_{occluded}=A\cdot k$$

| EnemyStateMachineSettings 기본값 | 값 |
| --- | --- |
| CombatHearingRange | 3500 cm |
| OccludedSoundMultiplier | 0.55 |
| MinimumAudibility | 0.06 |

예: 이벤트 범위 3000, Loudness 2, 청취 거리 1750이라면 R_eff=3500, A=0.5, 차폐 시 0.275이다. 최소 임계값 0.06을 넘는다. 이는 **상태 머신의 자체 계산 예시**이며 엔진 Hearing 1차 필터의 감지 결과까지 보장하지 않는다.

EstimateGunshotLocation은 Audibility에 따라 최대~최소 오차 반경을 보간하며, 수평 방위각·거리를 확률적으로 교란한 후 NavMesh에 위치 투영을 시도한다. 최근 총성 기억이 있으면 새 추정치를 기존에 0.35 가중치로 섞는다. 충돌 방향을 사용할 수 있는 경우에는 역방향 직선에 추정 위치를 투영하여 측면 오차를 보정하되 최대 보정량 및 기억 조건을 만족해야 한다. 충돌 위치만으로 실제 플레이어 위치를 그대로 노출하지 않는다.

충돌 자극도 거리/차폐/쿨다운에 따라 판단하며 이미 근거리 시야가 확보된 추격이나 방어 상태를 보호한다. 일반 청각 이벤트에는 이 추가 combat 감쇠 모델이 적용되지 않는다.

**오디오 엔진의 SoundAttenuation과 AI의 OccludedSoundMultiplier는 서로 독립이다.** 하나의 물리 모델을 사용해야 할 필요는 없지만, 맵에서 플레이어가 기대하는 적 반응의 일관성을 위해 설계 기준과 테스트를 갖춰야 한다.

근거: `EnemyCombatNoiseLibrary.cpp:9~71`, `EnemyCombatNoiseSubsystem.h/.cpp`, `EnemyBaseAIController.cpp:126~136,297~383`, `EnemyStateMachineComponent.cpp:2850~3159`, `EnemyStateMachineSettings.h:193~199`.

## 9. 환경, 파괴 및 기타 소리

| 클래스 / 파일 | 재생 및 수명 | 중앙 서비스 사용 |
| --- | --- | --- |
| ADestructibleObject | BreakSound를 파괴 지점에서 재생; 화재 시작 효과 및 FireLoopSound를 Root에 부착; ActiveFireLoopSound 정지/참조 해제 | 아니오 |
| AExplosiveDestructibleObject | 폭발 발생 지점에서 폭발음 재생 | 아니오 |
| AGasPipe | FlowLoopSound: 손상 없고 공급 중인 파이프에서, 청취자가 가청 거리 안일 때만 파이프의 가장 가까운 지점에 루프 1개. LeakLoopSound: 구멍마다 루프 1개. 공급 차단, 파괴, 수리와 연동 | 아니오 |
| ASiren | IntactMesh의 고정 SirenAudio 컴포넌트; AutoActivate=false, AutoDestroy=false; 상태에 따라 Play/Stop | 아니오 |
| ASirenTriggerVolume / ARoom | 환경 조건에 따라 Siren 활성화에 기여하는 간접 경로 | 해당 없음 |
| ASaveCheckPoint | 활성화 시 EffectLocation에 ActivationSound 재생 | 아니오 |

GasPipe의 분사음은 구멍 수만큼 루프를 만들지만, 구멍이 추가되어도 기존 루프는 끊기지 않고 이어진다(2027-01-02 갱신). 동시에 들리는 수는 `SCon_GasLeak`(5개)과 `SCon_GasFlow`(3개)가 가까운 순서로 제한한다. DedicatedServer에서는 재생하지 않는다. 음원은 `Tools/Gas/make_gas_sounds.py`로 합성하고 `import_gas_sounds.py`로 가져오며, 거리와 음량은 `Content/BORANAGA/Sound/Gas` 에셋과 BP의 `Gas|Audio`에서 조절한다. 테스트: `FPS.GasPipe.Sound`, `FPS.GasPipe.FlowPlace`, `FPS.GasPipeRuntime.Hear`.

Siren은 회전하는 조명 Pivot이 아닌 IntactMesh에 오디오를 붙인다. 수동 활성 또는 여러 트리거 소스 집합에 의해 활성 상태를 계산하며 파괴되면 비활성화한다. DedicatedServer 재생 방지, Sound 누락 시 경고, 중복 Play 방지가 구현되어 있다. 실제 에셋이 루프가 아니면 부드러운 지속 사이렌을 보장할 수 없다. EndPlay 정리 경로가 존재한다. Authority에서 바뀌는 상태가 각 클라이언트로 복제되어 재생되는지 멀티플레이가 필요할 때 확인한다.

환경 소리의 실제 재생 호출과 AI Hearing 보고는 구분된다. 조사한 환경 직접 재생 지점에서 사이렌/가스 누출/파괴가 자동으로 청각 자극을 발생시키는 공통 연결은 확인되지 않았다. AI가 사이렌에 반응해야 하는 게임 규칙이 있다면 별도 환경 소음 정책을 설계하되 매 프레임 보고하지 않는 것이 좋다.

근거: `Objects/DestructibleObject.cpp:525~532,638~650,691~695`, `Objects/ExplosiveDestructibleObject.cpp:112`, `Objects/Gas/GasPipe.cpp:175~242`, `Objects/Siren.cpp:48~51,120~202,267~274`, `SaveSystem/SaveCheckPoint.cpp:194` (모두 Private 기준).

## 10. UI 사운드

UBaseUIWidget::PlayUISound는 GameInstance에서 AudioSubsystem을 찾아 PlaySound2D로 전달한다. UPlayerUISubsystem::PlayUISound도 동일한 래퍼를 제공한다. UI에서 Sound 에셋을 직접 알지 않아 결합도가 낮다.

| 이벤트 | 주요 호출부 |
| --- | --- |
| UI_Click | InventorySlotWidget, ItemActionWidget, PlayerUISubsystem 여러 메뉴 버튼 처리 |
| UI_Hover | InventorySlotWidget, ItemActionWidget |
| UI_Open / UI_Close | PlayerUISubsystem의 열기 및 닫기 함수 일부 |

일부 호출은 주석 처리되어 있다. UI 이벤트가 있는 모든 메뉴에서 사운드가 발생한다고 단정할 수 없다. 공용 버튼 래퍼 등으로 중복 없이 정책을 일관화할 수 있다. Pause 시 재생 여부, Hover 연타 Concurrency, UI SoundClass 분류, 여러 호출부의 같은 클릭에 대한 중복 재생을 확인한다.

근거: `BaseUIWidget.cpp:12~33`, `InventorySlotWidget.cpp:91,185`, `ItemActionWidget.cpp:32~35`, `PlayerUISubsystem.cpp:475~495,1119~1407`.

## 11. 사용자 음량 설정 시스템

현재 작업 트리에는 최근 추가된 Settings 구현 및 관련 에셋/INI 변경도 존재하므로 이를 실제 분석에 포함했다.

```mermaid
flowchart LR
    W[SettingsMenuWidget / Rows] --> U[FPSGameUserSettings]
    W --> P[ApplyPreview / ApplyAndSave]
    U --> P
    P --> G[GameSettingsSubsystem.ApplyAudio]
    G --> SM[SM_UserSettings]
    SM --> C[SC_Master / SFX / Enemy / Ambience / UI / Music]
    C --> AU[모든 분류된 실제 음원]
```

### 11.1 설정 값

| 값 | C++ 초기 기본값 |
| --- | --- |
| MasterVolume | 1 |
| SFXVolume | 1 |
| EnemyVolume | 1 |
| AmbienceVolume | 1 |
| UIVolume | 1 |
| MusicVolume | 0.8 |
| bMuteWhenUnfocused | true |

UFPSGameUserSettings는 GameUserSettings를 상속하며 Config 속성으로 저장한다. ValidateSettings는 음량을 [0,1]로 제한한다. SettingsMenuRows의 Audio 탭에 6개 Percent와 포커스 이탈 음소거 Toggle이 있다. 변경 시 ApplyPreview, 적용 시 ApplyAndSave에서 검증과 SaveSettings 및 재적용을 수행한다. 취소·초기화의 프리뷰 경로도 존재한다.

### 11.2 음량 수학

VolumeToGain(v)는 clamp된 슬라이더 값을 제곱한다.

$$g(v)=\operatorname{clamp}(v,0,1)^2$$

ApplyAudio의 SoundClass override는 Master에는 g(m), 다른 카테고리에는 g(m)g(v)를 적용한다. Pitch=1, FadeInTime=0, bApplyToChildren=false이다.

$$G_{class}=m^2v^2$$

| Master | 카테고리 | 코드가 지정하는 gain | dB 환산(20 log10 gain) |
| --- | --- | --- | --- |
| 1 | 1 | 1 | 0 dB |
| 0.5 | 1 | 0.25 | 약 -12.04 dB |
| 0.5 | 0.5 | 0.0625 | 약 -24.08 dB |
| 1 | Music 0.8 | 0.64 | 약 -3.88 dB |
| 0 | 임의 값 | 0 | 음소거 |

이는 코드의 목표 gain이며 실제 출력은 에셋 음량, 계층의 상속, 거리 감쇠, 사운드 믹스 및 엔진 처리의 영향을 받는다. Master와 하위 클래스에 Master gain을 각각 주므로 클래스 계층에서 중복 적용되지 않는지 확인해야 한다. 실제 음원 단위 테스트가 특히 중요하다.

### 11.3 적용 동작과 설정 파일

UGameSettingsSubsystem::Initialize는 UGameSettingsConfig의 UserSoundMix 및 6개 SoundClass를 동기 로드하여 보관하고, 누락 시 Warning을 남긴다. ApplyAudio는 FApp::SetUnfocusedVolumeMultiplier로 포커스 이탈 시 0 또는 1을 적용한다. 이후 각 클래스 SetSoundMixClassOverride 및 PushSoundMixModifier를 호출한다. PostLoadMapWithWorld에도 등록하여 월드 이동 후 재적용한다.

DefaultGame.ini의 경로는 `/Game/BORANAGA/Sound/Settings/` 아래 SM_UserSettings 및 SC_Master, SC_SFX, SC_Enemy, SC_Ambience, SC_UI, SC_Music이다. 모두 같은 이름의 에셋이 로컬 Content에 존재한다. DefaultEngine.ini:155는 GameUserSettingsClassName을 커스텀 클래스로 설정하고, 189~190은 기본 SoundClass를 SC_SFX로 지정한다.

| 관찰 | 영향/권장 |
| --- | --- |
| ApplyAudio가 프리뷰마다 PushSoundMixModifier 호출 | 동일 믹스의 반복 활성화/참조 카운트 및 장치 전환 정책을 엔진에서 확인. 장치별 1회 Push 및 필요 시 Pop을 관리하는 구조 검토 |
| Deinitialize에서 지도 델리게이트 해제 및 PIE 포커스 음량 복구, 명시적 SoundMix Pop 없음 | 종료/PIE 재시작 및 멀티 월드에서 설정 중첩이나 잔류 확인 |
| 누락 SoundClass를 경고하지만 배열에 nullptr 포함 가능 | 개별 null/유효성 검사 후 override; 에셋 검증 |
| 사운드 재생 경로에서 카테고리를 지정하지 않음 | 중앙 경로와 직접 경로 모두 실제 Sound 에셋의 SoundClass가 올바르게 설정되어야 함 |

### 11.4 테스트 코드

- GameSettingsTests.cpp: 음량 범위 검증, VolumeToGain(0)=0, (1)=1, (0.5)=0.25 검증.
- GameSettingsRuntimeTests.cpp:169~197: Master 0.5, Enemy 0.5를 적용하고 AudioThread에서 SoundClass 속성 확인. Enemy=0.0625, SFX=0.25 및 기본 클래스가 SC_SFX인지 검사. AudioDevice가 없으면 해당 확인을 건너뛴다.
- 위는 **테스트 코드가 있는 사실**이며 이번 분석에서 새로 실행하여 통과한 것은 아니다. 실제 SoundClass 계층, 재생 중인 음원, 음소거/맵 전환/포커스/루프 등은 추가 실행 검증이 필요하다.

근거: `Public/Settings/GameSettingsConfig.h`, `FPSGameUserSettings.h:73,113~119`, `Private/Settings/FPSGameUserSettings.cpp:62~64,100~102`, `GameSettingsSubsystem.cpp:21~71,151~174`, `UI/SettingsMenuRows.cpp:268~275`, `SettingsMenuWidget.cpp:233~280`.

## 12. 에셋 및 프로젝트 설정 현황

| 경로 | 파일 현황 및 역할 |
| --- | --- |
| Content/BORANAGA/Sound | EnemySoundDataAsset.uasset, GameSoundDataAsset.uasset |
| Content/BORANAGA/Sound/SoundData | 괴물 음성 계열 .uasset 9개 |
| Content/BORANAGA/Sound/Settings | SoundClass 6개, SoundMix 1개 |
| Content/GameAttributes/DataAssets | DA_PlayerSound.uasset, 기타 게임 데이터 에셋과 연결 |
| Content/SoundAssets | 사이렌·알람 계열 파일 18개(SW_Siren_1 포함) |
| Content/Sounds | .uasset 138개; Import_Download, Import_Unity, Import_Unreal, Player, SA_SoundAttenuation 하위 폴더 |
| Content/Sounds/Player | Footstep_Que, MS_PlayerHit, MS_WeaponMetaSound 등 이름으로 식별 가능한 Wave/Cue/MetaSound 계열 자원 |
| Config/DefaultEngine.ini | Windows 타깃 설정에 AudioSampleRate=48000, callback buffer=1024, enqueue=1, AudioMaxChannels=0, workers=4; 실제 플랫폼/디바이스 설정은 확인 필요 |
| FPS_BoranagaJin.Build.cs | Engine, AIModule, PhysicsCore, AnimGraphRuntime, DeveloperSettings 등 의존; 별도의 커스텀 오디오 플러그인 구현은 검색 범위에서 확인되지 않음 |

위 목록은 파일 및 폴더 기준 인벤토리다. SoundClass 지정, Attenuation curve, Concurrency 제한, Looping, Audio MetaSound 그래프, 실제 DataAsset Map 내용, BP의 컴포넌트 오버라이드 및 AnimNotify 배치는 파일명만으로 확인할 수 없다. 기존 `Docs/GameSettingsSystem_Design.md`에는 적 음성 9개 및 SW_Siren_1에 카테고리를 할당한 기록이 있지만 해당 기록과 현재 바이너리 에셋 내부의 일치 여부는 독립적으로 검증하지 않았다.

## 13. 성능 및 자원 관리

| 영역 | 현재 비용 / 특성 | 제안 |
| --- | --- | --- |
| 중앙 조회 | TMap 조회, 이벤트 시에만 | 현재 유지; 누락 ID 진단 및 캐싱 정책 |
| 발소리 | Notify마다 Visibility LineTrace 1회 + 3D spawn | 거리/가시성 및 Notify 중복 검증; Trace CPU 프로파일링 |
| 적 음성 | 타이머 기반, O(n) 후보 선택 | 많은 적의 타이머/음성 동시 발생 계측, Concurrency; 작은 후보에는 _1 충분 |
| 루프 | 캐릭터별 호흡, 움직임, 사이렌, 가스 구멍별 AudioComponent | 수명과 소유자별 제한, 거리 기반 가상화 및 음원 집약 |
| 전투 Hearing | 이벤트 1회 등록 후 Perception; 메타데이터 제한; 수신 적마다 추가 Trace | AI 수와 발사/충돌 이벤트 빈도에 따라 비용 증가; profiling 후 간격 및 거리 최적화 |
| 초기 로드 | 중앙 DataAsset/설정 동기 로딩, 하드 참조 | 시작 시간 및 메모리 측정 후 분리/비동기 로딩 고려 |
| SoundMix | 설정 변경마다 클래스 6개 override와 Mix Push | 장치/월드별 적용 여부 관리, 변경 시에만 필요한 갱신 |

추천 측정: Unreal Insights의 Game Thread/Audio Thread, Audio Insights 또는 에디터 오디오 디버깅 도구, 활성 사운드/Voice 수, 실제 Sound Wave 메모리, LineTrace 횟수. 도구 사용 가능 여부는 프로젝트 빌드 및 에디터 환경에서 확인한다. 단순히 SpawnSound를 모두 풀링하기보다 실제 Voice 병목 및 컴포넌트 생성 비용을 먼저 측정하는 것이 효율적이다.

## 14. 우선순위별 개선 계획

| 우선순위 | 개선 항목 | 성공 기준 |
| --- | --- | --- |
| P0 | DataAsset/SoundID/프로필 누락 검증 및 한 번만 경고, 음량/피치 유효성 검사 | 잘못된 데이터가 조용히 사라지는 상황을 재현하고 원인을 알 수 있음 |
| P0 | 플레이어 발소리의 실제 발/접지 위치 및 표면 fallback | 손 메시의 발소리 누락 방지; 표면 미등록 시 기본음 |
| P0 | 적 PlayEvent의 재생 결과 및 ChaseStart 단일화, 초기 상태 진입 | 실패 시 쿨다운 오기록 없음; 첫 Idle 정상, 추격 1회 요청 |
| P1 | SoundMix/클래스 계층, 카테고리 할당, 볼륨/포커스/맵 전환 검증 | 모든 경로에서 의도한 볼륨; AI Hearing 독립 |
| P1 | 루프 수명 API 및 정지/재생/소유자 정리 | 가스/사이렌/충전/호흡/슬라이드 종료 후 잔류 Voice 없음 |
| P1 | WeaponTargeting 및 투척 행동 AI 소음 정책 통일, 환경 소음 옵션 | 한 게임 이벤트당 의도한 자극 수; 시야 미확보 시 정확한 대상 위치 노출 없음 |
| P2 | 데이터 조회/재생 서비스 확장 및 직접 경로 점진 통합 | 기존 DataAsset을 활용하면서 반복 코드/정책 분산 감소 |
| P2 | 음악 전환 정책과 실제 BGM 데이터 설정 | 맵/전투 전환 페이드, 중복 트랙 및 잔류 없음 |
| P3 | Voice/CPU/메모리 계측 및 리소스 스트리밍 개선 | 정해진 성능 예산 내에서 재생 품질 유지 |

P0은 코드상 확인된 기능 공백과 진단 개선을 우선한다. 실제 오류의 발생 여부나 심각도는 에디터 설정 및 런타임 테스트에 따라 조정한다.

### 14.1 권장 목표 아키텍처 (제안이며 미구현)

```mermaid
flowchart TD
    GE[Gameplay Event] --> R[AudioRequest]
    GE --> N[NoiseRequest - AI 규칙]
    R --> S[GameAudioSubsystem]
    S --> D[SoundData / 표면 / 프로필 해석]
    D --> M[재생 모드 / 배율 / 감쇠 / Concurrency]
    M --> A[UE AudioComponent 또는 OneShot]
    R --> L[루프 핸들 및 소유자 정책]
    L --> A
    N --> H[CombatNoiseLibrary / Hearing]
    U[GameSettingsSubsystem] --> C[SoundClass / Mix]
    C --> A
```

중앙 서비스는 음원 재생 및 공통 검증에 집중시키고, 개별 시스템은 언제 재생할지 결정하는 도메인 책임을 유지한다. EnemyAudioComponent의 우선순위와 확률, GasPipe의 구멍별 위치, PlayerMovement의 접지와 속도 연출 같은 정책을 AudioSubsystem으로 억지로 옮기지 않는다. AI 보고의 분리는 유지한다.

권장 데이터 요청 구조의 예:

```cpp
// 제안 개념 코드: 현재 프로젝트에 적용되지 않음
struct FGameAudioRequest
{
    ESoundID SoundID = ESoundID::None;
    FVector Location = FVector::ZeroVector;
    TWeakObjectPtr<USceneComponent> AttachComponent;
    FName SocketName = NAME_None;
    float VolumeScale = 1.f;
    float PitchScale = 1.f;
    bool bLoop = false; // 수명 정책; 실제 반복 음원은 에셋에서도 설정 필요
};
```

2D/Location/Attached 모드는 명시적인 enum, 루프는 소유자 및 역할별 핸들로 구분한다. 기존 무기/투사체 DataAsset의 음원을 유지해야 하므로 ID만 강제하기보다 USoundBase 직접 참조를 받는 공통 오버로드도 고려한다. 결과 구조는 실패 이유, 컴포넌트/핸들, 요청 수락 여부를 명시한다. 비동기 로드를 도입할 경우 요청자 파괴 여부와 지연 재생 정책을 정의한다.

## 15. 검증 계획 / 에디터 체크리스트

| ID | 테스트 | 예상 결과 |
| --- | --- | --- |
| T01 | GameAudioSettings의 데이터 경로 확인, 등록/미등록 SoundID 요청 | 등록음 정상 재생, 누락음 명확한 진단 |
| T02 | UI 클릭/호버/인벤토리 열기·닫기, Pause 상태 | 올바른 UI 음량; 중복 및 음소거 정책 일치 |
| T03 | 발 소켓/접지 위치 디버그, 금속/유리/기본 표면 | 정상 위치 3D 사운드와 적절한 fallback |
| T04 | 발소리 bReportNoise off/on, 걷기/달리기·공중·웅크림 | 설정 및 게임 정책에 맞는 AI 반응 |
| T05 | 적 Idle→Patrol→Chase→Attack→Dead 및 EvadeImpact/BreachDoor | 중복 없는 상태 음성, 사망 후 호흡/반복 음성 중지 |
| T06 | 확률 0/1, 가중치 0, 1개/여러 후보, 쿨다운 역전/누락 음원 | 안전한 입력 처리, 실패 통계/상태 일관성 |
| T07 | 호흡 Intensity 0.2~1, Looping/MetaSound 입력 확인 | 상태에 따른 표현 차이 및 사망 후 정리 |
| T08 | 점프/착지/벽달리기/슬라이드/대시; 이동 리셋 | 속도에 따른 유효 gain/pitch, 루프 잔류 없음 |
| T09 | 무기 발사 방식 전체, 타깃 탐색/충전 취소, 한 번에 여러 발사체 | 발사 이벤트 중복 없는 소리/AI 자극; 루프 종료 |
| T10 | 일반/투척 충돌, 반사, 풀 반환 후 재사용, Payload | 표면음 및 각각의 AI 이벤트 구분, 중복 억제 |
| T11 | 가스 구멍 추가/공급 차단, 사이렌 다중 트리거, 파괴, 저장/로드 | 적절한 루프 생성·정지·위치 복원 |
| T12 | Master/각 카테고리 0/0.5/1, 취소/저장/재시작 | 분류된 음원의 목표 음량 및 저장 일치 |
| T13 | Master 0인 상태의 AI Hearing, 장애물 앞뒤, 범위 경계 | 실제 출력과 독립적인 게임플레이 감지 유지 |
| T14 | BGM 전환/동일 트랙 재요청/레벨 이동, PIE 종료 | 트랙 중복 및 잔류 없음(정책 구현 후) |
| T15 | 다수의 적/구멍/충돌 동시 발생 스트레스 | Voice 제한과 메타데이터 저장 한계, 프레임 비용 확인 |
| T16 | 모든 SoundClass 계층·Attenuation·Concurrency, 에셋 Reference Viewer | 미분류/누락/잘못된 참조 확인 |

실행 순서: ① 에셋 및 BP 연결 검증 → ② 기존 Settings 자동화 테스트 실행 → ③ PIE에서 기능별 T01~T14 → ④ 패키지 또는 독립 실행에서 음량/레벨 전환 검증 → ⑤ T15~T16 및 성능 계측. 멀티플레이를 추가할 경우 서버 Hearing 권한과 각 클라이언트의 연출 전달도 별도 테스트한다.

## 16. 관련 소스 인덱스

다음은 재분석 시 출발점이다. 모든 경로는 Source/FPS_BoranagaJin을 기준으로 하며 동일명의 헤더/구현이 존재하는 경우 짝 파일도 포함한다.

| 영역 | 파일 |
| --- | --- |
| 사운드 핵심 | Public/SoundSystem 및 Private/SoundSystem 전체(3장) |
| 플레이어 | Characters/Player/CharacterPlayer.h/.cpp, PlayerMovementComponent 및 이동 분할 구현(델리게이트), Data/PlayerSoundData.h |
| 적 | Characters/Enemies/EnemyBase.h/.cpp, EnemyStateType.h, EnemyStateMachineComponent.h/.cpp, EnemyStateMachineSettings.h |
| AI 청각 | Characters/Enemies/AIControllers/EnemyBaseAIController.h/.cpp, EnemyCombatNoiseLibrary.h/.cpp, EnemyCombatNoiseSubsystem.h/.cpp |
| 무기 | Items/Weapons/Weapon.h/.cpp, WeaponFireParams.h, WeaponTargeting.h/.cpp, Data/PlayerWeaponPrimaryDataAsset.h |
| 일반 투사체 | Items/Projectile/Projectile.h/.cpp, Data/ProjectileData.h |
| 투척 계열 | Items/Weapons/ThrowableWeapon/ThrowableWeapon.h/.cpp, ThrowableWeaponFireParams.h, ThrowableWeaponProjectile.h/.cpp, Data/ThrowableWeaponPrimaryDataAsset.h, Data/ThrowableWeaponProjectileData.h |
| 환경 | Objects/DestructibleObject.h/.cpp, ExplosiveDestructibleObject.h/.cpp, Gas/GasPipe.h/.cpp, Siren.h/.cpp, SirenTriggerVolume.cpp, SaveSystem/SaveCheckPoint.h/.cpp |
| UI | UI/BaseUIWidget.h/.cpp, InventorySlotWidget.cpp, ItemActionWidget.cpp, PlayerUISubsystem.h/.cpp, UI/SettingsMenuWidget.h/.cpp, SettingsMenuRows.cpp, SettingsEntryWidget.h/.cpp |
| 사용자 설정 | Settings/GameSettingsConfig.h, FPSGameUserSettings.h/.cpp, GameSettingsSubsystem.h/.cpp, GameSettingsTests.cpp, GameSettingsRuntimeTests.cpp |
| 템플릿 | Variant_Shooter/Weapons/ShooterWeapon 및 ShooterProjectile의 MakeNoise 호출; 본 프로젝트 활성 사용 여부 미확인 |
| 프로젝트 | FPS_BoranagaJin.Build.cs, Config/DefaultGame.ini, Config/DefaultEngine.ini |

검색은 Sound/Audio/Noise, PlaySound/SpawnSound, AudioComponent, SoundID, Footstep, ReportNoiseEvent/MakeNoise, Hearing, SoundMix/SoundClass 및 도메인별 호출을 기준으로 수행했다. 단순 include/주석 및 활성 코드가 아닌 참조를 실제 재생 경로와 구별했다. BP와 애니메이션의 그래프에서만 발생하는 호출은 정적 C++ 검색에 잡히지 않으므로 전체 런타임 이벤트 인벤토리를 완성하려면 에디터를 통한 추가 검사가 필요하다.

## 17. 결론

프로젝트는 이미 데이터 중심 재생, 캐릭터별 음성 정책, AI 청각 메타데이터, 사용자 믹싱 정책을 각각 보유하고 있다. 다만 이를 통해 모든 사운드를 한곳에서 관리하고 있다고 볼 수는 없다. 당장 필요한 작업은 새 시스템으로 대체하는 것이 아니라 다음 세 가지다.

1. 실제 사운드 에셋과 코드 연결의 누락을 진단하고 테스트한다.
2. 개별 사운드 요청 및 지속 루프의 수명을 명확히 하며 중복 요청을 제거한다.
3. 공통 재생·볼륨 정책을 점진적으로 정리하되, 도메인별 발생 규칙과 AI Hearing을 분리한다.

이번 작업에서는 분석 보고서만 추가하고 기존 소스 코드, 설정 및 에셋에는 변경을 가하지 않았다.

---

## 18. UI 사운드 시스템 설계 및 단계별 개발 계획

- 작성일: 2026-12-19
- 목표: 기존 사운드 시스템을 활용해 우선 UI 효과음을 완성한다. 이후 게임플레이 사운드를 통합할 때에도 재사용할 수 있도록 데이터, 이벤트 및 재생 책임을 명확하게 분리한다.
- 범위: 메인 메뉴, 맵 선택, 세이브 슬롯, Pause, Settings, 인벤토리/투척 인벤토리, ExitDoor 패널, GameOver/결과 화면. HUD 알림 등은 후속 단계에서 확장한다.
- 상태: **설계 및 계획 수립. 아래의 신규 에셋·코드 변경·테스트는 아직 실행되지 않았다.** 수치 및 음색은 작업을 시작하기 위한 추천 초기값이다.

### 18.1 기존 시스템 활용 방침

UI 사운드 작업을 위해 새로운 GameInstanceSubsystem을 만들거나 현재 UGameAudioSubsystem을 제거할 이유가 없다. 이미 다음 연결이 구현되어 있다.

```text
UBaseUIWidget::PlayUISound(ESoundID)
    또는 UPlayerUISubsystem::PlayUISound(ESoundID)
        → UGameAudioSubsystem::PlaySound2D(ESoundID)
            → UGameSoundDataAsset::FindSoundData(ESoundID)
                → FGameSoundData
                    → UGameplayStatics::PlaySound2D(...)
                        → SoundClass / SM_UserSettings / Audio Device
```

기존 열거형의 UI_Click, UI_Hover, UI_Open, UI_Close 4개를 이용하면 기본 기능은 **C++ 수정 없이 에디터의 에셋과 데이터 등록만으로 먼저 검증**할 수 있다. 그 후 부족한 호출부와 중복 방지 정책만 코드에 추가한다.

UI 효과음은 실제 월드 안의 음원이 아닌 플레이어에게 전달하는 인터페이스 피드백으로 설계한다.

| 정책 | 내용 |
| --- | --- |
| 재생 방식 | 2D one-shot, 공간화/거리 감쇠 없음 |
| 데이터 | GameSoundDataAsset의 SoundDataMap에서 조회 |
| 카테고리 | 모든 UI 음원은 기존 SC_UI에 분류 |
| 사용자 설정 | MasterVolume 및 UIVolume에 따라 조절, 다른 카테고리와 독립 |
| AI | ReportNoiseEvent/MakeNoise 호출 금지. 적이 UI 음원을 듣지 않음 |
| 연출 | 짧고 간결한 SF 우주선 인터페이스 계열. 경고음/사이렌 및 게임플레이 음원과 혼동되지 않도록 구분 |
| 수명 | 필요한 이벤트에서만 재생. Widget Tick, 반복 Refresh, HUD 값 갱신에는 재생하지 않음 |
| 호환성 | 기존 UMG Widget Blueprint와 C++ 생성 위젯을 모두 지원. 기존 입력/포커스/인벤토리 처리에 영향 없음 |

### 18.2 1차 사운드 목록 및 연출 방향

처음부터 모든 종류의 버튼과 아이템에 서로 다른 사운드를 지정하면 음원 제작 및 데이터 관리 비용이 커진다. 먼저 네 가지 기본음으로 공통 UI를 완성하고, 사용자 경험상 구분이 필요한 경우에만 확장한다.

| 기존 SoundID | 음색 및 목적 | 권장 길이 | 기준 볼륨 | RandomVolumeRange | RandomPitchRange |
| --- | --- | --- | --- | --- | --- | --- |
| UI_Hover | 약하고 짧은 전자식 틱, 탐색 피드백 | 30~70 ms | 0.30 | 0.02 | 0.03 |
| UI_Click | 명료한 짧은 스위치 클릭, 입력 접수 | 60~120 ms | 0.55 | 0.03 | 0.03 |
| UI_Open | 패널이 펼쳐지는 상승형 전자음 | 120~250 ms | 0.65 | 0 | 0 |
| UI_Close | 패널이 닫히는 하강형 전자음 | 100~220 ms | 0.55 | 0 | 0 |

모든 PitchMultiplier 초기값은 1.0으로 한다. 위의 볼륨 배율은 원본 음원의 실제 음압을 보장하지 않으므로 음원 자체의 레벨을 비슷하게 맞춘 후 실제 게임 내에서 조정한다. Hover는 Click보다 체감상 조용해야 한다. Open/Close는 길게 지속되지 않도록 하고 배경이나 적의 소리를 심하게 마스킹하지 않아야 한다.

후속 확장 후보:

| 제안 SoundID | 사용 목적 | 도입 시점 |
| --- | --- | --- |
| UI_Confirm | 설정 적용 또는 실제 UI 작업 완료의 긍정 피드백 | 확장 단계 |
| UI_Error | 잘못된 입력, 지원하지 않는 조작, 필요한 조건 미충족 | 확장 단계 |
| UI_TabChange | 다른 설정 탭 또는 인벤토리 카테고리로 이동 | 기본 클릭과 구분 필요할 때 |
| UI_DragStart | 유효한 아이템 드래그가 실제로 시작됨 | 인벤토리 확장 |
| UI_DropSuccess | 실제 인벤토리 이동/교환이 성공함 | 인벤토리 확장 |
| UI_Notification | 중요한 HUD 알림 | 후속 HUD 작업 |

신규 ID를 추가할 경우 기존 enum 값의 순서를 바꾸지 않고 현재 마지막 BGM_Combat 뒤에 추가한다. SoundDataMap의 키가 직렬화되어 있으므로 기존 enum에 중간 삽입하거나 기존 항목을 임의 삭제하지 않는다. 네 가지 기본 ID만 사용하는 단계에서는 SoundID.h를 변경하지 않는다.

### 18.3 에셋 제작 및 등록 절차 (Phase 1)

**새로 제안하는 폴더 구조:**

```text
Content/BORANAGA/Sound/
├── GameSoundDataAsset.uasset       (기존)
├── EnemySoundDataAsset.uasset      (기존)
├── Settings/
│   ├── SC_UI.uasset                (기존)
│   └── SM_UserSettings.uasset      (기존)
└── UI/                             (신규)
    ├── Waves/
    │   ├── SW_UI_Hover.uasset
    │   ├── SW_UI_Click.uasset
    │   ├── SW_UI_Open.uasset
    │   └── SW_UI_Close.uasset
    ├── Cues/                       (선택, Variation이 필요한 경우)
    └── Concurrency/
        ├── SCon_UI_Hover.uasset
        ├── SCon_UI_Click.uasset
        └── SCon_UI_Panel.uasset
```

SCon은 프로젝트 내 Sound Cue/SC_UI SoundClass와 이름 충돌 및 의미 혼동을 막기 위해 사용하는 제안 접두사이다. MetaSound를 사용해야 하는 복잡한 연출이 아니라면 첫 단계는 단순 SoundWave로 충분하다.

**에디터 작업 순서:**

1. 원본 음원 4개를 직접 제작하거나 사용권을 확보한다. 짧은 전자음 위주로 선택하고, 원본은 WAV PCM(예: 48 kHz, 16-bit, mono)으로 준비한다. 침묵 구간을 제거하고 자연스러운 끝부분으로 다듬는다.
2. Content Browser에서 UI/Waves 폴더에 import 후 SW_UI_*로 명명한다.
3. 각 최종 재생 음원의 Sound Class를 기존 `/Game/BORANAGA/Sound/Settings/SC_UI`로 지정한다. Looping 비활성, 공간화 없는 2D 재생, Pause 상태에서도 UI 피드백이 재생되도록 Is UISound 관련 설정을 확인한다. Sound Cue/MetaSound를 사용할 때는 실제 등록한 재생 에셋의 설정까지 확인한다.
4. UI용 SoundConcurrency 에셋을 만들고 아래 초기 제한값을 적용한다.
5. `/Game/BORANAGA/Sound/GameSoundDataAsset`을 열고 SoundDataMap에 UI_Hover, UI_Click, UI_Open, UI_Close 키가 이미 있는지 확인한다. 있으면 현재 값을 검토해 해당 항목을 수정하고, 없으면 추가한다. 표의 Sound/Volume/Pitch/Random 범위를 등록한다.
6. 각각의 Concurrency를 연결한다. UI_Hover → SCon_UI_Hover, UI_Click → SCon_UI_Click, Open/Close → SCon_UI_Panel. Attenuation은 None으로 둔다.
7. Project Settings의 Game Audio Settings에서 Sound Data Asset이 기존 GameSoundDataAsset을 가리키는지 확인한다. DefaultGame.ini에는 이미 해당 경로가 지정되어 있으므로 정상이라면 변경할 필요가 없다.
8. Player Settings System / Audio Settings에서 SC_UI 및 SM_UserSettings를 확인한다. 기본 클래스 SC_SFX와 혼동하지 않는다. SC_UI의 실제 계층, 기본 속성 및 믹스 override 값도 확인한다.
9. 에셋 저장 후 PIE를 새로 시작한다. 현재 Subsystem은 Initialize에서 동기 로드하므로 동일 GameInstance에서 수정 사항이 반영되는지에 의존하지 않는다.
10. 기존 호출부가 있는 Pause 메뉴 열기/닫기, 인벤토리의 아이템 hover, ItemActionWidget 클릭에서 사운드를 검증한다. Sound Wave 에디터 Preview가 들린다는 사실과 실제 PlaySound2D까지 성공한다는 사실을 구분한다.

| Concurrency 에셋 | Max Count 초기값 | Resolution Rule 제안 | 추가 정책 |
| --- | --- | --- | --- |
| SCon_UI_Hover | 1 | Prevent New | 재트리거 제한 약 0.08초; 포인터를 슬롯 위로 빠르게 이동해도 소리 난사 방지 |
| SCon_UI_Click | 2 | Stop Oldest | 실제 사용자 클릭은 가급적 피드백 유지 |
| SCon_UI_Panel | 1 | Stop Oldest | 전환 중 오래된 열기/닫기 음원 누적 방지 |

위 값은 음원 길이와 인터랙션 속도를 듣고 결정한다. 현재 PlaySound2D는 별도 OwningActor를 전달하지 않으므로 첫 단계에서는 owner별 제한 옵션에 의존하지 않는다. Concurrency는 **동시 재생 자원 제한**이며, 동일 동작의 중복 호출을 의미적으로 수정하는 수단으로 사용하지 않는다.

### 18.4 이벤트 소유권 및 목표 구조 (Phase 2)

현재 래퍼 두 개가 각자 AudioSubsystem으로 전달하므로 호출 경로 자체가 두 개다. 여러 위젯이 동시에 클릭/열기 소리를 내지 않도록 LocalPlayer 단위로 사운드 이벤트 정책을 모으는 것을 권장한다.

```mermaid
flowchart TD
    W[일반 UI Widget] --> R[UPlayerUISubsystem UI 사운드 요청]
    S[SettingsTextButton / SettingsEntry] --> R
    P[메뉴의 실제 열기 / 닫기 전환] --> R
    O[인벤토리 조작 결과] --> R
    R --> C[소유 플레이어 검증 / 중복 및 Hover 제한]
    C --> G[UGameAudioSubsystem.PlaySound2D]
    D[GameSoundDataAsset] --> G
    G --> A[Unreal 오디오 재생]
    M[SC_UI / SM_UserSettings] --> A
```

| 클래스 | 향후 책임 |
| --- | --- |
| UBaseUIWidget | 기존 PlayUISound 래퍼를 유지하되 위젯의 OwningLocalPlayer를 기준으로 UPlayerUISubsystem에 위임. 필요 시 BP에서 사용할 제어된 Callable 래퍼 제공 |
| UPlayerUISubsystem | UI 사운드 요청의 단일 진입점, LocalPlayer 검증, Hover 제한 및 메뉴의 실제 전환 정책. 기존 입력·커서·모달 관리 책임 유지 |
| UGameAudioSubsystem | ID 조회, SoundData 검증, 2D 재생을 수행. UI 모달/인벤토리/입력 정책은 알지 않음 |
| UGameSoundDataAsset | 실제 음원 및 파라미터 저장 |
| UGameSettingsSubsystem | 기존 SoundClass/볼륨 정책 유지. UI 요청마다 수동으로 Master/UI 볼륨을 곱하지 않음 |

Settings의 USettingsTextButton은 UButton을 상속하고 USettingsEntryWidget은 UUserWidget을 직접 상속하므로 UBaseUIWidget::PlayUISound를 상속하지 않는다. 이들을 억지로 BaseUIWidget으로 바꾸지 말고, Create 시 소유 UUserWidget의 LocalPlayer/약한 컨텍스트를 보관하거나 공용 UI 요청 유틸리티로 UPlayerUISubsystem에 접근하도록 한다. 새 공용 클래스가 필요하면 기존 진입점의 얇은 어댑터로 한정한다.

**중복 방지 원칙**

- 일반 버튼의 Click은 실제 버튼 이벤트가 접수된 곳에서 한 번 재생한다. 이미 PlayerUISubsystem의 후속 핸들러에 Click이 있으면 버튼 이벤트로 이전할 때 기존 호출을 제거한다. 일괄적으로 기존 호출을 삭제하기 전에 위젯별 연결 관계를 확인한다.
- 패널 Open/Close는 해당 패널을 관리하는 UPlayerUISubsystem에서 전환이 이루어진 경우 한 번 요청한다. 인벤토리가 닫혀 있는데 다시 CloseInventory가 호출되면 소리를 내지 않는다.
- 클릭으로 같은 프레임에 새 패널이 열리거나 이전 패널을 대체할 때는 Open 또는 Close 등 주 전환음 하나를 재생하는 정책을 기본으로 한다. 버튼 Click과 전환음이 함께 나야 하는 특별한 경우는 명시적으로 opt-in한다.
- 전환 중 다른 모달을 자동 정리하거나 레벨 이동/Deinitialize에서 위젯을 제거하는 경우는 Silent 옵션을 사용한다. 사용자 ESC/Tab 요청에 의한 실제 닫힘은 정상 Close음을 발생시킨다.
- ShowUI/HideUI의 모든 호출에 자동 효과음을 부여하지 않는다. Health/Stamina/Ammo/Interaction 등의 표시 갱신, 초기 등록, 자동 숨김은 조용해야 한다.
- BPs의 Button Style에 Pressed/Hovered Sound가 설정되어 있는지 검사한다. C++ 재생과 중복되는 경우 동일 인터랙션은 하나의 방식만 남긴다.
- 예를 들어 같은 위젯의 MouseEnter/OnHovered 및 키보드 Focus가 동시에 발생해도 같은 선택에 두 번 재생하지 않는다. Hover의 기준은 유효한 인터랙션 대상의 진입이며 MouseMove/Tick이 아니다.

### 18.5 Hover 제한 및 재생 실패 처리

첫 단계에서는 Concurrency만으로 소리의 누적을 줄인다. 두 번째 단계에서 UPlayerUISubsystem에 LocalPlayer별 제한 시간을 두어 여러 Widget 사이의 Hover 연타도 제어한다.

```text
RequestUIAudio(SoundID, Source, Policy)
  → OwningLocalPlayer/AudioSubsystem 및 유효한 이벤트 확인
  → Hover인 경우 직전에 승인된 재생 요청 이후 경과 시간 검사
  → 정상 처리: 공통 PlaySound2D 요청
  → 승인된 요청 시간 기록
```

초기 제안은 Hover 최소 간격 0.08초이며 Click/Open/Close 전체에 공통 쿨다운을 적용하지 않는다. 사용자가 빠르게 서로 다른 유효 버튼을 눌렀을 때 중요한 피드백이 누락되지 않게 하기 위함이다. Pause 상태 및 Time Dilation에 영향을 받지 않도록 FPlatformTime::Seconds() 등 monotonic real-time을 기준으로 사용하고, LocalPlayer 수명 동안만 저장한다. 위젯별 Tick이나 반복 타이머는 필요하지 않다.

현재 UGameAudioSubsystem::PlaySound2D의 반환형은 void이므로 호출자에서 실제 재생 성공을 알 수 없다. 우선 null SoundDataAsset, 등록되지 않은 ID, 누락 Sound를 개발 환경에서 ID별 한 번만 경고하도록 개선할 수 있다. 추후 TryPlaySound2D 같은 API가 필요하면 반환값은 '요청 검증 및 제출 완료'를 의미하도록 정의하고, Concurrency/Voice 관리/오디오 장치 상태에 의한 실제 청취 성공까지 보장한다고 표현하지 않는다.

### 18.6 UI 화면별 적용 설계 (Phase 3)

현재 소스 코드의 실제 호출 및 추가할 책임을 구분한다.

| 화면 / 클래스 | 확인한 기존 경로 | 목표 적용 |
| --- | --- | --- |
| MainMenuWidget | Button_PlayNewGame, Continue, Option, Exit의 OnClicked → Subsystem의 Handle... | 마우스 Hover 및 유효 Click; 다음 패널 표시 시 전환음 우선 |
| MapSelectMenuWidget / MapSelectEntryWidget | 맵 선택 및 Back 핸들러, 일부 기존 UI_Click | 선택·뒤로가기, 성공적인 화면 전환에만 1회 |
| SaveFileSlotMenuWidget / SaveFileSlotEntryWidget | 슬롯 선택/Back 경로에 기존 UI_Click | 유효한 슬롯의 Hover, 선택/복귀; 실패한 로드는 후속 Error |
| PauseMenuWidget | UPlayerUISubsystem::OpenPauseMenu/ClosePauseMenu에서 Open/Close 재생 | 실제 Visibility 상태 변화 검사. Resume은 Close 중심으로 처리 |
| SettingsMenuWidget | OpenSettings 자체에 Open 재생 없음; HandlePauseMenuOptionRequested에서 UI_Open을 선재생, CloseSettings는 Close 호출 | Settings 생성 및 표시 성공 이후 Open, 닫기 성공 시 Close. 상위 핸들러 중복 제거 |
| SettingsEntryWidget / USettingsTextButton | 동적 UButton의 Click, Slider OnValueChanged, Row NativeOnMouseEnter 존재; 공통 UI 사운드 미연결 | 버튼 Click/Hover 및 변경 확정에 피드백. Row hover와 버튼 hover는 중복되지 않게 버튼 우선 |
| PlayerDisplayWidget / 일반 Inventory | OpenInventory/CloseInventory에 사운드 없음 | Tab 실제 패널 전환에서 Open/Close. 기존 모달 입력 정책 유지 |
| InventorySlotWidget | 유효 아이템 MouseEnter에 Hover, 투척 슬롯의 마우스 입력에 Click | 기존 CanInteract/HasItem/드래그 검사 유지. 빈 슬롯, 잘못된 대상, 데이터 Refresh는 재생하지 않음 |
| ItemActionWidget / ItemToolWidget | OnHovered 및 OnClicked에 사운드 존재; AddUniqueDynamic/NativeDestruct 해제 | 기존 구조 재사용, 실제 use/drop 성공 확인음은 후속 정책 |
| ThrowableWeaponInventoryWidget | Open/Close 사운드가 주석 또는 없음 | 실제 패널 전환 및 장착 요청을 구분 |
| ExitDoorWidget / UExitSlotButton | OnClicked 바인딩, Subsystem의 OpenExitDoorUI는 성공 bool 반환 | 열기 성공 및 실제 닫힘에서 패널 사운드, 유효 슬롯 클릭 피드백 |
| WeaponAttachmentSlotWidget / WeaponInventorySlotWidget | 드래그·인벤토리 전송 경로 | 드래그 시작 및 실제 변경 결과에 사운드(후속 단계) |
| GameOverWidget / GameResultLogWidget | 메인 메뉴/종료/Back 버튼 핸들러; GameOver Open/Close 주석 | 기본 버튼 사운드, GameOver의 전용 연출은 후속 결정 |
| Passive HUD | Health, Stamina, AmmoCounter, WeaponAim, QuickSlot, Interaction 등 | 1차 범위에서는 고빈도 상태 갱신에 소리 없음. 중요 알림만 별도 설계 |

**설정 UI의 특수 정책:**

- 슬라이더의 HandleSliderChanged는 값을 프리뷰에 적용하나, 포인터 이동마다 호출될 수 있다. 첫 단계에서는 값 변경 자체는 무음이고 버튼·확정 입력만 피드백한다.
- 향후 슬라이더 tick을 넣더라도 실제 양자화된 값이 변할 때만, 최대 빈도를 제한한다. Refresh의 bRefreshing 보호를 유지하고 초기값/프로그램 갱신에는 소리를 내지 않는다.
- 오디오 탭에서 UI 볼륨을 변경했을 때는 별도 'UI 소리 테스트' 버튼을 선택적으로 제공하여 해당 볼륨으로 UI_Click을 1회 재생할 수 있다. 스피커 볼륨 0이면 미리 듣기 또한 무음이어야 한다.
- 적용/취소/초기화 및 키 바인딩 확인 다이얼로그는 동작 수락과 실제 결과를 구분한다. 화면을 닫는 Apply/Cancel은 Close와 Click을 무조건 함께 재생하지 않는다.

**인벤토리의 특수 정책:**

- 드래그 준비(bDragArmed)와 실제 시작(NativeOnDragDetected)은 구분한다. 드래그 스왑 시 같은 동작으로 두 번 클릭 소리를 내지 않는다.
- NativeOnDrop의 반환 true는 이벤트가 처리됐음을 뜻할 뿐 작업 성공을 보장하지 않는다. 현재 거절된 드롭도 월드 드롭을 방지하기 위해 true를 반환하고 invalidate한다.
- PlayerUISubsystem의 RequestUse/Drop/Swap 및 Throwable equip 요청은 현재 델리게이트 Broadcast를 사용한다. 요청 송신만으로 실제 성공이라고 간주하지 않는다. 이후 실제 InventorySystemComponent의 처리 결과를 명시적 반환값 또는 결과 델리게이트로 전달해 UI_DropSuccess/UI_Error를 선택한다. TryTransferWeaponAttachment, TryEquipHeadgearFromItemInventory 등 bool 반환 경로는 결과를 활용할 수 있다.
- 아이템 개수/아이콘/슬롯 갱신, SaveGame 복원, 획득에 의한 자동 슬롯 갱신은 UI 조작 피드백과 별개이다. 이 과정에서 무차별 Click을 재생하지 않는다.
- 실제 상호작용이 게임플레이 효과음(Item_Pickup, Item_Drop, Item_Use)을 발생시키는 경우 UI 피드백과 게임 월드 사운드가 중복되거나 혼동되지 않게 별도로 정책을 결정한다.

### 18.7 단계별 구현 및 작업 파일

각 Phase는 독립적으로 빌드/테스트/커밋할 수 있도록 구성한다.

| Phase | 작업 | 주요 변경 예정 파일/에셋 | 완료 기준 |
| --- | --- | --- | --- |
| 1 - 기본 음원 연결 | 4개 원본 준비, import, SC_UI 분류 및 Concurrency, SoundDataMap 등록 | Content/BORANAGA/Sound/UI, GameSoundDataAsset.uasset | 기존 Pause/Inventory/ItemAction 호출에서 실제 소리 정상, UI 볼륨 조절 검증. C++ 수정 없이 시작 |
| 2 - 공통 요청 정책 | 기존 래퍼 통합, Hover 제한, 누락 데이터 진단, 전환 중복 및 Silent 정책 | BaseUIWidget.h/.cpp, PlayerUISubsystem.h/.cpp, **필요한 경우** GameAudioSubsystem.h/.cpp | Widget/LocalPlayer 경로 일관화, 같은 동작의 중복 재생 없음 |
| 3 - 메뉴 확대 | Main, Map, Save, Pause, Settings, 인벤토리, 투척 인벤토리, ExitDoor, 결과 화면의 이벤트 누락 보완 | 해당 UI 위젯의 .h/.cpp, PlayerUISubsystem, 실제 WBP 확인 | 모든 기본 메뉴의 유효 인터랙션에서 사운드 누락 없음 |
| 4 - 표현 확장 | Confirm/Error/Tab 및 인벤토리 결과 피드백, 중요한 HUD 알림을 선택적으로 추가 | SoundID.h, GameSoundDataAsset, 필요한 위젯·도메인 결과 인터페이스 | 실제 성공/실패와 사운드의 의미가 일치 |
| 5 - QA 및 밸런스 | 음량, 중복, Pause/포커스/레벨 전환, 재생 밀도, 패키지 실행 검증 | 필요한 수정 파일, 테스트 코드 및 이 문서 | 아래 TUI 테스트 완료, 기존 입력/모달 및 게임플레이 회귀 없음 |

권장 Git 커밋 단위:

```text
feat(audio): register core UI sound assets and concurrency settings
refactor(ui): centralize UI sound requests and prevent duplicate feedback
feat(ui): add sound feedback to menus and inventory panels
feat(ui): add semantic sound feedback for confirmed UI operations
test(audio): verify UI sound settings and interaction lifecycle
```

Phase 1 이후마다 이 계획의 상태를 실제 진행 내역으로 업데이트한다. 기본 자원 등록과 UI 코드 통합을 같은 커밋에 무조건 묶지 않는다. 현재 분석의 다른 결함(적 음성, 투사체 표면, 발소리 등)은 이번 UI 작업의 범위에 포함하지 않는다.

### 18.8 테스트 계획 및 완료 조건

| ID | 테스트 절차 | 기대 결과 |
| --- | --- | --- |
| TUI01 | GameSoundDataAsset의 네 UI ID에 음원이 등록되어 있는지 검증 | 모두 유효한 Sound와 SC_UI, Concurrency를 사용 |
| TUI02 | 기존 Pause 메뉴와 ItemAction에서 한 번씩 열기/닫기/클릭/호버 | 네 가지 서로 구별되는 소리 |
| TUI03 | Main → MapSelect → Back, Continue → SaveSlot → Back, Settings → Close | 한 전환당 규정된 사운드 1회, 이중 호출 없음 |
| TUI04 | Tab 인벤토리 열기/닫기, 투척 메뉴 및 ExitDoor 전환, ESC 중첩 | 실제 패널 전환에만 사운드, 기존 입력 차단 유지 |
| TUI05 | 빈 슬롯, 비활성 버튼, 드래그 중 Hover, HUD Refresh | 부적절한 사운드 없음 |
| TUI06 | 포인터를 다수 버튼/슬롯 사이로 빠르게 이동, 버튼 10회 연타 | Hover 제한과 Concurrency 적용, 유효 Click이 지나치게 누락되지 않음 |
| TUI07 | 키보드로 메뉴 선택/확정(해당 위젯이 지원하는 경우) | 마우스와 동일한 의미의 피드백; 포커스 초기화 중 자동 소리 없음 |
| TUI08 | 실제 월드 Pause 상태, PauseMenu 표시 상태를 각각 검증 | UI 조작 피드백 정상. 현재 OpenPauseMenu의 SetGamePaused 호출은 주석 처리되어 있어 메뉴 표시만으로 실제 Pause를 검증했다고 보지 않음 |
| TUI09 | Master=1, UI=1/0.5/0; SFX/Enemy 음량 변경 | UI gain 목표 1/0.25/0, 다른 카테고리 독립 |
| TUI10 | Master=0.5, UI=0.5 및 Master=0 | UI 목표 gain 0.0625 및 0; 실제 청취·SoundClass 속성과 비교 |
| TUI11 | 오디오 슬라이더 드래그, Apply/Cancel, 포커스 이동, 설정 저장/재실행 | 불필요한 연속 소리 없음; bMuteWhenUnfocused 및 최종 저장 반영 |
| TUI12 | 메인 메뉴→게임 맵→메인 메뉴, PIE 재시작 및 패키지 | 에셋 누락 없음; 자동 widget 제거·초기 등록은 무음 |
| TUI13 | 실제 인벤토리 드롭 성공/거절, ESC 드래그 취소, 아이템 장착 성공/실패(Phase 4 이후) | 성공·실패 사운드가 결과와 일치, 취소 시 아이템 및 UI 상태 정상 |
| TUI14 | 적 가까이에서 UI만 여러 번 조작 | UI 사운드로 인한 AI Hearing 이벤트 0개 |
| TUI15 | UI 음원 누락/None, 오디오 장치 부재, 위젯 반복 생성/제거 | 크래시 없음, 진단 가능, 델리게이트 중복 없음 |

자동화 테스트는 음원 등록 검증, 설정 gain(기존 GameSettingsTests/RuntimeTests 활용), 요청 빈도 및 상태 전환별 승인 요청 횟수에 초점을 맞춘다. 실제 음색/체감 음량/페이드/오디오 장치 동작은 PIE와 독립 실행에서 청취 테스트한다. Hover의 real-time 제한은 테스트용 가짜 시간 또는 순수 정책 함수로 검증 가능하게 만들고, 실제 시스템 시간이 흐르기를 기다리는 자동화 테스트는 피한다. 마지막에는 MainMenu/Pause/Settings뿐 아니라 인벤토리와 ExitDoor의 기존 입력 및 DragDrop 기능도 회귀 검증한다.

### 18.9 우선 실행 권장 순서

**지금 시작할 작업은 Phase 1이다.** 먼저 기본 UI 사운드 네 개를 준비해 기존 SC_UI와 GameSoundDataAsset에 연결하고 실제 기존 호출부에서 작동하는지 확인한다. 이것만으로 현재 시스템의 데이터 조회/재생/사용자 음량 제어 경로를 검증할 수 있다. 그 결과를 기준으로 Phase 2에서 공통 이벤트 정책을 코드로 정리하고 Phase 3부터 적용 화면을 확대한다.

본 계획에서는 새로운 오디오 플러그인이나 전체 사운드 시스템 교체, BGM/AI Hearing 변경을 전제하지 않는다. 실제 .uasset 내부의 SoundDataMap, SoundClass 계층, Widget Blueprint Button Style의 소리 설정은 이 단계에서 읽어 확인한 것이 아니므로 에디터에서 먼저 검증해야 한다.

---

## 19. UI Sound 구현 결과 및 남은 사용자 작업

작성일: 2026-12-19.

### 19.1 진행 상태

18장의 설계를 토대로 작업 트리에 구현했다. 기존 사운드 재생 에셋/설정을 직접 덮어쓰기보다는 자동화 스크립트를 사용하여 등록하도록 구성했다.

| 단계 | 상태 | 내용 |
| --- | --- | --- |
| Phase 1 | 원본/자동화 준비 완료, 에디터 등록 대기 | 자체 합성 WAV 9개, import 및 SoundDataMap 등록 스크립트 |
| Phase 2 | C++ 구현 완료 | LocalPlayer 공통 요청, 정책 검증, 80ms Hover 제한, 안전한 재생 요청, 진단, Silent 전환 |
| Phase 3 | C++ 구현 완료 | 일반 메뉴/설정, 인벤토리, 투척 메뉴, ExitDoor, GameOver, 결과 UI 버튼 Hover |
| Phase 4 | 주요 기능 구현 완료 | Confirm/Error, 탭, 실제 드래그, 아이템 사용·드롭·스왑 및 장착 결과 연동. 전용 HUD 알림 및 추가 세부 연출은 유보 |
| Phase 5 | 정적 검증 및 빌드 시도, 실제 게임 QA 대기 | WAV/스크립트 검증 및 자동화 테스트 작성, PIE/에셋 검사 필요 |

### 19.2 생성한 오디오 원본

경로: `Tools/UISound/Waves/`. 외부 라이브러리나 다운로드 음원을 사용하지 않고, 주파수 스윕/배음/attack-release envelope로 직접 합성한 SF UI 효과음이다. Python 표준 라이브러리만 필요하며 모든 파일은 재생성 가능하다.

| 파일 | ESoundID | 길이 | Volume | RandomVolume | RandomPitch | Concurrency |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| SW_UI_Hover.wav | UI_Hover | 55ms | 0.30 | 0.02 | 0.03 | SCon_UI_Hover |
| SW_UI_Click.wav | UI_Click | 95ms | 0.55 | 0.03 | 0.03 | SCon_UI_Click |
| SW_UI_Open.wav | UI_Open | 190ms | 0.65 | 0 | 0 | SCon_UI_Panel |
| SW_UI_Close.wav | UI_Close | 160ms | 0.55 | 0 | 0 | SCon_UI_Panel |
| SW_UI_Confirm.wav | UI_Confirm | 160ms | 0.60 | 0 | 0 | SCon_UI_Click |
| SW_UI_Error.wav | UI_Error | 170ms | 0.50 | 0 | 0 | SCon_UI_Click |
| SW_UI_DragStart.wav | UI_DragStart | 70ms | 0.40 | 0 | 0.02 | SCon_UI_Click |
| SW_UI_DropSuccess.wav | UI_DropSuccess | 110ms | 0.55 | 0 | 0 | SCon_UI_Click |
| SW_UI_TabChange.wav | UI_TabChange | 75ms | 0.45 | 0 | 0 | SCon_UI_Click |

모든 파일의 48kHz mono PCM 16-bit 형식, 샘플 수, 시작/종료 0, clipping 없음(최대 절댓값 12910/32767)을 검증했다. 음색과 체감 음량은 실제 청취로 조정한다. 원본은 Unreal 에디터의 .uasset이 아니며 게임에서 사용하려면 아래 등록 단계가 필요하다.

- `Tools/Python/generate_ui_sound_waves.py`: 원본 재생성 스크립트.
- `Tools/Python/import_ui_sounds.py`: Unreal Editor에서 SoundWave/Concurrency 생성, SC_UI 분류, GameSoundDataAsset의 UI 키 등록. 이미 존재하는 에셋이나 값이 채워진 ID는 보존한다. 기존 음원의 클래스나 Concurrency가 맞지 않으면 경고한다.

### 19.3 C++ 변경 내용

| 파일/클래스 | 적용 내용 |
| --- | --- |
| SoundID.h | 기존 enum 값은 유지하고 마지막에 UI_Confirm/Error/DragStart/DropSuccess/TabChange 추가 |
| SoundSystem/UIAudioPolicy.h | UI ID whitelist, Silent 및 실시간 80ms Hover 제한을 순수 정책 함수로 작성 |
| GameAudioSubsystem.h/.cpp | TryPlaySound2D(bool), 누락 ID 1회 경고, 유효한 볼륨/피치, DedicatedServer 제외, explicit bIsUISound=true. 성공 반환은 실제 청취가 아니라 요청 제출을 의미 |
| PlayerUISubsystem.h/.cpp | LocalPlayer 단위 공통 UI 요청 경로. 패널의 실제 전환 및 Silent 자동 정리. 입력 모드 및 모달 처리 유지 |
| BaseUIWidget.h/.cpp | PlayUISound의 공통 Subsystem 위임 및 BP Callable, 관리 버튼의 Hover 바인딩 및 해제. Slate Style의 Hovered/Pressed/Clicked 소리 제거로 C++와 중복되지 않도록 처리 |
| MainMenu/Pause/MapSelect/SaveFileSlot/GameOver/GameResultLog 위젯 | 실제 C++ 버튼의 Hover 연결. 전환음 및 Click은 PlayerUISubsystem의 핸들러가 책임지도록 배치 |
| SettingsEntryWidget, SettingsMenuWidget | 동적 버튼 Hover/Click, Setting tab 변경, 같은 탭 재선택 억제, 슬라이더 hover 및 실제 값 갱신의 분리, 설정 복귀와 일부 다이얼로그의 중복 억제, 키 입력 성공/실패 |
| InventorySlotWidget, WeaponAttachmentSlotWidget | 유효한 드래그 시작 시 UI_DragStart. 인벤토리 슬롯 hover 및 투척 장착 요청 피드백 보존 |
| InventorySystemComponent | 기존 SwapItemInventorySlots/DropItemInventorySlot/UseItemInventorySlot void API와 델리게이트 연결을 보존하고 내부 bool 구현으로 분리. OnInventoryOperationResolved를 통해 실제 성공/실패 전달 |
| PlayerUISubsystem의 인벤토리 요청 | UI에서 요청한 경우에만 결과 피드백 사용. 사용 성공 UI_Confirm, 이동/교환/드롭/부착/헤드기어 성공 UI_DropSuccess, 실패 UI_Error. 요청이 동기 처리되는 동안에만 결과 수신. 인벤토리의 정상 게임 플레이나 저장/로드 때 결과가 무조건 UI 사운드를 내지 않는다 |
| ItemActionWidget | Hover 관리 경로가 통일되며 사용/드롭은 결과 사운드를 사용하므로 선행 Click 제거 |
| ExitDoorWidget | Slot 버튼 Hover 등록 및 NativeConstruct 시 재등록, 패널 전환 및 슬롯 요청 Click |
| SoundSystem/UIAudioTests.cpp | FPS.Audio.UI.Policy: Hover/Silent/ID/볼륨 정책 검증. FPS.Audio.UI.Assets: UI 9개 ID 및 SC_UI/Concurrency 할당 검사 |

주요 데이터 흐름:

```mermaid
flowchart LR
    I[버튼 또는 UI 동작] --> U[PlayerUISubsystem]
    I -->|인벤토리 상태 변경 요청| D[InventorySystemComponent]
    D -->|실제 결과 bool| U
    U --> P[UIAudioPolicy]
    P --> A[GameAudioSubsystem TryPlaySound2D]
    R[GameSoundDataAsset] --> A
    A --> E[Audio Engine / SC_UI]
```

새로운 AudioSubsystem이나 SoundMix는 만들지 않았고 기존 AI Hearing, BGM, 월드 사운드에는 UI 이벤트를 연결하지 않았다. World/GameInstance/LocalPlayer 수명 경계를 유지하였다.

### 19.4 사용자 작업 1: Unreal 에디터에서 음원 자동 등록 (필수)

이번 환경에서 UE 5.7 C++ 빌드 도구는 실행할 수 있었으나 UnrealEditor-Cmd.exe를 통한 Python commandlet은 여러 차례 실행 시도에도 stdout/stderr 및 별도 실행 로그가 생성되지 않았고 UI .uasset이 생성되지 않았다. 종료 코드 0만으로 에셋 등록 성공이라고 판단하지 않았다. 따라서 **아래 에디터 등록을 실제로 완료해야 UI 사운드가 들린다.**

1. C++ 최신 코드를 빌드한 뒤 Unreal Editor를 재시작한다. Live Coding만으로 새 UENUM/UPROPERTY/클래스 변경을 반영하는 것에 의존하지 않는다.
2. Edit → Plugins에서 **Python Editor Script Plugin** 및 **Editor Scripting Utilities**가 활성화되어 있는지 확인한다. 필요 시 활성화 후 재시작한다.
3. PIE를 종료한 상태에서 Output Log의 Python 입력 모드를 선택하거나 Python 스크립트 실행 기능을 이용해 다음 명령을 실행한다. 프로젝트 경로가 바뀌었다면 해당 경로를 조정한다.

```python
import runpy
runpy.run_path(r"E:\Unreal_engine_projects\FPS_BoranagaJin\FPS_BoranagaJin\Tools\Python\import_ui_sounds.py")
```

4. Output Log에 `UI_SOUND_IMPORT_COMPLETE`가 출력되었는지 확인한다. Error/Warning이 있으면 내용과 ID를 확인한다. 기존 값이 있으면 스크립트가 덮어쓰지 않는다.
5. Content Browser에서 `/Game/BORANAGA/Sound/UI/Waves`와 `/Game/BORANAGA/Sound/UI/Concurrency`를 확인한다. 비어 있던 프로젝트 기준 9개 Wave와 3개 Concurrency가 생성되어야 한다. 이미 등록된 음원이 있는 경우 그 ID의 신규 생성은 생략될 수 있다.
6. `/Game/BORANAGA/Sound/GameSoundDataAsset`의 SoundDataMap에서 9개 ID가 정상적으로 Sound를 가리키는지 확인한다. 기존 등록 항목에서 SC_UI/Concurrency 경고가 나오면 아래 표에 맞춰 직접 수정한다.
7. Save All 후 새 PIE를 시작한다.

**자동화 스크립트 실행 실패 시 수동 대체 절차:**

- Content Browser의 `/Game/BORANAGA/Sound/UI/Waves` 폴더에 19.2의 WAV 9개를 import한다.
- 각각의 SoundWave의 Sound Class를 `SC_UI`로 설정하고 Looping을 끈다.
- Sound Concurrency 에셋 3개를 Content Browser에서 생성한다.

| 이름 | Max Count | Resolution Rule | Retrigger Time | Limit To Owner |
| --- | ---: | --- | ---: | --- |
| SCon_UI_Hover | 1 | Prevent New | 0.08초 | false |
| SCon_UI_Click | 2 | Stop Oldest | 0초 | false |
| SCon_UI_Panel | 1 | Stop Oldest | 0초 | false |

- GameSoundDataAsset의 SoundDataMap에서 19.2 표에 따라 ID / Sound / VolumeMultiplier / RandomVolumeRange / RandomPitchRange / Concurrency를 설정한다. PitchMultiplier=1.0, Attenuation=None으로 한다.
- 원래 적 음성 등 다른 ID와 FootstepSoundSets는 삭제하거나 변경하지 않는다.
- SC_UI와 SM_UserSettings의 기존 Project Settings 등록은 유지한다.

### 19.5 사용자 작업 2: 위젯 Blueprint / 음향 검증 (필수)

- [ ] WBP_MainMenuWidget, WBP_PauseMenuWidget, WBP_MapSelectMenuWidget, WBP_SaveFileSlotMenuWidget 및 인벤토리 관련 WBP에 별도의 Blueprint Play Sound 2D 노드가 있는지 검사한다. 동일 동작에서 C++와 중복 재생되는 노드만 정리한다.
- [ ] C++ 관리 대상 Button은 실행 중 Slate Style 사운드를 비우도록 구현했다. 다른 BP 전용 버튼에 남은 Pressed/Hovered/Clicked Sound도 필요 시 동일 정책으로 통일한다.
- [ ] 현재 GameResultLogWidget의 Back 핸들러는 기존 TODO 상태이다. Hover만 추가했다. 실제 복귀 기능이 필요하다면 화면 전환 정책을 구현한 뒤 Close 사운드를 연결한다.
- [ ] 설정에서 Master/UI가 100%, 50%, 0%일 때 UI 사운드만 의도대로 변화하는지 확인한다. 다른 SoundClass 변경이 영향 주지 않는지 확인한다.
- [ ] 정상 Main/Pause/Settings 및 인벤토리/투척/ExitDoor 전환, 드래그 성공·실패·ESC 취소에서 중복 효과음과 입력 문제를 확인한다.
- [ ] 발사/AI/게임플레이 중 UI만 조작했을 때 AI Hearing에 별도 자극이 발생하지 않는지 확인한다.
- [ ] 음원 청취 후 필요 시 19.2 표의 Volume 및 Concurrency 초기값을 조정한다.

### 19.6 사용자 작업 3: 빌드 및 자동화 테스트

Unreal 에디터를 종료하고 Visual Studio에서 Development Editor / Win64 대상으로 프로젝트를 빌드한다. UBA 접근 오류가 있는 환경에서는 PowerShell에서 프로젝트 루트를 기준으로 다음 명령으로 빌드할 수 있다.

```powershell
$Engine = 'C:\Program Files\Epic Games\UE_5.7'
& "$Engine\Engine\Build\BatchFiles\Build.bat" FPS_BoranagaJinEditor Win64 Development "-Project=$PWD\FPS_BoranagaJin.uproject" -WaitMutex -NoHotReloadFromIDE -NoUBA -NoUBALocal
```

빌드 후 Unreal Editor의 Session Frontend / Automation 또는 콘솔에서 아래 테스트를 실행한다.

```text
Automation RunTests FPS.Audio.UI
```

- `FPS.Audio.UI.Policy`: UI ID 허용 목록, Hover 정책, Silent 정책, 설정 gain을 확인한다.
- `FPS.Audio.UI.Assets`: 사운드 데이터 9개 등록, SoundClass=SC_UI 및 Concurrency 참조를 확인한다. 에셋 미등록 상태에서는 실패하는 것이 정상이다.
- 기존 `FPS.Settings` 및 InventorySystem 관련 테스트도 실행해 사용자 설정과 기존 인벤토리 동작 회귀를 확인한다.
- 자동화 테스트만으로 음색이나 실제 청취 성공을 판별할 수 없으므로 18장의 TUI01~TUI15를 PIE에서 실행한다.

### 19.7 구현 범위 및 제한

- 전용 HUD 이벤트(Health 위기/진행 알림 등), 모든 BP 전용 버튼, 키보드 포커스 이동에 대한 별도 탐색음은 사운드 과다 재생을 막기 위해 이번 범위에서 자동으로 연결하지 않았다. 필요성이 확인된 이벤트에만 확장한다.
- 인벤토리 결과 사운드는 실제 작업 함수의 성공 여부를 근거로 한다. 거절된 DragDrop이 이벤트 처리상 true를 반환해도 성공 사운드를 재생하지 않는다. 경로 중 요청 전 단계에서 무효한 UI 조작은 무음으로 남긴다.
- 빌드 및 테스트 기록은 아래 19.8을 참고한다. 에디터 에셋 생성과 실제 재생 QA까지 완료되지 않은 상태이므로 사용자 확인 후 최종 완료 처리한다.

### 19.8 실제 검증 기록

| 검증 | 결과 |
| --- | --- |
| WAV 9개 샘플 형식/길이/peak/양 끝 값 | 통과 |
| Python 생성 및 import 스크립트 문법 검사 | 통과(실제 Unreal Python API 실행은 미검증) |
| UE 5.7 Editor Development 타깃 초기 UI 구현 빌드 | 성공, Saved/Logs/UISoundBuildNoUBA.log |
| UIAudioPolicy 및 UIAudioTests 추가 후 Editor 타깃 빌드 | 성공, Saved/Logs/UISoundBuildFinal.log |
| 인벤토리 결과 전달 및 부착 드래그 연동 후 빌드 | 소스 컴파일 진행 후 최종 DLL 링크 실패(LNK1104, UnrealEditor-FPS_BoranagaJin.dll을 열 수 없음), Saved/Logs/UISoundBuildVerified.log |
| ItemAction 중복 클릭 제거 후 최종 재빌드 | MSVC D8050(c1xx.dll 로드 실패)로 중단, Saved/Logs/UISoundBuildRetry.log |
| UnrealEditor-Cmd 기반 에셋 등록 | 출력/실행 로그 및 새 에셋 없음. 성공 미확인 |
| Automation Test 실행, PIE 청취, 모달/인벤토리 회귀, 패키징 | 미실행 |

초기 UnrealBuildAccelerator 접근 오류는 작업 환경의 C:/ProgramData/Epic/UnrealBuildAccelerator 디렉터리 권한 제한으로 발생했으며, -NoUBA -NoUBALocal을 사용하여 초기 두 빌드는 성공했다. 마지막 변경분 전체의 링크 및 실행 성공은 확인하지 못했다. LNK1104는 에디터의 DLL 점유 등 여러 원인이 가능한 오류이며 실제 점유 원인을 확정하지 않았다. D8050 또한 컴파일러 DLL 로드 문제로, C++ 문법 오류라는 증거는 아니다. 사용자 환경에서 에디터를 종료한 뒤 새 빌드를 실행하고 성공 여부를 먼저 확인한다.

작업 트리에는 별개의 플레이어 애니메이션/무기 등 사용자 작업이 존재했으므로 삭제, 복원 또는 Git 커밋하지 않았다. UI 사운드와 무관한 설정·에셋은 의도적으로 변경하지 않았다.

---

## 20. Sound Wave, Sound Cue, Sound Concurrency 상세 설명

Unreal Engine의 사운드 에셋을 설계할 때는 **무슨 음원을 재생할 것인지(Wave), 어떻게 조합하여 재생할 것인지(Cue), 동시에 얼마만큼 재생하게 할 것인지(Concurrency)**를 구분해야 한다. 세 개념은 서로 대체하는 관계가 아니라 서로 다른 책임을 가진다.

| 구분 | UE C++ 타입 | 핵심 책임 | 직접 재생 가능 여부 |
| --- | --- | --- | --- |
| Sound Wave | `USoundWave` | 샘플링된 음원 및 음원 속성 저장 | 가능 |
| Sound Cue | `USoundCue` | Wave 선택, 조합, 변형, 반복 등의 재생 동작 설계 | 가능 |
| Sound Concurrency | `USoundConcurrency` | 활성 사운드 수, 재요청 간격 및 초과 시 처리 정책 | 불가능(정책 에셋) |

### 20.1 Sound Wave (웨이브)

Sound Wave는 녹음하거나 합성한 오디오 데이터를 Unreal Engine에서 재생할 수 있도록 가져온 에셋이다. 예를 들어 `SW_UI_Click.wav`라는 원본 파일을 Content Browser에 Import하면 일반적으로 `SW_UI_Click.uasset`이라는 Sound Wave가 생성된다. 원본 WAV 파일과 엔진 내부의 Sound Wave는 동일 개념이 아니다. Wave 에셋에는 음원 데이터 외에도 압축, 로딩, 볼륨, 피치 등 재생 관련 속성이 존재한다.

```mermaid
flowchart LR
    A[원본 WAV] --> B[Unreal Import]
    B --> C[Sound Wave 에셋]
    C --> D[직접 재생]
    C --> E[Sound Cue의 Wave Player]
    D --> F[Audio Engine / Mixer]
    E --> F
```

#### 음원의 기본 속성

| 속성 | 의미 | UI 사운드 작업 시 고려사항 |
| --- | --- | --- |
| Sample Rate | 초당 샘플 개수(Hz) | 이번 UI 원본은 48,000Hz를 사용한다. |
| Bit Depth | PCM 샘플의 정밀도 | 이번 원본은 16-bit PCM이다. 엔진에서 사용하는 압축 형식과는 별개다. |
| Channels | Mono, Stereo 등 채널 개수 | 짧은 UI 효과음에는 Mono도 충분하다. Mono 자체가 2D 재생을 보장하지는 않는다. |
| Duration | 음원의 길이(초) | Hover와 Click은 짧게 제작하여 반응성을 높이고 중첩을 줄인다. |
| Volume / Pitch | 음원 자체에 적용하는 음량 및 피치 배율 | 프로젝트의 `FGameSoundData` 배율과 중복 조정되지 않도록 주의한다. |
| Sound Class | 사용자 볼륨과 믹싱 카테고리 | UI용 Wave에는 기존 `SC_UI` SoundClass를 지정한다. |
| Compression / Loading Behavior | 플랫폼별 압축 및 오디오 데이터 로딩 정책 | 첫 재생 지연과 메모리 사용량을 함께 고려한다. |
| Looping | 반복 재생 여부 | 일회성 UI 효과음은 비활성화한다. |

압축되지 않은 PCM의 샘플 데이터 크기는 대략 `SampleRate × Duration × Channels × BitDepth / 8` 바이트이다. 예를 들어 48kHz, Mono, 16-bit, 0.095초의 UI Click은 `48000 × 0.095 × 1 × 2 = 9120` 바이트이다. WAV 헤더, 에셋 메타데이터, 플랫폼용 압축 및 런타임 버퍼 등은 제외한 값이다.

#### 에디터 작업 절차

1. Content Browser에서 UI 사운드 폴더를 열고 Import 또는 드래그 앤 드롭으로 원본 WAV를 가져온다.
2. 생성된 Sound Wave를 더블클릭하여 재생하면서 길이, 음색, 음량 및 반복 여부를 확인한다.
3. Details에서 Sound Class를 `SC_UI`, Volume/Pitch는 특별한 이유가 없다면 각각 1.0으로 두고, 필요 시 로딩/압축 설정을 검토한다.
4. `GameSoundDataAsset`의 해당 `ESoundID` 항목에서 Sound에 Wave를 선택한다. UI의 Attenuation은 None으로 둔다.
5. `VolumeMultiplier`, `PitchMultiplier`, 랜덤 범위 및 Concurrency를 데이터 에셋에서 설정한 뒤 실제 UI에서 청취한다.

Wave 자체의 속성을 수정하면 동일 Wave를 참조하는 다른 Cue에도 영향을 줄 수 있으므로 공통 원본의 변경과 특정 이벤트의 연출 변경을 구분해야 한다. 현재처럼 동일 음원에 작은 피치 변화를 주는 정도라면 Wave를 직접 등록해도 충분하며 Cue가 반드시 필요한 것은 아니다.

### 20.2 Sound Cue (큐)

Sound Cue는 여러 음원과 재생 규칙을 그래프로 구성하는 재생 에셋이다. WAV처럼 새로운 샘플 데이터를 보관하는 원본 음원이 아니라, Sound Node와 Wave 참조를 연결하여 재생 시 어떻게 소리를 구성할지를 정의한다. 예를 들어 같은 `UI_Click` 이벤트라도 여러 Wave 중 하나를 무작위 선택하거나 짧은 기계음과 전자음을 함께 출력할 수 있다.

#### 주요 Sound Node

| 노드 | 기능 | 활용 예시 |
| --- | --- | --- |
| Wave Player | 지정한 Sound Wave를 재생한다. | 버튼 클릭 원본 재생 |
| Random | 입력 후보 중 하나를 가중치에 따라 선택한다. | 발소리, 클릭, 피격음의 반복감 감소 |
| Modulator | 지정 범위의 볼륨 및 피치 변화를 부여한다. | UI 클릭의 미세한 음색 변화 |
| Mixer | 여러 입력을 함께 출력한다. | 문 열림의 구동음과 마찰음 레이어 |
| Concatenator | 입력 음원들을 순서대로 재생한다. | 시작음 → 종료음 등의 연속 연출 |
| Delay | 재생 시작을 지정 범위만큼 지연한다. | 환경 효과의 시간차 연출(UI 즉시 피드백에는 일반적으로 불필요) |
| Looping | 하위 그래프를 반복한다. | 환경 기계음 반복(정확한 연속 루프는 Wave Player의 Looping도 검토) |
| Attenuation | 해당 경로의 거리 감쇠 및 공간화 동작을 설정한다. | 3D 환경 음향 |

다음은 향후 UI Click에 서로 다른 음원 세 개를 제작했을 경우의 Cue 예시이다. 현재 프로젝트에 해당 Cue나 세 가지 변형 음원이 이미 존재한다는 의미는 아니다.

```mermaid
flowchart LR
    A[SW_UI_Click_A] --> R[Random]
    B[SW_UI_Click_B] --> R
    C[SW_UI_Click_C] --> R
    R --> M[Modulator]
    M --> O[Output]
```

Random 노드에 가중치 3:2:1을 지정하면, 반복 제외 등 추가 설정이 없는 단순 가중 무작위 선택에서 각 음원이 선택될 확률은 각각 `3/6`, `2/6`, `1/6`이다. Random의 반복 방지 옵션을 사용하면 연속 재생의 실제 분포는 달라질 수 있다. Modulator에서 Pitch를 0.97~1.03으로 설정하여 미세한 변화를 추가할 수 있다.

주의할 점은 `FGameSoundData::GetRandomizedPitch()`와 Cue Modulator에서 동시에 랜덤 피치를 적용하면 두 변동이 누적된다는 것이다. 예를 들어 둘 모두 0.97~1.03의 배율을 사용하면 다른 요인을 제외했을 때 합성 배율은 약 0.9409~1.0609까지 변할 수 있다. 의도하지 않은 과도한 변화를 막기 위해 랜덤 정책의 담당 계층을 정하는 것이 좋다.

#### 에디터 작업 절차

1. 필요한 Sound Wave들을 먼저 Import한다.
2. Content Browser에서 Audio/Sounds 카테고리의 Sound Cue 에셋을 생성한다(예: `SCue_UI_Click`).
3. Sound Cue Editor를 열고 Wave Player, Random, Modulator 또는 필요한 노드를 추가하여 Output으로 연결한다.
4. Cue 전체의 Sound Class를 `SC_UI`로 설정하고 Preview 재생으로 결과를 확인한다.
5. `GameSoundDataAsset`의 `UI_Click` 항목에서 Sound를 기존 Wave 대신 새 Cue로 변경한다. 같은 ID를 사용하므로 C++ 호출부를 변경할 필요가 없다.

`SC_UI`는 이 프로젝트의 SoundClass 이름이므로 Sound Cue 이름과 혼동하지 않도록 Cue에는 `SCue_` 접두사를 사용하는 것을 제안한다. 단순 UI 효과음에는 Wave를 유지하고, 음원 변형/레이어링/조건부 그래프가 실제로 필요해질 때 Cue로 확장하는 것이 효율적이다. 더욱 복잡한 실시간 합성이나 오디오 신호 처리가 필요하면 MetaSound를 별도로 검토할 수 있다.

### 20.3 Sound Concurrency (동시 재생 정책)

Sound Concurrency는 여러 재생 요청이 동시에 발생할 때 활성 사운드 그룹의 수와 처리 기준을 제한하는 에셋이다. UI Hover를 예로 들면 커서를 수십 개의 슬롯 위로 빠르게 이동시킬 때 모든 소리를 겹쳐 재생하면 소음처럼 들릴 수 있다. 이때 Concurrency는 새로운 소리를 거부하거나 기존 소리를 종료하여 청각적 혼잡과 오디오 처리 부하를 줄인다.

#### 핵심 설정

| 설정 | 의미 |
| --- | --- |
| Max Count | 해당 Concurrency 그룹에 허용할 최대 동시 활성 사운드 수. UE 5.7에서는 플랫폼 스케일링 옵션에 따라 Dynamic 또는 Platform Scaled 항목으로 표시될 수 있다. |
| Resolution Rule | Max Count에 도달한 경우 어떤 재생을 유지 또는 제한할지 결정한다. |
| Retrigger Time | 그룹 내 재생 시작 사이의 최소 간격(초). 활성 사운드 수 제한과 별개의 조건이다. 이 조건으로 거부된 소리는 나중에 자동 재생되지 않는다. |
| Limit to Owner | 같은 Concurrency 에셋의 제한을 소유 Actor별로 분리한다. 유효한 Owner가 없으면 전역 그룹으로 처리된다. |
| Volume Scale / Scale Mode | 그룹의 다른 사운드들을 시간 순서, 거리 또는 우선순위에 따라 감쇄(Ducking)할 수 있다. 1.0이면 해당 배율에 의한 감쇄가 없다. |
| Duck Time / Recover Time | 그룹 볼륨 감쇄 적용 및 복귀 시간. Recover 관련 설정은 Default 모드에서 사용한다. |
| Voice Steal Release Time | 새 재생을 위해 기존 재생을 중지시키는 경우 적용할 페이드 시간. |

Max Count는 WAV 파일의 개수나 화면의 위젯 수를 세는 값이 아니다. 엔진이 해당 그룹에서 관리하는 활성 사운드에 대한 제한이며, 실제로 스피커에서 들리는 물리적 음성(voice) 수와 정확히 일치한다고 볼 수 없다. 하나의 Cue가 여러 Wave를 동시에 출력할 수도 있고, 활성 상태의 컴포넌트나 Source Bus 등도 제한에 영향을 줄 수 있다. 프로젝트 전체의 오디오 채널 예산과도 별개의 정책이다.

#### Resolution Rule 비교

| 규칙 | 그룹이 가득 찼을 때 처리 | 적합한 상황 |
| --- | --- | --- |
| Prevent New | 새 요청을 재생하지 않고 기존 재생을 유지한다. | Hover처럼 일부 생략해도 되는 효과음 |
| Stop Oldest | 가장 오래 재생된 소리를 정지하고 새 소리를 우선한다. | Click, UI 열기/닫기처럼 최신 입력이 중요한 경우 |
| Stop Farthest Then Prevent New | 먼 음원을 우선 제거하고 거리 조건이 동일하면 새 요청을 제한한다. | 주변의 여러 3D 환경 음원 |
| Stop Farthest Then Oldest | 거리로 선택하고 동률이면 오래된 음원을 정지한다. | 반복되는 3D 효과음 |
| Stop Lowest Priority | 가장 낮은 우선순위의 음원을 정지하고 동률이면 오래된 음원을 정지한다. | 중요 이벤트와 일반 효과음이 섞인 그룹 |
| Stop Quietest | 가장 조용한 음원을 제거 대상으로 선택한다. | 다수의 겹치는 환경음 |
| Stop Lowest Priority Then Prevent New | 낮은 우선순위의 음원을 제한하고 우선순위가 동일하면 새 요청을 제한한다. | 기존 중요 음원의 유지가 필요한 경우 |

다음 흐름도는 Concurrency의 개념적 의사결정 구조이다. 실제 엔진의 예외 처리, 가상화, 비동기 오디오 처리 및 Stop Quietest의 평가 시점 등은 생략하였다.

```mermaid
flowchart TD
    A[새 사운드 재생 요청] --> B{Retrigger Time 충족?}
    B -- 아니오 --> X[새 요청 거부]
    B -- 예 --> C{그룹의 Max Count 도달?}
    C -- 아니오 --> Y[새 요청 허용]
    C -- 예 --> D{Resolution Rule}
    D -- Prevent New --> X
    D -- Stop Oldest 등 --> E[규칙에 따라 제거할 후보 평가]
    E -- 제거 대상 결정 --> F[기존 소리 정지 또는 페이드]
    F --> Y
    E -- 새 요청 거부 조건 --> X
```

#### 그룹을 공유한다는 의미

`UI_Open`과 `UI_Close`에 동일한 `SCon_UI_Panel`을 지정하고 Max Count=1, Stop Oldest를 설정하면 두 에셋은 각각 하나씩 재생할 수 있는 것이 아니라 같은 활성 사운드 슬롯 하나를 공유한다. 따라서 Open 재생 도중 Close가 요청되면 이전 Open을 종료하고 Close를 재생하는 정책이 된다. 반면 Hover와 Panel에 서로 다른 Concurrency 에셋을 지정하면 각각의 그룹 제한이 독립적으로 적용된다(전역 채널 예산 등은 별도).

Max Count=1과 Retrigger Time=0.08은 서로 다른 제한이다. Hover 길이가 55ms라는 19.2의 설계값을 가정하면 다음과 같다. 피치 1.0, 오디오 지연 없음, 다른 요청 없음이라는 단순화된 예시이다.

| 요청 시간 | 그룹 상태 | 결과 |
| ---: | --- | --- |
| 0ms | 비어 있음 | Hover A 재생 |
| 30ms | A 재생 중이고 80ms 미경과 | B 거부 |
| 60ms | A 종료, 아직 80ms 미경과 | C 거부 |
| 90ms | A 종료, 80ms 경과 | D 재생 가능 |

이처럼 Retrigger Time은 이전 음원이 이미 종료되었어도 빠른 연속 재생을 방지할 수 있다. 단, 실패/거부를 포함한 세부 타이밍은 실제 엔진에서 확인해야 한다. 위 예시는 성공한 재생을 기준으로 설명한 것이다.

#### 에디터 작업 절차 및 기존 UI 설계값

1. Content Browser에서 Audio > Sound Concurrency 에셋을 생성하거나 기존 에셋을 연다.
2. Details에서 Max Count, Resolution Rule, Retrigger Time, Limit to Owner를 설정한다.
3. 현재 프로젝트에서는 `GameSoundDataAsset`의 해당 `ESoundID` 항목의 Concurrency 필드에 연결한다.
4. 같은 정책을 공유해야 하는 이벤트에 같은 에셋을 지정한다. 이름만 비슷한 별도 에셋은 별도 그룹이다.
5. PIE에서 빠르게 Hover/Click하거나 패널을 연속으로 열고 닫으면서 중첩 및 누락을 확인한다.

| 에셋 | Max Count | Resolution Rule | Retrigger Time | Limit to Owner | 등록 대상(19절 설계) |
| --- | ---: | --- | ---: | --- | --- |
| `SCon_UI_Hover` | 1 | Prevent New | 0.08s | false | UI_Hover |
| `SCon_UI_Click` | 2 | Stop Oldest | 0s | false | UI_Click, Confirm, Error, DragStart, DropSuccess, TabChange |
| `SCon_UI_Panel` | 1 | Stop Oldest | 0s | false | UI_Open, UI_Close |

이 표는 19절에 정의한 초기 설계값이다. 20절 작성 시 해당 이름의 Concurrency `.uasset` 3개가 Content 폴더에 존재하는 것은 확인했으나, 바이너리 내부 값과 `GameSoundDataAsset`의 실제 참조는 에디터에서 검증하지 않았다. 따라서 현재 적용된 값과 표가 완전히 일치하는지는 에디터에서 확인해야 한다. `UI_Error` 등 중요 알림이 다른 Click 계열 요청에 의해 너무 빨리 중단된다면 별도 그룹으로 분리하거나 우선순위를 고려하는 방식으로 개선할 수 있다.

### 20.4 현재 프로젝트에서 세 에셋이 연결되는 방식

프로젝트의 `FGameSoundData`는 재생 대상과 동시 재생 정책을 분리한다.

```cpp
// SoundData.h의 관련 필드만 발췌
TObjectPtr<USoundBase> Sound = nullptr;
TObjectPtr<USoundAttenuation> Attenuation = nullptr;
TObjectPtr<USoundConcurrency> Concurrency = nullptr;
```

`USoundWave`와 `USoundCue`는 모두 `USoundBase` 계열이므로 Sound 필드에 등록될 수 있다. 반면 `USoundConcurrency`는 재생 정책이며 Sound 필드에 넣을 수 없다. UI는 이 구체 타입을 몰라도 `ESoundID::UI_Click`을 요청할 수 있다.

```mermaid
flowchart TD
    UI[UI 이벤트: UI_Click] --> SUB[GameAudioSubsystem]
    SUB --> DA[GameSoundDataAsset / FGameSoundData]
    DA --> SW[Sound: Wave 또는 Cue]
    DA --> CON[Concurrency: SCon_UI_Click]
    DA --> VP[Volume / Pitch 배율]
    SW --> REQ[PlaySound2D 재생 요청]
    CON --> REQ
    VP --> REQ
    REQ --> ENG[UE Audio Engine]
    CL[SC_UI / SoundMix] --> ENG
    ENG --> OUT[최종 출력]
```

현재 `UGameAudioSubsystem::TryPlaySound2D`는 `UGameplayStatics::PlaySound2D`로 Sound, 계산된 볼륨/피치, `SoundData->Concurrency`, `OwningActor=nullptr`, `bIsUISound=true`를 전달한다. 2D UI에서는 위치 기반 공간화를 사용하지 않는다. Owner별로 제한을 나누는 UI 설계가 아니므로 기존 `Limit to Owner=false` 정책과 일치한다. `TryPlaySound2D`가 true를 반환하더라도 이는 유효한 등록 데이터를 확인하여 재생 함수를 호출했다는 뜻이지, 오디오 엔진의 Concurrency 판정 통과 또는 실제 청취를 보장하는 뜻은 아니다.

**Concurrency 적용 우선순위(설치된 UE 5.7 C++ 소스 확인):**

1. `PlaySound2D`에 명시적인 Concurrency 에셋이 전달되면 `FActiveSound::ConcurrencySet`에 추가된다.
2. `FActiveSound::GetConcurrencyHandles()`는 재생 요청에 ConcurrencySet이 있을 경우 이를 사용한다. 따라서 이 경로에서 `GameSoundDataAsset`의 Concurrency 지정은 Wave/Cue 자체의 정책보다 우선한다.
3. 명시적인 설정이 없으면 `USoundBase::GetConcurrencyHandles()`로 넘어가 Sound 자체의 Override Concurrency → Sound의 Concurrency Set → 프로젝트 기본 Concurrency 순으로 평가한다.
4. 이 때문에 DataAsset의 Concurrency를 None으로 둔다고 해서 모든 Concurrency 제한이 사라지는 것은 아니다. Sound 자체 또는 프로젝트 기본 정책이 적용될 수 있다.

UI Hover의 코드 수준 쿨다운/중복 방지(18~19절)는 이벤트 요청량과 의미를 제어하는 정책이고, Concurrency는 엔진의 실제 활성 사운드 관리 정책이다. 서로 보완하되 UI 클릭 이벤트를 중복 호출하는 버그를 Concurrency만으로 가려서는 안 된다. 또한 이 정책은 AI Hearing의 소음 감지와 독립적이다.

### 20.5 다른 오디오 구성 요소와의 구분 및 선택 기준

| 기능 | 선택할 구성 요소 |
| --- | --- |
| 녹음/합성된 클릭 음원을 그대로 재생 | Sound Wave |
| 클릭 변형을 선택하거나 여러 효과음을 조합 | Sound Cue |
| 동시 재생 개수 및 초과 시 처리 | Sound Concurrency |
| UI 볼륨 설정에 따라 UI 효과음 전체를 조절 | Sound Class(`SC_UI`) / Sound Mix(`SM_UserSettings`) |
| 3D 소리의 거리별 감쇠, 공간화 | Sound Attenuation |
| 재생 후 정지, 페이드, 부착, 루프 수명 관리 | `UAudioComponent` 및 호출부 로직 |
| 적의 소음 탐지와 게임플레이 반응 | AI Hearing / EnemyCombatNoise 시스템 |

**권장 방식:** 현재 진행 중인 UI Sound는 짧은 One-shot Wave와 DataAsset의 작은 볼륨/피치 변화, 세 개의 Concurrency 그룹만으로 기본 구현을 유지한다. 이후 실제 청취 결과를 바탕으로 반복감이 거슬리거나 여러 음향 레이어가 필요한 ID만 Cue로 교체한다. 발소리처럼 같은 동작이 많이 반복되는 유형은 Cue 활용도가 상대적으로 높으며, BGM·경보·환경 루프는 Concurrency뿐 아니라 컴포넌트의 시작과 정지를 명확히 관리해야 한다.

### 20.6 참고 자료 및 확인 범위

- Epic Games 공식 문서: [Sound Cue Editor — Sound Wave와 Sound Cue 소개](https://dev.epicgames.com/documentation/en-us/unreal-engine/sound-cue-editor-in-unreal-engine?application_version=5.7)
- Epic Games 공식 문서: [Sound Cue Reference — Sound Node별 설명](https://dev.epicgames.com/documentation/en-us/unreal-engine/sound-cue-reference-for-unreal-engine?application_version=5.7)
- Epic Games 공식 문서: [Sound Concurrency Reference Guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/sound-concurrency-reference-guide?application_version=5.7)
- 로컬 UE 5.7 엔진 소스(`Engine/Source/Runtime/Engine`): `Classes/Sound/SoundConcurrency.h`, `Private/GameplayStatics.cpp`, `Private/ActiveSound.cpp`, `Private/SoundBase.cpp`.
- 프로젝트 소스: `Public/SoundSystem/SoundData.h`, `Private/SoundSystem/GameAudioSubsystem.cpp`, 18~19절의 UI Sound 설계 및 구현 기록.

본 절은 공식 자료와 설치된 엔진/프로젝트 소스에 기반한 설명 및 설정 가이드이다. 본 절 작성 과정에서 C++ 코드나 바이너리 사운드 에셋은 수정하지 않았으며, 실제 재생 및 PIE 청취 테스트는 수행하지 않았다.
