[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 7. 선형 회귀 필터 (MLS)

`bUseMLS`가 켜져 있으면 [6장](06_HandPositionSpring.md)의 위아래 오프셋을 한 번 더 매끄럽게 만든다. 이름은 MLS(Moving Least Squares, 이동 최소제곱)지만 가중치 없이 **최근 10프레임에 직선 하나를 맞추는 선형 회귀**(Linear Regression)다.

## 7.1 계산

가장 오래된 값부터 $i = 0, \dots, N-1$로 번호를 매긴다 ($N = 10$).

$$
a = \frac{N\sum i\,y_i - \sum i \sum y_i}{N\sum i^2 - (\sum i)^2}, \qquad
b = \bar y - a\,\bar i
$$

출력은 직선의 마지막 지점, 즉 현재 프레임의 값이다.

$$
\hat y = a(N-1) + b
$$

값은 원형 버퍼(Ring Buffer)에 저장한다. 새 값을 쓴 뒤 `Head`를 옮기므로, `Head`가 가리키는 곳이 가장 오래된 값이다.

## 7.2 가중치로 본 의미

위 계산은 각 값에 고정된 가중치를 곱한 합과 같다.

$$
\hat y = \sum w_i y_i, \qquad
w_i = \frac1N + \frac{(i - \bar i)(N - 1 - \bar i)}{\sum (i - \bar i)^2}
$$

| 오래됨 → 최신 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 가중치 | -0.145 | -0.091 | -0.036 | 0.018 | 0.073 | 0.127 | 0.182 | 0.236 | 0.291 | 0.345 |

- 값이 직선으로 변하면 지연 없이 따라간다. 단순 평균(Simple Average)은 항상 늦는다.
- 값이 갑자기 변하면 처음에 34.5%만 반영되고, 7프레임째에 127%까지 넘어갔다가 10프레임째에 맞춰진다.
- 시간이 아니라 **프레임 수**를 기준으로 하므로 60fps에서는 0.17초, 30fps에서는 0.33초 구간을 본다.

필터는 출력에만 적용하고 스프링 상태에는 되돌려 넣지 않는다.

---

이전: [6. 손 위치 스프링 (`UpdateSpringDamper_Relative`)](06_HandPositionSpring.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [8. 팔 반동](08_ArmRecoil.md)
