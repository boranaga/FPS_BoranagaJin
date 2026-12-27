# 기울이기 (Lean) 시스템 분석

- 작성: 2026-12-21, 커밋 `57f3499` 이후의 작업 트리 기준
- 범위: 입력부터 이동 컴포넌트의 조건 판단, 카메라 이동과 회전, 벽 충돌, 초기화까지 기울이기와 관련된 모든 코드
- 방법: 코드를 읽고, 실제 `BP_PlayerCharacter`를 빈 월드에 놓고 움직여서 값을 측정했다 (3장의 숫자)

함께 볼 문서: [앉기](Crouch_System.md), [게임 설정](GameSettingsSystem_Design.md)

## 1. 요약

- 기울이기는 **카메라만 움직이는 기능**이다. 캡슐, 이동 속도, 이동 상태는 전혀 바뀌지 않는다.
- 키를 누르면 카메라가 옆으로 45cm, 아래로 4cm 이동하고 15° 기운다. 0.18초에 다 기울고, 0.15초에 돌아온다. 시작과 끝은 부드럽게 가감속한다 (`bSmoothLean`, 끌 수 있다).
- 팔과 무기는 카메라에 붙어 있어 함께 기운다. 총알은 카메라 위치에서 나가므로 **기운 위치에서 그대로 쏠 수 있다.**
- 옆에 벽이 있으면 구체 스윕으로 막히는 곳까지만 기운다. 위치와 기울기가 같은 비율로 줄어든다.
- 지상에서 서 있거나 걷거나 앉아 있을 때만 된다. 달리기, 대시, 점프, 슬라이드, 벽 달리기 중에는 저절로 돌아온다.

```text
입력 (IA_LeanLeft / IA_LeanRight)
  └ ACharacterPlayer::StartLean*Input / StopLean*Input      누르고 있기 / 토글 처리
      └ UPlayerMovementComponent::SetLeanLeftPressed / SetLeanRightPressed
          └ InputRuntime.bLeanLeftHeld / bLeanRightHeld       입력을 받을 수 없는 상태면 false로 저장
              └ GetLeanInputDirection()                       -1 왼쪽, 0 없음, +1 오른쪽 (CanLean()이 false면 0)
                  └ UPlayerCameraComponent::TickLeanPresentation
                        ├ LeanProgress      일정 속도로 목표 방향을 따라간다
                        ├ CurrentLeanAlpha  LeanProgress에 가감속 곡선을 건 값 (bSmoothLean)
                        ├ GetSafeLeanFraction  벽 충돌로 비율을 줄인다
                        ├ 카메라 위치 = 기본 위치 + 오른쪽 × 거리 × 비율 - 위 × 내림 × |비율|
                        └ 카메라 회전 = 시점 회전 × Roll(각도 × 비율)   (RefreshLeanViewRotation)
```

## 2. 작동 방식

### 2.1 입력

| 위치 | 내용 |
|---|---|
| `CharacterPlayer.cpp` `SetupPlayerInputComponent` | `LeanLeftAction`, `LeanRightAction` 각각 Started에 `StartLean*Input`, Completed와 Canceled에 `StopLean*Input` |
| `StartLeanLeftInput()` / `StartLeanRightInput()` | 누르고 있기: 그 방향을 켠다. 토글: 그 방향을 뒤집고, **반대 방향은 끈다** |
| `StopLeanLeftInput()` / `StopLeanRightInput()` | 누르고 있기에서만 그 방향을 끈다. 토글에서는 무시 |
| `ReleaseHeldMovementInputs()` | UI가 열릴 때 왼쪽과 오른쪽 모두 끈다 |

- 모드는 설정 메뉴의 **"기울이기 방식"**(`UFPSGameUserSettings::LeanMode`, 기본값 누르고 있기)이다. 설명은 "토글은 같은 방향을 다시 누르면 풀립니다."
- 키 바인딩 이름은 `LeanLeft`("왼쪽으로 기울이기"), `LeanRight`("오른쪽으로 기울이기")이고, 입력 액션은 `/Game/BORANAGA/Input/IA_LeanLeft`, `IA_LeanRight`, 매핑은 `IMC_Player`에 있다.
- 앉기와 달리 누른 순간이나 뗀 순간을 따로 기록하지 않는다. 누르고 있는지(`bLeanLeftHeld`, `bLeanRightHeld`)만 저장한다.

### 2.2 기울일 수 있는 조건

`PlayerMovementInput.cpp`의 두 함수가 정한다.

| 함수 | 조건 | 결과 |
|---|---|---|
| `CanAcceptLeanInput()` | 컨트롤러가 있고, 이동 초기화 중이 아니고, 게임플레이 동작이 막히지 않았고(`IsGameplayActionBlocked`), 인벤토리 입력이 막히지 않았을 때 | false면 **입력 자체를 버린다.** 누를 때 저장하지 않고, 매 틱(`CacheInput`)에도 지운다 |
| `CanLean()` | 위 조건 + 지상(`EPlayerLocomotionMode::Grounded`) + 대시 중 아님 + 달리기 중 아님 | false면 **입력은 기억하고 방향만 0**으로 돌려준다 |

그래서 두 경우의 느낌이 다르다.

- **달리기, 점프, 대시, 슬라이드 중:** 키를 계속 누르고 있으면, 그 동작이 끝나는 순간 다시 기운다. 토글 모드에서는 켜 둔 상태가 유지된다.
- **UI가 열리거나 캐비닛 같은 스크립트 이동, 순간이동:** 입력이 지워진다. 키를 다시 눌러야 한다.

양쪽을 동시에 누르면 방향은 `오른쪽 - 왼쪽 = 0`이라 기울지 않는다 (누르고 있기 모드). 토글 모드에서는 한쪽을 누르면 다른 쪽이 꺼지므로 이런 일이 없다.

### 2.3 기울기 비율

`UPlayerCameraComponent::TickLeanPresentation()`이 매 프레임 실행된다.

```text
목표     = bEnableLean ? GetLeanInputDirection() : 0          (-1, 0, +1)
걸리는 시간 = 목표가 0이면 LeanOutTime, 아니면 LeanInTime
진행값   = FInterpConstantTo(진행값, 목표, Dt, 1 / 걸리는 시간)      일정한 속도 (LeanProgress)
비율     = bSmoothLean ? 부호(진행값) × SmoothStep(|진행값|) : 진행값   (CurrentLeanAlpha)
비율    *= 벽 충돌로 허용되는 비율 (2.5절)
```

- 진행값은 일정한 속도로 움직이므로 0에서 1까지 정확히 `LeanInTime`이 걸린다. 가감속을 켜도 걸리는 시간은 같다.
- **가감속 (`bSmoothLean`, 기본 켜짐, 2026-12-21 추가):** 화면에 쓰는 비율에 SmoothStep(`3x² - 2x³`) 곡선을 건다 (아래 SmoothStep 곡선 참고). 천천히 출발해 중간에 가장 빠르고(일정한 속도의 1.5배) 끝에서 천천히 멈춘다. 끄면 예전처럼 일정한 속도로 움직인다.
- 곡선은 똑바로 선 자세(0)로부터의 거리에 걸린다. 그래서 돌아올 때도 천천히 출발해 천천히 멈추고, 왼쪽에서 오른쪽으로 바꾸면 가운데에서 잠깐 느려졌다가 반대쪽으로 다시 가속한다.
- 왼쪽에서 오른쪽으로 바꾸면 진행값이 0을 지나 그대로 넘어간다. 이때 목표가 0이 아니므로 전체 구간에 `LeanInTime` 속도를 쓴다 (-1에서 +1까지 0.36초).
- 진행값이 0.0001 아래가 되면 `ResetLeanPresentation()`으로 카메라를 원래대로 돌려놓는다. 곡선을 건 비율이 아니라 진행값으로 판단한다. 곡선을 건 값은 처음에 아주 작아서, 프레임이 높으면(1000fps에서 첫 값 약 0.00009) 기울기가 시작되기도 전에 지워질 수 있기 때문이다.

#### SmoothStep 곡선

가감속에 쓰는 곡선이다. 0에서 1로 가는 값 `x`를 받아, 같은 0에서 1 사이지만 양 끝에서 천천히 움직이는 값 `y`를 돌려준다.

```text
y = SmoothStep(x) = 3x² - 2x³        (0 ≤ x ≤ 1)
```

코드에서는 언리얼의 `FMath::SmoothStep(0, 1, x)`를 쓴다. 이 함수는 `x`를 0~1로 자른 뒤 위 식을 계산한다.

**성질.**

| 성질 | 값 | 의미 |
|---|---|---|
| 양 끝의 값 | `y(0) = 0`, `y(1) = 1` | 시작과 끝 자세는 가감속이 없을 때와 같다 |
| 양 끝의 속도 | `y'(x) = 6x - 6x² = 6x(1 - x)`, 그래서 `y'(0) = y'(1) = 0` | 출발과 도착 순간의 속도가 0이다. 딱 끊기는 느낌이 없어진다 |
| 가장 빠른 곳 | `x = 0.5`에서 `y' = 1.5` | 중간에서 일정한 속도의 1.5배로 움직인다. 같은 시간 안에 양 끝에서 느린 만큼을 중간에서 따라잡는다 |
| 대칭 | `y(1 - x) = 1 - y(x)` | 가속하는 모양과 감속하는 모양이 같다 |

**값의 예.** 기울이기를 시작한 뒤 `LeanInTime`(0.18초)에 대한 비율이 `x`다.

| x (시간 비율) | 0 | 0.1 | 0.25 | 0.5 | 0.75 | 0.9 | 1 |
|---|---|---|---|---|---|---|---|
| 가감속 없음 (y = x) | 0 | 0.1 | 0.25 | 0.5 | 0.75 | 0.9 | 1 |
| SmoothStep | 0 | 0.028 | 0.156 | 0.5 | 0.844 | 0.972 | 1 |
| 옆 이동 (cm, 45cm 기준) | 0 | 1.3 | 7.0 | 22.5 | 38.0 | 43.7 | 45 |

처음 10%의 시간 동안 1.3cm밖에 움직이지 않고, 마지막 10%도 1.3cm만 움직인다. 가감속이 없을 때는 둘 다 4.5cm다.

**음수 쪽 (왼쪽 기울이기).** SmoothStep은 0~1에서만 정의되므로, 부호와 크기를 나눠 `부호(p) × SmoothStep(|p|)`로 쓴다. 똑바로 선 자세(0)에서 멀어질 때 가속, 끝에 다가갈 때 감속한다. 왼쪽에서 오른쪽으로 넘어갈 때는 0에서 속도가 0이 되므로, 가운데에서 잠깐 느려졌다가 반대쪽으로 다시 가속한다.

**역함수 (벽에 막혔을 때).** 벽 때문에 화면의 비율 `y`가 줄면, 진행값 `x`도 그 `y`에 맞게 되돌려야 벽이 사라졌을 때 그 자리에서 이어서 움직인다. `3x² - 2x³ = y`를 `x`에 대해 풀면 0~1 안의 해는 다음과 같다.

```text
x = 0.5 - sin( asin(1 - 2y) / 3 )
```

확인: `y = 0`이면 `asin(1) / 3 = 30°`라 `x = 0.5 - 0.5 = 0`, `y = 1`이면 `asin(-1) / 3 = -30°`라 `x = 0.5 + 0.5 = 1`, `y = 0.5`면 `x = 0.5`다. 이 식은 삼차방정식을 삼각함수로 푸는 방법(비에트의 삼각 해법)에서 나온다. `x = 0.5 - t`로 두면 식이 `4t³ - 3t = -(1 - 2y)`, 곧 `sin(3θ) = 1 - 2y` (단 `t = sin θ`) 꼴이 되기 때문이다.

### 2.4 카메라 위치와 회전

```text
오른쪽    = 시점 Yaw만으로 만든 오른쪽 방향 (Pitch, Roll 무시: 위아래를 봐도 수평으로 이동)
이동량    = 오른쪽 × LeanDistance × 비율 - 위 × LeanDownOffset × |비율|
카메라 위치 = 이번 프레임의 기본 위치 + 이동량
Roll     = LeanRollAngle × 비율        (양수 = 오른쪽으로 기울어짐)
```

- **위치:** 매 틱 시작에 지난 프레임의 이동량을 먼저 빼고(`RemoveLeanLocationOffset`), 앉기, 걷기 같은 다른 카메라 처리가 끝난 뒤 다시 더한다. 다른 카메라 보간이 기울어진 위치에서 시작되지 않게 하려는 것이다.
- **회전:** 기울이는 동안에는 카메라의 `bUsePawnControlRotation`을 끄고, 컨트롤러 회전에 카메라 기준 Roll을 곱해 직접 넣는다. 원래 값은 저장해 두었다가 돌아올 때 복원한다(`RestoreLeanViewRotation`). 컨트롤러의 Roll(벽 달리기 기울기 등)에 섞지 않고 카메라에만 따로 얹는다.
- **매 프레임 다시 맞춤:** `ACharacterPlayer::CalcCamera()`가 최종 화면을 만들기 직전에 `RefreshLeanViewRotation()`을 불러, 같은 프레임에 들어온 마우스 회전과 기울기를 맞춘다. 팔도 카메라에 붙어 있으므로 함께 맞춰진다.

### 2.5 벽 충돌

`GetSafeLeanFraction()`이 기본 카메라 위치에서 이동량 방향으로 구체를 스윕한다.

| 항목 | 값 |
|---|---|
| 구체 반지름 | `LeanCollisionRadius` (10cm) |
| 여유 | `LeanCollisionPadding` (2cm). 이동량보다 2cm 더 길게 스윕하고, 맞은 곳에서 2cm 앞에서 멈춘다. 프레임이 높아 한 번에 조금씩 움직여도 벽에 붙어 떨리지 않게 한다 |
| 채널 | `LeanCollisionChannel` (`ECC_Camera`) |
| 무시 | 플레이어 자신과 플레이어에게 붙은 액터(무기 등) |
| 시작부터 겹침 | 0을 돌려준다. 움직이는 물체가 카메라를 밀고 들어오면 바로 돌아온다 |

막히면 비율 자체를 줄인다. 그래서 **위치와 Roll이 함께 줄어** 벽 앞에서 덜 기운 자세가 된다. 이때 진행값도 그 비율에 맞는 값으로 되돌린다 (가감속이 켜져 있으면 SmoothStep의 역함수 `0.5 - sin(asin(1 - 2y) / 3)`). 그래서 벽이 사라지면 멈춘 자리에서 끊김 없이 이어서 기운다.

### 2.6 다른 기능과의 관계

| 기능 | 기울이기와의 관계 |
|---|---|
| 이동 | 영향 없음. 기운 채로 걷는 속도와 앉아 걷는 속도는 평소와 같다 |
| 앉기 | 함께 쓸 수 있다. 앉은 카메라 높이에서 그대로 기운다 |
| 달리기, 대시 | 하는 동안 방향이 0이 되어 돌아온다. 기울인다고 달리기가 막히지는 않는다 |
| 점프, 슬라이드, 벽 달리기, 맨틀 | 지상이 아니므로 돌아온다 |
| 사격 | 총알은 카메라 위치와 앞 방향에서 나간다(`Weapon.cpp`). 기운 위치에서 그대로 쏜다. Roll은 앞 방향을 바꾸지 않는다 |
| 투척 | 투척 무기도 카메라를 기준으로 던질 위치를 잡는다 |
| 조준(ADS) | 서로 관계가 없다. 기운 상태에서도 조준된다 |
| 다운, 사망 | 상태가 바뀌는 순간 기울기 표현과 입력을 모두 지운다 |
| 빙의, 빙의 해제, 순간이동 | `ResetLeanPresentation()`으로 즉시 원래대로 |
| 적의 시야 | 캐릭터 쪽에 보이는 위치를 따로 정하는 코드(`CanBeSeenFrom` 등)가 없다. 캡슐은 그대로이므로 기울여도 적에게 노출되는 몸의 위치는 같다 |
| 산소, 가스, 방, 사물함처럼 플레이어의 눈 위치를 쓰는 기능 | `GetActorEyesViewPoint`는 플레이어 카메라의 시점을 돌려주므로 기운 위치를 쓴다 |

## 3. 측정한 동작

`BP_PlayerCharacter`를 평평한 바닥에 놓고 60fps로 움직였다. 카메라 위치는 캐릭터 기준이다.

| 항목 | 결과 |
|---|---|
| 오른쪽으로 기울이기 | 약 0.18초에 끝. 카메라 (Y 45, Z 66), Roll 15°. 가감속을 켜면 첫 프레임 1cm, 중간(0.09초) 20cm, 끝 직전 프레임 44cm로 처음과 끝이 느리다. 끄면 매 프레임 4.2cm씩 같은 간격 |
| 돌아오기 | 약 0.15초. 카메라 (Z 70), Roll 0 |
| 오른쪽에서 왼쪽으로 바꾸기 | 0을 지나 약 0.36초에 (Y -45), Roll -15°. 가감속을 켜면 가운데에서 잠깐 느려진다 |
| 1000fps | 가감속을 켜도 0.1초에 비율 0.58, 0.2초에 끝까지 기운다 (60fps와 같다) |
| 양쪽을 함께 누르고 있기 | 기울지 않는다 |
| 앉아서 기울이기 | 카메라 (Y 45, Z 46). 앉은 높이(Z 50)에서 4cm 내려간다 |
| 걸으면서 기울이기 | 기운 채로 400cm/s로 걷는다 |
| 오른쪽에 벽이 붙어 있을 때 | 비율 0.63에서 멈춘다. 카메라 Y 28cm, Roll 9.4°. 반대쪽으로는 끝까지 기운다. 벽을 치우면 28cm에서 이어서 약 0.07초 만에 45cm까지 부드럽게 기운다 |
| 기울인 채 점프 | 0.1초 안에 돌아오고, 착지하면 키를 누르고 있는 동안 다시 기운다 |

## 4. 파라미터

### 4.1 데이터 테이블: `DT_PlayerMovement`의 `Player` 행, `Lean` 묶음 (`FPlayerLeanSettings`)

2026-12-21부터 기울이기 값은 이동 데이터 테이블의 행(`FPlayerMovementRow::Lean`)에서 정한다. 예전에는 카메라 컴포넌트(`BP_PlayerCharacter`의 Camera|Lean 분류)에 있었다.

```text
DT_PlayerMovement "Player" 행의 Lean
  └ UPlayerMovementComponent::ApplyMovementDataTable()   LeanSettings = Row->Lean
      └ ValidateMovementData()                           LeanSettings.Validate()
          └ GetLeanSettings()                            카메라가 매 프레임 읽는다
```

- `Lean` 묶음은 `bUseGroupedSettings`와 상관없이 **항상 적용된다.** 다른 묶음과 달리 예전 방식(행 위쪽)의 같은 값이 없기 때문이다.
- 데이터 테이블이 없으면 이동 컴포넌트의 `LeanSettings`(Movement|Lean 분류) 값을 쓴다. 기본값은 아래 표와 같다.
- 기존 `DT_PlayerMovement` 에셋에는 이 묶음이 저장되어 있지 않아, 구조체 기본값(예전 카메라 값과 같다)으로 읽힌다. 에디터에서 행을 열어 값을 고치고 저장하면 그때부터 에셋에 저장된다.

| 이름 | 기본값 | 허용 범위 | 의미 |
|---|---|---|---|
| `bEnableLean` | true | | 끄면 입력이 있어도 기울지 않는다 |
| `LeanDistance` | 45 | 0~100 cm | 옆으로 이동하는 거리 |
| `LeanRollAngle` | 15 | 0~45° | 기울어지는 각도 |
| `LeanDownOffset` | 4 | 0~30 cm | 기울일 때 내려가는 높이. 몸을 옆으로 굽히는 느낌 |
| `LeanInTime` | 0.18 | 0.01~2 초 | 0에서 끝까지 기우는 시간. 방향을 바꿀 때도 이 속도 |
| `LeanOutTime` | 0.15 | 0.01~2 초 | 끝에서 0으로 돌아오는 시간 |
| `bSmoothLean` | true | | 시작과 끝의 가감속(SmoothStep). 끄면 일정한 속도. 걸리는 시간은 같다 |
| `bCheckLeanCollision` | true | | 끄면 벽을 뚫고 기운다 |
| `LeanCollisionRadius` | 10 | 1~40 cm | 충돌 검사 구체의 반지름 |
| `LeanCollisionPadding` | 2 | 0~10 cm | 벽과 남겨 두는 거리 |
| `LeanCollisionChannel` | `ECC_Camera` | | 충돌 검사 채널 |

범위 밖의 값이나 NaN은 `FPlayerLeanSettings::Validate()`가 기본값으로 바꾼다. 이동 컴포넌트가 행을 적용한 직후 한 번 실행되므로 카메라는 따로 검사하지 않는다.

### 4.2 설정과 입력

| 이름 | 위치 | 값 |
|---|---|---|
| `LeanMode` | `UFPSGameUserSettings` (GameUserSettings.ini) | `Hold`(기본) 또는 `Toggle` |
| `LeanLeftAction`, `LeanRightAction` | `BP_PlayerCharacter` (Editor Assign|Lean) | `IA_LeanLeft`, `IA_LeanRight` |
| 키 바인딩 이름 | `GameKeyBindings.cpp` | `LeanLeft`, `LeanRight` |

### 4.3 코드에 고정된 값

| 값 | 위치 | 의미 |
|---|---|---|
| 0.0001 | `TickLeanPresentation` | 이보다 작은 비율은 0으로 보고 카메라를 원래대로 돌린다 |
| 수평 오른쪽 | 같은 곳 | 이동 방향은 시점의 Yaw만 쓴다. 위나 아래를 봐도 수평으로 기운다 |

## 5. 알아 둘 점

정리하면서 발견한 것이다. 고치지는 않았다.

| # | 내용 | 영향 |
|---|---|---|
| 1 | 기울이기는 카메라만 움직인다. 캡슐과 피격 판정은 그대로다 | 모퉁이에서 기울여 봐도 적에게 노출되는 몸은 같다. 반대로 기울이기로 몸을 숨길 수도 없다 |
| 2 | 총알이 카메라에서 나가므로, 캡슐보다 45cm 바깥에서 쏠 수 있다 | 기울여 쏘기가 의도대로 된다. 다만 1번과 합치면 몸은 엄폐물 뒤에 둔 채 쏠 수 있다 |
| 3 | ~~시작과 끝에 부드러운 가감속이 없다~~ **2026-12-21 해결.** `bSmoothLean`으로 SmoothStep 가감속을 넣었다 (2.3절, 7장) | 없음 |
| 4 | 이동 방향이 시점 Yaw 기준이라, 기운 채로 마우스를 좌우로 돌리면 카메라가 캐릭터 주위를 원을 그리며 돈다 | 의도된 동작이지만 빠르게 돌리면 어지러울 수 있다 |
| 5 | 기울이기와 관련된 카메라 셰이크, 소리, 팔 애니메이션이 없다. 팔은 카메라에 붙어서 함께 움직일 뿐이다 | 연출을 더하려면 새로 만들어야 한다 |
| 6 | `GetCurrentLeanAlpha()`는 블루프린트에 노출되어 있지만 C++에서는 쓰는 곳이 없다 | UI나 애니메이션에서 쓰려면 이 값을 읽으면 된다 |
| 7 | 달리기 중에는 기울이기가 막히지만, 기울이고 있다고 달리기가 막히지는 않는다 | Shift를 누르면 바로 달리며 돌아온다 |

## 6. 관련 파일

| 파일 | 기울이기와 관련된 내용 |
|---|---|
| `Characters/Player/CharacterPlayer.h/.cpp` | 입력 바인딩, 누르고 있기와 토글, `CalcCamera`에서 회전 맞춤, 빙의와 순간이동에서 초기화 |
| `Characters/Player/PlayerMovementComponent.h` | `LeanSettings`, `GetLeanSettings()`, `IsLeanLeftHeld()`, `IsLeanRightHeld()`, `GetLeanInputDirection()`, `CanLean()`, `InputRuntime` |
| `Characters/Player/PlayerMovementInput.cpp` | `CanAcceptLeanInput()`, `CanLean()`, `SetLean*Pressed()`, `ResetLeanInput()`, 매 틱 입력 정리 |
| `Characters/Player/PlayerMovementExternal.cpp` | 스크립트 이동 때 기울이기 입력 초기화 |
| `Characters/Player/PlayerMovementData.h` | `FPlayerLeanSettings`(파라미터와 `Validate()`), `FPlayerMovementRow::Lean` |
| `Characters/Player/PlayerMovementSettings.cpp` | 행의 `Lean`을 `LeanSettings`에 적용하고 검사 |
| `Characters/Player/LeanSettingsTests.cpp` | `FPS.Lean.SettingsValidate`: 행의 기본값과 잘못된 값 교체 |
| `Characters/Player/PlayerCameraComponent.h/.cpp` | `TickLeanPresentation`, `GetSafeLeanFraction`, `RefreshLeanViewRotation`, `ResetLeanPresentation` |
| `Items/InventorySystemComponent.cpp` | UI가 게임플레이 입력을 막을 때 기울이기 입력 초기화 |
| `Items/Weapons/Weapon.cpp` | 총알 시작 위치와 방향이 카메라 기준 |
| `Settings/FPSGameUserSettings.h/.cpp`, `UI/SettingsMenuRows.cpp`, `Settings/GameKeyBindings.cpp` | 기울이기 방식 설정, 키 이름 |
| `Settings/GameSettingsRuntimeTests.cpp` | 토글 모드에서 같은 키를 다시 누르면 풀리는지 테스트 |

## 7. 수정 기록

| 날짜 | 파일 | 내용 |
|---|---|---|
| 2026-12-21 | `PlayerCameraComponent.h/.cpp` | 기울이기 가감속 추가. `bSmoothLean`(기본 켜짐) 옵션과 일정한 속도의 진행값 `LeanProgress`를 추가하고, 화면에 쓰는 `CurrentLeanAlpha`에 SmoothStep을 건다. 벽에 막히면 진행값을 역함수로 맞추고, 원래대로 돌리는 판단은 진행값으로 한다 |
| 2026-12-21 | `PlayerMovementData.h`, `PlayerMovementComponent.h`, `PlayerMovementSettings.cpp`, `PlayerCameraComponent.h/.cpp`, `LeanSettingsTests.cpp` (새 파일) | 기울이기 파라미터 11개를 카메라 컴포넌트에서 `FPlayerLeanSettings` 구조체로 옮기고, `FPlayerMovementRow::Lean`에서 설정하도록 했다 (4.1절). 카메라는 `GetLeanSettings()`로 읽는다. 기본값은 예전 카메라 값과 같아 동작은 바뀌지 않는다 |
