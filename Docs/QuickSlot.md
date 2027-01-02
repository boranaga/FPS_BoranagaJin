# 퀵슬롯 HUD (UQuickSlotWidget)

퀵슬롯은 네 가지 디자인 중 하나로 그린다. 탄약 표시도 네 가지 중 하나를 따로 고른다. 모두 개발자가 `WBP_QuickSlot`에서 정한다.

![왼쪽 위 A, 오른쪽 위 B, 왼쪽 아래 C, 오른쪽 아래 D](Images/QuickSlot_Styles.jpg)

왼쪽 위부터 A, B, C, D다. 게임 화면의 가운데와 오른쪽 아래만 잘라낸 그림이다.

## 1. 디자인 고르기

`Content/BORANAGA/UI/WBP_QuickSlot`을 열고 클래스 기본값(Class Defaults)의 **QuickSlot > Style**을 바꾼 뒤 컴파일하고 저장한다.

| Style | 위치 | 쉬는 동안 |
|---|---|---|
| A. 휠 스타일 가로 바 (`WheelBar`) | 아래 가운데 | 불투명도가 `IdleOpacity`로 내려가고 이름이 사라진다 |
| B. 세로 무기 목록 (`WeaponList`), 기본값 | 오른쪽 아래 | 선택한 칸만 남아 맨 아래로 내려온다 |
| C. 미니멀 (`Minimal`) | 아래 가운데 | 모두 사라진다 |
| D. 모서리 호 (`CornerArc`) | 오른쪽 아래 모서리 | 불투명도가 `IdleOpacity`로 내려가고 이름이 사라진다 |

플레이 중에 비교할 때는 콘솔(`~`)에 `fps.QuickSlotStyle 0`부터 `3`까지 입력한다. 순서대로 A, B, C, D다. `-1`이면 다시 `Style`을 따른다. 이 값은 저장되지 않는다. 블루프린트에서는 `SetStyle`을 쓴다.

### 탄약 표시 고르기

![줄은 퀵슬롯 디자인 A~D, 칸은 탄약 표시 1~4. 마지막 줄은 상태별 모습](Images/QuickSlot_Ammo.jpg)

같은 클래스 기본값의 **QuickSlot > Ammo > AmmoStyle**을 바꾼다. 어느 퀵슬롯 디자인과도 함께 쓸 수 있다.

| AmmoStyle | 내용 |
|---|---|
| 1. 숫자 (`Number`) | 선택한 무기의 탄창 / 예비 탄약 |
| 2. 숫자 + 막대 (`NumberAndBar`), 기본값 | 탄창의 남은 비율을 막대로 함께 보여준다 |
| 3. 숫자 + 탄알 (`NumberAndRounds`) | 한 발을 한 칸으로 그린다. 탄창이 60발보다 크면 막대로 그린다 |
| 4. 모든 칸에 숫자 (`AllSlots`) | 들지 않은 무기와 투척 무기의 탄약도 보여준다. B는 탄창 / 예비, A, C, D는 둘을 더한 수다 |

플레이 중에는 콘솔에 `fps.QuickSlotAmmoStyle 0`부터 `3`까지 입력해 비교한다. 순서대로 1, 2, 3, 4번이고 `-1`이면 다시 `AmmoStyle`을 따른다. 블루프린트에서는 `SetAmmoStyle`을 쓴다.

## 2. 설정

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bFadeWhenIdle` | 켜짐 | 끄면 항상 또렷하게 보인다 |
| `IdleDelay`, `IdleFadeTime` | 3초, 0.4초 | 아이템이 바뀌지 않고 이 시간이 지나면 흐려진다 |
| `IdleOpacity` | 0.3 | A와 D가 흐려졌을 때의 불투명도 |
| `Scale` | 1 | 전체 크기 |
| `SlotColor`, `HighlightColor`, `EquippedColor` | 휠과 같은 색 | 칸, 선택한 칸, 강조 선의 색 |
| `bShowOldAmmoCounter` | 꺼짐 | 켜면 무기의 `AmmoCounterWidget`(이전 탄약 표시)도 함께 보여준다 |
| `LowAmmoRatio` | 0.25 | 탄창이 이 비율 이하로 남으면 `LowAmmoColor`로 바뀐다 |
| `LowAmmoColor`, `EmptyAmmoColor` | 주황, 빨강 | 탄약이 적을 때와 없을 때의 색 |
| `EmptyEffectTime` | 0.45초 | 탄약이 없는데 발사하려 했을 때의 효과 시간. 0이면 효과가 없다 |
| `EmptyFlashColor` | 빨강 | 그때 선택한 칸이 번쩍이는 색 |
| `EmptyShakeDistance`, `EmptyNumberScale` | 9, 1.35배 | 그때 탄약 숫자가 흔들리는 거리와 커지는 배율 |
| `ItemIcons` | 16개 | 아이템별 퀵슬롯 아이콘 |
| `SilhouetteMaterial` | `M_QuickSlotSilhouette` | B와 C의 흰 실루엣. 비우면 컬러 아이콘을 그린다 |

칸을 고르거나, 아이템이 들어오거나 나가거나, 개수가 바뀌면 다시 또렷해진다.

## 3. 표시 내용

- 개수는 겹칠 수 있는 아이템(`bIsStackable`이 켜진 아이템)이 2개 이상일 때만 나온다. 무기, 투척 무기, 손전등은 나오지 않는다. 무기의 탄약은 이 수량과 별개로 탄약 표시가 보여준다.
- 마우스 휠을 위로 굴리면 이전 칸, 아래로 굴리면 다음 칸을 고른다.
- 탄약은 총이나 투척 무기를 선택한 동안 흐려지지 않는다. 나머지가 사라지는 C에서도 탄약은 남는다.
- 투척 무기는 `x3`처럼 남은 수만 나온다. 막대와 탄알은 최대 소지 수가 기준이고, 마지막 하나일 때 주황색이 된다.
- 예비 탄약이 999발을 넘으면 `999+`로 줄인다. 지금 샷건의 예비 탄약이 9999999다.
- 손전등의 배터리가 적으면 주황색 막대, 다 쓰면 빨간 막대가 나온다.
- 이전에 칸 아래에 있던 PRIMARY 같은 종류 글자는 뺐다.

### 탄약이 없는데 발사할 때

![줄은 퀵슬롯 디자인 A~D, 칸은 평소, 누른 직후, 돌아오는 중](Images/QuickSlot_Empty.jpg)

총알은 나가지 않는다. 소리가 한 번 나고, 선택한 칸이 빨갛게 번쩍이며 탄약 숫자가 커졌다가 좌우로 흔들린다. 흐려져 있던 퀵슬롯은 다시 또렷해진다.

| | 총 (`AWeapon`) | 투척 무기 (`AThrowableWeapon`) |
|---|---|---|
| 조건 | 쏠 탄약도, 자동으로 재장전할 예비 탄약도 없다. 자동 재장전을 끈 총은 탄창만 비어도 된다 | 남은 수가 0이다 |
| 입력 | 발사 | 던지기와 조준. 조준해야 던질 수 있어서 둘 다 반응한다 |
| 소리 | `DryFireSound`, 방아쇠 소리 | `EmptyThrowSound`, 빈 주머니를 더듬는 소리 |

- 버튼을 한 번 누를 때 한 번만 나온다. 누른 채로 마지막 탄을 쏘면 그다음 발사 간격에 한 번 나온다.
- 소리는 무기 블루프린트마다 다른 것으로 바꿀 수 있다. 지금 소리는 `Tools/DryFire`의 스크립트로 만든 임시 소리다.
- Enemy는 이 소리를 듣지 못한다.
- 다른 효과를 붙이려면 `ACharacterPlayer::OnFireWithoutAmmo`에 연결한다. 블루프린트에서 효과만 재생할 때는 `PlayEmptyEffect`를 쓴다.

## 4. 새 아이템 추가

`ItemIcons`에 없는 아이템은 `DT_Item`의 `ItemImage`를 쓴다. 그림에 여백이 많으면 작게 보이고, 배경이 투명하지 않으면 실루엣이 사각형이 된다. 이때는 퀵슬롯용 아이콘을 만든다.

1. `Tools/QuickSlot/make_quick_slot_icons.py`의 `ICONS`에 아이템을 추가하고 실행한다. 여백을 잘라 낸 PNG가 나온다.
2. `Tools/QuickSlot/create_quick_slot_assets.py`의 `ICONS`에도 추가하고 실행한다. 텍스처를 가져와 `ItemIcons`에 넣는다. 이 스크립트는 `ItemIcons`를 목록대로 다시 채우므로 손으로 추가한 항목은 없어진다.

텍스처를 직접 가져와 `ItemIcons`에 추가해도 된다.

## 5. 구현

| 파일 | 내용 |
|---|---|
| `UI/QuickSlotWidget` | 네 디자인의 그리기와 설정 |
| `UI/WheelPainter.h` | 투척 무기 휠에서 꺼낸 그리기 도구. 휠과 퀵슬롯이 함께 쓴다 |
| `UI/QuickSlotWidgetTests.cpp` | 테스트 |
| `Content/BORANAGA/UI/QuickSlot` | 아이콘 16개와 실루엣 머티리얼 |

- 휠과 같이 `NativePaint`에서 직접 그린다. `WBP_QuickSlot`의 이전 칸(`SizeBox_251`)은 숨긴 채 남겨 두었다. 이전 칸과 `WBP_QuickSlotEntry`, `UQuickSlotEntryWidget`은 이제 쓰지 않는다.
- 같은 내용의 갱신은 자주 오므로, 내용이 실제로 바뀐 경우에만 다시 또렷해진다.

- 탄약은 매 틱 무기에서 직접 읽는다(`ReadAmmo`). 발사와 재장전은 퀵슬롯에 알리지 않기 때문이다.
- 이전 탄약 표시는 무기가 계속 만들고 갱신한다. `UAmmoCounterWidget`이 퀵슬롯이 보이는지 확인해 자기 내용만 숨기므로, 퀵슬롯이 없는 화면에서는 이전 표시가 그대로 나온다.

## 6. 확인한 것

`FPS.QuickSlotRuntime.Styles`: 네 디자인마다 칸 선택, 흐려짐, 다시 켜짐을 확인하고 화면을 저장한다. 콘솔 변수와 항상 표시 옵션, 겹칠 수 없는 아이템에 개수가 없는지도 본다.

`FPS.QuickSlotRuntime.Ammo`: 탄약 값, 이전 표시 숨김과 옵션, 퀵슬롯 디자인과 탄약 표시의 16가지 조합, 쉬는 상태, 적음, 빔, 투척 무기를 본다.

`FPS.QuickSlotRuntime.LongAmmo`: 이름이 길거나 탄창이 큰 무기(화염방사기, 로켓 발사기)와 탄약이 없는 근접 무기를 본다.

`FPS.QuickSlotRuntime.Scroll`: 마우스 휠 입력을 넣어 위는 이전 칸, 아래는 다음 칸이 되는지 본다.

```
UnrealEditor-Cmd <프로젝트> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<임시 폴더> -RenderOffscreen -QuickSlotShots=<저장 폴더> -ExecCmds="Automation RunTests FPS.QuickSlotRuntime; Quit"
```

## 7. 남은 확인

1. 직접 플레이할 때의 느낌. 흐려지는 시간과 크기
2. 에디터 디자이너 화면의 미리보기
3. 16:9가 아닌 화면 비율
4. 패키징한 빌드
