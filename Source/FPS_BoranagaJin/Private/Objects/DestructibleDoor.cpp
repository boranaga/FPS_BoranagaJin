#include "Objects/DestructibleDoor.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/InteractionComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#include "Components/SceneComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GeometryCollection/GeometryCollectionComponent.h"

ADestructibleDoor::ADestructibleDoor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	DoorPivot = CreateDefaultSubobject<USceneComponent>(TEXT("DoorPivot"));
	DoorPivot->SetupAttachment(SceneRoot);

	// Follows door rotation/slide, without participating in collisions.
	DefaultDoorInteractionPoint = CreateDefaultSubobject<UInteractionPointComponent>(
		TEXT("DefaultDoorInteractionPoint"));
	DefaultDoorInteractionPoint->SetupAttachment(DoorPivot);
	DefaultDoorInteractionPoint->SetRelativeLocation(FVector(0.f, 0.f, 110.f));

	// Physical doors default to keeping all destruction states aligned.
	bSynchronizeMeshTransforms = true;

	// A physical door must be movable, including its simulated debris.
	DoorPivot->SetMobility(EComponentMobility::Movable);
	IntactMesh->SetMobility(EComponentMobility::Movable);
	BrokenMesh->SetMobility(EComponentMobility::Movable);
	FracturedMesh->SetMobility(EComponentMobility::Movable);

	// An additional interaction hit area, independent of the moving door mesh.
	InteractionVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionVolume"));
	InteractionVolume->SetupAttachment(SceneRoot);
	InteractionVolume->SetRelativeLocation(FVector(0.f, 0.f, 110.f));
	InteractionVolume->SetBoxExtent(FVector(35.f, 110.f, 110.f));
	InteractionVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionVolume->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractionVolume->SetGenerateOverlapEvents(false);
	InteractionVolume->SetCanEverAffectNavigation(false);

	/*
	 * 기존 ADestructibleObject에서는 IntactMesh와 BrokenMesh가
	 * SceneRoot에 붙어 있습니다.
	 *
	 * 여기서 DoorPivot으로 다시 지정하여 DoorPivot을 움직이거나
	 * 회전하면 문 Mesh도 함께 움직이게 합니다.
	 */
	IntactMesh->SetupAttachment(DoorPivot);
	BrokenMesh->SetupAttachment(DoorPivot);
	FracturedMesh->SetupAttachment(DoorPivot);
}

void ADestructibleDoor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Rebuild old Blueprints that still keep FracturedMesh under SceneRoot.
	// All three meshes must inherit DoorPivot movement, even without sync.
	if (IsValid(FracturedMesh) && IsValid(DoorPivot) &&
		FracturedMesh->GetAttachParent() != DoorPivot &&
		!FracturedMesh->IsSimulatingPhysics())
	{
		FracturedMesh->AttachToComponent(
			DoorPivot, FAttachmentTransformRules::KeepWorldTransform);
	}
	SynchronizeDestructionMeshTransforms();
	UpdateInteractionVolumeCollision();
}

void ADestructibleDoor::SetInteractionVolumeEnabled(bool bEnabled)
{
	bEnableInteractionVolume = bEnabled;
	UpdateInteractionVolumeCollision();
}

void ADestructibleDoor::UpdateInteractionVolumeCollision()
{
	if (!IsValid(InteractionVolume)) { return; }

	// The box participates only in interaction raycasts. It never blocks
	// player movement, projectiles on other channels, or overlap detection.
	InteractionVolume->SetCollisionObjectType(ECC_WorldDynamic);
	InteractionVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractionVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractionVolume->SetGenerateOverlapEvents(false);

	const bool bShouldTrace = bEnableInteractionVolume && !bDestroyed && !bIsMoving &&
		(bInteractionVolumeActiveWhenOpen || !bIsOpen);
	InteractionVolume->SetCollisionEnabled(
		bShouldTrace ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

void ADestructibleDoor::BeginPlay()
{
	Super::BeginPlay();

	// Native components and pre-existing Blueprint instances should both
	// use the same moving pivot. Avoid attaching an active Chaos simulation.
	if (IsValid(FracturedMesh) && IsValid(DoorPivot) &&
		FracturedMesh->GetAttachParent() != DoorPivot &&
		!FracturedMesh->IsSimulatingPhysics())
	{
		FracturedMesh->AttachToComponent(
			DoorPivot, FAttachmentTransformRules::KeepWorldTransform);
	}
	SynchronizeDestructionMeshTransforms();

	if (IsValid(IntactMesh))
	{
		bInitialIntactNavigationRelevant = IntactMesh->CanEverAffectNavigation();
	}

	if (!DoorPivot)
	{
		return;
	}

	ClosedRelativeLocation = DoorPivot->GetRelativeLocation();
	ClosedRelativeRotation = DoorPivot->GetRelativeRotation();

	OpenRelativeLocation = ClosedRelativeLocation + SlideOffset;
	OpenRelativeRotation = ClosedRelativeRotation + GetRotationOffset();

	bIsOpen = bStartsOpen;
	bIsMoving = false;

	if (bStartsOpen)
	{
		if (DoorOpenType == EDoorOpenType::Slide)
		{
			DoorPivot->SetRelativeLocation(OpenRelativeLocation);
		}
		else
		{
			DoorPivot->SetRelativeRotation(OpenRelativeRotation);
		}
	}
	else
	{
		DoorPivot->SetRelativeLocation(ClosedRelativeLocation);
		DoorPivot->SetRelativeRotation(ClosedRelativeRotation);
	}

	SetActorTickEnabled(false);
	SynchronizeDestructionMeshTransforms();
	UpdateInteractionVolumeCollision();
}

void ADestructibleDoor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsMoving)
	{
		SetActorTickEnabled(false);
		return;
	}
	if (bDestroyed || !IsValid(DoorPivot))
	{
		FinishDoorMovement();
		return;
	}

	switch (DoorOpenType)
	{
	case EDoorOpenType::Slide:
		UpdateSlidingDoor(DeltaTime);
		break;

	case EDoorOpenType::Rotate:
		UpdateRotatingDoor(DeltaTime);
		break;

	default:
		FinishDoorMovement();
		break;
	}
}

void ADestructibleDoor::OpenDoor()
{
	SetDoorOpen(true);
}

void ADestructibleDoor::CloseDoor()
{
	SetDoorOpen(false);
}

void ADestructibleDoor::ToggleDoor()
{
	SetDoorOpen(!bIsOpen);
}

void ADestructibleDoor::SetDoorOpen(bool bOpen)
{
	// All OpenDoor/CloseDoor/ToggleDoor requests reach this setter.
	// Ignore new requests until the current movement completes.
	if (bDestroyed || bIsMoving || !IsValid(DoorPivot) || bIsOpen == bOpen || (bOpen && bEmergencyLocked))
	{
		return;
	}

	// bIsOpen represents the requested target while interpolation is running.
	bIsOpen = bOpen;
	bIsMoving = true;

	UpdateInteractionVolumeCollision();
	if (IsValid(IntactMesh))
	{
		IntactMesh->SetRenderCustomDepth(false);
	}
	SetActorTickEnabled(true);
	RefreshDoorInteraction(true);
}

void ADestructibleDoor::FinishDoorMovement()
{
	bIsMoving = false;
	SetActorTickEnabled(false);
	UpdateInteractionVolumeCollision();
	// A player still looking at the doorway can acquire it again immediately.
	RefreshDoorInteraction(false);
}

void ADestructibleDoor::RefreshDoorInteraction(bool bOnlyCurrentTarget)
{
	UWorld* World = GetWorld();
	if (!World || !HasActorBegunPlay()) { return; }

	// Use the existing interaction component and player delegate; the door
	// never directly manipulates PlayerUISubsystem or an interaction widget.
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!IsValid(PC) || !PC->IsLocalController()) { continue; }
		ACharacterPlayer* Player = Cast<ACharacterPlayer>(PC->GetPawn());
		if (!IsValid(Player)) { continue; }
		UInteractionComponent* Interaction = Player->GetInteractionComponent();
		if (!IsValid(Interaction)) { continue; }

		const bool bWasTarget = Interaction->GetCurrentInteractionTarget() == this;
		if (bOnlyCurrentTarget && !bWasTarget) { continue; }

		// Clear a previously displayed prompt before running a new trace.
		// Do not hide the prompt for a different interactable.
		if (bWasTarget && !CanInteract_Implementation(Player))
		{
			Player->OnInteractionUIUpdatedDelegate.Broadcast(false, FVector::ZeroVector);
		}
		if (!IsValid(Interaction) || !IsValid(Player)) { continue; }
		Interaction->UpdateInteractionTarget();
	}
}

void ADestructibleDoor::RequestEmergencyClosure(bool bLockPermanently)
{
	if (!HasAuthority() || bDestroyed || !IsValid(DoorPivot)) return;
	const bool bNewlyLocked = bLockPermanently && !bEmergencyLocked;
	bEmergencyLocked |= bLockPermanently;
	// An emergency close is independent of access rules on derived doors.
	ADestructibleDoor::SetDoorOpen(false);
	if (bNewlyLocked && !bIsMoving) RefreshDoorInteraction(true);
}

bool ADestructibleDoor::IsDoorOpen() const
{
	return bIsOpen;
}

bool ADestructibleDoor::IsDoorMoving() const
{
	return bIsMoving;
}

bool ADestructibleDoor::CanEnemyBreachDoor() const
{
	if (!bAllowEnemyBreach || !CanBeDamagedByAI() || bIsOpen || bIsMoving ||
		!IsValid(IntactMesh) || !IntactMesh->IsVisible() ||
		IntactMesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision ||
		IntactMesh->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
	{
		return false;
	}

	const float Remaining = GetRemainingDurability();
	const float Maximum = GetMaximumDurability();
	if (Maximum <= KINDA_SMALL_NUMBER) return false;
	const float Threshold = EnemyBreachMaximumDurability >= 0.f
		? EnemyBreachMaximumDurability
		: Maximum * EnemyBreachMaximumDurabilityFraction;
	return Remaining <= Threshold;
}

void ADestructibleDoor::OnBeforeSave()
{
	Super::OnBeforeSave();

	SavedDoorRuntimeState.Version = 1;
	SavedDoorRuntimeState.DoorPivotRelativeTransform = IsValid(DoorPivot)
		? DoorPivot->GetRelativeTransform() : FTransform::Identity;
	SavedDoorRuntimeState.bTargetOpen = bIsOpen;
	SavedDoorRuntimeState.bMoving = bIsMoving && !bDestroyed;
}

void ADestructibleDoor::OnAfterLoad()
{
	const bool bHasPose = HasSavedDoorRuntimeState() && IsValid(DoorPivot);

	// Set the moving pivot BEFORE parent restores fractured/broken visuals:
	// their initial transforms must be based on the saved pose, not BeginPlay.
	if (bHasPose)
	{
		DoorPivot->SetRelativeTransform(
			SavedDoorRuntimeState.DoorPivotRelativeTransform,
			false, nullptr, ETeleportType::TeleportPhysics);
		bIsOpen = SavedDoorRuntimeState.bTargetOpen;
		bIsMoving = SavedDoorRuntimeState.bMoving && !bDestroyed;
	}

	Super::OnAfterLoad();

	if (bHasPose)
	{
		bIsOpen = SavedDoorRuntimeState.bTargetOpen;
		bIsMoving = SavedDoorRuntimeState.bMoving && !bDestroyed;
	}
	else
	{
		// Saves predating door movement snapshots use the authored start pose.
		bIsMoving = false;
	}

	bIsMoving = bIsMoving && !bDestroyed && IsValid(DoorPivot);
	SetActorTickEnabled(bIsMoving);
	if ((bIsMoving || bDestroyed) && IsValid(IntactMesh))
	{
		IntactMesh->SetRenderCustomDepth(false);
	}

	if (bClearBrokenDoorPath)
	{
		if (bDestroyed)
		{
			if (IsValid(IntactMesh)) IntactMesh->SetCanEverAffectNavigation(false);
			if (IsValid(BrokenMesh))
			{
				BrokenMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
				BrokenMesh->SetCanEverAffectNavigation(false);
			}
			if (IsValid(FracturedMesh))
			{
				FracturedMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
				FracturedMesh->SetCanEverAffectNavigation(false);
			}
		}
		else if (IsValid(IntactMesh))
		{
			IntactMesh->SetCanEverAffectNavigation(bInitialIntactNavigationRelevant);
		}
	}

	UpdateInteractionVolumeCollision();
	RefreshDoorInteraction(bIsMoving || bDestroyed);
}

void ADestructibleDoor::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	if (bClearBrokenDoorPath && IsValid(IntactMesh))
		IntactMesh->SetCanEverAffectNavigation(bInitialIntactNavigationRelevant);
	if (IsValid(BrokenMesh)) BrokenMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	if (IsValid(FracturedMesh)) FracturedMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	UpdateInteractionVolumeCollision();
	RefreshDoorInteraction(bIsMoving || bDestroyed);
}

FVector ADestructibleDoor::GetEnemyBreachSurfacePoint(const FVector& FromLocation) const
{
	return IsValid(IntactMesh)
		? IntactMesh->Bounds.GetBox().GetClosestPointTo(FromLocation)
		: GetActorLocation();
}

void ADestructibleDoor::BreakObject(
	const FVector& HitLocation,
	const FVector& HitDirection
)
{
	//if (bDestroyed)
	//{
	//	return;
	//}

	//bIsMoving = false;
	//SetActorTickEnabled(false);

	//Super::BreakObject(HitLocation, HitDirection);


	//------------------

	if (bDestroyed)
	{
		return;
	}

	bIsMoving = false;
	SetActorTickEnabled(false);

	if (IntactMesh)
	{
		IntactMesh->SetRenderCustomDepth(false);
	}

	Super::BreakObject(
		HitLocation,
		HitDirection
	);
	UpdateInteractionVolumeCollision();

	if (bClearBrokenDoorPath)
	{
		// DestructibleObject enables physics on debris after the break.
		// Allow the character capsule to pass through the doorway, while
		// fragments may still interact with the environment and each other.
		if (IsValid(BrokenMesh))
		{
			BrokenMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			BrokenMesh->SetCanEverAffectNavigation(false);
		}
		if (IsValid(FracturedMesh))
		{
			FracturedMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
			FracturedMesh->SetCanEverAffectNavigation(false);
		}
		// Dynamic Navigation runtime generation can then update the opening.
		if (IsValid(IntactMesh)) IntactMesh->SetCanEverAffectNavigation(false);
	}

	RefreshDoorInteraction(true);
}

void ADestructibleDoor::UpdateSlidingDoor(float DeltaTime)
{
	const FVector CurrentLocation = DoorPivot->GetRelativeLocation();
	const FVector TargetLocation = GetTargetLocation();

	const float InterpSpeed =
		bIsOpen ? OpenInterpSpeed : CloseInterpSpeed;

	const FVector NewLocation = FMath::VInterpTo(
		CurrentLocation,
		TargetLocation,
		DeltaTime,
		InterpSpeed
	);

	DoorPivot->SetRelativeLocation(NewLocation);

	if (NewLocation.Equals(TargetLocation, LocationTolerance))
	{
		DoorPivot->SetRelativeLocation(TargetLocation);

		FinishDoorMovement();
	}
}

void ADestructibleDoor::UpdateRotatingDoor(float DeltaTime)
{
	const FRotator CurrentRotation = DoorPivot->GetRelativeRotation();
	const FRotator TargetRotation = GetTargetRotation();

	const float InterpSpeed =
		bIsOpen ? OpenInterpSpeed : CloseInterpSpeed;

	const FRotator NewRotation = FMath::RInterpTo(
		CurrentRotation,
		TargetRotation,
		DeltaTime,
		InterpSpeed
	);

	DoorPivot->SetRelativeRotation(NewRotation);

	if (NewRotation.Equals(TargetRotation, RotationTolerance))
	{
		DoorPivot->SetRelativeRotation(TargetRotation);

		FinishDoorMovement();
	}
}

FVector ADestructibleDoor::GetTargetLocation() const
{
	return bIsOpen
		? OpenRelativeLocation
		: ClosedRelativeLocation;
}

FRotator ADestructibleDoor::GetTargetRotation() const
{
	return bIsOpen
		? OpenRelativeRotation
		: ClosedRelativeRotation;
}

FRotator ADestructibleDoor::GetRotationOffset() const
{
	switch (RotationAxis)
	{
	case EDoorRotationAxis::X:
		/*
		 * Unreal의 FRotator에서 X축 회전은 Roll입니다.
		 */
		return FRotator(0.f, 0.f, OpenAngle);

	case EDoorRotationAxis::Y:
		/*
		 * Unreal의 FRotator에서 Y축 회전은 Pitch입니다.
		 */
		return FRotator(OpenAngle, 0.f, 0.f);

	case EDoorRotationAxis::Z:
		/*
		 * 일반적인 좌우 여닫이문은 Z축, 즉 Yaw 회전을 사용합니다.
		 */
		return FRotator(0.f, OpenAngle, 0.f);

	default:
		return FRotator::ZeroRotator;
	}
}

void ADestructibleDoor::Interact_Implementation(AActor* Interactor)
{
	if (bIsMoving || !CanInteract_Implementation(Interactor))
	{
		return;
	}

	ToggleDoor();
}

bool ADestructibleDoor::CanInteract_Implementation(AActor* Interactor) const
{
	return !bDestroyed && !bIsMoving && !bEmergencyLocked && IsValid(DoorPivot) && IsValid(Interactor);
}

FText ADestructibleDoor::GetInteractionText_Implementation(AActor* Interactor) const
{
	// Also suppress text if a caller queries it without checking CanInteract.
	if (!CanInteract_Implementation(Interactor))
	{
		return FText::GetEmpty();
	}
	return bIsOpen ? CloseInteractionText : OpenInteractionText;
}

void ADestructibleDoor::BeginFocus_Implementation(AActor* Interactor)
{
	if (!IsValid(IntactMesh)) { return; }
	if (!bHighlightWhenFocused || bIsMoving || !CanInteract_Implementation(Interactor))
	{
		IntactMesh->SetRenderCustomDepth(false);
		return;
	}

	IntactMesh->SetRenderCustomDepth(true);
	IntactMesh->SetCustomDepthStencilValue(HighlightStencilValue);
}

void ADestructibleDoor::EndFocus_Implementation(
	AActor* Interactor
)
{
	if (!IntactMesh)
	{
		return;
	}

	IntactMesh->SetRenderCustomDepth(false);
}
