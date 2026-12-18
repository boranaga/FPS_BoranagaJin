# UPlayerCharacterAnimInstance 수학 정리

- 작성일: 2026-12-14 (커밋 `a34c6a1` 기준)
- 대상: `Source/FPS_BoranagaJin/Private/Animations/PlayerCharacterAnimInstance.cpp`와 헤더
- 확인 방법: 프로젝트 코드와 UE 5.7 엔진 코드를 읽었다. 좌표 변환은 에디터의 수학 함수로, 스프링은 수치 적분(Numerical Integration)으로 계산해 수식과 같은 결과가 나오는지 확인했다. 설정 값은 에셋에서 읽었다. PIE에서 화면을 본 것은 아니다.
- 수식은 LaTeX로 적었다. GitHub나 VS Code 미리보기에서 보는 것이 좋다.
- 장마다 파일이 나뉘어 있다. 아래 제목을 누르면 해당 문서로 이동한다.

## 목차

### 클래스의 계산 방식

| 문서 | 내용 |
|---|---|
| [1. 전체 흐름](PlayerAnimInstance_Math/01_Overview.md) | 클래스가 매 프레임 계산하는 값과 순서 |
| [2. 좌표계](PlayerAnimInstance_Math/02_CoordinateSystems.md) | 왼손 좌표계, 공간의 종류, 스켈레톤과 본의 축 |
| [3. 회전과 Transform 행렬](PlayerAnimInstance_Math/03_Rotation_Transform.md) | `FTransform`, `FQuat`, `FRotator`의 계산식 |
| [4. 보간: 지수 감쇠](PlayerAnimInstance_Math/04_Interpolation.md) | `FInterpTo`와 지수 감쇠 |
| [5. Spring Damper](PlayerAnimInstance_Math/05_SpringDamper.md) | 감쇠 스프링의 해와 반감기 |
| [6. 손 위치 스프링 (`UpdateSpringDamper_Relative`)](PlayerAnimInstance_Math/06_HandPositionSpring.md) | 이동에 따라 손이 흔들리는 스프링 |
| [7. 선형 회귀 필터 (MLS)](PlayerAnimInstance_Math/07_LinearRegressionFilter.md) | 위아래 오프셋을 매끄럽게 만드는 필터 |
| [8. 팔 반동](PlayerAnimInstance_Math/08_ArmRecoil.md) | 반동의 누적과 회복 |
| [9. 피벗 기준 변환](PlayerAnimInstance_Math/09_PivotTransform.md) | 원하는 점을 중심으로 손을 돌리는 방법 |
| [10. 걷기와 달리기 동작](PlayerAnimInstance_Math/10_WalkSprintMotion.md) | 발걸음에 맞춘 8자 흔들림 |
| [11. ADS 정렬](PlayerAnimInstance_Math/11_ADS_Alignment.md) | 조준경을 화면 중앙에 맞추는 역산 |
| [12. ADS 스웨이와 킥](PlayerAnimInstance_Math/12_ADS_Sway_Kick.md) | 조준 중 흔들림과 반동 |
| [13. 맨손 팔 휘두르기](PlayerAnimInstance_Math/13_BareHandSwing.md) | 진자로 계산하는 맨손 동작 |
| [14. FABRIK](PlayerAnimInstance_Math/14_FABRIK.md) | 팔 관절을 푸는 IK |

### 정리

| 문서 | 내용 |
|---|---|
| [15. 주의할 점과 개선 후보](PlayerAnimInstance_Math/15_Improvements.md) | 코드를 읽으며 찾은 개선 후보 |
| [16. 함수별 찾아보기](PlayerAnimInstance_Math/16_FunctionIndex.md) | 함수 이름으로 해당 장 찾기 |

### 수학 개념 자세히

| 문서 | 내용 |
|---|---|
| [17. 쿼터니언 자세히](PlayerAnimInstance_Math/17_Quaternion.md) | 쿼터니언의 뜻, 곱셈, 보간 |
| [18. 선형변환, 표현행렬, 기저변환행렬](PlayerAnimInstance_Math/18_LinearTransformation.md) | 행렬과 기저의 의미 |
| [19. FRotator와 짐벌 락 자세히](PlayerAnimInstance_Math/19_GimbalLock.md) | `FRotator`의 회전축과 짐벌 락 |
| [20. 점의 회전과 좌표계의 회전](PlayerAnimInstance_Math/20_Point_vs_Frame.md) | $R$과 $R^{-1}$의 차이 |
| [21. 점의 회전과 벡터의 회전](PlayerAnimInstance_Math/21_Point_vs_Vector.md) | 회전 중심이 필요한 경우와 아닌 경우 |
| [22. 월드 축 회전과 로컬 축 회전](PlayerAnimInstance_Math/22_World_vs_Local.md) | 왼쪽 곱과 오른쪽 곱, 축을 고르는 기준 |
| [23. 물체의 이동과 회전](PlayerAnimInstance_Math/23_Object_Transform.md) | 이동과 회전의 순서, 움직이는 기준 고르기 |
| [24. 좌표벡터](PlayerAnimInstance_Math/24_Coordinate_Vector.md) | 벡터와, 벡터를 기저로 잰 숫자의 차이 |
| [25. 운동학: FK와 IK](PlayerAnimInstance_Math/25_Kinematics.md) | 관절 각도와 손 위치의 관계, IK를 푸는 방법 |

---

함께 볼 문서: [SpringDamper_FallJitter.md](SpringDamper_FallJitter.md), [ADS_AimSystem.md](ADS_AimSystem.md), [SprintWeaponPose_Design.md](SprintWeaponPose_Design.md), [BareHandArmSwing_Design.md](BareHandArmSwing_Design.md)

참고 자료: [Spring-Roll-Call](https://theorangeduck.com/page/spring-roll-call) (스프링 식), [FABRIK 논문](http://andreasaristidou.com/publications/FABRIK.pdf)
