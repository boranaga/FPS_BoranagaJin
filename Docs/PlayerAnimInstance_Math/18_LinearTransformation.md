[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 18. 선형변환, 표현행렬, 기저변환행렬

[2장](02_CoordinateSystems.md)의 좌표계 변환, [3장](03_Rotation_Transform.md)의 행렬, [9장](09_PivotTransform.md)의 피벗 변환은 모두 이 세 개념으로 설명된다.

| 개념 | 한 줄 설명 | 이 코드의 예 |
|---|---|---|
| 선형변환(Linear Transformation) | 벡터를 다른 벡터로 바꾸는 규칙 | 총을 위로 10° 돌린다 |
| 표현행렬(Matrix Representation) | 그 규칙을 **특정 기저(Basis)에서** 숫자로 적은 것 | Camera 축으로 적은 10° 회전 행렬 |
| 기저변환행렬(Change-of-Basis Matrix) | 벡터는 그대로 두고 **좌표를 읽는 축을** 바꾸는 것 | Component 좌표를 Camera 좌표로 |

## 18.1 기저와 좌표

공간의 모든 벡터를 한 가지 방법으로만 조합해 만들 수 있는 벡터 묶음을 **기저**라고 한다. 3차원에서는 같은 평면에 놓이지 않은 벡터 세 개다.

기저 $B = \{\vec b_1, \vec b_2, \vec b_3\}$로 벡터를 만들 때 필요한 계수(Coefficient)가 **좌표**(Coordinates)다.

$$
\vec v = c_1\vec b_1 + c_2\vec b_2 + c_3\vec b_3
\quad\Longleftrightarrow\quad
[\vec v]_B = \begin{pmatrix} c_1 \\ c_2 \\ c_3 \end{pmatrix}
$$

$\vec v$는 공간에 있는 화살표 자체이고, $[\vec v]_B$는 그것을 $B$의 축으로 잰 숫자다. **기저가 바뀌면 숫자는 바뀌지만 화살표는 바뀌지 않는다.** `FVector`에는 숫자만 들어 있고 어떤 기저로 잰 값인지는 적혀 있지 않으므로, 코드를 읽는 사람이 구분해야 한다. 숫자로 적은 $[\vec v]_B$를 **좌표벡터**라고 하며, [24장](24_Coordinate_Vector.md)에서 자세히 설명한다.

이 문서의 Component 축($C$)과 Camera 축($V$), 손의 축($H$)은 모두 기저다. 길이가 1이고 서로 수직이므로 **정규직교기저**(Orthonormal Basis)라고 한다.

## 18.2 선형변환

다음 두 조건을 만족하는 변환 $T$를 **선형변환**이라고 한다.

$$
T(\vec u + \vec v) = T(\vec u) + T(\vec v), \qquad T(k\vec v) = k\,T(\vec v)
$$

더한 뒤 변환해도, 변환한 뒤 더해도 결과가 같다는 뜻이다. $k = 0$을 넣으면 $T(\vec 0) = \vec 0$이므로 **원점은 움직이지 않는다.** 격자로 보면 직선은 직선으로 남고 간격도 고르게 유지된다.

![선형변환과 이동](Images/13_linear_transform.png)

| 계산 | 선형인가 | 이유 |
|---|---|---|
| 회전 $R\vec v$ | 예 | |
| `DamperScale`을 곱하기 | 예 | 축마다 상수를 곱한다 |
| 이동 $\vec v + t$ | 아니요 | 원점이 움직인다 |
| `Clamp` | 아니요 | 한계를 넘으면 비율이 깨진다 |
| [6.5절](06_HandPositionSpring.md#65-위치-변화에-따른-손의-회전)의 $\arctan$ | 아니요 | 두 배 움직여도 각도는 두 배가 아니다 |

**이동을 다루는 방법.** 회전에 이동을 더한 $R\vec v + t$를 **아핀변환**(Affine Transformation)이라고 한다. 좌표에 1을 하나 덧붙이면 4차원의 선형변환이 되어 행렬 하나로 쓸 수 있다.

$$
\begin{pmatrix} R & t \\ 0 & 1 \end{pmatrix}\begin{pmatrix} \vec v \\ 1 \end{pmatrix} = \begin{pmatrix} R\vec v + t \\ 1 \end{pmatrix}
$$

덧붙인 값이 1이면 이동이 적용되고, 0이면 사라진다. [3.6절](03_Rotation_Transform.md#36-위치와-벡터의-차이)에서 위치에는 `TransformPosition`, 방향에는 `TransformVector`를 쓰는 것이 이 차이다.

## 18.3 표현행렬

선형변환은 **기저 벡터가 어디로 가는지만 알면 전부 정해진다.** $\vec v = c_1\vec b_1 + c_2\vec b_2 + c_3\vec b_3$에 선형성(Linearity)을 적용하면 다음과 같기 때문이다.

$$
T(\vec v) = c_1 T(\vec b_1) + c_2 T(\vec b_2) + c_3 T(\vec b_3)
$$

기저 벡터의 결과를 좌표로 적어 **열로 나란히 세운 것**이 표현행렬이다.

$$
[T]_B = \Bigl(\; [T\vec b_1]_B \;\Big|\; [T\vec b_2]_B \;\Big|\; [T\vec b_3]_B \;\Bigr), \qquad [T\vec v]_B = [T]_B\,[\vec v]_B
$$

**예시: Camera 축에서 Pitch +10°의 행렬 만들기.**

1. X(앞)는 위로 들려 (0.985, 0, 0.174)가 된다.
2. Y(오른쪽)는 회전축이므로 (0, 1, 0) 그대로다.
3. Z(위)는 뒤로 넘어가 (-0.174, 0, 0.985)가 된다.

세 결과를 열로 세운다.

$$
[T]_V = \begin{pmatrix} 0.985 & 0 & -0.174 \\ 0 & 1 & 0 \\ 0.174 & 0 & 0.985 \end{pmatrix}
$$

[3.3절](03_Rotation_Transform.md#33-rotator를-행렬로)의 큰 행렬도 같은 방법으로 만든 것이며, 그래서 각 열이 회전된 축의 방향이다.

## 18.4 합성, 역변환, 행렬식

**합성은 행렬의 곱이다.** $S$를 한 뒤 $T$를 하면 $[T]_B\,[S]_B$다. 행렬 곱셈의 정의가 이렇게 생긴 이유는 변환의 합성과 맞추기 위해서다.

**행렬식(Determinant)은 부피가 변하는 비율이다.**

| 변환 | 행렬식 | 의미 |
|---|---|---|
| 회전 | 1 | 크기와 방향 관계가 그대로다 |
| 거울 반사(Reflection) | -1 | 왼손과 오른손이 뒤바뀐다 |
| 손 스프링의 축 배율 $\mathrm{diag}(0,\, 0.01,\, 0.5)$ | 0 | 한 방향이 납작해진다 |

행렬식이 0이면 **되돌릴 수 없다.** 손 스프링은 앞뒤 성분을 버리므로([6.2절](06_HandPositionSpring.md#62-한-프레임의-계산)) 화면에 나온 손 위치만으로는 원래 오프셋을 알아낼 수 없다. 코드가 배율을 적용하기 전의 값을 상태로 따로 저장하는 것이 맞는 방식이다.

## 18.5 기저변환행렬

같은 벡터를 $C$로 읽은 좌표에서 $V$로 읽은 좌표를 구하는 행렬을 $P_{V\leftarrow C}$라고 쓴다.

$$
[\vec v]_V = P_{V\leftarrow C}\,[\vec v]_C
$$

**만드는 방법.** $C$의 축을 하나씩 $V$로 읽어서 열로 세운다.

$$
P_{V\leftarrow C} = \Bigl(\; [\vec c_1]_V \;\Big|\; [\vec c_2]_V \;\Big|\; [\vec c_3]_V \;\Bigr)
$$

Component의 X는 화면 왼쪽, Y는 앞, Z는 위다. Camera 축으로 읽으면 각각 (0, -1, 0), (1, 0, 0), (0, 0, 1)이므로 다음과 같다.

$$
P_{V\leftarrow C} = \begin{pmatrix} 0 & 1 & 0 \\ -1 & 0 & 0 \\ 0 & 0 & 1 \end{pmatrix}
$$

[2.5절](02_CoordinateSystems.md#25-component와-camera의-변환)에서 쓴 행렬이 바로 이것이다.

**예시.** Component 좌표가 (3, 4, 0)인 벡터를 Camera 좌표로 읽으면 (4, -3, 0)이다. 앞으로 4, 왼쪽으로 3이라는 사실은 변하지 않았다.

![같은 벡터를 다른 기저로 읽기](Images/14_change_of_basis.png)

**반대 방향은 역행렬이다.** 두 기저가 정규직교기저이면 전치만 하면 된다.

$$
P_{C\leftarrow V} = P_{V\leftarrow C}^{-1} = P_{V\leftarrow C}^{\,T}
$$

**여러 기저를 거칠 때는 이어서 곱한다.** 가운데 기호가 서로 맞아야 한다.

$$
P_{V\leftarrow H} = P_{V\leftarrow C}\;P_{C\leftarrow H}
$$

> 책에 따라 "$B$에서 $B'$로의 기저변환행렬"이 이 행렬을 뜻하기도 하고 그 역행렬을 뜻하기도 한다. 기저 벡터가 바뀌는 방향과 좌표가 바뀌는 방향이 서로 반대이기 때문이다. 이 문서는 항상 **좌표가 바뀌는 방향**을 화살표로 적는다.

## 18.6 본의 회전은 기저변환행렬이다

`hand_r`의 회전을 행렬로 쓰면 각 열은 손의 X, Y, Z축을 Component 좌표로 읽은 것이다. [18.5절](#185-기저변환행렬)의 방법 그대로이므로 이 행렬은 $P_{C\leftarrow H}$, 즉 **손 좌표를 Component 좌표로 바꾸는 행렬**이다. 소총 서기 자세의 값은 다음과 같다.

$$
P_{C\leftarrow H} = \begin{pmatrix} 0.017 & 0.926 & 0.377 \\ -0.990 & 0.068 & -0.122 \\ -0.139 & -0.371 & 0.918 \end{pmatrix}
$$

손 기준으로 X 방향 5cm인 반동을 Component로 바꾸면 첫 열의 5배인 (0.09, -4.95, -0.70)이다. Component의 -Y는 화면 뒤쪽이므로 총이 뒤로 약 5cm 밀린다. [8.3절](08_ArmRecoil.md#83-손-기준으로-합성)의 $R(q_{spring})\,\vec C$가 하는 일이다.

**한 행렬의 두 가지 의미.** 같은 행렬을 두 가지로 읽을 수 있다.

| 해석 | 움직이는 것 | 예 |
|---|---|---|
| 선형변환 | 벡터가 움직이고 축은 그대로 | 총을 10° 돌린다 |
| 기저변환(Change of Basis) | 축이 바뀌고 벡터는 그대로 | 손 좌표를 Component 좌표로 읽는다 |

계산은 똑같으므로 코드만 보고는 구분할 수 없다. 입력과 출력이 **같은 공간의 값이면 선형변환, 다른 공간의 값이면 기저변환**이라고 보면 된다.

## 18.7 같은 변환을 다른 기저에서 나타내기

선형변환은 하나인데 기저를 바꾸면 표현행렬은 달라진다. 두 행렬 사이에는 다음 관계가 있다.

$$
[T]_C = P_{C\leftarrow V}\;[T]_V\;P_{V\leftarrow C}
$$

오른쪽부터 읽으면 세 단계다. Component 좌표를 Camera 좌표로 바꾸고, Camera 축에서 변환한 뒤, 다시 Component 좌표로 되돌린다.

![같은 회전을 다른 기저에서 나타내기](Images/15_similarity_transform.png)

이런 관계를 **닮음변환**(Similarity Transformation)이라고 한다. $R_P = P_{C\leftarrow V}$, $R_O = [T]_V$로 놓으면 **[9장](09_PivotTransform.md)의 $R_P R_O R_P^{-1}$과 같은 식**이다. [17.9절](17_Quaternion.md#179-역회전과-상대-회전)의 $p\,o\,p^{-1}$은 이것을 쿼터니언으로 쓴 것이다.

**예시.** [18.3절](#183-표현행렬)의 Camera Pitch +10° 행렬을 Component 기저로 바꾸면 다음과 같다.

$$
[T]_C = \begin{pmatrix} 1 & 0 & 0 \\ 0 & 0.985 & -0.174 \\ 0 & 0.174 & 0.985 \end{pmatrix}
$$

숫자는 달라졌지만 총구가 위로 10° 들리는 같은 회전이다. 각도의 이름도 기저에 따라 달라진다.

| Camera 축에서 | Component 축에서 |
|---|---|
| Pitch +10° (위로 들림) | Roll -10° |
| Yaw +10° (오른쪽으로 돎) | Yaw +10° |
| Roll +10° (오른쪽으로 기욺) | Pitch +10° |

**Camera 기준의 설정 값을 변환 없이 Component에서 쓰면 Pitch와 Roll이 뒤바뀐다.**

## 18.8 기저를 바꿔도 변하지 않는 값

닮음변환을 해도 변하지 않는 값은 변환 자체의 성질이다.

- **행렬식**: 회전이면 항상 1이다.
- **대각합(Trace)**: 회전 각도를 알려 준다.

$$
\mathrm{tr}(R) = 1 + 2\cos\theta
$$

- **회전축**: $R\hat n = \hat n$을 만족하는 벡터, 즉 고윳값(Eigenvalue)이 1인 고유벡터(Eigenvector)다. 좌표는 기저에 따라 달라지지만 가리키는 방향은 같다.

소총의 달리기 자세 (-20°, -50°, -30°)로 확인하면 Camera 기저와 Component 기저에서 대각합이 모두 1.843이고, 회전 각도는 65.1°다.

## 18.9 원점까지 바꾸기: Transform

지금까지는 축의 방향만 바꿨다. 위치를 다룰 때는 원점도 함께 바꿔야 한다.

$$
[p]_V = P_{V\leftarrow C}\,[p]_C + [o_C]_V
$$

$[o_C]_V$는 Camera에서 본 Component의 원점 (10, 0, -168)이다. 소총 손 위치 (-17, 10, 140)을 넣으면 (10, 17, 140) + (10, 0, -168) = (20, 17, -28)로 [2.5절](02_CoordinateSystems.md#25-component와-camera의-변환)의 결과와 같다.

4×4 행렬로 묶으면 `FTransform`이 된다.

$$
M_{V\leftarrow C} = \begin{pmatrix} P_{V\leftarrow C} & [o_C]_V \\ 0 & 1 \end{pmatrix}
$$

이 관점에서 컴포넌트의 Transform은 **자식 좌표를 부모 좌표로 바꾸는 기저변환**이다. `FTransform`은 왼쪽이 먼저 적용되므로 코드에서는 행렬과 반대 순서로 쓴다.

```cpp
// 행렬:       M(W←H) = M(W←S) · M(S←H)
// FTransform: 왼쪽부터 손 → 조준 소켓 → 월드
HandWorld = HandInSight * SightWorld;
```

## 18.10 왼팔과 오른팔의 축

[2.4절](02_CoordinateSystems.md#24-팔-본의-로컬-축)에서 두 팔의 축이 서로 반대라고 했다. 실제 본의 값으로 계산하면 다음 관계가 정확히 성립한다.

$$
R_{right} = -M\,R_{left}, \qquad M = \mathrm{diag}(-1,\, 1,\, 1)
$$

$M$은 좌우를 뒤집는 거울 반사로 행렬식이 -1이다. 반사만 하면 왼손 좌표계가 오른손 좌표계(Right-handed Coordinate System)로 바뀌어 회전으로 쓸 수 없다. 여기에 -1을 한 번 더 곱하면(3차원에서 행렬식 -1) 전체 행렬식이 +1이 되어 올바른 회전이 된다.

따라서 왼팔의 값을 오른팔에 옮기려면 로컬 **이동**의 부호를 세 축 모두 바꾸면 되고, 로컬 **회전**은 그대로 쓰면 된다.

## 18.11 공간이 아닌 곳의 선형변환

선형변환은 좌표에만 쓰이지 않는다.

**Spring Damper.** 목표가 고정되어 있으면 [5장](05_SpringDamper.md)의 해는 $(x - c,\; v)$에 대한 선형변환이다. 임계 감쇠의 표현행렬은 다음과 같다.

$$
\begin{pmatrix} x' - c \\ v' \end{pmatrix} = e^{-y\Delta t}\begin{pmatrix} 1 + y\Delta t & \Delta t \\ -y^2\Delta t & 1 - y\Delta t \end{pmatrix}\begin{pmatrix} x - c \\ v \end{pmatrix}
$$

$\Delta t$를 두 번 진행하는 것은 이 행렬을 두 번 곱하는 것이고, 그 결과는 $2\Delta t$의 행렬과 같다. [5.4절](05_SpringDamper.md#54-정확한-해를-쓰는-이유)에서 프레임을 나눠도 결과가 같았던 이유다.

**선형 회귀 필터.** [7.2절](07_LinearRegressionFilter.md#72-가중치로-본-의미)의 가중치 10개는 10차원 벡터를 숫자 하나로 바꾸는 1×10 표현행렬이다.

## 18.12 코드와 연결해 보기

| 코드 | 개념 | 식 |
|---|---|---|
| `TransformVectorNoScale` | 기저변환 | $P_{\text{부모}\leftarrow\text{자식}}\,\vec v$ |
| `InverseTransformVectorNoScale` | 반대 방향의 기저변환 | $P^{T}\,\vec v$ |
| `TransformPosition` | 원점까지 포함한 기저변환 | $P\,p + o$ |
| `GetRelativeTransform` | 부모를 바꾸는 기저변환 | $M_{B\leftarrow W}\,M_{W\leftarrow A}$ |
| `UpdateSpringDamper_Relative` | World → Actor 기저변환 후 축별 계산 | $R_A^{-1}\,\vec r$ |
| `ApplySprintToRightHand` | 닮음변환 | $R_P R_O R_P^{-1}$ |

손 위치 스프링이 World에서 Actor 축으로 바꾼 뒤 계산하는 이유도 여기에 있다. `DamperScale`은 몸의 좌우와 위아래에 맞춘 배율이므로 **그 배율이 대각행렬(Diagonal Matrix)이 되는 기저**에서 곱해야 한다. World 축에서 바로 곱하면 캐릭터가 바라보는 방향에 따라 흔들림이 달라진다.

## 18.13 자주 하는 실수

1. **다른 기저의 좌표를 더한다.** Camera 기준 오프셋을 Component 위치에 바로 더하면 앞으로 보낼 값이 왼쪽으로 간다. 먼저 기저를 맞춘다.
2. **방향에 원점 이동을 적용한다.** 속도와 오프셋에는 `TransformVector` 계열을 쓴다.
3. **역행렬 대신 전치를 항상 쓴다.** 크기 조절이 섞이면 전치는 역행렬이 아니다.
4. **행과 열을 혼동한다.** `FMatrix`는 행벡터 방식이므로 축이 열이 아니라 행에 들어 있고, 곱하는 순서도 이 문서의 수식과 반대다.

---

이전: [17. 쿼터니언 자세히](17_Quaternion.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [19. FRotator와 짐벌 락 자세히](19_GimbalLock.md)
