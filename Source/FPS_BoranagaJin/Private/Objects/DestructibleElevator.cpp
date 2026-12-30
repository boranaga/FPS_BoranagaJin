#include "Objects/DestructibleElevator.h"

#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/ArrowComponent.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/ElevatorDisplayComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Items/ItemPickUp.h"
#include "Kismet/GameplayStatics.h"
#include "Objects/ElevatorLandingDoor.h"
#include "Objects/FireAreaComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogElevator, Log, All);

namespace
{
	constexpr ECollisionChannel PlayerObjectChannel = ECC_GameTraceChannel2;
	constexpr ECollisionChannel PickupObjectChannel = ECC_GameTraceChannel6;

	bool IsInsideBox(const UBoxComponent* Box, const FVector& WorldLocation)
	{
		const FVector Local = Box->GetComponentTransform().InverseTransformPosition(WorldLocation);
		const FVector Extent = Box->GetUnscaledBoxExtent();
		return FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && FMath::Abs(Local.Z) <= Extent.Z;
	}

	template <typename TFunction>
	void ForEachLivingPlayer(const UWorld* World, TFunction Function)
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			ACharacterPlayer* Player = It->IsValid() ? Cast<ACharacterPlayer>((*It)->GetPawn()) : nullptr;
			if (IsValid(Player) && !Player->IsDead()) Function(Player);
		}
	}

	/** Sweeps the standing player capsule. Pickup triggers block the player channel but are not obstacles. */
	bool IsCapsulePathClear(ACharacterPlayer* Player, const FVector& Start, const FVector& End, const AActor* Ignored)
	{
		const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(
			Capsule->GetScaledCapsuleRadius() - 1.f, Capsule->GetScaledCapsuleHalfHeight() - 1.f);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ElevatorClimb), false, Player);
		TArray<AActor*> Attached;
		Player->GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		if (Ignored) Params.AddIgnoredActor(Ignored);
		for (int32 Try = 0; Try < 8; ++Try)
		{
			FHitResult Hit;
			if (!Player->GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, Capsule->GetCollisionObjectType(),
				Shape, Params, FCollisionResponseParams(Capsule->GetCollisionResponseToChannels()))) return true;
			if (!Cast<AItemPickUp>(Hit.GetActor()))
			{
				UE_LOG(LogElevator, Warning, TEXT("The way out of the hatch is blocked by %s."), *GetNameSafe(Hit.GetActor()));
				return false;
			}
			Params.AddIgnoredActor(Hit.GetActor());
		}
		return false;
	}
}

#pragma region Setup

ADestructibleElevator::ADestructibleElevator()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(5.f, 1, 12.f, 3);
	PrimaryActorTick.bCanEverTick = true;
	// Before the player's movement (TG_DuringPhysics), which then finds the cab floor in its new place.
	PrimaryActorTick.TickGroup = TG_PrePhysics;

	// The way out must not burn down.
	bCanBurn = false;
	MaxHealth = 1000.f;
	ButtonClass = AElevatorButton::StaticClass();

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));

	CabRoot = CreateDefaultSubobject<USceneComponent>(TEXT("CabRoot"));
	CabRoot->SetupAttachment(SceneRoot);
	CabRoot->SetMobility(EComponentMobility::Movable);

	IntactMesh->SetupAttachment(CabRoot);
	BrokenMesh->SetupAttachment(CabRoot);
	FracturedMesh->SetupAttachment(CabRoot);
	FireAreaComponent->SetupAttachment(CabRoot);
	IntactMesh->SetMobility(EComponentMobility::Movable);
	// A moving cab must not rebuild navigation every frame.
	IntactMesh->SetCanEverAffectNavigation(false);

	const auto AddMesh = [&](const TCHAR* Name, USceneComponent* Parent, const FVector& Min, const FVector& Max)
	{
		UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube.Object);
		Mesh->SetRelativeLocation((Min + Max) * 0.5);
		Mesh->SetRelativeScale3D((Max - Min) / 100.0);
		Mesh->SetCanEverAffectNavigation(false);
		return Mesh;
	};

	// A 2 m x 2 m x 2.4 m cab with a doorway in front and a hatch opening at the back of the roof.
	PlaceholderParts.Add(AddMesh(TEXT("PartFloor"), CabRoot, FVector(-105, -105, -10), FVector(115, 105, 0)));
	PlaceholderParts.Add(AddMesh(TEXT("PartBack"), CabRoot, FVector(-105, -105, 0), FVector(-100, 105, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartLeft"), CabRoot, FVector(-100, -105, 0), FVector(105, -100, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartRight"), CabRoot, FVector(-100, 100, 0), FVector(105, 105, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartFrontLeft"), CabRoot, FVector(100, -100, 0), FVector(105, -55, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartFrontRight"), CabRoot, FVector(100, 55, 0), FVector(105, 100, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartFrontTop"), CabRoot, FVector(100, -55, 215), FVector(105, 55, 240)));
	PlaceholderParts.Add(AddMesh(TEXT("PartRoofFront"), CabRoot, FVector(5, -105, 240), FVector(115, 105, 246)));
	PlaceholderParts.Add(AddMesh(TEXT("PartRoofBack"), CabRoot, FVector(-105, -105, 240), FVector(-95, 105, 246)));
	PlaceholderParts.Add(AddMesh(TEXT("PartRoofLeft"), CabRoot, FVector(-95, -105, 240), FVector(5, -50, 246)));
	PlaceholderParts.Add(AddMesh(TEXT("PartRoofRight"), CabRoot, FVector(-95, 50, 240), FVector(5, 105, 246)));

	CabDoorLeft = AddMesh(TEXT("CabDoorLeft"), CabRoot, FVector(106, -55, 0), FVector(110, 0, 215));
	CabDoorRight = AddMesh(TEXT("CabDoorRight"), CabRoot, FVector(106, 0, 0), FVector(110, 55, 215));

	HatchPivot = CreateDefaultSubobject<USceneComponent>(TEXT("HatchPivot"));
	HatchPivot->SetupAttachment(CabRoot);
	HatchPivot->SetRelativeLocation(FVector(-95.f, 0.f, 243.f));
	HatchMesh = AddMesh(TEXT("HatchMesh"), HatchPivot, FVector(0, -50, -3), FVector(100, 50, 3));

	HatchCenter = CreateDefaultSubobject<USceneComponent>(TEXT("HatchCenter"));
	HatchCenter->SetupAttachment(CabRoot);
	HatchCenter->SetRelativeLocation(FVector(-45.f, 0.f, 236.f));

	RoofExitPoint = CreateDefaultSubobject<UArrowComponent>(TEXT("RoofExitPoint"));
	RoofExitPoint->SetupAttachment(CabRoot);
	RoofExitPoint->SetRelativeLocation(FVector(60.f, 0.f, 246.f));

	const auto AddBox = [&](const TCHAR* Name, const FVector& Min, const FVector& Max)
	{
		UBoxComponent* Box = CreateDefaultSubobject<UBoxComponent>(Name);
		Box->SetupAttachment(CabRoot);
		Box->SetRelativeLocation((Min + Max) * 0.5);
		Box->SetBoxExtent((Max - Min) * 0.5);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		return Box;
	};
	CabVolume = AddBox(TEXT("CabVolume"), FVector(-105, -105, 0), FVector(115, 105, 240));
	RoofVolume = AddBox(TEXT("RoofVolume"), FVector(-105, -105, 246), FVector(115, 105, 480));
	CabDoorway = AddBox(TEXT("CabDoorway"), FVector(104, -50, 0), FVector(112, 50, 215));

	CabPanel = CreateDefaultSubobject<UArrowComponent>(TEXT("CabPanel"));
	CabPanel->SetupAttachment(CabRoot);
	CabPanel->SetRelativeLocationAndRotation(FVector(98.f, 78.f, 110.f), FRotator(0.f, 180.f, 0.f));

	CabDisplay = CreateDefaultSubobject<UElevatorDisplayComponent>(TEXT("CabDisplay"));
	CabDisplay->SetupAttachment(CabPanel);
	CabDisplay->SetRelativeLocation(FVector(0.f, 0.f, 60.f));

	CabLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("CabLight"));
	CabLight->SetupAttachment(CabRoot);
	CabLight->SetRelativeLocation(FVector(40.f, 0.f, 215.f));
	CabLight->SetIntensity(3000.f);
	CabLight->SetAttenuationRadius(400.f);

	EmergencyCabLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("EmergencyCabLight"));
	EmergencyCabLight->SetupAttachment(CabRoot);
	EmergencyCabLight->SetRelativeLocation(FVector(40.f, 0.f, 215.f));
	EmergencyCabLight->SetIntensity(800.f);
	EmergencyCabLight->SetAttenuationRadius(400.f);
	EmergencyCabLight->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
	EmergencyCabLight->SetVisibility(false);

	TrackSpline = CreateDefaultSubobject<USplineComponent>(TEXT("TrackSpline"));
	TrackSpline->SetupAttachment(SceneRoot);
	TrackSpline->SetSplinePoints({ FVector::ZeroVector, FVector(0.0, 0.0, 400.0) }, ESplineCoordinateSpace::Local);
	TrackSpline->SetCanEverAffectNavigation(false);
}

void ADestructibleElevator::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdatePlaceholderParts();
	BuildTrack();
	// Preview in the editor. In play, the cab position belongs to the simulation.
	if (!HasActorBegunPlay() && FloorDistances.IsValidIndex(StartFloor))
	{
		TrackDistance = FloorDistances[StartFloor];
		PlaceCab();
	}
}

void ADestructibleElevator::BeginPlay()
{
	Super::BeginPlay();
	UpdatePlaceholderParts();
	BuildTrack();

	CabDoorLeftClosed = CabDoorLeft->GetRelativeLocation();
	CabDoorRightClosed = CabDoorRight->GetRelativeLocation();
	HatchClosedRotation = HatchPivot->GetRelativeRotation().Quaternion();
	ClearCalls();

	if (Floors.Num() < 2) UE_LOG(LogElevator, Warning, TEXT("%s: set at least two Floors."), *GetName());
	if (!Floors.IsEmpty())
	{
		CurrentFloor = FMath::Clamp(StartFloor, 0, Floors.Num() - 1);
		DoorFloor = CurrentFloor;
		TrackDistance = FloorDistances[CurrentFloor];
		PlaceCab();
	}
	for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
	{
		if (IsValid(Floors[Floor].LandingDoor)) Floors[Floor].LandingDoor->SetElevator(this, Floor);
		else UE_LOG(LogElevator, Warning, TEXT("%s: floor %d has no LandingDoor."), *GetName(), Floor);
	}
	CreateButtons();
	RefreshButtons();
	UpdateServiceVisuals();
}

void ADestructibleElevator::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopClimb();
	if (ActiveMovingSound) ActiveMovingSound->Stop();
	ActiveMovingSound = nullptr;
	for (AElevatorButton* Button : SpawnedButtons)
	{
		if (IsValid(Button)) Button->Destroy();
	}
	SpawnedButtons.Reset();
	Buttons.Reset();
	// Hall panels belong to the landing doors and would outlive the elevator.
	for (UControlPanelComponent* Panel : SpawnedPanels)
	{
		if (IsValid(Panel)) Panel->DestroyComponent();
	}
	SpawnedPanels.Reset();
	Super::EndPlay(EndPlayReason);
}

void ADestructibleElevator::UpdatePlaceholderParts()
{
	const bool bUse = !IntactMesh->GetStaticMesh();
	for (UStaticMeshComponent* Part : PlaceholderParts)
	{
		if (!IsValid(Part)) continue;
		Part->SetVisibility(bUse);
		Part->SetCollisionEnabled(bUse ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
}

#pragma endregion

#pragma region Track

FVector ADestructibleElevator::GetStopLocation(int32 Floor) const
{
	const FElevatorFloor& Data = Floors[Floor];
	FVector Location = Data.StopLocation;
	if (Data.bUseLandingDoorHeight && IsValid(Data.LandingDoor))
	{
		Location.Z = GetActorTransform().InverseTransformPosition(Data.LandingDoor->GetActorLocation()).Z;
	}
	return Location;
}

FVector ADestructibleElevator::GetFloorWorldLocation(int32 Floor) const
{
	return Floors.IsValidIndex(Floor) ? GetActorTransform().TransformPosition(GetStopLocation(Floor)) : GetActorLocation();
}

void ADestructibleElevator::BuildTrack()
{
	FloorDistances.Reset(Floors.Num());
	for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
	{
		float Distance = 0.f;
		if (bUseTrackSpline)
		{
			Distance = TrackSpline->GetDistanceAlongSplineAtSplineInputKey(
				TrackSpline->FindInputKeyClosestToWorldLocation(GetFloorWorldLocation(Floor)));
		}
		else if (Floor > 0)
		{
			Distance = FloorDistances[Floor - 1] + FVector::Dist(GetStopLocation(Floor - 1), GetStopLocation(Floor));
		}
		if (Floor > 0 && Distance <= FloorDistances[Floor - 1] + 1.f && HasActorBegunPlay())
		{
			UE_LOG(LogElevator, Warning, TEXT("%s: floor %d is not after floor %d on the track. Check the order and stops of Floors."),
				*GetName(), Floor, Floor - 1);
		}
		FloorDistances.Add(Distance);
	}
}

FVector ADestructibleElevator::GetTrackLocation(float Distance) const
{
	if (bUseTrackSpline)
	{
		return GetActorTransform().InverseTransformPosition(
			TrackSpline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World));
	}
	for (int32 Floor = 1; Floor < FloorDistances.Num(); ++Floor)
	{
		if (Distance <= FloorDistances[Floor] || Floor == FloorDistances.Num() - 1)
		{
			const float Length = FloorDistances[Floor] - FloorDistances[Floor - 1];
			const float Alpha = Length > KINDA_SMALL_NUMBER ? (Distance - FloorDistances[Floor - 1]) / Length : 1.f;
			return FMath::Lerp(GetStopLocation(Floor - 1), GetStopLocation(Floor), FMath::Clamp(Alpha, 0.f, 1.f));
		}
	}
	return Floors.IsEmpty() ? FVector::ZeroVector : GetStopLocation(0);
}

void ADestructibleElevator::PlaceCab()
{
	CabRoot->SetRelativeLocation(GetTrackLocation(TrackDistance));
}

int32 ADestructibleElevator::GetNearestFloor() const
{
	int32 Nearest = INDEX_NONE;
	for (int32 Floor = 0; Floor < FloorDistances.Num(); ++Floor)
	{
		if (Nearest == INDEX_NONE ||
			FMath::Abs(FloorDistances[Floor] - TrackDistance) < FMath::Abs(FloorDistances[Nearest] - TrackDistance)) Nearest = Floor;
	}
	return Nearest;
}

void ADestructibleElevator::MoveCab(float NewDistance)
{
	// The player's movement component knows nothing about moving floors, so the cab carries its riders.
	// This also holds while they jump. Enemies are ACharacters: their movement base already carries them.
	TArray<AActor*, TInlineAllocator<8>> Riders;
	ForEachLivingPlayer(GetWorld(), [&](ACharacterPlayer* Player)
	{
		if (IsActorInCab(Player) || IsActorOnRoof(Player)) Riders.Add(Player);
	});
	for (const UBoxComponent* Box : { CabVolume.Get(), RoofVolume.Get() })
	{
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByObjectType(Overlaps, Box->GetComponentLocation(), Box->GetComponentQuat(),
			FCollisionObjectQueryParams(PickupObjectChannel), FCollisionShape::MakeBox(Box->GetScaledBoxExtent()));
		for (const FOverlapResult& Overlap : Overlaps)
		{
			AActor* Pickup = Overlap.GetActor();
			if (!IsValid(Pickup) || !Pickup->IsA<AItemPickUp>() || Pickup->GetAttachParentActor()) continue;
			if (IsInsideBox(Box, Pickup->GetActorLocation())) Riders.AddUnique(Pickup);
		}
	}

	const FVector Before = CabRoot->GetComponentLocation();
	TrackDistance = NewDistance;
	PlaceCab();
	const FVector Delta = CabRoot->GetComponentLocation() - Before;
	for (AActor* Rider : Riders) Rider->SetActorLocation(Rider->GetActorLocation() + Delta);
}

#pragma endregion

#pragma region Controls

FText ADestructibleElevator::GetFloorName(int32 Floor) const
{
	return Floors.IsValidIndex(Floor) && !Floors[Floor].DisplayName.IsEmpty()
		? Floors[Floor].DisplayName : FText::AsNumber(Floor + 1);
}

AElevatorButton* ADestructibleElevator::SpawnButton(USceneComponent* Parent, const FVector& Offset,
	EElevatorButtonType Type, int32 Floor, const FText& Text)
{
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.ObjectFlags |= RF_Transient;
	AElevatorButton* Button = GetWorld()->SpawnActor<AElevatorButton>(
		ButtonClass ? ButtonClass.Get() : AElevatorButton::StaticClass(), Parent->GetComponentTransform(), Params);
	if (!Button) return nullptr;
	Button->SetupButton(this, Type, Floor, Text);
	Button->AttachToComponent(Parent, FAttachmentTransformRules::KeepWorldTransform);
	Button->SetActorRelativeLocation(Offset);
	SpawnedButtons.Add(Button);
	RegisterButton(Button);
	return Button;
}

void ADestructibleElevator::CreateButtons()
{
	if (AElevatorButton* Hatch = SpawnButton(HatchCenter, FVector::ZeroVector, EElevatorButtonType::Hatch, INDEX_NONE, FText::GetEmpty()))
	{
		// The prompt hangs below the ceiling, where nothing hides it.
		Hatch->MakeInvisibleArea(HatchExtent, FVector(0.f, 0.f, -40.f));
	}

	if (bCreateCabButtons)
	{
		// Seen from inside the cab, the panel's +Y is on the left.
		SpawnButton(CabPanel, FVector(0.f, ButtonSpacing * 0.5f, 0.f), EElevatorButtonType::DoorOpen, INDEX_NONE, FText::FromString(TEXT("<>")));
		SpawnButton(CabPanel, FVector(0.f, -ButtonSpacing * 0.5f, 0.f), EElevatorButtonType::DoorClose, INDEX_NONE, FText::FromString(TEXT("><")));
		const int32 Columns = FMath::Max(1, CabButtonColumns);
		for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
		{
			const FVector Offset(0.f, ((Columns - 1) * 0.5f - Floor % Columns) * ButtonSpacing, (1 + Floor / Columns) * ButtonSpacing);
			SpawnButton(CabPanel, Offset, EElevatorButtonType::Floor, Floor, GetFloorName(Floor));
		}
		CreatePanel(CabPanel);
		KeepDisplayAboveButtons();
	}

	if (!bCreateHallButtons) return;
	for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
	{
		const AElevatorLandingDoor* Door = Floors[Floor].LandingDoor;
		if (!IsValid(Door)) continue;
		if (Floor < Floors.Num() - 1)
			SpawnButton(Door->GetHallPanel(), FVector(0.f, 0.f, ButtonSpacing * 0.5f), EElevatorButtonType::HallUp, Floor, FText::FromString(TEXT("UP")));
		if (Floor > 0)
			SpawnButton(Door->GetHallPanel(), FVector(0.f, 0.f, -ButtonSpacing * 0.5f), EElevatorButtonType::HallDown, Floor, FText::FromString(TEXT("DN")));
		CreatePanel(Door->GetHallPanel());
	}
}

void ADestructibleElevator::CreatePanel(USceneComponent* Parent)
{
	UControlPanelComponent* Panel = NewObject<UControlPanelComponent>(Parent->GetOwner(), NAME_None, RF_Transient);
	Panel->SetupAttachment(Parent);
	Panel->RegisterComponent();
	for (const AElevatorButton* Button : SpawnedButtons)
	{
		if (IsValid(Button) && Button->GetRootComponent()->GetAttachParent() == Parent) Panel->AddButton(Button->GetPanelButton());
	}
	Panel->FitToButtons(PanelMargin);
	SpawnedPanels.Add(Panel);
}

void ADestructibleElevator::KeepDisplayAboveButtons()
{
	// Only where the display hangs over the buttons; a display placed elsewhere stays there.
	if (CabDisplay->GetAttachParent() != CabPanel) return;
	const FVector Location = CabDisplay->GetRelativeLocation();
	const FVector HalfSize = FVector(0.0, CabDisplay->GetDrawSize().X, CabDisplay->GetDrawSize().Y) * CabDisplay->GetRelativeScale3D() * 0.5;
	const int32 Columns = FMath::Max(1, CabButtonColumns);
	const float Top = (FMath::DivideAndRoundUp(Floors.Num(), Columns) + 0.5f) * ButtonSpacing;
	if (Location.Z < 0.0 || FMath::Abs(Location.Y) > HalfSize.Y + Columns * ButtonSpacing * 0.5f) return;
	CabDisplay->SetRelativeLocation(FVector(Location.X, Location.Y, FMath::Max(Location.Z, Top + HalfSize.Z)));
}

void ADestructibleElevator::RegisterButton(AElevatorButton* Button)
{
	Buttons.AddUnique(Button);
}

void ADestructibleElevator::RefreshButtons()
{
	for (const TWeakObjectPtr<AElevatorButton>& Entry : Buttons)
	{
		AElevatorButton* Button = Entry.Get();
		if (!Button) continue;
		const int32 Floor = Button->GetFloorIndex();
		bool bLit = false;
		if (CabCalls.IsValidIndex(Floor))
		{
			switch (Button->GetButtonType())
			{
			case EElevatorButtonType::Floor: bLit = CabCalls[Floor]; break;
			case EElevatorButtonType::HallUp: bLit = UpCalls[Floor]; break;
			case EElevatorButtonType::HallDown: bLit = DownCalls[Floor]; break;
			default: break;
			}
		}
		Button->SetLit(bLit);
	}
}

bool ADestructibleElevator::CanPressButton(EElevatorButtonType Type, int32 Floor, const AActor* Presser) const
{
	if (!IsValid(Presser)) return false;
	switch (Type)
	{
	case EElevatorButtonType::Hatch:
		return IsOutOfService() && !IsClimbing() && IsActorInCab(Presser) &&
			HatchAlpha == (bHatchOpen ? 1.f : 0.f);
	case EElevatorButtonType::DoorOpen:
		return IsOutOfService() ? CanForceCabDoors() || CanCrawlOut(Presser) : CurrentFloor != INDEX_NONE;
	case EElevatorButtonType::DoorClose:
		return !IsOutOfService() && State == EElevatorState::Open;
	default:
		return !IsOutOfService() && Floors.IsValidIndex(Floor);
	}
}

FText ADestructibleElevator::GetButtonText(EElevatorButtonType Type, int32 Floor) const
{
	switch (Type)
	{
	case EElevatorButtonType::HallUp: return NSLOCTEXT("Elevator", "CallUp", "위로 호출");
	case EElevatorButtonType::HallDown: return NSLOCTEXT("Elevator", "CallDown", "아래로 호출");
	case EElevatorButtonType::DoorOpen:
		if (!IsOutOfService()) return NSLOCTEXT("Elevator", "DoorOpen", "문 열기");
		return State == EElevatorState::Open ? NSLOCTEXT("Elevator", "CrawlOut", "밖으로 나가기") : NSLOCTEXT("Elevator", "ForceCabDoor", "문 강제로 열기");
	case EElevatorButtonType::DoorClose: return NSLOCTEXT("Elevator", "DoorClose", "문 닫기");
	case EElevatorButtonType::Hatch:
		return bHatchOpen ? NSLOCTEXT("Elevator", "ClimbHatch", "위로 올라가기") : NSLOCTEXT("Elevator", "OpenHatch", "탈출구 열기");
	default: return FText::Format(NSLOCTEXT("Elevator", "GoToFloor", "{0}층"), GetFloorName(Floor));
	}
}

void ADestructibleElevator::PressButton(EElevatorButtonType Type, int32 Floor, AActor* Presser)
{
	if (!CanPressButton(Type, Floor, Presser)) return;

	if (Type == EElevatorButtonType::Hatch)
	{
		if (bHatchOpen)
		{
			StartClimb(Cast<ACharacterPlayer>(Presser));
			return;
		}
		bHatchOpen = true;
		PlayCabSound(HatchSound);
		return;
	}

	if (Type == EElevatorButtonType::DoorOpen && CanCrawlOut(Presser))
	{
		StartCrawlOut(Cast<ACharacterPlayer>(Presser));
		return;
	}

	PlayCabSound(ButtonSound);
	SincePress = 0.f;
	switch (Type)
	{
	case EElevatorButtonType::DoorOpen:
		if (IsOutOfService()) BeginOpening(GetNearestFloor(), EElevatorDoorOrder::CabDoorFirst);
		else if (State == EElevatorState::Open)
		{
			StateElapsed = 0.f;
			// The outer door may have been closed by a room emergency.
			BeginOpening(CurrentFloor, OpenedOrder);
		}
		else if (State != EElevatorState::Opening) BeginOpening(CurrentFloor, DestinationDoorOrder);
		return;
	case EElevatorButtonType::DoorClose:
		bCloseRequested = true;
		return;
	default:
		break;
	}

	const bool bFromCab = Type == EElevatorButtonType::Floor;
	if (Floor == CurrentFloor)
	{
		// Already here: only the doors have to open.
		if (State == EElevatorState::Open) StateElapsed = 0.f;
		else if (State != EElevatorState::Opening) BeginOpening(Floor, bFromCab ? DestinationDoorOrder : CalledDoorOrder);
		return;
	}
	(bFromCab ? CabCalls : Type == EElevatorButtonType::HallUp ? UpCalls : DownCalls)[Floor] = true;
	RefreshButtons();
}

bool ADestructibleElevator::HasCallAt(int32 Floor) const
{
	return CabCalls[Floor] || UpCalls[Floor] || DownCalls[Floor];
}

bool ADestructibleElevator::HasCalls() const
{
	return CabCalls.Contains(true) || UpCalls.Contains(true) || DownCalls.Contains(true);
}

void ADestructibleElevator::ClearCalls()
{
	CabCalls.Init(false, Floors.Num());
	UpCalls.Init(false, Floors.Num());
	DownCalls.Init(false, Floors.Num());
	RefreshButtons();
}

int32 ADestructibleElevator::SelectTargetFloor()
{
	// Collective control, like a real elevator: serve everything on the way, then turn around.
	const float BrakingDistance = Speed * Speed / (2.f * FMath::Max(Acceleration, 1.f));
	if (Direction == 0)
	{
		int32 Nearest = INDEX_NONE;
		for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
		{
			if (HasCallAt(Floor) && (Nearest == INDEX_NONE ||
				FMath::Abs(FloorDistances[Floor] - TrackDistance) < FMath::Abs(FloorDistances[Nearest] - TrackDistance))) Nearest = Floor;
		}
		if (Nearest == INDEX_NONE) return INDEX_NONE;
		Direction = FloorDistances[Nearest] >= TrackDistance ? 1 : -1;
	}

	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		const TArray<bool>& SameWay = Direction > 0 ? UpCalls : DownCalls;
		int32 NearestStop = INDEX_NONE;
		int32 Farthest = INDEX_NONE;
		for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
		{
			const float Ahead = (FloorDistances[Floor] - TrackDistance) * Direction;
			// A floor the cab can no longer stop at waits for the next pass.
			if (!HasCallAt(Floor) || Ahead < 0.f || (Floor != TargetFloor && Ahead < BrakingDistance)) continue;
			if ((CabCalls[Floor] || SameWay[Floor]) &&
				(NearestStop == INDEX_NONE || Ahead < (FloorDistances[NearestStop] - TrackDistance) * Direction)) NearestStop = Floor;
			if (Farthest == INDEX_NONE || Ahead > (FloorDistances[Farthest] - TrackDistance) * Direction) Farthest = Floor;
		}
		if (NearestStop != INDEX_NONE) return NearestStop;
		if (Farthest != INDEX_NONE) return Farthest;
		if (Speed > 0.f) return TargetFloor;
		Direction = -Direction;
	}
	return INDEX_NONE;
}

void ADestructibleElevator::ServeFloor(int32 Floor)
{
	bool bMoreAhead = false;
	for (int32 Other = 0; Other < Floors.Num(); ++Other)
	{
		bMoreAhead |= (Other - Floor) * Direction > 0 && HasCallAt(Other);
	}
	CabCalls[Floor] = false;
	if (Direction > 0 || !bMoreAhead) UpCalls[Floor] = false;
	if (Direction < 0 || !bMoreAhead) DownCalls[Floor] = false;
	if (!HasCalls()) Direction = 0;
	RefreshButtons();
}

#pragma endregion

#pragma region State

void ADestructibleElevator::SetState(EElevatorState NewState)
{
	StateElapsed = 0.f;
	if (State == NewState) return;
	State = NewState;
	UpdateMovingSound();
	OnElevatorStateChanged.Broadcast(this, State);
}

void ADestructibleElevator::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (Floors.IsEmpty()) return;

	StateElapsed += DeltaTime;
	SincePress += DeltaTime;
	HoldRemaining = FMath::Max(0.f, HoldRemaining - DeltaTime);
	UpdateHatch(DeltaTime);
	UpdateClimb(DeltaTime);

	switch (State)
	{
	case EElevatorState::Idle:
	case EElevatorState::Stopped:
		if (!IsOutOfService() && HasCalls() && !IsPlayerOnRoof()) BeginClosing();
		break;
	case EElevatorState::Opening:
		if (DriveDoors(true, DeltaTime)) SetState(EElevatorState::Open);
		break;
	case EElevatorState::Open:
		UpdateOpen(DeltaTime);
		break;
	case EElevatorState::Closing:
		UpdateClosing(DeltaTime);
		break;
	case EElevatorState::Moving:
		UpdateMoving(DeltaTime);
		break;
	}
}

void ADestructibleElevator::BeginOpening(int32 Floor, EElevatorDoorOrder Order)
{
	DoorFloor = Floor;
	OpenedOrder = Order;
	bCloseRequested = false;
	if (CabDoorAlpha <= 0.f) PlayCabSound(CabDoorSound);
	SetState(EElevatorState::Opening);
}

void ADestructibleElevator::BeginClosing()
{
	bCloseRequested = false;
	if (CabDoorAlpha > 0.f) PlayCabSound(CabDoorSound);
	SetState(EElevatorState::Closing);
}

void ADestructibleElevator::UpdateOpen(float DeltaTime)
{
	if (IsOutOfService()) return;
	const bool bDepart = HasCalls() && StateElapsed >= MinimumOpenTime && SincePress >= DepartureDelay && !IsPlayerOnRoof();
	const bool bAutoClose = bAutoCloseDoors && StateElapsed >= AutoCloseDelay;
	if (!bCloseRequested && !bDepart && !bAutoClose) return;
	if (IsDoorwayBlocked())
	{
		bCloseRequested = false;
		HoldRemaining = 1.f;
		return;
	}
	if (bCloseRequested || HoldRemaining <= 0.f) BeginClosing();
}

void ADestructibleElevator::UpdateClosing(float DeltaTime)
{
	const AElevatorLandingDoor* Landing = Floors.IsValidIndex(DoorFloor) ? Floors[DoorFloor].LandingDoor.Get() : nullptr;
	const bool bDoorsClosed = CabDoorAlpha <= 0.f && (!IsValid(Landing) || Landing->IsSettled(false));
	if (!bDoorsClosed && DoorFloor != INDEX_NONE && IsDoorwayBlocked())
	{
		HoldRemaining = 1.f;
		BeginOpening(DoorFloor, OpenedOrder);
		return;
	}
	if (!DriveDoors(false, DeltaTime)) return;

	if (!HasCalls())
	{
		SetState(CurrentFloor != INDEX_NONE ? EElevatorState::Idle : EElevatorState::Stopped);
		return;
	}
	if (!PrepareToTravel()) return;
	CurrentFloor = DoorFloor = TargetFloor = INDEX_NONE;
	Speed = 0.f;
	SetState(EElevatorState::Moving);
}

bool ADestructibleElevator::PrepareToTravel()
{
	// Never start under somebody on the roof or in the hatch.
	if (IsClimbing() || IsPlayerOnRoof()) return false;
	if (bHatchOpen)
	{
		bHatchOpen = false;
		PlayCabSound(HatchSound);
	}
	return HatchAlpha <= 0.f;
}

void ADestructibleElevator::UpdateMoving(float DeltaTime)
{
	TargetFloor = SelectTargetFloor();
	if (TargetFloor == INDEX_NONE)
	{
		SetState(EElevatorState::Stopped);
		return;
	}
	if (IsPlayerInTheWay())
	{
		Speed = 0.f;
		return;
	}

	const float Remaining = FMath::Abs(FloorDistances[TargetFloor] - TrackDistance);
	Speed = FMath::Min3(Speed + Acceleration * DeltaTime, MaxSpeed, FMath::Max(3.f, FMath::Sqrt(2.f * Acceleration * Remaining)));
	const float Step = Speed * DeltaTime;
	if (Step < Remaining - 0.05f)
	{
		MoveCab(TrackDistance + Step * Direction);
		return;
	}

	MoveCab(FloorDistances[TargetFloor]);
	Speed = 0.f;
	CurrentFloor = TargetFloor;
	TargetFloor = INDEX_NONE;
	const bool bChosenInCab = CabCalls[CurrentFloor];
	ServeFloor(CurrentFloor);
	PlayCabSound(ArrivalSound);
	BeginOpening(CurrentFloor, bChosenInCab ? DestinationDoorOrder : CalledDoorOrder);
	OnFloorReached.Broadcast(this, CurrentFloor);
}

bool ADestructibleElevator::IsPlayerOnRoof() const
{
	bool bFound = false;
	ForEachLivingPlayer(GetWorld(), [&](const ACharacterPlayer* Player) { bFound |= IsActorOnRoof(Player); });
	return bFound;
}

bool ADestructibleElevator::IsPlayerInTheWay() const
{
	if (IsPlayerOnRoof()) return true;
	if (GetTrackLocation(FloorDistances[TargetFloor]).Z >= GetTrackLocation(TrackDistance).Z) return false;
	// Going down onto somebody in the shaft.
	const float BrakingDistance = Speed * Speed / (2.f * FMath::Max(Acceleration, 1.f));
	bool bFound = false;
	ForEachLivingPlayer(GetWorld(), [&](ACharacterPlayer* Player)
	{
		const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
		const FVector Local = CabVolume->GetComponentTransform().InverseTransformPosition(Player->GetActorLocation());
		const FVector Extent = CabVolume->GetUnscaledBoxExtent() + FVector(Capsule->GetScaledCapsuleRadius());
		const double BelowFloor = -CabVolume->GetUnscaledBoxExtent().Z - Local.Z;
		bFound |= FMath::Abs(Local.X) < Extent.X && FMath::Abs(Local.Y) < Extent.Y && BelowFloor > 0.0 &&
			BelowFloor < Capsule->GetScaledCapsuleHalfHeight() + 40.0 + BrakingDistance;
	});
	return bFound;
}

bool ADestructibleElevator::IsActorInCab(const AActor* Actor) const
{
	return IsValid(Actor) && IsInsideBox(CabVolume, Actor->GetActorLocation());
}

bool ADestructibleElevator::IsActorOnRoof(const AActor* Actor) const
{
	return IsValid(Actor) && IsInsideBox(RoofVolume, Actor->GetActorLocation());
}

#pragma endregion

#pragma region Doors

bool ADestructibleElevator::IsPawnInBox(const UBoxComponent* Box)
{
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(PlayerObjectChannel);
	TArray<FOverlapResult> Overlaps;
	Box->GetWorld()->OverlapMultiByObjectType(Overlaps, Box->GetComponentLocation(), Box->GetComponentQuat(), Objects,
		FCollisionShape::MakeBox(Box->GetScaledBoxExtent()));
	return Overlaps.ContainsByPredicate([](const FOverlapResult& Overlap) { return Cast<APawn>(Overlap.GetActor()) != nullptr; });
}

bool ADestructibleElevator::IsDoorwayBlocked() const
{
	const AElevatorLandingDoor* Landing = Floors.IsValidIndex(DoorFloor) ? Floors[DoorFloor].LandingDoor.Get() : nullptr;
	return IsPawnInBox(CabDoorway) || (IsValid(Landing) && Landing->IsDoorwayBlocked());
}

void ADestructibleElevator::ApplyCabDoors()
{
	const float Alpha = FMath::SmoothStep(0.f, 1.f, CabDoorAlpha);
	CabDoorLeft->SetRelativeLocation(CabDoorLeftClosed + CabDoorLeftSlide * Alpha);
	CabDoorRight->SetRelativeLocation(CabDoorRightClosed + CabDoorRightSlide * Alpha);
}

bool ADestructibleElevator::DriveDoors(bool bOpen, float DeltaTime)
{
	EElevatorDoorOrder Order = OpenedOrder;
	if (!bOpen)
	{
		switch (DoorCloseOrder)
		{
		case EElevatorDoorCloseOrder::ReverseOfOpening:
			if (OpenedOrder == EElevatorDoorOrder::LandingDoorFirst) Order = EElevatorDoorOrder::CabDoorFirst;
			else if (OpenedOrder == EElevatorDoorOrder::CabDoorFirst) Order = EElevatorDoorOrder::LandingDoorFirst;
			break;
		case EElevatorDoorCloseOrder::LandingDoorFirst: Order = EElevatorDoorOrder::LandingDoorFirst; break;
		case EElevatorDoorCloseOrder::CabDoorFirst: Order = EElevatorDoorOrder::CabDoorFirst; break;
		case EElevatorDoorCloseOrder::Together: Order = EElevatorDoorOrder::Together; break;
		}
	}

	AElevatorLandingDoor* Landing = Floors.IsValidIndex(DoorFloor) ? Floors[DoorFloor].LandingDoor.Get() : nullptr;
	const float CabTarget = bOpen ? 1.f : 0.f;
	const auto IsLandingDone = [&] { return !IsValid(Landing) || Landing->IsSettled(bOpen); };

	const bool bMoveLanding = Order != EElevatorDoorOrder::CabDoorFirst || CabDoorAlpha == CabTarget;
	const bool bMoveCab = Order != EElevatorDoorOrder::LandingDoorFirst || IsLandingDone();
	if (bMoveLanding && !IsLandingDone()) Landing->DriveByElevator(bOpen);
	if (bMoveCab && CabDoorAlpha != CabTarget)
	{
		CabDoorAlpha = FMath::FInterpConstantTo(CabDoorAlpha, CabTarget, DeltaTime, 1.f / FMath::Max(CabDoorDuration, 0.05f));
		ApplyCabDoors();
	}
	bool bDone = CabDoorAlpha == CabTarget && IsLandingDone();

	// Interlock: the cab leaves only when every other landing door is closed too (one may have been forced open).
	if (!bOpen)
	{
		for (int32 Floor = 0; Floor < Floors.Num(); ++Floor)
		{
			AElevatorLandingDoor* Other = Floors[Floor].LandingDoor;
			if (Floor == DoorFloor || !IsValid(Other) || Other->IsSettled(false)) continue;
			bDone = false;
			if (!Other->IsDoorwayBlocked()) Other->DriveByElevator(false);
		}
	}
	return bDone;
}

#pragma endregion

#pragma region Power

void ADestructibleElevator::SetExternalPowerAvailable(bool bAvailable)
{
	const bool bWasOut = IsOutOfService();
	bHasExternalPower = bAvailable;
	if (!HasActorBegunPlay() || bWasOut == IsOutOfService()) return;
	if (IsOutOfService()) HandleOutOfService();
	else HandleBackInService();
}

void ADestructibleElevator::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	const bool bWasOut = IsOutOfService();
	Super::BreakObject(HitLocation, HitDirection);
	if (!bWasOut && IsOutOfService()) HandleOutOfService();
}

void ADestructibleElevator::RestoreDestructibleObject()
{
	const bool bWasOut = IsOutOfService();
	Super::RestoreDestructibleObject();
	UpdatePlaceholderParts();
	if (bWasOut && !IsOutOfService()) HandleBackInService();
}

FVector ADestructibleElevator::GetRepairPoint(const FVector& ViewLocation) const
{
	FVector Best = CabPanel->GetComponentLocation();
	for (const FElevatorFloor& Floor : Floors)
	{
		const USceneComponent* Panel = IsValid(Floor.LandingDoor) ? Floor.LandingDoor->GetHallPanel() : nullptr;
		if (Panel && FVector::DistSquared(Panel->GetComponentLocation(), ViewLocation) < FVector::DistSquared(Best, ViewLocation))
		{
			Best = Panel->GetComponentLocation();
		}
	}
	return Best;
}

void ADestructibleElevator::HandleOutOfService()
{
	ClearCalls();
	Direction = 0;
	bCloseRequested = false;
	switch (State)
	{
	case EElevatorState::Moving:
		// Stops exactly here.
		Speed = 0.f;
		TargetFloor = INDEX_NONE;
		PlayCabSound(EmergencyStopSound);
		SetState(EElevatorState::Stopped);
		if (!HasRoofEscapeRoute() && !CanForceCabDoors())
		{
			UE_LOG(LogElevator, Warning, TEXT("%s stopped where no landing door can be reached. Add a ladder to the shaft or reduce the distance between floors."), *GetName());
		}
		break;
	case EElevatorState::Closing:
	{
		// Half-closed doors go back open, so a cab at a floor is not turned into a trap.
		const AElevatorLandingDoor* Landing = Floors.IsValidIndex(DoorFloor) ? Floors[DoorFloor].LandingDoor.Get() : nullptr;
		const bool bAnyOpen = CabDoorAlpha > 0.f || (IsValid(Landing) && !Landing->IsSettled(false));
		if (DoorFloor != INDEX_NONE && bAnyOpen) BeginOpening(DoorFloor, OpenedOrder);
		else SetState(CurrentFloor != INDEX_NONE ? EElevatorState::Idle : EElevatorState::Stopped);
		break;
	}
	default:
		break;
	}
	UpdateServiceVisuals();
	OnServiceChanged.Broadcast(this, false);
}

void ADestructibleElevator::HandleBackInService()
{
	// The cab waits where it is until somebody presses a button.
	UpdateServiceVisuals();
	OnServiceChanged.Broadcast(this, true);
}

void ADestructibleElevator::UpdateServiceVisuals()
{
	CabLight->SetVisibility(!IsOutOfService());
	EmergencyCabLight->SetVisibility(IsOutOfService());
}

#pragma endregion

#pragma region Escape

void ADestructibleElevator::ApplyHatch()
{
	const FQuat Offset = FQuat::Slerp(FQuat::Identity, HatchOpenRotation.Quaternion(), FMath::SmoothStep(0.f, 1.f, HatchAlpha));
	HatchPivot->SetRelativeRotation(HatchClosedRotation * Offset);
}

void ADestructibleElevator::UpdateHatch(float DeltaTime)
{
	const float Target = bHatchOpen ? 1.f : 0.f;
	if (HatchAlpha == Target) return;
	HatchAlpha = FMath::FInterpConstantTo(HatchAlpha, Target, DeltaTime, 1.f / FMath::Max(HatchDuration, 0.05f));
	ApplyHatch();
}

bool ADestructibleElevator::HasRoofEscapeRoute() const
{
	const double Roof = RoofExitPoint->GetComponentLocation().Z;
	for (const FElevatorFloor& Floor : Floors)
	{
		const AElevatorLandingDoor* Door = Floor.LandingDoor;
		if (!IsValid(Door) || Door->IsEmergencyLocked()) continue;
		const FBox Doorway = Door->GetDoorwayBounds();
		if (Doorway.Min.Z - Roof <= EscapeReachHeight &&
			Doorway.Max.Z - FMath::Max(Doorway.Min.Z, Roof) >= MinimumEscapeOpening) return true;
	}
	return false;
}

bool ADestructibleElevator::CanForceCabDoors() const
{
	if (!IsOutOfService() || CabDoorAlpha > 0.f ||
		(State != EElevatorState::Idle && State != EElevatorState::Stopped)) return false;
	if (CurrentFloor != INDEX_NONE) return true;
	// Where no landing door can be reached from the roof, such as just below the top floor, the cab doors are the way out.
	const int32 Nearest = GetNearestFloor();
	if (Nearest == INDEX_NONE || !IsValid(Floors[Nearest].LandingDoor) || HasRoofEscapeRoute()) return false;
	const FBox Landing = Floors[Nearest].LandingDoor->GetDoorwayBounds();
	const FBox Cab = CabDoorway->CalcBounds(CabDoorway->GetComponentTransform()).GetBox();
	return FMath::Min(Landing.Max.Z, Cab.Max.Z) - FMath::Max(Landing.Min.Z, Cab.Min.Z) >= MinimumEscapeOpening;
}

void ADestructibleElevator::StartClimb(ACharacterPlayer* Player)
{
	UPlayerMovementComponent* Movement = IsValid(Player) ? Player->GetPlayerMovementComponent() : nullptr;
	if (!IsValid(Movement) || !IsValid(Player->GetCapsuleComponent())) return;

	const double HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Hatch = HatchCenter->GetComponentLocation();
	const FVector Exit = RoofExitPoint->GetComponentLocation() + FVector(0.0, 0.0, HalfHeight + 0.5);
	const FVector Under(Hatch.X, Hatch.Y, Player->GetActorLocation().Z);
	const FVector Above(Hatch.X, Hatch.Y, Exit.Z + 2.0);
	// The cab itself is ignored on the way up: the opening is authored to fit.
	if (!IsCapsulePathClear(Player, Under, Above, this) || !IsCapsulePathClear(Player, Above, Exit + FVector(0.0, 0.0, 2.0), nullptr)) return;
	BeginClimbPath(Player, { Under, Above, Exit });
}

bool ADestructibleElevator::CanCrawlOut(const AActor* Actor) const
{
	if (!IsOutOfService() || CurrentFloor != INDEX_NONE || State != EElevatorState::Open || IsClimbing() ||
		!Floors.IsValidIndex(DoorFloor) || !IsActorInCab(Actor)) return false;
	const AElevatorLandingDoor* Landing = Floors[DoorFloor].LandingDoor;
	return IsValid(Landing) && (Landing->IsDoorOpen() || Landing->IsDead());
}

void ADestructibleElevator::StartCrawlOut(ACharacterPlayer* Player)
{
	if (!IsValid(Player) || !IsValid(Player->GetCapsuleComponent())) return;
	const FVector Door = Floors[DoorFloor].LandingDoor->GetActorLocation();
	const FVector ToShaft = (GetFloorWorldLocation(DoorFloor) - Door).GetSafeNormal2D();
	FVector Inside = Door + ToShaft * 70.0;
	Inside.Z = Player->GetActorLocation().Z;
	const FVector Outside = Door - ToShaft * 80.0 + FVector(0.0, 0.0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 0.5);
	// The gap can be lower than the player, so only the end of the path has to be free.
	if (!IsCapsulePathClear(Player, Outside + FVector(0.0, 0.0, 1.0), Outside + FVector(0.0, 0.0, 2.0), nullptr)) return;
	BeginClimbPath(Player, { Inside, Outside });
}

void ADestructibleElevator::BeginClimbPath(ACharacterPlayer* Player, std::initializer_list<FVector> Path)
{
	if (!Player->GetPlayerMovementComponent()->BeginScriptedMovement(this)) return; // in the air, dashing, downed...
	Climber = Player;
	ClimbPath = Path;
}

void ADestructibleElevator::UpdateClimb(float DeltaTime)
{
	if (ClimbPath.IsEmpty()) return;
	ACharacterPlayer* Player = Climber.Get();
	const UPlayerMovementComponent* Movement = IsValid(Player) ? Player->GetPlayerMovementComponent() : nullptr;
	// Teleports, loads and going down revoke the scripted movement.
	if (!IsValid(Movement) || !Movement->IsScriptedMovementDriver(this) || Movement->IsIncapacitated())
	{
		StopClimb();
		return;
	}

	FVector Location = Player->GetActorLocation();
	double Budget = ClimbSpeed * DeltaTime;
	while (!ClimbPath.IsEmpty() && Budget > 0.0)
	{
		const double Distance = FVector::Dist(Location, ClimbPath[0]);
		if (Distance > Budget)
		{
			Location += (ClimbPath[0] - Location) / Distance * Budget;
			break;
		}
		Budget -= Distance;
		Location = ClimbPath[0];
		ClimbPath.RemoveAt(0);
	}
	Player->SetActorLocation(Location);
	if (ClimbPath.IsEmpty()) StopClimb();
}

void ADestructibleElevator::StopClimb()
{
	ClimbPath.Reset();
	if (ACharacterPlayer* Player = Climber.Get())
	{
		if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent()) Movement->EndScriptedMovement(this);
	}
	Climber.Reset();
}

#pragma endregion

#pragma region Sound

void ADestructibleElevator::PlayCabSound(USoundBase* Sound) const
{
	if (Sound && HasActorBegunPlay()) UGameplayStatics::SpawnSoundAttached(Sound, CabRoot);
}

void ADestructibleElevator::UpdateMovingSound()
{
	if (State == EElevatorState::Moving)
	{
		if (MovingLoopSound && !IsValid(ActiveMovingSound)) ActiveMovingSound = UGameplayStatics::SpawnSoundAttached(MovingLoopSound, CabRoot);
		return;
	}
	if (IsValid(ActiveMovingSound)) ActiveMovingSound->Stop();
	ActiveMovingSound = nullptr;
}

#pragma endregion

#pragma region Save

void ADestructibleElevator::OnBeforeSave()
{
	Super::OnBeforeSave();
	SavedElevator.Version = 1;
	SavedElevator.State = State;
	SavedElevator.TrackDistance = TrackDistance;
	SavedElevator.CabDoorAlpha = CabDoorAlpha;
	SavedElevator.HatchAlpha = HatchAlpha;
	SavedElevator.bHatchOpen = bHatchOpen;
	SavedElevator.CurrentFloor = CurrentFloor;
	SavedElevator.DoorFloor = DoorFloor;
	SavedElevator.Direction = Direction;
	SavedElevator.OpenedOrder = OpenedOrder;
	SavedElevator.CabCalls = CabCalls;
	SavedElevator.UpCalls = UpCalls;
	SavedElevator.DownCalls = DownCalls;
}

void ADestructibleElevator::OnAfterLoad()
{
	StopClimb();
	Super::OnAfterLoad();
	UpdatePlaceholderParts();

	// A save made with a different list of floors cannot be applied; the cab then stays at its start.
	const int32 Count = Floors.Num();
	if (SavedElevator.Version >= 1 && SavedElevator.CabCalls.Num() == Count && SavedElevator.UpCalls.Num() == Count &&
		SavedElevator.DownCalls.Num() == Count && (SavedElevator.CurrentFloor == INDEX_NONE || Floors.IsValidIndex(SavedElevator.CurrentFloor)))
	{
		TrackDistance = SavedElevator.TrackDistance;
		CabDoorAlpha = SavedElevator.CabDoorAlpha;
		HatchAlpha = SavedElevator.HatchAlpha;
		bHatchOpen = SavedElevator.bHatchOpen;
		CurrentFloor = SavedElevator.CurrentFloor;
		DoorFloor = SavedElevator.DoorFloor;
		Direction = SavedElevator.Direction;
		OpenedOrder = SavedElevator.OpenedOrder;
		CabCalls = SavedElevator.CabCalls;
		UpCalls = SavedElevator.UpCalls;
		DownCalls = SavedElevator.DownCalls;
		TargetFloor = INDEX_NONE;
		Speed = 0.f;
		bCloseRequested = false;
		// Riders are restored by their own save data, so the cab moves alone here.
		PlaceCab();
		ApplyCabDoors();
		ApplyHatch();
		SetState(SavedElevator.State);
	}
	RefreshButtons();
	UpdateServiceVisuals();
}

#pragma endregion
