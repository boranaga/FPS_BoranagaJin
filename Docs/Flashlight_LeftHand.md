# 손전등만 들었을 때의 왼손 동작

- 구현: 2026-12-20 (커밋 `2709443` 기준)
- 상태: **C++와 ABP 구현 완료. PIE 확인과 값 조정이 남았다.**
- 대상: 오른손에 손전등만 들고 왼손이 비어 있는 상태
- 확인 방법: 에디터를 명령줄로 실행해 팔의 본 위치를 측정하고 정지 화면을 찍었다. 실제로 플레이하면서 본 것은 아니다.

함께 볼 문서: [맨손 팔 흔들기](BareHandArmSwing_Design.md), [한손 무기의 왼손 동작](OneHandedWeapon_OffHand_Design.md), [Harries Technique](HarriesTechnique_Design.md), [애니메이션 DataTable](PlayerAnimation_DataTable.md)

## 1. 요약

빈 왼손이 맨손과 **같은 계산, 같은 ABP 노드**로 움직인다. 오른손의 손전등 자세와 흔들림은 바뀌지 않는다.

| 상태 | 왼손 | 오른손 |
|---|---|---|
| 서 있기, 공중, 슬라이드 | 맨손처럼 내린다 | 기존 손전등 자세 |
| 걷기, 앉아 걷기, 달리기 | 맨손처럼 발걸음에 맞춰 흔든다 | 기존 손전등 흔들림 |
| 다운, 사망 | 동작을 끈다 | 기존과 같다 |
| 한손 무기 + 왼손 손전등 | 기존 Harries 자세 | 기존과 같다 |

![구현 전과 후](Images/Flashlight_LeftHand.png)

위는 1인칭 화면, 아래는 왼쪽에서 본 모습이다. 색은 표면 방향이며 실제 재질이 아니다.

### 구현 결과

| 확인 | 결과 |
|---|---|
| 에디터 빌드, Shipping 컴파일 | 성공 |
| 자동 테스트 | 45개 중 44개 통과. 실패한 `FPS.Audio.UI.Assets`는 UI 사운드 일부가 지정되지 않은 것으로, 이 작업과 관련이 없다 |
| ABP 컴파일 | 오류와 경고 없음 |
| 맨손일 때의 왼팔과 비교 (`FlashlightLeftHandInwardScale` = 1) | 쇄골부터 손가락까지 같다 (서 있을 때 0.00cm, 0.0°. 움직일 때는 허용 오차 0.1cm 안) |
| 오른손 위치와 손가락 | 이 기능을 껐을 때와 같다 |
| 소총을 가진 상태에서 손전등을 들었을 때 | 소총이 없을 때와 왼팔이 같다 |
| 손전등을 놓고 맨손이 될 때 왼손의 흔들림 | 0.00cm (서 있을 때) |
| PIE에서 본 움직임 | **미확인** |

## 2. 구현 전의 문제

`Firing` 상태머신은 항상 왼손을 마지막 총의 `LeftHand` 소켓에 맞춘다. 손전등을 들었을 때도 마찬가지여서, 왼손이 손전등과 관계없는 곳을 향했다. 좌표는 카메라 기준(앞, 오른쪽, 위), 단위는 cm다.

| 상황 | 왼손 위치 | 모습 |
|---|---|---|
| 총이 없다 | (-0.1, 0.1, -70.1) | 목표가 없어 화면 아래 한 점에 고정된다 |
| 소총을 가지고 있다 | (40.1, 34.4, -43.8) | 집어넣은 소총을 향해 팔이 몸을 가로질러 뻗는다 |

걷거나 달려도 왼손은 움직이지 않았다.

## 3. 동작

### 3.1 켜지는 조건

```text
왼팔을 흔든다 =
      BareHandSettings.bEnable
  AND 다운, 사망 상태가 아니다
  AND (맨손이다  OR  주 손의 아이템이 손전등이다)     // IsUsingFlashLight()
```

왼손에 손전등을 든 상태(Harries)에서는 `IsUsingFlashLight()`가 `false`라서 켜지지 않는다.

### 3.2 두 개의 Alpha

| 값 | 의미 | ABP에서 쓰는 곳 |
|---|---|---|
| `LeftArmSwingAlpha` | 왼팔이 맨손 동작을 하는 정도 | 맨손 레이어의 왼팔 IK |
| `FreeLeftArmAlpha` | 그중 `BareHandAlpha`가 채우지 못한 몫 | 새로 넣은 왼팔 포즈 |

맨손 레이어는 뒤에서 앞의 포즈를 덮는다. 두 레이어의 비율을 따로 움직이면 손전등을 놓는 동안 왼손이 잠깐 엉뚱한 곳으로 간다. 그래서 부족한 만큼만 앞에서 채운다.

```text
FreeLeftArmAlpha = (LeftArmSwingAlpha - BareHandAlpha) / (1 - BareHandAlpha)
```

손전등과 맨손을 오가는 동안 `LeftArmSwingAlpha`는 계속 1이고, 오른팔만 바뀐다. 총과 맨손을 오갈 때는 두 값이 같아서 `FreeLeftArmAlpha`가 0이며, 기존 동작과 같다.

전환 속도는 맨손과 같은 `EnterHalfLife`(0.12초), `ExitHalfLife`(0.06초)를 쓴다.

### 3.3 맨손과 다른 점 한 가지

맨손의 왼손은 앞으로 나올 때 몸 안쪽으로 모인다. 그 자리에 손전등이 있어서, 그대로 쓰면 앉아 걷기와 달리기에서 **손이 손전등을 뚫고 지나간다.** 그래서 안쪽으로 모이는 폭(`FrontInward`)에만 배율을 곱한다.

손가락 끝을 포함한 왼손 본과 손전등 사이의 가장 좁은 거리(cm)다.

| `FlashlightLeftHandInwardScale` | 걷기 | 앉아 걷기 | 달리기 |
|---|---|---|---|
| 1 (맨손과 같음) | 1.2 | **0.0** | **0.0** |
| 0 (똑바로 흔듦) | 7.7 | 4.3 | 1.8 |
| **-0.5 (현재 값)** | 11.2 | 7.1 | 4.7 |
| -1 | 15.1 | 10.2 | 8.6 |

본은 손 안쪽에 있으므로 실제 피부와의 간격은 표보다 1cm 정도 좁을 것으로 본다(추정).

## 4. ABP 구성

`ABP_PlayerCharacter` > `BareHand` 상태머신 > `Default` 상태에서 두 곳을 바꿨다.

**1) `Two Way Blend`의 A 핀 앞에 노드를 추가했다.** 그래프에 설명 상자를 붙였다.

```text
(한손 달리기 노드의 끝)
  → Layered blend per bone      Blend Poses 0 = AS_BareHand_Base
  → Local To Component
  → Transform (Modify) Bone     clavicle_l
  → Component To Local
  → 기존 Two Way Blend의 A
```

| 노드 | 설정 |
|---|---|
| Layered blend per bone | Branch Filter: `clavicle_l`, Depth 0. Blend Weights 0: `FreeLeftArmAlpha` |
| Transform (Modify) Bone | `clavicle_l`, Translation과 Rotation을 Replace Existing, Component Space. Alpha: `FreeLeftArmAlpha` |

**2) 맨손 레이어의 왼팔 `Two Bone IK`(`hand_l`)의 Alpha를 바꿨다.** `BareHandAlpha` 대신 `LeftArmSwingAlpha`를 연결했다. 목표 위치와 팔꿈치는 기존 `BareLeftHandLocation`, `BareLeftElbowTarget`을 그대로 쓴다.

쇄골을 옮기는 이유: 손전등 자세에서는 상체가 돌아가 있어 왼쪽 어깨가 맨손일 때보다 약 22cm 떨어져 있다. 손만 맞추면 팔이 펴져서 팔꿈치가 최대 15cm 달라진다.

> **주의:** `clavicle_l`의 위치 (7.5205, 10.8397, 147.8925)와 회전(Pitch -6.3473, Yaw -4.6389, Roll 12.9384)은 `AS_BareHand_Base`에서 측정해 노드에 직접 넣은 값이다. 이 포즈를 다른 것으로 바꾸면 이 값도 다시 맞춰야 한다.

## 5. C++ 변경

| 파일 | 변경 |
|---|---|
| `PlayerCharacterAnimInstance` | `UpdateBareHandSwing()`에 왼팔 조건과 두 Alpha를 추가. 손목 회전에 Alpha를 곱한다 |
| `BareHandSwingSettings` | `EvaluateArm()`에 `InwardScale` 인자 추가. 기본값 1은 기존 결과와 같다 |
| `PlayerAnimationData` | `FlashlightLeftHandInwardScale` 추가 |
| `PlayerAnimationDataTests` | `FPS.PlayerAnim.Flashlight.FreeLeftArm` 추가. Harries 테스트에 왼손이 비지 않았다는 확인 추가 |

**손목 회전에 Alpha를 곱한 이유:** ABP의 손목 노드는 항상 켜져 있다. 그대로 두면 `WristSwing`에 값을 넣었을 때 손전등을 든 오른손목까지 돌아가고, 총을 들었을 때도 마지막 값이 남는다. 현재 `WristSwing`은 모두 0이라 화면에 나타난 적은 없다.

## 6. 조정

모두 `DT_PlayerAnim`의 `Default` 행에 있고, 플레이 중에 고치면 바로 적용된다.

| 원하는 변화 | 값 |
|---|---|
| 왼손이 손전등에 너무 가깝거나 멀다 | `FlashlightLeftHandInwardScale`. 작을수록 멀어진다 |
| 왼손이 너무 많이 또는 적게 보인다 | `BareHandSettings`의 걸음별 `FrontAngle`. **맨손에도 적용된다** |
| 전환이 빠르거나 느리다 | `BareHandSettings`의 `EnterHalfLife`, `ExitHalfLife`. **맨손과, 손전등을 들 때의 왼손에 함께 적용된다** |
| 동작을 끈다 | `BareHandSettings.bEnable`. **맨손 동작도 꺼지고 왼손은 2장의 상태로 돌아간다** |

## 7. 남은 작업

PIE에서 확인할 항목이다.

- 걷기, 앉아 걷기, 달리기에서 왼손이 자연스럽고 손전등과 겹치지 않는다.
- 손전등을 꺼내고 넣는 몽타주가 끝날 때 왼손이 튀지 않는다. 몽타주 구간은 자동 테스트로 확인하지 않았다.
- 손전등을 버리면 왼손은 그대로 흔들리고 오른손만 맨손 자세로 바뀐다.
- 화면 왼쪽 아래에 소매가 보인다. 맨손일 때와 같은 모습이며, 서 있을 때도 보인다. 거슬리면 `AS_BareHand_Base`의 왼쪽 어깨를 낮춘다. 4장의 주의를 함께 확인한다.
