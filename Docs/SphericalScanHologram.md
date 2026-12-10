# 구형 레이 스캔과 홀로그램

## 레벨에 배치하기

1. C++ 클래스 `SphericalScanDetector`와 `ScanHologram`을 레벨에 하나씩 배치한다. 외형과 파괴 연출을 지정하려면 각 클래스의 Blueprint 자식을 만든 뒤, 상속된 `IntactMesh`와 `BrokenMesh` 또는 `FracturedMesh`를 설정한다.
2. 탐지기 Blueprint의 Components에서 `ScanOrigin`을 원하는 스캔 시작 위치에 둔다. 한 지점에서 모든 방향으로 레이를 발사하므로 주변 벽 등의 충돌체 내부에 스캔 원점을 두지 않는다. 탐지기 자신의 컴포넌트는 자동으로 제외된다.
3. 레벨의 홀로그램을 선택하고 Details → Hologram → **Detector**의 스포이드로 배치된 탐지기를 지정한다. 여러 홀로그램에 같은 탐지기를 연결할 수 있다. 두 액터를 같은 레벨에 배치하는 구성을 기준으로 한다.
4. 홀로그램 Blueprint의 Components에서 `PointInstances`를 움직이거나 회전해 투영 원점과 방향을 정한다. 가령 받침대에서 60 cm 위에 띄우려면 상대 위치 Z를 60으로 설정한다. 점 메시와 머티리얼은 해당 컴포넌트에서 바꿀 수 있다. 기본값은 엔진의 Sphere와 프로젝트의 파란색 레이더 머티리얼이다.
5. Play In Editor를 실행한다. 탐지 범위 안에서 스캔 채널에 **Block** 또는 **Overlap**으로 응답하는 벽·바닥·오브젝트의 충돌점이 홀로그램에 표시된다. 홀로그램 본체가 스캔에 포함되는 것을 피하려면 탐지기의 **Ignored Actors**에 추가한다.

플레이 중 Blueprint에서 `SetDetector`를 호출하면 연결을 교체할 수 있다. `None`을 전달하면 연결을 해제하고 점을 지운다.

## 설정

| 액터 | 설정 | 기본값 | 동작 |
| --- | --- | --- | --- |
| SphericalScanDetector | Ray Count | 1024 | 한 번의 스캔에 발사하는 레이 수. 코드에서 1~8192로 제한한다. |
| SphericalScanDetector | Scan Range | 2000 cm | 스캔 원점에서 레이의 최대 길이 |
| SphericalScanDetector | Scan Interval | 0.25초 | 최초 1회 스캔 후 반복하는 간격. 최솟값은 0.05초다. |
| SphericalScanDetector | Scan Channel | Visibility | 이 채널에 Block 또는 Overlap으로 응답하는 컴포넌트의 충돌점을 수집한다. Ignore 응답은 제외한다. |
| SphericalScanDetector | Trace Complex | 꺼짐 | 켜면 복합 충돌을 사용한다. 단순 충돌로 놓치는 세부 형상이 필요할 때 조정한다. |
| SphericalScanDetector | Ignored Actors | 비어 있음 | 조사에서 제외할 레벨 액터 목록 |
| ScanHologram | Detector | 비어 있음 | 표시할 탐지기 레벨 인스턴스 |
| ScanHologram | Projection Scale | 0.05 | 점 사이 거리의 배율. 2000 cm 떨어진 충돌점은 투영 원점에서 100 cm 떨어진 곳에 표시된다. |
| ScanHologram | Point Diameter | 1.5 cm | 표시용 점의 지름. 점 사이 거리의 배율과 독립적이다. |

## 스캔과 투영

- `ASphericalScanDetector`는 Fibonacci sphere 방식으로 샘플의 높이를 균등하게 나누고 방향마다 방위각을 약 137.5°씩 증가시킨다. 이 방식은 구면 전체에 레이 방향을 고르게 분산시킨다. 방향 배열은 플레이 시작 시 한 번 계산한다.
- 각 방향에 `ScanOrigin`의 회전을 적용한 뒤 `LineTraceMultiByChannel`로 `ScanRange` 끝까지 추적한다. 탐지기 쿼리에 `FCollisionResponseParams(ECR_Overlap)`를 전달해 Block 응답을 이 쿼리 안에서만 Overlap으로 처리한다. 따라서 가까운 벽 뒤에 있는 별도 충돌체의 히트도 같은 레이로 수집할 수 있다. 오브젝트의 충돌 프리셋과 다른 시스템의 트레이스에는 각각 설정된 응답이 적용된다.
- `LineTraceMultiByChannel`의 반환값은 블로킹 히트의 유무를 나타낸다. 탐지기는 결과 배열을 직접 순회해 Overlap으로 반환된 히트도 수집한다. 각 `ImpactPoint`는 점 하나가 되며, `bStartPenetrating`이 참인 결과는 제외한다. 수집 밀도는 레이 분포와 실제 충돌 지오메트리에 따라 달라진다. 하나의 충돌체에 진입하는 면과 빠져나가는 면을 모두 표현하려면 별도의 표면 샘플링이 필요할 수 있다.
- 충돌점에서 원점을 뺀 뒤 `ScanOrigin`의 역회전을 적용해 스캔 원점 기준의 로컬 오프셋을 구한다. `AScanHologram`은 이 오프셋에 `ProjectionScale`을 곱해 `PointInstances`의 로컬 위치로 사용한다. 두 액터의 월드 위치가 달라도 홀로그램은 투영 원점을 기준으로 배치된다.
- 모든 점은 충돌과 그림자가 없는 `InstancedStaticMeshComponent` 한 개에 들어간다. 점 개수가 같으면 기존 인스턴스의 Transform을 일괄 갱신한다. 같은 탐지기를 참조하는 홀로그램은 탐지기가 끝낸 스캔 결과를 공유한다. 기본 설정에서는 탐지기 한 대가 스캔마다 멀티 라인 트레이스를 1024회 실행한다. 레이 하나에서 여러 점을 얻을 수 있으므로 실제 표시 점 수는 레이 수보다 많을 수 있다. 프레임이 밀려도 반복 타이머가 한 프레임에 스캔을 여러 번 실행하지 않도록 설정했다.
- 두 액터 모두 `ADestructibleObject`의 내구도, 메시 교체 및 파괴 효과를 사용한다. 탐지기가 파괴되면 스캔을 중지하고 연결된 점을 즉시 지운다. 홀로그램이 파괴되면 해당 출력만 지우며, 다른 홀로그램은 계속 갱신된다. `RestoreDestructibleObject`와 세이브 로드 이후에는 내구도 상태에 따라 동작을 다시 맞춘다. 레벨에서 지정한 링크가 기본 매핑이며, 런타임 매핑 변경과 점 데이터는 세이브에 기록하지 않는다.

## PIE 확인 절차

1. 충돌이 있는 바닥과 벽 주변에 탐지기를 놓고 떨어진 위치에 홀로그램을 배치한다. `Detector`를 지정한 뒤 플레이해 바닥과 벽의 형태가 투영되는지 확인한다.
2. 멀티 히트를 확인하려면 `Ray Count`를 1로 설정하고 `ScanOrigin`의 월드 회전을 `(0, 0, 0)`으로 둔다. 이 설정에서는 레이가 월드 +X 방향으로 나간다. 스캔 범위 안의 같은 직선 위에 서로 떨어진 큐브 두 개를 놓고, 두 큐브 모두 스캔 채널에 Block으로 응답하게 설정한다. PIE에서 거리 차이가 있는 점 두 개가 표시되는지 확인한다.
3. 앞 큐브를 Overlap으로 바꿔 두 점이 계속 표시되는지 확인한다. 이어 앞 큐브를 Ignore로 바꿔 뒤 큐브의 점만 표시되는지 확인한다. `Projection Scale`을 낮춰 실행하면 점 사이 거리는 줄고 점의 지름은 같은지 확인한다.
4. 같은 탐지기에 홀로그램을 두 대 연결한다. 홀로그램 한 대를 파괴하면 그 출력만 사라지고, 탐지기를 파괴하면 연결된 출력이 모두 사라지는지 확인한다.
5. 각 액터를 복원하거나 파괴 상태로 저장한 뒤 불러와 현재 파괴 상태에 맞게 출력되는지 확인한다.
