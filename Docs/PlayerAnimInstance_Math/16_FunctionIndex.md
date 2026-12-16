[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 16. 함수별 찾아보기

| 함수 | 수학 | 입력 공간 → 출력 공간 | 장 |
|---|---|---|---|
| `UpdateRightHandSocket` | 지수 감쇠 | Component → Component | [4](04_Interpolation.md) |
| `SpringDamper_f` | 감쇠 스프링의 정확한 해 | 스칼라 | [5](05_SpringDamper.md) |
| `UpdateSpringDamper_Relative` | 상대 좌표 스프링, arctan 회전 | World, Actor → Component | [6](06_HandPositionSpring.md) |
| `FRingBufferFloat::GetApproximation` | 선형 회귀 | 스칼라 | [7](07_LinearRegressionFilter.md) |
| `AddArmRecoil`, `UpdateArmRecoil` | 2단 지수 감쇠 | Hand | [8](08_ArmRecoil.md) |
| `ConvertRecoilValueFrame` | Transform 합성 | Hand → Component | [8.3](08_ArmRecoil.md#83-손-기준으로-합성) |
| `ApplySprintToRightHand` | 리사주 파형, 피벗 변환 | Camera → Component | [9](09_PivotTransform.md), [10](10_WalkSprintMotion.md) |
| `UpdateSprintAlpha` | 스프링 | 스칼라 | [10.4](10_WalkSprintMotion.md#104-달리기-전환) |
| `ApplyCameraBobToRightHand` | 피벗 변환, slerp | Camera → Component | [10.5](10_WalkSprintMotion.md#105-카메라-흔들림-따라가기) |
| `ComputeAdsHandTarget` | 역산한 Transform 체인 | World → Component | [11](11_ADS_Alignment.md) |
| `ApplyAdsToRightHand` | slerp, lerp | Component | [11.3](11_ADS_Alignment.md#113-섞기) |
| `UpdateAdsSway`, `AddAdsRecoilKick` | 스프링, 속도 충격 | Camera | [12](12_ADS_Sway_Kick.md) |
| `ApplySwayToRightHand` | 피벗 변환 | Camera → Component | [12.4](12_ADS_Sway_Kick.md#124-적용) |
| `UpdateBareHandSwing`, `EvaluateArm` | 진자 운동 | Camera → Component | [13](13_BareHandSwing.md) |

---

이전: [15. 주의할 점과 개선 후보](15_Improvements.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [17. 쿼터니언 자세히](17_Quaternion.md)
