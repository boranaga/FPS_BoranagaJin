# 앉기 (Crouch) 시스템 분석

- 작성: 2026-12-21, 커밋 `ca2d407` 이후의 작업 트리 기준
- 범위: 입력부터 이동, 캡슐, 카메라, 팔 애니메이션까지 앉기가 영향을 주는 모든 코드
- 방법: 코드를 읽고, 실제 `BP_PlayerCharacter`를 빈 월드에 놓고 움직여서 값을 측정했다 (3장의 숫자)

함께 볼 문서: [스프린트와 걷기 무기 자세](SprintWeaponPose_Design.md), [맨손 팔 흔들기](BareHandArmSwing_Design.md), [게임 설정](GameSettingsSystem_Design.md), [DT_PlayerAnim](PlayerAnimation_DataTable.md)

## 1. 요약

- 앉기는 별도의 이동 상태가 아니다. **`EMS_Move` 상태 안에서 캡슐 높이와 속도만 바꾼다.** 슬라이드는 `EMS_Slide`라는 별도 상태다.
- 앉기 키를 누르고 있는 동안 캡슐이 90cm에서 40cm(반높이)로 줄고, 이동 속도가 200cm/s로 제한된다.
- 키를 떼도 **머리 위에 공간이 없으면 일어서지 않는다.** 공간이 생기는 순간 일어선다.
- 달리던 속도로 앉기를 누르면 앉는 대신 **슬라이드**가 시작된다.
- 카메라, 무기 손 위치, 걷기 흔들림은 모두 `IsCrouching()` 하나를 보고 앉은 자세로 바뀐다.

```text
입력 (IA_PlayerCrouch)
  └ ACharacterPlayer::StartCrouchInput / StopCrouchInput   누르고 있기 / 토글 처리
      └ UPlayerMovementComponent::SetCrouchPressed()        bCrouchPressed
          └ 매 틱 입력 스냅샷                               Input.bCrouchHeld
              ├ TickMove      앉기 또는 슬라이드 시작, CrouchCapsule / UnCrouchCapsule
              ├ TickAirborne  공중에서도 캡슐을 줄이고 늘린다
              ├ TickSlide     슬라이드 유지, 키를 떼면 끝
              └ 착지 처리     빠르게 착지하면서 앉기를 누르고 있으면 바로 슬라이드
                  └ bIsCrouching  →  IsCrouching()
                        ├ UPlayerCameraComponent      카메라 높이, 흔들림
                        └ UPlayerCharacterAnimInstance 오른손 소켓, 걷기 손 흔들림, 맨손 팔 흔들기
```

## 2. 작동 방식

### 2.1 입력

| 위치 | 내용 |
|---|---|
| `CharacterPlayer.cpp` `SetupPlayerInputComponent` | `CrouchAction`의 Started에 `StartCrouchInput`, Completed와 Canceled에 `StopCrouchInput` |
| `StartCrouchInput()` | 누르고 있기: `SetCrouchPressed(true)`. 토글: 현재 값을 뒤집는다 |
| `StopCrouchInput()` | 누르고 있기에서만 `SetCrouchPressed(false)`. 토글에서는 무시 |
| `StartJumpInput()`, `StartShiftInput()` | **토글 모드일 때** 앉기를 푼다. 점프나 달리기를 누르면 일어선다 |
| `ReleaseHeldMovementInputs()` | 앉기를 포함한 누르고 있는 입력을 모두 푼다. `PlayerUISubsystem`이 UI를 열 때 부른다 |

- 모드는 설정 메뉴의 **"앉기 방식"**(`UFPSGameUserSettings::CrouchMode`, 기본값 누르고 있기)이다. 키 이름은 "앉기 / 슬라이드"다.
- `SetCrouchPressed()`는 값만 바꾸고 누른 순간과 뗀 순간을 따로 기록한다(`bCrouchPressPending`, `bCrouchReleasePending`). 같은 프레임에 눌렀다 떼도 이동 코드가 놓치지 않는다.
- 이동 컴포넌트는 매 틱 `Input.bCrouchHeld`, `bCrouchJustPressed`, `bCrouchJustReleased`로 스냅샷을 만든다. 실제 동작은 모두 `bCrouchHeld`만 본다.
- 캐비닛 같은 스크립트 이동이 끝나면 점프와 대시 입력은 버리지만 **앉기는 누르고 있는 그대로 유지**한다 (`PlayerMovementExternal.cpp`).

### 2.2 자세: 캡슐 크기

`PlayerMovementLocomotion.cpp`의 두 함수가 담당한다.

| 함수 | 동작 |
|---|---|
| `CrouchCapsule(Dt)` | `bIsCrouching = true`로 두고 캡슐 반높이를 `CrouchCapsuleHalfHeight`(반지름보다 작아지지 않는다)까지 줄인다 |
| `UnCrouchCapsule(Dt)` | 캡슐을 `DefaultCapsuleHalfHeight`까지 늘린다. **다 늘어난 뒤에야** `bIsCrouching = false`가 된다 |

- 두 함수 모두 `FInterpTo(현재, 목표, Dt, 7)`로 매 프레임 조금씩 바꾸고, 목표와 0.1cm 이내면 목표로 맞춘다. 보간 속도 7은 코드에 고정된 값이다.
- 실제 크기 변경은 `ResizeCapsuleSafely()`(`PlayerMovementCollision.cpp`)가 한다.
  - **발 위치를 고정한다.** 캡슐의 아래쪽 끝이 그대로 있고 중심만 내려가거나 올라간다.
  - 줄일 때는 이전 캡슐 안에 들어가므로 검사하지 않는다.
  - 늘릴 때는 최종 크기의 캡슐로 겹침 검사를 한다. 바닥에 딱 닿아 막히는 경우를 피하려고 0.5cm 위에서 한 번 더 검사한다. 막히면 아무것도 바꾸지 않는다.
- 그래서 **천장 아래에서 키를 떼면 캡슐이 들어갈 수 있는 만큼만 늘어나고 계속 앉은 상태로 남는다.** 걸어 나와서 공간이 생기면 그때 일어선다.
- 이동 상태를 초기화할 때(텔레포트, 로드 등)도 캡슐 크기는 그대로 두고 `bIsCrouching`을 캡슐 높이로 다시 계산한다. 천장 아래에서 억지로 일어서지 않게 하려는 것이다.

### 2.3 상태별 처리

| 상태 | 앉기 키를 누르고 있을 때 | 뗐을 때 |
|---|---|---|
| `EMS_Move` (지상) | 슬라이드 조건이면 슬라이드 시작, 아니면 `CrouchCapsule` | `UnCrouchCapsule` |
| `EMS_Airborne` (공중) | `CrouchCapsule`. 공중에서도 몸을 웅크린다 | `UnCrouchCapsule` |
| `EMS_Slide` | 슬라이드 유지, 캡슐은 계속 줄인다 | `UnCrouchCapsule` 후 `EMS_Move`로 |
| 벽 달리기, 맨틀(오르기) | 진입을 막고, 진행 중이면 중단한다 | 영향 없음 |
| 대시, 다운, 스크립트 이동 등 | 캡슐을 건드리지 않는다 | 캡슐을 건드리지 않는다 |

다른 기능과의 관계다.

| 기능 | 앉아 있을 때 |
|---|---|
| 달리기 | 불가. `bIsRunning`은 `!bIsCrouching && !bCrouchHeld`일 때만 켜진다 |
| 대시 | `EMS_Move`에서 앉아 있으면 불가. 슬라이드 중에는 가능하고, 대시하면 슬라이드가 끝난다 |
| 점프 | 가능. 키를 누르고 있으면 공중에서도 캡슐이 작은 채로 유지된다 |
| 기울이기(Lean) | 가능 (`CanLean()`: 지상, 대시와 달리기가 아닐 때) |
| 벽 달리기, 맨틀 | 불가 (`bCrouchHeld` 또는 `bIsCrouching`이면 시작하지 않는다) |
| 무기 사용, 조준 | 제한 없음. 조준할 때 손 위치만 앉은 자세용으로 바뀐다 (2.6절) |
| 사격 정확도, 반동, 적의 감지, 발소리 | **앉기가 영향을 주지 않는다.** 관련 코드가 없다 |

### 2.4 속도

```text
지상 목표 속도 = (앉음 ? CrouchSpeed : 달리기 ? RunSpeed : WalkSpeed) × GetVoluntarySpeedMultiplier()
공중 제어 속도 = 같은 기준 속도 (벽 점프 직후에는 WallRunJumpAirSpeed2D와 비교해 큰 값)
```

- `GetVoluntarySpeedMultiplier()`는 재장전, 사격, 피격 감속 같은 배율이다. 앉은 속도에도 똑같이 곱해진다.
- 가속과 감속은 서 있을 때와 같은 `Acceleration`, `Deceleration`을 쓴다.
- 앉는 동안 속도가 바로 200으로 떨어지는 것이 아니라, 최대 속도가 200으로 제한된다 (`GetClampedToMaxSize`).

### 2.5 슬라이드

앉기 키는 슬라이드 키이기도 하다.

**시작 조건 (지상, `TickMove`)**: 앉기를 누르고 있고, 대시 중이 아니고, 속도가 `RunSpeed - 50` 이상이면서 `CrouchSpeed`보다 빠르고, 걸을 수 있는 바닥 위.

**시작 조건 (착지, `PlayerMovementCollision.cpp`)**: 착지하는 순간 앉기를 누르고 있고 수평 속도가 `RunSpeed` 이상이며, 점프 입력이 예약되어 있지 않을 때. 이때는 추가 속도 없이 착지 속도 그대로 미끄러진다.

```text
시작 속도   = 현재 속도 + (최근에 슬라이드하지 않았으면 SlideAdditionalSpeed × 속도 배율)
감속        = (시작 속도 - CrouchSpeed) / SlideMaxDuration   [cm/s²]
방향        = 처음 SlideInitialWindow 초는 시작 방향 고정, 이후 바닥을 따라간다
내리막      = 경사가 SlideDownhillMinAngle 이상이면 감속하지 않고 내리막 쪽으로 돈다
끝          = 속도 ≤ CrouchSpeed, 평지에서 SlideMaxDuration 경과, 키를 뗌, 대시, 공중
```

- 슬라이드가 끝나면 `bHasRecentlySlid`가 켜진다. 이후 `SlideBoostResetDelay`초 동안 지상에 있어야 다음 슬라이드에 추가 속도가 붙는다. 연속 슬라이드로 속도를 쌓지 못하게 하는 장치다.
- 슬라이드 중에도 캡슐은 줄어든 상태이고, 키를 누른 채 끝나면 그대로 앉아 걷기로 이어진다.

### 2.6 카메라

`UPlayerCameraComponent::TickMoveStateCamera()`가 `EMS_Move`에서 앉아 있으면 `CrouchCameraData`를 목표로 보간한다.

| 효과 | 내용 |
|---|---|
| 카메라 높이 | 캡슐 기준 상대 위치를 `IdleCameraData`(Z 70)와 `CrouchCameraData`(Z 50) 사이에서 **캡슐이 줄어든 비율**(`GetCrouchAlpha()`)만큼 섞은 값으로 보간한다. 캡슐과 카메라가 함께 움직인다 |
| 시야각, 초점, 기울기 | `CrouchCameraData`의 값으로 보간한다 |
| 흔들림 | 멈춰 있으면 `CrouchIdleCameraShake`, 움직이면 `CrouchMoveCameraShake`. 앉아 걷기 흔들림(`CrouchBob`)이 켜져 있으면 움직일 때의 셰이크는 재생하지 않는다 |
| 걷기 흔들림 | `CrouchBob`. 걷기와 달리기와 같은 보폭 위상을 공유하므로 자세를 바꿔도 위상이 튀지 않는다. 기준 속도는 `CrouchSpeed` |

#### 자세 전환 셰이크 (2026-12-21 추가)

지상(`EMS_Move`)에서 앉기와 일어서기의 시작과 끝에 짧은 단발 셰이크를 한 번씩 재생한다.

| 순간 | 셰이크 | 연출 | 길이 |
|---|---|---|---|
| 앉기 시작 | `CrouchStartCameraShake` | 고개가 앞으로 살짝 숙여진다 (Pitch -0.9°, Roll 0.5°, 앞으로 0.6cm) | 0.55초 |
| 앉기 완료 | `CrouchEndCameraShake` | 무릎에 무게가 실리며 짧게 내려앉았다 돌아온다 (아래로 1.2cm, Pitch -0.6°) | 0.45초 |
| 일어서기 시작 | `StandStartCameraShake` | 일어서려고 바닥을 누르며 살짝 눌린다 (아래로 0.6cm, Pitch -0.4°) | 0.4초 |
| 일어서기 완료 | `StandEndCameraShake` | 머리가 조금 더 올라갔다 자리를 잡는다 (위로 0.9cm, Pitch +0.5°) | 0.5초 |

괄호 안의 값은 진폭이고, 실제로 보이는 첫 흔들림은 그 약 60%다. 모두 설정 메뉴의 화면 흔들림 배율(`GetPlayerShakeScale`)을 따른다.

**모양.** `UCrouchCameraShakePattern`은 감쇠 사인 하나다.

```text
w(t) = sin(2π · Frequency · t) · exp(-Damping · t) · (끝 25% 구간에서 0으로 줄어드는 SmoothStep)
오프셋 = LocationAmplitude · w,  RotationAmplitude · w,  FOVAmplitude · w   (카메라 기준: X 앞, Y 오른쪽, Z 위)
```

0에서 시작해 진폭 방향으로 한 번 크게 움직이고, 그 1/3 정도로 반대로 한 번 돌아왔다가 0에서 끝난다. 시작과 끝이 0이라 블렌드 시간은 쓰지 않는다 (`BlendInTime`, `BlendOutTime` 0).

**언제 재생하는가.** `UPlayerCameraComponent::TickCrouchTransitionShakes()`가 매 프레임 `GetCrouchAlpha()`(캡슐이 줄어든 비율, 서 있음 0, 앉음 1)의 변화를 본다.

| 판단 | 조건 |
|---|---|
| 시작 | 비율이 움직이는 방향이 바뀐 프레임. 늘면 앉기 시작, 줄면 일어서기 시작 |
| 완료 | 같은 방향으로 끝에서 `CrouchShakeEndMargin`(0.05) 안에 들어온 프레임. 캡슐은 끝으로 갈수록 느려지므로 완전히 끝나는 순간(약 0.8초)보다 이른 약 0.4초에 재생해 느낌을 맞춘다 |
| 재생하지 않음 | `EMS_Move`가 아닐 때 (슬라이드, 공중 웅크리기, 벽 달리기 등). 끝 근처에서 방향을 바꾼 아주 작은 움직임 |

예외 상황에서의 동작은 다음과 같다 (테스트 월드에서 확인).

| 상황 | 재생되는 셰이크 |
|---|---|
| 보통의 앉기, 일어서기 | 누른 뒤 0.02초에 시작, 0.42초에 완료 |
| 앉기 키를 짧게 톡 누름 | 앉기 시작, 일어서기 시작, 일어서기 완료. 앉기 완료는 없다 |
| 천장 아래에서 키를 뗌 | 일어서기 시작만. 걸어 나와 다 일어서면 그때 일어서기 완료 (시작은 다시 나오지 않는다) |
| 슬라이드 | 없음. 슬라이드에는 `SlideCameraShake`가 있다 |
| 슬라이드가 끝난 뒤 키를 뗌 | 일어서기 시작, 완료 |
| 공중에서 웅크린 채 착지 후 키를 뗌 | 공중에서는 없고, 일어설 때 시작과 완료 |

같은 셰이크가 아직 재생 중이면 새로 겹치지 않고 처음부터 다시 재생한다 (`bSingleInstance`).

눈높이는 캡슐 높이 변화와 카메라 상대 위치 변화를 합친 값이다. 서 있을 때 바닥에서 160cm, 앉으면 90cm로 70cm 내려간다.

### 2.7 팔과 무기

`UPlayerCharacterAnimInstance`는 매 프레임 `IsCrouching()`을 `bIsCrouching`으로 복사한다.

| 대상 | 앉았을 때 |
|---|---|
| 총의 오른손 소켓 | `RightHandSocketTransform_Crouch`로 보간한다. 무기가 대기(Waiting) 상태면 `RightHandSocketTransform_Targeting_Crouch` |
| 손전등의 오른손 소켓 | `DT_PlayerAnim`의 `FlashlightHandSocketTransform_Crouch` |
| 투척 무기의 오른손 소켓 | `DT_ThrowableWeapon`의 `RightHandSocketTransform_Crouch`, 조준 시 `_Aim_Crouch` |
| 걷기 손 흔들림 | 무기는 `CrouchMotion`(`DT_Weapon`), 손전등은 `FlashlightCrouchMotion`, 투척 모션은 `ThrowSettings.CrouchMotion` |
| 맨손 팔 흔들기 | `BareHandSettings.Arms.Crouch` |

- 손 소켓 보간 속도는 `DT_PlayerAnim`의 `RightHandRotationInterpSpeed`, `RightHandLocationInterpSpeed`다.
- 흔들림의 비율은 카메라가 계산한 앉아 걷기 비율(`GetGaitMotionWeights`의 Crouch 값)을 그대로 받는다. 카메라와 손이 같은 박자로 움직인다.

## 3. 측정한 동작

`BP_PlayerCharacter`를 평평한 바닥에 놓고 60fps로 움직였다. 값은 `DT_PlayerMovement`와 `DT_PlayerCamMovement`가 적용된 뒤의 실제 값이다.

| 항목 | 결과 |
|---|---|
| 캡슐 반높이 | 90 → 40cm. 0.25초에 48cm, 0.45초에 42cm, 약 0.8초에 40cm |
| 눈높이 (바닥 기준) | 160.5 → 90.5cm. 앉을 때는 캡슐과 카메라가 함께 내려간다 |
| 앉아 걷기 속도 | 200cm/s (걷기 400, 달리기 600) |
| 일어서기 | 캡슐과 카메라 상대 높이가 동시에 움직여 **한 번에** 올라간다. 눈높이 90 → 160cm, 약 0.8초 (2026-12-21 수정 전에는 캡슐이 다 늘어난 뒤 카메라가 20cm를 따로 올라가 약 1.8초) |
| 천장 아래 (천장 높이 120cm) | 키를 떼도 앉은 상태 유지, 캡슐은 60cm까지만 늘어나고 카메라도 그만큼만 올라간다 (눈높이 118cm). 걸어 나오면 바로 일어선다 |
| 앉은 채 점프 | 가능. 공중에서도 캡슐 40cm 유지 |
| 앉은 채 Shift | 달리지 않는다 (200cm/s 유지) |
| 슬라이드 (600cm/s에서 시작) | 1300cm/s로 시작해 약 1.2초 동안 줄어든 뒤 200cm/s 앉아 걷기로 이어진다. 시야각이 90 → 94로 넓어진다 |

테스트 월드에서는 스태미나가 준비되지 않아 Shift로 달리기가 켜지지 않았다. 슬라이드는 속도를 600cm/s로 직접 넣어 확인했다.

## 4. 파라미터

### 4.1 이동: `DT_PlayerMovement`의 `Player` 행 (`FPlayerMovementRow`)

`bUseGroupedSettings`가 켜져 있으면 `Ground` 묶음의 값이 위쪽 같은 이름의 값을 덮어쓴다 (`ApplyMovementDataTable`). 두 곳에 같은 이름이 있으므로 고칠 때 어느 쪽이 쓰이는지 확인해야 한다.

| 이름 | 측정한 현재 값 | 코드 기본값 | 의미 |
|---|---|---|---|
| `CrouchSpeed` (`Ground.CrouchSpeed`) | 200 | 400 | 앉아 걷기 최대 속도 (cm/s). 슬라이드가 끝나는 속도이기도 하다 |
| `Ground.CrouchCapsuleHalfHeight` | 40 | 40 | 앉았을 때 캡슐 반높이 (cm). 그룹 설정에만 있다 |
| `WalkSpeed` / `RunSpeed` | 400 / 600 | | 비교용. `RunSpeed`는 슬라이드 시작 기준이다 |
| `Acceleration` / `Deceleration` | 8000 / 8000 | | 앉아 있을 때도 같다 |
| `SlideAdditionalSpeed` | 700 (슬라이드 시작 속도로 확인) | 700 | 슬라이드를 시작할 때 더하는 속도 |
| `SlideMaxDuration` | 1.25 | 1.0 (행 기본값 1.25) | 평지 슬라이드 최대 시간 (초). 감속도 이 값으로 정해진다 |
| `SlideInitialWindow` | 0.65 | 0.65 | 시작 방향을 고정하는 시간 (초) |
| `SlideBoostResetDelay` | 측정하지 못함 | 0.35 | 추가 속도를 다시 받기까지 지상에 있어야 하는 시간 (초) |

`SlideAdditionalSpeed`와 `SlideBoostResetDelay`는 컴포넌트에서 에디터에 노출되지 않아 행의 값만 쓰인다. `bAllowSustainedDownhillSlide`(켜짐)와 `SlideDownhillMinAngle`(3°)은 컴포넌트의 값이다. 서 있을 때의 캡슐 크기(`DefaultCapsuleHalfHeight` 90, 반지름 40)는 캐릭터의 캡슐 컴포넌트에서 읽는다.

### 4.2 카메라: `DT_PlayerCamMovement`의 `Player` 행

| 이름 | 현재 값 | 의미 |
|---|---|---|
| `CrouchCameraData.TargetCameraPosition` | (0, 0, 50) | 앉았을 때 카메라 상대 위치. 서 있을 때는 Z 70 |
| `CrouchCameraData.CameraPositionInterpSpeed` | 10 | 카메라 위치 보간 속도 |
| `CrouchCameraData.TargetFOV` / `FOVInterpSpeed` | 90 / 10 | 앉았을 때 시야각 |
| `CrouchCameraData.CameraRotationInterpSpeed` | 3 | 카메라 기울기 보간 속도 |
| `CrouchIdleCameraShake` | 없음 | 앉아서 멈춰 있을 때의 반복 셰이크 |
| `CrouchMoveCameraShake` | `BP_Walk_CamShake` | 앉아 걸을 때의 셰이크. 지금은 `CrouchBob`이 켜져 있어 재생되지 않는다 |

자세 전환 셰이크는 데이터 테이블이 아니라 카메라 컴포넌트(`BP_PlayerCharacter`의 Camera Shake|Crouch 분류)에 있다.

| 이름 | 기본값 | 의미 |
|---|---|---|
| `CrouchStartCameraShake` | `UCrouchStartCameraShake` | 앉기 시작. 비우면 재생하지 않는다 |
| `CrouchEndCameraShake` | `UCrouchEndCameraShake` | 앉기 완료 |
| `StandStartCameraShake` | `UStandStartCameraShake` | 일어서기 시작 |
| `StandEndCameraShake` | `UStandEndCameraShake` | 일어서기 완료 |
| `CrouchShakeEndMargin` | 0.05 | 완료로 보는 지점. 0이면 캡슐이 완전히 끝날 때, 클수록 일찍 재생한다 (0~0.5) |

각 셰이크의 모양 값 (`UCrouchCameraShakePattern`). 바꾸려면 해당 C++ 클래스를 부모로 블루프린트 셰이크를 만들어 값을 고치고 위 슬롯에 넣는다.

| 셰이크 | Duration | Frequency | Damping | LocationAmplitude (cm) | RotationAmplitude (P, Y, R °) |
|---|---|---|---|---|---|
| 앉기 시작 | 0.55 | 1.6 | 4 | (0.6, 0, 0) | (-0.9, 0, 0.5) |
| 앉기 완료 | 0.45 | 3.0 | 7 | (0, 0, -1.2) | (-0.6, 0, -0.3) |
| 일어서기 시작 | 0.4 | 2.5 | 6 | (0, 0, -0.6) | (-0.4, 0, -0.3) |
| 일어서기 완료 | 0.5 | 2.6 | 6 | (0, 0, 0.9) | (0.5, 0, 0.2) |

`FOVAmplitude`는 모두 0이다.

`CrouchBob`(`FPlayerGaitBobSettings`)은 카메라 컴포넌트(블루프린트)의 값이다. 현재 켜짐, 보폭 360cm, 최소 속도 40, 위치 진폭 (0.1, 0.5, 0.35)cm, 회전 진폭 (0.2, 0.2, 0.5)°, `bGaitBobReplacesMoveShakes` 켜짐.

### 4.3 팔과 무기

| 위치 | 이름 | 의미 |
|---|---|---|
| `DT_Weapon` (`FWeaponData`) | `RightHandSocketTransform_Crouch` | 앉았을 때 오른손 위치 (ArmMesh 기준) |
| | `RightHandSocketTransform_Targeting_Crouch` | 무기 대기 상태에서 앉았을 때 |
| | `CrouchMotion` | 앉아 걷기 손 흔들림 (`FWeaponGaitMotionSettings`) |
| `DT_ThrowableWeapon` | `RightHandSocketTransform_Crouch`, `RightHandSocketTransform_Aim_Crouch` | 투척 무기의 앉은 손 위치 |
| `DT_PlayerAnim` | `FlashlightHandSocketTransform_Crouch`, `FlashlightCrouchMotion` | 손전등 |
| | `RightHandRotationInterpSpeed`, `RightHandLocationInterpSpeed` | 서기와 앉기 사이 손 보간 속도 (기본 10) |
| | `ThrowSettings.CrouchMotion` | 투척 무기를 든 손의 앉아 걷기 흔들림 |
| | `BareHandSettings.Arms.Crouch` | 맨손 팔 흔들기의 앉은 자세 |

### 4.4 설정과 입력

| 이름 | 위치 | 값 |
|---|---|---|
| `CrouchMode` | `UFPSGameUserSettings` (GameUserSettings.ini) | `Hold`(기본) 또는 `Toggle` |
| `CrouchAction` | `BP_PlayerCharacter` | `IA_PlayerCrouch` |
| 키 바인딩 이름 | `GameKeyBindings.cpp` | `Crouch` ("앉기 / 슬라이드") |

### 4.5 코드에 고정된 값

| 값 | 위치 | 의미 |
|---|---|---|
| 7 | `CrouchCapsule`, `UnCrouchCapsule` | 캡슐 높이 보간 속도. 데이터 테이블에서 바꿀 수 없다 |
| 0.1cm | 같은 곳 | 목표에 맞추는 거리 |
| 0.5cm | `ResizeCapsuleSafely` | 일어설 때 바닥 접촉을 허용하는 여유 |
| 50cm/s | `TickMove` | 슬라이드 시작 속도 여유 (`RunSpeed - 50`) |

## 5. 알아 둘 점

정리하면서 발견한 것이다. 고치지는 않았다.

| # | 내용 | 영향 |
|---|---|---|
| 1 | ~~`CrouchHeightScale`은 쓰이지 않는다~~ **2026-12-21 삭제.** 앉은 높이는 `Ground.CrouchCapsuleHalfHeight`만 정한다 (6.1절) | 없음 |
| 2 | `CrouchSpeed`와 `CrouchCapsuleHalfHeight`는 행의 위쪽 값과 `Ground` 묶음에 따로 있다. `bUseGroupedSettings`에 따라 한쪽만 쓰인다. `CrouchCapsuleHalfHeight`는 `Ground`에만 있다 | 엉뚱한 쪽을 고칠 수 있다 |
| 3 | ~~일어설 때 두 단계로 올라간다~~ **2026-12-21 해결.** 캡슐이 다 늘어난 뒤에야 `IsCrouching()`이 false가 되어 카메라 상대 높이 50 → 70이 늦게 시작되던 문제다. 카메라 높이를 캡슐 비율에 맞추도록 바꿨다 (6.1절) | 없음 |
| 4 | 카메라의 앉은 높이는 `EMS_Move`에서만 적용된다. 앉은 채 점프하면 공중에서는 공중용 카메라 데이터(Z 70)를 쓰고, 착지하면 다시 50으로 내려간다 | 앉은 채 점프하면 착지 후 카메라가 한 번 더 내려간다 |
| 5 | `DT_PlayerAnim`의 `RotationWhenCrouching_Hand_R`, `_LowerArm_R`, `_UpperArm_R`은 "Unused" 분류이며 어떤 코드도 읽지 않는다. `Weapon.cpp`에도 주석 처리된 예전 앉기 소켓 코드가 남아 있다 | 정리 대상 |
| 6 | 앉기는 사격 정확도, 반동, 적의 감지, 발소리에 영향을 주지 않는다 | 은신이나 정확도 보너스를 원하면 새로 만들어야 한다 |
| 7 | 서 있는 캡슐 크기는 캐릭터의 캡슐 컴포넌트가 기준이다 (`DefaultCapsuleHalfHeight`). 블루프린트에서 캡슐을 바꾸면 앉은 높이와의 차이도 바뀐다 | 캡슐을 바꿀 때 `CrouchCapsuleHalfHeight`도 함께 확인한다 |

## 6. 관련 파일

| 파일 | 앉기와 관련된 내용 |
|---|---|
| `Characters/Player/CharacterPlayer.h/.cpp` | 입력 바인딩, 누르고 있기와 토글, 점프와 달리기로 토글 해제 |
| `Characters/Player/PlayerMovementComponent.h` | `bCrouchPressed`, `bIsCrouching`, `IsCrouching()`, `GetCrouchSpeed()`, 파라미터 |
| `Characters/Player/PlayerMovementInput.cpp` | `SetCrouchPressed()`, 입력 스냅샷 |
| `Characters/Player/PlayerMovementLocomotion.cpp` | `TickMove`, `TickAirborne`, `CrouchCapsule`, `UnCrouchCapsule`, 목표 속도, 대시 조건 |
| `Characters/Player/PlayerMovementCollision.cpp` | `ResizeCapsuleSafely`, 착지 슬라이드 |
| `Characters/Player/PlayerMovementParkour.cpp` | `TickSlide`, 벽 달리기와 맨틀의 앉기 조건 |
| `Characters/Player/PlayerMovementComponent.cpp` | 달리기 조건, 슬라이드 감속 계산, 상태 초기화 |
| `Characters/Player/PlayerMovementSettings.cpp` | 데이터 테이블 적용과 값 보정 |
| `Characters/Player/PlayerMovementData.h` | `FPlayerMovementRow` |
| `Characters/Player/PlayerCameraComponent.h/.cpp`, `PlayerCameraMovementData.h`, `PlayerGaitBobSettings.h` | 앉은 카메라, 셰이크, `CrouchBob` |
| `Animations/PlayerCharacterAnimInstance.h/.cpp` | `bIsCrouching`, 오른손 소켓, 걷기 손 흔들림 |
| `Data/WeaponData.h`, `Data/ThrowableWeaponData.h`, `Data/PlayerAnimationData.h`, `BareHandSwingSettings.h`, `ThrowMotionSettings.h`, `WeaponSprintSettings.h` | 손과 무기의 앉은 자세 값 |
| `Settings/FPSGameUserSettings.h/.cpp`, `UI/SettingsMenuRows.cpp`, `Settings/GameKeyBindings.cpp` | 앉기 방식 설정, 키 이름 |
| `Settings/GameSettingsRuntimeTests.cpp` | 누르고 있기와 토글, 점프로 토글 해제 테스트 |
| `Characters/Player/CrouchCameraShake.h/.cpp` | 자세 전환 셰이크 패턴과 네 가지 셰이크 클래스 |
| `Characters/Player/CrouchCameraShakeTests.cpp` | `FPS.Camera.CrouchShakeShape`: 네 셰이크가 0에서 시작하고 끝나며 첫 흔들림이 진폭 방향인지 |

### 6.1 수정 기록

| 날짜 | 파일 | 내용 |
|---|---|---|
| 2026-12-21 | `PlayerMovementComponent.h`, `PlayerMovementLocomotion.cpp` | `GetCrouchAlpha()` 추가. 서 있는 캡슐 0, 앉은 캡슐 1 |
| 2026-12-21 | `PlayerCameraComponent.cpp` | `TickMoveStateCamera`의 앉은 카메라 높이를 `GetCrouchAlpha()`로 섞는다. 앉을 때와 일어설 때 모두 캡슐과 같은 비율로 움직이고, 천장 아래에서 반쯤 일어선 상태도 그 높이에 맞는다. 시야각, 초점, 기울기는 그대로 `CrouchCameraData`를 쓴다 |
| 2026-12-21 | `PlayerMovementComponent.h`, `PlayerMovementData.h`, `PlayerMovementSettings.cpp`, `MovementTriggerEnums.h` | 쓰이지 않던 `CrouchHeightScale`을 컴포넌트, 데이터 테이블 행, 적용과 보정 코드, `EMovementDataType`에서 삭제했다. `EMovementDataType`은 코드와 에셋 어디에서도 쓰이지 않아 항목을 빼도 영향이 없다. `DT_PlayerMovement`에 남은 예전 값은 로드할 때 무시되고, 에셋을 다시 저장하면 사라진다 |
| 2026-12-21 | `CrouchCameraShake.h/.cpp` (새 파일), `PlayerCameraComponent.h/.cpp`, `CrouchCameraShakeTests.cpp` (새 파일) | 앉기 시작과 완료, 일어서기 시작과 완료에 단발 카메라 셰이크를 추가했다 (2.6절). 셰이크는 C++ 클래스로 만들어 에셋 없이 기본으로 재생된다 |
