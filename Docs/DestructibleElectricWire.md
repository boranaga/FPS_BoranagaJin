# 전깃줄 (ADestructibleElectricWire)

작성일: 2026-12-31

![왼쪽은 끊어져서 양쪽으로 늘어진 전깃줄, 오른쪽은 절단면에서 튀는 스파크](Images/DestructibleElectricWire_Result.jpg)

## 1. 개요

천장, 벽면, 바닥 테두리에 설치하는 전깃줄이다. `ADestructibleObject`를 상속한다. 손상되면 맞은 자리에서 끊어지고, 끊어진 양쪽 줄이 피직스로 늘어진다. 절단면에서는 불규칙한 간격으로 스파크가 튀고, 절단면에 닿으면 감전된다.

## 2. 결정한 내용

| 번호 | 항목 | 결정 |
|---|---|---|
| 1 | 끊어지는 위치 | 맞은 자리 |
| 2 | 끊어진 뒤 | 양쪽 줄이 모두 늘어지고 절단면 두 개가 모두 위험하다 |
| 3 | 늘어진 줄 | 짧은 물리 조각을 관절로 이은 사슬. 플레이어가 부딪히거나 쏘면 흔들리고, 길을 완전히 막지는 않는다 |
| 4 | 스파크 | 끊어진 뒤에만 절단면에서 불규칙한 간격으로 튄다 |
| 5 | 감전 | 데미지, 카메라 흔들림, 약한 밀려남 |
| 6 | 피해 대상 | 플레이어와 Enemy |
| 7 | 전력 | 발전기에 연결할 수 있다. 정전되면 스파크와 감전이 멈춘다. 연결하지 않으면 항상 전기가 흐른다 |
| 8 | 수리 | 수리 키트로 고친다. 전기가 흐르는 중에도 고칠 수 있고, 그동안 감전될 수 있다 |
| 9 | 가스 | 스파크가 새어 나온 가스를 폭발시킨다 (B안) |

## 3. 설치 방법

1. `/Game/BORANAGA/Objects/ElectricWire/BP_DestructibleElectricWire`를 레벨에 놓는다. 처음 길이는 X 방향으로 4m다.
2. `WireSpline`의 점을 옮기거나 추가해서 모양을 만든다. 직각으로 꺾을 때는 점의 타입을 Linear로 바꾼다.
3. 줄의 중심을 벽, 천장, 바닥에서 **약 3cm 띄운다**. 줄의 충돌 반지름이 표면과 겹치면 끊어진 줄이 튈 수 있다.
4. 발전기에 연결하려면 레벨에 놓은 `APowerGenerator`의 `PoweredElectricWires`에 추가한다. `PoweredRooms`는 전깃줄을 연결하지 않는다.
5. 처음부터 끊어진 전깃줄은 `bStartsCut`을 켜고 `StartCutPosition`(0에서 1)으로 자리를 정한다.

### 얼마나 내려오는가

끊어진 자리에서 양쪽으로 `LooseLength`만큼은 항상 떨어져 나온다. 천장이 높으면 절단면이 바닥에서 `HangHeight` 높이에 오도록 더 길게 떨어져 나온다. 줄이 그보다 짧으면 줄의 끝점까지만 떨어진다. 따라서 끝점 가까이에서 끊어진 쪽은 짧게 매달린다. `LooseLength`가 0이면 양쪽 모두 끝점까지 떨어진다.

## 4. 설정

| 분류 | 속성 | 기본값 | 설명 |
|---|---|---|---|
| Shape | `WireRadius` | 1.2cm | 줄의 굵기 |
| Shape | `WireMesh`, `CutEndMesh`, `WireMaterial` | BP에 지정됨 | 재질을 바꾸면 Used with Spline Meshes를 켜야 한다 |
| Cut | `LooseLength` | 150cm | 한쪽에서 떨어져 나오는 최소 길이 |
| Cut | `bHangsInTheWay` / `HangHeight` | 켜짐 / 100cm | 절단면이 내려올 높이 |
| Cut | `SegmentLength` | 16cm | 물리 조각 하나의 길이 |
| Cut | `bStartsCut` / `StartCutPosition` | 꺼짐 / 0.5 | 처음부터 끊어진 상태 |
| Shock | `ShockDamage` | 20 | 절단면에 닿았을 때의 데미지 |
| Shock | `ShockInterval` | 1초 | 같은 대상이 다시 감전되기까지의 시간 |
| Shock | `ShockDistance` | 10cm | 닿은 것으로 보는 거리 |
| Shock | `ShockKnockback` | 350cm/s | 플레이어를 밀어내는 속도 |
| Sparks | `SparkInterval` | 0.7~4.5초 | 스파크 사이의 시간. 절단면마다 따로 정해진다 |
| Sparks | `SparkDamage` / `SparkRadius` | 5 / 50cm | 스파크 데미지와 범위. 벽 뒤에는 닿지 않는다 |
| Sparks | `bSparksIgniteGas` | 켜짐 | 가스 폭발. 프로젝트의 Fire 설정과 방의 폭발 허용 설정을 따른다 |
| Sparks | `SparkLightIntensity` | 6000 | 번쩍이는 빛. 번쩍임 줄이기 설정을 켜면 25%로 준다 |
| Destructible | `MaxHealth` | 10 | 권총 한 발에 끊어진다 |

수리는 끊어진 뒤에만 할 수 있고, 키트 1개로 5초가 걸린다. 가까운 절단면을 보고 수리한다.

## 5. 동작 방식

- **끊어지기 전**: 고정된 캡슐 충돌과 스플라인 메시다. 틱이 꺼져 있다. 총알에는 맞지만 이동, 시야, 카메라를 막지 않는다.
- **끊어진 뒤**: 떨어진 부분은 0.3kg 캡슐을 `UPhysicsConstraintComponent`로 이은 사슬이 된다. 메시는 조각을 따라 매끄럽게 휜다. 멈추면 물리 계산이 잠든다.
- **부딪힘**: 플레이어 캡슐은 물리 물체를 밀지 않는다. 그래서 몸과 겹친 조각을 전깃줄이 직접 밀어낸다.
- **총격과 폭발**: 가벼운 줄이 날아가지 않도록 `UElectricWireSegment`가 한 번에 받는 속도 변화를 450cm/s로 제한한다.
- **데미지 타입**: `EGameDamageType::Electric`을 추가했다. 플레이어의 피격 음성, 카메라 흔들림, 피격 감속, 수리 중단이 다른 피격과 같게 적용된다. 가스 줄기에 맞았을 때의 비슷한 반응은 [GasPipe_PlayerReaction.md](GasPipe_PlayerReaction.md)에 있다.
- **저장**: 끊어진 자리, 늘어진 모양, 전력 상태를 저장한다. 불러오면 다시 떨어지지 않고 저장할 때의 모양 그대로다.

### 관절 설정을 바꿀 때 주의할 점

- 관절의 Projection을 켜면 벽 모서리를 감은 줄이 멈추지 않고 계속 떨렸다. 그래서 껐다.
- 비틀림 제한도 같은 이유로 없앴다. 둥근 줄이라 비틀림은 보이지 않는다.
- 대신 조각마다 위치 계산 횟수를 32번으로 늘렸다. 줄이면 줄이 고무처럼 늘어난다.

## 6. 파일

| 파일 | 내용 |
|---|---|
| `Public/Objects/DestructibleElectricWire.h`, `Private/Objects/DestructibleElectricWire.cpp` | 전깃줄 |
| `Private/Objects/DestructibleElectricWireTests.cpp` | `FPS.ElectricWire.*` 테스트 |
| `PowerGenerator.h/.cpp` | `PoweredElectricWires` |
| `GameDamageType.h`, `PlayerBreathingComponent.cpp` | `Electric` 데미지 타입 |
| `/Game/BORANAGA/Objects/ElectricWire` | BP, 메시, 재질 |
| `/Game/BORANAGA/Effect/ElectricWire`, `/Game/BORANAGA/Sound/ElectricWire` | 스파크 이펙트, 임시 사운드 |
| `Tools/ElectricWire` | 위 애셋과 사운드를 만드는 스크립트 |

## 7. 확인한 내용

자동 테스트 `FPS.ElectricWire.*` 7개가 통과했다.

| 테스트 | 확인한 내용 |
|---|---|
| Ceiling | 맞은 자리에서 끊어진다. 양쪽 줄이 수직으로 매달려 약 12초 뒤에 멈춘다. 250cm 줄이 떨어지는 동안 1cm 넘게 늘어나지 않는다 |
| Floor | 벽 모서리를 감은 바닥 전깃줄을 10가지 조건으로 끊었을 때 모두 바닥에 놓이고 멈춘다 |
| Shock | 전기가 없으면 무해하고 몸에서 밀려난다. 전기가 있으면 데미지 20과 약 44cm 밀려남. Enemy도 다친다 |
| Sparks | 1~3초로 설정했을 때 간격이 불규칙하고, 한 번에 데미지 5다 |
| Gas | 전기가 흐르는 전깃줄만 새는 가스를 폭발시킨다 |
| Power | 발전기를 끄고 켜면 위험한 상태가 바뀐다 |
| RepairAndSave | 수리, 다시 끊기, 저장과 불러오기, 처음부터 끊어진 상태 |

수리, 온도, 화염병, 가스 등 관련 기존 테스트도 통과했다. 늘어진 모양과 스파크는 `LV_Boranaga_5`를 화면 없이 실행해서 찍은 이미지로 확인했다.

## 8. 확인하지 않은 내용과 제한

- 직접 플레이하면서 느끼는 흔들림, 밀려남, 난이도는 확인하지 않았다.
- 사운드 6개는 스크립트로 합성한 임시 소리이고, 들어 보지 않았다.
- 많이 배치했을 때의 성능은 재지 않았다.
- 레벨에는 배치하지 않았다.
- Enemy는 끊어진 전깃줄을 피해 가지 않는다. 스파크 소리에 반응하지도 않는다.
- 스파크 입자는 중력을 받지 않고 짧게 퍼진 뒤 사라진다.
