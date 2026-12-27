# AutoAssignRoomObjects: GasPipe만 매핑되는 문제 원인 분석

작성일: 2026-12-22 (수정 반영: 2026-12-22) · 관련 문서: [Room_AutoAssign.md](Room_AutoAssign.md)

## 증상

`ARoom::AutoAssignRoomObjects()`를 실행하면 `GasPipes`에는 가스관이 잘 들어가지만, `ASiren`, `ADestructibleDoor`, `ADestructibleWindow`는 하나도 들어가지 않는다.

> **상태: 수정 완료.** 판정에서 Rest Collection이 없는 GeometryCollection 컴포넌트를 빼도록 고쳤고, 캐비닛은 Doors 자동 매핑에서 제외했다. 아래 "적용한 수정" 참고.

## 배경 지식: GeometryCollection과 Rest Collection

원인을 이해하려면 이 두 개념이 필요하다.

### "Collection"이 뜻하는 것

UE의 파괴 시스템(Chaos Destruction)은 부서지는 물체를 **하나의 메시가 아니라 "조각들의 묶음"** 으로 다룬다. 이 묶음이 Collection이다.

- 일반 Static Mesh는 덩어리 하나다. 정점, 삼각형, 머티리얼이 한 몸으로 움직인다.
- Geometry Collection은 미리 잘라 둔(Fracture) **여러 조각(piece)** 과, 그 조각들에 대한 데이터를 같이 담는다.
  - 각 조각의 형태(정점, 면)
  - 각 조각의 위치와 회전(Transform)
  - 조각들의 부모·자식 관계(계층). 예: 문 전체 → 큰 조각 4개 → 각 큰 조각 안의 작은 조각들
  - 조각 사이 연결 강도, 질량, 충돌 형태 등
- 엔진 내부에서는 이 데이터를 "그룹(Transform 그룹, Geometry 그룹, Vertices 그룹 …)마다 여러 속성 배열을 가진 표" 형태로 저장한다(`FManagedArrayCollection`). 여러 배열을 한데 모은 자료 구조라서 이름이 Collection이다.

즉 **Collection = "조각 여러 개 + 조각마다의 속성 배열을 한데 모은 데이터 묶음"** 이다. 물리 시뮬레이션이 시작되면 각 조각이 따로 날아가고, 계층에 따라 큰 조각이 먼저 떨어지고 충격을 더 받으면 작은 조각으로 다시 나뉜다.

### 에셋과 컴포넌트

| 이름 | 종류 | 역할 |
|---|---|---|
| `UGeometryCollection` | 에셋(콘텐츠 브라우저의 GC_xxx) | 위의 조각 데이터 묶음. Fracture 모드에서 Static Mesh를 잘라 만든다. |
| `UGeometryCollectionComponent` | 컴포넌트 | 레벨에서 그 에셋을 그리고 물리 시뮬레이션하는 부품. 이 프로젝트의 `ADestructibleObject::FracturedMesh`가 이것이다. |

### Rest Collection

`UGeometryCollectionComponent`의 **`RestCollection` 속성 = 이 컴포넌트가 쓸 Geometry Collection 에셋**이다(Details 패널의 "Rest Collection" 슬롯).

- "Rest"는 **정지 상태, 즉 부서지기 전 초기 상태**를 뜻한다. 에셋에 저장된 조각 배치가 시작 모양이다.
- 게임이 돌면 컴포넌트는 이것을 복사한 **Dynamic Collection**을 만들고, 조각이 떨어지거나 움직이면 그쪽 값을 바꾼다. 원본 에셋(Rest Collection)은 바뀌지 않는다.
- Rest Collection이 비어 있으면 컴포넌트는 **그릴 조각도, 시뮬레이션할 조각도 없는 빈 껍데기**다.

### 이 프로젝트에서의 사용

- 모든 `ADestructibleObject`(사이렌, 문, 창문, 가스관, 캐비닛 …)는 `FracturedMesh` 컴포넌트를 가진다. 평소에는 숨겨져 있고 충돌도 꺼져 있다.
- 파괴될 때 `BreakGeometryCollection`이 Rest Collection이 있으면 이 컴포넌트를 보이게 하고 물리를 켜서 조각이 흩어지게 한다. **없으면 `Geometry Collection is not configured` 경고만 남기고 이 연출을 건너뛴다**(BrokenMesh 등 다른 파괴 표현은 그대로 동작).
- LV_Boranaga_5에서는 사이렌, 문, 창문, 가스관 어느 것에도 Rest Collection이 지정되어 있지 않다. 이것 자체는 버그가 아니라 "조각 파괴 연출을 아직 안 쓰는 상태"이다.

### 바운드와의 관계

컴포넌트의 바운드(Bounds)는 "이 컴포넌트가 차지하는 공간"을 뜻하는 박스/구다. Geometry Collection 컴포넌트는 바운드를 **조각들의 위치로 계산**한다. 조각이 하나도 없으면(Rest Collection 없음) 계산할 것이 없어서 빈 박스가 되고, 결과적으로 바운드가 **월드 원점 (0,0,0), 크기 0**으로 기록된다. 이번 문제의 출발점이 이것이다.

## 결론 (원인)

**포함 판정에 쓰는 "액터 바운드 중심"이 월드 원점 (0, 0, 0) 쪽으로 끌려가서, 어느 Room 박스에도 들어가지 않는다.**

1. 판정 코드는 `Actor->GetComponentsBoundingBox(true)`, 즉 액터의 **모든 프리미티브 컴포넌트 바운드를 합친 박스**의 중심을 쓴다.
2. 모든 `ADestructibleObject`에는 `FracturedMesh`(`UGeometryCollectionComponent`)가 있다. 이 맵에서는 **어떤 액터도 FracturedMesh에 Rest Collection(지오메트리 컬렉션 에셋)이 지정되어 있지 않다.**
3. Rest Collection이 없는 GeometryCollection 컴포넌트는 `CalcBounds`가 빈 박스를 계산하고, 결과 바운드가 **월드 원점 (0,0,0), 크기 0**이 된다.
   (엔진 코드 `GeometryCollectionComponent.cpp`의 `ComputeBounds`: `RestCollection`이 없으면 `FBox(ForceInit)`을 그대로 반환.)
4. `GetComponentsBoundingBox`는 이 (0,0,0) 점도 유효한 박스로 합친다. 그래서 합친 박스가 "실제 액터 위치 ~ 월드 원점"까지 늘어나고, **중심이 대략 액터 위치의 절반 좌표**가 된다.
5. 이 맵의 방들은 (9000, 6000, -57900) 근처에 있으므로, 중심은 (4500, 3000, -29000) 근처로 가서 모든 Room 박스 밖에 있게 된다.

### GasPipe만 되는 이유

가스관 BP들(BP_GasPipe_C 계열)은 FracturedMesh에 **`Use Attach Parent Bound` = true**가 켜져 있다. 이 옵션이 켜진 컴포넌트는 자기 바운드를 계산하지 않고 부모(SceneRoot) 바운드를 그대로 쓰기 때문에, 바운드가 원점이 아니라 액터 위치에 있다. 그래서 가스관 중심만 제대로 계산된다.

사이렌, 문(캐비닛 포함), 창문 BP는 이 옵션이 false라서 문제가 생긴다.

### 왜 가스관 BP만 값이 다른가 (2026-12-22 조사)

- C++에는 이 값을 바꾸는 코드가 없다. `ADestructibleObject` 생성자와 `AGasPipe`는 `bUseAttachParentBound`를 건드리지 않으므로 C++ 기본값은 엔진 기본값 false다. (C++에서 이 값을 쓰는 곳은 `CharacterPlayer.cpp`의 HandsMesh 하나뿐이다.)
- 값은 BP 에셋 안에 직접 저장돼 있다. UE는 부모 기본값과 다른 값만 에셋에 저장하는데, `Content/BORANAGA/Objects/Gas/`의 가스관 BP 38개 모두에 `bUseAttachParentBound`가 기록돼 있다. 사이렌, 문, 창문 BP에는 없다.
- 이 값이 들어간 커밋은 `e679c855 PipeBP_Replace` (2026-12-11, 작성자 Gyo Chan -Jin, Jin 브랜치에서 병합)다. git LFS로 과거 버전을 꺼내 보면 그 이전 커밋(`84fd9355`, `19e9657c`, `f16a15b2`)의 `BP_GasPipe`에는 이 값이 없고, `e679c855`에서 처음 생긴다. 같은 커밋에서 `BP_GasPipe_*` 36개가 새로 추가됐고 `BP_GasPipe`도 다시 만들어졌다(크기 36KB → 26KB).
- 새 BP들은 `BP_GasPipe`의 자식 BP가 아니라 각각 독립 BP다. 그런데도 모두 같은 값을 갖고 있으므로, 옵션을 켠 BP 하나를 복제해서 나머지를 만든 것으로 보인다(추정).
- 왜 켰는지는 에셋에 남지 않는다. 가스관이 맵에 1182개라서 원점에 걸친 바운드 때문에 컬링이 안 되는 문제를 피하려고 켰을 가능성이 있지만 추정이다. 정확한 이유는 해당 커밋 작성자에게 확인해야 한다.

## 실제 맵에서 확인한 데이터

LV_Boranaga_5를 헤드리스 에디터(Python, 읽기 전용, 저장 안 함)로 열어 확인했다.

| 클래스 | 개수 | FracturedMesh Rest Collection | FracturedMesh 바운드 원점 | Use Attach Parent Bound |
|---|---|---|---|---|
| BP_Siren_C | 6 | 없음 | (0,0,0) | false |
| BP_DestructibleDoor_Slide_C | 7 | 없음 | (0,0,0) | false |
| BP_DestructibleCabinet_C | 8 | 없음 | (0,0,0) | false |
| BP_ExitDoor_1_C | 1 | 없음 | (0,0,0) | false |
| BP_DestructibleWindow_C / _Hall_C | 3 / 2 | 없음 | (0,0,0) | false |
| BP_GasPipe_* (전체) | 1182 | 없음 | 액터 위치 | true |

예: `BP_Siren` (첫 번째 사이렌)

| 항목 | 값 |
|---|---|
| 액터 위치 | (8810, 9720, -57775) |
| IntactMesh 바운드 중심 | (8810, 9719, -57773), 크기 (14, 13, 28) |
| FracturedMesh 바운드 중심 | **(0, 0, 0)**, 크기 0 |
| 합친 바운드 중심 (판정에 사용) | **(4505, 4960, -28987)** |
| BP_Room37 기준 로컬 거리 | Z 방향 약 28900cm 떨어짐 → 밖 |

## 고치면 어떻게 되는지 (검증)

같은 스크립트에서 **Rest Collection이 없는 GeometryCollection 컴포넌트를 빼고** 바운드 중심을 다시 계산하면, 27개 모두 Room 안으로 들어온다.

| 액터 | 들어가는 Room |
|---|---|
| BP_Siren, BP_Siren2 | BP_Room37 |
| BP_Siren3, BP_Siren4 | BP_Room34, BP_Room35 (두 박스가 겹침) |
| BP_Siren5, BP_Siren6 | BP_Room35 |
| BP_ExitDoor_2 | BP_Room_3 |
| BP_DestructibleDoor_Slide (1~7) | Room41+42, Room23+24, Room6, Room38, Room22+37, Room35, Room34 |
| BP_DestructibleCabinet (1~8) | Room34(2), Room27(4), Room41(2) |
| BP_DestructibleWindow_Hall, _Hall2 | BP_Room37 |
| BP_DestructibleWindow 1~3 | BP_Room35 |

슬라이드 문 3개가 두 Room에 동시에 들어가는 것은 의도한 동작(공유 문)이다.

## 해결 방법 후보 (수정 전 검토 내용)

1. **코드 수정 (권장, 적용함)**: `IsInside`에서 바운드를 합칠 때, Rest Collection이 없는 GeometryCollection 컴포넌트(또는 등록 안 됨/보이지 않는 컴포넌트)를 제외한다. 에셋을 건드리지 않고 지금 BP 그대로 동작한다. 위 검증 결과가 이 방식이다.
2. **IntactMesh 바운드만 사용**: `ADestructibleObject::IntactMesh`의 바운드 중심을 쓴다. 가장 단순하지만, 캐비닛처럼 몸체가 다른 메시(CabinetMesh)에 있는 클래스는 기준이 달라질 수 있다.
3. **BP 수정**: 사이렌/문/창문 BP의 FracturedMesh에 `Use Attach Parent Bound`를 켠다. 코드 수정은 없지만, 나중에 만드는 BP마다 같은 설정을 해야 하고 빠뜨리면 같은 문제가 다시 생긴다.

## 함께 발견한 것

- **캐비닛도 Doors에 들어간다(수정 전).** `ADestructibleCabinet`이 `ADestructibleDoor`를 상속하기 때문에, 1번을 고치면 캐비닛 8개도 각 Room의 `Doors`에 들어간다. 그러면 비상 시 캐비닛 문도 자동으로 닫히고, "모든 문이 닫혔는지" 판정에도 포함된다. → 사용자 결정에 따라 자동 매핑에서 제외했다.
- 같은 원인으로 이 바운드 중심을 쓰는 다른 코드가 있다면 똑같이 영향을 받는다. (Room 코드 안에서는 이 함수만 해당.)
- 로그에 `+0 sirens, +0 doors, +0 windows`가 나오고 경고(skipped)는 없었다면 이 원인과 일치한다. 창문이 skipped로 나왔다면 다른 Room 소유 문제다.

## 적용한 수정 (2026-12-22)

`Source/FPS_BoranagaJin/Private/Objects/Room.cpp`의 `AutoAssignRoomObjects()`:

1. **바운드 계산 변경**: `GetComponentsBoundingBox(true)` 대신 프리미티브 컴포넌트를 직접 돌면서 합친다. 이때
   - 등록되지 않은 컴포넌트는 뺀다(기존과 같음).
   - **Rest Collection이 없는 `UGeometryCollectionComponent`는 뺀다.**
   - 나머지(충돌이 꺼진 컴포넌트 포함)는 기존처럼 합친다.
   Rest Collection이 지정된 Geometry Collection은 조각 위치로 바운드가 계산되므로 그대로 포함한다.
2. **캐비닛 제외**: 문 수집 루프에서 `ADestructibleCabinet`(및 자식 BP)은 건너뛴다. 이미 손으로 `Doors`에 넣어 둔 캐비닛은 추가 모드에서 지우지 않는다(교체 모드에서는 비워진 뒤 다시 들어가지 않는다).
3. include 추가: `Objects/DestructibleCabinet.h`, `GeometryCollection/GeometryCollectionComponent.h`(모듈 의존성 `GeometryCollectionEngine`은 이미 있음).

### 검증

- 에디터 빌드(Development Win64) 성공.
- 헤드리스 에디터로 LV_Boranaga_5를 열고 **실제 `AutoAssignRoomObjects()`를 모든 Room에 호출**했다(맵은 저장하지 않음). 결과(사이렌/문/창문이 들어간 Room만):

| Room | Sirens | Doors | RoomWindows |
|---|---|---|---|
| BP_Room6 | | Slide3 | |
| BP_Room22 | | Slide5 | |
| BP_Room23 | | Slide2 | |
| BP_Room24 | | Slide2 | |
| BP_Room_3 | | ExitDoor_2 | |
| BP_Room34 | Siren3, Siren4 | Slide7 | |
| BP_Room35 | Siren3~6 | Slide6 | Window 1~3 |
| BP_Room37 | Siren, Siren2 | Slide4, Slide5 | Window_Hall, Window_Hall2 |
| BP_Room38 | | Slide4 | |
| BP_Room41 | | Slide | |
| BP_Room42 | | Slide | |

- 사이렌 6개, 문 8개(슬라이드 7 + 출구 1), 창문 5개가 모두 들어갔고 **캐비닛 8개는 어느 Room의 Doors에도 들어가지 않았다.**
- BP_Siren3/4는 BP_Room34와 BP_Room35의 RoomObjectBounds가 겹치는 곳에 있어서 두 Room에 다 들어갔다. 사이렌은 공유가 허용되므로 동작상 문제는 없지만, 한 Room에만 속해야 한다면 박스 크기를 조정하거나 한쪽에서 빼야 한다.
- 가스관은 기존과 같이 들어갔다. 일부는 박스가 겹치는 Room에서 "already assigned" 경고와 함께 건너뛰었다(의도한 동작).
- 사람이 에디터에서 버튼을 눌러 본 확인은 아직 안 했다.
