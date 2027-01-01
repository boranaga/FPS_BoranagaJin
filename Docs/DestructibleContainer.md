# 아이템 보관 박스 (ADestructibleContainer)

작성일: 2026-12-30 (2026-12-31 철제 사물함 추가, 8장)

![왼쪽부터 부서진 박스, 열린 박스, 닫힌 박스](Images/DestructibleContainer_Result.jpg)

## 1. 개요

안에 `AItemPickUp` 액터를 담는 뚜껑 달린 박스다. 상호작용 키로 뚜껑을 열고 닫는다. 닫혀 있으면 안의 아이템을 주울 수 없고, 부서지면 아이템이 바닥으로 떨어진다.

## 2. `ADestructibleObject`를 상속한 이유

| 기준 | `ADestructibleObject` + `IInteractableInterface` (선택) | `ADestructibleDoor` 상속 |
|---|---|---|
| Enemy | 관심을 두지 않는다 | 열고 닫거나 부술 문의 후보로 다룬다 |
| `ARoom` | 방의 문으로 등록되지 않는다 | 자동 등록, 비상 폐쇄, 방 사이의 전파 계산에 들어간다 |
| 화재 | 일반 물체로 본다 | 불을 막는 구조물로 본다 |
| 파괴 | 몸체와 뚜껑이 함께 부서진다 | 문짝에 해당하는 뚜껑만 부서진다 |
| 새로 만든 것 | 뚜껑의 움직임, 사운드, 저장 | 위 처리를 각각 막는 예외 |

## 3. 사용 방법

1. `/Game/BORANAGA/Objects/Container/BP_DestructibleContainer`를 레벨에 놓는다. 정면은 **+X**, 크기는 약 50 x 100 x 46cm다.
2. 아이템을 넣는다. 방법은 두 가지이고 함께 써도 된다.
   - `BP_PickUp_*`를 박스 안에 직접 놓는다.
   - `AItemSpawnPoint`를 박스 안에 놓는다. `bSnapToGround`는 끈다. 켜면 박스 바닥이 아니라 방 바닥에 생성된다.
3. 박스와 아이템을 연결하는 설정은 없다. 아이템의 중심이 `InteriorVolume` 안에 있으면 담긴 것으로 본다. 플레이어가 끌어다 넣은 아이템도 같다.

박스를 옮길 때는 안의 아이템도 함께 선택해서 옮긴다.

### 다른 모양의 박스 만들기

BP를 복제해서 아래를 바꾼다.

| 컴포넌트 | 내용 |
|---|---|
| `IntactMesh` | 몸체. **속이 비고 위가 열린 메시**여야 하고, 콜리전도 비어 있어야 한다 (Complex as Simple 등) |
| `LidPivot` | 뚜껑의 경첩 위치. BP에 놓은 자세가 닫힌 자세다 |
| `LidMesh` | 뚜껑 메시 |
| `InteriorVolume` | 아이템을 담는 공간. 충돌하지 않는다 |
| `InteractionPoint` | 프롬프트가 뜨는 위치 |
| `BrokenMesh` / `FracturedMesh` | 부서진 모습. 다른 파괴 오브젝트와 같다 |

| 속성 | 기본값 | 설명 |
|---|---|---|
| `LidOpenRotation` | Pitch 105도 | 열렸을 때의 회전 |
| `LidOpenOffset` | 0 | 열렸을 때의 이동. 미닫이 뚜껑이나 서랍은 회전을 0으로 두고 이 값을 쓴다 |
| `LidMoveTime` | 0.6초 | 열리고 닫히는 시간 |
| `bStartOpen` | false | 열린 채로 시작한다 |
| `OpenSound`, `CloseSound` | BP: 철제 사물함 소리 | |
| `bReportLidNoise` | true | 플레이어가 여닫는 소리를 Enemy가 듣는다 ([EnemyAI_Design.md](EnemyAI_Design.md) §12.41) |
| `LidNoiseRange` | 800cm | Enemy가 듣는 기준 거리. 0이면 듣지 못한다 |
| `OpenNoiseLoudness`, `CloseNoiseLoudness` | 1.0, 1.2 | 기준 거리에 곱하는 값. 열기 8m, 닫기 9.6m |
| `OpenInteractionText`, `CloseInteractionText` | BP: 열기, 닫기 | |
| `bSimulateBrokenMesh` | true (BP: false) | 끄면 잔해가 물리 없이 그 자리에 나타난다. BP의 잔해는 바닥에 흩어진 모양이라 껐다 |
| `MaxHealth` | BP: 100 | 내구도 |
| `bCanBurn` | BP: false | 금속 박스라 불에 타지 않는다 |

## 4. 동작

| 상황 | 동작 |
|---|---|
| 닫힘 | 박스 어디를 봐도 열 수 있다. 안의 아이템은 줍기와 끌기 대상에서 빠진다 |
| 열기 시작 | 뚜껑이 다 열리지 않아도 바로 아이템을 주울 수 있다 |
| 열림 | **뚜껑을 볼 때만** 닫기가 나온다. 안쪽을 보면 아이템 줍기가 나온다 |
| 움직이는 중 | 상호작용할 수 없다 |
| Enemy | 플레이어가 여닫으면 그 소리를 듣고 조사하러 온다. 사물함도 같다 (2027-01-01) |
| 파괴 | 몸체와 뚜껑이 사라지고 잔해가 나온다. 아이템은 물리로 떨어져 바닥에 놓인다. 잔해는 캐릭터와 떨어지는 아이템을 막지 않는다 |
| 저장과 불러오기 | 뚜껑 상태(움직이는 중 포함), 내구도, 파괴 상태가 복원된다. 아이템은 기존 픽업 저장을 그대로 쓴다 |

**닫힌 박스를 확인하는 방식:** 처음에는 닫힌 동안 아이템의 충돌과 표시를 끄려고 했다. 그렇게 하면 불러오기, 아이템 풀, 랜덤 생성이 충돌을 다시 켤 때마다 맞춰 주어야 한다. 그래서 아이템은 건드리지 않고, 플레이어가 주울 아이템을 찾을 때 `ADestructibleContainer::IsSealed`로 닫힌 박스 안인지 확인한다. 주변에 아이템이 있을 때만 검사하므로 비용은 작다. 뚜껑이 움직이지 않으면 박스의 Tick은 꺼져 있다.

## 5. 구현

| 파일 | 내용 |
|---|---|
| `DestructibleContainer.h/.cpp` (신규) | 박스 |
| `InteractionComponent.cpp` | 주변 아이템을 찾을 때와 줍기 대상을 확인할 때 `IsSealed` 검사 |
| `DestructibleContainerTests.cpp` (신규) | `FPS.Container` 테스트 5개 |
| `EnemyContainerNoiseTests.cpp` (2027-01-01) | `FPS.EnemyAI.ContainerNoise`: 여닫는 소리를 Enemy가 듣는 거리와 반응 |
| `Tools/Container/make_container.py` | 몸체, 뚜껑, 잔해 메시를 만드는 Blender 스크립트 |
| `Tools/Container/import_container.py` | 메시를 가져오고 BP를 만드는 스크립트. 이미 있는 애셋은 건드리지 않는다 |

## 6. 테스트 결과 (2026-12-30)

| 테스트 | 확인한 것 | 결과 |
|---|---|---|
| `FPS.Container.Lid` | 여닫기, 닫힌 자세로 복귀, 멈추면 Tick 꺼짐, Enemy가 문으로 보지 않음 | 통과 |
| `FPS.Container.Contents` | 닫힌 박스의 아이템은 찾지 못함, 열면 찾음, 시선에 따른 줍기와 닫기 구분 | 통과 |
| `FPS.Container.Break` | 몸체와 뚜껑이 사라짐, 아이템이 바닥에 놓임, 복구하면 뚜껑도 돌아옴 | 통과 |
| `FPS.Container.Save` | 닫힘, 움직이는 중, 열림, 파괴 상태의 저장과 불러오기 | 통과 |
| `FPS.Container.SteelLocker` (2026-12-31) | 문 두 짝의 여닫기와 시선 판정, 닫힌 사물함의 아이템, 파괴와 복구 | 통과 |

전체 자동 테스트에서는 박스와 관계없는 2개가 실패했다. `FPS.Audio.UI.Assets`(UI 사운드 미지정, 이전부터 실패)와 `FPS.Temperature.Breath`(작업 중인 온도 시스템)다.

위 그림은 에디터에서 메시와 BP를 배치해 찍은 것이고, 실제 플레이 화면이 아니다.

## 7. 남은 점

- PIE에서 여닫는 속도, 소리 크기, 줍는 느낌을 확인해야 한다. 레벨에는 아직 배치하지 않았다.
- 소리는 임시로 철제 사물함과 문 파괴 소리를 쓴다.
- 닫히는 뚜껑은 아이템이나 플레이어에 걸려 멈추지 않는다.
- 넣지 않은 기능: 잠금과 열쇠, 박스를 밀거나 옮기기.

## 8. 철제 사물함 (`ASteelLocker`, 2026-12-31)

`ASteelLocker`는 `ADestructibleContainer`를 상속한다. 왼쪽 문이 박스의 뚜껑(`LidPivot`, `LidMesh`)이고, 오른쪽 문(`RightDoor`)은 같은 값으로 함께 움직인다. BP는 `/Game/Fab/Furniture/BP_SteelLocker`이고 정면은 **+Y**다.

| 이전 속성, 컴포넌트 | 지금 |
|---|---|
| `Body` (메시가 있는 루트) | `Body`는 메시가 없는 루트, 보이는 몸체는 `IntactMesh` |
| `LeftDoor` | `LidMesh` (경첩은 `LidPivot`) |
| `OpenDuration` | `LidMoveTime`. BP에 저장된 0.7초는 `DefaultEngine.ini`의 `CoreRedirects`가 옮긴다 |
| `LeftOpenYaw` | `LidOpenRotation`의 Yaw (105도) |
| `RightOpenYaw`, `bStartOpen`, `OpenSound`, `CloseSound` | 그대로 |

**`Body`를 남긴 이유:** 이미 맵에 놓인 사물함의 위치는 맵 파일 안의 `Body` 컴포넌트에 저장되어 있다. 이름이나 타입을 바꾸면 그 사물함들이 원점으로 간다. 맵을 다시 저장하지 않아도 된다.

**저장용 ID:** 예전 맵의 사물함에는 `InstanceID`가 없다. 불러올 때 액터 경로로 항상 같은 ID를 만든다. 맵을 저장하면 그 ID가 맵에 기록된다.

사물함의 기본값은 `MaxHealth` 200, `bCanBurn` false다. 전용 잔해가 없어서 `SM_ContainerBroken`과 문 파괴 소리를 임시로 쓴다.
