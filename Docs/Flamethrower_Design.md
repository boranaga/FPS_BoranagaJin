# 화염방사기 설계

작성일: 2026-12-31. 함께 볼 문서: [투척 무기와 화재 시스템](ThrowableWeapon_Analysis.md) 13장, [화재와 폭발 분석](FireAndExplosion_Analysis.md)

## 1. 정해진 내용

| 항목 | 선택 |
|---|---|
| 역할 | 적을 쫓아내고 길을 막는 무기. 직접 피해는 초당 20 |
| 바닥 불 | 화염이 떠난 뒤 약 4초 동안 남는다 |
| 자기 피해 | 자기가 낸 바닥 불에 플레이어도 다친다 |
| 우클릭 | 다른 총과 같은 조준 |
| 외형 | 임시 메시 |
| 배치 | 직접 배치와 무작위 스폰 모두 가능 |

## 2. 구조

`AFlamethrower : AWeapon`이다. 입력, 연료(탄약), 재장전, 조준, 반동은 기존 연사 무기의 흐름을 그대로 쓴다. `UpdateFullAutoShot`이 연사 간격마다 부르는 `FireSingleProjectile`만 재정의해서, 발사체 대신 화염 줄기 안에 있는 것을 태운다.

한 번의 발사(0.1초)마다 하는 일은 다음과 같다.

1. 연료를 1 쓴다. 산소가 없는 곳이면 연료만 나가고 불은 붙지 않는다(`UFireSubsystem::CanBurnAt`).
2. 카메라가 보는 곳을 향해 총구에서 줄기를 만든다. 벽, 닫힌 문, 창문에서 끊긴다(`AFireZone::TraceStructure`).
3. 줄기에 닿고 총구에서 보이는 대상을 태운다.
   - 캐릭터: `UBurnStatusComponent::Expose`. 여러 불의 피해는 더해지지 않고 가장 강한 것만 들어간다.
   - 물건: 작은 화염 피해를 주고, 0.5초 이상 닿으면 `Ignite`로 불을 붙인다. 줍는 아이템과 탈출구는 타지 않는다.
4. 같은 자리를 0.3초 이상 비추면 바닥에 `AFireZone`을 만든다. 이미 불이 있는 자리면 새로 만들지 않고 수명만 늘린다(`KeepBurning`).
5. 줄기가 새어 나온 가스에 닿으면 폭발시킨다(`UFireSubsystem::IgniteGas`).

불을 낸 주체는 플레이어가 아니라 무기로 전달한다. 그래서 적은 불에는 반응하지만, 불만으로 플레이어의 위치를 알지는 못한다. 발사 소음은 0.5초마다 따로 알린다.

화염 이펙트와 반복음은 `Tick`에서 무기 상태가 `FullAutoFiring`인 동안만 켜진다. 무기를 넣거나 풀로 돌아가면 `Tick`이 멈추므로 `Unequip`, `OnDeactivateToPool`, `EndPlay`에서도 끈다.

## 3. 값을 바꾸는 곳

| 값 | 위치 | 현재 |
|---|---|---|
| 연료통 용량, 예비 연료 | `DT_Weapon`의 `Flamethrower` 행 `MaxAmmoPerMag`, `MaxTotalAmmo` | 100, 200 |
| 연료 소모 속도 | 같은 행 `FullAutoShotFireRate` | 0.1초에 1 |
| 재장전, 이동 속도, 반동, 조준 | 같은 행 | 재장전 2.6초, 발사 중 이동 0.55배 |
| 사거리, 퍼지는 각도 | `BP_Weapon_Flamethrower`의 `Flame` | 800cm, 5도 |
| 피해, 잔불, 물건 발화 시간 | `Flame` | 초당 20, 4초 동안 초당 5, 0.5초 |
| 바닥 불 시간, 피해, 간격, 최대 개수 | `Flame` | 4초, 초당 10, 140cm, 8개 |
| 자기 피해 배율 | `Flame.OwnerDamageScale` | 1.0 (0이면 없음) |
| 조명 밝기, 꺼지는 시간, 소리, 이펙트 | `Flame` | 2500, 0.35초 |
| 불씨의 이펙트, 조명, 기우는 정도 | `Flame.PilotEffect`, `PilotLightIntensity`, `PilotLean` | 12, 0.3 (이펙트를 비우면 불씨 없음) |
| 화염 앞부분이 뻗는 속도(모양만) | `Flame.FrontSpeed` | 초당 2400cm |
| 적이 듣는 거리와 크기 | BP의 `FiringSoundRange`, `FiringSoundLoudness` | 2000, 1.0 |

재장전 시간을 바꾸면 재장전 몽타주의 길이도 함께 봐야 한다.

## 4. 에셋

- `/Game/BORANAGA/Weapons/BP_Weapon_Flamethrower`, `PickUp/BP_PickUp_Flamethrower`(무기), `PickUp/BP_PickUp_FlamethrowerFuel`(연료 50)
- `/Game/BORANAGA/Weapons/Flamethrower/`: 임시 메시, 재질, 아이콘, `NS_FlameStream`, 소리, 재장전 몽타주
- `DT_Weapon`, `DT_Item`의 `Flamethrower` 행, `PDA_Flamethrower`, `DA_ItemSpawnConfig_Default`의 항목
- 임시 메시는 저격소총의 스켈레톤을 쓴다. 연료통이 `magazine` 본에 붙어 있어 저격소총의 재장전 모션에 맞춰 움직인다.
- 실제 메시로 바꿀 때 필요한 소켓: `Muzzle`, `Aim`, `LeftHand`, `Light`. `Muzzle`은 노즐 끝에 둔다.
- 화염 이펙트는 7장을 본다.

소음기와 조준경은 달 수 없고 전술 조명만 달 수 있다.

## 5. 주의할 점

- `DT_Weapon`에서 히트스캔, 산탄, 공중 자동 조준을 켜도 이 무기는 끈다. 그 경로는 `FireSingleProjectile`을 거치지 않기 때문이다.
- 바닥 불마다 조명과 NavMesh 갱신이 붙는다. `MaxFloorFires`를 크게 올리면 성능을 확인해야 한다.
- `AFireZone`에 `LightScale`(기본 1)과 `KeepBurning`을 추가했다. 화염병의 동작은 그대로다.
- 무작위 스폰에는 무기만 들어 있다. 다른 총의 탄약과 마찬가지로 연료통은 직접 배치한다.

## 6. 테스트

`FPS.Flamethrower.*` 7개: Damage, Tapping, Objects, FloorFire, Fuel, OxygenAndGas, Pilot.

## 7. 화염 이펙트 (2027-01-01, 레퍼런스 영상 `Reference/FireEffectReference.mp4`)

영상에서 본 것과 구현은 다음과 같다.

| 영상 | 구현 |
|---|---|
| 중심은 하얗게 타고 가장자리만 주황색으로 뭉친다 | `M_Flame`은 겹칠수록 밝아지는 합성(Alpha Composite)을 쓴다. 많이 겹친 중심은 흰색, 한 겹인 가장자리는 주황색이 된다 |
| 끝부분의 불이 뭉게뭉게 말려 올라간다 | `NS_FlameRoll`: 줄기 끝쪽에서 느리게 퍼지며 올라가는 불 |
| 버튼을 떼면 불이 조각나고 연기와 불티가 남는다 | `NS_FlameRoll`의 입자가 최대 1초쯤 더 살면서 조각, 연기, 불티로 바뀐다 |
| 쏘는 순간 화염이 앞으로 뻗어 나간다 | `User.JetLength`를 `FrontSpeed`로 늘린다. 피해 판정은 처음부터 전체 길이다 |
| 방이 붉은 주황색으로 물들고 서서히 어두워진다 | 조명 색을 붉게 바꾸고 `LightFadeTime` 동안 줄인다 |
| 쏘지 않을 때 노즐에 작은 불이 흔들린다 | `NS_FlamePilot`: 총구에 붙어 위로 타오르고, 움직이면 반대쪽으로 기운다 |

불씨는 무기를 들고 있고 쏘지 않는 동안 켜진다(재장전 중 포함). 산소가 없으면 꺼지고, 무기를 넣으면 꺼진다. 피해를 주거나 가스에 불을 붙이지 않고, 적이 불씨를 보고 반응하지도 않는다.

모양을 바꾸려면 `Tools/Flamethrower/create_flame_effects.py`의 HLSL을 고치고 에디터를 닫은 상태에서 다시 실행한다. 세 시스템 모두 `NS_GasJet_Base`의 복제라 파라미터 이름이 `User.JetLength`, `User.JetHalfAngle`, `User.HoleRadius`이다.

GPU 시간(1280x720, LV_Boranaga_5_2F, 중앙값)은 불씨만 있을 때 18.0ms, 쏘는 동안 18.3ms였다.
