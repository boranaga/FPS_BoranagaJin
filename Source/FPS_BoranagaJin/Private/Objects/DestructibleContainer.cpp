#include "Objects/DestructibleContainer.h"

#include "Components/BoxComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Controller.h"
#include "GameFramework/Pawn.h"
#include "GeometryCollection/GeometryCollectionComponent.h"
#include "Items/ItemCarryBodyComponent.h"
#include "Items/ItemPickUp.h"
#include "Kismet/GameplayStatics.h"
#include "Perception/AISense_Hearing.h"
#include "Sound/SoundBase.h"

ADestructibleContainer::ADestructibleContainer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	bSynchronizeMeshTransforms = true;

	LidPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LidPivot"));
	LidPivot->SetupAttachment(SceneRoot);
	LidPivot->SetRelativeLocation(FVector(-25.f, 0.f, 40.f));

	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidPivot);
	// The body cuts the NavMesh already. A moving lid would rebuild it.
	LidMesh->SetCanEverAffectNavigation(false);

	InteriorVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("InteriorVolume"));
	InteriorVolume->SetupAttachment(SceneRoot);
	InteriorVolume->SetRelativeLocation(FVector(0.f, 0.f, 22.f));
	InteriorVolume->SetBoxExtent(FVector(23.f, 48.f, 20.f));
	InteriorVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InteriorVolume->SetGenerateOverlapEvents(false);
	InteriorVolume->SetCanEverAffectNavigation(false);

	InteractionPoint = CreateDefaultSubobject<UInteractionPointComponent>(TEXT("InteractionPoint"));
	InteractionPoint->SetupAttachment(LidPivot);
	InteractionPoint->SetRelativeLocation(FVector(50.f, 0.f, 5.f));
}

void ADestructibleContainer::BeginPlay()
{
	Super::BeginPlay();

	// The debris neither stops anyone nor holds up the pickups that fall out.
	for (UPrimitiveComponent* Debris : { static_cast<UPrimitiveComponent*>(BrokenMesh), static_cast<UPrimitiveComponent*>(FracturedMesh) })
	{
		Debris->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		Debris->SetCollisionResponseToChannel(ECC_GameTraceChannel2, ECR_Ignore); // Player
		Debris->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
		Debris->SetCanEverAffectNavigation(false);
	}

	ClosedLid = LidPivot->GetRelativeTransform();
	bOpen = bStartOpen;
	OpenAlpha = bOpen ? 1.f : 0.f;
	UpdateLid();
}

void ADestructibleContainer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	OpenAlpha = FMath::FInterpConstantTo(OpenAlpha, bOpen ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(LidMoveTime, 0.05f));
	UpdateLid();
}

void ADestructibleContainer::UpdateLid()
{
	const float Eased = FMath::SmoothStep(0.f, 1.f, OpenAlpha);
	LidPivot->SetRelativeLocationAndRotation(ClosedLid.TransformPositionNoScale(LidOpenOffset * Eased),
		ClosedLid.GetRotation() * (LidOpenRotation * Eased).Quaternion());

	const bool bWhole = IntactMesh->IsVisible();
	LidMesh->SetVisibility(bWhole);
	LidMesh->SetCollisionEnabled(bWhole ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	SetActorTickEnabled(bWhole && IsLidMoving());
}

bool ADestructibleContainer::IsLidComponent(const UPrimitiveComponent* Component) const
{
	return Component && Component == LidMesh;
}

void ADestructibleContainer::SetLidOpen(bool bNewOpen)
{
	if (bDestroyed || bOpen == bNewOpen) { return; }
	bOpen = bNewOpen;
	SetActorTickEnabled(true);
	if (USoundBase* Sound = bOpen ? OpenSound : CloseSound) { UGameplayStatics::SpawnSoundAttached(Sound, SceneRoot); }
}

bool ADestructibleContainer::Contains(const AItemPickUp& Pickup) const
{
	const FVector Middle = FTransform(Pickup.GetActorQuat(), Pickup.GetActorLocation()).TransformPosition(Pickup.GetItemBox().GetCenter());
	const FVector Local = InteriorVolume->GetComponentTransform().InverseTransformPosition(Middle);
	return FBox::BuildAABB(FVector::ZeroVector, InteriorVolume->GetUnscaledBoxExtent()).IsInsideOrOn(Local);
}

TArray<AItemPickUp*> ADestructibleContainer::GetContents() const
{
	TArray<AItemPickUp*> Contents;
	for (TActorIterator<AItemPickUp> It(GetWorld()); It; ++It)
	{
		if (It->IsActiveInPool() && !It->IsDead() && Contains(**It)) { Contents.Add(*It); }
	}
	return Contents;
}

bool ADestructibleContainer::IsSealed(const AItemPickUp& Pickup)
{
	for (TActorIterator<ADestructibleContainer> It(Pickup.GetWorld()); It; ++It)
	{
		if (!It->bOpen && !It->bDestroyed && It->Contains(Pickup)) { return true; }
	}
	return false;
}

void ADestructibleContainer::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	if (bDestroyed) { return; }
	Super::BreakObject(HitLocation, HitDirection);
	UpdateLid();
	if (IntactMesh->IsVisible()) { return; }

	for (AItemPickUp* Pickup : GetContents())
	{
		// One in the player's hand stays there.
		if (Pickup->GetCarryBody()) { continue; }
		if (UItemCarryBodyComponent* Body = UItemCarryBodyComponent::Start(*Pickup, FItemCarrySettings(), nullptr)) { Body->Release(); }
	}
}

void ADestructibleContainer::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	UpdateLid();
}

void ADestructibleContainer::OnAfterLoad()
{
	Super::OnAfterLoad();
	UpdateLid();
}

#pragma region Interaction

void ADestructibleContainer::Interact_Implementation(AActor* Interactor)
{
	if (!CanInteract_Implementation(Interactor)) { return; }
	SetLidOpen(!bOpen);
	ReportLidNoise(Interactor);
}

void ADestructibleContainer::ReportLidNoise(AActor* Interactor)
{
	// A range of 0 would mean no limit for the hearing sense.
	if (!bReportLidNoise || LidNoiseRange <= 0.f || !IsValid(Interactor)) { return; }

	// At the feet of the character: an Enemy can walk there, but not into the container.
	const APawn* Pawn = Cast<APawn>(Interactor);
	UAISense_Hearing::ReportNoiseEvent(this, Pawn ? Pawn->GetNavAgentLocation() : Interactor->GetActorLocation(),
		bOpen ? OpenNoiseLoudness : CloseNoiseLoudness, Interactor, LidNoiseRange, TEXT("Container"));
}

bool ADestructibleContainer::CanInteract_Implementation(AActor* Interactor) const
{
	if (bDestroyed || IsLidMoving()) { return false; }
	if (!bOpen) { return true; }

	// Interactable actors come before nearby pickups. An open box only reacts to its lid, so it does not hide its contents.
	const APawn* Pawn = Cast<APawn>(Interactor);
	if (!Pawn || !GetWorld()) { return false; }
	FVector ViewLocation;
	FRotator ViewRotation;
	Pawn->GetActorEyesViewPoint(ViewLocation, ViewRotation);
	if (const AController* Controller = Pawn->GetController()) { Controller->GetPlayerViewPoint(ViewLocation, ViewRotation); }

	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ContainerLidTrace), false, Interactor);
	return GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, ViewLocation + ViewRotation.Vector() * 500.f, ECC_Visibility, Params) &&
		IsLidComponent(Hit.GetComponent());
}

FText ADestructibleContainer::GetInteractionText_Implementation(AActor* Interactor) const
{
	return bOpen ? CloseInteractionText : OpenInteractionText;
}

#pragma endregion
