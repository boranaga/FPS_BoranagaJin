[← 목차로 돌아가기](../PlayerAnimInstance_Math.md)

# 2. 좌표계

## 2.1 언리얼의 기본 규칙

언리얼은 **왼손 좌표계**(Left-handed Coordinate System)를 쓰고, 단위는 cm다. X가 앞, Y가 오른쪽, Z가 위다.

`FRotator`의 부호는 다음과 같다.

| 값 | +10° 회전의 결과 | 의미 |
|---|---|---|
| Pitch | X축이 (0.985, 0, 0.174)로 이동 | 앞쪽이 위로 들린다 |
| Yaw | X축이 (0.985, 0.174, 0)로 이동 | 오른쪽으로 돈다 |
| Roll | Z축이 (0, 0.174, 0.985)로 이동 | 위쪽이 오른쪽으로 기운다 |

![Pitch, Yaw, Roll의 부호](Images/05_rotator_signs.png)

`FQuat(축, 각도)`의 부호는 이와 다르다. Z축은 Yaw와 같지만, **Y축의 양수 회전은 Pitch의 반대, X축의 양수 회전은 Roll의 반대**다. 이 코드는 두 방식을 모두 쓰므로 [6.5절](06_HandPositionSpring.md#65-위치-변화에-따른-손의-회전)을 읽을 때 주의해야 한다.

## 2.2 이 코드에서 쓰는 공간

| 공간 | 기호 | 원점(Origin)과 축(Axis) | 쓰이는 곳 |
|---|---|---|---|
| World | $W$ | 레벨 원점 | 엔진에서 받는 모든 Transform |
| Actor | $A$ | 캐릭터 캡슐. 좌우로만 돈다 | 손 위치 스프링의 축 |
| Camera | $V$ | 카메라. X 앞, Y 오른쪽, Z 위 | 스웨이, 달리기, 맨손의 오프셋 |
| Component | $C$ | 팔 메시(`ArmMesh`)의 원점 | **최종 출력, FABRIK 입력** |
| Hand | $H$ | `hand_r` 본 | 반동, 무기 피벗(Pivot) |
| Sight | $S$ | 무기의 `Aim` 소켓 | ADS 정렬 |

부착 관계는 다음과 같다.

```text
Capsule (Actor)
 └─ Camera          위치 (0, 0, 70), 컨트롤러 회전을 따름
     └─ ArmMesh     위치 (10, 0, -168), Yaw -90°
         └─ hand_r → 무기 → Aim, LeftHand 소켓
```

팔 메시가 카메라의 자식이므로 **카메라를 돌려도 카메라와 Component 사이의 관계는 변하지 않는다.**

## 2.3 스켈레톤과 Component 축

팔 메시(`SK_Sci_Fi_Cyborg_11_arms_UE5`)의 레퍼런스 포즈를 실제 본 위치로 그린 그림이다. 화면에는 팔만 보이지만 스켈레톤에는 전신의 본이 들어 있다. 보조 본(twist, corrective)과 IK 본은 생략했다.

![스켈레톤과 Component 축](Images/01_skeleton.png)

원점은 두 발 사이의 `root`다. 캐릭터는 +Y를 바라보고, 왼팔이 +X, 오른팔이 -X 쪽에 있다.

## 2.4 팔 본의 로컬 축

본마다 자기 축이 있다. [8.3절](08_ArmRecoil.md#83-손-기준으로-합성)처럼 손 기준으로 값을 더할 때는 아래 그림의 `hand_r` 축을 따른다.

![팔 본의 로컬 축](Images/02_arm_bone_axes.png)

- 왼팔은 X축이 자식 본 쪽(손끝 방향)을, **오른팔은 X축이 부모 본 쪽(어깨 방향)을** 향한다. 그래서 왼손의 로컬 이동 값을 오른손에 쓰려면 부호를 바꿔야 한다. 이유는 [18.10절](18_LinearTransformation.md#1810-왼팔과-오른팔의-축)에 있다.
- 팔을 앞으로 뻗어 총을 들면 `hand_r`의 +X는 화면 뒤쪽을 향한다. 반동의 X 값이 양수일 때 총이 뒤로 밀리는 이유다.
- 본 사이의 길이는 위팔 31.1cm, 아래팔 32.3cm다.

## 2.5 Component와 Camera의 변환

팔 메시가 Yaw -90°로 붙어 있어서 두 공간의 축이 다르다.

| Component 축 | 화면에서의 방향 | Camera 축으로는 |
|---|---|---|
| +X | 왼쪽 | -Y |
| +Y | 앞 | +X |
| +Z | 위 | +Z |

수식으로 쓰면 다음과 같다.

$$
\begin{pmatrix} x_V \\ y_V \\ z_V \end{pmatrix}
=
\begin{pmatrix} 0 & 1 & 0 \\ -1 & 0 & 0 \\ 0 & 0 & 1 \end{pmatrix}
\begin{pmatrix} x_C \\ y_C \\ z_C \end{pmatrix}
+
\begin{pmatrix} 10 \\ 0 \\ -168 \end{pmatrix}
$$

반대 방향은 $x_C = -y_V,\; y_C = x_V - 10,\; z_C = z_V + 168$이다. 즉 카메라는 Component 공간의 (0, -10, 168)에 있고 Yaw는 +90°다.

![Component 공간과 Camera 공간](Images/03_component_camera_space.png)

**예시.** 소총의 서기 자세 소켓은 Component 공간에서 (-17, 10, 140)이다. 카메라 기준으로 바꾸면 (20, 17, -28), 즉 화면에서 앞 20cm, 오른쪽 17cm, 아래 28cm다.

데이터 테이블의 손 위치는 Component 기준이고, 달리기나 스웨이 설정은 Camera 기준이다. **값을 조절할 때 어느 기준인지 먼저 확인해야 한다.**

---

이전: [1. 전체 흐름](01_Overview.md) | [목차](../PlayerAnimInstance_Math.md) | 다음: [3. 회전과 Transform 행렬](03_Rotation_Transform.md)
