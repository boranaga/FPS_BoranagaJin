# TryStepUp 작동 방식

> 대상 코드: `Source/FPS_BoranagaJin/Private/Characters/Player/PlayerMovementCollision.cpp`
> `UPlayerMovementComponent::TryStepUp` (311행 부근), 호출부 `MoveWithCollisions` (259행 부근)
> 작성일: 2026-12-11 (문턱 걸림 수정 1번, A 방식, 최소 전진 거리 반영 후 기준)

---

## 1. 한 줄 요약

플레이어가 걷다가 **걸을 수 없는 면(벽, 턱의 옆면)** 에 부딪히면, 캡슐을 **위로 들어 올림 → 앞으로 밀기 → 아래로 내리기** 의 3단계 이동을 시험 삼아 해 봅니다. 그 결과가 "낮은 턱 위의 걸을 수 있는 바닥"이면 이동을 확정하고, 아니면 전부 되돌립니다.

엔진의 `UCharacterMovementComponent::StepUp`과 같은 개념이지만, 이 프로젝트는 CMC를 쓰지 않고 이 함수로 직접 구현합니다.

---

## 2. 호출되는 위치와 조건

`TryStepUp`은 `MoveWithCollisions` 안에서만 호출됩니다.

```text
매 틱 PerformMovement
 └─ MoveWithCollisions(Delta, bAllowStep)
      bAllowStep = (상태 == EMS_Move) && IsGrounded()
      for Iteration = 0..2
          SafeMoveUpdatedComponent(Remaining)      ← 수평 이동 스윕
          충돌 없음 → 종료
          Remaining *= (1 - Hit.Time)              ← 남은 이동량
          if (Iteration == 0 && bAllowStep && !IsWalkableFloorHit(Hit))
              if (TryStepUp(Hit, Remaining)) return  ← ★ 성공하면 이번 틱 이동 끝
          (실패 시) 충돌면으로 속도/남은 이동량을 깎음(Clip)
```

중요한 점은 다음과 같습니다.

| 항목 | 내용 |
|---|---|
| 첫 충돌에서만 시도 | `Iteration == 0` 일 때만 스텝을 시도합니다. 두 번째 충돌부터는 시도하지 않습니다. |
| Move 상태에서만 | 슬라이드, 공중, 벽달리기 중에는 스텝하지 않습니다. |
| 실패하면 막힘 | 실패하면 293~299행에서 충돌 법선을 **수평으로 눌러서** 클립합니다. 그래서 경사로처럼 타고 올라가지 못하고 그 방향 속도가 0이 됩니다. |
| 성공하면 즉시 종료 | 남은 반복과 클립을 하지 않으므로 속도가 유지됩니다. |

---

## 3. 전체 흐름도

```mermaid
flowchart TD
    A[수평 이동 중 걸을 수 없는 면과 충돌] --> B{사전 조건 통과?}
    B -- 아니오 --> X0[false 반환<br/>되돌릴 것 없음]
    B -- 예 --> C[기준 바닥 BasePoint 결정<br/>라인트레이스 우선, 실패 시 스윕 결과]
    C --> D[1단계: 위로 Lift 만큼 스윕]
    D -- 막힘 --> R1[Revert #1]
    D -- 통과 --> E[2단계: 앞으로 StepForward 만큼 스윕]
    E -- 원래 거리도 못 감 --> R2[Revert #2]
    E -- 통과 --> F[3단계: 아래로 Lift + GroundSnapDistance 만큼 스윕]
    F -- 걸을 수 없는 면 --> R3[Revert #3]
    F -- 걸을 수 있는 면 --> G{높이 검사}
    G -- 범위 밖 --> R4[Revert #4]
    G -- 범위 안 --> H{새 위치 바닥 재검사}
    H -- 실패 --> R5[Revert #5]
    H -- 성공 --> OK[이동 확정, true 반환]
```

`FScopedMovementUpdate StepScope(..., DeferredUpdates)` 범위 안에서 3단계 이동을 하므로, `RevertMove()`를 부르면 세 번의 이동이 **한 번에 원위치**됩니다. 실패해도 오버랩 이벤트나 위치가 남지 않습니다.

---

## 4. 단계별 설명

### 4.0 사전 조건 (315~321행)

다음 중 하나라도 해당하면 아무것도 하지 않고 `false`를 반환합니다.

| 조건 | 의미 |
|---|---|
| `MaxStepHeight <= 0` | 스텝 기능 꺼짐 |
| `!GroundInfo.bWalkableFloor` 또는 `FloorDistance > GroundContactTolerance` | 지금 바닥에 붙어 있지 않음 |
| `GetContinuousExternalVelocity().Z > 1` | 상승 기류 같은 외부 힘으로 떠오르는 중 |
| `BarrierHit.ImpactNormal.Z < -0.01` | 천장이나 아래를 향한 면(머리 위 장애물) |
| `Input.WorldInputDir` ≈ 0 | 입력 없이 관성으로 밀려 들어감 |
| `CanCharacterStepUp == false` | 그 컴포넌트가 밟을 수 없다고 설정됨(투사체 등) |
| `Forward` ≈ 0 또는 `Forward · ImpactNormal >= 0` | 앞으로 갈 이동량이 없거나, 벽에서 멀어지는 방향 |

여기서 `Forward = (RemainingDelta.X, RemainingDelta.Y, 0)` 이고, 이번 틱에 **남은 수평 이동량**입니다.

### 4.1 기준 바닥(BasePoint) 결정 (329~348행)

스텝 높이를 "어디서부터" 잴지 정합니다.

**문제가 됐던 상황.** 캡슐 아래쪽 반구가 문턱 모서리에 닿아 있으면, 바닥 스윕(`QueryGround`)이 아래 바닥보다 **문턱 모서리를 먼저** 바닥으로 잡습니다. 그러면 기준점과 착지점이 모두 문턱 모서리가 되어 높이가 0으로 계산됩니다.

```text
           캡슐 축
              │
         .----│----.
        /     │     \
       |      │      |        ← 반구 (반경 R)
        \     │     /●  ← 스윕이 잡은 "바닥" = 문턱 모서리 (잘못된 기준점)
         '----│---'  ┌──────────────
              │      │   문턱 (높이 h)
  ════════════●══════┘═══════════════
              ↑
        라인트레이스가 잡은 진짜 바닥 (올바른 기준점)
```

**해결 방법.** 캡슐 중심에서 바로 아래로 라인트레이스를 쏩니다.

- 트레이스 구간: `Start` → `Start − Z·(HalfHeight + GroundSnapDistance + 1)`
- 트레이스 채널: 캡슐의 오브젝트 타입과 `InitCollisionParams` 응답(캡슐이 실제로 막히는 대상과 동일)
- 채택 조건(모두 만족해야 함):
  1. 시작부터 겹친 상태가 아님 (`!bStartPenetrating`)
  2. 걸을 수 있는 면 (`IsWalkableFloorHit`)
  3. 캡슐 바닥과의 거리 `BottomZ − ImpactPoint.Z ≤ GroundSnapDistance`

3번 조건 때문에, **진짜로 높은 턱 끝에 반구만 걸치고 서 있는 경우**(축 아래가 한참 낮은 경우)에는 트레이스 결과를 버리고 예전 스윕 결과를 씁니다. 이 경우를 바꾸면 "턱 위에 걸쳐 섰다가 다음 계단으로 오르기"가 새로 막힐 수 있기 때문입니다.

`bBaseFromTrace`는 어느 쪽을 썼는지 기록하고, 로그에 출력됩니다.

### 4.2 1단계: 위로 들어 올리기 (349~360행)

$$
\text{Lift} = \text{MaxStepHeight} + \text{GroundContactTolerance} + 0.5
$$

기본값 기준으로 30 + 2.5 + 0.5 = **33 cm** 입니다.

캡슐을 위로 `Lift`만큼 스윕합니다. **조금이라도 막히면 실패(#1)** 합니다. 엔진 CMC는 부분적으로만 올라가도 진행하지만, 이 구현은 전부 올라가야 합니다.

> 캡슐 키가 180 cm(반높이 90)이므로, 리프트 중에는 캡슐 꼭대기가 바닥에서 약 **213 cm**까지 올라갑니다. 문 상인방이 이보다 낮으면 문턱이 아무리 낮아도 #1로 실패합니다.

### 4.3 2단계: 앞으로 밀기 (361~379행)

$$
\text{MinStepForward} = 0.1 \times R_{capsule}
$$

$$
\text{StepForward} =
\begin{cases}
\hat{F} \cdot \text{MinStepForward} & \text{if } |F| < \text{MinStepForward} \\
F & \text{otherwise}
\end{cases}
$$

($F$ = `Forward`, $\hat F$ = 같은 방향의 단위 벡터, 캡슐 반경 40 기준 MinStepForward = **4 cm**)

**최소 거리가 필요한 이유.** 스텝이 한 번 실패하면 `MoveWithCollisions`가 수평 속도를 0으로 깎습니다. 그래서 다음 틱의 이동량은 가속만큼만 생깁니다.

$$
|F| \approx \text{Acceleration} \cdot \Delta t^2 = 8000 \times (1/60)^2 \approx 2.2\ \text{cm}
$$

이 정도로는 캡슐 축이 문턱 모서리를 넘어가지 못합니다.

**성공 조건:**
- 시작부터 겹치지 않음
- 높이(Z)가 변하지 않음 (수평 이동이므로)
- 실제 전진량 `ForwardTravel ≥ |F| − 0.01`

즉 **늘린 부분**(|F| ~ MinStepForward)은 벽에 막혀 덜 가도 괜찮지만, **원래 이동량** |F| 만큼은 반드시 가야 합니다.

```text
 측면도 (1, 2단계)

        ┌───┐ ── ── ┐
   ②→   │   │   →   │ ← 리프트 후 앞으로 StepForward
        │   │       │
   ①↑   │   │       │
        └───┘ ── ── ┘
        ┌───┐       ┌─────────────
        │   │ ●     │ 문턱
 ═══════└───┘═══════┘═════════════
       Start
```

### 4.4 3단계: 아래로 내리기 (380~393행)

$$
\text{DownDistance} = \text{Lift} + \text{GroundSnapDistance}
$$

기본값 기준 33 + 8 = **41 cm** 아래로 스윕합니다. 원래 바닥보다 최대 `GroundSnapDistance`만큼 더 낮은 곳까지 찾습니다.

**실패(#3) 조건:**
- 닿은 면이 걸을 수 없음 (`IsWalkableFloorHit == false`)
- 닿은 컴포넌트를 밟을 수 없음
- 기준 법선이 수평에 가까움 (`BaseNormal.Z ≤ ε`, 나눗셈 보호)

**걸을 수 있는 면의 정의:**

$$
\text{ImpactNormal}.z \ge \cos(\text{MaxWalkableFloorAngle}) \quad\text{and}\quad \text{Normal}.z > 0
$$

기본 50°이면 $\cos 50° \approx 0.643$ 입니다.

### 4.5 높이 검사 (394~405행)

착지점 $P_{down}$ 이 기준 바닥 평면에서 얼마나 위에 있는지를 **수직 거리**로 잽니다.

$$
\text{Height} = \frac{(P_{down} - P_{base}) \cdot \hat n_{base}}{\hat n_{base}.z}
$$

- 평평한 바닥($\hat n = (0,0,1)$)이면 $\text{Height} = P_{down}.z - P_{base}.z$ 입니다.
- 경사면이면 기준 바닥 평면을 착지점 아래까지 연장했을 때의 **수직 높이 차**입니다. 그래서 오르막을 걷는 중에도 "경사 때문에 높아진 만큼"은 스텝 높이로 세지 않습니다.

```text
       P_down ●
              ┆ ← Height (수직)
  ────────────┼──────────  ← 기준 바닥 평면을 연장한 선
   P_base ●  ╱ n_base
```

캡슐 상승량: $\text{Rise} = \text{End}.z - \text{Start}.z$

**실패(#4) 조건 (하나라도 해당):**

| 조건 | 의미 |
|---|---|
| $\text{Height} \le 0.1$ **그리고** $\text{Rise} \le 0.1$ | 올라간 게 없음 (스텝이 아님) |
| $\text{Height} > \text{MaxStepHeight} + 0.1$ | 턱이 너무 높음 |
| $\text{Rise} > \text{MaxStepHeight} + \text{GroundContactTolerance}$ | 캡슐이 너무 많이 올라감 |

첫 번째 조건은 수정 1번으로 바뀐 부분입니다. 예전에는 `Height ≤ 0.1`만으로 거부했는데, 4.1의 잘못된 기준점 문제 때문에 실제로는 올라갔는데도 거부되었습니다. 이제는 둘 다 0 근처일 때만 거부합니다.

### 4.6 새 위치 바닥 재검사 (406~414행)

착지 위치 `End`에서 `QueryGround(End, GroundContactTolerance)`로 바닥을 다시 확인합니다. 걸을 수 있고 거리가 `GroundContactTolerance` 이내여야 합니다. 실패하면 #5입니다. 3단계 스윕이 모서리에 아슬아슬하게 걸친 경우를 걸러 줍니다.

### 4.7 확정 (415~420행)

- `bIsStepping = true` (이번 틱에 스텝했다는 진단용 플래그, 다음 틱에 초기화됨)
- 바닥 캐시 무효화 → 다음 `IsGrounded()`가 새 위치에서 다시 계산
- `true` 반환 → `MoveWithCollisions`가 즉시 종료되므로 **속도를 깎지 않음**

---

## 5. 문턱 모서리 기하 (왜 낮은 턱도 걸리는가)

캡슐 아래쪽은 반경 $R$의 반구입니다. 높이 $h$인 턱의 모서리에 반구가 닿을 때를 생각합니다.

```text
            C (반구 중심, 바닥에서 R 높이)
            ●
           ╱│
       R  ╱ │ R − h
         ╱  │
        ●───┘
   모서리   d
 (높이 h)
```

캡슐 축에서 모서리까지의 수평 거리:

$$
d = \sqrt{R^2 - (R-h)^2}
$$

접촉 법선의 Z 성분(접점에서 중심을 향하는 방향):

$$
n_z = \frac{R-h}{R}
$$

이 값이 $\cos(\text{MaxWalkableFloorAngle})$ 이상이면 엔진은 그 접촉을 "걸을 수 있는 경사"로 보고 스텝 없이 미끄러지듯 넘어갑니다.

$$
h \le R\,(1 - \cos 50°) = 40 \times 0.357 \approx 14.3\ \text{cm}
$$

다만 실제 충돌 결과의 `ImpactNormal`은 모서리에서 **수직 옆면의 법선**(z ≈ 0)으로 나오는 경우가 많습니다. 그러면 14 cm보다 낮은 턱도 "걸을 수 없는 면"이 되어 `TryStepUp`으로 넘어옵니다.

**캡슐이 모서리에 걸친 채 내려앉을 때의 상승량.** 축이 모서리보다 $x$ 만큼 앞(아직 넘지 못한 쪽)에 있으면:

$$
\text{Rise}(x) = h - \left(R - \sqrt{R^2 - x^2}\right), \quad 0 \le x \le d
$$

$x$가 클수록(덜 전진할수록) 상승량이 작습니다. 로그에서 `CapsuleRise`가 1~3 cm처럼 작게 나온 이유가 이것입니다. 최소 전진 거리가 $x$를 줄여서 한 번에 더 많이 올라가게 합니다.

---

## 6. 파라미터 정리

| 파라미터 | 기본값 | 출처 | TryStepUp에서의 역할 |
|---|---|---|---|
| `MaxStepHeight` | 30 cm | DT_PlayerMovement (`Ground.MaxStepHeight`) | 넘을 수 있는 최대 턱 높이. Lift 계산과 #4 검사에 사용. 0 이하면 스텝 비활성화 |
| `GroundContactTolerance` | 2.5 cm | DT_PlayerMovement | "바닥에 붙어 있다"고 보는 최대 거리. 사전 조건, Lift 여유분, #4 Rise 상한, #5 재검사에 사용 |
| `GroundSnapDistance` | 8 cm | DT_PlayerMovement | 3단계에서 원래 바닥보다 더 내려가 찾는 거리. 4.1 라인트레이스 길이와 채택 범위에도 사용 |
| `MaxWalkableFloorAngle` | 50° | DT_PlayerMovement | `MinWalkableFloorZ = cos(각도)`. 걸을 수 있는 면 판정 기준 |
| 캡슐 반경 `R` | 40 cm | `ACharacterPlayer` 생성자 | `MinStepForward = 0.1·R` |
| 캡슐 반높이 | 90 cm (앉으면 `CrouchCapsuleHalfHeight` 40) | 생성자 / DT | 라인트레이스 길이, 리프트 시 머리 높이 |
| `MinStepForward` 비율 | 0.1 | 코드 상수 (365행) | 최소 전진 거리. 크면 한 번에 넘지만 그 프레임 속도가 튐 |
| `Acceleration` | 8000 cm/s² | DT | 실패 후 다음 틱 전진량 ≈ Acceleration·Δt² 를 결정 |
| 0.5 (Lift 여유) | 0.5 cm | 코드 상수 | 리프트 높이에 더하는 작은 여유 |
| 0.1 (높이 허용 오차) | 0.1 cm | 코드 상수 | #4에서 "올라간 게 없다"고 볼 기준과 최대 높이 허용 오차 |

> 기본값은 코드 기본값입니다. 실제 게임에서는 `DT_PlayerMovement` 값이 `PlayerMovementSettings.cpp`에서 덮어씁니다. 테스트 로그상 현재 `MaxStepHeight = 30`, `GroundContactTolerance = 2.5` 입니다.

---

## 7. 수치 예시 (기본값, 60fps, 높이 10 cm 문턱)

| 값 | 계산 | 결과 |
|---|---|---|
| Lift | 30 + 2.5 + 0.5 | 33 cm |
| 리프트 중 머리 높이 | 180 + 33 | 약 213 cm |
| 최소 전진 거리 | 0.1 × 40 | 4 cm |
| 걷기 이동량/틱 | 600 cm/s ÷ 60 | 10 cm (최소 거리 미적용) |
| 막힌 후 이동량/틱 | 8000 ÷ 60² | 2.2 cm → 4 cm로 늘림 |
| 모서리 접촉 수평 거리 d | √(40² − 30²) | 26.5 cm |
| 아래로 찾는 거리 | 33 + 8 | 41 cm |
| 걸을 수 있는 최소 법선 Z | cos 50° | 0.643 |

---

## 8. 디버그 로그 대응표

카테고리 `LogPlayerStepUp` (파일 전용, `DEFINE_LOG_CATEGORY_STATIC`)

| 로그 | 단계 | 주로 의심할 원인 |
|---|---|---|
| `Revert #1 UpMove blocked` | 4.2 리프트 | 머리 위 장애물(문 상인방 등). `Reached`로 실제 올라간 높이 확인 |
| `Revert #2 ForwardMove blocked` | 4.3 전진 | 문설주 등 옆 장애물. `Travel`과 `Forward` 비교 |
| `Revert #3 DownHit not walkable` | 4.4 하강 | 착지면 경사, 법선 값, `CanStepUp` 설정 |
| `Revert #4 Height out of range` | 4.5 높이 | `StepHeight`, `CapsuleRise`, `BaseFromTrace`로 기준점 문제인지 높이 초과인지 구분 |
| `Revert #5 New ground invalid` | 4.6 재검사 | 모서리에 아슬아슬하게 걸친 착지 |
| `Committed` (Log 수준) | 4.7 성공 | `BaseFromTrace=1`이고 `StepHeight` ≈ 실제 턱 높이면 정상 |

아무 로그도 찍히지 않으면 4.0 사전 조건에서 빠진 것입니다(바닥 판정, 입력 없음, 첫 충돌이 아님 등).

---

## 9. 알려진 한계와 부작용

1. **리프트는 전부 올라가야 합니다.** 천장이 낮은 곳(문 상인방, 환기구 등)에서는 턱 높이와 상관없이 실패합니다(#1). CMC처럼 부분 리프트를 허용하는 것이 다음 개선 후보입니다.
2. **첫 충돌에서만 시도합니다.** 바닥이나 다른 벽에 먼저 닿은 틱에는 스텝하지 않습니다.
3. **슬라이드 중에는 스텝하지 않습니다.**
4. **스텝 성공 프레임의 속도 튐.** 최소 전진 거리 때문에 실제 이동량이 최대 4 cm 늘어납니다. `ActualVelocity`(= 이동량 ÷ Δt)가 그 한 프레임에 최대 약 240 cm/s(60fps 기준) 커질 수 있어서, 이 값을 쓰는 손 스프링 댐퍼나 카메라 흔들림이 살짝 튈 수 있습니다.
5. **`QueryGround`는 여전히 모서리를 바닥으로 오인할 수 있습니다.** `TryStepUp`의 기준점만 보정했고, `GroundInfo`/`GroundHit`(이동 방향 투영, IsGrounded 등)는 그대로입니다. 변경 범위가 넓어서 의도적으로 남겨 두었습니다.
