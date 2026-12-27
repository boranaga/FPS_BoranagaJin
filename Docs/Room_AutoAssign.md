# ARoom 장비 자동 매핑 (Auto Assign Room Objects)

작성일: 2026-12-21 (2026-12-23 조명 추가)

## 개요

레벨에 배치된 `ARoom`의 **RoomObjectBounds** 안에 있는 오브젝트를 찾아 Room의 장비 배열에 자동으로 넣어 주는 에디터 기능이다.

| 찾는 액터 | 들어가는 배열 |
|---|---|
| `ASiren` | `Sirens` |
| `ADestructibleDoor` | `Doors` |
| `ADestructibleWindow` | `RoomWindows` |
| `AGasPipe` | `GasPipes` |
| `ADestructibleLight` (비상등 제외) | `RoomLights` |
| `AEmergencyLight` | `EmergencyLights` |

> 요청 문구는 "ASiren, ADestructibleDoor, ADestructibleWindow → Sirens, RoomWindows, GasPipes" 순서였지만, 코드상 `RoomWindows`는 `ADestructibleWindow` 배열이고 `GasPipes`는 `AGasPipe` 배열이며 문은 `Doors` 배열에 들어간다. 그래서 타입이 맞는 배열에 넣도록 구현했고, `AGasPipe`도 같은 방식으로 함께 매핑한다.

## 사용법

1. 레벨에서 Room 액터를 선택한다.
2. Details 패널 **Room > Equipment** 카테고리의 **Auto Assign Room Objects** 버튼을 누른다.
3. Output Log의 `[Room] <이름> Auto Assign: +N sirens, +N doors ... +N lights, +N emergency lights ...` 줄에서 결과를 확인한다.
4. 레벨을 저장한다. (실행은 Undo(Ctrl+Z)로 되돌릴 수 있다.)

여러 Room을 같이 선택하고 버튼을 누르면 선택한 Room 모두에 실행된다.

## 옵션 (Room > Equipment > Auto Assign, 에디터 전용 데이터)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bAutoAssignReplacesExisting` | false | true면 여섯 배열을 모두 비우고 다시 채운다. false면 기존 항목을 유지하고(빈/삭제된 참조만 정리) 새로 찾은 것만 추가한다. |
| `AutoAssignDoorTolerance` | 50 cm | 문은 두 방 사이 벽에 걸쳐 있으므로 RoomObjectBounds 바깥 이 거리까지 허용한다. |

## 판정 규칙

- **포함 판정 지점**: 액터의 컴포넌트 바운딩 박스 중심(비충돌 컴포넌트 포함, **Rest Collection이 없는 GeometryCollection 컴포넌트는 제외**). 바운드가 없으면 액터 위치. 피벗이 경첩·바닥에 있는 메시도 실제 몸체 기준으로 판정된다.
- **박스**: RoomObjectBounds의 회전·스케일을 그대로 반영한 OBB. 허용 오차는 월드 cm 단위.
- **같은 레벨만**: Room과 같은 레벨(ULevel)에 있는 액터만 대상이다. 다른 서브레벨 액터에 대한 하드 참조는 저장되지 않기 때문이다.
- **캐비닛 제외**: `ADestructibleCabinet`은 `ADestructibleDoor`를 상속하지만 방의 문이 아니므로 `Doors`에 자동으로 넣지 않는다.
- **문은 공유 가능**: 같은 문이 양쪽 Room의 `Doors`에 모두 들어갈 수 있다. `UGasSystemSubsystem`이 두 Room의 `Doors`에 공통으로 있는 문으로 방 사이 연결(SharedDoors)을 만들기 때문에 이것이 의도된 동작이다. 실행 후 Room 링크를 무효화(`InvalidateRoomLinks`)한다.
- **창문/가스관은 한 방에만**: 런타임에 창문은 `TargetVolume` 하나, 가스관은 `AssignToRoom`으로 한 방에만 배정되므로,
  - 창문: 다른 Room의 `RoomWindows`에 이미 있거나 `TargetVolume`이 다른 Room이면 건너뛰고 경고를 남긴다.
  - 가스관: 다른 Room의 `GasPipes`에 이미 있으면 건너뛰고 경고를 남긴다.
- **조명은 한 방에만, 일반등과 비상등은 따로**: `AEmergencyLight`는 `ADestructibleLight`를 상속하지만 `EmergencyLights`에만 들어가고 `RoomLights`에는 들어가지 않는다. 조명은 방 하나에 속하는 장비로 보고, 다른 Room의 `RoomLights`나 `EmergencyLights`에 이미 있으면 건너뛰고 경고를 남긴다.
- **사이렌**: 여러 Room이 같은 사이렌을 써도 되므로 제한 없음(Room 경계 안에 있는 것만 들어간다).
- **에디터 월드에서만 동작**: PIE/게임 중에는 경고만 남기고 아무것도 하지 않는다. 런타임 배정은 기존대로 `BeginPlay`에서 이 배열을 읽어 처리한다.

## 함수 동작 상세: `ARoom::AutoAssignRoomObjects()`

`Room.cpp`의 구현을 실행 순서대로 설명한다. 함수 전체가 `#if WITH_EDITOR` 안에 있으므로 패키지(Shipping 등) 빌드에서는 빈 함수가 된다.

### 0. 호출 경로

- 선언: `UFUNCTION(CallInEditor, Category="Room|Equipment")`. `BlueprintCallable`이 아니므로 블루프린트 노드로는 부를 수 없고, 주로 Details 패널 버튼으로 실행한다. (에디터 Python에서는 `room.call_method("AutoAssignRoomObjects")`로 부를 수 있어 헤드리스 검증에 썼다.)
- 에디터는 버튼을 누를 때 `FScopedTransaction`(이름: 함수 표시 이름)을 열고, 선택된 모든 Room 객체에 대해 차례로 이 함수를 호출한다(`PropertyCustomizationHelpers.cpp`). 그래서 함수 안에서는 `Modify()`만 불러도 Undo가 된다.

### 1. 실행 조건 검사

```cpp
UWorld* World = GetWorld();
ULevel* Level = GetLevel();
if (!World || !Level || World->IsGameWorld() || !RoomObjectBounds) { 경고 로그; return; }
```

- `World->IsGameWorld()`가 true(PIE, Standalone 게임)면 아무것도 바꾸지 않는다. 런타임에는 `BeginPlay`가 이미 배열을 읽어 창문/가스관/문을 등록한 뒤이므로, 이때 배열을 바꿔도 반영되지 않기 때문이다.
- 콘텐츠 브라우저의 BP 기본값(CDO)처럼 레벨에 배치되지 않은 객체는 `Level`이 없어서 여기서 끝난다.
- 경고 문구: `[Room] <이름>: Auto Assign works only on a placed room in the editor.`

### 2. 포함 판정 준비 (`IsInside`)

```cpp
const FTransform BoxTransform = RoomObjectBounds->GetComponentTransform();
const FVector Scale  = BoxTransform.GetScale3D().GetAbs();
const FVector Extent = RoomObjectBounds->GetUnscaledBoxExtent() * Scale;
```

1. 판정 지점: 액터의 프리미티브 컴포넌트 바운드를 직접 합친 박스의 중심. 등록된 컴포넌트는 충돌이 꺼져 있어도 포함하지만, **Rest Collection이 없는 `UGeometryCollectionComponent`(FracturedMesh)는 뺀다.** 그런 컴포넌트는 바운드가 월드 원점에 기록되어 중심을 엉뚱한 곳으로 끌고 가기 때문이다(자세한 내용은 [Room_AutoAssign_BugAnalysis.md](Room_AutoAssign_BugAnalysis.md)). 합칠 바운드가 없으면 `GetActorLocation()`을 쓴다.
2. 월드 지점을 RoomObjectBounds의 로컬 공간으로 옮긴다(`InverseTransformPosition`). 이 값은 스케일로 나뉜 값이라서, 다시 `Scale`을 곱해 **로컬 축 방향의 cm 거리**로 바꾼다.
3. 축마다 `|Local| <= Extent + Tolerance`이면 안쪽이다. 즉 Room 박스의 **회전과 스케일을 그대로 반영한 OBB**이고, Tolerance는 X, Y, Z 세 축 모두로 박스를 넓힌다(위아래 포함).
4. 음수 스케일은 `GetAbs()`로 처리한다.

예: RoomObjectBounds Extent (300, 300, 200), Room 스케일 (2, 1, 1)이면 판정 박스는 로컬 X ±600cm, Y ±300cm, Z ±200cm이다. 문은 여기에 50cm를 더해 ±650 / ±350 / ±250cm까지 들어간다.

주의: 바운드 중심은 그 액터의 모든 프리미티브 컴포넌트를 합친 박스의 중심이다. 큰 Niagara 컴포넌트나 길게 뻗은 메시가 붙어 있으면 중심이 눈에 보이는 몸체와 달라질 수 있다.

### 3. 후보 필터 (`IsCandidate`)

```cpp
IsValid(Actor) && Actor->GetLevel() == Level && !Actor->IsTemplate()
```

- **Room과 같은 `ULevel`에 있는 액터만** 대상이다. 서브레벨이나 Level Instance 안의 액터는 Room이 퍼시스턴트 레벨에 있으면 제외된다. 다른 레벨 액터를 `TObjectPtr`로 가리키면 저장 시 참조가 끊기기 때문이다.
- 숨김(Hidden) 상태인 액터도 후보에 들어간다.
- `TActorIterator`는 **현재 로드된 액터만** 돈다. World Partition 맵에서 언로드된 셀의 액터는 찾지 못하므로, 그런 맵에서는 Room 주변 영역을 로드한 뒤 실행해야 한다.

### 4. 다른 Room의 소유 정보 수집

같은 레벨의 다른 `ARoom`을 모두 모아 `OtherRooms`에 넣고, 세 개의 소유자 검색 함수를 만든다.

- `FindWindowOwner(Window)`
  1. 창문의 `TargetVolume`이 **이 Room이 아닌 ARoom**이면 그 Room을 소유자로 본다.
  2. 아니면 다른 Room들의 `RoomWindows`에 이 창문이 있는지 찾는다.
  3. 없으면 `nullptr`(소유자 없음).
  - `TargetVolume`이 ARoom이 아닌 일반 `AOxygenVolume`이면 `Cast<ARoom>`이 실패해서 소유자 없음으로 판단한다(아래 "알아 둘 점" 참고).
- `FindPipeOwner(Pipe)`: 다른 Room들의 `GasPipes`에 있는지만 본다. 가스관의 `AssignedRoom`은 런타임 `TWeakObjectPtr`이고 에디터에서는 항상 비어 있으므로 보지 않는다.

- `FindLightOwner(Light)`: 다른 Room들의 `RoomLights` 또는 `EmergencyLights`에 있는지 본다. 일반등과 비상등 모두 이 함수 하나로 검사한다.

문과 사이렌은 여러 Room이 공유해도 되므로 소유자 검사가 없다.

### 5. 기존 배열 정리

```cpp
Modify();
if (bAutoAssignReplacesExisting) { 여섯 배열 Reset(); }
else                              { 여섯 배열에서 !IsValid 항목만 RemoveAll;
                                    RoomLights에 있는 비상등은 EmergencyLights로 옮김; }
```

- `Modify()`로 이 Room의 현재 상태를 트랜잭션에 기록한다. Undo하면 여섯 배열이 실행 전으로 돌아간다. 다른 액터(문, 창문 등)는 바꾸지 않으므로 기록하지 않는다.
- **추가 모드(기본)**: 비어 있는 슬롯(None)과 삭제된 액터 참조만 지운다. 손으로 넣어 둔 항목은 박스 밖에 있어도, 다른 Room과 겹쳐도 그대로 남는다. 즉 기존 항목은 다시 검사하지 않는다.
- `RoomLights`에 손으로 넣은 `AEmergencyLight`가 있으면 추가 모드에서도 `EmergencyLights`로 옮긴다(박스 밖에 있어도 옮긴다). `RoomLights`의 액터 선택기에는 `DisallowedClasses`로 비상등이 나오지 않게 했지만, 복사/붙여넣기 등으로 들어온 경우를 위한 정리다.
- **교체 모드**: 여섯 배열을 모두 비운 뒤 박스 안에서 찾은 것으로만 다시 채운다. 손으로 넣은 박스 밖 항목은 사라진다.

### 6. 타입별 수집

다섯 종류(조명은 한 번에 훑어 두 배열로 나눈다)를 이 순서로 `TActorIterator`로 훑는다. 공통 조건은 `IsCandidate` + `IsInside` + 아직 이 Room 배열에 없을 것(`Contains`로 중복 방지)이다.

| 순서 | 타입 | 허용 오차 | 소유자 검사 | 들어가는 배열 |
|---|---|---|---|---|
| 1 | `ASiren` | 0 | 없음 | `Sirens` |
| 2 | `ADestructibleDoor` (캐비닛 제외) | `max(0, AutoAssignDoorTolerance)` | 없음 | `Doors` |
| 3 | `ADestructibleWindow` | 0 | `FindWindowOwner` | `RoomWindows` |
| 4 | `AGasPipe` | 0 | `FindPipeOwner` | `GasPipes` |
| 5 | `ADestructibleLight` (`AEmergencyLight` 포함) | 0 | `FindLightOwner` | 비상등이면 `EmergencyLights`, 아니면 `RoomLights` |

- 소유자가 있는 창문/가스관/조명은 건너뛰고 `Skipped`를 1 올리며 경고를 남긴다:
  `[Room] <이 Room>: skipped <액터>, already assigned to <소유 Room>.`
- `TActorIterator`가 `ASiren` 등 클래스와 그 **자식 클래스(BP_Siren 등)** 를 모두 돈다.
- 배열에 추가되는 순서는 반복자 순서(대체로 액터가 레벨에 들어간 순서)이며, 위치나 이름 순서가 아니다. 배열 순서에 의미를 두는 코드는 현재 없다.

### 7. 결과 로그와 후처리

```
[Room] <이름> Auto Assign: +A sirens, +B doors, +C windows, +D gas pipes, +E lights, +F emergency lights, S skipped (total a/b/c/d/e/f).
```

- `+N`은 이번에 새로 추가된 개수, `total`은 실행 후 각 배열 길이(Sirens/Doors/RoomWindows/GasPipes/RoomLights/EmergencyLights 순)다.
- `PostEditChange()`: 속성 변경 알림을 보내 Details 패널이 갱신되게 한다.
- `MarkPackageDirty()`: 레벨(또는 OFPA 외부 액터 파일)을 수정됨으로 표시한다. **저장은 직접 해야 한다.**
- `UGasSystemSubsystem::InvalidateRoomLinks()`: 방 사이 연결 캐시를 다시 계산하게 표시한다. 에디터 월드에서는 실질적 영향이 거의 없고, 같은 월드에서 링크를 쓰는 코드가 있을 경우를 위한 안전 장치다.

### 8. 이 함수가 하지 않는 것

- 문, 창문, 가스관, 사이렌 액터 자체는 바꾸지 않는다. 예를 들어 창문의 `TargetVolume`은 에디터에서 설정하지 않는다.
- 실제 연결은 게임 시작 시 `ARoom::BeginPlay`(서버/권한 측)가 이 배열을 읽어서 한다.
  - `Doors` → `RegisteredDoors`에 등록(비상 시 자동 폐쇄 대상). `UGasSystemSubsystem`은 두 Room의 `Doors`에 공통으로 있는 문으로 방 사이 연결(SharedDoors)을 만든다.
  - `RoomWindows` → 창문의 `TargetVolume`이 비어 있거나 이 Room이면 `SetTargetVolume(this)`. 다른 Room이면 경고만 남긴다.
  - `GasPipes` → `AGasPipe::AssignToRoom(this)`. 이미 다른 Room에 배정됐으면 실패 경고.
  - `Sirens` → 비상 단계(Countdown, ClosingDoors)나 AlarmOnly 때 `SetTriggerActive(this, true)`.
  - `RoomLights`, `EmergencyLights` → Room 자신은 쓰지 않는다. 발전기(`APowerGenerator`)의 `PoweredRooms`에 이 Room을 등록하면, 발전기가 `GetRoomLights()`, `GetEmergencyLights()`로 읽어 자기 `PoweredLights`/`EmergencyLights`에 복사한다([PowerGenerator_EmergencyLight.md](PowerGenerator_EmergencyLight.md)). Room 목록을 다시 채웠으면 발전기의 **Assign Lights From Rooms** 버튼을 누르면 된다.

### 9. 알아 둘 점 (경계 상황)

- **여러 Room을 동시에 선택해 실행**하면 Room마다 하나씩 차례로 실행된다(순서는 Details 패널이 넘겨주는 선택 목록 순서이며 직접 정할 수 없다). 박스가 겹치는 영역의 창문/가스관/조명은 **먼저 실행된 Room이 가져가고**, 뒤의 Room에서는 skipped로 나온다.
- **교체 모드로 다시 실행**해도, 이미 다른 Room 배열에 들어간 창문/가스관/조명은 계속 skipped다. 소유 Room을 바꾸려면 먼저 그 Room 배열에서 빼야 한다.
- **추가 모드에서는 기존 중복을 고치지 않는다.** 두 Room의 `RoomWindows`에 이미 같은 창문이 있으면 그대로 두며, 런타임에 먼저 `BeginPlay`한 Room이 창문을 가져가고 다른 쪽은 경고를 남긴다.
- **`TargetVolume`이 일반 `AOxygenVolume`인 창문**은 소유자 없음으로 보고 추가된다. 그러면 런타임 `BeginPlay`에서 `Cast<ARoom>`이 실패해 `SetTargetVolume(this)`로 **덮어쓴다**. 창문이 일부러 Room이 아닌 볼륨을 가리키는 경우에는 그 Room 배열에서 빼 둬야 한다.
- **문의 허용 오차는 세 축 모두**에 적용된다. 문 바로 위/아래 층의 Room도 Z 방향으로 50cm 안에 문 중심이 들어오면 그 문을 가져갈 수 있다. 층 간격이 좁으면 `AutoAssignDoorTolerance`를 줄인다.
- **RoomObjectBounds와 RoomBounds는 다르다.** 판정은 오브젝트용 박스(RoomObjectBounds)만 쓰고, 가스/산소용 RoomBounds는 보지 않는다.

## 변경 파일

- `Source/FPS_BoranagaJin/Public/Objects/Room.h`: `AutoAssignRoomObjects()` (CallInEditor), 옵션 2개(`WITH_EDITORONLY_DATA`), 2026-12-23 `RoomLights`/`EmergencyLights` 배열과 게터.
- `Source/FPS_BoranagaJin/Private/Objects/Room.cpp`: 구현.

## 확인한 것 / 남은 것

- 에디터 빌드(Development Win64) 성공.
- 2026-12-22: 처음 버전은 GasPipe만 매핑되는 버그가 있었다(원인과 수정은 [Room_AutoAssign_BugAnalysis.md](Room_AutoAssign_BugAnalysis.md)). 수정 후 LV_Boranaga_5에서 헤드리스로 실제 함수를 호출해 사이렌 6, 문 8, 창문 5개가 매핑되고 캐비닛은 빠지는 것을 확인했다(맵은 저장하지 않음).
- 2026-12-23 조명 추가: 빌드 성공. LV_Boranaga_5에서 헤드리스로 실행해 조명 187개 중 183개가 43개 Room의 `RoomLights`에 들어가는 것을 확인했다. 남은 4개(`BP_DestructibleLED_Boranaga38`, `39`, `40`, `43`)는 어느 Room의 RoomObjectBounds에도 중심이 들어가지 않는다. 이 맵에는 `AEmergencyLight`가 없어서, 임시로 비상등을 하나 스폰해 `RoomLights`에 넣고 실행했을 때 `EmergencyLights`로 옮겨지고 `RoomLights`에는 남지 않는 것을 확인했다(맵은 저장하지 않음).
- 사람이 에디터에서 버튼을 눌러 본 확인은 아직 안 했다.
