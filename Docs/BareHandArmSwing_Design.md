# 맨손 걷기/달리기 팔 흔들기: 절차적 구현

> 상태: **C++ 구현 완료. ABP 연결 전이라 아직 화면에는 나오지 않습니다 (6절).**
> 작성일: 2026-12-13 / 구현: 2026-12-13
> 확인 방법: C++ 코드, `ABP_PlayerCharacter` 그래프(T3D로 내보내 노드와 연결 확인), `BP_PlayerCharacter` 컴포넌트 값, 애니메이션 본 좌표, UE 5.7 엔진 소스.

## 구현 요약

- `IsBareHanded()`로 빈손을 판정하고, `UpdateBareHandSwing()`이 매 프레임 양손과 팔꿈치 위치를 계산합니다.
- 조정 값은 `DT_PlayerAnim`의 `BareHandSettings`에 있습니다. [PlayerAnimation_DataTable.md](PlayerAnimation_DataTable.md) 참고.
- 결정 사항은 권장안대로 적용했습니다 (9절).
- 손전등만 들었을 때의 빈 왼손도 같은 동작을 씁니다 (2026-12-20). [Flashlight_LeftHand.md](Flashlight_LeftHand.md) 참고.

| 확인 | 결과 |
|---|---|
| 에디터 빌드 | 성공 |
| 자동화 테스트 `FPS.BareHand.ArmPose` (좌우 교차와 대칭, 팔 길이 범위, 위상 이음매, 대기 자세) | 통과 |
| 기존 `FPS.Inventory` 테스트 19개 | 모두 통과 |
| ABP 클래스 디폴트에 새 설정이 초기값으로 들어감 | 확인 |
| PIE에서 실제 화면, 몽타주 정리 동작 | **미확인** |

**ABP 연결 전에도 달라지는 점:** 손전등을 버리거나 마지막 투척 무기를 쓴 뒤, 해제 동작의 끝 자세가 더는 유지되지 않습니다. 연결 전까지는 1.2절의 기존 빈손 자세로 돌아갑니다.

## 0. 결론: 가능합니다 (단, ABP 작업이 한 번 필요합니다)

왼손과 오른손의 위치를 코드로 계산해서 팔을 교차로 흔들 수 있습니다. 발걸음 위상, 걸음걸이별 가중치, 카메라 흔들림 추종, 스프링은 이미 있는 것을 그대로 씁니다.

다만 **C++만으로는 끝나지 않습니다.** 현재 ABP에는 맨손일 때 왼손을 움직이는 경로가 없기 때문입니다.

| 필요한 작업 | 담당 | 규모 |
|---|---|---|
| 맨손 판정, 양손 궤적 계산, 블렌딩 (C++) | 코드 | **완료** |
| ABP 최종 출력 앞에 "맨손 레이어" 추가 | 에디터 | 남음. 노드 약 7개, 한 곳 |
| 맨손 기본 포즈 1개 리타게팅 | 에디터 | 남음. 애니메이션 1개 |

### 한계

1. **걸을 때는 손이 화면 아래쪽에 잠깐만 보입니다.** 실제 사람처럼 흔들면 손이 화면 밖에 있습니다. 그래서 기본값은 앞으로 나온 손이 화면 아래 끝에 걸리도록 실제보다 높게 잡았습니다 (5.3절).
2. **팔은 카메라에 붙어 있습니다** (`ArmMesh`의 부모가 `Camera`). 아래를 내려다봐도 늘어뜨린 팔이 보이지 않고, 화면 속 궤적은 시선 방향과 무관하게 같습니다.
3. **어깨와 상체는 움직이지 않습니다.** 1인칭에서는 크게 드러나지 않을 것으로 봅니다.
4. **손가락은 기본 포즈로 고정됩니다.**

---

## 1. 현재 맨손 상태에서 일어나는 일

### 1.1 ABP 흐름

```
Base Locomotion (AS_Idle_b / AM_Walk / AS_Player_Run3 / AS_Idle_a) → 캐시 "BaseLocomotion"
  → RightArmIK 상태머신 (FABRIK, Tip hand_r, Root upperarm_r) ← ConvertedCurrentRecoil_Rot/Vec → 캐시 "RightArmIK"
     → Firing 상태머신
          NoWeaponIdle (bHasWeapon == false): "RightArmIK" 캐시를 그대로 출력
          Idle / Firing / Aiming / Reloading (bHasWeapon == true): 왼손 FABRIK ← TargetLeftHandSocketTransform (월드)
     → Slot "ThrowingSlot" → Slot "SwitchingSlot" → 최종 출력
```

> 정정: 예전 문서(`SprintWeaponPose_Design.md`)는 왼손이 TwoBoneIK라고 적었습니다. 실제로 연결된 노드는 **FABRIK**(Tip `hand_l`, Root `clavicle_l`, World Space)이고, 확인한 Idle 상태의 TwoBoneIK는 연결이 끊긴 채 남아 있습니다.

### 1.2 그대로 쓸 수 없는 이유

| 확인한 사실 | 결과 |
|---|---|
| 총을 한 번도 들지 않았으면 `RightHandSocketTransform`이 Identity (ABP 기본값에서도 확인) | 오른손 IK 목표가 ArmMesh 원점, 즉 카메라 약 168cm 아래입니다. 오른팔이 아래로 뻗은 상태가 됩니다. |
| `NoWeaponIdle`에 왼손 IK가 없음 | 왼팔은 총을 받치는 기본 애니메이션 자세로 남습니다. |
| `bHasWeapon`은 총을 **가지고만 있어도** true | 총은 있지만 손이 빈 상태에서는 왼손이 들지 않은 총의 소켓을 따라갑니다. 맨손 판정으로 쓸 수 없습니다. |
| `GetAdsWeapon()`도 마지막 총을 반환 | 기존 걷기/달리기 손 모션이 빈손에도 적용됩니다. 맨손 레이어가 덮어야 합니다. |
| 기본 애니메이션이 모두 총 자세 | 어깨가 비대칭입니다. `AM_Walk`의 어깨는 카메라 기준 왼쪽 28cm / 오른쪽 0cm라서, 손만 옮기면 오른팔이 화면 중앙에서 나옵니다. 오른손 검지는 방아쇠 모양으로 펴져 있습니다. |
| FABRIK에는 팔꿈치 방향 지정이 없음 | 스윙 폭이 크면 팔꿈치가 튈 수 있습니다. |
| 버리거나 다 쓴 손전등/투척 무기는 해제 몽타주를 **끝 자세로 유지** (`HoldMontageAtEnd`) | 다음 장착이 없으면 `SwitchingSlot`이 그 자세를 계속 출력해 맨손 동작을 가립니다 (4.5절에서 해결). |

### 1.3 맨손이 되는 경우

코드상 손이 비는 경우는 게임 시작 직후, 들고 있던 아이템을 버렸을 때, 마지막 투척 무기를 썼을 때입니다. **총을 집어넣는 키는 없습니다** (9절 D3).

---

## 2. 방식 선택

| 안 | 내용 | 판단 |
|---|---|---|
| A | 오른손은 기존 `ConvertedCurrentRecoil`에 쓰고, 왼손 IK만 추가 | 노드는 적지만 팔꿈치 제어가 없고, 무기용 스프링/반동/소켓 보간과 섞입니다. `bHasWeapon` 상태 전환도 고쳐야 합니다. |
| **B (권장)** | 상태머신 뒤, 몽타주 슬롯 앞에 **맨손 레이어**를 하나 추가 | 무기 파이프라인을 건드리지 않습니다. 어떤 상태에 있든 덮을 수 있고, 장착/투척 몽타주는 그대로 위에 재생됩니다. |
| C | 맨손 걷기/달리기 애니메이션 리타게팅 | 전신 품질은 가장 좋지만, 손 Transform을 코드로 조작한다는 요구와 다릅니다. |

아래는 B안 기준입니다.

---

## 3. 재사용하는 것과 새로 만드는 것

| 재사용 | 역할 |
|---|---|
| `UPlayerCameraComponent::GetStridePhase()` | 이동 거리 기반 공용 위상. 카메라와 팔이 자동으로 맞습니다. |
| `GetGaitMotionWeights(Walk, Crouch, Sprint)` | 걸음걸이 전환과 속도에 따른 진폭 |
| `GetLocomotionBobOffset()` | 화면 흔들림만큼 손도 이동 |
| `SpringDamper_f` | 맨손 자세 진입/이탈 |
| `FWeaponGaitMotionSettings`의 걸음걸이별 구조체 방식 | 설정 구조 |

| 신규 | 역할 |
|---|---|
| `UInventorySystemComponent::IsBareHanded()` | 정확한 맨손 판정 |
| `FBareHandSwingSettings` | 조정 값 |
| AnimInstance `#pragma region BareHand` | 궤적 계산과 ABP 출력 |

---

## 4. C++ 구현

### 4.1 맨손 판정

```cpp
// UInventorySystemComponent (public)
bool IsBareHanded() const { return !IsValid(NextItem) && GetHeldItems().IsEmpty(); }
```

- `GetHeldItems()`는 `CurrItem`과 왼손 손전등을 모두 확인합니다. 현재 private이므로 새 함수를 거칩니다.
- `NextItem`까지 보므로 무기를 바꾸는 중에는 맨손으로 판정하지 않습니다.
- 장착이 시작되면 `CurrItem`이 바로 채워지므로, 장착 몽타주와 동시에 맨손 자세가 풀립니다.

### 4.2 좌우 교차

공용 위상 `φ`에서 0과 0.5가 발이 닿는 순간이고, 한 바퀴가 두 걸음입니다. 팔도 두 걸음에 한 번 왕복하므로 위상을 그대로 씁니다.

```
S       = cos(2π · (φ − PhaseLag))
u_Left  = 0.5 · (1 + S)     // 1 = 가장 앞, 0 = 가장 뒤
u_Right = 0.5 · (1 − S)     // 항상 왼팔의 반대
```

왼팔이 가장 앞일 때 오른팔은 가장 뒤에 있습니다. 카메라가 오른쪽으로 쏠리는 구간(`φ` 0~0.5)을 오른발 지지로 보면 `φ = 0`에서 왼팔이 앞으로 나와야 자연스럽습니다. 화면에서 반대로 보이면 `bSwapArms`로 뒤집습니다.

### 4.3 손 궤적: 어깨를 축으로 한 진자

앞/뒤 두 점을 직선으로 이으면 중간에서 손이 어깨에 너무 가까워져 팔이 접힙니다. 그래서 **각도와 길이**로 정의합니다. 길이가 일정해 팔꿈치 각도가 유지됩니다.

```
θ = Lerp(BackAngle, FrontAngle, u)      // 0° = 수직 아래, 90° = 정면
R = Lerp(BackReach, FrontReach, u)      // 어깨에서 손목까지 (cm)

// 카메라 축 (X 앞, Y 오른쪽, Z 위). Side: 왼팔 −1, 오른팔 +1
Shoulder = (ShoulderAnchor.X, Side · ShoulderAnchor.Y, ShoulderAnchor.Z)
Lateral  = Lerp(+BackOutward, −FrontInward, u)
Hand     = Shoulder + (R·sinθ, Side·Lateral, −R·cosθ)

// 팔꿈치 방향: 팔을 내리면 뒤, 앞으로 뻗으면 아래, 뒤로 보내면 뒤쪽 위
ElbowTarget = Shoulder + 50 · (−cosθ, Side·ElbowOut, −sinθ)
```

`|Hand − Shoulder|`는 `MaxReach`(기본 50cm)로 제한합니다. 이 캐릭터의 팔 길이는 약 55cm(위팔 27.8 + 아래팔 27.3)라서 완전히 펴지지 않습니다.

### 4.4 걸음걸이 블렌딩과 대기 자세

```
W       = GetGaitMotionWeights()의 세 가중치 (합이 1을 넘으면 정규화)
RestW   = 1 − (Walk + Crouch + Sprint)
θ, R, Lateral = RestW · Rest + Σ W_i · Gait_i(u)
```

- 멈추거나 공중, 슬라이드, 벽 달리기, 매달리기 상태에서는 걸음 가중치가 빠지므로 **손을 내린 자세**로 자연스럽게 돌아갑니다.
- 벡터가 아니라 각도와 길이를 섞으므로 전환 중에도 팔이 접히지 않습니다.

### 4.5 진입과 이탈

```
Target = IsBareHanded() && 다운/사망 아님 ? 1 : 0
BareHandAlpha = SpringDamper_f(..., Ratio 1.0, Target ? EnterHalfLife : ExitHalfLife)   // 0~1로 제한
```

임계 감쇠라서 넘침이 없습니다. ABP Alpha로 바로 쓰기 때문에 0~1을 벗어나면 안 됩니다.

**유지된 해제 몽타주 정리 (`ReleaseHeldUnequipMontage`):** 맨손일 때 `SwitchingSlot`을 쓰면서 아래 조건을 모두 만족하는 몽타주만 0.2초 블렌드로 끝냅니다. 슬롯을 제한한 것은 다른 용도로 유지되는 몽타주를 건드리지 않기 위해서입니다.

```cpp
Instance->IsActive() && !Instance->IsPlaying() && !Instance->bEnableAutoBlendOut
```

끝까지 재생된 뒤 멈춰 있는 몽타주만 해당하므로, 재생 중인 해제 동작이나 투척 동작은 끊기지 않습니다. 엔진 소스에서 `bEnableAutoBlendOut == false`인 몽타주는 끝에서 `bPlaying`만 false가 되는 것을 확인했습니다.

### 4.6 카메라 흔들림과 좌표 변환

기존 `ApplyCameraBobToRightHand`와 같은 방식을 양손과 팔꿈치 목표에 적용합니다.

```cpp
const FTransform CameraInComponent = Camera->GetComponentTransform().GetRelativeTransform(ArmMesh->GetComponentTransform());
OutLocation = CameraInComponent.TransformPosition(ScaledBob.TransformPosition(HandInCamera));
```

### 4.7 손목 회전

손의 절대 회전은 만들지 않습니다. TwoBoneIK의 `Maintain Effector Rel Rot`를 켜면 손이 아래팔 방향을 자동으로 따라갑니다. 코드는 추가로 꺾는 각도(`WristSwing`)만 출력하며, 맨 앞에서 그대로, 맨 뒤에서 반대로 적용됩니다. 기본값은 0입니다. 본 축을 추측해서 손이 뒤집히는 위험을 피하기 위한 선택입니다.

### 4.8 ABP로 내보내는 값

```cpp
UPROPERTY(BlueprintReadOnly, Category = "BareHand") float   BareHandAlpha = 0.f;
// 모두 ArmMesh 컴포넌트 공간
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FVector BareLeftHandLocation;
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FVector BareRightHandLocation;
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FVector BareLeftElbowTarget;
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FVector BareRightElbowTarget;
// 손 본 공간에서 더하는 회전
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FRotator BareLeftWristRotation;
UPROPERTY(BlueprintReadOnly, Category = "BareHand") FRotator BareRightWristRotation;
```

### 4.9 실행 위치

```
... UpdateSprintPose → UpdateAdsAim → ApplyCameraBobToRightHand
→ LeftHandTransform / TargetLeftHandSocketTransform 갱신
→ UpdateBareHandSwing(DeltaTime)   ← 맨 끝에 추가
```

무기용 값은 읽거나 쓰지 않으므로 기존 동작에 영향이 없습니다.

```cpp
void UpdateBareHandSwing(float DeltaTime);                        // 전체 순서, 좌표 변환 (4.6)
void UpdateBareHandAlpha(float DeltaTime, bool bWantBareHand);    // 4.5
void ReleaseHeldUnequipMontage();                                 // 4.5
// 설정 구조체의 순수 계산 함수 (4.2 ~ 4.4). 테스트가 이 함수를 검사합니다.
FBareHandArmPose FBareHandSwingSettings::EvaluateArm(float Side, float Phase, FVector Weights) const;
```

---

## 5. 설정 값

### 5.1 구조체 (`Public/Characters/Player/BareHandSwingSettings.h`)

아래는 요약입니다. 실제 코드에는 모두 `UPROPERTY`와 설명이 붙어 있습니다.

```cpp
USTRUCT(BlueprintType)
struct FBareHandGaitSwing
{
	GENERATED_BODY()
	float FrontAngle, BackAngle;      // 도
	float FrontReach, BackReach;      // cm
	float FrontInward, BackOutward;   // cm
	FRotator WristSwing;              // u에 따라 더하는 손목 회전
};

USTRUCT(BlueprintType)
struct FBareHandSwingSettings
{
	GENERATED_BODY()
	bool  bEnable = true;
	bool  bSwapArms = false;
	FVector ShoulderAnchor = FVector(11.f, 18.5f, -27.f);  // 카메라 축, 좌우 대칭
	float RestAngle = 5.f, RestReach = 45.f;
	float MaxReach = 50.f;
	float ElbowOut = 0.35f;
	float PhaseLag = 0.03f;
	float CameraBobFollow = 1.f;
	float EnterHalfLife = 0.12f, ExitHalfLife = 0.06f;
	FBareHandGaitSwing Walk, Crouch, Sprint;
};
```

`DT_PlayerAnim`의 `BareHandSettings`에서 조정합니다 (`FlashlightSprintSettings`와 같은 위치).

`ShoulderAnchor`는 프로젝트에 있는 `MM_Idle`(UE5 마네킹)의 어깨 좌표에서 계산했습니다. 리타게팅한 포즈의 실제 어깨 위치로 다시 맞춰야 합니다.

### 5.2 초기값

| | FrontAngle | BackAngle | FrontReach | BackReach | FrontInward | BackOutward |
|---|---|---|---|---|---|---|
| 걷기 | 92 | -28 | 39 | 40 | 7 | 3 |
| 앉아 걷기 | 90 | -10 | 37 | 37 | 6 | 2 |
| 달리기 | 98 | -42 | 39 | 36 | 11 | 5 |

### 5.3 계산으로 확인한 화면 위치

BP 값(FOV 90, 16:9, 걷기 600 / 앉기 400 / 달리기 1000cm/s, 보폭 480 / 360 / 500cm) 기준입니다. 손목 높이가 "화면 아래 끝"보다 위에 있으면 보입니다.

| | 가장 앞의 손목 (앞, 옆, 위) | 그 거리의 화면 아래 끝 | 보이는 시간 비율 (손목 / 손끝 어림) | 왕복 속도 |
|---|---|---|---|---|
| 걷기 | 50.0, 11.5, -25.6 | -28.1 | 11% / 26% | 1.25회/초 |
| 앉아 걷기 | 48.0, 12.5, -27.0 | -27.0 | 0% / 26% | 1.11회/초 |
| 달리기 | 49.6, 7.5, -21.6 | -27.9 | 17% / 27% | 2.0회/초 |

비율은 한쪽 팔 기준이며, 양팔이 번갈아 나오므로 화면에는 약 두 배 시간 동안 손이 보입니다. 더 잘 보이게 하려면 `FrontAngle`을 올립니다.

> 달리기 보폭은 코드 기본값이 600이지만 `BP_PlayerCharacter`에는 500으로 설정되어 있습니다.

---

## 6. 남은 작업: ABP 연결 순서

### 6.1 맨손 기본 포즈

1. `Content/Characters/Mannequins/Anims/Unarmed/MM_Idle`을 Cyborg 스켈레톤으로 리타게팅합니다. 원본은 `SK_Mannequin` 전용이라 바로 쓸 수 없습니다. 기존 `RTG_AutoGenerated`를 쓸 수 있는지 먼저 확인합니다.
2. 이름은 `AS_BareHand_Base`를 권장합니다. 첫 프레임만 정지 포즈로 씁니다.

이 포즈가 어깨 비대칭과 방아쇠 손가락 문제를 함께 해결합니다.

### 6.2 맨손 레이어

`Firing` 상태머신과 `Slot 'ThrowingSlot'` 사이에 넣습니다.

```
Firing 상태머신 ─(A)┐
                    Two Way Blend ─ Local To Component ─ TwoBoneIK(왼팔) ─ TwoBoneIK(오른팔)
AS_BareHand_Base(B)┘   ─ Modify Bone(hand_l) ─ Modify Bone(hand_r) ─ Component To Local ─ Slot 'ThrowingSlot'
```

| 노드 | 설정 |
|---|---|
| Two Way Blend | Alpha = `BareHandAlpha`, **Always Update Children = true** (끄면 맨손 동안 `Firing` 상태머신이 갱신되지 않아 복귀할 때 다시 초기화될 수 있음) |
| Sequence Evaluator | `AS_BareHand_Base`, Explicit Time 0 |
| TwoBoneIK ×2 | IKBone `hand_l` / `hand_r`, Effector와 Joint Target 모두 **Component Space**, `Maintain Effector Rel Rot = true`, `Allow Stretching = false`, Alpha = `BareHandAlpha` |
| Modify Bone ×2 | Rotation Mode **Add to Existing**, **Bone Space**, Translation/Scale은 Ignore, Alpha = `BareHandAlpha` |

기존 노드와 상태 전환은 바꾸지 않습니다. `HandsMesh`는 `ArmMesh`의 포즈를 따르므로 따로 할 일이 없습니다.

### 6.3 핀 연결 상세

모든 변수는 `UPlayerCharacterAnimInstance`가 매 프레임 계산합니다. ABP에서 변수 이름으로 Get 노드를 꺼내 연결합니다. 변수가 검색되지 않으면 `Show Inherited Variables`를 켭니다.

**TwoBoneIK**

| 핀 | 왼팔 (IKBone `hand_l`) | 오른팔 (IKBone `hand_r`) | 의미 |
|---|---|---|---|
| Effector Location | `BareLeftHandLocation` | `BareRightHandLocation` | **손목(`hand_l` / `hand_r` 본)이 도달할 위치.** 이 값이 움직여 팔이 흔들립니다. |
| Joint Target Location | `BareLeftElbowTarget` | `BareRightElbowTarget` | **팔꿈치가 향할 방향을 정하는 점.** 어깨에서 약 53cm 떨어져 있으며, 팔꿈치가 이 위치에 놓이는 것은 아닙니다. |
| Alpha | `BareHandAlpha` | `BareHandAlpha` | 0 = 기존 무기 자세, 1 = 맨손 자세 |

- 두 위치는 **ArmMesh 컴포넌트 공간**의 cm 값입니다. `Effector Location Space`와 `Joint Target Location Space`를 모두 `Component Space`로 둡니다 (기본값). World Space나 Bone Space로 바꾸면 손이 엉뚱한 곳으로 갑니다.
- 이 설정에서는 디테일 패널의 `Effector Target`, `Joint Target` 본을 지정하지 않아도 됩니다.
- TwoBoneIK에는 회전 핀이 없습니다. `Maintain Effector Rel Rot`를 켜면 손이 아래팔 방향을 따라갑니다.

**Transform (Modify) Bone**

| 핀 | 왼손 (`hand_l`) | 오른손 (`hand_r`) | 모드 | 의미 |
|---|---|---|---|---|
| Translation | 연결 안 함 (0, 0, 0) | 연결 안 함 (0, 0, 0) | **Ignore** | 손 위치는 TwoBoneIK가 이미 정했습니다. 여기서 옮기면 손목이 팔에서 떨어집니다. |
| Rotation | `BareLeftWristRotation` | `BareRightWristRotation` | **Add to Existing**, Space = **Bone Space** | 손목을 추가로 꺾는 각도(도). 절대 회전이 아닙니다. |
| Scale | 연결 안 함 (1, 1, 1) | 연결 안 함 (1, 1, 1) | **Ignore** | 손 크기는 바꾸지 않습니다. |
| Alpha | `BareHandAlpha` | `BareHandAlpha` | | TwoBoneIK와 같습니다. |

- 모드는 노드를 선택하고 디테일 패널에서 정합니다. 기본값은 세 항목 모두 `Ignore`라서 **Rotation만 바꾸면 됩니다.** Rotation Space의 기본값은 `Component Space`이므로 `Bone Space`로 바꿔야 합니다.
- `Replace Existing`을 쓰면 안 됩니다. 손 회전이 (0, 0, 0)으로 덮여 손이 꺾입니다.
- 손목 회전 값은 `Bare Hand Settings`의 걸음걸이별 `WristSwing`에서 나오며 **기본값이 0**입니다. 따라서 처음에는 이 노드가 있어도 화면이 달라지지 않고, 생략했다가 손목 움직임이 필요할 때 추가해도 됩니다.

**자주 나는 문제**

| 증상 | 확인할 것 |
|---|---|
| 아무 변화가 없음 | Two Way Blend와 TwoBoneIK의 Alpha에 `BareHandAlpha`가 연결됐는지. 빈손일 때 1이 되는지 |
| 손이 멀리 날아가거나 바닥으로 감 | 두 Location Space가 `Component Space`인지 |
| 팔꿈치가 반대로 꺾임 | Joint Target Location 연결 여부, 왼쪽과 오른쪽 변수가 바뀌지 않았는지 |
| 손이 아래팔과 따로 꺾임 | `Maintain Effector Rel Rot`가 켜져 있는지, Modify Bone이 `Add to Existing`인지 |

---

## 7. 변경 파일

| 파일 | 변경 |
|---|---|
| `Public/Characters/Player/BareHandSwingSettings.h` | 신규. 설정 구조체 |
| `Private/Characters/Player/BareHandSwingSettings.cpp` | 신규. 한쪽 팔 자세 계산 |
| `Private/Characters/Player/BareHandSwingTests.cpp` | 신규. 자동화 테스트 |
| `Public/Items/InventorySystemComponent.h` | `IsBareHanded()` |
| `Public/Animations/PlayerCharacterAnimInstance.h`, `.cpp` | `#pragma region BareHand`, `NativeUpdateAnimation` 끝에서 호출 (`.cpp`의 CP949 인코딩 유지) |
| `ABP_PlayerCharacter`, `AS_BareHand_Base` | **남음.** 에디터 작업 (6절) |

---

## 8. 확인 순서

1. (완료) C++ 구현, 빌드, 자동화 테스트.
2. 기본 포즈와 맨손 레이어를 연결하고 **서 있는 자세**부터 확인합니다.
3. 어깨 위치(`ShoulderAnchor`) → 팔꿈치(`ElbowOut`) → 달리기 → 걷기 → 앉아 걷기 순으로 조정합니다.
4. 아래 항목을 PIE에서 확인합니다.

| 확인 항목 | 기대 결과 |
|---|---|
| 새 게임 시작, 아무것도 없음 | 양팔이 내려가 있고 걸으면 교차로 흔들림 |
| 걷기 ↔ 달리기 ↔ 앉기 전환 | 위상이 튀지 않음 |
| 들고 있던 총 버리기 | 맨손 자세로 부드럽게 전환 |
| 손전등 버리기, 마지막 투척 무기 사용 | 해제/투척 동작이 끝난 뒤 맨손 자세 (끝 자세로 굳지 않음) |
| 총을 가진 채 마지막 투척 무기 사용 | 왼손이 들지 않은 총을 따라가지 않음 |
| 달리면서 총 줍기/장착 | 팔 스윙이 장착 동작을 방해하지 않음 |
| 점프, 슬라이드, 벽 달리기, 매달리기 | 손을 내린 자세로 복귀 |

### 위험 요소

| 위험 | 대응 |
|---|---|
| 카메라 흔들림을 끄면(`WalkBob.bEnable = false`) 걸음 가중치도 0이 되어 팔 스윙도 멈춤 | 멀미 방지 옵션을 만들 때는 `bEnable`이 아니라 흔들림 진폭을 0으로 줄입니다. 또는 가중치와 카메라 진폭을 분리합니다. |
| 달리기에서 손이 초당 최대 약 5.9m로 움직여 어지러울 수 있음 | `BackAngle`을 줄이거나 달리기 보폭을 늘립니다. |
| TwoBoneIK가 아래팔을 비틀어 보이게 할 수 있음 | `ElbowOut`과 `WristSwing`으로 줄입니다. |
| 팔이 벽을 뚫고 보임 | 팔은 FirstPerson 프리미티브이지만 별도 FOV/스케일은 꺼져 있습니다. 총과 같은 조건이므로 이번 범위에서 제외합니다. |

---

## 9. 결정 사항 (2026-12-13, 권장안 적용)

| | 항목 | 결정 |
|---|---|---|
| D1 | 걸을 때 손 노출 | 화면 아래 끝에 보이도록 실제보다 높게 흔듭니다. `Walk.FrontAngle`로 조정합니다. |
| D2 | 맨손으로 서 있을 때 | 손을 내립니다 (`RestAngle`, `RestReach`). |
| D3 | 총을 집어넣는 키 | 이번 작업에 넣지 않고 별도 작업으로 분리했습니다. 없는 동안은 총을 얻은 뒤 맨손이 되는 경우가 드뭅니다. |
