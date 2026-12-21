# ARoom 장비 자동 매핑 (Auto Assign Room Objects)

작성일: 2026-12-21

## 개요

레벨에 배치된 `ARoom`의 **RoomObjectBounds** 안에 있는 오브젝트를 찾아 Room의 장비 배열에 자동으로 넣어 주는 에디터 기능이다.

| 찾는 액터 | 들어가는 배열 |
|---|---|
| `ASiren` | `Sirens` |
| `ADestructibleDoor` | `Doors` |
| `ADestructibleWindow` | `RoomWindows` |
| `AGasPipe` | `GasPipes` |

> 요청 문구는 "ASiren, ADestructibleDoor, ADestructibleWindow → Sirens, RoomWindows, GasPipes" 순서였지만, 코드상 `RoomWindows`는 `ADestructibleWindow` 배열이고 `GasPipes`는 `AGasPipe` 배열이며 문은 `Doors` 배열에 들어간다. 그래서 타입이 맞는 배열에 넣도록 구현했고, `AGasPipe`도 같은 방식으로 함께 매핑한다.

## 사용법

1. 레벨에서 Room 액터를 선택한다.
2. Details 패널 **Room > Equipment** 카테고리의 **Auto Assign Room Objects** 버튼을 누른다.
3. Output Log의 `[Room] <이름> Auto Assign: +N sirens, +N doors ...` 줄에서 결과를 확인한다.
4. 레벨을 저장한다. (실행은 Undo(Ctrl+Z)로 되돌릴 수 있다.)

여러 Room을 같이 선택하고 버튼을 누르면 선택한 Room 모두에 실행된다.

## 옵션 (Room > Equipment > Auto Assign, 에디터 전용 데이터)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bAutoAssignReplacesExisting` | false | true면 네 배열을 비우고 다시 채운다. false면 기존 항목을 유지하고(빈/삭제된 참조만 정리) 새로 찾은 것만 추가한다. |
| `AutoAssignDoorTolerance` | 50 cm | 문은 두 방 사이 벽에 걸쳐 있으므로 RoomObjectBounds 바깥 이 거리까지 허용한다. |

## 판정 규칙

- **포함 판정 지점**: 액터의 컴포넌트 바운딩 박스 중심(비충돌 컴포넌트 포함). 바운드가 없으면 액터 위치. 피벗이 경첩·바닥에 있는 메시도 실제 몸체 기준으로 판정된다.
- **박스**: RoomObjectBounds의 회전·스케일을 그대로 반영한 OBB. 허용 오차는 월드 cm 단위.
- **같은 레벨만**: Room과 같은 레벨(ULevel)에 있는 액터만 대상이다. 다른 서브레벨 액터에 대한 하드 참조는 저장되지 않기 때문이다.
- **문은 공유 가능**: 같은 문이 양쪽 Room의 `Doors`에 모두 들어갈 수 있다. `UGasSystemSubsystem`이 두 Room의 `Doors`에 공통으로 있는 문으로 방 사이 연결(SharedDoors)을 만들기 때문에 이것이 의도된 동작이다. 실행 후 Room 링크를 무효화(`InvalidateRoomLinks`)한다.
- **창문/가스관은 한 방에만**: 런타임에 창문은 `TargetVolume` 하나, 가스관은 `AssignToRoom`으로 한 방에만 배정되므로,
  - 창문: 다른 Room의 `RoomWindows`에 이미 있거나 `TargetVolume`이 다른 Room이면 건너뛰고 경고를 남긴다.
  - 가스관: 다른 Room의 `GasPipes`에 이미 있으면 건너뛰고 경고를 남긴다.
- **사이렌**: 여러 Room이 같은 사이렌을 써도 되므로 제한 없음(Room 경계 안에 있는 것만 들어간다).
- **에디터 월드에서만 동작**: PIE/게임 중에는 경고만 남기고 아무것도 하지 않는다. 런타임 배정은 기존대로 `BeginPlay`에서 이 배열을 읽어 처리한다.

## 변경 파일

- `Source/FPS_BoranagaJin/Public/Objects/Room.h`: `AutoAssignRoomObjects()` (CallInEditor), 옵션 2개(`WITH_EDITORONLY_DATA`).
- `Source/FPS_BoranagaJin/Private/Objects/Room.cpp`: 구현.

## 확인한 것 / 남은 것

- 에디터 빌드(Development Win64) 성공.
- 실제 맵에서 버튼을 눌러 본 확인은 아직 안 했다. 사이렌이 벽 바깥면에 붙어 있거나 창문 바운드 중심이 RoomObjectBounds 밖이면 빠질 수 있으니, 결과 로그의 개수와 배열 내용을 한 번 확인하는 것을 권장한다.
