[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 15. 주의할 점과 개선 후보

코드를 수정하지는 않았다. 동작에 영향이 큰 순서다.

| # | 내용 | 위치 | 제안 |
|---|---|---|---|
| 1 | 팔 반동의 최댓값이 프레임 속도에 따라 다르다. 30fps는 60fps의 약 1.7배다 | `ApplyArmRecoil`, `RecoverArmRecoil` | [8.1절](08_ArmRecoil.md#81-목표와-현재값)의 해를 쓰거나 킥처럼 스프링 충격으로 바꾼다 |
| 2 | MLS가 프레임 수 기준이라 프레임 속도에 따라 지연과 튐이 다르다. 초기화 직후에는 빈 칸을 0으로 계산한다 | `GetApproximation` | [5장](05_SpringDamper.md)의 스프링이 이미 안정적이므로 끄고 비교해 본다 |
| 3 | 조준 손 목표를 구할 때 Rotator 성분끼리 빼고 더한다. 회전이 크면 올바른 상대 회전(Relative Rotation)이 아니다 | `SetTargetRightHandTransform` | [11장](11_ADS_Alignment.md)의 방식을 쓴다 |
| 4 | 스킬 무기 반동이 `SkillWeaponRecoil`이 아니라 `ArmRecoil`의 값으로 계산된다 | `AddSkillWeaponRecoil` | `SkillWeaponRecoil`로 바꾼다. 지금은 `CurrentSkillWeapon`을 설정하는 코드가 없다 |
| 5 | 킥의 최댓값이 설정값의 84%다 | `AddAdsRecoilKick` | 감쇠비를 반영해 계산하거나 설정값을 1.18배로 본다 |
| 6 | [6.5절](06_HandPositionSpring.md#65-위치-변화에-따른-손의-회전)의 회전 순서가 정확하지 않다. $\vec D$를 정확히 향하려면 $q_Z q_X$여야 한다 | `UpdateSpringDamper_*` | 각도가 작을 때는 차이가 거의 없다 |
| 7 | `FInterpTo` 계열은 프레임 속도에 따라 조금씩 다르다 | [4장](04_Interpolation.md)의 사용처 | 필요한 곳만 $1 - e^{-k\Delta t}$를 쓴다 |

3번의 결과(`HandTargetRelative*`)는 ABP의 일부 Aiming 상태에서 `ik_hand_r`를 옮기는 노드에 연결되어 있다. 그 노드가 최종 화면에 영향을 주는지는 확인하지 않았다.

**현재 실행되지 않는 계산**: `SpringDamper`, `UpdateSpringDamper`, `UpdateSpringDamper_Upgrade`, `UpdateSpringDamper_MLS`, `SetAimSocket`, `UpdateRightHandTilt`

---

이전: [14. FABRIK](14_FABRIK.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [16. 함수별 찾아보기](16_FunctionIndex.md)
