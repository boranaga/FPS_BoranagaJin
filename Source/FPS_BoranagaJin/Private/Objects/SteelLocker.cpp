#include "Objects/SteelLocker.h"

#include "Components/BoxComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ASteelLocker::ASteelLocker()
{
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_Body"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LeftMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_DoorL"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RightMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_DoorR"));
	// The locker has no debris of its own yet. The container's is of the same steel and also lies flat on the floor.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DebrisMesh(
		TEXT("/Game/BORANAGA/Objects/Container/SM_ContainerBroken"));
	static ConstructorHelpers::FObjectFinder<USoundBase> BreakSoundFinder(
		TEXT("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Break"));

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	SetRootComponent(Body);
	SceneRoot->SetupAttachment(Body);

	IntactMesh->SetStaticMesh(BodyMesh.Object);
	BrokenMesh->SetStaticMesh(DebrisMesh.Object);

	// Each door mesh has its origin on the hinge line, so rotating the component swings it.
	LidPivot->SetRelativeLocation(FVector(-39.6f, 25.9f, 100.f));
	LidMesh->SetStaticMesh(LeftMesh.Object);

	RightDoor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightDoor"));
	RightDoor->SetStaticMesh(RightMesh.Object);
	RightDoor->SetupAttachment(Body);
	RightDoor->SetRelativeLocation(FVector(39.6f, 25.9f, 100.f));
	RightDoor->SetCanEverAffectNavigation(false);

	// From wall to wall and from the floor of the locker to its top.
	InteriorVolume->SetRelativeLocation(FVector(0.f, 1.f, 100.f));
	InteriorVolume->SetBoxExtent(FVector(38.5f, 24.5f, 88.5f));

	// Next to the left handle, so the prompt follows the door.
	InteractionPoint->SetRelativeLocation(FVector(33.f, 5.f, 0.f));

	LidOpenRotation = FRotator(0.f, 105.f, 0.f);
	LidMoveTime = 0.5f;
	OpenInteractionText = NSLOCTEXT("SteelLocker", "Open", "열기");
	CloseInteractionText = NSLOCTEXT("SteelLocker", "Close", "닫기");

	MaxHealth = 200.f;
	bCanBurn = false;
	bSimulateBrokenMesh = false;
	BreakSound = BreakSoundFinder.Object;
}

void ASteelLocker::Serialize(FArchive& Ar)
{
	// The constructor made a random ID. Without this, PostLoad could not tell it from one that comes from the map.
	if (Ar.IsLoading() && Ar.GetLinker() && !IsTemplate()) { InstanceID.Invalidate(); }
	Super::Serialize(Ar);
}

void ASteelLocker::PostLoad()
{
	Super::PostLoad();
	// Those lockers also saved the prompt as a child of the old left door component, which is gone.
	if (InteractionPoint->GetAttachParent() != LidPivot) { InteractionPoint->SetupAttachment(LidPivot); }

	// Maps saved before the locker was a container have no ID for it. The path gives the same one every time.
	if (!IsTemplate() && !InstanceID.IsValid())
	{
		InstanceID = FGuid::NewDeterministicGuid(UWorld::RemovePIEPrefix(GetPathName()));
	}
}

void ASteelLocker::UpdateLid()
{
	Super::UpdateLid();

	RightDoor->SetRelativeRotation(FRotator(0.f, RightOpenYaw * FMath::SmoothStep(0.f, 1.f, OpenAlpha), 0.f));
	RightDoor->SetVisibility(LidMesh->GetVisibleFlag());
	RightDoor->SetCollisionEnabled(LidMesh->GetCollisionEnabled());
}

bool ASteelLocker::IsLidComponent(const UPrimitiveComponent* Component) const
{
	return Super::IsLidComponent(Component) || (Component && Component == RightDoor);
}
