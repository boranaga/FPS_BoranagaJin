[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 4. 보간: 지수 감쇠

`FInterpTo`, `VInterpTo`, `RInterpTo`는 모두 같은 식이다.

$$
x_{n+1} = x_n + (g - x_n)\cdot \mathrm{clamp}(k\,\Delta t,\; 0,\; 1)
$$

매 프레임 남은 거리의 일정 비율을 줄인다. 이런 움직임을 지수 감쇠(Exponential Decay)라고 한다. 연속 시간에서는 다음 미분방정식(Differential Equation)에 해당한다.

$$
\dot x = k(g - x) \;\;\Rightarrow\;\; x(t) = g + (x_0 - g)\,e^{-kt}
$$

- 시간 상수(Time Constant)는 $1/k$초다. $k = 10$이면 0.1초 뒤 약 37%가 남는다.
- 처음에 빠르고 끝에서 느려지며, 목표를 넘어가지 않는다.
- 속도 상태가 없어서 목표가 갑자기 바뀌면 속도도 갑자기 바뀐다. 관성(Inertia)이 필요한 곳에는 [5장](05_SpringDamper.md)의 스프링을 쓴다.

**프레임 속도에 따른 차이.** 코드의 식은 $e^{-k\Delta t} \approx 1 - k\Delta t$ 근사이므로 결과가 조금 다르다. $k = 10$, 0.1초 뒤에 남는 비율은 다음과 같다.

| 프레임 | 남는 비율 |
|---|---|
| 30fps | 29.6% |
| 60fps | 33.5% |
| 144fps | 35.5% |
| 이론값 | 36.8% |

`RInterpTo`는 두 Rotator의 차이를 -180°~180°로 정규화(Normalization)한 뒤 Pitch, Yaw, Roll을 각각 보간한다. 각 축은 가까운 쪽으로 돌지만 전체 회전 경로가 최단 경로인 것은 아니다.

| 사용처 | $k$ |
|---|---|
| 손 소켓 전환 (`UpdateRightHandSocket`) | 10 |
| ADS 알파 | 12 |
| 시선 회전 속도 평활(Smoothing) | 20 |
| 지면 가중치(Weight), 무기 사용 중 가중치 | 10, 15 |
| 반동 적용, 반동 회복 | 테이블 (소총 10, 40) |

---

이전: [3. 회전과 Transform 행렬](03_Rotation_Transform.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [5. Spring Damper](05_SpringDamper.md)
