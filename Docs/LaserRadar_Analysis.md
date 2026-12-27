# LaserRadar 시스템 분석 및 사용 가이드

- 프로젝트: FPS_BoranagaJin / Unreal Engine 5.7
- 분석일: 2026-12-21
- 대상 클래스: `ALaserRadar` (프로젝트 내 실제 명칭은 LaserRader가 아닌 LaserRadar)
- 분석 범위: 현재 작업 트리의 C++ 소스, Material 생성 Python 스크립트, 관련 설정 및 애셋 존재 여부.
- 이 문서의 기본값은 네이티브 C++ 선언과 생성자 기준이다. Blueprint Class Defaults와 레벨 인스턴스의 오버라이드는 다를 수 있다. Blueprint 내부 그래프, 실제 Material 그래프, 레벨 배치값 및 PIE 동작은 직접 실행하여 확인하지 않았다.

## 1. 시스템 개요

`ALaserRadar`는 우주선의 복도, 중요 시설, 출입구 등을 감시하기 위한 파괴 가능한 레이저 탐지 장치이다. 특정 모양으로 배치된 여러 개의 광선을 공간에 투사하고, 광선과 플레이어의 Capsule 사이의 거리를 계산하여 탐지한다. 탐지 이후에는 조준 방향을 플레이어에게 맞추고 경보를 활성화한다.

| 상태 | 레이저 | 조준 방식 | Siren 요청 |
| --- | --- | --- | --- |
| 비활성화 | 표시하지 않음 | 스캔 중단 | 해제 |
| 탐색(Scan) | 파란색 | 고정, 반복 또는 왕복 | 없음 |
| 탐지 및 추적(Focus) | 빨간색 | 플레이어 Capsule 중심을 추적 | 활성화 |
| 일시적 시야 상실 | 빨간색 | 마지막으로 보았던 조준 방향 유지 | 유예 시간 동안 유지 |
| 탐색 복귀 | 파란색 | 중단했던 스캔 방향으로 복귀 | 해제 |
| 파괴 | 표시하지 않음 | Tick 중단 | 해제 |

> **핵심:** 이 시스템은 물리적으로 이동하는 레이저 Projectile을 생성하거나 하나의 넓은 Overlap Volume을 사용하는 구조가 아니다. 여러 Line Trace로 환경과 만나는 선분을 계산하고, 그 선분과 플레이어 Capsule의 기하학적 교차 여부를 탐지에 사용한다. 렌더링은 이 결과에 맞추어 별도의 메시 인스턴스들을 배치한다.

### 1.1 관련 파일

| 파일 | 역할 |
| --- | --- |
| [LaserRadar.h](../Source/FPS_BoranagaJin/Public/Objects/LaserRadar.h) | 패턴/이동 Enum, 파라미터, 컴포넌트, 공개 API, 이벤트, 런타임 데이터 |
| [LaserRadar.cpp](../Source/FPS_BoranagaJin/Private/Objects/LaserRadar.cpp) | 패턴 생성, 조준, 환경 Trace, Capsule 탐지, 추적, 경보, 레이저 렌더링 |
| [DestructibleObject.h](../Source/FPS_BoranagaJin/Public/Objects/DestructibleObject.h), [DestructibleObject.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleObject.cpp) | 상속 기반 내구도, 파괴/복원, 저장 인터페이스 |
| [CharacterPlayer.h](../Source/FPS_BoranagaJin/Public/Characters/Player/CharacterPlayer.h), [CharacterPlayer.cpp](../Source/FPS_BoranagaJin/Private/Characters/Player/CharacterPlayer.cpp) | 탐지 대상과 Capsule, 사망 여부 |
| [Siren.h](../Source/FPS_BoranagaJin/Public/Objects/Siren.h), [Siren.cpp](../Source/FPS_BoranagaJin/Private/Objects/Siren.cpp) | 경보 요청 병합, 경광등, 회전, 사운드 |
| [Room.cpp](../Source/FPS_BoranagaJin/Private/Objects/Room.cpp), [SirenTriggerVolume.cpp](../Source/FPS_BoranagaJin/Private/Objects/SirenTriggerVolume.cpp) | 동일 Siren에 독립적인 경보 요청을 보내는 다른 시스템 |
| [ScanHologram.cpp](../Source/FPS_BoranagaJin/Private/Objects/ScanHologram.cpp) | LaserRadar Material Instance 애셋을 재사용하는 홀로그램 (탐지 로직 자체는 별도) |
| [SaveGameSubsystem.cpp](../Source/FPS_BoranagaJin/Private/SaveSystem/SaveGameSubsystem.cpp), [SaveGameArchive.h](../Source/FPS_BoranagaJin/Public/SaveSystem/SaveGameArchive.h) | SaveGame 프로퍼티 직렬화 및 로드 후 훅 호출 |
| [DefaultEngine.ini](../Config/DefaultEngine.ini) | Collision Channel과 Profile |
| [CreateLaserRadarMaterial.py](../Tools/Python/CreateLaserRadarMaterial.py) | 에디터에서 발광 Material 생성 |
| `/Game/BORANAGA/Objects/Radar/BP_LaserRadar` | 레이저 탐지 장치 Blueprint 애셋 |
| `/Game/Radar/Materials/M_LaserRadar` | 발광용 Material 애셋 |
| `/Game/Radar/Materials/MI_LaserRadar_Blue`, `MI_LaserRadar_Red` | 색상별 Material Instance 애셋 |

### 1.2 클래스 및 컴포넌트 구조

```mermaid
classDiagram
    AActor <|-- ADestructibleObject
    ADestructibleObject <|-- ALaserRadar
    ADestructibleObject <|-- ASiren
    ALaserRadar --> ACharacterPlayer : FocusedPlayer
    ALaserRadar --> ASiren : TargetSirens / SetTriggerActive
    ALaserRadar *-- FLaserRadarStroke : CustomStrokes
    ALaserRadar *-- UInstancedStaticMeshComponent : Beam / Surface
    ALaserRadar *-- UMaterialInstanceDynamic : LaserMID
```

```text
ALaserRadar
└─ SceneRoot                 (부모 클래스)
   ├─ IntactMesh             (정상 상태의 장비 외형)
   │  └─ AimBase             (레이저의 기준 위치 및 설치 방향)
   │     └─ LaserPivot       (런타임 스캔·추적 회전)
   ├─ BrokenMesh             (파괴된 Static Mesh)
   ├─ FracturedMesh          (Chaos 파괴용 Geometry Collection)
   ├─ BeamInstances          (Cylinder 인스턴스)
   └─ SurfaceInstances       (납작한 Sphere 인스턴스)
```

- `AimBase`: `IntactMesh`를 부모로 둔다. 설치 방향을 정의하며 전방은 로컬 +X이다. 생성자 기본 상대 위치는 (0, 0, -10 cm), 상대 회전은 Pitch -60°, Yaw 0°, Roll 0°이다.
- `LaserPivot`: AimBase의 자식으로, 계산된 Yaw/Pitch가 매 갱신마다 상대 회전으로 적용된다. 실제 Trace의 원점과 방향이 여기서 결정된다. 몸체인 IntactMesh를 직접 회전시키지 않는다.
- `BeamInstances`: `/Engine/BasicShapes/Cylinder`를 사용하여 각 광선의 길이와 두께를 표현한다.
- `SurfaceInstances`: `/Engine/BasicShapes/Sphere`를 얇게 압축하여 표면에 찍히는 발광점을 표현한다.
- 두 ISM 컴포넌트는 Movable, Absolute Location/Rotation/Scale, NoCollision, Overlap 비활성화, Navigation 영향 없음, Shadow 비활성화로 설정된다. World-space Transform으로 배치하고 본체의 비균일 스케일을 상속하지 않도록 한다.
- `FRayResult`: 광선 하나의 최종 끝점(`End`), 표면 법선(`Normal`), 충돌 여부(`bHit`)를 저장한다.
- `LaserMID`: Beam과 Surface에 공유하는 런타임 Material Instance Dynamic이다.

## 2. 초기화 및 전체 동작 순서

### 2.1 라이프사이클

| 함수 | 수행 내용 |
| --- | --- |
| 생성자 | 컴포넌트 생성. Tick 허용, 최초 Tick은 꺼짐, Tick Group은 `TG_PostPhysics` |
| `BeginPlay()` | 부모 초기화 → 패턴 생성 → Material 준비 → 런타임 초기화 → 권한 및 활성 여부로 Tick 설정 |
| `Tick(DeltaSeconds)` | 실행 가능 여부 확인 및 시간 누적 후 `UpdateRadar(Dt)` 실행 |
| `ResetRuntime(bResetScan)` | 추적 해제, Siren 요청 반환, 누적 시간/유예 초기화, 필요 시 스캔 위상 초기화, 시각화 숨김, RayResults 초기화 |
| `RefreshRadarConfiguration()` | 패턴·Material 재구성 후 스캔/추적 초기화 |
| `BreakObject()` | 부모 파괴 처리, 실제 파괴되면 Tick 중단 및 런타임 초기화 |
| `RestoreDestructibleObject()` | 부모 복구 처리, 스캔 위상부터 다시 시작; 활성 설정이면 Tick 재개 |
| `OnAfterLoad()` | 부모의 저장 상태 복원 후 런타임 재구성(스캔 위상 유지 가능) |
| `EndPlay()` | Tick 정지, 이벤트 통지 없이 추적/경보 해제, 시각화 숨김 |

### 2.2 UpdateRadar() 흐름

```mermaid
flowchart TD
    A["Tick: UpdateInterval 충족"] --> B["GatherPlayers: 유효 플레이어 및 환경 Query 구성"]
    B --> C{"현재 Focus 중?"}
    C -- 아니오 --> E["UpdateScanAim"]
    C -- 예 --> D["거리 / 기계적 각도 / 생존 여부 / LOS 확인"]
    D --> F{"추적 유지?"}
    F -- 예 --> G["가시 대상 방향으로 StepAim 또는 마지막 방향 유지"]
    F -- 아니오 --> H["SetFocus nullptr: 경보 해제"]
    H --> E
    E --> I["ApplyAim → TracePattern"]
    G --> I
    I --> J{"Focus가 없는가?"}
    J -- 예 --> K["FindDetectedPlayer: Ray-Capsule 거리 및 최종 LOS"]
    K --> L{"새 플레이어 탐지?"}
    L -- 예 --> M["SetFocus: 빨간색 / Siren / 이벤트"]
    M --> N["옵션 사용 시 중심 광선 포함하여 재Trace"]
    L -- 아니오 --> P["UpdateVisuals"]
    J -- 아니오 --> O["SyncSirenRequests"]
    N --> O
    O --> P
```

실제 코드에는 이벤트 호출 직후 비활성화·파괴·종료 여부를 재검사하는 부분도 존재한다. `SetFocus()`는 상태를 먼저 변경하고 마지막에 `OnFocusChanged.Broadcast()`를 호출한다.

`UpdateInterval`은 Actor Tick Interval을 변경하는 값이 아니라 자체 누적 시간 방식이다.

```cpp
UpdateAccumulator += DeltaSeconds;
if (UpdateAccumulator < Interval) { return; }
const float Dt = UpdateAccumulator;
UpdateAccumulator = 0.f;
UpdateRadar(Dt);
```

- 0이면 매 프레임 갱신한다.
- 양수라면 해당 시간 이상 누적되었을 때 한 번 실행한다. 프레임 단위로 양자화되므로 정확한 고정 주기 타이머는 아니다.
- 지연된 프레임 이후 여러 번 보충 실행하지 않는다. 스캔 각도 및 추적은 누적된 Dt를 반영하지만 중간 시점의 광선 교차는 검사하지 않는다.
- 검사 로직과 시각화가 함께 갱신되므로 너무 긴 주기는 레이저가 끊겨 움직이는 것처럼 보이거나 빠른 플레이어를 놓칠 수 있다.

## 3. 레이저 패턴 생성 원리

### 3.1 정규화된 투영 평면

`BuildPattern()`은 각 방향을 직접 지정하는 대신 광원이 바라보는 가상의 2D 평면에 좌표 (u, v)를 정의한다.

```text
                        v = +1 (상단)
                    (-1,+1)     (+1,+1)
                         ┌─────────┐
                         │    +    │
    u = -1 (왼쪽)        │    •    │        u = +1 (오른쪽)
                         │         │
                         └─────────┘
                    (-1,-1)     (+1,-1)
                        v = -1 (하단)

    중앙 (u,v)=(0,0) → LaserPivot의 로컬 +X 방향
    u → 로컬 Y, v → 로컬 Z
```

여기서 u, v는 실제 거리(cm)나 각도(deg)가 아니라 -1~1 범위의 무차원 좌표이다. `FLaserRadarStroke`는 이 평면 위의 시작점과 끝점을 저장하는 구조체다.

### 3.2 지원 패턴 10종

아래 모양은 정면의 이상적인 투영 평면을 개념적으로 나타낸 것이다. 실제 장면에서는 Ray가 각각 첫 충돌점에서 멈추기 때문에 표면의 각도나 단차에 따라 찌그러지거나 끊긴 형태가 된다.

| Pattern | 형태 | 생성 방식 |
| --- | --- | --- |
| `SingleBeam` | • | 중앙점 1개 |
| `HorizontalLine` | ─ | (-1,0) → (1,0) Stroke |
| `VerticalLine` | │ | (0,-1) → (0,1) Stroke |
| `Cross` | + | 수평 및 수직 Stroke |
| `Grid` | 격자 | 가로·세로 각각 `GridLinesPerAxis`개의 Stroke |
| `Circle` | ○ | 원 둘레의 점들 |
| `FilledCircle` | ● | 원 내부를 가로지르는 수평 행 |
| `Rectangle` | □ | 네 모서리를 잇는 4개 Stroke |
| `FilledRectangle` | ■ | 사각형 내부를 채우는 수평 행 |
| `Custom` | 사용자 정의 | `CustomPoints`, `CustomStrokes` |

예를 들어 HorizontalLine은 다음 선분을 n개 좌표로 나눈다.

```text
A=(-1,0)       B=(1,0)
●──●──●──●──●──●
0               1  (보간계수 t)
```

샘플 개수가 n일 때, 각 샘플 좌표는 다음과 같다.

$$
t_j = \frac{j}{n-1},\qquad
p_j = (1-t_j)A+t_jB,\quad j=0,\ldots,n-1
$$

샘플이 1개만 할당되면 t=0.5(중점)를 사용한다.

원의 둘레는 각도를 균일하게 나누어 계산한다.

$$
\theta_i = \frac{2\pi i}{n},\qquad
(u_i,v_i)=(\cos\theta_i,\sin\theta_i)
$$

Circle의 원래 점 개수는 `min(Budget, max(12, SamplesPerStroke * 2))`이다. FilledCircle은 각 행 v에서 원 방정식으로 좌우 끝점을 구한다.

$$
u^2+v^2=1\quad\Longrightarrow\quad
u_{\mathrm{left}}=-\sqrt{1-v^2},\ 
u_{\mathrm{right}}=\sqrt{1-v^2}
$$

FilledRectangle은 각 행의 양 끝 u를 -1, +1로 고정한다. 여기서 Filled는 연속적인 면 충돌을 의미하지 않는다. 샘플 사이에는 탐지 간격이 남는다.

### 3.3 Ray Budget 배분

무제한 Trace를 방지하기 위해 `MaxRays`는 1~512로 제한된다. `bShowCenterBeamWhenFocused`가 켜져 있으면 추적용 중심 광선에 한 자리를 예약한다(패턴 Budget은 최소 1).

1. CustomPoints를 포함한 명시적인 점이 먼저 예산을 사용한다. 모두 수용할 수 없으면 배열 전체에서 일정 간격으로 선택한다.
2. 남은 예산을 Stroke들에 분배한다. Stroke를 모두 포함할 수 없으면 그 목록에서도 일정 간격으로 선택한다.
3. 선택된 각 Stroke에 가능한 한 균등하게 점을 할당한다. 단, Stroke당 `SamplesPerStroke`를 초과할 수 없다.
4. 좌표를 [-1,1]로 Clamp하고 NaN/Inf는 안전값으로 대체한다. 빈 Custom도 중앙 광선으로 대체된다.
5. 최종 방향을 `AddUnique()`로 추가하여 동일한 방향을 제거한다.

예: 기본값 `MaxRays=192`, 중심 빔 옵션 켜짐이면 패턴 예산은 191이다. HorizontalLine은 64개, Cross는 최대 128개, Circle은 최대 128개를 만든다. GridLinesPerAxis=5인 Grid는 10개 선에 총 191개 샘플(한 선에 20개, 나머지 19개)을 분배한 후 중복 방향을 제거하므로 실제 광선 수는 그보다 적을 수 있다. 교차점이 항상 중복 제거되는 것은 아니다.

`MaxRays=1`이면 탐색 시에도 한 Ray가 허용되며, Focus 중심 광선 옵션이 활성화되면 추적 시 중심만 우선 Trace한다.

### 3.4 2D 좌표에서 3D 광선 방향으로 변환

수평/수직 반각을 각각 h, vAngle이라 할 때,

$$
H=\tan(h),\qquad V=\tan(vAngle)
$$

각도는 코드 내부에서 radian으로 변환하며, 두 반각은 0~80° 제한을 적용한다.

투영 평면의 좌표와 패턴 회전 각도 r을 사용하면,

$$
y=Hu,\qquad z=Vv
$$

$$
\begin{bmatrix}y'\\z'\end{bmatrix}=
\begin{bmatrix}\cos r&-\sin r\\\sin r&\cos r\end{bmatrix}
\begin{bmatrix}y\\z\end{bmatrix}
$$

$$
\mathbf d_{local}=\frac{(1,y',z')}{\sqrt{1+y'^2+z'^2}}
$$

구현의 핵심 부분은 다음과 같다.

```cpp
const double Y = H * UV.X, Z = V * UV.Y;
PatternDirections.AddUnique(
    FVector(1.0, C*Y-S*Z, S*Y+C*Z).GetSafeNormal());
```

`PatternRotationDegrees`는 각 UV 좌표를 단순히 회전시키는 대신 반각에 따른 스케일 적용 후의 Y-Z 평면을 회전시킨다. 따라서 비대칭 반각의 패턴을 회전시키면 가로·세로 범위도 기존 기준축에 대해 달라진다. 90°를 지정하면 HorizontalLine을 VerticalLine처럼 세울 수 있다.

실제 월드에서의 최대 광선 끝점:

$$
\mathbf E_{max}=\mathbf O+Q_{pivot}\mathbf d_{local}\,R
$$

- O: LaserPivot 월드 위치
- Q: LaserPivot 월드 회전(Quaternion)
- R: LaserRange (cm)
- d: 정규화된 방향이므로 모든 광선의 최대 길이는 R로 같다.

**투영 크기 예시:** 중심 방향에 수직인 평면이 전방 거리 D에 있을 때 (패턴 회전 0°, 범위 안), 이상적 폭 W와 높이 Ht는 다음과 같다.

$$
W=2D\tan(h),\qquad H_t=2D\tan(vAngle)
$$

D=600 cm, 기본 반각 15°/10°이면 폭 약 321.5 cm, 높이 약 211.6 cm이다. Circle을 정면에서 실제 원으로 보이게 하려면 반각을 동일하게 설정하는 것이 적합하다. 사거리 R은 축 방향 평면까지의 거리 D가 아닌 각 광선의 전체 길이이므로 모서리 Ray도 평면에 도달할 수 있는지 확인해야 한다.

## 4. 스캔 이동 방식

`EvaluateScan()`은 Yaw/Pitch를 벡터처럼 사용하여 시간에 따른 목표 각도를 계산한다.

- `ScanStartAngles.X` = 시작 Yaw, `.Y` = 시작 Pitch.
- `ScanEndAngles.X/Y` = 종료 Yaw/Pitch.
- 모든 각도는 AimBase 로컬 기준이며, 월드 Euler 각도가 아니다.
- `ClampAim()`은 Yaw 제한을 [-180°,180°], Pitch 제한을 [-89°,89°] 안으로 정리한 뒤 Min/Max 순서를 정렬하여 각도를 Clamp한다.

| Motion | 동작 | 특징 |
| --- | --- | --- |
| `Fixed` | 시작 각도에 고정 | End 각도와 Hold는 사용하지 않음 |
| `Loop` | A 대기 → A에서 B로 이동 → B 대기 → 즉시 A로 복귀 | 부드럽게 B→A로 되돌아오는 모드가 아님 |
| `PingPong` | A 대기 → A→B → B 대기 → B→A → 반복 | 왕복 스캔 |

스캔 거리를 각도 벡터의 유클리드 길이 L로 두면,

$$
L=\sqrt{(Yaw_B-Yaw_A)^2+(Pitch_B-Pitch_A)^2},\quad
T_{travel}=\frac{L}{ScanSpeed}
$$

$$
T_{Loop}=T_A+T_{travel}+T_B
$$

$$
T_{PingPong}=T_A+2T_{travel}+T_B
$$

기본값: 시작(-35°,0°), 끝(35°,0°), 속도 35°/s, 시작/끝 대기 각각 0.5초. 편도 2초, Loop 3초, PingPong 5초.

```text
Yaw
 +35°                  ┌─────┐
                      /       \
                     /         \
 -35°   ─────┘                 └─────
        0   0.5      2.5  3.0  5.0   시간(s)
          A hold     B hold    반복
```

`ScanElapsed`를 주기(Cycle)로 나눈 나머지로 현재 위상을 유지한 후 선형 보간한다. 이동 거리가 거의 0이거나 ScanSpeed=0이면 Fixed와 같이 시작각으로 고정된다.

`ScanSpeed`는 두 Euler 각도 성분의 합성 이동 속도이며, Quaternion 공간에서의 정확한 일정 각속도를 보장하는 값은 아니다. Loop 역시 360° 연속 회전 전용 적분이 아니라 설정한 두 각 사이의 선형 이동 및 주기 리셋이다. 전방 360° 회전이 필요하면 Yaw 한계를 넓혀 테스트하되, 패턴 자체의 반각 및 Pitch 제한도 함께 고려해야 한다.

## 5. 환경 충돌 및 플레이어 탐지

### 5.1 환경 Trace와 플레이어 채널을 분리하는 이유

`GatherPlayers()`는 World의 PlayerController를 순회한다. Pawn이 `ACharacterPlayer`로 캐스팅되고, PlayerControlled이며 사망 상태가 아니고 Capsule이 유효할 때만 후보에 포함한다.

동시에 환경 Query에 다음을 Ignore 처리한다.

- Radar 자신 (`FCollisionQueryParams(..., this)`)
- 유효한 살아있는 플레이어 및 그 Actor에 붙어 있는 액터들(무기 등, 재귀적)
- `IgnoredOccluders` 배열에 지정한 액터

그 다음 `TracePattern()`에서 `OcclusionChannel`(기본 `ECC_Visibility`)로 환경을 검사한다. 즉, 플레이어가 레이저를 지나도 투영 표면의 마크가 플레이어 몸에 붙는 방식이 아니라 벽·바닥에 남도록 구현되어 있다.

```text
LaserPivot O ─────────────── E (벽의 ImpactPoint)
                │       ██████
             Capsule    █ 벽 █
                ▲       ██████
       Ray-Capsule 거리로 별도 탐지
```

각 Ray의 최초 Blocking Hit가 존재하면 끝점을 `Hit.ImpactPoint`로 줄이고, `Hit.ImpactNormal`을 보관한다. 충돌이 없으면 최대 사거리까지 이어진다. 시작부터 Blocking Collision에 파고들어 있거나 법선이 거의 0이면 해당 Ray의 끝점을 원점으로 설정하고 유효한 표면 충돌로 보지 않는다.

### 5.2 현재 프로젝트의 Collision 설정

`Config/DefaultEngine.ini`에는 `Player`가 `ECC_GameTraceChannel2`(Object Channel)로 등록되어 있고, CharacterPlayer의 Capsule은 `Player` Profile을 사용한다. 해당 Profile의 Visibility 응답은 Overlap이다.

| 설정 | 필요한 값 또는 의미 |
| --- | --- |
| `OcclusionChannel` | 기본 Visibility. 벽/문 등 장애물을 판정할 채널 |
| 벽/바닥/닫힌 문 | 해당 채널 Block 및 Query Collision 필요 |
| 플레이어 Capsule | 기존 Player Profile 유지. Radar는 Capsule 수치와 위치를 직접 읽음 |
| `bTraceComplex` | false: 기본적으로 단순 충돌 Query, true: 메시 복잡 충돌 사용 요청 |
| `IgnoredOccluders` | 특정 액터를 환경 Trace와 LOS 양쪽에서 제외하는 목록 |

GasJet처럼 Player Object Channel을 목표로 Trace하는 시스템과 달리 LaserRadar의 OcclusionChannel은 **플레이어가 아니라 주변 장애물에 대한 채널**이다. 따라서 기존의 Player 채널로 바꾸는 것은 기본 해결책이 아니다. 유리나 특수 문을 투과시키려면 설계에 맞는 전용 Trace Channel과 충돌 응답을 구성하는 편이 좋다. 시각적으로 투명하다는 이유만으로 자동 투과하지는 않는다.

### 5.3 Ray와 Capsule 사이 거리 계산

`FindDetectedPlayer()`는 Capsule을 단순한 구체가 아니라 두 끝점 사이의 선분에 반지름을 부여한 기하학적 모델로 다룬다.

Capsule의 중심 P, 반지름 r, 반높이 h, 위쪽 단위벡터 U에 대해,

$$
\ell=\max(0,h-r),\qquad C_0=P-\ell U,\qquad C_1=P+\ell U
$$

```text
                 /-----\
                |  C1  |   ← 반구의 중심
                |   │  |
                |   P  |   ← Capsule 중심
   O ───────────┼───┼──┼───────── E
                |   │  |   ← Capsule 중심축 선분
                |  C0  |
                 \-----/
                 ← r → (중심축에서 표면)
```

광선 선분 [O,E]와 Capsule 중심축 선분 [C0,C1]에서 서로 가장 가까운 두 점을 구한다. 수학적으로는 다음 최소화 문제이다.

$$
d_{min}=\min_{s,t\in[0,1]}\left\|
\left(O+s(E-O)\right)-\left(C_0+t(C_1-C_0)\right)
\right\|
$$

코드는 엔진의 `FMath::SegmentDistToSegmentSafe()`를 사용한다.

```cpp
FMath::SegmentDistToSegmentSafe(
    Origin, Ray.End, Point-Axis, Point+Axis, OnRay, OnCapsuleAxis);
if (FVector::DistSquared(OnRay, OnCapsuleAxis) <= MaxDistSq)
{
    bIntersects = true;
    break;
}
```

이때 MaxDistSq 및 탐지 조건은 다음과 같다.

$$
d_{min}^2\leq(r+\max(0,DetectionRadius))^2
$$

- Capsule의 크기는 `GetScaledCapsuleRadius()`, `GetScaledCapsuleHalfHeight()`를 사용한다.
- DetectionRadius는 레이저 선분에 추가한 탐지 여유 폭이다. BeamRadius와 별도 값이다.
- `DistSquared()`는 제곱근 연산을 피하면서 거리를 비교한다.
- 환경에 의해 잘린 Ray.End까지만 검사하므로 벽 뒤까지 무한 연장한 선을 검사하지 않는다.
- 원점과 거의 같은 끝점을 가진 무효 광선은 제외한다.

**예시:** Capsule 반지름이 34 cm라고 가정하고 DetectionRadius=3 cm이면 중심축과 레이저 사이 최근접 거리가 37 cm 이하일 때 기하학적 탐지 후보가 된다. 실제 프로젝트 플레이어의 반지름은 인스턴스 값에 따라 다를 수 있다.

### 5.4 최종 Line of Sight(LOS) 검사

레이저 끝이 벽 앞에 있더라도 Capsule 반지름으로 인해 벽 뒤 플레이어가 간접적으로 가까운 것으로 계산될 수 있다. 이를 보완하기 위해 광원에서 플레이어 **Capsule 중심**까지 추가로 Line Trace한다.

```text
레이저 ─────── [벽] │ (플레이어)
                  ⋯⋯⋯  Capsule의 일부는 Ray 근처일 수 있음
          중심까지 LOS가 벽에 막힘 → 탐지하지 않음
```

`HasClearSight()`는 환경 Query를 그대로 사용하고, Blocking Hit가 없을 때 true를 반환한다. 따라서 Capsule 일부만 노출되었어도 중심이 차폐되면 현재 구현은 탐지하지 않는다. 이는 오탐을 줄이는 대신 부분 노출 감지를 제한하는 설계다.

최종 신규 탐지 조건:

1. 유효한 살아있는 `ACharacterPlayer`이다.
2. Capsule 중심이 사거리 및 조준 한계 이내이다 (`GetTrackingAim`).
3. 광선들 중 하나 이상의 선분이 Capsule 탐지 반경과 교차한다.
4. 광원에서 Capsule 중심까지 환경 LOS가 열려 있다.

여러 후보가 탐지 조건을 만족하면 광원과 Capsule 중심 사이의 제곱 거리가 가장 작은 플레이어를 선택한다. 한 번 Focus되면 다른 더 가까운 플레이어가 나타나도 기존 Focus가 해제되기 전까지 새 후보를 선택하지 않는다. Enemy, 일반 Pawn, 물체는 현재 탐지 대상이 아니다.

## 6. Focus 추적 및 상태 전환

코드에는 별도의 StateMachine Enum이 없고 `bHasFocus`, `FocusedPlayer`, `bReturningToScan`, `LostSightTime`, 활성/파괴 여부로 상태를 표현한다. 아래는 이 상태들의 개념적인 전환도다.

```mermaid
stateDiagram-v2
    [*] --> Scan: 활성 상태로 초기화
    Scan --> Focus: Ray-Capsule 교차 및 LOS
    Focus --> Grace: LOS 차단
    Grace --> Focus: 유예 내 LOS 회복
    Grace --> ReturnToScan: 유예 만료
    Focus --> ReturnToScan: 사망 / 거리 초과 / 각도 한계 초과
    Grace --> ReturnToScan: 사망 / 거리 초과 / 각도 한계 초과
    ReturnToScan --> Scan: 이전 스캔 각도 도달
    ReturnToScan --> Focus: 복귀 중 다시 탐지
```

모든 동작 상태에서 비활성화, 파괴, EndPlay가 발생하면 Focus와 경보가 해제되고 시각화가 숨겨진다. 비활성화 후 재활성화는 보존된 위상에서 탐색하고, 복원/설정 새로 고침은 위상 0에서 탐색한다.

### 6.1 GetTrackingAim(): 추적 목표 각도

플레이어 Capsule 중심을 목표점으로 삼는다. 광원에서 대상으로 향하는 월드 벡터를 AimBase의 Quaternion으로 역회전하여 로컬 좌표계로 변환한다.

$$
\Delta=P-O,\qquad \Delta_{local}=Q_{base}^{-1}\Delta
$$

로컬 벡터를 (x,y,z)라 할 때 방향 각도는 개념적으로,

$$
Yaw=\operatorname{atan2}(y,x),\qquad
Pitch=\operatorname{atan2}(z,\sqrt{x^2+y^2})
$$

코드에서는 `Local.Rotation()`을 이용하여 degree 단위의 Yaw와 Pitch를 구한다.

중심이 LaserRange 밖이거나 벡터가 거의 0이거나 비정상적이거나, ClampAim 적용 전후의 목표 각도가 서로 다르면 추적 불가능하다고 반환한다. 즉 기계적 회전 제한을 넘어간 플레이어를 한계 각도로 억지로 추적하지 않는다.

### 6.2 StepAim(): 제한된 속도의 조준

현재 각도 a, 목표 b, 한 번의 최대 각도 이동량 m을 두면,

$$
\delta=b-a,\qquad m=TrackingSpeed\cdot Dt
$$

$$
a_{new}=
\begin{cases}
b & \|\delta\|\leq m\\
a+\delta\dfrac{m}{\|\delta\|} & \text{otherwise}
\end{cases}
$$

Yaw 한계가 완전한 [-180°,180°]이면 `NormalizeAxis()`로 짧은 방향을 선택한다. 제한된 회전에서는 허용 영역을 유지하면서 보간한다. 끝으로 `ApplyAim()`이 `FRotator(Pitch,Yaw,0)`을 LaserPivot의 상대 회전에 적용한다.

예를 들어 추적 속도 180°/s, Dt=0.05초라면 한 갱신에서 최대 9°(각도 벡터 기준) 이동한다.

### 6.3 Focus 유지와 해제

- 최초 탐지 시 `SetFocus(Detected)`가 즉시 실행되어 색과 경보가 변경된다.
- 이 호출이 곧바로 플레이어 방향으로 순간 회전시키는 것은 아니다. 최초 탐지 프레임에는 현재 스캔 방향이 남아 있으며 다음 갱신에서 `StepAim()`으로 본격 추적한다.
- 추적 중에는 패턴 자체가 더 이상 Capsule과 교차하지 않더라도 사거리, 각도 제한, 생존 및 LOS가 유지되면 Focus를 유지한다.
- `bShowCenterBeamWhenFocused`가 켜져 있으면 패턴 중앙(+X) Ray를 우선적으로 추가한다. 실제 플레이어 중심과 정확히 일치하는지는 추적 보간의 진행 상태에 달려 있다.
- 사망, 유효하지 않은 참조, 거리/각도 제한 초과 즉시 해제(다음 Radar 갱신 시점 기준).
- LOS만 실패하면 `LostSightTime += Dt`. 기본 0.15초 이상 누적하면 해제한다. 유예 중에는 마지막 조준 방향을 유지하며 가려진 플레이어의 위치에 맞추어 조준하지 않는다.
- LOS가 회복되면 LostSightTime을 0으로 재설정한다.
- Focus 중에는 ScanElapsed를 진행시키지 않는다. 해제 후 `bReturningToScan`이 true가 되어 기존 위상에 해당하는 각도로 `max(1, ScanSpeed)`의 속도로 복귀하며, 복귀 중에도 탐지할 수 있다.

## 7. 레이저 시각화 구현 원리

### 7.1 Ray 계산과 그래픽 구현의 분리

`TracePattern()`이 끝점과 표면 법선을 결정하면 `UpdateVisuals()`는 이를 기반으로 Cylinder와 Sphere의 Transform 배열을 생성한다. 즉, **Material 자체가 광선을 추적하지 않는다.** Niagara Effect, Decal, SpotLight 또는 실제 레이저 시뮬레이션이 아닌 발광 Static Mesh 방식이다.

```text
광원 O             Cylinder Beam       첫 Blocking Hit E
    ● ══════════════════════════════════ ●│ 벽
                      ↑                  ↑│
                 BeamInstances      SurfaceInstances
                                        얇게 압축한 Sphere
```

`bShowBeams=false`와 `bShowSurfaceMarks=false`는 렌더링만 숨긴다. 감지와 경보는 계속된다.

### 7.2 Cylinder Beam Transform

Engine 기본 Cylinder는 중심 Pivot과 로컬 Z축 방향의 길이를 갖는다. Ray의 길이와 방향은 다음과 같다.

$$
\Delta=E-O,\qquad L=\|\Delta\|,\qquad d=\frac{\Delta}{L}
$$

- 위치 = (O+E)/2
- 회전 = `FRotationMatrix::MakeFromZ(d).ToQuat()` (Cylinder의 로컬 Z축을 Ray 방향에 정렬)
- Scale = `(BeamRadius/Extent.X, BeamRadius/Extent.Y, L/(2*Extent.Z))`

Extent는 메시의 Bounds.BoxExtent(각 축 반길이)다. 예를 들어 기본 Cylinder의 반길이가 각 축 50 cm이고 빔 반경 3 cm, 길이 1000 cm라면 Scale=(0.06, 0.06, 10)이다. 완성된 메시 폭은 6 cm, 전체 길이는 1000 cm가 된다.

길이가 거의 0이거나 빔 표시가 꺼져 있으면 해당 인스턴스는 Zero Scale의 숨김 Transform을 넣는다.

### 7.3 표면 표시(Surface Mark)

표면 마크는 Ray가 실제 Blocking Hit를 얻었을 때만 생성된다.

```text
                   Normal N
                      ↑
                      │
                     (●)  ← 얇은 발광 메시 중심
                   offset
    ──────────────────E────────────────── 표면
```

회전, 위치, Scale은 다음과 같다.

$$
Position=E+N(SurfaceOffset+SurfaceMarkThickness/2)
$$

$$
Scale=\left(\frac{SurfaceMarkRadius}{Extent.X},
\frac{SurfaceMarkRadius}{Extent.Y},
\frac{SurfaceMarkThickness}{2Extent.Z}\right)
$$

`MakeFromZ(N)`으로 메시의 얇은 Z축을 표면 법선과 일치시킨다. `SurfaceOffset`은 마크를 표면 밖으로 조금 띄워 z-fighting과 박힘을 줄인다.

기본값은 반경 7 cm(지름 14 cm), 두께 0.6 cm, 오프셋 0.6 cm이다. 표면 위에서 마크들을 연속으로 배치하여 선, 원, 격자 등의 형태를 만드는 것이며, 실제 연속적인 벽면 텍스처 투사나 Decal이 아니므로 점 간격 및 표면 기울기에 따라 끊길 수 있다.

### 7.4 ISM(Instanced Static Mesh) 최적화

각 Ray마다 별도의 Actor 또는 StaticMeshComponent를 만드는 대신 동일한 메시와 Material을 사용하는 인스턴스를 두 개의 ISM 컴포넌트로 관리한다.

`ApplyInstanceTransforms()` 동작:

1. 표시할 대상이 없거나 Static Mesh가 없으면 컴포넌트를 숨긴다.
2. 필요한 인스턴스 개수와 현재 개수가 다르면 `ClearInstances()` 후 `AddInstance(Transform, true)`로 재구성한다.
3. 개수가 같으면 `BatchUpdateInstancesTransforms()`로 World-space Transform을 일괄 갱신한다.

숨겨야 하는 개별 Beam/Surface를 Zero Scale 인스턴스로 표현하여 표면 충돌 여부가 바뀔 때마다 인스턴스 개수를 최대한 유지한다. 추적용 중심 빔의 추가 또는 제거로 Ray 수가 변경되면 재생성될 수 있다. ISM은 개별 액터 생성 비용 및 렌더링 제출 비용을 줄이는 것이지 Line Trace 자체의 비용을 줄이지는 않는다.

### 7.5 발광 Material 및 MID

`M_LaserRadar`를 만드는 Python 스크립트의 구성:

```text
VectorParameter: LaserColor ───┐
                              Multiply ─── Emissive Color
ScalarParameter: EmissiveStrength ┘
```

| Material Property | 스크립트 설정 |
| --- | --- |
| Material Domain | Surface |
| Blend Mode | Opaque |
| Shading Model | Unlit |
| Two Sided | true |
| Used with Instanced Static Meshes | true |
| LaserColor | (0.02, 0.3, 1.0, 1.0) |
| EmissiveStrength | 12.0 |

발광 색은 개념적으로 다음과 같다.

$$
Emissive = LaserColor_{RGB}\times EmissiveStrength
$$

MID(Material Instance Dynamic)는 실행 중 Material Parameter 값을 변경할 수 있는 인스턴스이다. `SetupVisualMaterial()`이 지정된 `LaserMaterial`을 부모로 새 MID를 만들고 두 ISM의 0번 Material Slot에 할당한다.

`UpdateVisualColor()`는 다음 파라미터를 설정한다.

```cpp
const FLinearColor Color = bHasFocus ? FocusColor : ScanColor;
LaserMID->SetVectorParameterValue(TEXT("LaserColor"), Color);
LaserMID->SetScalarParameterValue(TEXT("EmissiveStrength"), ...);
LaserMID->SetVectorParameterValue(TEXT("Color"), Color);
```

`Color`는 다른 Material 대안을 위한 추가 호환 파라미터이며, 스크립트에서 생성하는 기본 Material에는 LaserColor와 EmissiveStrength가 정의된다.

- 정상 탐색: ScanColor = (0.02, 0.3, 1, 1).
- Focus: FocusColor = (1, 0.025, 0.01, 1).
- 두 ISM은 같은 MID를 공유하므로 레이저와 표면 마크의 색상이 함께 변경된다. 다른 Radar에는 각각 별도 MID가 생성된다.
- 지정 Material이 없으면 기본 Cylinder의 Material을 가져오는 진단용 fallback이 실행된다. 파라미터가 없거나 Unlit/Emissive가 아니면 색상과 발광이 제대로 표현되지 않을 수 있다. Output Log에 경고가 출력된다.
- Opaque Material이므로 실제 레이저의 투명·안개 산란을 모사하지 않는다. 화면의 Bloom 효과는 렌더링/후처리 설정에 좌우된다. Emissive가 SpotLight처럼 항상 일정하게 주변을 조명하는 것도 보장되지 않는다.
- Dedicated Server에서는 Material 준비와 시각화 작업을 생략한다.

현재 M_LaserRadar 및 Blue/Red MI 파일은 존재한다. 기존 애셋의 실제 설정은 스크립트와 동일한지 에디터에서 확인해야 한다. 특히 ScanHologram이 Blue/Red MI를 직접 가져오고 PlayerPoint에도 LaserColor 파라미터를 사용하므로, 공용 부모 Material의 파라미터명을 바꾸거나 제거하면 홀로그램에도 영향이 생길 수 있다.

## 8. Siren 및 Enemy AI 연동

### 8.1 경보 요청 구조

`TargetSirens`는 레벨 인스턴스별로 할당하는 ASiren 참조 배열이다. Focus 시 `SyncSirenRequests()`가 호출되어 현재 필요한 Siren 집합과 기존 요청 집합을 비교한다.

```mermaid
flowchart LR
    R1["LaserRadar 1"] -->|"SetTriggerActive(this,true/false)"| S["ASiren"]
    R2["LaserRadar 2"] --> S
    T["SirenTriggerVolume"] --> S
    R["Room 비상 경보"] --> S
    M["수동 활성화"] --> S
    S --> L["회전하는 경광등"]
    S --> A["SirenAudio 재생"]
```

유효하고 동일 World에 있는 Siren만 요청 대상으로 포함하고 `TSet<TWeakObjectPtr<ASiren>>`으로 중복 등록을 제거한다. 제거된 대상이나 Focus 해제 시 해당 Radar의 요청만 철회한다.

Siren 자체의 활성 조건은 다음과 같다.

```cpp
const bool bShouldBeActive = !bDestroyed &&
    (bManualActive || !ActiveTriggerSources.IsEmpty());
```

두 Radar가 같은 Siren에 연결된 경우 먼저 플레이어를 놓친 Radar가 자기 요청을 해제해도, 다른 Radar 또는 Room이 경보를 요청 중이면 Siren은 계속 울린다. 모든 요청과 수동 활성화가 해제되어야 꺼진다. 파괴된 Siren은 요청이 있어도 출력하지 않는다.

Siren의 실제 연출은 회전 Pivot 아래의 SpotLight들과 SirenAudio(Loop 사운드)로 수행된다. 현재 Siren 코드는 플레이어 설정의 `bReduceFlashes`도 반영하여 밝기를 기본 강도의 30%로 낮추고 회전 속도를 최대 ±45°/s로 제한한다. LaserRadar 자체 발광 설정은 이 설정에 연동되어 있지 않다.

### 8.2 Enemy AI와의 실제 연동 범위

현재 C++의 LaserRadar 및 Siren에는 Enemy AI Controller/StateMachine에 직접 경보를 보내거나 `UAISense_Hearing::ReportNoiseEvent()`를 호출하는 코드가 없다. Siren Audio의 재생을 AI 청각 이벤트와 동일하게 간주해서는 안 된다.

따라서 현재 소스에서 확인되는 연결은 **플레이어 탐지 → Radar Focus → Siren 경광등/오디오 및 Blueprint 이벤트**이다. AI가 실제로 경보 위치를 조사하는지 여부는 별도 Blueprint 연동 여부와 향후 구현에 달려 있으며, 현재 Blueprint 내부는 확인하지 않았다.

향후 공포·심리전 AI 설계에서는 다음 연결을 고려할 수 있다(미구현 제안).

- `OnFocusChanged(Player, true)`에서 경보 발생 위치를 AI에게 전달하여 조사 행동을 유도.
- 플레이어의 정확한 실시간 좌표를 항상 공유하기보다는 마지막으로 유효하게 관측한 위치, 시간, 정보 신뢰도를 전달.
- Radar가 파괴되거나 Focus가 해제되면 정보 갱신을 중단. Enemy는 마지막 위치에 대한 탐색/매복 행동을 선택.
- 여러 Radar가 있는 시설에서는 경보 이벤트를 집계하고 같은 정보의 반복 알림을 제한.

## 9. 파괴, 복원, SaveGame 및 권한

`ALaserRadar`는 `ADestructibleObject`를 상속하여 `ReceiveDamage()` 경로를 공유한다. 부모 코드의 기본 MaxHealth는 10이며, 내구도를 사용하는 것은 Radar 고유의 탐지 알고리즘이 아니라 공통 Destruction 시스템이다.

| 상황 | Radar 동작 |
| --- | --- |
| 부분 피해 (CurrentHealth > 0) | 기본적으로 Radar는 정상 작동. 손상 정도에 따른 감지 오류·깜빡임은 별도 구현되지 않음 |
| 내구도 0 | 부모의 파괴 Mesh/Effect/Sound 처리 → Tick 정지 → Focus 해제 → Siren 요청 반환 → 레이저 숨김 |
| RestoreDestructibleObject | 부모 내구도와 정상 Mesh 복원 → ScanElapsed=0 → bRadarEnabled가 true이면 재활성화 |
| SetRadarEnabled(false) | 파괴 상태를 바꾸지 않고 Radar만 비활성화 |
| SetRadarEnabled(true) | 파괴되지 않은 상태에서만 작동. 이 함수는 장비를 수리하지 않음 |

`IsRadarEnabled()`의 실제 조건은 `bRadarEnabled && !bDestroyed`이다.

### 9.1 SaveGame 데이터

| 종류 | 데이터 |
| --- | --- |
| Radar 고유의 SaveGame | `bRadarEnabled`, `ScanElapsed` |
| 부모 SaveGame | `MaxHealth`, `CurrentHealth`, `bDestroyed`, 파괴/화재 상태 등 및 런타임 스냅샷 |
| 저장하지 않는 Radar 런타임 값 | `bHasFocus`, `CurrentAim`, `FocusedPlayer`, `RequestedSirens`, `LostSightTime`, `RayResults`, `LaserMID`, Transform 배열, UpdateAccumulator 등 |
| 레벨/Blueprint 설정 | Pattern, Motion, LaserRange, LaserMaterial, TargetSirens 등의 Radar 구성. Radar의 SaveGame 프로퍼티로 직렬화하지 않음 |

SaveGameSubsystem은 Saveable Actor의 고유 `InstanceID`를 기준으로 저장하며 `OnBeforeSave()` 후 `FSaveGameArchive`(`ArIsSaveGame=true`)로 Serialize한다. 복원 후 `OnAfterLoad()`가 호출된다. Radar는 부모가 복원한 내구도와 파괴 상태를 바탕으로 활성 여부를 판단하고, 보존된 ScanElapsed에 맞춘 탐색 상태를 재구성한다. Focus는 현재 월드에서 다시 탐지해야 한다.

다른 레벨에서 Radar와 Siren을 복사했다면 새 레벨 안에서 TargetSirens 참조 및 InstanceID의 유효성과 중복 여부를 확인한다.

### 9.2 권한 및 멀티플레이 제한

`BeginPlay()`, Tick, SetRadarEnabled 및 RefreshRadarConfiguration은 `HasAuthority()`를 기준으로 실행하거나 Tick을 켠다. Dedicated Server에서는 렌더링을 생략한다. 현재 Radar 코드에는 Focus/CurrentAim/ScanElapsed 등의 Replication 선언, RPC 또는 클라이언트 레이저 시각화 동기화 로직이 없다.

따라서 현재 형태는 싱글플레이/Authority에서 사용하는 것을 전제로 이해하는 것이 적절하다. 멀티플레이에서는 서버 판정과 클라이언트의 시각화를 별도로 동기화하는 구현이 필요하다.

## 10. 주요 파라미터 상세 정리

아래 기본값은 LaserRadar.h 기준이다. Details 패널 표기는 UE의 공백 및 bool 접두어 처리에 따라 조금 다를 수 있다. 각도는 degree, 거리는 cm, 시간은 초(s)를 사용한다.

### 10.1 Radar | Control / Pattern

| 프로퍼티 | 기본값 | 의미 및 설정 시 주의점 |
| --- | --- | --- |
| `bRadarEnabled` | true | 시작 시 장비 활성화 의도. 런타임에서는 SetRadarEnabled 사용 |
| `Pattern` | HorizontalLine | 투영할 패턴 10종 |
| `HorizontalHalfAngle` | 15° | 좌우 반각, 0~80°. 전체 중심축 기준 수평 폭 30°(기본 패턴 미회전) |
| `VerticalHalfAngle` | 10° | 상하 반각, 0~80°. 기본 전체 높이 각도 20° |
| `PatternRotationDegrees` | 0° | Y-Z 투영 평면 내 패턴 회전 |
| `SamplesPerStroke` | 64 | 선분당 최대 샘플 개수, 2~256. Circle 샘플 수 산정에도 사용 |
| `GridLinesPerAxis` | 5 | Grid 가로 및 세로 선 개수 각각, 2~16 |
| `FillRows` | 9 | Filled 패턴의 수평 행 개수, 2~32 |
| `CustomStrokes` | 빈 배열 | Custom 선분 시작/끝 (-1~1). FLaserRadarStroke 기본값 (-1,0)→(1,0) |
| `CustomPoints` | 빈 배열 | Custom 개별 점. 선분보다 예산 우선순위 높음 |

### 10.2 Radar | Detection / Performance

| 프로퍼티 | 기본값 | 의미 및 설정 시 주의점 |
| --- | --- | --- |
| `LaserRange` | 1800 cm (18 m) | Ray 최대 길이 및 Capsule 중심까지 허용 사거리. 런타임 최소 1 cm |
| `OcclusionChannel` | Visibility | 환경 차폐 채널 |
| `bTraceComplex` | false | 복잡 충돌 Trace 사용 여부. 비용/정확도 고려 |
| `IgnoredOccluders` | 빈 배열 | 환경 Trace와 LOS에서 무시하는 액터 |
| `DetectionRadius` | 3 cm | Capsule 반지름에 더하는 탐지 여유 폭. 0 이상 |
| `MaxRays` | 192 | 한 패턴 Trace 호출의 전체 Ray 수 상한, 1~512. 추적 중앙 Ray 포함 |
| `UpdateInterval` | 0 s | 각 Radar 갱신 사이의 최소 누적 시간, 런타임 0~0.25초 Clamp |

### 10.3 Radar | Motion / Tracking

| 프로퍼티 | 기본값 | 의미 및 설정 시 주의점 |
| --- | --- | --- |
| `Motion` | PingPong | Fixed / Loop / PingPong |
| `ScanStartAngles` | (-35°,0°) | 시작 Yaw/Pitch |
| `ScanEndAngles` | (35°,0°) | 끝 Yaw/Pitch |
| `ScanSpeed` | 35°/s | 탐색 이동 속도(각도 벡터 기준), 0 이상 |
| `StartHoldSeconds` | 0.5 s | 시작점 대기 |
| `EndHoldSeconds` | 0.5 s | 끝점 대기 |
| `MinAimAngles` | (-75°,-45°) | Yaw/Pitch 기계적 최소 각도 |
| `MaxAimAngles` | (75°,45°) | Yaw/Pitch 기계적 최대 각도 |
| `TrackingSpeed` | 180°/s | 추적 각도 이동 속도, 0 이상. 0이면 조준 이동 불가 |
| `LostSightGraceSeconds` | 0.15 s | LOS 상실만 유예. 거리와 각도 초과, 사망에는 적용하지 않음 |
| `bShowCenterBeamWhenFocused` | true | Focus 시 중심 광선 우선 추가. 예산 예약으로 탐색 Ray 배분에도 영향 |

### 10.4 Radar | Alarm / Visual / Debug

| 프로퍼티 | 기본값 | 의미 및 설정 시 주의점 |
| --- | --- | --- |
| `TargetSirens` | 빈 배열 | 해당 Radar가 경보 요청할 Siren. EditInstanceOnly |
| `LaserMaterial` | 미지정 | MID 부모 Material. M_LaserRadar 지정 권장 |
| `ScanColor` | (0.02,0.3,1,1) | 탐색 시 발광 색상 (Linear Color) |
| `FocusColor` | (1,0.025,0.01,1) | 추적 시 발광 색상 |
| `EmissiveStrength` | 12 | 발광 배수, 0 이상 |
| `bShowBeams` | true | 공중의 Cylinder 레이저 표시 |
| `BeamRadius` | 3 cm | Cylinder 반지름, 최소 0.1 cm |
| `bShowSurfaceMarks` | true | 환경 충돌 표면의 마크 표시 |
| `SurfaceMarkRadius` | 7 cm | 마크 반지름, 최소 0.1 cm |
| `SurfaceMarkThickness` | 0.6 cm | 마크 두께, 최소 0.1 cm |
| `SurfaceOffset` | 0.6 cm | 표면으로부터의 추가 이격 거리, 0 이상 |
| `bDrawDebugRays` | false | 실행 중 DrawDebugLine 표시 |

### 10.5 부모 Destruction 설정 중 중요 항목

| 프로퍼티 | C++ 기본값 | 의미 |
| --- | --- | --- |
| `MaxHealth` | 10 | 최대 내구도 |
| `bIsDestructible` | true | 피해를 통한 파괴 허용 |
| `DestructionMeshType` | StaticMesh | StaticMesh/GeometryCollection 파괴 방식 |
| `bDestroyActorAfterBreak` | false | 파괴 이후 Actor 제거 여부 |
| `bHideBrokenMeshAfterDelay` | true | 파괴 Mesh 시각화 숨김 예약 |
| `BrokenMeshLifeTime` | 10 s | 파괴 Mesh 처리 대기 시간 |
| `BreakEffect`, `BreakSound` | 미지정 | 파괴 시 추가 효과 및 사운드 |

## 11. Blueprint 및 Unreal Editor 설정 절차

### Step 1. 기존 Blueprint 확인

Content Browser → `Content/BORANAGA/Objects/Radar/BP_LaserRadar`를 연다. Parent Class가 LaserRadar인지 확인한다. 이미 있으므로 새로 만들 필요는 없다. 다른 외형이 필요하면 복제하거나 ALaserRadar를 부모로 하는 새 Blueprint를 생성할 수 있다.

### Step 2. 장비 외형 및 파괴 설정

1. Components에서 IntactMesh에 정상 레이더 외형의 Static Mesh를 지정한다.
2. 필요에 따라 BrokenMesh 또는 FracturedMesh를 지정한다.
3. 원하는 DestructionMeshType, MaxHealth, bIsDestructible, 파괴 VFX/Sound를 설정한다.
4. 총알이 장비 본체와 충돌하고 프로젝트 Damage 경로를 호출할 수 있도록 본체 Collision Profile을 확인한다.
5. BeamInstances와 SurfaceInstances는 기본 Cylinder/Sphere 사용을 권장한다. 교체한다면 Pivot 중심과 로컬 Z축 정렬, Material Slot 0을 유지한다.

### Step 3. AimBase 설치 방향 지정

BP Viewport의 AimBase를 선택하고 Location 및 Rotation으로 실제 광선이 나올 위치를 맞춘다. +X 방향이 발광 방향이다. 장비의 Actor Rotation과 IntactMesh Transform도 최종 방향에 영향을 준다.

- 천장 장착: 아래쪽으로 향하게 한다. 기본 Pitch -60° 또는 사용 목적에 맞는 각도에서 시작한다.
- 벽면 장착: 감시할 복도를 향하도록 AimBase를 조정한다.
- LaserPivot은 런타임 코드가 상대 회전을 덮어쓰므로 설치 기준은 LaserPivot이 아니라 AimBase에서 수정한다.
- 광원이 벽 안에 들어가지 않도록 한다. 주변 장애물 때문에 시작부터 Blocking Hit가 발생하면 레이저가 보이지 않을 수 있다.

### Step 4. Material 지정

Class Defaults의 Radar | Visual → Laser Material에서 `/Game/Radar/Materials/M_LaserRadar`를 선택한다. 현재 애셋은 이미 존재하므로 보통 재생성할 필요가 없다.

Material이 삭제되었거나 다른 프로젝트에 옮기면서 사라진 경우, 프로젝트에 포함된 Python 스크립트를 사용할 수 있다.

1. 에디터 Plugins에서 Python Editor Script Plugin 활성화 여부를 확인한다. 필요하면 Editor Scripting Utilities도 활성화하고 에디터 재시작.
2. 에디터의 Python 실행 메뉴(예: Tools → Execute Python Script)를 사용하여 다음 파일을 실행한다.

```text
Tools/Python/CreateLaserRadarMaterial.py
```

또는 Output Log의 Python 명령 환경에서 프로젝트 절대 경로로 실행한다.

```python
import unreal
from pathlib import Path
p = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())) / "Tools/Python/CreateLaserRadarMaterial.py"
exec(compile(p.read_text(encoding="utf-8"), str(p), "exec"),
     {"__name__": "__main__"})
```

스크립트는 M_LaserRadar가 이미 있으면 덮어쓰지 않고 경고를 낸 후 반환한다. 다른 타입의 애셋이 동일 경로에 있으면 오류를 발생시킨다. Material 생성/노드 연결/저장에 실패하면 Output Log를 확인한다. Substrate나 에디터 버전에 따라 Material Property 연결에서 오류가 발생할 수 있으며, 이 경우 Emissive Color 연결을 Material Editor에서 확인한다. 생성 후에도 BP의 LaserMaterial에는 직접 지정해야 한다.

### Step 5. Pattern, Motion, Detection 설정

Class Defaults 또는 레벨 인스턴스 Details에서 패턴과 조준 각도를 지정한다.

처음 테스트할 때는 다음처럼 단순하게 설정하면 탐지 문제를 분리하기 쉽다.

| 항목 | 초기 테스트 설정(권장 예시) |
| --- | --- |
| Pattern | SingleBeam |
| Motion | Fixed |
| ScanStartAngles | (0,0) |
| bRadarEnabled | true |
| LaserRange | 1000~1800 cm |
| DetectionRadius / BeamRadius | 각각 3 cm |
| UpdateInterval | 0 |
| bShowBeams / bShowSurfaceMarks | 모두 true |
| bDrawDebugRays | true |

레이저 방향 앞에 Visibility를 Block하는 벽을 설치하고, 플레이어의 Capsule이 광선을 지나갈 때 색상이 바뀌는지 확인한다.

### Step 6. Siren 연결

1. 동일 레벨에 Siren Actor를 배치한다.
2. Siren의 SirenAudio 컴포넌트에 반복 재생할 Sound Wave/Cue/MetaSound를 지정한다. 사운드 자체의 Loop 설정과 Attenuation을 확인한다.
3. 레벨의 BP_LaserRadar 인스턴스를 선택한다.
4. Details → Radar | Alarm → Target Sirens 배열에 해당 Siren을 할당한다.
5. 여러 Siren을 동시에 연결하거나 여러 Radar가 하나의 Siren을 공유할 수 있다.

TargetSirens는 `EditInstanceOnly`이므로 일반 Blueprint Class Defaults가 아니라 레벨에 배치한 Actor의 Details에서 설정하는 것이 원칙이다.

### Step 7. 저장 및 PIE 검증

Blueprint를 Compile/Save하고 맵도 저장한 뒤 Play In Editor를 실행한다. 현재 Radar는 미실행 에디터 Viewport에서 레이저를 생성하는 별도 OnConstruction 구현을 갖고 있지 않다. 시각화 및 Debug Ray는 런타임에 확인해야 한다. 부모의 OnConstruction은 상속되지만 Radar 패턴을 미리 렌더링하지 않는다.

## 12. 설정 예제 (레벨 디자인)

다음 수치는 C++ 기본값을 모두 바꾸라는 뜻이 아니라 서로 다른 설치 목적에 맞춘 출발점이며 PIE와 프로파일링을 통한 조정이 필요하다. 모든 예제는 AimBase가 대상 영역을 향하고 있고 필요한 차폐 채널과 Material/Siren이 설정됐다고 가정한다.

| 옵션 | 고정 출입구 경계 | 천장 왕복 탐색 | 좁은 면적 격자 탐색 |
| --- | --- | --- | --- |
| Pattern | HorizontalLine | HorizontalLine | Grid |
| Motion | Fixed | PingPong | Fixed |
| ScanStartAngles | (0,0) | (-35,0) | (0,0) |
| ScanEndAngles | 사용하지 않음 | (35,0) | 사용하지 않음 |
| HorizontalHalfAngle | 20 | 15 | 20 |
| VerticalHalfAngle | 10 | 10 | 15 |
| SamplesPerStroke | 64 | 64 | 48 |
| GridLinesPerAxis | 사용하지 않음 | 사용하지 않음 | 5 |
| MaxRays | 96 | 96 | 192 |
| LaserRange | 800 | 1600 | 1200 |
| ScanSpeed | 사용하지 않음 | 30 | 사용하지 않음 |
| UpdateInterval | 0 | 0 또는 0.03 | 0.05부터 검증 |
| DetectionRadius / BeamRadius | 3 / 3 | 3 / 3 | 3 / 3 |

공포 연출에서는 보이는 경계선을 피해 움직일 기회를 주는 것이 중요하다. 패턴 반각, 샘플 수, 반경을 따로 바꾸면 시각적으로 보이는 경계와 실제 탐지가 불일치할 수 있으므로 함께 검증한다. 출입구를 감시할 때 가로선의 높이, 숙인 자세에서의 Capsule 크기, 중심 LOS를 실제 레벨에서 확인한다.

### Custom 패턴 예제: 삼각형

Pattern을 Custom으로 설정하고 CustomStrokes에 아래 3개 항목을 넣는다. CustomPoints는 비워 둔다.

| Stroke | Start (u,v) | End (u,v) |
| --- | --- | --- |
| 0 | (0,1) | (-1,-1) |
| 1 | (-1,-1) | (1,-1) |
| 2 | (1,-1) | (0,1) |

```text
      /\
     /  \
    /____\
```

추가로 CustomPoints에 (0,0)을 넣으면 중심 광선도 탐색 패턴에서 생성된다. 각 Stroke의 실제 샘플 수는 MaxRays 배분에 따라 조정된다.

## 13. 공개 함수 및 이벤트 사용

| 함수/이벤트 | 사용법 |
| --- | --- |
| `SetRadarEnabled(bool)` | 전원 장치, 터미널 등으로 Radar를 켜고 끄는 동작 요청 |
| `IsRadarEnabled()` | 활성 설정 및 파괴 상태를 반영한 작동 여부 확인 |
| `HasPlayerFocus()` | 유효한 플레이어 Focus 유무 확인 |
| `GetFocusedPlayer()` | 현재 Focus 중인 ACharacterPlayer 반환. 없으면 nullptr |
| `RefreshRadarConfiguration()` | Pattern, 반각, 샘플링, Material을 런타임에 변경한 후 재구성. 스캔 및 Focus 리셋 |
| `OnFocusChanged(Player, bFocused)` | Focus 시작/종료를 Blueprint 또는 C++에서 구독 |
| `RestoreDestructibleObject()` | 부모 인터페이스를 통한 파괴 상태 복구. 활성 의도는 그대로 유지 |

Blueprint에서 레이더 전원 토글 예:

```text
보안 터미널 상호작용
    → Get Radar Reference
    → Is Radar Enabled
    → NOT
    → Set Radar Enabled
```

Blueprint에서 런타임 Pattern 변경 예:

```text
Pattern = Cross
    → SamplesPerStroke = 48
    → HorizontalHalfAngle = 20
    → Refresh Radar Configuration
```

외부 C++ 클래스에서는 Radar의 설정 프로퍼티가 protected이므로 직접 대입할 수 없다. 현재 제공하는 공개 함수와 Blueprint 프로퍼티 접근을 사용하거나 필요 시 별도의 setter를 구현한다.

```cpp
// 예: 다른 Actor가 ALaserRadar* 레퍼런스를 가지고 있을 때
if (IsValid(Radar))
{
    Radar->SetRadarEnabled(false);
}
```

OnFocusChanged는 매 Tick이 아니라 Focus 상태/대상이 변경될 때 발생한다. bFocused=false일 때 Player 인자는 이전 Focus 대상이며, 대상이 이미 소멸했으면 nullptr일 수 있다. BeginPlay 초기화나 EndPlay처럼 상태 변화가 없거나 통지가 명시적으로 생략된 상황도 있으므로 이 이벤트를 매 프레임 데이터 제공 수단으로 사용하지 않는다.

## 14. 성능 분석 및 샘플 간격

### 14.1 비용의 구조

1회 `UpdateRadar()`의 비용은 환경 광선 수 N, 유효 플레이어 수 P, 충돌 복잡도 등에 좌우된다.

| 작업 | 대략적 비용 (후보 수/호출 횟수 기준) |
| --- | --- |
| GatherPlayers | O(P) 및 Attached Actor 순회 |
| TracePattern | 최대 MaxRays개의 Line Trace / 호출 |
| 기존 Focus 처리 | 대상 유효성 및 추가 LOS 1회(각도/거리 검증 통과 시) |
| 신규 탐지 | 최악 O(P × N)의 선분 거리 검사, 후보별 추가 LOS |
| 최초 Focus 획득 | 중심 빔 옵션이 켜졌으면 패턴 전체 재Trace 발생 가능 |
| UpdateVisuals | O(N) Transform 계산 / ISM 갱신 |
| BuildPattern | 패턴 변경 시에만 실행, 중복 제거 포함 |

Default 설정은 HorizontalLine + SamplesPerStroke=64이므로 일반 스캔 시 약 64개 Ray가 사용된다. MaxRays는 한번의 TracePattern 예산 상한이지 매 프레임 전체 Trace 수에 대한 절대 상한은 아니다. Focus를 처음 얻게 되거나 해제 후 재탐지하는 프레임에는 별도의 LOS와 두 번째 TracePattern이 실행될 수 있다.

| 상황 (가정: 60 FPS, 활성 Radar 1대) | 패턴 환경 Trace의 이론적 근사 |
| --- | --- |
| HorizontalLine 64 Ray, Interval=0 | 3,840회/초 |
| 191 Ray, Interval=0 | 11,460회/초 |
| 191 Ray, Interval=0.05 (목표 약 20Hz) | 약 3,820회/초 |
| 64 Ray, Interval=0, 동일 Radar 10대 | 약 38,400회/초 |

실제 횟수는 중복 방향, Focus 재Trace, LOS, 프레임별 누적 시간에 따라 달라진다. 이 수치는 실행 측정값이 아니며 Line Trace 수만으로 CPU 병목 여부를 판단할 수 없다.

`SCENE_QUERY_STAT(LaserRadarWorld)`로 Query에 이름을 부여한다. Unreal Insights CPU/scene query 분석과 에디터 프로파일링을 활용해 Radar 수를 늘려가며 프레임 시간, Physics/Collision 비용, 렌더링 비용을 비교한다. Debug Ray는 성능 테스트 시 끄는 것을 권장한다.

### 14.2 샘플 간격 및 감지 정확도

HorizontalLine을 회전하지 않고 D 거리의 수직 평면에 투영하고, n개의 샘플이 할당되었다고 가정하면 중심 간격의 근사는

$$
\Delta y = \frac{2D\tan(HorizontalHalfAngle)}{n-1}
$$

D=1000 cm, 반각 15°, n=64 → 약 8.5 cm, n=8 → 약 76.6 cm이다. 샘플 간격이 커지면 표면 마크가 떨어져 보이고 Capsule의 탐지 여유 폭보다 넓은 사각지대가 발생할 수 있다. 표면 표시 반지름 기본 7 cm이므로 이상적인 정면 평면에서 14 cm보다 작은 간격이면 마크가 서로 겹칠 수 있지만, 실제 경사진 표면의 간격은 달라진다.

특히 큰 각도, 긴 사거리, Grid/Filled 패턴의 부족한 행과 낮은 Ray 예산 조합을 주의해야 한다. 처음에는 요청한 모양을 만들기 위한 충분한 샘플을 사용하고, 측정하면서 MaxRays 또는 UpdateInterval을 조정한다.

또한 시간 샘플링에도 주의한다. 예를 들어 스캔 속도 35°/s, UpdateInterval 약 0.1초이면 갱신마다 Yaw 기준 약 3.5°씩 이동할 수 있다(수평 단일 스캔 가정). D=1000 cm에서 중앙 부근 이동 폭은 약 61 cm이다. 빠르게 스캔하거나 큰 시간 간격을 사용하면 대상이 두 갱신 사이를 지나 탐지되지 않는 현상이 나타날 수 있다.

## 15. 테스트 체크리스트 및 문제 해결

### 15.1 기능 테스트

| 시나리오 | 기대 결과 |
| --- | --- |
| SingleBeam + Fixed, 빈 복도 | 파란 레이저 유지 |
| 플레이어가 광선에 접촉 (LOS 열림) | 빨간색 전환, Focus true, 지정 Siren 활성화 |
| 추적 중 플레이어 이동 | TrackingSpeed 범위 안에서 LaserPivot 추적 |
| 플레이어가 벽 뒤에 숨음 | 유예 동안 마지막 방향 유지, 만료 시 Focus 해제 및 파란색 |
| 유예 만료 전 다시 보임 | 기존 Focus 유지, LostSightTime 초기화 |
| 플레이어가 사거리/기계적 각도를 벗어남 | 다음 갱신에서 유예 없이 Focus 해제 |
| 플레이어가 사망 | 다음 갱신에서 Focus 해제 |
| 장애물 앞/뒤로 이동 | 환경 LOS가 열린 경우에만 새 탐지 |
| 동일 Siren에 Radar 두 대 연결 | 두 요청이 모두 해제될 때 경보 종료(다른 수동/트리거 요청도 없다고 가정) |
| Focus 중 Radar 전원 끄기/파괴 | 시각화 숨김, 해당 Radar 경보 요청 해제 |
| Radar 복원 | 활성 의도 true이면 시작 각도부터 탐색 |
| 정지 상태 저장/로드 | bRadarEnabled와 파괴 상태 유지 |
| 추적 중 저장/로드 | 이전 Focus를 복원하지 않고 현재 월드에서 재탐지 |
| Pattern 또는 LaserMaterial 런타임 변경 후 Refresh | 패턴 및 MID 재구성, 스캔 상태 초기화 |
| Pattern별 MaxRays 낮추기 | 일부 간격 확대, 제한 초과하지 않음(TracePattern 한 호출 기준) |

### 15.2 문제 해결표

| 증상 | 예상 원인 | 확인 및 해결 방법 |
| --- | --- | --- |
| 에디터에서 레이저가 전혀 안 보임 | 런타임 전용 시각화 | PIE에서 확인. 미실행 Editor Preview는 현재 미구현 |
| PIE에서도 안 보임 | bRadarEnabled false, 파괴, Authority 문제, Mesh 누락, 잘못된 방향 | IsRadarEnabled, AimBase 방향, Mesh, 실행 모드 확인 |
| 광선이 원점에서 멈춤 | 벽 등 외부 Blocking Collision 내부에서 시작 | AimBase 위치를 외부로 이동하고 bDrawDebugRays 확인 |
| 레이저가 흰색/회색 또는 전환되지 않음 | LaserMaterial 미할당 또는 파라미터 불일치 | Output Log의 LaserRadar 경고, Material Slot 0, LaserColor/EmissiveStrength 확인 |
| 공중 레이저는 보이나 바닥 마크가 없음 | 차폐 채널 Block 없음, 사거리 부족 또는 bShowSurfaceMarks false | 바닥 Query Collision 및 Visibility 응답 확인 |
| 광선이 벽을 통과함 | 벽이 OcclusionChannel을 Block하지 않거나 IgnoredOccluders에 등록됨 | 차폐 응답, Collision Enabled, Ignore 목록 확인 |
| 플레이어가 광선에 닿아도 탐지되지 않음 | 샘플 간격, DetectionRadius, Capsule 중심 LOS, 사거리 및 조준 한계 | Fixed+SingleBeam 테스트, Debug Ray 확인, Aim 한계 조정 |
| 광선 가까이만 지나가도 탐지됨 | Capsule 기반 반경 검사 및 큰 DetectionRadius | BeamRadius와 DetectionRadius, Capsule 실제 크기 확인 |
| 표면 원 패턴이 타원처럼 보임 | H/V 반각 불일치 또는 비스듬한 표면 | 반각 동일 값, 표면에 수직인 중심 방향에서 비교 |
| Loop가 끝에서 갑자기 돌아옴 | Loop의 정상적인 구현 | 부드러운 왕복이 목적이면 PingPong 사용 |
| 추적은 하는데 화면상의 중심 빔이 따라가지 않음 | 속도 제한, Focus 첫 프레임, bShowCenterBeamWhenFocused 옵션 | TrackingSpeed와 중심 빔 옵션, AimBase 기준 확인 |
| 빨갛게 바뀌지만 Siren이 안 울림 | TargetSirens 누락, Siren 파괴, Sound 미지정 | 인스턴스 참조와 Siren 상태, 루프 사운드 확인 |
| 탐지가 끝나도 Siren이 계속 울림 | 다른 Radar/Room/Trigger 또는 수동 요청 | 다른 경보 요청의 상태 확인 |
| 경보가 울려도 Enemy가 오지 않음 | AI 알림 로직은 현재 C++에서 직접 연결되지 않음 | Blueprint 연동 또는 별도 AI 경보 이벤트 연동 구현 |
| 패턴 변경이 일부만 반영됨 | PatternDirections가 이전 구성으로 캐시됨 | RefreshRadarConfiguration 호출(기존 Focus/스캔 초기화 주의) |
| 레이저 이동이 끊기거나 놓침 | UpdateInterval, 낮은 FPS, 적은 샘플 | 갱신 주기 단축, 샘플 증가, 거리·스캔 속도 조정 |

### 15.3 디버깅에서 확인할 함수

| 확인 목적 | 브레이크포인트 위치 |
| --- | --- |
| 배열에 플레이어가 포함되는지 | GatherPlayers |
| 패턴 및 샘플 개수 | BuildPattern 종료 지점의 PatternDirections.Num() |
| 벽에 의해 광선이 잘리는지 | TracePattern 내부의 Hit 및 Ray.End |
| Capsule 최근접 거리 | FindDetectedPlayer 내부의 Radius, OnRay, OnCapsuleAxis |
| 플레이어가 각도 제한에 걸리는지 | GetTrackingAim의 OutAim과 Clamped |
| 추적 유예 및 각도 | UpdateRadar의 LostSightTime, CurrentAim |
| 경보 요청 | SetFocus, SyncSirenRequests, ASiren::SetTriggerActive |
| 실제 Mesh 렌더링 | SetupVisualMaterial, UpdateVisuals, ApplyInstanceTransforms |

`bDrawDebugRays`는 `ENABLE_DRAW_DEBUG` 가드 안에서 실제 종료점까지 Line을 그린다. 현재 UpdateVisuals() 내부에서 호출되므로 Dedicated Server에서는 그려지지 않는다. 이 Debug Line은 샘플 중심선이며 DetectionRadius나 플레이어 Capsule 전체 범위를 직접 표시하지는 않는다.

## 16. 현재 구현에서 고려할 제약과 개선 방향

아래 내용은 현행 기능과 구분된 개선 제안이며 이 문서 작업에서는 실제 C++ 수정은 수행하지 않았다.

| 항목 | 현행 제약 | 제안 |
| --- | --- | --- |
| 샘플링 사각지대 | 넓은 Filled/Grid라도 유한한 선분들의 집합 | 거리·반각에 따른 적응형 샘플링 또는 원하는 형태에 맞는 연속 기하 판정 검토 |
| 시간적 사각지대 | 현재 시점 Ray만 검사, 빠른 이동/긴 UpdateInterval 사이의 교차 누락 | 이전 방향과 현재 방향 사이 보간 또는 제한된 추가 검사, 측정 후 적용 |
| 시각/물리 판정 차이 | 두께 있는 실린더를 그리지만 환경 충돌은 중심 Line Trace, 표면 마크와 감지 반경도 별도 | BeamRadius와 DetectionRadius를 맞추고 필요한 경우 환경 Sweep 또는 별도 보정 검토 |
| 부분 노출 | Capsule 중심이 가려지면 탐지 및 추적이 제한됨 | 원하는 공정성에 따라 상·중·하 등의 복수 LOS 샘플 검토 |
| 추적 빨간 빔 | 광원에서의 중심 광선을 보여주며 플레이어 자체는 환경 Trace Ignore | 플레이어에 별도 타깃 마커가 필요하면 LOS와 정책에 맞춘 별도 렌더링 |
| 탐지 대상 | 살아있는 플레이어 Pawn만 허용, Enemy/일반 Actor 미탐지 | 인터페이스 및 감시 대상 정책을 분리하는 구조 검토 |
| AI 연동 | Siren 출력은 지원하지만 C++ AI 통지 없음 | 보안 경보 이벤트/AI 기억 시스템 연결 |
| 레벨 편집 편의 | PIE 전 실제 광선/스캔 범위 미표시 | Editor-only Debug Draw 또는 Component Visualizer |
| 퍼포먼스 | Radar마다 독립 갱신 및 다수 Trace, 획득 시 두 번 Trace 가능 | 다중 Radar 갱신 위상 분산, 중요도 기반 주기, 필요 시 예산 관리 서브시스템 |
| 런타임 설정 | 일부 값들은 캐시된 패턴/MID에 즉시 반영되지 않음 | 설정 변경과 Reset의 책임을 분리한 setter/dirty flag |
| 멀티플레이 | Authority 중심, 별도 시각화 Replication 없음 | 서버 Focus 판정/동기화, 클라이언트 실행 경로 설계 |
| 접근성 | Siren의 플래시 감소와 별개인 레이저 발광 | 옵션 연계 및 색 외 추가 피드백 검토 |

## 17. 소스 읽기 순서 및 결론

처음 코드를 볼 때 다음 함수 순서로 읽으면 이해하기 쉽다. 줄 번호는 분석 시점 LaserRadar.cpp 기준이다.

| 순서 | 함수 | 시작 줄 | 읽는 이유 |
| --- | --- | ---: | --- |
| 1 | ALaserRadar / BeginPlay | 96 / 124 | 컴포넌트 초기화 |
| 2 | Tick / UpdateRadar | 214 / 548 | 전체 실행 루프 |
| 3 | BuildPattern | 232 | 정규화된 패턴과 방향 생성 |
| 4 | EvaluateScan / StepAim / ApplyAim | 364 / 389 / 418 | 회전 및 추적 보간 |
| 5 | GatherPlayers / TracePattern | 427 / 473 | 플레이어 후보와 환경 차폐 |
| 6 | GetTrackingAim / HasClearSight / FindDetectedPlayer | 450 / 465 / 506 | Capsule 기하학 및 LOS 판정 |
| 7 | SetFocus / SyncSirenRequests | 593 / 617 | 추적 상태와 경보 연동 |
| 8 | SetupVisualMaterial / UpdateVisualColor / UpdateVisuals | 655 / 681 / 697 | MID와 레이저 메시 배치 |
| 9 | BreakObject / RestoreDestructibleObject / OnAfterLoad | 144 / 154 / 164 | 파괴, 상태 복구 및 저장 연동 |

정리하면 현재 LaserRadar의 역할은 환경 차폐를 고려한 **샘플 기반 레이저 경계 감시, Capsule 기하학을 이용한 플레이어 탐지, 제한 각도 내 추적, 경보 요청, 파괴·저장 연동**이다. 실제 레이저의 투영 범위와 보이는 표면 마크, 탐지 판정 범위는 별도의 수치와 계산으로 구성되므로 함께 조정해야 한다. 이 구조를 이용하면 플레이어가 레이저의 패턴과 움직임을 관찰하여 이동 경로를 선택하고, 경보를 피하거나 감시 장치를 파괴하는 플레이를 구성할 수 있다.
