# 플레이어 숨소리 시스템

- 작성일: 2026-12-26 (설계), 2026-12-27 (구현)
- 상태: **1~5단계 구현 완료.** 6단계(AI 청각, 숨 참기)는 9장의 결정에 따라 넣지 않았다.
- 검증: 빌드와 자동 테스트를 통과했고, 실제 맵을 화면 없이 실행해 재생 시점을 확인했다(8장). **귀로 듣는 확인과 음량 조정은 아직 하지 않았다.**
- 남은 음원: 사망(`Player_Death`). 코드는 준비되어 있고, 등록하기 전까지 조용히 넘어간다. 기침(`Player_Cough`)은 2027-01-01에 합성한 임시 소리로 등록했다.

## 1. 요약

플레이어의 스태미나, 체력, 이동 상태, 산소를 하나의 **호흡 부하 R(0~1)** 로 합치고, 이 값으로 호흡의 빠르기, 크기, 음색을 정한다.

- 새 컴포넌트 `UPlayerBreathingComponent`가 **호흡 위상(phase)** 을 직접 돌리고, 들숨과 날숨 시점마다 짧은 소리를 하나씩 재생한다. 발소리가 보폭 위상에서 발을 딛는 순간 나는 것과 같은 방식이다.
- 스태미나가 회복되기 시작해도 숨은 몇 초 늦게 가라앉는다. 전력 질주 19초 뒤 숨이 완전히 조용해지기까지 약 24초가 걸린다.
- 같은 위상을 `UPlayerCharacterAnimInstance`가 읽어 조준 흔들림에 쓰면, 숨소리와 총의 움직임이 맞는다.
- 소리는 기존 `UGameAudioSubsystem`과 `GameSoundDataAsset`으로 재생한다.
- 음원은 `/Game/BORANAGA/Sound/Character/PlayerBreath`의 녹음에서 들숨과 날숨을 하나씩 잘라 만들었다(7장).

## 2. 현재 코드에서 확인한 사실

### 2.1 입력으로 쓸 수 있는 값

| 출처 | 쓸 값 | 비고 |
|---|---|---|
| `UStaminaComponent` | `GetStaminaPercent()`, `CanRun()` | 최대 1000, 달리기 초당 50 소모, 회복 초당 50, 회복 지연 1초 |
| `UHealthComponent` | `GetHealthPercent()`, `IsBleeding()`, `OnDeath` | 최대 100, 출혈 기준 60%, 큰 피해 기준 25 |
| `UPlayerMovementComponent` | `GetMovementState()`, `IsRunning()`, `IsCrouching()`, `IsProne()`, `GetActualVelocity()`, 점프/착지/대시/벽 달리기 델리게이트 | `GetMovementResetRevision()`으로 텔레포트와 로드를 감지 |
| `UPlayerCharacterAnimInstance` | `GetAdsAlpha()`(조준 정도) | 이번에 추가한 읽기 함수 |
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
| 공중 | 0.20 | | 강한 착지 | 0.05~0.12 (낙하 속도 400~1200cm/s) |
| 슬라이드 | 0.35 | | | |
| 달리기 | 0.45 | | | |
| 벽 달리기, 맨틀 | 0.50 | | | |
| 다운 | 0.70 | | | |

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

B로 구현했다. 각 SoundID에는 변주를 무작위로 고르는 Sound Cue가 들어 있다.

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
| 60 | 기침 `Player_Cough` | 가스 피해. 방독면이 막으면 피해가 없으므로 자동으로 나지 않음. 재사용 대기 2.5~4초. 가스 줄기에 처음 닿으면 피격음 뒤 0.8초 동안 나지 않음 |
| 60 | 크게 들이쉼 `Player_Gasp` | O가 0.7 이상이었다가 0.3 아래로 내려갈 때 |
| 50 | 피격 `Player_Hurt` | 총알, 근접, 폭발, 돌진, 감전 피해와 가스 줄기에 처음 닿을 때([GasPipe_PlayerReaction.md](GasPipe_PlayerReaction.md)). 재사용 대기 0.4초 |
| 10 | 호흡 | 위 소리가 없을 때 |

높은 소리가 나면 숨을 페이드아웃한다. 그동안 위상은 숨을 다 내쉰 지점까지만 가서 기다리고, 소리가 끝나면 들숨부터 다시 시작한다. 위상이 건너뛰지 않으므로 총도 튀지 않는다. 등록되지 않은 소리는 숨을 끊지 않는다.

### 4.4 특수 상황

| 상황 | 처리 |
|---|---|
| 다운(`EMS_Downed`) | 첫 0.4초는 숨이 막힌 듯 정지, 이후 Injured 음색. 스태미나가 가득해도 들리도록 활동 값을 0.70으로 둠 |
| 텔레포트, 로드, 빙의 | `GetMovementResetRevision()`이 바뀌면 재생 중인 숨을 멈추고 B를 0, E를 현재 F로 맞춤 |
| 캐비닛, 엘리베이터 | 이동 연출 중에는 스태미나가 회복되지 않으므로 숨이 잠시 유지됨. 의도된 동작으로 둠 |
| 방독면(`AGasMaskItem`) | 방독면 녹음으로 만든 전용 소리를 씀. 단계별 음색은 없고, 부하에 따라 피치가 0.95에서 1.12로 올라감. 유리창의 김도 같은 호흡 상태(`GetWave()`, `Load`)를 읽어 날숨에 커지고 들숨에 작아짐 ([GasMask_Design.md](GasMask_Design.md) 4장) |
| 추위(체온 부하 -0.5 이하) | 떨리는 숨소리 `Player_Breath_Cold_In/Out`을 씀. Heavy 단계와 방독면에서는 기존 소리 유지. 쉬고 있어도 들리도록 최소 크기를 `ColdVolume`(0.5)으로 정함 ([RoomTemperature_Design.md](RoomTemperature_Design.md)) |
| 로컬 플레이어가 아님 | 재생하지 않음 |

## 5. 시뮬레이션 결과

이 표의 주요 수치는 자동 테스트 `FPS.Breathing.Sprint`와 `.Load`가 C++ 코드로 다시 확인한다.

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
| `Public/Characters/Player/PlayerBreathingSettings.h` | 설정 `FPlayerBreathingSettings`, `FPlayerBreathSwaySettings`, 단계 `EPlayerBreathTier` |
| `Public/Characters/Player/PlayerBreathingModel.h`, `.cpp` | 3장의 계산과 위상 진행(`FPlayerBreathState`). 월드와 액터 없이 테스트할 수 있음 |
| `Public/Characters/Player/PlayerBreathingComponent.h`, `.cpp` | `UPlayerBreathingComponent`: 입력 수집, 재생, 우선순위 |
| `Private/Characters/Player/PlayerBreathingTests.cpp` | 자동 테스트 |

다른 코드에서 쓸 함수는 다음과 같다.

| 함수 | 용도 |
|---|---|
| `ACharacterPlayer::GetBreathingComponent()` | 컴포넌트 |
| `GetBreathLoad()`, `GetBreathTier()` | 호흡 부하 R과 단계. HUD나 후처리용. 블루프린트에서도 사용 가능 |
| `GetBreathPhase()`, `GetBreathWave()` | 위상(0~1)과 폐가 찬 정도(−1~1) |
| `OnBreath` | 들숨과 날숨마다 호출되는 델리게이트 |
| `GetCurrentVoice()` | 지금 입에서 나는 소리 |

**틱 순서**: `UStaminaComponent`는 `TG_PostPhysics`에서 이동 컴포넌트 뒤에 돈다. 숨소리도 `TG_PostPhysics`이고 스태미나 컴포넌트를 선행 조건으로 걸어, 같은 프레임의 최신 값을 읽는다.

### 6.2 기존 코드 변경

| 대상 | 변경 |
|---|---|
| `ACharacterPlayer` | 컴포넌트 생성과 Getter. `ReceiveDamage`에서 실제 적용된 피해를 `NotifyDamage`로 전달 |
| `UStaminaComponent` | `GetMinimumRunStamina()` 추가 |
| `AOxygenVolume` | `GetSuffocationThreshold()` 추가 |
| `ESoundID` | 맨 끝에 12개 추가: `Player_Breath_Light/Medium/Heavy/Injured/Mask_In`과 `_Out`, `Player_Cough`, `Player_Gasp` |
| `UGameAudioSubsystem::PlaySoundAttached` | `VolumeScale`, `PitchScale` 인자 추가(기본 1). 기존 호출의 동작은 그대로임 |
| `UPlayerCharacterAnimInstance` | `GetAdsAlpha()`, 호흡 흔들림(6.3) |
| `FPlayerAnimationData` (`DT_PlayerAnim`) | `BreathSway` 추가 |

### 6.3 조준 흔들림 연동

기존 조준 흔들림(`UpdateAdsSway`)은 시점 회전과 이동 입력에만 반응한다. 여기에 호흡 위상으로 만든 작은 상하 회전을 `ApplySwayToRightHand`에서 더한다. 숨을 들이쉬면 총구가 올라간다.

$$\text{Pitch} = \operatorname{lerp}(0.1°, 0.5°, R) \cdot w(\phi) \cdot \operatorname{lerp}(\text{HipScale}, 1, AdsAlpha)$$

w(φ)는 들숨 동안 −1에서 1로, 날숨 동안 1에서 −1로 부드럽게 움직이는 곡선이다. 설정은 `DT_PlayerAnim`의 `BreathSway`에 있다(`Pitch` 0.1°/0.5°, `HipScale` 0.4). 무기의 `bEnableSway`가 꺼져 있으면 호흡 흔들림도 꺼진다. 총이 아닌 손전등이나 맨손에는 적용되지 않는다.

발사체는 카메라에서 나가므로 이 흔들림은 보이기만 하고 명중에는 영향을 주지 않는다.

### 6.4 설정과 확인 방법

숨소리 설정은 `BP_PlayerCharacter`의 `BreathingComponent`에 있다. 자주 만질 값은 다음과 같다.

| 바꾸고 싶은 것 | 설정 | 기본값 |
|---|---|---|
| 숨소리 전체 크기 | `Volume` | 1 |
| 특정 소리의 크기 | `GameSoundDataAsset`의 해당 항목 `VolumeMultiplier` | 1 (`Player_Hurt`는 0.7) |
| 평상시에도 들리게 | `VolumeLoadRange`의 X를 낮춤 | 0.15 |
| 숨이 더 빨리 / 늦게 가라앉게 | `FallHalfLife` | 4초 |
| 호흡 속도 | `BreathsPerMinute` | 14, 46 |
| 단계가 바뀌는 시점 | `TierEnter`, `TierExit` | 3.6의 표 |
| 소리 끄기 | `bEnableSound` (흔들림은 유지) | 켜짐 |

콘솔에서 `fps.Breathing.Debug 1`을 입력하면 부하, 단계, 분당 호흡 수, 현재 소리가 화면에 나온다. `log LogPlayerBreathing Verbose`는 숨마다 한 줄씩 로그를 남긴다.

### 6.5 AI 청각 (구현하지 않음)

**2027-01-01 추가:** 캐비닛 안에서 내는 거친 숨(Heavy, 부상)만 날숨마다 4m까지 적에게 들린다(`CabinetNoiseRange`, [EnemyAI_Design.md](EnemyAI_Design.md) §12.40). 아래 내용은 캐비닛 밖에 그대로 적용된다.

발소리의 AI 소음은 BP에서 켜져 있다. 숨소리는 D2의 추천안에 따라 **적에게 들리지 않는다.** 나중에 넣는다면 날숨마다 `UAISense_Hearing::ReportNoiseEvent`를 부르면 된다.

- 적은 일반 소음을 들으면 그 위치를 조사하러 간다. 숨소리가 1~2초마다 보고되면 가만히 숨어 있어도 위치가 계속 갱신된다.
- 넣을 경우: Medium 이상에서만, 3초에 한 번 이하, `MaxRange` 600cm에 Loudness = V. 엔진은 두 값을 곱하므로 최대 6m다.
- 사용자 볼륨 설정과 무관하게 계산해야 한다.

## 7. 음원

원본 16개는 그대로 두고, 필요한 부분만 잘라 새 에셋으로 만들었다. 모두 모노이고, 앞쪽 무음을 제거하고 음량을 맞췄다. **파형과 스펙트럼을 분석해 골랐으며, 직접 들어 보고 고른 것은 아니다.**

| 소리 | 원본 | 변주 (들숨 / 날숨) |
|---|---|---|
| Light | `heavy-breath-male-63980`의 느린 뒷부분(13~21초) | 3 / 4 |
| Medium | 같은 파일의 앞부분(0~6초) | 5 / 5 |
| Heavy | 같은 파일의 가장 빠른 부분(4~12초) | 6 / 6 |
| Injured | Light와 같은 구간에 7~8Hz의 떨림을 더함 | 2 / 3 |
| Mask | `gas-mask-breath-69348` | 4 / 5 |
| Gasp | `breathe-in-breathe-out-101088`, `inhale-exhale-230173`의 들숨 | 2 |
| Hurt | 프로젝트에 이미 있던 `Import_Download/Player`의 `paingrunts_02`, `_03` | 2 |
| 기침 | 합성한 임시 소리 (`Tools/PlayerCough`) | 4 |
| 사망 | **없음** | - |

- 네 단계를 모두 `heavy-breath-male` 하나에서 만든 이유는 같은 사람 목소리로 이어지게 하기 위해서다. 들숨과 날숨이 뚜렷하게 나뉘고 잡음도 적었다.
- 나머지 파일은 여성 목소리로 표시되어 있거나, 배경 잡음이 크거나, 심장 소리가 섞여 있거나, 위 파일과 역할이 겹쳐 쓰지 않았다.
- Injured는 임시에 가깝다. 실제로 떨리는 숨 녹음이 있으면 바꾸는 것이 좋다.

| 위치 (`/Game/BORANAGA/Sound/Character/PlayerBreath/`) | 내용 |
|---|---|
| `Clips/SW_PlayerBreath_*` | 잘라낸 소리 45개 |
| `Cues/PlayerBreath_*_Cue`, `Cues/PlayerHurt_Cue` | 무작위 재생 큐 12개. 사운드 클래스는 `SC_SFX` |

소리를 바꾸려면 큐의 Wave Player를 교체하거나 Random 노드에 추가한다. 사망 소리는 `GameSoundDataAsset`의 `SoundDataMap`에 `Player_Death` 항목을 추가하면 바로 재생된다. 거리 감쇠(Attenuation)는 비워 둔다.

## 8. 구현 단계와 검증

| 단계 | 작업 | 상태 |
|---|---|---|
| 1 | 계산 모델, 설정, 자동 테스트 | 완료 |
| 2 | 컴포넌트, 입력 수집, 화면 디버그 표시 | 완료 |
| 3 | SoundID, 재생, 우선순위, 음원 등록 | 완료 |
| 4 | 크게 들이쉼, 피격, 방독면 | 완료 |
| 4 | 기침 | 완료 (임시 음원) |
| 4 | 사망 | 코드 완료, 음원 없음 |
| 5 | 조준 흔들림 | 완료 |
| 6 (선택) | AI 청각, 숨 참기, 달리기 보폭과 호흡 맞추기 | 하지 않음 (9장) |

### 자동 테스트 (모두 통과)

| 테스트 | 확인 내용 |
|---|---|
| `FPS.Breathing.Sprint` | 5.1의 수치, 30/60/144fps 일치, Shift를 계속 눌러도 단계가 깜빡이지 않음 |
| `FPS.Breathing.Load` | 스태미나 49에서 탈진, 체력별 부하, 산소, 순간 부하의 한도 |
| `FPS.Breathing.Phase` | 들숨과 날숨 시점, 멈췄다가 들숨부터 재개, 긴 프레임, 잘못된 설정값 보정, 끊김 없는 흔들림 |
| `FPS.Breathing.Assets` | 숨소리 10개와 `Player_Gasp`, `Player_Hurt`, `Player_Cough`의 등록, 사운드 클래스, 길이 |
| `FPS.BreathingRuntime.Player` | 실제 맵: 평상시 무음, 탈진, 피격 후 재개, 저체력, 사망 후 정지 |
| `FPS.BreathingRuntime.Voices` | 실제 맵: 산소 부족과 크게 들이쉼, 다운, 가스 줄기의 피격음과 기침, 방독면, 소총이 호흡과 함께 움직임(상관계수 0.998), 이동 상태 리셋 |

`FPS.BreathingRuntime`은 플레이어가 있는 맵에서 실행한다.

```text
UnrealEditor-Cmd <프로젝트.uproject> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -RenderOffscreen -muteaudio -userdir=<임시 폴더> -ExecCmds="Automation RunTests FPS.BreathingRuntime; Quit"
```

### PIE에서 직접 확인할 것

- 질주 후 회복할 때 단계가 바뀌는 느낌과 숨소리의 크기(발소리, 총소리와 비교)
- 조준 중 호흡 흔들림의 크기
- 앉기와 엎드리기의 작은 숨, 저체력의 떨리는 숨, 방독면 숨소리
- 가스, 창문 파손으로 인한 산소 감소, 세이브 로드, 캐비닛과 엘리베이터

## 9. 결정한 항목

2026-12-27에 모두 추천안으로 정했다.

| 번호 | 질문 | 결정 |
|---|---|---|
| D1 | 평상시 숨소리를 낼까? | 내지 않음. 필요하면 볼륨 구간의 시작값(0.15)을 낮추면 됨 |
| D2 | 적이 숨소리를 듣게 할까? | 넣지 않음. 나중에 숨 참기와 함께 도입하면 숨는 플레이에 긴장감을 줄 수 있음 |
| D3 | 숨 참기 키를 넣을까? | 이번에는 넣지 않음. 넣는다면 참는 동안 스태미나를 쓰고, 놓으면 `Player_Gasp` 재생 |
| D4 | 호흡 흔들림이 명중에도 영향을 줄까? | 보이기만 함 |

## 10. 관련 파일과 문서

- `Source/FPS_BoranagaJin/Private/Characters/StaminaComponent.cpp`, `HealthComponent.cpp`
- `Source/FPS_BoranagaJin/Private/Characters/Player/PlayerMovementLocomotion.cpp` (`SyncStaminaActivity`), `CharacterPlayer.cpp` (`ReceiveDamage`)
- `Source/FPS_BoranagaJin/Private/Animations/PlayerCharacterAnimInstance.cpp` (`UpdateAdsSway`, `ApplySwayToRightHand`)
- `Source/FPS_BoranagaJin/Private/SoundSystem/GameAudioSubsystem.cpp`, `Public/SoundSystem/SoundID.h`
- [GasMask_Design.md](GasMask_Design.md), [PlayerFootstep_System.md](PlayerFootstep_System.md), [SoundSystem_Analysis.md](SoundSystem_Analysis.md), [ADS_AimSystem.md](ADS_AimSystem.md), [Prone_System.md](Prone_System.md)
