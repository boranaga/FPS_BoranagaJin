# 한손 무기 / 양손 무기 시스템

- 작성일: 2026-12-14 (커밋 `a34c6a1` 기준)
- 확인 방법: C++ 코드를 읽고, 에디터를 명령줄로 실행해 데이터 테이블, 블루프린트 기본값, 소켓 값을 읽었다. **PIE로 플레이해 확인한 내용은 아니다.**
- 2026-12-19: 왼손 손전등의 문제(8장 1~3번)를 고치고 3.3, 3.4, 5장을 새 동작에 맞게 바꿨다.
- `DT_Weapon`은 커밋되지 않은 수정이 있는 현재 저장본의 값이다.

## 1. 요약

이 시스템은 이름이 비슷한 두 개념을 나눠서 다룬다.

| 개념 | 변수 | 의미 | 바뀌는 때 |
|---|---|---|---|
| 무기 종류 | `bIsTwoHandedWeapon` | 두 손이 꼭 필요한 총인가 | 바뀌지 않음 (무기마다 고정) |
| 현재 파지 방식 | `CurrentGripMode` (`EWeaponGripMode`) | 지금 몇 손으로 들고 있는가 | 플레이 중 전환 |

- **한손 무기도 평소에는 두 손으로 든다.** 왼손에 손전등을 들 때만 한 손 파지(`OneHanded`)로 바뀐다.
- **양손 무기는 한 손 파지가 될 수 없다.** 손전등을 꺼내면 총을 내리고 손전등으로 교체한다.
- 한 손 파지 동안에는 반동, 탄 퍼짐, 카메라 흔들림, 팔 반동이 커진다.
- 현재 한손 무기로 동작하는 총은 **권총 하나뿐이다.**

## 2. 무기 종류 결정

### 2.1 실제 기준은 `WeaponName`이다

데이터 테이블에 `bIsTwoHandedWeapon` 열이 있지만 최종 값은 `AWeapon::ConfigureWeaponHandedness()`가 `WeaponName`을 보고 덮어쓴다.

| `WeaponName` | 결과 |
|---|---|
| `Pistol`, `FlareGun` | 한손 무기 |
| 그 외 전부 | 양손 무기 |

따라서 **데이터 테이블의 체크박스만 바꿔서는 무기 종류가 바뀌지 않는다.** 소총이나 로켓 런처가 실수로 한손 무기가 되는 일을 막으려는 의도라고 주석에 적혀 있다.

이 함수는 무기 데이터를 읽은 뒤, `BeginPlay`, 장착할 때(`AttachItemToPlayer`) 호출된다.

### 2.2 무기별 현재 상태

| 무기 BP | 읽는 행 | `WeaponName` | 테이블 값 | 최종 결과 | 장착 소켓 |
|---|---|---|---|---|---|
| `BP_Weapon_Rifle` | `Rifle` | Rifle | 양손 | 양손 | `Rifle` |
| `BP_Weapon_ShotGun` | `ShotGun` | ShotGun | 양손 | 양손 | `ShotGun` |
| `BP_Weapon_RocketLauncher` | `RocketLauncher` | RocketLauncher | 양손 | 양손 | `RocketLauncher` |
| `BP_Weapon_Pistol` | `pistol` | Pistol | 한손 | **한손** | `Pistol` |
| `BP_Weapon_Flaregun` | `RocketLauncher` | RocketLauncher | 양손 | **양손** | `RocketLauncher` |

플레어건은 코드에서는 한손 무기지만 블루프린트와 데이터가 그렇게 설정되어 있지 않다 (8장 4번).

### 2.3 투척 무기

`AThrowableWeapon`은 `AWeapon`과 별개 클래스다. `bIsTwoHandedWeapon`을 테이블에서 읽어 저장하지만 **그 값을 사용하는 코드가 없다.** 파지 방식과 한 손 페널티도 없다. 투척 무기를 장착하면 왼손 손전등은 꺼진다. 두 손의 자세는 총과 별개인 [투척 레이어](ProceduralThrow_Design.md)가 정한다.

## 3. 파지 방식 전환

### 3.1 상태

```text
            손전등 키 또는 손전등 슬롯 (권총이 Idle일 때)
  TwoHanded ───────────────────────────────────────▶ OneHanded
  (기본)    ◀─────────────────────────────────────── (오른손 총 + 왼손 손전등)
            다시 입력 / 다른 무기로 교체 / 총이나 손전등 분실
```

`AWeapon::SetGripMode()`의 처리 순서:

1. 양손 무기에 `OneHanded`를 요청하면 `false`를 반환하고 끝낸다.
2. 이미 같은 상태면 `true`를 반환하고 끝낸다.
3. 값을 바꾸고 `RefreshGripAttachment()`로 총을 다시 붙인다.
4. `OnWeaponGripModeChanged` 델리게이트와 블루프린트 이벤트 `On Grip Mode Changed`를 호출한다.

`RefreshGripAttachment()`는 총이 이미 플레이어 팔 메시에 붙어 있을 때만 동작한다. 인벤토리에 있는 총은 건드리지 않는다. 다시 붙인 뒤에는 조준에 쓰는 `RightHandToAimSocketOffset`도 다시 계산한다.

| 파지 방식 | 붙는 위치 |
|---|---|
| `TwoHanded` | 테이블의 `WeaponSocket` (비어 있으면 `Gun`) |
| `OneHanded` | `OneHandedWeaponSocketName` (기본 `hand_r`) |

권총의 `Pistol` 소켓은 `hand_r` 본에 오프셋 0으로 놓여 있다. 그래서 **지금은 파지 방식이 바뀌어도 손에 대한 권총의 위치가 달라지지 않는다.**

총을 장착할 때마다 파지 방식은 `TwoHanded`로 초기화된다.

### 3.2 손전등 입력 흐름

```text
손전등 키
 ├─ 총에 장착형 라이트가 있다          → 그 라이트만 켜고 끈다 (파지 방식 변화 없음)
 └─ 없다 → ToggleFlashLight()
      ├─ 손전등이 없다                 → 아무 일도 없음
      ├─ 왼손 손전등을 들고 있다       → DisableOffHandFlashlight()
      ├─ 한손 무기를 들고 있다         → TryEnableOffHandFlashlight()
      └─ 그 외 (양손 무기 등)          → 총과 손전등을 교체 (주 손에 하나만 든다)
```

손전등 퀵슬롯(숫자 키 5)을 골라도 한손 무기를 들고 있으면 같은 토글이 실행된다. 이때 선택된 슬롯은 권총 그대로 유지된다. 마우스 휠은 이 슬롯을 건너뛴다.

장착형 라이트 소켓은 소총과 산탄총에만 설정되어 있고 권총에는 없다. 그래서 권총은 항상 왼손 손전등을 쓴다.

### 3.3 왼손 손전등 켜기: `TryEnableOffHandFlashlight()`

다음 조건을 모두 만족해야 한다.

- 플레이어, 총, 손전등이 모두 유효하다.
- 지금 손에 든 아이템이 총이다.
- 한손 무기다.
- 총이 `Idle` 상태다. 장전, 발사, 교체 중에는 켤 수 없다.

조건이 맞으면 파지 방식을 `OneHanded`로 바꾸고 `bOffHandFlashlightActive`를 켠 뒤, 손전등의 `EquipOffHand()`를 실행한다.

- 손전등은 바로 왼손(`hand_l`)에 붙고, 0.45초(`DT_PlayerAnim`의 `HarriesSettings.DrawTime`) 뒤에 저절로 켜진다.
- 팔 몽타주를 재생하지 않고 마우스 입력도 연결하지 않는다. 마우스는 총이 쓴다.
- `ValidateOffHandFlashlight()`가 매 틱 조건을 검사하고, 총을 잃는 등 조건이 깨지면 왼손 손전등을 끈다.

왼손 손전등은 **추가로 든 아이템**이다. `CurrItem`과 `CurrentQuickSlotIndex`는 계속 권총을 가리킨다.

### 3.4 왼손 손전등 끄기: `DisableOffHandFlashlight()`

플래그를 끄고, 손전등을 해제하고, 파지 방식을 `TwoHanded`로 되돌린다. 다음 상황에서 호출된다.

- 손전등 키나 손전등 슬롯을 다시 입력했을 때
- 다른 퀵슬롯으로 교체할 때 (`RequestQuickSlotEquip`)
- 투척 무기를 장착할 때
- 총이나 손전등이 인벤토리에서 빠질 때
- 매 틱 검사에서 조건이 깨졌을 때

## 4. 한 손 파지 페널티

`IsOneHandedGripActive()`가 `true`일 때, 즉 **한손 무기이면서 현재 `OneHanded`일 때만** 적용된다. 두 손으로 든 권총에는 페널티가 없다.

| 항목 | 변수 | 기본값 | 적용 |
|---|---|---|---|
| 조준 반동 | `OneHandedRecoilMultiplier` | 1.45 | 상하, 좌우 반동에 곱함 |
| 탄 퍼짐 배율 | `OneHandedSpreadMultiplier` | 1.65 | 현재 퍼짐 각도에 곱함 |
| 기본 퍼짐 | `OneHandedBaseSpreadAngle` | 0.8° | 곱한 결과에 더함 |
| 발사 카메라 흔들림 | `OneHandedCameraShakeMultiplier` | 1.35 | 흔들림 크기에 곱함 |
| 팔 반동 | `OneHandedArmRecoilMultiplier` | 1.4 | 팔 반동의 회전과 위치에 곱함 |

모든 무기 BP가 이 기본값을 그대로 쓴다. 값은 BP의 `Weapon|Grip|Accuracy`에서 무기별로 바꿀 수 있다. 배율은 1보다 작게 적용되지 않는다.

탄 퍼짐 계산:

```text
한 손 퍼짐 = 현재 퍼짐 × 1.65 + 0.8°
```

| 현재 퍼짐 | 두 손 | 한 손 |
|---|---|---|
| 0° (첫 발) | 0° | 0.8° |
| 5° | 5° | 9.05° |
| 10° (권총 최대) | 10° | 17.3° |

- 첫 발도 빗나갈 수 있도록 0.8°를 더한다.
- 조준(ADS) 중에도 같은 계산을 쓴다.
- 조준점 UI도 같은 값을 쓰므로 화면의 벌어짐과 실제 퍼짐이 맞는다. 다만 UI는 퍼짐이 갱신되는 동안에만 바뀌므로 첫 발의 0.8°는 미리 보이지 않는다.
- 팔 반동은 원본을 바꾸지 않고 복사본(`AdjustedArmRecoilForGrip`)에 배율을 곱한다.
- 차지 중 카메라 흔들림에는 적용되지 않는다.

## 5. 애니메이션과의 관계

`UPlayerCharacterAnimInstance`는 파지 방식을 직접 읽지 않는다. `IsUsingFlashLight()`로 주 손에 손전등을 들었는지만 확인하며, 왼손 손전등일 때는 `false`다. 그래서 권총과 손전등을 함께 들어도 오른손 자세, 걷기와 달리기 동작, ADS 정렬은 **모두 권총 설정**을 쓴다.

왼손은 권총을 놓고 오른손목 아래에서 손전등을 거꾸로 쥔다. 자세한 내용은 [Harries Technique](HarriesTechnique_Design.md)에 있다.

`OnWeaponGripModeChanged`와 `On Grip Mode Changed`는 애니메이션 연결용으로 만들어졌지만, 현재 C++와 `ABP_PlayerCharacter`, 무기 BP 어디에서도 사용하지 않는다.

## 6. 한손 무기와 양손 무기 비교

| 상황 | 한손 무기 (권총) | 양손 무기 (소총 등) |
|---|---|---|
| 평소 파지 | 두 손 | 두 손 |
| 손전등 키 | 왼손에 손전등을 추가 | 장착형 라이트가 있으면 토글, 없으면 손전등으로 교체 |
| 손전등을 든 채 발사 | 가능, 페널티 있음 | 장착형 라이트만 가능, 페널티 없음 |
| 선택된 퀵슬롯 | 총 슬롯 유지 | 교체 시 손전등 슬롯으로 이동 |
| 손전등 슬롯에서 마우스 휠 | 건너뜀 | 선택됨 |

## 7. 새 한손 무기를 추가하는 방법

1. `WeaponName.h`의 `EWeaponName`에 이름을 추가한다. 기존 값의 순서는 유지한다.
2. **`Weapon.cpp`의 `ConfigureWeaponHandedness()`에 `case`를 추가한다.** 빠뜨리면 양손 무기가 된다.
3. `DT_Weapon`에 행을 만들고 `WeaponName`, `WeaponSocket`을 지정한다. `bIsTwoHandedWeapon`도 혼동이 없도록 끈다.
4. 무기 BP의 `WeaponRowName`을 새 행으로 지정한다.
5. 무기 메시에 `LeftHand`, `Aim`, `Muzzle` 소켓을 만든다.
6. `WeaponSocket`이 `hand_r`과 다른 위치라면, 한 손 파지 때 총이 튀지 않도록 `OneHandedWeaponSocketName`에 알맞은 오른손 소켓을 지정한다.
7. 필요하면 BP에서 페널티 값을 조절한다.

## 8. 발견한 문제

1~3번은 2026-12-19에 고쳤다. 수정 내용은 [Harries Technique 2장](HarriesTechnique_Design.md#2-먼저-고친-기존-문제)에 있다. 4~6번은 남아 있다.

### 1. (해결) 왼손 손전등을 끄면 총을 든 팔이 내려간 채 남는다

- **원인**: 손전등의 `Unequip()`은 무기와 같은 `AM_Weapon_UnEquip` 몽타주를 재생하고 끝 자세를 유지한다. 보통은 다음 아이템의 장착 몽타주가 이 자세를 풀지만, 왼손 손전등을 끌 때는 다음 장착이 없다. 자세를 푸는 `ReleaseHeldUnequipMontage()`는 맨손일 때만 호출된다.
- **예상 결과**: 발사나 장전 같은 다른 몽타주가 끼어들 때까지 팔이 내려가 있다.
- **수정 방향**: 왼손 손전등을 해제할 때는 전신 해제 몽타주를 재생하지 않거나 끝 자세를 유지하지 않는다.

### 2. (해결) 좌클릭과 우클릭이 총과 손전등에 동시에 들어간다

- **원인**: 손전등의 좌클릭 입력은 권총 발사와 같은 `IA_LeftSingleShot`이다. 우클릭은 손전등이 `IA_RightSingleShot`, 권총 조준이 `IA_RightZoom`이며 둘 다 마우스 오른쪽 버튼이다. 손전등은 왼손에 들 때도 자기 입력을 그대로 연결한다.
- **예상 결과**: 권총을 쏠 때마다 손전등이 켜지고 꺼진다. 우클릭하면 권총 조준과 손전등 줌이 함께 걸리고, 손전등 줌은 토글이라 버튼을 떼도 남는다.
- **수정 방향**: 왼손 손전등은 마우스 입력을 연결하지 않고, 켤 때 자동으로 불이 들어오게 한다.

### 3. (해결) 권총과 손전등을 함께 들 때 팔 자세가 맞지 않는다

- **왼손**: IK 목표가 계속 권총의 `LeftHand` 소켓이라, 손전등을 든 왼손이 권총 손잡이에 붙어 있을 수 있다.
- **손전등 위치**: `OffHandFlashlightRelativeTransform`이 기본값(0)이라 손전등이 `hand_l` 본 원점에 놓인다.
- **오른손**: 손전등용 자세를 쓴다 (권총 Z=160, 손전등 Z=140). 손전등을 꺼도 `CurrentWeapon`이 그대로라서 권총 자세를 다시 읽지 않는다. 다른 무기로 바꿨다 돌아와야 복구된다.
- **조준**: 화면은 확대되지만 총이 조준선에 맞춰지지 않는다.
- **수정 방향**: 애님 인스턴스에서 `IsOffHandFlashlightActive()`를 따로 처리한다. 오른손은 권총 설정을 쓰고 왼손은 전용 자세를 쓴다.

### 4. 플레어건이 한손 무기로 동작하지 않는다 — 중간

- `BP_Weapon_Flaregun`의 `WeaponRowName`이 `RocketLauncher`다. 메시, `ItemID`, `ItemName`도 로켓 런처로 되어 있다.
- `DT_Weapon`의 `Flaregun` 행도 `WeaponName`이 `Rifle`이라, 행 이름만 바꿔도 양손 무기로 남는다.
- **수정 방향**: 두 곳을 각각 `Flaregun`, `FlareGun`으로 바꾸고 메시와 아이템 정보를 교체한다. 아직 만드는 중인 무기라면 그때 함께 처리하면 된다.

### 5. 데이터 테이블의 `bIsTwoHandedWeapon`이 효과가 없다 — 낮음

총에서는 코드가 덮어쓰고 투척 무기에서는 사용하지 않는다. 값을 바꿔도 변화가 없어 혼동하기 쉽다. 테이블 값을 실제 기준으로 삼거나 열을 제거하는 편이 낫다.

### 6. `AWeaponTargeting`은 장착할 때 파지 방식을 초기화하지 않는다 — 낮음

`AttachItemToPlayer()`를 따로 구현하면서 `ConfigureWeaponHandedness()`와 `SetGripMode(TwoHanded)` 호출이 빠져 있다. 이 클래스로 한손 무기를 만들 때만 문제가 된다.

## 9. 테스트

자동화 테스트 `FPS.Inventory.OffHandFlashlight`가 확인하는 내용:

- 권총을 든 상태에서 손전등 슬롯을 고르면 왼손 손전등이 켜진다.
- 장착 중에 취소하면 나중에 장착이 완료되지 않는다.
- 마우스 휠은 왼손 손전등을 토글하지 않고 주무기로 넘어간다.
- 장착 중에 버린 손전등은 장착되지 않는다.

`FPS.Inventory.OffHandFlashlightKeepsWeapon`은 왼손 손전등을 켜고 끄는 동안 총을 든 팔의 자세, 조준 정렬, 마우스 입력, 손전등 크기와 빛 방향이 맞는지 확인한다.

페널티 계산을 확인하는 테스트는 없다.

PIE 확인 목록:

- [ ] 왼손 손전등을 껐을 때 권총을 든 팔이 정상 자세로 돌아오는지 (8장 1번)
- [ ] 왼손 손전등을 든 채 발사할 때 불이 깜빡이지 않는지 (8장 2번)
- [ ] 같은 상태에서 우클릭을 떼면 화면 확대가 풀리는지 (8장 2번)
- [ ] 왼손과 손전등의 위치가 자연스러운지 (8장 3번)

## 10. 관련 파일

경로는 `Source/FPS_BoranagaJin/` 기준이다.

| 파일 | 내용 |
|---|---|
| `Public/Items/Weapons/WeaponGripMode.h` | `EWeaponGripMode` |
| `Public/Items/Weapons/WeaponName.h` | `EWeaponName` |
| `Public/Data/WeaponData.h` | `WeaponSocket`, `bIsTwoHandedWeapon` |
| `Public/Items/Weapons/Weapon.h` (327행~) | 파지 변수, 페널티 값, 델리게이트 |
| `Private/Items/Weapons/Weapon.cpp` (926~1018행) | 종류 결정, 파지 전환, 퍼짐과 흔들림 계산 |
| `Private/Items/Weapons/Weapon.cpp` (3966행, 4097행) | 조준 반동, 팔 반동 |
| `Private/Items/InventorySystemComponent.cpp` (1704~1916행) | 손전등 입력, 왼손 손전등 |
| `Private/Items/InventorySystemComponent.cpp` (2079행, 2250행) | 손전등 슬롯 토글 |
| `Private/Items/FlashlightItem.cpp` | 손전등 장착, 해제, 마우스 입력 |
| `Private/Items/Weapons/WeaponAttachments.cpp` | 장착형 라이트 |
| `Private/Animations/PlayerCharacterAnimInstance.cpp` | 팔 자세, ADS, 이동 동작 |
| `Private/Items/InventorySystemTests.cpp` | `OffHandFlashlight` 테스트 |

함께 볼 문서: `ADS_AimSystem.md`, `SprintWeaponPose_Design.md`, `InventorySystem_Analysis.md`
