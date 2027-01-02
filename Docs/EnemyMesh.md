# Enemy 메쉬 (SK_Enemy_Gaunt)

2027-01-01. `BP_EnemyMonster_B`의 메쉬를 `SK_Monster_B`에서 사진을 참고해 새로 만든 `SK_Enemy_Gaunt`로 바꾼 기록이다.

![새 메쉬](Images/EnemyGauntMesh.png)

왼쪽은 참고 사진의 자세를 Blender에서 재현한 그림이고, 가운데와 오른쪽은 언리얼에서 찍은 기본 자세와 얼굴이다.

## 1. 에셋

폴더: `Content/BORANAGA/Enemy/Mesh/Gaunt`

| 에셋 | 내용 |
|---|---|
| `SK_Enemy_Gaunt` | 삼각형 약 9만 개, 머티리얼 슬롯 `Skin`, `Eye`. LOD는 하나뿐이다 |
| `PA_Enemy_Gaunt` | 피직스 에셋. 바디 22개. 머리, 목, 발가락 바디가 새로 생겼고 등의 작은 팔 바디는 없다 |
| `M_Enemy_Gaunt` | 피부. `Brightness`(밝기), `RoughnessScale`(거칠기) 파라미터 |
| `M_Enemy_Gaunt_Eye` | 눈. `Brightness`, `Roughness` 파라미터 |
| `T_Enemy_Gaunt_D / N / ORM` | 4096 색, 노멀, 음영(R)·거칠기(G) |

## 2. 이전 메쉬와 다른 점

- 스켈레톤은 그대로 `SKEL_Monster_10_Skeleton`이다. 애니메이션, `ABP_EnemyAnimInstance`, 본 이름을 쓰는 코드를 그대로 쓴다.
- 팔이 길다(메쉬 단위). 위팔 28.8 → 37cm, 아래팔 24.3 → 37cm, 손가락 마디 약 1.1~1.7배. 어깨 폭은 좁아졌다. 본의 방향은 같다.
- 머리와 목이 생겼다. 이전 메쉬에는 피부가 없었다.
- 등의 작은 팔, 뿔, 사슬, 바지가 없다. `u_` 본은 남아 있지만 보이지 않고 맞지도 않는다.
- 블루프린트의 크기(1.5배), 캡슐, 공격 거리와 피해량은 바꾸지 않았다.

## 3. 코드 변경

- `EnemyAnimInstance.cpp`의 `LiftHands`: 웅크리면 긴 손가락이 바닥 아래로 약 24cm 들어갔다. 가장 낮은 손끝을 바닥 위로 올리고 팔꿈치를 바깥으로 굽힌다.
- `EnemyBase.cpp`의 `BeginPlay`: Enemy의 메쉬가 `Player` 채널을 무시한다. 플레이어는 캡슐만 막는다. 이전에는 메쉬도 막아서, 길어진 팔이나 머리에 사다리를 오르는 플레이어가 끼었다. 총알 판정은 그대로다.
- `EnemyHitReactionTests.cpp`: 등의 작은 팔에 바디가 없는 메쉬에서는 그 팔을 쏘는 검사를 건너뛴다.

## 4. 되돌리기

`BP_EnemyMonster_B` > `Mesh` > `Skeletal Mesh Asset`을 `SK_Monster_B`로 바꾸면 된다. 이전 메쉬는 지우지 않았다.

## 5. 다시 만들기

모양은 `Tools/EnemyMesh/gaunt_shape.py`의 수식이다. `ENEMY_MESH_FILES`에 작업 폴더를 지정하고 순서대로 실행한다. 스켈레톤은 언리얼에서 내보낸 `fbx/SK_Monster_B.fbx`를 읽는다.

1. `python make_surface.py`
2. `blender -b --factory-startup -P rig_blender.py`
3. `python bake_textures.py 4096`
4. `blender -b --factory-startup -P export_fbx_blender.py`
5. 언리얼에서 `import_enemy_mesh.py`, 처음이면 `use_enemy_mesh.py`

피직스 에셋은 스크립트가 만들지 않는다. 관절 위치를 바꾸면 `PA_Enemy_Gaunt`의 캡슐도 손으로 맞춰야 한다.

## 6. 남은 일

- PIE에서 움직임, 크기, 어두운 곳에서의 보임을 직접 확인하지 않았다.
- LOD가 없다. 여러 마리가 나올 때의 성능은 재지 않았다.
- 얼굴 본이 없어 입과 눈은 움직이지 않는다.
