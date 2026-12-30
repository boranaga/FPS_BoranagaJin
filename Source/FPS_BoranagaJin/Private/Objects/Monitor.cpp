#include "Objects/Monitor.h"

#include "Camera/CameraTypes.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Materials/MaterialInterface.h"
#include "PlayerUISubsystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	// The vertical field of view belongs to this aspect ratio (AspectRatio_MaintainYFOV).
	constexpr double ReferenceAspect = 16.0 / 9.0;
	constexpr double ViewClearance = 10.0;
	constexpr double MinFocusDistance = 20.0;
	// The arms are down and hidden, and the HUD is gone, at this part of the transition.
	constexpr float ArmsDownAlpha = 0.4f;
	constexpr double ArmsDrop = 60.0;
}

AMonitor::AMonitor()
{
	bRepairable = true;
	RepairSettings = FRepairSettings(3.f, 1, 5.f, 1);
	// Ticks only during a screen focus.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Body(TEXT("/Engine/BasicShapes/Cube"));
	IntactMesh->SetStaticMesh(Body.Object);
	IntactMesh->SetRelativeScale3D(FVector(0.08, 0.84, 0.49));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Display(
		TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Opaque_OneSided"));
	Screen = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Screen"));
	Screen->SetupAttachment(SceneRoot);
	Screen->SetStaticMesh(Plane.Object);
	Screen->SetMaterial(0, Display.Object);
	Screen->SetRelativeLocation(FVector(4.1, 0, 0));
	// The plane's U runs along its X and V along its Y, so X has to point to the viewer's right and Y down.
	Screen->SetRelativeRotation(FRotator(0, -90, 90));
	Screen->SetRelativeScale3D(FVector(0.8, 0.45, 1));
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetGenerateOverlapEvents(false);
	Screen->SetCastShadow(false);

	FocusInteractionText = NSLOCTEXT("Monitor", "Focus", "화면 보기");
}

void AMonitor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	UpdateScreenLayout();
}

void AMonitor::BeginPlay()
{
	Super::BeginPlay();
	UpdateScreenLayout(); // Placed actors saved before a layout change are not reconstructed on load.
}

void AMonitor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopScreenFocus(true);
	Super::EndPlay(EndPlayReason);
}

void AMonitor::BreakObject(const FVector& HitLocation, const FVector& HitDirection)
{
	Super::BreakObject(HitLocation, HitDirection);
	if (IsDead())
	{
		IntactMesh->SetRenderCustomDepth(false);
		StopScreenFocus();
		UpdateScreenVisibility();
	}
}

void AMonitor::RestoreDestructibleObject()
{
	Super::RestoreDestructibleObject();
	UpdateScreenVisibility();
}

void AMonitor::OnAfterLoad()
{
	StopScreenFocus(true);
	Super::OnAfterLoad();
	UpdateScreenVisibility();
}

void AMonitor::UpdateScreenVisibility()
{
	Screen->SetVisibility(!IsDead());
}

void AMonitor::UpdateScreenLayout()
{
	const FVector ActorScale = GetActorScale3D().GetAbs();
	if (ActorScale.GetMin() <= UE_SMALL_NUMBER)
	{
		return;
	}

	// Component scales multiply per axis and ignore the screen's 90 degree rotation,
	// so convert the actor's Y/Z scale to the screen's local X/Y axes.
	if (const UStaticMesh* Mesh = Screen->GetStaticMesh())
	{
		const FVector Size = Mesh->GetBoundingBox().GetSize();
		if (FMath::Min(Size.X, Size.Y) > UE_SMALL_NUMBER)
		{
			FVector Scale = Screen->GetRelativeScale3D();
			Scale.X = ScreenSize.X * ActorScale.Y / (Size.X * ActorScale.X);
			Scale.Y = ScreenSize.Y * ActorScale.Z / (Size.Y * ActorScale.Y);
			Screen->SetRelativeScale3D(Scale);
		}
	}

	const UStaticMesh* BodyMesh = IntactMesh->GetStaticMesh();
	if (bFitBodyToScreen && BodyMesh)
	{
		const FVector Size = BodyMesh->GetBoundingBox().GetSize();
		if (FMath::Min(Size.Y, Size.Z) > UE_SMALL_NUMBER)
		{
			FVector Scale = IntactMesh->GetRelativeScale3D();
			Scale.Y = (ScreenSize.X + 2.0 * BezelWidth) / Size.Y;
			Scale.Z = (ScreenSize.Y + 2.0 * BezelWidth) / Size.Z;
			IntactMesh->SetRelativeScale3D(Scale);
		}
	}
}

#pragma region Interaction

bool AMonitor::CanInteract_Implementation(AActor* Interactor) const
{
	const ACharacterPlayer* Player = Cast<ACharacterPlayer>(Interactor);
	if (!bCanFocus || IsDead() || FocusPhase != EFocusPhase::None || !IsValid(Player) || Player->IsDead())
	{
		return false;
	}
	// Only from the side that shows the picture.
	return FVector::DotProduct(Screen->GetUpVector(), Player->GetPawnViewLocation() - Screen->GetComponentLocation()) > 0.0;
}

void AMonitor::Interact_Implementation(AActor* Interactor)
{
	StartScreenFocus(Cast<ACharacterPlayer>(Interactor));
}

FText AMonitor::GetInteractionText_Implementation(AActor* Interactor) const
{
	return IInteractableInterface::Execute_CanInteract(this, Interactor) ? FocusInteractionText : FText::GetEmpty();
}

void AMonitor::BeginFocus_Implementation(AActor* Interactor)
{
	IntactMesh->SetRenderCustomDepth(true);
	IntactMesh->SetCustomDepthStencilValue(HighlightStencilValue);
}

void AMonitor::EndFocus_Implementation(AActor* Interactor)
{
	IntactMesh->SetRenderCustomDepth(false);
}

#pragma endregion

#pragma region Screen focus

bool AMonitor::StartScreenFocus(ACharacterPlayer* Player)
{
	if (!IsValid(Player) || !IInteractableInterface::Execute_CanInteract(this, Player))
	{
		return false;
	}
	APlayerController* Controller = Cast<APlayerController>(Player->GetController());
	UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	UInteractionComponent* Interaction = Player->GetInteractionComponent();
	if (!Controller || !IsValid(Movement) || !IsValid(Interaction) || !IsValid(Player->GetArmMesh())
		|| Interaction->GetFocusedMonitor() || !Movement->BeginScriptedMovement(this)) // in the air, dashing, downed...
	{
		return false;
	}

	FocusPlayer = Player;
	FocusController = Controller;
	FocusPhase = EFocusPhase::Entering;
	FocusAlpha = 0.f;
	FocusDistance = CalculateFocusDistance(*Player);
	Aim = AimVelocity = FVector2D::ZeroVector;
	ArmsBaseLocation = Player->GetArmMesh()->GetRelativeLocation();
	// Ends firing, reloading and aiming down sights at once.
	if (UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent()) { Inventory->RefreshMovementInputBlock(); }
	Interaction->SetFocusedMonitor(this);
	const ULocalPlayer* LocalPlayer = Controller->GetLocalPlayer();
	HiddenHUD = bHideHUD && LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr;
	SetActorTickEnabled(true);
	return true;
}

void AMonitor::StopScreenFocus(bool bImmediate)
{
	if (FocusPhase == EFocusPhase::None)
	{
		return;
	}
	const bool bWasFocused = FocusPhase == EFocusPhase::Focused;
	FocusPhase = EFocusPhase::Leaving;
	if (bWasFocused)
	{
		OnScreenFocusChanged(false);
	}
	if (bImmediate)
	{
		FinishScreenFocus();
	}
	else if (UInteractionComponent* Interaction = FocusPlayer.IsValid() ? FocusPlayer->GetInteractionComponent() : nullptr)
	{
		Interaction->UpdateInteractionTarget(); // Hide the aim now.
	}
}

void AMonitor::FinishScreenFocus()
{
	FocusPhase = EFocusPhase::None;
	FocusAlpha = 0.f;
	SetActorTickEnabled(false);
	UpdateHUD();
	HiddenHUD.Reset();
	if (ACharacterPlayer* Player = FocusPlayer.Get())
	{
		UpdateArms();
		if (UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent())
		{
			Movement->EndScriptedMovement(this);
		}
		if (UInteractionComponent* Interaction = Player->GetInteractionComponent(); IsValid(Interaction) && Interaction->GetFocusedMonitor() == this)
		{
			Interaction->SetFocusedMonitor(nullptr);
		}
	}
	FocusPlayer.Reset();
	FocusController.Reset();
	HiddenFromPlayer.Reset();
}

bool AMonitor::IsFocusValid() const
{
	ACharacterPlayer* Player = FocusPlayer.Get();
	if (!IsValid(Player) || !FocusController.IsValid() || Player->GetController() != FocusController.Get())
	{
		return false;
	}
	// Teleports, loading and losing the controller take the movement back.
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	return IsValid(Movement) && Movement->IsScriptedMovementDriver(this) && !Movement->IsIncapacitated();
}

void AMonitor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (FocusPhase == EFocusPhase::None)
	{
		return;
	}
	if (!IsFocusValid())
	{
		StopScreenFocus(true);
		return;
	}

	const float Step = FocusBlendTime > UE_KINDA_SMALL_NUMBER ? DeltaTime / FocusBlendTime : 1.f;
	switch (FocusPhase)
	{
	case EFocusPhase::Entering:
		FocusAlpha = FMath::Min(FocusAlpha + Step, 1.f);
		if (FocusAlpha >= 1.f)
		{
			FocusPhase = EFocusPhase::Focused;
			OnScreenFocusChanged(true);
		}
		break;
	case EFocusPhase::Focused:
		UpdateAim(DeltaTime);
		break;
	case EFocusPhase::Leaving:
		FocusAlpha = FMath::Max(FocusAlpha - Step, 0.f);
		if (FocusAlpha <= 0.f)
		{
			FinishScreenFocus();
			return;
		}
		break;
	default:
		break;
	}
	UpdateArms();
	UpdateHUD();
}

void AMonitor::OnScreenFocusChanged(bool bFocused)
{
	ReceiveScreenFocusChanged(bFocused);
}

FVector2D AMonitor::GetMaxRange() const
{
	return FVector2D::Max(AimFreeRange, AimMaxRange);
}

void AMonitor::AddAimInput(const FVector2D& Degrees)
{
	if (IsScreenFocused() && !Degrees.ContainsNaN())
	{
		const FVector2D Limit = GetMaxRange();
		Aim = FVector2D::Clamp(Aim + Degrees * AimSensitivity, -Limit, Limit);
	}
}

void AMonitor::UpdateAim(float DeltaTime)
{
	const FVector2D Limit = GetMaxRange();
	for (int32 Axis = 0; Axis < 2; ++Axis)
	{
		const double Free = FMath::Max(AimFreeRange[Axis], 0.0);
		if (FMath::Abs(Aim[Axis]) <= Free || AimSpringFrequency <= 0.f)
		{
			AimVelocity[Axis] = 0.0;
			continue;
		}
		const double Edge = FMath::Clamp(Aim[Axis], -Free, Free);
		FMath::SpringDamper(Aim[Axis], AimVelocity[Axis], Edge, 0.0, DeltaTime, AimSpringFrequency, 1.f);
		Aim[Axis] = FMath::Clamp(Aim[Axis], -Limit[Axis], Limit[Axis]);
	}
}

FVector2D AMonitor::GetFocusCameraAngles() const
{
	// Only the part beyond range 1: the aim stays at the edge of range 1 on the display while the camera turns.
	const FVector2D Free = FVector2D::Max(AimFreeRange, FVector2D::ZeroVector);
	return Aim - FVector2D::Clamp(Aim, -Free, Free);
}

double AMonitor::CalculateFocusDistance(const ACharacterPlayer& Player) const
{
	const UStaticMesh* Mesh = Screen->GetStaticMesh();
	const FVector Size = Mesh ? Mesh->GetBoundingBox().GetSize() * Screen->GetComponentScale().GetAbs() : FVector(80.0, 45.0, 0.0);

	int32 Width = 0;
	int32 Height = 0;
	if (const APlayerController* Controller = FocusController.Get())
	{
		Controller->GetViewportSize(Width, Height);
	}
	const double Aspect = Width > 0 && Height > 0 ? double(Width) / Height : ReferenceAspect;
	const double Tangent = FMath::Tan(FMath::DegreesToRadians(FocusFOV * 0.5)) * FMath::Max(FocusScreenFill, 0.1f);
	const double Wanted = FMath::Max(Size.X * 0.5 / (Tangent * FMath::Min(1.0, Aspect / ReferenceAspect)),
		Size.Y * 0.5 / (Tangent / ReferenceAspect));

	// Do not view from behind a wall or a desk.
	const FVector Normal = Screen->GetUpVector();
	const FVector Center = Screen->GetComponentLocation();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MonitorFocus), false, this);
	TArray<AActor*> Ignored;
	GetAttachedActors(Ignored, true, true);
	Player.GetAttachedActors(Ignored, false, true);
	Params.AddIgnoredActors(Ignored);
	Params.AddIgnoredActor(&Player);
	FHitResult Hit;
	const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, Center + Normal * (ViewClearance + 1.0), Center + Normal * Wanted,
		FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(ViewClearance), Params);
	const double Distance = bBlocked && !Hit.bStartPenetrating ? FVector::DotProduct(Hit.Location - Center, Normal) : Wanted;
	return FMath::Max(Distance, MinFocusDistance);
}

void AMonitor::GetFocusBase(FVector& OutLocation, FQuat& OutRotation) const
{
	const FVector Normal = Screen->GetUpVector();
	OutLocation = Screen->GetComponentLocation() + Normal * FocusDistance;
	OutRotation = FRotationMatrix::MakeFromXZ(-Normal, -Screen->GetRightVector()).ToQuat();
}

FQuat AMonitor::GetFocusViewRotation() const
{
	FVector Location;
	FQuat Base;
	GetFocusBase(Location, Base);
	const FVector2D Angles = GetFocusCameraAngles();
	return Base * FRotator(Angles.Y, Angles.X, 0.0).Quaternion();
}

void AMonitor::GetAimRay(FVector& OutStart, FVector& OutDirection) const
{
	FQuat Base;
	GetFocusBase(OutStart, Base);
	OutDirection = Base.RotateVector(FRotator(Aim.Y, Aim.X, 0.0).Vector());
}

float AMonitor::GetAimTraceLength() const
{
	return FocusDistance * 2.0;
}

FVector2D AMonitor::GetAimViewOffset() const
{
	FVector Start;
	FVector Direction;
	GetAimRay(Start, Direction);
	const FVector Local = GetFocusViewRotation().UnrotateVector(Direction);
	return Local.X > UE_KINDA_SMALL_NUMBER ? FVector2D(Local.Y, Local.Z) / Local.X : FVector2D::ZeroVector;
}

void AMonitor::ApplyFocusView(FMinimalViewInfo& View) const
{
	if (FocusPhase == EFocusPhase::None)
	{
		return;
	}
	const double Alpha = FMath::SmoothStep(0.0, 1.0, double(FocusAlpha));
	FVector Location;
	FQuat Base;
	GetFocusBase(Location, Base);
	View.Location = FMath::Lerp(View.Location, Location, Alpha);
	View.Rotation = FQuat::Slerp(View.Rotation.Quaternion(), GetFocusViewRotation(), Alpha).Rotator();
	View.FOV = FMath::Lerp(View.FOV, FocusFOV, float(Alpha));
	if (View.PostProcessSettings.bOverride_DepthOfFieldFocalDistance && View.PostProcessSettings.DepthOfFieldFocalDistance > 0.f)
	{
		View.PostProcessSettings.DepthOfFieldFocalDistance = FMath::Lerp(
			View.PostProcessSettings.DepthOfFieldFocalDistance, float(FocusDistance), float(Alpha));
	}
}

double AMonitor::GetClearAlpha() const
{
	return FMath::SmoothStep(0.0, 1.0, FMath::Min(double(FocusAlpha / ArmsDownAlpha), 1.0));
}

void AMonitor::UpdateHUD()
{
	if (UPlayerUISubsystem* UI = HiddenHUD.Get())
	{
		UI->SetHUDOpacity(float(1.0 - GetClearAlpha()));
	}
}

void AMonitor::UpdateArms()
{
	ACharacterPlayer* Player = FocusPlayer.Get();
	USkeletalMeshComponent* Arms = Player ? Player->GetArmMesh() : nullptr;
	if (!IsValid(Arms))
	{
		return;
	}
	Arms->SetRelativeLocation(ArmsBaseLocation - FVector(0.0, 0.0, ArmsDrop * GetClearAlpha()));

	APlayerController* Controller = FocusController.Get();
	const bool bHide = FocusAlpha >= ArmsDownAlpha;
	if (!Controller || bHide == !HiddenFromPlayer.IsEmpty())
	{
		return;
	}
	if (bHide)
	{
		TArray<AActor*> Actors;
		Player->GetAttachedActors(Actors, true, true);
		Actors.Add(Player);
		for (AActor* Actor : Actors)
		{
			if (!Controller->HiddenActors.Contains(Actor))
			{
				Controller->HiddenActors.Add(Actor);
				HiddenFromPlayer.Add(Actor);
			}
		}
	}
	else
	{
		for (const TWeakObjectPtr<AActor>& Actor : HiddenFromPlayer)
		{
			Controller->HiddenActors.Remove(Actor.Get());
		}
		HiddenFromPlayer.Reset();
	}
}

#pragma endregion
