# ThrowableWeapon 구현 문서

- 분석: 2026-12-28 (커밋 `b36c7d18` 기준), 구현 반영: 2026-12-28, 섬광 잔상 추가: 2026-12-28 (커밋 전)
- 대상: `AThrowableWeapon`, `AThrowableWeaponProjectile`, `AThrowableTrajectoryIndicator`와 이를 쓰는 인벤토리, 애니메이션, UI, AI 코드
- 확인 방법: 실제 BP와 데이터 테이블을 쓰는 자동 테스트 `FPS.Throwable` 7개가 통과했고, 섬광과 연막은 명령줄로 렌더링한 정지 화면을 봤다. **PIE에서 직접 던져 보거나 소리를 들어 본 것은 아니다.** 확인할 항목은 [11장](#11-pie에서-확인할-것)에 있다.

함께 볼 문서: [투척 모션 설계](ProceduralThrow_Design.md), [화재와 폭발 분석](FireAndExplosion_Analysis.md), [인벤토리 분석](InventorySystem_Analysis.md), [Enemy AI 설계](EnemyAI_Design.md)

## 1. 요약

우클릭으로 조준하고 좌클릭으로 던지는 구조다. 무기 액터는 던져지는 물체가 아니라 **발사대**이며, 던질 때마다 풀에서 투사체를 꺼내 날린다. 수류탄, 섬광탄, 연막탄의 차이는 클래스가 아니라 투사체 데이터의 `ProjectileType`으로 나눈다.

| 무기 | 던진 뒤의 효과 |
|---|---|
| 수류탄 | 3초 뒤 폭발. 반경 4m의 플레이어, Enemy, 문, 조명, 창문에 피해를 준다 |
| 연막탄 | 2초 뒤 15초 동안 반경 5m의 연막. Enemy의 시야만 막고 상호작용은 막지 않는다 |
| 섬광탄 | 1.8초 뒤 섬광. 플레이어는 화면이 하얘지고 섬광을 보고 있었다면 잔상이 남는다. Enemy는 1~5초 동안 앞을 못 보고 멈춘다 |

던진 사람의 피해, 섬광에 맞은 Enemy의 반응, 창문 파괴는 아래 표의 현재 값으로 정했으며, [데이터 테이블에서 바꿀 수 있다](#선택할-수-있는-규칙).

## 2. 구성

```text
AItem
 └ AThrowableWeapon (+ IWeaponInterface)      입력, 상태, 조준, 투척, 수량, UI
    ├ AGrenade        → BP_Grenade
    ├ ASmokeGrenade   → BP_SmokeGrenade
    └ AFlashbang      → BP_Flashbang
         │ 풀에서 꺼내 발사
         ▼
AThrowableWeaponProjectile (+ IPoolableActorInterface)   비행, 튕김, 신관, 폭발/섬광/연막
    ├ BP_GrenadeProjectile
    ├ BP_SmokeGrenadeProjectile
    └ BP_FlashbangProjectile

AThrowableTrajectoryIndicator → BP_ThrowableTrajectoryIndicator   조준 중 궤적 표시
```

| 파일 | 역할 |
|---|---|
| [ThrowableWeapon.h](../Source/FPS_BoranagaJin/Public/Items/Weapons/ThrowableWeapon/ThrowableWeapon.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeapon.cpp) | 무기 본체 |
| [ThrowableWeaponProjectile.h](../Source/FPS_BoranagaJin/Public/Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.cpp) | 투사체와 효과 |
| [ThrowableTrajectoryIndicator.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableTrajectoryIndicator.cpp) | 궤적을 스플라인 메시와 구로 그린다 |
| [Grenade.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Grenade.cpp), [SmokeGrenade.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/SmokeGrenade.cpp) | 종류별 `ItemName`. 효과는 투사체가 처리한다 ([Flashbang.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Flashbang.cpp)도 같다) |
| [ThrowMotionSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Player/ThrowMotionSettings.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Characters/Player/ThrowMotionSettings.cpp) | 팔 모션의 키 포즈와 곡선 |
| [ThrowableWeaponData.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponData.h) | `DT_ThrowableWeapon`의 행 |
| [ThrowableWeaponPrimaryDataAsset.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponPrimaryDataAsset.h) | `PDA_Grenade`, `PDA_SmokeGrenade`, `PDA_Flashbang` |
| [ThrowableWeaponProjectileData.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponProjectileData.h) | `DT_ThrowableWeaponProjectile`의 행 |
| [ThrowableWeaponInventoryWidget.cpp](../Source/FPS_BoranagaJin/Private/UI/ThrowableWeaponInventoryWidget.cpp) | V 키로 여는 선택 패널 |
| [EnemyStateMachineComponent_Flash.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Flash.cpp) | 섬광에 맞은 Enemy |
| [GasSystemSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasSystemSubsystem.cpp) | 연막이 시야를 가리는 정도 (`AddSmoke`) |
| [FlashAfterimageCameraModifier.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/FlashAfterimageCameraModifier.cpp) | 섬광탄 잔상 |
| [ThrowableWeaponTests.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeaponTests.cpp) | 자동 테스트 |
| [Tools/Throwable](../Tools/Throwable) | 메시, 재질, 이펙트, 아이콘, 사운드를 만든 스크립트 |

## 3. 상태와 입력

| 입력 | 동작 | 함수 |
|---|---|---|
| 4 | 투척 무기 퀵슬롯 선택 | `SelectQuickSlot(3)` |
| V를 누르는 동안 | 투척 무기 선택 패널 | `OpenThrowableWeaponInventory()` |
| 우클릭 | 조준 시작, 다시 누르면 취소 (누르고 있는 방식이 아니다) | `PrepareToFire()` |
| 좌클릭 | 조준 중일 때만 던진다 | `HandleSingleFire()` |
| R | 던지는 방식 전환 (Upward ↔ Downward) | `ToggleFireMode()` |

```text
Unequiped ─ Equip ─▶ Switching ─(1초)─▶ Idle ◀─ 우클릭 ─▶ Aiming ─ 좌클릭 ─▶ Firing ─(1.0초)─▶ Idle
```

- 입력은 장착이 끝난 뒤(`OnEquipEnded`)에 연결하고, 해제가 끝나면(`OnUnequipEnded`) 제거한다.
- `Firing`과 `Charging`에서는 무기를 교체할 수 없다(`CanBeUnequipped`).
- 메뉴가 열려 입력이 막히면 `OnGameplayItemInputBlockChanged()`가 타이머를 지우고 Idle로 되돌린다. 발사 전이면 던져지지 않고 수량도 줄지 않는다.
- `Reloading`, `Charging`, 점사, 히트스캔은 총에서 가져온 코드다. 현재 데이터는 쓰지 않는다. 점사와 차지도 단발과 같은 발사 함수를 거치므로 신관이 정상으로 시작한다.

## 4. 던지는 과정

현재 데이터(`ThrowReleaseDelay` 0.34초, `ThrowAnimationDuration` 1.0초, 수류탄 `FuseTime` 3초)로 계산한 시간이다.

| 클릭 후 | 일어나는 일 |
|---|---|
| 0초 | `SetState(Firing)`으로 궤적을 숨기고, `Throw()`가 두 타이머를 시작한다 |
| 0.34초 | `ExecuteThrow()`: **이 순간의** 카메라로 방향과 위치를 다시 계산해 투사체를 발사하고 수량을 1 줄인다 |
| 0.68초 | 손이 화면 아래로 내려가고, 남은 수량이 있으면 다음 수류탄이 손에 보인다 |
| 1.0초 | `FinishThrowSequence()`: Idle. 다시 던지려면 우클릭부터 한다 |
| 3.34초 | 신관이 끝나 `ActivatePayload()` 실행 |

신관은 투사체가 손을 떠날 때 시작한다. 핀을 뽑고 들고 있다가 던지는 기능(쿠킹)은 없다.

**방향**(`CalculateThrowDirection`): 카메라 방향의 Pitch에 방식별 각도를 더한다.

**위치**(`GetLaunchLocation`): 손을 놓는 자세의 수류탄 위치를 카메라 기준 고정점으로 쓴다. 카메라에서 이 점까지 투사체 반지름으로 Sweep해서, 벽에 막히면 막힌 위치에서 발사한다.

**속도**: `방향 × 세기`. `MaxSpeed`가 0보다 크면 그 값으로 제한한다.

`ThrowSettings.bEnable`을 끄면 코드 모션 대신 몽타주를 재생하고, 클릭한 순간의 방향과 `MuzzlePoint` 위치로 발사한다.

## 5. 궤적 표시

`UpdateTrajectoryPreview()`가 조준 중에 첫 충돌 지점까지의 경로를 계산한다.

```text
P(n+1) = P(n) + V·dt + ½·g·dt²
V(n+1) = V(n) + g·dt           dt = 1/60초, 최대 3초
```

- 구간마다 투사체와 같은 반지름, 충돌 채널로 Sweep하고, 처음 막힌 곳에 구를 표시한다. **튕긴 뒤의 경로는 표시하지 않는다.**
- 발사와 같은 `GetLaunchLocation()`, `CalculateThrowDirection()`, `GetThrowStrength()`를 쓴다. 투사체 값은 스폰하지 않고 CDO의 `GetTrajectoryPhysics()`로 읽는다.
- 경로는 0.033초마다 다시 계산한다(`TrajectoryRefreshInterval`).
- 재질은 `M_ThrowableTrajectory`(반투명 Unlit)이며, 색과 투명도는 `BP_ThrowableTrajectoryIndicator`에서 바꾼다.
- 그릴 때는 계산한 점을 2개마다 하나씩 쓰고, 부족한 스플라인 메시만 새로 만들어 재사용한다.

## 6. 투사체

### 6.1 수명

```text
SpawnFromPool → InitProjectile (데이터 적용, 충돌 설정)
 → LaunchProjectile (속도, StartFuse, StartLifeTimer)
 → 튕김마다 OnHit / HandleProjectileBounce (충돌음, AI 소음)
 → ActivatePayload (한 번만)
 → 수류탄, 섬광탄: 즉시 풀로 반환 / 연막탄: SmokeDuration 뒤 반환
```

- 무기를 처음 초기화할 때 투사체 5개를 풀에 만들어 둔다.
- 이동은 `UProjectileMovementComponent`가 맡는다. 투척일 때는 데이터의 `bCanSimpleBounce`가 꺼져 있어도 항상 튕긴다.
- `bDetonateOnImpact`를 켜면 첫 충돌에서 바로 터진다. 지금은 꺼져 있다.
- `InitialLifeSpan`이 `FuseTime`보다 짧으면 터지지 않고 사라진다. 지금 값(25초, 20초)은 문제없다.

### 6.2 효과

| 종류 | 처리 |
|---|---|
| 수류탄 | 폭발 이펙트 → `DetonationSound` → 범위 피해 → AI 소음 |
| 섬광탄 | 연기 이펙트와 0.12초의 밝은 조명 → `FlashSound` → 플레이어와 Enemy에게 섬광 적용 → AI 소음 |
| 연막탄 | 메시 숨김, 충돌 끔 → `SmokeEffect` → 가스 시스템에 연막 등록 → `BP_OnSmokeStarted` → AI 소음 |

**수류탄.** `d`는 폭심과 대상 중심의 거리, `R`은 `MaxExplosionRadius`, `p`는 `ExplosionDamageFalloffExponent`다. 던진 사람에게는 `OwnerDamageScale`을 곱한다.

```text
피해 = Min + (Max - Min) × (1 - clamp(d/R, 0, 1))^p
```

현재 값(Min 10, Max 100, R 400, p 1)이면 폭심에서 100, 2m에서 55, 4m에서 10이다. 대상의 중심과 눈높이 중 한 곳이라도 폭심에서 보이면 맞고, 둘 다 벽에 가리면 맞지 않는다. 상호작용용 박스는 벽으로 치지 않는다.

**섬광탄.** 강도는 `거리 감쇠 × 방향`이다. 섬광을 똑바로 보면 1, 등지면 `FlashBehindScale`(0.25)을 곱한다. 벽 뒤에서는 영향이 없다.

- 플레이어(`ACharacterPlayer::ApplyFlashBlind`): 화면이 하얘졌다가 최대 4초 안에 돌아온다. 약한 섬광이 강한 섬광을 끊지 않는다. 설정의 `섬광 완화`를 켜면 흰색 대신 어두운 색을 쓰고 조명도 약해진다.
- 플레이어의 잔상: 섬광을 보고 있었을 때만 생긴다. 바로 아래에서 설명한다.
- Enemy(`UEnemyStateMachineComponent::ApplyFlashBlind`): 1~5초 동안 아무것도 보지 못하고 멈춰서 공격하지 못한다. 상태를 바꾸는 것이 아니라 하던 행동을 멈췄다가 이어서 한다. 플레이어를 보고 있었다면 마지막으로 본 위치를 기억한다. 자세한 규칙은 [Enemy AI 설계](EnemyAI_Design.md) §12.18에 있다.

#### 섬광탄 잔상

`Reference/FlashBangReference.mp4`를 보고 만들었다. 섬광이 터진 순간의 화면이 흐릿하고 밝은 사진처럼 눈에 남아, 고개를 돌려도 화면에 그대로 붙어 있다.

| 지속 시간 중 | 화면 |
|---|---|
| 0~약 40% | 흰 화면 뒤로 잔상의 윤곽만 보인다 (섬광이 약하면 흰 화면이 더 빨리 걷히기 시작한다) |
| ~70% | 흰색이 걷히면서 잔상이 또렷해진다. 실제 화면은 아직 보이지 않는다 |
| 70~100% | 잔상이 옅어지고 실제 화면이 비쳐 보인다. 밝은 곳, 특히 폭발 지점이 가장 늦게 사라진다 |

**조건.** 터진 순간 화면 중앙과 폭발 지점의 각도가 `MaxViewAngle`(45도) 이내여야 한다. 벽에 가리면 흰 화면도 잔상도 없다. 옆이나 뒤에서 터지면 흰 화면만 나온다.

**지속 시간.** 흰 화면과 같은 값을 쓰므로 가까울수록 길고, 동시에 끝난다. `ApplyFlashBlind`가 실제로 적용한 시간을 돌려주고 `ApplyFlashAfterimage`가 그 값을 받는다. 켜진 야간투시경의 1.5배도 똑같이 적용된다. 더 강한 섬광이 진행 중이라 새 섬광이 무시되면 잔상도 새로 만들지 않는다.

**세기.** 불투명도는 `섬광 강도 × OpacityScale`이고 최대 1이다. 먼 섬광의 잔상은 짧고 반투명하다.

**구현.**

1. `UFlashAfterimageCameraModifier`가 플레이어 카메라에 붙는다. CCTV 화면에는 나오지 않는다.
2. 섬광 직후 그려지는 한 프레임을 톤매퍼 앞에서 960×540 렌더 타깃에 복사한다. 이 단계에는 흰 화면이 아직 없고 밝은 곳이 순백으로 잘리지 않아, 섬광 바로 옆 물체의 형태도 남는다. 화면을 한 번 더 그리지 않는다.
3. `M_FlashAfterimage`가 톤매퍼 뒤에서 잔상, 폭발 지점의 빛, 흰 화면을 합친다. 야간투시경 재질보다 먼저 그려져 투시경을 쓰면 잔상도 녹색이 된다.
4. 끝나면 렌더 타깃을 놓아준다.

`섬광 완화`를 켜면 폭발 지점의 빛을 그리지 않고, 흰색 대신 어두운 색 뒤에서 잔상이 나타난다.

**설정.** `DT_ThrowableWeaponProjectile`의 Flashbang 행 `FlashAfterimage`에 있다.

| 항목 | 값 | 뜻 |
|---|---|---|
| `Material` | `M_FlashAfterimage` | 비우면 잔상을 끈다 |
| `MaxViewAngle` | 45도 | 보고 있었다고 판단하는 각도 |
| `OpacityScale` | 1.5 | 섬광 강도에 곱하는 불투명도 |
| `FadeStart` | 0.7 | 실제 화면이 비치기 시작하는 시점. 줄이면 더 빨리 앞이 보인다 |
| `BlurRadius` | 0.008 | 흐림 (화면 높이 기준) |
| `SpotRadius` | 0.1 | 폭발 지점의 빛 크기 (화면 높이 기준) |

재질은 [create_flash_afterimage.py](../Tools/Throwable/create_flash_afterimage.py)와 [flash_afterimage.hlsl](../Tools/Throwable/flash_afterimage.hlsl)로 만든다.

**확인한 것.** `FPS.Throwable.FlashAfterimage`가 방향별 발생 여부(0, 40, 60, 180도), 거리에 따른 길이, 흰 화면과 함께 끝나는지를 검사한다. LV_Boranaga_5를 게임으로 실행해 고개를 돌리는 동안의 화면과 야간투시경을 켠 화면도 봤다.

**연막탄.** 연막은 충돌체가 아니라 가스와 같은 "시야를 흐리는 부피"다. 시선이 연막을 지나는 길이에 `SmokeExtinctionPerMeter`(1.5)를 곱한 값이 Enemy의 기준(기본 1.6)을 넘으면 보이지 않는다. 약 1.1m를 지나면 가려지므로 연막 안에서도 아주 가까우면 서로 보인다. 벽 너머의 시선은 가리지 않는다. 1.5초 동안 퍼지고, 15초 뒤부터 3초 동안 옅어진다.

### 6.3 AI 소음

- 충돌: `ReportProjectileImpact`. 0.12초 안에 1m 이내에서 다시 난 충돌은 한 번으로 친다.
- 효과 발동: `ReportPayloadActivation`. Enemy는 방향을 모르는 위험 신호로 처리한다.
- 두 소음 모두 크기 2.0, 범위 3000cm다. 던지는 동작 자체의 소음(`ReportFiringSoundToAI`)은 주석 처리되어 있다.

## 7. 팔 모션과 손의 메시

`UPlayerCharacterAnimInstance::UpdateThrowPose()`가 키 포즈를 곡선으로 이어 양손 위치를 계산하고, ABP의 Two Bone IK가 팔을 맞춘다. 진행 시간은 무기의 타이머에서 읽으므로(`GetThrowKeyTime`) 손을 놓는 자세와 발사 시각이 맞는다. 자세한 내용은 [투척 모션 설계](ProceduralThrow_Design.md)에 있으며, `DT_PlayerAnim`의 `ThrowSettings`에서 코드 모션이 켜져 있다.

- 손에는 투사체 메시(`SM_Grenade`, `SM_SmokeGrenade`, `SM_Flashbang`)를 표시한다. 스크립트로 만든 단순한 모양이라, 나중에 실제 모델이 생기면 투사체 BP와 픽업 BP의 메시만 바꾸면 된다.
- 마지막 하나를 던지면 무기는 선택된 채로 남고, 자세만 맨손으로 바뀐다(`IsHandEmpty`).

## 8. 인벤토리, 저장, UI

- **슬롯**: 투척 무기 슬롯 3칸. 종류마다 무기 액터가 하나이고, 개수는 액터의 `TotalAmmo`다. 최대 20개.
- **획득**: `AddThrowableWeaponFromPickUp()`이 같은 종류가 있으면 수량만 더하고, 없으면 새 슬롯에 넣는다. 픽업 하나가 1개를 준다. 최대치를 넘으면 일부만 받지 않고 전부 거절한다.
- **퀵슬롯**: 4번 칸(인덱스 3) 하나를 쓴다. 선택 패널에서 고르면 그 무기로 교체 등록한다.
- **수량 0**: 슬롯에서 제거하지 않는다. 다시 주우면 그 무기에 더해진다.
- **버리기, 저장**: 버리면 상태와 수량이 픽업으로 넘어간다. `TotalAmmo`는 `SaveGame` 속성이고, 슬롯은 `ThrowableWeaponInventorySlots`에 저장된다. 비행 중인 투사체는 이 저장 대상에 없다.
- **조준 UI**: `WBP_Aim_Grenade`가 위아래 호 이미지로 현재 방식을 강조한다. 수량은 `WBP_AmmoCounter_Grenade`에 나온다.

## 9. 데이터

```text
BP_Grenade (WeaponRowName)
 → DT_ThrowableWeapon 행 → PDA → 투사체 BP
                                  → DT_ThrowableWeaponProjectile 행
```

수치를 조정할 때는 C++ 기본값이 아니라 데이터 테이블을 고쳐야 한다. `LoadData()`가 C++와 BP의 값을 덮어쓴다.

**`DT_ThrowableWeapon`** (세 행의 투척 값이 같다)

| 항목 | 현재 값 | C++ 기본값 |
|---|---|---|
| `ThrowReleaseDelay` / `ThrowAnimationDuration` | 0.34 / 1.0초 | 0.4 / 0.8초 |
| Upward 세기 / 각도 | 1600cm/s / +30° | 1600 / +15° |
| Downward 세기 / 각도 | 2000cm/s / -10° | 900 / -20° |
| `MaxAmmo` | 20 | 99 |

Downward가 Upward보다 빠르다. 이름과 달리 "약하게 아래로"가 아니라 낮고 빠르게 던지는 값이다.

**`DT_ThrowableWeaponProjectile`**

| 항목 | Grenade | SmokeGrenade | Flashbang |
|---|---|---|---|
| `FuseTime` | 3초 | 2초 | 1.8초 |
| `bIsExplosive` | true | false | false |
| 반경 | 400cm | 500cm | 1800cm |
| 효과 | 피해 10~100 | 15초 | 플레이어 0.35~4초, Enemy 1~5초 |
| 이펙트 | `RocketLauncher_Impact` | `NS_SmokeGrenade` | `NS_Flashbang` |
| 소리 | `SCue_Grenade_Explosion` | `SW_Smoke_Hiss` | `SCue_Flashbang_Bang` |

공통: `MaxSpeed` 100000, `InitialRadius` 5.5, `Bounciness` 0.35, `Friction` 0.6, 충돌음 `SCue_Throwable_Bounce`. 던지는 소리는 PDA의 `FireSound`에 있다. `SW_Smoke_Hiss`의 길이가 15초이므로 `SmokeDuration`을 크게 바꾸면 소리도 맞춰야 한다.

### 선택할 수 있는 규칙

| 규칙 | 값 | 현재 (2026-12-28 결정) | 다른 선택 |
|---|---|---|---|
| 자기 수류탄 피해 | Grenade 행 `OwnerDamageScale` | 1.0 (Enemy와 같음, 죽을 수 있음) | 0.5 절반, 0 없음 |
| 섬광에 맞은 Enemy | Flashbang 행 `EnemyFlashReaction` | `Stun and Blind` | `Blind Only` 멈추지 않고 시야만 잃음, `None` |
| 수류탄의 창문 파괴 | Grenade 행 `bExplosionDamagesWindows` | 켜짐 (공기가 샌다) | 끔 |

## 10. 처리한 문제

| # | 분석에서 찾은 문제 | 처리 |
|---|---|---|
| 1 | 수류탄이 피해를 주지 않는다 | `bIsExplosive`를 켰다 |
| 2 | 연막탄이 수류탄을 던진다 | `PDA_SmokeGrenade`가 `BP_SmokeGrenadeProjectile`을 가리키게 했다 |
| 3 | 연막이 보이지 않고 덜 날아간다 | `NS_SmokeGrenade`를 만들고 `MaxSpeed`를 수류탄과 같게 했다 |
| 4 | 플레이어가 자기 수류탄과 섬광에 맞지 않는다 | 검색 채널에 Player를 추가했다 |
| 5 | 창문이 폭발 대상에서 빠진다 | 창문만 따로 찾아 피해를 준다 |
| 6 | 투척 관련 소리가 없다 | 던지기, 튕김, 폭발, 섬광, 연막 소리를 넣었다. 튕김음은 속도에 따라 작아진다 |
| 7 | 궤적의 색과 투명도가 적용되지 않는다 | `M_ThrowableTrajectory`를 만들었다 |
| 8 | 점사와 차지로 던지면 터지지 않는다 | 단발과 같은 발사 함수를 쓰게 했다 |
| 9 | 연막이 상호작용까지 막는다 | 충돌 대신 가스 시스템으로 Enemy 시야만 막는다 |
| 10 | 섬광탄이 없고 AI 반응도 없다 | 무기, 투사체, 픽업, 아이콘, 데이터, 아이템 스폰 목록, Enemy 반응을 추가했다 |
| 11 | 호출되지 않는 코드와 값, 정상 동작의 오류 로그 | `LoadDataPost()`, 빈 함수, `ASmokeGrenade`의 연막 코드, 쓰이지 않는 값을 지웠다. 로그는 `Verbose`로 낮췄다 |
| 12 | 궤적을 매 프레임 계산한다 | 갱신 간격을 0.033초로 늘렸다 |

### 남은 것

- 연막 이펙트는 벽을 모른다. 벽 가까이에서 터지면 연막 그림이 옆방으로 비칠 수 있다. Enemy 시야 계산은 벽을 확인하므로 영향이 없다.
- 연막 계산은 문을 벽으로 치지 않는다. 닫힌 문은 그 자체로 시야를 막으므로 차이는 거의 없다.
- `SwitchToNextThrowableWeapon()`과 `SwitchToPreviousThrowableWeapon()`은 다음 무기를 지정하지 않는다. 호출하는 곳이 없어 그대로 두었다.
- `AnimNotify_ReleaseThrowableWeapon`은 효과가 없다. 몽타주가 참조할 수 있어 지우지 않았다.
- `SmokeGrenadeImg` 아이콘에 외부 사이트(INVEN)의 워터마크가 있다. 배포 전에 바꿔야 한다.

## 11. PIE에서 확인할 것

1. 수류탄: 피해가 적당한지, 자기 피해와 창문 파괴가 의도에 맞는지
2. 연막탄: 보이는 연막의 크기와 Enemy가 놓치는 범위가 맞는지, 연막 안에서의 프레임
3. 섬광탄: 흰 화면과 잔상의 길이, 잔상 때문에 앞이 보이지 않는 시간이 너무 길지 않은지, Enemy가 멈췄다가 다시 움직이는 모습
4. 손에 든 모양과 바닥에 놓인 픽업의 위치
5. 모든 소리의 크기와 느낌. 튕김, 연막, 섬광 소리는 코드로 합성한 임시 소리다

섬광탄은 `BP_PickUp_Flashbang`을 레벨에 놓으면 바로 주울 수 있다. 기존 저장 파일은 그대로 쓸 수 있도록 `EItemName`의 끝에 추가했다.

자동 테스트: `Automation RunTests FPS.Throwable`

## 12. 새 투척 무기를 추가하려면

`BP_`무기, `BP_`투사체, PDA, 픽업 BP를 만들고 `DT_ThrowableWeapon`, `DT_ThrowableWeaponProjectile`, `DT_Item`에 행을 추가한다. PDA는 `DefaultGame.ini`의 `ThrowableWeapon` 항목 `SpecificAssets`에도 등록해야 하고, `EItemName`과 `EThrowableWeaponName`에 이름이 있어야 한다. 무작위로 스폰하려면 `DA_ItemSpawnConfig_Default`의 `ItemPool`에도 넣는다.
