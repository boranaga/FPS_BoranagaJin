# 플레이어 애니메이션 DataTable 파라미터

`UPlayerCharacterAnimInstance`가 쓰는 파라미터를 DataTable에서 설정하는 방법과 전체 목록이다.

- [1. 어디에서 설정하나](#1-어디에서-설정하나)
- [2. 로드 방식](#2-로드-방식)
- [3. DT_PlayerAnim: 공통 파라미터](#3-dt_playeranim-공통-파라미터)
- [4. DT_Weapon: 무기별 파라미터](#4-dt_weapon-무기별-파라미터)
- [5. 손 움직임 구조체](#5-손-움직임-구조체)
- [6. DataTable로 옮기지 않은 것](#6-datatable로-옮기지-않은-것)
- [7. 파라미터를 새로 추가할 때](#7-파라미터를-새로-추가할-때)

## 1. 어디에서 설정하나

| 테이블 | 행 | 구조체 | 내용 |
|---|---|---|---|
| `DT_PlayerAnim` | `Default` | `FPlayerAnimationData` | 들고 있는 무기와 상관없는 값. 스프링, 손전등, 맨손 등 |
| `DT_Weapon` | 무기마다 한 행 | `FWeaponData` | 무기마다 다른 값. 손 위치, 팔 반동, ADS, 달리기, 걷기, 앉아 걷기 |

두 테이블 모두 `/Game/BORANAGA/DataTables/`에 있다.

- `DT_PlayerAnim`의 행은 `ABP_PlayerCharacter` 클래스 디폴트의 `AnimationDataTableHandle`로 고른다.
- `DT_Weapon`의 행은 각 무기 블루프린트의 `WeaponRowName`으로 고른다. 현재 `BP_Weapon_Flaregun`은 `RocketLauncher` 행을 읽는다.

**플레이 중(PIE)에 행을 고치면 바로 적용된다.** 다시 시작할 필요가 없다. 마음에 드는 값은 테이블을 저장해야 남는다. `DT_Weapon`에서 바로 적용되는 것은 4장의 애니메이션 값뿐이고, 탄약이나 연사 속도 같은 값은 무기를 새로 만들 때 읽는다.

무기 블루프린트의 `Weapon|ADS`, `Weapon|Sprint`, `Weapon|Locomotion` 항목은 이제 읽기 전용이다. 실제로 쓰이는 값은 테이블의 값이다.

## 2. 로드 방식

### 기존 방식의 문제와 개선

| 기존 | 문제 | 개선 |
|---|---|---|
| 행의 값을 변수에 하나씩 복사 | 복사 코드를 빠뜨리면 테이블 값이 무시된다. 실제로 `RotationWhenCrouching_*` 3개가 그랬다 | 행 전체를 `AnimSettings`에 한 번에 복사한다 |
| 행의 포인터를 멤버 변수로 보관 | 테이블을 고치거나 다시 가져오면 잘못된 메모리를 가리킬 수 있다 | 포인터를 보관하지 않는다 |
| 행을 못 찾아도 아무 표시가 없음 | 행 이름을 잘못 적어도 알 수 없다 | 로그에 경고를 남기고 기본값으로 동작한다 |
| `MLSBufferSize`를 검사하지 않음 | 0이면 `check`에서 크래시가 나고, 1이면 0으로 나눈다 | 로드할 때 2~120으로 제한한다 |
| 시작할 때 한 번만 로드 | 값을 고칠 때마다 다시 플레이해야 한다 | 에디터에서 테이블이 바뀌면 다시 읽는다 |
| 값이 테이블, ABP, 무기 BP, 코드 상수에 흩어져 있음 | 어디를 고쳐야 할지 알기 어렵다 | 위의 두 테이블로 모았다 |

### 함께 고친 버그

손 위치를 "들고 있는 아이템이 바뀌었을 때"만 복사했는데, 이 판정이 손전등과 총을 오갈 때 맞지 않았다. 샷건을 들고 있다가 손전등을 꺼내고 다시 샷건으로 돌아가면 **손전등의 손 위치가 그대로 남았다.** 이제 매 프레임 들고 있는 아이템의 값을 쓴다. 소총은 손전등과 손 위치 값이 같아서 이 문제가 보이지 않았다.

### 흐름

```text
DT_PlayerAnim ── LoadAnimationData() ──────────► AnimInstance.AnimSettings ─┐
                                                                             ├─► 매 프레임 손 위치 계산
DT_Weapon ────── AWeapon::LoadWeaponAnimationData() ─► 무기의 설정값 ───────┘
```

## 3. DT_PlayerAnim: 공통 파라미터

"현재 값"은 테이블에 저장된 값이다. 이번 작업으로 **바뀐 값은 없다.**

### 3.1 SpringDamper: 손이 늦게 따라오는 움직임

멈추거나, 뛰거나, 착지하거나, 시점을 돌릴 때 손이 조금 늦게 따라온다. 계산은 [수학 문서 6장](PlayerAnimInstance_Math/06_HandPositionSpring.md)에 있다.

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `bUseDampingRatio` | true | true면 `DampingRatio`와 `HalfLife`를 쓴다. false면 `Stiffness`와 `Damping`을 쓰는 옛 방식이다 |
| `bUseRelativeSpringDamper` | true | 낙하 중에도 떨리지 않는 방식을 쓴다. false는 비교용 옛 방식이다 |
| `DamperScale` | (0.01, 0.01, 0.5) | 스프링의 움직임을 화면에 보여 주는 비율. X 앞뒤, Y 좌우, Z 위아래. X는 코드에서 무시한다 |
| `DampingRatio` | (1, 1, 1) | 1이면 넘치지 않고 멈춘다. 1보다 작으면 목표를 지나쳤다가 돌아온다 |
| `HalfLife` | (0.1, 0.1, 0.1) | 남은 거리가 절반이 되는 시간(초). 클수록 느리고 무겁다 |
| `Stiffness` | (40, 40, 40) | `bUseDampingRatio`가 false일 때만 쓴다 |
| `Damping` | (10, 10, 10) | `bUseDampingRatio`가 false일 때만 쓴다 |
| `SpringDamperResetDeltaTime` * | 0.25 | 한 프레임이 이 시간(초)보다 길면 스프링을 초기화한다 |
| `bUseMLS` | true | 위아래 움직임을 최근 프레임으로 매끄럽게 만든다 |
| `MLSBufferSize` | 10 | 매끄럽게 할 때 쓰는 프레임 수(2~120). 클수록 부드럽지만 늦다 |
| `HandAimPivotOffset` ** | (0, -20, 0) | 손이 밀릴 때 손의 방향을 정하는 기준점. 손 소켓에서의 거리(cm). 손에서 멀수록 덜 돌아간다 |
| `HandTiltScale` ** | 0.3 | 좌우로 1cm 밀릴 때 기울어지는 각도(라디안) |

\* ABP나 코드의 멤버 변수였던 값, ** 코드에 숫자로 적혀 있던 값이다. 아래 표도 같다.

### 3.2 RightHandSocket: 손 위치 전환

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `RightHandRotationInterpSpeed` ** | 10 | 서기와 앉기, 아이템 교체 때 손의 회전이 바뀌는 속도. 0이면 즉시 |
| `RightHandLocationInterpSpeed` ** | 10 | 같은 때 손의 위치가 바뀌는 속도. 0이면 즉시 |

### 3.3 Aim

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `AdsLookRateSmoothing` * | 20 | 시점 회전 속도를 매끄럽게 하는 속도. 클수록 sway가 민감하다 |
| `BreathSway` | 켜짐, 0.1°/0.5°, 0.4 | 호흡에 맞춰 총이 위아래로 움직이는 크기(평상시/숨이 찰 때)와 지향사격 배율. [숨소리 문서](PlayerBreathing_Design.md) 6.3절 |
| `AdsHandBoneName` * | hand_r | 오른팔 IK의 끝 본. ABP의 IK 설정과 같아야 한다 |
| `AimPointForwardOffset` ** | 20 | `AimPointLocation`을 카메라 앞 몇 cm에 둘지 |
| `HandTargetForwardOffset` ** | 10 | `HandTargetRelativeLocation`용 거리. 옛 조준 방식의 값이고 현재 오른팔 IK는 쓰지 않는다 |

### 3.4 Locomotion: 모든 무기와 손전등 공통

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `SprintAlphaMax` ** | 1.25 | 달리기 자세 가중치의 상한. 1보다 크면 자세를 살짝 지나쳤다가 돌아온다 |
| `SprintGroundBlendSpeed` ** | 10 | 땅에서 떨어지거나 닿을 때 달리기 흔들림이 사라지고 돌아오는 속도 |
| `WeaponBusyBlendSpeed` ** | 15 | 사격, 재장전, 교체를 시작하고 끝낼 때 `FiringMotionScale`로 바뀌는 속도 |

### 3.5 Flashlight: 손전등

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `FlashlightHandSocketTransform` * | 위치 (-17, 10, 140) | 서 있을 때 손의 위치와 회전. `BP_FlashlightItem`에서 옮겼다 |
| `FlashlightHandSocketTransform_Crouch` * | 위치 (-14, 8, 152) | 앉았을 때 손의 위치와 회전. `BP_FlashlightItem`에서 옮겼다 |
| `FlashlightSprintSettings` * | 5.1의 기본값 | 달리기 자세와 흔들림 |
| `FlashlightWalkMotion` * | 5.2의 기본값 | 걷기 흔들림 |
| `FlashlightCrouchMotion` * | 5.2의 기본값 | 앉아 걷기 흔들림 |
| `FlashlightLeftHandInwardScale` | -0.5 | 빈 왼손이 앞으로 나올 때 안쪽으로 모이는 폭의 배율. 1이면 맨손과 같고, 작을수록 손전등에서 멀어진다. [설명](Flashlight_LeftHand.md) |
| `HarriesSettings` | [설정 표](HarriesTechnique_Design.md#71-설정-fharriessettings) | 한손 무기와 함께 왼손에 들 때의 자세와 꺼내고 넣는 시간 |
| `ThrowSettings` | [설정 표](ProceduralThrow_Design.md#8-c-변경) | 모든 투척 무기의 들기, 조준, 투척 자세와 전환 시간 |

### 3.6 BareHand: 맨손

| 파라미터 | 현재 값 | 설명 |
|---|---|---|
| `UnequipMontageBlendOutTime` ** | 0.2 | 무기를 넣는 동작에서 맨손으로 넘어가는 시간(초) |
| `BareHandSettings` * | 아래 표 | 맨손 팔 휘두르기. 계산은 [수학 문서 13장](PlayerAnimInstance_Math/13_BareHandSwing.md)에 있다 |

`BareHandSettings`의 항목:

| 항목 | 현재 값 | 설명 |
|---|---|---|
| `bEnable` | true | 맨손 동작을 켠다 |
| `bSwapArms` | false | 먼저 나가는 팔을 바꾼다 |
| `ShoulderAnchor` | (11, 18.5, -27) | 카메라에서 본 오른쪽 어깨 위치(cm). 왼쪽은 대칭이다 |
| `RestAngle`, `RestReach` | 5°, 45cm | 멈춰 있을 때 팔의 각도와 길이 |
| `MaxReach` | 50 | 어깨에서 손목까지의 최대 길이(cm) |
| `ElbowOut` | 0.35 | 팔꿈치가 바깥으로 벌어지는 정도 |
| `PhaseLag` | 0.03 | 팔이 걸음보다 늦는 정도(0~0.25) |
| `CameraBobFollow` | 1 | 손이 카메라 흔들림을 따라가는 비율 |
| `EnterHalfLife`, `ExitHalfLife` | 0.12, 0.06 | 맨손 자세로 들어가고 나오는 시간(초) |

걷기(`Walk`), 앉아 걷기(`Crouch`), 달리기(`Sprint`)마다 다음 값이 있다.

| 항목 | Walk | Crouch | Sprint | 설명 |
|---|---|---|---|---|
| `FrontAngle` | 92° | 90° | 98° | 앞쪽 끝의 팔 각도. 0이 아래, 90이 앞 |
| `BackAngle` | -28° | -10° | -42° | 뒤쪽 끝의 팔 각도 |
| `FrontReach` | 39 | 37 | 39 | 앞쪽 끝의 팔 길이(cm) |
| `BackReach` | 40 | 37 | 36 | 뒤쪽 끝의 팔 길이(cm) |
| `FrontInward` | 7 | 6 | 11 | 앞에서 몸 안쪽으로 들어오는 거리(cm) |
| `BackOutward` | 3 | 2 | 5 | 뒤에서 몸 바깥으로 나가는 거리(cm) |
| `WristSwing` | 0 | 0 | 0 | 손목의 추가 회전. 뒤에서는 반대로 적용된다 |

### 3.7 현재 효과가 없는 값

| 파라미터 | 이유 |
|---|---|
| `RotationWhenCrouching_Hand_R`, `_LowerArm_R`, `_UpperArm_R` | 읽는 코드가 없다. 이미 있던 항목이라 지우지 않고 `Unused`로 분류했다 |
| `ActiveRotationInterpSpeed_SkillWeapon` 등 4개 | 스킬 무기용이다. 현재 `CurrentSkillWeapon`을 지정하는 코드가 없다 |

## 4. DT_Weapon: 무기별 파라미터

| 파라미터 | 분류 | 설명 |
|---|---|---|
| `RightHandSocketTransform` | Animation | 서 있을 때 손의 위치와 회전 |
| `RightHandSocketTransform_Crouch` | Animation | 앉았을 때 손의 위치와 회전 |
| `ArmRecoil_L`, `ArmRecoil_R`, `ArmRecoil_Skill` | ArmRecoil | 발사할 때 팔의 반동 |
| `AdsSettings` * | Animation | 조준 자세, sway, 조준 반동. [5.3](#53-fweaponadssettings-조준) |
| `SprintSettings` * | Animation | 달리기 자세와 흔들림. [5.1](#51-fweaponsprintsettings-달리기) |
| `OneHandedSprintSettings` | Animation | 한손 무기로 달릴 때 왼손을 놓고 흔드는 동작. 항목은 [OneHandedWeapon_OffHand_Design.md](OneHandedWeapon_OffHand_Design.md#61-설정-fonehandedsprintsettings)에 있다 |
| `WalkMotion` * | Animation | 걷기 흔들림. [5.2](#52-fweapongaitmotionsettings-걷기와-앉아-걷기) |
| `CrouchMotion` * | Animation | 앉아 걷기 흔들림. [5.2](#52-fweapongaitmotionsettings-걷기와-앉아-걷기) |

\* 이번에 무기 블루프린트에서 옮긴 값이다. 기본값과 달랐던 것은 두 가지이고 그대로 옮겼다.

| 행 | 값 |
|---|---|
| `Rifle` | `SprintSettings`의 `PoseLocation` (4, 30, 15), `PoseRotation` Pitch -20, Yaw -50, Roll -30 |
| `ShotGun` | `AdsSettings`의 `bRightMouseOverridesAltFire` = false |

**팔 반동(`FArmRecoilParams`)의 항목**

| 항목 | 설명 |
|---|---|
| `Recoil_Rot`, `Recoil_Vec` | 한 발마다 더하는 회전(도)과 이동(cm) |
| `RecoilRangeMin_*`, `RecoilRangeMax_*` | 위 값에 곱하는 무작위 배율의 범위 |
| `RecoilSpeed` | 반동이 나타나는 속도 |
| `RecoilRecoverSpeed` | 원래 자세로 돌아오는 속도 |

`ArmRecoil_Hand`, `ArmRecoil_UpperArm`, `ArmRecoil_LowerArm`은 옛 방식의 값이며 현재 계산에 쓰지 않는다. `SkillWeaponSocketTransform_*`도 스킬 무기가 없어서 효과가 없다.

## 5. 손 움직임 구조체

`DT_Weapon`과 손전등 설정이 함께 쓰는 구조체다. 방향은 모두 카메라 기준이며 X는 앞, Y는 오른쪽, Z는 위다.

### 5.1 FWeaponSprintSettings: 달리기

| 항목 | 기본값 | 설명 |
|---|---|---|
| `bEnableSprintPose` | true | 달리기 자세를 켠다 |
| `PivotOffset` | (15, 0, 5) | 회전 중심. `hand_r` 기준(cm). 걷기와 앉아 걷기에도 쓴다 |
| `PoseLocation` | (-4, -6, -8) | 달리기 자세의 이동(cm) |
| `PoseRotation` | P -20, Y -25, R -30 | 달리기 자세의 회전(도) |
| `EnterHalfLife`, `ExitHalfLife` | 0.18, 0.06 | 자세로 들어가고 나오는 시간(초) |
| `AlphaDampingRatio` | 0.7 | 1보다 작으면 들어갈 때 살짝 지나친다 |
| `SprintMinSpeed` | 300 | 이 속도(cm/s)보다 느리면 자세를 푼다 |
| `AirborneHoldTime` | 0.35 | 달리다 점프했을 때 자세를 유지하는 시간(초) |
| `FireRecoverDelay` | 0.35 | 사격, 재장전, 교체 뒤 자세로 돌아가기까지의 시간(초) |
| `HandPhaseLag` | 0.04 | 무기가 카메라 흔들림보다 늦는 정도(0~0.25) |
| `CameraBobFollow` | 1 | 무기가 카메라 흔들림을 따라가는 비율. 1이면 조준점이 화면 중앙에 유지된다 |
| `BobLocation` | (0.5, 1.5, 1.2) | 흔들림 크기(cm) |
| `BobRotation` | P 2, Y 2.5, R 4 | 흔들림 크기(도) |
| `StepCurve`, `StrideCurve` | 없음 | 흔들림 모양을 바꾸는 커브. 비우면 코사인과 사인을 쓴다 |

### 5.2 FWeaponGaitMotionSettings: 걷기와 앉아 걷기

| 항목 | 걷기 기본값 | 앉아 걷기 기본값 | 설명 |
|---|---|---|---|
| `bEnable` | true | true | 움직임을 켠다 |
| `PoseLocation`, `PoseRotation` | 0 | 0 | 움직이는 동안 더하는 자세 |
| `HandPhaseLag` | 0.04 | 0.04 | 무기가 카메라 흔들림보다 늦는 정도(0~0.25) |
| `BobLocation` | (0.2, 0.6, 0.5) | (0.15, 0.5, 0.35) | 흔들림 크기(cm) |
| `BobRotation` | P 0.8, Y 1, R 1.5 | P 0.6, Y 0.8, R 1.2 | 흔들림 크기(도) |
| `FiringMotionScale` | 0.4 | 0.4 | 사격, 재장전, 교체 중의 흔들림 배율 |
| `StepCurve`, `StrideCurve` | 없음 | 없음 | 흔들림 모양을 바꾸는 커브 |

### 5.3 FWeaponAdsSettings: 조준

| 항목 | 기본값 | 설명 |
|---|---|---|
| `bEnableADS` | true | 이 무기에서 조준을 쓴다 |
| `bRightMouseOverridesAltFire` | true | 우클릭을 항상 조준으로 쓴다. false면 `RightMouseAction`이 `Zoom`일 때만 조준한다 |
| `bHoldToAim` | true | 예비 값. 실제로는 플레이어 설정의 조준 방식을 따른다 |
| `AimSocketName` | Aim | 무기 메시에서 눈을 맞출 소켓 |
| `SightDistance` | 10 | 카메라에서 조준기까지의 거리(cm) |
| `SightLocationOffset`, `SightRotationOffset` | 0 | 조준 자세의 미세 조정 |
| `AdsAlphaInterpSpeed` | 12 | 조준 자세로 들어가고 나오는 속도 |
| `ZoomRequest` | FOV 60, 14, 12, 20 | 조준 시 시야각, 들어가는 속도, 나오는 속도, 우선순위 |
| `bEnableSway`, `bEnableHipSway` | true, true | sway를 켠다. 뒤의 것은 조준하지 않을 때의 sway다 |
| `HipSwayScale` | 1.5 | 조준하지 않을 때의 sway 배율 |
| `LookSwayRotationScale` | (0.012, 0.012) | 시점 회전에 따른 회전량. 위아래, 좌우 |
| `LookSwayLocationScale` | (0.0025, 0.0025) | 시점 회전에 따른 이동량. 위아래, 좌우 |
| `LookSwayRollScale` | 0.006 | 좌우로 돌 때의 기울기 |
| `MoveSwayLateral`, `MoveSwayForward` | 0.35, 0.4 | 이동할 때 반대로 밀리는 거리(cm) |
| `MoveSwayRoll` | 1.5 | 좌우로 이동할 때의 기울기(도) |
| `MaxSwayRotation`, `MaxSwayLocation` | (2.5, 2.5, 4), (1, 0.8, 0.8) | sway의 최대 크기 |
| `SpringDampingRatio`, `SpringHalfLife` | 0.65, 0.09 | sway와 조준 반동이 돌아오는 느낌 |
| `bEnableAdsRecoilKick` | true | 조준 중의 시각적 반동을 켠다 |
| `KickBack`, `KickPitch` | 1.8, 1.2 | 한 발마다 뒤로 밀리는 거리(cm)와 올라가는 각도(도) |
| `KickYawRandom`, `KickRollRandom` | 0.35, 0.8 | 한 발마다의 무작위 좌우 회전과 기울기(도) |
| `ArmRecoilRotationScaleInAds`, `ArmRecoilLocationScaleInAds` | 0.1, 0.15 | 조준 중에 남기는 팔 반동의 비율 |

우클릭 입력과 관련된 `bEnableADS`, `bRightMouseOverridesAltFire`는 플레이 중에 고쳐도 무기를 다시 장착해야 입력에 반영된다.

## 6. DataTable로 옮기지 않은 것

| 값 | 이유 |
|---|---|
| ABP 노드 안의 설정(IK 본, 블렌드 시간 등) | C++가 아니라 `ABP_PlayerCharacter` 그래프에 있다 |
| 소켓, 슬롯, 본 이름(`LeftHand`, `hand_l`, `SwitchingSlot`) | 에셋의 구조와 맞춰야 하는 이름이라 조절하는 값이 아니다 |
| 카메라 흔들림과 보폭 | `UPlayerCameraComponent`의 값이다. 무기와 손은 여기서 나온 위상을 받아서 쓴다 |
| 투척 무기의 손 위치 | 이미 `DT_ThrowableWeapon`에 있다 |
| 손전등의 확대 자세(`RightHandSocketTransform_Zoom`) | 현재 애니메이션에 연결되어 있지 않고 값도 비어 있다 |
| 0으로 나누는 것을 막는 작은 수 등 | 계산의 안전을 위한 값이라 조절하면 안 된다 |

## 7. 파라미터를 새로 추가할 때

**공통 값:** `FPlayerAnimationData`에 `UPROPERTY`를 추가하고 코드에서 `AnimSettings.이름`으로 쓴다. 복사 코드는 필요 없다. 값의 범위를 벗어나면 크래시가 나는 값은 `Sanitize()`에서 제한한다.

**무기별 값:** 5장의 구조체에 추가하면 바로 쓸 수 있다. 새 구조체나 값을 `FWeaponData`에 추가했다면 `AWeapon::LoadWeaponAnimationData()`에 복사하는 줄도 추가한다.

저장된 테이블에 없는 새 항목은 C++ 기본값으로 채워진다.

**테스트:** `FPS.PlayerAnim`은 행 전체가 로드되는지, 플레이 중 수정이 적용되는지, 손전등과 총을 오갈 때 손 위치가 맞는지 확인한다.
