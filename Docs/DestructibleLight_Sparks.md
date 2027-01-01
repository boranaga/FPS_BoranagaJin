# 고장난 조명의 스파크 (ADestructibleLight)

작성일: 2027-01-01

![등기구 아래로 쏟아지는 불똥과 바닥에 떨어진 불똥](Images/DestructibleLight_Sparks.jpg)

## 1. 개요

깜빡이거나 파괴된 조명에서 불규칙한 간격으로 주황색 불똥이 쏟아진다. `ADestructibleLight`에 구현했으므로 모든 조명 BP와 `AEmergencyLight`에 바로 적용된다. BP와 레벨은 바꾸지 않았다.

## 2. 결정한 내용

| 번호 | 항목 | 결정 |
|---|---|---|
| 1 | 스파크가 튀는 상태 | 깜빡이는 상태(체력 70% 이하)와 파괴된 상태. 수리하면 멈춘다 |
| 2 | 모양 | 주황색 불똥이 아래로 쏟아져 바닥에서 튀고 붉게 식는다. 옅은 연기가 난다 |
| 3 | 간격 | 깜빡일 때 2~8초, 파괴된 뒤 4~15초. 조명마다 따로 정해진다 |
| 4 | 데미지 | 없음. `SparkDamage`를 올리면 켜진다 |
| 5 | 가스 폭발 | 꺼짐. `bSparksIgniteGas`로 켠다 |
| 6 | 전력과 스위치 | 정전이거나 스위치가 꺼져 있으면 멈춘다 |
| 7 | 빛과 소리 | 주황색 번쩍임과 새 임시 소리. 깜빡이는 조명은 그 순간 0.15초 꺼진다 |
| 8 | 비상등 | 포함. 비상등이 작동 중일 때만 튄다 |

### 전깃줄 스파크와 다른 점

| | 전깃줄 | 조명 |
|---|---|---|
| 색 | 청백색에서 주황색 | 노란색에서 주황색, 어두운 붉은색 |
| 움직임 | 사방으로 곧게 튀고 0.4초 안에 사라진다 | 중력으로 쏟아지고 바닥에서 튄다. 0.75~2초 |
| 연기 | 없음 | 옅은 연기 |
| 빛 | 푸른색 0.22초 | 주황색 0.45초 |
| 소리 | 전기가 튀는 소리 | 둔한 퍽 소리, 지글거림, 불똥이 바닥에 떨어지는 소리 |

## 3. 설정 (Light > Sparks)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bEnableSparks` | 켜짐 | 이 조명의 스파크를 끄고 켠다 |
| `DamagedSparkInterval` | 2~8초 | 깜빡일 때의 간격 |
| `DestroyedSparkInterval` | 4~15초 | 파괴된 뒤의 간격 |
| `SparkDamage` | 0 | 한 번에 주는 데미지. 플레이어와 Enemy 모두에게 준다 |
| `bSparksIgniteGas` | 꺼짐 | 가스 폭발. 프로젝트의 Fire 설정과 방의 폭발 허용 설정을 따른다 |
| `SparkReach` / `SparkRadius` | 200cm / 40cm | 데미지와 가스에 쓰는 불똥 줄기의 길이와 반지름 |
| `SparkLightIntensity` | 350 | 번쩍이는 빛. 번쩍임 줄이기 설정을 켜면 25%로 준다 |
| `SparkEffect`, `SparkSmokeEffect`, `SparkSounds` | C++에서 지정 | BP에서 바꿀 수 있다 |

## 4. 동작

- 스파크는 `IntactMesh` 아래쪽 면의 무작위 위치에서 나온다. 파괴되어 메시가 떨어지거나 사라져도 등기구가 달려 있던 자리에서 나온다.
- 등기구 바로 아래가 바닥이면 위로 튄다.
- `bEnableMalfunctionFlicker`를 끈 조명은 깜빡이지 않으므로, 파괴된 뒤에만 스파크가 튄다.
- `bDestroyActorAfterBreak`를 켠 조명은 액터가 사라질 때 스파크도 끝난다.
- 파괴된 일반 조명의 스위치를 끄면 스파크가 멈추고, 다시 켜는 것은 기존 규칙대로 무시되므로 수리하기 전까지 멈춰 있다.
- Tick을 쓰지 않고 타이머만 쓴다. 고장나지 않은 조명에는 추가 비용이 없고, 번쩍이는 라이트는 첫 스파크 때 만든다.
- 저장에는 새 항목이 없다. 불러온 뒤 상태에 맞춰 새 간격으로 시작한다.

## 5. 에셋

| 에셋 | 만드는 법 |
|---|---|
| `/Game/BORANAGA/Effect/Light/NS_LightSpark`, `NS_LightSparkSmoke`, `MI_LightSpark`, `MI_LightSparkSmoke` | `Tools/LightSpark/create_light_spark_effects.py`. 모양은 이 파일의 HLSL에서 바꾼다 |
| `/Game/BORANAGA/Sound/Light/SW_Light_Spark1~3`, `SA_LightSpark` | `make_light_spark_sounds.py`, `import_light_spark_sounds.py` |

`NS_LightSpark`에는 Gravity Force, Drag, Collision 모듈이 추가되어 있다. 파이썬으로는 모듈을 추가할 수 없어서 `FallModulesCommandlet.cpp.txt`의 에디터 코드로 넣었다. 에셋을 지우지 않는 한 다시 실행할 필요는 없다.

## 6. 코드

- `DestructibleLight.h/.cpp`: `RefreshSparks`가 상태 변화마다 스파크를 시작하거나 멈춘다. `Spark`가 한 번의 스파크를 처리한다.
- `EmergencyLight.h/.cpp`: `HasCurrentForSparks`를 재정의한다. 파괴된 비상등은 스위치가 꺼진 채이므로 `bEmergencyActive`로 판단한다.

## 7. 테스트

| 이름 | 확인하는 것 |
|---|---|
| `FPS.LightSparks.States` | 정상, 깜빡임, 스위치, 정전, 파괴, 수리, 끄기 옵션, 간격, 잠깐 꺼지는 조명 |
| `FPS.LightSparks.Emergency` | 비상등이 작동 중일 때만 튄다 |
| `FPS.LightSparks.Place` | 천장, 세워 단 조명, 바닥 조명의 위치와 방향 |
| `FPS.LightSparks.DamageAndGas` | 기본은 데미지 없음, 옵션을 켰을 때의 데미지와 가스 폭발 |
| `FPS.LightSparks.Save` | 세 상태의 저장과 불러오기 |
| `FPS.LightSparksRuntime.Look` | `-game -RenderOffscreen -LightSparkShots=<폴더>`로 실행하면 화면을 저장한다 |

## 8. 남은 것

- PIE에서 간격과 밝기의 느낌, 임시 소리를 직접 들어 보고 조절한다.
- 여러 조명이 한꺼번에 고장났을 때의 성능은 재지 않았다.
- Enemy는 스파크 소리에 반응하지 않는다.
