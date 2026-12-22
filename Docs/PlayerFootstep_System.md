# 플레이어 발소리 시스템

작성일: 2026-12-22

## 1. 요약

플레이어가 걸을 때, 앉아서 걸을 때, 달릴 때 발소리가 납니다. 발소리는 카메라 헤드밥과 팔 애니메이션이 이미 함께 쓰고 있는 **하나의 보폭 위상(stride phase)** 에서 발이 땅에 닿는 순간에 재생됩니다. 그래서 화면이 아래로 꺼지는 순간, 팔 흔들림이 방향을 바꾸는 순간, 발소리가 같은 프레임에 맞춰집니다.

- 발 디딤 판정: `UPlayerCameraComponent::UpdateLocomotionBob()` 안에서 위상이 0(오른발)과 0.5(왼발)를 지날 때
- 재생: 기존 SoundSystem의 `UFootstepComponent`가 발 아래를 트레이스해 표면을 찾고 `UGameAudioSubsystem`으로 재생
- 사운드: `GameSoundDataAsset`의 `Player_Footstep`에 `/Game/Sounds/Player/Footstep_Que`, `Player_Land`에 `/Game/Sounds/Player/Landing_Cue`를 등록함
- 착지: 점프 후 착지하면 착지음이 나고, 착지를 발 디딤으로 취급해 보폭 위상을 맞추므로 착지 후 반 보폭 뒤에 다음 발소리가 이어집니다(2.5).
- 이전 상태: 플레이어용 `AnimNotify_Footstep`이 어디에도 없었고 사운드 데이터에도 플레이어 발소리가 없어서, 플레이어 발소리는 한 번도 나지 않았습니다.

## 2. 작동 방식

### 2.1 공유 보폭 위상

`UPlayerCameraComponent`는 프레임마다 한 번 `UpdateLocomotionBob()`을 실행해 보폭 위상을 진행시킵니다.

```
SprintStridePhase = Fmod(SprintStridePhase + 수평속도 x dt / StrideLength, 1)
보이는 위상 = Fmod(SprintStridePhase + SprintStridePhaseOffset + 1, 1)   // GetStridePhase()
```

- StrideLength는 걷기 480, 앉아 걷기 360, 달리기 `SprintStrideLength`를 게이트 가중치로 섞은 값입니다. 한 보폭 = 발 두 번 = 팔 한 사이클입니다.
- 카메라는 이 위상으로 `Step = cos(2π x 2위상)`(발마다 한 번)과 `Stride = sin(2π 위상)`(두 발에 한 번)을 계산합니다. Step이 1이 되는 위상 0과 0.5에서 화면이 아래로 꺼지고(Z −), 뒤로 밀리며, 살짝 고개를 숙입니다.
- `UPlayerCharacterAnimInstance`는 같은 `GetStridePhase()`와 `GetGaitMotionWeights()`를 읽어 맨손 팔 흔들기, 무기 흔들림, 달리기 자세를 만듭니다.

### 2.2 발 디딤 판정

이번 작업에서 위상 진행 직후 `TickFootsteps()`를 부릅니다.

1. 이번 프레임 진행 전 위상과 진행량(Advance)으로 `FPlayerFootstepSettings::CountFootPlants()`가 0 또는 0.5를 지났는지 셉니다. 진행 후 위상이 정확히 0.5에 닿아도 한 번으로 셉니다.
2. 위상 0은 오른발, 0.5는 왼발입니다. 0~0.5 동안 화면이 오른쪽으로 흔들리는 것(오른발에 체중)과 맞춘 값입니다.
3. 아래 경우에는 재생하지 않습니다.
   - `bEnable`이 꺼짐
   - 땅 위가 아님(공중, 벽타기, 슬라이드 등). 위상 자체가 `EMS_Move`일 때만 진행합니다.
   - 활성 게이트가 없음(다운, 사망)
   - 수평 속도가 `MinSpeed`(60) 미만
   - 마지막 발소리 후 `MinInterval`(0.15초)이 안 지남
4. 프레임이 아주 길어 한 프레임에 두 번 지나가도 한 번만 재생합니다. 소리가 겹쳐 터지는 것을 막습니다.

### 2.3 재생

`PlayPlayerFootstep()`이 발 위치를 정하고 `UFootstepComponent::PlayFootstepAtLocation()`을 부릅니다.

- 플레이어 메쉬에는 발 본이 없으므로 발 위치는 **캡슐 바닥에서 시선 방향 기준 좌우로 `FootSpacing`(12cm)** 떨어진 점입니다. 오른발은 오른쪽, 왼발은 왼쪽입니다.
- `UFootstepComponent`는 그 점에서 아래로 트레이스해(`TraceStartOffset` 10, `TraceDistance` 50) 물리 재질의 표면 타입을 얻고, `UGameAudioSubsystem::PlayFootstepSound()`로 재생합니다. 땅이 없으면(난간 끝 등) 소리를 내지 않습니다.
- `bReportNoise`가 켜져 있으면 AI 청각 노이즈도 보고하며, 크기에 게이트별 배율이 곱해집니다(플레이어 BP는 현재 꺼져 있음).
- 마지막으로 `OnFootstep` 델리게이트가 `FPlayerFootstepEvent`(발, 게이트, 위상, 속도, 볼륨, 피치, 위치, 재생 여부)를 브로드캐스트합니다. 이펙트나 디버그, 테스트에 쓸 수 있습니다.

### 2.4 소리 크기

| 게이트 | Volume | Pitch | AI Noise |
|---|---|---|---|
| 걷기 | 0.8 | 1.0 | 1.0 |
| 앉아 걷기 | 0.35 | 0.95 | 0.3 |
| 달리기 | 1.0 | 1.05 | 1.6 |

- 게이트 기준 속도보다 느리게 걸으면(아날로그 스틱 살짝 밀기 등) 볼륨이 `SlowVolumeScale`(0.6)까지 줄고, AI 노이즈도 속도 비율만큼 줄어듭니다.
- 이 값은 `FGameSoundData`의 볼륨/피치(랜덤 범위 포함)에 곱해집니다.

### 2.5 착지와 이어지는 발소리

**원래 착지음이 들리지 않던 이유**: `ACharacterPlayer::OnLand`가 `DA_PlayerSound`의 LandSound(Landing_Cue)를 재생했지만, 볼륨과 피치를 모두 "낙하 속도 0~1000cm/s를 0~1로" 매핑하고 있었습니다. 보통 점프의 낙하 속도는 약 400cm/s라서 볼륨 0.4, 피치 0.4가 되고, 큐 자체 볼륨 0.3까지 곱해져 실제로는 0.12 크기의 아주 낮은 소리였습니다.

**지금 방식**: 착지음도 발소리 시스템이 SoundSystem으로 재생합니다. `bPlayOnLand`가 켜져 있으면 `ACharacterPlayer::OnLand`는 자기 소리를 내지 않습니다.

1. 낙하 속도가 `LandMinFallSpeed`(250cm/s) 미만이면 착지가 아니라 평범한 한 걸음으로 봅니다. 계단이나 작은 턱에서 내려올 때 소리가 끊기지 않고 보폭이 그대로 이어집니다.
2. 그 이상이면 캡슐 중앙 아래를 트레이스해 `Player_Land`(Landing_Cue)를 재생합니다. 등록이 안 돼 있으면 발소리로 대신합니다.
   - 볼륨: `LandMinFallSpeed`에서 `Land.Volume x LandSoftVolumeScale`(0.6), `LandFullFallSpeed`(1200)에서 `Land.Volume`(1.0)
   - 피치: 부드러운 착지 `LandSoftPitch`(1.0)에서 강한 착지 `Land.Pitch`(0.92)로 낮아짐
3. **보폭 맞추기**(`bAlignStrideOnLand`): 착지 = 두 발이 동시에 닿은 순간이므로, 보폭 위상을 가장 가까운 발 디딤 위상(0 또는 0.5)으로 옮깁니다.
   - 이동량은 최대 1/4 보폭이고, `LandAlignTime`(0.1초)에 걸쳐 나눠 옮기므로 헤드밥과 팔이 튀지 않습니다.
   - 이 이동은 발소리를 만들지 않습니다. 정상 진행분만 발 디딤 판정에 쓰입니다.
   - 결과적으로 착지 후 정확히 반 보폭(걷기 0.6초) 뒤에 다음 발소리가 나서 "착지, 저벅, 저벅"으로 이어집니다. 화면이 꺼지는 순간과 팔 흔들림도 같은 위상을 쓰므로 함께 맞춰집니다.
4. 착지 직후 `MinInterval`(0.15초) 동안은 보폭 발소리를 막아 착지음과 겹치지 않게 합니다.

## 3. SoundSystem 변경

| 대상 | 변경 |
|---|---|
| `UGameAudioSubsystem::PlaySoundAtLocation` | `VolumeScale`, `PitchScale` 인자 추가(기본 1). 기존 호출은 그대로 동작 |
| `UGameAudioSubsystem::PlayFootstepSound` | 볼륨/피치 배율과 `FallbackSoundID` 인자 추가. 프로필에 표면 세트가 없으면 대체 ID를 재생. 재생 여부를 bool로 반환 |
| `UFootstepComponent` | `PlayFootstepAtLocation()` 추가(소켓 대신 위치를 받아 트레이스), `FallbackSoundID` 속성 추가, 노이즈 배율 지원. 기존 `PlayFootstep(소켓)`과 `AnimNotify_Footstep`(적이 사용)은 동작이 같음 |
| `UFootstepComponent::PlayLandingAtLocation` | 착지음 재생. 바닥 트레이스 후 지정한 SoundID 재생, 없으면 발소리로 대체, AI 노이즈 보고 |
| `ACharacterPlayer` | FootstepComponent의 `FallbackSoundID`를 `Player_Footstep`으로 설정. `OnLand`는 카메라 컴포넌트가 착지음을 맡으면(`HandlesLandingSound()`) 기존 LandSound를 재생하지 않음 |
| `GameSoundDataAsset` | `SoundDataMap`에 `Player_Footstep` 추가: Footstep_Que, 볼륨 1, 피치 1, 랜덤 볼륨 ±0.08, 랜덤 피치 ±0.05, 감쇠 없음 |
| `GameSoundDataAsset` | `SoundDataMap`에 `Player_Land` 추가: Landing_Cue, 볼륨 2.5(큐 자체 볼륨이 0.3이라 발소리와 비슷한 크기로 맞춤), 랜덤 볼륨 ±0.08, 랜덤 피치 ±0.05 |

### 표면별 발소리로 확장하기

`GameSoundDataAsset`의 `FootstepSoundSets`에 `Player` 프로필을 추가하고 표면 타입마다 SoundID를 넣으면, 그 표면에서는 대체 사운드 대신 그 소리가 납니다. 표면에 맞는 소리가 없으면 `DefaultSoundID`, 그것도 없으면 `Player_Footstep`이 재생됩니다. `ESoundID`는 뒤에만 추가해야 기존 에셋의 값이 바뀌지 않습니다.

## 4. 파라미터

`BP_PlayerCharacter` > `PlayerCameraComponent` > **Footstep** 카테고리 (`FPlayerFootstepSettings`)

| 이름 | 기본값 | 설명 |
|---|---|---|
| bEnable | true | 발소리 전체 켜기/끄기 |
| PhaseOffset | 0 | 발소리를 보폭의 몇 %만큼 늦출지(−0.25~0.25). 소리가 빠르거나 늦게 느껴지면 귀로 맞추는 값 |
| MinSpeed | 60 cm/s | 이보다 느리면 발소리 없음 |
| MinInterval | 0.15 s | 두 발소리 사이 최소 간격 |
| FootSpacing | 12 cm | 캡슐 중앙에서 각 발까지 좌우 거리 |
| SlowVolumeScale | 0.6 | 아주 느릴 때 볼륨 비율 |
| Walk / Crouch / Sprint | 2.4 표 | 게이트별 Volume, Pitch, NoiseLoudness |
| bPlayOnLand | true | 착지음 재생. 켜면 `ACharacterPlayer::OnLand`의 기존 LandSound는 재생되지 않음 |
| LandMinFallSpeed | 250 cm/s | 이 이상의 착지만 착지음과 보폭 맞추기를 함 |
| LandFullFallSpeed | 1200 cm/s | 착지음이 최대 볼륨, 최저 피치가 되는 낙하 속도 |
| LandSoftVolumeScale | 0.6 | 가장 약한 착지의 볼륨 비율 |
| LandSoftPitch | 1.0 | 가장 약한 착지의 피치 |
| Land | 1.0 / 0.92 / 2.0 | 강한 착지의 Volume, Pitch, NoiseLoudness |
| bAlignStrideOnLand | true | 착지를 발 디딤으로 보고 보폭 위상을 맞춤 |
| LandAlignTime | 0.1 s | 위상을 맞추는 데 걸리는 시간 |

`BP_PlayerCharacter` > `FootstepComponent`: `FootstepProfile`(Player), `FallbackSoundID`(코드에서 Player_Footstep), `bReportNoise`, `NoiseLoudness`, `NoiseMaxRange`, `TraceStartOffset`, `TraceDistance`.

## 5. 확인한 내용

헤드리스 테스트 월드에서 BP_PlayerCharacter를 움직이며 발소리 이벤트와 카메라 헤드밥 Z 저점 시각을 비교했습니다.

| 상황 | 결과 |
|---|---|
| 걷기 400cm/s | 0.6초마다 왼발, 오른발 번갈아 재생. 헤드밥 저점과의 차이는 약 1프레임(16ms) |
| 앉아 걷기 200cm/s | 0.9초 간격, 볼륨 0.35, 발 위치 캡슐 바닥(−40cm). 헤드밥 저점과 1프레임 이내 |
| 느린 걷기 160cm/s | 볼륨 0.61, AI 노이즈 0.4 |
| 제자리 점프, 걷다가 점프 | 공중에서는 위상이 멈춰 발소리 없음 |
| 걷다가 점프 후 계속 걷기 (2회, 착지 위상 0.78과 0.21) | 착지음 볼륨 0.66, 피치 0.99. 두 경우 모두 착지 후 정확히 0.6초(반 보폭) 뒤에 다음 발소리, 이후 0.6초 간격 유지 |
| 착지 후 헤드밥 연속성 | 프레임당 헤드밥 Z 변화 최대 0.087cm로 평지 걷기와 같음. 위상 정렬로 튀는 움직임 없음 |
| 제자리 점프 후 걷기 시작 | 착지 시 위상이 발 디딤으로 맞춰지고, 걷기 시작 후 반 보폭 지점에서 첫 발소리 |
| 위상 판정 | 자동 테스트 `FPS.Footstep.PlantCrossing`으로 발 구분, 프레임 경계, 위상 오프셋, 긴 프레임, 착지 위상 정렬 확인 |
| 에셋 | 자동 테스트 `FPS.Footstep.Assets`로 Player_Footstep, Player_Land 등록 확인 |

- 헤드리스 월드에는 GameInstance가 없어 실제 소리는 들어 보지 못했습니다. PIE에서 귀로 확인이 필요합니다.
- 달리기 게이트는 테스트 월드에서 달리기 상태를 만들지 못해 측정하지 못했습니다. 코드 경로는 걷기와 같고 값만 다릅니다.
- FPS 테스트 전체 실행 결과, 이전부터 실패하던 `FPS.Audio.UI.Assets`(UI 사운드 미할당) 외에는 모두 통과했습니다.

## 6. 알아 둘 점

1. **Footstep_Que 길이**: 이 큐는 1.5초 길이이고 발소리 두 종 중 랜덤, 일반 발소리, 다리 서보음(atlas_legservo)을 함께 섞습니다. 걷기는 0.6초마다 재생되므로 꼬리가 겹칩니다. 사람 발소리 느낌이 필요하면 짧은 단발 발소리 큐를 새로 만들어 `Player_Footstep`에 넣는 것을 권합니다. `/Game/Sounds/Player/source/footstep/Foot1~4`도 길이가 1.4초라 앞부분만 잘라 쓰는 편이 좋습니다.
2. **감쇠 없음**: 등록한 사운드는 감쇠 설정이 없어 2D처럼 들립니다. 1인칭 본인 발소리로는 자연스럽지만, 다른 캐릭터가 들어야 하는 소리라면 감쇠를 넣어야 합니다.
3. **표면별 소리 없음**: `FootstepSoundSets`가 비어 있어 모든 바닥에서 같은 소리가 납니다(3장 참고).
4. **AI 노이즈**: 플레이어 FootstepComponent의 `bReportNoise`가 꺼져 있어 적은 발소리를 듣지 못합니다. 켜면 앉아 걷기는 0.3배, 달리기는 1.6배로 보고됩니다.
5. **DA_PlayerSound의 LandSound**: `bPlayOnLand`가 켜져 있는 동안은 쓰이지 않습니다. 끄면 예전 동작(낙하 속도 매핑)으로 돌아갑니다.
6. **Landing_Cue 구성**: 착지음, 무거운 발소리(5초 원본에 엔벨로프), 점프음 레이어를 섞은 큐입니다. 착지음만 원하면 큐에서 점프음 레이어를 빼는 것을 권합니다.
7. **헤드밥과의 1프레임 차이**: 발소리는 위상이 지난 프레임에 나고, 헤드밥 저점은 다음 프레임에 측정됐습니다. 체감은 어렵지만 더 늦추고 싶으면 `PhaseOffset`으로 조정합니다.

## 7. 관련 파일

- `Public/Characters/Player/PlayerFootstepSettings.h` (신규): `FPlayerFootstepSettings`, `FPlayerFootstepGaitSettings`, `FPlayerFootstepEvent`
- `Public/Characters/Player/PlayerCameraComponent.h`, `Private/Characters/Player/PlayerCameraComponent.cpp`: `TickFootsteps`, `PlayPlayerFootstep`, `PlayPlayerLanding`, `OnFootstep`, 착지 위상 정렬
- `Public/SoundSystem/FootstepComponent.h`, `Private/SoundSystem/FootstepComponent.cpp`
- `Public/SoundSystem/GameAudioSubsystem.h`, `Private/SoundSystem/GameAudioSubsystem.cpp`
- `Private/Characters/Player/CharacterPlayer.cpp`: 대체 사운드 ID 설정, 기존 착지음 생략
- `Private/Characters/Player/PlayerFootstepTests.cpp` (신규): `FPS.Footstep.PlantCrossing`, `FPS.Footstep.Assets`
- `Content/BORANAGA/Sound/GameSoundDataAsset.uasset`: `Player_Footstep`, `Player_Land` 항목

## 8. 변경 이력

- 2026-12-22: 최초 구현(보폭 위상 발소리)
- 2026-12-22: 착지음을 발소리 시스템으로 옮김, 착지 시 보폭 위상 정렬로 착지음과 발소리가 이어지게 함
