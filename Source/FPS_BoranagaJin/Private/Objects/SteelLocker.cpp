#include "Objects/SteelLocker.h"

#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ASteelLocker::ASteelLocker()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_Body"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LeftMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_DoorL"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> RightMesh(
		TEXT("/Game/Fab/Furniture/SM_Furn_SteelLocker_DoorR"));

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetStaticMesh(BodyMesh.Object);
	SetRootComponent(Body);

	// Each door mesh has its origin on the hinge line, so rotating the component swings it.
	LeftDoor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftDoor"));
	LeftDoor->SetStaticMesh(LeftMesh.Object);
	LeftDoor->SetupAttachment(Body);
	LeftDoor->SetRelativeLocation(FVector(-39.6f, 25.9f, 100.f));

	RightDoor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightDoor"));
	RightDoor->SetStaticMesh(RightMesh.Object);
	RightDoor->SetupAttachment(Body);
	RightDoor->SetRelativeLocation(FVector(39.6f, 25.9f, 100.f));

	// Next to the left handle, so the prompt follows the door.
	InteractionPoint = CreateDefaultSubobject<UInteractionPointComponent>(TEXT("InteractionPoint"));
	InteractionPoint->SetupAttachment(LeftDoor);
	InteractionPoint->SetRelativeLocation(FVector(33.f, 5.f, 0.f));
}

void ASteelLocker::BeginPlay()
{
	Super::BeginPlay();

	bOpen = bStartOpen;
	OpenAlpha = bOpen ? 1.f : 0.f;
	ApplyDoorRotation();
}

void ASteelLocker::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Target = bOpen ? 1.f : 0.f;
	OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, Target, DeltaSeconds, 1.f / FMath::Max(OpenDuration, 0.05f));
	ApplyDoorRotation();

	if (FMath::IsNearlyEqual(OpenAlpha, Target))
	{
		SetActorTickEnabled(false);
	}
}

void ASteelLocker::ApplyDoorRotation()
{
	const float Eased = FMath::SmoothStep(0.f, 1.f, OpenAlpha);
	LeftDoor->SetRelativeRotation(FRotator(0.f, LeftOpenYaw * Eased, 0.f));
	RightDoor->SetRelativeRotation(FRotator(0.f, RightOpenYaw * Eased, 0.f));
}

void ASteelLocker::Interact_Implementation(AActor* Interactor)
{
	bOpen = !bOpen;
	SetActorTickEnabled(true);

	if (USoundBase* Sound = bOpen ? OpenSound : CloseSound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
	}
}

bool ASteelLocker::CanInteract_Implementation(AActor* Interactor) const
{
	if (!bOpen)
	{
		return true;
	}

	// Interactable actors take priority over nearby items. While open, claim the focus only
	// when the player looks at a door, otherwise the locker would hide the items inside it.
	const APawn* Pawn = Cast<APawn>(Interactor);
	if (!Pawn || !GetWorld())
	{
		return false;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Pawn->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	if (const AController* Controller = Pawn->GetController())
	{
		Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);
	}

	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SteelLockerDoorTrace), false, Interactor);
	const bool bHit = GetWorld()->LineTraceSingleByChannel(
		Hit, ViewLocation, ViewLocation + ViewRotation.Vector() * 500.f, ECC_Visibility, Params);

	return bHit && (Hit.GetComponent() == LeftDoor || Hit.GetComponent() == RightDoor);
}

FText ASteelLocker::GetInteractionText_Implementation(AActor* Interactor) const
{
	return bOpen
		? NSLOCTEXT("SteelLocker", "Close", "닫기")
		: NSLOCTEXT("SteelLocker", "Open", "열기");
}
