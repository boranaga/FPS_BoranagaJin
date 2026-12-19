[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 13. 맨손 팔 휘두르기

어깨를 축으로 하는 진자(Pendulum)로 손 위치를 직접 계산한다. Camera 축을 기준으로 한다.

**앞뒤 비율.** 두 팔은 부호만 반대다. $\lambda$는 왼팔이 +1, 오른팔이 -1이다.

$$
F = \tfrac12\bigl(1 + \lambda\cos 2\pi(\varphi - lag)\bigr)
$$

**각도와 길이.** 손의 위치가 아니라 각도 $\theta$와 어깨에서 손목까지의 길이 $\rho$를 보간한다. 위치를 직선으로 섞으면 중간에서 팔이 접히기 때문이다.

$$
\theta = \mathrm{lerp}(\theta_{back}, \theta_{front}, F), \qquad \rho = \mathrm{lerp}(\rho_{back}, \rho_{front}, F)
$$

$\mathrm{lerp}(A, B, F)$는 $A$와 $B$ 사이에서 $F$의 비율만큼 간 값이다. $F = 0$이면 뒤쪽 끝, $F = 1$이면 앞쪽 끝의 값이 된다. 자세한 설명은 [13.1절](#131-lerp-함수-자세히)에 있다.

걷기, 앉기, 달리기, 정지 자세는 가중치를 곱해 더한다. 동작 가중치의 합이 1보다 크면 정규화하고, 1보다 작으면 나머지를 정지 자세가 채운다.

**손 위치.** $\theta = 0°$는 아래, $90°$는 앞이다. $\sigma$는 오른쪽이 +1, 왼쪽이 -1이고 $\ell_{lat}$은 바깥쪽 이동량이다.

$$
p_{hand} = p_{shoulder} + \begin{pmatrix} \rho\sin\theta \\ \sigma\,\ell_{lat} \\ -\rho\cos\theta \end{pmatrix}
$$

![맨손 걷기의 진자 운동](Images/09_barehand_pendulum.png)

길이는 `MaxReach`(50cm)로 제한해 팔이 완전히 펴지지 않게 한다. 걷기의 앞쪽 끝(92°, 39cm)에서 손은 카메라 앞 50cm, 아래 26cm에 있다.

**팔꿈치 방향.** 팔에 수직(Perpendicular)인 방향을 TwoBoneIK의 Joint Target으로 준다([25.5절](25_Kinematics.md#255-두-뼈-ik-삼각형으로-풀기)).

$$
p_{elbow} = p_{shoulder} + 50\begin{pmatrix} -\cos\theta \\ 0.35\,\sigma \\ -\sin\theta \end{pmatrix}
$$

앞뒤와 위아래 성분만 보면 팔 방향 $(\sin\theta, -\cos\theta)$와의 내적이 0이다.

**공간 변환.** 카메라 흔들림을 더한 뒤 Component로 옮긴다: `ToComponent = ScaledBob * CameraInComponent`.

**전환.** `BareHandAlpha`는 $\zeta = 1$ 스프링을 쓰고 0~1로 제한한다. ABP 노드의 알파로 쓰이므로 1을 넘으면 안 되기 때문이다.

## 13.1 lerp 함수 자세히

lerp는 **선형 보간**(Linear Interpolation)의 줄임말이다. 두 값 사이를 일정한 비율로 나눈 값을 구한다.

$$
\mathrm{lerp}(A, B, \alpha) = A + \alpha\,(B - A) = (1 - \alpha)\,A + \alpha\,B
$$

| 기호 | 뜻 |
|---|---|
| $A$ | 시작 값. $\alpha = 0$일 때의 결과 |
| $B$ | 끝 값. $\alpha = 1$일 때의 결과 |
| $\alpha$ | 섞는 비율. 보통 0에서 1 사이 |

두 식은 같은 계산을 다르게 읽은 것이다.

- $A + \alpha(B - A)$: $A$에서 출발해 $B$까지의 거리 중 $\alpha$만큼 간다. 엔진의 `FMath::Lerp`가 이 식으로 계산한다.
- $(1-\alpha)A + \alpha B$: $A$와 $B$를 비율대로 섞는다. 두 비율의 합은 항상 1이다.

### 이 장에서의 값

비율 $\alpha$ 자리에 앞뒤 비율 $F$를 넣는다. 걷기 설정에서는 다음과 같다.

$$
\theta = -28 + F\,\bigl(92 - (-28)\bigr) = -28 + 120F, \qquad \rho = 40 + F\,(39 - 40) = 40 - F
$$

| $F$ | 팔의 위치 | $\theta$ | $\rho$ |
|---|---|---|---|
| 0 | 뒤쪽 끝 | -28° | 40cm |
| 0.25 | | 2° | 39.75cm |
| 0.5 | 중간 | 32° | 39.5cm |
| 0.75 | | 62° | 39.25cm |
| 1 | 앞쪽 끝 | 92° | 39cm |

바깥쪽 이동량도 같은 방법으로 구한다. 걷기에서는 $\ell_{lat} = \mathrm{lerp}(3, -7, F)$이다. 뒤에서는 손이 몸 바깥으로 3cm, 앞에서는 몸 안쪽으로 7cm 움직인다.

```cpp
Angle   += FMath::Lerp(Gait.BackAngle,   Gait.FrontAngle,   Front) * Weight;
Reach   += FMath::Lerp(Gait.BackReach,   Gait.FrontReach,   Front) * Weight;
Lateral += FMath::Lerp(Gait.BackOutward, -Gait.FrontInward, Front) * Weight;
```

`Front`가 $F$이고, `Weight`는 걷기, 앉기, 달리기를 섞는 가중치다.

### 무엇을 lerp하느냐에 따라 결과가 다르다

시작과 끝이 같아도 중간은 다를 수 있다. 손의 위치를 바로 lerp하면 손은 두 끝을 잇는 **직선** 위를 움직인다. 각도와 길이를 lerp하면 어깨를 중심으로 한 **원호**를 그린다.

![각도 보간과 위치 보간의 차이](Images/27_lerp_arm.png)

| $F = 0.5$에서 | 어깨에서 손까지 | 팔꿈치 각도 |
|---|---|---|
| 각도와 길이를 lerp | 39.5cm | 77° |
| 위치를 lerp | 19.8cm | 36° |

직선은 어깨 가까이를 지나가므로 중간에서 팔이 접힌다. 팔을 휘두를 때마다 팔꿈치가 접혔다 펴지게 되므로, 이 코드는 위치 대신 각도와 길이를 보간한다.

### lerp는 속도를 정하지 않는다

lerp는 비율을 값으로 바꿀 뿐이다. 얼마나 빨리 움직이는지는 $F$가 시간에 따라 어떻게 변하는지로 정해진다.

여기서 $F$는 코사인으로 만들었으므로 양 끝에서는 천천히, 중간에서는 빠르게 변한다. 그래서 식은 선형 보간이지만 팔은 진자처럼 부드럽게 방향을 바꾼다. $F$가 일정한 속도로 0과 1 사이를 오갔다면 양 끝에서 팔이 갑자기 꺾이듯 움직였을 것이다.

### 주의할 점

1. **`FMath::Lerp`는 비율을 제한하지 않는다.** $\alpha = 1.1$이면 $B$를 지나쳐 104°가 된다. 이 장의 $F$는 식에서 항상 0과 1 사이이므로 제한이 필요 없다.
2. **회전을 성분별로 lerp할 때는 조심한다.** 여기서는 한 축의 각도 하나만 보간하므로 문제가 없다. 3차원 회전은 Slerp를 쓴다([17.11절](17_Quaternion.md#1711-slerp)).
3. **`FInterpTo`와 다르다.** lerp는 시작, 끝, 비율만으로 값이 정해진다. `FInterpTo`는 현재 값에서 목표까지 남은 거리를 매 프레임 줄여 나간다([4장](04_Interpolation.md)).

---

이전: [12. ADS 스웨이와 킥](12_ADS_Sway_Kick.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [14. FABRIK](14_FABRIK.md)
