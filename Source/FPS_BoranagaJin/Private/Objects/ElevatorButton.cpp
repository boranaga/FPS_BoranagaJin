#include "Objects/ElevatorButton.h"

#include "Components/BoxComponent.h"
#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/InteractionPointComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Objects/DestructibleElevator.h"
#include "UObject/ConstructorHelpers.h"

AElevatorButton::AElevatorButton()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	ButtonMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ButtonMesh"));
	ButtonMesh->SetupAttachment(SceneRoot);
	ButtonMesh->SetStaticMesh(Cube.Object);
	ButtonMesh->SetRelativeScale3D(FVector(0.02f, 0.08f, 0.08f));
	ButtonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ButtonMesh->SetCanEverAffectNavigation(false);

	Label = CreateDefaultSubobject<UTextRenderComponent>(TEXT("Label"));
	Label->SetupAttachment(SceneRoot);
	Label->SetRelativeLocation(FVector(1.5f, 0.f, 0.f));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetWorldSize(6.f);
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Without collision, except for the hatch.
	HitArea = CreateDefaultSubobject<UBoxComponent>(TEXT("HitArea"));
	HitArea->SetupAttachment(SceneRoot);
	HitArea->SetBoxExtent(FVector(2.f, 5.f, 5.f));
	HitArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HitArea->SetCollisionObjectType(ECC_WorldDynamic);
	HitArea->SetCollisionResponseToAllChannels(ECR_Ignore);
	HitArea->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	HitArea->SetGenerateOverlapEvents(false);
	HitArea->SetCanEverAffectNavigation(false);

	PanelButton = CreateDefaultSubobject<UControlPanelButtonComponent>(TEXT("PanelButton"));
	PanelButton->SetupAttachment(HitArea);

	InteractionPoint = CreateDefaultSubobject<UInteractionPointComponent>(TEXT("InteractionPoint"));
	InteractionPoint->SetupAttachment(SceneRoot);
	InteractionPoint->SetRelativeLocation(FVector(5.f, 0.f, -12.f));
}

void AElevatorButton::BeginPlay()
{
	// A Blueprint may still hold the old collision setting.
	HitArea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PanelButton->SetBoxExtent(HitArea->GetUnscaledBoxExtent());
	PanelButton->OnPressed.AddDynamic(this, &AElevatorButton::HandlePanelPressed);
	PanelButton->OnAimed.AddDynamic(this, &AElevatorButton::HandlePanelAimed);
	PanelButton->PressCheck.BindWeakLambda(this, [this](const AActor* Presser)
	{
		return IInteractableInterface::Execute_CanInteract(this, const_cast<AActor*>(Presser));
	});
	Super::BeginPlay();

	// A button placed by hand. A spawned one is set up, registered and put on a panel by its elevator.
	if (!IsValid(Elevator)) return;
	Elevator->RegisterButton(this);
	if (ButtonType == EElevatorButtonType::Hatch) HitArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	else if (!UControlPanelComponent::FindParentPanel(SceneRoot))
	{
		UControlPanelComponent* Panel = NewObject<UControlPanelComponent>(this, NAME_None, RF_Transient);
		Panel->SetupAttachment(SceneRoot);
		Panel->RegisterComponent();
		Panel->AddButton(PanelButton);
		Panel->FitToButtons(2.f);
	}
}

void AElevatorButton::HandlePanelPressed(UControlPanelButtonComponent* Button, AActor* Presser)
{
	IInteractableInterface::Execute_Interact(this, Presser);
}

void AElevatorButton::HandlePanelAimed(UControlPanelButtonComponent* Button, bool bAimed)
{
	if (bAimed) IInteractableInterface::Execute_BeginFocus(this, nullptr);
	else IInteractableInterface::Execute_EndFocus(this, nullptr);
}

void AElevatorButton::SetupButton(ADestructibleElevator* InElevator, EElevatorButtonType InType, int32 InFloor, const FText& InLabel)
{
	Elevator = InElevator;
	ButtonType = InType;
	FloorIndex = InFloor;
	Label->SetText(InLabel);
	Label->SetTextRenderColor(LabelColor);
}

void AElevatorButton::MakeInvisibleArea(const FVector& Extent, const FVector& PromptOffset)
{
	ButtonMesh->SetVisibility(false);
	Label->SetVisibility(false);
	HitArea->SetBoxExtent(Extent);
	HitArea->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractionPoint->SetRelativeLocation(PromptOffset);
}

void AElevatorButton::SetLit(bool bNewLit)
{
	if (bLit == bNewLit) return;
	bLit = bNewLit;
	Label->SetTextRenderColor(bLit ? LitLabelColor : LabelColor);
	if (LitMaterial)
	{
		if (!UnlitMaterial) UnlitMaterial = ButtonMesh->GetMaterial(0);
		ButtonMesh->SetMaterial(0, bLit ? LitMaterial.Get() : UnlitMaterial.Get());
	}
	OnLitChanged(bLit);
}

void AElevatorButton::Interact_Implementation(AActor* Interactor)
{
	if (CanInteract_Implementation(Interactor)) Elevator->PressButton(ButtonType, FloorIndex, Interactor);
}

bool AElevatorButton::CanInteract_Implementation(AActor* Interactor) const
{
	return IsValid(Elevator) && Elevator->CanPressButton(ButtonType, FloorIndex, Interactor);
}

FText AElevatorButton::GetInteractionText_Implementation(AActor* Interactor) const
{
	return CanInteract_Implementation(Interactor) ? Elevator->GetButtonText(ButtonType, FloorIndex) : FText::GetEmpty();
}

void AElevatorButton::BeginFocus_Implementation(AActor* Interactor)
{
	ButtonMesh->SetRenderCustomDepth(true);
	ButtonMesh->SetCustomDepthStencilValue(HighlightStencilValue);
}

void AElevatorButton::EndFocus_Implementation(AActor* Interactor)
{
	ButtonMesh->SetRenderCustomDepth(false);
}
