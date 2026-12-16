[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 8. 팔 반동

## 8.1 목표와 현재값

발사할 때마다 무작위 반동을 목표 $T$에 더한다.

$$
T \leftarrow T + \mathrm{rand}(A\,m_{min},\; A\,m_{max})
$$

매 프레임 현재값 $C$는 목표를 따라가고, 목표는 0으로 돌아간다.

$$
\dot C = k_s(T - C), \qquad \dot T = -k_r T
$$

두 번의 지수 감쇠가 이어진 구조다. 한 발을 쏘았을 때의 해는 다음과 같다.

$$
C(t) = T_0\,\frac{k_s}{k_s - k_r}\left(e^{-k_r t} - e^{-k_s t}\right), \qquad
t_{peak} = \frac{\ln(k_r / k_s)}{k_r - k_s}
$$

## 8.2 설정한 값의 일부만 나타난다

소총은 $k_s = 10$ (`RecoilSpeed`), $k_r = 40$ (`RecoilRecoverSpeed`)이다. 목표가 현재값보다 4배 빨리 사라지므로 손은 설정한 반동에 도달하지 못한다.

| 프레임 | 실제 최댓값 (설정값 대비) |
|---|---|
| 30fps | 33.3% |
| 60fps | 19.4% |
| 120fps | 17.2% |
| 240fps | 16.4% |
| 이론값 | 15.7% |

예를 들어 뒤로 20cm의 반동을 설정해도 60fps에서 약 3.9cm만 나타난다. **프레임 속도가 낮을수록 반동이 커 보이는 것도 이 식 때문이다.**

## 8.3 손 기준으로 합성

반동은 손의 축을 기준으로 적용한다 (`ConvertRecoilValueFrame`).

$$
q_{out} = q_{spring}\; q_{recoil}, \qquad
p_{out} = R(q_{spring})\,\vec C + p_{spring}
$$

이는 `RecoilTransform * SpringTransform`과 같다. 반동 회전을 오른쪽에 곱했으므로 총이 어느 방향을 향해도 같은 손 기준 방향으로 밀린다. 소총의 손 X축은 화면 뒤쪽을 향하므로(Component에서 (0.02, -0.99, -0.14)) `Recoil_Vec.X`가 양수면 총이 뒤로 밀린다.

[6.5절](06_HandPositionSpring.md#65-위치-변화에-따른-손의-회전)과 비교하면 곱하는 위치의 차이를 알 수 있다.

| 식 | 회전 축 |
|---|---|
| $q_{new}\, q$ (왼쪽) | 부모 공간, 여기서는 Component |
| $q\, q_{new}$ (오른쪽) | 자기 자신의 축, 여기서는 손 |

---

이전: [7. 선형 회귀 필터 (MLS)](07_LinearRegressionFilter.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [9. 피벗 기준 변환](09_PivotTransform.md)
