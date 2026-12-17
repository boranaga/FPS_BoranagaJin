[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 1. 전체 흐름

이 클래스가 하는 일은 **매 프레임 오른손(`hand_r`)이 있어야 할 Transform 하나를 계산하는 것**이다. 결과는 `ConvertedCurrentRecoil_Rot`, `ConvertedCurrentRecoil_Vec`에 담긴다. 이름은 반동이지만 실제로는 모든 효과가 합쳐진 최종 손 위치다.

```text
소켓 목표 (서기 / 앉기)
  │  UpdateRightHandSocket         지수 감쇠 보간                (4장)
  ▼
손 위치 스프링                      점프, 착지, 이동에 따른 관성    (5~7장)
  │  UpdateSpringDamper_Relative
  ▼
팔 반동 합성                        손 기준 좌표에서 더함          (8장)
  │  UpdateArmRecoil → ConvertRecoilValueFrame
  ▼
걷기 / 앉기 / 달리기 동작            손 기준 피벗                  (9, 10장)
  │  UpdateSprintPose
  ▼
ADS 정렬                           조준 소켓을 화면 중앙으로        (11장)
  │  ApplyAdsToRightHand
  ▼
스웨이와 킥                         조준점 피벗                   (12장)
  │  ApplySwayToRightHand
  ▼
카메라 흔들림 따라가기                카메라 피벗                   (10.5절)
  │  ApplyCameraBobToRightHand
  ▼
ABP의 FABRIK                       팔꿈치와 어깨를 풀어 손을 배치    (14장)
```

맨손 동작([13장](13_BareHandSwing.md))은 이 흐름과 따로 계산되어 별도의 출력 변수에 담긴다.

순서에는 의미가 있다. 뒤의 단계는 앞 단계의 결과를 입력으로 받으므로, ADS는 달리기 자세를 덮어쓸 수 있고 카메라 흔들림은 모든 결과에 똑같이 적용된다.

---

[목차](../PlayerAnimInstance_Math.md) | 다음: [2. 좌표계](02_CoordinateSystems.md)
