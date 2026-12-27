# LV_Boranaga_5_3Deck 성능 개선과 층별 렌더링

**대상** UE 5.7.4 · Windows · 로컬 플레이어 1명 · `/Game/LevelS/Boranaga/LV_Boranaga_5_3Deck`  
**문서 범위** 현재 맵과 C++ 코드를 조사한 결과 및 구현 제안. 아래 신규 클래스, 태그, 콘솔 변수는 아직 프로젝트에 없다. 런타임 프레임 시간은 측정 전이다.

## 1. 먼저 적용할 방법

플레이어가 중층의 닫힌 복도에 있다면 **중층과 공용 오브젝트만 메인 카메라에 표시**한다. 상·하층은 계속 월드에 둔다. 위층에서 깨진 창문의 산소 누출, 아래층의 화재 피해와 비상문 작동은 플레이어가 돌아왔을 때도 시간에 맞게 진행돼 있어야 한다.

첫 실험은 맵을 분할하지 않고 `AFPSPlayerController::UpdateHiddenComponents`에서 비표시 층의 렌더링 대상 ID를 제외하는 방식이다. 기존 맵에서 켜고 끌 수 있어 원인 확인이 쉽다. 이 방법만으로 조명, 그림자, Lumen, 별도 카메라, Niagara 시뮬레이션, 충돌, Tick, 메모리 비용까지 없어지지는 않는다. 불투명한 바닥과 천장이 이미 시야를 가리면 메인 뷰의 추가 절감 폭도 작을 수 있다.

| 측정 결과 | 첫 조치 | 다음 확인 |
|---|---|---|
| GPU의 Base Pass, Translucency 비용이 높음 | 3~5절의 층 필터와 안개·파티클 제한 | 같은 시점의 GPU 시간과 필터 자체의 CPU 비용 |
| Lights, Shadow Depths, Lumen이 높음 | 6절의 층별 광원 출력 제한, 그림자·반경 조절 | 가림 뒤 빛샘, 전환 순간 그림자 재생성 |
| Game이 높거나 0.2초 주기의 스파이크 | 7절의 배관 활성 목록을 먼저 실험 | 가스 스텝 소요 시간, 활성 배관 수 |
| Draw 또는 RHIT가 높음 | 장식 메시를 방별 ISM으로 묶고 필터 구축 비용 비교 | 제출량과 Draw 시간, 가림 효율 |
| 이동 시에만 끊기거나 메모리가 부족함 | 전환 준비와 에셋 로드 구간 측정 후 8절 검토 | 전환 중 최악 프레임, 상주 메모리 |

### 1.1 생성 결과에서 확인한 규모

`Saved/Boranaga3Deck/manifest.json`의 원본과 결과물 SHA-256이 두 실제 파일과 일치한다. `verify.ok`에는 재로드 검증 성공과 층 간격 1,600cm가 기록되어 있다. 아래는 배치 수로, 동시에 렌더링되는 수나 드로 콜 수를 뜻하지 않는다.

| 항목 | 원본 | 3층 맵 | 의미 |
|---|---:|---:|---|
| StaticMeshActor | 2,433 | 7,299 | 반복 장식과 대형 차폐 구조물 구분 |
| BP_GasPipe 계열 | 1,181 | 3,543 | 파괴, 누출, Room 연결이 있는 액터 |
| BP_Room | 44 | 132 | 가스, 산소, 비상 대응 |
| DestructibleLED·LongLED·Light 계열 합계 | 185 | 555 | 실제 켜진 광원 수와 그림자 사용 여부는 별도 집계 |
| CCTV 카메라 / 모니터 | 12 / 6 | 36 / 18 | 실제 캡처 횟수 계측 필요 |
| 구형 / 직사각형 감지기 | 6 / 2 | 18 / 6 | 홀로그램 3개와 연결 |
| PlayerStart / EnemyMonster_B | 1 / 2 | 1 / 2 | AI 개체 수는 그대로 |
| NavMeshBoundsVolume | 1 | 1 | 추가 층의 이동 가능 영역은 별도 확인 |

각 추가 층에 3,911개씩 복제됐다. 현재 층 하나만 표시하면 **7,822개 액터가 필터 후보**다. 액터 한 개에 여러 컴포넌트가 있거나 렌더링 대상이 없을 수 있다. FPS가 3배가 된다고 추산할 근거는 없다.

### 1.2 실제 높이와 경계

생성기가 측정한 중층 정적 메시 및 Room 박스의 합산 Z 범위는 약 −58,459.12 ~ −56,995.25cm다. 상층과 하층의 범위는 여기에 오프셋을 적용한 계산값이다.

| 층 | 중층 기준 Z 이동(cm) | 예상 Z 범위(cm) |
|---|---:|---:|
| Upper | +1,600 | −56,859.12 ~ −55,395.25 |
| Middle | 0 | −58,459.12 ~ −56,995.25 |
| Lower | −1,600 | −60,059.12 ~ −58,595.25 |

음수 월드 Z를 1,600으로 단순 나누면 층이 맞지 않는다. 위 범위는 설비를 포함하므로 실제 바닥 높이로 사용하지 않는다. 두 범위 사이의 중앙값인 **−57,727.18cm, −59,327.18cm**는 Room을 찾지 못할 때만 쓰는 임시 경계다. 이 맵에만 적용하고 수직 통로가 생기면 전용 볼륨으로 교체한다.

## 2. 재현과 성능 측정

1. 동일 PC, 해상도, 화면 비율, 스케일러·품질 프리셋으로 원본과 3층 맵을 비교한다. 우선 Standalone 또는 Development 빌드를 사용한다. PIE에서만 느리면 에디터 뷰포트, 디버그 표시, 출력 로그도 확인한다.
2. 제한 해제 전 프레임 제한과 VSync 설정을 기록한다. 비교 세션에서만 `r.VSync 0`, `t.MaxFPS 0`을 사용하고 끝나면 복구한다. 셰이더 준비와 초기 로딩이 끝난 후 측정한다.
3. 플레이어 시작점, 조명이 많은 복도, 모니터 정면, 가스 누출·화재가 있는 방에서 위치와 카메라 회전을 고정한다. 시나리오별 30초씩 3회 측정한다. 층 이동은 별도로 10회 반복한다.
4. `stat fps`, `stat unit`, `stat gpu`, `stat scenerendering`, `stat rhi`를 필요에 따라 하나씩 켠다. `ProfileGPU`로 대표 프레임을 확인하고 Unreal Insights에서 `-trace=cpu,frame,bookmark,gpu`로 시간 흐름을 본다. 계측 옵션은 모든 비교군에서 통일한다.
5. Game, Draw, RHIT, GPU는 병렬로 겹칠 수 있다. 합산하지 말고 Frame과 가장 긴 작업 및 대기 구간을 비교한다. 60 FPS 예산은 16.67ms, 120 FPS는 8.33ms다. 평균 FPS 외에 프레임 시간 중앙값과 P95, 전환 구간 최대값을 남긴다.

| 비교군 | Frame 중앙값 / P95 | Game / Draw / GPU (ms) | 전환 최대 (ms) | 비교 목적 |
|---|---|---|---|---|
| A. 기존 1층 | — | — | 해당 없음 | 기준 비용 |
| B. 3층 전체 | — | — | — | B−A가 맵 확장 비용 |
| C. B + 메인 뷰 층 필터 | — | — | — | B−C가 필터 순효과 |
| D. C + 조명·FX·CCTV 제한 | — | — | — | C−D가 보조 효과 |
| E. D + 활성 배관 목록 | — | — | — | D−E 및 가스 스텝 P95 |
| F. E + 반복 장식 ISM | — | — | — | E−F 및 드로 콜 변화 |

단위는 ms이며 빈칸은 미측정이다. C에서 Draw나 GPU가 거의 줄지 않고 Game이 늘면 필터를 기본 활성화하지 않는다. B에서 조명만, 배관만 바꾼 비교군을 추가해 효과가 큰 작업을 먼저 채택한다.

## 3. 현재 맵에 층 정보 넣기

### 3.1 기존 맵에 한 번만 적용하는 에디터 작업

`Tools/Python/create_boranaga_3deck.py`는 상·하층을 `Deck_Upper`, `Deck_Lower` 폴더에 넣는다. 중층은 원래 폴더를 유지한다. 복제용 `DeckCopySource_*` 태그는 저장 전에 제거한다. 런타임에 Outliner 폴더나 임시 태그를 조회하는 설계는 피한다. 기존 생성기는 결과 파일이 있으면 재생성하지 않는다.

**권장 절차**는 생성 완료된 맵의 작업 복사본에서 별도 에디터 Python 도구로 영구 Actor Tags를 굽는 것이다.

1. 수정 전에 현재 결과물 해시를 manifest의 `target_sha256`과 비교한다. 불일치 시 이름을 기준으로 자동 수정하지 말고 변경 목록부터 검토한다. 에디터에서 대상 맵과 패키지 경로를 확인한다.
2. `EditorActorSubsystem.get_all_level_actors()` 결과를 `get_name()`으로 인덱싱한다. 화면에 표시되는 Actor Label은 중복될 수 있다.
3. 두 `pairs`의 키 집합이 같은지, 각 집합에 3,911개가 있는지, 세 집합 간 중복·누락이 없는지 검사한다. 원본과 사본의 클래스, XY, Z 차이 ±1,600cm도 확인한다.
4. 기존 게임 태그를 보존하고 아래 전용 태그만 교체한다. 태그 충돌이나 누락이 있으면 저장 전에 중단한다. 미분류 목록은 별도 출력한다.
5. 저장 후 맵을 다시 열어 태그 수, Room별 문·창문·배관, CCTV와 감지기 연결을 검증한다. 태그를 저장하면 파일 해시가 달라지므로 기존 생성기의 검증용 원본 manifest를 덮어쓰지 말고 새 검증 기록을 둔다. 패키징에 `Saved` 폴더는 필요 없어야 한다.

| manifest에서 찾는 대상 | Actor Tag | 처리 |
|---|---|---|
| 두 pairs의 공통 키 | `Deck.Middle` | 원본 구조와 설비 |
| `decks.Deck_Upper.pairs` 값 | `Deck.Upper` | 상층 사본 |
| `decks.Deck_Lower.pairs` 값 | `Deck.Lower` | 하층 사본 |
| 하늘, 전역광, 공용 샤프트, 플레이어와 장비 | `Deck.Shared` 또는 필터 제외 | 항상 표시 후보 |
| 기존 적, 드롭 아이템, 움직이는 물체 | 런타임 소속 | 위치나 소유자의 층을 따라 갱신 |

다음은 검증 후 적용할 분류 로직의 핵심이다. 이 예시는 파일을 저장하지 않는다. `m`은 manifest를 읽은 dict, `actors`는 위에서 만든 이름→액터 사전이다.

```python
up = m["decks"]["Deck_Upper"]["pairs"]
down = m["decks"]["Deck_Lower"]["pairs"]
groups = {"Deck.Middle": set(up), "Deck.Upper": set(up.values()),
          "Deck.Lower": set(down.values())}
names = set().union(*groups.values())
if (set(up) != set(down) or len(names) != 3 * 3911
        or any(len(g) != 3911 for g in groups.values())
        or not names.issubset(actors)):
    raise RuntimeError("Review deck assignments before editing")
reserved = {tag.lower() for tag in groups} | {"deck.shared"}
for tag, members in groups.items():
    for name in members:
        actor = actors[name]
        keep = [v for v in actor.get_editor_property("tags")
                if str(v).lower() not in reserved]
        actor.set_editor_property("tags", keep + [unreal.Name(tag)])
```

다음 맵 생성부터는 생성기의 `finally`에서 원래 태그 복구가 끝난 뒤, `MAP.save_map` 전에 같은 분류를 적용한다. 이미 편집한 레벨을 재생성할 필요는 없다.

### 3.2 플레이어가 속한 층 판정

- `UGasSystemSubsystem::FindRoomAt`은 등록된 Room 중 점을 포함하는 가장 작은 방을 선택하고 동률이면 경로명으로 결정한다. 현재 Pawn의 위치로 방을 얻고 해당 Room 태그를 읽는다. 가스 서브시스템의 등록 여부와 무관하게 작동하도록 별도 층 볼륨이나 위 Z 경계를 보조 수단으로 둔다.
- 기본적으로 Pawn 중심을 사용한다. 카메라 기울이기, 흔들림, 앉기로 층이 바뀌지 않게 한다. 관전·시네마틱은 시점 대상 기준으로 전환한다.
- 시작, 빙의, 텔레포트, 저장 복원 시 즉시 판정한다. 일반 이동은 Room 변경 이벤트 또는 0.1초 간격으로 확인한다. 132개 Room을 컴포넌트마다 검색하지 않는다. 기존 방 내부에 머무르면 판정 결과를 재사용하되 겹치는 작은 방 진입은 다시 검사한다.
- Z 대체 판정에는 경계 양쪽 50cm의 완충 구간을 두고 그 안에서는 이전 층을 유지한다. 첫 판정 실패, 등록 전, 다른 맵에서는 모두 표시한다. 층간 통로에 들어가면 완충 규칙보다 두 층 표시를 우선한다.

## 4. 메인 카메라의 렌더링 필터 구현

### 4.1 책임 분리

| 수정 또는 추가할 위치 | 책임 |
|---|---|
| 신규 `Public/Objects/DeckVisibilitySubsystem.h`, `Private/Objects/DeckVisibilitySubsystem.cpp` | `UWorldSubsystem` 기반 층별 액터·컴포넌트 등록, 활성 층 변경 알림, 현재 맵 지원 여부 |
| 기존 `Public/Characters/Player/FPSPlayerController.h`, `Private/Characters/Player/FPSPlayerController.cpp` | 로컬 플레이어의 층 판정, 활성 층 집합, 숨길 ID 캐시, 뷰 필터 적용 |
| 신규 `ADeckTransitionVolume` | 계단, 승강기, 수직 통로의 출발·목적 층과 미리 표시할 범위 |
| `Private/SaveSystem/SaveGameSubsystem.cpp`의 기존 이벤트 | `ApplyLoadedGame()` 성공 후 `OnSaveGameApplied`를 구독해 소속과 효과 재계산 |
| `Private/Objects/` 아래 각 설비 클래스 | 전원, 파손, 가스 수치와 독립적인 표시 허용 상태 반영 |

경로 기준은 `Source/FPS_BoranagaJin/`이다. 싱글 플레이에서는 월드당 표시 층을 공유해도 된다. 분할 화면으로 확장할 때는 메인 뷰 필터를 컨트롤러별로 유지하고, 월드 공통 조명과 FX는 모든 로컬 뷰가 요구하는 층의 합집합으로 관리한다.

### 4.2 등록과 갱신 순서

1. 지원 맵에서만 시작한다. PIE 접두사가 붙은 월드 이름 문자열에 의존하지 말고 전용 설정 액터나 필수 층 태그 유무를 이용한다. 초기 등록 중에는 필터를 비운다.
2. 월드 시작 시 한 번만 순회하여 태그별로 액터를 나눈다. 각 액터에서 `GetComponents<UPrimitiveComponent>`로 메시 등 실제 Primitive를 찾고 등록된 컴포넌트의 `GetPrimitiveSceneId()`를 수집한다. 모든 시각 효과가 Primitive인 것은 아니다. 장식 없는 콜리전 전용 컴포넌트는 검토 후 제외한다.
3. 소유 액터와 컴포넌트는 약한 참조로 보관한다. 스폰, 파괴, 풀 대여·반납, 파손 메시 교체, Niagara 생성, 재등록 시 해당 항목만 갱신한다. 스폰 콜백 시점에 컴포넌트가 준비되지 않았으면 등록 완료 후 다시 수집한다. 월드 종료 시 타이머와 델리게이트를 해제한다.
4. 층 집합 또는 등록 정보가 바뀔 때만 숨길 ID 목록을 재구성한다. 정적 목록과 동적 목록을 분리하고, 이미 등록된 ID와 중복되는 항목은 제거한다. 매 프레임 전체 액터 검색, 이름 비교, 태그 파싱을 반복하지 않는다.
5. `BeginPlay`, `OnPossess`, `OnRep_Pawn`, `ACharacterPlayer::TeleportTo` 성공, `OnSaveGameApplied`에서 즉시 재평가한다. `OnUnPossess`와 `EndPlay`에서 이전 Pawn의 필터를 비운다. 저장할 데이터는 게임 상태이며 렌더링 ID와 캐시는 재생성한다.

### 4.3 UE 5.7 연결 예시

로컬 엔진의 `Engine/Source/Runtime/Engine/Private/LocalPlayer.cpp`는 뷰를 만들면서 `BuildHiddenComponentList`를 호출한다. `PlayerController.cpp`는 기존 숨김 목록을 처리한 뒤 `UpdateHiddenComponents`를 호출한다. 이 지점에서 현재 뷰에만 ID를 더하면 캐릭터·무기의 기존 숨김 규칙도 유지된다.

아래는 컨트롤러에 추가할 **연결 예시**다. 캐시를 채우는 등록·판정 코드는 위 절차대로 별도 구현해야 한다. 헤더에서 `PrimitiveComponentId.h`를 사용한다면 생성 헤더보다 앞에 포함한다.

```cpp
// FPSPlayerController.h - AFPSPlayerController 내부
protected:
    virtual void UpdateHiddenComponents(
        const FVector& ViewLocation,
        TSet<FPrimitiveComponentId>& HiddenComponents) override;

private:
    TArray<FPrimitiveComponentId> HiddenDeckIds;
    bool bDeckFilterReady = false;
```

```cpp
// FPSPlayerController.cpp
void AFPSPlayerController::UpdateHiddenComponents(
    const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    if (!IsLocalController() || !bDeckFilterReady || HiddenDeckIds.IsEmpty())
    {
        return;
    }

    // Preserve other systems' hidden primitives.
    HiddenComponents.Reserve(HiddenComponents.Num() + HiddenDeckIds.Num());
    for (const FPrimitiveComponentId Id : HiddenDeckIds)
    {
        HiddenComponents.Add(Id);
    }
}
```

**이 방식의 비용도 측정한다.** ID를 미리 모아도 뷰 생성 때마다 수천 건의 해시 삽입이 남는다. Unreal Insights에서 `BuildHiddenComponentList` 아래에 `TRACE_CPUPROFILER_EVENT_SCOPE(Deck_ApplyHiddenIds)`를 추가해 측정한다. 비용이 크면 순수 장식만 ISM으로 묶거나 아래의 전환 시 갱신 방식과 비교한다.

### 4.4 대안과 선택 조건

| 방식 | 적합한 경우 | 주의점 |
|---|---|---|
| 뷰별 숨김 ID | 첫 A/B 실험, 원격 CCTV, 여러 시점 | 매 뷰 ID 삽입 비용. 광원과 다른 패스는 독립 확인 |
| 층 전환 시 장식 컴포넌트 `SetHiddenInGame` | 싱글 플레이, 다른 카메라에서도 보일 필요 없는 정적 장식 | 초기 숨김 상태를 보존한다. 전환 시 대량 렌더 상태 변경과 히치를 확인 |
| 프레젠테이션 전용 서브레벨 | 큰 장식 그룹의 렌더 등록 해제나 메모리 회수가 필요할 때 | 표시 전환 시 컴포넌트 재등록, 로딩 시간, 참조 관리 비용 |
| 전체 층 스트리밍 | 멀리 있는 층의 시뮬레이션을 데이터로 대체할 수 있을 때 | 저장, AI, 물리, 방 그래프의 생명주기를 먼저 재설계 |

`SetActorHiddenInGame(false)`나 `SetVisibility(true, true)`를 수천 개 액터에 일괄 호출하면 파손 전후 메시, 원래 꺼진 조명, 잠시 숨긴 아이템이 잘못 보일 수 있다. `ADestructibleObject`도 복구 과정에서 자체 가시성을 바꾼다. 모든 액터의 Tick과 Collision을 일괄 중단하면 총알, 창문 흡인, AI 이동과 화재가 달라진다. 타이머와 서브시스템은 액터 Tick을 꺼도 따로 동작한다.

## 5. 층 전환과 예외 처리

```mermaid
flowchart TD
    A["시작 또는 로드"] --> B{"소속 층 확인"}
    B -->|실패| C["전체 표시 후 재시도"]
    C --> B
    B -->|성공| D["현재 층과 공용 표시"]
    D --> E{"다른 층이 보이는 구간"}
    E -->|진입| F["연결된 두 층 표시"]
    F --> G{"통로를 완전히 벗어남"}
    G -->|도착 또는 후퇴| D
    G -->|통로 내부| F
    E -->|일반 이동| D
```

- **현재의 독립 층**에서는 `Middle → Upper` 텔레포트 직후 목적 층을 먼저 표시한다. 원래 층은 새 목록이 준비되는 즉시 제외한다. 맵 전환이나 강제 이동 후 판정 실패 시 검은 화면보다 전체 표시를 우선한다.
- **계단·엘리베이터**는 문을 열기 전에 목적 층을 준비한다. 진입 트리거의 최소 선행 거리는 `최대 이동속도 × 준비 시간 P95 + 여유 거리`로 잡는다. 예를 들어 600cm/s, 0.3초에 100cm를 더하면 280cm다. 통로 볼륨이 겹치면 요청자별 참조 수를 관리한다.
- **창문·수직 샤프트·뚫린 바닥**을 통해 다른 층이 보이면 인접 층 전체 또는 보이는 구역을 추가한다. 전투 중 보이지 않는 적에게 피격되거나 빈 공간에 총알이 막히면 해당 시야 구간을 예외로 정의한다.
- **CCTV**는 플레이어 층에서 모니터가 보이는지와 대상 카메라가 어느 층을 촬영하는지를 각각 판정한다. 원격 카메라가 실제 갱신되는 동안만 해당 층의 조명·FX를 추가 요청한다. 메인 뷰에는 원격 층을 추가하지 않는다. SceneCapture의 숨김 목록은 별도로 관리하고 모니터 자체를 제외하는 기존 설정을 보존한다.
- **사운드**는 렌더링과 분리한다. 다른 층의 경보, 폭발, 발소리는 공포 연출과 AI 청각 단서다. 거리 감쇠와 차폐를 사용하고 소리 이벤트 자체는 유지한다.

## 6. GPU와 렌더 스레드 비용 줄이기

### 6.1 조명과 그림자

`Config/DefaultEngine.ini`에 `r.DynamicGlobalIlluminationMethod=1`, `r.ReflectionMethod=1`, `r.Shadow.Virtual.Enable=1`, `r.RayTracing=True`가 있다. 실제 사용 경로는 GPU, RHI, 품질 설정과 런타임 상태로 확인한다. 555개 조명 계열 액터 전부가 매 프레임 동적 그림자를 생성한다고 가정하지 않는다.

1. `stat gpu`와 GPU Visualizer에서 광원, Shadow Depths, Lumen 관련 패스를 비교한다. 뷰포트의 Light Complexity와 Virtual Shadow Map 캐시 시각화로 복도에서 겹치는 광원과 잦은 무효화를 찾는다.
2. `ADestructibleLight::CanProduceLight()`는 스위치, 외부 전원, 파손을 검사한다. 이 논리를 유지하고 `SetLightOutputEnabled`의 최종 출력에만 표시 허용 조건을 더한다. `bOutput = bEnabled && CanProduceLight() && bDeckLightRequested` 형태다. 깜빡임과 전원 콜백도 같은 출력을 통과시킨다. 재진입 시 최신 스위치·전원·파손·점멸 상태로 재평가한다.
3. `ASiren`도 광원만 분리한다. 경보 요청, 문 닫기 타이머, 오디오는 유지한다. 손전등과 무기 장착광은 층 필터에서 제외한다. `UEnemyLightSourceSubsystem::GetActivePlayerSpotLights`가 `IsVisible()`과 밝기를 확인하므로 플레이어 광원을 끄면 적의 탐지가 달라진다.
4. 장식 LED는 복도 한 구간에서만 Cast Shadows를 꺼 비교한다. 벽 너머로 빛이 새면 반경부터 좁히거나 차폐에 필요한 그림자를 유지한다. 플레이어 근처의 주광과 적 실루엣 연출용 광원을 우선 보존한다. 변경은 BP 공통 기본값 전체에 적용하기 전에 개별 인스턴스로 검증한다.
5. 표시되지 않는 메시가 계속 그림자를 만드는지 Cast Hidden Shadow, 간접광, 반사, 레이 트레이싱 장면에서 확인한다. 전환 시 밝기 변화와 반사 잔상이 생기면 출입구 주변 조명을 공용으로 두거나 미리 활성화한다.

### 6.2 Niagara, 모니터, 홀로그램

| 코드 위치 | 현재 동작 | 적용 제안 |
|---|---|---|
| `ARoom::FinishGasStep / UpdateVisuals` | 농도에 따라 RoomFog 및 후처리를 조정하고 노출을 계산 | 비표시 층은 안개를 비활성화하고 로컬 후처리 가중치를 0으로 둔다. 복귀 시 최신 농도로 갱신한다. `UpdateExposure`는 유지한다. |
| `AGasPipe::RebuildEffects / Simulate` | 분출 효과, 사운드, 구멍 머티리얼, 피해 처리 | 시각 효과와 오디오 수명 분리. 숨긴 층은 Jet 생성·위치 갱신만 줄이고 누출·피해는 유지한다. 재표시 시 현재 구멍으로 복원한다. |
| `ACCTVMonitor::NeedsRefresh / IsBeingWatched` | 최근 렌더링 여부, 거리, 신호와 밝기 확인 | 모니터 층이 제외되면 갱신 후보에서 뺀다. 복귀 시 한 번 갱신을 요청하고 기존 스케줄러의 제한을 따른다. |
| `AScanHologram::RefreshPlayerTracking / Tick` | 추적 필요 시 Tick에서 플레이어 점 갱신 | 기존 추적 조건에 표시 여부를 추가한다. 재진입 시 투영과 현재 플레이어 점을 즉시 다시 계산한다. 감지 이벤트는 계속 수신한다. |

CCTV는 이미 `bCaptureEveryFrame=false`이며 `UCCTVMonitorSchedulerSubsystem::Tick`이 한 번에 모니터 하나를 선택한다. 카메라 36개가 매 프레임 촬영된다는 전제로 설계를 바꾸지 않는다. C++ 기본값은 최대 해상도 1,920, 초당 15회, 최대 시청 거리 3,000cm다. 실제 BP 값을 확인하고 작은 모니터만 960 / 8회로 낮춰 가독성과 GPU 시간을 비교한다. 층간 간격이 1,600cm이므로 거리 검사만으로 같은 층을 구분할 수 없다.

## 7. 게임 스레드와 주기적 끊김

### 7.1 가장 먼저 계측할 CPU 후보 — 가스 배관

`Private/Objects/Gas/GasPipe.cpp`의 `BeginPlay`가 배관을 등록한다. `UGasSystemSubsystem::Tick`은 클라이언트 전용 월드를 제외하고 0.2초 고정 스텝으로 `Pipes.Array()`와 `Rooms.Array()` 스냅샷을 만든다. 3,543개가 전부 등록된 정상 속도라면 **초당 약 17,715회의 배관 방문**이다. 구멍이 없으면 `Simulate` 초반에 반환하므로 이 수가 충돌 검사 횟수는 아니다. 프레임 지연 시 한 프레임에 여러 스텝을 처리할 수도 있다.

**권장 변경 순서**

1. `GasSystemSubsystem.h/.cpp`에 전체 등록 목록과 별도로 `TSet<TWeakObjectPtr<AGasPipe>> ActivePipes`를 만든다. 먼저 구멍이 하나라도 있는 배관만 포함한다. 공급이 꺼져도 현재 코드는 밸브 검사 전에 구멍 머티리얼을 갱신하므로 처음부터 공급 여부로 제거하지 않는다.
2. `AGasPipe`에서 구멍 추가·삭제, 파괴, 복구, 초기 등록, `OnAfterLoad`, 공급 변경 시 소속을 다시 계산한다. 공통 지점인 `RebuildEffects()`를 활용한다면 전용 서버와 컴포넌트 준비 상태에 따른 조기 반환 **이전**에 등록 로직을 둔다. `EndPlay` 및 서브시스템 종료 시 두 목록을 모두 정리한다.
3. 기존 `Pipes.Array()`를 `ActivePipes.Array()`로 바꾼다. 피해 콜백에서 액터가 제거될 수 있으므로 스냅샷과 유효성 검사는 유지한다. 스텝 중 생긴 누출의 첫 처리 시점도 테스트한다.
4. `UpdateHoleMaterial()`은 최대 32개 구멍의 월드 좌표를 MID에 전달한다. 정지 배관은 구멍, 반경, 머티리얼, 파손 상태, 컴포넌트 Transform이 변경됐을 때만 다시 쓴다. 이 변경을 검증한 뒤에만 밸브가 닫힌 배관까지 활성 목록에서 제외한다.
5. Unreal Insights에 스냅샷 생성, 배관 시뮬레이션, 방 적분, 전파, 피해 처리 구간을 각각 기록한다. 누출 0개, 1개, 여러 방 동시 누출에서 비교한다. 누출 1개인 경우 활성 목록이 1개여도 다른 층에서 발생한 누출은 계속 처리해야 한다.

예를 들어 구멍이 있는 배관이 10개라면 고정 스텝 순회는 초당 약 50회가 된다. 이 수치는 **방문 횟수 계산**이며 프레임 시간 개선율은 실측해야 한다.

### 7.2 Room, 산소, AI, 화재

- **Room 처리 순서 유지** — `IntegrateGas → PropagateBetweenRooms → FinishGasStep`을 유지한다. `RoomPropagation.cpp`는 인접 관계를 캐시하며 수동 연결과 공유 문도 처리한다. 비활성 층을 그래프에서 삭제하면 다른 층으로 이어지는 통로나 문을 통한 전파가 달라진다. `IntegrateGas`와 `FinishGasStep`은 이미 가스가 없는 경우 일부 작업을 생략한다.
- **산소와 비상 대응** — `ARoom::Tick`은 상위 `AOxygenVolume::Tick`과 경보 상태 전환을 실행한다. `Windows` 순회 비용이 크면 창문 파손·수리 이벤트에서 누출 계수를 캐시한다. 감압, 흡인, 저산소 피해 중에는 기존 시간 간격을 유지한다. 정상 방의 휴면은 플레이어 진입 외에도 원격 파손, 가스 유입, 타이머, 로드로 깨어나야 한다.
- **Room 검색** — `FindRoomAt`과 `GetOpticalDepth`는 등록된 방을 순회한다. 비용이 확인되면 층별 또는 공간별 후보 목록을 둔다. 경계를 통과하는 시선은 선분과 겹치는 모든 층을 검사하고 기존의 최소 부피 및 이름 정렬 규칙을 보존한다. 적을 화면에서 숨겨도 청각, 기억, 추적 상태는 유지한다.
- **화재** — `UFireAreaComponent`는 컴포넌트 Tick 대신 타이머로 피해를 처리한다. 비표시 층의 불꽃과 연기만 제한하고 연소 시간, 피해, 연쇄 폭발은 유지한다. 생성된 별도 이펙트 액터와 풀에서 가져온 객체에도 층 정보를 전달한다.
- **PIE 전용 점검** — `ACharacterPlayer::UpdateDurabilityDebug`는 활성 시 0.5초마다 파괴 가능 액터 목록을 다시 만들고 매 프레임 표시 대상을 순회한다. 기본은 꺼져 있다. 대규모 맵 성능 비교 중에는 비활성 상태인지 확인한다.

## 8. 배치와 메모리 최적화

### 8.1 반복 장식부터 ISM 적용

1. 별도 테스트 맵에서 한 방의 바닥 패널, 벽 몰딩, 천장 장식처럼 독립적인 상태가 없는 `StaticMeshActor`만 고른다. 메시, 머티리얼 오버라이드, 이동성, 콜리전 프로필, 그림자 설정이 같은 항목으로 나눈다.
2. UE 에디터의 Merge Actors 도구에서 Batch 방식 또는 에디터 Python으로 방별 ISM을 만든다. 원본 월드 Transform을 보존하고 해당 층 태그를 ISM 소유 액터에 복사한다. 세 층을 하나의 컴포넌트에 섞으면 층별 숨김이 불가능해진다.
3. 테스트 복사본에서 원본과 인스턴스가 동시에 렌더링·충돌하지 않게 한다. 드로 콜과 Draw 시간, 문 앞 가림, 탄흔·발소리용 물리 머티리얼, AI 경로를 비교한다. 비 Nanite 정적 인스턴스가 넓게 분포한 구간은 HISM도 비교한다.
4. 대형 벽·바닥은 가림에 유리하도록 구역 경계를 유지한다. Cull Distance Volume은 볼트·작은 마감재 등 장식에만 크기별 거리를 시험한다. 핵심 벽, 창문, 조작 패널, 탐지기는 제외한다. 복도 끝에서 갑자기 사라지는지 확인한다.

**보류 대상**은 GasPipe, 파괴 조명, 창문, 문, 아이템, CCTV다. 같은 메시를 쓰더라도 독립적인 피해·저장 ID와 참조가 있다. 장기적으로 배관을 인스턴스로 만들려면 피격 인스턴스 식별, 개별 액터 전환, Room 재연결, 저장·복원 설계를 먼저 마련한다.

### 8.2 상주 메모리가 문제라면 층별 서브레벨

현재 맵은 한 레벨에 층을 복제했다. Outliner 폴더만으로는 레벨 스트리밍을 제어할 수 없다. 첫 단계는 **시각 장식만** 분리하는 실험이다.

| 레벨 예시 | 배치 대상 |
|---|---|
| Persistent | 플레이어 시작점, 전역 조명, 공용 구조·충돌, Room, 문, 배관, AI, 게임플레이 설비 |
| Deck_Upper_Visual / Deck_Middle_Visual / Deck_Lower_Visual | 각 층의 독립적인 시각 장식, 게임 판정에 쓰이지 않는 소품 |

- 비 World Partition 테스트 맵에서는 Levels 창에서 층별 선택 액터로 서브레벨을 만들고 스트리밍 방식을 Blueprint로 지정한다. C++에서는 `UGameplayStatics::LoadStreamLevel`로 목적 층을 미리 로드하고 `ULevelStreaming::SetShouldBeVisible`로 표시한다. 통로를 완전히 벗어난 뒤 이전 층을 숨기고, 메모리 회수가 실제로 필요할 때만 `UnloadStreamLevel`을 요청한다.
- 바닥과 벽의 메시가 충돌도 담당하면 먼저 단순 충돌체를 Persistent에 남기거나 해당 구조 자체를 분리 대상에서 뺀다. 레벨을 숨기면 컴포넌트가 월드에서 빠질 수 있으므로 충돌과 Tick 유지가 필요한 액터는 그 레벨에 두지 않는다.
- 전체 층을 언로드하려면 Room과 배관의 직접 참조, AI 대상, 저장 ID, 중간 저장 시 언로드된 액터 상태, 타이머 경과, 내비게이션 복원을 먼저 처리한다. 하드 참조와 공통 에셋 때문에 메모리가 예상만큼 줄지 않을 수 있다. `memreport -full`로 전후를 비교한다.
- 세 층의 XY가 거의 같아 평면 거리 하나로는 분리하기 어렵다. 맵 전체를 World Partition으로 변환하기 전에 명시적인 층별 스트리밍을 우선 시험한다.

## 9. 적용 순서와 완료 기준

| 단계 | 변경 범위 | 통과 기준 |
|---|---|---|
| 0 | A·B 측정과 로그 수집 | 확장 비용이 Game, Draw, GPU 중 어디에 집중되는지 확인 |
| 1 | 태그 검증과 필터 토글 추가 | 각 층 3,911개 분류, 공용 객체 유지, 필터 해제 시 B와 같은 화면 |
| 2 | C 실험 및 전환 시험 | 필터 자체 비용을 포함한 Frame P95가 반복 오차보다 개선되고 전환 시 빈 화면 없음 |
| 3 | 측정에 따라 D 또는 E 적용 | 가스량·피해·경보·표시 상태가 기준과 일치하고 해당 구간 시간이 감소 |
| 4 | 방 하나에서 ISM 실험 후 확대 | 충돌·상호작용 유지, 제출 비용 감소 |
| 5 | 메모리 또는 전환 예산 미달 시 스트리밍 | 언로드 후 메모리와 재진입 최대 프레임이 목표 충족 |

개발 빌드용으로 `boranaga.Deck.Mode`를 새로 만들어 0은 전체 표시, 1은 메인 뷰만, 2는 조명·효과까지 적용하도록 제안한다. `boranaga.Deck.Debug`에는 현재 Room, 표시 층, 숨김 ID 수, 활성 배관 수, CCTV 캡처 수를 출력한다. 두 명령은 구현 전에는 사용할 수 없다. 모드 0으로 돌아갈 때 필터를 비우고 현재 게임 상태에서 조명과 FX를 다시 계산한다.

### 회귀 테스트

- [ ] 중층 시작, 상층과 하층으로 강제 이동, 경계 왕복, 통로에서 후퇴할 때 공용 구조와 무기가 유지된다.
- [ ] 숨겨진 층에서 문 잠금·정전·조명 파괴 후 복귀해도 파손 전 메시와 꺼진 조명이 다시 켜지지 않는다.
- [ ] 상층 배관을 파손하고 중층에서 30초 대기한다. 필터 전후 동일한 시뮬레이션 시점의 농도, 산소, 피해, 경보, 문 상태를 비교한다.
- [ ] 원격 CCTV가 다른 층을 정상 촬영하고, 숨겨진 모니터가 캡처 예산을 점유하지 않는지 확인한다.
- [ ] 가스 분출·화재 중 저장하고 다른 층에서 복원한다. 첫 화면, 안개, 점멸, 홀로그램 플레이어 점, 파편과 풀 객체의 소속을 확인한다.
- [ ] 동일 구간에서 AI 시야·청각·손전등 인식과 총알 충돌이 유지된다. 상하층 경로 문제는 기존 NavMesh 범위와 분리해 검사한다.
- [ ] 패키징한 Development 빌드에서도 폴더와 manifest 없이 동작하고, 원본 1층 및 메인 메뉴에서는 필터가 적용되지 않는다.

## 10. 코드와 참고 자료

**프로젝트 근거** — 경로는 프로젝트 루트 기준이다. `Saved`의 생성 기록은 로컬 검증용으로만 사용했다.

- [생성기](../Tools/Python/create_boranaga_3deck.py) · [렌더러 설정](../Config/DefaultEngine.ini) · [플레이어 컨트롤러](../Source/FPS_BoranagaJin/Private/Characters/Player/FPSPlayerController.cpp) · [세이브 복원](../Source/FPS_BoranagaJin/Private/SaveSystem/SaveGameSubsystem.cpp)
- [가스 서브시스템](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasSystemSubsystem.cpp) · [가스 배관](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasPipe.cpp) · [Room](../Source/FPS_BoranagaJin/Private/Objects/Room.cpp) · [방 간 전파](../Source/FPS_BoranagaJin/Private/Objects/RoomPropagation.cpp) · [산소](../Source/FPS_BoranagaJin/Private/Objects/Atmosphere/OxygenVolume.cpp)
- [조명](../Source/FPS_BoranagaJin/Private/Objects/DestructibleLight.cpp) · [CCTV 스케줄러](../Source/FPS_BoranagaJin/Private/Objects/CCTVMonitorSchedulerSubsystem.cpp) · [CCTV 모니터](../Source/FPS_BoranagaJin/Private/Objects/CCTVMonitor.cpp) · [홀로그램](../Source/FPS_BoranagaJin/Private/Objects/ScanHologram.cpp)

**Epic Games 참고 문서** — 버전 선택 시 프로젝트의 5.7 기준으로 확인한다. 뷰 필터 함수 시그니처와 호출 순서는 설치된 UE 5.7 엔진 소스에서 확인했다.

- [Stat 명령어](https://dev.epicgames.com/documentation/unreal-engine/stat-commands-in-unreal-engine) · [비저빌리티와 오클루전 컬링](https://dev.epicgames.com/documentation/ko-kr/unreal-engine/visibility-and-occlusion-culling-reference-in-unreal-engine)
- [Virtual Shadow Maps](https://dev.epicgames.com/documentation/unreal-engine/virtual-shadow-maps-in-unreal-engine) · [Instanced Static Mesh](https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-static-mesh-component-in-unreal-engine) · [Level Streaming](https://dev.epicgames.com/documentation/en-us/unreal-engine/level-streaming-overview-in-unreal-engine)
