# 발전기(APowerGenerator)와 비상등(AEmergencyLight)

작성일: 2026-12-22

## 1. 개요

발전기가 파괴되거나 플레이어가 패널로 끄면(2027-01-02, [PowerSwitchPanel.md](PowerSwitchPanel.md)) 발전기에 지정된 `ADestructibleLight`들의 전력 공급이 끊겨 빛이 꺼지고, 같은 호출 안에서 지정된 비상등들이 켜진다.

- 꺼지는 조명은 **파괴되지 않는다.** 체력, 메시, 스위치 상태(`bLightEnabled`)는 그대로이고 전력(`bHasExternalPower`)만 `false`가 된다.
- 비상등은 자체 배터리로 동작한다는 컨셉이라 외부 전력의 영향을 받지 않는다.

| 파일 | 내용 |
|---|---|
| `Source/FPS_BoranagaJin/Public/Objects/PowerGenerator.h` / `Private/Objects/PowerGenerator.cpp` | 발전기 클래스 |
| `Source/FPS_BoranagaJin/Public/Objects/EmergencyLight.h` / `Private/Objects/EmergencyLight.cpp` | 비상등 클래스 |

기존 파일은 수정하지 않았다. `ADestructibleLight`에 이미 있던 `SetExternalPowerAvailable()`(발전기 연동을 염두에 둔 API)를 그대로 사용한다.

## 2. 클래스 구조

```
ADestructibleObject
├── APowerGenerator          (신규)
└── ADestructibleLight
    └── AEmergencyLight      (신규)
```

- **APowerGenerator**는 `ADestructibleObject`를 직접 상속한다. 체력, 파괴 메시(StaticMesh / GeometryCollection), 화재, 세이브는 부모 기능을 그대로 쓴다.
- **AEmergencyLight**는 `ADestructibleLight`를 상속한다(따라서 `ADestructibleObject`의 자손). 라이트 타입(Point/Spot/Rect), Emissive 머티리얼, 피해 시 깜빡임, 파괴, 세이브를 모두 재사용하고 "비상 모드" 개념만 추가했다. `ADestructibleObject`를 직접 상속하면 조명 기능을 전부 다시 만들어야 해서 이 방식을 택했다.

## 3. 동작 흐름

```
발전기 ReceiveDamage → 체력 0 → BreakObject()
  └ Super::BreakObject()          // 파괴 연출 (부모)
  └ SetGeneratorPowered(false)
       ├ PoweredLights[i]->SetExternalPowerAvailable(false)   // 빛만 꺼짐
       ├ EmergencyLights[i]->ActivateEmergencyLight()         // 비상등 켜짐
       ├ 가동 루프 사운드 정지, PowerLossSound 재생
       └ OnPowerChanged.Broadcast(this, false)
```

`ADestructibleLight` 쪽에서는 `CanProduceLight()`가 `bLightEnabled && bHasExternalPower && !bDestroyed`이므로 전력이 끊기면 라이트 컴포넌트와 Emissive가 모두 꺼지고, 깜빡임(Malfunction) 타이머도 멈춘다. 전력이 돌아오면 원래 스위치 상태대로 다시 켜진다.

## 4. APowerGenerator

### 에디터 속성

| 카테고리 | 속성 | 설명 |
|---|---|---|
| Generator\|Links | `PoweredRooms` (인스턴스 전용) | 이 발전기가 전력을 공급하는 `ARoom` 목록. 등록하면 각 Room의 `RoomLights`가 `PoweredLights`에, `EmergencyLights`가 이 발전기의 `EmergencyLights`에 바로 들어간다. 아래 "Room 단위 지정" 참고 |
| Generator\|Links | `PoweredLights` (인스턴스 전용) | 이 발전기가 전력을 공급하는 `ADestructibleLight` 목록. 레벨에서 스포이드로 지정 |
| Generator\|Links | `PoweredElevators` (인스턴스 전용) | 이 발전기가 전력을 공급하는 `ADestructibleElevator` 목록. 정전되면 그 자리에 멈춘다. [DestructibleElevator.md](DestructibleElevator.md) 참고 |
| Generator\|Links | `PoweredTemperatureRegulators` (인스턴스 전용) | 이 발전기가 전력을 공급하는 `ATemperatureRegulator` 목록. 정전되면 장치가 멈추고 장치가 맡은 방들이 식는다. `PoweredRooms`는 온도에 영향을 주지 않는다. [TemperatureRegulator_Design.md](TemperatureRegulator_Design.md) 참고 |
| Generator\|Links | `PoweredElectricWires` (인스턴스 전용) | 이 발전기가 전력을 공급하는 `ADestructibleElectricWire` 목록. 정전되면 끊어진 전깃줄의 스파크와 감전이 멈춘다. `PoweredRooms`는 전깃줄에 영향을 주지 않는다. [DestructibleElectricWire.md](DestructibleElectricWire.md) 참고 |
| Generator\|Links | `EmergencyLights` (인스턴스 전용) | 고장 시 켜질 `AEmergencyLight` 목록 |
| Generator | `bStartsPowered` (기본 true) | false면 레벨 시작부터 정전 상태(조명 꺼짐, 비상등 켜짐) |
| Generator | `bIsPowered` (읽기 전용, SaveGame) | 현재 전력 상태 |
| Generator\|Sound | `RunningLoopSound` | 가동 중 반복 재생되는 소리 (발전기에 부착) |
| Generator\|Sound | `PowerLossSound` / `PowerOnSound` | 전력 상실 / 복구 순간 1회 재생 |

체력, 파괴 방식, 파괴 이펙트·사운드 등은 부모 `Destruction` 카테고리에서 설정한다.

### 블루프린트 / C++ API

| 함수 | 설명 |
|---|---|
| `SetGeneratorPowered(bool)` | 전력 상태 변경. 파괴된 발전기는 켤 수 없다(경고 로그). 플레이어의 `ON` / `OFF` 패널이 이 함수를 쓴다. 다른 고장 원인(연료, 이벤트)을 나중에 붙일 때 이 함수를 호출하면 된다 |
| `IsGeneratorPowered()` | 현재 전력 상태 |
| `ApplyPowerStateToLinkedActors()` | 현재 상태를 연결된 조명에 다시 보낸다 |
| `OnPowerChanged` (이벤트) | `(Generator, bPowered)`. 상태가 실제로 바뀔 때만 브로드캐스트. 경보, 문 잠금 해제 같은 연출 연결용 |
| `AssignLightsFromRooms()` (에디터 버튼, Generator\|Links) | `PoweredRooms`의 조명을 다시 읽어 두 목록을 갱신한다. Room 쪽 목록을 바꾼 뒤 누르면 된다 |
| `RestoreDestructibleObject()` | 부모 복구 + 전력 복구(조명 켜짐, 비상등 꺼짐) |

### 세부 처리

- **BeginPlay 순서 문제**: 액터 BeginPlay 순서는 정해져 있지 않고, 조명은 자기 BeginPlay에서 `bStartsEnabled`로 스위치를 초기화한다. 그래서 발전기는 BeginPlay에서 한 번, **다음 틱에 한 번 더** 상태를 보낸다.
- **세이브/로드**: `bIsPowered`는 SaveGame. 조명도 `bHasExternalPower`, `bLightEnabled`를 각자 저장하지만, 발전기 `OnAfterLoad`에서 상태를 다시 보내므로 로드 순서와 관계없이 결과가 같다. 로드 시에는 사운드와 `OnPowerChanged`를 발생시키지 않는다(복원이지 변화가 아니므로). 파괴된 상태로 로드되면 항상 정전으로 처리한다.
- **Room 단위 지정** (2026-12-23):
  - `PoweredRooms`를 Details에서 바꾸면(`PostEditChangeProperty`) 곧바로 동기화한다. 각 Room의 `RoomLights`는 `PoweredLights`에, Room의 `EmergencyLights`는 발전기의 `EmergencyLights`에 추가한다. Room의 `RoomLights`에 비상등이 잘못 들어 있으면 `EmergencyLights` 쪽으로 넣는다.
  - 동기화로 추가한 항목은 에디터 전용 목록(`LightsAddedFromRooms`, `EmergencyLightsAddedFromRooms`)에 기록해 두고, 다음 동기화 때 먼저 빼고 다시 채운다. 그래서 Room을 목록에서 빼면 그 Room 조명도 빠지고, **손으로 넣은 조명은 남는다.** 손으로 넣은 조명이 Room에도 있으면 손으로 넣은 것으로 취급되어 Room을 빼도 남는다.
  - Room의 조명 목록은 Room 쪽 Auto Assign으로 나중에 바뀔 수 있다. 그때는 발전기의 **Assign Lights From Rooms** 버튼을 다시 누르면 된다. 누르지 않아도 게임 시작 시 `BeginPlay`가 `PoweredRooms`의 조명을 목록에 한 번 더 합쳐서(추가만, 중복 없음) 빠진 조명이 없게 한다.
  - 같은 Room을 두 발전기에 등록하면 두 발전기 모두 그 조명을 제어한다. 이때는 아래 7절처럼 마지막으로 상태를 보낸 발전기가 이긴다.
- **잘못된 연결**: `PoweredLights`에 비상등을 넣으면 무시되고 경고 로그가 나온다(목록 수정 시와 BeginPlay 시). 비상등은 `EmergencyLights`에 넣어야 한다.

## 5. AEmergencyLight

### 기본값 (생성자)

- `bStartsEnabled = false`: 평소에는 꺼져 있다.
- `LightColor = (1, 0.05, 0.02)`: 붉은색. BP나 인스턴스에서 바꿀 수 있다.
- 나머지 조명 설정(타입, 세기, 반경, Emissive 머티리얼)은 `ADestructibleLight`와 같다.

### 에디터 속성

| 카테고리 | 속성 | 설명 |
|---|---|---|
| Emergency Light | `ActivateSound` | 켜지는 순간 1회 재생 |
| Emergency Light\|Beacon | `bRotateLightWhenActive` (기본 false) | 켜져 있는 동안 `LightRoot`를 로컬 Z축으로 회전 (경광등). Spot Light와 함께 쓰는 용도 |
| Emergency Light\|Beacon | `BeaconRotationSpeed` (기본 180 deg/s) | 회전 속도 |
| Emergency Light | `bEmergencyActive` (읽기 전용, SaveGame) | 비상 모드 요청 상태 |

### API

| 함수 | 설명 |
|---|---|
| `ActivateEmergencyLight()` | 비상 모드 ON → 스위치 ON. 처음 켜질 때만 사운드 |
| `DeactivateEmergencyLight()` | 비상 모드 OFF → 스위치 OFF |
| `IsEmergencyActive()` | 비상 모드 여부 |

### 세부 처리

- 비상등도 피해를 받으면 깜빡이고, 체력이 0이 되면 부모 규칙대로 파괴되어 꺼진다.
- 파괴된 상태에서 `ActivateEmergencyLight()`가 와도 요청(`bEmergencyActive`)은 기억한다. 이후 `RestoreDestructibleObject()`로 복구되면 발전기가 여전히 정전이면 다시 켜진다.
- 틱은 경광등 회전이 필요할 때만 켜진다(평소에는 꺼져 있음).

## 6. 사용 방법

1. `APowerGenerator`를 부모로 BP를 만든다(예: `BP_PowerGenerator`). `IntactMesh`, `BrokenMesh` 또는 `FracturedMesh`, `MaxHealth`, 사운드를 설정한다.
2. `AEmergencyLight`를 부모로 BP를 만든다(예: `BP_EmergencyLight`). 메시, 라이트 타입, Emissive 머티리얼 슬롯을 기존 `BP_DestructibleLED`처럼 설정한다.
3. 레벨에 배치한 발전기 인스턴스의 Details에서 `PoweredLights`에 끌 조명을, `EmergencyLights`에 켤 비상등을 지정한다. 방 단위로 지정하려면 먼저 Room에서 **Auto Assign Room Objects**를 눌러 조명 목록을 채운 뒤, 발전기의 `PoweredRooms`에 그 Room들을 넣는다.
4. PIE에서 발전기를 쏴서 파괴하면 지정된 조명이 꺼지고 비상등이 켜진다.

참고 (2026-12-23): `ARoom`의 `RoomLights`(일반 `ADestructibleLight`, 비상등 제외)와 `EmergencyLights`(`AEmergencyLight`) 목록은 Room의 **Auto Assign Room Objects** 버튼이 RoomObjectBounds 안의 조명으로 채운다. 발전기는 `PoweredRooms`를 통해 이 목록을 읽어 자기 목록에 복사한다. Room 쪽 내용은 [Room_AutoAssign.md](Room_AutoAssign.md).

## 7. 제약 및 남은 작업

- **확인 범위**: 에디터 타깃 빌드 성공(새 파일에서 경고 없음)까지 확인했다. PIE와 세이브/로드는 직접 확인하지 못했다. Room 단위 지정(2026-12-23)은 LV_Boranaga_5에서 헤드리스로 확인했다: Room 2개 등록 시 두 Room 조명과 비상등이 들어가고, 하나를 빼면 그 Room 조명만 빠지며 손으로 넣은 조명은 남고, 버튼으로 다시 동기화된다(맵은 저장하지 않음). BeginPlay 합치기는 PIE에서 확인하지 못했다.
- BP 에셋(발전기, 비상등)과 레벨 배치는 아직 없다. 위 6절대로 만들어야 한다.
- 한 조명을 여러 발전기에 지정하면 마지막으로 상태를 보낸 발전기가 이긴다(전력 합산 없음). 필요하면 조명 쪽에 공급원 카운트를 두는 방식으로 확장할 수 있다.
- 전력이 끊기는 원인은 파괴와 플레이어의 패널 조작이다. 다른 원인은 `SetGeneratorPowered(false)`를 호출하면 된다.
- 정전과 비상등 점등 사이 지연(예: 1초 후 켜짐), 비상등 점멸 패턴, 에디터에서 연결선 표시는 구현하지 않았다.
- `SoundID.h`에 `Generator_Start` / `Generator_Stop`이 있지만, 기존 `ADestructibleObject`처럼 `USoundBase`를 직접 지정하는 방식으로 만들었다.
