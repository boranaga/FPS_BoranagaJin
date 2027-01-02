# 가스 줄기에 맞은 플레이어의 반응 (AGasPipe)

작성일: 2027-01-01

## 1. 개요

구멍 난 `AGasPipe`에서 뿜어지는 가스 줄기에 플레이어가 데미지를 입으면 몸이 반응한다. 끊어진 전깃줄의 감전([DestructibleElectricWire.md](DestructibleElectricWire.md))과 같은 종류의 반응이지만 더 약하다. 데미지 양은 바꾸지 않았다.

## 2. 결정한 내용

| 번호 | 항목 | 결정 |
|---|---|---|
| 1 | 반응 시점 | 처음 닿을 때 강하게, 계속 맞는 동안 1초마다 약하게 |
| 2 | 데미지 방식 | 기존의 연속 데미지(초당 최대 25) 유지 |
| 3 | 밀려남 | 가스가 뿜어지는 방향으로 200cm/s. 감전은 350cm/s |
| 4 | 감속 | 0.5초 동안 속도 70% |
| 5 | 소리 | 처음 닿을 때 기존 피격음, 이후 임시 기침 소리 |
| 6 | 방독면이 가스를 막을 때 | 데미지가 없으므로 반응도 없다 |
| 7 | 수리 중 | 수리가 끊기지 않고 밀리지도 않는다 |

## 3. 반응

| 반응 | 처음 닿을 때 | 계속 맞는 동안 (1초마다) |
|---|---|---|
| 카메라 흔들림 (`HitCameraShake`) | 100% | 40% |
| 밀려남 | 200cm/s | 80cm/s |
| 감속 | 0.5초 동안 70% | 없음 |
| 소리 | 피격음 `Player_Hurt` | 기침 `Player_Cough`, 2.5~4초 간격 |
| 심장박동의 충격 | 있음 | 없음 |

- 줄기에서 1초 넘게 벗어났다가 다시 닿으면 처음 닿은 것으로 본다.
- 밀려나는 방향은 항상 수평이다. 천장이나 바닥 배관처럼 줄기가 수직이면 줄기의 중심에서 바깥쪽으로 밀린다.
- 여러 배관의 줄기에 함께 맞아도 반응은 한 번이다. 한 배관에 구멍이 여럿이면 가장 세게 맞은 줄기의 방향으로 밀린다.
- 총알이나 감전의 감속이 함께 걸려 있으면 더 강한 쪽만 적용한다.
- 사다리에서는 붙잡고 버틴다. 미는 속도가 사다리의 `FallImpulse`(300)보다 작기 때문이다.
- 방에 찬 가스는 기침만 일으킨다. Enemy의 반응([EnemyAI_Design.md](EnemyAI_Design.md) 12.21절)은 바꾸지 않았다.

## 4. 설정

플레이어 BP의 `Gas Jet Reaction`에서 바꾼다. 두 값이 있는 항목은 X가 처음 닿을 때, Y가 반복될 때다.

| 속성 | 기본값 | 설명 |
|---|---|---|
| `Interval` | 1초 | 계속 맞는 동안의 반응 간격 |
| `FirstTouchPause` | 1초 | 이 시간 넘게 벗어나 있으면 다시 처음으로 본다 |
| `PushSpeed` | 200, 80 | 밀리는 속도 (cm/s) |
| `ShakeScale` | 1.0, 0.4 | 카메라 흔들림의 세기 |
| `SlowMultiplier` | 0.7 | 감속 중의 속도 배율 |
| `SlowDuration` | 0.5초 | 감속 시간 |

기침 간격은 숨소리 설정의 `CoughInterval`, 피격음 뒤에 기침을 참는 시간은 `CoughAfterGasJet`(0.8초)이다.

## 5. 코드 흐름

1. `AGasPipe::Simulate`가 0.2초마다 줄기에 닿은 대상과 미는 방향을 구한다.
2. `UGasSystemSubsystem::ApplyGasExposure`가 방독면을 계산하고, 남은 데미지를 미는 방향과 함께 전달한다. 방향은 `FDamageParams::ImpulseDirection`에 담고, `ImpulseMagnitude`는 0으로 둔다. 방에 찬 가스는 방향이 0이다.
3. `ACharacterPlayer::ReceiveDamage`가 가스 데미지에 방향이 있으면 `ReactToGasJet`을 부른다. 여기서 반응의 간격과 세기를 정한다.

## 6. 기침 소리

`Tools/PlayerCough/make_player_cough.py`로 합성한 임시 소리 4개다. `import_player_cough.py`가 `PlayerCough_Cue`를 만들고 `GameSoundDataAsset`에 `Player_Cough`로 등록한다. 실제 녹음으로 바꾸려면 큐의 Wave Player를 교체한다.

## 7. 테스트

| 이름 | 확인하는 것 |
|---|---|
| `FPS.GasPipe.PlayerReaction` | 수평 줄기와 천장 줄기: 흔들림, 감속 시간, 심장박동, 밀리는 방향 |
| `FPS.GasPipe.ReactionTiming` | 처음과 반복의 차이, 다시 닿을 때, 방에 찬 가스는 밀지 않음 |
| `FPS.GasPipe.ReactionMask` | 방독면이 막는 동안 반응 없음, 정화통이 비면 반응함 |
| `FPS.Repair.DamagedDoor` | 수리가 끊기지 않고 밀리지 않음 |
| `FPS.BreathingRuntime.Voices` | 실제 맵: 첫 접촉의 피격음이 기침에 끊기지 않음, 이후 기침 |

테스트에서 플레이어는 처음 1초 동안 약 25cm, 다음 1초 동안 약 10cm 밀렸다.

## 8. 남은 것

- PIE에서 흔들림, 밀려남, 감속의 느낌을 확인하고 조절한다.
- 기침 소리는 직접 들어 보지 않았다.
