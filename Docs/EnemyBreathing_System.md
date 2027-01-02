# Enemy 숨소리 시스템

작성일: 2026-12-30

## 1. 요약

Enemy가 머리 위치에서 들숨과 날숨 소리를 번갈아 낸다. 쉴 때는 가까이에서만 작게 들리고, 쫓거나 싸우거나 지치거나 다치면 빠르고 거칠어진다. 몰래 다가오거나(Stalk) 매복 중일 때(AmbushWait)는 숨을 참는다.

숨소리는 플레이어에게만 들린다. AI에는 소음으로 보고하지 않는다.

## 2. 플레이어 숨소리 시스템을 어디까지 다시 썼는가

| 플레이어 쪽 | 판단 | 이유 |
|---|---|---|
| `FPlayerBreathState` (부하, 단계, 박자 계산) | 그대로 사용 | 월드나 액터에 의존하지 않는 계산이라 입력만 바꾸면 된다 |
| `FPlayerBreathingSettings` | 계산에 넘기는 형식으로만 사용 | 사다리, 조준, 방독면 값이 섞여 있어 Enemy의 편집 화면에는 내놓지 않는다. `FEnemyBreathingSettings::MakeModel()`이 변환한다 |
| `UGameAudioSubsystem`, `GameSoundDataAsset` | 그대로 사용 | 소켓에 붙이는 인자(`AttachPoint`)만 추가했다. 기존 호출은 바뀌지 않는다 |
| `UPlayerBreathingComponent` | 사용하지 않음 | `ACharacterPlayer`의 이동, 카메라, 인벤토리, 체온에 묶여 있다 |
| 숨소리 클립 | 가공한 사본 사용 | 원본은 사람 목소리다. 플레이어의 숨소리와 구분되어야 한다 |

플레이어 숨소리 코드와 에셋은 바꾸지 않았다.

`UEnemyAudioComponent`에 있던 루프 방식의 숨소리(`BreathingSoundID`, `SetBreathingIntensity`)는 지웠다. 두 Enemy 블루프린트 모두 소리가 `None`이라 한 번도 나지 않던 코드다.

## 3. 선택 사항

2026-12-30에 제시했고, 추천안으로 구현했다. 값은 모두 `BP_EnemyMonster_B > BreathingComponent > Breathing`에서 바꾼다.

| 항목 | 구현한 안 | 다른 안으로 바꾸는 방법 |
|---|---|---|
| 소리 재료 | 플레이어 클립을 가공한 임시 소리 | 6.1절 |
| Stalk, AmbushWait | 무음 | `SneakVolume`을 0보다 크게(예: 0.15) |
| 쉬거나 순찰할 때 | 작게 들림 | `RestVolume`을 0으로. 호흡이 가빠질수록 커지므로 순찰 중 아주 작은 소리는 남을 수 있다 |
| 들리는 거리 | 15m | `SA_EnemyBreath`의 `Falloff Distance` |
| 거칠어지는 요인 | 상태, 속도, 스태미나, 부상 | `bUseStamina`, `bUseInjury`를 끄고 `RunLoad`를 0으로 하면 상태만 반영 |

## 4. 동작

### 4.1 부하

부하는 0(편안함)에서 1(숨이 참)까지다. 아래 세 가지 중 가장 큰 값을 향해 움직이고, 여기에 부상과 피격이 더해진다. 올라갈 때는 1초, 내려갈 때는 4초마다 남은 차이가 절반으로 줄어든다. 그래서 추격이 끝난 뒤에도 한동안 헐떡인다.

| 요인 | 부하 |
|---|---|
| Idle, Observe | 0 |
| Patrol, Hide, Recover, InteractEnvironment | 0.1 |
| Investigate, Search, TrackBlood, Relocate, Deceive | 0.3 |
| Chase, EvadeImpact, BreachDoor | 0.55 |
| Attack, Flee | 0.8 |
| 이동 속도 | 0.7 x (속도 / 600cm/s)². 걷기는 가볍고 달리기는 무겁다 |
| 스태미나 | 전부 쓰면 1 |
| 부상 | 체력 50%부터 커지고 15%에서 최대. 출혈 중이면 더 커진다 |
| 피격 | 0.15가 바로 더해지고 몇 초 안에 사라진다 |

### 4.2 소리

| 단계 | 시작 부하 | 끝나는 부하 |
|---|---|---|
| Light | 0 | - |
| Medium | 0.4 | 0.3 |
| Heavy | 0.7 | 0.58 |
| Injured | 부상 0.5 이상이고 Heavy가 아닐 때 | |

- 분당 호흡 수는 부하에 따라 11회에서 36회까지 늘어난다.
- 한 번의 숨은 들숨에서 고른 단계를 날숨까지 유지한다.
- 여러 Enemy가 동시에 생겨도 시작 박자가 달라 함께 숨 쉬지 않는다.
- `UEnemyAudioComponent`가 울음소리를 내는 동안에는 숨을 멈추고, 끝나면 들숨부터 다시 시작한다. 지금은 두 Enemy 블루프린트의 `AudioDataAsset`이 비어 있어 울음소리가 나지 않는다.
- 죽으면 바로 멈춘다.

## 5. 파일

| 파일 | 내용 |
|---|---|
| `SoundSystem/EnemyBreathingSettings.h` | 설정 값 |
| `SoundSystem/EnemyBreathingComponent.h/.cpp` | 입력 수집, 박자, 재생 |
| `SoundSystem/SoundID.h` | 맨 끝에 `Enemy_Breath_Light/Medium/Heavy/Injured_In`과 `_Out` 8개 추가 |
| `Characters/Enemies/EnemyBase.h/.cpp` | `BreathingComponent` 추가. 모든 Enemy가 갖는다 |
| `Characters/Enemies/Debug/EnemyDebugPanelSubsystem.cpp` | N 키 정보창에 `Breath` 줄 추가 |
| `Characters/Enemies/Tests/EnemyBreathingTests.cpp` | `FPS.EnemyAI.Breathing.Settings`, `.States`, `.Assets` |
| `Tools/EnemyBreath/` | 임시 소리를 만드는 스크립트와 에셋을 등록하는 스크립트 |

| 에셋 (`Content/BORANAGA/Sound/Enemy`) | 내용 |
|---|---|
| `Breath/SW_EnemyBreath_*` | 웨이브 34개. 플레이어 클립의 피치를 0.72배로 낮추고 성대가 떨리는 소리를 섞었다 |
| `Breath/EnemyBreath_*_Cue` | 큐 8개. 웨이브를 무작위로 고른다. 사운드 클래스 `SC_Enemy`(설정의 Enemy 볼륨을 따름) |
| `SA_EnemyBreath` | 1.5m까지 최대 음량, 15m에서 0. 벽 뒤에서는 0.6배에 먹먹하게 |
| `SCon_EnemyBreath` | 동시에 최대 6개, 넘치면 가장 먼 소리부터 정지 |

## 6. 조정 방법

### 6.1 소리 바꾸기

`EnemyBreath_<단계>_<In 또는 Out>_Cue`를 열어 Wave Player의 웨이브를 바꾼다. 통째로 바꾸려면 `GameSoundDataAsset > Sound Data Map`에서 해당 항목의 `Sound`를 바꾼다.

- 들숨과 날숨이 따로 있어야 하고 앞부분에 무음이 없어야 한다.
- 길이는 Light 1.9초, Medium 1.3초, Heavy 0.95초 이하가 좋다. 더 길면 다음 숨이 앞 소리를 줄이며 끊는다.
- 모노, 사운드 클래스 `SC_Enemy`를 권한다.

### 6.2 크기와 느낌

| 바꾸고 싶은 것 | 값 |
|---|---|
| 전체 크기 | `BreathingComponent`의 `Volume`, 또는 `GameSoundDataAsset`의 `Volume Multiplier`(현재 2.0. 엔진은 최종 볼륨을 4에서 자른다) |
| 더 큰 괴물처럼 | `Pitch`를 낮춘다 |
| 들숨 크기 | `InhaleVolume` (0.75) |
| 숨의 빠르기 | `BreathsPerMinute` |
| 추격 뒤 헐떡이는 시간 | `HalfLife`의 Y |
| 상태별 거칠기 | `StateLoads` |

### 6.3 확인

- N 키: Enemy 정보창의 `Breath` 줄에 부하, 단계, 분당 호흡 수가 나온다. 숨을 참거나 울음소리에 가려지면 `(silent)`가 붙는다.
- 콘솔 `Log LogEnemyBreathing Verbose`: 숨마다 한 줄이 나온다. `played=0`이면 `GameSoundDataAsset`의 항목을 확인한다.

## 7. 확인 결과

자동화 테스트에서 상태를 고정하고 12초 동안 센 값이다.

| 상태 | 부하 | 소리 수(들숨과 날숨) | 단계 |
|---|---|---|---|
| Idle | 0.00 | 4 | Light |
| Attack | 0.80 | 12 | Heavy |
| Stalk, AmbushWait | - | 0 | - |
| Hide, 20초 뒤 | 0.10 | 5 | Light |
| Hide, 스태미나 없음 | 1.00 | 14 | Heavy |
| Hide, 체력 20% | 0.55 | 10 | Injured |
| 사망 | - | 0 | - |

- `LV_Boranaga_5`를 화면 없이 실행해 `BP_EnemyMonster_B`의 숨소리가 실제로 재생되는 것을 확인했다.
- 카메라에서 2m, 6m, 10m, 14m에서 재생되고 25m에서는 재생되지 않는다. 17m에서도 재생 상태로 나오지만, 감쇠 설정상 음량이 0인 거리다.
- **확인하지 못한 것:** 음색과 크기는 귀로 듣지 못했다.

## 8. 남은 일

- PIE에서 듣고 `Volume`, `Pitch`, `RestVolume`을 조정한다.
- 몬스터 전용 녹음이 생기면 6.1절대로 바꾼다.
