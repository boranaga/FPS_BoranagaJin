# 온도 유지장치

- 작성일: 2026-12-30
- 상태: **구현됨 (2026-12-30).** 자동 테스트까지 확인했다. 맵에는 아직 배치하지 않았고 PIE로 확인하지 않았다. 구현 결과는 11장에 있다.
- 함께 볼 문서: [Room 온도 시스템](RoomTemperature_Design.md). 온도 계산식과 플레이어 영향은 그 문서에 있다.

## 1. 요약

온도 유지장치(`ATemperatureRegulator`)는 맵에 설치하는 파괴 가능한 기계다. 발전기에서 전력을 받아, 할당된 Room들의 온도를 유지한다.

```mermaid
flowchart LR
    G[APowerGenerator] -->|전력 있음/없음| R[ATemperatureRegulator]
    R -->|작동/정지| A[Room A]
    R -->|작동/정지| B[Room B]
    R -->|작동/정지| C[Room C]
```

| 클래스 | 맡는 일 | 모르는 것 |
|---|---|---|
| `APowerGenerator` | 연결된 오브젝트에 전력 공급 | 방의 온도 |
| `ATemperatureRegulator` | 전력과 파손 상태로 작동 여부를 정하고 방에 알림 | 온도 계산식 |
| `ARoom` | 온도 계산과 저장 | 전력, 발전기 |

사용자가 정한 조건은 네 가지다. `ADestructibleObject`를 상속하고, 발전기에 매핑되어 전력을 받고, 특정 Room들을 할당받고, 그 Room들의 온도를 유지한다. 나머지는 이 문서에서 정했다.

## 2. 재사용하는 기존 구조

| 기존 코드 | 가져다 쓰는 것 |
|---|---|
| `ADestructibleObject` | 체력, 파괴 메시, 불타기, 저장 |
| `ADestructibleElevator` | 전력을 받는 방식. `SetExternalPowerAvailable(bool)`, 저장되는 `bHasExternalPower`, `BreakObject`와 `RestoreDestructibleObject`에서 작동 여부 비교 |
| `APowerGenerator::PoweredElevators` | 발전기 쪽 매핑 목록. 같은 형태의 목록을 하나 더 추가 |
| `APowerGenerator`의 다음 틱 재전송 | 액터마다 `BeginPlay` 순서가 정해져 있지 않은 문제의 해결 방법 |

## 3. 동작 규칙

### 3.1 작동 조건

**스위치가 켜져 있고, 전력이 있고, 부서지지 않았으면 작동한다.** 스위치는 2027-01-02에 추가했고, 플레이어가 장치의 `ON` / `OFF` 패널로 조작한다([PowerSwitchPanel.md](PowerSwitchPanel.md)). 아래 표는 스위치가 켜진 경우다. 꺼진 장치는 전력이 돌아와도 작동하지 않는다.

| 전력 | 장치 | 결과 |
|---|---|---|
| 있음 | 정상 | 작동. 할당된 방이 유지 온도로 돌아감 |
| 없음 | 정상 | 정지. 전력이 돌아오면 저절로 다시 작동 |
| 있음 또는 없음 | 파손 | 정지. 전력이 돌아와도 작동하지 않음 |

- 체력이 줄어도 부서지기 전까지는 성능이 그대로다.
- 발전기에 매핑되지 않은 장치는 **전력이 있는 것으로** 본다. 엘리베이터의 기본값과 같다. 매핑을 잊은 것일 수 있으므로 게임 시작 때 경고 로그를 남긴다.

### 3.2 방의 유지 온도

유지 온도(`SetPoint`)는 장치가 아니라 **방마다** 정한다. 한 장치가 21℃ 복도와 -18℃ 냉장실을 함께 맡을 수 있다.

작동 중에는 방의 온도를 100초의 시간 상수로 유지 온도에 되돌린다. 맡은 방의 수나 크기에 따라 느려지지 않는다. 창문이 깨진 방은 작동 중이어도 식는다. 487 m³ 방에 창문 1개가 깨지면 계산상 약 -6℃에서 멈춘다.

### 3.3 연결이 겹치거나 없을 때

| 경우 | 결과 |
|---|---|
| 장치 여러 개가 한 방을 맡음 | 하나라도 작동하면 유지. 속도는 더 빨라지지 않음 |
| 장치가 할당된 적 없는 방 | 유지. 기존 맵이 갑자기 얼지 않게 함 |
| 발전기 여러 개가 한 장치에 매핑됨 | **허용하지 않음.** 마지막에 상태를 보낸 발전기가 이기므로 경고 로그를 남김 |
| 할당된 방의 `bEnableTemperature`가 꺼짐 | 무시하고 경고 로그를 남김 |

## 4. 플레이에 미치는 결과

| 사건 | 조명 | 온도 |
|---|---|---|
| 장치에 전력을 주는 발전기 파손 | 그 발전기에 연결된 조명이 꺼짐 | 장치가 맡은 **모든 방**이 식음 |
| 다른 발전기 파손 | 그 발전기에 연결된 조명이 꺼짐 | 변화 없음 |
| 장치 파손 | 변화 없음 | 장치가 맡은 모든 방이 식음 |

불이 꺼진 방과 추운 방이 서로 달라질 수 있다. 플레이어는 추위의 원인이 어디인지 찾아야 하므로, 장치의 상태를 눈과 귀로 알 수 있어야 한다.

- **작동 중:** 낮은 팬 소리, 녹색 상태등
- **전력 없음:** 멈추는 소리가 나고 상태등이 꺼짐
- **파손:** 파괴음이 나고 상태등이 사라짐. 부서진 장치는 그 자리에 남음

상태등은 발광 재질로 만들고 실제 광원은 넣지 않는다. 이 장치 때문에 플레이어의 노출도가 바뀌지 않게 하기 위해서다.

플레이어가 장치나 발전기를 고치는 상호작용은 현재 없다. 그래서 **지금은 한 번 부서지면 되돌릴 방법이 없다.** 이 상태로 맵에 배치한다면 한 장치에 너무 많은 방을 할당하지 않는 것이 좋다.

## 5. 코드 구조

### 5.1 새 클래스

`Public/Objects/TemperatureRegulator.h`, `Private/Objects/TemperatureRegulator.cpp`

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTemperatureRegulatorChanged,
	ATemperatureRegulator*, Regulator, bool, bOperating);

/**
 * Keeps the temperature of its ControlledRooms while it has power and is not broken.
 * Powered by an APowerGenerator (its PoweredTemperatureRegulators list).
 */
UCLASS()
class FPS_BORANAGAJIN_API ATemperatureRegulator : public ADestructibleObject
{
	GENERATED_BODY()
public:
	/** Called by APowerGenerator, like ADestructibleElevator::SetExternalPowerAvailable. */
	UFUNCTION(BlueprintCallable, Category = "Temperature|Power")
	void SetExternalPowerAvailable(bool bAvailable);

	UFUNCTION(BlueprintPure, Category = "Temperature")
	bool IsOperating() const { return bHasExternalPower && !bDestroyed; }

	virtual void RestoreDestructibleObject() override;
	virtual void OnAfterLoad() override;

	UPROPERTY(BlueprintAssignable, Category = "Temperature")
	FOnTemperatureRegulatorChanged OnOperatingChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;

	/** Sends IsOperating() to every room, and updates the sound and status light. Safe to repeat. */
	void ApplyOperatingState();

	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Temperature")
	TArray<TObjectPtr<ARoom>> ControlledRooms;

	UPROPERTY(VisibleInstanceOnly, SaveGame, BlueprintReadOnly, Category = "Temperature|Power")
	bool bHasExternalPower = true;
};
```

소리와 상태등 속성은 생략했다. Tick은 쓰지 않는다. 상태가 바뀔 때만 방에 알린다.

### 5.2 발전기

```cpp
UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Generator|Links")
TArray<TObjectPtr<ATemperatureRegulator>> PoweredTemperatureRegulators;
```

`ApplyPowerStateToLinkedActors()`에 엘리베이터와 같은 반복문을 추가한다. `PoweredRooms`는 지금처럼 조명을 모으는 데만 쓴다. **방을 `PoweredRooms`에 등록해도 온도에는 영향이 없다.**

### 5.3 Room

```cpp
/** Called by ATemperatureRegulator. A room without any regulator keeps its temperature. */
void SetTemperatureControl(ATemperatureRegulator* Source, bool bOperating);
void RemoveTemperatureControl(ATemperatureRegulator* Source);
bool IsTemperatureControlled() const;
```

방은 장치별 작동 여부를 저장하지 않는 임시 목록으로 갖는다. 장치가 한 번이라도 할당되었는지는 `bHasRegulator`로 저장한다. 이 값이 없으면 파괴된 장치가 사라진 방을 "장치가 없는 방"으로 착각해 다시 따뜻해진다.

### 5.4 상태를 다시 보내는 시점

| 시점 | 이유 |
|---|---|
| `BeginPlay`와 다음 틱 | 발전기, 장치, 방의 시작 순서가 정해져 있지 않음 |
| `SetExternalPowerAvailable` | 전력 변화 |
| `BreakObject`, `RestoreDestructibleObject` | 파손과 복구 |
| `OnAfterLoad` | 저장된 파손 상태는 `BreakObject`를 거치지 않고 복원됨 |
| `EndPlay` | 방의 임시 목록에서 자신을 제거 |

여러 번 보내도 결과는 같다. 작동음과 `OnOperatingChanged`는 실제로 상태가 바뀔 때만 실행한다. 로드 중에는 파손음이나 정지음을 재생하지 않는다.

## 6. 저장

| 데이터 | 저장 위치 |
|---|---|
| 체력, 파손, 불타는 상태 | `ADestructibleObject` (기존) |
| `bHasExternalPower` | 장치. 로드 후 발전기가 다시 보낸 값이 우선 |
| `bSwitchedOn` | 장치 (2027-01-02 추가) |
| 방 온도, `bHasRegulator` | `ARoom` |
| `ControlledRooms`, 발전기 매핑 | 저장하지 않음. 맵에 배치된 값 사용 |

`bDestroyActorAfterBreak`는 끈 상태로 쓴다. 액터가 월드에서 사라지면 현재 저장 시스템이 파손 상태를 기록할 수 없다.

## 7. 에디터에서 쓰는 방법

1. `/Game/BORANAGA/Objects/TemperatureRegulator/BP_TemperatureRegulator`를 맵에 놓는다.
2. 장치의 `ControlledRooms`에 온도를 유지할 Room들을 넣는다.
3. 발전기의 `PoweredTemperatureRegulators`에 장치를 넣는다.
4. 특별한 방은 Room의 `SetPoint`와 `InitialTemperature`를 바꾼다.

장치가 맡을 방은 장치의 위치와 관계없으므로 자동 매핑은 넣지 않는다. 게임 시작 때 빈 `ControlledRooms`, 빈 항목, 발전기 미연결, 중복 연결을 경고 로그로 알린다.

`LV_Boranaga_5`는 방 44개 중 43개에 발전기가 하나씩 있다. 장치도 방마다 놓으면 추위가 한 방에서 끝나 이웃 방으로 피하기 쉽다. **가까운 방 4~6개를 한 구역으로 묶어 장치 하나를 두는 배치를 권한다.** 전체로는 약 8~11개다. 이 수는 제안이며 플레이로 확인한 값이 아니다.

## 8. 구현 단계

1~4단계를 구현했다. 5단계 맵 배치는 아직 하지 않았다.

| 단계 | 내용 | 완료 기준 |
|---|---|---|
| 1 | 클래스, 방 연결, 파손과 복구 | 장치를 부수면 할당된 방만 식는다 |
| 2 | 발전기 매핑 | 발전기를 부수면 장치가 멈추고, 다시 켜면 작동한다 |
| 3 | 저장과 경고 로그 | 저장 전후의 작동 상태가 같다 |
| 4 | 메시, 소리, 상태등 | 가까이 가면 작동 여부를 알 수 있다 |
| 5 | 맵 배치 | 구역별 장치와 발전기 연결 |

## 9. 테스트 항목

- 전력이 있고 정상일 때만 작동한다.
- 부서진 장치는 전력을 다시 줘도 작동하지 않고, `RestoreDestructibleObject()` 후에는 작동한다.
- 할당된 방만 식고 다른 방은 변하지 않는다(문이 닫힌 경우).
- 장치 두 개가 맡은 방은 하나가 멈춰도 유지된다.
- 장치가 할당된 적 없는 방은 식지 않는다.
- 파손된 상태를 저장하고 로드하면 방이 계속 식는다.
- 발전기, 장치, 방의 `BeginPlay` 순서를 바꿔도 결과가 같다.
- 발전기의 `PoweredRooms`를 바꿔도 온도에 영향이 없다.

## 10. 1차에서 제외

- 장치 용량, 맡은 방의 수에 따른 성능 저하
- 플레이어가 유지 온도를 바꾸는 조작 (켜고 끄는 조작은 2027-01-02에 추가)
- 수리 상호작용
- Enemy가 장치를 노리고 부수는 행동

## 11. 구현 결과 (2026-12-30)

`BP_TemperatureRegulator`의 구성은 다음과 같다. 전용 모델과 녹음이 없어 **모양과 소리는 임시**다.

| 항목 | 값 |
|---|---|
| 메시 | 기존 환풍기 `SM_SP_VentFan`의 복사본 `SM_TemperatureRegulator`. 원본에 단순 충돌이 없어 상자 충돌을 추가했다 |
| 파손된 메시 | 같은 메시. 표시등 부분만 어둡다 |
| `MaxHealth` | 60 |
| `BreakImpulse` | 0. 무거운 기계라 날아가지 않는다 |
| 상태등 | `M_RegulatorLamp_On`(녹색), `M_RegulatorLamp_Off`(꺼짐) |
| 소리 | 반복음, 시작음, 정지음은 스크립트로 합성했다. 약 13m까지 들린다. 파괴음은 문 파괴음을 쓴다 |

- 팬은 돌지 않는다. 메시가 한 덩어리로 되어 있다.
- 9장의 항목은 `FPS.Temperature.Regulator`, `Generator`, `Save`, `Assets`로 확인했다.
- 경고 로그는 `[Temperature]`로 시작한다.

**남은 일:** 맵 배치(7장의 구역 단위 제안), PIE 확인, 소리 듣기, 전용 메시.
