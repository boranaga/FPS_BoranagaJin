[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 17. 쿼터니언 자세히

[3.2절](03_Rotation_Transform.md#32-쿼터니언)의 내용을 처음부터 풀어 쓴 장이다. 2차원 회전에서 시작해 엔진의 계산식까지 이어진다.

## 17.1 왜 필요한가

회전은 세 각도(Rotator)로도 나타낼 수 있지만 두 가지 문제가 있다.

**짐벌 락(Gimbal Lock).** Yaw는 항상 부모의 Z축으로, Roll은 물체의 현재 X축으로 돈다. Pitch가 90°가 되면 물체의 X축이 부모의 Z축과 겹쳐서, 세 값으로 두 방향의 회전만 만들 수 있다. 무엇이 회전하는지, 축이 왜 겹치는지는 [19장](19_GimbalLock.md)에서 자세히 설명한다.

![짐벌 락](Images/11_gimbal_lock.png)

실제로 (Pitch 90°, Yaw 30°, Roll 0°)과 (Pitch 90°, Yaw 0°, Roll -30°)은 숫자는 다르지만 완전히 같은 회전이다.

**합성(Composition)과 보간.** 두 회전을 이어서 적용한 결과는 각도끼리 더한 값과 다르다. 각도를 따로 보간해도 중간 자세가 최단 경로에서 벗어난다.

| 방식 | 값의 개수 | 합성 | 보간 | 사람이 읽기 |
|---|---|---|---|---|
| Rotator | 3 | 어렵다 | 경로가 휜다 | 쉽다 |
| 회전 행렬 | 9 | 곱셈 | 어렵다 | 어렵다 |
| 쿼터니언 | 4 | 곱셈 | Slerp | 어렵다 |

그래서 설정 값은 Rotator로 입력받고, 계산은 쿼터니언으로 한다.

## 17.2 2차원 회전에서 시작하기

복소수(Complex Number) $i$는 $i^2 = -1$을 만족한다. 점 $(x, y)$를 $x + yi$로 쓰고 $\cos\theta + i\sin\theta$를 곱하면 $\theta$만큼 회전한다.

$$
(\cos\theta + i\sin\theta)(x + yi) = (x\cos\theta - y\sin\theta) + (x\sin\theta + y\cos\theta)\,i
$$

**회전이 곱셈 한 번으로 바뀐다.** 쿼터니언은 이 생각을 3차원으로 넓힌 것이다. 3차원에는 회전할 수 있는 평면(Plane)이 세 개 있으므로 허수(Imaginary Number)도 세 개가 필요하다.

## 17.3 정의와 곱셈

$$
q = xi + yj + zk + w = (\vec u,\; w), \qquad \vec u = (x, y, z)
$$

세 허수는 다음 규칙을 따른다.

$$
i^2 = j^2 = k^2 = -1, \qquad ij = k,\;\; jk = i,\;\; ki = j, \qquad ji = -k,\;\; kj = -i,\;\; ik = -j
$$

$ij$와 $ji$의 부호가 다르다. **곱하는 순서를 바꾸면 결과가 달라진다**는 뜻이며, 3차원 회전의 성질과 같다.

이 규칙으로 두 쿼터니언을 전개해서 정리하면 내적과 외적(Cross Product)이 나온다.

$$
q_a q_b = \bigl(\; w_a\vec u_b + w_b\vec u_a + \vec u_a \times \vec u_b,\;\; w_a w_b - \vec u_a \cdot \vec u_b \;\bigr)
$$

순서에 따라 결과가 달라지는 부분은 외적 $\vec u_a \times \vec u_b$ 하나다. 두 회전의 축이 같으면 외적이 0이므로 순서를 바꿔도 된다.

## 17.4 단위 쿼터니언과 회전

회전에는 길이(Norm)가 1인 쿼터니언만 쓴다. 이를 단위 쿼터니언(Unit Quaternion)이라고 한다.

$$
x^2 + y^2 + z^2 + w^2 = 1
$$

축 $\hat n$을 중심으로 $\theta$만큼 도는 회전은 다음과 같다.

$$
q = \left(\hat n\sin\tfrac\theta2,\;\; \cos\tfrac\theta2\right)
$$

$(x, y, z)$는 **회전축(Axis of Rotation)의 방향**, $w$는 **얼마나 조금 돌았는지**를 나타낸다.

| 회전 | $w$ | $(x, y, z)$의 길이 |
|---|---|---|
| 0° (Identity) | 1 | 0 |
| 90° | 0.707 | 0.707 |
| 180° | 0 | 1 |

거꾸로 쿼터니언에서 각도와 축을 구할 수도 있다.

$$
\theta = 2\arccos w, \qquad \hat n = \frac{\vec u}{\sin(\theta/2)}
$$

**예시.** 소총 서기 자세의 손 회전은 (Pitch -8°, Yaw -89°, Roll 22°)이고, 쿼터니언으로는 (-0.088, 0.182, -0.677, 0.708)이다. 풀어 보면 축 (-0.124, 0.258, -0.958)을 중심으로 89.9° 도는 **한 번의 회전**이다. 축이 거의 -Z이므로 대부분이 Yaw라는 것을 알 수 있다.

## 17.5 벡터를 회전하는 방법

벡터 $\vec v$를 $w = 0$인 쿼터니언 $(\vec v, 0)$으로 보고 양쪽에서 곱한다.

$$
(\vec v', 0) = q\,(\vec v, 0)\,q^{-1}
$$

## 17.6 왜 각도의 절반을 쓰는가

벡터를 축과 나란한 부분 $\vec v_\parallel$과 수직인 부분 $\vec v_\perp$로 나눠 보면 알 수 있다.

![쿼터니언이 벡터를 회전하는 방법](Images/10_quaternion_half_angle.png)

- **수직인 부분**: 왼쪽에 $q$를 곱하면 $\theta/2$만큼 돌고, 오른쪽에 $q^{-1}$을 곱하면 같은 방향으로 $\theta/2$만큼 더 돈다. 합쳐서 $\theta$다.
- **나란한 부분**: 왼쪽 곱셈이 만든 변화를 오른쪽 곱셈이 되돌려서 그대로 남는다.

왼쪽에만 곱하면 나란한 부분이 $w$ 성분으로 새어 나가 3차원 벡터가 아니게 된다. 예를 들어 (1, 0, 1)에 Yaw 90° 쿼터니언을 왼쪽에만 곱하면 (0.707, 0.707, 0.707, **-0.707**)이 된다. 오른쪽까지 곱해야 (0, 1, 1, **0**)으로 올바른 벡터가 나온다.

양쪽에서 두 번 곱하므로 쿼터니언에는 절반의 각도를 넣어야 한다.

## 17.7 엔진의 계산식

$q\,v\,q^{-1}$을 전개하면 로드리게스 회전 공식(Rodrigues' Rotation Formula)이 된다.

$$
\vec v' = \vec v\cos\theta + (\hat n \times \vec v)\sin\theta + \hat n(\hat n \cdot \vec v)(1 - \cos\theta)
$$

엔진은 같은 결과를 외적 두 번으로 구한다.

$$
\vec t = 2(\vec u \times \vec v), \qquad \vec v' = \vec v + w\vec t + \vec u \times \vec t
$$

**손으로 계산해 보기.** (1, 0, 0)을 Yaw 90°로 돌린다. $\vec u = (0, 0, 0.707)$, $w = 0.707$이다.

1. $\vec t = 2\,(0, 0, 0.707) \times (1, 0, 0) = (0, 1.414, 0)$
2. $w\vec t = (0, 1, 0)$
3. $\vec u \times \vec t = (0, 0, 0.707) \times (0, 1.414, 0) = (-1, 0, 0)$
4. $\vec v' = (1, 0, 0) + (0, 1, 0) + (-1, 0, 0) = (0, 1, 0)$

앞을 보던 벡터가 오른쪽(+Y)을 향한다.

## 17.8 회전의 합성

$q_1$로 돌린 다음 $q_2$로 돌리면 다음과 같다.

$$
q_2\,(q_1\,v\,q_1^{-1})\,q_2^{-1} = (q_2 q_1)\,v\,(q_2 q_1)^{-1}
$$

따라서 합친 회전은 $q_2 q_1$이고, 벡터에 가까운 **오른쪽이 먼저** 적용된다.

| 식 | 앞 벡터 (1, 0, 0)의 결과 |
|---|---|
| Yaw 90° × Pitch 90° | (0, 0, 1) 위 |
| Pitch 90° × Yaw 90° | (0, 1, 0) 오른쪽 |

첫째 식은 먼저 위로 들린 뒤 Z축으로 돌기 때문에 위를 향한 채 남는다. 둘째 식은 먼저 오른쪽으로 돈 뒤 Y축으로 돌기 때문에 오른쪽을 향한 채 남는다.

같은 식을 두 가지로 읽을 수 있다.

| 곱하는 위치 | 의미 | 이 코드의 예 |
|---|---|---|
| $q_{new}\,q$ (왼쪽) | 바깥(부모) 축을 기준으로 추가 회전 | 손 위치 스프링의 기울기 ([6.5절](06_HandPositionSpring.md#65-위치-변화에-따른-손의-회전)) |
| $q\,q_{new}$ (오른쪽) | 자기 축을 기준으로 추가 회전 | 팔 반동 ([8.3절](08_ArmRecoil.md#83-손-기준으로-합성)) |

## 17.9 역회전과 상대 회전

단위 쿼터니언의 역은 축만 뒤집으면 된다. 행렬처럼 역행렬(Inverse Matrix)을 구할 필요가 없다.

$$
q^{-1} = (-\vec u,\; w), \qquad q\,q^{-1} = (0, 0, 0, 1)
$$

$a$에서 $b$로 가는 회전도 곱셈으로 구한다.

$$
\Delta_{parent} = b\,a^{-1}, \qquad \Delta_{local} = a^{-1}\,b
$$

첫째는 부모 축, 둘째는 $a$의 축을 기준으로 한 차이다. [3.5절](03_Rotation_Transform.md#35-상대-transform)의 `GetRelativeTransform`이 쓰는 $q_B^{-1}q_A$는 둘째 형태다.

[9장](09_PivotTransform.md)의 $R_P R_O R_P^{-1}$도 쿼터니언으로 쓰면 $p\,o\,p^{-1}$다. 이 식은 **회전 각도는 그대로 두고 축만 $p$로 돌린다.** 카메라 기준으로 만든 회전을 Component 기준으로 옮길 수 있는 이유다.

## 17.10 $q$와 $-q$는 같은 회전

$q\,v\,q^{-1}$에서 $q$의 부호를 모두 바꾸면 마이너스가 두 번 곱해져 사라진다.

$$
(-q)\,v\,(-q)^{-1} = q\,v\,q^{-1}
$$

모든 회전에는 쿼터니언이 두 개씩 있다. 그래서 다음 두 가지를 주의해야 한다.

- 비교할 때 네 성분이 같은지만 보면 안 된다. $|q_a \cdot q_b|$가 1에 가까운지 본다.
- 보간할 때 $q_a \cdot q_b < 0$이면 한쪽 부호를 바꿔야 짧은 쪽으로 돈다. 예를 들어 Yaw 350°의 쿼터니언은 Identity와의 내적이 -0.996이다. 부호를 바꾸지 않으면 350°를 돌고, 바꾸면 10°만 돈다. `FQuat::Slerp`는 이 처리를 해 준다.

두 회전 사이의 각도는 다음과 같다.

$$
\theta = 2\arccos|q_a \cdot q_b|
$$

## 17.11 Slerp

단위 쿼터니언은 4차원 구면(Sphere) 위의 점이다. 두 점을 직선으로 이어 나누면(Lerp, Linear Interpolation) 구면 위에서는 가운데가 빠르고 양 끝이 느려진다. Slerp는 호(Arc)를 따라 같은 각도로 나눈다.

![Lerp와 Slerp의 차이](Images/12_lerp_slerp.png)

$$
\mathrm{slerp}(q_0, q_1, \alpha) = \frac{\sin((1-\alpha)\Omega)}{\sin\Omega}q_0 + \frac{\sin(\alpha\Omega)}{\sin\Omega}q_1
$$

$\Omega$가 아주 작으면 $\sin\Omega$로 나눌 수 없으므로, 엔진은 내적이 0.9999 이상일 때 Lerp로 바꾼다.

**Rotator 보간과 비교.** 소총 서기 자세에서 달리기 자세까지의 회전은 65.1°다. 세 각도를 따로 절반씩 보간한 자세와 Slerp의 중간 자세는 4.5° 차이가 난다. 이 정도는 눈에 잘 띄지 않지만 회전이 커질수록 차이도 커진다.

## 17.12 Rotator, 행렬과의 변환

**Rotator에서 쿼터니언으로.** 세 회전을 곱한다. [2.1절](02_CoordinateSystems.md#21-언리얼의-기본-규칙)의 부호 차이 때문에 Pitch와 Roll에 마이너스가 붙는다.

$$
q = q_Z(Y)\; q_Y(-P)\; q_X(-R)
$$

전개한 결과가 엔진의 `FRotator::Quaternion()`이다. $S$와 $C$는 **절반 각도**의 사인(Sine)과 코사인(Cosine)이다.

$$
\begin{aligned}
x &= C_R S_P S_Y - S_R C_P C_Y \\
y &= -C_R S_P C_Y - S_R C_P S_Y \\
z &= C_R C_P S_Y - S_R S_P C_Y \\
w &= C_R C_P C_Y + S_R S_P S_Y
\end{aligned}
$$

**쿼터니언에서 행렬로.**

$$
R = \begin{pmatrix}
1 - 2(y^2 + z^2) & 2(xy - wz) & 2(xz + wy) \\
2(xy + wz) & 1 - 2(x^2 + z^2) & 2(yz - wx) \\
2(xz - wy) & 2(yz + wx) & 1 - 2(x^2 + y^2)
\end{pmatrix}
$$

**쿼터니언에서 Rotator로.** 결과가 하나로 정해지지 않는다. Pitch가 ±90°에 가까우면 엔진은 Roll을 0으로 두고 나머지를 Yaw에 넣는다. Rotator로 바꿨다가 다시 쿼터니언으로 바꿔도 회전은 같지만, 각도 숫자는 처음과 다를 수 있다.

## 17.13 정규화

곱셈을 반복하면 반올림 오차가 쌓여 길이가 1에서 조금씩 벗어난다. 그때는 길이로 나눈다.

$$
q \leftarrow \frac{q}{|q|}
$$

이 클래스는 매 프레임 설정 값과 카메라에서 회전을 새로 구하고, 이전 프레임의 값을 이어 쓰는 부분도 Rotator를 거쳐 다시 만든다. 그래서 오차가 계속 쌓이지 않는다.

## 17.14 이 클래스에서 쓰는 곳

| 코드 | 쿼터니언 식 | 장 |
|---|---|---|
| `UpdateSpringDamper_Relative` | $q_Y\,q_X\,q_Z\,q_{socket}$ | 6.5 |
| `ConvertRecoilValueFrame` | $q_{spring}\,q_{recoil}$ | 8.3 |
| `ApplySprintToRightHand`, `ApplySwayToRightHand` | $p\,o\,p^{-1}\,h$ | 9 |
| `ApplyAdsToRightHand` | $\mathrm{slerp}(q_{hip}, q_{ads}, \alpha)$ | 11.3 |
| `ApplyCameraBobToRightHand`, `UpdateBareHandSwing` | $\mathrm{slerp}(I, q_{bob}, f)$ | 10.5, 13 |

손 소켓 전환(`UpdateRightHandSocket`)과 팔 반동의 보간은 쿼터니언이 아니라 Rotator를 쓴다.

## 17.15 자주 하는 실수

1. **순서를 반대로 쓴다.** `FQuat`은 오른쪽이 먼저, `FTransform`은 왼쪽이 먼저다.
2. **각도에 도를 넣는다.** `FQuat(축, 각도)`는 라디안을 받는다. 도는 `FMath::DegreesToRadians`로 바꾼다.
3. **축의 길이가 1이 아니다.** 축을 정규화하지 않으면 결과가 회전이 아니게 된다.
4. **Pitch와 Roll의 부호를 같게 본다.** Y축과 X축의 양수 회전은 각각 Pitch와 Roll의 반대다.
5. **큰 회전의 Rotator를 더하거나 뺀다.** 차이는 $b\,a^{-1}$로 구한다. [15장](15_Improvements.md) 3번이 이 경우다.

---

이전: [16. 함수별 찾아보기](16_FunctionIndex.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [18. 선형변환, 표현행렬, 기저변환행렬](18_LinearTransformation.md)
