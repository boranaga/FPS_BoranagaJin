# CCTV 시스템

## 맵에 설치하기

1. 에디터에서 C++ Classes → FPS_BoranagaJin → Objects의 CCTVCamera와 CCTVMonitor를 레벨에 배치한다. 각 클래스를 부모로 하는 블루프린트를 만들어 배치해도 된다.
2. 카메라 액터의 로컬 +X 방향을 촬영할 곳으로 돌린다. Lens 컴포넌트에서 위치와 FOV Angle을 조절한다. Texture Target은 비워 두고 Capture Every Frame과 Capture on Movement는 끈 상태로 유지한다.
3. 모니터의 +X 면이 관찰자를 향하도록 배치한다. 배치한 모니터를 선택하고 Details → CCTV → Target Camera에서 스포이드로 해당 카메라를 선택한다. 이 항목은 레벨 인스턴스에서만 지정한다.
4. 레벨을 저장하고 Play로 실행한다. 편집 중에는 실시간 영상이 표시되지 않는다. 별도 렌더 타깃이나 머티리얼 에셋을 만들 필요가 없다.

## 외형과 화면 크기

두 액터의 IntactMesh는 기본 큐브다. 실제 모델로 교체할 때는 기본 큐브용 스케일을 조정하고 충돌도 확인한다. 파괴 후 잔해가 필요하면 부모 클래스의 BrokenMesh 또는 FracturedMesh와 Destruction Mesh Type을 설정한다.

Lens와 Screen은 SceneRoot에 직접 붙어 있다. IntactMesh만 변경하면 두 컴포넌트는 따라 바뀌지 않는다. 화면 크기는 모니터의 Screen Size로 정하며, 기본 큐브 본체는 Bezel Width만큼 더 크게 자동으로 맞춰진다. Screen의 스케일은 자동 계산되므로 직접 수정하지 않는다. 별도 모델을 쓸 때는 Fit Body To Screen을 끄고 Screen 평면을 베젤 안쪽에 맞추며 본체 표면보다 살짝 앞에 둔다. 기본 평면의 로컬 X가 화면 너비, Y가 높이다. 화면 충돌은 꺼져 있으므로 본체가 화면 영역을 덮어야 한다.

| 모니터 설정 | 기본값 | 의미 |
| --- | ---: | --- |
| Screen Size | 80 × 45 | 액터 스케일 적용 전 화면의 너비와 높이 (cm) |
| Fit Body To Screen | 켜짐 | IntactMesh의 너비와 높이를 화면에 맞춘다 |
| Bezel Width | 2 | 화면 바깥 테두리 폭 (cm) |
| Pixels Per Centimeter | 10 | 월드 공간 화면 1cm당 픽셀 수 |
| Max Resolution | 1920 | 긴 변의 최대 픽셀 수 (64~4096) |
| Frames Per Second | 15 | 게임 시작 시 설정하는 초당 목표 캡처 횟수 (1~60) |
| Max View Distance | 3000 | 이 거리(cm) 안에 로컬 플레이어가 없으면 캡처를 멈춘다. 0은 제한 없음 |

매 갱신마다 Screen 메시의 로컬 바운드에 월드 스케일 절댓값을 곱한다. 두 변에 같은 픽셀 밀도를 적용하고 긴 변이 상한을 넘으면 비율을 유지해 축소한 뒤 정수로 반올림한다. 시청 거리나 플레이어 해상도는 계산에 사용하지 않는다.

- 기본 80 × 45cm 화면은 800 × 450px로 출력한다.
- 액터를 균일하게 2배 확대하면 1600 × 900px로 출력한다.
- 액터 스케일의 Y는 화면 너비, Z는 높이에 적용되고 X는 본체 두께에만 적용된다.
- 3배 확대하면 상한이 적용되어 1920 × 1080px로 출력한다.

## Lens의 Capture Source

`CCTVCamera.cpp` 생성자에서 다음 줄은 현재 주석 처리되어 있다.

```cpp
//Lens->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
```

주석을 해제하면 Lens의 기본 캡처 소스가 **Final Color (LDR) in RGB**로 설정된다. 이 값은 렌더 타깃에 기록할 렌더링 단계를 선택한다. 블루프린트나 배치한 액터에 저장된 설정이 우선할 수 있으므로 실제 값은 **Lens → Details → Capture Source**에서 확인한다.

| 캡처 소스 | 화면에 전달되는 영상 |
| --- | --- |
| `SCS_SceneColorHDR` (UE 5.7 기본값) | 최종 톤 매핑 전의 장면 색을 사용한다. 현재 모니터의 8비트 `RTF_RGBA8_SRGB`에는 1을 넘는 밝은 값이 잘릴 수 있다. |
| `SCS_FinalColorLDR` | 카메라 노출과 톤 매핑 등 활성화된 후처리를 거친 최종 색을 RGB에 기록한다. Lens에서 노출을 조절할 때 사용한다. |

모니터는 월드에 있는 메시이므로 플레이어 카메라의 노출과 톤 매핑도 최종 화면에 영향을 준다. 캡처 소스를 바꾸는 것만으로 화면이 항상 밝아지지는 않는다.

## 화면 밝기 조절

레벨에 배치한 액터의 **Details → CCTV**에서 설정한다. 기본 머티리얼에서 바로 사용할 수 있으며 Capture Source를 변경할 필요가 없다.

| 설정 | 기본값 | 적용 범위 |
| --- | ---: | --- |
| CCTVCamera → Camera Brightness | 1.0 | 이 카메라를 보는 모든 모니터 |
| CCTVMonitor → Monitor Brightness | 1.0 | 해당 모니터만 |

두 값의 곱을 화면 머티리얼의 기존 RGB 출력에 곱한다. 0은 검은 화면, 1은 기존 밝기이며 음수는 0으로 처리한다. 예를 들어 카메라를 1.5로 설정하고 모니터 A를 1.0, B를 0.5로 설정하면 A에는 1.5배, B에는 0.75배가 적용된다. PIE에서 블루프린트의 Set Camera Brightness와 Set Monitor Brightness로 변경하면 다음 모니터 갱신 때 반영된다. 밝기를 0으로 설정해도 캡처는 계속될 수 있다.

두 설정은 캡처된 영상의 표시 밝기만 바꾼다. 원본 영상의 노출을 바꾸려면 아래 Lens 설정을 사용한다.

### 같은 카메라에 연결된 모든 화면의 노출 조절

1. 레벨에서 **CCTVCamera → Lens**를 선택하고 Details에서 **Capture Source**를 **Final Color (LDR) in RGB**로 지정한다. 에디터에서 설정하면 C++ 주석을 변경할 필요가 없다.
2. **Post Process Blend Weight**를 `1.0`으로 설정한다. **Post Process Settings → Exposure**에서 **Exposure Compensation** 왼쪽 체크박스를 켜서 값을 덮어쓴다.
3. PIE에서 같은 장면을 보며 현재 값에서 `+0.5` EV씩 올리거나 `-0.5` EV씩 내린다. 다른 조건이 같을 때 1 EV를 올리면 톤 매핑 전 노출이 두 배가 된다. 밝은 부분의 디테일이 사라지면 값을 낮춘다.

### 커스텀 화면 머티리얼 연결 (선택)

기본 머티리얼은 `TintColorAndOpacity`의 RGB로 밝기를 조절한다. 커스텀 머티리얼에 `Brightness` 스칼라가 있으면 이 파라미터를 우선 사용하며, 기존 값에 두 액터의 밝기 배율을 곱한다.

1. Surface 머티리얼을 만들고 **Blend Mode**를 **Opaque**, **Shading Model**을 **Unlit**으로 설정한다.
2. **Texture Sample Parameter 2D**의 이름을 정확히 `SlateUI`로 지정하고 기본 텍스처로 흰색 2D 컬러 텍스처를 지정한다. 실행 시 모니터가 이 파라미터에 CCTV 영상을 연결한다.
3. **Scalar Parameter**로 `Brightness`를 만들고 기본값을 `1.0`으로 둔다. **Multiply**로 `SlateUI`의 RGB와 `Brightness`를 곱해 **Emissive Color**에 연결한다.
4. 머티리얼 인스턴스를 만들어 **Brightness**를 활성화하고 값을 설정한다. `0.5`는 발광 입력을 절반으로 줄이고 `1.5`는 1.5배로 높인다. 밝기별로 다른 인스턴스를 만들어 각 모니터의 **Screen → Materials → Element 0**에 지정한다.

캡처 단계에서 이미 흰색으로 잘린 부분은 모니터 밝기를 낮춰도 디테일이 돌아오지 않는다. 이때는 Lens의 노출을 먼저 낮춘다.

## 동작과 비용

ACCTVCamera와 ACCTVMonitor는 모두 ADestructibleObject를 상속한다. 모니터 타이머가 카메라의 SceneCaptureComponent2D에 캡처를 요청한다. 각 모니터는 전용 렌더 타깃을 필요할 때 생성하고 크기가 달라질 때만 리사이즈한다. Screen의 기본 머티리얼을 교체한다면 SlateUI라는 텍스처 파라미터로 영상을 표시해야 한다. 화면은 다른 Scene Capture에도 보이지 않도록 설정되어 있다.

같은 카메라에 여러 모니터를 연결할 수 있다. 캡처 비용은 모니터마다 발생한다. 화면이 렌더링되지 않거나 플레이어가 Max View Distance보다 멀면 캡처를 멈추고 마지막 영상을 유지한다. 화면이 처음 켜지거나 다시 켜질 때는 항상 한 번 캡처한다. 프레임이 느려도 모니터당 한 프레임에 한 번만 캡처한다. 부하가 크면 갱신 빈도와 해상도 상한을 낮춘다. 전용 서버에서는 갱신하지 않는다.

타깃이 없거나 어느 한쪽이 파괴되면 화면 평면을 숨기고 캡처를 중지한다. 본체 표면은 그대로 보일 수 있다. 타이머는 연결 상태를 계속 확인하므로 기존 액터를 복구하면 다시 출력한다. 액터 자체를 삭제하고 새로 생성했다면 Target Camera를 다시 지정해야 한다. 실행 중 블루프린트로 변경한 연결은 별도로 저장하지 않는다.

## PIE 확인 절차

1. 카메라 앞에서 움직이고 모니터에서 방향과 갱신을 확인한다. 영상이 없으면 Target Camera, Lens 위치, Screen 앞면과 본체 간 겹침을 확인한다.
2. 모니터를 복제하고 한쪽 크기를 바꾼다. 두 화면이 같은 카메라를 서로 다른 해상도로 표시하는지 확인한다.
3. 한 모니터를 파괴하고 다른 모니터가 계속 표시되는지 확인한다. Restore Destructible Object로 복구한다.
4. 카메라를 파괴하면 두 화면이 꺼지는지 확인한다. 기존 카메라를 복구하거나 다른 카메라를 지정한 뒤 영상이 재개되는지 확인한다.
