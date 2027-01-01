# DestructibleWindow 시스템 분석

- 대상: FPS_BoranagaJin / Unreal Engine 5.7
- 분석일: 2026-12-21
- 범위: 현재 프로젝트의 C++ 코드 및 관련 애셋 파일 정적 확인. Blueprint 최종 설정, 머티리얼 그래프 및 PIE 화면은 직접 검증하지 않았다.
- 파라미터 기본값은 헤더와 생성자 기준이다. Blueprint/레벨 인스턴스의 오버라이드에 따라 달라질 수 있다.

## 1. 시스템 개요

`ADestructibleWindow`는 일반 파괴 가능 물체인 `ADestructibleObject`를 상속하며, 우주선 내부와 외부 진공을 구분하는 **압력 경계(pressure boundary)** 역할을 수행한다.

일반 파괴 물체와 가장 큰 차이는 유리창이 완전히 파괴되어도 액터 자체가 사라지지 않는다는 점이다. 창의 유리는 없어지지만 해당 창은 계속해서 공기가 빠져나가는 개구부로 기능한다.

| 상태 | 내구도 | Hole | 시각화 | 충돌 | 대기 영향 |
| --- | --- | --- | --- | --- | --- |
| 정상 | 양수 | 0개 | IntactMesh | 유지 | 창 누출 없음 |
| 부분 손상 | 양수 | 1~16개 가능 | IntactMesh + 선택적 Hole 머티리얼 | 전체 유리 충돌 유지 | Hole 개수에 비례하는 누출 |
| 완전 파괴 | 0 | 이전 배열 유지 가능 | IntactMesh 숨김, 파괴 메시 활성화 | 유리 충돌 제거 | 큰 누출 및 감압 흡인력 |
| 파편 정리 이후 | 0 | 파괴 상태 유지 | 파편 숨김 | 파편도 충돌 제거 | 압력에 따른 누출·흡인 지속 |
| 복구 | MaxHealth | 0개 | IntactMesh 복원 | 복원 | 누출 종료; 방 산소 자동 충전 없음 |

> **핵심:** 부분 손상의 Hole은 실제 메시나 물리 충돌 형상에 뚫린 구멍이 아니다. C++은 위치와 반경을 저장하고 옵션이 켜지면 머티리얼 파라미터로 전달한다. 유리 픽셀의 투명/마스킹 처리는 해당 데이터를 소비하는 머티리얼 또는 별도 Blueprint 구현의 책임이다.

### 1.1 클래스 관계

```mermaid
classDiagram
    AActor <|-- ADestructibleObject
    ADestructibleObject <|-- ADestructibleWindow
    AActor <|-- AOxygenVolume
    AOxygenVolume <|-- ARoom
    ADestructibleWindow --> AOxygenVolume : TargetVolume
    ADestructibleWindow *-- FWindowHole : Holes
    ADestructibleWindow --> UMaterialInstanceDynamic : HoleMaterials
    AOxygenVolume --> ADestructibleWindow : Windows
    UDecompressionSubsystem --> AOxygenVolume : Volumes
```

```text
ADestructibleWindow
└─ SceneRoot
   ├─ IntactMesh        : 정상 / 부분 손상 유리
   ├─ BrokenMesh        : 완전 파괴 후 Static Mesh
   ├─ FracturedMesh     : Chaos Geometry Collection
   ├─ FireAreaComponent : 부모 화재 컴포넌트 (창 기본 비활성)
   └─ BreachPoint       : 개구부 중심, +X는 우주 외부 방향
```

창은 기본적으로 `bSynchronizeMeshTransforms=true`로 설정하여 비활성 파괴 메시를 IntactMesh와 정렬한다. 시뮬레이션 중인 파편은 덮어쓰지 않는다. BreachPoint는 IntactMesh가 아닌 SceneRoot의 자식이므로, 유리 메시의 상대 위치를 변경했다면 개구부 중심도 별도로 맞춰야 한다.

## 2. 초기화 및 Room 등록

### 2.1 생성자와 생명주기

생성자에서는 MaxHealth/CurrentHealth=100, 화재 비활성, 파괴 후 액터 유지, 파편 표시 시간 1.5초, 무중력 Chaos 확산 모드 비활성을 설정한다. BreachPoint를 생성하고 게임 내 숨김 및 NavMesh 영향 없음으로 지정한다. IntactMesh는 WorldStatic이며 GameTraceChannel2, 3, 6을 Block하도록 설정한다.

`BeginPlay()` 순서:

1. ConfigurePersistentBoundary: 액터 수명을 무제한으로 설정하고 파편 충돌 정책을 구성.
2. Super::BeginPlay: 내구도를 MaxHealth로 초기화하고 파괴 메시 숨김.
3. RegisterWithVolume: 연결된 대기 볼륨에 창 등록.
4. RefreshHoleVisuals: 초기 Hole 상태를 MID/BP 이벤트에 반영.
5. Authority에서 유리가 PlayerProjectile 채널을 Block하지 않는다면 경고 출력.

EndPlay는 창 등록을 해제한다. PostActorCreated는 템플릿이 아닌 신규 인스턴스마다 InstanceID(GUID)를 생성한다.

### 2.2 TargetVolume

`TargetVolume`은 AOxygenVolume* 타입이다. 현재 통합 Room 클래스인 ARoom은 AOxygenVolume을 상속하므로 직접 지정 가능하다.

- 창의 TargetVolume을 지정하거나 Room의 RoomWindows 배열에 창을 추가한다.
- ARoom::BeginPlay는 RoomWindows를 검사하고 Window->SetTargetVolume(this)를 호출한다. 이미 다른 유효한 ARoom에 할당된 창은 경고를 출력하고 기존 연결을 보존한다.
- SetTargetVolume은 Authority 및 동일 World 여부 확인 후 이전 등록을 해제하고 새 볼륨에 등록한다. 창 BeginPlay 전이면 BeginPlay에서 등록된다.
- AOxygenVolume::Windows는 약한 참조의 TSet이다. 볼륨은 매 Tick 등록된 창의 누출 전도량을 합산한다.
- TargetVolume이 미지정된 경우 자동으로 주변 Room을 찾지 않는다. 내구도/Hole은 바뀌더라도 이 창으로 인한 Room 산소 감소, 가스 배출, 흡인력이 계산되지 않는다.

## 3. 피격 및 Hole 생성

### 3.1 전체 호출 흐름

```mermaid
flowchart TD
    A[Projectile / HitScan / AutoAim 실제 표면 충돌] --> B[ResolveBreachSurfaceImpact]
    B --> C{유효한 Hit?}
    C -- 아니오 --> X[잘못된 Hole 생성 방지]
    C -- 예 --> D[ApplyBreachSurfaceHit]
    D --> E[ReceiveDamageAtHit]
    E --> F{IntactMesh 피격?}
    F -- 아니오 --> X
    F -- 예 --> G[ReceiveDamageInternal]
    L[일반 ReceiveDamage] --> G
    G --> H[Bullet / Melee 및 ResolvePuncture 검사]
    H --> I[부모 ReceiveDamage로 내구도 1회 감소]
    I --> J{내구도 0?}
    J -- 예 --> K[BreakObject: 완전 파괴]
    K --> P[RefreshHoleVisuals]
    J -- 아니오 --> M{유효한 puncture 및 신규 Hole?}
    M -- 예 --> N[AddHole: 로컬 위치 및 반경 기록]
    N --> P
    M -- 아니오 --> Q[내구도만 감소]
```

### 3.2 Projectile 연결

AProjectile은 GasPipe와 DestructibleWindow를 breach surface로 분류한다. 물리 투사체, HitScan, AutoAim의 실제 표면 충돌 경로에서 ResolveBreachSurfaceImpact로 충돌을 검증한다. Sweep Hit가 유효하지 않으면 해당 컴포넌트 자체를 LineTrace한다.

ApplyBreachSurfaceHit는 FDamageParams에 실제 ImpactPoint, HitDirection, ImpactNormal(ImpulseDirection), DamageAmount 등을 기록하고 Window->ReceiveDamageAtHit(Damage, Hit)를 호출한다. 다른 피해 분기로 떨어지지 않도록 별도로 처리한다.

**일반적인 지속 탄흔 Decal도 중첩하지 않는다.** Projectile의 breach surface 분기는 충돌 효과·소리·피해를 처리하고 일반 충돌 분기로 떨어지지 않는다. Hole 머티리얼이나 BP 시각화가 없다면 일시적 효과만 나타나고 지속적인 구멍이 보이지 않을 수 있다.

### 3.3 ReceiveDamageInternal()

ReceiveDamage는 Hit 정보 없이, ReceiveDamageAtHit는 FHitResult를 전달해 내부 함수를 호출한다. 후자는 Hit.Component가 IntactMesh가 아니면 0을 반환한다.

1. Authority, CanBeDamagedByAI(파괴 가능, 미파괴, 내구도>0), 유한한 양수 피해량을 검사한다. 함수 이름과 달리 AI 전용 제한은 아니다.
2. Bullet 또는 Melee 피해만 ResolvePuncture로 Hole 후보를 검사한다.
3. 성공 시 Actual.ImpactPoint를 실제 접촉점으로 수정하고 HitDirection이 없으면 표면 노멀 반대 방향을 사용한다.
4. Super::ReceiveDamage(Actual)를 정확히 한 번 호출한다. 부모는 CurrentHealth = Max(0, CurrentHealth - DamageAmount)를 수행한다.
5. 내구도 0이면 가상 함수 BreakObject가 호출되므로 AddHole 분기는 실행되지 않는다.
6. 내구도가 남아 있고 유효한 puncture가 있으며 적용 피해량이 양수일 때 AddHole을 호출한다. 신규 구멍 추가에 성공했을 때만 RefreshHoleVisuals를 호출한다.

Bullet/Melee가 아니거나 puncture가 유효하지 않은 일반 Damage 호출도 내구도는 줄어들 수 있다. 내구도 감소와 Hole 생성은 독립적이다. 부모 반환값은 전달받은 피해량으로, 현재 내구도를 초과하면 실제 내구도 감소량과 다를 수 있다.

### 3.4 ResolvePuncture()

정확한 Hit가 있다면 다음 조건을 검사한다.

- Hit Component가 IntactMesh이고 bStartPenetrating=false.
- ImpactPoint와 ImpactNormal이 비정상 값이 아니며 노멀이 거의 0이 아님.

유효한 Hit가 없으면 DamageParams에서 접촉 위치를 복구한다.

- ImpactPoint는 IntactMesh 월드 AABB를 5cm 확장한 영역 안에 있어야 한다.
- 방향을 HitDirection → ImpulseDirection → DamageCauser에서 ImpactPoint로 향하는 벡터 순으로 구한다.
- ImpactPoint 양쪽 15cm 구간을 IntactMesh에 대해 직접 LineTrace한다. Complex, Simple 충돌 모드 각각에서 양방향 검사.
- 원래 ImpactPoint와 복구된 접촉점 거리 제곱이 25 이하(5cm 이하)인 경우만 인정한다.

이는 액터 중심을 임의로 사용하거나 프레임/파편 컴포넌트 피격으로 유리 Hole이 생기는 오류를 줄이는 설계다. 단, IntactMesh 자체가 프레임과 유리를 모두 포함한다면 Material Slot 또는 삼각형 종류까지 검사하지는 않는다.

### 3.5 AddHole(): 좌표와 반경

```cpp
// FWindowHole의 핵심 필드: 두 필드 모두 SaveGame
FVector LocalPosition = FVector::ZeroVector;
float LocalRadius = 2.f;

// AddHole의 좌표 변환
const FVector LocalPoint =
    IntactMesh->GetComponentTransform().InverseTransformPosition(ImpactPoint);
```

기준은 Actor 로컬이나 월드 공간이 아닌 **IntactMesh 로컬 공간**이다. 월드 위치 p_w, 메시의 월드 이동 T, 회전 R, 스케일 S에 대한 개념적 변환은 다음과 같다.

```text
p_w = T + R * (S ⊙ p_local)
p_local = S⁻¹ ⊙ (R⁻¹ * (p_w - T))
```

예: 회전 없음, 스케일 1, IntactMesh 월드 위치 (1000,200,50), 충돌점 (1002,230,70)이면 로컬 위치 (2,30,20)이다. 이후 창을 이동하거나 회전해도 로컬 공간을 기준으로 계산하는 머티리얼이라면 구멍도 따라간다.

- 최대 개수는 Clamp(MaxHoles,1,16).
- 기존 구멍과 새 중심의 3D 로컬 거리 제곱을 비교하여 거리 <= Max(0,HoleMergeDistance)이면 신규 등록을 거부한다. MergeDistance라는 이름이지만 중심/반경을 실제 병합하지 않는다.
- LocalRadius=Max(0.1,HoleRadius). 피해량이나 입사각에 따라 커지지 않는다.
- HoleRadius 변경은 새로 추가되는 Hole에 적용된다. 기존 Hole은 저장된 반경을 유지한다.
- 최대 개수 도달 및 중복 피격으로 AddHole이 실패해도 내구도는 감소한다.

## 4. RefreshHoleVisuals(): 실제 Hole 시각화의 핵심

소스: DestructibleWindow.cpp 221~245행 (분석 시점).

### 4.0 MID(Material Instance Dynamic)란?

#### 4.0.1 Material과 Material Instance

Unreal Engine의 **Material**은 메시의 표면이 어떻게 렌더링될지 정의하는 재질이다. Material Editor의 노드 그래프에서 Base Color, Roughness, Metallic, Normal, Opacity 등으로 최종 표면 표현을 결정한다. 머티리얼 그래프는 렌더링에 사용하는 셰이더 코드로 컴파일된다.

Material Instance는 원본 Material 또는 다른 Material Instance를 부모(Parent)로 참조하고, 부모가 노출한 파라미터를 오버라이드하여 서로 다른 표면을 표현하는 재질이다. 동일한 그래프를 여러 재질에서 상속받아 사용할 수 있으므로 파라미터 값만 다른 머티리얼을 매번 새로 작성할 필요가 없다.

예를 들어, 하나의 유리 Material M_Glass에서 색상, 거칠기, 투명도 등을 파라미터화하면 같은 그래프로 여러 종류의 유리를 표현할 수 있다.

| 종류 | C++ 클래스 | 생성 / 설정 | 게임 실행 중 변경 | 사용 예시 |
| --- | --- | --- | --- | --- |
| Material | UMaterial | Material Editor에서 그래프 작성 | 그래프 자체의 변경은 런타임 파라미터 갱신과 다르며 재컴파일 필요 | 유리의 기본 셰이더 |
| Material Instance Constant (MIC) | UMaterialInstanceConstant | 에디터에서 애셋으로 생성, 파라미터 설정 | 일반적인 게임플레이용 동적 변경은 MID 사용 | 투명 유리, 착색 유리 등 미리 설정한 변형 |
| Material Instance Dynamic (MID) | UMaterialInstanceDynamic | C++ 또는 Blueprint에서 런타임 생성 | Scalar/Vector/Texture 등 동적 파라미터 변경 가능 | 피격 자국, 파손 진행도, 점멸, 발광 변화 |

MID는 **이미 컴파일된 머티리얼의 동적 파라미터 값을 런타임에 수정할 수 있는 인스턴스**이다. 예를 들어 전등의 발광 세기, 캐릭터의 피격 색상, 유리의 구멍 위치 등이 게임 도중 변할 때 사용할 수 있다.

#### 4.0.2 MID의 계층 및 인스턴스별 독립성

```mermaid
flowchart TD
    A["M_GlassHole: Material (공통 그래프/셰이더)"] --> B["MI_GlassHole: Material Instance Constant (선택적)"]
    B --> C["Window A: 개별 MID_A"]
    B --> D["Window B: 개별 MID_B"]
    C --> E["HoleCount=2, 서로 다른 충돌 위치"]
    D --> F["HoleCount=0"]
```

위는 현재 구현에 적용할 수 있는 가상 애셋 이름의 예시이다. MID는 Material에서 직접 만들거나 MIC를 부모로 하여 생성할 수 있다. 두 창은 같은 부모 머티리얼과 셰이더를 참조하지만, 서로 다른 MID 객체를 사용하므로 파라미터 값이 독립적이다. Window A가 피격되어 MID_A의 값이 바뀌어도 MID_B나 원본 머티리얼 애셋의 설정은 바뀌지 않는다.

반대로 여러 메시가 **동일한 MID 객체 하나를 공유**하면 그 MID의 파라미터 수정이 공유하는 모든 메시의 표현에 영향을 줄 수 있다. 따라서 현재 창 구현은 각 창의 IntactMesh Material Slot에 개별 MID를 만들고 HoleMaterials 배열에 캐싱한다.

#### 4.0.3 런타임 파라미터란?

Material Graph에서 일반 Constant 노드를 사용하는 것만으로는 C++에서 이름을 지정해 값을 수정할 수 없다. 외부에서 변경할 값은 부모 Material에 Parameter 노드로 선언해야 한다.

| 파라미터 | 전달 데이터 | C++의 대표적인 설정 함수 |
| --- | --- | --- |
| Scalar Parameter | float 한 개 (예: 활성 Hole 개수) | SetScalarParameterValue |
| Vector Parameter | RGBA 네 성분 (예: 위치 XYZ와 반경) | SetVectorParameterValue |
| Texture Parameter | Texture 참조 (예: 손상 텍스처) | SetTextureParameterValue |
| Static Switch Parameter | 컴파일 시 결정되는 분기 | MID의 일반적인 런타임 값 변경 대상이 아님 |

파라미터는 부모 그래프에 맞는 이름과 타입으로 정의되어 있어야 하며 실제 Material 출력에 연결되어 있어야 한다. MID는 셰이더가 읽는 값을 바꾸는 것이지, 런타임에 새로운 Parameter 노드나 마스킹 연산을 자동으로 추가하는 기능이 아니다.

#### 4.0.4 현재 프로젝트의 C++ 사용 예시

DestructibleWindow가 사용하는 방식을 간단히 표현하면 다음과 같다.

```cpp
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

// 유효한 IntactMesh의 Slot 0을 사용한다고 가정한 설명용 예시.
UMaterialInstanceDynamic* MID = IntactMesh->CreateDynamicMaterialInstance(0);
if (IsValid(MID))
{
    MID->SetScalarParameterValue(TEXT("WindowHoleCount"), 1.0f);
    MID->SetVectorParameterValue(
        TEXT("WindowHole0"),
        FLinearColor(2.0f, 30.0f, 20.0f, 2.0f));
}
```

1. IntactMesh->CreateDynamicMaterialInstance(0)은 지정된 슬롯의 기존 Material을 기반으로 MID를 생성하고 해당 슬롯에 적용한다. 슬롯마다 다른 재질을 사용할 수 있으며 잘못된 슬롯이나 유효하지 않은 재질 등은 처리에 실패할 수 있으므로 반환값을 검사한다.
2. SetScalarParameterValue는 WindowHoleCount를 1로 설정한다.
3. SetVectorParameterValue는 WindowHole0의 RGBA에 로컬 중심 (2, 30, 20)과 반경 2를 저장한다.
4. 해당 그래프가 값을 읽고 5절의 거리 기반 마스크를 계산하면 특정 영역의 유리를 표시하지 않도록 할 수 있다.

위 코드는 개념 설명용이다. 현재 RefreshHoleVisuals의 실제 구현은 슬롯 0에 한정하지 않고 모든 슬롯을 순회하며 활성 개수와 16개의 Vector Parameter를 갱신한다. 변경하지 않는 슬롯의 기존 MID는 재사용한다.

Blueprint에서는 Create Dynamic Material Instance 노드로 반환된 MID를 변수에 저장하고 Set Scalar Parameter Value 또는 Set Vector Parameter Value 노드로 값을 변경하는 방법을 사용할 수 있다.

#### 4.0.5 CPU와 GPU 관점의 동작

```text
CPU / Game Thread
  창 충돌 → Holes 배열 변경 → MID의 파라미터 값 변경
                                  ↓ 렌더링 상태에 전달
GPU / 렌더링
  동일한 셰이더 그래프가 WindowHoleCount/WindowHole0..15 값을 읽음
  → 로컬 픽셀 위치와 구멍 중심 및 반경 비교
  → 해당 픽셀의 Opacity 또는 Opacity Mask 계산
```

MID의 장점은 기존에 정의된 동적 파라미터 값만 바꾸므로 일반적인 값 갱신마다 새 셰이더를 컴파일할 필요가 없다는 점이다. 대신 인스턴스 객체 생성, 파라미터 업데이트, 렌더링 상태 전달 등의 비용은 존재한다. 실제 GPU의 픽셀 단위 거리 계산 비용은 머티리얼 그래프 구성에 의해 결정된다.

현재 창은 MID를 매 프레임 새로 생성하지 않고 HoleMaterials에 저장해 재사용한다. 피격으로 새 Hole이 생성되거나 복구/로드 등의 특정 상태 변경이 발생할 때만 갱신하는 구조이다.

#### 4.0.6 수명 관리 및 SaveGame과의 관계

MID는 런타임 UObject이며 일반적인 Material Instance Constant 애셋처럼 에디터에서 별도로 저장해 놓고 영구적으로 수정하는 대상이 아니다.

현재 구현에서 HoleMaterials는 다음과 같은 런타임 배열이다.

```cpp
UPROPERTY(Transient)
TArray<TObjectPtr<UMaterialInstanceDynamic>> HoleMaterials;
```

UPROPERTY에 의해 UObject 참조가 추적되고, Transient로 인해 해당 배열은 저장할 창의 영구 상태와 구분된다. 창을 저장했다가 로드할 때는 MID 자체를 복원하는 것이 아니라 SaveGame Hole 데이터를 기반으로 RefreshHoleVisuals에서 유효한 MID를 재사용하거나 생성하고 파라미터를 다시 설정한다.

> 정리: Holes = 게임플레이의 원본 데이터, MID = 렌더링에 사용하는 인스턴스별 파라미터 전달 수단, Material Graph = 데이터를 통해 실제 픽셀을 표현하는 셰이더 로직이다. MID만으로 물리 메시 또는 충돌 형상에 구멍이 생기지는 않는다.

공식 참고 자료: [Epic Games — Instanced Materials (Unreal Engine 5.7)](https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-materials-in-unreal-engine?application_version=5.7).

### 4.1 역할

RefreshHoleVisuals는 구멍을 직접 생성하는 함수가 아니라 **CPU의 게임플레이 상태(Holes)를 GPU에서 읽을 수 있는 개별 동적 머티리얼 파라미터로 전달하는 함수**이다.

```mermaid
flowchart LR
    A["ImpactPoint (World)"] --> B["InverseTransformPosition (IntactMesh)"]
    B --> C["Holes: LocalPosition + LocalRadius"]
    C --> D["RefreshHoleVisuals"]
    D --> E["각 Material Slot의 MID"]
    E --> F["WindowHoleCount / WindowHole0..15"]
    F --> G["사용자 작성 Material Graph / Shader"]
    G --> H["픽셀 거리 검사: Mask / Opacity / 균열 표현"]
    D --> I["BP_OnWindowDamageStateChanged"]
```

C++에 구현된 부분은 MID에 값을 설정하는 단계(F)와 Blueprint 이벤트(I)까지다. G~H는 그 값을 소비하는 실제 머티리얼을 작성했을 때의 처리 경로이며 자동으로 생성되지 않는다.

### 4.2 함수 상세 분석

#### ① Dedicated Server에서 시각화 실행 방지

```cpp
if (GetNetMode() == NM_DedicatedServer) return;
```

렌더링이 필요 없는 전용 서버에서는 MID 생성과 파라미터 설정, 함수 마지막의 BP 이벤트까지 생략한다. 내구도, 구멍 데이터 및 누출은 별도 코드에서 관리된다.

#### ② 옵션 및 컴포넌트 검사

```cpp
if (bUseHoleMaterialParameters && IsValid(IntactMesh))
```

bUseHoleMaterialParameters의 C++ 기본값은 **false**이다. 이 옵션을 켜지 않으면 MID 쪽에 데이터를 전달하지 않는다. 단, Dedicated Server가 아니라면 마지막 Blueprint 이벤트는 옵션과 무관하게 호출된다.

#### ③ 재질 슬롯마다 MID 배열 유지

```cpp
if (HoleMaterials.Num() != IntactMesh->GetNumMaterials())
    HoleMaterials.SetNum(IntactMesh->GetNumMaterials());
```

IntactMesh의 각 슬롯마다 MID 참조를 저장한다. 유리 전용 슬롯을 지정하는 기능은 없다. 예를 들어 슬롯이 3개라면 세 슬롯 모두 순회한다. HoleMaterials는 UPROPERTY(Transient)이므로 런타임 참조만 보관하며 저장하지 않는다.

#### ④ 최초 갱신 또는 재질 교체 시 MID 생성

```cpp
if (!IsValid(HoleMaterials[Slot]) ||
    IntactMesh->GetMaterial(Slot) != HoleMaterials[Slot].Get())
{
    HoleMaterials[Slot] = IntactMesh->CreateDynamicMaterialInstance(Slot);
}
UMaterialInstanceDynamic* MID = HoleMaterials[Slot].Get();
if (!MID) continue;
```

기존 MID가 해당 슬롯에 남아 있으면 재사용하고 없거나 재질이 교체되었으면 새 MID를 만든다. MID는 인스턴스별 파라미터를 변경할 수 있으므로 같은 원본 머티리얼을 사용하는 Window A의 피격 데이터가 Window B에 공유되지 않는다.

MID를 만든다고 원본 Material Graph가 자동 수정되는 것은 아니다. 원본 그래프에 필요한 파라미터와 그 데이터를 사용하는 연산이 있어야 한다.

#### ⑤ 활성 구멍 수 전달

```cpp
const int32 Count = bDestroyed ? 0 : FMath::Min(Holes.Num(), 16);
MID->SetScalarParameterValue(TEXT("WindowHoleCount"),
                             static_cast<float>(Count));
```

- Scalar Parameter 이름은 WindowHoleCount.
- 값의 범위 0~16.
- 완전 파괴 상태라면 이전 Hole 배열이 남아 있어도 Count=0을 전달한다.

#### ⑥ 위치 XYZ와 반경을 RGBA에 패킹

```cpp
for (int32 I = 0; I < 16; ++I)
{
    const FLinearColor Value = I < Count
        ? FLinearColor(Holes[I].LocalPosition.X,
                       Holes[I].LocalPosition.Y,
                       Holes[I].LocalPosition.Z,
                       Holes[I].LocalRadius)
        : FLinearColor(0.f, 0.f, 0.f, 0.f);

    MID->SetVectorParameterValue(
        FName(*FString::Printf(TEXT("WindowHole%d"), I)), Value);
}
```

고정 이름인 WindowHole0, WindowHole1, …, WindowHole15를 사용한다. FVector와 float를 하나의 4채널 Vector Parameter로 전달한다.

| 채널 | 실제 데이터 | 의미 |
| --- | --- | --- |
| R | LocalPosition.X | 메시 로컬 X좌표 |
| G | LocalPosition.Y | 메시 로컬 Y좌표 |
| B | LocalPosition.Z | 메시 로컬 Z좌표 |
| A | LocalRadius | 메시 로컬 반경 |

FLinearColor이지만 이 데이터는 색상이 아니다. 음수 또는 1보다 큰 값도 정상이다. RGB를 0~1로 Clamp하거나 255로 나누면 위치가 달라진다. A 역시 불투명도가 아니라 반경이다.

예를 들어 두 번 피격되었다고 가정하면:

| 파라미터 | 값 |
| --- | --- |
| WindowHoleCount | 2.0 |
| WindowHole0 | (2, 30, 20, 2) |
| WindowHole1 | (2, -40, 15, 2) |
| WindowHole2~15 | (0, 0, 0, 0) |

비활성 슬롯을 매번 0으로 초기화하는 이유는 복구/로드 이후 예전 MID 값이 남지 않도록 하기 위해서다. 머티리얼에서도 Count와 반경을 기준으로 비활성 슬롯을 제외해야 한다.

#### ⑦ BP 확장 이벤트 호출

```cpp
BP_OnWindowDamageStateChanged();
```

BlueprintImplementableEvent로 선언되어 있으며 C++ 본문은 없다. BP에서 이벤트를 구현하면 Holes, GetHoleCount(), IsWindowBroken() 등을 이용해 Decal, Niagara, Crack Overlay 등을 별도로 처리할 수 있다.

현재 C++에는 이벤트의 실제 시각 구현이 정의되어 있지 않다. 피격 이외에도 초기화·완전 파괴·복구·로드에서 호출되므로 BP 구현 시 기존 시각 요소가 중복되지 않도록 전체 상태 기준으로 갱신해야 한다.

### 4.3 호출 시점과 성능

| 호출 지점 | 처리 |
| --- | --- |
| BeginPlay | 초기 Hole 데이터 전달, 필요시 MID 생성 |
| ReceiveDamageInternal → AddHole 성공 | 신규 Hole 및 전체 파라미터 갱신 |
| BreakObject | 활성 Count=0 전달 |
| RestoreDestructibleObject | Holes.Reset 후 모두 0으로 갱신 |
| OnAfterLoad | 검증된 저장 데이터 재적용 |

내구도만 감소했거나 병합 거리/개수 제한으로 AddHole이 실패했다면 재질을 다시 갱신하지 않는다. 창 자체는 부모 클래스에서 Tick을 비활성화한다. 이 CPU 갱신은 이벤트 기반이며 재질 슬롯 M개당 M × (1 Scalar + 16 Vector) 설정을 수행한다. 실제 머티리얼에서 매 픽셀 16개 구멍을 검사할 때 드는 GPU 비용은 별개로 고려해야 한다.

## 5. 실제 Hole을 머티리얼에서 구현하는 원리

> 이 절은 C++의 현재 파라미터 규약에 따라 구현할 수 있는 **머티리얼 작성 예시**다. 기존 프로젝트에 완성된 그래프를 확인하여 설명한 것이 아니다.

### 5.1 로컬 공간의 거리 기반 마스크

표면의 현재 픽셀 위치를 IntactMesh 로컬 공간 P로 변환하고 구멍 i의 중심 C_i와 반경 r_i를 읽는다.

```text
C_i = WindowHole[i].RGB
r_i = WindowHole[i].A

d_i = |P - C_i|
H_i(P) = 1  if (i < WindowHoleCount) AND (r_i > 0) AND (d_i < r_i)
         0  otherwise

HoleMask(P) = max(H_0(P), H_1(P), ... , H_15(P))
KeepMask(P) = 1 - HoleMask(P)
```

여러 구멍의 합집합을 Max 연산으로 계산한다. 거리 제곱을 사용하면 sqrt를 계산하지 않고 dot(P-C_i,P-C_i) < r_i²로 확인할 수 있다.

```text
               IntactMesh 표면 (로컬 단면)
          ┌──────────────────────────┐
          │              • P3        │ P3: 반경 밖 → 유리 유지
          │       ╭────╮             │
          │       │ •C │• P2         │ P2: 반경 밖 → 유리 유지
          │       │ P1•│             │ P1: 반경 안 → 투명/마스킹
          │       ╰────╯             │
          └──────────────────────────┘
                 거리 d = |P - C|
```

아래 HLSL은 마스크 계산 원리를 보여주는 유사 코드다. Holes[]가 엔진에서 자동으로 제공되는 배열은 아니며 Custom Node 등의 입력으로 16개 벡터를 개별 연결해야 한다.

```hlsl
float HoleMask = 0.0;

[unroll]
for (int i = 0; i < 16; ++i)
{
    float4 H = Holes[i]; // WindowHole0 ... WindowHole15
    if (i < WindowHoleCount && H.w > 0.0)
    {
        float3 delta = LocalPixelPosition - H.xyz;
        float inside = (dot(delta, delta) < H.w * H.w) ? 1.0 : 0.0;
        HoleMask = max(HoleMask, inside);
    }
}

return 1.0 - HoleMask; // 1 = 유리 유지, 0 = 구멍
```

### 5.2 Material Editor 구성 예시

1. 기존 유리 머티리얼의 색상, 굴절, 투명도 설정을 보존하도록 복사본을 준비한다.
2. 정확한 이름의 Scalar Parameter WindowHoleCount(기본 0)와 Vector Parameter WindowHole0~WindowHole15(기본 RGBA 0,0,0,0)를 생성한다.
3. 픽셀 위치를 Absolute World Position과 World → Local 위치 변환 등으로 IntactMesh 로컬 공간에 맞춘다. Object Position WS는 오브젝트 중심이지 픽셀 위치가 아니며, UV를 로컬 XYZ와 직접 비교해서도 안 된다.
4. 각 Vector Parameter에서 Component Mask RGB와 A로 중심과 반경을 분리한다.
5. 활성 Hole에 대해 거리 기반 마스크를 계산하고 전체 KeepMask를 얻는다.
6. 실제 유리 머티리얼의 Blend Mode에 맞는 출력에 연결한다.
   - **Masked:** KeepMask를 Opacity Mask에 반영하여 구멍 부분 픽셀을 버린다. 일반 반투명 유리와는 다른 렌더링 특성을 가진다.
   - **Translucent 계열:** 기존 유리 Opacity에 KeepMask를 곱하여 구멍 부분을 투명하게 만든다. 투과/굴절/표면 반사 설정에 따라 Opacity 이외의 경로도 별도로 마스킹해야 깨끗한 구멍이 보인다.
   - **Opaque:** 마스크만 계산해서는 투명한 구멍이 발생하지 않는다. 불투명 탄흔/크랙을 표현하거나 다른 Blend Mode로 변경해야 한다.
7. 실제 유리 슬롯에 해당 Material 또는 그 Instance를 지정한 후 창의 Use Hole Material Parameters를 켠다.
8. PIE에서 Hole 생성·이동/회전·최대 개수·저장/로드·복구를 검증한다.

```mermaid
flowchart TD
    W[Absolute World Position] --> T[World to Local 위치 변환]
    V[WindowHole_i] --> R[RGB: 중심]
    V --> A[A: 반경]
    T --> S[Subtract: P - C]
    R --> S
    S --> D[Length 또는 Dot Product]
    D --> Q[반경과 비교]
    A --> Q
    C[WindowHoleCount: 활성 여부] --> M[활성 구멍 마스크]
    Q --> M
    M --> F[16개 마스크의 Max]
    F --> K[OneMinus: KeepMask]
    K --> O[Opacity Mask 또는 기존 Opacity와 Multiply]
```

### 5.3 유리의 두께, 방향, 스케일

현재 C++은 Hole 중심과 반경만 전달한다. ImpactNormal, 입사각, 관통 깊이, 균열 텍스처 방향 등은 저장하지 않는다.

- 얇은 단면 유리: 3D 거리 검사로 원형 구멍을 표현할 수 있다.
- 두꺼운 유리: 3D 중심 거리로 계산하면 반대편 면까지 제거되지 않을 수 있다. 로컬 YZ 평면이 유리 면이고 X가 두께 방향이라면 P.yz와 C.yz만 비교하는 2D 투영 마스크로 두께 방향 원통형 구멍을 표현할 수 있다. 실제 메시 축에 맞춰야 한다.
- 균열 가장자리: 거리 기반 링, 노이즈, Crack Texture, 색/거칠기/노멀 변화를 추가할 수 있다. C++은 이를 자동으로 생성하지 않는다.
- LocalRadius=2는 로컬 2단위이다. 단위 스케일 1이면 월드 반경 약 2cm, 균일 스케일 2이면 약 4cm가 되고 비균일 스케일이면 타원/타원체가 된다. HoleMergeDistance도 로컬 공간 값이다.
- 프레임과 유리의 슬롯이 분리되어 있다면 마스크는 유리 그래프에서만 사용해야 프레임 표현까지 사라지는 것을 방지할 수 있다.

### 5.4 시각적 Hole과 물리적 Hole의 차이

RefreshHoleVisuals/AddHole에는 Static Mesh 정점/삼각형 삭제, Boolean 절삭, Collision Mesh 국부 갱신, Hole별 Decal/Particle Component 생성, 발사체 관통 예외 등의 코드가 없다.

머티리얼 픽셀을 올바르게 마스킹해 구멍이 보이더라도 완전 파괴 전에는 총알과 캐릭터를 막는 IntactMesh 충돌이 유지된다. 공기 유출은 충돌 형상의 빈 공간을 물리적으로 추적하는 대신 Holes.Num()에 기반한 별도 시뮬레이션으로 처리한다. 실제 관통이 필요하면 충돌 형상 또는 Projectile의 구멍 판정 로직을 별도 설계해야 한다.

### 5.5 현재 프로젝트에서 확인한 애셋

| 파일/애셋 | 정적 확인 결과 |
| --- | --- |
| Content/BORANAGA/Objects/Window/BP_DestructibleWindow.uasset | DestructibleWindow를 부모로 하는 BP 존재. SM_Win_Frame_A 참조 문자열 확인 |
| Content/StarterBundle/ModularSci_Int/Meshes/SM_Win_Frame_A.uasset | M_Glass, MI_Pipes_A_Dark, MI_Trims_B 참조 확인 |
| Content/StarterBundle/ModularSci_Int/Materials/M_Glass.uasset | Material/Opacity 관련 이름 확인. WindowHole 파라미터 이름 미확인 |

Content 폴더의 5,775개 .uasset 앞 256 KiB(일반적인 패키지 이름 테이블을 포함하는 영역)를 ASCII 및 UTF-16LE로 검사했으나 WindowHoleCount, WindowHole0, BP_OnWindowDamageStateChanged, bUseHoleMaterialParameters 문자열과 일치하는 애셋은 검출되지 않았다. Source/Tools/Config 검색에서도 WindowHole 이름을 소비하는 별도의 머티리얼 생성 코드는 확인되지 않았다.

**해석:** Hole 데이터와 MID 전송 인터페이스는 구현되어 있지만 이를 소비하는 전용 머티리얼 애셋은 확인되지 않았다. C++ 기본 옵션도 false이므로 구멍 데이터가 증가하고 산소가 줄어들더라도 구멍 자체가 표시되지 않을 가능성이 있다.

이는 바이너리 문자열 확인이며 전체 바이너리 디코딩, Unreal Editor 머티리얼/Blueprint 그래프, 레벨 오버라이드 및 렌더링 결과를 검사한 것은 아니다. 에디터에서 실제 장착 Material, 옵션, 노드 연결 및 PIE 결과를 확인해야 한다.

> **2026-12-21 갱신:** 위 파라미터를 소비하는 전용 머티리얼 M_GlassHole과 인스턴스 MI_GlassHole을 추가했다. 구현 내용은 [14절](#14-hole-머티리얼-구현-m_glasshole--mi_glasshole)을 참고한다.

## 6. 완전 파괴와 복구

### 6.1 BreakObject()

자식 클래스는 Authority, bDestroyed, bIsDestructible을 검사하고 ConfigurePersistentBoundary를 호출한 뒤 부모 BreakObject를 수행한다.

- bDestroyed=true, CurrentHealth=0, 화재 중지.
- 설정된 BreakEffect(Niagara) 및 BreakSound가 있으면 재생.
- IntactMesh 숨김, 시뮬레이션 중지, 충돌 NoCollision.
- DestructionMeshType에 따른 BrokenMesh(StaticMesh) 또는 FracturedMesh(GeometryCollection) 표시 및 파괴. StaticMesh 파편은 유효한 StaticMesh 애셋이 있을 때만 물리 시뮬레이션하고, GC는 Rest Collection이 필요하다.
- 자식 구현에서도 IntactMesh NoCollision을 명시하고 RefreshHoleVisuals를 호출해 Count=0을 전달한다.

ConfigurePersistentBoundary는 bDestroyActorAfterBreak=false와 SetLifeSpan(0)을 강제한다. bIgnorePawnCollisionOnDebris=true이면 BrokenMesh와 FracturedMesh에서 ECC_Pawn, GameTraceChannel2, GameTraceChannel6을 Ignore하도록 설정한다.

기본 1.5초 후 부모 HideBrokenMesh가 파편을 숨기며 충돌·물리 시뮬레이션을 제거한다. 그러나 액터와 Room 등록 정보는 남기 때문에 누출은 계속된다.

### 6.2 RestoreDestructibleObject()

Authority에서 부모 복구 기능을 실행한 다음 Holes.Reset 및 RefreshHoleVisuals를 호출한다.

- 내구도 MaxHealth, bDestroyed=false, 파편 및 타이머 초기화.
- IntactMesh 가시성 및 QueryAndPhysics 충돌 복원.
- Hole 배열과 MID 파라미터 초기화, 누출 0으로 복귀.

방 산소 가용량을 초기값으로 되돌리지는 않는다. LifeSupportConductance 또는 별도 산소 재충전 로직의 역할이다. 부모 코드에는 Geometry Collection의 개별 파편 Transform이 SetSimulatePhysics(false)만으로 완전히 초기화되지 않는다는 주석이 있으므로 동일 창의 수리 후 Chaos 재파괴는 별도 확인해야 한다.

## 7. 공기 누출 모델 및 Room 연동

### 7.1 GetLeakConductance()

등록된 대기 볼륨에 제공하는 누출 전도량 L [m³/s]:

```text
L_window = max(0, BrokenLeakConductance)               if bDestroyed
           max(0, HoleLeakConductance) × Holes.Num()    otherwise
```

| 상태 | 기본 전도량 (m³/s) |
| --- | ---: |
| 정상 | 0 |
| Hole 1개 | 0.35 |
| Hole 4개 | 1.4 |
| Hole 16개 | 5.6 |
| 완전 파괴 | 35 |

정상 대기압 기준의 등가 공기 유출 부피율이다. 실제 유출 항은 압력에 비례한다. **HoleRadius는 L 계산에 사용되지 않는다.** 반경을 2배로 키워도 같은 개수이면 누출은 동일하다. 실제 면적 πr²의 기체 유량을 계산하는 것이 아닌 개수 기반의 게임플레이 모델이다.

### 7.2 AOxygenVolume의 산소 및 압력

방의 모든 창의 L을 합산한다. P는 0~1 정규화 산소 가용량이자 압력비로, 일정한 공기 조성을 가정한다. P=1은 정상 호흡 가능 대기, P=0은 진공이다. 실제 산소 분압/기체 성분을 따로 계산하지 않는다.

RoomBounds의 월드 반절 길이 E=(Ex,Ey,Ez) [cm]로부터 부피 V를 얻는다.

```text
V = max(0.01, 8 × Ex × Ey × Ez / 1,000,000) [m³]

L = 창들의 누출 전도량 합계
S = max(0, LifeSupportConductance)
dP/dt = (S × (1 - P) - L × P) / V

P_eq = S / (L + S)
P_next = P_eq + (P_current - P_eq) × exp(-(L + S) × Δt / V)
```

L+S=0이면 상태 유지. LifeSupport가 없으면 P(t)=P0 × exp(-L × t / V)이다. 산소 및 압력이 0에 가까워짐에 따라 흡인력도 감소한다.

예시: 기본 RoomBounds 반절 길이 (250,250,150)cm, 스케일 1인 방(V=75m³), 공급 없음, 초기 P=1, 단일 창, 다른 Room과 산소 교환 없음으로 가정한다.

| 상태 | L | P=0.5 도달 시간 (V × ln(2)/L) |
| --- | ---: | ---: |
| Hole 1개 | 0.35 | 약 148.5초 |
| Hole 4개 | 1.4 | 약 37.1초 |
| 완전 파괴 | 35 | 약 1.49초 |

실제 레벨의 방 크기, 스케일, LifeSupport, Room 전파 등에 따라 결과는 달라진다.

AOxygenVolume::ApplySuffocation은 산소 가용량이 SuffocationThreshold(0.3) 미만일 때 Pawn의 호흡 위치가 방 내부이며 주 볼륨이 일치하는 대상에게 Suffocation 피해를 적용한다. 기본 2~18 DPS이며 산소 부족 정도에 따라 선형 증가한다. 창 자체의 직접 피해는 아니다.

### 7.3 ARoom의 가스 배출과 비상 대응

ARoom은 산소 시스템을 상속하며 독성 가스의 배출에도 같은 누출 전도량을 사용한다.

```text
GasRemovalRate = max(0, VentilationRate)
                 + (L / V) × max(0, BreachGasClearanceMultiplier)
```

BreachGasClearanceMultiplier 기본값은 3. L이 클수록 Room의 가스가 더 빠르게 제거된다. 현재 가스 제거 항에는 별도의 압력비 배수가 없으며 공급되는 가스도 별도로 적분한다.

비상 대응 조건은 다음 중 하나이다.

- 양수 가스 농도가 EmergencyGasThreshold(0.35) 이상.
- 산소 시뮬레이션이 활성화되어 있고 산소 가용량이 EmergencyOxygenThreshold(0.55) 미만.
- 등록 창 중 하나라도 완전 파괴됨.

따라서 완전 파괴 시 산소가 충분한 순간이라도 경보가 시작될 수 있다. 기본적으로 경보 및 3초 카운트다운 후 문 닫기를 요청하고, 문이 없다면 AlarmOnly 상태가 된다. 영구 잠금 옵션은 기본 false. 문과 Siren의 실제 동작은 ARoom 상태머신이 담당한다.

## 8. 감압 흡인력 원리

### 8.1 GetPullAcceleration()

부분 손상은 Hole이 많더라도 흡인력 벡터를 반환하지 않는다. 완전 파괴된 창에서만 가속도를 계산한다.

```text
O = BreachPoint 월드 위치
n = BreachPoint ForwardVector (+X, 외부 방향)
P = 대상 위치
v = P - O
Axial = dot(v, n)
Radial = v - n × Axial
d = |v|
```

```text
     방 내부 (Axial <= 0)              외부 (Axial > 0)

     캐릭터 ● ───→
                  ╲        창 개구부       외부 출구 구간
                    ───→  [ O ] ─────────→ ● 물체
                          BreachPoint     +X = n
```

가속도 반환 조건:

- bDestroyed=true, 유효한 BreachPoint/World/Victim, PressureRatio>0.
- 거리 d<PullRange.
- Axial<=0이면 bInsideRoom이어야 함.
- Axial>0이면 Axial<ExteriorPullDistance이고 |Radial|<=OpeningRadius여야 함.
- bCheckPullOcclusion=true인 경우 대상에서 개구부 중심으로 PullOcclusionChannel Trace. 창 자신과 Victim을 무시하되 다른 장애물에 막히면 0을 반환한다.

```text
Range = max(1, PullRange)
Near = clamp(FullStrengthDistance, 1, Range)
t = clamp((Range - d) / max(1, Range - Near), 0, 1)
Falloff = t²
ExitFade = 1                                  (Axial <= 0)
         = 1 - Axial/max(1, ExteriorPullDistance) (Axial > 0)

Direction = normalize(O + n × 75cm - P)        (내부)
          = n                                  (외부)

Acceleration = Direction × max(0, MaxPullAcceleration)
                         × clamp(PressureRatio, 0, 1)
                         × Falloff × ExitFade  [cm/s²]
```

일반적으로 Range-Near가 1cm 이상일 때 Near 이내는 거리 감쇠가 1이다. 내부에서는 창 중심보다 75cm 외부인 지점을 향하고 외부에서는 +X로 계속 밀어낸다. 외부에서 창 쪽으로 다시 당기지 않도록 한 설계다.

예: 기본값에서 내부 거리 975cm, 압력비 1, 장애물 없음이면 t=(1800-975)/(1800-150)=0.5, Falloff=0.25, 가속도 크기는 875cm/s²이다. 압력이 0.5면 437.5cm/s²가 된다.

### 8.2 대상별 적용

창은 가속도만 반환하고 실제 이동은 다른 시스템이 처리한다.

| 대상 | 적용 경로 |
| --- | --- |
| Player | UPlayerMovementComponent::UpdateDecompressionVelocity → UDecompressionSubsystem → AOxygenVolume → Window. 별도 DecompressionVelocity 적분 및 반대 방향 입력에 따른 저항 |
| Enemy 등 ACharacter | AOxygenVolume::ApplyPull. EnemyDriftVelocities 감쇠 적분 및 속도 상한, SafeMoveUpdatedComponent / SlideAlongSurface로 이동 |
| 물리 물체 | AOxygenVolume::ApplyPull. 가속도/진행방향 속도 상한 적용, AddForce(...,true) 또는 SkeletalMesh AddForceToAllBodiesBelow |

여러 창의 가속도를 합산할 수 있다. 볼륨이 겹치면 DecompressionSubsystem은 해당 위치를 포함하는 가장 작은 부피의 주 볼륨을 선택한다. 외부 후보 검색 여유 거리는 파괴 창의 ExteriorPullDistance+OpeningRadius(기본 400cm). AOxygenVolume은 기본 0.1초마다 후보를 갱신하고 물리/AI 적용은 매 프레임 수행한다. 산소 가용량이 0.001 이하이면 볼륨의 흡인은 중지한다.

창 자체에는 우주 외부로 완전히 이탈한 플레이어를 즉시 사망시키거나 충돌·이탈 피해를 직접 적용하는 전용 로직은 없다. 별도 환경/이동/피해 시스템과 구분해야 한다.

## 9. 파라미터 레퍼런스

### 9.1 DestructibleWindow 고유 파라미터

UE 길이 단위는 일반적인 cm 기준이지만 Hole의 위치/반경/병합 거리는 메시 로컬 공간이다. 헤더의 ClampMin/Max 메타데이터는 편집 제약이며 모든 런타임 값의 검증을 보장하는 것은 아니다.

| Category | 파라미터 | 타입 | 기본값 | 효과 |
| --- | --- | --- | --- | --- |
| Window·Components | BreachPoint | UArrowComponent* | 생성 | 개구부 중앙, +X는 우주 방향 |
| Window·Atmosphere | TargetVolume | AOxygenVolume* | 미지정 | Actor 인스턴스의 누출 대상 Room |
| Window·Atmosphere | HoleLeakConductance | float | 0.35 | 구멍당 등가 공기 유출 [m³/s], >=0 |
| Window·Atmosphere | BrokenLeakConductance | float | 35 | 완전 파괴 전도량 [m³/s], >=0 |
| Window·Damage | MaxHoles | int32 | 16 | 신규 등록 상한 1~16 |
| Window·Damage | HoleRadius | float | 2 | 신규 Hole 로컬 반경, >=0.1. 누출량에는 미사용 |
| Window·Damage | HoleMergeDistance | float | 3 | 중심 간 이 거리 이하인 경우 신규 등록 거부, >=0 |
| Window·Damage | Holes | TArray<FWindowHole> | 비어 있음 | 저장 가능한 Hole 위치/반경 배열, 읽기 전용 상태 |
| Window·Damage | bIgnorePawnCollisionOnDebris | bool | true | 파편의 지정 Pawn/Player 등 채널 Ignore 처리 |
| Window·Visual | bUseHoleMaterialParameters | bool | false | MID에 Hole 정보 전달 |
| Window·Pull | PullRange | float | 1800 | 흡인 거리 [cm], >=1 |
| Window·Pull | MaxPullAcceleration | float | 3500 | 최대 흡인 가속도 [cm/s²], >=0 |
| Window·Pull | FullStrengthDistance | float | 150 | 거리 감쇠 근거리 기준 [cm], >=1 |
| Window·Pull | ExteriorPullDistance | float | 250 | 외부 힘의 축방향 범위 [cm], 0이면 외부 힘 없음 |
| Window·Pull | OpeningRadius | float | 150 | 외부 출구 corridor의 횡방향 반경 [cm], >=1 |
| Window·Pull | bCheckPullOcclusion | bool | true | 장애물 감압 경로 차폐 검사 |
| Window·Pull | PullOcclusionChannel | ECollisionChannel | ECC_Visibility | 차폐 검사 채널 |

FWindowHole의 LocalPosition은 기본 ZeroVector, LocalRadius는 기본 2이며 두 필드 모두 BlueprintReadOnly, SaveGame이다.

HoleMaterials는 Transient MID 캐시이며 RegisteredVolume은 실제 등록된 볼륨의 TWeakObjectPtr이다. 런타임 관리 상태로 직접 튜닝하지 않는다.

### 9.2 부모 클래스 상속 파라미터

| 이름 | Window C++ 기본값 | 설명 |
| --- | --- | --- |
| MaxHealth | 100 | 완전 파괴까지 버틸 내구도 |
| CurrentHealth / CurrentDurability | 100 / BeginPlay에서 동기화 | CurrentHealth가 실제 내구도, Durability는 미러 |
| bIsDestructible | true | 파괴 가능 여부 |
| bDestroyed | false | 완전 파괴 상태, SaveGame |
| bBrokenMeshHidden | false | 파편 숨김 상태, SaveGame |
| DestructionMeshType | StaticMesh | StaticMesh 교체 / GeometryCollection 파괴 |
| BreakImpulse | 1500 | StaticMesh 파편 충격량 |
| FractureDamageRadius | 100 | Chaos Strain 적용 반경 |
| FractureStrain | 500000 | Chaos 외부 Strain |
| FractureImpulseStrength | 1500 | 일반 Chaos 충격량 |
| BrokenMeshLifeTime | 1.5초 | 파편 정리 타이머 |
| bHideBrokenMeshAfterDelay | true | 이후 파편 표시/충돌/물리 제거 |
| bDestroyActorAfterBreak | false (강제) | 창 자체는 계속 누출원으로 유지 |
| bSynchronizeMeshTransforms | true | 비활성 파괴 메시를 IntactMesh와 정렬 |
| BreakEffect / BreakSound | 미지정 | 완전 파괴 이펙트/소리 |
| bCanBurn / bCanIgniteFromDamage | false / false | 기본 창은 화재 기능 비활성 |
| bUseZeroGravityFracture | false | 부모 무중력 파편 확산 비활성 |
| bFreezeFragmentsAfterSpread | false | 확산 후 고정 비활성 |

무중력 파편 모드를 따로 활성화하면 FragmentSpreadSpeed=600, FragmentAngularSpeed=2, FragmentSpreadDuration=1.5초, FragmentUpdateInterval=0.05초, FragmentStartDelay=0.05초가 기본값이다. 감압 흡인과는 별개 기능이다. 부모의 화재 파라미터도 상속되나 창의 기본 bCanBurn=false로 일반 창에서는 사용되지 않는다.

### 9.3 연관 Room / 이동 파라미터

| 소유 | 이름 | 기본값 | 의미 |
| --- | --- | --- | --- |
| AOxygenVolume | InitialOxygenConcentration | 1 | 초기 정규화 산소/압력 |
| AOxygenVolume | OxygenConcentration | 1 | 실제 런타임 값, SaveGame |
| AOxygenVolume | LifeSupportConductance | 0 | 대기 공급 [m³/s] |
| AOxygenVolume | SuffocationThreshold | 0.3 | 질식 임계값 |
| AOxygenVolume | MinSuffocationDamagePerSecond | 2 | 최소 DPS |
| AOxygenVolume | MaxSuffocationDamagePerSecond | 18 | 최대 DPS |
| AOxygenVolume | DamageInterval | 0.2초 | 질식 피해 적용 주기 |
| AOxygenVolume | CandidateRefreshInterval | 0.1초 | 후보 탐색 간격 |
| AOxygenVolume | bSearchAllObjectChannelsForPhysics | true | 물리 후보 탐색 채널 확장 |
| AOxygenVolume | MaxPhysicsPullAcceleration | 5000 | 물리 가속도 상한 [cm/s²] |
| AOxygenVolume | MaxPhysicsOutflowSpeed | 1800 | 물리 유출 가속 제어 속도 [cm/s] |
| AOxygenVolume | EnemyMaxPullSpeed | 850 | AI 드리프트 속도 상한 [cm/s] |
| AOxygenVolume | EnemyPullDamping | 3 | AI 드리프트 감쇠 |
| AOxygenVolume | bDrawDebugBounds | false | 경계, 산소, Leak 디버그 |
| ARoom | VentilationRate | 0.015 | 기본 가스 환기 계수 |
| ARoom | BreachGasClearanceMultiplier | 3 | 창 누출과 가스 배출의 연계 계수 |
| ARoom | bEnableEmergencyResponse | true | 비상 대응 활성 |
| ARoom | EmergencyOxygenThreshold | 0.55 | 비상 산소 기준 |
| ARoom | EmergencyGasThreshold | 0.35 | 비상 가스 기준 |
| ARoom | EmergencyDoorCloseDelay | 3초 | 출입문 자동 폐쇄 전 대기 |
| ARoom | bPermanentlyLockEmergencyDoors | false | 영구 잠금 요청 |
| Player 이동 | MaxDecompressionSpeed | 500 | 감압 드리프트 속도 상한 [cm/s] |
| Player 이동 | DecompressionDamping | 4 | 감압 이동 감쇠 |
| Player 이동 | CounterInputPullScale | 0.65 | 흡인 반대 방향 입력 시 가속도 비율 |

## 10. Save / Load

Holes는 SaveGame UPROPERTY이며 LocalPosition과 LocalRadius도 SaveGame 필드다. 부모의 CurrentHealth, MaxHealth, bDestroyed, bBrokenMeshHidden 등과 함께 저장된다.

OnAfterLoad의 순서:

1. ConfigurePersistentBoundary.
2. 부모 OnAfterLoad: 내구도, 파괴/정상 상태, 메시 가시성/충돌, 파편 타이머 등의 복원.
3. 비정상 위치 또는 유한하지 않거나 0 이하의 반경을 가진 Hole 제거.
4. Hole 배열 16개 초과 시 16개로 제한. MaxHoles가 16 미만이어도 로드에서는 더 작은 상한까지 강제하지 않는다.
5. 볼륨 등록 갱신.
6. RefreshHoleVisuals: 복원된 데이터를 런타임 MID/BP에 적용.

MID와 등록용 약한 포인터는 저장하지 않고 런타임에 재구성한다. TargetVolume에는 SaveGame 지정이 없으므로 배치된 창의 연결은 레벨/Room 인스턴스 설정에 의존한다. OxygenConcentration은 AOxygenVolume이 독립적으로 저장·복원한다.

## 11. 에디터 설정 및 테스트 가이드

1. BP_DestructibleWindow의 IntactMesh 및 유리/프레임 Material Slot 구성을 확인한다.
2. 완전 파괴에 사용할 BrokenMesh 또는 FracturedMesh를 할당하고 DestructionMeshType을 맞춘다.
3. BreachPoint를 실제 개구부 중심에 배치하고 +X를 우주 외부 방향으로 설정한다.
4. TargetVolume 또는 Room의 RoomWindows 배열에서 연결한다.
5. IntactMesh가 PlayerProjectile을 Block하고 적절한 충돌 형상을 가진지 확인한다.
6. 부분 손상 시각 표현을 원하면 5절의 파라미터 규약을 구현한 머티리얼을 유리 슬롯에 지정하고 Use Hole Material Parameters를 활성화한다.
7. PIE에서 다음 항목을 확인한다. 가스 공급, 타 Room 전파, LifeSupport 등의 영향을 배제한 단순한 테스트 맵부터 진행하는 것을 추천한다.

| 테스트 | 예상 결과 (C++ 및 파라미터 규약 기준) |
| --- | --- |
| 최초 유효한 Bullet/Melee 피격, 내구도 남음 | 내구도 감소, Holes=1, 정확한 로컬 충돌 좌표/반경 저장 |
| Material 옵션 비활성 | 데이터 및 누출 동작, MID의 자동 Hole 표시 없음 |
| 전용 머티리얼과 옵션 활성 | WindowHoleCount 및 Vector Parameter 갱신, 구현한 그래프의 구멍 표시 |
| 같은 지점 또는 병합 거리 이내 재피격 | 내구도 감소, 구멍 개수 유지 |
| 서로 떨어진 유효한 피격 | Hole 개수 증가, 기본 Hole당 0.35m³/s 누출 증가 |
| MaxHoles 도달 | 등록만 중지, 내구도 감소 유지 |
| 같은 원본 머티리얼을 사용하는 두 창 피격 | MID에 의해 창별 Hole 데이터 독립 |
| 창 이동/회전 | 올바른 로컬 좌표 그래프에서 구멍도 함께 이동 |
| 완전 파괴 전 시각적 구멍을 조준 | 기존 유리 충돌이 유지되어 실제 관통 구멍은 아님 |
| 내구도 0 | 유리 숨김/충돌 제거, 파편, Count=0, 누출량 증가·조건부 흡인 |
| 파편 수명 1.5초 경과 | 파편 숨김·물리 정지, 창 액터/누출 유지 |
| 복구 | 내구도 회복, Holes=0, 유리와 충돌 복원, 누출 종료, 산소 즉시 보충 없음 |
| 저장/로드 | Hole 및 파괴 상태 복원, 정상 창의 Hole 시각화 갱신 |

## 12. 현재 구현의 주의점 및 개선 후보

| 관찰 내용 | 확인 / 개선 방향 |
| --- | --- |
| 가장 중요: MID 옵션 기본 false 및 전용 파라미터를 소비하는 애셋 미확인 | Material Editor의 WindowHoleCount, WindowHole0~15와 BP 옵션 우선 확인 |
| IntactMesh의 모든 재질 슬롯에 MID 생성 | 유리 전용 슬롯 인덱스/목록 지정 시 불필요한 MID 및 업데이트 비용 감소 |
| 시각적 Hole과 충돌이 독립 | 실제 관통 판정을 원하면 별도 충돌/투사체 로직 설계 |
| HoleMergeDistance는 추가 거부만 수행 | 실제 균열 확대가 필요하면 중심/반경 병합 설계 |
| HoleRadius와 누출 전도량 독립 | 면적 또는 피해량 기반 누출이 필요하면 모델 개선 |
| 프레임이 같은 IntactMesh일 경우 구분 불가 | 유리 컴포넌트 분리 또는 표면/재질 ID 필터 |
| 런타임 옵션을 끌 때 기존 MID 값 초기화 경로 없음 | 동적 전환이 필요하면 원래 머티리얼 복원/Count=0 및 명시적 Refresh 처리 |
| BP_OnWindowDamageStateChanged가 모든 Health 변경 때 호출되지 않음 | 내구도 표시용 일반 피해 이벤트는 별도로 고려 |
| ReceiveDamageInternal 진입 시 LogTemp Error를 매번 출력 | 디버깅 종료 후 로그 수준 조정/제거 검토 |
| 충돌 채널 번호와 일부 주석 불일치 | Config/DefaultEngine.ini 기준 Channel2=Player, Channel3=PlayerProjectile, Channel6=ItemPickup. AOxygenVolume 일부 주석에 Channel6=Enemy라고 되어 있으나 실제 설정이 다르므로 Enemy의 실제 Object Type으로 확인 |
| 멀티플레이 시각 동기화 미보장 | Holes의 ReplicatedUsing/OnRep 및 관련 상태 복제 경로가 정의되어 있지 않음. Authority 검사와 Dedicated Server 시각화 생략만으로 클라이언트 동기화가 완성되지 않음 |
| Chaos 파편 완전 재사용 | 부모 주석대로 개별 파편 Transform의 수리/재파괴 시 복원 경로 확인 필요 |

위 개선 후보는 분석 결과이며 C++이나 uasset에 적용한 내용은 아니다.

## 13. 분석 소스 및 함수 인덱스

Docs 디렉터리 기준 상대 경로:

- [DestructibleWindow.h](../Source/FPS_BoranagaJin/Public/Objects/DestructibleWindow.h), [DestructibleWindow.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleWindow.cpp) — 창 전체 시스템.
- [DestructibleObject.h](../Source/FPS_BoranagaJin/Public/Objects/DestructibleObject.h), [DestructibleObject.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleObject.cpp) — 부모 내구도, 파괴, 화재, 저장.
- [Projectile.cpp](../Source/FPS_BoranagaJin/Private/Items/Projectile/Projectile.cpp) — ResolveBreachSurfaceImpact, ApplyBreachSurfaceHit, HandlePhysicalBreachSurfaceImpact, HitScan 및 AutoAim 관련 충돌 분기.
- [OxygenVolume.h](../Source/FPS_BoranagaJin/Public/Objects/Atmosphere/OxygenVolume.h), [OxygenVolume.cpp](../Source/FPS_BoranagaJin/Private/Objects/Atmosphere/OxygenVolume.cpp) — 창 등록, 압력 적분, 질식, AI/물리 흡인.
- [DecompressionSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Objects/Atmosphere/DecompressionSubsystem.cpp) — 볼륨 찾기 및 흡인 가속도 합산.
- [Room.h](../Source/FPS_BoranagaJin/Public/Objects/Room.h), [Room.cpp](../Source/FPS_BoranagaJin/Private/Objects/Room.cpp), [RoomPropagation.cpp](../Source/FPS_BoranagaJin/Private/Objects/RoomPropagation.cpp) — 창 배정, 가스 배출, 비상 대응, Room간 교환.
- [PlayerMovementExternal.cpp](../Source/FPS_BoranagaJin/Private/Characters/Player/PlayerMovementExternal.cpp) — 플레이어 감압 이동.
- [DefaultEngine.ini](../Config/DefaultEngine.ini) — Collision Channel 정의.

| DestructibleWindow.cpp 함수 | 분석 시점 시작 행 |
| --- | ---: |
| PostActorCreated | 33 |
| ShouldSimulateBrokenStaticMesh | 41 |
| ConfigurePersistentBoundary | 46 |
| BeginPlay / EndPlay | 65 / 76 |
| SetTargetVolume / RegisterWithVolume / UnregisterFromVolume | 82 / 90 / 97 |
| ReceiveDamage / ReceiveDamageAtHit | 103 / 108 |
| ResolvePuncture | 115 |
| ReceiveDamageInternal | 151 |
| AddHole | 174 |
| BreakObject | 187 |
| RestoreDestructibleObject | 197 |
| OnAfterLoad | 207 |
| RefreshHoleVisuals | 221 |
| GetLeakConductance | 247 |
| GetExteriorQueryMargin | 253 |
| GetPullAcceleration | 258 |

## 14. Hole 머티리얼 구현 (M_GlassHole / MI_GlassHole)

- 작업일: 2026-12-21 (1차: 원형 구멍, 2차: 총알 관통 형태의 불규칙한 구멍 + 금, 3차: 유리 두께가 느껴지는 구멍 안쪽 단면 벽)
- 목적: RefreshHoleVisuals가 MID로 넘기는 `WindowHoleCount`, `WindowHole0~15`를 실제로 읽어 유리에 구멍을 그리는 머티리얼을 만든다.
- 작업 방식: 에디터 Python(`MaterialEditingLibrary`)을 헤드리스 커맨드릿으로 실행해 M_Glass를 복제하고 노드를 추가했다. C++ 코드와 원본 M_Glass는 수정하지 않았다.
- 1차 결과: 원형 구멍이 PIE에서 정상 동작하는 것을 사용자가 확인했다. 다만 모양이 단조로워 2차에서 실제 총알 자국처럼 바꿨다. 2차 테스트 후 구멍이 종이처럼 평면으로 보인다는 피드백이 있어 3차에서 유리 단면 벽을 추가했다. 아래는 3차 기준이다.

### 14.1 생성한 애셋

| 애셋 | 경로 | 내용 |
| --- | --- | --- |
| M_GlassHole | `/Game/BORANAGA/Objects/Window/Materials/M_GlassHole` | M_Glass 복제본 + Hole/Crack 그래프 |
| MI_GlassHole | `/Game/BORANAGA/Objects/Window/Materials/MI_GlassHole` | 부모 M_GlassHole인 Material Instance Constant. BP_DestructibleWindow IntactMesh 슬롯 3에 지정됨 |

원본 M_Glass의 설정은 그대로 유지된다: Blend Mode Translucent, Two Sided, Translucency Lighting Mode Surface(Forward Shading), Refraction Method Index Of Refraction, 기존 파라미터 ColorGlass, Opacity(0.05), Specular(10), Roughness, FresnelFalloff, Refraction.

2·3차 작업에서는 M_GlassHole을 같은 경로에 다시 생성하고 MI_GlassHole은 지우지 않고 부모만 다시 연결했다. 따라서 BP_DestructibleWindow에 지정된 MI_GlassHole 참조와 MI의 오버라이드(HoleDepthLimit = 20)는 그대로 유지된다.

### 14.2 결과 미리보기

![Hole crack preview](Images/GlassHoleCrack_Preview.png)

위 이미지는 아래 HLSL과 같은 식을 Python(numpy)으로 옮겨 평면 위 구멍 4개(반경 3, 기본 파라미터)를 그린 것이다. 시선은 유리 노멀에서 약 45° 기울어진 방향(오른쪽 위에서 내려다봄)으로 두었고, 구멍 아래·왼쪽에 보이는 청록색 띠가 3차에서 추가한 단면 벽이다. 엔진 화면 캡처가 아니다. 해시 함수의 부동소수점 정밀도가 GPU(float)와 numpy(double)에서 달라 같은 위치라도 무늬가 정확히 같지는 않지만, 모양의 성격(불규칙한 구멍, 깨진 테두리, 방사형 금, 거미줄 금, 가지 금)은 같다.

### 14.3 구멍 모양을 만드는 원리

모든 계산은 픽셀 셰이더의 Custom 노드 `WindowHoleCrack` 하나에서 한다. 텍스처는 쓰지 않는다. 구멍마다 무늬가 다르도록 **구멍 중심 좌표로 만든 시드(seed)** 로 난수를 뽑는다. 같은 구멍은 항상 같은 무늬이므로 저장/로드 후에도 모양이 바뀌지 않는다.

```mermaid
flowchart TD
    A[픽셀 로컬 위치 P, 로컬 노멀 N] --> B[유리 평면 2D 좌표계 T, B]
    H[WindowHole i: 중심 C, 반경 R] --> S[시드 S = hash 중심 + CrackSeed]
    B --> P2["p = (dot(P-C, T), dot(P-C, B))<br/>극좌표 ρ, θ"]
    S --> O1[불규칙한 구멍 외곽선]
    S --> O2[깨진 테두리 Chip]
    S --> O3[방사형 금 N개]
    S --> O4[거미줄 금: 이웃 금 사이 현]
    S --> O5[가지 금]
    P2 --> O1 & O2 & O3 & O4 & O5
    S --> O6[단면 벽: 시선 방향 시차]
    V[로컬 카메라 벡터, GlassThickness] --> O6
    O1 --> R1[R: Hole]
    O6 --> R4[A: Wall]
    O3 & O4 & O5 --> R2[G: Crack]
    O2 --> R3[B: Chip]
```

1. **유리 평면 좌표계.** 1차 버전은 3D 구 거리라서 원형만 가능했다. 금을 그리려면 각도가 필요하므로, 픽셀의 로컬 노멀 N으로 평면 위 두 축 T, B를 만들고 구멍 중심까지의 벡터를 2D 좌표 p로 바꾼다. Two Sided 유리의 앞면과 뒷면에서 무늬가 뒤집히지 않도록 N의 부호를 가장 큰 성분이 양수가 되게 맞춘다.
   - 노멀 방향 거리 `|dot(P-C, N)|`가 `HoleDepthLimit + 0.25R`보다 크면 그 구멍을 건너뛴다. 같은 메시의 다른 유리판에 무늬가 번지는 것을 막는다. 두께 방향으로는 원통처럼 동작하므로 두꺼운 유리도 앞뒤가 함께 뚫린다(5.3절의 두께 문제 해결).
2. **불규칙한 구멍.** 반경을 각도의 함수로 만든다. `R(θ) = R × (1 + Irregularity × (노이즈7 × 0.9 + 노이즈19 × 0.45))`. 노이즈7, 노이즈19는 원을 7칸, 19칸으로 나눠 칸마다 난수를 두고 직선 보간한 값이라 외곽선이 둥글지 않고 각진 파편 모양이 된다.
3. **깨진 테두리(Chip).** 구멍 바깥쪽 `HoleChipWidth × R` 정도의 띠를 반투명하게 만든다. 원을 13칸으로 나눈 계단형 난수로 칸마다 폭이 달라 조각이 떨어져 나간 느낌을 준다.
4. **방사형 금.** `CrackCount`개의 금을 거의 균등한 각도로 뿌리고 각도에 ±40% 난수를 준다. 금마다 길이는 `CrackLength × R`의 35~100%다. 금을 따라 `0.8R` 간격으로 좌우 오프셋 난수를 두고 직선 보간해 지그재그 꺾은선을 만든다. 끝으로 갈수록 가늘어지고 흐려진다.
5. **거미줄 금.** 이웃한 두 방사형 금 사이를 같은 반지름의 직선(현)으로 잇는다. 원이 아닌 다각형 고리가 되어 실제 유리의 동심원 균열과 비슷하다. 두 금이 그 반지름까지 닿을 때만, 70% 확률로 그린다. `CrackRingCount`가 고리 수다.
6. **가지 금.** `CrackBranchChance` 확률로 금 중간(25~65% 지점)에서 17~43° 꺾인 짧은 금이 갈라진다.
7. **단면 벽(유리 두께).** 메시의 유리는 두께가 없는 한 장의 면이다. 그래서 두께가 `GlassThickness`인 유리판이 있다고 가정하고 시차(parallax)로 안쪽 벽을 흉내 낸다.
   - 앞면에서 구멍 안으로 들어간 시선은 뒷면에 닿을 때까지 평면 방향으로 `Shift = -V₂ × GlassThickness / |V·N|`만큼 이동한다. V는 로컬 카메라 벡터, V₂는 그 평면 성분이다. 정면에서 보면 0이고 비스듬할수록 커진다.
   - 그 경로를 6단계로 나눠 각 점이 **같은 불규칙 외곽선** 밖으로 나가는지 검사한다. 나간다면 시선이 뒷면에 닿기 전에 깨진 유리의 단면에 부딪힌 것이므로 그 픽셀을 벽으로 칠한다.
   - 일찍 부딪힐수록(얕은 곳일수록) 밝게, 깊을수록 최대 40% 어둡게 해서 깊이감을 준다.
   - 결과적으로 시선 반대편 가장자리에 초승달 모양의 벽이 보이고, 카메라가 움직이면 벽의 폭과 위치가 따라 바뀐다. 실제 판유리 단면처럼 약간 청록색으로 칠한다.
   - 비용은 구멍 안 픽셀에서만 외곽선 계산 6번이다.
8. **안티앨리어싱.** 픽셀 크기 `Px = max(|ddx(P)|, |ddy(P)|)`를 루프 밖에서 구한다. 선 폭이 픽셀보다 가늘면 굵기를 픽셀 크기로 두고 진하기를 `CrackWidth / Px`만큼 낮춘다. 멀리서 보면 금이 깜빡이지 않고 자연스럽게 옅어진다.

출력은 float4이다.

| 채널 | 의미 | 사용처 |
| --- | --- | --- |
| R = Hole | 1이면 유리가 없는 구멍 | Opacity·Specular 제거, Refraction 1 |
| G = Crack | 금 선 | Opacity·Base Color를 Crack 값으로 |
| B = Chip | 깨진 테두리 | Opacity·Base Color·Roughness를 Rim 값으로 |
| A = Wall | 구멍 안쪽 단면 벽(0.6~1, 깊을수록 어두움) | 구멍이어도 Opacity·Base Color·Specular를 Wall 값으로 되살림 |

Crack과 Chip은 마지막에 `× (1 - Hole)`을 해서 구멍 안에는 그리지 않는다.

### 14.4 그래프 연결

```mermaid
flowchart LR
    WP[Absolute World Position] --> TP[Transform Position<br/>World → Local]
    VN[VertexNormalWS] --> TV[Transform Vector<br/>World → Local]
    CV[CameraVectorWS] --> TC[Transform Vector<br/>World → Local]
    TC --> CU
    TP --> CU[Custom: WindowHoleCrack]
    TV --> CU
    HD[WindowHoleCount, WindowHole0..15] --> CU
    PR[Hole / Hole Rim / Crack 파라미터] --> CU
    CU --> MH[R: Hole] --> K[OneMinus: Keep]
    CU --> MC[G: Crack]
    CU --> MB[B: Chip]
    CU --> MW[A: Wall]
```

| 출력 | 원본 M_Glass | M_GlassHole |
| --- | --- | --- |
| Opacity | Opacity | `Lerp(Lerp(Lerp(Opacity, HoleEdgeOpacity, Chip), CrackOpacity, Crack) × (1 - Hole), HoleWallOpacity, Wall)` |
| Base Color | ColorGlass | `Lerp(Lerp(Lerp(ColorGlass, HoleEdgeColor, Chip), CrackColor, Crack), HoleWallColor × Wall, Wall)` |
| Roughness | Roughness | `Lerp(Roughness, HoleEdgeRoughness, Chip)` |
| Specular | Specular | `Specular × Lerp(1 - Hole, 1, Wall)` |
| Refraction | FeatureLevelSwitch(Fresnel Lerp) | `Lerp(기존 값, 1.0, Hole)` |

**Opacity만 0으로 만들지 않은 이유:** Translucent + Surface 조명 모드에서는 Opacity가 0이어도 Specular 반사가 남고, Refraction(IOR)이 1이 아니면 배경이 굴절되어 보인다. 원본 Opacity가 0.05로 낮고 Specular가 10으로 높아서 이 유리의 "보이는 성분"은 사실상 반사와 굴절이다. 그래서 구멍 영역에서는 Opacity, Specular를 0으로, Refraction을 IOR 1로 함께 보낸다.

**금과 테두리를 밝게 칠하는 이유:** 원본 유리가 거의 투명해서 구멍만 뚫으면 잘 보이지 않는다. 실제로도 깨진 유리의 금은 빛을 산란시켜 하얗게 보이므로 Opacity를 올리고 밝은 색을 준다.

### 14.5 Custom 노드 HLSL

입력: `LocalPos`, `LocalNormal`, `LocalCameraVector`, `GlassThickness`, `HoleCount`, `RadiusScale`, `EdgeSoftness`, `HoleIrregularity`, `DepthLimit`, `ChipWidth`, `CrackLength`, `CrackCount`, `CrackWidth`, `CrackJitter`, `BranchChance`, `RingCount`, `CrackSeed`, `H0`~`H15`. 출력 타입 Float4. Vector Parameter는 **RGBA 핀**을 연결해야 반경(A)까지 전달된다.

```hlsl
// WindowHoleCrack: R = Hole (glass removed), G = Crack lines, B = Chipped/frosted rim, A = Hole wall (fake glass thickness).
// Hole data follows ADestructibleWindow::RefreshHoleVisuals: WindowHoleN.rgb = IntactMesh local center, .a = local radius.
// The pattern is built in a 2D frame on the glass plane (from the pixel normal), seeded per hole by its center.
#define WH_HASH(x) frac(sin((x) * 12.9898) * 43758.5453)
#define WH_LINE(W, Dist) (saturate((0.5 * max((W), Px) - (Dist)) / Px + 0.5) * saturate((W) / Px))
float4 H[16];
H[0] = H0;  H[1] = H1;  H[2] = H2;  H[3] = H3;
H[4] = H4;  H[5] = H5;  H[6] = H6;  H[7] = H7;
H[8] = H8;  H[9] = H9;  H[10] = H10; H[11] = H11;
H[12] = H12; H[13] = H13; H[14] = H14; H[15] = H15;
const float TAU = 6.28318530718;

// Plane frame. Canonical normal sign so both faces of the two-sided glass get the same pattern.
float3 N = normalize(LocalNormal);
float3 AN = abs(N);
float Dom = (AN.x >= AN.y && AN.x >= AN.z) ? N.x : ((AN.y >= AN.z) ? N.y : N.z);
N *= (Dom < 0.0) ? -1.0 : 1.0;
float3 Up = (abs(N.z) < 0.99) ? float3(0, 0, 1) : float3(1, 0, 0);
float3 T = normalize(cross(Up, N));
float3 B = cross(N, T);

// Pixel footprint in local units (computed outside the loops for valid derivatives).
float Px = max(max(length(ddx(LocalPos)), length(ddy(LocalPos))), 1e-4);

// Parallax for the fake glass thickness: the view ray that passes the front surface inside the
// hole travels this far across the plane before reaching the back surface.
float3 V = normalize(LocalCameraVector);
float2 V2 = float2(dot(V, T), dot(V, B));
float2 Shift = -V2 * (max(GlassThickness, 0.0) / max(abs(dot(V, N)), 0.15));

float Count = min(HoleCount, 16.0);
int Rays = (int)clamp(CrackCount, 0.0, 16.0);
int Rings = (int)clamp(RingCount, 0.0, 4.0);
float RaysF = max((float)Rays, 1.0);
float Reach0 = max(CrackLength, 1.0);
float HoleM = 0.0;
float Crack = 0.0;
float Chip = 0.0;
float Wall = 0.0;

[loop]
for (int i = 0; i < 16; ++i)
{
    if ((float)i >= Count) break;
    float R = H[i].w * max(RadiusScale, 0.0);
    if (R <= 0.0) continue;
    float3 D = LocalPos - H[i].xyz;
    if (abs(dot(D, N)) > max(DepthLimit, 0.0) + R * 0.25) continue;   // other panes of the same mesh
    float2 P = float2(dot(D, T), dot(D, B));
    float Rho = length(P);
    float Reach = R * Reach0;
    if (Rho > Reach + R) continue;

    float S = frac(dot(H[i].xyz, float3(0.1031, 0.1030, 0.0973)) + CrackSeed * 0.618034 + (float)i * 0.137);
    float Theta = atan2(P.y, P.x);
    float A = Theta / TAU + 0.5;

    // Jagged hole outline: two octaves of piecewise-linear noise around the circle.
    float L1 = A * 7.0;  float K1 = floor(L1);
    float J1 = lerp(WH_HASH(S * 31.0 + fmod(K1, 7.0)), WH_HASH(S * 31.0 + fmod(K1 + 1.0, 7.0)), frac(L1));
    float L2 = A * 19.0; float K2 = floor(L2);
    float J2 = lerp(WH_HASH(S * 47.0 + fmod(K2, 19.0)), WH_HASH(S * 47.0 + fmod(K2 + 1.0, 19.0)), frac(L2));
    float HoleR = R * (1.0 + HoleIrregularity * ((J1 - 0.5) * 0.9 + (J2 - 0.5) * 0.45));
    float Aa = max(Px, EdgeSoftness);
    float Hm = 1.0 - saturate((Rho - HoleR) / Aa + 0.5);
    HoleM = max(HoleM, Hm);

    // Hole wall: march the view ray through the thickness. If it leaves the (same) jagged outline
    // before the back surface, the ray hits the broken edge of the glass. Earlier exit = brighter.
    if (Hm > 0.0 && GlassThickness > 0.0)
    {
        [unroll]
        for (int k = 1; k <= 6; ++k)
        {
            float Fk = (float)k / 6.0;
            float2 Q = P + Shift * Fk;
            float Aq = atan2(Q.y, Q.x) / TAU + 0.5;
            float Lq1 = Aq * 7.0;  float Kq1 = floor(Lq1);
            float Jq1 = lerp(WH_HASH(S * 31.0 + fmod(Kq1, 7.0)), WH_HASH(S * 31.0 + fmod(Kq1 + 1.0, 7.0)), frac(Lq1));
            float Lq2 = Aq * 19.0; float Kq2 = floor(Lq2);
            float Jq2 = lerp(WH_HASH(S * 47.0 + fmod(Kq2, 19.0)), WH_HASH(S * 47.0 + fmod(Kq2 + 1.0, 19.0)), frac(Lq2));
            float Rq = R * (1.0 + HoleIrregularity * ((Jq1 - 0.5) * 0.9 + (Jq2 - 0.5) * 0.45));
            float Out = saturate((length(Q) - Rq) / Aa + 0.5);
            Wall = max(Wall, Out * Hm * (1.0 - 0.4 * Fk));
        }
    }

    // Chipped (frosted) rim: stepped noise gives flake-like chunks.
    float L3 = A * 13.0; float K3 = floor(L3);
    float J3 = WH_HASH(S * 59.0 + fmod(K3, 13.0));
    float ChipR = HoleR + R * ChipWidth * (0.35 + 0.9 * J3);
    Chip = max(Chip, saturate((ChipR - Rho) / max(ChipR - HoleR, 1e-3)) * (0.55 + 0.45 * J2));

    float Base = WH_HASH(S * 71.0) * TAU;
    float Seg = R * 0.8;
    [loop]
    for (int j = 0; j < Rays; ++j)
    {
        float Fj = (float)j;
        float Ang = Base + (Fj + (WH_HASH(S * 83.0 + Fj * 1.37) - 0.5) * 0.8) * TAU / RaysF;
        float2 Dir = float2(cos(Ang), sin(Ang));
        float2 Nor = float2(-Dir.y, Dir.x);
        float Len = Reach * (0.35 + 0.65 * WH_HASH(S * 97.0 + Fj * 2.71));
        float Along = dot(P, Dir);

        // Radial crack: zig-zag polyline that tapers and fades at the tip.
        if (Along > R * 0.5 && Along < Len)
        {
            float Tt = Along / Seg; float Kk = floor(Tt);
            float Off = lerp(WH_HASH(S * 101.0 + Fj * 3.3 + Kk * 0.71), WH_HASH(S * 101.0 + Fj * 3.3 + (Kk + 1.0) * 0.71), frac(Tt)) - 0.5;
            Off *= CrackJitter * R * saturate(Along / (R * 2.0));
            float W = CrackWidth * (1.0 - 0.6 * saturate(Along / Len));
            float Line = WH_LINE(W, abs(dot(P, Nor) - Off)) * saturate((Len - Along) / (R * 0.75));
            Crack = max(Crack, Line);
        }

        // Concentric (spider-web) chords between this crack and the next one.
        float Fn = (float)((j + 1) % Rays);
        float AngN = Base + (Fj + 1.0 + (WH_HASH(S * 83.0 + Fn * 1.37) - 0.5) * 0.8) * TAU / RaysF;
        float LenN = Reach * (0.35 + 0.65 * WH_HASH(S * 97.0 + Fn * 2.71));
        float2 DirN = float2(cos(AngN), sin(AngN));
        [loop]
        for (int m = 0; m < Rings; ++m)
        {
            float Fm = (float)m;
            float Rs = R * (1.7 + Fm * 1.5 + WH_HASH(S * 151.0 + Fm) * 0.8) * (1.0 + (WH_HASH(S * 157.0 + Fm * 7.3 + Fj * 0.37) - 0.5) * 0.3);
            if (Rs < min(Len, LenN) * 0.9 && WH_HASH(S * 163.0 + Fm * 3.7 + Fj * 0.91) >= 0.3)
            {
                float2 E1 = Dir * Rs;
                float2 E = DirN * Rs - E1;
                float Tc = saturate(dot(P - E1, E) / max(dot(E, E), 1e-6));
                Crack = max(Crack, WH_LINE(CrackWidth * 0.6, length(P - E1 - E * Tc)));
            }
        }

        // Optional side branch splitting off the crack.
        if (WH_HASH(S * 113.0 + Fj * 5.9) < BranchChance)
        {
            float Ba = (0.25 + 0.4 * WH_HASH(S * 127.0 + Fj * 1.1)) * Len;
            float Tb = Ba / Seg; float Kb = floor(Tb);
            float OffB = (lerp(WH_HASH(S * 101.0 + Fj * 3.3 + Kb * 0.71), WH_HASH(S * 101.0 + Fj * 3.3 + (Kb + 1.0) * 0.71), frac(Tb)) - 0.5) * CrackJitter * R * saturate(Ba / (R * 2.0));
            float2 O = Dir * Ba + Nor * OffB;
            float Side = (WH_HASH(S * 131.0 + Fj * 2.3) < 0.5) ? -1.0 : 1.0;
            float BAng = Ang + Side * (0.3 + 0.45 * WH_HASH(S * 137.0 + Fj * 4.1));
            float2 BD = float2(cos(BAng), sin(BAng));
            float2 BN = float2(-BD.y, BD.x);
            float BLen = (Len - Ba) * (0.35 + 0.45 * WH_HASH(S * 139.0 + Fj * 0.7));
            float2 Q = P - O;
            float BAl = dot(Q, BD);
            if (BAl > 0.0 && BAl < BLen)
            {
                float Tq = BAl / (Seg * 0.6); float Kq = floor(Tq);
                float OffQ = (lerp(WH_HASH(S * 149.0 + Fj * 1.9 + Kq * 0.53), WH_HASH(S * 149.0 + Fj * 1.9 + (Kq + 1.0) * 0.53), frac(Tq)) - 0.5) * CrackJitter * R * 0.6 * saturate(BAl / R);
                float W = CrackWidth * 0.7 * (1.0 - 0.6 * saturate(BAl / BLen));
                Crack = max(Crack, WH_LINE(W, abs(dot(Q, BN) - OffQ)) * saturate((BLen - BAl) / (R * 0.5)));
            }
        }
    }
}
Crack *= 1.0 - HoleM;
Chip *= 1.0 - HoleM;
#undef WH_LINE
#undef WH_HASH
return float4(HoleM, Crack, Chip, Wall);
```

### 14.6 파라미터

| 그룹 | 이름 | 기본값 | 설명 |
| --- | --- | --- | --- |
| Hole Data (C++) | WindowHoleCount | 0 | C++이 설정. 직접 수정하지 않는다 |
| Hole Data (C++) | WindowHole0~15 | (0,0,0,0) | C++이 설정. RGB = 로컬 중심, A = 로컬 반경 |
| Hole | HoleRadiusScale | 1.0 | 저장된 반경에 곱하는 시각 배율. 금 길이 등 모든 크기가 함께 커진다. 게임플레이(누출, 병합)에는 영향 없음 |
| Hole | HoleIrregularity | 0.6 | 구멍 외곽선의 울퉁불퉁함. 0이면 원 |
| Hole | HoleEdgeSoftness | 0.15 | 구멍 경계 페이드 폭(로컬 단위) |
| Hole | HoleDepthLimit | 5.0 | 노멀 방향으로 이 거리(+0.25R)를 넘는 픽셀은 무시. 유리 두께보다 크게, 다른 유리판까지 거리보다 작게 |
| Hole Wall | GlassThickness | 1.2 | 가정한 유리 두께(로컬 단위). 0이면 단면 벽 없음. 클수록 비스듬히 볼 때 벽이 넓다 |
| Hole Wall | HoleWallOpacity | 0.85 | 단면 벽 Opacity |
| Hole Wall | HoleWallColor | (0.45, 0.62, 0.58) | 단면 벽 색. 판유리 단면의 청록빛 |
| Hole Rim | HoleChipWidth | 0.6 | 깨진 테두리 폭(R 배수) |
| Hole Rim | HoleEdgeOpacity | 0.6 | 깨진 테두리 Opacity |
| Hole Rim | HoleEdgeColor | (0.6, 0.65, 0.7) | 깨진 테두리 색 |
| Hole Rim | HoleEdgeRoughness | 0.4 | 깨진 테두리 Roughness(젖빛 유리 느낌) |
| Crack | CrackCount | 9 | 방사형 금 개수(0~16) |
| Crack | CrackLength | 6.0 | 금 최대 길이(R 배수). 금마다 35~100% 범위에서 무작위 |
| Crack | CrackWidth | 0.12 | 금 선 굵기(로컬 단위) |
| Crack | CrackJitter | 0.35 | 금이 지그재그로 꺾이는 정도 |
| Crack | CrackBranchChance | 0.5 | 금마다 가지가 생길 확률 |
| Crack | CrackRingCount | 2 | 거미줄 고리 수(0~4) |
| Crack | CrackSeed | 0 | 무늬를 다시 뽑고 싶을 때 바꾸는 값. 모든 구멍 무늬가 함께 바뀐다 |
| Crack | CrackOpacity | 0.85 | 금 선 Opacity |
| Crack | CrackColor | (0.85, 0.9, 0.95) | 금 선 색 |

C++ 이름(`WindowHoleCount`, `WindowHole%d`)과 정확히 일치한다. 이름을 바꾸면 MID 갱신이 조용히 무시되므로 바꾸지 않는다.

1차 버전의 `HoleEdgeWidth`(로컬 단위 링 폭)는 2차에서 `HoleChipWidth`(R 배수)로 바뀌었다. MI_GlassHole에는 오버라이드가 없었으므로 영향은 없다.

### 14.7 검증 결과

| 항목 | 1차 (원형) | 2차 (금 간 구멍) | 3차 (단면 벽) |
| --- | --- | --- | --- |
| 셰이더 컴파일 (PCD3D_SM6) | 성공 | 성공 | 성공 |
| 명령어 수 (M_Glass VS 344 / PS 1178 기준) | VS 344 / PS 1353 | VS 344 / PS 1550 | VS 344 / PS 1820 |
| 파라미터 조회 (MI_GlassHole) | Scalar 10 / Vector 18 | Scalar 21 / Vector 19 | Scalar 23 / Vector 20 |
| PIE 동작 | 사용자 확인 완료 | 사용자 테스트(14.10 문제 발견) | **미검증** — 에디터에서 확인 필요 |
| 무늬 형태 | — | numpy 이식본으로 확인 | numpy 이식본으로 확인(14.2) |

PS 명령어 수는 정적 수치다. 실제 비용은 루프 반복 수에 비례한다. 구멍 하나당 `CrackCount × (1 + CrackRingCount + 가지)`번 정도 선 거리를 계산하고, 금이 닿는 범위(`(CrackLength + 1) × R`) 밖의 픽셀은 해당 구멍을 바로 건너뛴다. 유리가 화면을 크게 차지하고 구멍이 많을 때만 의미 있는 비용이다.

셰이더 검증 방법: `UnrealEditor-Cmd <uproject> -run=pythonscript -script=<py> -AllowCommandletRendering`에서 `MaterialEditingLibrary.get_statistics()`를 호출하면 셰이더가 실제로 컴파일되고, 실패하면 로그에 `Failed to compile Material`과 HLSL 오류가 찍힌다. `-AllowCommandletRendering` 없이는 커맨드릿에서 셰이더가 컴파일되지 않아 오류를 잡을 수 없다.

작업 중 겪은 컴파일 오류:

1. `float4 H[16] = { H0, ... }` 형태의 배열 초기화는 DXC에서 스칼라 원소 개수로 세어 실패했다. 원소별 대입으로 바꿨다.
2. Vector Parameter의 기본 출력(첫 번째 핀)은 RGB(float3)이다. Custom 입력을 float4로 쓰려면 RGBA 핀을 연결해야 한다.
3. 3차에서 Specular 계산에 Max 노드를 Python으로 연결했더니 `(Node Max) Invalid input types: float2, float2`로 실패했다. Lerp(Keep, 1, Wall)로 대체했다.

### 14.8 창에 적용하는 방법

사용자가 이미 적용했다. 다른 창 BP에 쓸 때의 순서:

1. IntactMesh 컴포넌트의 유리 슬롯을 MI_GlassHole로 바꾼다. SM_Win_Frame_A는 **슬롯 3 (M_Glass)** 이 유리다(0 Trims_B, 1 Trims_B_2, 2 Pipes_A_Dark).
2. **Use Hole Material Parameters**(`bUseHoleMaterialParameters`)를 켠다. C++ 기본값은 false다.

RefreshHoleVisuals는 모든 슬롯에 MID를 만들고 같은 파라미터를 설정하지만, 프레임 머티리얼에는 해당 파라미터가 없으므로 값이 무시될 뿐 문제는 없다.

### 14.9 튜닝 및 주의점

- **크기:** BP의 HoleRadius가 3(로컬 cm)이라 기본값으로는 구멍 지름이 약 6cm, 금은 최대 약 18cm까지 뻗는다. 보이는 크기만 키우려면 HoleRadiusScale을, 금만 길게 하려면 CrackLength를 올린다. HoleMergeDistance(3)는 원래 반경 기준이므로 시각 배율을 크게 올리면 구멍끼리 겹칠 수 있다. 겹치면 금이 서로 교차할 뿐 오류는 아니다.
- **무늬 바꾸기:** 특정 창의 무늬가 마음에 들지 않으면 CrackSeed를 바꾼다. 창마다 다르게 하려면 창별 MI를 만들거나 MID에서 CrackSeed를 설정하면 된다(현재 C++은 설정하지 않음).
- **비균일 스케일:** 금 길이와 굵기는 로컬 단위라서 메시를 비균일 스케일하면 무늬도 늘어난다.
- **기울어진 노멀:** 평면 좌표계를 픽셀의 버텍스 노멀로 만든다. 유리가 곡면이면 노멀이 바뀌는 곳에서 무늬가 약간 휘지만, 평평한 유리판에서는 문제가 없다.
- **충돌은 그대로:** 화면에서 구멍이 보여도 IntactMesh 충돌은 완전 파괴 전까지 유지된다(5.4절).
- **단면 벽의 한계:** 벽은 구멍 외곽선을 두께 방향으로 그대로 밀어낸 원기둥으로 가정한다. 실제 총알 구멍은 출구 쪽이 더 넓은 원뿔(크레이터) 모양이고, 금(Crack) 선에는 두께 표현이 없다. 정면에서 보면 Shift가 0이라 벽이 보이지 않는 것이 정상이다.
- **HoleDepthLimit = 20 임시 설정과의 관계:** 구멍 중심이 유리면에서 15cm 떨어져 기록되더라도 평면 좌표로 투영해서 계산하므로 단면 벽도 정상적으로 그려진다. 다만 14.10의 탄착점 어긋남은 그대로다.
- **확장 후보:** 출구 쪽이 넓어지는 원뿔형 벽(구간별 반경 증가), 금 선의 뒷면 잔상(시차로 한 번 더 그리기), 금 주변 Normal 왜곡, 탄흔 주변 그을음.

### 14.10 알려진 문제: 피격 지점이 유리면이 아닌 충돌 상자 표면에 기록됨

**증상 (2026-12-21 PIE):** 총알이 창에 맞으면 Hole 데이터는 늘어나고 공기도 새지만, 구멍 그림은 거의 나오지 않고 가끔만 보인다.

**원인:** SM_Win_Frame_A의 Simple Collision은 볼록 다면체(Convex) 1개뿐이고, 이것이 창 전체를 감싸는 **두께 30cm의 기울어진 판**이다. 유리면은 그 판의 정확히 가운데에 있다.

| 면 | 로컬 평면 식 (n = (0.75, 0, -0.66)) | 유리면까지 거리 |
| --- | --- | --- |
| Convex 앞면 | n·p = 0 | 15cm |
| 유리 (폴리곤 그룹 3, 슬롯 M_Glass) | n·p = 15 | 0 |
| Convex 뒷면 | n·p = 30 | 15cm |

Collision Trace Flag는 Use Default다. 그래서 Projectile의 이동 Sweep은 Simple Collision과 부딪히고, `ResolveBreachSurfaceImpact`는 `bHasSweep`이면 그 Sweep 결과를 그대로 쓴다. Window의 `ResolvePuncture`도 ExactHit이 유효하면 다시 추적하지 않는다. 결과적으로 AddHole에 저장되는 중심은 유리에서 노멀 방향으로 15cm 떨어진 상자 표면의 점이다.

머티리얼은 노멀 방향 거리가 `HoleDepthLimit(5) + 0.25R`보다 크면 다른 유리판으로 보고 그 구멍을 건너뛴다(1차 원형 버전은 3D 거리 < 반경 3이라 더 엄격했다). 15cm는 이 범위를 넘으므로 구멍이 그려지지 않는다.

**가끔 보이는 이유:** Sweep이 없는 Overlap 경로에서는 `ResolveBreachSurfaceImpact`가 Complex Trace를 먼저 시도한다. 이때는 실제 유리 삼각형(또는 유리 바로 옆 프레임 안쪽 면, n·p = 14~16)에 맞아 중심이 유리면 위에 기록되므로 구멍이 보인다.

**수정 방향:**

1. **(권장) C++: 피격 후 유리면 재추적.** ResolvePuncture에서 받은 Hit의 진행 방향으로 IntactMesh에 Complex `LineTraceComponent`를 다시 쏘아, 유리 슬롯 삼각형과 만나는 점을 Hole 중심으로 쓴다. 비스듬히 쏴도 총알이 실제로 유리를 통과한 위치가 기록되고, 프레임에 맞은 경우는 구멍을 만들지 않게 걸러낼 수 있다.
2. Collision 수정: 메시 Collision을 유리 판 두께에 맞게 다시 만들거나 Use Complex As Simple로 바꾼다. 다른 BP/레벨에도 영향을 주므로 신중해야 한다.
3. **(현재 적용)** 임시: MI_GlassHole의 HoleDepthLimit을 20 이상으로 올린다. 사용자가 이 방법으로 임시 해결하기로 했고 MI에 20으로 설정되어 있다. 구멍은 그려지지만 중심을 노멀로 투영할 뿐이라 비스듬한 사격에서는 실제 탄착점과 최대 15cm × tan(입사각)만큼 어긋난다.

## 15. Hole 공기 유출 Niagara 이펙트 (NS_WindowAirLeak)

- 작업일: 2026-12-21
- 목적: 유리창 Hole을 통해 우주선 내부 공기가 빠른 속도로 빠져나가는 모습을 보여준다.
- 결과: Niagara System `NS_WindowAirLeak`을 새로 만들고, DestructibleWindow가 Hole마다 이 이펙트를 생성·갱신·정리하도록 C++을 수정했다. 에디터 빌드는 성공했고 Niagara 스크립트 4개가 모두 `NCS_UpToDate`로 컴파일되었다. **PIE 화면은 아직 확인하지 않았다.**

### 15.1 생성·수정한 파일

| 파일 | 내용 |
| --- | --- |
| `Content/BORANAGA/Effect/Window/NS_WindowAirLeak.uasset` | 새 Niagara System. NS_GasJet 복제 후 스크래치 모듈 HLSL 2개 교체, Sprite Alignment = Velocity Aligned |
| `Tools/Python/create_window_air_leak_niagara.py` | 위 애셋을 다시 만드는 스크립트(HLSL 포함). 수정할 때는 이 파일의 HLSL을 고치고 다시 실행 |
| `Source/.../Public/Objects/DestructibleWindow.h` | Leak 이펙트 파라미터 7개, 이펙트 배열·타이머, 함수 4개 추가 |
| `Source/.../Private/Objects/DestructibleWindow.cpp` | 기본 애셋 지정, RefreshLeakEffects / ClearLeakEffects / UpdateLeakEffectIntensity / ResolveLeakEffectLocation 구현 |
| `Docs/Images/WindowAirLeak_Preview.png` | 궤적 미리보기(아래) |

BP_DestructibleWindow는 수정하지 않았다. `HoleLeakEffect`의 기본값을 C++ 생성자에서 `ConstructorHelpers`로 지정하므로 BP는 자동으로 NS_WindowAirLeak을 사용한다(헤드리스로 BP CDO 값 확인).

### 15.2 왜 NS_GasJet을 복제했나

NS_GasJet(가스 파이프 분출, 2026-11-27 커밋)은 이미 필요한 뼈대를 갖고 있다.

- SpawnRate 240/s, Local Space, CPU 시뮬레이션
- Particle Spawn의 Custom HLSL 스크래치 모듈 `GasJetSpawn` → SpawnPosition, SpawnVelocity, Lifetime
- Particle Update의 Custom HLSL 스크래치 모듈 `GasJetUpdate` → Color, SpriteSize
- User 파라미터 `JetSpeed`, `JetLength`, `JetHalfAngle`, `HoleRadius`

모듈의 입출력 핀은 그대로 두고 HLSL만 바꿔 궤적과 모양을 새로 정의했다. 엔진 Python에는 Niagara 그래프 편집 API가 없어서 새 모듈을 붙이는 것보다 이 방법이 안전하다. 원본 NS_GasJet은 수정하지 않았다.

> 2027-01-01: NS_GasJet은 에미터 2개(줄기, 구름)짜리 새 이펙트로 바뀌었다(`Tools/Gas/create_gas_jet.py`). 위 뼈대를 가진 이전 이펙트는 `NS_GasJet_Base`로 남아 있고, 복제하는 스크립트들은 이제 이것을 복제한다.

### 15.3 이펙트 원리

![Window air leak preview](Images/WindowAirLeak_Preview.png)

위 이미지는 아래 HLSL과 같은 식을 numpy로 옮겨 그린 옆모습이다(엔진 캡처 아님, 기본 파라미터). 왼쪽이 방, 가운데 세로선이 유리, 오른쪽이 우주다.

이펙트의 로컬 좌표계에서 구멍은 원점의 YZ 원판이고 **+X가 우주, -X가 방**이다. C++이 컴포넌트를 BreachPoint의 +X 방향으로 회전시켜 붙인다.

```mermaid
flowchart LR
    A["스폰: 방 안쪽 -X<br/>(구멍에서 30~100% × JetLength)"] -->|"직선, JetSpeed"| B["수명 40%: 구멍 원판 통과"]
    B -->|"같은 직선 계속"| C["수명 100%: 우주 쪽 1.5배 거리<br/>퍼지며 사라짐"]
```

1. **깔때기 모양의 흡입.** 파티클마다 원뿔(반각 `JetHalfAngle`) 안의 방향 Dir과 구멍 원판 위 통과점 Cross를 뽑는다. 시작 위치는 `Cross - Dir × InDist`(방 안쪽), 속도는 `Dir × JetSpeed`다. 모든 파티클이 구멍의 작은 원판을 지나가는 직선 위를 움직이므로, 방 쪽에서는 사방에서 구멍으로 **빨려 들어가는** 깔때기가, 우주 쪽에서는 **뿜어져 나가는** 원뿔이 생긴다.
2. **같은 시점에 구멍 통과.** 수명을 `2.5 × InDist / JetSpeed`로 두면 모든 파티클이 수명의 40% 지점에서 구멍을 지나고, 우주 쪽으로 InDist의 1.5배를 더 간다. 파티클마다 거리가 달라도 Update 모듈이 나이(NormalizedAge)만 보고 "구멍 전/후"를 구분할 수 있다.
3. **빠른 기류처럼 보이게.** 스프라이트를 Velocity Aligned로 바꾸고 SpriteSize.y(진행 방향 길이)를 폭보다 훨씬 크게 해서 가는 줄무늬(streak)로 만든다. 모션 블러처럼 보여 속도감이 난다.
4. **구간별 모양.**

| 구간 (NormalizedAge) | 폭 | 길이 | 불투명도 | 의미 |
| --- | --- | --- | --- | --- |
| 0 ~ 0.4 (방 쪽) | 0.3R | 0.2L × (0.3 → 1.0) | 0 → 0.55 (구멍에 가까울수록 진함) | 방 공기가 가속하며 구멍으로 몰림 |
| 0.4 ~ 1 (우주 쪽) | 0.3R → 1.1R + 0.15L·tan(반각) | 0.3L → 0.15L | 0.45 → 0 (제곱 감쇠) | 진공에서 팽창하며 얼어붙는 기체 |

R = HoleRadius, L = JetLength. 색은 방 쪽 (0.80, 0.86, 0.92), 우주 쪽 (0.88, 0.94, 1.0)으로 약간 푸른 흰색이다. 머티리얼은 NS_GasJet과 같은 MI_GasJet(부드러운 스프라이트)을 쓴다.

5. **CPU VM 호환.** NS_GasJet 작업 때 CPU Vector VM에서 smoothstep 등이 문제가 되었으므로, 분기 없이 사칙연산·saturate·lerp·삼각함수만 쓴다. "구멍 전/후" 선택도 `isOut = saturate((t - 0.4) × 1000)`으로 섞는다.

Spawn HLSL:

```hlsl
// Window air leak spawn. Inputs: JetSpeed, JetLength, JetHalfAngle, HoleRadius, R0..R3 (uniform [0,1]).
// Outputs: SpawnPosition (float3), SpawnVelocity (float3), Lifetime (float).
// Local space: the hole is the YZ disc at the origin, +X points to space, -X is the room.
// Each particle flies a straight line that starts in the room, crosses the hole disc and leaves toward space,
// so streaks converge into the hole and fan out behind it. It crosses the hole at 40% of its life.
float a = radians(clamp(JetHalfAngle, 1.0, 80.0));
float ct = lerp(cos(a), 1.0, saturate(R0));
float st = sqrt(max(0.0, 1.0 - ct * ct));
float phi = 6.28318530718 * R1;
float3 Dir = float3(ct, st * cos(phi), st * sin(phi));
float r = max(0.0, HoleRadius) * 0.8 * sqrt(saturate(R2));
float psi = 6.28318530718 * R3;
float3 Cross = float3(0.0, r * cos(psi), r * sin(psi));
float L = clamp(JetLength, 1.0, 150.0);
float InDist = L * lerp(0.3, 1.0, saturate(R0));
float Speed = max(1.0, JetSpeed);
SpawnPosition = Cross - Dir * InDist;
SpawnVelocity = Dir * Speed;
Lifetime = max(0.001, 2.5 * InDist / Speed);
```

Update HLSL:

```hlsl
// Window air leak look. Inputs: NormalizedAge, HoleRadius, JetLength, JetHalfAngle (float).
// Outputs: GasColor (float4), SpriteSize (float2). Sprites are velocity aligned: SpriteSize.y is the streak length.
// Age 0..0.4: room air rushing toward the hole (thin streaks, faint -> bright). The player sees this side.
// Age 0.4..1: expanding, freezing plume outside the hole (wider, fading).
// CPU VM compatible: arithmetic only, no branches.
float t = saturate(NormalizedAge);
float L = clamp(JetLength, 1.0, 150.0);
float R = max(0.5, HoleRadius);
float inT = saturate(t / 0.4);
float outT = saturate((t - 0.4) / 0.6);
float isOut = saturate((t - 0.4) * 1000.0);
float inS = inT * inT * (3.0 - 2.0 * inT);
float outF = (1.0 - outT) * (1.0 - outT);
float alpha = lerp(0.55 * inS, 0.45 * outF, isOut);
float spread = tan(clamp(JetHalfAngle, 1.0, 80.0) * 0.0174532925199433);
float width = lerp(0.3 * R, 0.3 * R + outT * (0.8 * R + 0.15 * L * spread), isOut);
float len = lerp(0.2 * L * (0.3 + 0.7 * inS), 0.3 * L * (1.0 - 0.5 * outT), isOut);
SpriteSize = float2(max(0.2, width), max(0.5, len));
float3 tint = lerp(float3(0.80, 0.86, 0.92), float3(0.88, 0.94, 1.0), isOut);
GasColor = float4(tint.x, tint.y, tint.z, alpha);
```

### 15.4 DestructibleWindow 연동

```mermaid
flowchart TD
    A[AddHole 성공 / BreakObject / Restore / OnAfterLoad / BeginPlay] --> B[RefreshHoleVisuals]
    B --> C[RefreshLeakEffects]
    C -->|"Hole 수만큼"| D[UNiagaraComponent<br/>IntactMesh에 부착]
    D --> E["위치: ResolveLeakEffectLocation<br/>회전: BreachPoint +X"]
    C --> F[0.25초 타이머]
    F --> G[UpdateLeakEffectIntensity]
    G -->|"방 압력비 p"| H["JetSpeed = LeakJetSpeed × √p<br/>JetLength = LeakJetLength × (0.4 + 0.6p)"]
    G -->|"p ≤ LeakEffectMinPressure"| I[Deactivate: 남은 줄무늬만 사라짐]
```

- **생성 시점:** RefreshHoleVisuals 마지막(BP 이벤트 직전)에 RefreshLeakEffects를 호출한다. Hole은 추가되거나 전부 초기화되기만 하므로, 기존 이펙트는 인덱스를 유지한 채 계속 재생되고 새 Hole 몫만 만든다. 새 구멍이 생겨도 기존 구멍의 이펙트가 다시 시작되지 않는다.
- **정리:** 완전 파괴(`bDestroyed`), 복구(Holes 비움), EndPlay에서 모든 이펙트를 Destroy하고 타이머를 멈춘다. 완전 파괴 후 큰 개구부의 유출 이펙트는 이번 범위에 포함하지 않았다.
- **Dedicated Server:** RefreshHoleVisuals가 이미 서버에서 반환하므로 이펙트를 만들지 않는다. 클라이언트 동기화 한계는 12절과 같다(Holes 복제 없음).
- **압력 연동:** `TargetVolume->GetPressureRatio()`(0~1)를 읽는다. 압력이 떨어질수록 속도와 길이가 줄고, `LeakEffectMinPressure`(0.03) 이하가 되면 Deactivate해서 진공이 된 방에서는 유출이 멈춘다. 다시 압력이 오르면 Activate한다. **TargetVolume이 없으면 압력 1로 취급**해 이펙트를 계속 보여 준다. 공기 시뮬레이션은 없는데 이펙트만 보이는 셈이므로, 이 경우는 창 설정 누락(2.2절)을 눈으로 찾는 용도다.
- **위치 보정 (`bSnapLeakEffectToPane`):** 14.10의 문제 때문에 저장된 Hole 중심은 유리에서 15cm 떨어진 충돌 상자 표면에 있을 수 있다. 이펙트는 그 점에서 BreachPoint X축 양쪽으로 `LeakEffectSnapDistance`(40cm)씩 Complex Trace를 쏘아, 가장 가까운 실제 렌더 삼각형 위치로 옮겨 붙인다. 그래서 줄무늬가 화면에 보이는 구멍을 지나간다. 맞는 삼각형이 없으면 저장된 점을 그대로 쓴다.
- **Bounds:** NS_GasJet의 고정 Bounds(-100 ~ 600)는 방 쪽 흡입(최대 -150cm)을 담지 못한다. 컴포넌트 생성 시 `SetSystemFixedBounds((-170, -250, -250) ~ (400, 250, 250))`로 덮어쓴다.
- **HoleRadius:** `LocalRadius × IntactMesh 최대 축 스케일`을 넘긴다. 머티리얼의 HoleRadiusScale(시각 배율)은 반영하지 않는다.

### 15.5 파라미터 (Window | Visual | Leak)

| 이름 | 기본값 | 설명 |
| --- | --- | --- |
| HoleLeakEffect | NS_WindowAirLeak | 비우면 이펙트를 만들지 않는다 |
| LeakJetSpeed | 900 | 방 압력 1일 때 파티클 속도(cm/s). √압력비로 줄어듦 |
| LeakJetLength | 120 | 방 쪽 흡입 거리(cm, 파티클마다 30~100%). 우주 쪽은 1.5배. 이펙트 안에서 150으로 제한 |
| LeakJetHalfAngle | 40 | 흡입 깔때기와 분출 원뿔의 반각(°) |
| LeakEffectMinPressure | 0.03 | 이 압력비 이하에서 이펙트 정지 |
| bSnapLeakEffectToPane | true | 이펙트 위치를 렌더 유리면으로 보정 |
| LeakEffectSnapDistance | 40 | 보정 탐색 거리(cm). 충돌 상자와 유리면 거리보다 커야 함 |

수명과 개수 관계: 기본값에서 한 파티클 수명은 2.5 × (36~120) / 900 ≈ 0.1 ~ 0.33초, SpawnRate 240/s라 구멍 하나에 동시에 약 50개 안팎의 줄무늬가 보인다. Spawn Rate는 NS_GasJet 모듈 상수라 C++에서 바꿀 수 없다.

### 15.6 검증 결과

| 항목 | 결과 |
| --- | --- |
| NS_WindowAirLeak 컴파일 | 스크립트 4개 모두 `NCS_UpToDate`, Niagara 컴파일 오류 로그 없음. 컴파일된 해시가 NS_GasJet과 다름(새 HLSL 반영 확인) |
| Tools 스크립트 재실행 | 같은 결과로 애셋 재생성 확인 |
| C++ 빌드 (FPS_BoranagaJinEditor Development) | 성공. DestructibleWindow 관련 경고 없음 |
| BP 기본값 | BP_DestructibleWindow CDO의 HoleLeakEffect = NS_WindowAirLeak, 속도 900, 길이 120, 반각 40 |
| PIE 화면 | **미검증** |

작업 중 겪은 문제:

1. `UNiagaraNodeCustomHlsl::CustomHlsl`은 private이라 Python `set_editor_property`로 접근할 수 없다. `set <객체 경로> CustomHlsl <값>` 콘솔 명령(ImportText + PostEditChangeProperty)으로 넣었다.
2. 이 명령은 줄의 나머지를 따옴표·이스케이프 처리 없이 그대로 넣는다. 처음에는 따옴표와 `\n`이 코드에 그대로 들어가 컴파일 오류가 났다. HLSL을 한 줄로 합치고 `//` 주석을 `/* */`로 바꿔 해결했다.
3. 커맨드릿에서도 `EditorAssetLibrary.save_asset`이 `UNiagaraSystem::PreSave → WaitForCompilationComplete`를 거쳐 동기 컴파일한다. 별도 컴파일 API는 필요 없었다.

### 15.7 PIE 확인 포인트와 튜닝

- 방 안에서 구멍을 비스듬히 볼 때 줄무늬가 구멍으로 빨려 들어가는지, 창 밖으로 뿜어지는 원뿔이 유리 너머로 보이는지 확인한다.
- 방향이 반대로 보이면 BP의 BreachPoint +X가 우주를 향하는지 확인한다. 이펙트 방향은 유리 노멀이 아니라 BreachPoint를 따른다.
- 너무 빠르면 줄무늬가 거의 안 보인다. 이때는 LeakJetSpeed를 낮추거나(500 안팎) LeakJetLength를 올린다.
- 너무 진하거나 약하면 Update HLSL의 alpha 계수(0.55 / 0.45)를 Tools 스크립트에서 고친 뒤 다시 실행한다.
- **확장 후보:** 구멍 근처에서 가속하는 속도 곡선(지금은 직선 등속), 완전 파괴 시 BreachPoint의 대형 유출 이펙트, 압력에 따른 Spawn Rate(User 파라미터 바인딩 필요), 유출 소리(GasPipe의 LeakLoopSound와 같은 방식).

## 결론

DestructibleWindow는 부모 내구도/파괴 시스템에 **피격 위치 기반 Hole 데이터, 압력 경계, Room 등록 및 가속도 계산**을 결합한 클래스다.

RefreshHoleVisuals는 최대 16개 RGBA 벡터와 활성 개수를 창별 MID로 전달해 위치 기반 시각화를 할 수 있게 한다. 실제로 메시를 뚫는 코드는 아니며, 화면의 구멍을 나타내려면 머티리얼 또는 BP가 이 데이터를 소비해야 한다. 이 시각화 구현을 확인/완성하는 작업이 창의 부분 파괴 표현에서 우선적으로 필요하다.

2026-12-21에 이 데이터를 소비하는 M_GlassHole / MI_GlassHole을 추가했다(14절). 원형 구멍은 PIE에서 동작이 확인되었고, 이후 총알이 관통한 듯한 불규칙한 구멍과 방사형·거미줄 금을 절차적으로 그리도록 바꿨다. 금 간 버전의 PIE 화면 확인이 남아 있다. 같은 날 Hole을 통해 공기가 빠져나가는 Niagara 이펙트(NS_WindowAirLeak)를 추가하고 창이 Hole마다 이펙트를 만들고 방 압력에 따라 세기를 바꾸도록 연동했다(15절).
