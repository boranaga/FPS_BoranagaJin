#include "Components/ControlPanelComponent.h"

#include "Components/ControlPanelButtonComponent.h"

UControlPanelComponent::UControlPanelComponent()
{
	InitBoxExtent(FVector(3.f, 20.f, 20.f));
	// Only the interaction trace sees the panel. It never blocks movement or bullets.
	SetCollisionObjectType(ECC_WorldDynamic);
	SetCollisionResponseToAllChannels(ECR_Ignore);
	SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

void UControlPanelComponent::BeginPlay()
{
	Super::BeginPlay();
	TArray<USceneComponent*> Children;
	GetChildrenComponents(true, Children);
	for (USceneComponent* Child : Children) AddButton(Cast<UControlPanelButtonComponent>(Child));
}

void UControlPanelComponent::AddButton(UControlPanelButtonComponent* Button)
{
	if (IsValid(Button)) Buttons.AddUnique(Button);
}

void UControlPanelComponent::RemoveButton(UControlPanelButtonComponent* Button)
{
	Buttons.Remove(Button);
}

void UControlPanelComponent::FitToButtons(float Margin)
{
	const FTransform Space = GetAttachParent() ? GetAttachParent()->GetComponentTransform() : FTransform::Identity;
	FBox Area(ForceInit);
	for (const TWeakObjectPtr<UControlPanelButtonComponent>& Entry : Buttons)
	{
		const UControlPanelButtonComponent* Button = Entry.Get();
		if (!Button) continue;
		ensureMsgf(!Button->IsAttachedTo(this), TEXT("%s: buttons below the panel would move with it."), *GetPathName());
		const FVector Extent = Button->GetUnscaledBoxExtent();
		Area += FBox(-Extent, Extent).TransformBy(Button->GetComponentTransform().GetRelativeTransform(Space));
	}
	if (!Area.IsValid) return;
	SetRelativeLocationAndRotation(Area.GetCenter(), FRotator::ZeroRotator);
	// Local X is the direction in which the buttons are pressed: a margin there would only stick out of the wall.
	SetBoxExtent(Area.GetExtent() + FVector(0.f, Margin, Margin));
}

UControlPanelButtonComponent* UControlPanelComponent::FindAimedButton(const FVector& Start, const FVector& End, const AActor* Presser) const
{
	UControlPanelButtonComponent* Best = nullptr;
	double BestDistance = TNumericLimits<double>::Max();
	for (const TWeakObjectPtr<UControlPanelButtonComponent>& Entry : Buttons)
	{
		UControlPanelButtonComponent* Button = Entry.Get();
		if (!Button || !Button->IsRegistered()) continue;
		const FTransform& Transform = Button->GetComponentTransform();
		const FVector Padding = FVector(AimPadding) / FVector::Max(Transform.GetScale3D().GetAbs(), FVector(0.01));
		const FVector Extent = Button->GetUnscaledBoxExtent() + Padding;
		const FVector LocalStart = Transform.InverseTransformPosition(Start);
		const FVector LocalEnd = Transform.InverseTransformPosition(End);
		if (!FMath::LineBoxIntersection(FBox(-Extent, Extent), LocalStart, LocalEnd, LocalEnd - LocalStart)) continue;
		const double Distance = FMath::PointDistToSegmentSquared(Transform.GetLocation(), Start, End);
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Best = Button;
		}
	}
	return Best && Best->CanPress(Presser) ? Best : nullptr;
}

EControlPanelInputMode UControlPanelComponent::GetInputMode() const
{
	switch (InputMode)
	{
	case EControlPanelInputOverride::MouseClick: return EControlPanelInputMode::MouseClick;
	case EControlPanelInputOverride::InteractKey: return EControlPanelInputMode::InteractKey;
	default: break;
	}
	const UFPSGameUserSettings* Settings = UFPSGameUserSettings::Get();
	return Settings ? Settings->ControlPanelInput : EControlPanelInputMode::MouseClick;
}

void UControlPanelComponent::SetPanelEnabled(bool bEnabled)
{
	SetCollisionEnabled(bEnabled ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
}

UControlPanelComponent* UControlPanelComponent::FindParentPanel(const USceneComponent* Component)
{
	for (USceneComponent* Parent = Component ? Component->GetAttachParent() : nullptr; Parent; Parent = Parent->GetAttachParent())
	{
		if (UControlPanelComponent* Panel = Cast<UControlPanelComponent>(Parent)) return Panel;
	}
	return nullptr;
}
