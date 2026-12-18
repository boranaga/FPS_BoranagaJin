[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 14. FABRIK

ABP가 손 Transform을 받아 팔 관절을 푸는 단계다. 손 위치에서 관절을 거꾸로 구하는 IK의 한 방법이며, IK의 개념은 [25장](25_Kinematics.md)에서 설명한다. 저장해 둔 ABP 덤프(맨손 작업 전)를 기준으로 서기 상태의 설정은 다음과 같다.

| 항목 | 값 |
|---|---|
| 체인 | `upperarm_r` → `lowerarm_r` → `hand_r` |
| 목표 공간 | Component Space |
| 정밀도 | 0.01cm |
| 최대 반복 | 엔진 기본값 10회 |
| 손 회전 | 목표의 회전을 그대로 복사 |

## 14.1 원리

각도가 아니라 관절의 위치를 직접 옮긴다. 관절 $p_0, \dots, p_n$, 뼈 길이 $l_i = |p_i - p_{i-1}|$, 목표 $g$에 대해 다음을 반복한다.

**손에서 어깨 방향으로.** 손을 목표에 놓고 뼈 길이를 맞춘다.

$$
p_n = g, \qquad p_{i-1} = p_i + l_i\,\frac{p_{i-1} - p_i}{|p_{i-1} - p_i|}
$$

**어깨에서 손 방향으로.** 어깨는 고정하고 다시 길이를 맞춘다.

$$
p_i = p_{i-1} + l_i\,\frac{p_i - p_{i-1}}{|p_i - p_{i-1}|}
$$

![FABRIK의 반복 과정](Images/08_fabrik.png)

오차가 정밀도보다 작아지면 멈춘다. 목표가 팔 길이보다 멀면 팔을 목표 쪽으로 곧게 편다.

## 14.2 뼈의 회전

위치가 정해지면 원래 방향 $\hat a$를 새 방향 $\hat b$로 돌리는 최소 회전을 곱한다.

$$
\hat n = \frac{\hat a \times \hat b}{|\hat a \times \hat b|}, \qquad \theta = \arccos(\hat a \cdot \hat b), \qquad q' = q(\hat n, \theta)\,q
$$

## 14.3 한계

FABRIK에는 팔꿈치 방향을 정하는 입력이 없다. 팔꿈치는 입력 포즈에서 가까운 쪽으로 풀리므로, 손 목표가 크게 변하면 예상과 다른 방향으로 꺾일 수 있다. 맨손 동작은 이 때문에 팔꿈치를 지정할 수 있는 TwoBoneIK를 쓴다.

왼손은 무기의 `LeftHand` 소켓 위치를 World 공간 목표로 받는 별도의 FABRIK을 쓴다.

---

이전: [13. 맨손 팔 휘두르기](13_BareHandSwing.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [15. 주의할 점과 개선 후보](15_Improvements.md)
