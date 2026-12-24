# 엎드리기와 포복 이동 (Prone)

작성일: 2026-12-24

플레이어가 Z 키로 엎드리고, 엎드린 상태에서 양팔로 땅을 짚으며 기어간다. 이동은 `UPlayerMovementComponent`, 카메라는 `UPlayerCameraComponent`, 팔 동작은 `UPlayerCharacterAnimInstance`가 코드로 만든다. 구조는 앉기(`Docs/Crouch_System.md`)를 그대로 이어 받았다.

## 1. 사용법

| 입력 | 동작 |
|---|---|
| Z (IA_PlayerProne) | 엎드리기 / 일어서기 토글 |
| Z, 엎드린 상태 | 선 자세까지 일어선다 |
| 앉기 키 (Ctrl), 엎드린 상태 | 앉은 자세까지만 일어선다 |
| 점프 (Space), 엎드린 상태 | 일어서기만 한다. 점프는 하지 않는다 |
| 달리기 (Shift), 엎드린 상태 | 일어선다. 계속 누르고 있으면 일어선 뒤 달린다. 대시는 일어선 뒤부터 된다 |
| WASD, 엎드린 상태 | 포복 이동 |

- 엎드리기는 땅 위(`EMS_Move`)에서만 된다. 공중, 슬라이드, 대시, 벽 달리기, 맨틀, 다운, 사망, 스크립트 이동(캐비닛, 엘리베이터 등) 중에는 Z를 눌러도 아무 일도 없다.
- 엎드린 상태에서는 달리기, 대시, 슬라이드, 점프, 벽 달리기, 맨틀, 기울이기(Q/E)가 막힌다.
- 머리 위가 막혀 있으면 일어서지 못하고 엎드린 채로 남는다. 막힌 곳을 기어서 빠져나오면 그때 일어선다. 앉기와 같다.
- 포복으로 난간을 넘어 떨어지면 자동으로 일어선다.
- 키는 설정 화면의 키 설정에서 "엎드리기 / 일어서기"로 바꿀 수 있다.

## 2. 에셋 변경

에디터를 닫은 상태에서 스크립트로 만들고 저장했다. 에디터에서 열어 확인만 하면 된다.

| 에셋 | 변경 |
|---|---|
| `Content/BORANAGA/Input/IA_PlayerProne` | 새로 만듦. IA_PlayerCrouch를 복사했다 (Digital bool, 트리거 없음) |
| `Content/BORANAGA/Input/IMC_Player` | Z 매핑 추가. Player Mappable 이름 `Prone` |
| `Content/BORANAGA/Character/BP_PlayerCharacter` | `Editor Assign > ProneAction`에 IA_PlayerProne 지정 |
| `Content/BORANAGA/Character/ABP_PlayerCharacter` | AnimGraph의 줍기 레이어와 ThrowingSlot 사이에 포복 레이어 노드 추가 (3.3절) |

## 3. 동작 방식

### 3.1 이동과 캡슐

엎드리기는 새 이동 상태가 아니고, 앉기처럼 `EMS_Move` 안의 자세다. 캡슐이 앉은 높이보다 더 내려간다.

| 자세 | 캡슐 반높이 | 반지름 | 눈 높이 |
|---|---|---|---|
| 서기 | 90 | 40 | 160 |
| 앉기 | 40 | 40 | 90 |
| 엎드리기 | 30 | 30 | 44 |

- 캡슐은 반지름 40으로는 80cm 아래로 내려갈 수 없다. 그래서 앉은 높이(40)에서 엎드린 높이(30)로 가는 동안 반지름도 40에서 30으로 같이 줄인다 (`GetRadiusForHalfHeight`). 엎드린 캡슐은 높이 60cm라 60cm보다 높은 틈은 기어서 지나갈 수 있다.
- `ResizeCapsuleSafely`에 반지름 인자를 추가했다. 줄일 때는 발바닥 위치를 유지하며 안쪽으로 줄이고, 키울 때는 최종 모양으로 겹침 검사를 한 뒤에만 키운다.
- 높이 변화는 일정한 속도(`GoDownSpeed` 110, `GetUpSpeed` 90 cm/s)이고, 끝의 `EaseDistance`(12cm) 동안 느려진다. 서기에서 엎드리기 약 0.6초, 엎드리기에서 서기 약 0.75초다.
- 일어설 때 앉기 입력이 켜져 있으면 앉은 높이에서 멈춘다.
- 엎드린 상태의 이동 속도는 `ProneSpeed`(90 cm/s)이고, 높이가 바뀌는 동안은 `TransitionMoveScale`(0.5)을 곱한다.
- 상태 플래그
  - `bProneWanted`: Z 토글의 소망. 땅을 벗어나거나 `EMS_Move`가 아닌 상태가 되면 꺼진다.
  - `bIsProne`: 소망이 켜져 있거나 캡슐이 앉은 높이보다 낮은 동안 true. 속도와 각종 금지에 쓰인다.
  - `bProneTransition`: 엎드리기 코드가 캡슐을 움직이는 동안 true. 끝나면 앉기 코드가 캡슐을 다시 맡는다.
- 엎드린 동안 `bIsCrouching`도 true다. 그래서 앉기에 걸려 있던 금지(대시, 벽 달리기, 맨틀, 달리기)가 그대로 적용된다.

### 3.2 카메라

- 카메라 높이는 서기, 앉기, 엎드리기를 한 줄로 섞는다. 앉기 알파로 서기와 앉기를 섞은 뒤, 엎드리기 알파(`GetProneAlpha`)로 `ProneCameraPosition`(0, 0, 14)까지 섞는다. 나머지 카메라 값은 `CrouchCameraData`를 쓴다.
- 이동 흔들림은 걷기/앉기와 같은 보행 흔들림 시스템에 포복(`ProneBob`, `GaitIndex_Prone`)을 추가했다. 한 주기(`StrideLength` 75cm)가 양팔 한 번씩이고, 어깨가 구르듯 좌우 롤과 흔들림이 크다.
- 이 위상이 팔 동작과 공유된다. 위상 0에서 오른손, 0.5에서 왼손이 땅을 짚고, 그 순간 발소리 시스템이 손 짚는 소리를 낸다 (`FootstepSettings.Prone`, 볼륨 0.25, 손 위치 바로 아래에서 재생).
- 엎드리는 동안과 일어서는 동안은 앉기 카메라 셰이크가 나오지 않는다. 대신 `ProneDownCameraShake`(몸이 땅에 닿을 때), `ProneUpCameraShake`(밀고 일어날 때)를 BP에서 지정할 수 있다. 비어 있으면 아무것도 나오지 않는다.

### 3.3 팔 포복 동작

`UpdateProneCrawl`이 매 프레임 마지막 팔 단계로 실행된다. 팔 위치는 "포복 좌표계"에서 정한다. 원점은 카메라, X는 앞, Y는 오른쪽, Z는 위이고, 시선 Yaw와 시선 Pitch의 `ViewPitchFollow`(30%)만 따라 돈다. 그래서 위나 아래를 봐도 손은 땅 근처에 있다.

한 팔의 한 주기:

1. 짚기 (`PlantShare` 55%): 손이 `Plant` 지점에 닿고, 몸이 앞으로 가는 만큼 정확히 뒤로 간다. 위상이 이동 거리로 움직이므로 손은 땅의 같은 자리에 붙어 있다.
2. 뻗기 (나머지 45%): 손을 들어 머리 옆을 지나 앞으로 뻗고(`LiftHeight`, `ReachInward`), 조금 더 나갔다가(`ReachOvershoot`) 짚는 지점에 내려온다. 손목은 `PlantRotation`에서 `ReachRotation`으로 돌았다 돌아온다.

양팔은 반 주기 차이로 번갈아 움직이고, 팔꿈치는 바깥 아래(`Elbow`)를 향한다. 어깨에서 `MaxReach`(58cm)보다 멀어지지 않게 자른다.

손에 든 것에 따라 다르게 움직인다.

| 상태 | 왼팔 | 오른팔 |
|---|---|---|
| 맨손 (던진 뒤 빈손 포함) | 포복. 멈추면 `Rest` 자세로 앞에 짚고 쉰다 | 포복. 멈추면 쉰다 |
| 총 (소총, 샷건, 권총 등) | 움직일 때만 총에서 손을 떼고 포복 | 총을 낮게 옆으로 눕혀 들고(`CarryLocation`, `CarryRotation`) 오른팔 주기에 맞춰 앞뒤로 움직인다 |
| 오른손 손전등 | 움직일 때만 포복 | 손전등을 같은 방식으로 낮게 든다 |
| 손전등 + 한손 무기 (Harries) | 움직일 때 손전등을 쥔 채로 포복 | 무기를 낮게 든다 |
| 투척 무기 들기 | 움직일 때만 포복 | 투척 무기를 낮게 든다 |

- 아이템을 들고 있을 때 멈추면 양손이 원래 무기 자세로 돌아온다. 엎드려서 바로 쏠 수 있게 하기 위해서다.
- 사격, 재장전, 무기 교체, 조준(ADS), 투척 조준과 투척 중에는 포복 팔이 `BusyHalfLife`(0.07초)로 빠지고 무기 자세가 된다. 이동은 계속 포복 속도다.
- 아이템 줍기 동작 중에는 줍는 팔이 포복 레이어보다 우선한다.
- 팔의 IK 목표는 ABP의 새 노드가 받는다: LocalToComponent, TwoBoneIK hand_l, ModifyBone hand_l, TwoBoneIK hand_r, ModifyBone hand_r, ComponentToLocal. 입력 변수는 `ProneLeft/RightAlpha`, `ProneLeft/RightLocation`, `ProneLeft/RightRotation`, `ProneLeft/RightElbow`다. 들고 있는 아이템을 낮추는 것(`ProneCarryAlpha`)은 노드가 아니라 오른손 최종 목표(`ConvertedCurrentRecoil`, 투척은 `ThrowRight*`)에 직접 더한다.

## 4. 조정 값

### 4.1 이동 (`DT_PlayerMovement` 행의 `Prone`, 또는 컴포넌트의 `ProneSettings`)

| 이름 | 기본값 | 의미 |
|---|---|---|
| `bEnableProne` | true | 끄면 Z가 아무것도 하지 않는다 |
| `ProneSpeed` | 90 | 포복 속도 (cm/s) |
| `ProneCapsuleHalfHeight` | 30 | 엎드린 캡슐 반높이 |
| `ProneCapsuleRadius` | 30 | 엎드린 캡슐 반지름. 반높이보다 클 수 없다 |
| `GoDownSpeed` / `GetUpSpeed` | 110 / 90 | 캡슐 높이 변화 속도 (cm/s) |
| `EaseDistance` | 12 | 끝에서 느려지는 구간 (cm) |
| `TransitionMoveScale` | 0.5 | 자세가 바뀌는 동안의 이동 속도 비율 |

### 4.2 카메라 (`BP_PlayerCharacter`의 PlayerCameraComponent)

| 이름 | 기본값 | 의미 |
|---|---|---|
| `ProneCameraPosition` | (0, 0, 14) | 엎드린 캡슐 중심 기준 카메라 위치. 눈 높이 = 30 + 14 |
| `ProneBob` | 보폭 75, 위치 (0.6, 1.2, 0.7), 회전 (0.5, 0.8, 1.6) | 포복 흔들림. 보폭은 팔 주기와 손 짚는 소리 간격도 정한다 |
| `FootstepSettings.Prone` | 볼륨 0.25, 피치 0.85, 소음 0.2 | 손 짚는 소리 |
| `ProneDownCameraShake` / `ProneUpCameraShake` | 없음 | 엎드리기 끝 / 일어서기 시작 셰이크 |

### 4.3 팔 (`DT_PlayerAnim` 행의 `ProneSettings`)

오른팔 값이고, 왼팔은 좌우 거울상이다. 위치는 포복 좌표계(cm), 회전은 손바닥을 아래로, 손가락을 앞으로 한 손에 더하는 값이다 (Pitch = 손가락 위로, Yaw = 손가락 옆으로, Roll = 손가락 축 회전).

| 이름 | 기본값 | 의미 |
|---|---|---|
| `bEnable` | true | 끄면 엎드려도 팔은 들고 있는 아이템 자세 그대로다 |
| `EnterHalfLife` / `ExitHalfLife` | 0.12 / 0.1 | 레이어가 들어오고 빠지는 속도 |
| `BusyHalfLife` | 0.07 | 사격 등으로 포복 팔을 떼고 다시 잡는 속도 |
| `ViewPitchFollow` | 0.3 | 포복 좌표계가 시선 Pitch를 따르는 비율 |
| `CameraBobFollow` | 0.2 | 팔이 카메라 흔들림을 따르는 비율. 낮을수록 짚은 손이 땅에 붙어 보인다 |
| `MaxReach` | 58 | 어깨에서 손목까지 최대 거리 |
| `PlantShare` | 0.55 | 한 주기 중 손이 땅에 있는 비율 |
| `Plant` | (66, 21, -29) | 손을 짚는 지점 |
| `LiftHeight` / `ReachInward` / `ReachOvershoot` | 11 / 5 / 4 | 뻗을 때 들어 올리는 높이 / 안쪽으로 오는 거리 / 더 나가는 거리 |
| `Elbow` | (20, 70, -45) | 팔꿈치 방향 목표 |
| `PlantRotation` / `ReachRotation` | (-4, -14, 6) / (18, -6, 28) | 짚을 때 / 뻗을 때 손 회전 |
| `Rest` / `RestRotation` | (56, 17, -28) / (-2, -22, 10) | 맨손으로 멈췄을 때 |
| `CarryLocation` / `CarryRotation` | (-6, 3, -9) / (-8, 6, 38) | 아이템을 낮게 드는 자세 (카메라 축) |
| `CarryCycleScale` / `CarryRoll` | 0.22 / 5 | 아이템이 오른팔 주기를 따르는 비율 / 좌우 롤 |

## 5. 알아 둘 점

1. 손이 화면에 잘 보이도록 짚는 높이(`Plant.Z` -29)는 실제 땅(눈 아래 44cm)보다 15cm쯤 높다. 시야각 90에서 실제 땅 높이로 두면 손이 화면 아래 끝에 걸린다. 아래를 많이 내려다보면 손이 땅에서 조금 떠 보일 수 있다. 줄이려면 `Plant.Z`, `Rest.Z`를 낮추거나 `ViewPitchFollow`를 올린다.
2. 캡슐은 머리와 어깨 부분만 덮는다. 뒤로 뻗은 다리에는 충돌이 없어서, 벽에 등을 대고 엎드리면 다리가 벽을 통과하는 셈이다. 1인칭이라 보이지는 않는다.
3. 엎드린 상태에서 시선 상하 제한은 따로 두지 않았다.
4. 엎드리기는 토글만 있다. 설정의 앉기 토글/홀드 모드와는 상관없다. 앉기가 홀드 모드일 때 엎드린 상태에서 Ctrl을 누르면 누르는 동안만 앉고, 놓으면 일어선다.
5. 손가락은 맨손 기본 자세 그대로다. 손바닥을 편 손 포즈 애니메이션은 만들지 않았다.

## 6. 확인한 것

- 헤드리스 테스트 월드(바닥, 높이 70cm 천장, 1m 난간)
  - 서기에서 엎드리기 0.7초, 눈 높이 160에서 44.
  - 포복 속도와 손 짚는 소리(이동 거리 / 보폭 x 2회).
  - Z로 일어서기, 점프로 일어서기(점프 없음), Ctrl로 앉은 자세까지, Shift로 일어선 뒤 달리기.
  - 공중에서는 엎드리기 거부, 천장 아래에서는 일어서기가 막혔다가 빠져나온 뒤 일어섬, 난간에서 떨어지면 일어섬, 엎드린 동안 기울이기 불가.
- 맨손, 소총, 권총, 손전등, 수류탄을 든 상태로 1인칭과 옆에서 본 화면을 위상별로 캡처해 팔 동작을 확인했다.
- 자동화 테스트 `FPS.Prone.CrawlPlant`, `FPS.Prone.SettingsValidate` 추가. FPS 테스트 전체에서 실패는 원래 있던 `FPS.Audio.UI.Assets`(UI 사운드 미등록)뿐이다.
- PIE에서 직접 조작한 느낌은 아직 확인하지 않았다. 손 위치와 회전은 4.3절 값으로 조정한다.

## 7. 파일

| 파일 | 내용 |
|---|---|
| `Public/Characters/Player/PlayerMovementData.h` | `FPlayerProneSettings`, `FPlayerMovementRow::Prone` |
| `Public/Characters/Player/PlayerMovementComponent.h` | 엎드리기 API, 상태 플래그 |
| `Private/Characters/Player/PlayerMovementLocomotion.cpp` | `TickProneCapsule`, 속도, 점프 금지, 난간에서 해제 |
| `Private/Characters/Player/PlayerMovementInput.cpp` | `CanEnterProne`, `SetProneWanted`, 기울이기 금지 |
| `Private/Characters/Player/PlayerMovementCollision.cpp` | `ResizeCapsuleSafely` 반지름 인자 |
| `Private/Characters/Player/PlayerMovementComponent.cpp` | 상태 변경과 런타임 리셋 처리 |
| `Private/Characters/Player/PlayerMovementSettings.cpp` | DataTable 행 적용과 검증 |
| `Public/Characters/Player/CharacterPlayer.h`, `Private/.../CharacterPlayer.cpp` | `ProneAction`, `StartProneInput`, 점프/달리기/앉기 키 처리 |
| `Private/Settings/GameKeyBindings.cpp` | 키 설정 화면 "엎드리기 / 일어서기" |
| `Public/Characters/Player/PlayerCameraComponent.h`, `Private/.../PlayerCameraComponent.cpp` | 카메라 높이, `ProneBob`, 셰이크, 손 짚는 소리 위치 |
| `Public/Characters/Player/PlayerGaitBobSettings.h` | `MakeProneDefault` |
| `Public/Characters/Player/PlayerFootstepSettings.h` | `Prone` 발소리 설정 |
| `Public/Characters/Player/ProneCrawlSettings.h`, `Private/.../ProneCrawlSettings.cpp` | 팔 포복 동작 계산 |
| `Public/Data/PlayerAnimationData.h` | `ProneSettings` |
| `Public/Animations/PlayerCharacterAnimInstance.h`, `Private/Animations/PlayerCharacterAnimInstance.cpp` | `UpdateProneCrawl` (Prone 영역) |
| `Private/Characters/Player/ProneTests.cpp` | 자동화 테스트 |
