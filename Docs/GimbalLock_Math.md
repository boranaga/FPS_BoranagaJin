# 짐벌락의 수학적 원리

짐벌락(gimbal lock)은 순서가 정해진 세 축의 회전으로 자세를 표현할 때, 특정 자세에서 첫 번째와 세 번째 회전축이 같은 직선 위에 놓이는 현상이다. Z–Y–X 순서에서는 Pitch가 $+90^\circ$ 또는 $-90^\circ$일 때 발생한다. 이때 Yaw와 Roll을 바꾸는 두 입력이 같은 축의 회전에 기여하기 때문에, 세 각도의 변화로 만들어 낼 수 있는 순간 회전 방향은 두 개로 줄어든다.

## 1. 좌표계와 회전 순서

수학 유도에서는 **오른손 좌표계**, **열벡터**, **능동 회전**을 사용한다. 능동 회전은 좌표축을 고정하고 벡터 자체를 회전시킨다는 뜻이다. 회전행렬 $R$은 물체의 로컬 벡터를 월드 좌표로 옮긴다.

$$
\mathbf v_{\mathrm{world}}=R\,\mathbf v_{\mathrm{local}}
$$

| 기호 | 이름 | 회전축 |
| --- | --- | --- |
| $\psi$ | Yaw | 월드 $Z$축 |
| $\theta$ | Pitch | Yaw로 회전한 로컬 $Y$축 |
| $\phi$ | Roll | Yaw와 Pitch로 회전한 로컬 $X$축 |

위 표의 순서는 이동하는 축을 기준으로 Yaw → Pitch → Roll을 적용하는 **내재적 회전**이다. 같은 행렬을 고정 축 기준으로 해석하면 $X$ → $Y$ → $Z$ 순서로 벡터를 회전시킨다. 열벡터에 대한 행렬곱에서는 오른쪽 인자가 먼저 작용하므로 두 설명 모두 다음 식으로 이어진다.

$$
R(\phi,\theta,\psi)=R_z(\psi)R_y(\theta)R_x(\phi).
$$

이처럼 서로 다른 세 축을 쓰는 회전 순서를 Tait–Bryan 각이라고 한다. 본문에서는 실무에서 흔히 쓰는 오일러 각이라는 이름을 함께 사용한다. UE의 축과 부호 관례는 6절에서 별도로 다룬다.

## 2. 회전행렬에서 Yaw와 Roll이 합쳐지는 과정

$c_\alpha=\cos\alpha$, $s_\alpha=\sin\alpha$라고 두면 기본 회전행렬은 다음과 같다.

$$
R_x(\phi)=
\begin{bmatrix}
1&0&0\\
0&c_\phi&-s_\phi\\
0&s_\phi&c_\phi
\end{bmatrix},\quad
R_y(\theta)=
\begin{bmatrix}
c_\theta&0&s_\theta\\
0&1&0\\
-s_\theta&0&c_\theta
\end{bmatrix},\quad
R_z(\psi)=
\begin{bmatrix}
c_\psi&-s_\psi&0\\
s_\psi&c_\psi&0\\
0&0&1
\end{bmatrix}.
$$

$R_yR_x$를 계산한 뒤 왼쪽에서 $R_z$를 곱하면 다음 결과를 얻는다.

$$
R=
\begin{bmatrix}
c_\psi c_\theta & c_\psi s_\theta s_\phi-s_\psi c_\phi & c_\psi s_\theta c_\phi+s_\psi s_\phi\\
s_\psi c_\theta & s_\psi s_\theta s_\phi+c_\psi c_\phi & s_\psi s_\theta c_\phi-c_\psi s_\phi\\
-s_\theta & c_\theta s_\phi & c_\theta c_\phi
\end{bmatrix}.
$$

### Pitch가 $+90^\circ$일 때

$c_\theta=0$, $s_\theta=1$을 대입한다. 예를 들어 첫째 행 둘째 열은 $\cos\psi\sin\phi-\sin\psi\cos\phi=\sin(\phi-\psi)$가 된다. $\delta=\phi-\psi$라고 두면 전체 행렬은 다음과 같다.

$$
R_{+}=
\begin{bmatrix}
0&\sin\delta&\cos\delta\\
0&\cos\delta&-\sin\delta\\
-1&0&0
\end{bmatrix}.
$$

따라서 $(\mathrm{Yaw},\mathrm{Pitch},\mathrm{Roll})=(10^\circ,90^\circ,25^\circ)$와 $(40^\circ,90^\circ,55^\circ)$는 둘 다 $\delta=15^\circ$이므로 같은 자세를 나타낸다. Yaw와 Roll에 같은 값 $\lambda$를 더하면, $\lambda$의 크기에 관계없이 자세가 유지된다.

### Pitch가 $-90^\circ$일 때

이번에는 $c_\theta=0$, $s_\theta=-1$이다. $\sigma=\phi+\psi$라고 두면 다음과 같다.

$$
R_{-}=
\begin{bmatrix}
0&-\sin\sigma&-\cos\sigma\\
0&\cos\sigma&-\sin\sigma\\
1&0&0
\end{bmatrix}.
$$

이번에는 두 각의 **합**만 자세를 결정한다. 예를 들어 $(10^\circ,-90^\circ,25^\circ)$와 $(40^\circ,-90^\circ,-5^\circ)$는 둘 다 $\sigma=35^\circ$이다. 두 경우 모두 동일한 자세를 만드는 각도 조합이 무한히 많다.

### 회전축이 실제로 정렬되는 이유

회전행렬의 첫 번째 열은 로컬 $X$축 $\mathbf e_x$의 월드 방향이다. 이 방향이 곧 Roll의 순간 회전축이다.

$$
\mathbf a_{\mathrm{roll}}=R\mathbf e_x
=\begin{bmatrix}c_\psi c_\theta\\s_\psi c_\theta\\-s_\theta\end{bmatrix},
\qquad
\mathbf a_{\mathrm{yaw}}=\mathbf e_z.
$$

Pitch가 $+90^\circ$이면 Roll 축은 $-\mathbf e_z$이므로 Yaw 축과 반대 방향이다. 그래서 Yaw와 Roll의 같은 방향 입력이 서로 상쇄된다. Pitch가 $-90^\circ$이면 두 축이 $+\mathbf e_z$ 방향으로 일치하므로 반대 방향 입력이 상쇄된다. 물리적인 3중 짐벌에서도 바깥 링과 안쪽 링의 축이 이런 방식으로 정렬된다.

## 3. 각속도 야코비안으로 보는 자유도 손실

각속도 $\boldsymbol\omega_W$는 월드 좌표계에서 순간 회전축과 회전 속도를 함께 나타내는 벡터다. 아주 짧은 시간 동안 각도 변화는 각각의 **현재 월드 회전축**을 따라 더해진다. Pitch 축은 Yaw만큼 돌아간 $Y$축이므로 $\mathbf a_{\mathrm{pitch}}=R_z(\psi)\mathbf e_y=(-s_\psi,c_\psi,0)^T$이다. 이를 각속도에 대입하면 다음을 얻는다.

$$
\begin{aligned}
\boldsymbol\omega_W
&=\dot\phi\,\mathbf a_{\mathrm{roll}}+
  \dot\theta\,\mathbf a_{\mathrm{pitch}}+
  \dot\psi\,\mathbf a_{\mathrm{yaw}}\\[2mm]
&=
\underbrace{\begin{bmatrix}
c_\psi c_\theta & -s_\psi & 0\\
s_\psi c_\theta & c_\psi & 0\\
-s_\theta & 0 & 1
\end{bmatrix}}_{J_W}
\begin{bmatrix}\dot\phi\\\dot\theta\\\dot\psi\end{bmatrix}.
\end{aligned}
$$

$J_W$는 오일러 각의 변화율을 물체의 각속도로 바꾸는 야코비안이다. 각도는 라디안, 변화율은 rad/s로 둔다. 행렬식을 마지막 열로 전개하면 다음과 같다.

$$
\det J_W=c_\theta(c_\psi^2+s_\psi^2)=\cos\theta.
$$

| 조건 | $J_W$의 랭크 | 순간 각속도 |
| --- | --- | --- |
| $\cos\theta\ne 0$ | 3 | 월드 각속도 세 성분을 독립적으로 만들 수 있다 |
| $\theta=+90^\circ$ | 2 | $\dot\theta\,\mathbf a_{\mathrm{pitch}}+(\dot\psi-\dot\phi)\mathbf e_z$ |
| $\theta=-90^\circ$ | 2 | $\dot\theta\,\mathbf a_{\mathrm{pitch}}+(\dot\psi+\dot\phi)\mathbf e_z$ |

$+90^\circ$에서 입력 $(\dot\phi,\dot\theta,\dot\psi)=(1,0,1)$은 각속도 $\mathbf 0$을 만든다. $-90^\circ$에서는 $(1,0,-1)$이 같은 역할을 한다. 반대로 $\mathbf h=(\cos\psi,\sin\psi,0)^T$ 방향의 각속도는 특이점에서 유한한 세 각도 변화율로 만들 수 없다. $\mathbf h$가 남은 두 회전축 모두에 수직이기 때문이다.

특이점에서는 **각도 변화율을 변환하는 $J_W$의 랭크가 2로 떨어진다.** 회전행렬 $R$은 이 자세에서도 $R^{-1}=R^T$, $\det R=1$을 만족한다. 3차원 자세 공간 $SO(3)$에는 해당 자세에서도 세 개의 독립적인 순간 회전 방향이 있다. 오일러 각의 해당 좌표에서 그중 두 방향만 유한한 각도 변화율로 표현된다. 기계식 짐벌이라면 이 제약이 링 모터가 그 순간 만들 수 있는 회전 방향에도 그대로 나타난다.

## 4. 특이점 근처에서 숫자가 불안정해지는 이유

$\boldsymbol\omega_W$를 $\mathbf h$, $\mathbf a_{\mathrm{pitch}}$, $\mathbf e_z$에 각각 투영하면 역변환이 드러난다.

$$
\dot\phi=\frac{\mathbf h^T\boldsymbol\omega_W}{\cos\theta},\qquad
\dot\theta=\mathbf a_{\mathrm{pitch}}^T\boldsymbol\omega_W,\qquad
\dot\psi=\omega_{W,z}+\sin\theta\,\dot\phi.
$$

예를 들어 $\boldsymbol\omega_W=1\,\mathbf h\,\mathrm{rad/s}$가 되도록 입력한다고 하자. 이 경우 $\dot\theta=0$이고 $\dot\phi=1/\cos\theta$, $\dot\psi=\tan\theta$이다.

| Pitch $\theta$ | Roll 변화율 $\dot\phi$ (rad/s) | Yaw 변화율 $\dot\psi$ (rad/s) |
| --- | ---: | ---: |
| $0^\circ$ | 1.00 | 0.00 |
| $80^\circ$ | 5.76 | 5.67 |
| $89^\circ$ | 57.30 | 57.29 |
| $89.9^\circ$ | 572.96 | 572.96 |

물체에 요구한 각속도는 계속 $1\,\mathrm{rad/s}$다. 하지만 두 축이 거의 같은 직선 위에 놓이면 큰 Roll과 큰 Yaw의 수직 성분이 거의 상쇄되고, 작은 수평 성분만 남는다. 이 때문에 특이점에 도달하기 전부터 작은 자세나 각속도 오차가 큰 오일러 각 변화로 나타날 수 있다.

### 행렬에서 오일러 각을 꺼낼 때 나타나는 증상

$R_{ij}$에서 $i$는 행, $j$는 열이다. Pitch를 $[-90^\circ,90^\circ]$에서 고르고 $\cos\theta>0$인 구간을 사용하면 다음처럼 복원할 수 있다.

$$
\theta=\arcsin(-R_{31}),\qquad
\psi=\operatorname{atan2}(R_{21},R_{11}),\qquad
\phi=\operatorname{atan2}(R_{32},R_{33}).
$$

특이점에서는 두 `atan2`의 인수가 모두 수학적으로 $(0,0)$이므로 Yaw와 Roll을 개별적으로 복원할 수 없다. 구현에서는 한 각을 0으로 두고 나머지를 합 또는 차로 결정할 수 있다. 예를 들어 $+90^\circ$에서 $\psi=0$을 택하면 $\phi=\operatorname{atan2}(R_{12},R_{13})$이다.

다음 두 삼중항은 같은 회전행렬을 나타낸다. 이 항등식은 Pitch가 주값 범위를 벗어날 때 Yaw와 Roll이 왜 함께 $180^\circ$ 바뀔 수 있는지 설명한다.

$$
(\phi,\theta,\psi)
\;\sim\;
(\phi+180^\circ,\,180^\circ-\theta,\,\psi+180^\circ).
$$

예를 들어 $(\mathrm{Yaw},\mathrm{Pitch},\mathrm{Roll})=(0^\circ,91^\circ,0^\circ)$를 주값 범위로 복원하면 $(180^\circ,89^\circ,180^\circ)$로 표시할 수 있다. 수치가 크게 달라져도 Forward, Right, Up 벡터는 동일하다.

## 5. 단위 쿼터니언으로 자세를 갱신하는 원리

단위 축 $\mathbf u$를 중심으로 각도 $\alpha$만큼 회전하는 단위 쿼터니언은 스칼라부와 벡터부를 사용해 다음처럼 쓸 수 있다.

$$
q=\left(\cos\frac{\alpha}{2},\,\mathbf u\sin\frac{\alpha}{2}\right),
\qquad \|q\|=1.
$$

벡터를 순허수 쿼터니언 $(0,\mathbf v)$로 놓으면 회전 결과는 $q(0,\mathbf v)q^{-1}$의 벡터부다. $q$와 $-q$는 같은 자세를 나타낸다. 네 성분에 단위 길이 제약 하나가 있으므로 자세의 국소 자유도는 여전히 세 개다.

월드 각속도 $\boldsymbol\omega_W$가 한 스텝 동안 일정하다고 하면, 증분 회전축은 $\mathbf u=\boldsymbol\omega_W/\|\boldsymbol\omega_W\|$, 회전각은 $\alpha=\|\boldsymbol\omega_W\|\Delta t$이다. 이 값으로 $\Delta q$를 만들면 월드 축 증분은 왼쪽에서 곱한다.

$$
q_{\mathrm{next}}=\Delta q_{\mathrm{world}}\,q,\qquad
q_{\mathrm{next}}=q\,\Delta q_{\mathrm{local}}
\quad\text{(로컬 축 증분)}.
$$

각속도가 0이면 증분은 항등 회전이다. 구현에서는 부동소수점 오차가 쌓이지 않도록 정규화한다. 이 갱신 과정은 오일러 각의 역변환을 거치지 않으므로 $1/\cos\theta$ 항이 생기지 않는다. 쿼터니언을 다시 Yaw, Pitch, Roll로 읽으면 4절의 각도 선택 문제가 다시 나타난다. 또한 물리 짐벌의 모터를 제어할 때는 자세를 쿼터니언으로 저장하더라도 기구의 축 정렬 제약은 남는다.

## 6. UE 5.7에서 확인하는 방법

Unreal Engine의 좌표계는 왼손 좌표계이고, 기본 축은 $+X$ Forward, $+Y$ Right, $+Z$ Up이다. `FRotator(Pitch, Yaw, Roll)`은 도 단위이며 내재적 Yaw → Pitch → Roll을 사용한다. 양의 각도 해석은 `FQuat`의 축–각 생성자와 다르다. 위 오른손 규약의 열벡터 회전행렬로 **UE와 같은 수치 벡터**를 회전시키려면 대응 관계를 $(\psi,\theta,\phi)=(\mathrm{Yaw}_{UE},-\mathrm{Pitch}_{UE},-\mathrm{Roll}_{UE})$로 잡는다. 따라서 UE에서 양의 Pitch는 Forward를 $+Z$ 쪽으로 올린다. 아래 예시는 이 부호 관계를 반영한다.

### 두 Rotator가 같은 자세인지 확인

아래 스니펫은 UE C++ 함수 본문에 넣어 확인할 수 있다. Forward 한 축만 비교하면 그 축을 중심으로 한 비틀림 차이를 감지할 수 없으므로 Right와 Up도 비교한다.

```cpp
const FQuat A = FRotator(90.0, 10.0, 25.0).Quaternion();
const FQuat B = FRotator(90.0, 40.0, 55.0).Quaternion();

const double Tolerance = 1e-5;
const bool bSameOrientation =
    A.RotateVector(FVector::ForwardVector).Equals(
        B.RotateVector(FVector::ForwardVector), Tolerance) &&
    A.RotateVector(FVector::RightVector).Equals(
        B.RotateVector(FVector::RightVector), Tolerance) &&
    A.RotateVector(FVector::UpVector).Equals(
        B.RotateVector(FVector::UpVector), Tolerance);

UE_LOG(LogTemp, Display, TEXT("Same orientation: %s"),
    bSameOrientation ? TEXT("true") : TEXT("false"));
```

기대 결과는 `true`다. UE Pitch가 $+90^\circ$인 경우 위 수학의 $\theta=-90^\circ$ 분기에 해당하며, $\sigma=\mathrm{Yaw}_{UE}-\mathrm{Roll}_{UE}$가 두 경우 모두 $-15^\circ$이다.

### 카메라 입력과 보간에 적용

| 상황 | 구현 시 기준 |
| --- | --- |
| 일반적인 지상 FPS 카메라 | Yaw를 월드 Up 기준으로 돌리고 Pitch를 제한하는 조작을 의도했다면, 예를 들어 $[-89^\circ,89^\circ]$ 범위의 두 스칼라 입력으로 해당 모델을 표현할 수 있다. |
| 우주 공간에서 자유롭게 회전하는 카메라 | 현재 자세를 `FQuat`으로 유지한다. `FQuat(Axis, Radians)`에는 정규화한 축과 라디안 각도를 전달한다. 축이 월드 기준이면 `DeltaQuat * CurrentQuat`, 카메라 로컬 기준이면 `CurrentQuat * DeltaQuat`으로 합성한다. |
| 두 자세 사이의 짧은 경로로 보간 | 단위 쿼터니언 사이에서 `FQuat::Slerp(Start, Target, Alpha)`를 사용한다. 한 바퀴 이상 의도적으로 회전해야 한다면 시작과 끝 자세 외에 누적 각도나 중간 키가 필요하다. |
| 천장이나 바닥을 향할 때 Look-at 자세가 뒤집힘 | Look-at에서 Forward와 기준 Up의 외적으로 Right를 만든다면, 두 벡터가 평행할 때 외적이 0이 된다. 이 경우에는 이전 자세의 Right나 대체 기준축으로 자세를 구성할 수 있다. 쿼터니언으로 결과를 저장해도 축 구성 단계의 특이점은 별도로 처리해야 한다. |

디버깅할 때는 각도 로그와 함께 카메라의 Forward, Right, Up도 기록한다. 세 축이 부드럽게 이어지는데 숫자만 크게 변하면 오일러 각 추출에서 선택한 각도 조합이 바뀐 것이다. 월드 Up 기준 Yaw와 카메라 Forward 기준 Roll이 천장을 볼 때 같은 방향으로 작용한다면, 두 입력의 축을 그렇게 정의한 결과다. 이 경우 쿼터니언으로 상태를 저장하더라도, 두 입력축이 같은 직선 위에 놓였다는 사실은 유지된다.

## 참고 자료

- 회전행렬과 오일러 각 변화율의 유도는 Jonathan G. Graver의 박사학위 논문 부록 A.1.2를 참고했다. [Underwater Gliders: Dynamics, Control and Design](https://naomi.princeton.edu/wp-content/uploads/sites/744/2021/03/jggraver-thesis-4-11-05.pdf#page=278)
- 엔진의 각도 단위와 회전축 부호는 설치된 UE 5.7의 `Math/Rotator.h`에서 확인했다. [Epic Games — TRotator](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Core/Math/TRotator?application_version=5.5)
- 쿼터니언의 곱 순서는 Epic의 `TQuat::operator*` 설명을 참고했다. [Epic Games — TQuat::operator*](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Core/TQuat/op_mul)
