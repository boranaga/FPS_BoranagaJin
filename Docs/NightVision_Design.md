# 야간 투시경 설계 (ANightVisionItem)

- 작성일: 2026-12-28 / 갱신: 2026-12-28 (구현 완료, 실제 화면과 테스트 결과 반영)
- 상태: **구현했다. 직접 플레이하며 하는 확인(PIE)과 투시경 메시 교체가 남았다.**
- 확인 방법: 빌드, 자동 테스트, 게임을 화면 없이 실행해 찍은 정지 화면. 소리는 들어 보지 못했다.
- 밝기, 시간, 크기 값은 설계의 시작 값 그대로다. `BP_NightVisionItem`에서 조정할 수 있다.
- 설계와 달라진 점은 10장에 모았다.

함께 볼 문서: [손전등](Flashlight_System.md), [인벤토리 분석](InventorySystem_Analysis.md), [발전기와 비상등](PowerGenerator_EmergencyLight.md), [설정 시스템](GameSettingsSystem_Design.md), [아이템 랜덤 생성](ItemSpawnSystem_Usage.md)

## 1. 요약

`AHeadgearItem`을 상속하는 `ANightVisionItem`을 만든다. 착용한 뒤 **B 키**로 켜면 화면이 녹색으로 밝아지고, 플레이어에게만 보이는 적외선 조명이 켜진다.

| | 손전등 | 야간 투시경 |
|---|---|---|
| 보이는 범위 | 좁은 원뿔 | 렌즈 안 전체 |
| 적에게 들키는가 | 들킨다 | 들키지 않는다 |
| 색 구분 | 된다 | 안 된다 (녹색 한 가지) |
| 밝은 곳 | 문제없다 | 밝은 부분이 번진다 (12장 참고) |
| 완충 사용 시간 | 약 100초 | 약 180초 |
| 차지하는 자리 | 손 | 헤드기어 슬롯 (방독면을 쓸 수 없다) |

![실제 게임 화면](Images/NightVision_Result.jpg)

게임을 실행해 찍은 화면이다. 마지막 그림만 `LV_1`이고 나머지는 `LV_Boranaga_5`에서 조명을 모두 끄고 찍었다.

### 사용 방법

1. 투시경을 줍는다. 헤드기어 슬롯이 비어 있으면 바로 착용된다.
2. **B 키**로 켜고 끈다. 키는 설정 → 키 설정에서 바꿀 수 있다.
3. 모양은 설정 → 게임플레이 → **야간 투시경 화면 모양**에서 고른다.
4. 배터리가 부족하면 인벤토리에서 투시경에 마우스를 올려 **Swap Battery**를 누른다.

레벨에 직접 놓으려면 `Content/BORANAGA/Items/ItemPickUp/BP_PickUp_NightVision`을 배치한다.

## 2. 결정한 사항

| | 항목 | 결정 (2026-12-28) |
|---|---|---|
| 1 | 어둠을 밝히는 방식 | 화면 밝기 증폭 + 켠 동안만 켜지는 적외선 조명 |
| 2 | 방독면과의 관계 | 헤드기어 슬롯 1칸 유지. 둘 중 하나만 착용한다 |
| 3 | 전원 | 손전등과 같은 배터리(`ABatteryItem`) |
| 4 | 적의 감지 | 적은 적외선을 보지 못한다 |
| 5 | 약점 | 밝은 빛에 하얗게 번지고, 섬광탄에 더 오래 눈이 먼다 |
| 6 | 화면 | 녹색 + 노이즈 + 가장자리 모양. **모양은 여러 개를 만들고 옵션으로 고른다** |

아래는 설계하면서 정한 것이다.

- 기본 모양은 레퍼런스 사진과 같은 **파노라마 3안**이다.
- 모양은 **설정 메뉴**에서 고른다. "아이템 기본"을 고르면 아이템 Blueprint에 지정한 모양을 쓴다.
- 착용만으로는 켜지지 않는다. 불러오기를 한 뒤에도 꺼진 상태로 시작한다.

## 3. 구현 전 코드에서 확인한 사실

설계를 정하는 데 영향을 준 것만 적는다. 구현하기 전의 상태다.

| 사실 | 설계에 주는 영향 |
|---|---|
| `HeadgearSlotCount`는 1이고, 착용·교체·버리기·저장이 모두 `AHeadgearItem` 기준으로 되어 있다 | 착용과 저장 코드는 고치지 않는다 |
| `bAutoEquipHeadgearOnPickup`의 기본값이 `true`다 | 슬롯이 비어 있으면 줍는 즉시 착용된다. 자동으로 켜면 배터리가 새므로 전원은 따로 둔다 |
| `AHeadgearItem::ResetEquipmentState()`는 `Unequip()`을 거치지 않고도 불린다 (풀 반환, 저장 복원) | `Unequip()`만으로는 부족하다. 전원 끄기를 다른 경로에도 넣는다 (4.3절) |
| `TryReplaceFlashlightBattery()`는 `ItemInventory`의 `AFlashlightItem`만 받는다 | 헤드기어 슬롯과 투시경도 받도록 넓힌다 (6.2절) |
| `NotifyItemDepletionChanged()`도 `ItemInventory`의 아이템만 알린다 | 착용 중에는 `OnHeadgearSlotChanged`로 알린다 |
| 적은 `UEnemyLightSourceSubsystem`에 등록된 조명만 본다 | 적외선 조명을 등록하지 않으면 적이 감지하지 못한다 |
| 후처리 볼륨은 CCTV의 `SceneCapture`에도 적용된다 (`StartFinalPostprocessSettings`) | 후처리 볼륨을 쓰면 CCTV 화면까지 녹색이 된다. `UCameraModifier`를 쓴다 (5.1절) |
| 섬광탄의 흰 화면(`StartCameraFade`)은 톤매퍼 단계에서 합쳐진다 | 그 뒤에 오는 투시경 재질이 흰 화면도 녹색으로 바꾸고 렌즈 밖은 검게 유지한다 |
| N과 M 키는 적 디버그 표시가 쓴다 | 기본 키를 B로 한다. B는 `IMC_Player`, `IMC_Weapons`, `IMC_UIManager`에 없다 |
| 프로젝트에서 이름으로 찾은 투시경 메시가 없다 | 픽업 메시와 아이콘을 준비해야 한다 (9장) |

## 4. 클래스 설계

### 4.1 구성

```text
AItem
 └ AHeadgearItem
     ├ AGasMaskItem
     └ ANightVisionItem              전원, 배터리, 적외선 조명
         ├ USpotLightComponent       IlluminatorLight (적외선 조명)
         └ UNightVisionCameraModifier 화면: 노출, 재질, 켜지고 꺼지는 전환
             └ FNightVisionViewExtension  적외선 조명을 플레이어 화면에만 보이게 함
```

아이템은 **상태**를, 카메라 모디파이어는 **화면**을 맡는다. 카메라의 `PostProcessSettings`를 직접 고치지 않으므로 끌 때 되돌릴 값이 없다.

### 4.2 `ANightVisionItem`

| 함수 | 하는 일 |
|---|---|
| `TogglePower()` | 켜고 끈다. 켤 때 착용하지 않았거나 배터리가 없으면 `false` |
| `IsPoweredOn()` | 켜져 있는가. 저장하지 않는다 |
| `GetBatteryPercent()`, `IsDepleted()`, `IsRunningLow()` | 잔량 |
| `NeedsBatteryReplacement()`, `ReplaceBatteryByCharge()` | `AItem`의 virtual을 재정의한다 (6.2절) |
| `GetFlashBlindDurationScale()` | 켜져 있으면 1.5, 아니면 1. `AHeadgearItem`의 virtual |
| `TurnOn()`, `TurnOff(bImmediate)` | 내부용. `TurnOff()`는 이미 꺼져 있어도 불러도 된다 |

| Blueprint에서 조정하는 값 | 기본값 |
|---|---|
| `ViewSettings` | 5장 |
| `MaxBatteryCharge`, `BatteryDrainAmount`, `BatteryDrainInterval`, `LowBatteryPercent` | 100, 1, 1.8초, 0.2 |
| `PoweredFlashBlindScale` | 1.5 |
| `IlluminatorLight` | 5.4절 |

소스 파일

| 파일 (`Items/`) | 내용 |
|---|---|
| `NightVisionItem` | 전원, 배터리, 적외선 조명 |
| `NightVisionCameraModifier` | 노출, 재질, 부족할 때의 깜빡임, 뷰 확장 |
| `NightVisionViewSettings` | 모양 열거형과 화면 값 |
| `NightVisionTests.cpp` | 11장의 테스트 |

`ItemName`은 새 값 `ItemName_NightVision`, `ItemID`는 `NightVision`이다. `EItemName`과 `ESoundID`는 **맨 끝에** 추가했다. 중간에 넣으면 저장된 에셋의 값이 밀릴 수 있다.

### 4.3 전원 상태

```text
        줍기 / 착용                     B 키, 배터리 있음
미착용 ────────────→ 착용, 꺼짐 ←──────────────────→ 착용, 켜짐
   ↑                     │                               │
   └── 벗기, 버리기, 교체 ┴───────────────────────────────┘
```

켜져 있을 때 아래 일이 생기면 꺼진다.

| 사건 | 처리하는 곳 | 화면 전환 |
|---|---|---|
| B 키 | `TogglePower()` | 0.2초 |
| 배터리 소진 | 배터리 타이머 | 0.2초 |
| 벗기, 방독면으로 교체, 버리기 | `Unequip()` | 즉시 |
| 풀로 반환 | `OnDeactivateToPool()` | 즉시 |
| 저장 복원 | `OnItemStateRestored()` | 즉시 |
| 액터 제거, 레벨 이동 | `EndPlay()` | 즉시 |
| 사망 | `UHealthComponent::OnDeath` | 0.2초 |

주의할 점:

- `OnDeactivateToPool()`의 부모 함수가 `Character`를 비운다. **부모를 부르기 전에** 꺼야 카메라 모디파이어를 찾을 수 있다.
- `Unequip()`은 다른 캐릭터가 부르면 아무것도 하지 않는다. 부모를 부른 뒤 `IsEquipped()`가 `false`일 때만 끈다.
- 헤드기어 교체에 실패하면 `RestorePreviousHeadgear()`가 다시 착용시킨다. 이때 투시경은 꺼진 상태로 돌아온다.

### 4.4 입력

1. `IA_NightVision`을 `IMC_Weapons`에 **B**로 연결했다. 키 설정 이름은 `NightVision`이다.
2. `UInventorySystemComponent`의 `NightVisionAction`을 `BindPlayerInput()`에서 연결한다. 값은 `BP_PlayerCharacter`에 지정했다. 비어 있으면 연결을 건너뛴다.
3. `GameKeyBindings::GetRows()`의 아이템 분류에 한 행이 있어 설정 메뉴에서 키를 바꿀 수 있다.

```cpp
void UInventorySystemComponent::HandleNightVisionAction()
{
    if (IsGameplayItemInputBlocked() || !IsHeadgearActuallyEquipped()) return;
    if (ANightVisionItem* NightVision = Cast<ANightVisionItem>(GetEquippedHeadgear())) NightVision->TogglePower();
}
```

손전등과 같은 입력 차단을 쓴다. 인벤토리를 열었거나, 쓰러졌거나, 사다리를 타는 동안에는 켜고 끌 수 없다. 이미 켜져 있으면 그대로 유지된다. 무기를 들고 있거나 재장전하는 중에는 조작할 수 있다.

## 5. 화면

### 5.1 렌더링 구조

`UNightVisionCameraModifier`를 `APlayerCameraManager::AddNewCameraModifier()`로 붙인다. 플레이어의 화면에만 적용되고, 켜지고 꺼지는 전환(`AlphaInTime`, `AlphaOutTime`)이 이미 들어 있다.

```text
씬 렌더링 (적외선 조명 포함)
 → 자동 노출     투시경용 범위로 제한
 → 블룸
 → 톤매퍼        섬광탄의 흰 화면과 페이드가 여기서 합쳐짐
 → M_NightVision 흑백 → 노이즈 → 녹색 → 렌즈 모양
 → HUD           영향을 받지 않음
```

**노출.** `ModifyPostProcess()`에서 아래 값을 덮어쓴다.

| 항목 | 시작 값 | 이유 |
|---|---|---|
| `AutoExposureMinBrightness` / `MaxBrightness` | -2 / 1 (EV100) | 범위를 좁게 묶는다. 밝은 곳에서도 눈이 적응하지 못해 하얗게 번진다 |
| `AutoExposureBias` | +1.5 | 밝기 증폭 |
| `AutoExposureSpeedUp` / `SpeedDown` | 6 / 3 | 켰을 때 빨리 자리 잡는다 |
| `BloomIntensity` | 1.5 | 광원 주변의 번짐 |

밝은 빛에 대한 약점은 이 노출 제한에서 저절로 나온다. 조명을 따로 검사하는 코드는 필요 없다.

**재질.** `M_NightVision`은 Post Process 재질이고 위치는 `Scene Color After Tonemapping`이다.

1. 화면의 밝기만 남긴다.
2. 노이즈를 더한다. 어두울수록 강하게 한다. 노이즈는 화면 픽셀이 아니라 화면 높이를 기준으로 만들어 해상도가 달라도 알갱이 크기가 같게 한다.
3. 밝기를 녹색으로 바꾼다.
4. 5.2절의 렌즈 모양을 곱한다. 렌즈 밖은 검은색이다.
5. `Power`(0~1)로 원래 화면과 섞는다. 부모 재질의 기본값은 0이다.

재질은 노출과 따로 `AddCachedPPBlend()`에 **가중치 1**로 넣고, 전환은 `Power`로 한다. 가중치를 1보다 작게 주면 엔진이 렌즈 크기 같은 파라미터까지 부모 재질의 기본값과 섞기 때문이다.

수식은 `Tools/NightVision/nightvision.hlsl`에 있고 재질의 Custom 노드 하나에 들어 있다. 픽셀 셰이더는 167 인스트럭션이다.

색은 레퍼런스 사진에서 잰 값을 바탕으로 정했다. 밝은 부분은 연두색을 거쳐 거의 흰색이 된다.

| 밝기 | 0 | 0.25 | 0.5 | 0.8 | 1 |
|---|---|---|---|---|---|
| RGB (sRGB) | 0, 8, 0 | 0, 95, 1 | 6, 145, 5 | 81, 206, 33 | 205, 255, 190 |

화면이 검게 페이드될 때 노이즈만 남지 않도록, 모디파이어가 검은 페이드의 `FadeAmount`를 읽어 노이즈를 줄인다.

### 5.2 렌즈 모양

![렌즈 모양 비교](Images/NightVision_ViewShapes.png)

위 그림은 아래 표의 값으로 계산한 모양 미리보기다. 게임 화면이 아니며, 색과 노이즈의 느낌은 실제와 다를 수 있다.

| 모양 | 원 개수 | 반지름 | 원 간격 | 보이는 면적 (16:9) | 보이는 면적 (21:9) |
|---|---|---|---|---|---|
| `FullScreen` 전체 화면 | - | - | - | 100% (모서리만 어두움) | 100% |
| `Monocular` 단안 | 1 | 0.47 | - | 39% | 30% |
| `Binocular` 쌍안 | 2 | 0.46 | 0.52 | 63% | 48% |
| **`Panoramic` 파노라마 3안 (기본)** | 3 | 0.46 | 0.72 | 83% | 79% |
| `Quad` 파노라마 4안 | 4 | 0.40 | 0.42 | 76% | 72% |
| `Goggles` 고글 | 둥근 사각형 | 모서리 0.24 | 반너비 0.84, 반높이 0.45 | 82% | 63% |
| `Custom` 직접 그린 마스크 | - | - | - | 텍스처에 따라 다름 | 텍스처에 따라 다름 |

크기 단위는 **화면 높이 = 1**이다. 화면 비율이 달라도 원이 찌그러지지 않는다.

레퍼런스는 가로세로비가 약 3:1이다. 원 3개를 16:9 화면에 모두 넣으면 위아래가 크게 비므로, 원을 화면 높이에 맞추고 **양쪽 원의 바깥을 화면 끝에서 자른다.** 원이 겹치는 곳의 뾰족한 모양은 그대로 남는다. 화면이 16:9보다 넓으면 간격도 그만큼 벌리되, 반지름의 1.8배를 넘지 않는다.

모든 모양에서 화면 중앙은 가려지지 않으므로 조준에는 영향이 없다.

모양은 텍스처가 아니라 재질 안의 수식으로 그린다. 해상도와 관계없이 선명하고, 새 모양을 값만으로 추가할 수 있다. 원과 둥근 사각형은 아래 하나로 처리한다.

```hlsl
// Custom 노드. 반환값: 1 = 보임, 0 = 렌즈 밖
float Aspect = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;
float2 P = (UV - 0.5) * float2(Aspect, 1.0);
float D;
if (Count > 0.5)        // 원
{
    float Step = Count > 2.5 ? min(Spacing * max(Aspect / 1.7778, 1.0), 1.8 * Radius) : Spacing;
    D = 1e5;
    for (int i = 0; i < (int)Count; ++i)
        D = min(D, length(P - float2((i - (Count - 1.0) * 0.5) * Step, 0.0)) - Radius);
}
else                    // 둥근 사각형
{
    float2 Q = abs(P) - HalfSize + Radius;
    D = length(max(Q, 0.0)) + min(max(Q.x, Q.y), 0.0) - Radius;
}
float Edge = 1.0 - smoothstep(-Softness, 0.0, D);              // 경계 (Softness 0.02)
float Shade = 1.0 - InnerShade * saturate((D + 0.1) / 0.1);    // 렌즈 안쪽 가장자리 (0.35)
return Edge * Shade;
```

`FullScreen`과 `Custom`은 이 함수를 쓰지 않는다. `FullScreen`은 모서리만 최대 45% 어둡게 하고, `Custom`은 마스크 텍스처를 읽는다.

### 5.3 모양을 고르는 방법

```cpp
UENUM(BlueprintType)
enum class ENightVisionViewShape : uint8
{
    ItemDefault,    // 설정 메뉴 전용: 아이템에 지정한 모양
    FullScreen, Monocular, Binocular, Panoramic, Quad, Goggles, Custom
};
```

| 단계 | 위치 | 용도 |
|---|---|---|
| 1 | 설정 메뉴 → 게임플레이 → **야간 투시경 화면 모양** | 플레이어의 선택. 기본값은 "아이템 기본" |
| 2 | `BP_NightVisionItem`의 `ViewSettings.DefaultShape` | 1에서 "아이템 기본"일 때 쓴다. 기본값은 `Panoramic` |

- 설정은 `UFPSGameUserSettings`의 `NightVisionViewShape`에 저장한다. 메뉴 행은 `SettingsMenuRows.cpp`에 있다.
- 메뉴에는 아이템 기본과 6개 모양을 보여 준다. `Custom`은 텍스처가 필요하므로 Blueprint에서만 고른다.
- 켜져 있는 동안 설정을 바꾸면 바로 바뀐다. 모디파이어가 매 프레임 현재 설정을 확인하고, 값이 달라졌을 때만 재질에 전달한다.
- 모양별 값은 `FNightVisionLensShape`(원 개수, 반지름, 간격, 반크기, 부드러움)를 모양별 `TMap`(`ViewSettings.LensShapes`)에 두어 Blueprint에서 조정한다. `Custom`을 골랐는데 `CustomMask`가 비어 있으면 파노라마 3안을 쓴다.
- 모양마다 보이는 범위가 다르므로 난이도에도 영향이 있다. 싱글 플레이이므로 플레이어의 취향에 맡긴다.

### 5.4 적외선 조명

켜져 있는 동안 `IlluminatorLight`를 플레이어 카메라에 붙인다. 빛이 전혀 없는 방에서도 앞이 보인다.

| 항목 | 시작 값 | 이유 |
|---|---|---|
| 위치 | 카메라와 같은 위치 | 카메라에 보이는 곳은 조명에서도 보이므로 그림자가 필요 없다 |
| 원뿔 각도 (안 / 밖) | 40° / 60° | 기본 시야각 90°를 덮는다 |
| Attenuation Radius | 2500 | 손전등(2000)보다 조금 멀리 보인다 |
| Cast Shadows | 끔 | 위의 이유. 비용도 줄어든다 |
| Inverse Squared Falloff | 끔 | 바로 앞의 팔과 무기가 하얗게 타지 않게 한다 |
| 전역 조명, 반사, 볼류메트릭 안개 | 모두 끔 | 그림자가 없는 빛이 벽 너머로 새는 것을 막는다 |
| Light Falloff Exponent | 2 | 거리에 따라 어두워지는 정도 |
| Specular Scale | 0.2 | 정면의 금속이 반사광으로 타지 않게 한다 |
| Intensity | 1 | 역제곱 감쇠를 끄면 단위가 없어 손전등 값과 비교할 수 없다. 노출이 -2~1로 묶여 있어 이 값으로 충분히 밝다 |

**CCTV에는 보이지 않게 한다.** 이 조명은 그림자가 없어서, 다른 위치의 CCTV로 보면 벽을 통과한 빛이 드러난다. UE 5.7의 뷰 라이팅 채널로 막는다.

1. 조명의 `ViewLightingChannels`를 채널 1만 켠다.
2. `FNightVisionViewExtension::SetupView()`에서 `bIsSceneCapture`가 아닌 화면의 `ViewLightingChannelMask`에 채널 1을 더한다.
3. CCTV는 기본값인 채널 0만 보므로 이 조명을 그리지 않는다.

플레이어 화면의 채널을 바꾸는 설정은 엔진에 없어서 뷰 확장이 필요하다.

**실제로 확인했다.** 플레이어의 눈 위치에 씬 캡처를 놓고 찍은 평균 밝기(0~255)다. 세 값은 같은 프레임에 같은 위치에서 쟀다.

| 레벨 | 투시경 조명 끔 | 켬 | 비교용: 조명을 일반 채널로 바꿈 |
|---|---|---|---|
| `LV_1` | 9.542 | 9.542 | 112.379 |
| `LV_Boranaga_5` | 2.028 | 2.028 | 111.820 |

## 6. 배터리

### 6.1 소모와 표시

켜져 있는 동안 1.8초마다 1씩 줄어 완충에서 약 **180초** 쓴다. 손전등(100초)보다 길게 잡은 것은 방독면과 손전등의 장점을 포기하고 쓰는 장비이기 때문이다.

손전등과 같은 규칙을 따른다.

- 끌 때 다음 감소까지 남은 시간을 기억한다. 짧게 껐다 켜기를 반복해도 켜져 있던 만큼 줄어든다.
- 20% 이하이면 `LowItemImage`(주황색), 소진되면 `DepletedItemImage`(빨간색) 아이콘을 쓴다.
- 상태가 바뀔 때만 UI에 알린다.

부족할 때는 4~8초마다 화면이 잠깐 어두워지고 노이즈가 늘어난다. 설정에서 **섬광 완화**(`bReduceFlashes`)를 켰으면 깜빡이지 않고 조금 어두운 상태를 유지한다.

### 6.2 배터리 교체

손전등의 **Swap Battery** 버튼을 함께 쓴다. 손전등 전용이던 곳을 다음과 같이 넓혔다.

| 파일 | 변경 |
|---|---|
| `Items/Item.h` | `virtual bool NeedsBatteryReplacement() const { return false; }`, `virtual bool ReplaceBatteryByCharge(float) { return false; }` 추가. `AFlashlightItem`의 같은 함수는 `override`가 됐다. `HasSpareBattery()`도 `AItem`으로 옮겼다 |
| `Items/InventorySystemComponent` | `TryReplaceFlashlightBattery()`가 `ItemInventory`와 `HeadgearInventory`를 모두 받고, 형변환 대신 위의 함수를 쓴다 |
| 같은 파일 | `NotifyItemDepletionChanged()`가 착용한 헤드기어면 `OnHeadgearSlotChanged`를 보낸다 |
| `UI/InventorySlotWidget` | `RefreshToolActions()`가 `AFlashlightItem` 대신 `AItem`의 `NeedsBatteryReplacement()`와 `HasSpareBattery()`를 확인한다 |
| `PlayerUISubsystem` | 헤드기어 인벤토리 위젯의 `OnReplaceBatteryRequestedDelegate`를 `RequestReplaceBattery()`에 연결했다 |

착용한 상태와 가방에 있는 상태 모두 교체할 수 있다. 켜진 채로 교체하면 켜진 상태가 이어지고, 소진되어 꺼졌으면 B 키로 다시 켠다.

## 7. 다른 시스템과의 관계

| 시스템 | 동작 |
|---|---|
| 방독면 | 함께 쓸 수 없다. 가스가 찬 어두운 방에서는 방독면 + 손전등, 투시경 + 가스 피해 중에서 골라야 한다 |
| 적 AI | 투시경은 조명 목록에 등록하지 않는다. 적 코드는 바꾸지 않는다. 플레이어의 모습과 소리는 평소대로 감지된다 |
| 손전등, 무기 조명 | 함께 켤 수 있다. 비춘 곳은 하얗게 번지고 적에게도 들킨다 |
| 섬광탄 | `ACharacterPlayer::ApplyFlashBlind()`에서 지속 시간에 `GetFlashBlindDurationScale()`을 곱한다. 기본은 `AHeadgearItem`의 1이고, 켜진 투시경만 1.5다. 최대 4초가 6초가 된다. 적이 맞는 시간은 그대로다 |
| 비상등, 사이렌 | 정전되면 비상등 근처는 번지고 먼 곳은 잘 보인다. 색을 구분할 수 없어 빨간 경고등도 녹색으로 보인다 |
| 가스, 연막 | 투시경으로도 뚫어 볼 수 없다. 따로 처리하지 않는다 |
| CCTV | CCTV가 찍는 화면은 바뀌지 않는다. 투시경을 켠 채 모니터를 보면 모니터도 녹색으로 보인다 |
| 숨소리 | 방독면인지만 확인하므로 투시경은 영향을 주지 않는다 |
| 조준(ADS), HUD | 조준점과 HUD는 투시경 효과 위에 그대로 그려진다 |
| 저장 | `CurrentBatteryCharge`만 저장한다. 필드 추가뿐이므로 저장 버전(5)은 그대로다 |

## 8. 아이템 획득

- `AHeadgearItem` 분류(비율 5%)에 들어간다. 전에는 이 분류의 랜덤 후보가 방독면뿐이었으므로 **방독면이 그만큼 덜 나온다.**
- 희귀도가 `Uncommon`(가중치 40)이므로 헤드기어가 나올 때 방독면 71%, 투시경 29%다. 방독면이 줄어드는 것이 싫으면 `DA_ItemSpawnConfig_Default`의 헤드기어 비율을 7%로 올린다. 지금은 5% 그대로다. 비율은 상대값이므로 다른 분류가 조금씩 줄어든다.
- 헤드기어 슬롯이 차 있으면 가방에 들어간다. 가방도 차 있으면 줍지 못한다. 기존 규칙 그대로다.

## 9. 에셋

`Content/BORANAGA/` 아래에 있다.

| 에셋 | 내용 |
|---|---|
| `Items/BP_NightVisionItem`, `Items/ItemPickUp/BP_PickUp_NightVision` | 아이템과 픽업 |
| `Items/NightVision/M_NightVision` | 5.1절의 재질 |
| `Items/NightVision/SM_NightVision`, `M_NightVision_Body` / `_Rubber` / `_Lens` | **임시 메시.** 스크립트로 만든 3안 투시경. 렌즈가 +X를 향하고 폭은 약 22cm |
| `UI/NightVisionIMG`, `LowNightVisionIMG`, `DepletedNightVisionIMG` | 아이콘 (기본, 부족, 소진). 임시 메시를 그린 그림 |
| `Sound/Item/SW_NightVision_On`, `_Off`, `_Empty` | **합성한 임시 소리.** `GameSoundDataAsset`에 볼륨 0.6으로 등록. 적은 듣지 못한다 |
| `Input/IA_NightVision` | 4.4절 |

기존 에셋에서 바뀐 것: `IMC_Weapons`(B 키), `BP_PlayerCharacter`(`NightVisionAction`), `DT_Item`(`NightVision` 행), `GameSoundDataAsset`(소리 3개), `DA_ItemSpawnConfig_Default`(랜덤 후보).

메시를 구하면 `BP_PickUp_NightVision`의 `IntactMesh`만 바꾸면 된다. 아이콘과 소리는 `DT_Item`과 `GameSoundDataAsset`에서 바꾼다.

`BP_NightVisionItem`의 `HeadgearMesh`는 비워 두었다. 1인칭 카메라 바로 앞에 있어 화면을 가릴 수 있기 때문이다.

에셋을 만든 스크립트는 `Tools/NightVision/`에 있다. 재질의 수식을 고쳤으면 `create_nightvision_assets.py`를 다시 실행한다. 실행 방법은 파일 첫머리에 있고, 에디터를 닫고 실행해야 한다.

## 10. 설계와 달라진 점

| 설계 | 구현 | 이유 |
|---|---|---|
| `SetPowered(bOn, bImmediate)` | `TurnOn()`과 `TurnOff(bImmediate)` | 켤 때와 끌 때 하는 일이 다르다 |
| `Equip()` 재정의 | 하지 않음 | 착용만으로는 켜지지 않으므로 할 일이 없다 |
| `OnActivateFromPool()`은 없었음 | 재정의해 배터리를 채운다 | 풀에서 다시 쓰는 아이템에 이전 잔량이 남는다. 버린 투시경의 잔량은 그 뒤에 복원된다 |
| 렌즈 모양을 배열로 | `TMap` | 모양 이름으로 바로 찾는다 |
| 배터리 교체 후 두 인벤토리의 UI를 갱신 | 교체한 아이템이 있는 쪽만 알린다 | 배터리를 쓰면 가방은 이미 갱신된다 |

## 11. 테스트

### 11.1 자동 테스트

`FPS.NightVision.*` 9개가 모두 통과했다.

| 테스트 | 확인하는 것 |
|---|---|
| `PowerNeedsEquipAndBattery` | 착용하지 않았거나 배터리가 없으면 켜지지 않는다 |
| `PowerOffOnEveryExit` | 4.3절 표의 모든 경우에 전원, 조명, 화면 효과가 꺼진다 |
| `SwapWithGasMask` | 방독면으로 바꾸면 꺼지고, 교체에 실패하면 꺼진 채로 되돌아온다 |
| `BatteryDrain` | 짧게 껐다 켜도 켜져 있던 만큼 줄어든다 |
| `BatteryReplacement` | 헤드기어 슬롯과 가방에서 배터리를 하나만 소모한다. 손전등의 기존 테스트도 통과한다 |
| `BatterySurvivesSave` | 잔량은 복원되고 전원은 꺼져 있다 |
| `NotSeenByEnemies` | 켜도 `UEnemyLightSourceSubsystem`의 목록이 늘지 않는다 |
| `FlashBlindScale` | 켜져 있을 때만 1.5배다 |
| `ShapeOption` | 설정이 "아이템 기본"이면 Blueprint의 모양을, 아니면 설정의 모양을 쓴다 |

`FPS.NightVisionRuntime.Look`은 실제 화면이 필요하다. B 키로 켜고 끄기, 모양 6개 바꾸기, 5.4절의 CCTV 측정을 하고 정지 화면을 남긴다. `LV_1`과 `LV_Boranaga_5`에서 통과했다. 21:9(2560×1080)에서는 파노라마 3안과 4안의 원이 찌그러지지 않고 간격이 벌어지는 것을 화면으로 확인했다.

```text
UnrealEditor-Cmd <프로젝트> /Game/LevelS/Boranaga/LV_Boranaga_5 -game -RenderOffscreen -ExecCmds="Automation RunTests FPS.NightVisionRuntime; Quit" -NightVisionShots=<폴더>
```

나머지 `FPS.*` 에디터 테스트도 실행했다. `FPS.Audio.UI.Assets` 하나만 실패한다. `UI_Open`, `UI_Close`, `UI_Hover`의 소리가 `GameSoundDataAsset`에 지정되어 있지 않아서이며, 이번 작업 전의 에셋도 같은 상태다.

### 11.2 PIE에서 사람이 볼 것

- 비상등만 켜진 방, 아주 밝은 방에서의 밝기
- 켜고 끌 때의 전환, 배터리가 부족할 때의 깜빡임
- 인벤토리의 헤드기어 슬롯에서 Swap Battery 버튼과 아이콘
- 소리 3개의 크기와 느낌
- 노이즈가 눈에 피로하지 않은지
- 파노라마의 검은 부분이 플레이에 답답하지 않은지
- 180초가 적당한지

## 12. 위험과 한계

- **밝은 곳에서의 약점이 생각보다 약하다.** 불을 켠 `LV_1`에서는 가까운 벽이 연두색으로 밝아질 뿐 하얗게 타지 않았다. 약점을 키우려면 `ViewSettings`의 `MaxExposure`를 낮춘다 (1 → 0이면 밝은 곳이 두 배 밝아진다).
- 손전등이나 무기 조명을 함께 켠 화면과, 섬광탄을 맞은 화면은 찍어 보지 않았다.
- 성능은 측정하지 않았다. 추가되는 것은 그림자 없는 조명 1개와 화면 전체 재질 1개다.
- 색 값은 일반 모니터(SDR) 기준이다. HDR 출력은 고려하지 않았다.
