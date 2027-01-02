# ADS(정조준) 시스템 설명

우클릭으로 정조준(ADS)하는 기능의 구조와 튜닝 방법을 정리한 문서입니다.
새 시스템을 따로 만들지 않고 이미 있던 구조 위에 얹었습니다.

- 무기 Zoom 흐름: `AWeapon::ZoomIn/ZoomOut`, `bIsZoomIn`
- 오른손 최종 Transform: `UPlayerCharacterAnimInstance::ConvertedCurrentRecoil_Rot/Vec`
  - 손 소켓, Crouch, SpringDamper, 팔 반동이 모두 반영된 최종값입니다.
  - `ABP_PlayerCharacter > RightArmIK`의 **FABRIK** Effector로 들어갑니다.
- 카메라 FOV 스택: `UPlayerCameraComponent::RequestZoom/ReleaseZoom` (손전등 줌과 같은 API)
- 반동: `ZoomRecoil`, `ZoomSpread`, `ZoomCameraShakeClass`, `AddArmRecoil`

> **변경 이력 (2026-12-09)**
> 처음에는 legacy 변수 `HandTargetRelativeLocation/Rotation`에 ADS 결과를 썼습니다.
> 이 변수들은 실제로 쓰이지 않는다는 점을 확인하고, ADS 결과를 **`ConvertedCurrentRecoil_Rot/Vec`(FABRIK Effector)에 블렌드**하는 방식으로 바꿨습니다.
> legacy 함수 `SetTargetRightHandTransform()`은 원래 코드로 되돌렸습니다.
> 이어서 흔들림(Sway)을 ADS 목표 계산에서 분리했습니다. 이제 흔들림은 **최종 오른손 Transform에 적용되기 때문에 정조준이 아닐 때(지향사격)에도 작동합니다.**

---

## 1. 전체 흐름

```
[우클릭 Started]  AWeapon::OnAimInputStarted
        │  CanAim() : Idle / Firing / FullAutoFiring 상태이고 입력이 막혀 있지 않을 때만
        ▼
AWeapon::ZoomIn()
   ├─ bIsZoomIn = true            → 사격 코드가 ZoomRecoil / ZoomSpread / ZoomCameraShake를 사용 (기존 로직)
   ├─ Inventory->ZoomIn(true)     → AnimInstance::bIsZoomIn = true → AdsAlpha가 0 → 1로 증가
   ├─ RequestAdsCameraZoom()      → UPlayerCameraComponent::RequestZoom(AdsSettings.ZoomRequest)  (FOV)
   └─ 크로스헤어 위젯 숨김

[매 프레임]  UPlayerCharacterAnimInstance::NativeUpdateAnimation
   UpdateRightHandSocket          (기존) 손 소켓 / Crouch 소켓 보간
   UpdateSpringDamper_MLS         (기존) 이동 관성 스프링
   UpdateArmRecoil                (기존) 팔 반동
   ConvertRecoilValueFrame        (기존) → ConvertedCurrentRecoil_Rot/Vec  = 지향사격 최종 손 Transform
   ConvertSkillWeaponRecoilValueFrame (기존)
   UpdateAdsAim(DeltaTime)        (추가)
      ├─ AdsAlpha 보간 (0 = 지향사격, 1 = 정조준)
      ├─ UpdateAdsSway()          시점 회전 / 이동 입력 + 사격 킥 → 스프링 오프셋 (지향사격/정조준 공통)
      ├─ ApplyAdsToRightHand()    (AdsAlpha > 0일 때만)
      │     ├─ ComputeAdsHandTarget() : Aim 소켓이 화면 중앙 광선 위에 오는 hand_r Transform
      │     ├─ 기존 팔 반동 일부를 손 프레임에 적용
      │     └─ ConvertedCurrentRecoil_Rot/Vec = Blend(지향사격 결과, ADS 결과, AdsAlpha)
      └─ ApplySwayToRightHand()   (항상)
            └─ ConvertedCurrentRecoil_Rot/Vec에 스프링 오프셋 적용 (조준선 지점 피벗, 카메라 축 기준)

[ABP_PlayerCharacter > RightArmIK]  (변경 없음)
   FABRIK  Tip = hand_r, Root = upperarm_r,
           Effector Transform Space = Component Space,
           Effector Rotation Source = Copy Target Rotation
           Effector Location/Rotation ← ConvertedCurrentRecoil_Vec / ConvertedCurrentRecoil_Rot

[우클릭 Completed / Canceled]  AWeapon::OnAimInputReleased → ZoomOut()
   ├─ ReleaseZoom (FOV 복귀)
   ├─ Inventory->ZoomIn(false)    → AdsAlpha가 1 → 0으로 줄면서 지향사격 손 위치로 복귀
   └─ 크로스헤어 복구
```

AnimBP는 **수정할 필요가 없습니다.** FABRIK이 이미 `ConvertedCurrentRecoil_Rot/Vec`를 읽고 있기 때문에, C++에서 이 값에 ADS 결과를 섞어 넣으면 그대로 반영됩니다.

다음 상황에서는 ADS가 자동으로 풀립니다.
- 재장전: 기존 `StartReload` / `StartPumpActionReload`의 `ZoomOut` 호출
- 무기 교체: `Switching` 상태 진입
- 장착 해제: `Unequipped` 상태 진입
- UI 등으로 입력이 막힘: `OnGameplayItemInputBlockChanged`
- 풀 반환, 액터 제거: `OnDeactivateToPool`, `EndPlay`

홀드 모드에서 재장전이 끝나 `Idle`로 돌아왔을 때 우클릭을 계속 누르고 있으면 다시 ADS로 들어갑니다.

---

## 2. 우클릭 바인딩

`AWeapon::SetInputActionBinding`의 `<RightMouseAction>` 부분에서 결정합니다.

| 조건 | 결과 |
|---|---|
| `AdsSettings.bEnableADS = true` 그리고 `bRightMouseOverridesAltFire = true` (기본값) | 우클릭은 항상 ADS입니다. 데이터 테이블의 `RightMouseAction`(우클릭 사격)은 바인딩하지 않습니다. |
| `bEnableADS = true` 그리고 `bRightMouseOverridesAltFire = false` | `RightMouseAction == Zoom`일 때만 ADS를 바인딩합니다. 나머지 무기는 기존 우클릭 사격을 그대로 씁니다. |
| `bEnableADS = false` | 기존 동작과 완전히 같습니다. |

- 입력 액션은 무기 BP의 `RightZoomAction`을 씁니다. 비어 있으면 `DefaultAimInputAction`(`/Game/Inputs/InputActions/Weapon/IA_RightZoom`)을 불러옵니다.
  `IA_RightZoom`은 이미 `IMC_Weapons`에서 `RightMouseButton`에 매핑되어 있고 트리거가 없어서(Down) Started/Completed가 누름/뗌에 정확히 대응합니다.
- 무기에 조준경이 붙어 있으면 위 표와 관계없이 우클릭은 ADS입니다. 샷건처럼 우클릭 사격을 쓰는 무기도 조준경을 붙인 동안은 조준합니다. (2026-12-30)
- `bHoldToAim = false`이면 기존 `ZoomToggle`(누를 때마다 전환)을 그대로 사용합니다.

> **주의:** 현재 무기 BP(Rifle, Pistol, ShotGun, RocketLauncher, Flaregun)는 `RightZoomAction`이 비어 있고 `DT_Weapon`에 `Zoom` 액션도 없었습니다. 그래서 기본값으로 우클릭을 ADS가 가져가도록 했습니다. 우클릭 보조 사격을 유지해야 하는 무기는 해당 BP에서 `Weapon|ADS > Ads Settings > Right Mouse Overrides Alt Fire`를 끄면 됩니다.

---

## 3. 조준선 정렬 (화면 중앙)

`UPlayerCharacterAnimInstance::ComputeAdsHandTarget()`에서 계산합니다. 결과는 FABRIK과 같은 **ArmMesh Component Space의 hand_r Transform**입니다.

1. **HandInSight** = `hand_r`의 월드 Transform을 무기 `Aim` 소켓 기준으로 표현한 값입니다.
   무기가 손에 붙어 있어서 강체 관계이므로 변하지 않습니다. 따라서 FABRIK으로 되돌려 쓴 포즈가 다시 입력으로 돌아와도 결과가 흔들리지 않습니다.
2. **SightOnCenterRay** = 카메라 앞 `SightDistance`(cm) 지점, 즉 카메라 Forward 축 위의 한 점입니다. 회전은 카메라와 같습니다.
   카메라 Forward 축 위의 점은 FOV와 상관없이 항상 화면 중앙에 투영됩니다.
   그래서 FOV 줌이나 1인칭 렌더링(FirstPerson FOV/Scale)과 무관하게 조준선이 크로스헤어 위치, 즉 실제 탄이 나가는 `CalculateScreenCenterWorldPositionAndDirection`에 맞습니다.
   조준경이 붙어 있으면 `Aim` 소켓과 `SightDistance` 대신 조준경의 위치와 `EyeDistance`를 씁니다(`AWeapon::GetSightTransform`).
3. **ADS 손 목표** = `HandInSight * (SightOnCenterRay * Camera)`를 ArmMesh 컴포넌트 공간으로 바꾼 값입니다.
   흔들림과 ADS 킥은 여기에 넣지 않고, 블렌드가 끝난 최종 손에 `ApplySwayToRightHand`가 더합니다(5장).

### ConvertedCurrentRecoil에 블렌드 (`ApplyAdsToRightHand`)

```
AdsHand   = FTransform(CurrentRecoil_Rot * ArmRecoilRotationScaleInAds,
                       CurrentRecoil_Vec * ArmRecoilLocationScaleInAds) * ADS 손 목표
Rot       = Slerp(ConvertedCurrentRecoil_Rot, AdsHand.Rotation, AdsAlpha)
Vec       = Lerp (ConvertedCurrentRecoil_Vec, AdsHand.Location, AdsAlpha)
→ ConvertedCurrentRecoil_Rot / ConvertedCurrentRecoil_Vec 에 다시 기록
```

- `AdsAlpha = 0`(지향사격)일 때는 아무것도 바꾸지 않습니다. 기존 결과가 100% 그대로 유지됩니다.
- `AdsAlpha = 1`(정조준)일 때는 손이 조준 자세에 고정됩니다. 지향사격용 SpringDamper 흔들림과 Crouch 손 위치는 쓰지 않고, 흔들림은 5장의 스프링 오프셋만 남습니다.
- 진입/이탈 속도는 `AdsAlphaInterpSpeed`에 조준경의 `AimSpeedMultiplier`(4배율 0.85, 8배율 0.7)를 곱해 정합니다. AnimBP에 블렌드 노드를 추가할 필요가 없습니다.
- 계산에 쓰는 뼈는 `AdsHandBoneName`(기본 `hand_r`)으로, FABRIK의 Tip Bone과 같아야 합니다.

---

## 4. 카메라 FOV 줌

- `AdsSettings.ZoomRequest` (`FPlayerCameraZoomRequest`)
  - `TargetFOV` 60 (절대 FOV)
  - `BlendInSpeed` 14
  - `BlendOutSpeed` 12
  - `Priority` 20 (손전등 줌 10보다 높음)
- `UPlayerCameraComponent`는 이동 상태별 FOV 위에 **가산 오프셋**으로 줌을 적용합니다. 그래서 달리기/슬라이드 FOV 연출과 충돌하지 않습니다.
- 2배율 이상의 조준경은 렌즈 안만 확대하므로 FOV 줌을 요청하지 않습니다. 레드도트는 이 줌을 그대로 씁니다. [WeaponAttachment_System.md](WeaponAttachment_System.md) 7장
- 기존 `CamSetting_ZoomIn` / `StartCameraSettingChange` 경로는 업데이트 호출이 주석 처리되어 실제로는 동작하지 않던 코드라서 ADS에서는 더 이상 호출하지 않습니다. 함수 자체는 그대로 남겨 두었습니다.

---

## 5. 흔들림 (Sway)

계산은 `UPlayerCharacterAnimInstance::UpdateAdsSway()`, 적용은 `ApplySwayToRightHand()`에서 합니다. **지향사격과 정조준 모두에서 작동합니다.**

### 적용 방식 (`ApplySwayToRightHand`)

```
FinalHand = (ConvertedCurrentRecoil_Rot, ConvertedCurrentRecoil_Vec)   // 지향사격 결과 또는 ADS 블렌드 결과
Sight     = SightInHand * FinalHand                                   // 이 손일 때의 Aim 소켓 위치
Pivot     = (카메라 회전, Sight 위치)                                   // 조준선 지점 + 카메라 축
SwayHand  = FinalHand.GetRelativeTransform(Pivot) * SpringOffset * Pivot
→ ConvertedCurrentRecoil_Rot / Vec
```

- 피벗이 조준선 지점이고 축이 카메라 축이라서, 지향사격이든 정조준이든 Pitch/Yaw 흔들림이 화면에서 항상 위/아래, 좌/우로 보입니다.
- 정조준일 때는 결과가 이전 구현(ADS 목표 안에서 오프셋 적용)과 같습니다.
- 강도는 `SwayWeight = Lerp(HipSwayScale, 1, AdsAlpha)`입니다.
  - 지향사격(`AdsAlpha = 0`): `HipSwayScale`(기본 1.5배)
  - 정조준(`AdsAlpha = 1`): 1배
  - `bEnableHipSway = false`이면 지향사격 흔들림은 0이고, 정조준할 때만 흔들립니다.
- 지향사격에서는 기존 SpringDamper(이동 관성) 결과 위에 흔들림이 더해집니다.
- 스프링 오프셋에 호흡에 맞춘 작은 Pitch가 더해집니다(`DT_PlayerAnim`의 `BreathSway`). 자세한 내용은 [PlayerBreathing_Design.md](PlayerBreathing_Design.md) 6.3절에 있습니다.
- 사격 킥(`AddAdsRecoilKick`)은 정조준 중에만 들어갑니다. 지향사격 반동은 기존 팔 반동이 담당합니다.

### 입력별 동작

- **시점 입력**: `ControlRotation`의 프레임간 변화량(도/초)을 씁니다. 마우스 감도나 Y축 반전 설정과 상관없이 실제로 화면이 돈 방향을 기준으로 합니다.
  플레이어가 해당 축의 Look 입력을 넣고 있을 때만 반영하기 때문에, `AWeapon::ApplyRecoil`이 만드는 카메라 반동은 흔들림으로 잡히지 않습니다.
  - 오른쪽으로 돌면: 무기가 왼쪽으로 처지고(Yaw/Y) 살짝 기웁니다(Roll).
  - 위를 보면: 무기가 아래로 처집니다(Pitch/Z).
- **이동 입력**: `MovementInputVector`(X = 우, Y = 전)
  - 좌우 이동: 반대쪽으로 밀리면서(`MoveSwayLateral`) 이동 방향으로 기웁니다(`MoveSwayRoll`).
  - 전진: 무기가 살짝 뒤로 당겨집니다(`MoveSwayForward`).
- 목표값은 `MaxSwayRotation/Location`으로 제한한 뒤 `SwayWeight`를 곱합니다.
- 실제 오프셋은 기존 `SpringDamper_f`(감쇠비 + 반감기 방식 스프링)로 목표를 따라갑니다. 입력이 멈추면 목표가 0이 되어 **중앙으로 돌아옵니다**.
  - `SpringDampingRatio` 0.65: 1보다 작으면 살짝 지나쳤다가 돌아옵니다. 1이면 오버슈트가 없습니다.
  - `SpringHalfLife` 0.09초: 남은 거리의 절반을 따라잡는 데 걸리는 시간입니다.

---

## 6. 사격 반동과의 연동

ADS 중 한 발을 쏘면 다음이 함께 일어납니다.

| 구분 | 담당 | 내용 |
|---|---|---|
| 카메라 반동 (실제 조준점 이동) | `AWeapon::AddRecoilValue(&ZoomRecoil)` → `ApplyRecoil/RecoverRecoil` | 기존 로직 그대로입니다. `bIsZoomIn`이면 `ZoomRecoil`을 씁니다. |
| 탄 퍼짐 / 화면 흔들림 | `ZoomSpread`, `ZoomCameraShakeClass` | 기존 로직 그대로입니다. |
| ADS 킥 (조준선 기준) | `AnimInstance::AddArmRecoil` → `AddAdsRecoilKick` | 정조준 중이면 흔들림과 **같은 스프링**에 속도 충격을 줍니다. 무기가 뒤로 밀리고(`KickBack`) 총구가 들리며(`KickPitch`) 좌우/롤은 랜덤입니다. |
| 기존 팔 반동 (손 기준) | `CurrentRecoil_Rot/Vec` (`FArmRecoilParams`) | 지향사격과 **같은 손 프레임**(`ConvertRecoilValueFrame`과 같은 방식)으로 ADS 손 목표에 적용합니다. 비율은 `ArmRecoilRotationScaleInAds`(0.1)와 `ArmRecoilLocationScaleInAds`(0.15)입니다. |

- 킥 값은 "대략적인 최대 오프셋"(cm, 도) 단위로 적습니다. 코드에서 임계감쇠 스프링의 최고점 공식(`v0 = 오프셋 × e × y`)으로 속도로 바꿉니다.
- 반동과 흔들림이 같은 스프링을 쓰기 때문에, 연사 중에 시점을 움직여도 두 효과가 자연스럽게 더해지고 같은 방식으로 중앙에 복귀합니다.
- 팔 반동은 원래 손을 피벗으로 회전하는 값입니다. 정조준 중에는 이 회전이 조준선을 크게 흔들기 때문에 비율을 낮게 두었습니다. 무기마다 팔 반동 데이터가 다르니 실제로 쏴 보면서 조정해 주세요.
- 카메라는 반동으로 올라가고, 무기는 스프링이 화면 중앙으로 되돌립니다. 그래서 연사 후에도 조준선은 항상 크로스헤어 위치로 돌아옵니다.

---

## 7. 튜닝 가이드 (`DT_Weapon` → `AdsSettings`)

| 증상 | 조정 |
|---|---|
| 조준선이 화면 중앙보다 위/아래에 있음 | `Aim` 소켓 위치를 가늠자 높이에 맞추거나 `SightLocationOffset.Z`를 조정합니다. |
| 무기가 너무 가깝거나 잘려 보임(근접 클리핑) | `SightDistance`를 키웁니다 (기본 10cm). |
| 무기가 옆으로 돌아가 있음 | 소켓 X축이 총구 방향이 아니므로 `SightRotationOffset`으로 보정합니다. |
| 손이 조준 위치까지 닿지 않음(팔이 펴짐) | FABRIK 체인(`upperarm_r`~`hand_r`) 길이보다 목표가 멉니다. `SightDistance`를 줄이거나 ArmMesh 위치를 조정합니다. |
| 정조준 진입/이탈이 너무 빠름 / 느림 | `AdsAlphaInterpSpeed` |
| 줌 배율 | `ZoomRequest.TargetFOV`를 낮출수록 더 많이 확대됩니다. |
| 흔들림이 과함 / 부족함 | `LookSwayRotationScale`, `LookSwayLocationScale`, `MoveSway*`, `MaxSway*` |
| 지향사격 흔들림만 조절 | `HipSwayScale` (끄려면 `bEnableHipSway = false`) |
| 복귀가 너무 출렁임 | `SpringDampingRatio`를 1에 가깝게 올립니다. |
| 복귀가 느림 | `SpringHalfLife`를 줄입니다. |
| ADS 킥이 약함 / 강함 | `KickBack`, `KickPitch`, `KickYawRandom`, `KickRollRandom` |
| 정조준 중 팔 반동이 너무 큼 / 작음 | `ArmRecoilRotationScaleInAds`, `ArmRecoilLocationScaleInAds` (0이면 ADS 킥만 사용) |
| 카메라 반동 자체 | 기존 `ZoomRecoil` (데이터 테이블 `ZoomRecoil`) |

---

## 8. 변경 파일

| 파일 | 내용 |
|---|---|
| `Source/.../Public/Items/Weapons/WeaponAdsSettings.h` | **신규**. 무기별 ADS 설정 구조체 `FWeaponAdsSettings` (지향사격 흔들림 `bEnableHipSway`, `HipSwayScale` 포함) |
| `Public/Items/Weapons/Weapon.h` | `AdsSettings`, `DefaultAimInputAction`, `IsAiming/CanAim`, 입력/FOV 헬퍼 선언 |
| `Private/Items/Weapons/Weapon.cpp` | 우클릭 ADS 바인딩, 홀드/토글, FOV 요청·해제, 상태 전환 시 ADS 정리 |
| `Public/Animations/PlayerCharacterAnimInstance.h` | `AdsAlpha`, `AdsHandTargetTransform`, `AdsSwayRotation/Location`, `AdsHandBoneName`, 스프링 상태, ADS 함수 선언 |
| `Private/Animations/PlayerCharacterAnimInstance.cpp` | `UpdateAdsAim/UpdateAdsSway/AddAdsRecoilKick/ComputeAdsHandTarget/ApplyAdsToRightHand/ApplySwayToRightHand` 추가, `AddArmRecoil`에서 ADS 킥 호출. legacy `SetTargetRightHandTransform`은 원래 코드 그대로입니다. |
| `ABP_PlayerCharacter` | `RightArmIK`의 마지막 FABRIK 두 개: 정밀도 0.01, 최대 반복 50. 조준점이 중앙에서 벗어나는 오차를 줄입니다. (2026-12-30) |

> 인코딩 참고: `Weapon.h`와 `PlayerCharacterAnimInstance.cpp`는 원래 CP949(EUC-KR) 인코딩이라서 기존 인코딩을 그대로 유지한 채 수정했습니다. 새로 추가한 코드 주석은 영어입니다.

## 9. 아직 하지 않은 것 (필요하면 후속 작업)

- ADS 중 이동 속도 감소
- 달리기/슬라이드 시작 시 ADS 자동 해제
- 숨쉬기(Idle) 흔들림
- (완료) 마우스 감도 배율: 설정 시스템, 스코프 조준경: 2026-12-30
