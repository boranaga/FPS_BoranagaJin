# 아이템 조합 시스템

- 작성일: 2027-01-02
- 범위: 조합에 쓸 재료 아이템 6종의 구현 기록과, 이후 조합 시스템이 이 재료를 사용하는 방법
- 상태: **재료 아이템만 구현됨.** 레시피, 조합 UI, 작업대는 아직 없다.
- 관련 문서: 조합 방식과 레시피 30종의 기획은 [ItemCraftingSystem_Design.md](ItemCraftingSystem_Design.md)에 있다. 기획과 실제 구현이 다르면 이 문서가 실제 상태다.

## 1. 재료 아이템 6종

![인벤토리 아이콘](Images/CraftingMaterials_Icons.png)

![게임 안의 픽업 모습. 앞줄은 정면, 뒷줄은 180도 돌린 모습](Images/CraftingMaterials_World.jpg)

| 재료 | 화면 표시 이름 | ItemID (DT_Item 행 이름) | EItemName | 아이템 BP | 픽업 BP | 크기(cm) |
|---|---|---|---|---|---|---|
| 센서 | Sensor | `Material_SensorUnit` | `ItemName_Sensor` | `BP_SensorItem` | `BP_PickUp_Sensor` | 16 x 7 x 4 |
| 접착제 | Adhesive | `Material_Adhesive` | `ItemName_Adhesive` | `BP_AdhesiveItem` | `BP_PickUp_Adhesive` | 21 x 6 x 4 |
| 에탄올 | Ethanol | `Material_Ethanol` | `ItemName_Ethanol` | `BP_EthanolItem` | `BP_PickUp_Ethanol` | 7 x 7 x 18 |
| 금속 | Metal | `Material_MetalPart` | `ItemName_Metal` | `BP_MetalItem` | `BP_PickUp_Metal` | 17 x 12 x 5 |
| 플라스틱 | Plastic | `Material_Plastic` | `ItemName_Plastic` | `BP_PlasticItem` | `BP_PickUp_Plastic` | 18 x 12 x 4 |
| 오일 | Oil | `Material_Oil` | `ItemName_Oil` | `BP_OilItem` | `BP_PickUp_Oil` | 11 x 6 x 21 |

센서와 금속은 기획안의 "센서 소자", "금속 부품"과 같은 재료로 보기로 했으므로 기획안의 ItemID를 그대로 썼다. 나머지 4종은 기획안의 재료 목록에 추가했다.

### 에셋 위치

| 종류 | 위치 |
|---|---|
| 아이템 BP | `/Game/BORANAGA/Items` |
| 픽업 BP | `/Game/BORANAGA/Items/ItemPickUp` |
| 메시 `SM_Material_*`, 머티리얼 `MI_CM_*` | `/Game/BORANAGA/Items/CraftingMaterial` |
| 아이콘 `Material*Img` | `/Game/BORANAGA/UI` |

금속, 유리 부분은 기존 `/Game/Fab/SpaceProps/Materials`의 `MI_SP_*`를 함께 쓴다.

## 2. 클래스 구조

```
AItem
└─ ACraftingMaterialItem (Abstract)   재료 공통 클래스
   └─ BP_SensorItem, BP_AdhesiveItem, BP_EthanolItem, BP_MetalItem, BP_PlasticItem, BP_OilItem

AItemPickUp
└─ BP_PickUp_Sensor, BP_PickUp_Adhesive, ...   ItemClass로 위의 BP를 가리킨다
```

- 재료마다 C++ 클래스를 만들지 않았다. 동작이 모두 같고 이름, ID, 메시, 아이콘만 다르기 때문이다.
- `ACraftingMaterialItem`이 따로 있으므로 "이 아이템은 재료인가?"를 클래스로 판별할 수 있다. 랜덤 생성의 카테고리(`BaseClass`)로도 지정할 수 있다.
- 코드: [CraftingMaterialItem.h](../Source/FPS_BoranagaJin/Public/Items/CraftingMaterialItem.h), [CraftingMaterialItem.cpp](../Source/FPS_BoranagaJin/Private/Items/CraftingMaterialItem.cpp), [ItemName.h](../Source/FPS_BoranagaJin/Public/Items/ItemName.h)

## 3. 현재 동작

| 행동 | 결과 |
|---|---|
| 줍기 | 일반 아이템 인벤토리에 들어간다. 같은 재료는 한 칸에 99개까지 쌓인다(프로젝트 공통 한도). |
| 사용(Use) | 아무 일도 일어나지 않고 소모되지도 않는다. 사용 버튼 자체는 다른 아이템과 같이 표시된다. |
| 버리기 | 다른 아이템과 같이 바닥에 놓이고 다시 주울 수 있다. |
| 저장과 불러오기 | 종류와 개수가 유지된다. |
| 마우스로 들어 옮기기 | 다른 픽업과 같이 된다. |
| 랜덤 생성 | **나오지 않는다.** 아래 4장을 참고한다. |

## 4. 맵에 배치하기

- 직접 배치: 픽업 BP를 맵에 끌어다 놓는다. 한 번에 여러 개를 주려면 Details의 `Item Num`을 바꾼다.
- 랜덤 생성: 지금은 꺼져 있다. 쓸 곳이 없는 재료가 배터리, 붕대 같은 소모품과 같은 비율(`Item` 30)을 나눠 쓰면 소모품이 줄어들기 때문이다.

조합 시스템을 만든 뒤 랜덤 생성을 켜는 방법은 다음과 같다.

1. 각 재료 BP의 `Can Random Spawn`을 켠다.
2. `DA_ItemSpawnConfig_Default`의 `Categories`에 `CraftingMaterialItem`을 추가하고 `Ratio`를 정한다. 그러면 소모품의 비율과 별도로 관리된다.
3. 같은 에셋에서 **Refresh Item Pool From Asset Registry**를 누른다.

자세한 설정은 [ItemSpawnSystem_Usage.md](ItemSpawnSystem_Usage.md)를 참고한다.

## 5. 조합 시스템을 만들 때

- 레시피의 재료는 `EItemName`이 아니라 **ItemID**로 지정한다. 부착물처럼 여러 아이템이 `EItemName` 하나를 같이 쓰는 경우가 있다.
- 보유 수량은 `UInventorySystemComponent::GetItemNumByID(ItemID)`로 읽는다.
- `TryConsumeOneItemByID()`를 재료마다 반복해서 부르면 중간에 실패했을 때 일부 재료만 사라질 수 있다. 모든 재료와 결과물이 들어갈 칸을 먼저 확인하고 한 번에 처리해야 한다. 절차는 [기획안 7.3](ItemCraftingSystem_Design.md#73-조합-요청-및-트랜잭션)에 있다.
- 새로 추가한 4종(접착제, 에탄올, 플라스틱, 오일)은 **아직 어떤 레시피에도 쓰이지 않는다.** 기존 레시피 30종은 바꾸지 않았다.

### 정해야 할 것

- 접착제, 에탄올, 플라스틱, 오일을 쓰는 레시피
- 재료의 최대 겹침 수. 기획안은 흔한 재료 5~10개, 희귀 재료 3~5개를 제안하지만 현재는 공통 한도 99개다. 재료별로 다르게 하려면 `FInventorySlot`의 한도를 아이템별로 읽도록 바꿔야 한다. `DT_Item`의 `SlotQuantity`는 현재 코드에서 쓰이지 않는다.
- 재료별 희귀도와 등장 장소

## 6. 재료를 추가하는 방법

1. `EItemName`의 **맨 끝**에 값을 추가하고 `ENUM_RANGE_BY_FIRST_AND_LAST`의 마지막 값을 바꾼다. 중간에 넣으면 기존 저장 데이터와 에셋의 값이 밀린다.
2. 재료 아이템 BP와 픽업 BP를 복제하고 `Item Name`, `Item ID`, `Item Pick Up Class` / `Item Class`, `Item Name`, 메시를 바꾼다.
3. `DT_Item`에 ItemID와 같은 이름의 행을 만들고 아이콘을 지정한다.

메시, 아이콘, BP, 데이터 행은 스크립트로 만들었다. 모양을 바꾸려면 [Tools/CraftingMaterial](../Tools/CraftingMaterial)의 두 파일을 순서대로 실행한다. 실행 방법은 각 파일의 첫머리에 있다.

| 파일 | 역할 |
|---|---|
| `make_material_meshes.py` | Blender 4.1로 메시(FBX)와 아이콘(PNG)을 만든다 |
| `create_material_assets.py` | 에디터로 가져와 머티리얼, BP, `DT_Item` 행을 만든다. 다시 실행해도 된다 |

## 7. 확인한 내용

| 테스트 | 내용 | 결과 |
|---|---|---|
| `FPS.CraftingMaterial.Assets` | 이름, ID, BP 연결, 아이콘, 메시, 랜덤 생성 제외 | 통과 |
| `FPS.CraftingMaterial.PickUpStackUseSaveDrop` | 줍기, 쌓기, 사용해도 그대로인지, 저장과 불러오기, 버리기 | 통과 |
| `FPS.CraftingMaterialRuntime.Inventory` | 실제 게임 화면의 인벤토리에 아이콘 6개 표시(스크린샷으로 확인) | 통과 |
| `FPS.ItemCarry.*`, `FPS.ItemSpawn.*` | 기존 픽업 옮기기, 랜덤 생성 | 통과 |

`FPS.Inventory.*`에서는 `ExitBatteryIsSeparate`와 `FlashlightBatteryReplacement`가 실패한다. 이 작업 전부터 실패하던 배터리 테스트다.

사람이 직접 플레이하며 본 것은 아니다. 맵에 놓았을 때의 크기와 눈에 띄는 정도는 PIE에서 확인이 필요하다.

## 변경 기록

| 날짜 | 내용 |
|---|---|
| 2027-01-02 | 재료 아이템 6종 구현, 문서 작성 |
