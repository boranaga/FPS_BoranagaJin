# ADestructibleLight 머티리얼 발광 색상 설정

작성일: 2026-12-23

## 개요

`ADestructibleLight`는 원래 `EmissiveMaterials` 슬롯마다 발광 세기(`EmissiveIntensity`)만 지정할 수 있었다. 이제 발광 **색상**도 슬롯마다 지정할 수 있다. `AEmergencyLight`도 상속으로 같은 기능을 쓴다.

## 새 속성

### 액터 (Light > Material)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `EmissiveColorParameterName` | `Light Color` | 머티리얼의 색상 벡터 파라미터 이름. 프로젝트 조명 머티리얼 대부분이 `Light Color`를 쓴다. |
| `bEmissiveColorFollowsLightColor` | false | true면 색을 따로 지정하지 않은 슬롯이 `LightColor`(실제 라이트 색)를 따라간다. `SetLightColor`를 호출하면 발광 색도 같이 바뀐다. |

### 슬롯 (`EmissiveMaterials`의 각 항목)

| 속성 | 기본값 | 설명 |
|---|---|---|
| `EmissiveColor` + 체크박스(`bOverrideEmissiveColor`) | 꺼짐, 흰색 | 체크하면 이 슬롯의 발광 색을 이 값으로 바꾼다. |
| `ColorParameterNameOverride` | None | 이 슬롯만 다른 파라미터 이름을 쓸 때 지정한다. None이면 액터의 `EmissiveColorParameterName`을 쓴다. |

색 우선순위: 슬롯 `EmissiveColor`(체크됨) > `LightColor`(`bEmissiveColorFollowsLightColor`가 true일 때) > 머티리얼 원래 색.

### 블루프린트 함수

- `SetEmissiveColor(Color)`: 모든 슬롯의 발광 색을 런타임에 바꾼다(각 슬롯의 `bOverrideEmissiveColor`를 켜고 색을 넣는다).
- `SetLightColor(Color)`: 기존대로 라이트 색을 바꾸고, `bEmissiveColorFollowsLightColor`가 true면 발광 색도 같이 바꾼다.

## 동작

- 색은 `InitializeEmissiveMaterials()`에서 슬롯별 Dynamic Material Instance를 만든 직후 `ApplyEmissiveColors()`로 한 번 넣는다. 이 함수는 `BeginPlay`, 로드 후(`OnAfterLoad`), 복구(`RestoreDestructibleObject`) 때 불린다.
- 켜짐/꺼짐, 정전, 고장 깜빡임은 기존처럼 세기(`EmissiveIntensityParameterName`)만 0으로 바꿔 처리한다. 색은 그대로 둔다.
- 머티리얼에 지정한 색 파라미터가 없으면 그 슬롯은 건너뛰고 경고를 남긴다:
  `Emissive color parameter not found. Actor=<이름> Index=<슬롯> Parameter=<이름>`
- 기존 BP의 모습은 바뀌지 않는다. 새 체크박스와 `bEmissiveColorFollowsLightColor`가 모두 기본값 꺼짐이라서, 색을 설정하기 전까지는 머티리얼 원래 색이 그대로 나온다.
- 발광 머티리얼은 원래 게임 시작 후에 적용되므로, 에디터 뷰포트에서는 색 변경이 미리 보이지 않는다. PIE에서 확인해야 한다.

## 프로젝트 BP별 머티리얼 파라미터 (2026-12-23 조사)

| BP | 슬롯 머티리얼 | 세기 파라미터 | 색 파라미터 |
|---|---|---|---|
| BP_DestructibleLED, BP_DestructibleLED_Boranaga, _Boranaga1, _Boranaga2 | MI_Hall_Light_Square_M, MI_Hall_Ceiling_Main_M, MI_Hall_Ceiling_Sec_B_M | `Light Intensity` | **`Light Color` 없음.** `R Color`, `G Color`, `Other Color` 중 하나를 `ColorParameterNameOverride`로 지정해야 한다. 발광 부분이 어느 마스크 채널인지는 머티리얼을 열어 확인 필요 |
| BP_DestructibleLED_Boranaga3 | MI_Light_Square_Blue | `Brightness` | `Light Color` |
| BP_DestructibleLongLED, BP_DestructibleLongLED1 | MI_Light_White_Brighter, MI_Light_White | `Intensity` | `Light Color` |
| BP_EmergencyLight | MI_Lights_Blue | `Brightness` | `Light Color` |
| BP_DestructibleLight, BP_TransParentLight | (EmissiveMaterials 비어 있음) | | |

참고: `AEmergencyLight`는 `LightColor`가 빨간색이지만 BP_EmergencyLight의 머티리얼은 `MI_Lights_Blue`다. 발광도 빨갛게 하려면 이 BP에서 `bEmissiveColorFollowsLightColor`를 켜거나 슬롯 색을 지정하면 된다.

## 변경 파일

- `Source/FPS_BoranagaJin/Public/Objects/DestructibleLight.h`: 슬롯 필드 3개, 액터 속성 2개, `SetEmissiveColor`, `ApplyEmissiveColors`.
- `Source/FPS_BoranagaJin/Private/Objects/DestructibleLight.cpp`: 구현. 파일 인코딩(CP949)은 유지했다.

## 확인한 것 / 남은 것

- 에디터 빌드 성공.
- 머티리얼 파라미터 이름은 헤드리스로 BP 기본값과 머티리얼을 읽어 확인했다.
- PIE에서 실제 색이 바뀌는 것은 확인하지 못했다.
