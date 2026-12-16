[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 10. 걷기와 달리기 동작

## 10.1 보폭 위상

`UPlayerCameraComponent`가 이동 거리로 위상(Phase) $\varphi \in [0, 1)$을 계산한다.

$$
\varphi \leftarrow \mathrm{frac}\!\left(\varphi + \frac{|v_{xy}|\,\Delta t}{L}\right)
$$

$L$은 두 걸음의 길이(cm)다. 시간이 아니라 거리를 쓰므로 속도가 변해도 발걸음과 어긋나지 않는다. 0과 0.5가 두 발이 닿는 순간이다. 걷기, 앉기, 달리기 사이에서는 $L$을 가중 평균(Weighted Average)하므로 위상이 끊기지 않는다.

## 10.2 8자 파형

손의 위상은 카메라보다 조금 늦다. $\varphi_h = \mathrm{frac}(\varphi - lag)$이고 `lag`는 0.04다.

$$
\text{Step} = \cos(4\pi\varphi_h), \qquad \text{Stride} = \sin(2\pi\varphi_h)
$$

Step은 한 걸음마다, Stride는 두 걸음마다 한 번 반복된다. 커브 에셋을 지정하면 이 파형(Waveform) 대신 사용한다.

$$
\vec o = \begin{pmatrix} -B_x\,\text{Step} \\ B_y\,\text{Stride} \\ -B_z\,\text{Step} \end{pmatrix} W, \qquad
(P, Y, R) = (-b_P\,\text{Step},\; b_Y\,\text{Stride},\; b_R\,\text{Stride})\,W
$$

좌우가 한 번 왕복하는 동안 위아래는 두 번 왕복하므로 8자 궤적(Trajectory)이 된다. 주파수(Frequency) 비가 1:2인 리사주 곡선(Lissajous Curve)이다. 발이 닿을 때 총이 아래와 뒤로 움직이고 총구가 내려간다.

## 10.3 가중치

$$
W_{sprint} = \mathrm{clamp}(\alpha, 0, 1)\cdot \mathrm{clamp}\!\left(\frac{|v_{xy}|}{v_{run}}, 0, 1\right)\cdot W_{ground}
$$

걷기와 앉기는 카메라가 계산한 가중치를 쓰고, 발사나 장전 중에는 `FiringMotionScale`(0.4)까지 줄인다.

## 10.4 달리기 전환

`SprintAlpha`는 0과 1 사이를 [5장](05_SpringDamper.md)의 스프링으로 이동한다.

| 방향 | 반감기 | 감쇠비 | 이유 |
|---|---|---|---|
| 자세로 들어갈 때 | 0.18초 | 0.7 | 조금 넘어갔다 돌아와 무게감을 준다 |
| 자세에서 나올 때 | 0.06초 | 1.0 | 바로 쏠 수 있게 빠르게 돌아온다 |

값은 최대 1.25로 제한한다. 자세와 흔들림은 하나의 오프셋으로 더한 뒤 [9장](09_PivotTransform.md)의 식으로 한 번만 적용한다. 이때 회전은 Rotator의 각 성분을 더한다.

## 10.5 카메라 흔들림 따라가기

카메라 흔들림은 화면에만 더해지는 오프셋이라 팔의 실제 위치에는 반영되지 않는다. 그대로 두면 팔이 화면과 반대로 움직여 보인다. 그래서 손에도 같은 오프셋을 적용한다.

$$
H' = (H * K^{-1}) * B_f * K, \qquad B_f = (\mathrm{slerp}(I, q_B, f),\; f\,t_B)
$$

$K$는 Component 공간의 카메라, $B$는 흔들림, $f$는 `CameraBobFollow`다. $f = 1$이면 총과 조준점이 화면에 고정된다.

---

이전: [9. 피벗 기준 변환](09_PivotTransform.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [11. ADS 정렬](11_ADS_Alignment.md)
