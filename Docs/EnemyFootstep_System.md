# Enemy 발소리 시스템

작성일: 2026-12-26

## 1. 요약

Enemy가 걷거나 달릴 때 발이 땅에 닿는 순간 발소리가 납니다. 멀어질수록 작아지고, 벽 뒤에 있으면 먹먹하게 들립니다.

- **언제**: 걷기·달리기 애니메이션에 넣은 `AnimNotify_Footstep`이 발 디딤 시점을 알립니다.
- **어디서, 얼마나 크게**: `UFootstepComponent`가 발 아래를 트레이스해 위치와 표면을 찾고, 이동 속도로 볼륨과 피치를 정합니다.
- **무슨 소리**: `GameSoundDataAsset`의 발소리 세트 `Enemy`에서 고릅니다. 지금은 모든 표면이 `Enemy_Footstep` 하나를 씁니다.

이전에는 발소리 컴포넌트만 붙어 있었고 노티파이, 발소리 세트, `Enemy_Footstep` 소리가 모두 비어 있어서 한 번도 소리가 나지 않았습니다.

## 2. 작업 내용

### 2.1 코드

| 파일 | 내용 |
|---|---|
| `SoundSystem/FootstepComponent.h/.cpp` | `FAnimFootstepSettings` 추가(최소 속도, 최소 간격, 속도별 볼륨·피치). `PlayFootstep()`이 이 값을 사용하고 재생 조건을 검사. `LogFootstep` 로그 추가 |
| `SoundSystem/GameAudioSubsystem.h/.cpp` | `HasFootstepSound()` 추가. 소리 데이터가 빠졌는지 확인하는 용도 |
| `Characters/Enemies/EnemyBase.cpp` | 발소리 프로필 기본값 `Enemy`, 대체 소리 `Enemy_Footstep` |
| `Characters/Enemies/Tests/EnemyFootstepTests.cpp` | 자동화 테스트 `FPS.EnemyAI.Footstep.Settings`, `.Assets` |

`PlayFootstep()`은 노티파이 전용입니다. 플레이어는 `PlayFootstepAtLocation()`을 쓰므로 플레이어 발소리는 바뀌지 않았습니다.

### 2.2 에셋

| 에셋 | 내용 |
|---|---|
| `Monster_10/Anim_Monster_10_Walk_` | `Footstep` 트랙에 노티파이 2개: 오른발 0.267초, 왼발 0.800초 |
| `Monster_10/Anim_Monster_10_Run` | 오른발 0.240초, 왼발 0.640초 |
| `BORANAGA/Sound/Enemy/Waves/SW_EnemyFootstep_1~4` | 기존 `Sounds/Player/source/footstep/Foot1~4`의 사본. 원본은 앞에 0.5~1초의 무음이 있어 발보다 늦게 들리므로 무음을 자르고, 0.5초 이하 모노로 바꾸고, 음량을 맞춤. 원본은 그대로 둠 |
| `BORANAGA/Sound/Enemy/EnemyFootstep_Cue` | 위 4개 중 하나를 무작위 재생. 사운드 클래스 `SC_Enemy`(설정의 Enemy 볼륨을 따름) |
| `BORANAGA/Sound/Enemy/SA_EnemyFootstep` | 거리 감쇠와 벽 차폐 |
| `BORANAGA/Sound/Enemy/SCon_EnemyFootstep` | 동시에 최대 12개, 넘치면 가장 먼 소리부터 정지 |
| `BORANAGA/Sound/GameSoundDataAsset` | `SoundDataMap`에 `Enemy_Footstep`, `FootstepSoundSets`에 `Enemy` 추가 |

### 2.3 재생 조건

노티파이가 와도 아래 경우에는 소리를 내지 않습니다.

- `bEnable`이 꺼져 있음
- 수평 속도가 `MinSpeed` 미만(멈추는 중에 걷기 애니메이션이 남아 있는 경우)
- 공중에 있음
- 직전 발소리 후 `MinInterval`이 안 지남(걷기와 달리기가 섞일 때 두 애니메이션이 모두 노티파이를 보내므로 중복을 막음)
- 발 아래에 땅이 없음

발 높이는 본이 아니라 캡슐 바닥을 기준으로 합니다. 화면에 보이지 않는 Enemy는 본이 갱신되지 않아 높이를 믿을 수 없기 때문입니다. 그래서 등 뒤나 벽 너머의 Enemy도 발소리가 납니다.

## 3. 소리 설정 방법

### 3.1 소리 바꾸기

가장 간단한 방법은 `EnemyFootstep_Cue`를 열어 Wave Player의 웨이브를 바꾸거나 Random 노드에 추가하는 것입니다.

다른 사운드를 통째로 쓰려면:

1. `Content/BORANAGA/Sound/GameSoundDataAsset`을 엽니다.
2. `Sound Data Map`에서 `Enemy_Footstep` 항목을 펼칩니다.
3. `Sound`에 원하는 Sound Cue, Sound Wave, MetaSound를 지정하고 저장합니다.

웨이브를 고를 때:

- **앞부분에 무음이 없어야** 발과 맞습니다.
- 한 파일에 한 걸음만 있어야 합니다. 여러 걸음이 든 `heavy-walking-footsteps-352771`(5.1초) 같은 파일은 그대로 쓸 수 없습니다.
- 달릴 때 한 걸음 간격이 약 0.4초이므로 0.5초 이하가 좋습니다.
- 모노를 권합니다. 방향이 더 또렷합니다.
- 사운드 클래스를 `SC_Enemy`로 지정해야 설정 화면의 Enemy 볼륨이 적용됩니다.

### 3.2 `Enemy_Footstep` 항목의 값

| 항목 | 현재 값 | 의미 |
|---|---|---|
| Volume Multiplier | 1.0 | 전체 크기. 발소리가 너무 크거나 작으면 먼저 이 값을 조정 |
| Pitch Multiplier | 0.85 | 낮을수록 무겁고 큰 몬스터처럼 들림 |
| Random Volume Range | 0.1 | 걸음마다 달라지는 음량 폭 |
| Random Pitch Range | 0.06 | 걸음마다 달라지는 피치 폭 |
| Attenuation | SA_EnemyFootstep | 비우면 거리와 상관없이 어디서나 같은 크기로 들림 |
| Concurrency | SCon_EnemyFootstep | 동시 재생 수 제한 |

### 3.3 들리는 거리와 벽

`SA_EnemyFootstep`에서 조정합니다.

| 항목 | 현재 값 | 의미 |
|---|---|---|
| Inner Radius | 250cm | 이 안에서는 최대 음량 |
| Falloff Distance | 2500cm | 그 밖으로 이 거리에 걸쳐 줄어듦. 측정상 약 30m 밖에서는 재생되지 않음 |
| Occlusion | 켜짐, 볼륨 0.6, 로우패스 1200Hz | 사이에 벽이 있으면 작고 먹먹하게 들림 |

### 3.4 속도별 크기와 간격

`BP_EnemyMonster_B`를 열고 `FootstepComponent`를 선택하면 `Footstep > Anim Footstep`에 있습니다. Enemy 블루프린트마다 다르게 줄 수 있습니다.

| 항목 | 기본값 | 의미 |
|---|---|---|
| bEnable | 켜짐 | 이 Enemy의 발소리 사용 여부 |
| MinSpeed | 40 cm/s | 이보다 느리면 소리 없음 |
| MinInterval | 0.2초 | 발소리 사이의 최소 간격 |
| QuietSpeed / LoudSpeed | 150 / 600 cm/s | 이 두 속도 사이에서 아래 값이 이어짐 |
| QuietVolume / LoudVolume | 0.45 / 1.0 | 느릴 때 / 빠를 때 볼륨 |
| QuietPitch / LoudPitch | 0.95 / 1.05 | 느릴 때 / 빠를 때 피치 |

최종 볼륨은 `Enemy_Footstep의 볼륨 x 속도별 볼륨 x 거리 감쇠 x 설정의 볼륨`입니다. 예를 들어 순찰(300cm/s)은 0.63, 추격(600cm/s)은 1.0이 곱해집니다.

### 3.5 표면별로 다른 소리

지금은 물리 재질 표면을 읽기만 하고 모두 같은 소리를 냅니다. 테스트한 맵의 바닥은 모두 기본 표면(`surface=0`)이었습니다. 금속 바닥 소리를 추가하는 예:

1. `SoundID.h`의 `ESoundID` **맨 끝**에 `Enemy_Footstep_Metal`을 추가하고 빌드합니다. 중간에 넣으면 이미 저장된 번호가 밀립니다.
2. `GameSoundDataAsset > Sound Data Map`에 `Enemy_Footstep_Metal`을 추가하고 소리, Attenuation, Concurrency를 지정합니다.
3. `Footstep Sound Sets > Enemy > Surface Sound Map`에 금속 Surface Type과 `Enemy_Footstep_Metal`을 추가합니다.
4. 바닥 머티리얼이나 메쉬에 해당 Surface Type의 Physical Material을 지정합니다.

목록에 없는 표면은 `Default Sound ID`(`Enemy_Footstep`)를 씁니다.

### 3.6 Enemy 종류별로 다른 소리

1. 위와 같은 방법으로 새 `ESoundID`와 소리를 등록합니다.
2. `Footstep Sound Sets`에 새 이름(예: `EnemyHeavy`)을 추가하고 `Default Sound ID`를 지정합니다.
3. 해당 Enemy 블루프린트의 `FootstepComponent > Footstep Profile`에 같은 이름을 적습니다.

### 3.7 새 애니메이션에 발소리 넣기

ABP가 쓰는 걷기·달리기 애니메이션을 바꾸면 노티파이도 새 애니메이션에 넣어야 합니다. 현재 `ABP_EnemyAnimInstance`가 쓰는 이동 애니메이션은 `Walk_`와 `Run` 두 개이고, `Walk2`, `Run2`, `Walk_Left`, `Walk_Right`에는 노티파이가 없습니다.

1. 애니메이션을 열고 발이 땅에 닿는 프레임으로 이동합니다.
2. Notifies 트랙에서 우클릭 후 `Add Notify > Footstep`을 고릅니다.
3. Details의 `Foot Socket Name`에 `foot_l` 또는 `foot_r`을 적습니다.
4. 반대쪽 발도 같은 방법으로 넣고 저장합니다.

### 3.8 AI 청각

발소리는 플레이어에게 들리는 소리일 뿐, AI에게 소음으로 보고하지 않습니다(`bReportNoise` 꺼짐). 켜더라도 Enemy는 기본적으로 다른 Enemy의 소리를 무시합니다.

## 4. 소리가 안 날 때

콘솔에 `Log LogFootstep Verbose`를 입력하면 걸음마다 한 줄이 나옵니다.

```
LogFootstep: Verbose: BP_EnemyMonster_B_C_1 foot_l speed=300 surface=0 volume=0.63 pitch=0.98 played=1
```

| 증상 | 확인할 것 |
|---|---|
| 줄이 안 나옴 | 재생 중인 애니메이션에 노티파이가 있는지(3.7), `bEnable`, `MinSpeed` |
| `played=0` | 거리가 멀면 정상. 가까운데도 0이면 `Enemy_Footstep`의 `Sound` |
| `no footstep sound for profile ...` 경고 | `GameSoundDataAsset`에 해당 프로필이나 소리가 없음 |
| `played=1`인데 안 들림 | 설정 화면의 Master, Enemy 볼륨, `Volume Multiplier` |

## 5. 확인 결과

화면 없이 게임을 실행해 측정했습니다.

| 항목 | 결과 |
|---|---|
| 순찰(300cm/s) | 0.53초마다 한 걸음, 좌우 번갈아 재생 |
| 추격(600cm/s) | 0.35~0.40초마다 한 걸음 |
| 발 디딤 시점 | 노티파이 순간 발은 몸 앞쪽에 있고, 높이는 최저점에서 약 2~5cm 이내 |
| 서 있을 때 | 발소리 0번 |
| 거리 | 약 2~32m에서 재생, 34m 이상에서는 재생 안 됨 |
| 화면에 안 보이는 Enemy | 발소리 정상 |

자동화 테스트 결과는 `FPS` 전체 중 `FPS.Audio.UI.Assets` 하나만 실패합니다. UI 소리(Hover, Open, Close)가 비어 있어서 나는 기존 실패이며 이 작업과 관련이 없습니다.

## 6. 남은 일

- **직접 들어 보고 조정**: 재생 여부와 시점은 측정했지만 음색과 크기는 귀로 확인하지 못했습니다. PIE에서 듣고 `Volume Multiplier`, `Pitch Multiplier`, `Falloff Distance`를 조정하세요.
- **전용 소리**: 지금 소리는 플레이어용 원본을 가공한 임시 소리입니다. 몬스터 전용 웨이브가 생기면 3.1대로 바꾸면 됩니다.
- **표면별 소리**: 바닥에 Physical Material을 지정한 뒤 3.5대로 추가합니다.
