[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 3. 회전과 Transform 행렬

## 3.1 Transform의 구성

`FTransform`은 4×4 행렬(Matrix)이 아니라 세 값을 따로 저장한다.

$$
T = (q,\; t,\; s) \qquad q: \text{회전 쿼터니언},\; t: \text{이동},\; s: \text{크기}
$$

점(Point) $p$는 크기(Scale), 회전(Rotation), 이동(Translation) 순서로 변환된다.

$$
T(p) = R(q)\,(s \odot p) + t
$$

같은 내용을 열벡터(Column Vector) 기준의 4×4 행렬로 쓰면 다음과 같다.

$$
M_T = \begin{pmatrix} R\,\mathrm{diag}(s) & t \\ 0 & 1 \end{pmatrix},
\qquad
\begin{pmatrix} p' \\ 1 \end{pmatrix} = M_T \begin{pmatrix} p \\ 1 \end{pmatrix}
$$

엔진의 `FMatrix`는 행벡터(Row Vector)를 쓰므로 위 행렬의 전치(Transpose) 형태로 저장되어 있다. 이 문서의 수식은 모두 열벡터 기준이다.

행렬이 회전이나 좌표계 변환을 나타내는 원리는 [18장](18_LinearTransformation.md)에서 설명한다.

## 3.2 쿼터니언

여기서는 이후에 쓰는 식만 정리한다. 원리와 유도, 계산 예시는 [17장](17_Quaternion.md)에 있다.

축 $\hat n$을 중심으로 $\theta$만큼 도는 회전은 다음과 같다.

$$
q = \left(\hat n \sin\tfrac{\theta}{2},\; \cos\tfrac{\theta}{2}\right) = (\vec u,\; w)
$$

엔진은 행렬을 만들지 않고 벡터(Vector)를 바로 회전한다 (`TQuat::RotateVector`).

$$
\vec t = 2\,(\vec u \times \vec v), \qquad \vec v' = \vec v + w\,\vec t + \vec u \times \vec t
$$

두 회전의 곱은 **오른쪽이 먼저** 적용된다.

$$
q_2 q_1 : \; q_1 \text{을 적용한 뒤 } q_2 \text{를 적용}
$$

역회전(Inverse Rotation)은 $\vec u$의 부호만 바꾼 $q^{-1} = (-\vec u,\; w)$다.

## 3.3 Rotator를 행렬로

$R(P, Y, R)$은 **고정된 부모 축**을 기준으로 Roll, Pitch, Yaw 순서로 적용된다. 자기 축을 기준으로 보면 순서가 반대다([19.2절](19_GimbalLock.md#192-세-각도를-어떤-축으로-적용하는가)). [2.1절](02_CoordinateSystems.md#21-언리얼의-기본-규칙)의 부호 차이 때문에 Pitch와 Roll에 마이너스가 붙는다.

$$
R = R_z(Y)\; R_y(-P)\; R_x(-R)
$$

펼치면 다음과 같다. $c_P = \cos P$, $s_P = \sin P$와 같이 줄여 썼다.

$$
R = \begin{pmatrix}
c_P c_Y & s_R s_P c_Y - c_R s_Y & -(c_R s_P c_Y + s_R s_Y) \\
c_P s_Y & s_R s_P s_Y + c_R c_Y & c_Y s_R - c_R s_P s_Y \\
s_P & -s_R c_P & c_R c_P
\end{pmatrix}
$$

각 열은 회전된 X, Y, Z축의 방향이다. 첫 열 $(c_P c_Y,\; c_P s_Y,\; s_P)$가 총구가 향하는 방향과 같은 '앞' 벡터다.

## 3.4 Transform의 곱셈

`FTransform`의 `A * B`는 쿼터니언(Quaternion)과 반대로 **왼쪽이 먼저** 적용된다.

$$
(A * B)(p) = B(A(p))
$$

크기가 1이라면 성분은 다음과 같다.

$$
q_{A*B} = q_B\, q_A, \qquad t_{A*B} = R(q_B)\, t_A + t_B
$$

열벡터 행렬로 쓰면 $M_{A*B} = M_B M_A$다.

| 코드 | 먼저 적용되는 것 |
|---|---|
| `FTransform A * B` | A (왼쪽) |
| `FQuat A * B` | B (오른쪽) |

자식에서 부모로 올라가는 순서로 왼쪽부터 쓴다고 기억하면 된다. 물체를 이동하고 회전시킬 때의 순서는 [23장](23_Object_Transform.md)에서 자세히 설명한다.

```cpp
HandWorld = HandInSight * SightWorld;   // 손 → 조준 소켓 → 월드
```

## 3.5 상대 Transform

`A.GetRelativeTransform(B)`는 **B에서 본 A**를 구한다.

$$
A_{rel} = A * B^{-1}, \qquad q_{rel} = q_B^{-1} q_A, \qquad t_{rel} = R(q_B)^{-1}(t_A - t_B)
$$

따라서 `A_rel * B = A`가 항상 성립한다. 이 코드는 World에서 받은 값을 Component로 옮길 때 이 함수를 쓴다.

## 3.6 위치와 벡터의 차이

| 함수 | 계산 | 쓰는 대상 |
|---|---|---|
| `TransformPosition` | $R(s \odot p) + t$ | 위치 |
| `InverseTransformPosition` | $(R^{-1}(p - t)) \oslash s$ | 위치 |
| `TransformVectorNoScale` | $R v$ | 속도, 오프셋 |
| `InverseTransformVectorNoScale` | $R^{-1} v$ | 속도, 오프셋 |

점과 벡터의 차이는 [21장](21_Point_vs_Vector.md)에서 자세히 설명한다.

속도나 오프셋에는 원점이 없으므로 이동 $t$를 더하면 안 된다.

## 3.7 Slerp

ADS 자세와 흔들림의 회전은 구면 선형 보간(Spherical Linear Interpolation)으로 섞는다.

$$
\mathrm{slerp}(q_0, q_1, \alpha) = \frac{\sin((1-\alpha)\Omega)}{\sin\Omega}\, q_0 + \frac{\sin(\alpha\Omega)}{\sin\Omega}\, q_1, \qquad \cos\Omega = q_0 \cdot q_1
$$

내적(Dot Product)이 음수면 한쪽 부호를 뒤집어 짧은 쪽으로 돈다. Rotator의 세 각도를 따로 보간(Interpolation)할 때와 달리 하나의 축을 중심으로 일정하게 회전한다.

---

이전: [2. 좌표계](02_CoordinateSystems.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [4. 보간: 지수 감쇠](04_Interpolation.md)
