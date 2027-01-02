# 플레이어 근접 무기 설계

- 작성: 2027-01-01 (커밋 `e984f0de`와 그 뒤의 커밋하지 않은 변경 기준)
- 상태: 구현했다(2027-01-02). 설계와 달라진 점과 확인하지 못한 것은 **16장**에 있다. 1~15장은 구현 전에 정한 내용이다.
- 설계할 때의 확인 방법: C++ 소스, 기존 문서, 에셋 이름을 읽었다.
- 이 문서의 수치는 모두 **시작값**이다. PIE에서 조정한다.

함께 볼 문서: [투척 모션](ProceduralThrow_Design.md), [투척 무기](ThrowableWeapon_Analysis.md), [Enemy AI](EnemyAI_Design.md) 12.28장, [인벤토리](InventorySystem_Analysis.md)

## 1. 결정한 내용

| 항목 | 결정 |
|---|---|
| 사용 방법 | 손에 들고 쓴다. 총을 든 상태에서는 빠른 근접 공격 키도 쓸 수 있다 |
| 슬롯 | 근접 무기 전용 6번 슬롯을 새로 만든다 |
| 첫 무기 | 쇠지렛대(균형형), 파이프 렌치(느리고 강함) |
| 적에게 주는 효과 | 밀치고 비틀거리게 해서 도망칠 틈을 만든다. 근접 공격으로는 도주하지 않는다 |
| 적 구분 | 근접 공격이 통하는 적과 통하지 않는 적을 나눈다 |
| 좌클릭 | 일반 공격 |
| 우클릭 | 막기(누르고 있는 동안) |
| 비용 | 스태미나. 내구도는 없다 |
| 물건 | 부술 수 있는 물건은 모두 부순다. 대신 큰 소리가 난다 |

질문하지 않고 정한 것은 다음과 같다. 바꾸기 쉬운 값이므로 다르게 원하면 알려 주면 된다.

| 항목 | 기본값 | 이유 |
|---|---|---|
| 강공격 | 없음 | 우클릭이 막기가 되었다. 강한 한 방은 렌치가 맡는다 |
| 빠른 근접 공격 키 | `C` | 현재 입력 매핑과 디버그 키에서 쓰지 않는다. 설정 화면에서 바꿀 수 있다 |
| 지금 있는 적 | 근접 공격이 통한다 | 기존 적의 동작을 기준으로 삼는다 |
| 통하지 않는 적의 공격 | 막을 수 있다 | 공격이 통하는지와 막을 수 있는지를 별도 값으로 둔다 |
| 두 무기의 손 | 한손 | 왼손에 손전등을 들 수 있게 한다 |

## 2. 먼저 알아야 할 현재 구조

설계를 좌우한 사실만 적는다.

| 사실 | 위치 | 설계에 미치는 영향 |
|---|---|---|
| 적은 공격을 시작하고 0.5초 뒤에 피해를 준다(2027-01-01 구현) | `EnemyStateMachineComponent_Attack.cpp` | 보고 막을 수 있다. 막기 판정은 타격 시점에 연결한다 (7장) |
| 적은 공격을 시작할 때 최대 130cm를 내딛어 110cm 앞까지 온다. 타격은 240cm까지, 정면 ±35도까지 닿는다 | `FEnemyAttackSettings` | 적의 사거리가 플레이어(170/155cm)보다 길다. 거리 싸움으로는 이길 수 없고, 막거나 옆으로 피한 뒤 내딛어 온 적을 친다 |
| 비틀거리면 진행 중인 공격이 취소된다 | `StartHitStagger` → `CancelAttackAction` | 예비 동작 0.5초 안에 비틀거리게 하면 공격을 끊는다 (6.2) |
| 총알도 피해 종류가 `Melee`로 들어온다 | `Projectile.cpp`의 `ApplyDamage` 호출 | 종류만으로 근접 무기를 구분할 수 없다. 별도 표시가 필요하다 (5.4) |
| 1.5초 안에 피해 35가 쌓이면 적이 도주한다(C++ 기본값) | `NotifyDamageReceived`, `ShouldFlee` | 근접 피해는 이 계산에서 빼야 한다 (6.3) |
| 부위별 피격 반응은 총알의 명중 횟수로 계산한다 | `NotifyBodyPartHit` | 근접 공격은 따로 계산해야 비틀거림이 겹치지 않는다 |
| `AWeapon`은 탄약, 재장전, 조준, 반동과 묶여 있다 | `Weapon.h` | 상속하지 않고 `AItem`에서 새 클래스를 만든다 |
| 투척 동작은 코드로 만든 키 포즈와 Two Bone IK로 움직인다 | `ThrowMotionSettings.h`, `UpdateThrowPose` | 휘두르기와 막기도 같은 방식으로 만든다 |
| 퀵슬롯 5개가 C++과 위젯에 고정되어 있다 | `QuickSlotCount`, `UQuickSlotWidget::UpdateQuickSlots` | 두 곳과 위젯 Blueprint를 함께 바꾼다 |
| 손전등은 번호로 직접 호출된다(`SelectQuickSlot(4)`) | `InventorySystemComponent.cpp` | 새 슬롯은 맨 뒤(인덱스 5)에 붙여 기존 번호를 지킨다 |

## 3. 전체 구조

```text
입력
 ├ 좌클릭 / 우클릭 ─→ AMeleeWeapon (6번 슬롯으로 손에 들었을 때)
 └ C ─→ UPlayerMeleeComponent ─→ AMeleeWeapon (총을 든 채 왼손으로)
                                   │
                    FMeleeHitTrace: 판정만 담당
                     ├ 적 ─→ AEnemyBase::ReceiveDamage ─→ NotifyMeleeHit (밀침, 비틀거림)
                     ├ 물건 ─→ FGasImpactLibrary::ApplyHitDamage
                     └ 벽 ─→ 튕김
적의 공격
 예비 동작(0.5초) ─→ StrikeBlow ─→ ApplyAttackDamage ─→ ACharacterPlayer::ReceiveDamage ─→ UPlayerMeleeComponent::ResolveGuard
```

| 새 타입 | 역할 |
|---|---|
| `AMeleeWeapon : AItem` | 상태, 시간, 판정 호출, 소리, 장착과 해제. `BP_Melee_Crowbar`, `BP_Melee_PipeWrench`의 부모 |
| `FMeleeWeaponData` (`DT_MeleeWeapon`) | 무기별 수치와 메시, 소리, 아이콘 |
| `UPlayerMeleeComponent` | 빠른 근접 공격의 흐름과 막기 계산. 이미 큰 인벤토리 컴포넌트에 넣지 않는다 |
| `FMeleeHitTrace` | 월드를 읽어 맞은 대상을 돌려주는 함수. 무기 상태 없이 테스트할 수 있다 |
| `FMeleeMotionSettings` (`DT_PlayerAnim`) | 팔의 키 포즈. 두 무기가 함께 쓴다 |
| `FEnemyMeleeSettings` | 적마다 근접 공격이 통하는지, 막을 수 있는지, 얼마나 밀리는지 |

## 4. 인벤토리와 입력

### 4.1. 슬롯

- `EQuickSlotType::MeleeWeapon`, `EInventoryName::MeleeWeapon`, `EItemName::ItemName_Crowbar`, `ItemName_PipeWrench`를 **각 enum의 맨 뒤에** 추가한다. 중간에 넣으면 저장된 에셋의 값이 밀린다. `ENUM_RANGE_BY_FIRST_AND_LAST`의 마지막 값도 바꾼다.
- `MeleeWeaponInventory`는 한 칸이다. 두 번째 무기를 주우려고 하면 총과 같은 방식으로 "슬롯이 가득 찼다"고 알린다. 같은 무기를 이미 가지고 있으면 `AlreadyOwnedWeapon`을 돌려준다.
- `EPickupResult::MeleeSlotFull`을 추가하고 `UInteractionComponent`에 안내 문구를 넣는다.
- `QuickSlotCount`는 6이 된다. 휠 선택은 슬롯 배열을 순회하므로 자동으로 포함되고, 빈 슬롯은 지금처럼 건너뛴다.

근접 무기를 기타 아이템으로 오인하는 곳을 함께 고쳐야 한다.

| 함수 | 수정 |
|---|---|
| `TryStorePickup` | 근접 무기 분기를 기타 아이템 분기보다 먼저 둔다 |
| `AddItemFromPickUp` | 근접 무기를 거부한다 |
| `ResolveInventorySaveData` | `default` 분기에서 근접 무기를 제외하고 전용 분기를 만든다 |
| `IsQuickSlotCompatible`, `GetInventory`, `GetInventoryConst`, `SwitchToNextItem`, 버리기 경로 | 근접 무기 분기 추가 |

### 4.2. 입력

| 키 | 근접 무기를 들었을 때 | 총을 들었을 때 | 맨손, 투척 무기, 손전등 |
|---|---|---|---|
| 좌클릭 | 일반 공격 | 기존과 같음 | 기존과 같음 |
| 우클릭 | 누르는 동안 막기 | 기존과 같음 | 기존과 같음 |
| `6` | - | 근접 무기로 바꾼다 | 근접 무기로 바꾼다 |
| `C` | 일반 공격 | 왼손으로 한 번 공격 | 근접 무기로 바꾼다 |

- `IA_QuickSlot6`, `IA_QuickMelee`를 만들어 `IMC_Weapons`에 넣고, `GameKeyBindings::GetRows()`에 `Slot6`과 `QuickMelee` 행을 추가한다. 이름은 IMC의 매핑 이름과 같아야 한다.
- 좌클릭은 `LeftSingleShotAction`, 우클릭은 `RightHoldAction`을 쓴다. `RightHoldAction`은 시작뿐 아니라 **떼는 입력(Completed, Canceled)도** 바인딩한다.
- 메뉴, 사다리, 운반처럼 `IsGameplayItemInputBlocked()`가 참인 상황에서는 휘두르기를 취소하고 막기를 내린다. 메뉴를 닫았을 때 자동으로 다시 막지 않는다.
- 엎드린 상태에서는 공격과 막기를 할 수 없다. 앉은 상태에서는 할 수 있다.

## 5. 공격

### 5.1. 상태와 시간

상태는 `Unequipped`, `Switching`, `Idle`, `Swinging`, `Guarding`, `GuardBroken`이다.

한 번 휘두르는 동작은 예비, 판정, 회복으로 나눈다. 무기의 경과 시간 하나만 기준으로 삼고 애니메이션은 그 값을 읽는다. 그래야 보이는 동작과 판정이 어긋나지 않는다.

| 값 | 쇠지렛대 | 파이프 렌치 |
|---|---|---|
| 예비 | 0.16초 | 0.30초 |
| 판정 | 0.10초 | 0.12초 |
| 회복 | 0.34초 | 0.58초 |
| 합계 | 0.60초 | 1.00초 |
| 사거리(카메라부터) | 170cm | 155cm |
| 적 피해 | 12 | 25 |
| 물건 피해 | 35 | 60 |
| 비틀거림 수치 | 1 | 2 |
| 밀치는 속도 | 초당 250cm | 초당 400cm |
| 공격 스태미나 | 90 | 150 |

- 공격은 오른쪽에서 왼쪽, 왼쪽에서 오른쪽으로 번갈아 나간다. 모양만 다르고 성능은 같다.
- 회복 시간의 마지막 0.2초에 누른 입력은 저장했다가 이어서 공격한다.
- 판정이 끝난 뒤의 회복 중에는 막기로 바꿀 수 있다. 예비와 판정 중에는 바꿀 수 없다.
- 스태미나는 시작할 때 쓴다. 부족하면 공격이 시작되지 않는다. 중간에 취소되어도 돌려주지 않는다.
- 최대 스태미나가 C++ 기본값 1000이라면 쇠지렛대는 연속 11번, 렌치는 6번이다. 달리기(초당 50)와 같은 자원을 쓰므로 많이 싸우면 도망칠 힘이 줄어든다.

### 5.2. 적 판정

1. 판정 시간 동안 카메라에서 좌우 35도 범위를 부채꼴로 훑는다. 구의 반지름은 12cm다.
2. 지난 프레임과 이번 프레임의 각도 사이를 10도 이하로 나눠 검사한다. 프레임이 낮아도 적을 건너뛰지 않는다.
3. 총알과 같은 `PlayerProjectile` 채널을 쓰고, `Projectile.cpp`처럼 Pawn과 적 채널은 Overlap으로 바꾼다. 벽을 기는 적의 `SurfaceHitBody`도 총알과 같은 방식으로 맞게 하기 위해서다.
4. 결과를 가까운 순서로 읽다가 막는 물체를 만나면 그 방향은 끝낸다. 벽이나 닫힌 문 너머의 적은 맞지 않는다.
5. 한 번 휘두를 때 같은 적은 한 번만, 적은 최대 두 명까지 맞는다.
6. 플레이어, 무기, 떨어진 아이템은 무시한다.

### 5.3. 물건과 벽 판정

물건은 부채꼴로 판정하지 않는다. 복도에서 적을 때리다가 옆의 가스관을 터뜨리는 일을 막기 위해서다. **화면 중앙의 물건만** 판정 시간의 중간에 한 번 검사한다. 반지름 12cm의 구를 쓰므로 전선처럼 가는 물건도 맞는다.

- 부술 수 있는 물건이면 `FGasImpactLibrary::ApplyHitDamage`로 물건 피해를 준다. 이 함수가 가스관은 정확한 명중 위치로, 나머지는 `ReceiveDamage`로 보낸다.
- `ImpactPoint`와 `HitDirection`을 꼭 채운다. 창문의 구멍과 파편 방향이 이 값을 쓴다.
- 부술 수 없는 벽이면 무기가 튕기고 회복 시간이 0.15초 길어진다.
- 이미 적을 맞혔다면 벽에는 튕기지 않는다.

C++ 기본 체력으로 계산한 필요 횟수는 다음과 같다. Blueprint에서 체력을 바꿨다면 달라진다.

| 물건 | 체력 | 쇠지렛대 | 렌치 |
|---|---|---|---|
| 전선 | 10 | 1 | 1 |
| 창문 | 100 | 3 | 2 |
| 철제 사물함 | 200 | 6 | 4 |
| 가스관, 사다리 | 300 | 9 | 5 |
| 엘리베이터 | 1000 | 29 | 17 |

가스관은 피해가 1 이상이면 구멍이 나므로(`MinimumPunctureDamage`) **첫 타격부터 가스가 샌다.** 의도한 위험으로 두되, PIE에서 너무 쉽게 느껴지면 근접 공격용 최소 피해를 따로 둔다.

### 5.4. 피해 정보

`FDamageParams`에 두 값을 추가한다.

```cpp
/** 플레이어가 근접 무기로 때렸다. DamageType만으로는 총알과 구분할 수 없다. */
bool bMeleeWeapon = false;
/** 비틀거림 수치. bMeleeWeapon일 때만 쓴다. */
float MeleeStaggerPower = 0.f;
```

밀치는 방향과 속도는 이미 있는 `ImpulseDirection`, `ImpulseMagnitude`를 쓴다. 총알의 피해 종류를 `Bullet`으로 바로잡는 방법도 있지만, 적의 추격 반응, 창문, 가스관, 플레이어 호흡이 지금 값에 맞춰져 있어 이번 범위에서는 건드리지 않는다.

## 6. 적의 반응

### 6.1. 통하는 적과 통하지 않는 적

부위별 피격 설정과 같은 위치인 `UEnemyStateMachineComponent`에 `FEnemyMeleeSettings`를 둔다. 적 Blueprint마다 값을 정할 수 있어서 새 적을 만들 때 C++을 고칠 필요가 없다.

| 값 | 기본 | 뜻 |
|---|---|---|
| `Response` | `Vulnerable` | `Vulnerable`: 통한다. `Immune`: 통하지 않는다 |
| `DamageScale` | 1.0 | 근접 피해 배율 |
| `StaggerThreshold` | 2 | 비틀거리는 데 필요한 수치 |
| `StaggerMemory` | 3초 | 수치가 쌓여 있는 시간 |
| `StaggerDuration` | 0.8초 | 비틀거리는 시간 |
| `StaggerCooldown` | 4초 | 비틀거리기 시작한 뒤 다시 비틀거리지 않는 시간 |
| `PushScale` | 1.0 | 밀리는 정도 |
| `bAttackCanBeBlocked` | true | 이 적의 공격을 막을 수 있는지 |

| 결과 | 통하는 적 | 통하지 않는 적 |
|---|---|---|
| 피해 | 받는다 | 0 |
| 움찔거림 | 맞은 부위가 움찔한다 | 없다 |
| 밀침, 비틀거림 | 있다 | 없다 |
| 플레이어 무기 | 그대로 휘두른다 | 튕기고 회복 시간이 0.35초 길어진다 |
| 소리와 효과 | 살을 치는 둔한 소리 | 단단한 것을 치는 소리와 불꽃 |
| 적의 인식 | 맞은 방향을 안다 | 맞은 방향을 안다 |

통하지 않는 적은 **첫 타격에서 바로 알 수 있어야 한다.** 그래서 소리, 튕기는 동작, 불꽃을 모두 다르게 한다. 외형으로도 구분되게 하는 것은 적을 만들 때 정한다.

지금 코드는 실제로 들어간 피해가 0보다 클 때만 부위 반응을 부르고 `NotifyDamageReceived`도 피해가 0이면 바로 끝난다. 그래서 `NotifyMeleeHit`는 피해가 0이어도 부르고, 맞은 방향은 그 안에서 직접 `RememberEvidence`로 남긴다. 때린 사람의 정확한 위치는 지금 규칙대로 알려 주지 않는다.

### 6.2. 밀침과 비틀거림

`ReceiveDamage`에서 `bMeleeWeapon`이면 `NotifyBodyPartHit` 대신 새 함수 `NotifyMeleeHit`를 부른다.

1. 맞은 부위에 기존 `AddHitFlinch`를 적용한다.
2. `StaggerMemory` 안에 쌓인 수치에 이번 수치를 더한다.
3. 기준을 넘으면 기존 `StartHitStagger`로 비틀거리게 하고, `LastAttackTime`을 지금으로 바꿔 다음 공격을 늦춘다.
4. 비틀거릴 때만 플레이어 반대쪽 수평 방향으로 민다.

**공격 끊기.** 적의 예비 동작은 0.5초이고 무기의 예비는 쇠지렛대 0.16초, 렌치 0.30초다. 적이 팔을 드는 것을 보고 바로 치면 비틀거림으로 공격이 취소된다. 단, 렌치는 첫 타격, 쇠지렛대는 쌓인 수치가 1 이상일 때의 타격만 그렇다. 기준을 넘지 못한 타격은 움찔거림만 주고 적의 공격은 그대로 들어온다.

**밀치는 시점.** `UpdateHitStagger`가 매 틱 `Task_StopMovement()`를 부르므로 한 번 준 속도는 바로 사라진다. 내딛기(`UpdateLunge`)와 같이 비틀거리는 동안 매 틱 속도를 쓰고 0.3초에 걸쳐 줄인다. 가는 길에 NavMesh가 없으면 밀지 않는다.

쇠지렛대는 두 번, 렌치는 한 번 맞히면 비틀거린다. `StaggerCooldown` 동안에는 움찔거리기만 하므로 계속 때려서 묶어 둘 수는 없다. 그 사이에 도망치거나 막아야 한다.

`CanHitStagger`가 거짓인 상황(도주, 숨기, 사다리와 벽 이동, 섬광 실명, 가스와 불 회피 등)에서는 비틀거림과 밀침이 없다. 벽이나 천장에 붙은 적도 피해와 움찔거림만 받는다.

### 6.3. 도주하지 않게 하기

`NotifyDamageReceived`에 근접 무기 여부를 넘긴다. 근접 공격이면 다음 두 가지를 건너뛴다.

- `AccumulatedBurstDamage`에 더하지 않는다.
- `ShouldFlee()`를 검사하지 않는다. 총으로 이미 체력이 30% 이하가 된 적을 쳐도 그 타격 때문에 도주하지 않는다.

총으로 쌓은 수치는 지우지 않으므로, 근접 공격 뒤에 총을 맞으면 기존 규칙대로 도주할 수 있다. 문서 기준 적의 체력은 10,000이라 근접 무기로 처치하는 것은 사실상 불가능하다.

## 7. 막기

### 7.1. 막을 공격의 모습 (구현되어 있다)

적의 공격은 [EnemyAI_Design.md](EnemyAI_Design.md) §12.42로 이미 나뉘어 있다. 근접 무기가 쓸 사실만 적는다.

| 시각 | 적 | 플레이어가 할 수 있는 일 |
|---|---|---|
| 0초 | 공격 시작. 소리를 내고 팔을 든다. 멀면 내딛는다. 재사용 대기 1.5초가 시작된다 | 우클릭으로 막기. 0.12초 뒤부터 유효하므로 0.38초의 여유가 있다 |
| ~0.35초 | 앞 70%까지만 플레이어를 따라 돈다 | 이 뒤에 옆으로 피하면 헛친다 |
| 0.5초 | 타격. 240cm, ±35도, 시야를 확인하고 `ApplyAttackDamage` | 막기 판정이 여기서 일어난다 |
| 0.7~1.05초 | 팔을 거둔다 | 반격 |

- 예비 동작, 헛침, 취소는 새로 만들지 않는다. 이 설계에서 3단계에 남은 일은 막기뿐이다.
- `LastAttackTime`은 이제 타격이 아니라 **시작** 시각이다. 막지 않으면 타격 1.0초 뒤에 다음 공격이 시작된다. 막으면 `LastAttackTime`을 막은 순간으로 바꾸므로 1.5초 뒤가 된다. 막기로 얻는 틈은 0.5초이며, 타격 뒤 쇠지렛대 한두 번을 칠 수 있다.
- 사다리, 벽, 천장에서의 공격과 `AttackMotion.bEnable`이 꺼진 적의 공격은 지금도 즉시 들어온다. 막기 자세를 미리 취하고 있을 때만 막을 수 있다.

### 7.2. 막기 판정

`ACharacterPlayer::ReceiveDamage`에서 체력을 줄이기 전에 `UPlayerMeleeComponent::ResolveGuard`를 부른다. 다음을 모두 만족하면 막는다.

- 근접 무기를 들고 `Guarding` 상태이며, 막기를 시작한 지 0.12초가 지났다.
- 피해 종류가 `Melee`이고 `DamageCauser`가 `AEnemyBase`다.
- 그 적의 `bAttackCanBeBlocked`가 참이다.
- 적이 플레이어가 바라보는 방향의 좌우 60도 안에 있다.
- 막기 스태미나가 남아 있다.

| 값 | 쇠지렛대 | 파이프 렌치 |
|---|---|---|
| 피해 감소 | 70% | 85% |
| 막을 때 스태미나 | 120 | 100 |
| 막는 동안 이동 속도 | 0.6배 | 0.5배 |

| 결과 | 처리 |
|---|---|
| 막음 | 줄어든 피해만 받고, 피격 감속은 걸리지 않는다. 적의 `LastAttackTime`을 막은 순간으로 바꿔 반격할 틈을 준다(`NotifyAttackBlocked`) |
| 스태미나 부족 | 피해를 모두 받고 `GuardBroken`이 된다. 1초 동안 공격과 막기를 할 수 없다 |
| 막을 수 없는 적 | 피해를 모두 받는다. 막기 자세는 유지된다 |
| 옆이나 뒤 | 피해를 모두 받는다 |

- 피해 감소는 최대 95%로 제한한다. 피해가 0이 되면 `ReceiveDamage`가 중간에 끝나 호흡, 심장 박동 같은 후속 처리가 빠지기 때문이다.
- `FDamageParams`에 `bBlocked`를 추가하고, `NotifyDamageData`가 이 값을 보고 피격 감속을 건너뛴다. 카메라 흔들림도 피격용 대신 약한 막기용을 쓴다.
- 막는 동안에는 달릴 수 없다. 달리는 중에 막으면 달리기를 멈춘다. 이동 속도는 `GetFiringMovementSpeedMultiplier`에 근접 무기 분기를 넣어 기존 보간을 그대로 쓴다.
- 총알, 폭발, 전기, 가스는 막을 수 없다.

## 8. 빠른 근접 공격

총을 바꾸지 않고 왼손으로 한 번 휘두른다. 총을 넣고 꺼내는 과정을 거치면 급할 때 쓸 수 없기 때문이다.

1. 근접 무기가 없거나, 무기를 바꾸는 중이거나, 입력이 막혀 있으면 무시한다.
2. 인벤토리에 `bGameplayItemInputBlockedByQuickMelee`를 켠다. 기존 운반 기능의 `SetGameplayItemInputBlockedByCarry`와 같은 방식이다. 총의 사격, 조준, 재장전이 기존 경로로 중단된다.
3. 총은 오른손에 든 채 아래로 내리고, 근접 무기를 왼손에 보이게 한다.
4. 일반 공격과 같은 판정을 한 번 한다.
5. 무기를 숨기고 입력 차단을 푼다. 누르고 있던 키 때문에 저절로 사격하지 않는다.

| 값 | 내용 |
|---|---|
| 전체 시간 | 무기 시간의 1.15배 |
| 적 피해, 물건 피해 | 0.7배 |
| 비틀거림 수치 | 1로 고정. 렌치도 두 번 맞혀야 한다 |
| 스태미나 | 1.2배 |
| 막기 | 할 수 없다 |

- 재장전 중에도 쓸 수 있고, 재장전은 취소된다.
- 왼손에 손전등을 켜고 있으면 왼손을 쓸 수 없으므로 6번 슬롯의 근접 무기로 바꾼다.
- 입력 차단 값이 켜져 있어도 이 공격은 진행되어야 한다. 그래서 공격 진행은 무기의 입력이 아니라 `UPlayerMeleeComponent`가 맡는다.
- 사망, 사다리, 장면 연출, 무기 버리기로 중단되면 차단 값을 반드시 푼다. 종료 처리는 함수 하나로 모은다.

## 9. 소리와 적의 청각

| 상황 | 적이 듣는 거리 |
|---|---|
| 헛침 | 알리지 않는다 |
| 적을 때림 | 12m |
| 막음 | 15m |
| 벽이나 물건을 때림, 통하지 않는 적에게 튕김 | 25m |

기존 값과 비교하면 문이 12m, 발사체 충돌이 25m다.

`UAISense_Hearing::ReportNoiseEvent`를 `MeleeImpact` 태그로 부른다. 일반 소리로 처리되어 적이 그 자리를 조사하러 온다. `UEnemyCombatNoiseLibrary`의 발사체 충돌은 쓰지 않는다. 적이 위험물로 여겨 피하는 반응이 나오기 때문이다.

필요한 소리는 휘두르기, 살, 금속, 유리와 그 밖의 표면, 튕김, 막기, 막기 깨짐이다. 처음에는 임시 소리로 만든다. 재질별 소리는 명중한 표면의 Physical Material로 고르고, 없으면 금속 소리를 쓴다.

## 10. 팔 동작

투척과 같은 방식이다. C++이 카메라 기준 손 위치, 회전, 팔꿈치를 계산하고 ABP의 Two Bone IK가 팔을 맞춘다. 좌표는 X 앞, Y 오른쪽, Z 위, 단위는 cm다.

| 포즈 | 오른손 시작값 | 모습 |
|---|---|---|
| `Ready` | (32, 18, -20) | 무기를 오른쪽 아래에 든다 |
| `WindUpRight` | (14, 34, 2) | 오른쪽 어깨 위로 당긴다 |
| `ImpactRight` | (46, 6, -4) | 화면 중앙을 지난다. 판정의 중간 |
| `FollowRight` | (36, -14, -20) | 왼쪽 아래로 지나간다 |
| `WindUpLeft`, `ImpactLeft`, `FollowLeft` | `FollowRight` 근처에서 반대로 | 되돌려 친다 |
| `Guard` | (34, 8, -6) | 무기를 얼굴 앞에 비스듬히 든다 |
| `GuardHit` | (26, 9, -9) | 막은 충격으로 밀렸다가 돌아온다 |
| `Bounce` | (28, 20, -4) | 튕겨서 뒤로 젖혀진다 |
| `QuickLeft` 묶음 | 좌우를 뒤집은 값 | 왼손 공격 |

회전값과 팔꿈치는 정지 화면을 찍으며 맞춘다. 팔 길이가 63.4cm이므로 어깨에서 손목까지 60cm를 넘지 않는지 테스트로 확인한다.

- `FThrowPoseKey`와 Hermite 보간을 다시 쓴다. 보간 함수는 `ThrowMotionSettings.cpp` 안에 숨어 있고 키 개수가 고정이므로, 개수를 받는 공용 함수로 먼저 분리한다. 분리 전후의 투척 포즈가 같은지 테스트한다.
- `UpdateMeleePose()`의 출력은 `MeleeAlpha`, `MeleeGripAlpha`, 두 손의 위치, 회전, 팔꿈치다.
- ABP에는 투척 레이어와 줍기 레이어 사이에 근접 레이어 하나를 추가한다. 빠른 근접 공격은 같은 레이어에서 왼팔만 켠다.
- 걷기, 앉기, 달리기 흔들림은 투척의 `WalkMotion`, `CrouchMotion`, `SprintMotion`을 같은 방식으로 쓴다.
- 맨손 레이어의 `IsBareHanded()`는 손에 든 아이템이 있으면 거짓이므로 겹치지 않는다.
- 적을 맞히면 포즈만 0.05초 멈춰 타격감을 준다. 게임 시간은 멈추지 않는다.
- 손가락은 투척용 쥐는 포즈를 먼저 쓰고, 어색하면 막대를 쥐는 한 프레임 포즈를 만든다.

왼손 손전등은 현재 `CurrWeapon`이 한손 무기일 때만 켤 수 있다. `IsOffHandToggleSlot`과 `ToggleFlashLight`의 조건을 "왼손이 비는 아이템을 들었는가"로 바꾼다. 총과 쓰는 Harries 자세는 두 손목을 교차하므로 휘두르는 동작과 맞지 않는다. 근접 무기에서는 왼손을 따로 드는 자세를 쓴다. 이 작업은 마지막 단계로 미뤄도 나머지가 동작한다. 그 전까지는 `F`를 누르면 손전등으로 바뀐다.

## 11. 화면, 저장, 배치

**화면**
- `UQuickSlotWidget`의 고정된 5칸 배열을 6칸으로 바꾸고 `QuickSlot6`을 추가한다. `WBP`를 고치기 전에도 위젯이 컴파일되도록 `BindWidgetOptional`로 둔다.
- 인벤토리에 근접 무기 칸 하나를 추가한다. 탄약 표시는 숨긴다.
- 조준점은 작은 점만 표시한다. 적을 맞혔을 때와 튕겼을 때를 다르게 보여 준다.

**저장**
- `FPlayerSaveData`에 `MeleeWeaponInventorySlots`를 추가하고 초기화, 쓰기, 읽기, `CollectSavedInventoryIDs`, `ValidateInventorySnapshot`, `CanRestorePlayerInventory`에 모두 넣는다.
- `CurrentSaveVersion`을 6으로 올린다. 이전 저장에는 배열이 없으므로 빈 슬롯으로 읽는다.
- 무기 자체에 저장할 값은 없다. 내구도가 없기 때문이다. `DT_Item`의 `ItemID`는 꼭 채운다. 비어 있으면 주울 수 없다.

**배치**
- 메시는 `SM_SP_Crowbar`, `SM_SP_PipeWrench`를 쓴다. 가져온 메시의 크기와 축은 아직 재지 않았다. 손에 맞추는 위치와 회전은 `DT_MeleeWeapon`의 `GripTransform`으로 정한다.
- 줍는 아이템 `BP_PickUp_Crowbar`, `BP_PickUp_PipeWrench`를 만든다.
- `UItemSpawnConfig`에 `AMeleeWeapon` 분류를 추가한다. 비율의 시작값은 8, 희귀도는 쇠지렛대 Common, 렌치 Uncommon이다. 넣지 않으면 기타 아이템(`AItem`)의 비율에 섞인다. 이미 만들어진 `DA_ItemSpawnConfig_Default`에도 직접 추가해야 한다.

## 12. 바꿀 파일

| 구분 | 파일 | 내용 |
|---|---|---|
| 새 파일 | `Items/Weapons/Melee/MeleeWeapon.h/.cpp` | 무기 |
| | `Items/Weapons/Melee/MeleeHitTrace.h/.cpp` | 판정 |
| | `Characters/Player/PlayerMeleeComponent.h/.cpp` | 빠른 공격, 막기 |
| | `Characters/Player/MeleeMotionSettings.h/.cpp` | 키 포즈 |
| | `Data/MeleeWeaponData.h` | 데이터 행 |
| | `Characters/Enemies/EnemyMeleeTypes.h` | 적별 설정 |
| | `Characters/Enemies/EnemyStateMachineComponent_Melee.cpp` | `NotifyMeleeHit`, `NotifyAttackBlocked`, 밀치기 |
| | `Items/Weapons/Melee/MeleeWeaponTests.cpp`, `Characters/Enemies/Tests/EnemyMeleeTests.cpp` | 테스트 |
| 인벤토리 | `InventorySystemComponent`, `QuickSlotType.h`, `InventoryName.h`, `ItemName.h`, `PickupResult.h`, `ItemPickUp` | 4장 |
| 플레이어 | `CharacterPlayer`, `PlayerMovementExternal.cpp`, `PlayerCharacterAnimInstance`, `PlayerAnimationData.h`, `ThrowMotionSettings.cpp` | 7, 8, 10장 |
| 적 | `DamageParams.h`, `EnemyBase`, `EnemyStateMachineComponent`, `EnemyStateMachineComponent_HitReaction.cpp`, `EnemyAnimInstance` | 6, 7장 |
| 기타 | `QuickSlotWidget`, `InteractionComponent`, `GameKeyBindings.cpp`, `SaveDataTypes.h`, `SaveGameSubsystem`, `ItemSpawnConfig.cpp` | 11장 |
| 에셋 | `DT_MeleeWeapon`(새로), `DT_Item`, `DT_PlayerAnim`, `ABP_PlayerCharacter`, `IMC_Weapons`, 입력 액션 2개, 무기와 픽업 BP 4개, 퀵슬롯과 인벤토리 WBP, 소리, 아이콘 | |

적 코드를 바꾸는 단계에서는 `EnemyAI_Design.md`에도 새 장과 버전을 기록한다. 적 공격 변경은 커밋 `1a399420`에 들어가 있어 겹칠 위험이 없다.

## 13. 구현 순서

| 단계 | 내용 | 끝난 기준 |
|---|---|---|
| 1 | 슬롯, 줍기, 버리기, 저장, 장착, 일반 공격 판정, 물건 부수기, 스태미나, 소음 | 임시 포즈로 창문을 부수고, 저장과 불러오기 뒤에도 무기가 남는다 |
| 2 | 적의 밀침과 비틀거림, 통하지 않는 적, 도주 제외 | 두 종류의 적이 다르게 반응한다 |
| 3 | 막기(적 공격의 예비 동작은 구현됨) | 적이 팔을 드는 것을 보고 막을 수 있다 |
| 4 | 팔 동작, ABP 레이어, 카메라 흔들림 | 정지 화면과 팔 길이 검사를 통과한다 |
| 5 | 빠른 근접 공격 | 중단된 뒤에도 총이 정상으로 동작한다 |
| 6 | 화면, 소리, 스폰 배치, 왼손 손전등 | PIE에서 전체 흐름을 확인한다 |

1단계부터 3단계까지가 규칙이고 4단계부터가 표현이다. 3단계가 끝나면 재미를 판단할 수 있으므로, 팔 동작을 다듬기 전에 한 번 플레이해 보기를 권한다.

## 14. 테스트

자동 테스트 이름은 `FPS.Melee.*`와 `FPS.EnemyAI.Melee.*`다.

| 테스트 | 확인할 내용 |
|---|---|
| `Inventory` | 줍기, 중복, 가득 참, 버리기, 6번 선택, 기존 1~5번 유지 |
| `Save` | 저장과 복원, 배열이 없는 버전 5 저장 읽기 |
| `Trace` | 벽 너머는 맞지 않음, 같은 적 한 번, 최대 두 명, 15fps와 120fps 결과 같음 |
| `Objects` | 중앙의 물건만 맞음, 옆의 가스관은 안전함, 창문의 구멍 위치 |
| `Stamina` | 부족하면 공격하지 않음, 취소해도 돌려주지 않음 |
| `Guard` | 정면, 옆, 뒤, 스태미나 부족, 막을 수 없는 적, 총알과 폭발 |
| `Quick` | 재장전 취소, 사망과 사다리로 중단된 뒤 입력 차단 해제 |
| `Motion` | 팔 길이, 공용 보간 분리 전후의 투척 포즈 일치 |
| `Enemy.Stagger` | 쇠지렛대 두 번, 렌치 한 번, 쿨다운 동안 비틀거리지 않음 |
| `Enemy.Immune` | 피해 0, 밀리지 않음, 방향은 앎 |
| `Enemy.NoFlee` | 근접 공격만으로는 도주하지 않음, 총의 도주 규칙은 그대로 |
| `Enemy.Interrupt` | 예비 동작 중에 비틀거리면 공격이 취소되고 피해가 없다 |
| `Enemy.Block` | 실제 적의 타격을 막으면 피해가 줄고 다음 공격이 막은 순간부터 1.5초 뒤에 온다 |

PIE에서는 공격을 보고 막을 시간이 충분한지, 비틀거린 동안 벌어지는 거리가 도망치기에 충분한지, 통하지 않는 적을 첫 타격에 알아차리는지를 본다.

## 15. 위험과 남은 일

| 항목 | 내용 |
|---|---|
| 전투 난이도 | 적의 공격은 이미 보고 피할 수 있다. 막기와 공격 끊기가 더해지면 더 쉬워진다. 막기 스태미나와 `StaggerCooldown`으로 조정한다 |
| 데이터 값 | 적의 도주 기준과 체력, 스태미나, 물건 체력은 C++ 기본값이나 문서로 계산했다. 1단계 전에 실제 DataTable과 Blueprint 값을 확인한다 |
| 밀리는 거리 | 잰 값은 쇠지렛대 40cm, 렌치 64cm다. 모자라면 `PushSpeed`나 적의 `PushScale`을 올린다 |
| 난간과 계단 | 밀린 적이 떨어질 수 있다. 바닥이 없으면 밀지 않는다 |
| 소리, 메시 | 임시 소리로 시작한다. 메시의 크기와 손잡이 축은 에디터에서 재야 한다 |
| 통하지 않는 적 | 어떤 적으로 할지, 외형을 어떻게 구분할지는 적을 만들 때 정한다 |

이번 범위에서 뺀 것은 정확한 순간에 막으면 강하게 밀치는 동작, 뒤에서 기습, 무기 던지기, 쇠지렛대로 잠긴 문 열기, 전선을 칠 때의 감전이다. 기본 기능을 플레이해 본 뒤 필요하면 추가한다.

## 16. 구현 상태 (2027-01-02)

1~6단계를 구현했다. 왼손 손전등과 함께 쓰는 자세만 빠졌다.

**쓰는 법**

| 입력 | 동작 |
|---|---|
| `6` | 근접 무기를 든다. 맨손일 때 주우면 바로 든다 |
| 좌클릭 | 공격 |
| 우클릭 유지 | 막기 |
| `C` | 총을 든 채 왼손으로 한 번 친다. 총이 없으면 근접 무기를 꺼낸다 |

**값을 바꾸는 곳**

| 내용 | 위치 |
|---|---|
| 무기별 피해, 시간, 밀침, 스태미나, 막기, 소리, 쥐는 위치 | `DT_MeleeWeapon` |
| 팔 포즈 | `DT_PlayerAnim`의 `MeleeSettings` |
| 적별 반응 | 적 Blueprint의 `EnemyStateMachineComponent` > `Melee` |
| 랜덤 스폰 비율과 희귀도 | `DA_ItemSpawnConfig_Default`, 무기 BP의 `Rarity` |

**설계와 달라진 점**

| 항목 | 설계 | 구현 |
|---|---|---|
| ABP | 근접 레이어를 새로 추가 | 추가하지 않았다. 들고 있을 때는 투척 레이어, 빠른 공격은 줍기 레이어를 쓴다. `ABP_PlayerCharacter`는 바뀌지 않았다 |
| 쥐는 위치 | `GripTransform` | `GripPoint`(메시에서 쥐는 점)와 `GripLocation`, `GripRotation`(손 기준) |
| 타격 순간의 멈춤 | 공통 0.05초 | 무기별 값 `HitPause`. 쇠지렛대 0.05초, 렌치 0.07초 |
| 밀치기 | 매 틱 속도를 쓴다 | Root Motion Source. 속도는 제동에 먹혀 13cm만 밀렸다 |
| 스폰 분류 | `DA_ItemSpawnConfig_Default`에 직접 추가 | C++ 기본값이 그대로 적용되어 아이템 목록에만 추가했다 |
| 왼손 손전등 | 마지막 단계 | 만들지 않았다. 근접 무기를 들고 `F`를 누르면 손전등으로 바뀐다 |

**확인한 것**

- 자동 테스트 `FPS.Melee` 8개와 `FPS.EnemyAI.Melee` 5개가 통과했다.
- `FPS.MeleeRuntime.KeysAndScreen`: 실제 게임 화면에서 좌클릭, 우클릭, `1`, `6`, `C`를 눌러 동작을 확인하고 두 무기의 공격, 막기, 빠른 공격을 사진으로 확인했다.
- 팔 길이는 최대 56.4cm로 기준 60cm 안이다.

**남은 일**

- PIE에서 공격 속도, 타격감, 밀리는 거리, 막기 난이도를 느껴 보고 값을 조정한다. 렌치는 들어 올리는 동안 약 0.1초 화면 밖으로 나간다.
- 소리는 코드로 만든 임시 소리다. 귀로 확인하지 못했다.
- 근접 무기가 통하지 않는 적(`Immune`)과 막을 수 없는 적은 설정만 있다. 지금 배치된 적은 모두 기본값이다.
- 사다리나 장면 연출로 빠른 공격이 중단되는 경우는 전용 테스트가 없다. 메뉴, 버리기, 사망은 테스트한다.
- 물건은 일반 물건과 유리창만 테스트했다. 가스관과 전선은 PIE에서 확인한다.

에셋은 `Tools/Melee`의 스크립트로 만들었다. 순서는 `make_melee_sounds.py`, `make_melee_icons.py`, `cut_melee_icons.py`, `import_melee_icons.py`, `create_melee_assets.py`다.
