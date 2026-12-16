[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 9. 피벗 기준 변환

달리기, 스웨이, 카메라 흔들림은 모두 같은 식을 쓴다.

$$
H' = \underbrace{(H * P^{-1})}_{\text{1. 피벗에서 본 손}} * \underbrace{O}_{\text{2. 오프셋}} * \underbrace{P}_{\text{3. 원래 공간으로}}
$$

```cpp
MovedHand = FinalHand.GetRelativeTransform(Pivot) * Offset * Pivot;
```

피벗 $P = (R_P, t_P)$, 오프셋 $O = (R_O, t_O)$로 펼치면 다음과 같다.

$$
p' = t_P + R_P\bigl(R_O\, R_P^{-1}(p - t_P) + t_O\bigr), \qquad
R' = (R_P R_O R_P^{-1})\,R_H
$$

$R_P R_O R_P^{-1}$는 **피벗의 축을 기준으로 한 회전**을 Component 공간에서 표현한 것이다. 피벗에 카메라 회전을 넣으면 Pitch는 항상 화면의 위아래, Yaw는 화면의 좌우가 된다.

피벗 위치의 점은 회전의 영향을 받지 않고 $R_P t_O$만큼만 이동한다.

![피벗 위치에 따른 차이](Images/06_pivot_transform.png)

**예시.** 소총의 달리기 자세는 카메라 기준 (4, 30, 15) 이동과 (-20°, -50°, -30°) 회전이다. 실제 값으로 계산하면 피벗은 회전과 관계없이 카메라 기준으로 정확히 (4, 30, 15)만큼 이동한다.

| 용도 | 피벗 위치 | 피벗 회전 | 효과 |
|---|---|---|---|
| 걷기, 달리기 | 손에서 (15, 0, 5) 떨어진 무기 중심 | 카메라 | 무기가 중심을 축으로 돈다 |
| 스웨이, 킥 | `Aim` 소켓 | 카메라 | 조준점이 고정된 채 돈다 |
| 카메라 흔들림 | 카메라 위치 | 카메라 | 화면과 함께 움직인다 |

---

이전: [8. 팔 반동](08_ArmRecoil.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [10. 걷기와 달리기 동작](10_WalkSprintMotion.md)
