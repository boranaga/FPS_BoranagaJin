# 플레이어 숨소리 시스템 설계

- 작성일: 2026-12-26
- 상태: **설계만 완료, 미구현.** 이 문서의 새 클래스, 함수, 설정값은 모두 제안이다.
- 기준: HEAD `2fa2430`의 C++ 코드. 에셋 값은 `DT_CharacterComponents`, `BP_PlayerCharacter` 파일에서 직접 읽었다. 달리기 소모량(50/초), 달리기 하한(50), 대시 비용(100)은 테이블에 저장된 값이 없어 C++ 기본값이다.
- 검증: 3장의 계산식은 별도 스크립트로 시뮬레이션했다(5장). 빌드, PIE, 청취 확인은 하지 않았다.

## 1. 요약

플레이어의 스태미나, 체력, 이동 상태, 산소를 하나의 **호흡 부하 R(0~1)** 로 합치고, 이 값으로 호흡의 빠르기, 크기, 음색을 정한다.

- 새 컴포넌트 `UPlayerBreathingComponent`가 **호흡 위상(phase)** 을 직접 돌리고, 들숨과 날숨 시점마다 짧은 소리를 하나씩 재생한다. 발소리가 보폭 위상에서 발을 딛는 순간 나는 것과 같은 방식이다.
- 스태미나가 회복되기 시작해도 숨은 몇 초 늦게 가라앉는다. 전력 질주 19초 뒤 숨이 완전히 조용해지기까지 약 24초가 걸린다.
- 같은 위상을 `UPlayerCharacterAnimInstance`가 읽어 조준 흔들림에 쓰면, 숨소리와 총의 움직임이 맞는다.
- 소리는 기존 `UGameAudioSubsystem`과 `GameSoundDataAsset`으로 재생한다.
- **프로젝트에 숨소리 음원이 없다.** 구현 전에 음원을 준비해야 한다(7장).

## 2. 현재 코드에서 확인한 사실

### 2.1 입력으로 쓸 수 있는 값

| 출처 | 쓸 값 | 비고 |
|---|---|---|
| `UStaminaComponent` | `GetStaminaPercent()`, `CanRun()` | 최대 1000, 달리기 초당 50 소모, 회복 초당 50, 회복 지연 1초 |
| `UHealthComponent` | `GetHealthPercent()`, `IsBleeding()`, `OnDeath` | 최대 100, 출혈 기준 60%, 큰 피해 기준 25 |
| `UPlayerMovementComponent` | `GetMovementState()`, `IsRunning()`, `IsCrouching()`, `IsProne()`, `GetActualVelocity()`, 점프/착지/대시/벽 달리기 델리게이트 | `GetMovementResetRevision()`으로 텔레포트와 로드를 감지 |
| `UPlayerCharacterAnimInstance` | `AdsAlpha`(조준 정도) | `protected`이므로 읽기 함수가 필요 |
| `UDecompressionSubsystem` | `FindVolumeAt(위치)`의 `GetOxygenConcentration()` | 질식 시작 기준은 기본 0.3 |
| `UInventorySystemComponent` | `IsHeadgearActuallyEquipped()`, `GetEquippedHeadgear()` | 방독면 착용 여부 |

### 2.2 설계에 영향을 주는 함정

1. **`OnStaminaEmpty`와 `IsExhausted()`를 탈진 신호로 쓰면 안 된다.** 달리기는 스태미나가 `MinimumRunStamina`(50) 아래로 내려가면 멈춘다. 그래서 달리기만으로는 0이 되지 않고 약 49에서 멈춘다. 0이 되는 것은 대시로 딱 맞게 다 썼을 때뿐이다. 탈진 판정은 `!CanRun()`으로 하고, 부하 계산도 50을 바닥으로 잡는다.
2. **Shift를 계속 누르면 바닥에서 달리기가 켜졌다 꺼진다.** 1초 뒤 50을 넘는 순간 한 프레임 달리고 다시 멈추는 일이 반복된다. 시뮬레이션에서 40초 동안 달리기가 21번 시작됐다. 달리기 시작/종료에 소리를 직접 걸면 소리가 약 1초마다 튄다. 부드럽게 만든 값을 써야 한다.
3. **스태미나는 달리기와 대시에만 쓰인다.** 점프, 슬라이드, 벽 달리기, 맨틀은 소모가 없으므로 숨소리 쪽에서 따로 더해야 한다.
4. **두 델리게이트의 인자 순서가 반대다.** `OnStaminaChanged`는 (현재, 최대), `OnHealthChanged`는 (최대, 현재)이다. 매 프레임 값을 읽으면 이 문제를 피할 수 있다.
5. **`OnHealthChanged`로 피격을 판단하면 안 된다.** 세이브 로드와 회복에서도 호출되고 피해 종류도 없다. 피격은 `ACharacterPlayer::ReceiveDamage`에서 실제 피해가 적용된 뒤 알린다.
6. **엎드린 동안 `IsCrouching()`도 true다.** `IsProne()`을 먼저 검사한다.
7. **스태미나는 세이브되지 않는다.** 로드 후의 숨은 그 시점의 스태미나로 맞춘다.
8. **애니메이션은 이동보다 먼저 갱신된다.** AnimInstance는 한 프레임 전 호흡 위상을 읽는다. 호흡 주기가 1초 이상이라 문제가 되지 않는다.
9. **AnimInstance의 `MovementState`, `bIsRunning`은 이동 컴포넌트의 복사본이다.** 원본인 이동 컴포넌트를 읽고, AnimInstance에서는 거기에만 있는 값만 가져온다.

### 2.3 이미 있는 비슷한 구조

`UEnemyAudioComponent`의 호흡은 루프 사운드 하나에 `Intensity` 값을 넣는 방식이고, 상태가 바뀌면 값도 즉시 바뀐다. 플레이어 숨소리는 계속 가까이 들리므로 같은 방식은 쓰지 않는다. 이유는 4.1에 있다.

## 3. 호흡 모델

```mermaid
flowchart LR
    ST[StaminaComponent] --> F[피로 F]
    MV[PlayerMovementComponent] --> A[활동 A / 순간 부하 B]
    F --> E[운동 부하 E<br/>빠르게 오르고 천천히 내림]
    A --> E
    HP[HealthComponent] --> H[부상 H]
    OX[OxygenVolume] --> O[저산소 O]
    E --> R[호흡 부하 R]
    H --> R
    O --> R
    R --> P[위상 / 호흡 속도]
    R --> T[단계]
    ADS[AnimInstance AdsAlpha] --> V[볼륨]
    R --> V
    P --> SND[들숨·날숨 재생]
    T --> SND
    V --> SND
    P --> SWAY[AnimInstance 조준 흔들림]
    SND -.선택.-> AI[AI 청각]
```

### 3.1 피로 F

스태미나 비율을 S, 달리기 하한 비율을 Smin = 50 / 1000 = 0.05라고 하면:

$$F = \operatorname{clamp}\left(\frac{1-S}{1-S_{min}}, 0, 1\right)^{1.2}$$

더 달릴 수 없는 순간 F가 1이 된다. 지수 1.2는 초반에 숨이 덜 차게 한다.

### 3.2 활동 A와 순간 부하 B

A는 지금 하는 동작의 최소 부하다. 땅 위 이동은 `실제 속도 / 기준 속도`를 곱한다.

| 상태 | A | | 순간 동작 | B 증가량 |
|---|---|---|---|---|
| 정지 | 0 | | 점프 | 0.06 |
| 앉아 걷기 | 0.06 | | 벽 점프 | 0.08 |
| 걷기 | 0.10 | | 대시 | 0.12 |
| 포복 | 0.15 | | 맨틀 시작 | 0.10 |
| 공중 | 0.20 | | 강한 착지 | 0.05~0.12 (낙하 속도) |
| 슬라이드 | 0.35 | | | |
| 달리기 | 0.45 | | | |
| 벽 달리기, 맨틀 | 0.50 | | | |

B는 최대 0.4까지 쌓이고 반감기 3초로 줄어든다.

### 3.3 운동 부하 E: 늦게 가라앉는 숨

$$T = \operatorname{clamp}(\max(F, A) + B, 0, 1), \qquad E \leftarrow E + (T - E)\left(1 - 2^{-\Delta t / h}\right)$$

반감기 h는 오를 때 1.2초, 내릴 때 4초다. 이 식은 프레임 속도에 영향을 받지 않는다. 30, 60, 144fps 시뮬레이션 결과가 0.01 이내로 같았다.

### 3.4 부상 H와 저산소 O

- **H** = clamp((0.5 − 체력 비율) / 0.35, 0, 1). 체력 50%에서 시작해 15%에서 최대다. 출혈 중이면 0.15를 더한다. 반감기 1초로 부드럽게 한다.
- **O**: 산소 농도 0.6에서 0, 질식 기준(0.3)에서 1. 피해가 시작되기 **전에** 숨이 가빠져 경고 역할을 한다. 산소 볼륨 밖이면 0으로 본다. 반감기 1.5초, 조회는 0.25초마다 한다.

### 3.5 합치기

$$R = 1 - (1 - E)(1 - 0.5H)(1 - 0.8O)$$

단순 덧셈과 달리 1을 넘지 않고, 이미 숨이 찬 상태에서 부상이 더해져도 자연스럽게 포화된다. 부상만으로는 R이 0.5까지만 오른다.

### 3.6 출력

| 출력 | 식 | R=0 | R=1 |
|---|---|---|---|
| 분당 호흡 수 | 14 + 32R | 14회 (4.3초 주기) | 46회 (1.3초 주기) |
| 들숨 비율 | 0.40 + 0.10R | 40% | 50% |
| 기본 볼륨 | smoothstep(0.15, 0.85, R) | 무음 | 1 |

평상시에는 소리가 없다. 계속 들리는 숨소리는 금방 거슬리기 때문이다. 무음이어도 위상은 계속 돌아가므로 조준 흔들림은 유지된다.

**음색 단계**는 경계에서 깜빡이지 않도록 올라갈 때와 내려갈 때 기준을 다르게 둔다.

| 단계 | 진입 R | 이탈 R | 느낌 |
|---|---|---|---|
| Calm | - | - | 무음 또는 거의 들리지 않는 코 호흡 |
| Light | 0.20 | 0.12 | 가벼운 입 호흡 |
| Medium | 0.45 | 0.35 | 뚜렷하게 가쁜 숨 |
| Heavy | 0.75 | 0.62 | 헐떡임 |

H가 0.5 이상이고 단계가 Heavy가 아니면 같은 위치에 **Injured** 음색(떨리고 끊기는 숨)을 쓴다.

**볼륨 보정**: 은밀 배율 = 앉기 0.6, 엎드리기 0.5, 그 외 1. 조준 중이면 여기에 `lerp(1, 0.7, AdsAlpha)`를 곱한다. 다만 숨이 많이 차면 억누를 수 없다.

$$V = V_{base}(R) \cdot \operatorname{lerp}(\text{은밀 배율}, 1, E^2)$$

## 4. 재생 방식

### 4.1 방식 비교

| 방식 | 장점 | 단점 |
|---|---|---|
| A. 단계별 루프를 크로스페이드 | 구현이 가장 쉬움 | 빠르기를 바꾸려면 피치도 바뀜. 전환 때 두 숨이 겹침. 흔들림과 맞출 수 없음 |
| B. 위상에 맞춘 들숨·날숨 단발음 **(추천)** | 빠르기, 크기, 음색을 각각 조절. 흔들림, AI 소음과 시점 일치. 발소리와 같은 구조 | 짧게 잘린 음원이 필요 |
| C. MetaSound 안에서 전부 처리 | 샘플 단위로 정확 | 위상이 오디오 쪽에 있어 게임 코드가 읽기 어려움 |

B로 하되, 각 SoundID에는 랜덤 변주가 든 Sound Cue나 MetaSound를 넣는다.

### 4.2 한 호흡의 진행

1. 위상 φ가 0을 지나면 **들숨**. 이때 이번 호흡의 단계와 들숨 비율을 고정한다. 숨 도중에 음색이 바뀌지 않게 하기 위해서다.
2. φ가 들숨 비율을 지나면 **날숨**. 볼륨은 들숨 0.8, 날숨 1.0을 곱한다.
3. 다음 소리를 낼 때 이전 소리가 남아 있으면 0.08초 동안 페이드아웃한다.
4. 프레임이 길어 여러 시점을 한 번에 지나도 마지막 하나만 재생한다.

### 4.3 목소리는 하나

숨, 기침, 피격음, 사망음은 같은 입에서 나오므로 동시에 나면 안 된다.

| 우선순위 | 소리 | 조건 |
|---|---|---|
| 100 | 사망 `Player_Death` | `OnDeath`. 이후 호흡 정지 |
| 60 | 기침 `Player_Cough` | 가스 피해. 방독면이 막으면 피해가 없으므로 자동으로 나지 않음. 재사용 대기 2.5~4초 |
| 60 | 크게 들이쉼 `Player_Gasp` | O가 0.7 이상이었다가 0.3 아래로 내려갈 때 |
| 50 | 피격 `Player_Hurt` | 총알, 근접, 폭발, 돌진 피해. 재사용 대기 0.4초 |
| 10 | 호흡 | 위 소리가 없을 때 |

높은 소리가 나면 숨을 페이드아웃하고, 끝나면 들숨부터 다시 시작한다. `Player_Hurt`와 `Player_Death`는 `ESoundID`에 이미 있지만 C++에서 재생하는 곳이 없다.

### 4.4 특수 상황

| 상황 | 처리 |
|---|---|
| 다운(`EMS_Downed`) | 첫 0.4초는 숨이 막힌 듯 정지, 이후 Injured 음색 |
| 텔레포트, 로드, 빙의 | `GetMovementResetRevision()`이 바뀌면 재생 중인 숨을 멈추고 B를 0, E를 현재 F로 맞춤 |
| 캐비닛, 엘리베이터 | 이동 연출 중에는 스태미나가 회복되지 않으므로 숨이 잠시 유지됨. 의도된 동작으로 둠 |
| 방독면 | 음원은 그대로 쓰고 로패스 필터와 볼륨 1.2배로 답답한 느낌을 줌 |
| 로컬 플레이어가 아님 | 재생하지 않음 |

## 5. 시뮬레이션 결과

### 5.1 19초 전력 질주 후 정지 (체력 100%)

| 시각 | 스태미나 | R | 분당 호흡 | 단계 |
|---|---|---|---|---|
| 3초 | 849 | 0.37 | 26 | Light |
| 10초 | 499 | 0.45 | 28 | Light (10.1초에 Medium) |
| 15초 | 249 | 0.66 | 35 | Medium |
| 19초 (정지) | 50 | 0.89 | 43 | Heavy (16.6초부터) |
| 22초 | 152 | 0.94 | 44 | Heavy |
| 30초 | 552 | 0.67 | 36 | Heavy |
| 35초 | 802 | 0.43 | 28 | Medium |
| 40초 | 1000 | 0.21 | 21 | Light |
| 45초 | 1000 | 0.09 | 17 | Calm (43.1초부터) |

멈춘 직후 잠시 더 가빠졌다가 가라앉는다. 스태미나가 다 찬 뒤에도 몇 초간 숨이 남는다.

### 5.2 그 밖의 경우

| 상황 | 결과 |
|---|---|
| 5초만 달리고 정지 | Light까지만 오르고, 멈춘 뒤 약 9초에 조용해짐 |
| Shift를 40초 계속 누름 | 바닥에서 달리기가 반복해 켜져도 Heavy가 유지되고 단계가 깜빡이지 않음 |
| 가만히 있음, 체력 40% / 30% / 15% | R 0.14 / 0.29 / 0.50, 단계 Calm / Light / Medium |

체력 15%는 H가 최대이므로 실제로는 Medium 대신 Injured 음색이 난다.

## 6. 코드 구조

### 6.1 새 파일

| 파일 | 내용 |
|---|---|
| `Public/Characters/Player/PlayerBreathingSettings.h` | `FPlayerBreathingSettings`, `EPlayerBreathTier`, 입력/상태 구조체 |
| `Public/Characters/Player/PlayerBreathingModel.h` | 3장의 계산. 월드와 액터 없이 테스트할 수 있는 순수 함수 |
| `Public/Characters/Player/PlayerBreathingComponent.h`, `.cpp` | 입력 수집, 위상 진행, 재생 |
| `Private/Characters/Player/PlayerBreathingTests.cpp` | 자동 테스트 |

```cpp
// 제안 코드: 프로젝트에 적용되지 않음
struct FPlayerBreathInputs
{
    float StaminaPercent = 1.f;
    float MinRunStaminaPercent = 0.05f;
    float HealthPercent = 1.f;
    bool bBleeding = false;
    float Activity = 0.f;       // 3.2의 A
    float OxygenRatio = 1.f;
    float SuffocationThreshold = 0.3f;
};

struct FPlayerBreathState
{
    float Exertion = 0.f, Burst = 0.f, Injury = 0.f, Hypoxia = 0.f;
    float Load = 0.f;           // R
    float Phase = 0.f;          // [0, 1): 0 = 들숨 시작
    float InhaleRatio = 0.4f;   // 이번 호흡에 고정
    EPlayerBreathTier Tier = EPlayerBreathTier::Calm;
};

UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class UPlayerBreathingComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    float GetBreathPhase() const;                       // 흔들림용
    float GetBreathLoad() const;                        // HUD, 후처리 효과용
    void NotifyDamage(const FDamageParams& Applied);    // ReceiveDamage에서 호출

    DECLARE_MULTICAST_DELEGATE_OneParam(FOnPlayerBreath, const FPlayerBreathEvent&);
    FOnPlayerBreath OnBreath;                           // 들숨/날숨마다. 테스트와 디버그용

private:
    UPROPERTY(EditDefaultsOnly, Category = "Breathing")
    FPlayerBreathingSettings Settings;

    FPlayerBreathState State;

    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> VoiceComponent;         // 지금 나는 목소리 하나
};
```

**틱 순서**: `UStaminaComponent`는 `TG_PostPhysics`에서 이동 컴포넌트 뒤에 돈다. 숨소리도 `TG_PostPhysics`로 두고 스태미나 컴포넌트를 선행 조건으로 걸어, 같은 프레임의 최신 값을 읽는다.

### 6.2 기존 코드 변경

| 대상 | 변경 |
|---|---|
| `ACharacterPlayer` | 컴포넌트 생성과 Getter. `ReceiveDamage`에서 `AppliedInfo`를 만든 뒤 `NotifyDamage` 호출 |
| `UStaminaComponent` | `GetMinimumRunStamina()` 추가 (현재 private 값) |
| `AOxygenVolume` | `GetSuffocationThreshold()` 추가 |
| `ESoundID` | **맨 끝에** 추가: `Player_Breath_Light/Medium/Heavy/Injured_In`과 `_Out` 8개, `Player_Cough`, `Player_Gasp` |
| `UGameAudioSubsystem::PlaySoundAttached` | `VolumeScale`, `PitchScale` 인자 추가(기본 1). `PlaySoundAtLocation`에는 이미 있음 |
| `UPlayerCharacterAnimInstance` | `GetAdsAlpha()` 추가, 호흡 흔들림 추가(6.3) |

설정은 발소리와 똑같이 `BP_PlayerCharacter`의 컴포넌트에 둔다. 자주 조정하는 값은 반감기, 분당 호흡 수 범위, 볼륨 구간, 단계 기준이다.

`PlayerCharacterAnimInstance.cpp`는 CP949 인코딩이다(`.h`는 UTF-8). UTF-8로 다시 저장하면 한글 주석이 깨지므로 주의한다.

### 6.3 조준 흔들림 연동

현재 조준 흔들림(`UpdateAdsSway`)은 시점 회전과 이동 입력에만 반응한다. 호흡 위상으로 만든 작은 상하 회전을 `ApplySwayToRightHand`에서 더한다.

$$\text{Pitch} = \operatorname{lerp}(0.1°, 0.5°, R) \cdot w(\phi) \cdot \operatorname{lerp}(\text{HipScale}, 1, AdsAlpha)$$

w(φ)는 들숨 동안 −1에서 1로, 날숨 동안 1에서 −1로 부드럽게 움직이는 곡선이다. `ApplySwayToRightHand`는 기존 흔들림이 0이면 바로 반환하므로, 그 검사 **전에** 호흡 값을 합쳐야 한다. 설정은 `DT_PlayerAnim`에 둔다.

발사체는 카메라에서 나가므로 이 흔들림은 보이기만 하고 명중에는 영향을 주지 않는다.

### 6.4 AI 청각 (기본 꺼짐)

발소리의 AI 소음은 BP에서 켜져 있다. 숨소리도 날숨마다 `UAISense_Hearing::ReportNoiseEvent`를 부르면 되지만 **기본값은 끔**을 추천한다.

- 적은 일반 소음을 들으면 그 위치를 조사하러 간다. 숨소리가 1~2초마다 보고되면 가만히 숨어 있어도 위치가 계속 갱신된다.
- 켤 경우: Medium 이상에서만, 3초에 한 번 이하, `MaxRange` 600cm에 Loudness = V. 엔진은 두 값을 곱하므로 최대 6m다.
- 사용자 볼륨 설정과 무관하게 계산해야 한다.

## 7. 필요한 음원

`Content`에서 숨소리로 보이는 이름의 에셋을 찾지 못했다. 아래가 필요하다.

| 종류 | 변주 수 | 길이 |
|---|---|---|
| Light 들숨 / 날숨 | 각 4 | 0.8초 이하 |
| Medium 들숨 / 날숨 | 각 5 | 0.7초 이하 |
| Heavy 들숨 / 날숨 | 각 6 | 0.6초 이하 |
| Injured 들숨 / 날숨 | 각 4 | 0.9초 이하 |
| 기침 / 크게 들이쉼 | 4 / 2 | 1.5초 이하 |
| 피격 / 사망 | 5 / 2 | 0.6초 / 2초 이하 |

- 모두 **같은 사람 목소리**여야 한다. 단계가 바뀔 때 다른 사람처럼 들리면 어색하다.
- 앞쪽 무음은 잘라낸다. 무음이 있으면 흔들림과 어긋난다.
- 모노, 감쇠 없음, 사운드 클래스는 `SC_SFX`로 한다. 랜덤 피치는 ±0.03 정도로 작게 한다.

음원이 없어도 1, 2단계는 진행할 수 있다. 등록되지 않은 소리는 조용히 넘어간다.

## 8. 구현 순서

| 단계 | 작업 | 완료 기준 |
|---|---|---|
| 1 | 계산 모델, 설정, 자동 테스트 | 5장 수치가 테스트에서 재현됨 |
| 2 | 컴포넌트, 입력 수집, 화면 디버그 표시 | PIE에서 R, 분당 호흡, 단계가 상황에 맞게 변함 |
| 3 | SoundID, 재생, 우선순위, 음원 등록 | 질주, 회복, 부상 숨소리가 끊김 없이 이어짐 |
| 4 | 기침, 크게 들이쉼, 피격, 사망, 방독면 | 두 목소리가 겹치지 않음 |
| 5 | 조준 흔들림 | 숨소리와 총 움직임이 맞음 |
| 6 (선택) | AI 청각, 숨 참기, 달리기 보폭과 호흡 맞추기 | 9장 결정에 따름 |

### 테스트

- **자동(`FPS.Breathing.*`)**: 30/60/144fps 결과 일치, 스태미나 49에서 F가 1, 단계가 경계에서 깜빡이지 않음, 긴 프레임에서 소리 1회, 비정상 설정값 보정, SoundID 등록 확인
- **PIE**: 질주 후 회복, Shift 계속 누르기, 저체력 정지, 앉기와 엎드리기, 가스(방독면 유무), 창문 파손으로 산소 감소, 사망 후 로드, 텔레포트, 캐비닛 진입

## 9. 결정이 필요한 항목

| 번호 | 질문 | 추천 |
|---|---|---|
| D1 | 평상시 숨소리를 낼까? | 내지 않음. 필요하면 볼륨 구간의 시작값(0.15)을 낮추면 됨 |
| D2 | 적이 숨소리를 듣게 할까? | 우선 끔. 숨 참기와 함께 도입하면 숨는 플레이에 긴장감을 줄 수 있음 |
| D3 | 숨 참기 키를 넣을까? | 2차 작업. 참는 동안 스태미나를 쓰고, 놓으면 `Player_Gasp` 재생 |
| D4 | 호흡 흔들림이 명중에도 영향을 줄까? | 보이기만 함 |

## 10. 관련 파일과 문서

- `Source/FPS_BoranagaJin/Private/Characters/StaminaComponent.cpp`, `HealthComponent.cpp`
- `Source/FPS_BoranagaJin/Private/Characters/Player/PlayerMovementLocomotion.cpp` (`SyncStaminaActivity`), `CharacterPlayer.cpp` (`ReceiveDamage`)
- `Source/FPS_BoranagaJin/Private/Animations/PlayerCharacterAnimInstance.cpp` (`UpdateAdsSway`, `ApplySwayToRightHand`)
- `Source/FPS_BoranagaJin/Private/SoundSystem/GameAudioSubsystem.cpp`, `Public/SoundSystem/SoundID.h`
- [PlayerFootstep_System.md](PlayerFootstep_System.md), [SoundSystem_Analysis.md](SoundSystem_Analysis.md), [ADS_AimSystem.md](ADS_AimSystem.md), [Prone_System.md](Prone_System.md)
