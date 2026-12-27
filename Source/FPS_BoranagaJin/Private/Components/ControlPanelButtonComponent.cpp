#include "Components/ControlPanelButtonComponent.h"

#include "Components/MeshComponent.h"

UControlPanelButtonComponent::UControlPanelButtonComponent()
{
	InitBoxExtent(FVector(2.f, 5.f, 5.f));
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

bool UControlPanelButtonComponent::CanPress(const AActor* Presser) const
{
	return bButtonEnabled && IsValid(Presser) && (!PressCheck.IsBound() || PressCheck.Execute(Presser));
}

void UControlPanelButtonComponent::Press(AActor* Presser)
{
	if (CanPress(Presser)) OnPressed.Broadcast(this, Presser);
}

void UControlPanelButtonComponent::SetHeld(bool bNewHeld, AActor* Presser)
{
	if (bHeld == bNewHeld) return;
	bHeld = bNewHeld;
	if (!bHeld) OnHoldEnded.Broadcast(this, Presser);
}

void UControlPanelButtonComponent::SetAimed(bool bNewAimed)
{
	if (bAimed == bNewAimed) return;
	bAimed = bNewAimed;
	if (bHighlightAttachedMeshes)
	{
		TArray<USceneComponent*> Children;
		GetChildrenComponents(true, Children);
		for (USceneComponent* Child : Children)
		{
			if (UMeshComponent* Mesh = Cast<UMeshComponent>(Child))
			{
				Mesh->SetRenderCustomDepth(bAimed);
				Mesh->SetCustomDepthStencilValue(HighlightStencilValue);
			}
		}
	}
	OnAimed.Broadcast(this, bAimed);
}
