[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 5. Spring Damper

`SpringDamper_f`는 스웨이, 달리기 전환, 맨손 전환, 손 위치에 모두 쓰이는 핵심 함수다.

## 5.1 운동 방정식

목표 위치(Position) $g$와 목표 속도(Velocity) $q$를 따라가는 감쇠 스프링(Damped Spring)의 운동 방정식(Equation of Motion)은 다음과 같다.

$$
\ddot x = s\,(g - x) + d\,(q - \dot x)
$$

$s$는 강성(Stiffness, 목표로 당기는 힘), $d$는 감쇠(Damping, 속도 차이를 줄이는 힘)다.

정리하면 $\ddot x + d\dot x + s(x - c) = 0$이 되고, 여기서 평형점(Equilibrium Point)과 감쇠율(Decay Rate)은 다음과 같다.

$$
c = g + \frac{d\,q}{s}, \qquad y = \frac{d}{2}
$$

한 프레임 동안 $g$와 $q$를 상수로 보고 이 방정식을 정확히 푼다.

## 5.2 사용하기 쉬운 매개변수

강성과 감쇠를 직접 정하는 대신 반감기(Half-life) $h$와 감쇠비(Damping Ratio) $\zeta$를 입력받아 변환한다.

$$
d = \frac{4\ln 2}{h + 10^{-5}}, \qquad s = \left(\frac{d}{2\zeta}\right)^2
$$

$10^{-5}$는 0으로 나누는 일을 막는 값이다.

**반감기는 정확한 절반 시간이 아니라 근삿값이다.** 정지 상태에서 놓았을 때 실제로 절반이 되는 시간은 다음과 같다.

| $\zeta$ | 실제 절반 시간 | 목표를 넘어가는 양 |
|---|---|---|
| 1.0 | $1.21h$ | 없음 |
| 0.7 | $0.72h$ | 4.6% |
| 0.65 | $0.65h$ | 6.8% |

## 5.3 세 가지 해

특성방정식(Characteristic Equation) $r^2 + dr + s = 0$의 판별식(Discriminant)에 따라 해가 달라진다.

$$
D = s - \frac{d^2}{4}
$$

아래에서 $j_0 = x_0 - c$다.

**임계 감쇠(Critical Damping)** ($D \approx 0$, $\zeta = 1$). 넘어가지 않으면서 가장 빠르게 도달한다.

$$
j_1 = v_0 + j_0 y
$$
$$
x(t) = (j_0 + j_1 t)\,e^{-yt} + c, \qquad v(t) = \bigl(j_1 - y(j_0 + j_1 t)\bigr)\,e^{-yt}
$$

**미감쇠(Underdamping)** ($D > 0$, $\zeta < 1$). 조금 넘어갔다가 돌아온다.

$$
w = \sqrt{D}, \qquad j_1 = \frac{v_0 + y j_0}{w}
$$
$$
x(t) = e^{-yt}(j_0\cos wt + j_1 \sin wt) + c
$$
$$
v(t) = e^{-yt}\bigl((w j_1 - y j_0)\cos wt - (w j_0 + y j_1)\sin wt\bigr)
$$

**과감쇠(Overdamping)** ($D < 0$, $\zeta > 1$). 진동 없이 느리게 도달한다.

$$
y_0 = \frac{d + \sqrt{d^2 - 4s}}{2}, \qquad y_1 = \frac{d - \sqrt{d^2 - 4s}}{2}
$$
$$
j_1 = \frac{(c - x_0)y_0 - v_0}{y_1 - y_0}, \qquad j_0 = x_0 - j_1 - c
$$
$$
x(t) = j_0 e^{-y_0 t} + j_1 e^{-y_1 t} + c
$$

과감쇠 식의 $j_0$만은 위에서 정의한 값이 아니라 여기서 다시 구한 값이다.

## 5.4 정확한 해를 쓰는 이유

$v \mathrel{+}= a\Delta t,\; x \mathrel{+}= v\Delta t$처럼 적분(Integration)하면 프레임이 길 때 값이 커지며 발산(Divergence)할 수 있다. 이 함수는 해를 직접 계산하므로 프레임 길이에 상관없이 안정적이다.

목표가 고정되어 있으면 0.15초를 한 번에 계산해도, 30번으로 나눠 계산해도 결과가 0.384984로 같다.

## 5.5 정밀도 처리

$\zeta = 1$이면 이론상 $D = 0$이지만 실제 계산에는 반올림 오차(Rounding Error)가 남는다. 이 값을 미감쇠나 과감쇠로 처리하면 거의 0인 $w$로 나누게 된다. 그래서 double로 계산하고, $|D| \le 10^{-4} s$면 임계 감쇠로 처리한다. 자세한 경위는 `SpringDamper_FallJitter.md`에 있다.

## 5.6 이전 버전

`SpringDamper`(벡터 버전)는 $s$와 $d$를 직접 받고 $e^{-x}$를 다음 식으로 근사한다.

$$
e^{-x} \approx \frac{1}{1 + x + 0.48x^2 + 0.235x^3}
$$

`bUseDampingRatio`가 꺼져 있을 때만 쓰이며 **현재 설정에서는 실행되지 않는다.**

---

이전: [4. 보간: 지수 감쇠](04_Interpolation.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [6. 손 위치 스프링 (`UpdateSpringDamper_Relative`)](06_HandPositionSpring.md)
