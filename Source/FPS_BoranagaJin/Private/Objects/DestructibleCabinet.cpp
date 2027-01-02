#include "Objects/DestructibleCabinet.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionComponent.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshSocket.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "Items/ItemPickUp.h"

DEFINE_LOG_CATEGORY_STATIC(LogCabinet, Log, All);

namespace
{
	// 바닥에 살짝 띄워 세운다. 이동 컴포넌트의 접지 허용 오차보다 작아야 한다.
	constexpr float FloorGap = 0.5f;
	// 이보다 낮은 턱은 경로를 막지 않는다.
	constexpr float PathStepHeight = 30.f;

	// 픽업의 트리거는 플레이어 채널을 막으므로 장애물에서 제외한다.
	FCollisionQueryParams MakePlayerQueryParams(const ACharacterPlayer* Player)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CabinetPlayer), false, Player);
		TArray<AActor*> Attached;
		Player->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		return Params;
	}
}

ADestructibleCabinet::ADestructibleCabinet()
{
	bRepairable = false;
	CabinetMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinetMesh"));
	CabinetMesh->SetupAttachment(SceneRoot);
	CabinetMesh->SetMobility(EComponentMobility::Movable);

	InteriorVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteriorVolume"));
	InteriorVolume->SetupAttachment(SceneRoot);
	InteriorVolume->SetRelativeLocation(FVector(-60.f, 0.f, 110.f));
	InteriorVolume->SetBoxExtent(FVector(60.f, 60.f, 110.f));
	InteriorVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteriorVolume->SetGenerateOverlapEvents(false);
	InteriorVolume->SetCanEverAffectNavigation(false);

	InsidePoint = CreateDefaultSubobject<UArrowComponent>(TEXT("InsidePoint"));
	InsidePoint->SetupAttachment(SceneRoot);
	InsidePoint->SetRelativeLocation(FVector(-60.f, 0.f, 0.f));

	OutsidePoint = CreateDefaultSubobject<UArrowComponent>(TEXT("OutsidePoint"));
	OutsidePoint->SetupAttachment(SceneRoot);
	OutsidePoint->SetRelativeLocation(FVector(120.f, 0.f, 0.f));

	OutsideHandle = CreateDefaultSubobject<USceneComponent>(TEXT("OutsideHandle"));
	OutsideHandle->SetupAttachment(DoorPivot);
	InsideHandle = CreateDefaultSubobject<USceneComponent>(TEXT("InsideHandle"));
	InsideHandle->SetupAttachment(DoorPivot);
	HandPoint = CreateDefaultSubobject<USceneComponent>(TEXT("HandPoint"));
	HandPoint->SetupAttachment(DoorPivot);

	InteractionVolume->SetBoxExtent(FVector(5.f, 50.f, 100.f));
	// 열린 문틈이 AI 시야를 막지 않게 한다. 열린 상태의 상호작용은 몸체 메시로 받는다.
	bInteractionVolumeActiveWhenOpen = false;
}

void ADestructibleCabinet::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	PlaceHandles();
	PlaceVents();
}

void ADestructibleCabinet::BeginPlay()
{
	// 레벨에 이미 배치된 액터는 실행 중에 OnConstruction이 다시 불리지 않는다. 부모가 문을 열어 두기 전에 계산한다.
	PlaceHandles();
	PlaceVents();
	Super::BeginPlay();
}

void ADestructibleCabinet::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Super::EndPlay(EndPlayReason);
	// 부모가 먼저 끝나야 사라지는 캐비넷이 상호작용 대상으로 다시 잡히지 않는다.
	StopSequence();
}

void ADestructibleCabinet::OnAfterLoad()
{
	StopSequence();
	Super::OnAfterLoad();
}

void ADestructibleCabinet::SetDoorOpen(bool bOpen)
{
	TGuardValue<bool> IgnoreLock(bEmergencyLocked, false);
	Super::SetDoorOpen(bOpen);
}

void ADestructibleCabinet::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	if (const ACharacterPlayer* Player = SequencePlayer.Get())
	{
		if (UPickupMotionComponent* Motion = Player->GetPickupMotionComponent()) Motion->ReleaseHandle();
	}
	// 부모는 파괴 시 Tick을 끄지만, 진행 중인 동작은 문 없이 끝까지 이어 간다.
	if (Sequence != ECabinetSequence::None) SetActorTickEnabled(true);
}

#pragma region Interaction

bool ADestructibleCabinet::IsActorInside(const AActor* Actor) const
{
	return IsValid(Actor) && ContainsPoint(Actor->GetActorLocation());
}

bool ADestructibleCabinet::ContainsPoint(const FVector& Point, float Margin) const
{
	if (!IsValid(InteriorVolume)) return false;
	const FTransform& Box = InteriorVolume->GetComponentTransform();
	// 배율이 있어도 여유는 월드 단위로 더한다.
	const FVector Local = Box.InverseTransformPositionNoScale(Point);
	const FVector Extent = InteriorVolume->GetScaledBoxExtent() + FVector(Margin);
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
}

ADestructibleCabinet* ADestructibleCabinet::FindAt(const UWorld* World, const FVector& Point, float Margin)
{
	// 나란히 놓인 캐비넷은 여유 범위가 겹치므로 가장 가까운 것을 고른다.
	ADestructibleCabinet* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (TActorIterator<ADestructibleCabinet> It(World); It; ++It)
	{
		if (!It->ContainsPoint(Point, Margin)) continue;
		const double Distance = FVector::DistSquared2D(Point, It->InteriorVolume->GetComponentLocation());
		if (Distance >= BestDistance) continue;
		BestDistance = Distance;
		Best = *It;
	}
	return Best;
}

bool ADestructibleCabinet::CanInteract_Implementation(AActor* Interactor) const
{
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(Interactor);
	if (bDestroyed || bIsMoving || Sequence != ECabinetSequence::None || !IsValid(DoorPivot) ||
		!IsValid(Player) || Player->IsDead()) return false;

	const FVector Outward = GetOutwardDirection();
	if (IsActorInside(Player))
	{
		const FVector View = Player->GetControlRotation().Vector().GetSafeNormal2D();
		return FVector::DotProduct(View, Outward) >= FMath::Cos(FMath::DegreesToRadians(ExitViewHalfAngle));
	}
	// 옆이나 뒤에서 몸체를 보고 상호작용하면 벽을 통과하게 되므로 정면에서만 허용한다.
	const FVector Doorway = (InsidePoint->GetComponentLocation() + OutsidePoint->GetComponentLocation()) * 0.5;
	return FVector::DotProduct(Player->GetActorLocation() - Doorway, Outward) > 0.0;
}

FText ADestructibleCabinet::GetInteractionText_Implementation(AActor* Interactor) const
{
	if (!CanInteract_Implementation(Interactor)) return FText::GetEmpty();
	return IsActorInside(Interactor) ? ExitInteractionText : EnterInteractionText;
}

void ADestructibleCabinet::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor)) return;
	StartSequence(Cast<ACharacterPlayer>(Interactor),
		IsActorInside(Interactor) ? ECabinetSequence::Exiting : ECabinetSequence::Entering);
}

#pragma endregion

#pragma region Sequence

bool ADestructibleCabinet::StartSequence(ACharacterPlayer* Player, ECabinetSequence NewSequence)
{
	UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	if (!IsValid(Movement) || !IsValid(Player->GetCapsuleComponent())) return false;

	const FVector Inside = GetStandingLocation(Player, InsidePoint);
	const FVector Outside = GetStandingLocation(Player, OutsidePoint);
	if (NewSequence == ECabinetSequence::Entering)
	{
		if (!CanStandAt(Player, Inside))
		{
			UE_LOG(LogCabinet, Warning, TEXT("%s: the player capsule does not fit at InsidePoint. Check CabinetMesh collision and InsidePoint."), *GetName());
			return false;
		}
		if (!IsPathClear(Player, Player->GetActorLocation(), Outside)) return false;
	}
	if (!IsPathClear(Player, Inside, Outside)) return false;
	if (!Movement->BeginScriptedMovement(this)) return false; // 공중, 대시, 다운 등

	Sequence = NewSequence;
	SequencePlayer = Player;
	SequenceController = Player->GetController();
	if (AController* Controller = SequenceController.Get()) Controller->SetIgnoreLookInput(true);
	// 손이 이번 프레임의 문 위치를 따라가게 한다.
	Player->GetArmMesh()->AddTickPrerequisiteActor(this);
	StartStep(EStep::ReachToOpen);
	SetActorTickEnabled(true);
	RefreshDoorInteraction(true);
	return true;
}

void ADestructibleCabinet::StopSequence()
{
	if (Sequence == ECabinetSequence::None) return;
	Sequence = ECabinetSequence::None;
	if (AController* Controller = SequenceController.Get()) Controller->SetIgnoreLookInput(false);
	if (ACharacterPlayer* Player = SequencePlayer.Get())
	{
		if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent()) Movement->EndScriptedMovement(this);
		if (UPickupMotionComponent* Motion = Player->GetPickupMotionComponent()) Motion->ReleaseHandle();
		if (USkeletalMeshComponent* Arms = Player->GetArmMesh()) Arms->RemoveTickPrerequisiteActor(this);
	}
	SequenceController.Reset();
	SequencePlayer.Reset();
	RefreshDoorInteraction(false);
}

bool ADestructibleCabinet::IsSequenceValid() const
{
	ACharacterPlayer* Player = SequencePlayer.Get();
	if (!IsValid(Player) || Player->GetController() != SequenceController.Get()) return false;
	// 텔레포트, 로드, 빙의 해제는 이동 권한을 회수한다.
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	return IsValid(Movement) && Movement->IsScriptedMovementDriver(this) && !Movement->IsIncapacitated();
}

void ADestructibleCabinet::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime); // 문 이동
	if (Sequence == ECabinetSequence::None) return;
	if (!IsSequenceValid())
	{
		StopSequence();
		return;
	}

	const bool bPoseDone = bHandStep ? UpdateHandPose(DeltaTime) : UpdatePlayerPose(DeltaTime);
	// 손잡이를 잡으러 가는 동안에는 문을 그대로 둔다.
	const bool bReaching = Step == EStep::ReachToOpen || Step == EStep::ReachToClose;
	if (!bReaching && bIsMoving) DoorElapsed += DeltaTime;
	const bool bDoorDone = bReaching || DriveDoor(Step != EStep::CloseDoor);
	if (bHandStep && !bReaching && bDoorDone)
	{
		if (UPickupMotionComponent* Motion = SequencePlayer->GetPickupMotionComponent()) Motion->ReleaseHandle();
	}
	if (bPoseDone && bDoorDone) AdvanceStep();

	// 부모는 문이 멈추면 Tick을 끈다.
	if (Sequence != ECabinetSequence::None) SetActorTickEnabled(true);
}

void ADestructibleCabinet::AdvanceStep()
{
	const bool bEntering = Sequence == ECabinetSequence::Entering;
	switch (Step)
	{
	case EStep::ReachToOpen: StartStep(EStep::OpenDoor); break;
	case EStep::OpenDoor: StartStep(bEntering ? EStep::Move : EStep::Turn); break;
	case EStep::Move: StartStep(bEntering ? EStep::Turn : EStep::ReachToClose); break;
	case EStep::Turn: StartStep(bEntering ? EStep::ReachToClose : EStep::Move); break;
	case EStep::ReachToClose: StartStep(EStep::CloseDoor); break;
	case EStep::CloseDoor: StopSequence(); break;
	}
}

void ADestructibleCabinet::StartStep(EStep NewStep)
{
	ACharacterPlayer* Player = SequencePlayer.Get();
	const bool bEntering = Sequence == ECabinetSequence::Entering;
	const FRotator Outward = GetOutwardDirection().Rotation();
	const FRotator Inward = (-GetOutwardDirection()).Rotation();

	// 잡기와 여닫기는 이어진 동작이다. 잡지 못했으면 문이 저절로 움직인다.
	const bool bDoorStep = NewStep == EStep::OpenDoor || NewStep == EStep::CloseDoor;
	bHandStep = bDoorStep && bHandStep && (Step == EStep::ReachToOpen || Step == EStep::ReachToClose);
	Step = NewStep;
	StepElapsed = 0.f;
	DoorElapsed = 0.f;
	MoveStart = MoveTarget = Player->GetActorLocation();
	TurnStart = TurnTarget = Player->GetControlRotation().GetNormalized();

	switch (Step)
	{
	case EStep::ReachToOpen:
	case EStep::ReachToClose:
	{
		const bool bOpening = Step == EStep::ReachToOpen;
		bHandInside = IsPlayerInside();
		const bool bStaysTurned = !bOpening && !bEntering && !bBackOutOnExit && !bTurnBackToCloseDoor && !bHandInside;
		UpdateHandPoint();
		MoveTarget = GetHandleStandLocation();
		if (!GetHandMotion() || bDestroyed || bIsOpen == bOpening || bStaysTurned || !IsPathClear(Player, MoveStart, MoveTarget))
		{
			StartStep(bOpening ? EStep::OpenDoor : EStep::CloseDoor);
			break;
		}
		TurnTarget = bHandInside ? Outward : Inward;
		bHandStep = true;
		break;
	}
	case EStep::OpenDoor: // 문이 열리는 동안 시작 자세를 잡는다.
		MoveTarget = GetStandingLocation(Player, bEntering ? OutsidePoint : InsidePoint);
		TurnTarget = bEntering ? Inward : Outward;
		break;
	case EStep::Move:
		MoveTarget = GetStandingLocation(Player, bEntering ? InsidePoint : OutsidePoint);
		TurnTarget = bEntering || bBackOutOnExit ? Inward : Outward; // 손잡이를 보던 시선이 걸으면서 돌아온다.
		// 문이 열리는 사이에 적 등이 길을 막았으면 움직이지 않고 문만 닫는다.
		if (!IsPathClear(Player, MoveStart, MoveTarget)) StartStep(EStep::ReachToClose);
		break;
	case EStep::Turn:
		TurnTarget = bEntering || !bBackOutOnExit ? Outward : Inward;
		break;
	case EStep::CloseDoor:
		if (bHandStep)
		{
			MoveTarget = GetStandingLocation(Player, bHandInside ? InsidePoint : OutsidePoint);
			TurnTarget = bHandInside ? Outward : Inward;
		}
		break;
	}
}

bool ADestructibleCabinet::UpdatePlayerPose(float DeltaTime)
{
	StepElapsed += DeltaTime;
	const auto GetAlpha = [this](double Amount, float Speed)
	{
		const double Duration = Amount / FMath::Max(Speed, 1.f);
		return Duration > KINDA_SMALL_NUMBER ? FMath::Clamp(StepElapsed / Duration, 0.0, 1.0) : 1.0;
	};

	const FRotator Delta = (TurnTarget - TurnStart).GetNormalized();
	const double MoveAlpha = GetAlpha(FVector::Dist(MoveStart, MoveTarget), SequenceMoveSpeed);
	const double TurnAlpha = GetAlpha(FMath::Max(FMath::Abs(Delta.Yaw), FMath::Abs(Delta.Pitch)), SequenceTurnSpeed);

	SequencePlayer->SetActorLocation(FMath::Lerp(MoveStart, MoveTarget, FMath::SmoothStep(0.0, 1.0, MoveAlpha)));
	if (AController* Controller = SequenceController.Get())
		Controller->SetControlRotation(TurnStart + Delta * FMath::SmoothStep(0.0, 1.0, TurnAlpha));
	return MoveAlpha >= 1.0 && TurnAlpha >= 1.0;
}

#pragma endregion

#pragma region Hand

void ADestructibleCabinet::PlaceHandles()
{
	const UStaticMesh* Door = IsValid(IntactMesh) ? IntactMesh->GetStaticMesh() : nullptr;
	if (!IsValid(DoorPivot)) return;
	DoorEdge = OutsideHandle->GetRelativeLocation();
	if (!Door) return;

	// 문 메시를 DoorPivot 기준의 바깥(Out), 옆(Side), 위로 나누어 본다.
	const FTransform Pivot = DoorPivot->GetComponentTransform();
	const FVector Out = GetOutwardDirection();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Out);
	FBox Box(ForceInit);
	for (int32 Corner = 0; Corner < 8; ++Corner)
	{
		const FBox Local = Door->GetBoundingBox();
		const FVector Point((Corner & 1) ? Local.Max.X : Local.Min.X, (Corner & 2) ? Local.Max.Y : Local.Min.Y, (Corner & 4) ? Local.Max.Z : Local.Min.Z);
		const FVector Offset = IntactMesh->GetComponentTransform().TransformPosition(Point) - Pivot.GetLocation();
		Box += FVector(Offset | Out, Offset | Side, Offset.Z);
	}

	constexpr double Margin = 12.0;	// 문 끝에서 손잡이까지
	constexpr double Gap = 4.0;		// 문 표면에서 손잡이까지
	const bool bFreeEndIsMax = FMath::Abs(Box.Max.Y) > FMath::Abs(Box.Min.Y);
	const double FreeEnd = bFreeEndIsMax ? Box.Max.Y - Margin : Box.Min.Y + Margin;
	const double HingeEnd = bFreeEndIsMax ? Box.Min.Y : Box.Max.Y;
	const double Height = FMath::Clamp(GetActorLocation().Z + HandleHeight - Pivot.GetLocation().Z, Box.Min.Z, Box.Max.Z);
	const auto Place = [&](USceneComponent* Handle, double OutOffset, double SideOffset)
	{
		Handle->SetWorldLocation(Pivot.GetLocation() + Out * OutOffset + Side * SideOffset + FVector(0.0, 0.0, Height));
	};
	const double EdgeSide = bFreeEndIsMax ? Box.Max.Y + 3.0 : Box.Min.Y - 3.0;
	if (!bAutoPlaceHandles)
	{
		// 직접 놓은 손잡이와 같은 높이에서 문 끝을 잡는다.
		Place(HandPoint, (Box.Min.X + Box.Max.X) * 0.5, EdgeSide);
		DoorEdge = HandPoint->GetRelativeLocation();
		DoorEdge.Z = OutsideHandle->GetRelativeLocation().Z;
		return;
	}
	Place(HandPoint, (Box.Min.X + Box.Max.X) * 0.5, EdgeSide);
	DoorEdge = HandPoint->GetRelativeLocation();
	Place(OutsideHandle, Box.Max.X + Gap, FreeEnd);
	// 열린 문의 끝은 안에서 손이 닿지 않는다.
	Place(InsideHandle, Box.Min.X - Gap, FMath::Lerp(HingeEnd, FreeEnd, 0.45));
}

void ADestructibleCabinet::SetVentHeights(float NewUpperHeight, float NewLowerHeight)
{
	UpperVentHeight = NewUpperHeight;
	LowerVentHeight = NewLowerHeight;
	PlaceVents();
}

void ADestructibleCabinet::PlaceVents()
{
	// 구멍 중심에서 묶음 끝까지의 절반 높이 7에 여유 1을 더한 값. 문 메시 기준이다.
	constexpr double HalfSize = 8.0;
	VentCenters.Reset();
	for (UStaticMeshComponent* Mesh : { IntactMesh, BrokenMesh })
	{
		const UStaticMesh* Door = IsValid(Mesh) ? Mesh->GetStaticMesh() : nullptr;
		const UStaticMeshSocket* Upper = Door ? Door->FindSocket(TEXT("VentUpper")) : nullptr;
		const UStaticMeshSocket* Lower = Door ? Door->FindSocket(TEXT("VentLower")) : nullptr;
		if (!Upper || !Lower) continue; // 구멍이 없는 문

		// BrokenMesh는 부서질 때 IntactMesh의 위치로 맞춰지므로 항상 IntactMesh로 계산한다.
		const FTransform& ToWorld = IntactMesh->GetComponentTransform();
		const auto ToMesh = [&](const UStaticMeshSocket* Socket, float Height)
		{
			FVector Point = ToWorld.TransformPosition(Socket->RelativeLocation);
			Point.Z = GetActorLocation().Z + Height;
			return ToWorld.InverseTransformPosition(Point).Z;
		};
		const FBox Box = Door->GetBoundingBox();
		const double UpperZ = FMath::Clamp(ToMesh(Upper, UpperVentHeight), Box.Min.Z + HalfSize * 3.0, Box.Max.Z - HalfSize);
		const double LowerZ = FMath::Clamp(ToMesh(Lower, LowerVentHeight), Box.Min.Z + HalfSize, UpperZ - HalfSize * 2.0);

		if (Mesh == IntactMesh)
		{
			VentCenters.Add(FVector(Upper->RelativeLocation.X, Upper->RelativeLocation.Y, UpperZ));
			VentCenters.Add(FVector(Lower->RelativeLocation.X, Lower->RelativeLocation.Y, LowerZ));
		}

		// 정점은 문 안에서 고정된 거리만 움직이므로 그림자를 매 프레임 다시 그릴 필요가 없다.
		Mesh->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
		Mesh->SetScalarParameterForDefaultCustomPrimitiveData(TEXT("VentUpperOffset"), UpperZ - Upper->RelativeLocation.Z);
		Mesh->SetScalarParameterForDefaultCustomPrimitiveData(TEXT("VentLowerOffset"), LowerZ - Lower->RelativeLocation.Z);
	}
}

bool ADestructibleCabinet::IsLineThroughVent(const FVector& Start, const FVector& End) const
{
	// 구멍 묶음의 절반 크기. make_locker_door_vent.py의 BAR_X0/X1, BAR_STEP, BAR_R와 같다. 문의 두께 방향은 메시의 Y다.
	constexpr double HalfWidth = 10.67;
	constexpr double HalfHeight = 6.5;
	if (bDestroyed || !IsValid(IntactMesh)) return false;

	const FTransform& ToWorld = IntactMesh->GetComponentTransform();
	const FVector A = ToWorld.InverseTransformPosition(Start);
	const FVector B = ToWorld.InverseTransformPosition(End);
	for (const FVector& Center : VentCenters)
	{
		if ((A.Y - Center.Y) * (B.Y - Center.Y) >= 0.0) continue; // 두 지점이 문의 같은 쪽에 있다.
		const FVector Point = FMath::Lerp(A, B, (Center.Y - A.Y) / (B.Y - A.Y));
		if (FMath::Abs(Point.X - Center.X) <= HalfWidth && FMath::Abs(Point.Z - Center.Z) <= HalfHeight) return true;
	}
	return false;
}

UPickupMotionComponent* ADestructibleCabinet::GetHandMotion() const
{
	const ACharacterPlayer* Player = SequencePlayer.Get();
	UPickupMotionComponent* Motion = bUseHandMotion && Player ? Player->GetPickupMotionComponent() : nullptr;
	return Motion && Motion->CanHoldHandle() ? Motion : nullptr;
}

bool ADestructibleCabinet::IsPlayerInside() const
{
	const FVector Location = SequencePlayer->GetActorLocation();
	return FVector::DistSquared2D(Location, InsidePoint->GetComponentLocation()) < FVector::DistSquared2D(Location, OutsidePoint->GetComponentLocation());
}

void ADestructibleCabinet::UpdateHandPoint()
{
	if (bHandInside)
	{
		HandPoint->SetRelativeLocation(InsideHandle->GetRelativeLocation());
		return;
	}
	const FVector Handle = OutsideHandle->GetRelativeLocation();
	// 문이 닫혀 있을 때의 바깥 방향은 문과 함께 돈다.
	const FTransform Closed = FTransform(FQuat::Identity, DoorPivot->GetRelativeLocation()) * DoorPivot->GetAttachParent()->GetComponentTransform();
	const FVector Out = DoorPivot->GetComponentQuat().RotateVector(Closed.InverseTransformVectorNoScale(GetOutwardDirection()));
	const double Side = (SequencePlayer->GetPawnViewLocation() - OutsideHandle->GetComponentLocation()) | Out;
	const double Edge = 1.0 - FMath::SmoothStep(5.0, 35.0, Side);
	// 문 모서리를 돌아서 넘어간다.
	const FVector Corner = (OutsideHandle->GetRelativeLocation() - InsideHandle->GetRelativeLocation()).GetSafeNormal2D() * 6.0 * FMath::Sin(UE_DOUBLE_PI * Edge);
	HandPoint->SetRelativeLocation(FMath::Lerp(Handle, DoorEdge, Edge) + Corner);
}

FVector ADestructibleCabinet::GetHandleStandLocation() const
{
	ACharacterPlayer* Player = SequencePlayer.Get();
	const USceneComponent* HomePoint = bHandInside ? InsidePoint : OutsidePoint;
	const FVector Handle = HandPoint->GetComponentLocation();
	const FVector Out = GetOutwardDirection();
	FVector Home = HomePoint->GetComponentLocation();
	if (!bHandInside && Step == EStep::ReachToOpen)
	{
		// 닫힌 문은 바깥쪽으로 열리므로 손잡이 정면에서 조금 옆, 경첩에서 먼 쪽에 선다.
		const FVector FromHinge = FVector::VectorPlaneProject(Handle - DoorPivot->GetComponentLocation(), Out).GetSafeNormal2D();
		Home = Handle + (Out * 4.0 + FromHinge) * 100.0;
	}
	const FVector Offset = FVector(Home.X - Handle.X, Home.Y - Handle.Y, 0.0).GetClampedToMaxSize(HandleStandDistance);
	FVector Location(Handle.X + Offset.X, Handle.Y + Offset.Y, HomePoint->GetComponentLocation().Z);
	if (bHandInside)
	{
		// 열린 문 쪽으로 다가가도 옆벽에 몸이 닿지 않는다.
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Out);
		const FVector Extent = InteriorVolume->GetScaledBoxExtent();
		const double HalfWidth = FMath::Abs(InteriorVolume->GetForwardVector() | Side) * Extent.X + FMath::Abs(InteriorVolume->GetRightVector() | Side) * Extent.Y;
		const double Limit = FMath::Max(HalfWidth - Player->GetCapsuleComponent()->GetScaledCapsuleRadius() - 2.0, 0.0);
		const double Lateral = (Location - InteriorVolume->GetComponentLocation()) | Side;
		Location += Side * (FMath::Clamp(Lateral, -Limit, Limit) - Lateral);
	}
	else
	{
		// 안쪽으로 열리는 문을 따라 들어가지 않는다. 손은 닿지 않게 되면 스스로 놓는다.
		constexpr double MinDistance = 45.0;
		Location += Out * FMath::Max(MinDistance - ((Location - DoorPivot->GetComponentLocation()) | Out), 0.0);
	}
	return GetStandingLocation(Player, Location);
}

FRotator ADestructibleCabinet::GetHandleView(const FRotator& Base) const
{
	// 손잡이를 화면 가운데에 두지 않는다. 시선은 손보다 덜 움직인다.
	const FRotator ToHandle = (HandPoint->GetComponentLocation() - SequencePlayer->GetPawnViewLocation()).Rotation();
	const double Yaw = FMath::Clamp(FMath::FindDeltaAngleDegrees(Base.Yaw, ToHandle.Yaw) * 0.6, -45.0, 45.0);
	return FRotator(FMath::Clamp(ToHandle.Pitch + 18.0, -35.0, 10.0), Base.Yaw + Yaw, 0.0);
}

bool ADestructibleCabinet::UpdateHandPose(float DeltaTime)
{
	ACharacterPlayer* Player = SequencePlayer.Get();
	UPickupMotionComponent* Motion = GetHandMotion();
	const bool bReaching = Step == EStep::ReachToOpen || Step == EStep::ReachToClose;
	StepElapsed += DeltaTime;

	UpdateHandPoint();

	// 손잡이를 놓으면 시선이 정면으로, 몸이 InsidePoint나 OutsidePoint로 돌아온다.
	const bool bHolding = !bDestroyed && Motion && Motion->IsHoldingHandle();
	const bool bLookAtHandle = !bDestroyed && (bReaching || bHolding);
	double MoveAlpha = 1.0;
	if (bReaching)
	{
		const double Duration = FVector::Dist(MoveStart, MoveTarget) / FMath::Max(SequenceMoveSpeed, 1.f);
		if (Duration > KINDA_SMALL_NUMBER) MoveAlpha = FMath::Clamp(StepElapsed / Duration, 0.0, 1.0);
		Player->SetActorLocation(FMath::Lerp(MoveStart, MoveTarget, FMath::SmoothStep(0.0, 1.0, MoveAlpha)));
	}
	else
	{
		// 문을 잡고 있는 동안에는 손이 닿는 거리를 유지하며 문을 따라 움직인다.
		const FVector Target = bHolding ? GetHandleStandLocation() : MoveTarget;
		const FVector Location = Player->GetActorLocation();
		const FVector Delta = (Target - Location) * FMath::Min(15.0 * DeltaTime, 1.0);
		const bool bArrived = FVector::DistSquared(Target, Location) < 1.0;
		Player->SetActorLocation(bArrived ? Target : Location + Delta.GetClampedToMaxSize(SequenceMoveSpeed * DeltaTime));
		if (!bArrived) MoveAlpha = 0.0;
	}
	bool bTurned = true;
	if (AController* Controller = SequenceController.Get())
	{
		const FRotator View = Controller->GetControlRotation().GetNormalized();
		const FRotator Target = bLookAtHandle ? GetHandleView(TurnTarget) : TurnTarget;
		const FRotator Delta = (Target - View).GetNormalized();
		const double Angle = FMath::Max(FMath::Abs(Delta.Yaw), FMath::Abs(Delta.Pitch));
		const double Turn = FMath::Min(Angle * FMath::Min(8.0 * DeltaTime, 1.0), static_cast<double>(SequenceTurnSpeed) * DeltaTime);
		bTurned = Angle < 0.5;
		Controller->SetControlRotation(bTurned ? Target : View + Delta * (Turn / Angle));
		if (bReaching) bTurned = Angle < 10.0; // 손을 뻗는 동안 마저 돌아본다.
	}

	// 열린 뒤에는 다음 단계가 지금 위치와 시선에서 이어진다.
	if (!bReaching) return Step == EStep::OpenDoor || (!bHolding && MoveAlpha >= 1.0 && bTurned);
	if (!Motion || bDestroyed) return true;
	if (!Motion->IsHoldingHandle())
	{
		if (MoveAlpha < 0.6 || !bTurned) return false;
		Motion->HoldHandle(HandPoint);
	}
	return MoveAlpha >= 1.0 && Motion->IsHandleGripped();
}

float ADestructibleCabinet::GetDoorInterpSpeed() const
{
	const float Speed = Super::GetDoorInterpSpeed();
	// 손이 움직이는 문은 천천히 출발하고, 끝에서 오래 끌지 않도록 계속 빨라진다.
	return bHandStep && DoorRampTime > 0.f ? Speed * FMath::Min((DoorElapsed + 0.02f) / DoorRampTime, 2.f) : Speed;
}

#pragma endregion

#pragma region Door

bool ADestructibleCabinet::DriveDoor(bool bOpen)
{
	if (bDestroyed) return true;
	if (bIsMoving) return false;
	if (bIsOpen == bOpen) return true;
	SetDoorOpenBy(bOpen, SequencePlayer.Get());
	return false;
}

#pragma endregion

#pragma region Placement

FVector ADestructibleCabinet::GetOutwardDirection() const
{
	const FVector Direction = (OutsidePoint->GetComponentLocation() - InsidePoint->GetComponentLocation()).GetSafeNormal2D();
	return Direction.IsNearlyZero() ? GetActorForwardVector() : Direction;
}

FVector ADestructibleCabinet::GetStandingLocation(ACharacterPlayer* Player, const FVector& Location) const
{
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	FCollisionQueryParams Params = MakePlayerQueryParams(Player);
	FVector Floor = Location;
	for (int32 Try = 0; Try < 8; ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0.0, 0.0, 50.0), Location - FVector(0.0, 0.0, 50.0),
			Capsule->GetCollisionObjectType(), Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))) break;
		// 움직이는 액터는 바닥이 아니다.
		if (Cast<AItemPickUp>(Hit.GetActor()) || Cast<APawn>(Hit.GetActor()))
		{
			Params.AddIgnoredActor(Hit.GetActor());
			continue;
		}
		if (!Hit.bStartPenetrating) Floor.Z = Hit.ImpactPoint.Z;
		break;
	}
	return Floor + FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight() + FloorGap);
}

FVector ADestructibleCabinet::GetInsideLocation() const { return InsidePoint->GetComponentLocation(); }

FVector ADestructibleCabinet::GetOutsideHandleLocation() const { return OutsideHandle->GetComponentLocation(); }

FVector ADestructibleCabinet::GetClosedHandleLocation() const
{
	const USceneComponent* Parent = DoorPivot->GetAttachParent();
	const FTransform Closed = FTransform(FQuat::Identity, DoorPivot->GetRelativeLocation(), DoorPivot->GetRelativeScale3D()) * (Parent ? Parent->GetComponentTransform() : GetActorTransform());
	return Closed.TransformPosition(OutsideHandle->GetRelativeLocation());
}

FVector ADestructibleCabinet::GetFreeSideDirection() const
{
	const FVector Side = FVector::CrossProduct(FVector::UpVector, GetOutwardDirection());
	return ((GetClosedHandleLocation() - DoorPivot->GetComponentLocation()) | Side) >= 0.0 ? Side : -Side;
}

bool ADestructibleCabinet::FindPullOutLocation(ACharacterPlayer* Player, float Distance, const AActor* Puller, FVector& OutLocation) const
{
	if (!IsValid(Player) || !IsValid(Player->GetCapsuleComponent())) return false;
	OutLocation = GetStandingLocation(Player, GetActorLocation() + GetOutwardDirection() * Distance);
	return CanStandAt(Player, OutLocation, Puller) && IsPathClear(Player, Player->GetActorLocation(), OutLocation, Puller);
}

bool ADestructibleCabinet::ReserveForEnemy(AActor* InEnemy)
{
	if (SearchingEnemy.IsValid() && SearchingEnemy != InEnemy) return false;
	SearchingEnemy = InEnemy;
	return true;
}

void ADestructibleCabinet::ReleaseEnemy(const AActor* InEnemy)
{
	if (SearchingEnemy == InEnemy) SearchingEnemy.Reset();
}

bool ADestructibleCabinet::CanStandAt(ACharacterPlayer* Player, const FVector& Location, const AActor* Ignored) const
{
	FCollisionQueryParams Params = MakePlayerQueryParams(Player);
	if (Ignored) Params.AddIgnoredActor(Ignored);
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByChannel(Overlaps, Location + FVector(0.0, 0.0, 1.0), FQuat::Identity, Capsule->GetCollisionObjectType(),
		Shape, Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
	return !Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap)
	{
		return Overlap.bBlockingHit && !Cast<AItemPickUp>(Overlap.GetActor());
	});
}

bool ADestructibleCabinet::IsPathClear(ACharacterPlayer* Player, const FVector& Start, const FVector& End, const AActor* Ignored) const
{
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	// 아래쪽을 턱 높이만큼 줄인 캡슐로 검사한다.
	const FVector Lift(0.0, 0.0, PathStepHeight * 0.5);
	const float Radius = Capsule->GetScaledCapsuleRadius() - 2.f;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Radius, FMath::Max(Radius, Capsule->GetScaledCapsuleHalfHeight() - PathStepHeight * 0.5f - 1.f));
	FCollisionQueryParams Params = MakePlayerQueryParams(Player);
	Params.AddIgnoredActor(this);
	if (Ignored) Params.AddIgnoredActor(Ignored);
	for (int32 Try = 0; Try < 8; ++Try)
	{
		FHitResult Hit;
		if (!GetWorld()->SweepSingleByChannel(Hit, Start + Lift, End + Lift, FQuat::Identity, Capsule->GetCollisionObjectType(),
			Shape, Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))) return true;
		if (!Cast<AItemPickUp>(Hit.GetActor()))
		{
			UE_LOG(LogCabinet, Log, TEXT("%s: path blocked by %s"), *GetName(), *GetNameSafe(Hit.GetActor()));
			return false;
		}
		Params.AddIgnoredActor(Hit.GetActor());
	}
	return false;
}

#pragma endregion
