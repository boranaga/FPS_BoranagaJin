#include "Characters/Player/PlayerRepairComponent.h"

#include "Camera/CameraTypes.h"
#include "Characters/InteractionComponent.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Objects/DestructibleLadder.h"
#include "Objects/DestructibleObject.h"
#include "Objects/Repair/RepairSubsystem.h"
#include "Perception/AISense_Hearing.h"
#include "PlayerUISubsystem.h"
#include "Settings/GameSettingsSubsystem.h"
#include "Sound/SoundBase.h"
#include "UI/RepairWidget.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "Repair"

namespace
{
	constexpr float SearchInterval = 0.1f;
	/** Part of the way to the object after which the arms are gone. */
	constexpr float ArmsDownAlpha = 0.5f;
	constexpr double ArmsDrop = 60.0;
}

UPlayerRepairComponent::UPlayerRepairComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	WidgetClass = URepairWidget::StaticClass();

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> GhostFinder(TEXT("/Game/BORANAGA/Objects/Repair/M_RepairGhost.M_RepairGhost"));
	static ConstructorHelpers::FObjectFinder<USoundBase> WorkFinder(TEXT("/Game/BORANAGA/Sound/Repair/SW_Repair_Work.SW_Repair_Work"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DoneFinder(TEXT("/Game/BORANAGA/Sound/Repair/SW_Repair_Done.SW_Repair_Done"));
	GhostMaterial = GhostFinder.Object;
	WorkSound = WorkFinder.Object;
	DoneSound = DoneFinder.Object;
}

void UPlayerRepairComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopRepair();
	ClearPresentation();
	if (Widget) { Widget->RemoveFromParent(); }
	Widget = nullptr;
	Super::EndPlay(EndPlayReason);
}

ACharacterPlayer* UPlayerRepairComponent::GetPlayer() const
{
	return Cast<ACharacterPlayer>(GetOwner());
}

UPlayerUISubsystem* UPlayerRepairComponent::GetUI() const
{
	const ACharacterPlayer* Player = GetPlayer();
	const APlayerController* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	return LocalPlayer ? LocalPlayer->GetSubsystem<UPlayerUISubsystem>() : nullptr;
}

void UPlayerRepairComponent::GetView(FVector& OutLocation, FVector& OutDirection) const
{
	FRotator Rotation;
	GetOwner()->GetActorEyesViewPoint(OutLocation, Rotation);
	if (const APlayerController* Controller = Cast<APlayerController>(GetPlayer()->GetController())) { Controller->GetPlayerViewPoint(OutLocation, Rotation); }
	OutDirection = Rotation.Vector();
}

#pragma region Target
bool UPlayerRepairComponent::CanLookForTarget() const
{
	ACharacterPlayer* Player = GetPlayer();
	const UInteractionComponent* Interaction = Player ? Player->GetInteractionComponent() : nullptr;
	const UPlayerMovementComponent* Movement = Player ? Player->GetPlayerMovementComponent() : nullptr;
	return IsValid(Interaction) && IsValid(Movement) && Player->GetController() && !Player->IsDead() &&
		!Interaction->IsWorldInteractionBlocked() && !Interaction->GetFocusedMonitor() && !Interaction->IsAimingAtPickup() &&
		!Movement->IsOnLadder() && !Movement->IsGameplayActionBlocked();
}

void UPlayerRepairComponent::UpdateTarget()
{
	Target.Reset();
	const URepairSubsystem* Repairs = GetWorld()->GetSubsystem<URepairSubsystem>();
	if (!Repairs || !CanLookForTarget()) { return; }

	FVector Location, Direction;
	GetView(Location, Direction);
	ADestructibleObject* Found = Repairs->FindTarget(Location, Direction, GetOwner());
	if (!Found) { return; }
	// Something else to interact with that is really looked at goes before an object that is only close to the aim.
	const AActor* Other = GetPlayer()->GetInteractionComponent()->GetCurrentInteractionTarget();
	const bool bLookedAt = Other && Other != Found && !Other->IsA<AItemPickUp>() && !Other->IsA<ADestructibleLadder>();
	if (bLookedAt && !Found->IsRepairBodyHit(Location, Location + Direction * Found->GetRepairSettings().Reach)) { return; }
	Target = Found;
}

int32 UPlayerRepairComponent::GetOwnedKits(const ADestructibleObject& Object) const
{
	const UInventorySystemComponent* Inventory = GetPlayer()->GetInventorySystemComponent();
	return IsValid(Inventory) ? Inventory->GetItemNumByID(Object.GetRepairSettings().RequiredItemID) : 0;
}

bool UPlayerRepairComponent::CanStart(const ADestructibleObject& Object, FText& OutReason) const
{
	const int32 Needed = Object.GetRepairSettings().GetKitCount(Object.GetRepairState());
	const int32 Owned = GetOwnedKits(Object);
	if (Owned < Needed)
	{
		OutReason = FText::Format(LOCTEXT("KitsMissing", "수리 키트가 부족합니다 ({0}개 필요, {1}개 보유)"), Needed, Owned);
		return false;
	}
	if (!Object.CanRepairNow(OutReason)) { return false; }
	if (Object.IsRepairSpaceOccupied())
	{
		OutReason = LOCTEXT("Occupied", "수리할 자리를 비워야 합니다");
		return false;
	}
	return true;
}
#pragma endregion

#pragma region Input
void UPlayerRepairComponent::HandleInteractPressed()
{
	const ACharacterPlayer* Player = GetPlayer();
	UInteractionComponent* Interaction = Player ? Player->GetInteractionComponent() : nullptr;
	if (!IsValid(Interaction) || IsRepairing()) { return; }

	Interaction->UpdateInteractionTarget();
	UpdateTarget();
	FText Reason;
	if (Target.IsValid() && CanStart(*Target, Reason))
	{
		bHeld = bTapPending = true;
		HeldTime = 0.f;
		return;
	}
	// Nothing to hold the key for: no delay.
	if (Target.IsValid() && !Interaction->HasInteractionTarget() && !Interaction->GetCurrentControlPanel()) { ShowNotice(Reason); }
	Interaction->TryInteract();
}

void UPlayerRepairComponent::HandleInteractReleased()
{
	const bool bTap = bTapPending;
	bHeld = bTapPending = false;
	if (IsRepairing()) { StopRepair(); }
	else if (bTap && GetPlayer()->GetInteractionComponent()) { GetPlayer()->GetInteractionComponent()->TryInteract(); }
}

void UPlayerRepairComponent::NotifyDamage(const FDamageParams& Damage)
{
	if (!UPlayerMovementComponent::IsEnvironmentalDamage(Damage.DamageType)) { StopRepair(); }
}
#pragma endregion

#pragma region Work
bool UPlayerRepairComponent::StartRepair()
{
	bTapPending = false;
	ACharacterPlayer* Player = GetPlayer();
	if (IsRepairing() || !Player) { return false; }
	UpdateTarget();
	ADestructibleObject* Object = Target.Get();
	APlayerController* Controller = Cast<APlayerController>(Player->GetController());
	if (!Object || !Controller || !IsValid(Player->GetArmMesh())) { return false; }
	FText Reason;
	if (!CanStart(*Object, Reason))
	{
		ShowNotice(Reason);
		return false;
	}
	FVector Eye, Direction;
	GetView(Eye, Direction);
	if (!Player->GetPlayerMovementComponent()->BeginScriptedMovement(Object)) { return false; } // in the air, dashing...

	// The rest of an earlier focus.
	ClearPresentation();
	bHeld = true;
	Phase = EPhase::Working;
	WorkState = Object->GetRepairState();
	SoundTime = 0.f;

	// On the line from the eyes, which is known to be free, so the view never ends up in a wall.
	FocusPoint = Object->GetRepairPoint(Eye);
	const double Distance = FVector::Dist(Eye, FocusPoint);
	const double Fitting = Object->GetRepairViewRadius() / FMath::Tan(FMath::DegreesToRadians(FocusFOV * 0.5));
	const double Wanted = FMath::Clamp(Fitting, double(MinFocusDistance), double(FMath::Max(MinFocusDistance, Object->IsDead() ? MaxDestroyedFocusDistance : MaxFocusDistance)));
	FocusLocation = FocusPoint + (Eye - FocusPoint).GetSafeNormal() * FMath::Min(Distance, Wanted);
	FocusController = Controller;
	ArmsBaseLocation = Player->GetArmMesh()->GetRelativeLocation();

	// Ends firing, reloading and aiming down sights at once.
	if (UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent()) { Inventory->RefreshMovementInputBlock(); }
	Player->GetInteractionComponent()->UpdateInteractionTarget();
	SetGhostVisible(true);
	return true;
}

void UPlayerRepairComponent::StopRepair()
{
	bHeld = bTapPending = false;
	if (!IsRepairing()) { return; }
	Phase = EPhase::Leaving;
	SetGhostVisible(false);
	// The player can move at once; only the view still comes back.
	if (UPlayerMovementComponent* Movement = GetPlayer()->GetPlayerMovementComponent(); IsValid(Movement) && Target.IsValid()) { Movement->EndScriptedMovement(Target.Get()); }
}

bool UPlayerRepairComponent::IsWorkValid() const
{
	ACharacterPlayer* Player = GetPlayer();
	const ADestructibleObject* Object = Target.Get();
	if (!bHeld || !IsValid(Object) || Object->GetRepairState() != WorkState || !FocusController.IsValid() || Player->GetController() != FocusController.Get()) { return false; }
	// Teleports, loading and losing the controller take the movement back.
	const UPlayerMovementComponent* Movement = Player->GetPlayerMovementComponent();
	FText Reason;
	return IsValid(Movement) && Movement->IsScriptedMovementDriver(Object) && !Movement->IsIncapacitated() && !Player->IsDead() &&
		!Player->GetInteractionComponent()->IsWorldInteractionBlocked() && Object->CanRepairNow(Reason) &&
		GetOwnedKits(*Object) >= Object->GetRepairSettings().GetKitCount(WorkState);
}

void UPlayerRepairComponent::Work(float DeltaTime)
{
	SoundTime -= DeltaTime;
	if (SoundTime <= 0.f)
	{
		SoundTime = FMath::Max(0.2f, WorkSoundInterval);
		PlayWorkSound();
	}
	ADestructibleObject* Object = Target.Get();
	Object->SetRepairProgress(Object->GetRepairProgress() + DeltaTime / Object->GetRepairSettings().GetTime(WorkState));
	if (Object->GetRepairProgress() >= 1.f) { FinishWork(); }
}

void UPlayerRepairComponent::FinishWork()
{
	ADestructibleObject* Object = Target.Get();
	FText Reason;
	if (!CanStart(*Object, Reason))
	{
		// Only the last touch is missing.
		Object->SetRepairProgress(0.95f);
		ShowNotice(Reason);
		StopRepair();
		return;
	}
	UInventorySystemComponent* Inventory = GetPlayer()->GetInventorySystemComponent();
	const FName KitID = Object->GetRepairSettings().RequiredItemID;
	for (int32 Left = Object->GetRepairSettings().GetKitCount(WorkState); Left > 0; --Left)
	{
		if (!Inventory->TryConsumeOneItemByID(KitID, Left == 1))
		{
			Inventory->NotifyItemInventoryChanged();
			StopRepair();
			return;
		}
	}
	SetGhostVisible(false);
	Object->CompleteRepair();
	if (DoneSound) { UGameplayStatics::PlaySoundAtLocation(this, DoneSound, FocusPoint); }
	StopRepair();
	Target.Reset();
}

void UPlayerRepairComponent::PlayWorkSound()
{
	if (WorkSound) { UGameplayStatics::PlaySoundAtLocation(this, WorkSound, FocusPoint, 1.f, FMath::FRandRange(0.94f, 1.06f)); }
	const float Range = Target->GetRepairSettings().NoiseRange;
	// At the feet of the player, where an enemy can walk to.
	if (Range > 0.f) { UAISense_Hearing::ReportNoiseEvent(this, GetPlayer()->GetNavAgentLocation(), 1.f, GetOwner(), Range, TEXT("Repair")); }
}

void UPlayerRepairComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetPlayer()) { return; }

	if (bTapPending && (HeldTime += DeltaTime) >= HoldDelay) { StartRepair(); }
	if (IsRepairing())
	{
		if (IsWorkValid()) { Work(DeltaTime); }
		else { StopRepair(); }
	}
	else if (!bTapPending && (SearchTime -= DeltaTime) <= 0.f)
	{
		SearchTime = SearchInterval;
		UpdateTarget();
	}

	if (Phase != EPhase::None)
	{
		const float Step = FocusBlendTime > UE_KINDA_SMALL_NUMBER ? DeltaTime / FocusBlendTime : 1.f;
		FocusAlpha = FMath::Clamp(FocusAlpha + (IsRepairing() ? Step : -Step), 0.f, 1.f);
		if (!IsRepairing() && FocusAlpha <= 0.f) { ClearPresentation(); }
		else { UpdatePresentation(); }
	}
	UpdateWidget();
}
#pragma endregion

#pragma region Presentation
void UPlayerRepairComponent::ApplyFocusView(FMinimalViewInfo& View) const
{
	if (Phase == EPhase::None) { return; }
	const double Alpha = FMath::SmoothStep(0.0, 1.0, double(FocusAlpha));
	View.Location = FMath::Lerp(View.Location, FocusLocation, Alpha);
	const FQuat Look = (FocusPoint - FocusLocation).ToOrientationQuat();
	View.Rotation = FQuat::Slerp(View.Rotation.Quaternion(), Look, Alpha).Rotator();
	View.FOV = FMath::Lerp(View.FOV, FocusFOV, float(Alpha));
	if (View.PostProcessSettings.bOverride_DepthOfFieldFocalDistance && View.PostProcessSettings.DepthOfFieldFocalDistance > 0.f)
	{
		View.PostProcessSettings.DepthOfFieldFocalDistance = FMath::Lerp(View.PostProcessSettings.DepthOfFieldFocalDistance,
			float(FVector::Dist(FocusPoint, FocusLocation)), float(Alpha));
	}
}

void UPlayerRepairComponent::UpdatePresentation()
{
	ACharacterPlayer* Player = GetPlayer();
	const double Down = FMath::SmoothStep(0.0, 1.0, FMath::Min(double(FocusAlpha / ArmsDownAlpha), 1.0));
	if (UPlayerUISubsystem* UI = bHideHUD ? GetUI() : nullptr) { UI->SetHUDOpacity(float(1.0 - Down)); }
	if (USkeletalMeshComponent* Arms = Player->GetArmMesh()) { Arms->SetRelativeLocation(ArmsBaseLocation - FVector(0.0, 0.0, ArmsDrop * Down)); }

	APlayerController* Controller = FocusController.Get();
	const bool bHide = FocusAlpha >= ArmsDownAlpha;
	if (!Controller || bHide == !HiddenFromPlayer.IsEmpty()) { return; }
	if (bHide)
	{
		TArray<AActor*> Actors;
		Player->GetAttachedActors(Actors, true, true);
		Actors.Add(Player);
		for (AActor* Actor : Actors)
		{
			if (Controller->HiddenActors.Contains(Actor)) { continue; }
			Controller->HiddenActors.Add(Actor);
			HiddenFromPlayer.Add(Actor);
		}
		return;
	}
	for (const TWeakObjectPtr<AActor>& Actor : HiddenFromPlayer) { Controller->HiddenActors.Remove(Actor.Get()); }
	HiddenFromPlayer.Reset();
}

void UPlayerRepairComponent::ClearPresentation()
{
	if (Phase == EPhase::None) { return; }
	FocusAlpha = 0.f;
	UpdatePresentation();
	Phase = EPhase::None;
	HiddenFromPlayer.Reset();
	FocusController.Reset();
}

void UPlayerRepairComponent::SetGhostVisible(bool bVisible)
{
	if (Ghost) { Ghost->DestroyComponent(); }
	Ghost = nullptr;
	const UStaticMeshComponent* Source = bVisible && GhostMaterial && Target.IsValid() ? Target->GetMissingRepairMesh() : nullptr;
	if (!Source) { return; }

	Ghost = NewObject<UStaticMeshComponent>(Target.Get(), NAME_None, RF_Transient);
	Ghost->SetStaticMesh(Source->GetStaticMesh());
	for (int32 Slot = 0; Slot < Ghost->GetNumMaterials(); ++Slot) { Ghost->SetMaterial(Slot, GhostMaterial); }
	Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ghost->SetCanEverAffectNavigation(false);
	Ghost->SetCastShadow(false);
	Ghost->SetWorldTransform(Source->GetComponentTransform());
	Ghost->RegisterComponent();
}

void UPlayerRepairComponent::UpdateWidget()
{
	const ADestructibleObject* Object = Target.Get();
	const EDestructibleRepairState State = Object ? Object->GetRepairState() : EDestructibleRepairState::None;
	bool bProblem = false;
	PromptTitle = PromptDetail = FText::GetEmpty();
	const APlayerController* Controller = Cast<APlayerController>(GetPlayer()->GetController());
	const ULocalPlayer* LocalPlayer = Controller ? Controller->GetLocalPlayer() : nullptr;
	if (State != EDestructibleRepairState::None && Phase != EPhase::Leaving)
	{
		FText Reason;
		bProblem = !IsRepairing() && !CanStart(*Object, Reason);
		const FKey Key = LocalPlayer ? UGameSettingsSubsystem::GetKey(LocalPlayer, TEXT("Interact")) : FKey();
		PromptTitle = IsRepairing() ? LOCTEXT("Working", "수리 중")
			: Key.IsValid() ? FText::Format(LOCTEXT("HoldKey", "[{0}] 길게 눌러 수리"), Key.GetDisplayName(false)) : LOCTEXT("Hold", "길게 눌러 수리");
		PromptDetail = bProblem ? Reason : FText::Format(LOCTEXT("Kits", "수리 키트 {0}개 사용 ({1}개 보유)"),
			Object->GetRepairSettings().GetKitCount(State), GetOwnedKits(*Object));
	}

	if (PromptTitle.IsEmpty())
	{
		if (Widget) { Widget->SetVisibility(ESlateVisibility::Collapsed); }
		return;
	}
	if (!Widget && LocalPlayer && WidgetClass)
	{
		Widget = CreateWidget<URepairWidget>(const_cast<APlayerController*>(Controller), WidgetClass);
		if (Widget) { Widget->AddToPlayerScreen(2); }
	}
	if (Widget) { Widget->ShowRepair(PromptTitle, PromptDetail, bProblem, Object->GetRepairProgress()); }
}

void UPlayerRepairComponent::ShowNotice(const FText& Text) const
{
	if (UPlayerUISubsystem* UI = Text.IsEmpty() ? nullptr : GetUI()) { UI->ShowPickupNotice(Text); }
}
#pragma endregion

#undef LOCTEXT_NAMESPACE
