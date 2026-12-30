#include "Objects/DestructibleDoor.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/InteractionComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Sound/SoundBase.h"

#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Objects/DoorControlPanel.h"
#include "Objects/DoorNavLinkComponent.h"

ADestructibleDoor::ADestructibleDoor()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(3.f, 1, 8.f, 2);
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

	ControlPanelClass = ADoorControlPanel::StaticClass();
	FrontPanel = CreateDefaultSubobject<UChildActorComponent>(TEXT("FrontPanel"));
	FrontPanel->SetupAttachment(SceneRoot);
	FrontPanel->SetUsingAbsoluteScale(true);
	FrontPanel->SetRelativeLocation(FVector(15.f, 90.f, 110.f));
	BackPanel = CreateDefaultSubobject<UChildActorComponent>(TEXT("BackPanel"));
	BackPanel->SetupAttachment(SceneRoot);
	BackPanel->SetUsingAbsoluteScale(true);
	BackPanel->SetRelativeLocationAndRotation(FVector(-15.f, 90.f, 110.f), FRotator(0.f, 180.f, 0.f));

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
	UpdateControlPanels();
}

void ADestructibleDoor::UpdateControlPanels()
{
	if (UsesControlPanel() && bAutoPlacePanels) { PlaceControlPanels(); }

	const auto Update = [this](UChildActorComponent* Component, bool bCreate)
	{
		if (!IsValid(Component)) { return; }
		const TSubclassOf<AActor> Wanted = bCreate && UsesControlPanel() ? TSubclassOf<AActor>(ControlPanelClass) : nullptr;
		// Setting the class spawns the actor again, even when it is the same.
		if (Component->GetChildActorClass() != Wanted) { Component->SetChildActorClass(Wanted); }
	};
	Update(FrontPanel, bCreateFrontPanel);
	Update(BackPanel, bCreateBackPanel);
}

bool ADestructibleDoor::GetPanelBoxes(FBox& OutDoor, FBox& OutFrame) const
{
	if (!IsValid(IntactMesh) || !IntactMesh->GetStaticMesh() || !IsValid(SceneRoot) || !IsValid(DoorPivot)) { return false; }

	const FTransform Root = SceneRoot->GetComponentTransform();
	const auto GetBox = [&Root](const UStaticMeshComponent* Mesh)
	{
		return Mesh->GetStaticMesh()->GetBoundingBox().TransformBy(Mesh->GetComponentTransform().GetRelativeTransform(Root));
	};
	OutDoor = GetBox(IntactMesh);
	// A frame made in Blueprint is usually thicker than the door.
	OutFrame = OutDoor;
	TInlineComponentArray<UStaticMeshComponent*> Meshes(this);
	for (const UStaticMeshComponent* Mesh : Meshes)
	{
		if (Mesh != BrokenMesh && Mesh->GetStaticMesh() && Mesh->IsVisible()) { OutFrame += GetBox(Mesh); }
	}
	return true;
}

void ADestructibleDoor::PlaceControlPanels()
{
	FBox DoorBox, FrameBox;
	if (!GetPanelBoxes(DoorBox, FrameBox)) { return; }
	const FTransform Root = SceneRoot->GetComponentTransform();

	const FVector Scale = Root.GetScale3D().GetAbs().ComponentMax(FVector(0.01));
	const FVector Size = DoorBox.GetSize() * Scale;
	const int32 Thin = Size.X <= Size.Y ? 0 : 1;
	const int32 Wide = 1 - Thin;

	double Side = 1.0;
	if (DoorOpenType == EDoorOpenType::Slide)
	{
		if (SlideOffset[Wide] > 1.0) { Side = -1.0; }
	}
	else if (DoorPivot->GetRelativeLocation()[Wide] > DoorBox.GetCenter()[Wide] + 1.0)
	{
		Side = -1.0;
	}
	if (bFlipPanelSide) { Side = -Side; }

	FVector Location;
	Location[Wide] = (Side > 0.0 ? DoorBox.Max : DoorBox.Min)[Wide] + Side * PanelSideDistance / Scale[Wide];
	Location.Z = DoorBox.Min.Z + PanelHeight / Scale.Z;
	const auto Place = [&](UChildActorComponent* Component, bool bFront)
	{
		if (!IsValid(Component)) { return; }
		const double Sign = bFront ? 1.0 : -1.0;
		FVector Normal = FVector::ZeroVector;
		Normal[Thin] = Sign;
		Location[Thin] = (bFront ? FrameBox.Max : FrameBox.Min)[Thin];
		const double Wall = FindWallInFront(Root.TransformPosition(Location), Root.TransformVectorNoScale(Normal));
		Location[Thin] += Sign * (Wall + PanelWallOffset) / Scale[Thin];
		Component->SetRelativeLocationAndRotation(Location, Normal.Rotation());
	};
	Place(FrontPanel, true);
	Place(BackPanel, false);
}

double ADestructibleDoor::FindWallInFront(const FVector& Surface, const FVector& Outward) const
{
	const UWorld* World = GetWorld();
	if (!World || PanelWallSearchDistance <= 0.f) { return 0.0; }

	double Best = 0.0;
	// The complex shape is what the player sees, the simple one is what stops the interaction trace.
	for (const bool bComplex : { true, false })
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DoorPanelWall), bComplex, this);
		TArray<AActor*> Attached;
		GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		// Skip a few movable things. Starting inside a mesh says nothing about its surface.
		for (int32 Try = 0; Try < 8; ++Try)
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Surface + Outward * PanelWallSearchDistance, Surface, ECC_Visibility, Params)) { break; }
			const UPrimitiveComponent* Component = Hit.GetComponent();
			if (!Component) { break; }
			if (!Hit.bStartPenetrating && Component->IsA<UStaticMeshComponent>() && Component->Mobility != EComponentMobility::Movable)
			{
				Best = FMath::Max(Best, FVector::DotProduct(Hit.ImpactPoint - Surface, Outward));
				break;
			}
			Params.AddIgnoredComponent(Component);
		}
	}
	return Best;
}

ADoorControlPanel* ADestructibleDoor::GetFrontControlPanel() const
{
	return FrontPanel ? Cast<ADoorControlPanel>(FrontPanel->GetChildActor()) : nullptr;
}

ADoorControlPanel* ADestructibleDoor::GetBackControlPanel() const
{
	return BackPanel ? Cast<ADoorControlPanel>(BackPanel->GetChildActor()) : nullptr;
}

void ADestructibleDoor::RegisterControlPanel(ADoorControlPanel* Panel)
{
	ControlPanels.AddUnique(Panel);
	UpdateNavLink();
}

void ADestructibleDoor::UnregisterControlPanel(ADoorControlPanel* Panel)
{
	ControlPanels.Remove(Panel);
	if (HasActorBegunPlay() && !IsActorBeingDestroyed()) { UpdateNavLink(); }
}

ADoorControlPanel* ADestructibleDoor::FindOpenPanel(const FVector& From, const AActor* Presser) const
{
	ADoorControlPanel* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<ADoorControlPanel>& Entry : ControlPanels)
	{
		ADoorControlPanel* Panel = Entry.Get();
		if (!IsValid(Panel) || !Panel->GetOpenButton()->CanPress(Presser)) { continue; }
		const FVector ToFrom = From - Panel->GetActorLocation();
		if (FVector::DotProduct(ToFrom, Panel->GetActorForwardVector()) <= 0.0) { continue; }
		if (ToFrom.SizeSquared() < BestDistance)
		{
			BestDistance = ToFrom.SizeSquared();
			Best = Panel;
		}
	}
	return Best;
}

void ADestructibleDoor::UpdateNavLink()
{
	// Panels may start before the door does; BeginPlay comes back here.
	if (NavLinkFront == NavLinkBack || !IsValid(SceneRoot)) { return; }

	const FVector Front = SceneRoot->GetComponentTransform().TransformVectorNoScale(NavLinkFront - NavLinkBack);
	bool bFront = IsAutomatic();
	bool bBack = bFront;
	for (const TWeakObjectPtr<ADoorControlPanel>& Entry : ControlPanels)
	{
		if (!Entry.IsValid()) { continue; }
		(FVector::DotProduct(Entry->GetActorForwardVector(), Front) > 0.0 ? bFront : bBack) = true;
	}
	if ((!SupportsControlPanel() && !IsAutomatic()) || (!bFront && !bBack))
	{
		if (NavLink) { NavLink->DestroyComponent(); }
		NavLink = nullptr;
		return;
	}

	const ENavLinkDirection::Type Direction = bFront && bBack ? ENavLinkDirection::BothWays
		: bFront ? ENavLinkDirection::LeftToRight : ENavLinkDirection::RightToLeft;
	if (!NavLink)
	{
		// Made at runtime only, so maps and door Blueprints are not touched.
		NavLink = NewObject<UDoorNavLinkComponent>(this, NAME_None, RF_Transient);
		NavLink->Setup(NavLinkFront, NavLinkBack, Direction);
		NavLink->RegisterComponent();
		return;
	}
	FVector Start, End;
	ENavLinkDirection::Type Current;
	NavLink->GetLinkData(Start, End, Current);
	if (Current != Direction) { NavLink->Setup(NavLinkFront, NavLinkBack, Direction); }
}

bool ADestructibleDoor::CanUseControlPanel(bool bOpen) const
{
	return SupportsControlPanel() && !bDestroyed && !bIsMoving && IsValid(DoorPivot) && bIsOpen != bOpen &&
		!(bOpen && bEmergencyLocked);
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

	// In ControlPanel mode the box would only cover the buttons beside the door.
	const bool bShouldTrace = bEnableInteractionVolume && !UsesControlPanel() && !bDestroyed && !bIsMoving &&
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
	UpdateControlPanels();

	FBox DoorBox, FrameBox;
	if (GetPanelBoxes(DoorBox, FrameBox))
	{
		const FVector Scale = SceneRoot->GetComponentScale().GetAbs().ComponentMax(FVector(0.01));
		const FVector Size = DoorBox.GetSize() * Scale;
		const int32 Thin = Size.X <= Size.Y ? 0 : 1;
		DoorwayCenter = DoorBox.GetCenter();
		DoorwayFloor = FVector(DoorwayCenter.X, DoorwayCenter.Y, DoorBox.Min.Z);
		NavLinkFront = NavLinkBack = DoorwayFloor;
		NavLinkFront[Thin] = DoorBox.Max[Thin] + EnemyPassageDistance / Scale[Thin];
		NavLinkBack[Thin] = DoorBox.Min[Thin] - EnemyPassageDistance / Scale[Thin];
		UpdateNavLink();
	}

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
	OnDoorStateChanged.Broadcast(); // Panels may have started before the door.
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

	if (bIsMoving && bStopSoundPending && GetDoorProgress() >= StopSoundProgress)
	{
		bStopSoundPending = false;
		HandleDoorSoundEvent(bIsOpen ? EDoorSoundEvent::OpenStop : EDoorSoundEvent::CloseStop);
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
	if (bDestroyed || (bIsMoving && !CanReverseMovement(bOpen)) || !IsValid(DoorPivot) || bIsOpen == bOpen || (bOpen && bEmergencyLocked))
	{
		return;
	}
	if (bIsMoving) { StopDoorSound(); }

	// bIsOpen represents the requested target while interpolation is running.
	bIsOpen = bOpen;
	bIsMoving = true;

	UpdateInteractionVolumeCollision();
	if (IsValid(IntactMesh))
	{
		IntactMesh->SetRenderCustomDepth(false);
	}
	SetActorTickEnabled(true);
	bStopSoundPending = !bMuteDoorSound;
	if (!bMuteDoorSound)
	{
		HandleDoorSoundEvent(bIsOpen ? EDoorSoundEvent::OpenStart : EDoorSoundEvent::CloseStart);
	}
	RefreshDoorInteraction(true);
}

void ADestructibleDoor::SetDoorOpenBy(bool bOpen, AActor* InInstigator)
{
	TGuardValue<AActor*> Guard(DoorInstigator, InInstigator);
	SetDoorOpen(bOpen);
}

double ADestructibleDoor::GetDoorProgress() const
{
	double Total, Left;
	if (DoorOpenType == EDoorOpenType::Slide)
	{
		Total = FVector::Dist(OpenRelativeLocation, ClosedRelativeLocation);
		Left = FVector::Dist(DoorPivot->GetRelativeLocation(), GetTargetLocation());
	}
	else
	{
		// Normalized like RInterpTo, which takes the short way around.
		Total = (OpenRelativeRotation - ClosedRelativeRotation).GetNormalized().Euler().Size();
		Left = (GetTargetRotation() - DoorPivot->GetRelativeRotation()).GetNormalized().Euler().Size();
	}
	return Total > UE_KINDA_SMALL_NUMBER ? 1.0 - Left / Total : 1.0;
}

void ADestructibleDoor::HandleDoorSoundEvent(EDoorSoundEvent Event)
{
	PlayDoorSound(Event);
	ReportDoorNoise(Event);
	OnDoorSoundEvent.Broadcast(Event);
}

void ADestructibleDoor::PlayDoorSound(EDoorSoundEvent Event)
{
	const bool bStart = Event == EDoorSoundEvent::OpenStart || Event == EDoorSoundEvent::CloseStart;
	USoundBase* Sound = nullptr;
	switch (Event)
	{
	case EDoorSoundEvent::OpenStart: Sound = OpenSound; break;
	case EDoorSoundEvent::CloseStart: Sound = CloseSound; break;
	case EDoorSoundEvent::OpenStop: Sound = OpenStopSound; break;
	case EDoorSoundEvent::CloseStop: Sound = CloseStopSound; break;
	}
	if (!Sound || !IsValid(SceneRoot)) { return; }

	// Attached, because occlusion ignores only the owner of a sound: the closed door would muffle a sound without one.
	// To the doorway, because the door itself may slide up into the ceiling.
	const float Pitch = DoorSoundPitch * (1.f + FMath::FRandRange(-DoorSoundPitchVariation, DoorSoundPitchVariation));
	UAudioComponent* Audio = UGameplayStatics::SpawnSoundAttached(Sound, SceneRoot, NAME_None, DoorwayCenter,
		EAttachLocation::KeepRelativeOffset, false, DoorSoundVolume, Pitch, 0.f, DoorSoundAttenuation, DoorSoundConcurrency);
	if (bStart) { MoveSound = Audio; }
}

void ADestructibleDoor::StopDoorSound()
{
	bStopSoundPending = false;
	if (IsValid(MoveSound)) { MoveSound->FadeOut(0.1f, 0.f); }
	MoveSound = nullptr;
}

void ADestructibleDoor::ReportDoorNoise(EDoorSoundEvent Event)
{
	// One noise for each use of the door. A door that moved by itself is no clue about the player.
	const bool bOpening = Event == EDoorSoundEvent::OpenStart;
	if (!bReportDoorNoise || (!bOpening && Event != EDoorSoundEvent::CloseStart) || !IsValid(DoorInstigator) ||
		!HasAuthority() || !IsValid(SceneRoot))
	{
		return;
	}

	// On the floor like a footstep: from the center of the door, Enemies could look for the ground on the deck above.
	UAISense_Hearing::ReportNoiseEvent(this, SceneRoot->GetComponentTransform().TransformPosition(DoorwayFloor),
		bOpening ? OpenNoiseLoudness : CloseNoiseLoudness, DoorInstigator, DoorNoiseRange, TEXT("Door"));
}

void ADestructibleDoor::FinishDoorMovement()
{
	bIsMoving = false;
	SetActorTickEnabled(false);
	// A long frame can skip the point at which the stop sound plays.
	if (bStopSoundPending && !bDestroyed)
	{
		HandleDoorSoundEvent(bIsOpen ? EDoorSoundEvent::OpenStop : EDoorSoundEvent::CloseStop);
	}
	bStopSoundPending = false;
	UpdateInteractionVolumeCollision();
	// A player still looking at the doorway can acquire it again immediately.
	RefreshDoorInteraction(false);
}

void ADestructibleDoor::RefreshDoorInteraction(bool bOnlyCurrentTarget)
{
	// Every change of the door state comes through here.
	OnDoorStateChanged.Broadcast();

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
	// A door saved while moving finishes silently.
	StopDoorSound();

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
	// A door that broke on its way comes back at the end of it.
	if (HasActorBegunPlay() && IsValid(DoorPivot))
	{
		if (DoorOpenType == EDoorOpenType::Slide) { DoorPivot->SetRelativeLocation(GetTargetLocation()); }
		else { DoorPivot->SetRelativeRotation(GetTargetRotation()); }
	}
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
	StopDoorSound();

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

	const float InterpSpeed = GetDoorInterpSpeed();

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

	const float InterpSpeed = GetDoorInterpSpeed();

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

	SetDoorOpenBy(!bIsOpen, Interactor);
}

bool ADestructibleDoor::CanInteract_Implementation(AActor* Interactor) const
{
	return !UsesControlPanel() && !bDestroyed && !bIsMoving && !bEmergencyLocked && IsValid(DoorPivot) && IsValid(Interactor);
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
