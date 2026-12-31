# ThrowableWeapon 구현 문서

- 분석: 2026-12-28 (커밋 `b36c7d18` 기준), 구현 반영: 2026-12-28, 섬광 잔상 추가: 2026-12-28 (커밋 `0e9acb7c`), [화염병](#13-화염병) 설계와 구현: 2026-12-28, [플레어](#14-플레어) 구현: 2026-12-29, [케미라이트](#15-케미라이트) 구현: 2026-12-29
- 대상: `AThrowableWeapon`, `AThrowableWeaponProjectile`, `AThrowableTrajectoryIndicator`와 이를 쓰는 인벤토리, 애니메이션, UI, AI 코드
- 확인 방법: 실제 BP와 데이터 테이블을 쓰는 자동 테스트 `FPS.Throwable`이 모두 통과했고, 섬광, 연막, 화염병, 플레어, 케미라이트는 명령줄로 렌더링한 정지 화면을 봤다. **PIE에서 직접 던져 보거나 소리를 들어 본 것은 아니다.** 확인할 항목은 [11장](#11-pie에서-확인할-것)에 있다.

함께 볼 문서: [투척 모션 설계](ProceduralThrow_Design.md), [화재와 폭발 분석](FireAndExplosion_Analysis.md), [인벤토리 분석](InventorySystem_Analysis.md), [Enemy AI 설계](EnemyAI_Design.md), [투척용 플레어 설계](ThrowableFlare_Design.md), [케미라이트 설계](ChemLight_Design.md)

## 1. 요약

우클릭으로 조준하고 좌클릭으로 던지는 구조다. 무기 액터는 던져지는 물체가 아니라 **발사대**이며, 던질 때마다 풀에서 투사체를 꺼내 날린다. 수류탄, 섬광탄, 연막탄, 화염병의 차이는 클래스가 아니라 투사체 데이터의 `ProjectileType`으로 나눈다. 플레어만 손에서 켜지므로 무기 클래스에도 코드가 있다.

| 무기 | 던진 뒤의 효과 |
|---|---|
| 수류탄 | 3초 뒤 폭발. 반경 4m의 플레이어, Enemy, 문, 조명, 창문에 피해를 준다 |
| 연막탄 | 2초 뒤 15초 동안 반경 5m의 연막. Enemy의 시야만 막고 상호작용은 막지 않는다 |
| 섬광탄 | 1.8초 뒤 섬광. 플레이어는 화면이 하얘지고 섬광을 보고 있었다면 잔상이 남는다. Enemy는 1~5초 동안 앞을 못 보고 멈춘다 |
| 화염병 | 처음 닿는 곳에서 깨져 10초 동안 반경 3m를 태운다. 플레이어, Enemy, 탈 수 있는 물체에 불이 붙는다 ([13장](#13-화염병)) |
| 플레어 | 조준하면 손에서 켜져 60초 동안 주변을 붉게 비춘다. Enemy는 5m 안으로 들어오지 않는다 ([14장](#14-플레어)) |
| 케미라이트 | 떨어진 자리에서 꺼지지 않고 초록으로 빛나는 표식. 다시 주울 수 있고, Enemy는 처음 보는 것을 조사하러 온다 ([15장](#15-케미라이트)) |

던진 사람의 피해, 섬광에 맞은 Enemy의 반응, 창문 파괴는 아래 표의 현재 값으로 정했으며, [데이터 테이블에서 바꿀 수 있다](#선택할-수-있는-규칙).

## 2. 구성

```text
AItem
 └ AThrowableWeapon (+ IWeaponInterface)      입력, 상태, 조준, 투척, 수량, UI
    ├ AGrenade        → BP_Grenade
    ├ ASmokeGrenade   → BP_SmokeGrenade
    ├ AFlashbang      → BP_Flashbang
    ├ AMolotov        → BP_Molotov
    ├ AFlare          → BP_Flare (손에서 켜진다)
    └ AChemLight      → BP_ChemLight
         │ 풀에서 꺼내 발사
         ▼
AThrowableWeaponProjectile (+ IPoolableActorInterface)   비행, 튕김, 신관, 폭발/섬광/연막
    ├ BP_GrenadeProjectile
    ├ BP_SmokeGrenadeProjectile
    ├ BP_FlashbangProjectile
    ├ BP_MolotovProjectile → 깨지면 AFireZone (바닥 불길)
    ├ BP_FlareProjectile   → UFlareBurnComponent (빛, 불꽃, 소리)
    └ BP_ChemLightProjectile → 멈추면 AChemLightMarker (빛나는 픽업)

AThrowableTrajectoryIndicator → BP_ThrowableTrajectoryIndicator   조준 중 궤적 표시
```

| 파일 | 역할 |
|---|---|
| [ThrowableWeapon.h](../Source/FPS_BoranagaJin/Public/Items/Weapons/ThrowableWeapon/ThrowableWeapon.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeapon.cpp) | 무기 본체 |
| [ThrowableWeaponProjectile.h](../Source/FPS_BoranagaJin/Public/Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableWeaponProjectile.cpp) | 투사체와 효과 |
| [ThrowableTrajectoryIndicator.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ThrowableTrajectoryIndicator.cpp) | 궤적을 스플라인 메시와 구로 그린다 |
| [Grenade.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Grenade.cpp), [SmokeGrenade.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/SmokeGrenade.cpp) | 종류별 `ItemName`. 효과는 투사체가 처리한다 ([Flashbang.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Flashbang.cpp), [Molotov.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Molotov.cpp)도 같다) |
| [ThrowMotionSettings.h](../Source/FPS_BoranagaJin/Public/Characters/Player/ThrowMotionSettings.h) / [.cpp](../Source/FPS_BoranagaJin/Private/Characters/Player/ThrowMotionSettings.cpp) | 팔 모션의 키 포즈와 곡선 |
| [ThrowableWeaponData.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponData.h) | `DT_ThrowableWeapon`의 행 |
| [ThrowableWeaponPrimaryDataAsset.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponPrimaryDataAsset.h) | `PDA_Grenade`, `PDA_SmokeGrenade`, `PDA_Flashbang`, `PDA_Molotov`, `PDA_Flare`, `PDA_ChemLight` |
| [ThrowableWeaponProjectileData.h](../Source/FPS_BoranagaJin/Public/Data/ThrowableWeaponProjectileData.h) | `DT_ThrowableWeaponProjectile`의 행 |
| [ThrowableWeaponInventoryWidget.cpp](../Source/FPS_BoranagaJin/Private/UI/ThrowableWeaponInventoryWidget.cpp) | V 키로 여는 선택 패널 |
| [EnemyStateMachineComponent_Flash.cpp](../Source/FPS_BoranagaJin/Private/Characters/Enemies/EnemyStateMachineComponent_Flash.cpp) | 섬광에 맞은 Enemy |
| [GasSystemSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Objects/Gas/GasSystemSubsystem.cpp) | 연막이 시야를 가리는 정도 (`AddSmoke`) |
| [FlashAfterimageCameraModifier.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/FlashAfterimageCameraModifier.cpp) | 섬광탄 잔상 |
| [Flare.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/Flare.cpp), [FlareBurnComponent.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/FlareBurnComponent.cpp), [FlareSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/FlareSubsystem.cpp) | 플레어 무기, 타는 플레어, 타고 있는 플레어 목록 |
| [ChemLight.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ChemLight.cpp), [ChemLightMarker.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ChemLightMarker.cpp), [ChemLightSubsystem.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ChemLightSubsystem.cpp) | 케미라이트 무기, 놓인 스틱, 놓인 스틱 목록 |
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
Unequiped ─ Equip ─▶ Switching ─(0.4초)─▶ Idle ◀─ 우클릭 ─▶ Aiming ─ 좌클릭 ─▶ Firing ─(1.0초)─▶ Idle
```

- 입력은 장착이 끝난 뒤(`OnEquipEnded`)에 연결하고, 해제가 끝나면(`OnUnequipEnded`) 제거한다.
- `Firing`과 `Charging`에서는 무기를 교체할 수 없다(`CanBeUnequipped`).
- 장착과 해제에 걸리는 시간은 둘 다 `WeaponSwitchingRate`(0.4초)다. DataTable이 아니라 `ThrowableWeapon.h`의 기본값이고, BP마다 따로 덮어쓸 수 있다. 총에서 바꿀 때는 총을 넣는 시간(`AWeapon::WeaponSwitchingRate`, 1초)이 먼저 지난다.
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
 → 수류탄, 섬광탄, 화염병: 즉시 풀로 반환 / 연막탄: SmokeDuration 뒤 반환
 → 플레어: 신관과 수명 타이머 없이, 다 타면 반환
 → 케미라이트: 신관 없이, 멈추면 픽업을 남기고 반환
```

- 무기를 처음 초기화할 때 투사체 5개를 풀에 만들어 둔다.
- 이동은 `UProjectileMovementComponent`가 맡는다. 투척일 때는 데이터의 `bCanSimpleBounce`가 꺼져 있어도 항상 튕긴다.
- `bDetonateOnImpact`를 켜면 첫 충돌에서 바로 터진다. 화염병만 켜져 있다.
- `InitialLifeSpan`이 `FuseTime`보다 짧으면 터지지 않고 사라진다. 지금 값(25초, 20초)은 문제없다.

### 6.2 효과

| 종류 | 처리 |
|---|---|
| 수류탄 | 폭발 이펙트 → `DetonationSound` → 범위 피해 → AI 소음 |
| 섬광탄 | 연기 이펙트와 0.12초의 밝은 조명 → `FlashSound` → 플레이어와 Enemy에게 섬광 적용 → AI 소음 |
| 연막탄 | 메시 숨김, 충돌 끔 → `SmokeEffect` → 가스 시스템에 연막 등록 → `BP_OnSmokeStarted` → AI 소음 |
| 화염병 | `BreakSound` → 접촉점 아래 바닥에 `AFireZone` 생성 → AI 소음. [13장](#13-화염병)에서 설명한다 |
| 플레어 | 발동하는 효과가 없다. 손에서부터 계속 탄다. [14장](#14-플레어)에서 설명한다 |
| 케미라이트 | 발동하는 효과가 없다. 손을 떠날 때부터 빛난다. [15장](#15-케미라이트)에서 설명한다 |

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
- 두 소음 모두 크기 2.0, 범위 2500cm다. 던지는 동작 자체의 소음(`ReportFiringSoundToAI`)은 주석 처리되어 있다.

## 7. 팔 모션과 손의 메시

`UPlayerCharacterAnimInstance::UpdateThrowPose()`가 키 포즈를 곡선으로 이어 양손 위치를 계산하고, ABP의 Two Bone IK가 팔을 맞춘다. 진행 시간은 무기의 타이머에서 읽으므로(`GetThrowKeyTime`) 손을 놓는 자세와 발사 시각이 맞는다. 자세한 내용은 [투척 모션 설계](ProceduralThrow_Design.md)에 있으며, `DT_PlayerAnim`의 `ThrowSettings`에서 코드 모션이 켜져 있다.

- 손에는 투사체 메시(`SM_Grenade`, `SM_SmokeGrenade`, `SM_Flashbang`)를 표시한다. 스크립트로 만든 단순한 모양이라, 나중에 실제 모델이 생기면 투사체 BP와 픽업 BP의 메시만 바꾸면 된다.
- 마지막 하나를 던지면 무기는 선택된 채로 남고, 자세만 맨손으로 바뀐다(`IsHandEmpty`).

## 8. 인벤토리, 저장, UI

- **슬롯**: 투척 무기 슬롯 6칸(2026-12-29에 3칸에서 늘림). 여섯 종류를 모두 들 수 있고, 3칸으로 저장된 파일도 빈 칸을 더해 불러온다. 종류마다 무기 액터가 하나이고, 개수는 액터의 `TotalAmmo`다. 최대 20개, 플레어는 5개.
- **획득**: `AddThrowableWeaponFromPickUp()`이 같은 종류가 있으면 수량만 더하고, 없으면 새 슬롯에 넣는다. 픽업 하나가 1개를 준다(레벨에 놓인 케미라이트는 3개). 최대치를 넘으면 일부만 받지 않고 전부 거절한다.
- **퀵슬롯**: 4번 칸(인덱스 3) 하나를 쓴다. 선택 패널에서 고르면 그 무기로 교체 등록한다.
- **수량 0**: 슬롯에서 제거하지 않는다. 다시 주우면 그 무기에 더해진다.
- **버리기, 저장**: 버리면 상태와 수량이 픽업으로 넘어간다. `TotalAmmo`는 `SaveGame` 속성이고, 슬롯은 `ThrowableWeaponInventorySlots`에 저장된다. 비행 중인 투사체는 이 저장 대상에 없다. 바닥에 놓인 케미라이트는 픽업이므로 저장된다.
- **조준 UI**: `WBP_Aim_Grenade`가 위아래 호 이미지로 현재 방식을 강조한다. 수량은 `WBP_AmmoCounter_Grenade`에 나온다.

## 9. 데이터

```text
BP_Grenade (WeaponRowName)
 → DT_ThrowableWeapon 행 → PDA → 투사체 BP
                                  → DT_ThrowableWeaponProjectile 행
```

수치를 조정할 때는 C++ 기본값이 아니라 데이터 테이블을 고쳐야 한다. `LoadData()`가 C++와 BP의 값을 덮어쓴다.

**`DT_ThrowableWeapon`** (여섯 행의 투척 값이 같고, `MaxAmmo`만 Flare가 5다)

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

공통: `MaxSpeed` 100000, `InitialRadius` 5.5, `Bounciness` 0.35(케미라이트만 0.08), `Friction` 0.6, 충돌음 `SCue_Throwable_Bounce`. 던지는 소리는 PDA의 `FireSound`에 있다. `SW_Smoke_Hiss`의 길이가 15초이므로 `SmokeDuration`을 크게 바꾸면 소리도 맞춰야 한다. 화염병 행의 값은 [13.11](#1311-데이터), 플레어 행의 값은 [14.4](#144-데이터), 케미라이트 행의 값은 [15.3](#153-데이터)에 있다.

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
4. 화염병: [13.12](#1312-확인한-것과-남은-것)의 목록
5. 플레어: [14.5](#145-확인한-것과-남은-것)의 목록
6. 케미라이트: [15.4](#154-확인한-것과-남은-것)의 목록
7. 손에 든 모양과 바닥에 놓인 픽업의 위치
8. 모든 소리의 크기와 느낌. 튕김, 연막, 섬광, 화염병, 플레어, 케미라이트 소리는 코드로 합성한 임시 소리다

섬광탄, 화염병, 플레어, 케미라이트는 `BP_PickUp_Flashbang`, `BP_PickUp_Molotov`, `BP_PickUp_Flare`, `BP_PickUp_ChemLight`를 레벨에 놓으면 바로 주울 수 있다. 기존 저장 파일은 그대로 쓸 수 있도록 `EItemName`의 끝에 추가했다.

자동 테스트: `Automation RunTests FPS.Throwable`

## 12. 새 투척 무기를 추가하려면

`BP_`무기, `BP_`투사체, PDA, 픽업 BP를 만들고 `DT_ThrowableWeapon`, `DT_ThrowableWeaponProjectile`, `DT_Item`에 행을 추가한다. PDA는 `DefaultGame.ini`의 `ThrowableWeapon` 항목 `SpecificAssets`에도 등록해야 하고, `EItemName`과 `EThrowableWeaponName`에 이름이 있어야 한다. 무작위로 스폰하려면 `DA_ItemSpawnConfig_Default`의 `ItemPool`에도 넣는다.

## 13. 화염병

> 2026-12-28에 설계하고 구현했다. 자동 테스트와 렌더링으로 확인했으며, **수치는 플레이로 검증한 값이 아니다.** 설계와 다르게 만든 부분은 [13.13](#1313-설계와-달라진-점)에 있다.

### 13.1 결정한 규칙

| # | 항목 | 결정 |
|---|---|---|
| 1 | 터지는 방식 | 바닥, 벽, Enemy, 문 등에 처음 닿는 순간 깨진다. 벽이나 Enemy에 맞으면 그 아래 바닥에 불이 번진다 |
| 2 | 불길을 벗어난 뒤 | 몸에 붙은 불이 3초 동안 더 탄다. 플레이어와 Enemy에게 똑같이 적용한다 |
| 3 | Enemy의 반응 | 불길을 피해 돌아가고, 돌아갈 길이 없으면 앞에서 기다린다. 불이 붙으면 달아난다 |
| 4 | 물체로 번지는 범위 | 탈출문과 엘리베이터를 뺀, 탈 수 있는 물체에 번진다. 폭발물은 타다가 터질 수 있다 |
| 5 | 산소와 가스 | 산소가 부족하면 빨리 꺼진다. 누출된 가스에 불이 닿으면 폭발하며, **가스 폭발은 옵션으로 켜고 끈다** |
| 6 | 기존 불 | 공용 화재 코드를 고쳐, 불타는 물체도 플레이어에게 피해를 준다 |

플레이어가 겪는 흐름은 다음과 같다. 우클릭으로 조준하고 좌클릭으로 던진다. 심지는 던질 때 저절로 붙는다. 병이 깨지면 1초에 걸쳐 바닥으로 불이 번지고, 반경 3m의 불길이 10초 동안 길을 막은 뒤 꺼진다.

### 13.2 기존 화재 코드에서 고친 것

화염병은 기존 화재 코드 위에 만들었다. 그 코드에 아래 문제가 있어 먼저 고쳤다.

| 이전 상태 | 위치 | 고친 내용 |
|---|---|---|
| 불의 판정 영역이 `Pawn`과 `WorldDynamic`만 찾는다. 플레이어 캡슐은 `Player` 채널이라 빠진다 | `UFireAreaComponent` 생성자 | `Player` 채널을 추가했다 |
| 불 피해에 종류가 지정되지 않는다. `EGameDamageType::Fire;`라는 문장만 있고 대입이 없다 | `UFireAreaComponent::ApplyFireAreaDamage`, `ADestructibleObject::ApplyBurnDamage` | `DamageType`에 `Fire`를 넣었다 |
| 벽 너머에도 피해를 주고 불을 붙인다 | `ApplyFireAreaDamage` | 사이에 벽이나 닫힌 문이 있으면 대상에서 뺐다 |
| 겹친 물체에 첫 판정에서 바로 불이 붙는다 (코드에 TODO로 남아 있다) | 같은 함수 | 1.5초 동안 계속 닿아야 붙게 했다 |
| 타지 않는 물체(`bCanBurn=false`)도 불 피해로 부서진다 | 같은 함수 | 타지 않는 물체는 불 피해도 받지 않게 했다 |
| 탈출문과 엘리베이터가 탈 수 있게 되어 있다 | `AExitDoor`, `ADestructibleElevator`, `AElevatorLandingDoor` | `bCanBurn=false`로 바꿨다. 네이티브 클래스가 일반 문인 `BP_DestructibleDoor_Rotate_Exit`는 BP에서 껐다. 바닥의 픽업 아이템(`AItemPickUp`)도 타지 않게 했다 |

이 수정은 기존 불에도 적용되므로 **지금까지와 달라지는 점**이 있다. 불타는 물체 옆에 서면 플레이어가 다치고, 벽 너머와 유리창, 가스관은 불의 피해를 받지 않는다. 이전에 저장한 파일을 불러오면 탈출문의 `bCanBurn`이 저장된 값(켜짐)으로 돌아올 수 있다. 이 값이 저장 대상이기 때문이다.

### 13.3 구성

```text
AThrowableWeapon
 └ AMolotov → BP_Molotov
      │ 던지기
      ▼
AThrowableWeaponProjectile (ProjectileType = Molotov)
      │ 첫 접촉 → ActivateMolotovPayload()
      ▼
AFireZone                        바닥 불길. 번짐, 수명, 이펙트, 소리, 빛
 └ UFireAreaComponent (개선)      피해, 물체 점화, NavMesh의 불길 영역. 불타는 물체와 같은 코드

UBurnStatusComponent             플레이어와 Enemy의 "몸에 붙은 불"
UFireSubsystem                   현재 불길 목록, 산소와 가스 확인, Enemy의 경로 질의
UFireSettings                    모든 불에 적용되는 값. 프로젝트 설정 > Game > Fire
UBlastLibrary                    수류탄과 가스 폭발이 함께 쓰는 범위 피해
```

- **투사체와 불길을 나누는 이유:** 투사체는 풀로 돌아가 다시 쓰인다. 불길을 별도 액터로 두면 투사체는 깨지는 즉시 돌려보낼 수 있고, 나중에 다른 원인의 바닥 불에도 `AFireZone`을 쓸 수 있다.
- **재사용:** 이펙트는 `UFireVisualLibrary`, 물체 점화는 `ADestructibleObject::Ignite`, 소음은 `ReportNoiseToAI`를 그대로 쓴다.
- **저장:** 불길과 몸에 붙은 불은 저장하지 않는다. 연막과 같으며, 불러오면 사라진다. 물체의 연소 상태는 지금처럼 저장된다.

### 13.4 투척과 깨짐

- `EThrowableProjectileType`, `EThrowableWeaponName`, `EItemName`의 끝에 `Molotov`를 추가했다. 기존 값의 번호가 바뀌지 않으므로 저장 파일이 유지된다.
- 데이터 행의 `bDetonateOnImpact`를 켰다. `OnHit`에 이미 있는 기능이며, 던진 사람은 접촉 대상에서 빠진다.
- `FuseTime`은 10초다. 아무것도 맞지 않았을 때의 안전장치다. **0으로 두면 던지는 순간 터진다.**
- 튕기는 소리는 내지 않고, 유리 깨지는 소리와 불붙는 소리(`SCue_Molotov_Break`)를 낸다.
- 심지 불꽃은 날아가는 동안에만 보인다. 손에 들고 있을 때는 붙어 있지 않다.
- 접촉점과 표면 방향을 저장해 두었다가, 접촉점에서 표면 바깥쪽으로 20cm 떨어진 곳에서 아래로 최대 6m까지 바닥을 찾는다. 바닥이 없으면 병만 깨지고 불길은 생기지 않는다.
- Enemy에 직접 맞으면 그 Enemy에게는 바로 불이 붙는다.

### 13.5 불길

반경 3m의 원을 1.5m 간격의 **불씨** 최대 19개로 채운다. 중심에서 시작해 이웃한 불씨로만 번지므로 벽을 넘지 않고, 좁은 복도에서는 복도 모양이 된다.

이웃으로 번지는 조건은 세 가지다.

1. 두 불씨 사이에 벽이나 닫힌 문이 없다.
2. 아래에 바닥이 있고, 높이 차이가 45cm 이하다.
3. 중심에서의 거리가 설정한 반경 안이다.

- **피해 범위:** 불씨마다 반지름 90cm, 높이 120cm의 원기둥이다. 0.25초마다 한 번 검사하며, 여러 불씨에 겹쳐 있어도 피해는 한 번만 받는다.
- **이펙트:** `SmallBurn`과 `CargoBurn` 프리셋을 번갈아 쓰고, 불씨 사이가 비어 보이지 않도록 1.8배로 키웠다. 빛은 그림자 없는 포인트 라이트 하나이며, `bReduceFlashes` 설정이 켜져 있으면 깜빡이지 않는다.
- **끝날 때:** 피해와 점화를 먼저 멈추고 불꽃이 1.5초 동안 바깥쪽부터 하나씩 꺼진다. 그을음은 `M_RadialBurnDecalBlack` 데칼이며 35초 뒤부터 10초에 걸쳐 사라진다.
- 불길끼리 겹쳐도 같은 대상이 받는 피해는 합치지 않고 가장 큰 값 하나만 적용한다.

### 13.6 몸에 붙은 불

`UBurnStatusComponent`가 플레이어와 Enemy의 불 피해를 **한곳에서** 처리한다. 불길은 직접 피해를 주지 않고 "지금 불에 닿았다"고 알리기만 한다. 그래서 불길이 여러 개여도 피해가 겹치지 않는다.

| 상태 | 초당 피해 | 끝나는 조건 |
|---|---|---|
| 불길 안 | 10 | 불길을 벗어남 |
| 벗어난 뒤 | 5 | 3초 경과. 다시 불에 닿으면 처음부터 다시 센다 |

플레이어와 Enemy의 최대 체력은 모두 100이다. 불길을 1초 만에 벗어나면 약 25, 10초 내내 서 있으면 100을 잃어 죽는다.

- `Fire`는 이미 환경 피해로 분류되어 피격 무적 시간을 무시하고 피격 카메라 흔들림도 일으키지 않는다. 그대로 두었다.
- 대신 플레이어에게는 화면 가장자리의 주황색 효과(`M_BurnScreen`)와 타는 소리로 알린다. Enemy의 몸에는 높이를 달리해 불꽃 3개를 붙인다.
- 방독면은 불을 막지 못한다. 가스 폭발의 피해도 막지 못한다.

### 13.7 물체로 번지기

- 불길이나 불타는 물체에 1.5초 동안 닿으면 `Ignite`가 호출된다. 그 뒤의 연소와 파괴는 기존 코드가 맡는다.
- 불타는 물체도 주위 2m에 불을 옮긴다. 물체가 촘촘하면 연달아 번질 수 있으므로 PIE에서 확인한다.
- 폭발물은 타면서 체력이 0이 되면 기존 방식대로 폭발한다. 이 폭발은 지금 벽을 확인하지 않으며, 이번 범위에서는 바꾸지 않았다.

| 번진다 | 번지지 않는다 |
|---|---|
| 일반 문, 조명, 캐비닛, 폭발물, 일반 파괴 물체 | 탈출문, 엘리베이터와 승강장 문, 창문, 사다리, 가스관, 바닥의 픽업 아이템 |

일반 문의 체력은 10~50이라 10초의 불길 안에서는 대부분 부서진다. 화염병으로 잠긴 문을 뚫을 수 있다는 뜻이다. 원하지 않으면 해당 문의 `bCanBurn`을 끄면 된다.

### 13.8 산소

방의 산소 농도는 `UGasSystemSubsystem::FindRoomAt`으로 찾은 `ARoom`에서 읽는다. 산소에 따라 불길의 남은 시간이 줄어드는 속도가 달라진다.

| 산소 농도 | 동작 |
|---|---|
| 0.8 이상 | 정상 (10초) |
| 0.8 → 0.3 | 1배에서 4배까지 점점 빨리 줄어든다 |
| 0.3 미만 | 0.5초 안에 꺼진다. 새 불도 붙지 않는다 |

0.3은 방의 질식 기준(`SuffocationThreshold`)과 같다. 불타는 물체와 몸에 붙은 불도 같은 규칙을 따른다. 방 밖이거나 산소 계산을 끈 방에서는 정상으로 본다. **불이 산소를 소모하지는 않는다.**

### 13.9 가스 폭발

가스가 있는 곳을 두 가지로 나눈다.

| | 새는 구멍 앞 | 방 안에 퍼진 가스 |
|---|---|---|
| 조건 | 가스 공급이 켜진 구멍의 분사 범위(길이 2.5m)에 불이 닿음 | 불이 있는 방의 가스 농도가 4% 이상 |
| 폭발 위치 | 구멍 | 불이 있는 곳 |
| 반경 | 2.5m | 가스양에 따라 3~9m |
| 피해 | 60~10 | 120~20 |
| 폭발 뒤 | 같은 가스관은 8초 동안 다시 터지지 않는다 | 방의 가스를 모두 없앤다 |

방 폭발의 반경은 `150cm × ∛(농도 × 방 부피 m³)`를 300~900cm로 제한한 값이다.

**방 기준이 4%인 이유:** 현재 설정(구멍당 초당 0.1, 환기 0.015)에서는 농도가 잘 오르지 않는다. LV_Boranaga_5의 중간 크기인 약 400m³ 방을 계산하면 다음과 같다.

| 새는 구멍 | 최종 농도 | 4%까지 걸리는 시간 |
|---|---|---|
| 1개 | 1.7% | 도달하지 않음 |
| 2개 | 3.4% | 도달하지 않음 |
| 3개 | 5.1% | 약 1분 45초 |

구멍 1~2개일 때는 구멍 앞의 폭발만 일어나고, 여러 개를 뚫어 두고 기다리면 방에 퍼진 가스가 한꺼번에 터진다(4%일 때 반경 약 3.8m). 비상 대응 기준(`BP_Room`에서 10%)보다 낮아 **사이렌이 울리기 전에도 폭발할 수 있다.**

**옵션**

| 옵션 | 위치 | 기본값 | 역할 |
|---|---|---|---|
| `bEnableGasExplosion` | 프로젝트 설정 > Game > Fire | 켜짐 | 게임 전체의 가스 폭발을 켜고 끈다 |
| `bAllowGasExplosion` | `ARoom`의 방별 설정 | 켜짐 | 특정 방에서만 끈다 |

둘 중 하나라도 꺼져 있으면 그 방의 불은 가스에 반응하지 않는다. 모든 불에 같은 규칙을 쓰기 위해 화염병의 데이터가 아니라 공용 설정에 둔다. 플레이어가 고르는 게임 옵션 메뉴에는 넣지 않는다.

폭발 피해는 수류탄의 범위 피해를 `UBlastLibrary`로 옮겨 함께 쓴다. 이 함수는 벽을 확인하고 창문도 부수므로, 가스 폭발로 창문이 깨지면 공기가 새고 산소가 떨어져 불이 빨리 꺼진다. 총격이나 수류탄은 가스를 터뜨리지 않는다.

### 13.10 Enemy

규칙과 구현은 [Enemy AI 설계](EnemyAI_Design.md) §12.19에 있다. 요약하면 다음과 같다.

| 상황 | 행동 |
|---|---|
| 불길이 길을 막음 | 다른 길로 돌아간다. 없으면 불길 1.5m 앞에서 기다리다가 꺼지면 지나간다 |
| 불길 안에 있음 | 하던 일을 멈추고 가장 가까운 바깥으로 나간다 |
| 몸에 불이 붙은 채 밖으로 나옴 | 달아나 숨는다. 달아날 수 없으면 원래 행동을 이어간다 |
| 불 피해를 받음 | 추격을 시작하지 않고, 던진 사람의 위치도 알지 못한다 |

Enemy는 보지 못한 불길도 경로 계산에서 피한다. 불길이 10초면 꺼지므로 따로 기억을 만들지 않고 단순하게 두었다.

### 13.11 데이터

`DT_ThrowableWeaponProjectile`의 `Molotov` 행

| 항목 | 값 | 항목 | 값 |
|---|---|---|---|
| `bDetonateOnImpact` | true | `FireRadius` | 300cm |
| `FuseTime` | 10초 | `FireDuration` | 10초 |
| `bIsExplosive` | false | `FireSpreadTime` | 1초 |
| `TrailEffect` | `NS_MolotovWick` | `FireDamagePerSecond` | 10 |
| `OwnerDamageScale` | 1.0 | `AfterburnDuration` | 3초 |
| `BreakSound` | `SCue_Molotov_Break` | `AfterburnDamagePerSecond` | 5 |
| `FireLoopSound` | `SW_Fire_Loop` | | |

투척 속도와 각도는 수류탄과 같다. 산소와 가스의 기준값, 점화 지연(`ObjectIgniteDelay`)처럼 모든 불에 적용되는 값은 프로젝트 설정 > Game > Fire에 있다.

에셋은 [create_molotov.py](../Tools/Throwable/create_molotov.py)로 만들었다. 병 메시, 아이콘, 소리는 스크립트로 만든 임시 에셋이다. 화염병은 섬광탄과 같은 비중으로 무작위 아이템 목록에도 들어 있다.

### 13.12 확인한 것과 남은 것

**자동 테스트** `FPS.Throwable.Molotov`

| 테스트 | 확인한 내용 |
|---|---|
| `Breaks` | 바닥, 벽, Enemy에 닿으면 깨진다. 불길이 벽을 넘지 않고, 끝나면 정리된다 |
| `Damage` | 플레이어와 Enemy 모두 불길 안에서 2초에 20, 벗어난 뒤 초당 5. 불길 두 개가 겹쳐도 같다 |
| `Objects` | 탈 수 있는 물체에만 번지고, 탈출문과 엘리베이터는 타지 않는다 |
| `Oxygen` | 정상 10초, 산소 0.45에서 3.2초. 산소가 부족하면 붙지 않는다 |
| `GasExplosion` | 방의 가스와 새는 구멍이 폭발한다. 프로젝트 옵션이나 방 옵션을 끄면 일어나지 않는다 |
| `EnemyEscape`, `EnemyPath`, `EnemyChase` | 불길에서 나와 달아난다. 돌아가거나 기다린다. 추격 중에도 기다렸다가 이어 간다 |

`FPS.Throwable.PickUpAndThrow`가 실제 BP와 데이터로 화염병도 줍고 던진다. 전체 테스트에서 실패한 것은 이전부터 실패하던 `FPS.Audio.UI.Assets` 하나다.

LV_Boranaga_5를 게임으로 실행해 손에 든 모습, 날아가는 모습, 불길, 꺼지는 과정, 불 속에서의 화면을 봤다. 불길 하나(불꽃 19개)일 때 프레임 시간은 14.5ms에서 15.2ms로 늘었다. 화면을 띄우지 않고 1280x720으로 잰 값이다.

**PIE에서 확인할 것**

1. 불길의 크기와 시간, 피해가 적당한지
2. 화염병으로 문이 부서지는 속도와 물체 사이로 번지는 정도
3. 가스 폭발의 세기와 4% 기준
4. 기다리거나 돌아가는 Enemy의 모습, 달아나는 거리
5. 불 속에서 화면 가장자리 효과가 너무 진하지 않은지
6. 깨지는 소리, 불길 소리, 몸이 타는 소리의 크기

### 13.13 설계와 달라진 점

| 설계 | 구현 | 이유 |
|---|---|---|
| `UFireNavComponent`를 따로 둔다 | `UFireAreaComponent`가 NavMesh 영역도 표시한다 | 불타는 물체도 같은 방식으로 피하게 된다 |
| 불길 앞에서 경로를 자른다 | 현재 행동을 잠시 멈추고, 끝나면 이어서 한다 | 섬광탄, 문 열기와 같은 방식이라 상태별 "막힘" 판정에 걸리지 않는다 |
| 픽업 아이템은 정하지 않았다 | 타지 않는다 | 화염병으로 필요한 아이템이 사라지지 않게 한다. `AItemPickUp`의 `bCanBurn`으로 바꿀 수 있다 |
| `FuseTime` 8초 | 10초 | 안전장치이므로 플레이에는 차이가 없다 |
| 병 메시는 `SM_MedBottle`에서 시작한다 | 새로 만들었다 | 심지와 라벨이 필요하다 |

### 13.14 이번 범위에서 뺀 것

- 불의 산소 소모, 새는 가스가 계속 타는 불기둥, 총격으로 인한 가스 점화
- 구르기나 물로 몸의 불 끄기
- 소화기로 끄기. [소화기 설계](FireExtinguisher_Design.md)를 구현할 때 `AFireZone`에도 `ApplySuppression`을 추가한다
- Enemy가 불빛을 보고 조사하러 오는 행동

## 14. 플레어

60초 동안 타는 붉은 빛이다. 규칙을 정한 이유와 그림은 [설계 문서](ThrowableFlare_Design.md)에 있고, 여기에는 구현된 내용만 적는다. Enemy의 행동은 [Enemy AI 설계](EnemyAI_Design.md) 12.22절에 있다.

![게임 화면: 조준, 들고 걷기, 던진 뒤, 바닥](Images/Flare_Result.jpg)

### 14.1 손에서

| 상황 | 동작 |
|---|---|
| 우클릭 | 꺼져 있으면 켜고 조준한다. 이때 1개가 줄어든다. 켜진 뒤에는 조준과 들고 걷기를 오간다 |
| 조준 중 좌클릭 | 던진다. 남은 시간이 투사체로 넘어가고 개수는 더 줄지 않는다 |
| 손에서 다 탐 | Idle로 돌아가고, 남은 것이 있으면 꺼진 새 플레어가 보인다 |
| 던지는 동작 중 다 탐 | 손을 떠날 때까지 끄지 않고, 최소 1초를 남겨 날아가다 꺼진다 |
| 다른 아이템으로 바꿈, 버림, 사망 | 켜진 것은 발밑에 떨어져 계속 탄다. 버릴 때는 꺼진 나머지만 픽업이 된다 |
| 메뉴를 엶 | 조준만 풀리고 손에서 계속 탄다 |
| 마지막 하나 | 켜면 개수는 0이지만, 던지거나 다 탈 때까지 손에 있다 |

`AThrowableWeapon`에 가상 함수 세 개를 추가했다. `OnAimStarted()`(조준 시작), `IsThrowablePaid()`(이미 개수를 뺐는지), `OnProjectileLaunched()`(발사 직후)이며, 다른 투척 무기의 동작은 바뀌지 않는다.

### 14.2 타는 플레어

`UFlareBurnComponent`가 남은 시간, 조명, 불꽃, 소리, 가스 점화, NavMesh 표시를 맡는다. 손과 투사체가 같은 컴포넌트를 쓴다.

- **빛:** 그림자가 있는 포인트 라이트 하나. 켜질 때 0.5초 동안 밝아지고 마지막 10초 동안 어두워진다. 세기만 ±10% 흔들리며, `섬광 완화`를 켜면 흔들리지 않는다.
- **위치:** 조명은 불꽃보다 40cm 위에 있다. 바닥에서는 빛이 넓게 퍼지고, 손에서는 손과 팔이 하얗게 날아가지 않는다.
- **움직이는 물체 위:** 물체와 함께 움직이고, 물체가 사라지면 다시 떨어진다.
- **동시에 4개까지:** 다섯 번째를 켜면 바닥에서 가장 오래 탄 것이 1.5초에 걸쳐 꺼진다.
- 산소가 없어도 탄다. 다시 줍거나 끌 수 없다. 물체나 사람을 태우지 않는다.

### 14.3 가스

0.25초마다 불꽃이 가스에 닿았는지 확인하고 화염병과 같은 폭발을 일으킨다([13.9](#139-가스-폭발)). 같은 옵션(`bEnableGasExplosion`, 방의 `bAllowGasExplosion`)을 따르고, 산소가 부족한 방에서는 터지지 않는다.

**손에 들고 있어도 터진다.** 테스트에서 가스 농도 8%인 방에 켜진 플레어를 든 플레이어는 폭발로 사망했다.

`UFireSubsystem::IgniteGas`가 불길뿐 아니라 임의의 점화 원인도 받도록 넓혔다. 화염병의 테스트 결과는 그대로다.

### 14.4 데이터

`DT_ThrowableWeaponProjectile`의 `Flare` 행, `Flare` 묶음

| 항목 | 값 | 뜻 |
|---|---|---|
| `BurnTime` / `FadeTime` | 60 / 10초 | 전체 시간 / 마지막에 어두워지는 시간 |
| `LightRadius` | 800cm | 빛이 닿는 거리 |
| `LightIntensity` | 3000 | 렌더링을 보며 4500에서 낮췄다 |
| `LightColor` | (1, 0.08, 0.03) | |
| `HeldLightScale` | 0.5 | 손에 들었을 때의 밝기 비율 |
| `AvoidRadius` | 500cm | Enemy가 피하는 거리. 0이면 피하지 않는다 |
| `IgniteSound`, `LoopSound`, `EndSound` | `SCue_Flare_Ignite`, `SW_Flare_Loop`, `SW_Flare_End` | 합성한 임시 소리 |

불꽃은 같은 행의 `TrailEffect`(`NS_Flare`)다. 비행 값은 수류탄과 같다. 에셋은 [create_flare.py](../Tools/Throwable/create_flare.py)로 만들었고, 무작위 스폰 목록에는 섬광탄과 같은 비중으로 넣었다.

### 14.5 확인한 것과 남은 것

**자동 테스트** `FPS.Throwable.Flare` ([FlareTests.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/FlareTests.cpp))

| 테스트 | 확인한 내용 |
|---|---|
| `Ignite` | 조준하면 켜지고 1개만 줄어든다. 취소해도 타고, 던지면 남은 시간이 이어진다 |
| `BurnTime` | 손에서 20초 탄 뒤 던지면 합쳐서 60초에 꺼진다. 손에서, 던지는 중에 다 타는 경우 |
| `LastOne` | 마지막 하나도 켜고 던질 수 있다 |
| `Drop` | 무기 교체, 버리기, 사망에서 떨어져 계속 타고, 메뉴에서는 손에 남는다 |
| `Pool` | 최대 4개, 풀에서 꺼낸 투사체가 꺼져 있음, 움직이는 물체 위 |
| `Gas` | 손과 바닥에서 폭발. 옵션 두 가지와 산소 부족에서는 폭발하지 않음. 물체에 불이 붙지 않음 |
| `EnemyAvoid`, `EnemyBackOff`, `EnemyCornered` | Enemy AI 설계 12.22절 |

플레어 9개를 포함해 투척 무기, Enemy, 인벤토리, 문 등의 테스트 161개가 모두 통과했다.

**프레임 시간** (LV_Boranaga_5, 1280x720, 명령줄 실행)

| 상태 | 프레임당 |
|---|---|
| 플레어 없음 | 14.2ms |
| 손에 듦 | 15.2ms |
| 바닥에 1개 | 16.3ms |
| 바닥에 4개 | 17.4ms |

**PIE에서 확인할 것**

1. 한 개로 안전한 시간이 너무 길지 않은지. 길면 `AvoidRadius`, `BurnTime`, `MaxAmmo` 순서로 줄인다
2. 들고 걸을 때의 밝기와 손에 든 모양
3. Enemy가 빛의 경계에서 어색하게 왔다 갔다 하지 않는지
4. 가스가 있는 방에서 켰을 때의 폭발이 억울하지 않은지
5. 사다리를 탈 때 발밑에 떨어지는 모습, 저장하고 불러왔을 때 타던 플레어가 사라지는지 (자동 테스트로 확인하지 않았다)
6. 켜기, 타기, 꺼지기 소리의 크기

## 15. 케미라이트

던져 두면 꺼지지 않는 초록색 표식이다. 규칙을 정한 이유와 그림은 [설계 문서](ChemLight_Design.md)에 있고, 여기에는 구현된 내용만 적는다. Enemy의 행동은 [Enemy AI 설계](EnemyAI_Design.md) 12.23절에 있다.

![게임 화면: 던진 순간, 바닥, 줄지어 놓기, 슬롯 6칸](Images/ChemLight_Result.jpg)

### 15.1 던지고 줍기

| 상황 | 동작 |
|---|---|
| 던짐 | 손을 떠날 때 꺾는 소리가 나고 빛난다. 손에서는 빛나지 않는다 |
| 멈춤 | 0.25초 안에 투사체가 풀로 돌아가고, 그 자리에 빛나는 픽업 `BP_ChemLightMarker`가 생긴다 |
| 주움 | 1개가 돌아온다. 이미 20개면 줍지 못하고 그대로 남는다 |
| 움직이는 물체 위 | 함께 움직인다. 물체가 사라지면 아래 바닥으로 떨어진다 |
| 사람이나 Enemy의 머리 위 | 옆으로 굴러 떨어진다 |
| 25초 안에 멈추지 않음 | 아래에 바닥이 있으면 거기에 놓이고, 없으면 사라진다 |
| 저장하고 불러옴 | 같은 자리에서 다시 빛난다. 날아가는 중이던 것은 저장되지 않는다 |
| 총, 폭발, 불, 가스 | 사라지지 않고, 가스를 점화하지 않는다 |

레벨에 놓는 새 케미라이트는 `BP_PickUp_ChemLight`다. 빛나지 않고 3개를 준다. 놓을 수 있는 수에는 제한이 없다.

머리 한가운데에 떨어진 플레어가 내려오지 않던 문제도 같은 코드에서 함께 고쳤다.

### 15.2 빛과 소리

- **빛:** 스스로 빛나는 재질(`M_ChemLight_Glow`)과 그림자 없는 포인트 라이트 하나. 조명은 바닥에서 10cm 위에 있고, 20~25m 거리에서 서서히 꺼진다. 재질의 빛은 그보다 멀리서도 보인다.
- **떨어지는 소리:** 8m 안의 Enemy가 듣는 일반 소리다. 다른 투척 무기의 충돌 소리와 달리 Enemy가 피하지 않고 조사하러 온다.

### 15.3 데이터

`DT_ThrowableWeaponProjectile`의 `ChemLight` 행, `ChemLight` 묶음

| 항목 | 값 | 뜻 |
|---|---|---|
| `MarkerClass` | `BP_ChemLightMarker` | 멈춘 자리에 생기는 픽업 |
| `LightRadius` | 300cm | 주변 조명이 닿는 거리 |
| `LightIntensity` | 35 | 렌더링을 보며 60에서 낮췄다 |
| `LightColor` | (0.1, 1, 0.25) | |
| `LightFadeStart` / `LightFadeEnd` | 2000 / 2500cm | 주변 조명이 어두워지기 시작하는 거리 / 꺼지는 거리 |
| `ImpactNoiseRange` | 800cm | Enemy가 떨어지는 소리를 듣는 거리 |
| `GlowMaterial` | `M_ChemLight_Glow` | 빛날 때의 재질. 밝기는 `Glow` 값(3) |
| `CrackSound` | `SCue_ChemLight_Crack` | 합성한 임시 소리 |

같은 행의 `InitialLifeSpan` 25초가 멈추지 않을 때의 제한 시간이다. 떨어진 자리 가까이에 멈추도록 `Bounciness`만 0.08로 낮췄고(2026-12-31, 다른 투척 무기는 0.35), 나머지 비행 값은 수류탄과 같다. 에셋은 [create_chemlight.py](../Tools/Throwable/create_chemlight.py)로 만들었다. 무작위 스폰 목록에는 섬광탄과 같은 비중으로 넣었다.

### 15.4 확인한 것과 남은 것

**자동 테스트** `FPS.Throwable.ChemLight` ([ChemLightTests.cpp](../Source/FPS_BoranagaJin/Private/Items/Weapons/ThrowableWeapon/ChemLightTests.cpp))

| 테스트 | 확인한 내용 |
|---|---|
| `ThrowAndPickUp`, `PickUpWithoutWeapon` | 던지면 1개가 줄고 빛나는 픽업이 생긴다. 주우면 1개가 돌아온다. 20개일 때는 남아 있다. 무기가 없을 때 주워도 1개를 받는다 |
| `Save` | 저장과 복원을 두 번 되풀이해도 스틱 3개가 같은 자리에서 빛난다 |
| `Pool` | 다시 꺼낸 투사체가 꺼져 있다 |
| `Moving` | 움직이는 물체와 함께 이동하고, 물체가 사라지면 바닥으로 떨어진다. 머리 위에 남지 않는다 |
| `NeverStops` | 제한 시간이 지나면 아래 바닥에 놓이고, 바닥이 없으면 사라진다 |
| `Durable` | 피해, 수류탄, 화염병에도 남고 가스를 점화하지 않는다 |
| `EnemyInvestigate`, `EnemyTrail`, `EnemyBusy` | Enemy AI 설계 12.23절 |
| `Slots` | 여섯 종류를 모두 든다. 3칸짜리 저장 파일이 6칸으로 불러와진다 |

케미라이트 11개를 포함해 투척 무기, Enemy, 인벤토리, 문 등의 테스트 172개가 모두 통과했다. 되풀이해서 돌리면 `FPS.EnemyAI.Gas.SightReturns`가 가끔 실패한다. 이 테스트는 시야가 돌아온 Enemy가 추격할 것으로 기대하는데, 전략에 따라 Observe나 Stalk를 고를 때가 있기 때문이며 케미라이트와는 관계없다.

**프레임 시간** (LV_Boranaga_5, 1280x720, 명령줄 실행, 번갈아 4번씩 잰 평균): 없을 때 12.6ms, 가까운 곳에 20개 놓았을 때 13.3ms.

**PIE에서 확인할 것**

1. 어두운 복도 끝에서 스틱이 보이는지, 방이 너무 밝아지지 않는지
2. 줍는 표시가 옆의 다른 아이템을 줍는 데 방해되지 않는지
3. Enemy를 유인하기가 너무 쉽지 않은지. 쉬우면 30초 제한을 늘리거나 12m를 줄인다
4. 여섯 칸 패널에서 고르기 편한지. 칸은 모두 보이지만 아래쪽이 비어 있다
5. 얇은 벽 반대편으로 빛이 새어 보이지 않는지
6. 꺾는 소리와 튕기는 소리의 크기
