# 낙하 중 오른손 떨림 분석과 Spring Damper 개선

대상 코드: `UPlayerCharacterAnimInstance`
- `SpringDamper_f`
- `UpdateSpringDamper_MLS`
- `UpdateSpringDamper_Upgrade`

참고 글: [Spring-It-On: The Game Developer's Spring-Roll-Call](https://theorangeduck.com/page/spring-roll-call#springdamper)

## 1. 결론 요약

| 질문 | 답 |
|---|---|
| 떨어지는 동안 손이 위아래로 떨릴 이유가 없다는 생각이 맞는가? | **맞습니다.** 연속 시간 수식으로 보면 `damping_ratio = 1`(임계 감쇠) 스프링은 일정하게 가속하거나 등속으로 움직이는 목표를 진동 없이 따라갑니다. 손은 가속 중에 일정한 거리만큼 위로 처졌다가, 종단 속도에 이르면 제자리로 돌아올 뿐입니다. |
| 원인이 Spring Damper 코드인가, 다른 곳인가? | **둘 다지만, 주된 원인은 Spring Damper 코드입니다.** 이론은 맞게 옮겼는데, float 정밀도 때문에 임계 감쇠 분기를 한 번도 타지 못합니다(2.1). 여기에 world 공간 상태 설계(2.2)와 MLS 되먹임(2.3)이 겹쳐서, 속도가 큰 낙하에서만 오차가 눈에 보이게 커집니다. |

낙하에서만 문제가 보이는 이유는 다음과 같습니다.
- 낙하 속도는 최대 3000 cm/s로, 달리기(약 600 cm/s)보다 5배 큽니다.
- Z축 `DamperScale`(기본 0.03)도 Y축(0.01)의 3배입니다.
- X축은 `ConvertedPos.X = GoalPos.X`로 버려지기 때문에, 큰 속도가 그대로 화면에 드러나는 축은 Z뿐입니다.

## 2. 발견한 문제

### 2.1 임계 감쇠 분기가 float에서 절대 선택되지 않음 (주원인)

```cpp
if (fabs(s - (d * d) / 4.0f) < eps)   // eps = 1e-8
```

- 수학적으로는 `damping_ratio = 1`이면 `s = d²/4`이므로 차이가 0입니다.
- 하지만 float으로 계산하면 반올림 잔여값이 남습니다. 실제로 계산해 본 값은 아래 표와 같습니다.

  | HalfLife | 선택된 분기 | `s - d²/4` |
  |---|---|---|
  | 0.05 | 과감쇠 | -2.4e-5 |
  | 0.1 | 미감쇠 | +1.4e-6 |
  | 0.2 | 과감쇠 | -7.9e-7 |
  | 0.3 | 미감쇠 | +2.5e-7 |
  | 1.0 | 미감쇠 | +5.4e-8 |

  `1e-8`보다 작은 경우가 없어서 임계 감쇠 분기에 한 번도 들어가지 못합니다.
- 그 대신 미감쇠 분기에서 `w ≈ 0.0003`으로 `(v + y(x−c))² / w²`를 나누거나, 과감쇠 분기에서 `y1 − y0 ≈ 0`으로 나눕니다.
- 그러면 진폭 항(`j`, `j0`, `j1`)이 수만 배로 커지고, 서로 거의 상쇄되는 큰 수의 차이로 결과를 냅니다. 그래서 유효 자릿수가 거의 사라집니다.
- 이 오차는 `|v|`에 비례합니다. 낙하처럼 `v`가 수천 cm/s가 되면 결과가 크게 흔들리고, 부호까지 틀어집니다.

같은 낙하 장면(중력 1500, 종단 속도 3000, 60fps)으로 원래 float 코드와 정확한 해(double, 임계 감쇠)를 비교했습니다. 값은 `DamperScale`을 곱하기 전의 오프셋(cm)입니다.

| HalfLife | 2초 시점, 원래 코드 | 2초 시점, 정확한 해 | 최대 오차 |
|---|---|---|---|
| 0.1 | -25.7 | -16.1 | 9.7 |
| 0.3 | -309.5 | +49.8 | 379.7 |
| 1.0 | -3476.2 | +590.8 | 4310.5 |

### 2.2 world 공간 상태 + 다른 시점의 속도 (부원인)

`UpdateSpringDamper_MLS`는 다음 두 값을 함께 씁니다.
- 손의 **world 위치**를 상태로 저장합니다.
- 목표 속도 `q`로는 이동 컴포넌트의 `ActualVelocity`를 씁니다.

이 방식은 매 프레임 액터가 실제로 움직인 거리(`V × 이동 컴포넌트의 dt`)와, 스프링이 가정하는 거리(`q × 애님 dt`)가 정확히 같아야 오차가 0이 됩니다. 그런데 두 값이 다릅니다.
- `ACharacterPlayer`는 `APawn` 기반입니다. 그래서 `ACharacter`처럼 메시가 이동 컴포넌트 뒤에 틱하도록 묶이지 않습니다.
- 애님 업데이트는 `TG_PrePhysics`, 커스텀 이동은 `TG_DuringPhysics`에서 돕니다. 따라서 애님은 **지난 프레임의 속도**와 **이번 프레임의 dt**를 섞어서 씁니다.
- 프레임 시간이 조금만 흔들려도 `3000 × Δdt`만큼 오차가 생깁니다. dt가 2 ms만 달라도 6 cm입니다. 이 오차가 매 프레임 스프링에 새 충격으로 들어갑니다.
- 시뮬레이션 결과(HalfLife 0.1, MLS 없음): 프레임 시간이 ±10% 흔들리면 프레임당 변화량이 약 10배, ±25%면 약 25배로 커졌습니다.
- 또 닫힌 해는 dt 동안 목표 위치가 고정이라고 가정합니다. 그래서 등속 낙하에서도 약 `V·dt/2`의 지연이 남고, 이 지연이 dt에 따라 달라집니다.

### 2.3 MLS가 스프링 상태에 되먹임됨

```cpp
OutPos.Z = MLS_Z;                                        // 위치만 회귀값으로 덮어씀
CurrentComponentPos = ...TransformPosition(OutPos);      // 다음 프레임 상태로 저장
CurrentComponentVel = ...TransformVector(OutVel);        // 속도는 덮어쓰지 않음
```

- 위치는 10프레임 회귀값(지연된 값)이고 속도는 원래 값이어서, 저장된 상태가 서로 맞지 않습니다.
- 출력을 다듬으려는 필터가 다음 프레임 계산에 다시 들어가는 되먹임 구조입니다. 노이즈를 숨길 수는 있지만 근본 해결은 아닙니다.

### 2.4 회전 증폭 (참고)

- 손 회전은 위치 오프셋으로부터 만듭니다.
  - `RotByX`, `RotByZ`: 20 cm 팔 길이 기준의 atan
  - `RotByY`: 1 cm당 0.3 rad
- 그래서 위치 오차가 회전으로 크게 증폭됩니다.
- 특히 `ConvertedPos.X = GoalPos.X`는 **액터 공간**에서 맞춘 값입니다. 반면 `RotByY`는 카메라에 붙은 **메시 공간**의 X 차이로 계산합니다. 그래서 위나 아래를 보면서 떨어지면 Z 오프셋이 기울기로 새어 들어갑니다.
- 이번 수정으로 오프셋 자체가 작고 안정되므로, 이 회전 로직은 그대로 두었습니다.

## 3. 개선 내용

### 3.1 `SpringDamper_f` 수정 (모든 호출부에 적용)

- 내부 계산을 double로 바꿨습니다.
- 임계 감쇠 판정을 상대 허용치(`|s − d²/4| ≤ 1e-4·s`)로 바꿨습니다. 이제 `damping_ratio = 1`이면 정확히 임계 감쇠 분기를 탑니다.
- 미감쇠 분기를 cos/sin 형태로 바꿨습니다. `x = e^(−yt)(j0·cos wt + j1·sin wt) + c`이고, atan과 거의 0인 수로 나누는 계산이 없습니다.
- 미감쇠, 임계, 과감쇠 세 분기 모두 미분방정식 수치 적분 결과와 소수점 셋째 자리까지 같은지 확인했습니다.
- ADS 흔들림과 기존 `UpdateSpringDamper_Upgrade`도 같은 함수를 쓰므로 함께 정확해집니다.

### 3.2 `UpdateSpringDamper_Relative` 추가 (기본 사용)

손의 world 위치 대신 **목표(소켓)로부터의 오프셋과 그 속도만** 시뮬레이션합니다. 물리적으로는 기존 의도와 같습니다.

```
GoalArm = 소켓 world 위치 − 액터 위치          (world 축, 작은 값)
Offset   -= GoalArm − 지난 GoalArm             // 소켓이 액터 기준으로 움직이면(카메라 회전, 소켓 보간) 손은 제자리
Velocity -= ActorVelocity − 지난 ActorVelocity // 액터 속도가 바뀌면(점프, 중력, 착지, 출발/정지) 손은 이전 속도 유지
Offset, Velocity → 액터 로컬 축별 SpringDamper_f(목표 0, 목표 속도 0)
ConvertedPos = GoalPos + Offset × DamperScale (X는 기존처럼 GoalPos.X)
```

- **등속 운동은 충격을 만들지 않습니다.** 종단 속도로 떨어지는 동안에는 손이 소켓에 돌아와 멈춥니다.
- 가속 중에는 일정한 오프셋 `a / s`가 생깁니다. 예를 들어 HalfLife 0.1이면 7.8 cm × `DamperScale`만큼 손이 살짝 위로 처집니다.
- 속도의 **변화량**만 쓰기 때문에, 애님이 이동보다 먼저 틱하든 나중에 틱하든 결과가 같습니다. 프레임 시간이 흔들려도 결과가 거의 변하지 않습니다(시뮬레이션에서 프레임 시간이 ±25% 흔들려도 가속 구간의 프레임당 변화량이 0.03 cm 이하, DamperScale 적용 전).
- 상태 값이 작아서(수십 cm) float으로 다뤄도 안전합니다.
- `bUseMLS`가 켜져 있으면 MLS를 **출력에만** 적용하고, 상태에는 되먹이지 않습니다.
- 프레임 시간이 `SpringDamperResetDeltaTime`(기본 0.25초)보다 길면(멈춤, 로딩) 상태를 초기화합니다.
- 손 회전 계산은 기존 `UpdateSpringDamper_MLS`와 같습니다.

### 3.3 전환 방법

- AnimBP(ABP_PlayerCharacter)의 Class Defaults에서 `bUseRelativeSpringDamper`를 끄면 기존 `UpdateSpringDamper_MLS` / `_Upgrade` 경로로 돌아갑니다. A/B 비교에 쓰세요.
- 다만 `SpringDamper_f` 수정은 두 경로 모두에 적용됩니다.
- 기존 함수는 지우지 않았습니다.

## 4. 튜닝 시 주의

- 기존 DataTable 값(`HalfLife`, `DampingRatio`, `DamperScale`)은 float 오류가 섞인 결과를 보고 맞춘 값일 수 있습니다. 실제 플레이로 다시 확인하세요.
- 구조체 기본값인 `HalfLife = 1.0`이면, 낙하 가속 중 오프셋이 약 780 cm × 0.03 ≈ 23 cm로 매우 커집니다. 손 흔들림 용도로는 보통 HalfLife 0.08~0.2 정도가 적당합니다.
- 착지 때 손이 내려앉는 정도는 대략 `ΔV / (e · y)` × `DamperScale`입니다.
  - 예: 종단 속도 3000에서 착지, HalfLife 0.1 → 약 80 cm × 0.03 ≈ 2.4 cm
  - 너무 크면 `DamperScale.Z`나 HalfLife를 줄이세요.

## 5. 변경 파일

| 파일 | 변경 |
|---|---|
| `Source/.../Public/Animations/PlayerCharacterAnimInstance.h` | `bUseRelativeSpringDamper`, `SpringDamperResetDeltaTime`, 상대 스프링 상태, `UpdateSpringDamper_Relative`, `ResetSpringDamperRelative` 추가 |
| `Source/.../Private/Animations/PlayerCharacterAnimInstance.cpp` | `SpringDamper_f` 정밀도 수정, `UpdateSpringDamper_Relative` 추가, `NativeUpdateAnimation` 분기 추가 |
