# 플레이어 설정(옵션) 시스템 설계

> 상태: **구현 완료(P0 전체, P1 일부), 직접 플레이 확인 전.** 설계 2026-12-13, 구현 2026-12-19.
> 실제 구현이 설계와 다른 점, 테스트 결과, 남은 일은 [13절](#13-구현-결과-2026-12-19)에 있다. 1절은 구현 전 상태를 분석한 기록이다.
> 대상: UE 5.7 C++ / `FPS_BoranagaJin` 모듈, Windows PC(키보드·마우스), 싱글플레이 기준
> 범위: 게임 플레이어가 메인 메뉴와 일시정지 메뉴에서 바꾸는 설정. 개발자용 튜닝 값(DataTable, DataAsset)은 다루지 않는다.

## 0. 요약

- 설정 화면은 **화면 / 그래픽 / 조작 / 키 설정 / 오디오 / 게임플레이·HUD / 접근성** 7개 탭으로 구성한다.
- 저장은 엔진 표준을 따른다. 일반 설정은 `UGameUserSettings` 파생 클래스(ini), 키 설정은 Enhanced Input User Settings가 맡는다. **진행 세이브(`USaveGameSubsystem`)와는 분리한다.**
- 적용은 새 `UGameSettingsSubsystem` 한 곳에서 하고, 카메라·무기·오디오·UI는 그 값을 읽거나 변경 알림을 받는다.
- 이 게임에서 특히 중요한 항목은 **밝기 보정, ADS 감도, 카메라 흔들림/보빙 강도, 앉기·조준 토글, 몬스터 소리 볼륨, 섬광 완화**다. 어두운 환경, 빛을 감지하는 적, 1인칭 카메라 연출이 많기 때문이다.
- 첫 구현(P0)은 해상도·화면 모드·품질·밝기·감도·FOV·볼륨·키 설정까지다(10절).

---

## 1. 현재 프로젝트 분석

### 1.1 이미 있는 것

| 항목 | 현재 상태 | 설계에 주는 의미 |
| --- | --- | --- |
| 마우스 감도 | `UCustomGameInstance::MouseSensitivity`(C++ 기본 0.7)를 `ACharacterPlayer::HandleLookInput`이 곱한다 | 값은 쓰이고 있으나 바꾸는 UI가 없다 |
| 설정 저장 | `SaveSettings()` / `LoadSettings()`의 본문이 전부 주석이다 | 현재 저장되는 설정은 없다. 새 시스템으로 대체한다 |
| 옵션 버튼 | `UMainMenuWidget`, `UPauseMenuWidget`에 `Button_Option`이 있고 `UPlayerUISubsystem::HandleOptionRequested` / `HandlePauseMenuOptionRequested`까지 연결되어 있다 | 두 함수는 소리만 낸다. 여기에 설정 화면을 연결한다 |
| ADS 홀드/토글 | `FWeaponAdsSettings::bHoldToAim`(무기별), 토글 경로 `ZoomToggle` 구현됨 | 플레이어 설정이 무기별 값을 덮어쓰게 하면 된다 |
| 카메라 흔들림 | 시작 지점이 `UPlayerCameraComponent`의 `RequestCameraShake`와 `ChangeCameraLoopShake` 두 곳이다 | 강도 옵션을 두 곳에만 적용하면 된다 |
| 보빙 | `UpdateLocomotionBob`이 `LocomotionBobOffset`을 만들고 카메라와 손이 함께 읽는다 | 원본 값에 배율을 곱하면 카메라와 무기가 어긋나지 않는다 |
| 사운드 | `UGameAudioSubsystem`(ESoundID)이 있지만 무기·투사체·파괴 오브젝트·사이렌·플레이어 이동음은 직접 재생한다 | 서브시스템에서 볼륨을 곱하는 방식은 일부 소리를 놓친다. SoundClass가 필요하다 |

### 1.2 설계 전에 알아야 할 문제점

1. **ADS 감도 보정이 없다.** 기본 FOV 90에서 ADS FOV 60으로 확대돼도 마우스 이동당 회전 각도는 같다. 화면 중앙 기준으로 `tan(45°)/tan(30°) ≈ 1.73배` 빠르게 느껴진다.
   - `DefaultInput.ini`의 `bEnableFOVScaling`, `bEnableMouseSmoothing`은 켜져 있지만 구형 입력 경로(`KeyState->Value`)에만 적용된다. Enhanced Input은 `RawValue`를 읽으므로 **이 프로젝트의 시점 입력에는 효과가 없다**(UE 5.7 엔진 소스 확인). 두 값에 의존하지 않고 직접 구현한다.
2. **FOV가 매 프레임 덮어써진다.** `InterpCameraData`가 이동 상태별 `TargetFOV`로 보간하므로 카메라에 FOV를 한 번 설정하는 방식은 통하지 않는다.
3. **반동 회복이 원시 시점 입력을 쓴다.** `AWeapon::RecoverRecoil`은 `GetPlayerLookInputVector()`의 부호와 크기를 사용한다. Y축 반전을 추가하면서 이 값을 그대로 두면 반동 보정 방향이 반대로 판정된다.
4. **사격 키 하나에 액션이 여러 개 연결되어 있다.** `IMC_Weapons`에는 `IA_LeftSingleShot`, `IA_LeftBurstShot`, `IA_LeftFullAutoShot`, `IA_LeftCharge`, `IA_LeftHold` 등이 따로 있다. 플레이어에게는 "사격" 한 줄로 보여야 한다.
5. **일시정지 메뉴가 게임을 멈추지 않는다.** `OpenPauseMenu`의 `SetGamePaused`가 주석이고, `UGameFlowSubsystem::PauseGame`은 호출하는 곳이 없다. 설정을 바꾸는 동안 공격받을 수 있다(11절 D1).
6. **낮은 그래픽 품질이 게임플레이 정보를 바꾼다.** 엔진 기본 스케일러빌리티에서 GI 품질 0~1은 Lumen GI를 끄고, 그림자 품질 0~1은 Volumetric Fog를 끈다. 이 프로젝트는 정적 라이팅을 끈 상태(`r.AllowStaticLighting=False`)라 화면 밝기와 손전등 빛줄기가 크게 달라질 수 있다. 반면 적의 빛 감지(`TryObserveSpotLight`)는 그대로 동작한다.
7. **하드코딩된 키가 있다.** `UPlayerCharacterAnimInstance::NativeUpdateAnimation`은 `O` 키 디버그 로그를 빌드 구분 없이 검사한다. 키 설정 도입 전에 제거하거나 에디터 전용으로 감싼다. `ExitDoorWidget`의 `Escape`는 UI 닫기 고정 키이므로 유지해도 된다.

> 한계: 블루프린트, DataTable, IMC는 바이너리라 문자열 수준으로만 확인했다. `BP_CustomGameInstance`의 실제 감도, `TargetFOV` 행 값, 각 사운드의 SoundClass 지정 여부는 에디터에서 확인해야 한다.

---

## 2. 우선순위 기준

| 등급 | 의미 |
| --- | --- |
| **P0** | 상용 PC FPS에서 없으면 바로 불편한 항목. 첫 구현 대상 |
| **P1** | 이 게임의 특성상 필요하거나 출시 전에 갖춰야 할 항목 |
| **P2** | 관련 콘텐츠나 시스템이 생긴 뒤 추가할 항목 |

"근거" 열의 **공통**은 일반 상용 게임의 필수 항목, **게임**은 이 프로젝트의 기능 때문에 필요한 항목이다. 범위와 기본값은 제안이며 플레이 테스트로 조정한다.

---

## 3. 설정 항목

### 3.1 화면

| 옵션 | 값 / 기본값 | 등급 | 근거 | 적용 방법 |
| --- | --- | --- | --- | --- |
| 화면 모드 | 전체 화면 / 테두리 없는 창 / 창 모드. 기본: 테두리 없는 창 | P0 | 공통 | `SetFullscreenMode` |
| 해상도 | 모니터 지원 목록. 기본: 데스크톱 해상도 | P0 | 공통 | `SetScreenResolution` |
| 수직 동기화 | 끔 / 켬. 기본: 끔 | P0 | 공통 | `SetVSyncEnabled` |
| 프레임 제한 | 30 / 60 / 120 / 144 / 165 / 240 / 무제한. 기본: 120 | P0 | 공통 | `SetFrameRateLimit`(0 = 무제한) |
| 밝기(감마) | 1.8~2.8, 기본 2.2. 보정 화면 제공 | P0 | 공통, 게임 | `GEngine->DisplayGamma` |
| 시야각(FOV) | 75~110, 기본 90 | P0 | 공통 | 5.2절 |
| 메뉴 프레임 제한 | 켬(60) / 끔. 기본: 켬 | P1 | 공통 | 메뉴에서만 낮은 제한 적용 |
| 비활성 창 프레임 제한 | 켬(30) / 끔. 기본: 켬 | P2 | 공통 | 앱 포커스 변경 시 적용 |
| HDR | 끔 / 켬, 최대 밝기 | P2 | 공통 | `SupportsHDRDisplayOutput`, `EnableHDRDisplayOutput` |

- **테두리 없는 창에서는 해상도 항목을 비활성화**하고 데스크톱 해상도를 표시한다. 성능 조절은 렌더 해상도로 안내한다.
- 화면 모드나 해상도를 바꾸면 **15초 확인 창**을 띄운다. 확인하면 `ConfirmVideoMode`, 시간 초과나 취소면 `RevertVideoMode` 후 다시 적용한다. 타이머는 게임이 일시정지돼도 흐르도록 실제 시간(`FPlatformTime::Seconds`)을 쓴다.
- 밝기 보정은 "왼쪽 문양은 보이지 않고, 가운데 문양은 겨우 보이게" 조정하는 화면으로 제공하고 첫 실행 때 한 번 보여 준다.
- **밝기 옵션으로 광원 `Intensity`를 바꾸면 안 된다.** 적 AI가 `Light->Intensity`로 빛을 감지하므로 난이도가 달라진다. 감마는 화면 출력에만 영향을 준다.

### 3.2 그래픽

| 옵션 | 값 / 기본값 | 등급 | 근거 | 적용 방법 |
| --- | --- | --- | --- | --- |
| 전체 품질 | 낮음 / 중간 / 높음 / 최상 / 사용자 지정. 기본: 하드웨어 자동 감지 | P0 | 공통 | `SetOverallScalabilityLevel` 0~3 |
| 자동 감지 | 버튼 | P0 | 공통 | `RunHardwareBenchmark`, `ApplyHardwareBenchmarkResults` |
| 렌더 해상도 | 50~100% | P0 | 공통 | `SetResolutionScaleValueEx` |
| 그림자 | 4단계 | P0 | 공통 | `SetShadowQuality` |
| 전역 조명(GI) | 4단계 | P0 | 공통, 게임 | `SetGlobalIlluminationQuality` |
| 반사 | 4단계 | P0 | 공통 | `SetReflectionQuality` |
| 텍스처 | 4단계 | P0 | 공통 | `SetTextureQuality` |
| 효과 | 4단계 | P0 | 공통 | `SetVisualEffectQuality` |
| 후처리 | 4단계 | P0 | 공통 | `SetPostProcessingQuality` |
| 안티앨리어싱 | 4단계 | P0 | 공통 | `SetAntiAliasingQuality` |
| 시야 거리, 셰이딩 | 각 4단계 | P1 | 공통 | `SetViewDistanceQuality`, `SetShadingQuality` |
| 모션 블러 | 끔 / 켬. 기본: 끔 | P0 | 공통, 게임 | `r.MotionBlurQuality` |
| 피사계 심도 | 끔 / 켬. 기본: 켬 | P1 | 게임 | `r.DepthOfFieldQuality` |
| 볼류메트릭 안개 | 끔 / 켬. 기본: 켬 | P1 | 게임 | `r.VolumetricFog`, 아래 설명 참고 |
| 하드웨어 레이 트레이싱 | 끔 / 켬 | P2 | 게임 | 지원 확인과 재시작 필요 |
| NVIDIA Reflex | 끔 / 켬 / 켬+부스트 | P2 | 공통 | 엔진 포함 Reflex 플러그인(기본 비활성) |
| DLSS / FSR / XeSS | 업스케일러 선택 | P2 | 공통 | 외부 플러그인 도입 후. 현재 미설치 |

- **품질 단계 재정의가 필요하다.** `Config/DefaultScalability.ini`를 추가해 낮은 단계에서도 게임플레이 정보를 유지한다.
  - 그림자 0~1단계: 저비용 설정으로 `r.VolumetricFog=1`을 유지할 수 있는지 측정한다. 손전등 빛줄기는 적에게 들키는 단서다.
  - GI 0~1단계: Lumen이 꺼졌을 때 맵이 검게 변하거나 지나치게 밝아지지 않는지 `LV_1`, `LV_Boranaga_4`에서 비교한다. 문제가 있으면 1단계까지는 저비용 Lumen을 유지한다.
- **CVar 우선순위:** 개별 토글은 `ECVF_SetByGameSetting`으로 설정한다. 스케일러빌리티보다 우선하므로 전체 품질을 바꿔도 유지된다. 대신 토글이 "켬"일 때 어떤 값으로 되돌릴지는 현재 품질 단계에서 다시 계산해야 한다.
- `DefaultEngine.ini`의 `RendererSettings`에 있는 값(`r.DynamicGlobalIlluminationMethod`, `r.ReflectionMethod`, `r.Shadow.Virtual.Enable`, `r.RayTracing`)은 ProjectSetting 우선순위라 **GameSetting으로 바꿀 수 없다.** Virtual Shadow Map 전환 같은 옵션은 이 시스템에서 제공하지 않는다.
- 식생(Foliage) 품질은 실내 위주인 맵에서는 효과가 작으므로 전체 품질에만 포함하고 따로 노출하지 않는다.

### 3.3 조작

| 옵션 | 값 / 기본값 | 등급 | 근거 | 적용 방법 |
| --- | --- | --- | --- | --- |
| 마우스 감도 | 0.10~5.00, 기본 1.00(현재 0.7과 동일한 속도) | P0 | 공통 | 5.1절 |
| ADS 감도 배율 | 0.10~2.00, 기본 1.00 | P0 | 공통, 게임 | 기계식 조준과 레드도트. 5.1절 |
| 2배율 / 4배율 / 8배율 조준경 감도 배율 | 각각 0.10~2.00, 기본 1.00 | 2026-12-30 추가 | 게임 | 5.1절 |
| ADS 감도 FOV 보정 | 끔 / 켬. 기본: 켬 | P1 | 게임 | 5.1절 |
| 모니터 조작 감도 배율 | 0.05~2.00, 기본 0.50 | 2026-12-27 추가 | 게임 | 모니터 포커싱 중 마우스 감도에 곱한다. [CCTVSystem.md](CCTVSystem.md#조작-감도) |
| Y축 반전 | 끔 / 켬. 기본: 끔 | P0 | 공통 | 5.1절 |
| X/Y 감도 분리 | Y 배율 0.50~2.00, 기본 1.00 | P1 | 공통 | 5.1절 |
| 조준 방식 | 누르고 있기 / 토글. 기본: 누르고 있기 | P0 | 공통 | 5.3절 |
| 앉기 방식 | 누르고 있기 / 토글. 기본: 누르고 있기 | P0 | 공통 | 5.3절 |
| 달리기 방식 | 누르고 있기 / 토글. 기본: 누르고 있기 | P1 | 공통 | 5.3절 |
| 기울이기 방식 | 누르고 있기 / 토글. 기본: 누르고 있기 | P1 | 게임 | 5.3절 |
| 투척 무기 휠 선택 방식 | 마우스 방향 / 커서 위치. 기본: 마우스 방향 | 2026-12-31 추가 | 게임 | [ThrowableWeaponWheel.md](ThrowableWeaponWheel.md) |

- 감도는 슬라이더와 **숫자 직접 입력**을 함께 제공한다.
- 마우스 스무딩은 현재 적용되지 않으므로 옵션도 만들지 않는다.
- 게임패드는 일부 매핑만 있어 정식 지원으로 보지 않는다. 지원을 결정하면 스틱 감도, 데드존, 진동, 조준 보조를 P2로 추가한다.

### 3.4 키 설정

| 분류 | 재설정 대상 |
| --- | --- |
| 이동 | 전·후·좌·우, 점프, 달리기(Shift), 앉기, 왼쪽/오른쪽 기울이기 |
| 전투 | 사격, 조준(보조 사격), 재장전, 발사 모드 전환, 스킬 |
| 아이템 | 슬롯 1~5, 다음/이전 무기, 상호작용, 손전등/보조 동작(`IA_PlayerF`), 투척 무기 인벤토리(`IA_PlayerV`) |
| UI | 인벤토리(`IA_PlayerTab`) |
| 고정 | 시점 이동, 일시정지(Esc), UI 클릭·드래그(왼쪽 버튼) |

- 액션마다 기본 키와 보조 키 2칸을 제공한다(P0는 기본 키, 보조 키는 P1).
- 키가 겹치면 "이미 [재장전]에 사용 중"이라고 알리고 **교체 / 취소**를 고르게 한다. 조용히 덮어쓰지 않는다.
- 키 입력 대기 중 Esc는 취소로 쓴다. 전체 초기화와 항목별 초기화를 모두 둔다.
- 상호작용 안내나 튜토리얼에 키를 표시할 때는 고정 이미지 대신 현재 키를 조회한다. `WBP_Interaction`이 키를 어떻게 표시하는지는 에디터에서 확인한다.

### 3.5 오디오

| 옵션 | 값 / 기본값 | 등급 | 대상 |
| --- | --- | --- | --- |
| 전체 음량 | 0~100, 기본 100 | P0 | `SC_Master` |
| 효과음 | 0~100, 기본 100 | P0 | 무기, 폭발, 발소리, 문, 아이템 |
| 몬스터 | 0~100, 기본 100 | P1 | `UEnemyAudioComponent` 계열(울음, 호흡, 발소리) |
| 환경음 | 0~100, 기본 100 | P1 | 사이렌, 가스, 화재, 발전기 |
| UI | 0~100, 기본 100 | P1 | `UI_*` |
| 음악 | 0~100, 기본 80 | P0 | `BGM_*`. `PlayBGM`은 있지만 아직 호출하는 곳이 없다 |
| 비활성 창에서 음소거 | 끔 / 켬. 기본: 켬 | P1 | `FApp::SetUnfocusedVolumeMultiplier` |
| 다이내믹 레인지 | 넓음 / 야간(좁음). 기본: 넓음 | P2 | 마스터 서브믹스 컴프레서 |
| 출력 장치 | 시스템 기본 / 장치 목록 | P2 | Audio Mixer 장치 전환 |

- 몬스터 소리는 적의 위치와 상태를 알리는 핵심 정보다. 효과음과 분리하되, 낮추면 불리해질 수 있다는 설명을 붙인다.
- 볼륨 설정은 플레이어가 듣는 소리만 바꾼다. 적이 듣는 소음(`UEnemyCombatNoiseSubsystem` 등)은 별도 시스템이므로 **연결하지 않는다.**

### 3.6 게임플레이·HUD

| 옵션 | 값 / 기본값 | 등급 | 근거 | 대상 |
| --- | --- | --- | --- | --- |
| 조준점 표시 | 끔 / 켬. 기본: 켬 | P1 | 공통 | `EUIType::WeaponAim` |
| 조준점 색상 | 흰색 / 초록 / 노랑 / 하늘 / 자홍 | P1 | 공통 | `WBP_Aim_*` |
| 조준점 크기, 불투명도 | 50~200%, 20~100% | P2 | 공통 | `WBP_Aim_*` |
| HUD 크기 | 80~150%, 기본 100% | P1 | 공통 | HUD 위젯 배율 |
| HUD 불투명도 | 20~100%, 기본 100% | P2 | 공통 | 체력, 스태미나, 탄약, 퀵슬롯 |
| 상호작용 안내 | 끔 / 켬. 기본: 켬 | P2 | 게임 | `EUIType::Interaction` |
| 언어 | 한국어 / 영어 | P2 | 공통 | 현지화 작업 후 |

- 언어 옵션은 현지화 데이터가 먼저 필요하다. 현재 `Content/Localization`이 없고 `QuickSlotWidget`, `GameResultEntryWidget` 등이 `FText::FromString`으로 영문을 고정해 쓴다. 새 설정 UI 문구는 처음부터 `LOCTEXT` 또는 String Table로 만든다.
- 난이도는 저장 슬롯마다 달라야 하므로 이 시스템이 아니라 새 게임 시작 옵션과 진행 세이브에 둔다.

### 3.7 접근성

| 옵션 | 값 / 기본값 | 등급 | 근거 | 적용 방법 |
| --- | --- | --- | --- | --- |
| 카메라 흔들림 | 0~100%, 기본 100% | P0 | 게임 | 5.4절 |
| 화면 보빙 | 0~100%, 기본 100% | P0 | 게임 | 5.4절 |
| 섬광 완화 | 끔 / 켬. 기본: 끔 | P1 | 게임 | 5.5절 |
| 방독면 김 서림 | 끔 / 약하게 / 보통. 기본: 보통 | P1 | 게임 | `GasMaskFogScale`, [GasMask_Design.md](GasMask_Design.md) 4.3절 |
| 색각 보정 | 끔 / 적색약 / 녹색약 / 청색약, 강도 0~100% | P1 | 공통 | `UWidgetBlueprintLibrary::SetColorVisionDeficiencyType` |
| 몬스터·중요 소리 자막 | 끔 / 켬, 방향 표시 | P2 | 게임 | `UEnemyAudioComponent`, 사이렌 이벤트 |
| 자막 크기·배경 | 작게 / 보통 / 크게, 배경 불투명도 | P2 | 공통 | 위 자막 UI |
| UI 글자 크기 | 100~150% | P2 | 공통 | 공용 텍스트 스타일 |

- 카메라 흔들림·보빙 조절, FOV 조절, 음량 분리는 Xbox 접근성 가이드라인과 Game Accessibility Guidelines가 권장하는 항목이다(12절).
- 색각 보정 함수는 UI(Slate) 쪽 기능이므로 3D 화면까지 적용되는지 시험한다. 적용되지 않으면 후처리 머티리얼로 대체한다. 색만으로 상태를 구분하는 UI는 아이콘이나 글자를 함께 쓴다.

---

## 4. 구조

```
USettingsMenuWidget (C++로 화면 구성, WBP 없음)
   │ 값 조회 / 변경 / 적용 / 취소 / 초기화
   ▼
UGameSettingsSubsystem (UGameInstanceSubsystem)
   ├─ UFPSGameUserSettings (UGameUserSettings 파생)   → GameUserSettings.ini
   ├─ UEnhancedInputUserSettings                     → 엔진 전용 키 설정 세이브
   ├─ 즉시 적용: 감마, CVar, SoundMix, 색각 보정
   └─ 각 시스템이 사용할 때 현재 값을 읽음 (변경 알림은 OnSettingsChanged)
         ├─ ACharacterPlayer        감도, 반전, 토글
         ├─ UPlayerCameraComponent  FOV, 흔들림, 보빙
         ├─ AWeapon                 조준 방식
         └─ UPlayerUISubsystem      HUD, 조준점
```

### 4.1 클래스별 책임

| 클래스 | 책임 |
| --- | --- |
| `UFPSGameUserSettings` | 값 보관, 기본값, 범위 검사, ini 저장. 해상도·품질은 부모 기능을 그대로 쓴다 |
| `UGameSettingsSubsystem` | 시작 시 로드·적용, 미리보기와 취소, 변경 알림, 사운드·입력 시스템 연결 |
| `USettingsMenuWidget` | 탭 구성, 적용·취소·초기화 버튼, 미저장 변경 확인 |
| `USettingsEntryWidget` 파생 | 슬라이더, 선택, 토글, 키 입력의 공용 행 위젯 |

### 4.2 데이터

```cpp
UCLASS(Config = GameUserSettings)
class UFPSGameUserSettings : public UGameUserSettings
{
    GENERATED_BODY()
public:
    virtual void SetToDefaults() override;
    virtual void ValidateSettings() override;       // 범위 보정, 버전 이전
    virtual void ApplyNonResolutionSettings() override; // 감마, 모션 블러 등

protected:
    UPROPERTY(Config) int32 FPSSettingsVersion = 1;

    // 화면
    UPROPERTY(Config) float DisplayGamma = 2.2f;
    UPROPERTY(Config) float FieldOfView = 90.f;
    UPROPERTY(Config) bool bMotionBlur = false;

    // 조작
    UPROPERTY(Config) float MouseSensitivity = 1.f;   // 1.0 = 기존 0.7
    UPROPERTY(Config) float MouseYScale = 1.f;
    UPROPERTY(Config) float AdsSensitivityMultiplier = 1.f;
    UPROPERTY(Config) float Scope2xSensitivityMultiplier = 1.f;   // 4x, 8x도 같다
    UPROPERTY(Config) bool bAdsFovCompensation = true;
    UPROPERTY(Config) bool bInvertY = false;
    UPROPERTY(Config) EHoldToggleMode AimMode = EHoldToggleMode::Hold;
    UPROPERTY(Config) EHoldToggleMode CrouchMode = EHoldToggleMode::Hold;

    // 오디오
    UPROPERTY(Config) float MasterVolume = 1.f;
    UPROPERTY(Config) float SFXVolume = 1.f;
    UPROPERTY(Config) float MusicVolume = 0.8f;

    // 접근성
    UPROPERTY(Config) float CameraShakeScale = 1.f;
    UPROPERTY(Config) float HeadBobScale = 1.f;
    UPROPERTY(Config) bool bReduceFlashes = false;
};
```

`DefaultEngine.ini`에 클래스를 등록한다.

```ini
[/Script/Engine.Engine]
GameUserSettingsClassName=/Script/FPS_BoranagaJin.FPSGameUserSettings
```

`NearClipPlane`이 있는 기존 `[/Script/Engine.Engine]` 섹션에 한 줄을 추가하는 것이며, 섹션을 새로 만들지 않는다.

### 4.3 저장 위치를 나눈 이유

- 그래픽 설정은 **세이브 슬롯을 고르기 전**, 게임 창이 만들어질 때 필요하다. `GameUserSettings.ini`는 엔진이 이 시점에 읽는다.
- 슬롯을 바꾸거나 세이브를 지워도 감도와 키 설정은 유지되어야 한다. `USaveGameSubsystem`에는 설정을 넣지 않는다.
- 주석 처리된 `USettingSaveGame` 방식은 되살리지 않는다. `UCustomGameInstance`의 `MouseSensitivity`, `SaveSettings`, `LoadSettings`, `ApplyAndSaveSettings`는 사용처를 새 시스템으로 옮긴 뒤 제거한다.

### 4.4 적용 방식

| 방식 | 대상 | 동작 |
| --- | --- | --- |
| 즉시 미리보기 | 감도, FOV, 볼륨, 밝기, 흔들림, HUD | 움직이는 즉시 반영. 취소하면 화면을 열 때의 값으로 복원 |
| 적용 버튼 | 품질, 렌더 해상도, VSync, 프레임 제한 | 한꺼번에 적용해 끊김을 줄인다 |
| 적용 + 15초 확인 | 해상도, 화면 모드 | 확인하지 않으면 이전 값으로 복원 |
| 재시작 필요 | 하드웨어 레이 트레이싱 등 | 항목 옆에 표시 |

- 슬라이더를 움직일 때마다 파일에 쓰지 않는다. 적용하거나 화면을 닫을 때 한 번 저장한다.
- 적용하지 않은 변경이 있는 상태로 나가면 **적용 / 버리기 / 계속 편집**을 묻는다.

---

## 5. 게임 시스템 연동

### 5.1 마우스 감도와 ADS

`ACharacterPlayer::HandleLookInput`에서 한 번만 계산한다.

```
기본   = 0.7 × 마우스 감도
줌 비율 = tan(현재 최종 FOV / 2) / tan(줌 적용 전 FOV / 2)     // 줌이 없으면 1
ADS   = Lerp(1, ADS 감도 배율, 줌 진행도)
Yaw   = 입력 X × 기본 × ADS × (FOV 보정 ? 줌 비율 : 1)
Pitch = 입력 Y × 기본 × Y 배율 × (반전 ? -1 : 1) × ADS × (FOV 보정 ? 줌 비율 : 1)
```

- `UPlayerCameraComponent`가 `FieldOfView`와 `CurrentZoomFOVOffset`을 모두 가지고 있으므로 줌 비율 조회 함수를 여기에 추가한다. 손전등 줌에도 같은 식이 적용된다. ADS 감도 배율은 무기 조준에만 곱한다.
- 확대 조준경은 주변 시야를 줌하지 않으므로 줌 비율이 1이다. 대신 FOV 보정이 켜져 있으면 조준 진행도에 따라 `1 / 배율`을 곱하고, ADS 감도 배율 대신 해당 배율의 조준경 감도 배율을 쓴다(`GetLookScale`의 `ScopeMagnification`).
- FOV 90 → 60이면 줌 비율은 약 0.58이다. 기본값을 켜면 **현재보다 조준이 느려진다.** 기존 조작감을 유지하려면 기본값을 끔으로 둔다(11절 D2).
- 1.2의 3번 문제를 막기 위해 `UpdateLookInputVector2D`가 저장하는 값에도 **같은 반전과 배율을 적용**한다. 반동 회복 속도가 달라지므로 무기별로 다시 확인한다. ADS 흔들림(`UPlayerCharacterAnimInstance`)은 입력이 0인지 여부만 보므로 영향이 없다.
- 반동은 `PlayerController->AddPitchInput`으로 직접 들어가므로 감도 설정의 영향을 받지 않는다. 이 동작은 유지한다.

### 5.2 FOV

- 플레이어 설정은 절대값이 아니라 **기준값과의 차이**로 적용한다. `InterpCameraData`에서 `목표 = InData.TargetFOV + (플레이어 FOV - 기준 FOV)`를 쓰면 달리기·벽 타기·슬라이드의 FOV 연출 차이가 유지된다. 기준 FOV는 `IdleCameraData.TargetFOV`다.
- `ResetPresentationForDiscontinuity`에서 FOV를 직접 초기화하는 곳에도 같은 차이를 더한다.
- 무기 조준 FOV(`ZoomRequest.TargetFOV`)는 절대값 그대로 둔다. `TickZoomRequests`가 현재 FOV와의 차이를 다시 계산하므로 조준 시 화면은 항상 같다.
- 최종 FOV는 5~170으로 제한하고, 슬라이더 양 끝에서 팔·무기 모델이 잘리거나 조준기가 중앙에서 벗어나지 않는지 확인한다.

### 5.3 누르고 있기 / 토글

- **조준:** `AWeapon`의 `bHoldToAim` 참조 3곳(`EnterState`, `OnAimInputStarted`, `OnAimInputReleased`)을 `ShouldHoldToAim()` 함수로 모으고, 이 함수가 플레이어 설정을 반환한다. 무기별 값은 "플레이어 설정 따름 / 강제 홀드 / 강제 토글"로 확장할 수 있다.
- **앉기·달리기·기울이기:** `ACharacterPlayer`의 입력 처리 함수에서 토글 상태를 관리하고, 이동 컴포넌트에는 지금처럼 눌림/뗌만 전달한다. 따라서 **이동 컴포넌트의 판정 로직과 `PlayerMovementCollision.cpp`는 수정하지 않는다.**
- 토글 해제 조건:
  - 앉기 토글 중 달리기나 점프를 누르면 앉기를 해제한다. 이동 코드는 `bCrouchHeld`가 참이면 달리기와 벽 타기를 막는다.
  - 슬라이드는 앉기 입력으로 시작하므로 토글 상태에서 끝난 뒤 앉은 자세가 남는다. 의도한 동작인지 플레이 테스트로 확인한다.
  - 이동 입력이 초기화될 때(사망, 빙의 해제, UI 열기) 토글 상태도 함께 초기화한다. 어긋나면 첫 입력이 무시된다.

### 5.4 카메라 흔들림과 보빙

- **흔들림:** `RequestCameraShake`의 `Scale`에 배율을 곱하고, `ChangeCameraLoopShake`의 `StartCameraShake`에도 배율을 넘긴다. 무기 발사, 피격, 착지, 대시 흔들림이 모두 이 두 함수를 지난다. 재생 중인 루프 흔들림은 설정이 바뀌면 다시 시작한다.
- **보빙:** `UpdateLocomotionBob` 마지막의 `Location`, `Rotation`에 배율을 곱한다. 보폭 위상은 바꾸지 않아 발소리나 무기 동작의 주기가 유지된다.
- 배율이 0일 때 루프 흔들림은 시작하지 않는다.
- 반동은 게임플레이 요소이므로 흔들림 옵션에 포함하지 않는다.

### 5.5 섬광 완화

| 대상 | 끔(기본) | 켬 |
| --- | --- | --- |
| 섬광탄 화면 페이드(`ApplyFlashEffect`) | 흰색 | 어두운 회색으로 페이드. 지속 시간과 시야 차단 정도는 유지 |
| 사이렌 회전 조명(`ASiren`) | 현재 속도·밝기 | 회전을 늦추고 밝기를 낮춤 |
| 총구 화염·폭발 | 현재 | Niagara 사용자 파라미터로 밝기 축소(P2) |

- 난이도가 달라지지 않도록 **효과의 색과 밝기만 바꾸고 지속 시간과 판정은 그대로 둔다.**
- 사이렌의 `RotationPhaseDegrees`는 저장 값이다. 저장 값은 건드리지 않고 화면에 적용하는 속도만 조절한다.

### 5.6 오디오

1. `SC_Master` 아래에 `SC_SFX`, `SC_Enemy`, `SC_Ambience`, `SC_UI`, `SC_Music`을 만든다.
2. 게임에서 쓰는 모든 사운드 에셋에 SoundClass를 지정한다. 직접 재생하는 소리가 많으므로 코드가 아니라 **에셋 단위로 지정**해야 빠짐이 없다.
3. `SM_UserSettings` SoundMix를 시작할 때 `PushSoundMixModifier`로 적용하고, 볼륨이 바뀌면 `SetSoundMixClassOverride`를 호출한다.
4. 맵을 이동한 뒤에도 볼륨이 유지되는지 확인하고, 풀리면 맵 로드 후 다시 적용한다.
5. 지정이 빠진 사운드는 `SC_SFX`로 처리되도록 프로젝트 기본 SoundClass를 설정한다.

슬라이더 값은 그대로 쓰지 않고 `볼륨 = (값/100)²`로 변환해 낮은 구간을 세밀하게 조절한다. 0은 완전 음소거다. Audio Modulation 플러그인도 대안이지만, 음량 조절만 필요한 현재 규모에는 SoundClass로 충분하다.

### 5.7 키 설정

1. `DefaultInput.ini`에서 Enhanced Input의 User Settings(`bEnableUserSettings`)를 켠다.
2. 각 Input Action의 Player Mappable Key Settings에 **고유한 이름**과 표시 이름을 지정한다. `IA_PlayerMove`처럼 한 액션에 키가 4개인 경우는 IMC 매핑마다 이름을 따로 준다(`Move_Forward` 등).
3. 설정 화면이 무기를 들기 전에도 전체 목록을 보여 주도록 시작할 때 `IMC_Player`, `IMC_Weapons`, `IMC_UIManager`를 `RegisterInputMappingContext`로 등록한다. 현재 IMC는 캐릭터·인벤토리·무기가 각각 추가하고 있어 등록만 따로 해 두면 된다. 키 설정 객체는 로컬 플레이어별로 만들어지므로, 게임 인스턴스 초기화 때가 아니라 **로컬 플레이어가 생긴 뒤** 등록한다.
4. UI 한 줄과 매핑 이름 여러 개를 연결하는 표를 둔다.

| UI 표시 | 함께 바꿀 매핑 |
| --- | --- |
| 사격 | `LeftSingleShot`, `LeftBurstShot`, `LeftFullAutoShot`, `LeftCharge`, `LeftHold` |
| 조준 / 보조 사격 | `RightZoom`, `RightSingleShot`, `RightBurstShot`, `RightFullAutoShot`, `RightCharge`, `RightHold` |

- 사격 액션에 같은 이름을 붙여 묶는 방법은 쓰지 않는다. 엔진은 한 IMC 안의 같은 이름을 기본 키·보조 키 슬롯으로 차례로 배정하기 때문이다(UE 5.7 엔진 소스 확인).
- 표에 있는 매핑은 모두 성공했을 때만 저장하고, 하나라도 실패하면 이전 키로 되돌린다.
- 키를 지우는 기능은 먼저 시험한다. UE 5.7.4에서 `MapPlayerKey(None)`으로 기본 게임패드 키가 해제되지 않는다는 보고가 있다.
- 이 항목은 확인할 엔진 동작이 많으므로 **"사격" 키 하나로 작은 시제품을 먼저 만든다.**

---

## 6. UI 흐름

```
메인 메뉴 ─ 옵션 ┐
                ├→ 설정 화면 ─ 뒤로 → 열었던 메뉴로 복귀
일시정지 ─ 옵션 ─┘
```

- `EUIType`에 `SettingsMenu`를 **맨 끝에 추가**하고 `ENUM_RANGE_BY_FIRST_AND_LAST`의 마지막 값도 바꾼다. 중간에 넣으면 블루프린트에 저장된 값이 밀릴 수 있다.
- `GetUIZOrder`는 일시정지(10)보다 높은 11로 하고, `IsModalWidgetType`에도 추가해 설정 중 사격·상호작용을 막는다.
- `UPlayerUISubsystem`에 `OpenSettings` / `CloseSettings`를 둔다.
- `TogglePauseMenu`에서 Esc 우선순위는 **키 입력 대기 취소 → 확인 창 → 설정 화면 → 일시정지 메뉴** 순이다.
- 각 항목에는 설명을 표시하고, 품질 항목에는 성능 영향(낮음 / 보통 / 높음)을 함께 보여 준다.
- "기본값으로"는 현재 탭만 초기화하고, 전체 초기화는 확인을 거친다.

---

## 7. 첫 실행과 시작 순서

1. 엔진이 `GameUserSettings.ini`를 읽어 창과 해상도를 만든다.
2. `UGameSettingsSubsystem::Initialize`가 값을 검사하고 감마·CVar·사운드를 적용한다.
3. 설정 파일이 처음 만들어진 경우 하드웨어 벤치마크로 품질을 정한다.
4. 메인 메뉴 전에 밝기 보정과 핵심 접근성(카메라 흔들림, 섬광 완화)을 한 번 묻는다.
5. 플레이어가 생성되면 카메라·무기·HUD가 서브시스템에서 현재 값을 읽는다. 알림만 기다리지 않는다.

에디터(PIE)에서는 해상도와 화면 모드를 적용하지 않는다. 화면 관련 검증은 Standalone이나 패키지 빌드에서 한다.

## 8. 예외 처리

| 상황 | 처리 |
| --- | --- |
| ini 값이 범위를 벗어나거나 NaN | `ValidateSettings`에서 보정 |
| 저장된 해상도를 현재 모니터가 지원하지 않음 | 데스크톱 해상도로 변경 |
| 설정 버전이 다름 | `FPSSettingsVersion`으로 항목별 이전. 전체 초기화는 하지 않음 |
| 설정 파일 손상 | 기본값으로 시작하고 로그를 남김 |
| 확인 창이 떠 있는 동안 게임 종료 | `ApplySettings`는 확인 전 값도 저장하므로, 시작할 때 마지막 확인 값(`GetLastConfirmedScreenResolution`, `GetLastConfirmedFullscreenMode`)과 다르면 확인 값으로 복원 |
| 지원하지 않는 기능(HDR, Reflex, 레이 트레이싱) | 항목을 비활성화하고 이유를 표시 |

## 9. 검증 항목

항목 전체를 확인했을 때만 체크한다. 자동화 테스트로 일부만 확인한 항목은 괄호에 범위를 적었다.

- [ ] 설정을 바꾸고 재시작해도 모두 유지된다. 새 게임, 이어하기, 세이브 삭제 뒤에도 유지된다. (일부: 감도, 렌더 해상도, 점프 키의 재시작 유지)
- [ ] 해상도 변경 후 15초 동안 조작하지 않으면 이전 값으로 돌아온다. (일부: 일시정지 메뉴에서 화면 모드 변경. 해상도 변경은 미확인)
- [ ] 감도 1.00이 기존 0.7과 같은 회전량을 낸다. 30 / 60 / 144fps에서 회전량이 같다. (일부: 계산식)
- [ ] Y축 반전을 켜도 반동 회복이 정상이다.
- [ ] FOV 75 / 90 / 110에서 ADS 정렬, 팔 모델, 달리기 FOV 연출이 정상이다. (일부: 정지 상태에서 카메라 FOV 110)
- [ ] 흔들림 0%, 보빙 0%에서 화면이 안정적이고 무기와 카메라가 어긋나지 않는다.
- [ ] 앉기 토글과 슬라이드·점프·벽 타기·사망·UI 열기를 섞어도 입력이 걸리지 않는다. (일부: 앉기 토글과 점프, 기울이기 토글)
- [ ] 사격 키를 바꾸면 모든 무기의 단발·점사·연사·차지가 새 키로 동작한다. (일부: 사격 매핑이 모두 함께 바뀌는 것까지. 실제 사격은 미확인)
- [ ] 전체 음량 0에서 들리는 소리가 없다. 각 분류를 0으로 했을 때 해당 소리만 꺼진다. (일부: 전체·몬스터 50%에서 엔진에 적용된 음량 값)
- [ ] 품질 낮음과 최상에서 손전등 빛줄기와 어두운 구역의 가시성이 크게 다르지 않다.
- [ ] 밝기와 볼륨을 바꿔도 적의 감지 거리가 달라지지 않는다.

`ValidateSettings`, 감도 계산, 볼륨 변환, 키 충돌 검사는 월드 없이 테스트할 수 있으므로 아이템 스폰의 `FPS.ItemSpawn`처럼 `FPS.Settings` 자동화 테스트로 만든다.

## 10. 구현 단계

1~6단계는 구현했다. 7단계는 일부만 했다(13.4절).

| 단계 | 내용 | 완료 기준 |
| --- | --- | --- |
| 1 | `UFPSGameUserSettings`, `UGameSettingsSubsystem`, 기존 감도 이전 | 감도가 저장되고 재시작 후 유지 |
| 2 | 설정 화면 틀, 메인·일시정지 메뉴 연결, 공용 행 위젯 | 두 메뉴에서 열고 닫기, Esc 동작 |
| 3 | 화면·그래픽 탭, 15초 확인, 자동 감지, 밝기 보정 | P0 화면·그래픽 항목 |
| 4 | 조작·접근성 탭: 감도, ADS, FOV, 토글, 흔들림, 보빙 | P0 조작·접근성 항목 |
| 5 | SoundClass 정리와 오디오 탭 | P0 오디오 항목 |
| 6 | 키 설정: 사격 키 시제품 → 전체 적용 | P0 키 설정 항목 |
| 7 | 품질 단계 재정의(`DefaultScalability.ini`)와 P1 항목 | 9절 전체 통과 |

5단계의 SoundClass 지정과 6단계의 Input Action 설정은 에디터에서 하는 에셋 작업이 많다. 코드와 나누어 진행할 수 있다.

## 11. 결정이 필요한 사항

처음에는 **모두 기본안으로 구현했고, D1은 사용자 요청으로 "멈추지 않는다"로 바꿨다(2026-12-19).** D3은 성능을 측정하지 않은 채 안개를 유지했다. 바꾸고 싶은 항목이 있으면 해당 부분만 고치면 된다.

| # | 질문 | 기본안 | 이유 |
| --- | --- | --- | --- |
| D1 | 일시정지·설정 화면에서 게임을 멈출까? | ~~멈춘다~~ → **멈추지 않는다(결정)** | 처음 제안의 이유: 싱글플레이이고, 설정을 바꾸는 동안 공격받지 않아야 한다. `PauseGame`은 이미 있으나 입력 모드가 `UIOnly`라 Esc 처리를 함께 조정해야 한다 |
| D2 | ADS 감도 FOV 보정의 기본값은? | 켬 | 조준 시 화면상 속도가 일정해진다. 대신 현재보다 조준이 느려진다 |
| D3 | 낮은 품질에서 Volumetric Fog를 유지할까? | 성능 측정 후 유지 | 손전등 빛줄기가 게임플레이 정보다 |
| D4 | 게임패드를 정식 지원할까? | 이번 범위에서 제외 | 이동·UI 조작 매핑이 갖춰지지 않았다 |

## 12. 참고 자료

- [Xbox Accessibility Guideline 117: Visual distractions and motion settings](https://learn.microsoft.com/en-us/gaming/accessibility/xbox-accessibility-guidelines/117): FOV, 흔들림, 보빙 조절
- [Game Accessibility Guidelines](https://gameaccessibilityguidelines.com/): 음량 분리, FOV, 보빙 끄기
- [UEnhancedInputUserSettings (Epic)](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Plugins/EnhancedInput/UEnhancedInputUserSettings): 키 설정 저장과 적용
- [UE 5.7.4 MapPlayerKey(None) 관련 보고 (Epic 포럼)](https://forums.unrealengine.com/t/ue-5-7-4-mapplayerkey-none-cannot-unbind-gamepad-mappings-with-a-default-gamepad-key/2741968)
- 로컬 UE 5.7 엔진 소스: `GameUserSettings.h`, `EnhancedPlayerInput.cpp`, `EnhancedInputUserSettings.cpp`, `IConsoleManager.h`, `BaseScalability.ini`
- 프로젝트 문서: [ADS_AimSystem.md](ADS_AimSystem.md), [SprintWeaponPose_Design.md](SprintWeaponPose_Design.md)

## 13. 구현 결과 (2026-12-19)

### 13.1 사용 방법

- 메인 메뉴와 일시정지 메뉴의 옵션 버튼으로 연다. 첫 실행 때는 메인 메뉴에서 밝기, 카메라 흔들림, 섬광 완화를 한 번 묻는다.
- 설정 화면을 닫는 키는 Esc와 일시정지 키(`/`)다. 게임 중 일시정지 키는 기존 `IA_Player_ESC`의 `/`를 그대로 썼다.
- 일시정지 메뉴와 설정 화면을 열어도 **게임은 계속 진행된다**(D1). 메뉴를 보는 동안 공격받을 수 있다.
- 설정 화면에서 누른 이동 키는 캐릭터에 전달되지 않는다. 메뉴가 열린 사이 탈출해 결과 화면이 나오면 설정 화면과 일시정지 메뉴는 자동으로 닫힌다.
- 에디터(PIE)에서는 해상도, 화면 모드, 품질, 프레임 제한이 **저장만 되고 적용되지 않는다.** Standalone으로 확인한다.

### 13.2 주요 파일

| 위치 | 역할 |
| --- | --- |
| `Settings/FPSGameUserSettings` | 값, 범위, 기본값, 저장, 감도·음량 계산 |
| `Settings/GameSettingsSubsystem` | 적용, 미리보기, 화면 변경 확인, 음량, 키 변경 |
| `Settings/GameKeyBindings` | UI 한 줄과 입력 매핑 이름의 연결표 |
| `Settings/GameSettingsConfig` | 사운드·입력 에셋 연결. 프로젝트 세팅의 Player Settings System |
| `UI/SettingsMenuWidget`, `UI/SettingsEntryWidget` | 설정 화면과 공용 행 |
| `Private/UI/SettingsMenuRows.cpp` | 탭별 항목. **새 옵션은 여기에 한 줄을 추가한다** |
| `Content/BORANAGA/Sound/Settings` | SoundClass 6개와 `SM_UserSettings` |
| `Config/DefaultScalability.ini` | 그림자 품질 0~1단계의 저비용 볼류메트릭 안개 |

### 13.3 설계와 달라진 점

| 설계 | 구현 | 이유 |
| --- | --- | --- |
| `WBP_SettingsMenu` | C++로 화면 구성 | 에디터 작업 없이 동작한다. 모양을 바꾸려면 C++를 고쳐야 한다 |
| 렌더 해상도 슬라이더 | 자동 / 50~100% 선택 | "자동"은 엔진의 화면 크기별 기본값을 쓴다 |
| `OnSettingsChanged(Category)` | 분류 없는 알림 | 대부분 사용할 때 값을 직접 읽어 분류가 필요 없다 |
| 무기별 조준 방식 강제 | 플레이어 설정이 항상 우선 | 강제가 필요한 무기가 아직 없다 |
| 다음/이전 무기 키 | 목록에서 제외 | 코드에서 쓰지 않는 액션이다 |

- 재장전과 발사 모드 전환은 원래 같은 키(R)를 쓰므로 서로 겹친 것으로 보지 않는다.
- 기존 `UCustomGameInstance`의 감도 변수와 저장 함수는 제거했다. `O` 키 디버그 로그도 제거했다.
- SoundClass는 몬스터 소리 9개(`SC_Enemy`)와 `SW_Siren_1`(`SC_Ambience`)에만 직접 지정했다. 나머지는 프로젝트 기본값인 `SC_SFX`로 처리된다.

### 13.4 남은 일

| 구분 | 내용 |
| --- | --- |
| 직접 확인 | 9절에서 체크되지 않은 항목. 특히 ADS 조작감(D2로 이전보다 느려짐), FOV 75·110의 팔 모델, 실제 소리, 전체 화면 해상도 변경 |
| 성능 측정 | 낮은 품질에서 유지한 안개의 비용, GI 0~1단계의 맵 밝기(`LV_1`, `LV_Boranaga_4`) |
| 패키지 빌드 | 쿠킹과 패키지 실행은 하지 않았다 |
| 에셋 | 가스·화재·발전기 소리는 환경음으로 분류되지 않아 효과음 슬라이더를 따른다. UI·음악 소리는 에셋이 없어 슬라이더를 움직여도 들리는 변화가 없다 |
| 색각 보정 | UI에만 적용되는지 3D 화면에도 적용되는지 미확인 |
| P1 미구현 | HUD 크기, 보조 키 |
| P2 미구현 | 2절 기준대로 이번 범위에서 제외 |

> 주의: 현재는 쿠킹할 맵 목록이 비어 있어 모든 콘텐츠가 패키지에 포함된다. 나중에 맵 목록을 지정하면 `SM_UserSettings`처럼 설정 파일에서만 참조하는 에셋이 빠질 수 있으므로 `/Game/BORANAGA/Sound/Settings`를 항상 쿠킹할 폴더에 추가하고 확인한다. 반대로 맵 목록 없이 이 폴더만 추가하면 전체 쿠킹이 꺼진다.

### 13.5 테스트

| 테스트 | 실행 환경 | 결과 |
| --- | --- | --- |
| `FPS.Settings.*` 3개: 값 검사와 계산, 화면 항목, 키 매핑 에셋 | 에디터 또는 게임 | 통과 |
| `FPS.SettingsRuntime.InGame`: 키 변경·교체·초기화, 토글, FOV, 음량, 메뉴가 열려도 게임이 계속되는지, 저장 확인 창, 15초 복원 | `-game`, 플레이어가 있는 맵 | 통과 |
| `FPS.SettingsRuntime.MainMenu`: 첫 실행 설정, 열고 닫기 | `-game`, `MainMenu` | 통과 |
| `FPS.SettingsRestart.Save` → `Load`: 재시작 후 유지 | `-game`, 순서대로 따로 실행 | 통과 |
| 기존 `FPS.*` 테스트 29개 | 에디터 | 통과 |

`-game` 테스트는 플레이어 설정을 바꾸므로 **`-userdir`로 저장 위치를 분리해서 실행한다.** 화면 없이(`-RenderOffscreen`) 실행했으며 사람이 플레이해 확인한 것은 아니다.

```
UnrealEditor-Cmd <프로젝트.uproject> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<임시 폴더> -RenderOffscreen -ExecCmds="Automation RunTests FPS.SettingsRuntime.InGame; Quit"
```
