# 퀵슬롯 HUD (UQuickSlotWidget)

퀵슬롯은 네 가지 디자인 중 하나로 그린다. 개발자가 `WBP_QuickSlot`에서 고른다.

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

## 2. 설정

| 속성 | 기본값 | 설명 |
|---|---|---|
| `bFadeWhenIdle` | 켜짐 | 끄면 항상 또렷하게 보인다 |
| `IdleDelay`, `IdleFadeTime` | 3초, 0.4초 | 아이템이 바뀌지 않고 이 시간이 지나면 흐려진다 |
| `IdleOpacity` | 0.3 | A와 D가 흐려졌을 때의 불투명도 |
| `Scale` | 1 | 전체 크기 |
| `SlotColor`, `HighlightColor`, `EquippedColor` | 휠과 같은 색 | 칸, 선택한 칸, 강조 선의 색 |
| `ItemIcons` | 16개 | 아이템별 퀵슬롯 아이콘 |
| `SilhouetteMaterial` | `M_QuickSlotSilhouette` | B와 C의 흰 실루엣. 비우면 컬러 아이콘을 그린다 |

칸을 고르거나, 아이템이 들어오거나 나가거나, 개수가 바뀌면 다시 또렷해진다.

## 3. 표시 내용

- 개수는 투척 무기에 항상 나오고, 다른 아이템은 2개 이상일 때 나온다.
- 손전등의 배터리가 적으면 주황색 막대, 다 쓰면 빨간 막대가 나온다.
- 이전에 칸 아래에 있던 PRIMARY 같은 종류 글자는 뺐다.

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

## 6. 확인한 것

`FPS.QuickSlotRuntime.Styles`: 네 디자인마다 칸 선택, 흐려짐, 다시 켜짐을 확인하고 화면을 저장한다. 콘솔 변수와 항상 표시 옵션도 본다.

```
UnrealEditor-Cmd <프로젝트> /Game/LevelS/Boranaga/LV_Boranaga_4 -game -userdir=<임시 폴더> -RenderOffscreen -QuickSlotShots=<저장 폴더> -ExecCmds="Automation RunTests FPS.QuickSlotRuntime; Quit"
```

## 7. 남은 확인

1. 직접 플레이할 때의 느낌. 흐려지는 시간과 크기
2. 에디터 디자이너 화면의 미리보기
3. 16:9가 아닌 화면 비율
4. 패키징한 빌드
