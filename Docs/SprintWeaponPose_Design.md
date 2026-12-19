# 무기 든 스프린트 자세/모션: 절차적 구현 설계

> 상태: **구현 완료 (A안), 에디터 튜닝 필요.** 빌드 성공 확인.
> 작성일: 2026-12-10

## 구현 요약 (2026-12-10)

- 신규 `Public/Items/Weapons/WeaponSprintSettings.h` (`FWeaponSprintSettings`), `AWeapon::SprintSettings` (`DT_Weapon`의 `SprintSettings`에서 설정)
- `UPlayerCharacterAnimInstance::UpdateSprintPose`를 `ConvertSkillWeaponRecoilValueFrame` 다음, `UpdateAdsAim` 앞에서 호출
- 손전등은 AnimInstance의 `FlashlightSprintSettings`를 사용 (`DT_PlayerAnim`에서 수정)
- 사격 처리: **A안.** 무기 상태가 Idle/None이 아니면 자세를 `ExitHalfLife`로 풀고, 그 뒤 `FireRecoverDelay`(기본 0.35초) 동안 다시 들어가지 않음. 달리기 속도는 그대로.
- 이탈은 항상 임계 감쇠(오버슈트 없음), 진입만 `AlphaDampingRatio`로 살짝 넘침.
- 디버그용 BP 읽기 전용 값: `SprintAlpha`, `SprintCycleWeight`, `SprintPhase`
- 축 규약: 카메라 축 기준. X 앞, Y 오른쪽, Z 위. 기본 `PoseRotation`은 (Pitch -20, Yaw -25, Roll -30)으로 "총구 아래, 왼쪽"을 의도했지만 Roll 부호는 실제 화면에서 확인 후 뒤집어야 할 수 있습니다.
- **카메라 흔들림 동기화 (2026-12-10 추가):** 아래 "7. 카메라 스프린트 보브" 참고. 보폭(`StrideLength`)은 무기 설정에서 빠지고 카메라 컴포넌트(`SprintStrideLength`)로 옮겨졌습니다.
- 아래 본문은 설계 당시 내용이며, 기본값 일부는 위 내용이 우선합니다.

---

## 0. 결론: 가능합니다

현재 오른손 파이프라인 안에서 코드만으로 스프린트 자세와 모션을 만들 수 있습니다. 근거는 다음과 같습니다.

| 확인한 사실 | 의미 |
|---|---|
| `ConvertedCurrentRecoil_Rot/Vec`가 `RightArmIK`(FABRIK, Tip `hand_r`, Root `upperarm_r`, Component Space)의 최종 Effector | 이 값만 바꾸면 오른팔 전체 자세가 바뀝니다. ADS도 같은 방식으로 이미 동작 중입니다. |
| 무기는 `hand_r`에 붙어 있음 | 손을 움직이면 무기가 그대로 따라옵니다. |
| 왼손은 `LeftHandIK`(TwoBoneIK)가 `TargetLeftHandSocketTransform`(무기의 `LeftHand` 소켓)을 따라감 | 왼손도 자동으로 무기를 잡은 채 따라옵니다. |
| 발사체는 카메라 위치에서 생성 (`Weapon.cpp` `ProjectileStartLocation = Cam->GetComponentLocation()`) | 손/총구 자세를 바꿔도 탄도에는 영향이 없습니다. |
| `bIsRunning`, `Velocity`, `MovementState`가 이미 AnimInstance에 들어와 있음 | 입력 데이터를 새로 연결할 필요가 없습니다. |
| `UpdateSpringDamper_Relative`는 "소켓이 액터 기준으로 움직이면 손은 원래 자리에 남는다" 구조 | 자세 전환 시 관성(지연과 오버슈트)이 공짜로 붙습니다. |

### 한계 (절차적 방식으로는 어려운 것)

1. **왼손을 무기에서 떼는 자세** (한 손으로 총을 들고 다른 팔을 흔드는 달리기). 이 파이프라인은 오른손만 다룹니다. 왼팔은 무기 소켓에 IK로 묶여 있으므로 별도 애니메이션이나 왼팔용 절차 로직이 필요합니다. 이번 설계 범위에서 제외합니다.
2. **팔꿈치 방향 제어.** FABRIK에는 Pole(Joint Target)이 없습니다. 손을 많이 내리거나 크게 비틀면 팔꿈치가 튀거나 뒤집힐 수 있습니다. 오프셋을 적당한 범위로 제한해서 피하고, 그래도 문제가 되면 `RightArmIK`를 Joint Target이 있는 TwoBoneIK로 바꾸는 것을 대안으로 둡니다 (BP 수정 필요).
3. **어깨/쇄골 움직임.** FABRIK Root가 `upperarm_r`라 쇄골은 움직이지 않습니다. 화면에 어깨가 거의 안 보이는 1인칭이라 큰 문제는 아닐 것으로 봅니다.

즉 "무기를 비스듬히 낮춰 든 Low-ready 자세 + 발걸음에 맞춘 8자 흔들림 + 진입/이탈 관성"은 충분히 가능하고, "팔을 크게 흔드는 한 손 달리기"는 이 방식의 범위 밖입니다.

---

## 1. 목표 동작

- **자세:** 스프린트 중 무기를 아래쪽과 안쪽으로 내리고, 총구를 왼쪽 아래로 기울입니다 (Roll + Yaw + Pitch). 무기별로 값이 다릅니다.
- **모션:** 발걸음 주기에 맞춰 손이 8자로 흔들립니다. 상하는 걸음마다(2배 주기), 좌우와 Roll은 두 걸음마다(1배 주기) 움직입니다.
- **전환:** 스프린트 진입 시 살짝 늦게 따라오다 약간 넘치고, 이탈 시 빠르게 사격 자세로 돌아옵니다.
- **우선순위:** ADS가 스프린트보다 우선합니다. 사격, 재장전, 무기 교체 중에는 스프린트 자세를 풀어줍니다.

---

## 2. 파이프라인 안에서의 위치

```
NativeUpdateAnimation
   UpdateRightHandSocket          (기존) 손 소켓 / Crouch 소켓 보간
   UpdateSpringDamper_Relative    (기존) 이동 관성
   UpdateArmRecoil                (기존)
   ConvertRecoilValueFrame        (기존) → ConvertedCurrentRecoil_Rot/Vec = 지향사격 최종 손
   ConvertSkillWeaponRecoilValueFrame (기존)
   UpdateSprintPose(DeltaTime)    (추가)  ← 여기
      ├─ UpdateSprintAlpha()      목표 0/1 → 스프링으로 SprintAlpha (약간의 오버슈트)
      ├─ UpdateSprintCycle()      이동 거리로 위상 φ 누적
      └─ ApplySprintToRightHand() 피벗 기준 [정적 자세 오프셋 + 사이클 오프셋] × SprintAlpha
   UpdateAdsAim(DeltaTime)        (기존) ADS 블렌드 → 흔들림
```

**ADS보다 앞에 두는 이유:** `ApplyAdsToRightHand`는 "현재 최종 손"에서 "조준 자세"로 `AdsAlpha`만큼 블렌드합니다. 스프린트를 먼저 적용하면, 달리다 우클릭했을 때 스프린트 자세에서 조준 자세로 자연스럽게 넘어갑니다. 여기에 `SprintAlpha`의 목표를 `AdsAlpha`가 올라갈 때 0으로 내리면 두 효과가 겹치지 않습니다.

**흔들림(Sway)보다 앞에 두는 이유:** `ApplySwayToRightHand`는 조준선 지점을 피벗으로 최종 손에 스프링 오프셋을 더합니다. 스프린트 자세 위에서도 시점 회전에 따른 흔들림이 그대로 살아 있게 됩니다.

---

## 3. 세부 설계

### 3.1 SprintAlpha (자세 블렌드 가중치)

목표값:

```
bWantSprintPose =
      bIsRunning
   && MovementState == EMS_Move            // 벽달리기, 슬라이드, 공중 제외 (공중은 아래 옵션)
   && 수평 속도 > SprintMinSpeed
   && !bIsZoomIn
   && 무기 상태 == Idle                    // Firing / FullAutoFiring / Reload / Equip 중이면 해제
   && 손전등 사용 중 아님 (또는 손전등 전용 값 사용, 결정 필요)

TargetAlpha = bWantSprintPose ? 1 : 0
```

보간은 `FInterpTo`가 아니라 기존 `SpringDamper_f`를 씁니다. `DampingRatio` 0.6~0.8 정도로 두면 진입 시 살짝 넘쳤다가 자리 잡는 "무게감"이 생깁니다. 진입과 이탈의 HalfLife를 따로 둡니다 (진입은 느리게, 이탈은 빠르게). 표시에 쓰는 값은 `[−0.1, 1.1]` 정도로 클램프합니다.

공중(점프) 처리 옵션: 스프린트 중 점프하면 목표를 바로 0으로 내리지 않고 `AirborneHoldTime` 동안 유지합니다. 착지 후 계속 달리면 자세가 끊기지 않습니다.

### 3.2 사이클 위상 (발걸음 동기화)

시간이 아니라 **이동 거리**로 위상을 진행합니다. 속도가 줄면 흔들림도 자연스럽게 느려지고, 발소리와 박자가 맞습니다.

```
HorizontalSpeed = Velocity.Size2D()
Phase += 2π * HorizontalSpeed * DeltaTime / StrideLength   // StrideLength = 두 걸음(좌+우) 거리, 예: 220cm
Phase = FMod(Phase, 2π)
SpeedWeight = Clamp(HorizontalSpeed / RunSpeed, 0, 1)
CycleWeight = SprintAlpha * SpeedWeight
```

`RunSpeed`는 `UPlayerMovementComponent::GetRunSpeed()`(기본 1000)를 씁니다.
스프린트가 끝나면 위상은 그대로 두고 `CycleWeight`만 0으로 줄어듭니다. 다시 달릴 때 위상이 튀지 않습니다.

### 3.3 오프셋 계산

피벗 프레임은 ArmMesh Component Space 축 + 피벗 위치(손 위치 + `PivotOffset`, 대략 무기 무게중심)입니다. 손목이 아니라 무기 중심 기준으로 돌려야 총구가 과하게 휘두르지 않습니다. 적용 방식은 `ApplySwayToRightHand`와 같습니다.

```
// 정적 자세 (SprintAlpha)
PoseOffset = FTransform(PoseRotation * SprintAlpha, PoseLocation * SprintAlpha)
   // 회전은 Slerp(Identity, PoseRotation, SprintAlpha), 위치는 선형

// 사이클 (CycleWeight)
s1 = sin(Phase),  c2 = cos(2 * Phase)
CycleLocation = ( 0,
                  BobLateral  * s1,              // 좌우: 두 걸음에 한 번
                  BobVertical * (−c2) )          // 상하: 걸음마다, 발 디딜 때 아래로
CycleRotation = ( Pitch = BobPitch * (−c2),
                  Yaw   = BobYaw   * s1,
                  Roll  = BobRoll  * s1 )
CycleOffset = FTransform(CycleRotation * CycleWeight, CycleLocation * CycleWeight)

// 적용
Pivot      = FTransform(Identity, FinalHand.Location + FinalHand.Rotation * PivotOffset)
FinalHand' = FinalHand.GetRelativeTransform(Pivot) * PoseOffset * CycleOffset * Pivot
ConvertedCurrentRecoil_Rot/Vec = FinalHand'
```

추가 옵션: 사이클 파형을 사인 대신 `UCurveFloat` 두 개(상하, 좌우)로 받을 수 있게 하면, 발이 땅에 닿는 순간을 더 날카롭게 만드는 등 아티스트가 직접 다듬을 수 있습니다. 1차 구현은 사인으로 하고 커브는 선택 사항으로 둡니다.

### 3.4 관성

- 정적 자세 전환은 SprintAlpha 스프링이 담당합니다.
- 달리는 동안 가속/감속에 따른 관성은 기존 `UpdateSpringDamper_Relative`가 이미 처리합니다 (액터 속도 변화가 손 속도에 들어감). 새로 만들 필요가 없습니다.
- 정적 자세를 `UpdateRightHandSocket`의 소켓 목표로 넣는 방식(대안 B)도 가능합니다. 이 경우 Relative 스프링이 자세 전환까지 관성으로 처리해 줍니다. 다만 회전은 스프링을 타지 않고 `RInterpTo(10)`만 거치며, 사이클 모션은 결국 별도로 더해야 하므로 기본안은 위의 후처리 방식(대안 A)으로 합니다.

### 3.5 사격/ADS와의 관계 (결정 필요)

현재 코드는 달리는 중에도 사격을 막지 않습니다. 발사체가 카메라에서 나가므로 자세가 틀어져도 명중에는 문제가 없지만, 화면상으로는 낮춘 총에서 탄이 나가는 것처럼 보일 수 있습니다. 선택지는 다음과 같습니다.

- **A안 (권장): 사격 입력 시 자세만 빠르게 해제.** 스프린트(이동 속도)는 유지하고, 무기 상태가 Firing이 되면 SprintAlpha 목표가 0이 되어 `ExitHalfLife`(예: 0.06초)로 빠르게 사격 자세로 돌아옵니다. 게임플레이 변화가 없습니다.
- **B안: Sprint-to-Fire 지연.** `SprintAlpha > SprintFireBlockAlpha`(예: 0.3)인 동안 사격을 막습니다. 밀리터리 슈터식 무게감이 생기지만 Weapon 쪽 수정이 필요하고 게임 감각이 바뀝니다.
- **C안: 사격 시 스프린트 자체를 끊음.** MovementComponent 수정 필요. 이동 속도까지 바뀝니다.

ADS는 이미 `CanAim()`에서 달리기를 막지 않으므로, 우클릭 시 SprintAlpha 목표를 0으로 내리는 것만으로 충분합니다. 우클릭 시 스프린트를 끊을지는 별도 결정입니다.

### 3.6 데이터 (무기별 설정)

ADS와 같은 패턴으로 무기에 설정 구조체를 둡니다.

`Public/Items/Weapons/WeaponSprintSettings.h` (신규)

```cpp
USTRUCT(BlueprintType)
struct FWeaponSprintSettings
{
    bool     bEnableSprintPose = true;

    // 정적 자세 (피벗 프레임 기준)
    FVector  PivotOffset       = (손 기준 무기 무게중심, 예: 15, 0, 5);
    FVector  PoseLocation      = (예: -4, -6, -8);    // 안쪽, 아래쪽
    FRotator PoseRotation      = (예: P -20, Y 25, R -35);

    // 전환 스프링
    float EnterHalfLife = 0.18f;
    float ExitHalfLife  = 0.06f;
    float AlphaDampingRatio = 0.7f;
    float SprintMinSpeed = 300.f;
    float AirborneHoldTime = 0.3f;

    // 사이클
    float StrideLength = 220.f;
    float BobVertical = 1.2f,  BobLateral = 1.5f;      // cm
    float BobPitch = 2.f, BobYaw = 2.5f, BobRoll = 4.f; // deg

    // 선택: 커브 파형
    TObjectPtr<UCurveFloat> VerticalCurve, LateralCurve;
};
```

`AWeapon`에 `FWeaponSprintSettings SprintSettings` + `GetSprintSettings()`를 추가합니다. 손전등은 AnimInstance에 기본 설정 하나를 두고 그것을 쓰는 방식을 제안합니다.

### 3.7 AnimInstance 추가 멤버 (예정)

```cpp
// 상태
float SprintAlpha, SprintAlphaVelocity;     // BlueprintReadOnly, 디버그용
float SprintPhase;
float SprintAirborneTimer;

// 함수
void UpdateSprintPose(float DeltaTime);
void UpdateSprintAlpha(float DeltaTime, const FWeaponSprintSettings&);
void UpdateSprintCycle(float DeltaTime, const FWeaponSprintSettings&);
void ApplySprintToRightHand(const FWeaponSprintSettings&);
void ResetSprintPose();                     // 무기 교체, 사망 시
```

무기 조회는 `GetAdsWeapon()`을 재사용합니다.

---

## 4. 변경 파일 (예정)

| 파일 | 변경 | 인코딩 주의 |
|---|---|---|
| `Public/Items/Weapons/WeaponSprintSettings.h` | 신규 | UTF-8 |
| `Public/Items/Weapons/Weapon.h` | `SprintSettings` 멤버, getter | **CP949** |
| `Public/Animations/PlayerCharacterAnimInstance.h` | 상태/함수 선언 | 확인 후 보존 |
| `Private/Animations/PlayerCharacterAnimInstance.cpp` | `UpdateSprintPose` 호출 추가, 구현 | **CP949** |
| (B안 선택 시) `Private/Items/Weapons/Weapon.cpp` | 사격 가능 조건에 SprintAlpha 반영 | UTF-8 + CP949 혼재 |

**BP 수정은 필요 없습니다.** 결과가 기존 `ConvertedCurrentRecoil_Rot/Vec`에 들어가기 때문입니다. 다만 ABP에 `Is Running` 핀이 이미 있으므로, 달리기용 애니메이션 포즈가 따로 재생되고 있다면 그것과 겹치지 않는지 에디터에서 확인이 필요합니다.

---

## 5. 튜닝 순서 (구현 후)

1. `bEnableSprintPose`만 켜고 사이클 진폭을 0으로 둔 채 `PivotOffset` → `PoseRotation` → `PoseLocation` 순으로 정적 자세를 잡습니다. 이 단계에서 팔꿈치가 튀는지 확인합니다.
2. Enter/Exit HalfLife와 DampingRatio로 전환 느낌을 잡습니다.
3. `StrideLength`를 발소리 간격에 맞춥니다 (상하 흔들림 2회 = 발소리 2회).
4. 진폭을 올립니다. 기존 `RunCameraShake`와 합쳐 너무 과하지 않은지 봅니다.
5. 사격 입력으로 이탈 속도를 확인합니다.

## 6. 리스크

- **FABRIK 팔꿈치 튐:** 큰 Roll/Pitch에서 가능성이 있습니다. 오프셋 제한으로 대응하고, 안 되면 TwoBoneIK + Joint Target으로 교체합니다.
- **카메라 셰이크와 이중 흔들림:** `RunCameraShake` 진폭을 함께 낮출 수 있습니다.
- **Relative 스프링과 상호작용:** 사이클은 스프링 이후에 더하므로 스프링 상태에 피드백되지 않습니다. 진동 누적 문제는 없습니다.

---

## 7. 카메라 스프린트 보브 (무기 사이클과 동기화)

### 구조

```
UPlayerCameraComponent::UpdateSprintBob()     ← 프레임당 한 번만 실행 (GFrameCounter로 보호)
   ├─ SprintStridePhase += 수평속도 × dt / SprintStrideLength   (이동 거리 기반 위상, 단일 소스)
   ├─ SprintBobWeight  : 달리기 + 지면 + 최소 속도일 때 1로 보간
   ├─ 줌(ADS/손전등) 중에는 SprintBobZoomScale(0.25)로 축소, 속도 비율로도 스케일
   └─ SprintBobOffset  : 카메라 로컬 Additive Offset (Step = 발 디딤마다, Stride = 좌/우)

카메라 틱  ApplyExternalCameraOffset : AddAdditiveOffset(SprintBobOffset * 외부 오프셋, FOV)
애님 업데이트
   UpdateSprintCycle         : SprintPhase = CameraComp->GetSprintStridePhase()   (같은 프레임, 같은 값)
   ApplySprintToRightHand    : 무기 자체 사이클은 HandPhaseLag만큼 늦게 (관성)
   UpdateAdsAim              : (기존)
   ApplyCameraBobToRightHand : 카메라 보브와 같은 변환을 카메라 공간에서 손에 적용 (CameraBobFollow)
```

- 카메라 컨트롤 로테이션과 카메라 컴포넌트 Transform은 건드리지 않습니다. 시야(View)만 흔들리므로 조준 방향(탄도)은 그대로입니다. 대신 화면 중앙과 실제 탄착점이 보브 각도(기본 최대 약 0.8도)만큼 순간적으로 어긋날 수 있어서, 회전 진폭은 작게 유지하는 것이 좋습니다.
- 팔 메시는 카메라 컴포넌트에 붙어 있고 Additive Offset은 시야에만 적용됩니다. 그래서 그대로 두면 무기가 화면에서 반대로 움직여 보입니다. `ApplyCameraBobToRightHand`가 같은 오프셋을 손에 적용해서 무기가 시야를 따라오게 합니다. ADS 이후에 적용하므로 정조준 중에도 조준선이 화면 중앙에 유지됩니다.
- 화면에서 보이는 무기 움직임 = 무기 자체 사이클(`BobLocation/BobRotation`, `HandPhaseLag`만큼 지연) + 스프린트 자세. 카메라와 같은 박자로 움직이되 살짝 늦게 따라와서 무게감이 생깁니다.
- `bSprintBobReplacesRunShake`(기본 true)이면 달리는 동안 `RunCameraShake`를 재생하지 않습니다. 박자가 다른 두 흔들림이 겹치지 않게 하기 위해서입니다. 기존 셰이크의 노이즈 느낌을 살리고 싶으면 끄고 `RunCameraShake`의 진폭을 낮추면 됩니다.
- 하강/사망 상태와 텔레포트 같은 불연속 이벤트에서는 보브가 즉시 초기화됩니다. 위상은 유지되므로 다시 달릴 때 튀지 않습니다.

### 파형 (기본값, 카메라 로컬 축 X 앞 / Y 오른쪽 / Z 위)

| 성분 | 주기 | 기본 진폭 | 발 디딤 순간 |
|---|---|---|---|
| Z 상하 | 걸음마다 | 1.0 cm | 아래로 |
| X 앞뒤 | 걸음마다 | 0.3 cm | 뒤로 |
| Pitch | 걸음마다 | 0.5° | 고개 숙임 |
| Y 좌우 | 두 걸음 | 0.8 cm | 디딘 발 쪽 |
| Yaw | 두 걸음 | 0.3° | |
| Roll | 두 걸음 | 0.8° | 디딘 발 쪽으로 기울임 |

`SprintBobStepCurve / SprintBobStrideCurve`(UCurveFloat, 시간 0..1, 값 -1..1)를 넣으면 사인 대신 커브를 씁니다. 발 디딤을 더 날카롭게 만들 때 유용합니다.

### 설정 위치

- 카메라: 플레이어 캐릭터 BP의 `CameraMovement Component` 디테일 → `Camera|Sprint Bob`
- 무기: `DT_Weapon`의 `SprintSettings` → `HandPhaseLag`, `CameraBobFollow`, `BobLocation/BobRotation`

### 튜닝 순서

1. `SprintStrideLength`를 발소리 간격에 맞춥니다 (상하 흔들림 1회 = 발소리 1회). 디딤 시점이 어긋나면 `SprintStridePhaseOffset`으로 맞춥니다.
2. 카메라 진폭을 먼저 잡고, 그 다음 무기 `BobLocation/BobRotation`을 화면 기준으로 조정합니다.
3. `HandPhaseLag` 0.02~0.08 사이에서 무기가 따라오는 느낌을 조정합니다.

---

## 8. 걷기 / 앉아 걷기 확장 (2026-12-10)

스프린트와 같은 구조를 걷기와 앉아 걷기에도 적용했습니다. 세 걸음 방식이 **하나의 위상과 하나의 오프셋 경로**를 공유합니다.

### 카메라 (`UPlayerCameraComponent`)

- `UpdateSprintBob` → `UpdateLocomotionBob`. 걸음 방식은 지면 + 앉기 → Crouch, 지면 + 달리기 → Sprint, 그 외 지면 → Walk 순서로 판정합니다. 목표 걸음 방식의 가중치만 1로 올라가고 나머지는 내려가므로 전환 시 자연스럽게 교차 블렌드됩니다.
- 걸음 방식별 가중치 = 블렌드 가중치 × (현재 속도 / 해당 걸음 방식 기준 속도). 기준 속도는 `WalkSpeed`, `CrouchSpeed`(새 getter `GetCrouchSpeed`), `RunSpeed`입니다.
- 위상 진행에 쓰는 보폭은 현재 가중치로 블렌드한 값입니다. 걸음 박자는 부드럽게 바뀌고 위상 자체는 튀지 않습니다.
- 설정: `Camera|Gait Bob` → `WalkBob`, `CrouchBob` (`FPlayerGaitBobSettings`, 신규 `PlayerGaitBobSettings.h`). 스프린트는 기존 `Camera|Sprint Bob` 값을 그대로 씁니다 (이미 조정한 값 유지).
- `bGaitBobReplacesMoveShakes`(기본 true)이면 걷는 동안 `WalkCameraShake`, 앉아 걷는 동안 `CrouchMoveCameraShake`를 재생하지 않습니다. 정지 상태의 `IdleCameraShake`, `CrouchIdleCameraShake`는 그대로 재생됩니다.
- `SprintStridePhaseOffset`(디딤 시점 보정)과 `SprintBobZoomScale`(줌 중 축소)은 모든 걸음 방식에 공통으로 적용됩니다.
- **기본값 변경:** `SprintStrideLength` 220 → 600. 기존 값은 1000 cm/s에서 초당 약 9걸음이라 너무 빨랐습니다. BP에서 이미 값을 바꿨다면 그 값이 그대로 유지됩니다.

| 걸음 방식 | 보폭 기본값 | 기준 속도 | 초당 걸음 수 |
|---|---|---|---|
| Walk | 480 | 600 | 약 2.5 |
| Crouch | 360 | 400 | 약 2.2 |
| Sprint | 600 | 1000 | 약 3.3 |

### 무기 (`UPlayerCharacterAnimInstance`)

- `DT_Weapon` → `WalkMotion`, `CrouchMotion` (`FWeaponGaitMotionSettings`). 손전등은 `DT_PlayerAnim`의 `FlashlightWalkMotion`, `FlashlightCrouchMotion`을 씁니다.
- 가중치는 카메라와 **같은 값**을 그대로 받습니다 (`GetGaitMotionWeights`). 그래서 카메라와 무기가 같이 켜지고 같이 꺼집니다.
- `ApplySprintToRightHand`가 스프린트 자세, 스프린트 사이클, 걷기 사이클, 앉아 걷기 사이클을 모두 더한 뒤 피벗(`SprintSettings.PivotOffset`) 기준으로 한 번만 적용합니다.
- 사격, 재장전, 교체 중에는 걷기/앉아 걷기 모션을 `FiringMotionScale`(기본 0.4)로 줄입니다. 스프린트처럼 완전히 풀지는 않습니다.
- 앉기 기본 자세는 기존 `RightHandSocketTransform_Crouch`가 담당하고, `PoseLocation/PoseRotation`은 그 위에 더해지는 값입니다 (기본 0).
- 정조준 중에는 기존과 같습니다. 무기 자체 모션은 ADS 블렌드에 덮이고, 카메라 보브(줌 축소 적용)만 `CameraBobFollow`로 따라갑니다.

### 튜닝 순서

1. 각 걸음 방식의 `StrideLength`를 발소리 간격에 맞춥니다.
2. 카메라 `WalkBob`/`CrouchBob` 진폭을 먼저 잡고, 무기 `WalkMotion`/`CrouchMotion` 진폭을 화면 기준으로 맞춥니다.
3. 디버그용으로 ABP에서 `WalkMotionWeight`, `CrouchMotionWeight`, `SprintPhase`를 볼 수 있습니다.
