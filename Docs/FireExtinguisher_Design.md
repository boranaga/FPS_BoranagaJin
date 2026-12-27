# 소화기 아이템 설계 — AFireExtinguisherItem

기준은 프로젝트 HEAD `671acc8`의 C++과 [화재·폭발 분석](FireAndExplosion_Analysis.md), [미션 02 「괴물이 지른 불」](Mission_Design.md)이다. 이 문서는 구현 전 설계다. **현재 코드**로 명시한 부분 외에 신규 클래스, 함수, 수치와 애셋 이름은 제안이다.

## 1. 플레이 경험과 범위

플레이어가 벽걸이 소화기를 주워 일반 인벤토리의 **사용**으로 양손에 든다. 화염 하단을 조준하고 좌클릭을 유지하면 약제가 분사된다. 버튼을 놓으면 즉시 멈추고, 잠시 뒤를 살피고 다시 뿌려도 직전 진압량이 일부 남는다. 무기 단축키로 전환하면 분사를 끊고 무기를 꺼낸다. 빈 소화기는 보관하거나 버릴 수 있다.

첫 버전은 지정 설비 한 곳과 일반 가연성 물체를 대상으로 한다. 분사음이 위협의 발소리를 가릴 수 있고 분사 중에는 사격할 수 없다. 탄약, 투사체, 폭발 피해는 사용하지 않는다. 적 공격, 가스 제거, 산소 보충, 충전소, 괴물의 방화 AI는 별도 작업이다.

**핵심 결정** — 소화기는 약제를 소비하고 명중량을 전달한다. 화원은 자기 진압량과 재발화 가능 시각을 관리한다. 미션은 지정된 화원들의 상태를 관찰한다. 이렇게 하면 소화기를 교체해도 같은 화원의 진행도가 유지되고 일반 화재에도 같은 도구를 쓸 수 있다.

## 2. 현재 코드에서 확인한 연결 지점

| 현재 구현 | 설계에 미치는 영향 |
|---|---|
| [AItem](../Source/FPS_BoranagaJin/Public/Items/Item.h)과 [구현](../Source/FPS_BoranagaJin/Private/Items/Item.cpp)에서 UseItem은 기본 false, IsConsumable은 true, Equip은 비어 있다. | 장착 요청, 비소모성, 부착, 입력, 장착 완료를 명시적으로 구현한다. |
| [InventorySystemComponent.cpp](../Source/FPS_BoranagaJin/Private/Items/InventorySystemComponent.cpp)의 TryUseItemInventorySlot은 UseItem 성공 후 소모품만 한 개 제거한다. IsQuickSlotCompatible은 일반 도구를 허용하지 않는다. | ItemInventory에 하나의 인스턴스로 유지한다. 기존 퀵슬롯 다섯 칸을 변경하지 않는다. |
| RequestQuickSlotEquip은 교체 가능 여부를 확인하고 보조 손전등을 해제한다. SwitchToNextItem에는 일반 AItem 분기가 있다. | 교체 흐름을 공유하되 퀵슬롯 인덱스와 포인터를 별도로 처리한다. |
| [FlashlightItem.cpp](../Source/FPS_BoranagaJin/Private/Items/FlashlightItem.cpp)는 팔 메시 소켓 부착, 바인딩 핸들 제거, 해제 완료 콜백을 구현한다. | 장착 수명주기의 참고 대상이다. 손전등 전용 조준·보조손 로직은 가져오지 않는다. |
| [DestructibleObject.h](../Source/FPS_BoranagaJin/Public/Objects/DestructibleObject.h)와 [구현](../Source/FPS_BoranagaJin/Private/Objects/DestructibleObject.cpp)의 Ignite는 공개 함수이며 StopBurning은 protected다. | 공개 진압 API를 추가하고 최종 소화는 화원 내부에서 StopBurning으로 처리한다. |
| [FireAreaComponent.cpp](../Source/FPS_BoranagaJin/Private/Objects/FireAreaComponent.cpp)는 주변에 피해를 준 뒤 선택적으로 Ignite를 호출한다. | 피해 구만 끄면 자체 연소가 남는다. 직접 전파와 피해 기반 발화를 모두 제어한다. |
| [ItemPickUp.cpp](../Source/FPS_BoranagaJin/Private/Items/ItemPickUp.cpp)는 DroppedItemState를 새 아이템에 LoadItemSaveData로 복원한다. | 잔량은 슬롯 수량과 분리해 인스턴스에 저장한다. |

## 3. 책임과 호출 순서

```mermaid
sequenceDiagram
    participant I as 인벤토리
    participant E as 소화기
    participant F as 화원
    participant M as 미션
    I->>E: UseItem 및 교체 승인 후 Equip
    E->>E: 좌클릭 시작 및 분사 타이머 등록
    loop 분사 중 0.05초마다
        E->>E: 유효 시간 계산 및 잔량 차감
        E->>E: 노즐 범위와 차폐 검사
        E->>F: ApplySuppression
        alt 진압량 충족
            F->>F: 재발화 제한 설정 및 StopBurning
            F-->>M: 연소 종료 사유와 화원 ID
            M->>M: 지정 화원 전체 상태 재검사
        end
    end
    E->>E: 입력 해제 또는 고갈 시 StopSpray
    M->>M: 3초 후 재검사 및 완료
```

### 신규 클래스와 주요 함수

`Public/Items/FireExtinguisherItem.h`와 `Private/Items/FireExtinguisherItem.cpp`에 AItem 파생 클래스를 추가한다. 아래는 인터페이스 초안이며 헤더 전체 코드는 아니다.

```cpp
class AFireExtinguisherItem : public AItem
{
public:
    virtual bool UseItem(ACharacterPlayer* UsingCharacter) override;
    virtual bool IsConsumable() const override { return false; }
    virtual bool IsDepleted() const override { return RemainingAgent <= 0.f; }
    virtual void Equip(ACharacterPlayer* TargetCharacter) override;
    virtual void Unequip(ACharacterPlayer* TargetCharacter) override;
    virtual bool IsBusy() const override;
    virtual bool CanBeUnequipped() const override;
    virtual bool IsEquipFinished() const override;
    virtual void SetInputActionBinding() override;
    virtual void ResetInputActionBinding() override;
    virtual void OnGameplayItemInputBlockChanged(bool bBlocked) override;
    virtual void OnItemStateRestored() override;
    virtual void OnDeactivateToPool() override;
private:
    void StartSpray();
    void UpdateSpray();
    void StopSpray();
    UPROPERTY(SaveGame)
    float RemainingAgent = 0.f;
};
```

- **소화기**는 본체 메시, 노즐 SceneComponent, 분사 Niagara, 루프 AudioComponent, 타이머, 입력 핸들을 소유한다. 신규 지급 시 BP 설정값이 적용된 뒤에만 완충한다.
- **ADestructibleObject**에 읽기 전용 `IsBurning()`, `GetSuppressionPoint()`, `GetSuppressionRatio()`와 `ApplySuppression(float Amount, AActor* Causer)`를 추가한다. 결과는 Ignored, InProgress, Extinguished 중 하나로 반환한다. 중복 완료 이벤트는 발생시키지 않는다.
- **미션 담당 객체**는 목표 ID 목록, 단계, 안정화 타이머를 관리한다. 소화기에서 직접 미션 성공을 호출하지 않는다.

## 4. 획득·장착·입력

### 아이템 데이터

[ItemName.h](../Source/FPS_BoranagaJin/Public/Items/ItemName.h)의 마지막에 ItemName_FireExtinguisher를 추가하고 ENUM_RANGE_BY_FIRST_AND_LAST의 끝값도 갱신한다. 기존 열거형 순서는 보존한다. ItemID와 [FItemData](../Source/FPS_BoranagaJin/Public/Data/ItemData.h) 행 이름을 FireExtinguisher로 통일한다. SlotQuantity와 ItemNum은 1, bIsStackable과 bIsWeapon은 false다. 기본·고갈 이미지를 모두 지정한다. 미션용 벽걸이 픽업은 고정 배치하고 무작위 스폰을 끈다.

### 전환 규칙

1. `UseItem`은 소유 플레이어의 인벤토리에 신규 `RequestToolEquip(this)`를 요청한다. 실제 소유 여부와 사망·교체 상태를 확인한다. 인벤토리가 열린 동안은 장착 요청만 허용하고 분사는 금지한다. 실패하면 기존 장비와 UI 선택을 유지한다.
2. `RequestQuickSlotEquip`에서 공통 교체 처리를 분리한다. 기존 자동 장착 예약 정리, CanBeUnequipped, DisableOffHandFlashlight, NextItem 예약과 Unequip 콜백을 유지한다. 장착이 승인되면 인벤토리를 닫는다. UI를 닫은 클릭으로 분사되지 않도록 좌클릭 해제 후 새 Started를 요구한다.
3. `SwitchToNextItem`의 일반 분기로 CurrItem을 지정한다. 현재 함수 끝은 EquippedQuickSlotItem을 무조건 채우므로 도구라면 이를 비우고 CurrentQuickSlotIndex를 INDEX_NONE으로 설정한 뒤 UI에 알린다. 이전 무기의 캐시와 실제 손에 든 장비를 구분한다. GetHeldItems와 NotifyEquippedItemInputBlockChanged는 CurrItem을 이미 포함한다.
4. 장착 시 GetArmMesh()의 신규 FireExtinguisher 소켓에 본체를 부착한다. 장착 완료 후 분사 입력을 활성화한다. 같은 아이템 재사용은 중복 장착하지 않는다. 숫자키로 다른 장비를 고르면 StopSpray → 입력 제거 → 해제 연출 → HandleItemUnequipped(this)를 한 번만 실행한다.
5. **빈손 전환 주의** — 현재 HandleItemUnequipped는 NextItem이 없고 기존 물건을 소유하면 다시 장착한다. 명시적 내려놓기와 대상 소실을 구분하는 전환 사유를 추가한다. 장착 중 드롭은 해제 완료 후 인스턴스 ID로 슬롯을 다시 찾아 수행한다. 드롭 실패 시 원래 소유권을 유지한다. 자동 획득이 미션 도구를 강제로 교체하지 않도록 분사 중 자동 장착은 보류한다.

| 상태 | 동작 | 전환 |
|---|---|---|
| Stowed | 입력·타이머 없음 | 장착 승인 시 Equipping |
| Equipping | 팔과 메시 부착, 분사 금지 | 완료 시 Ready, 실패 시 정리 후 이전 장비 또는 빈손 |
| Ready | 잔량 0이면 빈 상태 표시 | 새 Started와 잔량 양수면 Spraying |
| Spraying | IsBusy=true, 자발적 교체 허용 | 해제·차단·고갈 시 Ready, 교체 시 Unequipping |
| Unequipping | 분사 중지, 입력 해제, 중복 전환 방지 | 해제 완료 후 Stowed |

`IA_ExtinguisherSpray`를 장착 중에만 좌클릭에 연결한다. Started는 시작, Completed와 Canceled는 중지다. IsEquipFinished는 Ready와 Spraying에서 true다. IsBusy와 CanBeUnequipped는 별도로 구현한다. 장착·해제 도중에는 일반 교체를 막고 사망·풀 반환은 강제 정리한다. 무기 발사·조준·재장전·투척·보조 손전등은 실제 장비 기준으로 차단한다. 이동과 시점 회전은 유지한다.

UI가 열리면 OnGameplayItemInputBlockChanged(true)에서 즉시 멈춘다. 매 검사에서도 IsGameplayItemInputBlocked, 소유자 생존, 실제 장착, 월드 유효성을 확인한다. StopSpray는 여러 번 불려도 안전해야 한다. 차단 해제 후 자동 재분사는 금지한다. 몽타주가 없거나 취소되더라도 전환 완료 처리가 누락되지 않게 한다.

## 5. 분사 판정과 약제 계산

### 권장 초기값

| 위치 | 파라미터 | 제안값 | 용도 |
|---|---|---:|---|
| 소화기 | MaxAgent / AgentPerSecond | 100 / 10 | 최대 연속 분사 10초 |
| 소화기 | SprayInterval | 0.05초 | 초당 20회 판정 |
| 소화기 | SprayRange / HalfAngle | 450 cm / 15° | 노즐 기준 최대 거리와 반각 |
| 소화기 | FullPowerRange | 200 cm | 이 거리까지 거리 감쇠 없음 |
| 소화기 | SuppressionPerSecond | 50 | 중심 명중 시 초당 진압량 |
| 화원 | RequiredSuppression | 100 | 근거리 중심에서 2초, 약제 20 소모 |
| 화원 | RecoveryDelay / RecoveryRate | 1.5초 / 초당 10 | 분사 중단 후 진압량 감소 |
| 화원 | ReigniteBlockSeconds | 2초 | 성공 후 발화 유예 |
| 미션 | StableSeconds | 3초 | 모든 목표 소화 상태의 연속 유지 시간 |

### 조준과 차폐

1. GetCameraComponent의 위치와 전방으로 조준점을 구한다. 화면 중앙에서 처음 막힌 지점 또는 최대 조준 거리를 사용한다. 플레이어, 소화기와 자신의 장착물은 쿼리에서 제외한다.
2. 실제 분사 원점 O는 노즐이다. 조준점에서 O를 뺀 벡터를 정규화해 축 D를 얻는다. 조준점이 노즐 뒤에 있거나 카메라와 노즐 사이에 벽이 있으면 벽 너머 명중을 금지한다. Lean으로 카메라만 나왔을 때도 같은 규칙을 적용한다.
3. 노즐에서 반경 SprayRange의 SphereOverlapActors로 WorldStatic, WorldDynamic, PhysicsBody 중 ADestructibleObject 후보를 수집한다. 액터별로 중복 제거하고 현재 연소 중인 대상만 남긴다. FireAreaComponent는 주변 피해용이라 그 구의 표면을 조준점으로 사용하지 않는다. 충돌이 없는 미션 설비에는 쿼리 가능한 전용 표적을 둔다.
4. 화원 기준점 P는 BP에서 조절하는 IntactMesh 로컬 오프셋을 월드로 변환한다. 기본은 메시 하단 중앙보다 조금 위다. 거리 d = |P−O|, 정렬도 c = dot(D, normalize(P−O))로 두고 d ≤ SprayRange, c ≥ cos(HalfAngle)인 후보만 통과시킨다. 각도는 라디안으로 변환한다. 거의 같은 위치는 정렬도 1로 처리한다.
5. 노즐에서 각 P까지 Visibility 선 추적을 수행한다. 막힘이 없거나 첫 충돌이 대상 본체이면 허용한다. 벽·문·유리가 이 채널을 차단하는지 확인한다. 중앙선 하나의 충돌로 원뿔 전체를 판정하지 않는다. 시각 효과 길이는 중앙선의 첫 충돌 거리로 제한한다.

### 계산 규칙

```text
dt       = min(이번 검사까지 경과한 게임 시간, 0.10, 잔량 / 초당 소비량)
잔량     = max(0, 잔량 - 초당 소비량 × dt)
거리계수 = 1 - 0.6 × clamp((d - 200) / (450 - 200), 0, 1)
각도계수 = 0.5 + 0.5 × clamp((c - cos(15°)) / (1 - cos(15°)), 0, 1)
가중치_i = 거리계수_i × 각도계수_i
진압량_i = 50 × dt × 가중치_i / max(1, 모든 유효 대상의 가중치 합)
```

수식의 숫자는 위 파라미터를 대입한 예다. 여러 화원에 동시에 닿아도 전체 출력은 초당 50을 넘지 않는다. **허공에 쏴도 약제는 한 번만 차감**하며 유효 대상이 없으면 진압량은 0이다. 잔량 0.2라면 마지막 분사는 0.02초, 중심 진압량은 1이다. 마지막 명중을 반영한 뒤 고갈 처리한다. 거리 325 cm의 중심에만 맞히면 초당 35이므로 약 2.86초가 걸린다.

분사 시작 시 게임 시간을 기록하고 첫 검사까지 선차감하지 않는다. 정상적인 입력 해제 시 마지막 검사 이후 남은 짧은 시간도 한 번 정산해 짧은 클릭이 누락되지 않게 한다. 강제 차단·사망 시에는 추가 명중 없이 정리한다. 한 프레임에 반복 타이머가 여러 번 호출돼도 같은 시간을 중복 계산하지 않는다. 긴 멈춤은 0.10초까지만 반영한다. 소비량·주기·필요량은 양수, 반각은 0~90° 사이, 최대 거리는 완전 출력 거리보다 크게 검증한다.

## 6. 화원의 진압과 재발화

- ApplySuppression은 파괴됨, 연소하지 않음, 유효하지 않은 수치 또는 0 이하의 입력을 거부한다. ReceiveDamage에 음수 피해를 보내지 않는다. 물체의 체력을 복구하거나 폭발을 유발하지 않는다.
- 진압량은 화원별로 누적한다. 마지막 유효 분사 이후 RecoveryDelay를 초과한 시간만큼 감소시킨다. 예를 들어 1초간 중심 명중 후 2초를 쉬면 50에서 45가 남는다. 매 프레임 Tick 대신 마지막 갱신 시각과 마지막 명중 시각을 분리해 명중·조회·저장 시 경과분을 계산한다. 조회만으로 회복 유예가 갱신되지 않게 한다.
- 임계값에 도달하면 재발화 금지 시각을 먼저 설정하고 기존 StopBurning을 호출한다. 자체 피해·지속시간 타이머, 영역 충돌·피해 타이머, 화염 Niagara, 루프음을 함께 종료한다. 진행도를 초기화하고 실제 연소 중 → 종료 전환에서만 이벤트를 한 번 보낸다. 소화기 분사 자체는 다른 화원을 향할 수 있도록 유지한다.
- StartBurning의 공통 진입부에서 유예 시간을 검사해 직접 Ignite, 이웃 전파, 잔여 체력 기반 발화를 모두 제한한다. bCanBurn을 영구 변경하지 않는다. 유예가 끝나도 스스로 불이 붙지는 않는다. 다음 발화 시도가 있어야 한다. 주변 화재의 일반 피해는 계속 받을 수 있다.
- 기존 StopBurning() 시그니처와 타이머 바인딩은 유지한다. 신규 종료 함수에서 Suppressed, Expired, Destroyed, Reset, LoadCleanup 사유를 구분하고 내부 정리를 공유한다. 로드 정리와 복구는 미션 이벤트를 보내지 않는다. 파괴가 원인인 경우 성공으로 계산하지 않는다.

## 7. 미션 02와 일반 화재의 차이

**현재 기본값을 그대로 쓰면 미션을 건너뛸 수 있다.** 기본 체력 10, 자체 피해 5/초, 지속시간 5초라면 약 2초 만에 물체가 파괴된다. 단순히 bBurning이 false인지 검사하면 자연 소멸이나 파괴도 성공으로 오인한다.

첫 버전은 폭발형이 아닌 지정 설비 한 곳에 신규 `bRequiresManualSuppression` 옵션을 둔다. 미션 진행 중 해당 화원은 BurnDuration 타이머와 자체 BurnDamage 타이머를 예약하지 않고 주변 피해와 연출은 유지한다. 직접 발화가 가능한 상태에서 외부 피해로 파괴되지 않도록 이 설비는 bIsDestructible=false, bCanBurn=true로 설정한다. 자동 발화 대신 미션이 Ignite를 호출한다. 일반 화재의 기존 동작은 유지한다.

1. **시작** — 접근 가능한 소화기와 우회로를 확인한 뒤 발화시킨다. 실제 연소 진입이 확인된 목표만 활성화한다. 빈 목록이나 찾지 못한 ID는 성공 조건에서 제외하지 말고 구성 오류로 처리한다.
2. **진압** — 목표별 마지막 종료 사유가 Suppressed이며 모든 지정 화원이 유효하고 꺼졌을 때 3초 타이머를 시작한다. 재발화 이벤트에서 해당 완료 표시와 타이머를 즉시 취소한다. 유예 2초와 안정화 3초의 차이 때문에 인접 화원이 남아 있으면 다시 불이 붙을 수 있다.
3. **완료** — 타이머 만료 시 전체 조건을 다시 확인하고 한 번만 완료한다. 미션 소유의 재점화 예약을 취소하고 차단된 통로를 복구한다. 이후 일반 환경 화재가 이미 끝난 미션을 되돌리지 않게 한다.
4. **예외** — 목표 소실·파괴, 소화기 분실·고갈 시 대체 도구 또는 방화문 우회 경로를 제공한다. 도구가 불길 너머에만 있는 상태에서는 시작하지 않는다. 주변의 일반 화재는 별도 지정하지 않는 한 완료 대상에 넣지 않는다.

## 8. 저장·로드와 풀 재사용

| 소유자 | 저장할 값 | 복원 정책 |
|---|---|---|
| 소화기 | RemainingAgent, 초기화 버전 | AItem의 WriteItemSaveData / LoadItemSaveData와 SaveGame 직렬화 활용. OnItemStateRestored에서 0~MaxAgent로 제한하고 이미지 갱신. 0도 유효한 잔량이다. |
| 인벤토리 | 장착 도구 InstanceID | 기존 선택 퀵슬롯 인덱스만으로 도구를 복원할 수 없다. 슬롯 복원 후 소유 인스턴스를 ID로 찾아 한 번만 장착하고 찾지 못하면 유효한 기존 슬롯 또는 빈손으로 복귀한다. |
| 화원 | 누적 진압량, 회복 유예 잔여 시간, 재발화 금지 잔여 시간, 수동 진압 모드 | SavedObjectRuntimeState 버전을 확장한다. 절대 월드 시간을 저장하지 않는다. 이전 저장은 진행도·유예 0과 기존 화재 정책을 사용한다. |
| 미션 | 목표 ID와 진압 여부, 단계, 안정화 잔여 시간 | 화원 복원 완료 후 조건을 재검증하고 유효할 때만 남은 시간을 재개한다. |

현재 OnAfterLoad는 StopBurning 후 StartBurning(nullptr)으로 연출을 복원한다. 이때 진압량이 지워지지 않도록 스냅샷을 보관하고 연소 재구성 후 다시 적용한다. 수동 진압 모드는 재구성 전에 결정한다. 꺼진 화원에도 남은 재발화 제한을 복원한다. 활성 분사 상태, 이전 입력, 타이머 핸들, Niagara·오디오 포인터는 저장하지 않는다.

드롭 시 해제 후 상태를 기록하고 AItemPickUp의 SetDroppedItemState로 넘긴다. 회수 시 같은 잔량과 ID인지 확인한다. OnDeactivateToPool과 EndPlay에서는 타이머·입력·오디오·효과·이벤트 구독을 정리한다. 풀에서 나온 새 지급품과 드롭 복원품을 구분해 이전 잔량이 새 물건에 남거나 빈 물건이 완충되지 않게 한다.

## 9. 에디터 제작 목록과 검증

| 신규 리소스 | 설정 |
|---|---|
| BP_FireExtinguisherItem / BP_PickUp_FireExtinguisher | 본체 메시, 노즐 위치와 전방 +X, 손 소켓, 벽걸이 위치, 데이터 행과 픽업 클래스 연결 |
| IA_ExtinguisherSpray, 장착·분사·해제 포즈 | 좌클릭 Hold 동작, 양손 자세, 기존 장비 액션과 중복 입력 검사 |
| NS_ExtinguisherSpray / NS_ExtinguisherImpact | 노즐 부착 백색 분말과 표면 접촉 퍼프. 신규 User.SprayLength와 User.HalfAngle로 판정 거리·폭을 반영한다. 입자 충돌로 진압 여부를 결정하지 않는다. |
| 분사 시작·루프·종료음, 빈 용기음 | 빈 클릭음은 누를 때 한 번만 재생한다. AI 청각은 실제 오디오와 분리해 분사 시작과 지속 중 제한된 간격으로 소음 이벤트를 보낸다. |
| HUD와 아이콘 | 장착 중 약제 비율, 조준한 화원의 진압률, 고갈 경고를 표시한다. 고갈 경계에서 GetInventoryImage와 인벤토리 갱신을 사용하고 매 검사마다 전체 UI를 다시 만들지 않는다. |

### 권장 구현 순서와 PIE 통과 기준

| 단계 | 작업 | 확인할 결과 |
|---|---|---|
| 1 | 화원 API와 수동 화원 테스트 | 50씩 두 번 전달하면 한 번만 종료한다. 소화 후 자체·주변 피해와 효과가 멈춘다. 2초 이내 Ignite는 실패한다. |
| 2 | 아이템 등록·교체 | 사용 후 수량 1 유지. 권총과 보조 손전등에서 교체 후 이중 입력이 없다. 다시 소총 선택, 빈손, 장착 중 드롭이 가능하다. |
| 3 | 판정과 소비 | 30·60·120 FPS에서 2초 중심 명중 시 약제 약 20 소모. 1초 허공 분사 시 10 소모. 벽 뒤와 450 cm 밖은 0 진압. 다중 컴포넌트와 복수 화원의 총량 상한을 확인한다. |
| 4 | 입력·연출 | 분사 중 Tab, ESC, 사망, 무기 교체, 풀 반환 후 루프음과 타이머가 남지 않는다. 복귀 시 자동 분사하지 않는다. |
| 5 | 영속성 | 잔량 37과 0 각각 드롭·회수·저장·로드 후 동일하다. 진압 도중 로드해도 진행도가 유지되고 분사는 멈춘다. |
| 6 | 미션 | 2.5초에 재발화하면 완료되지 않는다. 재진압 후 연속 3초가 지나면 한 번만 완료한다. 파괴·로드 정리·빈 목표 목록은 완료로 판정하지 않는다. |

디버그 표시에는 노즐 원뿔, 대상 기준점, 차폐 물체, 적용량, 잔량, 마지막 종료 사유를 포함한다. 첫 단계에서 화원 단독 검증을 끝내면 이후 문제가 장착·입력, 명중 판정, 연소 상태 중 어디에서 발생했는지 구분하기 쉽다.
