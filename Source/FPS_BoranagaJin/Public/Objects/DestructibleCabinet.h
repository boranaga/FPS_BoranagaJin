#pragma once

#include "CoreMinimal.h"
#include "Objects/DestructibleDoor.h"
#include "DestructibleCabinet.generated.h"

class AController;
class ACharacterPlayer;
class UArrowComponent;
class UPickupMotionComponent;

UENUM(BlueprintType)
enum class ECabinetSequence : uint8
{
	None,
	Entering,
	Exiting
};

/**
 * 플레이어가 안으로 들어갈 수 있는 캐비넷.
 *
 * 상호작용 한 번으로 이어지는 동작:
 *   들어가기: 문 열기 -> 안으로 이동 -> 문 쪽으로 회전 -> 문 닫기
 *   나오기  : 문 열기 -> 안쪽으로 회전 -> 뒷걸음으로 나오기 -> 문 닫기 (들어가기의 역순)
 * 문을 열고 닫기 전에 손잡이 앞으로 다가가 손으로 잡는다. 손의 모션은 UPickupMotionComponent가 재생한다.
 * 동작이 끝나면 캐비넷 안에서도 이동과 시점 회전이 자유롭다.
 *
 * 배치 기준: 액터 원점은 문턱 중앙의 바닥, +X는 캐비넷 바깥(정면)이다.
 * 문은 부모의 DoorPivot/IntactMesh를, 몸체는 CabinetMesh를 사용한다.
 * CabinetMesh의 콜리전은 속이 비어 있어야 플레이어가 안에 들어갈 수 있다.
 */
UCLASS(HideCategories = ("Door|Control Panel"))
class FPS_BORANAGAJIN_API ADestructibleCabinet : public ADestructibleDoor
{
	GENERATED_BODY()
public:
	ADestructibleCabinet();

	/** This door has its own way of opening. */
	virtual bool SupportsControlPanel() const override { return false; }

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnAfterLoad() override;

	/** 방의 비상 잠금은 무시한다. 잠기면 안에 있는 플레이어가 갇힌다. */
	virtual void SetDoorOpen(bool bOpen) override;

	virtual void Interact_Implementation(AActor* Interactor) override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual FText GetInteractionText_Implementation(AActor* Interactor) const override;

	/** 문 구멍의 높이를 실행 중에 바꾼다. 액터 원점에서 잰 두 묶음의 중심이다. */
	UFUNCTION(BlueprintCallable, Category = "Cabinet|Vent")
	void SetVentHeights(float NewUpperHeight, float NewLowerHeight);

	/** 두 지점을 잇는 선이 문의 구멍 묶음을 지나는지 검사한다. 구멍은 보이기만 하고 콜리전은 막혀 있어 선 검사로는 알 수 없다. */
	bool IsLineThroughVent(const FVector& Start, const FVector& End) const;

	UFUNCTION(BlueprintPure, Category = "Cabinet")
	ECabinetSequence GetCurrentSequence() const { return Sequence; }

	/** 액터 중심이 InteriorVolume 안에 있는지 검사한다. 문의 상태와는 무관하다. */
	UFUNCTION(BlueprintPure, Category = "Cabinet")
	bool IsActorInside(const AActor* Actor) const;
	/** 지점이 내부 공간 안에 있는지 검사한다. Margin만큼 넓혀서 볼 수 있다. */
	bool ContainsPoint(const FVector& Point, float Margin = 0.f) const;
	/** 지점을 내부에 포함하는 캐비넷. 없으면 nullptr */
	static ADestructibleCabinet* FindAt(const UWorld* World, const FVector& Point, float Margin);

	// ---- Enemy (Docs/EnemyAI_Design.md 12.40) ----

	/** 안쪽에서 바깥쪽을 향하는 수평 방향 */
	FVector GetOutwardDirection() const;
	/** 앞면을 따라 경첩에서 손잡이 쪽을 향하는 수평 방향 */
	FVector GetFreeSideDirection() const;
	FVector GetInsideLocation() const;
	FVector GetOutsideHandleLocation() const;
	/** 문이 닫혀 있을 때의 바깥 손잡이 위치 */
	FVector GetClosedHandleLocation() const;
	/** 안의 플레이어를 끌어내 세울 자리(캡슐 중심). 막혀 있으면 false. Puller는 비켜설 것이므로 무시한다. */
	bool FindPullOutLocation(ACharacterPlayer* Player, float Distance, const AActor* Puller, FVector& OutLocation) const;
	/** 한 번에 한 Enemy만 살펴본다. */
	bool ReserveForEnemy(AActor* InEnemy);
	void ReleaseEnemy(const AActor* InEnemy);

protected:
	virtual void BreakObject(const FVector& HitLocation, const FVector& HitDirection) override;
	virtual float GetDoorInterpSpeed() const override;

	/** 캐비넷 몸체. 문이 부서져도 남는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<UStaticMeshComponent> CabinetMesh;

	/** 캐비넷 내부 공간. 안/밖 판정에만 쓰며 충돌하지 않는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<UBoxComponent> InteriorVolume;

	/** 들어간 뒤 서는 위치(발 기준). 화살표 방향은 쓰지 않는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<UArrowComponent> InsidePoint;

	/** 들어가기 직전과 나온 뒤 서는 위치(발 기준). 문이 열리는 반경보다 멀리 둔다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<UArrowComponent> OutsidePoint;

	/** 바깥에서 잡는 지점. 문과 함께 움직인다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<USceneComponent> OutsideHandle;

	/** 안에서 잡는 지점. 열린 문은 멀리 있으므로 경첩에 가까울수록 손이 잘 닿는다. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Cabinet|Component")
	TObjectPtr<USceneComponent> InsideHandle;

	/** 손이 실제로 잡는 지점. 동작 중에 손잡이와 문 끝 사이를 옮겨 다닌다. */
	UPROPERTY()
	TObjectPtr<USceneComponent> HandPoint;

	/** false: 문이 저절로 열리고 닫힌다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand")
	bool bUseHandMotion = true;

	/** 두 손잡이의 위치를 문 메시의 크기에서 계산한다. 직접 배치하려면 끈다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand")
	bool bAutoPlaceHandles = true;

	/** 액터 원점에서 잰 손잡이 높이 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand", meta = (EditCondition = "bAutoPlaceHandles", Units = "cm"))
	float HandleHeight = 115.f;

	/** 손잡이를 잡을 때 손잡이와 플레이어 중심의 수평 거리. 팔이 닿으려면 60 이하여야 한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand", meta = (ClampMin = "30.0", ClampMax = "60.0", Units = "cm"))
	float HandleStandDistance = 45.f;

	/** 손으로 움직이는 문이 제 속도에 도달하는 시간. 0이면 처음부터 가장 빠르다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand", meta = (ClampMin = "0.0", Units = "s"))
	float DoorRampTime = 0.9f;

	/** 앞으로 걸어 나온 뒤(bBackOutOnExit=false) 돌아서서 손으로 문을 닫는다. false: 등 뒤에서 문이 저절로 닫힌다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet|Hand", meta = (EditCondition = "bUseHandMotion && !bBackOutOnExit"))
	bool bTurnBackToCloseDoor = true;

	/** 문 위쪽 구멍 묶음의 중심 높이(액터 원점 기준). 구멍 뚫린 문 메시(SM_Furn_SteelLocker_DoorL_Vent)에서만 쓴다. 기본값은 선 플레이어의 눈높이다. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cabinet|Vent", meta = (Units = "cm"))
	float UpperVentHeight = 160.f;

	/** 문 아래쪽 구멍 묶음의 중심 높이(액터 원점 기준) */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Cabinet|Vent", meta = (Units = "cm"))
	float LowerVentHeight = 31.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet", meta = (ClampMin = "1.0", Units = "cm/s"))
	float SequenceMoveSpeed = 180.f;

	/** 초당 회전 각도 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet", meta = (ClampMin = "1.0"))
	float SequenceTurnSpeed = 240.f;

	/** true: 안쪽으로 돌아 뒷걸음으로 나온다(들어가기의 정확한 역순). false: 문을 본 채 앞으로 걸어 나온다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet")
	bool bBackOutOnExit = true;

	/** 안에서는 시선이 문 방향에서 이 각도 이내일 때만 나갈 수 있다. 나머지 방향은 아이템 줍기에 양보한다. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet", meta = (ClampMin = "0.0", ClampMax = "180.0", Units = "deg"))
	float ExitViewHalfAngle = 60.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet")
	FText EnterInteractionText = NSLOCTEXT("Cabinet", "Enter", "들어가기");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cabinet")
	FText ExitInteractionText = NSLOCTEXT("Cabinet", "Exit", "나오기");

private:
	enum class EStep : uint8 { ReachToOpen, OpenDoor, Move, Turn, ReachToClose, CloseDoor };

	bool StartSequence(ACharacterPlayer* Player, ECabinetSequence NewSequence);
	/** 조작을 플레이어에게 돌려준다. 정상 종료와 중단에 공통으로 쓴다. */
	void StopSequence();
	bool IsSequenceValid() const;
	void StartStep(EStep NewStep);
	void AdvanceStep();
	/** 현재 단계의 이동과 회전을 적용하고, 둘 다 끝났으면 true를 반환한다. */
	bool UpdatePlayerPose(float DeltaTime);
	/** 문이 원하는 상태로 완전히 멈췄거나 부서졌으면 true. 아니면 문을 움직인다. */
	bool DriveDoor(bool bOpen);

	TWeakObjectPtr<AActor> SearchingEnemy;

	/** 지점 아래의 바닥에 플레이어를 세웠을 때의 캡슐 중심 */
	FVector GetStandingLocation(ACharacterPlayer* Player, const USceneComponent* Point) const { return GetStandingLocation(Player, Point->GetComponentLocation()); }
	FVector GetStandingLocation(ACharacterPlayer* Player, const FVector& Location) const;

	void PlaceHandles();
	/** 두 높이를 문 머티리얼에 전달해 구멍을 옮긴다. 문을 벗어나거나 서로 겹치는 값은 가장 가까운 위치로 맞춘다. */
	void PlaceVents();
	/** 두 구멍 묶음의 현재 중심. IntactMesh 기준이며, 구멍이 없는 문이면 비어 있다. */
	TArray<FVector, TInlineAllocator<2>> VentCenters;
	/** 이번 동작에서 손을 쓸 수 있으면 플레이어의 모션 컴포넌트 */
	UPickupMotionComponent* GetHandMotion() const;
	bool IsPlayerInside() const;
	/** 바깥 면이 플레이어에게서 돌아서면 손잡이 대신 문 끝을 잡게 한다. 그러지 않으면 손이 문을 뚫는다. */
	void UpdateHandPoint();
	/** 손잡이에 손이 닿고 움직이는 문에 닿지 않는 위치 */
	FVector GetHandleStandLocation() const;
	/** 손잡이가 화면에 보이도록 조금 돌린 시선 */
	FRotator GetHandleView(const FRotator& Base) const;
	/** 손을 쓰는 단계의 이동과 회전 */
	bool UpdateHandPose(float DeltaTime);
	bool CanStandAt(ACharacterPlayer* Player, const FVector& Location, const AActor* Ignored = nullptr) const;
	/** 캐비넷 자신을 제외한 장애물이 경로를 막는지 검사한다. */
	bool IsPathClear(ACharacterPlayer* Player, const FVector& Start, const FVector& End, const AActor* Ignored = nullptr) const;

	UPROPERTY(VisibleInstanceOnly, Transient, Category = "Cabinet")
	ECabinetSequence Sequence = ECabinetSequence::None;

	EStep Step = EStep::OpenDoor;
	TWeakObjectPtr<ACharacterPlayer> SequencePlayer;
	TWeakObjectPtr<AController> SequenceController;

	float StepElapsed = 0.f;
	/** 이번 단계의 문을 손으로 움직인다. */
	bool bHandStep = false;
	bool bHandInside = false;
	/** DoorPivot 기준으로 잰 문 끝(경첩 반대쪽) */
	FVector DoorEdge = FVector::ZeroVector;
	float DoorElapsed = 0.f;
	FVector MoveStart = FVector::ZeroVector;
	FVector MoveTarget = FVector::ZeroVector;
	FRotator TurnStart = FRotator::ZeroRotator;
	FRotator TurnTarget = FRotator::ZeroRotator;
};
