#include "Characters/Player/PickupMotionComponent.h"

#include "Animations/PlayerCharacterAnimInstance.h"
#include "Characters/Player/CharacterPlayer.h"
#include "Characters/Player/PickupMotionSettings.h"
#include "Characters/Player/PlayerMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Items/InventorySystemComponent.h"
#include "Items/ItemPickUp.h"
#include "Items/Weapons/ThrowableWeapon/ThrowableWeapon.h"

UPickupMotionComponent::UPickupMotionComponent()
{
	// After the arms are posed: the item has to meet the hand of this frame.
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

void UPickupMotionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Cancel();
	Super::EndPlay(EndPlayReason);
}

const FPickupMotionSettings& UPickupMotionComponent::GetSettings() const
{
	static const FPickupMotionSettings Defaults;
	ACharacterPlayer* Character = Cast<ACharacterPlayer>(GetOwner());
	const USkeletalMeshComponent* Arms = Character ? Character->GetArmMesh() : nullptr;
	const UPlayerCharacterAnimInstance* Anim = Arms ? Cast<UPlayerCharacterAnimInstance>(Arms->GetAnimInstance()) : nullptr;
	return Anim ? Anim->GetAnimSettings().PickupSettings : Defaults;
}

bool UPickupMotionComponent::CanPlay() const
{
	ACharacterPlayer* Character = Cast<ACharacterPlayer>(GetOwner());
	if (!GetSettings().bEnable || !Character || !Character->GetArmMesh() || !Character->GetInventorySystemComponent() || Character->IsDead()) { return false; }
	const UPlayerMovementComponent* Movement = Character->GetPlayerMovementComponent();
	return !Movement || !Movement->IsGameplayActionBlocked();
}

bool UPickupMotionComponent::ShouldUseRightHand() const
{
	const ACharacterPlayer* Character = Cast<ACharacterPlayer>(GetOwner());
	const UInventorySystemComponent* Inventory = Character ? Character->GetInventorySystemComponent() : nullptr;
	if (!Inventory) { return false; }
	// After the last throw the weapon stays selected, but nothing is in the hand.
	const AThrowableWeapon* Throwable = Inventory->GetHeldThrowableWeapon();
	return Inventory->IsBareHanded() || (Throwable && Throwable->IsHandEmpty());
}

float UPickupMotionComponent::GetGrabTime() const
{
	return GetSettings().GrabTime;
}

float UPickupMotionComponent::GetTime() const
{
	return bPlaying && GetWorld() ? static_cast<float>(GetWorld()->GetTimeSeconds() - StartTime) : 0.f;
}

void UPickupMotionComponent::Play(const AItemPickUp& Pickup, bool bRightHand, bool bTakeItem, bool bEquipsItem)
{
	Cancel();
	Player = Cast<ACharacterPlayer>(GetOwner());
	if (!Player || !GetWorld() || !CanPlay()) { return; }

	const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
	HeldItem = Inventory->GetCurrentItem();
	bWithFlashlight = Inventory->IsOffHandFlashlightActive();
	bRight = bRightHand;
	bEquips = bEquipsItem;
	bInHand = false;
	StartTime = GetWorld()->GetTimeSeconds();
	bPlaying = true;
	++PlayId;

	ShowItem(Pickup, bTakeItem);
	SetComponentTickEnabled(true);
}

void UPickupMotionComponent::Cancel()
{
	bPlaying = false;
	HideItem();
	SetComponentTickEnabled(false);
}

bool UPickupMotionComponent::IsInterrupted() const
{
	if (!CanPlay()) { return true; }
	const UInventorySystemComponent* Inventory = Player->GetInventorySystemComponent();
	const AItem* Item = Inventory->GetCurrentItem();
	// Fire, reload, switch and aiming a throwable all make the item busy.
	return Item != HeldItem.Get() || (IsValid(Item) && Item->IsBusy()) || Inventory->IsOffHandFlashlightActive() != bWithFlashlight;
}

void UPickupMotionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!bPlaying) { return; }

	const FPickupMotionSettings& Settings = GetSettings();
	const float Time = GetTime();
	if (Time >= Settings.TotalTime || (bEquips && Time >= Settings.GrabTime) || IsInterrupted())
	{
		Cancel();
		return;
	}
	if (Time >= Settings.StowTime) { HideItem(); }
	UpdateItem(Time);
}

void UPickupMotionComponent::ShowItem(const AItemPickUp& Pickup, bool bCopyMeshes)
{
	ItemStart = Pickup.GetActorLocation();

	TInlineComponentArray<UMeshComponent*> Meshes(&Pickup);
	FBox Bounds(ForceInit);
	Meshes.RemoveAll([&Bounds](const UMeshComponent* Mesh)
	{
		const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Mesh);
		const USkeletalMeshComponent* SkeletalMesh = Cast<USkeletalMeshComponent>(Mesh);
		const bool bHasMesh = (StaticMesh && StaticMesh->GetStaticMesh()) || (SkeletalMesh && SkeletalMesh->GetSkeletalMeshAsset());
		if (!bHasMesh || !Mesh->IsVisible()) { return true; }
		Bounds += Mesh->Bounds.GetBox();
		return false;
	});
	if (Meshes.IsEmpty()) { return; }
	ItemStart = Bounds.GetCenter();
	if (!bCopyMeshes) { return; }

	// Without the rotation of the pickup, so an item lying at an angle does not count as a larger one.
	const FTransform& PickupTransform = Pickup.GetActorTransform();
	FBox LocalBounds(ForceInit);
	for (const UMeshComponent* Mesh : Meshes)
	{
		LocalBounds += Mesh->CalcBounds(Mesh->GetComponentTransform() * FTransform(PickupTransform.GetRotation(), PickupTransform.GetLocation()).Inverse()).GetBox();
	}
	HeldScale = static_cast<float>(FMath::Min(1.0, GetSettings().MaxHeldSize / FMath::Max(LocalBounds.GetSize().GetMax(), 1.0)));

	ItemRoot = NewObject<USceneComponent>(Player);
	ItemRoot->SetMobility(EComponentMobility::Movable);
	ItemRoot->SetUsingAbsoluteLocation(true);
	ItemRoot->SetUsingAbsoluteRotation(true);
	ItemRoot->SetUsingAbsoluteScale(true);
	ItemRoot->SetupAttachment(Player->GetArmMesh());
	ItemRoot->RegisterComponent();
	ItemRoot->SetWorldLocation(ItemStart);

	for (const UMeshComponent* Source : Meshes)
	{
		UMeshComponent* Copy = nullptr;
		if (const UStaticMeshComponent* StaticMesh = Cast<UStaticMeshComponent>(Source))
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(Player);
			Mesh->SetStaticMesh(StaticMesh->GetStaticMesh());
			Copy = Mesh;
		}
		else
		{
			USkeletalMeshComponent* Mesh = NewObject<USkeletalMeshComponent>(Player);
			Mesh->SetSkeletalMesh(CastChecked<USkeletalMeshComponent>(Source)->GetSkeletalMeshAsset());
			Copy = Mesh;
		}
		for (int32 Index = 0; Index < Source->GetNumMaterials(); ++Index) { Copy->SetMaterial(Index, Source->GetMaterial(Index)); }
		Copy->SetMobility(EComponentMobility::Movable);
		Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Copy->SetGenerateOverlapEvents(false);
		Copy->SetCanEverAffectNavigation(false);
		Copy->SetCastShadow(false);
		Copy->SetupAttachment(ItemRoot);
		Copy->RegisterComponent();
		Copy->SetWorldTransform(Source->GetComponentTransform());
	}
}

void UPickupMotionComponent::HideItem()
{
	if (!ItemRoot) { return; }
	TArray<USceneComponent*> Meshes;
	ItemRoot->GetChildrenComponents(true, Meshes);
	for (USceneComponent* Mesh : Meshes) { Mesh->DestroyComponent(); }
	ItemRoot->DestroyComponent();
	ItemRoot = nullptr;
}

void UPickupMotionComponent::UpdateItem(float Time)
{
	if (!ItemRoot || bInHand) { return; }

	const FPickupMotionSettings& Settings = GetSettings();
	const FName HandBone = bRight ? TEXT("hand_r") : TEXT("hand_l");
	const FTransform Hand = Player->GetArmMesh()->GetSocketTransform(HandBone);
	const FVector InHand = Hand.GetLocation() + Hand.GetRotation().RotateVector(Settings.GetArm(bRight).ItemInHand);
	const float Pull = Settings.GetPull(Time);
	ItemRoot->SetWorldLocation(FMath::Lerp(ItemStart, InHand, Pull));
	ItemRoot->SetWorldScale3D(FVector(FMath::Lerp(1.f, HeldScale, Pull)));
	if (Time < Settings.GrabTime) { return; }

	bInHand = true;
	ItemRoot->SetUsingAbsoluteLocation(false);
	ItemRoot->SetUsingAbsoluteRotation(false);
	ItemRoot->AttachToComponent(Player->GetArmMesh(), FAttachmentTransformRules(EAttachmentRule::KeepWorld, false), HandBone);

	// Drawn like everything else in the hands.
	TArray<USceneComponent*> Meshes;
	ItemRoot->GetChildrenComponents(true, Meshes);
	for (USceneComponent* Child : Meshes)
	{
		if (UPrimitiveComponent* Mesh = Cast<UPrimitiveComponent>(Child))
		{
			Mesh->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
			Mesh->MarkRenderStateDirty();
		}
	}
}
