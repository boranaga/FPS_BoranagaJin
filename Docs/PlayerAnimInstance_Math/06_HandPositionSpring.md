[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 6. 손 위치 스프링 (`UpdateSpringDamper_Relative`)

점프, 착지, 출발, 정지할 때 손이 몸보다 늦게 따라오는 움직임을 만든다.

## 6.1 차이만 시뮬레이션한다

손의 월드 위치를 $x$, 소켓 목표를 $g$, 몸의 속도를 $q$라고 하자. 위치와 속도 대신 목표와의 차이를 상태로 저장한다.

$$
r = x - g, \qquad u = \dot x - q
$$

목표가 몸과 함께 움직이면 $\dot g = q$이므로, [5.1절](05_SpringDamper.md#51-운동-방정식)의 식은 다음과 같이 바뀐다.

$$
\dot r = u, \qquad \dot u = -s\,r - d\,u - \dot q
$$

**속도 $q$ 자체는 사라지고 가속도(Acceleration) $\dot q$만 남는다.** 그래서 아무리 빠르게 움직여도 등속이면 손이 소켓에 정확히 머문다. 월드 좌표의 큰 수를 다루지 않으므로 정밀도 문제도 줄어든다.

## 6.2 한 프레임의 계산

**1단계. 목표를 몸 기준으로 구한다.** 축 방향은 World를 유지한다.

$$
G_n = T_{Mesh}(p_{socket}) - t_{Actor}
$$

**2단계. 이번 프레임의 변화를 반대로 넣는다.**

$$
r \leftarrow r - (G_n - G_{n-1}), \qquad u \leftarrow u - (q_n - q_{n-1})
$$

첫 식은 카메라가 움직여 소켓이 이동했을 때 손을 제자리에 남긴다. 둘째 식은 몸의 속도가 변했을 때 손이 이전 속도를 유지하게 한다.

**3단계. Actor 축으로 바꿔 축마다 스프링을 적용한다.** 목표는 0이다.

$$
r_A = R_A^{-1} r, \quad u_A = R_A^{-1} u \;\;\longrightarrow\;\; \text{SpringDamper\_f}(r_A, u_A, 0, 0, \zeta, h, \Delta t)
$$

**4단계. 화면에 적용할 만큼 줄인다.** `DamperScale`을 곱하고 앞뒤 방향은 버린다.

$$
o = r_A \odot (0,\; 0.01,\; 0.5)
$$

앞뒤는 `ConvertedPos.X = GoalPos.X`로 제거된다. 테이블의 X 값 0.01은 쓰이지 않는다.

**5단계. 결과를 Component 공간으로 옮긴다.**

$$
p_C = T_{Mesh}^{-1}\bigl(T_{Actor}(g_A + o)\bigr)
$$

프레임 간격이 0.25초를 넘으면 큰 변화를 적분하지 않고 상태를 초기화한다.

## 6.3 현재 설정에서의 크기

`DT_PlayerAnim`의 값은 $\zeta = 1$, $h = 0.1$이다. 따라서 $d \approx 27.7$, $s \approx 192$, $y \approx 13.9$다.

**일정하게 가속할 때.** 힘이 균형을 이루는 지점에서 멈춘다.

$$
r_\infty = -\frac{a}{s}
$$

1500 cm/s²로 떨어지면 $r_\infty = +7.8$cm, 화면에서는 절반인 약 3.9cm만큼 손이 위로 뜬다.

**속도가 갑자기 변할 때.** 임계 감쇠 스프링에 초기 속도(Initial Velocity) $v_0$를 주면 $x(t) = v_0\,t\,e^{-yt}$이고, 최대는 $t = 1/y$에서 나온다.

$$
x_{max} = \frac{v_0}{e\,y}
$$

1000 cm/s로 떨어지다 멈추면 약 0.07초 뒤 $-26.5$cm, 화면에서는 약 13cm만큼 손이 아래로 내려간다. 낙하 중에 떠 있던 양과 [7장](07_LinearRegressionFilter.md)의 필터는 빼고 계산한 값이다.

## 6.4 부호 정리

| 상황 | 몸의 속도 변화 | 손의 움직임 |
|---|---|---|
| 점프 시작 | 위로 | 아래로 처진다 |
| 낙하 가속 | 아래로 | 위로 뜬다 |
| 착지 | 위로 (멈춤) | 아래로 내려간다 |
| 오른쪽으로 출발 | 오른쪽 | 왼쪽으로 밀린다 |

## 6.5 위치 변화에 따른 손의 회전

손이 움직이면 총도 함께 기울어지도록 회전을 더한다. 소켓에서 뒤로 20cm 떨어진 가상의 점을 축으로 삼는다. Component 공간에서 앞은 +Y다.

$$
\vec D = p_C - \bigl(p_{socket} + (0, -20, 0)\bigr)
$$

손이 제자리에 있으면 $\vec D = (0, 20, 0)$이고 회전은 없다. 손이 움직이면 $\vec D$가 향하는 쪽으로 돌린다.

$$
\psi = -\arctan\frac{D_x}{D_y}, \qquad
\theta = \arctan\frac{D_z}{\sqrt{D_x^2 + D_y^2}}, \qquad
\phi = 0.3\,(p_{socket,x} - p_{C,x})
$$

| 회전 | 축 (Component) | 화면에서의 의미 |
|---|---|---|
| $\psi$ | Z | 좌우로 돌림 |
| $\theta$ | X | 위아래로 돌림 |
| $\phi$ | Y (앞) | 좌우로 기울임 |

최종 회전은 다음과 같다. 오른쪽부터 적용된다.

$$
q = q_Y(\phi)\; q_X(\theta)\; q_Z(\psi)\; q_{socket}
$$

새 회전을 왼쪽에 곱했으므로 손의 축이 아니라 **Component 축**을 기준으로 돈다.

![손의 위치 변화와 회전](Images/07_offset_to_rotation.png)

- 손이 2cm 내려가면 $\theta = \arctan(-2/20) \approx -5.7°$다.
- $\phi$의 0.3은 cm당 라디안(Radian)이다. 1cm에 약 17°로 매우 크지만, 좌우 이동에 0.01이 곱해져 있어 실제 값은 작다. **좌우 `DamperScale`을 키우면 기울기가 급격히 커진다.**

---

이전: [5. Spring Damper](05_SpringDamper.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [7. 선형 회귀 필터 (MLS)](07_LinearRegressionFilter.md)
