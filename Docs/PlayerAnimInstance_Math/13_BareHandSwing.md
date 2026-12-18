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

---

이전: [12. ADS 스웨이와 킥](12_ADS_Sway_Kick.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [14. FABRIK](14_FABRIK.md)
