# 한손 무기의 왼손 동작

- 설계와 구현: 2026-12-19 (커밋 `ced333b` 기준)
- 상태: **C++와 ABP 구현 완료. PIE 확인과 값 조정이 남았다.**
- 대상: 오른손에 한손 무기(현재 권총)를 들고 왼손이 비어 있는 상태
- 확인 방법: 에디터를 명령줄로 실행해 팔의 본 위치를 측정하고 정지 화면을 찍었다. 실제로 플레이하면서 본 것은 아니다.

함께 볼 문서: [한손/양손 무기 시스템](WeaponHandedness_System.md), [맨손 팔 흔들기](BareHandArmSwing_Design.md), [달리기 자세](SprintWeaponPose_Design.md), [애니메이션 DataTable](PlayerAnimation_DataTable.md)

## 1. 요약

| 상태 | 왼손 | 오른손 | 필요한 작업 |
|---|---|---|---|
| 걷기, 앉아 걷기 | 권총을 잡는다 | 기존과 같다 | 없음. 이미 동작한다 |
| 달리기 | 권총을 놓고 맨손처럼 흔든다 | 권총을 든 채 작게 흔든다 | **새로 만들었다** |
| 달리다가 사격 | 권총을 다시 잡는다 | 기존 사격 자세로 돌아간다 | 위 기능을 끄는 조건으로 처리된다 |
| Zoom | 권총을 잡는다 | 기존 조준 정렬 | 없음. 이미 동작한다 |

핵심은 **값 하나**다. `OffHandReleaseAlpha`가 0이면 지금과 완전히 같은 자세이고, 1이면 왼손을 놓고 달리는 자세다. 달릴 때만 1로 가고, 나머지 상태에서는 모두 0으로 돌아온다.

기존 맨손 계산, 달리기 조건, 발걸음 위상을 그대로 쓴다. ABP는 기존 노드를 고치지 않고 맨손 레이어 앞에 노드를 추가했다.

### 구현 결과

| 확인 | 결과 |
|---|---|
| 에디터 빌드, Shipping 컴파일 | 성공 |
| 자동 테스트 28개 (신규 2개 포함) | 모두 통과 |
| ABP 컴파일 | 오류와 경고 없음 |
| 달릴 때 양손이 계산한 위치에 놓이는가 | 오차 0.00cm |
| 사격할 때 왼손이 돌아오는 시간 | 0.15초 뒤 21cm, 0.25초 뒤 3cm, 0.3초 뒤 1cm 남음 |
| PIE에서 본 움직임 | **미확인** |

## 2. 구현 전 상태 분석

### 2.1 왼손은 이미 권총을 따라간다

`Firing` 상태머신의 Idle, Firing, Aiming, Reloading 상태는 모두 왼손 FABRIK으로 `hand_l`을 무기의 `LeftHand` 소켓에 맞춘다. 무기 종류를 구분하지 않으므로 권총도 양손 무기와 같은 방식으로 동작한다.

권총을 들고 측정한 결과다. 좌표는 카메라 기준(앞, 오른쪽, 위)이고 단위는 cm다.

| 상태 | 왼손 (`hand_l`) | 오른손 (`hand_r`) | 왼손과 `LeftHand` 소켓의 차이 |
|---|---|---|---|
| 서 있기 | (20.6, 11.1, -19.3) | (18.8, 16.6, -18.0) | 0.01cm, 0° |
| 앉기 | (19.3, 9.8, -20.0) | (18.0, 14.0, -16.0) | 0.00cm, 0° |
| 달리기 자세 | (14.5, 5.9, -27.6) | (14.7, 11.0, -24.8) | 0.01cm, 0° |
| Zoom | (12.1, -5.7, -12.5) | (10.6, 0.0, -12.4) | 0.01cm, 0° |

측정은 테스트용 빈 월드에서 했다. 달리기 자세는 적용됐지만 기본 애니메이션은 대기 포즈에 머물렀으므로, 실제 달리기의 팔 모양은 PIE에서 확인해야 한다.

Zoom에서는 조준 소켓이 화면 정중앙 (10, 0, 0)에 있다. 조준 정렬도 정상이다.

### 2.2 권총을 잡은 모양

- `SK_Pistol`의 `LeftHand` 소켓 **회전이 소총 소켓과 같다** (Pitch -21.67, Yaw -169.43, Roll 167.15). 손가락도 소총 자세를 그대로 쓴다.
- 그래서 어색할 것으로 예상했지만, Zoom 상태의 손을 여러 방향에서 찍어 보니 **왼손이 오른손 앞을 감싸는 양손 파지로 보인다.** 손가락도 손잡이 오른쪽까지 감긴다.

이번 작업에서는 소켓을 바꾸지 않았다. 다듬고 싶을 때의 방법은 5장에 있다.

### 2.3 달리기에는 그대로 쓸 수 없는 부분이 있다

| 확인한 사실 | 설계에 미치는 영향 |
|---|---|
| `Firing`의 Idle 상태는 앉지 않았을 때 오른팔 IK 결과와 `AS_Idle_a`를 **50%씩 섞는다.** 오른손 목표 높이가 160cm인데 실제로는 150cm에 놓인다 | 오른손 흔들기를 기존 경로(`ConvertedCurrentRecoil`)에 더하면 절반만 보인다. **새 노드에서 오른손을 따로 맞춘다** |
| `GetAdsWeapon()`은 투척 무기를 들고 있어도 마지막 총을 반환한다 | 왼손을 놓는 조건에서 "지금 손에 든 아이템이 이 총인가"를 따로 확인한다 |
| `SprintAlpha`는 1을 넘을 수 있다 (최대 1.25) | ABP의 Alpha로 쓸 수 없다. 별도의 값을 만든다 |
| 왼손 손전등을 들면 `GetSprintSettings()`가 손전등 설정을 돌려준다 | 이 상태는 이번 설계에서 제외된다. 왼손이 비어 있지 않기 때문이다 |

## 3. 동작 설계

### 3.1 왼손을 놓는 조건

기존 `UpdateSprintAlpha()`가 계산하는 `bWantPose`를 그대로 쓰고, 한손 무기 조건만 더한다.

```text
왼손을 놓는다 =
      bWantPose                        (기존 달리기 자세 조건)
  AND OneHandedSprintSettings.bEnable
  AND 한손 무기다                      (!Weapon->IsTwoHandedWeapon())
  AND 지금 손에 총을 들고 있다         (GetHeldWeapon())
  AND 교체 중이 아니고 왼손 손전등이 없다 (IsOffHandFree())
```

`bWantPose`에는 필요한 규칙이 이미 들어 있다.

| 상황 | `bWantPose` | 결과 |
|---|---|---|
| 달리기, 속도 300 이상 | true | 왼손을 놓는다 |
| 달리다가 점프 | 0.35초 동안 true | 잠깐 유지한 뒤 다시 잡는다 |
| 사격, 재장전, 교체 | false. 끝난 뒤 0.35초 더 유지 | 왼손이 무기를 잡는다 |
| Zoom | false. 조준이 완전히 풀릴 때까지 유지 | 왼손이 무기를 잡는다 |
| 걷기, 앉기, 멈춤, 슬라이드, 벽 달리기 | false | 왼손이 무기를 잡는다 |

연속으로 쏠 때는 쏠 때마다 0.35초가 다시 시작되므로, 쏘는 사이에 왼손이 떨어졌다 붙었다 하지 않는다. 양손 무기의 달리기 자세와 같은 규칙이다.

### 3.2 전환 속도

`OffHandReleaseAlpha`는 `BareHandAlpha`와 같은 임계 감쇠 스프링으로 움직인다. 넘침이 없어서 0~1을 벗어나지 않는다.

| 방향 | `HalfLife` | 50% | 95% | 99% |
|---|---|---|---|---|
| 놓기 | 0.12 | 0.15초 | 0.41초 | 0.58초 |
| 다시 잡기 | 0.06 | 0.07초 | 0.21초 | 0.29초 |

다시 잡는 0.06은 양손 무기가 달리기 자세에서 사격 자세로 돌아오는 값(`ExitHalfLife`)과 같다. 발사 자체는 지금처럼 기다리지 않는다. 첫 발은 손이 돌아오는 도중에 나간다.

### 3.3 왼손: 맨손 달리기와 같은 궤적

맨손 함수를 그대로 호출한다.

```cpp
Left = AnimSettings.BareHandSettings.EvaluateArm(-1.f, Phase, GaitWeights);
```

맨손 달리기 값을 조정하면 권총을 든 달리기의 왼팔도 함께 바뀐다.

### 3.4 오른손: 총을 든 작은 흔들기

같은 어깨 기준점과 위상을 쓰되, 팔을 앞으로 든 상태에서 작은 각도로만 흔든다.

```text
W  = -cos(2π(φ - PhaseLag)) × SprintWeight     // 왼팔과 항상 반대. 범위 -1 ~ 1
     (bSwapArms가 켜져 있으면 부호를 뒤집는다)

θ  = CarryAngle + SwingAngle × W
y  = CarryLateral - SwingInward × W

손 위치 = ShoulderAnchor(오른쪽) + (Reach·sinθ,  y,  -Reach·cosθ)

총 회전 = 카메라 축 회전(CarryRotation + SwingPitch × W) × 기본 손 회전
```

- "기본 손 회전"은 `DT_Weapon`의 `RightHandSocketTransform` 회전이다. 무기마다 다른 손 방향이 유지된다.
- `SwingPitch` 덕분에 손이 앞으로 나올 때 총구가 올라가고, 뒤로 갈 때 내려간다.
- 공중에서는 `SprintWeight`가 줄어 `CarryAngle` 자세로 멈춘다. 총을 아래로 늘어뜨리지 않는다.

초기값은 6.1절에 있다. 그 값으로 계산한 결과다 (FOV 90, 16:9).

| | 손 위치 (앞, 오른쪽, 위) | 총구가 화면에 보이는가 |
|---|---|---|
| 가장 뒤 | (32.2, 20.5, -38.3) | 화면 아래로 벗어남 |
| 중간 | (34.6, 18.5, -31.2) | 보임 |
| 가장 앞 | (34.8, 16.5, -23.7) | 보임 |

| | 왼손 | 오른손 |
|---|---|---|
| 한 번 흔드는 길이 | 약 93cm | 약 16cm (왼손의 약 17%) |
| 어깨에서 손까지 최대 거리 | 50.2cm | 52.3cm |

팔 길이는 약 55cm다. 달리는 동안 `Firing`의 Idle 상태가 다른 포즈를 절반 섞으므로, 두 포즈의 어깨 위치를 평균한 값으로 계산했다. 오른팔은 여유가 3cm 정도라서 `Reach`를 크게 늘리면 팔이 완전히 펴진다.

### 3.5 상태 전환 예시

```text
         걷기        달리기            사격            0.35초 뒤       Zoom
Alpha  0 ────────╮  ╭── 1 ──────╮  ╭── 0 ─────────╮  ╭── 1 ─────╮  ╭── 0
                 ╰──╯           ╰──╯               ╰──╯          ╰──╯
왼손   무기를 잡음   맨손처럼 흔듦   다시 잡음         다시 흔듦     다시 잡음
```

### 3.6 자세끼리 겹칠 때

새 레이어는 기존 결과 위에 `Alpha`만큼 덮어쓴다. 그 아래에서는 기존 계산이 계속 돌고 있다.

- **사격:** `Alpha`가 줄면서 기존 사격 자세가 드러난다. 왼손은 총이 실제로 있는 위치를 따라가므로 어긋나지 않는다.
- **Zoom:** 조준 정렬은 아래에서 먼저 시작되고 `Alpha`가 0이 되면 정확히 맞는다. 0.29초 뒤에는 99%가 돌아온다.
- **양손 무기:** `Alpha`가 항상 0이라서 변화가 없다.
- **맨손:** 맨손 레이어가 새 레이어 뒤에 있어서 무기를 버리면 자연스럽게 맨손 자세로 이어진다.

## 4. ABP 구성

### 4.1 위치

최종 출력은 다음 순서다.

```text
Firing 상태머신 → 캐시 "Firing" → BareHand 상태머신(Default) → ThrowingSlot → SwitchingSlot → 출력
```

`BareHand` 상태머신의 `Default` 상태에서, 캐시 "Firing"과 `Two Way Blend`의 A 핀 사이에 노드를 넣었다.

```text
Use Cached Pose "Firing"
  → Layered blend per bone   (Blend Poses 0 = AS_BareHand_Base)
  → Local To Component
  → Two Bone IK (hand_l)
  → Two Bone IK (hand_r)
  → Transform (Modify) Bone (hand_r)
  → Component To Local
  → 기존 Two Way Blend의 A
```

기존 노드와 상태 전환은 바꾸지 않는다. 재장전, 장착 몽타주도 영향을 받지 않는다.

### 4.2 노드 설정

모든 Alpha(블렌드 가중치)에는 `OffHandReleaseAlpha`가 연결되어 있다.

| 노드 | 설정 |
|---|---|
| Layered blend per bone | Branch Filter: `upperarm_l`, Depth 0. Blend Poses 0: `AS_BareHand_Base` (Sequence Evaluator, 시간 0). Blend Weights 0: `OffHandReleaseAlpha` |
| Two Bone IK (왼팔) | IKBone `hand_l`, Effector `OneHandLeftLocation`, Joint Target `OneHandLeftElbow`, 둘 다 Component Space, Maintain Effector Rel Rot 켬 |
| Two Bone IK (오른팔) | IKBone `hand_r`, Effector `OneHandRightLocation`, Joint Target `OneHandRightElbow`, 둘 다 Component Space |
| Transform (Modify) Bone | `hand_r`, Rotation만 **Replace Existing**, Component Space, `OneHandRightRotation`. Translation과 Scale은 Ignore |

- Layered blend는 왼팔만 바꾼다. 왼손이 총을 잡은 손가락에서 편한 손가락으로 바뀌고, 오른손은 방아쇠를 잡은 손가락을 유지한다.
- 쇄골(`clavicle_l`)이 아니라 `upperarm_l`부터 섞는다. 달리기 애니메이션의 왼쪽 어깨 (5.4, -18.9, -24.5)가 맨손 기준점 (11, -18.5, -27)과 가까워서 어깨를 옮길 필요가 없다.
- 맨손 레이어의 오른손과 달리 회전이 `Replace Existing`이다. 총구 방향을 정확히 정해야 하기 때문이다.

## 5. 권총을 잡은 모양 다듬기 (선택)

PIE에서 왼손이 어색할 때만 하면 된다. 걷기, 앉기, 사격, Zoom에 모두 적용된다.

1. **소켓 조정.** `SK_Pistol`의 `LeftHand` 소켓을 옮기거나 돌린다. Zoom 상태에서 먼저 맞추는 것이 좋다.
2. **손가락 자세.** 소켓만으로 부족하면 권총용 왼손 포즈 한 프레임을 만들어, `Firing` 캐시 바로 뒤에서 왼손 손가락 본에만 섞는다.

왼손에 손전등을 든 상태는 [Harries Technique](HarriesTechnique_Design.md)에서, 오른손에 손전등만 든 상태는 [손전등만 들었을 때의 왼손 동작](Flashlight_LeftHand.md)에서 다룬다.

## 6. C++ 구현

### 6.1 설정: `FOneHandedSprintSettings`

`DT_Weapon`의 `OneHandedSprintSettings`에서 무기별로 조정한다. 플레이 중에 고치면 바로 적용된다.

| 항목 | 초기값 | 설명 |
|---|---|---|
| `bEnable` | true | 달릴 때 왼손을 놓는다. 양손 무기에서는 무시한다 |
| `CarryAngle` | 80° | 총을 든 팔의 기본 각도. 0이 아래, 90이 앞 |
| `SwingAngle` | 18° | 기본 각도에서 앞뒤로 흔드는 크기 |
| `Reach` | 24 | 어깨 기준점에서 손까지의 길이(cm). 팔 길이 안으로 제한한다 |
| `CarryLateral` | 0 | 손의 좌우 위치(cm). +는 바깥쪽 |
| `SwingInward` | 2 | 앞으로 나올 때 안쪽으로 들어오는 거리(cm) |
| `CarryRotation` | P -8, Y -12, R -8 | 총의 기본 기울기(도) |
| `SwingPitch` | 6 | 흔들릴 때 총구가 오르내리는 각도(도) |
| `ReleaseHalfLife` | 0.12 | 왼손을 놓는 속도(초) |
| `RegripHalfLife` | 0.06 | 왼손이 다시 잡는 속도(초) |

왼팔 궤적, 어깨 기준점, `PhaseLag`, `bSwapArms`, `CameraBobFollow`는 `DT_PlayerAnim`의 `BareHandSettings`를 함께 쓴다.

### 6.2 AnimInstance

```cpp
// ABP 출력 (ArmMesh 컴포넌트 공간)
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") float    OffHandReleaseAlpha = 0.f;
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") FVector  OneHandLeftLocation;
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") FVector  OneHandLeftElbow;
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") FVector  OneHandRightLocation;
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") FVector  OneHandRightElbow;
UPROPERTY(BlueprintReadOnly, Category = "OneHanded") FRotator OneHandRightRotation;

const AWeapon* GetWeaponToRelease() const;      // 3.1절의 조건. 왼손을 놓을 무기 또는 nullptr
void UpdateOneHandedSprint(float DeltaTime);    // Alpha, 양손 계산, 좌표 변환
```

실행 순서:

```text
UpdateSprintPose          ← bWantPose를 멤버 bWantSprintPose로 저장한다
→ UpdateAdsAim → ApplyCameraBobToRightHand → TargetLeftHandSocketTransform
→ UpdateOneHandedSprint   ← 추가
→ UpdateBareHandSwing
```

구현할 때 처리한 점:

- `bWantSprintPose`는 매 프레임 먼저 false로 초기화한다. `UpdateSprintPose()`가 중간에 끝나는 경로(설정 없음, `bEnableSprintPose` 꺼짐)에서 이전 값이 남으면 왼손이 계속 떨어져 있게 된다.
- `OffHandReleaseAlpha`가 0으로 돌아오는 동안에도 손 위치를 계속 계산한다. 그래서 손이 굳지 않는다.
- 돌아오는 도중에 무기를 바꿔도 튀지 않도록 마지막으로 쓴 설정과 손 회전을 보관한다.
- 좌표 변환(`GetCameraToArmMesh`)과 Alpha 계산(`UpdateLayerAlpha`)은 맨손 코드에서 함수로 빼서 함께 쓴다. 맨손 동작은 달라지지 않는다.

오른손 계산은 `FOneHandedSprintSettings::EvaluateRightArm()`에 있다.

### 6.3 변경 파일

| 파일 | 변경 |
|---|---|
| `WeaponSprintSettings.h`, `.cpp` | 설정 구조체, 오른손 계산 함수 (`.cpp`는 신규) |
| `WeaponData.h` | `OneHandedSprintSettings` 추가 |
| `Weapon.h`, `Weapon.cpp` | 설정 보관, getter, `LoadWeaponAnimationData()`에 복사 한 줄 |
| `InventorySystemComponent.h` | `IsOffHandFree()` |
| `PlayerCharacterAnimInstance.h`, `.cpp` | 6.2절 |
| `PlayerAnimationDataTests.cpp` | 테스트 2개 추가 |
| `ABP_PlayerCharacter` | 4장의 노드 |

`DT_Weapon`은 수정하지 않았다. 새 항목은 C++ 기본값(6.1절)으로 채워지고, 테이블에서 값을 고쳐 저장하면 기록된다.

## 7. 남은 작업

1. PIE에서 아래 8장의 항목을 확인한다.
2. `DT_Weapon`의 `pistol` 행에서 `OneHandedSprintSettings`를 조정한다.
3. 필요하면 5장의 방법으로 왼손을 다듬는다.

## 8. 확인 항목

**자동 테스트** (`FPS.PlayerAnim.OneHandedSprint`, 모두 통과)

- 권총을 들고 달리면 `OffHandReleaseAlpha`가 1이 되고, 서기, 걷기, 앉아 걷기에서는 0이다.
- 달리는 중에 사격, 재장전, Zoom을 하면 왼손이 돌아오고, 끝나면 다시 놓는다.
- 소총, 투척 무기, 왼손 손전등을 든 상태에서는 항상 0이다.
- 양팔이 반대로 움직이고, 오른손의 이동 거리가 왼손의 35%보다 짧다.
- ABP를 거친 실제 손 위치가 계산값과 같다. 걷기와 Zoom에서는 왼손이 `LeftHand` 소켓에 있다.

**PIE**

| 확인 | 조정할 값 |
|---|---|
| 걷기, 앉기, Zoom에서 왼손이 손잡이를 감싸는가 | `LeftHand` 소켓 |
| 달릴 때 권총이 너무 안 보이는가 (뒤로 갈 때는 화면 아래로 벗어난다) | `CarryAngle`을 올린다 |
| 사격할 때 왼손이 총이나 화면을 뚫고 지나가는가 | `RegripHalfLife` |
| 첫 발이 나갈 때 총구 위치가 어색한가 | `RegripHalfLife`, `CarryRotation` |
| 왼손을 놓을 때 팔꿈치가 튀는가 | `BareHandSettings`의 `ElbowOut` |
| 달리다가 점프하고 착지할 때 자연스러운가 | `SprintSettings`의 `AirborneHoldTime` |

## 9. 기본으로 정한 것

| 항목 | 선택 | 바꾸려면 |
|---|---|---|
| 멈춰 있을 때 | 왼손이 권총을 잡는다 (걷기와 같다) | 3.1절 조건 |
| 달리다가 점프할 때 | 0.35초 동안 놓은 자세를 유지한다 | `AirborneHoldTime` |
| 재장전할 때 | 왼손이 돌아와 기존 재장전 몽타주를 재생한다 | 3.1절 조건 |
| 사격 반응 | 손이 돌아오기를 기다리지 않고 바로 발사한다 | 발사 코드 변경이 필요하다 |
| 플레어건 | 현재 데이터가 양손 무기라서 적용되지 않는다 | [8장 4번](WeaponHandedness_System.md#8-발견한-문제)을 먼저 고친다 |
