# 화재와 폭발 시스템 분석

**2026-12-24 시각 효과 구현** — 현재 적용한 연소·폭발 프리셋과 애셋 생성 방법은 [6절](#fire-visuals)을 참고한다. 1~5절의 원래 분석 기준은 Git HEAD `a7c740f` 시점의 작업 폴더 C++ 및 `Config/DefaultEngine.ini`다. 수치는 클래스 또는 데이터 구조체 초기값이며 BP, 데이터 테이블 행, 레벨 인스턴스에서 달라질 수 있다. 아래 PIE 절차는 재현용이며 실행 결과는 아니다.

> **2026-12-28 변경:** 화염병을 구현하면서 화재 영역 코드를 고쳤다. 아래 내용 중 다음은 더 이상 맞지 않는다. 자세한 내용은 [투척 무기 문서](ThrowableWeapon_Analysis.md) 13.2와 13.6에 있다.
>
> - 화재 피해의 유형은 이제 `Fire`다 (4장 2순위 해결). 플레이어도 화재 영역의 피해를 받는다 (3순위의 채널 문제 중 화재 부분 해결).
> - 플레이어와 Enemy의 피해는 `UBurnStatusComponent`가 맡는다. 여러 화원이 겹쳐도 합산되지 않고, 벗어난 뒤 3초 동안 더 탄다.
> - 벽이나 닫힌 문 너머에는 피해를 주지 않는다. 주변 물체는 1.5초 동안 닿아야 불이 붙고, `bCanBurn`이 꺼진 물체는 불 피해도 받지 않는다. 따라서 5장 2번의 상자는 이제 피해를 받지 않는다.
> - 산소가 부족한 방에서는 빨리 꺼지고, 누출된 가스에 닿으면 폭발한다 (옵션).
> - 탈출문, 엘리베이터, 픽업 아이템은 타지 않는다.

## 1. 어디에서 무엇을 처리하는가

프로젝트에서 화재 영역의 실제 클래스명은 **UFireAreaComponent**다. 불이 붙은 물체의 수명과 자체 피해는 **ADestructibleObject**가 관리한다. 폭발은 세 클래스가 각자 구현하며, 공통으로 `FDamageParams`를 만들어 `IDamageableInterface::ReceiveDamage()`에 전달한다.

| 소스 | 먼저 볼 함수와 역할 |
|---|---|
| [DestructibleObject.cpp](../Source/FPS_BoranagaJin/Private/Objects/DestructibleObject.cpp) · [헤더](../Source/FPS_BoranagaJin/Public/Objects/DestructibleObject.h) | ReceiveDamage, Ignite, StartBurning, ApplyBurnDamage, StopBurning, BreakObject, 저장 및 복원 |
| [FireAreaComponent.cpp](../Source/FPS_BoranagaJin/Private/Objects/FireAreaComponent.cpp) · [헤더](../Source/FPS_BoranagaJin/Public/Objects/FireAreaComponent.h) | ActivateFireArea, ApplyFireAreaDamage, DeactivateFireArea |
| [ExplosiveDestructibleObject.cpp](../Source/FPS_BoranagaJin/Private/Objects/ExplosiveDestructibleObject.cpp) · [헤더](../Source/FPS_BoranagaJin/Public/Objects/ExplosiveDestructibleObject.h) | 파괴 시 Explode, CalculateExplosionDamage |
| [Projectile.cpp](../Source/FPS_BoranagaJin/Private/Items/Projectile/Projectile.cpp) · [데이터](../Source/FPS_BoranagaJin/Public/Data/ProjectileData.h) | 일반 투사체의 SearchOverlappedActor, ApplyExplosiveDamage |
| [ThrowableWeaponProjectile.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.cpp) · [데이터](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponProjectileData.h) | ActivateGrenadePayload, FindActorsInRadius, HasEffectLineOfSight |
| [DamageParams.h](../Source/FPS_BoranagaJin/Public/Characters/DamageParams.h) · [GameDamageType.h](../Source/FPS_BoranagaJin/Public/Characters/GameDamageType.h) | 피해량, 유형, 원인 액터, 방향 및 강제 피해 여부 |

범위는 FPS 본편의 게임플레이 코드다. 별도 템플릿인 Variant_Shooter와 무기 발사 입력에서 쓰는 Fire는 제외했다.

## 2. 발화에서 파괴까지

```mermaid
flowchart TD
    A["양수 피해 수신"] --> B{"파괴 가능하고 미파괴인가?"}
    B -->|예| C["체력 차감 및 내구도 동기화"]
    C --> D{"체력이 0인가?"}
    D -->|예| E["가상 함수 BreakObject"]
    D -->|아니요| F{"자동 발화 허용 및 잔여 체력 임계값 미만?"}
    F -->|예| G["StartBurning"]
    H["직접 Ignite 또는 이웃의 전파"] --> G
    G --> I{"연소 가능하고 미파괴이며 불이 꺼져 있는가?"}
    I -->|예| J["연소 상태 설정 및 연출 시작"]
    J --> K["자체 피해 타이머"]
    K -->|양수 피해| A
    J --> L["영역 타이머"]
    L --> M["주변 피해 후 선택적 Ignite"]
    J --> N["지속시간 만료"]
    N --> O["StopBurning"]
    E --> P{"폭발형인가?"}
    P -->|예| Q["Explode"]
    Q -->|자체 파괴 활성| R["기본 파괴 처리"]
    P -->|아니요 기본형| R
    R --> O
```

판정에 실패하면 해당 경로는 종료된다. 기본형은 파괴 처리 안에서 먼저 불을 끄고 파괴 상태를 확정한다. 폭발형은 순서가 달라 연쇄 폭발 시 주의가 필요하다.

### 발화 조건

- **피해로 발화**할 때는 피해 종류를 검사하지 않는다. 피해를 뺀 뒤 `0 < CurrentHealth < IgnitionDamageThreshold`이고 `bCanIgniteFromDamage`가 켜져야 한다. 체력 100, 임계값 30에서 70 피해를 받으면 발화하지 않는다. 여기서 1을 더 받으면 발화 조건이 성립한다. 즉사 피해는 바로 파괴로 넘어간다.
- **직접 발화**는 BP에서 호출 가능한 `Ignite(FireCauser)`를 이용한다. 자동 발화 옵션과 임계값을 건너뛴다. 두 경로 모두 `StartBurning`에서 파괴됨, 연소 불가, 이미 연소 중인 경우를 거른다. 재호출해도 지속시간은 늘지 않는다.
- `bIsDestructible=false`이면 기본 ReceiveDamage는 피해를 무시한다. 직접 발화에는 이 검사가 없어 `bCanBurn=true`라면 주변을 태우는 무적 화원으로 동작할 수 있다.
- [GasPipe](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasPipe.cpp)와 [DestructibleWindow](../Source/FPS_BoranagaJin/Private/Objects/DestructibleWindow.cpp)는 생성자에서 두 발화 옵션을 끈다. 조사한 화재 경로에는 Room 산소 농도에 따른 소화나 누출 가스의 자동 폭발 판정이 없다.

### 연소 타이머와 파라미터

| 위치 | 속성 | 기본값 | 의미 |
|---|---|---:|---|
| 액터 | MaxHealth / bIsDestructible | 10 / true | BeginPlay에서 체력과 내구도를 초기화 |
| Fire | bCanBurn / bBurning | true / false | 연소 허용 여부와 실제 상태 |
| Fire | bCanIgniteFromDamage / IgnitionDamageThreshold | false / 0 | 자동 발화에는 두 값 모두 설정 필요 |
| Fire | BurnDamage / BurnDamageInterval | 5 / 1초 | 자체 피해 1회량과 반복 주기 |
| Fire | BurnDuration | 5초 | StopBurning을 예약하는 단발 타이머 |
| Fire Area | FireAreaRadius | 200 cm | 스케일 1 기준 구 반경 |
| Fire Area | FireAreaDamage / DamageInterval | 5 / 0.5초 | 대상별 1회량과 반복 주기 |
| Fire Area | bDamageOwner | false | 소유 액터를 영역 처리에서 제외 |
| Fire Area | bIgniteOtherDestructibleObjects | true | 영역 피해 후 파괴 가능 오브젝트에 직접 발화 시도 |

세 타이머는 독립적으로 실행된다. 활성화 즉시 피해를 주는 호출은 없다. 기본값에서 자체 피해는 초당 5, 주변 대상 한 명당 초당 10이다. **체력 10인 기본 오브젝트는 직접 점화 후 약 2초에 파괴**되므로 5초 내내 불타지 않는다. 종료와 피해가 같은 시각에 예약되면 마지막 피해 횟수를 지속시간만으로 단정하지 않는다. 주기와 지속시간은 양수로 설정한다. 특히 지속시간 0은 즉시 소화를 호출하지 않는다.

### 주변 피해와 전파 순서

1. SceneRoot에 붙은 구는 평소 NoCollision이다. 활성화하면 QueryOnly로 바꾸고 타이머마다 GetOverlappingActors로 현재 겹친 액터를 가져온다. 진입 순간만 판정하지 않으므로 다음 검사 전에 빠져나가면 피해를 피할 수 있다.
2. 소유자 제외 후 인터페이스 대상에 피해를 준다. 위치는 대상 원점, HitDirection은 구 중심에서 대상을 향하는 단위 벡터다. 원인 액터는 FireCauser가 있으면 이를 사용하고 없으면 화원 소유자를 사용한다.
3. 이어서 전파 옵션이 켜져 있으면 ADestructibleObject에 Ignite를 호출한다. 먼저 파괴된 대상은 발화하지 않는다. 피해 단계에서 자동 발화했다면 뒤의 Ignite는 무시되므로 원인 액터도 교체되지 않는다. 자동 발화는 인자 없이 StartBurning을 호출한다.
4. 새 화원이 독립된 구와 타이머를 가진다. 여러 구의 피해는 합산될 수 있고, 꺼진 물체도 이웃이 계속 타면 재발화할 수 있다. 벽 차폐 검사는 없다.

**설정 시 주의** — 전파 옵션만 꺼도 영역 피해에 의한 자동 발화는 남는다. 반대로 영역 피해량을 0으로 해도 직접 Ignite는 실행될 수 있다. bDamageOwner를 켜면 소유자가 실제로 겹칠 때 자체 피해에 영역 피해가 추가된다.

### 연출, 소화 및 저장

- FireEffect는 IntactMesh에 상대 오프셋 0으로 붙는다. FireStartSound는 액터 위치에서 한 번 재생하고 FireLoopSound는 루트에 붙인다. 반복 재생은 사운드 애셋도 확인한다. 메시만 이동하면 루트 기준 피해 구와 화염이 어긋날 수 있다.
- StopBurning은 상태와 원인을 초기화하고 자체 타이머 두 개를 해제한다. DeactivateFireArea는 영역 타이머와 충돌을 끈다. Niagara는 Deactivate하고 루프음은 Stop한다. 기본 파괴와 RestoreDestructibleObject도 소화하며 영역 컴포넌트는 EndPlay에서 정리한다.
- OnBeforeSave는 남은 연소 시간과 다음 자체 피해까지의 시간을 기록한다. OnAfterLoad는 기존 효과를 정리한 뒤 저장 상태가 연소 중이고 미파괴이며 연소 가능할 때 StartBurning(nullptr)으로 재시작한다. 버전 1 이상에서 유효한 잔여 시간은 최소 0.01초로 복원한다.
- 영역 피해의 다음 실행 시각과 원래 발화자는 복원하지 않는다. 로드 시 시작음이 다시 날 수 있다. 파괴 상태는 메시 복원 경로를 사용하므로 저장된 폭발을 다시 실행하지 않는다.

## 3. 폭발 방식 비교

| 항목 | 폭발형 오브젝트 | 일반 투사체 | 투척 수류탄 |
|---|---|---|---|
| 발생 지점 | BreakObject 진입 시 액터 원점 | 충돌 지점 또는 유도 종료 위치 등 호출부에 따름 | ActivateGrenadePayload 시 투사체 위치 |
| 기본 설정 | ExplosionRadius 500 cm | bIsExplosive=false, MaxExplosionRadius 300 cm | bIsExplosive=true, MaxExplosionRadius 450 cm |
| 중심 → 경계 피해 | 100 → 20 | 활성화 시 100 → 0 | 100 → 10 |
| 대상 검색 | OverlapMultiByChannel, 기본 ECC_WorldDynamic에 대한 응답 | Pawn, GameTraceChannel6 | Pawn, WorldDynamic, PhysicsBody, GameTraceChannel6 |
| 제외 | 폭발한 자신 | ProjectileOwner | 자신, bCanAffectOwner=false이면 소유자도 제외. 기본 true |
| 벽 차폐 | 별도 검사 없음 | 별도 검사 없음 | bExplosionRequiresLineOfSight 기본 true |
| DamageCauser / bCanForceDamage | 폭발 액터 / false | ProjectileOwner / true | ProjectileOwner / true |

**채널과 오브젝트 타입을 구별해야 한다.** 첫 열은 대상이 ExplosionTraceChannel에 어떻게 응답하는지 검사한다. 나머지 두 열은 지정된 Object Type을 가진 컴포넌트를 찾는다. 예를 들어 WorldDynamic 상자는 수류탄의 검색 후보지만 일반 투사체의 범위 검색에서는 그 타입만으로 잡히지 않는다. 직격 피해는 별도 경로다.

### 거리 감쇠

폭심과 대상 액터 원점의 거리 d, 양수 반경 R에 대해 x = clamp(d/R, 0, 1)로 둔다. 충돌체 표면까지의 거리와 다를 수 있다.

| 경로 | 피해량 | 반경 절반에서 기본 피해 |
|---|---|---:|
| CalculateExplosionDamage | ExplosionMaxDamage × (1−x) + ExplosionMinDamage × x | 60 |
| 일반 ApplyExplosiveDamage | MaxExplosiveDamage × (1−x) | 50 |
| 투척 ApplyExplosiveDamage | MinExplosiveDamage + (MaxExplosiveDamage−MinExplosiveDamage) × (1−x)^p | 55 |

수류탄의 p는 max(ExplosionDamageFalloffExponent, 0.01)이다. 기본 1에서 2로 바꾸면 절반 거리 피해는 32.5가 된다. 큰 물체의 일부만 구에 걸리고 원점이 반경 밖에 있다면 오브젝트와 수류탄은 최소 피해가 남고 일반 투사체는 0이다.

### 폭발 이후의 처리

- 폭발형은 피해를 전달한 뒤 ExplosionEffect와 ExplosionSound를 재생한다. 에디터 빌드에서는 빨간 구를 2초간 그린다. bBreakSelfOnExplosion이 기본 true이므로 이후 부모의 BreakEffect와 BreakSound까지 함께 재생될 수 있다.
- 부모는 기본적으로 IntactMesh를 숨기고 StaticMesh 또는 GeometryCollection 경로를 선택한다. 전자는 BreakImpulse를 적용하고 후자는 외부 변형력과 파편 처리를 수행한다. 이는 주변 물체에 가하는 폭압과 별개다.
- 수류탄은 폭심에서 대상 시점까지 Visibility로 검사한다. 투사체와 소유자는 트레이스에서 무시한다. 폭발 효과, DetonationSound, 피해 계산, ReportNoiseToAI 순으로 진행한다. bIsExplosive를 꺼도 이 함수의 효과와 소음 호출은 남는다.
- 폭발 피해가 발화를 직접 보장하지 않는다. 기본 파괴물은 잔여 체력 조건으로 발화하고, 폭발형의 체력이 0이 되면 다시 Explode에 진입한다. 반대로 불에 탄 폭발형도 자체 피해로 체력이 소진되면 폭발한다.

## 4. 코드에서 확인한 주의점과 개선 우선순위

아래는 정적 분석 결과와 수정 제안이다. 현재 소스에는 변경을 적용하지 않았다.

### 1순위 — 연쇄 폭발 재진입

A가 Explode에서 B를 파괴하고 B가 다시 A에 피해를 전달할 때, A는 아직 부모 BreakObject에 도달하지 않아 bDestroyed가 false일 수 있다. 기본 ReceiveDamage는 체력이 이미 0이어도 양수 피해를 받으면 다시 BreakObject를 호출한다. 두 물체가 서로 검출되면 **동기 재귀 호출로 스택이 소진될 위험**이 있다.

- Explode 호출 전에 별도 폭발 진행 상태를 설정하고 재진입을 차단하는 방식을 권장한다. bDestroyed를 미리 true로 만들면 부모도 조기 반환하므로 주의한다.
- bBreakSelfOnExplosion=false이면 부모의 소화와 파괴 확정이 생략된다. 체력 0 상태에서 추가 피격이나 자체 연소로 반복 폭발할 수 있으므로 일회성 여부를 별도로 정해야 한다.
- 폭발형은 FOverlapResult마다 피해를 전달한다. 동일 액터의 여러 컴포넌트가 검출될 수 있으므로 폭발 한 번당 액터 집합으로 중복을 제거하는 것이 좋다. 또한 반환 bool이 참일 때만 순회하므로 Overlap 응답만 있는 상황에서는 결과 배열과 반환값을 함께 살핀다.

### 2순위 — 화재 피해 유형 누락

ApplyBurnDamage 안의 `EGameDamageType::Fire;`는 값 대입이 아니다. ApplyFireAreaDamage도 유형을 지정하지 않는다. 두 경로 모두 현재 기본값 **None**을 전달한다.

[플레이어 이동 처리](../Source/FPS_BoranagaJin/Private/Characters/Player/PlayerMovementExternal.cpp)는 Fire를 환경 피해로 분류해 무적 시간에도 통과시킨다. [플레이어](../Source/FPS_BoranagaJin/Private/Characters/Player/CharacterPlayer.cpp)는 환경 피해에 일반 피격 카메라 반응을 생략한다. 현재 영역 피해는 이 예외를 받지 못한다. 두 곳에서 `Damage.DamageType = EGameDamageType::Fire;`를 지정하는 방안을 권장한다.

[적](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyBase.cpp)은 HealthComponent로 피해를 전달한다. [적 상태 머신](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent.cpp)은 추격 중 폭발 피격 반응의 허용 여부를 bChaseHitReactToExplosionDamage로 판정한다. 체력 감소와 AI 반응은 따로 확인한다.

### 3순위 — 충돌 필터와 물리 방향

- [DefaultEngine.ini](../Config/DefaultEngine.ini)에서 GameTraceChannel2는 Player, GameTraceChannel6은 ItemPickup이다. 일부 주석의 PawnEnemy와 다르다. 실제 BP 캡슐과 메시의 Object Type을 개별 확인한다.
- 화재 구는 WorldDynamic 타입이며 Pawn과 WorldDynamic만 Overlap한다. Player 전용 타입만 가진 액터는 기본 필터에서 빠진다. 양쪽의 Query 충돌, Generate Overlap Events, 상대 채널 응답을 검사한다. 투사체의 검색 목록에도 Player 전용 타입은 명시되지 않았다.
- 폭발형의 ExplosionImpulse 기본값 3000은 Explode에서 사용하지 않는다. ImpulseDirection만 설정하고 ImpulseMagnitude와 HitDirection은 기본 0이다. 기본 파괴물은 HitDirection을 파괴 방향으로 사용하므로 폭발 피해가 들어가도 파편이 기대한 방향으로 튀지 않을 수 있다.

## 5. 에디터 설정과 PIE 검증 순서

1. **단독 화원** — DestructibleObject 자식 BP에 IntactMesh와 FireEffect를 지정한다. MaxHealth 100, BurnDuration 5, BurnDamage 5, BurnDamageInterval 1로 두고 BeginPlay 이후 Ignite를 호출한다. 1초 후 체력 95, 약 5초 후 효과와 영역 충돌 해제를 확인한다.
2. **영역 피해 분리** — 화원에서 100 cm 떨어진 곳에 체력 100인 WorldDynamic 상자를 둔다. 두 액터의 겹침 이벤트를 켜고 상자의 bCanBurn을 끈다. 기본 영역 피해라면 첫 0.5초 후 95, 1초 후 90이 예상된다. 피해가 없으면 ApplyFireAreaDamage의 OverlappingActors부터 확인한다.
3. **전파 분리** — 상자의 bCanBurn만 켜고 자동 발화는 끈다. 첫 영역 피해 후에도 Ignite로 불이 붙는지 확인한다. 역전파 영향을 없애려면 상자의 bIgniteOtherDestructibleObjects를 끄고 FireAreaDamage를 0으로 둔다.
4. **폭발 감쇠** — 폭발형 한 개와 단일 충돌체를 가진 일반 상자를 사용한다. 상자의 MaxHealth를 200으로 두고 원점 간 거리를 250 cm로 맞춘다. 상자가 WorldDynamic 채널을 Block하고 한 번 검출되면 잔여 체력은 140이다. 연쇄 폭발 테스트는 재진입 방어를 적용한 뒤 진행하는 편이 안전하다.
5. **차폐 및 저장** — 수류탄과 대상 사이에 Visibility를 막는 벽을 두고 시야 옵션을 비교한다. 별도로 연소 도중 저장 후 로드하여 잔여 연소 시간, 다음 자체 피해 시점, 영역 주기의 재시작을 각각 확인한다.


<a id="fire-visuals"></a>

## 6. 화염과 폭발 시각 효과 (2026-12-24)

[FireVisualLibrary.cpp](../Source/FPS_BoranagaJin/Private/Objects/FireVisualLibrary.cpp)의 Looks 배열에서 여섯 종류를 관리한다. 프로젝트에 포함된 Fire_EXP_Vol01_Free의 Niagara 시스템을 사용한다. 연소는 소화할 때까지 유지되고 폭발은 한 번 재생된다. 연기와 불티는 각 시스템 안에서 조절한다. 파괴 시 BreakEffect는 재질별 파편용으로 남겨 같은 폭발을 두 번 재생하지 않도록 한다.

| 프리셋 | 추천 대상과 표현 | 크기 | 화염 강도 | 연기 강도 | 불티 발생량 |
|---|---|---:|---:|---:|---:|
| SmallBurn | 소형 장치, 밝은 황색 불꽃과 옅은 연기 | 0.80 | 1.05 | 0.50 | 0.35 |
| CargoBurn | 화물 상자, 주황색 불꽃과 회색 연기 | 0.95 | 1.15 | 0.78 | 0.65 |
| HeavyBurn | 대형 설비, 주홍색 불꽃과 짙은 연기 | 1.08 | 1.25 | 1.05 | 0.90 |
| ProjectileBlast | 폭발탄, 밝은 황백색 섬광과 적은 연기 | 0.85 | 1.35 | 0.45 | 0.45 |
| GrenadeBlast | 수류탄, 주황색 폭발과 불티 | 0.97 | 1.20 | 0.75 | 0.85 |
| TankBlast | 폭발형 파괴물, 붉은 화염과 짙은 연기 | 1.10 | 1.30 | 1.05 | 1.00 |

표의 값은 소형·중형·대형 **각 원본의 기본값에 곱하는 배율**이다. 크기는 Flame_Size, Smoke_Size, EXP_Size, Glow_Size 중 시스템에 있는 항목에 적용한다. 불티는 Spark_Rate 또는 Spark_Spawn에 적용한다. 색상은 개별 선형 RGB 값으로 지정한다. 지원하는 타입과 일치하는 파라미터만 조정한다. 크기를 바꿔도 피해 반경은 유지된다.

### 런타임에서 사용하는 방법

1. 파괴물 BP에서 Can Burn을 켠다. Fire Effect를 비우고 Burn Visual Preset으로 연소 종류를 선택한다. 기본은 SmallBurn이다. Ignite를 호출하면 IntactMesh에 붙고 StopBurning 시 비활성화된다.
2. 폭발형 오브젝트의 Explosion Effect가 비어 있으면 TankBlast를 사용한다. 투사체 데이터에서 bIsExplosive가 켜져 있고 Explosion Effect가 비어 있으면 일반 폭발탄은 ProjectileBlast, 투척 수류탄은 GrenadeBlast를 사용한다. 일반 폭발탄은 ApplyExplosiveDamage 진입 시 폭심에 효과를 생성한다. 유도 종료 시에는 같은 효과를 중복 호출하지 않는다.
3. **지정된 효과가 우선한다.** 여섯 원본 중 같은 종류의 시스템을 명시하면 그 원본에 대응하는 프리셋으로 조절한다. 다른 Niagara나 아래에서 생성한 독립 애셋은 그대로 재생한다. 의도적으로 효과를 숨기기 위해 빈 슬롯을 쓰던 경우에는 이제 기본 효과가 나타난다.
4. 원본은 변경하지 않는다. 컴포넌트 활성화 전에 색상과 배율을 적용한다. 비어 있는 슬롯의 원본은 처음 필요할 때 동기 로드하므로 첫 재생에서 지연이 있는지 점검한다. 패키징에서 누락되지 않도록 DefaultGame.ini에 원본 Loop와 EXP 폴더를 포함했다.

### 별도 편집 가능한 Niagara 애셋 만들기

독립 애셋은 원하는 효과를 Niagara Editor에서 추가로 변경할 때 사용한다. 런타임 프리셋만 사용하려면 이 과정은 생략할 수 있다.

1. Development Editor 빌드 후 에디터를 닫고 프로젝트 루트의 [CreateFireEffects.cmd](../Tools/CreateFireEffects.cmd)를 실행한다. 기본 설치 경로는 C 드라이브 Epic Games의 UE_5.7이다.
2. [create_fire_effects.py](../Tools/Python/create_fire_effects.py)가 원본을 복제하고 C++ BakeFirePreset을 호출한다. 생성 경로는 `/Game/BORANAGA/Effect/Fire/NS_BJ_<프리셋명>`이다. 같은 이름의 파일은 덮어쓰지 않는다. 생성 태그가 다르면 중단한다. 배율이 중복 적용되므로 이미 완료된 애셋에 BakeFirePreset을 다시 호출하지 않는다.
3. 배치 파일은 별도 에디터 프로세스에서 여섯 시스템을 다시 로드하고 타입과 생성 태그를 확인한다. 성공하면 `Saved/FireEffects/verify.ok`에 여섯 경로가 기록된다. 실패하면 create.log 또는 verify.log를 확인한다. 로그도 없으면 Python 실행 전 에디터 시작 단계에서 멈췄을 수 있다.
4. 생성한 시스템을 조정했다면 해당 BP 또는 데이터 테이블의 Fire Effect / Explosion Effect에 직접 지정해야 수정한 값이 반영된다. 생성 스크립트는 BP나 데이터 테이블을 수정하지 않는다.

### 검증 범위

Development Editor 빌드 성공, 여섯 원본 파일과 주요 User 파라미터 이름 확인, Python 구문 검사 완료. 작업 환경에서 에디터가 생성 로그 및 완료 파일 없이 종료되어 독립 애셋 저장과 재로드, PIE 화면은 확인하지 못했다. PIE에서는 각 연소 효과가 소화되는지, 폭발을 연속 재생해도 같은 설정이 유지되는지, 사용자 지정 효과가 보존되는지 확인한다. 4절에 기록된 기존 피해 및 연쇄 폭발 로직은 이번 시각 효과 작업에서 수정하지 않았다.
