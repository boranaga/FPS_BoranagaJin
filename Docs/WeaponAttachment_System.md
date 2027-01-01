# 무기 부착물 시스템 (AWeaponAttachmentItem)

- 작성일: 2026-12-28
- 기준: 커밋 `139ad222` (브랜치 `Boranaga`)를 분석한 뒤 소음기를 추가했다(커밋 `8dc0b9c9`). 2026-12-30에 무기 간 부착물 이동(커밋 `d539d9c4`)과 인벤토리 밖으로 버리기, 조준경을 추가했다. 2027-01-01에 무기 라이트의 배터리를 추가했다(5.7절, 아직 커밋되지 않았다).
- 상태: **장착, 교체, 해제, 무기 간 이동, 저장, 버리기, 무기 라이트, 소음기, 조준경까지 구현되어 있다. 실제로 쓰는 슬롯은 `Light`, `Muzzle`, `Optic`이고, `Underbarrel`은 이름만 있다.**
- 확인 방법: 소음기는 빌드, 자동 테스트, 렌더링 이미지, 출력 소리 측정으로, 조준경은 자동 테스트와 게임 화면으로 확인했다(6장, 7장). 나머지는 C++ 코드와 에셋 값을 읽고 정리했다. PIE로 플레이해 보지는 않았고, 10장의 문제점도 재현해 보지는 않았다.

함께 볼 문서: [손전등 시스템](Flashlight_System.md), [인벤토리 분석](InventorySystem_Analysis.md), [적 상태머신 분석](EnemyStateMachine_Analysis.md), [사다리](Ladder_Design.md), [아이템 스폰 사용법](ItemSpawnSystem_Usage.md)

## 1. 개요

무기 부착물은 가방에 넣어 두었다가, 인벤토리 화면에서 무기 슬롯으로 끌어다 붙이는 아이템이다. 붙은 부착물은 가방 칸을 차지하지 않고 무기에 속한다. 무기를 버리거나 저장하면 부착물도 함께 간다.

```
AItem
└─ AWeaponAttachmentItem          부착과 분리, 풀 처리 (모든 부착물 공통)
   ├─ AWeaponLightAttachmentItem       스포트라이트, 켜고 끄기, 배터리, 적 감지 등록
   ├─ AWeaponSuppressorAttachmentItem  총성, 발사음, 총구 화염을 줄이는 값
   └─ AWeaponOpticAttachmentItem       배율, 렌즈 화면, 조준 위치와 속도
```

역할은 다음과 같이 나뉜다.

| 담당 | 하는 일 |
|---|---|
| 부착물 액터 | 자기를 무기 메시에 붙이고 떼는 방법, 붙었을 때의 동작 |
| `AWeapon` | 어떤 슬롯이 있는지, 지금 무엇이 붙어 있는지, 저장과 복원 |
| `UInventorySystemComponent` | 가방과 무기 사이의 이동. 유일한 외부 진입점 |
| UI 위젯 | 드래그 앤 드롭과 아이콘. 직접 붙이지 않고 요청만 보낸다 |

### 1.1 관련 파일

경로는 `Source/FPS_BoranagaJin/Public`과 `Private` 기준이다.

| 파일 | 역할 |
|---|---|
| `Items/Weapons/WeaponAttachmentItem` | 부착물 기본 클래스 |
| `Items/Weapons/WeaponLightAttachmentItem` | 무기 라이트 |
| `Items/Weapons/WeaponSuppressorAttachmentItem` | 소음기 |
| `Items/Weapons/WeaponOpticAttachmentItem` | 조준경 |
| `Items/Weapons/WeaponOpticTests.cpp` | 조준경 자동 테스트 (`FPS.WeaponAttachment.Optic*`, `FPS.WeaponOpticRuntime.Aim`) |
| `Items/Weapons/WeaponSuppressorTests.cpp` | 소음기 자동 테스트. 커밋 `0e9acb7c`부터 전체가 주석 처리되어 실행되지 않는다 |
| `Items/Weapons/WeaponAttachmentMoveTests.cpp` | 무기 간 이동, 버리기, 라이트 배터리 자동 테스트 (`FPS.WeaponAttachment.Move*`, `.DropFromWeapon`, `.LightBattery`, `FPS.WeaponAttachmentRuntime.Drag`, `.LightBattery`) |
| `Items/Weapons/WeaponAttachmentSlot.h` | 슬롯 enum, 저장 구조체 |
| `Items/Weapons/Weapon.h` | 슬롯 설정과 장착 목록 선언 |
| `Items/Weapons/WeaponAttachments.cpp` | `AWeapon` 중 부착물 관련 함수의 구현 |
| `Items/Weapons/Weapon.cpp` | 메시 표시, 1인칭 렌더링, 풀 반환 때의 부착물 처리. 발사할 때 소음기 값 적용 |
| `Items/InventorySystemComponent` | 줍기, 이동, 손전등 키, 사다리에서의 라이트 |
| `Items/InventorySlot.cpp` | 부착물을 겹쳐 쌓지 못하게 함 |
| `Items/Spawn/ItemSpawnConfig.cpp` | 랜덤 스폰 카테고리 |
| `UI/WeaponAttachmentSlotWidget` | 부착물 칸 하나 |
| `UI/WeaponInventorySlotWidget` | 부착물 칸을 담는 무기 슬롯 |
| `UI/InventoryDragDropOperation` | 드래그 중인 대상 |
| `UI/PlayerDisplayWidget`, `PlayerUISubsystem` | 요청 전달, 결과 소리 |
| `Characters/Enemies/EnemyLightSourceSubsystem` | 플레이어가 켠 조명 목록 |
| `SaveSystem/SaveGameSubsystem.cpp` | 장착된 부착물을 월드 저장에서 제외 |

### 1.2 관련 에셋

| 에셋 | 확인한 내용 |
|---|---|
| `Items/BP_WeaponLightAttachmentItem` | `MountTransform`의 크기 0.05, 아이콘 `WeaponLightIMG`, 픽업 `BP_PickUp_WeaponLight`. 조명과 배터리 값은 바꾸지 않아 C++ 기본값을 쓴다. 상태별 아이콘을 읽도록 `ItemDataTable`에 `DT_Item`을 지정했다 |
| `UI/LowWeaponLightIMG`, `DepletedWeaponLightIMG` | 배터리 부족(주황), 소진(빨강) 아이콘. `Tools/WeaponLight/create_battery_icons.py`로 만들었다 |
| `Items/ItemPickUp/BP_PickUp_WeaponLight` | `ItemName`이 `ItemName_WeaponAttachment` |
| `Items/BP_WeaponSuppressorAttachmentItem` | 메시 `SM_Suppressor_Barrel`, 픽업 `BP_PickUp_Suppressor`. 나머지는 C++ 기본값 |
| `Items/ItemPickUp/BP_PickUp_Suppressor` | `BP_PickUp_WeaponLight`를 복제해 메시와 `ItemClass`를 바꿨다 |
| `Weapons/BP_Weapon_Rifle`, `_Pistol`, `_ShotGun` | `AttachmentSockets` (아래 표) |
| `UI/WBP_WeaponInventorySlot_Rifle`, `_Pistol`, `_Shotgun` | 세 무기의 `InventorySlotWidgetOverride` |
| `UI/WBP_WeaponAttachmentSlot_Light`, `_Muzzle`, `_Optic` | `SlotType`이 `Light`, `Muzzle`, `Optic`인 부착물 칸 |
| `UI/SuppressorIMG` | 소음기 아이콘. 메시를 렌더링해 만들었다 |
| `Items/BP_RedDotSightItem`, `BP_Scope2xItem`, `_4x`, `_8x`와 `BP_PickUp_*` | 조준경 네 종류와 픽업 |
| `Items/Optic/M_ScopeLens`, `MI_ScopeLens_*` | 렌즈 머티리얼과 십자선 |
| `UI/RedDotSightIMG`, `Scope2xIMG`, `Scope4xIMG`, `Scope8xIMG` | 조준경 아이콘 |
| `DataTables/DT_Item` | `WeaponLight`, `Suppressor`, `RedDotSight`, `Scope2x`, `Scope4x`, `Scope8x` 행 |

경로는 `Content/BORANAGA` 기준이다. 무기별로 쓸 수 있는 슬롯은 다음과 같다.

| 무기 | `Light` | `Muzzle` | `Optic` |
|---|---|---|---|
| 라이플 | O (`Light` 소켓) | O (`Suppressor` 소켓) | O, 8배율까지 |
| 피스톨 | X | O (`Suppressor` 소켓) | O, 레드도트만 |
| 샷건 | O (`Light` 소켓) | X | O, 2배율까지 |
| 플레어건, 로켓런처 | X | X | X |

## 2. AWeaponAttachmentItem

### 2.1 구성과 기본값

- 루트는 `AttachmentMesh`(`UStaticMeshComponent`)이고 충돌이 없다. Tick도 쓰지 않는다.
- 생성 직후에는 숨겨져 있다. 무기에 붙었을 때만 보인다.
- `ItemName`은 `ItemName_WeaponAttachment`, `bIsStackable`은 `false`다.

| 속성 | 의미 | 저장 |
|---|---|---|
| `SlotType` | 들어갈 슬롯. 기본값 `None`은 어디에도 붙지 않는다 | X |
| `MountTransform` | 소켓 기준 위치, 회전, 크기 | X |
| `MountedWeapon` | 붙어 있는 무기 (약한 참조). 비어 있으면 가방에 있다 | X |

`MountToWeapon`과 `DetachFromWeapon`은 `private`이고 `AWeapon`만 friend다. 다른 코드가 직접 붙이면 무기의 장착 목록과 어긋나므로 막아 둔 것이다.

### 2.2 붙이기: MountToWeapon

아래 중 하나라도 해당하면 아무것도 바꾸지 않고 `false`를 반환한다.

- 이미 다른 무기에 붙어 있다.
- 무기 메시가 없거나 등록되지 않았다.
- 소켓 이름을 지정했는데 메시에 그 소켓이 없다. 이름이 `None`이면 메시에 바로 붙인다.

통과하면 다음 순서로 처리한다.

1. 소켓에 맞춰 붙이고, `MountTransform`을 상대 트랜스폼으로 넣는다.
2. 무기 메시의 `FirstPersonPrimitiveType`과 표시 여부를 따라간다.
3. 액터 숨김을 풀고 `OnMountPresentationChanged()`를 부른다.

> **크기 주의**: `MountTransform`은 크기까지 덮어쓴다. 메시 컴포넌트의 크기를 줄여 두어도 `MountTransform`의 크기가 1이면 무기에 붙는 순간 원래 크기로 커진다. 무기 라이트 BP는 양쪽 모두 0.05로 맞춰 두었다.

### 2.3 떼기: DetachFromWeapon

부모에서 떼고, `MountedWeapon`을 비우고, 숨긴 뒤 `OnMountPresentationChanged()`를 부른다.

### 2.4 확장 지점: OnMountPresentationChanged

기본 구현은 비어 있다. 다음 때 불리므로, 파생 클래스는 여기서 "지금 켜져 있어도 되는가"를 다시 판단하면 된다.

- 무기에 붙거나 떨어졌을 때
- 무기를 꺼내거나 집어넣어 메시 표시가 바뀌었을 때 (`AWeapon::SetMeshVisibility`)

### 2.5 오브젝트 풀

`UObjectPoolSubsystem`은 액터를 꺼낼 때 숨김을 풀고 충돌을 켠다. 가방에 있는 부착물이 월드에 보이면 안 되므로 `OnActivateFromPool`에서 다시 떼고, 숨기고, 충돌을 끈다. `OnDeactivateToPool`에서도 떼고 `Character`와 `ItemPickUp` 참조를 비운다.

## 3. AWeapon의 슬롯 관리

### 3.1 데이터

| 멤버 | 의미 |
|---|---|
| `AttachmentSockets` | 슬롯 → 소켓 이름. **키가 있으면 그 슬롯을 쓸 수 있다** |
| `InventorySlotWidgetOverride` | 이 무기가 쓸 인벤토리 슬롯 위젯 |
| `MountedAttachments` | 슬롯 → 붙어 있는 부착물. 실행 중에만 있다 |
| `SavedAttachments` | 저장과 복원 때만 잠깐 채우는 배열 |

슬롯은 `None`, `Light`, `Optic`, `Underbarrel`, `Muzzle`이다. `Underbarrel`은 이 슬롯을 쓰는 부착물 클래스도, 켜 둔 무기도 없다.

### 3.2 함수

| 함수 | 동작 |
|---|---|
| `IsAttachmentSlotEnabled` | `None`이 아니고 `AttachmentSockets`에 있는지 |
| `GetMountedAttachment` | 붙어 있는 부착물. 없거나 무효면 `nullptr` |
| `TryMountAttachment` | 슬롯 종류를 확인하고 붙인다. 새것을 붙이는 데 성공한 뒤에 기존 것을 뗀다 |
| `RemoveAttachment` | 떼어서 반환한다. 풀에 돌려보내지는 않는다 |
| `ReleaseAttachments` | 모두 떼고 풀에 돌려보낸다. 무기가 풀로 돌아가거나 파괴될 때 쓴다 |
| `RefreshAttachmentPresentation` | 모든 부착물에 `OnMountPresentationChanged`를 부른다 |
| `TryToggleMountedLight` | `Light` 슬롯의 라이트를 켜고 끈다. 라이트가 없으면 `false` |
| `GetMountedSuppressor` | `Muzzle` 슬롯의 소음기. 없으면 `nullptr` |
| `GetMountedOptic` | `Optic` 슬롯의 조준경. 없으면 `nullptr` |
| `GetSightTransform` | 조준할 때 화면 중앙에 놓을 위치. 조준경이 있으면 조준경, 없으면 `Aim` 소켓 |

`IsAttachmentSlotEnabled`와 `GetMountedAttachment`만 Blueprint에서 부를 수 있다. 붙이고 떼는 함수는 `private`이고 `UInventorySystemComponent`만 friend다.

### 3.3 무기 상태와의 연동

- **꺼내기**: `AttachItemToPlayer`가 무기의 자식 컴포넌트까지 모두 `FirstPerson`으로 바꾸고, 이어서 `SetMeshVisibility(true)`를 부른다. 부착물 메시도 함께 바뀐다.
- **집어넣기**: `DetachWeaponFromPlayer`가 반대로 되돌리고 `SetMeshVisibility(false)`를 부른다.
- `SetMeshVisibility`는 자식까지 한꺼번에 켜므로 꺼져 있던 스포트라이트도 잠시 켜진다. 그래서 끝에서 `RefreshAttachmentPresentation`을 불러 실제 전원 상태로 되돌린다. **이 호출을 지우면 무기를 꺼낼 때마다 라이트가 켜진다.**

## 4. 아이템의 이동

### 4.1 줍기

`AWeaponAttachmentItem`의 하위 클래스는 `AddItemFromPickUp`으로 가방의 빈 칸에 들어간다. 겹쳐 쌓이지 않고, 자동으로 장착되지도 않는다. 가방이 가득 차면 주울 수 없다. `ItemID`가 없는 픽업은 거부된다.

### 4.2 장착, 교체, 해제

```
드래그 앤 드롭
 → UWeaponAttachmentSlotWidget::NativeOnDrop   (붙이기, 교체)
   또는 UInventorySlotWidget::NativeOnDrop      (떼기)
 → UPlayerDisplayWidget::RequestWeaponAttachmentTransfer
 → UPlayerUISubsystem::RequestWeaponAttachmentTransfer
 → UInventorySystemComponent::TryTransferWeaponAttachment
 → AWeapon::TryMountAttachment / RemoveAttachment

부착물 칸 → 다른 무기의 부착물 칸
 → UWeaponAttachmentSlotWidget::NativeOnDrop
 → UPlayerDisplayWidget::RequestWeaponAttachmentMove
 → UPlayerUISubsystem::RequestWeaponAttachmentMove
 → UInventorySystemComponent::TryMoveWeaponAttachment

부착물 칸 → 인벤토리 영역 밖
 → UPlayerDisplayWidget::NativeOnDrop
 → UPlayerUISubsystem::RequestWeaponAttachmentDrop
 → UInventorySystemComponent::TryDropWeaponAttachment
 → AItem::CreateDroppedItemPickUp, AWeapon::RemoveAttachment
```

| 조작 | 조건 | 결과 |
|---|---|---|
| 가방 → 빈 부착물 칸 | 슬롯 종류가 같음 | 붙고, 가방 칸이 빈다 |
| 가방 → 찬 부착물 칸 | 슬롯 종류가 같음 | 서로 바뀐다. 기존 부착물이 같은 가방 칸으로 간다 |
| 부착물 칸 → 빈 가방 칸 | 칸이 비어 있음 | 떨어져서 그 칸으로 간다 |
| 부착물 칸 → 찬 가방 칸 | | 실패 |
| 부착물 칸 → 다른 무기의 빈 부착물 칸 | 슬롯 종류가 같음 | 그 무기로 옮겨 붙는다 |
| 부착물 칸 → 다른 무기의 찬 부착물 칸 | 슬롯 종류가 같음 | 두 부착물이 서로 바뀐다 |
| 부착물 칸 → 종류가 다른 부착물 칸 | | 실패. 원래 자리에 그대로 있다 |
| 부착물 칸 → 원래 있던 칸 | | 아무 일도 없다 |
| 부착물 칸 → 인벤토리 영역 밖 | | 무기에서 떨어지고 픽업이 바닥에 생긴다(4.3절) |
| 부착물 칸 → 인벤토리 패널의 빈 곳 | | 아무 일도 없다 |

`TryTransferWeaponAttachment`는 다음을 지킨다.

- 주무기와 보조무기 인벤토리의 무기만 받는다.
- 가방 칸의 새 내용을 임시 슬롯에 먼저 만들고, 장착까지 성공하면 실제 칸에 옮긴다. 도중에 실패해도 부착물이 사라지거나 복제되지 않는다.
- `bEquipmentTransactionInProgress`로 처리 중의 재진입을 막는다.
- 무기를 손에 들고 있을 필요는 없다.

`TryMoveWeaponAttachment`(무기 간 이동)는 여기에 더해 다음을 지킨다.

- 가방을 거치지 않는다. 가방이 가득 차 있어도 된다.
- 떼기 전에 `AWeapon::CanMountAttachment`로 양쪽 무기의 슬롯, 종류, 소켓을 검사한다. 거부된 이동은 아무것도 바꾸지 않는다(켜진 라이트도 그대로 켜져 있다).
- 검사를 통과한 뒤 붙이기에 실패하면 두 부착물을 원래 무기에 다시 붙인다.
- 켜진 라이트는 꺼진 상태로 옮겨진다. 떼는 순간 꺼지기 때문이다.

성공하면 `UI_DropSuccess`, 실패하면 `UI_Error` 소리가 난다.

### 4.3 버리기

- **무기를 버릴 때**: 픽업이 부착물까지 포함한 저장 데이터를 가진다. 원래 무기와 부착물 액터는 정리되고, 다시 주우면 데이터로부터 새로 만들어 붙인다.
- **가방의 부착물을 버릴 때**: 일반 아이템과 같다.
- **무기에 붙은 부착물을 버릴 때**: 부착물 칸에서 인벤토리 영역 밖으로 끌어다 놓는다. 무기는 그대로 있고 부착물만 픽업이 된다.

무기에 붙은 부착물을 버리는 `TryDropWeaponAttachment`는 다음을 지킨다.

- 영역 밖의 기준과 픽업이 놓이는 위치는 가방 아이템을 버릴 때와 같다. 확인 창은 없다. `bAllowDropOnInventoryBackground`를 끄면 부착물도 버려지지 않는다.
- 픽업을 먼저 만들고, 성공했을 때만 무기에서 뗀다. 픽업을 만들지 못하면 부착물은 켜진 라이트까지 그대로 남는다.
- 가방을 거치지 않으므로 가방이 가득 차 있어도 된다.
- 켜진 라이트는 꺼진다. 다시 주우면 같은 부착물(`InstanceID`)이고, 꺼진 상태다.

### 4.4 소유 판정

붙어 있는 부착물은 어느 인벤토리 배열에도 없다. `OwnsInventoryItem`은 부착물이 붙은 무기가 인벤토리에 있으면 부착물도 가진 것으로 본다. 소유 여부를 검사하는 코드를 새로 쓸 때는 배열을 직접 뒤지지 말고 이 함수를 써야 한다.

### 4.5 랜덤 스폰

`UItemSpawnConfig`의 C++ 기본 카테고리에서 부착물의 비율은 10이다(무기 30, 투척 25, 헤드기어 5, 기타 30). 무기 라이트 BP는 희귀도를 바꾸지 않아 `Common`이다. `DA_ItemSpawnConfig_Default`는 카테고리 비율을 따로 저장하지 않으므로 이 기본값이 쓰인다. 후보에는 무기 라이트와 소음기가 들어 있다. 소음기는 `Uncommon`이라 라이트보다 드물게 나온다. 소음기를 넣어도 부착물 전체의 비율은 그대로이므로, 그만큼 라이트가 나올 확률이 줄어든다.

## 5. AWeaponLightAttachmentItem

### 5.1 구성

`SlotType`은 `Light`, `ItemID`는 `WeaponLight`다. `AttachmentMesh` 아래에 `WeaponSpotLight`가 있다.

| 항목 | 무기 라이트 | 손전등 |
|---|---|---|
| Intensity | 5000 | 5000 |
| Attenuation Radius | 2000 | 2000 |
| Inner / Outer Cone Angle | 12° / 30° | 12° / 25° |
| 배터리 | 있음 (5.7절) | 있음 |
| 내구도, 고장 | 없음 | 있음 |
| 켜고 끄는 소리 | 없음 | 없음 |

### 5.2 켜고 끄기

손전등 키를 누르면 `HandleFlashLightAction`이 아래 순서로 처리한다.

1. 입력이 막혀 있으면(UI, 다운, 사다리 등) 무시한다.
2. 손에 든 무기에 라이트가 붙어 있으면 그것을 켜고 끈 뒤 끝낸다.
3. 없으면 기존 손전등 처리(`ToggleFlashLight`)로 넘어간다.

배터리가 소진된 라이트는 켜지지 않고, 키를 눌러도 아무 일도 일어나지 않는다. 손전등을 대신 꺼내지도 않는다(사용자 결정).

라이트가 붙은 무기를 들고 있는 동안에는 이 키로 손전등을 꺼낼 수 없다. 퀵슬롯으로는 꺼낼 수 있다.

### 5.3 켜져 있을 조건

`OnMountPresentationChanged`가 매번 다시 판단한다.

- 무기에 붙어 있고, 무기 액터가 숨겨지지 않았고, 무기 메시가 보이고, 무기가 누군가에게 붙어 있다.
- 또는 무기에 붙어 있고 `CarrierComponent`가 지정되어 있다(5.4절).
- 두 경우 모두 배터리가 남아 있어야 한다.

조건이 깨지면 빛만 가리는 것이 아니라 **전원(`bLightOn`) 자체를 끈다.** 그래서 무기를 집어넣으면 꺼지고, 다시 꺼내도 꺼진 상태다. 커밋 `5922b19b`의 설명에도 나온 의도한 동작이다.

| 상황 | 라이트 |
|---|---|
| 무기 전환, 집어넣기 | 꺼짐 |
| 떼기, 무기 버리기 | 꺼짐 |
| 저장 후 로드 | 꺼짐 (전원은 저장하지 않는다) |
| 사다리 타기 | 유지 (5.4절) |
| 배터리 소진 | 꺼짐. 교체한 뒤 키를 눌러 다시 켠다 |

### 5.4 사다리에서 유지하기: SetCarrier

사다리를 타면 두 손을 쓰므로 무기를 집어넣는다. 이때 라이트가 꺼지지 않도록 광원을 잠시 카메라로 옮긴다.

1. `StowHeldItems` → `StartCarriedLights`: 켜져 있던 라이트에 `SetCarrier(카메라)`를 부른다. 원래 상대 트랜스폼을 `LightOnWeapon`에 기억하고, 카메라 기준 (10, 0, 8)에 붙인다. 손이 빛을 가리지 않도록 약간 위에 둔다.
2. 무기가 보이지 않아도 Carrier가 있으므로 켜져 있다.
3. 사다리에서 내려와 무기를 다 꺼내면 `StopCarriedLights` → `SetCarrier(nullptr)`가 광원을 무기로 되돌린다.

### 5.5 적 감지

켜지면 `UEnemyLightSourceSubsystem`에 광원, 부착물 액터(Emitter), 플레이어(Carrier)를 등록하고, 꺼지면 해제한다. 적은 이 목록으로 두 가지를 판단한다.

- 빛이 적을 직접 비추고 광원이 보이는지
- 빛이 닿은 표면이 보이는지

손전등에는 장착, 전원, 배터리 검사가 더 있지만 무기 라이트에는 없다. 등록되어 있고 `IsVisible()`이면 켜진 것으로 본다. 소진되면 등록이 해제되고, 부족할 때의 깜빡임으로 빛이 잠깐 꺼진 순간에는 적도 빛을 보지 못한다. 액터가 끝날 때(`EndPlay`)도 등록을 해제한다.

### 5.6 1인칭 팔의 그림자

무기와 부착물은 `FirstPerson` 메시라 월드에 그림자를 만들지 않는다. 예전에는 팔 메시가 일반 메시여서, 조준 자세에서 팔이 라이트를 완전히 가렸다. 커밋 `9b4f4a80`에서 팔과 손 메시도 `FirstPerson`으로 바꿔 고쳤다. 손에 드는 메시를 새로 추가할 때 이 설정을 빠뜨리면 같은 문제가 생길 수 있다.

### 5.7 배터리

켜져 있는 동안 손전등과 같은 규칙으로 배터리를 쓴다. 2027-01-01에 추가했다.

| 변수 | 기본값 | 의미 |
|---|---|---|
| `MaxBatteryCharge` | 200 | 최대 충전량. `BP_FlashlightItem`과 같다 |
| `CurrentBatteryCharge` | 가득 참 | 현재 잔량 (`SaveGame`) |
| `BatteryDrainAmount` / `BatteryDrainInterval` | 1 / 1초 | 1초에 1씩 줄어 200초 동안 켜진다 |
| `LowBatteryPercent` | 0.2 | 이 비율 이하이면 부족 |
| `LowBatteryFlickerPause` | 4~8초 | 깜빡임 사이에 정상으로 켜져 있는 시간 |
| `LowBatteryBlinks` | 2~4번 | 한 번 깜빡일 때 꺼지는 횟수 |
| `LowBatteryBlinkTime` | 0.04~0.14초 | 꺼짐과 켜짐 하나의 길이 |

`ABatteryItem`은 100을 채우므로, 배터리 하나로 100초를 쓴다. 교체하면 남은 양에 더하지 않고 덮어쓴다.

**소모**
- 켜져 있을 때만 줄어든다. 사다리에서 카메라로 비추는 동안에도 줄어든다.
- 끌 때 다음 소모까지 남은 시간을 기억한다. 짧게 껐다 켜기를 반복해도 켜져 있던 만큼 줄어든다.
- 잔량은 떼기, 무기 간 이동, 버렸다 줍기, 저장 후 불러오기에서 유지된다. 새로 얻은 라이트와 이 기능 이전의 저장에 들어 있던 라이트는 가득 찬 상태다.

**표시**
- 부족하면 가끔 깜빡이고 아이콘이 주황색이 된다. 소진되면 꺼지고 빨간색이 된다.
- 상태가 바뀌면 `NotifyItemDepletionChanged`를 부른다. 무기에 붙은 라이트는 무기 인벤토리 갱신으로 처리되어 부착물 칸의 아이콘이 바뀐다.

**교체**

| 라이트의 위치 | 방법 |
|---|---|
| 가방 | 라이트 메뉴의 Swap Battery. 손전등과 같다 |
| 무기에 장착 | 무기 슬롯에 마우스를 올리면 나오는 Weapon Light 메뉴의 Swap Battery. 라이트를 떼지 않아도 된다 |

- 무기 슬롯에는 원래 메뉴가 없었다. 그래서 붙어 있는 라이트의 배터리가 부족하거나 소진됐을 때만 메뉴를 열고, 버튼도 Swap Battery 하나만 보여 준다(`UWeaponInventorySlotWidget::GetToolItem`, `IsToolForBatteryOnly`).
- 메뉴를 쓰려면 무기 슬롯 위젯의 `ItemToolWidgetClass`가 지정되어 있어야 한다. `WBP_WeaponInventorySlot`과 `_Rifle`, `_Pistol`, `_Shotgun`에 지정했다(`Tools/WeaponLight/set_weapon_slot_tool.py`).
- 교체 요청은 무기 슬롯 번호로 전달된다. `AWeapon`이 `NeedsBatteryReplacement`와 `ReplaceBatteryByCharge`를 붙어 있는 라이트로 넘긴다.
- 켜진 채로 교체하면 계속 켜져 있다. 소진되어 꺼진 뒤 교체하면 키를 눌러 다시 켠다.

**확인한 것**: `FPS.WeaponAttachment.LightBattery`로 소모, 깜빡임, 소진, 교체, 아이콘, 이동, 버리기, 저장을 확인했다. `FPS.WeaponAttachmentRuntime.LightBattery`는 게임 화면에서 무기에 마우스를 올려 버튼을 누르고 배터리가 교체되는 것까지 확인한다.

## 6. AWeaponSuppressorAttachmentItem (소음기)

라이플과 피스톨의 `Muzzle` 슬롯에만 붙는다. 라이플에는 무기 라이트와 함께 붙일 수 있다. 불이익과 내구도는 없다.

![소음기를 붙인 모습. 위에서부터 라이플, 피스톨, 총구 화염 비교(왼쪽이 소음기 없음)와 인벤토리 칸](Images/WeaponSuppressor_Result.jpg)

### 6.1 효과

| 항목 | 소음기 없음 | 소음기 있음 |
|---|---|---|
| 적이 총성을 듣는 거리 | 약 70.5m (벽 너머 약 66.8m) | 약 14.1m (벽 너머 약 13.4m) |
| 발사음 | 원본 | 볼륨 0.45배, 1800Hz 위를 줄임 |
| 총구 화염 | 원래 크기, 총구 | 0.3배, 소음기 앞쪽 끝 |
| 탄환이 맞는 소리 | 그대로 | 그대로. 적이 47m까지 듣는다 |
| 피해, 탄 퍼짐, 반동 | 그대로 | 그대로 |

탄환이 맞는 소리는 줄지 않으므로, 적 근처의 벽을 맞히면 소음기가 있어도 들킨다.

거리는 다음 식으로 정해진다(`EnemyAI_Design.md` 3.4.3절).

```
R = min(7500, FiringSoundRange 3000 × FiringSoundLoudness 2.5 × 0.2) = 1500cm
(1 - d / R) × (벽이 있으면 0.55) ≥ 0.06 이면 들림
```

### 6.2 설정값

`BP_WeaponSuppressorAttachmentItem`의 `Weapon Attachment > Suppressor`에서 바꾼다.

| 값 | 기본값 | 의미 |
|---|---|---|
| `NoiseLoudnessMultiplier` | 0.2 | 적이 듣는 총성의 세기. 듣는 거리가 거의 같은 비율로 바뀐다. 1이면 효과가 없다 |
| `FireSoundVolumeMultiplier` | 0.45 | 플레이어에게 들리는 발사음의 볼륨 |
| `FireSoundLowPassFrequency` | 1800 | 이보다 높은 소리를 줄인다. 낮출수록 먹먹하다. 0이면 끈다 |
| `MuzzleFlashScale` | 0.3 | 총구 화염 크기. 0이면 화염이 없다 |
| `MuzzleTipOffset` | (16, 0, 0) | 메시 기준 앞쪽 끝. 화염이 나오는 위치 |

### 6.3 동작 방식

소음기는 값만 가지고 있고, `AWeapon`이 발사할 때마다 `GetMountedSuppressor()`로 읽는다. 무기의 값을 바꿔 두지 않으므로 떼거나, 버리거나, 불러올 때 되돌릴 것이 없다.

| `AWeapon` 함수 | 소음기가 있을 때 |
|---|---|
| `ReportFiringSoundToAI` | Loudness에 배율을 곱해 보고한다 |
| `PlayFireSound` (새 함수) | 볼륨을 낮추고 로우패스 필터를 켜서 재생한다. 네 가지 발사 함수가 모두 이 함수를 쓴다 |
| `SpawnMuzzleFireEffect` | 크기를 줄이고 위치를 소음기 끝으로 옮긴다 |

`WeaponTargeting.cpp`의 발사 함수(로켓런처 계열)는 `PlayFireSound`를 쓰지 않는다. 그 무기에 `Muzzle` 슬롯을 켜려면 함께 바꿔야 한다.

### 6.4 위치 맞추기

두 스켈레톤에 `Suppressor` 소켓을 추가했다. 소켓의 +X가 총구 방향이다. 붙는 위치를 바꾸려면 이 소켓을 옮긴다. 기존 `Muzzle` 소켓은 탄환 궤적의 시작점이라 건드리지 않았다.

| 스켈레톤 | 위치 | 회전 |
|---|---|---|
| `SK_Rifle_Skeleton` | (-59.4, 0, 12.34) | Yaw 180 |
| `SK_Pistol_Skeleton` | (-18.3, 0, 9.75) | Yaw 180 |

### 6.5 확인한 것

- 자동 테스트 `FPS.WeaponAttachment` 4개: 슬롯 제한과 라이트 동시 장착, 발사 한 번의 총성 세기·볼륨·필터·화염 크기와 위치(라이플, 피스톨), 저장 후 복원, 인벤토리 칸과 아이콘. 2026-12-28에 통과했고, 지금은 테스트 파일이 주석 처리되어 실행되지 않는다.
- 실제 출력 소리를 녹음해 비교했다(라이플, 3발씩). 전체 크기는 약 9dB, 4~8kHz는 약 17dB, 8kHz 위는 약 20dB 줄었다.
- 위치와 크기는 위 이미지로 확인했다. 조준 자세, 달리기 자세, 어두운 곳에서의 화염은 보지 않았다.

## 7. AWeaponOpticAttachmentItem (조준경)

레드도트 사이트, 2배율, 4배율, 8배율 조준경을 클래스 하나로 구현했다. 종류의 차이는 BP 값뿐이다.

![왼쪽 위부터 레드도트, 2배율, 4배율, 8배율, 야간투시 중 2배율, 인벤토리](Images/WeaponOptic_Result.jpg)

### 7.1 종류와 무기 제한

| 아이템 | 배율 | 조준 속도 | `EyeDistance` | 희귀도 | 라이플 | 샷건 | 피스톨 |
|---|---|---|---|---|---|---|---|
| `BP_RedDotSightItem` | 1 (기존 조준 줌 FOV 60) | 100% | 10 | Uncommon | O | O | O |
| `BP_Scope2xItem` | 2 | 100% | 6.4 | Uncommon | O | O | X |
| `BP_Scope4xItem` | 4 | 85% | 5.9 | Rare | O | X | X |
| `BP_Scope8xItem` | 8 | 70% | 6.1 | Epic | O | X | X |

- 무기의 `MaxOpticMagnification`(라이플 8, 샷건 2, 피스톨 1)보다 배율이 높으면 `CanMountAttachment`가 거절한다. 가방에서 붙일 때, 무기 간에 옮기거나 맞바꿀 때, 저장을 불러올 때 모두 같은 규칙이다.
- 플레어건과 로켓런처에는 `Optic` 소켓이 없어 붙일 수 없다.
- 4배율은 8배율과 같은 모델(`SM_UTC_Sight`)을 줄여서 쓴다.
- 라이플은 조준경을 붙이면 내장 조준기(`ComponentsHiddenByOptic`: `SK_Aim`, `SKM_Aim_Glass`)를 숨기고, 떼면 다시 보인다.
- **샷건은 원래 조준이 없고 우클릭이 점사다. 조준경을 붙인 동안은 우클릭이 조준이 되고 점사는 쓸 수 없다.** 떼면 원래대로 돌아온다.

### 7.2 렌즈 확대

- 배율이 1보다 크면 **렌즈 안만 확대되고 주변 시야는 그대로다.** 배율은 조준하지 않은 화면을 기준으로 한다.
- 조준하는 동안에만 `USceneCaptureComponent2D`가 플레이어 카메라 위치에서 한 번 더 렌더링한다. 탄이 나가는 위치와 방향이 같으므로 십자선 중앙이 탄착점이다. 플레이어와 무기, 부착물은 이 화면에서 뺀다.
- 화각은 `GetImageFOV` = `2·atan((LensRadius·크기 / EyeDistance) / Magnification)`이다.
- 해상도는 화면에서 렌즈가 차지하는 크기에 맞추고 `MaxImageSize`(1024)를 넘지 않는다. 조준을 풀면 렌더 타깃을 해제한다.
- 렌즈 화면은 노출을 적용하지 않은 HDR 값이고 `M_ScopeLens`(Unlit)가 Emissive로 그린다. 노출, 색 보정, 야간투시의 녹색은 본 화면에서 한 번만 적용된다.
- 야간투시를 켜면 렌즈 화면에도 적외선 조명이 보인다. **십자선은 야간투시 여부와 관계없이 항상 같게 그린다.** 야간투시의 녹색은 화면 전체에 똑같이 적용되므로 십자선도 녹색 계열로 보인다. 빛나는 부분에 검은 윤곽(`ReticleOutline`)을 둘러 밝은 배경과 야간투시에서도 구분되게 했다.
- 십자선은 세 배율 모두 빨간색이다. 2배율은 원본 텍스처가 녹색이라 `MI_ScopeLens_Specter`의 `ReticleColor`로 바꿨다. 4배율과 8배율은 가운데만 빛나고 바깥쪽 선은 검은색이다. 재질은 `Tools/Optic/create_scope_lens.py`로 만든다.

### 7.3 조준 자세와 감도

- 조준 위치는 무기의 `Aim` 소켓 대신 조준경의 `GetSightTransform`을 쓴다(`AWeapon::GetSightTransform`). `EyeDistance`는 눈과 렌즈 사이의 거리다. **너무 줄이면 뒤쪽 링이 카메라의 근접 평면(5cm)에 잘린다.**
- 렌즈가 화면 중앙에서 최대 0.5cm 벗어나던 문제가 있어, `ABP_PlayerCharacter`의 `RightArmIK`에서 마지막 FABRIK 두 개의 정밀도를 0.01, 최대 반복을 50으로 바꿨다. 기계식 조준과 다른 무기에도 적용된다.
- 마우스 감도는 배율만큼 자동으로 낮아지고, 설정의 2·4·8배율 감도 배율이 추가로 곱해진다. [설정 문서 5.1절](GameSettingsSystem_Design.md#51-마우스-감도와-ads)
- 조준 중에 조준경을 떼거나 바꾸면 조준이 풀린다.

### 7.4 GPU 부담

RTX 4060 Ti, 1920×1080, `LV_Boranaga_5` 시작 위치에서 상태마다 1초씩 잰 평균이다.

| 상태 | GPU 시간 |
|---|---|
| 조준하지 않음 | 8.0ms |
| 레드도트 | 7.6ms |
| 2배율 / 4배율 / 8배율 | 11.0 / 11.1 / 11.6ms |
| 8배율 + 야간투시 | 11.8ms |

확대 조준경으로 조준하는 동안 약 3~3.6ms가 늘어난다. `bIndirectLightInImage`(렌즈 안 Lumen 간접광)를 꺼도 0.2~0.4ms만 줄어 기본값은 켬이다. 부담을 줄이려면 `MaxImageSize`를 낮춰 본다. 한 장소에서 잰 값이므로 조명이 많은 방에서는 다를 수 있다.

### 7.5 확인한 것

- `FPS.WeaponAttachment.OpticFit`: 무기별 제한, 무기 간 이동과 교환 거절, 버렸다 주워도 붙어 있는지
- `FPS.WeaponAttachment.OpticAim`: 배율 계산, 렌즈 중앙 정렬(오차 0.1cm 미만), 조준 속도, 감도, 렌즈 화면 켜고 끄기, 떼면 조준 해제
- `FPS.WeaponAttachment.OpticShotgunInput`: 샷건의 우클릭이 조준경을 붙이면 조준, 떼면 원래 동작으로 바뀌는지와 조준 정렬
- `FPS.WeaponOpticRuntime.Aim`: `-game` 화면에서 네 종류로 조준, 야간투시, 인벤토리 칸, GPU 시간. 실행 방법은 `WeaponOpticTests.cpp` 맨 위에 있다.
- 조준경 모델은 원본이 삼각형 1,000~2,500개라 가까이서 보면 링이 각져 보인다.

## 8. UI

- `UInventoryUIWidget`은 무기에 `InventorySlotWidgetOverride`가 있으면 기본 슬롯 대신 그 위젯을 만든다. 부착물 칸은 이 위젯 안에 배치되어 있다.
- `UWeaponInventorySlotWidget`은 자기 `WidgetTree`에서 `UWeaponAttachmentSlotWidget`을 모두 찾아 갱신한다. 칸을 늘릴 때 C++ 수정은 필요 없다.
- 부착물 칸은 무기가 그 슬롯을 지원할 때만 보인다. 부착물이 없으면 아이콘만 숨긴다.
- 부착물 칸 위에서 누르면 무기 슬롯은 입력을 처리하지 않는다. 그래서 무기가 아니라 부착물이 끌린다.
- `FPS.WeaponAttachmentRuntime.Drag`는 게임 화면에서 마우스 입력을 넣어 무기 간 드래그와 인벤토리 밖으로 버리기를 확인한다. 실행 방법은 `WeaponAttachmentMoveTests.cpp` 맨 위에 있다.
- 드래그하는 동안 내용이 바뀌는 경우는 `Revision`과 `InstanceID`로 걸러낸다. 드래그를 시작한 때와 다르면 놓아도 무시한다.

## 9. 저장과 복원

**저장** (`AWeapon::WriteItemSaveData`): 붙어 있는 부착물마다 슬롯과 `FItemInstanceSaveData`를 `SavedAttachments`에 채운 뒤 무기 데이터에 포함한다. 부착물 하나라도 저장하지 못하면 무기 저장도 실패한다.

**복원** (`AWeapon::LoadItemSaveData`): 무기 값을 읽은 뒤 부착물을 하나씩 만들어 붙인다. 다음은 모두 실패로 처리한다.

- 무기가 그 슬롯을 지원하지 않는다.
- 같은 슬롯이나 같은 `InstanceID`가 두 번 나온다.
- 부착물 클래스를 불러올 수 없거나 `AWeaponAttachmentItem`이 아니다.
- 수량이 1이 아니거나 `InstanceID`가 없다.
- 붙이는 데 실패했다(소켓이 없는 경우 등).

붙어 있는 부착물 액터는 무기 데이터에 들어 있으므로, `SaveGameSubsystem`은 월드 액터를 저장할 때 건너뛴다.

## 10. 발견한 문제점

코드를 읽어 찾은 것이며, 1, 3, 4번은 아직 고치지 않았다.

| # | 중요도 | 문제 |
|---|---|---|
| 1 | 중간 | 부착물 복원에 실패하면 무기까지 잃는다 |
| 2 | 낮음 | 사다리에서 켜진 라이트를 떼면, 보이지 않는 빛을 적이 감지한다 (해결) |
| 3 | 낮음 | 같은 무기를 가지고 있으면 바닥에 있는 무기의 부착물을 얻을 수 없다 |
| 4 | 낮음 | 인벤토리 메뉴의 "사용"이 부착물에서는 항상 실패한다 |
| 5 | 낮음 | 부착물 자동 테스트가 부족하다 (일부 해결) |

**1. 복원 실패가 무기까지 번진다.** `LoadItemSaveData`가 `false`를 반환하면 `CreateRuntimeItemFromSaveData`가 무기를 버리고, `RestoreInventoryFromSaveData`는 해당 무기 인벤토리 전체의 복원을 중단한다. 버린 무기의 픽업은 주울 수 없게 된다. 평소에는 생기지 않지만, 무기 BP에서 `Light` 슬롯을 지우거나 소켓 이름을 바꾸거나 부착물 BP를 옮긴 뒤 예전 저장을 불러오면 생긴다. 무기는 살리고 붙이지 못한 부착물만 버리면서 경고를 남기는 편이 안전하다.

**2. 사다리에서 떼기.** `OnMountPresentationChanged`는 Carrier가 있으면 무기에 붙어 있는지 보지 않는다. 사다리에서 인벤토리를 열어 켜진 라이트를 떼면 `bLightOn`과 적 감지 등록이 그대로 남는다. 한편 액터는 숨겨지므로 엔진은 빛을 그리지 않는다. 적의 검사는 `USceneComponent::IsVisible()`을 쓰는데, 이 함수는 액터의 숨김을 보지 않는다. 결국 화면에는 빛이 없는데 적은 볼 수 있다. 무기를 다시 다 꺼낼 때(`StopCarriedLights`)까지 이어진다. 무기 간 이동을 추가하면서 고쳤다. 이제 `GetMountedWeapon()`이 없으면 Carrier를 무시하므로 떼는 순간 꺼진다.

**3. 같은 무기의 부착물.** 이미 가진 무기와 같은 무기를 주우면 탄약만 옮기고 총은 바닥에 남는다. 그 총에 붙은 라이트를 떼어 올 방법이 없다. 의도한 규칙인지 정할 필요가 있다.

**4. "사용" 버튼.** 부착물은 `UseItem`을 재정의하지 않아 기본값 `false`가 나오고 오류 소리만 난다. 버튼을 숨기거나, 들고 있는 무기에 붙이는 동작으로 쓸 수 있다.

**5. 테스트.** 무기 간 이동은 `FPS.WeaponAttachment.Move*`로 확인한다. 붙이기, 떼기, 저장 후 복원을 보는 `WeaponSuppressorTests.cpp`는 주석 처리되어 있어 지금은 실행되지 않는다. 파일 안의 `FScope`, `FTestBase`가 `ThrowableTests`의 이름과 겹쳐 빌드가 깨질 수 있으므로, 되살리려면 두 이름을 바꿔야 한다(복사본에서 바꿔 실행했을 때 4개 모두 통과했다). 가방에서 찬 칸으로 교체할 때 가방 칸이 유지되는지, 무기를 버렸다 주워도 부착물이 남는지는 아직 테스트가 없다.

## 11. 새 부착물 추가하기

조준경(`Optic`)을 예로 들면 다음 순서로 한다. 배율만 다른 조준경은 `AWeaponOpticAttachmentItem`의 BP와 데이터만 추가하면 된다.

1. **클래스**: 메시만 붙는다면 `AWeaponAttachmentItem`의 BP로 충분하다. 붙었을 때 기능이 있으면 C++ 하위 클래스에서 `OnMountPresentationChanged`를 재정의한다.
2. **BP 기본값**
   - `SlotType`: `Optic`
   - `ItemID`: 고유한 이름. 기본 클래스에는 값이 없고, 비어 있으면 주울 수도 저장할 수도 없다.
   - `ItemName`: `ItemName_WeaponAttachment` 그대로 둔다.
   - `MountTransform`: 크기까지 맞춘다(2.2절).
   - `ItemImage`, `ItemPickUpClass`
3. **픽업 BP**: `ItemClass`를 지정하고, `ItemName`을 부착물과 같게 하고, `bIsStackable`을 끈다. `ItemName`이 다르면 줍기에 실패한다.
4. **무기**: 스켈레톤에 소켓을 만들고, 무기 BP의 `AttachmentSockets`에 `Optic` → 소켓 이름을 추가한다. 소켓 이름이 틀리면 장착할 때 오류 소리만 난다.
5. **UI**: `UWeaponAttachmentSlotWidget`을 상속한 위젯을 만든다. `SlotType`을 `Optic`으로 하고, `AttachmentIcon`이라는 이름의 Image가 반드시 있어야 한다. 이 위젯을 무기 슬롯 위젯 안에 넣는다. 슬롯 위젯이 따로 없는 무기라면 `InventorySlotWidgetOverride`도 지정한다.
6. **데이터**: `DT_Item`에 `ItemID`와 같은 이름의 행을 추가하고, 스폰 설정에 후보로 넣는다.

기억할 점은 다음과 같다.

- `MountTransform`은 무기별로 다르게 할 수 없다. 무기에 따른 차이는 소켓 위치로 맞춘다.
- 새 슬롯 종류는 `EWeaponAttachmentSlot`의 **맨 뒤에** 추가하고, 기존 이름은 바꾸지 않는다. 저장 데이터가 이 값을 쓴다.
- 배터리 잔량처럼 유지할 값은 하위 클래스에 `UPROPERTY(SaveGame)`으로 두면 무기와 함께 저장된다.
- 총성, 발사음, 총구 화염은 소음기처럼 `AWeapon`이 부착물의 값을 읽어 적용한다(6.3절). 조준 배율과 위치는 조준경이 바꾼다(7장). 반동을 바꾸는 통로는 아직 없으므로, `Underbarrel`에 기능을 넣을 때 같은 방식으로 추가한다.
- 한손 무기에 `Light` 슬롯을 켜면, 라이트를 붙인 동안 손전등 키가 무기 라이트만 조작한다. 왼손 손전등과 함께 쓸 때의 규칙을 먼저 정해야 한다.

## 12. PIE에서 확인할 것

- [ ] 라이플과 피스톨에 소음기를 끌어다 붙일 수 있고, 샷건에는 칸이 없다
- [ ] 라이플과 샷건 사이에 라이트를, 라이플과 피스톨 사이에 소음기를 직접 끌어 옮길 수 있다
- [ ] 두 무기에 모두 부착물이 있으면 서로 바뀐다
- [ ] 부착물을 인벤토리 밖으로 끌어다 놓으면 바닥에 떨어지고, 다시 주워 붙일 수 있다
- [ ] 조준할 때 소음기가 조준점을 가리지 않는다
- [ ] 조준경 네 종류의 조준 자세, 렌즈 크기, 십자선이 보기 편하다
- [ ] 배율별 조준 속도와 마우스 감도가 적당하고, 설정의 2·4·8배율 감도가 적용된다
- [ ] 움직이거나 사격할 때 렌즈 화면이 자연스럽고 프레임이 충분하다
- [ ] 샷건은 조준경을 붙이면 우클릭이 조준, 떼면 점사다
- [ ] 소음기를 붙인 발사음이 자연스럽다. 아니면 6.2절의 볼륨과 필터를 조절한다
- [ ] 약 14m 밖의 적이 소음기 총성에 반응하지 않는다
- [ ] 어두운 곳에서 총구 화염의 크기가 적당하다
- [ ] 라이플과 샷건에 라이트를 붙이면 위치와 크기가 맞고, 빛이 총구 방향으로 나간다
- [ ] 조준할 때 팔이 빛을 가리지 않는다
- [ ] 무기를 바꾸면 꺼지고, 다시 꺼냈을 때 꺼진 상태다
- [ ] 라이트가 붙은 무기를 버렸다 주워도 붙어 있다
- [ ] 저장하고 불러와도 붙어 있다
- [ ] 사다리를 타는 동안 빛이 유지되고, 내려오면 무기로 돌아온다
- [ ] 사다리에서 켜진 라이트를 떼거나 다른 무기로 옮기면 바로 꺼진다
- [ ] 무기 라이트를 켜 두면 배터리가 줄고, 부족할 때의 깜빡임이 거슬리지 않는다
- [ ] 라이트가 부족하거나 소진된 무기에 마우스를 올려 Swap Battery로 교체할 수 있다
