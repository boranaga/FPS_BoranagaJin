#include "Objects/DestructibleCabinet.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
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

	InteractionVolume->SetBoxExtent(FVector(5.f, 50.f, 100.f));
	// 열린 문틈이 AI 시야를 막지 않게 한다. 열린 상태의 상호작용은 몸체 메시로 받는다.
	bInteractionVolumeActiveWhenOpen = false;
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
	// 부모는 파괴 시 Tick을 끄지만, 진행 중인 동작은 문 없이 끝까지 이어 간다.
	if (Sequence != ECabinetSequence::None) SetActorTickEnabled(true);
}

#pragma region Interaction

bool ADestructibleCabinet::IsActorInside(const AActor* Actor) const
{
	if (!IsValid(Actor) || !IsValid(InteriorVolume)) return false;
	const FVector Local = InteriorVolume->GetComponentTransform().InverseTransformPosition(Actor->GetActorLocation());
	const FVector Extent = InteriorVolume->GetUnscaledBoxExtent();
	return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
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
	StartStep(EStep::OpenDoor);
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

	const bool bPoseDone = UpdatePlayerPose(DeltaTime);
	const bool bDoorDone = DriveDoor(Step != EStep::CloseDoor);
	if (bPoseDone && bDoorDone) AdvanceStep();

	// 부모는 문이 멈추면 Tick을 끈다.
	if (Sequence != ECabinetSequence::None) SetActorTickEnabled(true);
}

void ADestructibleCabinet::AdvanceStep()
{
	const bool bEntering = Sequence == ECabinetSequence::Entering;
	switch (Step)
	{
	case EStep::OpenDoor: StartStep(bEntering ? EStep::Move : EStep::Turn); break;
	case EStep::Move: StartStep(bEntering ? EStep::Turn : EStep::CloseDoor); break;
	case EStep::Turn: StartStep(bEntering ? EStep::CloseDoor : EStep::Move); break;
	case EStep::CloseDoor: StopSequence(); break;
	}
}

void ADestructibleCabinet::StartStep(EStep NewStep)
{
	ACharacterPlayer* Player = SequencePlayer.Get();
	const bool bEntering = Sequence == ECabinetSequence::Entering;
	const FRotator Outward = GetOutwardDirection().Rotation();
	const FRotator Inward = (-GetOutwardDirection()).Rotation();

	Step = NewStep;
	StepElapsed = 0.f;
	MoveStart = MoveTarget = Player->GetActorLocation();
	TurnStart = TurnTarget = Player->GetControlRotation().GetNormalized();

	switch (Step)
	{
	case EStep::OpenDoor: // 문이 열리는 동안 시작 자세를 잡는다.
		MoveTarget = GetStandingLocation(Player, bEntering ? OutsidePoint : InsidePoint);
		TurnTarget = bEntering ? Inward : Outward;
		break;
	case EStep::Move:
		MoveTarget = GetStandingLocation(Player, bEntering ? InsidePoint : OutsidePoint);
		// 문이 열리는 사이에 적 등이 길을 막았으면 움직이지 않고 문만 닫는다.
		if (!IsPathClear(Player, MoveStart, MoveTarget)) StartStep(EStep::CloseDoor);
		break;
	case EStep::Turn:
		TurnTarget = bEntering || !bBackOutOnExit ? Outward : Inward;
		break;
	case EStep::CloseDoor:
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

bool ADestructibleCabinet::DriveDoor(bool bOpen)
{
	if (bDestroyed) return true;
	if (bIsMoving) return false;
	if (bIsOpen == bOpen) return true;
	SetDoorOpen(bOpen);
	return false;
}

#pragma endregion

#pragma region Placement

FVector ADestructibleCabinet::GetOutwardDirection() const
{
	const FVector Direction = (OutsidePoint->GetComponentLocation() - InsidePoint->GetComponentLocation()).GetSafeNormal2D();
	return Direction.IsNearlyZero() ? GetActorForwardVector() : Direction;
}

FVector ADestructibleCabinet::GetStandingLocation(ACharacterPlayer* Player, const USceneComponent* Point) const
{
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FVector Location = Point->GetComponentLocation();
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

bool ADestructibleCabinet::CanStandAt(ACharacterPlayer* Player, const FVector& Location) const
{
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f);
	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByChannel(Overlaps, Location + FVector(0.0, 0.0, 1.0), FQuat::Identity, Capsule->GetCollisionObjectType(),
		Shape, MakePlayerQueryParams(Player), FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()));
	return !Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap)
	{
		return Overlap.bBlockingHit && !Cast<AItemPickUp>(Overlap.GetActor());
	});
}

bool ADestructibleCabinet::IsPathClear(ACharacterPlayer* Player, const FVector& Start, const FVector& End) const
{
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	// 아래쪽을 턱 높이만큼 줄인 캡슐로 검사한다.
	const FVector Lift(0.0, 0.0, PathStepHeight * 0.5);
	const float Radius = Capsule->GetScaledCapsuleRadius() - 2.f;
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(
		Radius, FMath::Max(Radius, Capsule->GetScaledCapsuleHalfHeight() - PathStepHeight * 0.5f - 1.f));
	FCollisionQueryParams Params = MakePlayerQueryParams(Player);
	Params.AddIgnoredActor(this);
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
