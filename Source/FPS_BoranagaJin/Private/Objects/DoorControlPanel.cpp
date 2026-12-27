#include "Objects/DoorControlPanel.h"

#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Objects/DestructibleDoor.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ADoorControlPanel::ADoorControlPanel()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);
	SceneRoot->SetMobility(EComponentMobility::Movable);

	// Placeholder until a mesh is set in Blueprint.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
	PlateMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PlateMesh"));
	PlateMesh->SetupAttachment(SceneRoot);
	PlateMesh->SetStaticMesh(Cube.Object);
	PlateMesh->SetRelativeLocation(FVector(0.5f, 0.f, 0.f));
	PlateMesh->SetRelativeScale3D(FVector(0.01f, 0.18f, 0.28f));
	PlateMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlateMesh->SetCanEverAffectNavigation(false);

	static ConstructorHelpers::FObjectFinder<USoundBase> Click(TEXT("/Game/BORANAGA/Sound/Door/Clips/SW_Door_Button.SW_Door_Button"));
	ButtonSound = Click.Object;

	Panel = CreateDefaultSubobject<UControlPanelComponent>(TEXT("Panel"));
	Panel->SetupAttachment(SceneRoot);
	Panel->SetRelativeLocation(FVector(3.f, 0.f, 0.f));
	Panel->SetBoxExtent(FVector(3.f, 15.f, 20.f));

	OpenButton = CreateDefaultSubobject<UControlPanelButtonComponent>(TEXT("OpenButton"));
	OpenMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OpenMesh"));
	OpenLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("OpenLabel"));
	CloseButton = CreateDefaultSubobject<UControlPanelButtonComponent>(TEXT("CloseButton"));
	CloseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CloseMesh"));
	CloseLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("CloseLabel"));
	OpenMesh->SetStaticMesh(Cube.Object);
	CloseMesh->SetStaticMesh(Cube.Object);
	SetupButton(OpenButton, OpenMesh, OpenLabel, 6.5f, TEXT("OPEN"));
	SetupButton(CloseButton, CloseMesh, CloseLabel, -6.5f, TEXT("CLOSE"));
}

void ADoorControlPanel::SetupButton(UControlPanelButtonComponent* Button, UStaticMeshComponent* Mesh, UTextRenderComponent* Label,
	float Height, const TCHAR* Text)
{
	Button->SetupAttachment(Panel);
	Button->SetRelativeLocation(FVector(-1.f, 0.f, Height));
	Button->SetBoxExtent(FVector(1.5f, 7.f, 5.f));

	// Below the button, so the aim outlines it.
	Mesh->SetupAttachment(Button);
	Mesh->SetRelativeScale3D(FVector(0.02f, 0.14f, 0.1f));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);

	Label->SetupAttachment(Button);
	Label->SetRelativeLocation(FVector(1.5f, 0.f, 0.f));
	Label->SetHorizontalAlignment(EHTA_Center);
	Label->SetVerticalAlignment(EVRTA_TextCenter);
	Label->SetWorldSize(4.5f);
	Label->SetText(FText::FromString(Text));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADoorControlPanel::BeginPlay()
{
	if (ADestructibleDoor* Parent = Cast<ADestructibleDoor>(GetParentActor())) Door = Parent;
	for (UControlPanelButtonComponent* Button : { OpenButton.Get(), CloseButton.Get() })
	{
		const bool bOpen = Button == OpenButton;
		Button->PressCheck.BindWeakLambda(this, [this, bOpen](const AActor*) { return CanUse(bOpen); });
		Button->OnPressed.AddDynamic(this, &ADoorControlPanel::HandlePressed);
	}
	Super::BeginPlay();

	if (IsValid(Door))
	{
		StateHandle = Door->OnDoorStateChanged.AddUObject(this, &ADoorControlPanel::Refresh);
		Door->RegisterControlPanel(this);
	}
	Refresh();
}

void ADoorControlPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsValid(Door))
	{
		Door->OnDoorStateChanged.Remove(StateHandle);
		Door->UnregisterControlPanel(this);
	}
	Super::EndPlay(EndPlayReason);
}

bool ADoorControlPanel::CanUse(bool bOpen) const
{
	return IsValid(Door) && Door->CanUseControlPanel(bOpen);
}

void ADoorControlPanel::HandlePressed(UControlPanelButtonComponent* Button, AActor* Presser)
{
	if (ButtonSound)
	{
		UGameplayStatics::SpawnSoundAttached(ButtonSound, Button, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
			false, 1.f, 1.f, 0.f, ButtonSoundAttenuation);
	}
	Door->SetDoorOpenBy(Button == OpenButton, Presser);
}

void ADoorControlPanel::Refresh()
{
	const bool bIsOpen = IsValid(Door) && Door->IsDoorOpen();
	const bool bIsMoving = IsValid(Door) && Door->IsDoorMoving();
	const auto GetColor = [&](bool bOpen)
	{
		if (bIsMoving && bIsOpen == bOpen) return MovingLabelColor;
		return CanUse(bOpen) ? ReadyLabelColor : UnavailableLabelColor;
	};
	OpenLabel->SetTextRenderColor(GetColor(true));
	CloseLabel->SetTextRenderColor(GetColor(false));
	OnDoorStateChanged(bIsOpen, bIsMoving);
}
