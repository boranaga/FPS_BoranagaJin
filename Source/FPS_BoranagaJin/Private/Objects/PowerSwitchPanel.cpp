#include "Objects/PowerSwitchPanel.h"

#include "Components/ControlPanelButtonComponent.h"
#include "Components/ControlPanelComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

APowerSwitchPanel::APowerSwitchPanel()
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

	OnButton = CreateDefaultSubobject<UControlPanelButtonComponent>(TEXT("OnButton"));
	OnMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OnMesh"));
	OnLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("OnLabel"));
	OffButton = CreateDefaultSubobject<UControlPanelButtonComponent>(TEXT("OffButton"));
	OffMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("OffMesh"));
	OffLabel = CreateDefaultSubobject<UTextRenderComponent>(TEXT("OffLabel"));
	OnMesh->SetStaticMesh(Cube.Object);
	OffMesh->SetStaticMesh(Cube.Object);
	SetupButton(OnButton, OnMesh, OnLabel, 6.5f, TEXT("ON"));
	SetupButton(OffButton, OffMesh, OffLabel, -6.5f, TEXT("OFF"));
}

void APowerSwitchPanel::SetupButton(UControlPanelButtonComponent* Button, UStaticMeshComponent* Mesh, UTextRenderComponent* Label,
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
	Label->SetWorldSize(5.5f);
	Label->SetText(FText::FromString(Text));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void APowerSwitchPanel::BeginPlay()
{
	if (AActor* Parent = GetParentActor(); Cast<IPowerSwitchInterface>(Parent)) { Machine = Parent; }
	for (UControlPanelButtonComponent* Button : { OnButton.Get(), OffButton.Get() })
	{
		const EPowerSwitchState Needed = Button == OnButton ? EPowerSwitchState::Off : EPowerSwitchState::On;
		Button->PressCheck.BindWeakLambda(this, [this, Needed](const AActor*)
		{
			const IPowerSwitchInterface* Switch = GetSwitch();
			return Switch && Switch->GetPowerSwitchState() == Needed;
		});
		Button->OnPressed.AddDynamic(this, &APowerSwitchPanel::HandlePressed);
	}
	Super::BeginPlay();

	if (IPowerSwitchInterface* Switch = GetSwitch())
	{
		StateHandle = Switch->OnPowerSwitchStateChanged().AddUObject(this, &APowerSwitchPanel::Refresh);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[PowerPanel] %s has no Machine."), *GetName());
	}
	Refresh();
}

void APowerSwitchPanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IPowerSwitchInterface* Switch = GetSwitch()) { Switch->OnPowerSwitchStateChanged().Remove(StateHandle); }
	Super::EndPlay(EndPlayReason);
}

IPowerSwitchInterface* APowerSwitchPanel::GetSwitch() const
{
	return IsValid(Machine) ? Cast<IPowerSwitchInterface>(Machine.Get()) : nullptr;
}

void APowerSwitchPanel::HandlePressed(UControlPanelButtonComponent* Button, AActor* Presser)
{
	// A Blueprint child may have more buttons, but only these two are bound here.
	IPowerSwitchInterface* Switch = GetSwitch();
	if (!Switch) { return; }
	if (ButtonSound)
	{
		UGameplayStatics::SpawnSoundAttached(ButtonSound, Button, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset,
			false, 1.f, 1.f, 0.f, ButtonSoundAttenuation);
	}
	Switch->SetSwitchedOn(Button == OnButton);
}

void APowerSwitchPanel::Refresh()
{
	const IPowerSwitchInterface* Switch = GetSwitch();
	const EPowerSwitchState State = Switch ? Switch->GetPowerSwitchState() : EPowerSwitchState::NoPower;
	const bool bOn = State == EPowerSwitchState::On;
	const bool bUsable = bOn || State == EPowerSwitchState::Off;
	OnLabel->SetTextRenderColor(!bUsable ? UnavailableLabelColor : bOn ? OnLabelColor : ReadyLabelColor);
	OffLabel->SetTextRenderColor(!bUsable ? UnavailableLabelColor : bOn ? ReadyLabelColor : OffLabelColor);
	// Nothing to press on a wreck, and the aim dot would be in the way of the repair.
	Panel->SetPanelEnabled(State != EPowerSwitchState::Broken);
	OnPowerStateChanged(State);
}
